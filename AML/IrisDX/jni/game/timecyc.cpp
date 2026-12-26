// timecyc.cpp - lihat timecyc.h
#include "game/timecyc.h"
#include "game/sym.h"
#include "platform/hook.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <stddef.h>

namespace iris::game::timecyc {

static_assert(offsetof(ColourSet, skyTop) == 0x24 && offsetof(ColourSet, sunSize) == 0x3c, "CColourSet");
static_assert(offsetof(ColourSet, shadow) == 0x48 && offsetof(ColourSet, farClip) == 0x50, "CColourSet");
static_assert(offsetof(ColourSet, lowClouds) == 0x5c && offsetof(ColourSet, water) == 0x68, "CColourSet");
static_assert(offsetof(ColourSet, waterFogAlpha) == 0xa0 && offsetof(ColourSet, dirMult) == 0xa4, "CColourSet");
static_assert(offsetof(ColourSet, gradeR) == 0xac && offsetof(ColourSet, gradeB) == 0xcc, "CColourSet");

namespace {

struct Vec { float x, y, z; };
CalcFn     s_Calc;
ColourSet* s_Cur;
bool     (*s_IsVisionFX)();
void     (*O_Calc)(Vec, ColourSet*);

void H_Calc(Vec coors, ColourSet* res)
{
    O_Calc(coors, res);
    if(res && s_Calc) s_Calc(res, res == s_Cur);
}

} // namespace

bool Install(CalcFn calc)
{
    s_Calc = calc;
    uintptr_t pCalc = 0;
    const Ref refs[] =
    {
        { "_ZN10CTimeCycle19CalcColoursForPointE7CVectorP10CColourSet", &pCalc },
        { "_ZN10CTimeCycle16m_CurrentColoursE",                         &s_Cur },
        { "_ZN12CPostEffects16IsVisionFXActiveEv",                      &s_IsVisionFX },
    };
    Resolve("timecyc", refs, IRIS_COUNTOF(refs));
    if(!pCalc || !s_Cur || !hook::Inline("timecyc", "CTimeCycle::CalcColoursForPoint", pCalc, (void*)H_Calc, (void**)&O_Calc))
    {
        Log("[game] timecyc: CalcColoursForPoint tidak bisa di-hook -> warna akhir game tidak dinetralkan");
        return false;
    }
    return true;
}

bool VisionFX() { return s_IsVisionFX && s_IsVisionFX(); }
void ResetForTest() { s_Calc = nullptr; O_Calc = nullptr; }

} // namespace iris::game::timecyc
