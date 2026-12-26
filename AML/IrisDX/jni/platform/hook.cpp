// hook.cpp - lihat hook.h
#include "platform/hook.h"
#include "platform/a64.h"
#include "platform/log.h"
#include "platform/mem.h"
#include "platform/plat.h"
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

namespace iris::hook {

namespace {

Entry           s_E[192];
int             s_N = 0;
pthread_mutex_t s_Mtx = PTHREAD_MUTEX_INITIALIZER;

const char* BaseName(const char* p) { const char* s = strrchr(p, '/'); return s ? s + 1 : p; }

// library pemilik addr berbeda dari library pemilik ref -> nama library itu
void OtherLib(uintptr_t addr, uintptr_t ref, char* out, size_t cap)
{
    out[0] = 0;
    if(!addr) return;
    Dl_info a, r;
    memset(&a, 0, sizeof(a)); memset(&r, 0, sizeof(r));
    if(!dladdr((void*)mem::Untag(addr), &a))
    {
        snprintf(out, cap, "kode anonim");     // trampolin di memori tanpa library
        return;
    }
    if(dladdr((void*)mem::Untag(ref), &r) && a.dli_fbase == r.dli_fbase) return;
    snprintf(out, cap, "%s", a.dli_fname ? BaseName(a.dli_fname) : "?");
}

Entry* Add(const char* owner, const char* name, uintptr_t target, bool got, void* fn)
{
    pthread_mutex_lock(&s_Mtx);
    Entry* e = s_N < (int)(sizeof(s_E) / sizeof(s_E[0])) ? &s_E[s_N++] : nullptr;
    if(e) { memset(e, 0, sizeof(*e)); e->owner = owner; e->name = name; e->target = target; e->got = got; e->fn = fn; }
    pthread_mutex_unlock(&s_Mtx);
    return e;
}

} // namespace

uintptr_t JumpTarget(uintptr_t fn)
{
    fn = mem::Untag(fn);
    if(!fn || (fn & 3) || !mem::IsMapped(fn, 16)) return 0;       // kode ARM64 selalu sejajar 4 byte
    const uint32_t* w = (const uint32_t*)fn;
    if(a64::IsB(w[0])) return (uintptr_t)a64::BranchTarget(w[0], fn);
    // LDR Xn, #lit ; BR Xn (And64InlineHook / AML)
    if((w[0] & 0xFF000000u) == 0x58000000u && (w[1] & 0xFFFFFC1Fu) == 0xD61F0000u && ((w[1] >> 5) & 31u) == (w[0] & 31u))
    {
        uintptr_t lit = fn + (uintptr_t)(a64::SignExtend((w[0] >> 5) & 0x7FFFFu, 19) * 4);
        if(mem::IsMapped(lit, 8)) return *(const uintptr_t*)lit;
    }
    return 0;
}

bool Inline(const char* owner, const char* name, uintptr_t target, void* fn, void** orig)
{
    Entry* e = Add(owner, name, target, false, fn);
    if(!target || !mem::IsMapped(target, 16))
    {
        Log("[hook] %s: %s GAGAL (alamat tidak terpetakan)", owner, name);
        return false;
    }
    char prior[48];
    OtherLib(JumpTarget(target), target, prior, sizeof(prior));
    bool ok = plat::Hook((void*)target, fn, orig) && (!orig || *orig);
    if(e) { e->ok = ok; snprintf(e->prior, sizeof(e->prior), "%s", prior); }
    if(!ok) Log("[hook] %s: %s GAGAL", owner, name);
    else if(prior[0]) Log("[hook] %s: %s sudah dibelokkan %s -> rantai IrisDX -> %s -> game", owner, name, prior, prior);
    return ok;
}

bool Got(const char* owner, const char* name, uintptr_t slot, void* fn, void** orig)
{
    Entry* e = Add(owner, name, slot, true, fn);
    if(!slot || !mem::IsMapped(slot, 8))
    {
        Log("[hook] %s: GOT %s GAGAL (slot tidak ada)", owner, name);
        return false;
    }
    uintptr_t old = *(const uintptr_t*)mem::Untag(slot);
    char prior[48];
    OtherLib(old, slot, prior, sizeof(prior));
    // slot berisi alamat di library sistem (libGLESv2, libc) = impor biasa, bukan hook mod lain
    if(prior[0] && (strstr(prior, "libGLES") || strstr(prior, "libEGL") || strstr(prior, "libc.so") || strstr(prior, "libm.so")))
        prior[0] = 0;
    if(orig) *orig = (void*)old;
    uintptr_t v = (uintptr_t)fn;
    bool ok = old && mem::Write(owner, slot, &v, sizeof(v));
    if(e) { e->ok = ok; snprintf(e->prior, sizeof(e->prior), "%s", prior); }
    if(!ok) Log("[hook] %s: GOT %s GAGAL", owner, name);
    else if(prior[0]) Log("[hook] %s: GOT %s sudah dibelokkan %s -> rantai IrisDX -> %s", owner, name, prior, prior);
    return ok;
}

int Count() { return s_N; }
const Entry* At(int i) { return (i >= 0 && i < s_N) ? &s_E[i] : nullptr; }
int CountFailed() { int n = 0; for(int i = 0; i < s_N; ++i) n += !s_E[i].ok; return n; }
void Reset() { pthread_mutex_lock(&s_Mtx); s_N = 0; pthread_mutex_unlock(&s_Mtx); }

} // namespace iris::hook
