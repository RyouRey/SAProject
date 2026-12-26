// sym.cpp - lihat sym.h
#include "game/sym.h"
#include "platform/a64.h"
#include "platform/elf.h"
#include "platform/hook.h"
#include "platform/log.h"
#include "platform/mem.h"
#include "platform/plat.h"

namespace iris::game {

namespace {
void*    s_Handle = nullptr;
elf::Lib s_Elf;
bool     s_ElfOk = false;
}

bool Open()
{
    if(s_Handle) return true;
    s_Handle = plat::LibHandle("libGTASA.so");
    if(!s_Handle) { Log("[game] libGTASA.so tidak ditemukan"); return false; }
    const char* why = "";
    uintptr_t base = plat::LibBase("libGTASA.so");
    s_ElfOk = base && elf::Open(base, &s_Elf, &why);
    if(!s_ElfOk) Log("[game] ELF libGTASA tidak terbaca (%s): rentang fungsi tidak tersedia", base ? why : "alamat dasar 0");
    else Log("[game] libGTASA: %zu simbol dinamis%s", s_Elf.nsym, s_Elf.phdrFromFile ? ", tabel program header dari file" : "");
    return true;
}

bool IsOpen() { return s_Handle != nullptr; }
const elf::Lib* Elf() { return s_ElfOk ? &s_Elf : nullptr; }

uintptr_t Sym(const char* name)
{
    return s_Handle ? plat::Sym(s_Handle, name) : 0;
}

int Resolve(const char* owner, const Ref* refs, int n)
{
    int missing = 0;
    for(int i = 0; i < n; ++i)
    {
        uintptr_t a = Sym(refs[i].name);
        *(uintptr_t*)refs[i].out = a;
        if(!a) { ++missing; Log("[game] %s: simbol tidak ada: %s", owner, refs[i].name); }
    }
    return missing;
}

bool FuncRange(const char* name, uintptr_t* lo, uintptr_t* hi)
{
    elf::Sym s;
    if(!s_ElfOk || !elf::FindSym(s_Elf, name, &s) || !s.func || !s.size) return false;
    *lo = s.addr;
    *hi = s.addr + s.size;
    return true;
}

uintptr_t ImportSlot(const char* name)
{
    return s_ElfOk ? elf::GotSlot(s_Elf, name) : 0;
}

uintptr_t StubSlot(uintptr_t stub)
{
    if(!stub || (stub & 3) || !mem::IsMapped(stub, 8)) return 0;
    const uint32_t* w = (const uint32_t*)stub;
    return (uintptr_t)a64::AdrpLdrAddress(w[0], stub, w[1]);
}

bool HookImport(const char* owner, const char* name, void* fn, void** orig)
{
    uintptr_t slot = ImportSlot(name);
    return slot && hook::Got(owner, name, slot, fn, orig);
}

void Reset() { s_Handle = nullptr; s_ElfOk = false; s_Elf = elf::Lib(); }

} // namespace iris::game
