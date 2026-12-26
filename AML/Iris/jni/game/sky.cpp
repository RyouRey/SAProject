// sky.cpp - lihat sky.h
#include "game/sky.h"
#include "game/sym.h"
#include "platform/a64.h"
#include "platform/log.h"
#include "platform/mem.h"

namespace iris::game::sky {

namespace {
int s_Force = -1;

bool Skip(const char* what, const char* fn, uint32_t cmpWord, int cond)
{
    if(s_Force >= 0) return s_Force == 1;
    uintptr_t lo = 0, hi = 0;
    if(!FuncRange(fn, &lo, &hi)) { Log("[game] langit: %s tidak ada -> %s game tetap", fn, what); return false; }
    return SkipAt(what, lo, hi, cmpWord, cond);
}
} // namespace

uintptr_t FindCmpBranch(const uint32_t* code, int n, uintptr_t pc0, uint32_t cmpWord, int cond)
{
    uintptr_t hit = 0;
    int count = 0;
    for(int i = 0; i + 1 < n; ++i)
    {
        int c = -1;
        if(code[i] == cmpWord && a64::IsBCond(code[i + 1], &c) && c == cond) { hit = pc0 + (uintptr_t)(i + 1) * 4; ++count; }
    }
    return count == 1 ? hit : 0;
}

bool SkipAt(const char* what, uintptr_t lo, uintptr_t hi, uint32_t cmpWord, int cond)
{
    if(hi <= lo || (lo & 3) || !mem::IsMapped(lo, hi - lo)) { Log("[game] langit: kode %s tidak terbaca", what); return false; }
    uintptr_t at = FindCmpBranch((const uint32_t*)lo, (int)((hi - lo) / 4), lo, cmpWord, cond);
    if(!at) { Log("[game] langit: pola kode %s tidak ditemukan (versi game / mod lain?) -> %s game tetap", what, what); return false; }
    const uint32_t w = *(const uint32_t*)at;
    const uint32_t b = a64::B(at, a64::BCondTarget(w, at));
    mem::PatchResult r = mem::PatchWords("langit", at, &w, nullptr, &b, 1);
    if(r != mem::PatchResult::Ok) { Log("[game] langit: tambalan %s gagal (%s)", what, mem::ResultName(r)); return false; }
    Log("[game] langit: %s game tidak digambar (cabang +0x%lX dijadikan tanpa syarat)", what, (unsigned long)(at - lo));
    return true;
}

bool SkipMoon()      { return Skip("bulan", "_ZN7CClouds6RenderEv", CMP_W9_DB, a64::GT); }
bool SkipStars()     { return Skip("bintang", "_ZN7CClouds6RenderEv", CMP_W9_10, a64::LO); }
bool SkipSunCorona() { return Skip("corona & lens flare matahari", "_ZN8CCoronas12DoSunAndMoonEv", FCMP_S0_S1, a64::LE); }

bool SceneHasSky()
{
    static const int32_t* s_Type;
    static bool s_Tried;
    if(!s_Tried) { s_Tried = true; s_Type = (const int32_t*)Sym("_ZN8CMirrors12TypeOfMirrorE"); }
    return !s_Type || *s_Type == 0;
}

void ForceResultForTest(int r) { s_Force = r; }

} // namespace iris::game::sky
