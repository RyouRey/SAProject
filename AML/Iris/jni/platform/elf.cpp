// elf.cpp - lihat elf.h
#include "platform/elf.h"
#include "platform/mem.h"
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

namespace iris::elf {

namespace {

#ifndef R_AARCH64_JUMP_SLOT
#define R_AARCH64_JUMP_SLOT 1026
#endif
#ifndef R_X86_64_JUMP_SLOT
#define R_X86_64_JUMP_SLOT 7
#endif
#if defined(__aarch64__)
const uint32_t kJumpSlot = R_AARCH64_JUMP_SLOT;
#else
const uint32_t kJumpSlot = R_X86_64_JUMP_SLOT;      // uji host x86_64
#endif

size_t GnuHashCount(const uint32_t* gh)
{
    uint32_t nb = gh[0], symoff = gh[1], bloom = gh[2];
    const uint32_t* buckets = (const uint32_t*)((const uint64_t*)(gh + 4) + bloom);
    const uint32_t* chain = buckets + nb;
    uint32_t mx = 0;
    for(uint32_t i = 0; i < nb; ++i) if(buckets[i] > mx) mx = buckets[i];
    if(mx < symoff) return symoff;
    while(!(chain[mx - symoff] & 1)) ++mx;
    return (size_t)mx + 1;
}

// pemetaan /proc/self/maps yang memuat base: path file & akhir pemetaan offset 0
void MapOf(uintptr_t base, char* path, size_t pathSize, uintptr_t* mapEnd)
{
    path[0] = 0; *mapEnd = 0;
    FILE* f = fopen("/proc/self/maps", "r");
    char line[700];
    while(f && fgets(line, sizeof(line), f))
    {
        unsigned long long s, e, off = 1; char perm[8];
        if(sscanf(line, "%llx-%llx %7s %llx", &s, &e, perm, &off) != 4 || base < (uintptr_t)s || base >= (uintptr_t)e) continue;
        char* sl = strchr(line, '/');
        if(sl)
        {
            size_t l = strlen(sl);
            if(l && sl[l - 1] == '\n') sl[--l] = 0;
            snprintf(path, pathSize, "%s", sl);
        }
        if(off == 0) *mapEnd = (uintptr_t)e;
        break;
    }
    if(f) fclose(f);
}

} // namespace

bool Open(uintptr_t base, Lib* v, const char** why)
{
    static char s_Why[200];
#define FAIL(msg) do { if(why) *why = msg; return false; } while(0)
    *v = Lib();
    base = mem::Untag(base);
    if(!base) FAIL("alamat dasar 0");
    if(!mem::IsMapped(base, sizeof(Elf64_Ehdr))) FAIL("header ELF tidak terbaca");
    const Elf64_Ehdr* eh = (const Elf64_Ehdr*)base;
    if(memcmp(eh->e_ident, ELFMAG, SELFMAG) != 0) FAIL("alamat dasar bukan awal ELF");
    if(eh->e_ident[EI_CLASS] != ELFCLASS64) FAIL("bukan ELF 64-bit");

    uintptr_t mapEnd = 0;
    MapOf(base, v->path, sizeof(v->path), &mapEnd);
    size_t phSize = (size_t)eh->e_phnum * sizeof(Elf64_Phdr);
    const Elf64_Phdr* ph = (const Elf64_Phdr*)(base + eh->e_phoff);
    bool inMap = mapEnd ? (eh->e_phoff + phSize <= mapEnd - base) : mem::IsMapped(base + eh->e_phoff, phSize);
    static Elf64_Phdr s_FilePh[64];
    if(!inMap)
    {
        bool ok = false;
        if(eh->e_phnum > 0 && eh->e_phnum <= 64 && eh->e_phentsize == sizeof(Elf64_Phdr) && v->path[0])
        {
            int fd = open(v->path, O_RDONLY);
            if(fd >= 0) { ok = pread(fd, s_FilePh, phSize, (off_t)eh->e_phoff) == (ssize_t)phSize; close(fd); }
        }
        if(!ok)
        {
            snprintf(s_Why, sizeof(s_Why), "tabel program header tidak terbaca (memori & file): phoff 0x%llX, phnum %u",
                     (unsigned long long)eh->e_phoff, (unsigned)eh->e_phnum);
            FAIL(s_Why);
        }
        ph = s_FilePh;
        v->phdrFromFile = true;
    }

    uintptr_t minV = UINTPTR_MAX;
    for(int i = 0; i < eh->e_phnum; ++i) if(ph[i].p_type == PT_LOAD && ph[i].p_vaddr < minV) minV = ph[i].p_vaddr;
    if(minV == UINTPTR_MAX) FAIL("tidak ada segmen LOAD");
    v->bias = base - (minV & ~(uintptr_t)0xFFF);
    const Elf64_Dyn* dyn = nullptr;
    uintptr_t xv = UINTPTR_MAX;
    for(int i = 0; i < eh->e_phnum; ++i)
    {
        if(ph[i].p_type == PT_DYNAMIC) dyn = (const Elf64_Dyn*)(v->bias + ph[i].p_vaddr);
        if(ph[i].p_type == PT_LOAD && (ph[i].p_flags & PF_X) && ph[i].p_vaddr < xv)
        {
            xv = ph[i].p_vaddr;
            v->xlo = v->bias + ph[i].p_vaddr;
            v->xhi = v->xlo + ph[i].p_memsz;
        }
    }
    if(!dyn) FAIL("tidak ada PT_DYNAMIC");
    if(!mem::IsMapped((uintptr_t)dyn, sizeof(Elf64_Dyn))) FAIL("segmen dynamic tidak terbaca");
    // glibc merelokasi d_ptr di tempat, bionic tidak
    auto P = [&](uint64_t d) -> uintptr_t { return d >= v->bias ? (uintptr_t)d : v->bias + (uintptr_t)d; };
    const uint32_t* hash = nullptr;
    const uint32_t* gnu = nullptr;
    size_t pltsz = 0;
    for(const Elf64_Dyn* d = dyn; d->d_tag != DT_NULL; ++d)
    {
        switch(d->d_tag)
        {
            case DT_SYMTAB:   v->sym = (const Elf64_Sym*)P(d->d_un.d_ptr); break;
            case DT_STRTAB:   v->str = (const char*)P(d->d_un.d_ptr); break;
            case DT_STRSZ:    v->strsz = (size_t)d->d_un.d_val; break;
            case DT_HASH:     hash = (const uint32_t*)P(d->d_un.d_ptr); break;
            case DT_GNU_HASH: gnu = (const uint32_t*)P(d->d_un.d_ptr); break;
            case DT_JMPREL:   v->jmprel = (const Elf64_Rela*)P(d->d_un.d_ptr); break;
            case DT_PLTRELSZ: pltsz = (size_t)d->d_un.d_val; break;
            default: break;
        }
    }
    if(!v->sym || !v->str) FAIL("DT_SYMTAB/DT_STRTAB tidak ada");
    if(hash && mem::IsMapped((uintptr_t)hash, 8)) v->nsym = hash[1];
    else if(gnu && mem::IsMapped((uintptr_t)gnu, 16)) v->nsym = GnuHashCount(gnu);
    if(!v->nsym) FAIL("jumlah simbol tidak diketahui");
    if(!mem::IsMapped((uintptr_t)v->sym, v->nsym * sizeof(Elf64_Sym))) FAIL("tabel simbol tidak terbaca");
    if(!v->strsz || !mem::IsMapped((uintptr_t)v->str, v->strsz)) FAIL("tabel nama simbol tidak terbaca");
    v->njmprel = pltsz / sizeof(Elf64_Rela);
    if(v->jmprel && !mem::IsMapped((uintptr_t)v->jmprel, v->njmprel * sizeof(Elf64_Rela))) { v->jmprel = nullptr; v->njmprel = 0; }
    if(why) *why = "";
    return true;
#undef FAIL
}

bool FindSym(const Lib& lib, const char* name, Sym* out)
{
    if(!lib.sym || !name) return false;
    for(size_t i = 1; i < lib.nsym; ++i)
    {
        const Elf64_Sym& s = lib.sym[i];
        int t = ELF64_ST_TYPE(s.st_info);
        if((t != STT_FUNC && t != STT_OBJECT) || s.st_shndx == SHN_UNDEF || !s.st_value || s.st_name >= lib.strsz) continue;
        if(strcmp(lib.str + s.st_name, name) != 0) continue;
        out->addr = lib.bias + (uintptr_t)s.st_value;
        out->size = (size_t)s.st_size;
        out->func = t == STT_FUNC;
        return true;
    }
    return false;
}

uintptr_t GotSlot(const Lib& lib, const char* name)
{
    if(!lib.jmprel || !name) return 0;
    for(size_t i = 0; i < lib.njmprel; ++i)
    {
        const Elf64_Rela& r = lib.jmprel[i];
        if(ELF64_R_TYPE(r.r_info) != kJumpSlot) continue;
        size_t si = ELF64_R_SYM(r.r_info);
        if(si >= lib.nsym || lib.sym[si].st_name >= lib.strsz) continue;
        if(strcmp(lib.str + lib.sym[si].st_name, name) != 0) continue;
        uintptr_t slot = lib.bias + (uintptr_t)r.r_offset;
        return mem::IsMapped(slot, 8) ? slot : 0;
    }
    return 0;
}

} // namespace iris::elf
