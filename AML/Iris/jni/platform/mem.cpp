// mem.cpp - lihat mem.h
#include "platform/mem.h"
#include "platform/plat.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace iris::mem {

namespace {

struct Region { uintptr_t start, end; bool r, w, x; };
Region*         s_Reg = nullptr;
int             s_N = 0, s_Cap = 0;
bool            s_Valid = false;
pthread_mutex_t s_Mtx = PTHREAD_MUTEX_INITIALIZER;

Record          s_Rec[256];
int             s_NRec = 0;

void Reload()
{
    s_N = 0;
    FILE* f = fopen("/proc/self/maps", "r");
    if(!f) return;
    char line[512];
    while(fgets(line, sizeof(line), f))
    {
        unsigned long long s, e; char perm[8] = { 0 };
        if(sscanf(line, "%llx-%llx %7s", &s, &e, perm) != 3) continue;
        if(s_N == s_Cap)
        {
            s_Cap = s_Cap ? s_Cap * 2 : 1024;
            s_Reg = (Region*)realloc(s_Reg, sizeof(Region) * (size_t)s_Cap);
        }
        s_Reg[s_N++] = { (uintptr_t)s, (uintptr_t)e, perm[0] == 'r', perm[1] == 'w', perm[2] == 'x' };
    }
    fclose(f);
    s_Valid = true;
}

bool Lookup(uintptr_t addr, size_t len, bool* w, bool* x)
{
    uintptr_t end = addr + (len ? len : 1);
    if(end < addr) return false;
    bool allW = true, anyX = false;
    for(uintptr_t cur = addr; cur < end; )
    {
        const Region* hit = nullptr;
        for(int i = 0; i < s_N; ++i)
            if(cur >= s_Reg[i].start && cur < s_Reg[i].end) { hit = &s_Reg[i]; break; }
        if(!hit || !hit->r) return false;
        allW = allW && hit->w;
        anyX = anyX || hit->x;
        cur = hit->end;
    }
    if(w) *w = allW;
    if(x) *x = anyX;
    return true;
}

void Note(const char* owner, uintptr_t addr, const void* src, size_t len)
{
    pthread_mutex_lock(&s_Mtx);
    if(s_NRec < (int)(sizeof(s_Rec) / sizeof(s_Rec[0])))
    {
        Record& r = s_Rec[s_NRec++];
        r.owner = owner ? owner : "?";
        r.addr = addr;
        r.len = (uint32_t)len;
        memcpy(r.bytes, src, len < sizeof(r.bytes) ? len : sizeof(r.bytes));
    }
    pthread_mutex_unlock(&s_Mtx);
}

} // namespace

uintptr_t Untag(uintptr_t addr)
{
#if defined(__aarch64__)
    return addr & 0x00FFFFFFFFFFFFFFull;
#else
    return addr;
#endif
}

bool IsMapped(uintptr_t addr, size_t len, bool* writable, bool* exec)
{
    addr = Untag(addr);
    if(!addr) return false;
    pthread_mutex_lock(&s_Mtx);
    if(!s_Valid) Reload();
    bool ok = Lookup(addr, len, writable, exec);
    if(!ok) { Reload(); ok = Lookup(addr, len, writable, exec); }    // peta bisa berubah (dlopen, malloc besar)
    pthread_mutex_unlock(&s_Mtx);
    return ok;
}

void Invalidate()
{
    pthread_mutex_lock(&s_Mtx);
    s_Valid = false;
    pthread_mutex_unlock(&s_Mtx);
}

bool Write(const char* owner, uintptr_t addr, const void* src, size_t len)
{
    addr = Untag(addr);
    bool w = false, x = false;
    if(!len || !IsMapped(addr, len, &w, &x)) return false;
    if(!w)
    {
        plat::Unprotect(addr, len);
        Invalidate();
        if(!IsMapped(addr, len, &w, nullptr) || !w) return false;
    }
    plat::Write(addr, src, len);
    if(x) __builtin___clear_cache((char*)addr, (char*)addr + len);
    Note(owner, addr, src, len);
    return true;
}

const char* ResultName(PatchResult r)
{
    switch(r)
    {
        case PatchResult::Ok:          return "terpasang";
        case PatchResult::NotMapped:   return "alamat tidak terpetakan";
        case PatchResult::Mismatch:    return "kode game tidak sesuai harapan";
        case PatchResult::WriteFailed: return "gagal menulis";
    }
    return "?";
}

PatchResult PatchWords(const char* owner, uintptr_t addr, const uint32_t* expect, const uint32_t* mask,
                       const uint32_t* repl, int n)
{
    addr = Untag(addr);
    if(n <= 0 || (addr & 3) || !IsMapped(addr, (size_t)n * 4)) return PatchResult::NotMapped;
    const uint32_t* cur = (const uint32_t*)addr;
    for(int i = 0; i < n; ++i)
    {
        uint32_t m = mask ? mask[i] : 0xFFFFFFFFu;
        if((cur[i] & m) != (expect[i] & m)) return PatchResult::Mismatch;
    }
    return Write(owner, addr, repl, (size_t)n * 4) ? PatchResult::Ok : PatchResult::WriteFailed;
}

int RecordCount() { return s_NRec; }
const Record* RecordAt(int i) { return (i >= 0 && i < s_NRec) ? &s_Rec[i] : nullptr; }

int CountOverwritten(void (*each)(const Record& r, void* user), void* user)
{
    int n = 0;
    for(int i = 0; i < s_NRec; ++i)
    {
        const Record& r = s_Rec[i];
        size_t l = r.len < sizeof(r.bytes) ? r.len : sizeof(r.bytes);
        if(!IsMapped(r.addr, l) || memcmp((const void*)r.addr, r.bytes, l) != 0)
        {
            ++n;
            if(each) each(r, user);
        }
    }
    return n;
}

void ResetRecords()
{
    pthread_mutex_lock(&s_Mtx);
    s_NRec = 0;
    pthread_mutex_unlock(&s_Mtx);
}

} // namespace iris::mem
