// timecyc.cpp - lihat timecyc.h
#include "game/timecyc.h"
#include "game/sym.h"
#include "platform/hook.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <math.h>
#include <stddef.h>
#include <string.h>

namespace iris::game::timecyc {

static_assert(offsetof(ColourSet, skyTop) == 0x24 && offsetof(ColourSet, sunSize) == 0x3c, "CColourSet");
static_assert(offsetof(ColourSet, shadow) == 0x48 && offsetof(ColourSet, farClip) == 0x50, "CColourSet");
static_assert(offsetof(ColourSet, lowClouds) == 0x5c && offsetof(ColourSet, water) == 0x68, "CColourSet");
static_assert(offsetof(ColourSet, waterFogAlpha) == 0xa0 && offsetof(ColourSet, dirMult) == 0xa4, "CColourSet");
static_assert(offsetof(ColourSet, gradeR) == 0xac && offsetof(ColourSet, gradeB) == 0xcc, "CColourSet");

namespace {

struct Vec { float x, y, z; };
struct RGBA { float r, g, b, a; };
const int kSamples = 8, kWeathers = 23, kStored = 16;
const int kMsBrightness = 16;             // MobileSettings: indeks MS_Brightness, struct Setting 40 byte, nilai +16

CalcFn   s_Calc = nullptr;
LightsFn s_Lights = nullptr;

ColourSet* s_Cur;
int16_t  (*s_FarClipTab)[kWeathers];
Vec*      s_VectorToSun;
uint32_t* s_StoredIdx;
float    *s_ShFrontX, *s_ShFrontY, *s_ShSideX, *s_ShSideY, *s_ShDispX, *s_ShDispY;
Vec*      s_DirnLightToSun;
float*    s_ExtraInter;
uint8_t*  s_BelowHorizonGrey;
float    *s_BrightAddR, *s_BrightAddG, *s_BrightAddB;
uint8_t*  s_MobileSettings;
float*    s_LightsMult;
RGBA*     s_DirFrame;
void**    s_pDirect;
bool    (*s_IsVisionFX)();
void    (*s_CalcPedShadowValues)(Vec, float*, float*, float*, float*, float*, float*);
void    (*s_RpLightSetColor)(void*, const RGBA*);

void (*O_Calc)(Vec, ColourSet*) = nullptr;
void (*O_SetLights)(void*) = nullptr;
void (*O_Init)(bool) = nullptr;
int   s_Raised = 0;

float Lerp(float a, float b, float t) { return a + (b - a) * t; }
float Clamp(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }

void H_Init(bool palFile)
{
    O_Init(palFile);
    // jarak pandang dari pengaturan game, bukan dari tabel: far clip tabel dinaikkan supaya yang membatasi hanya
    // pengaturan jarak pandang, kotak timecyc, & tinggi kamera di kode asli. Kabut fisika memendekkannya lagi sesuai
    // jarak pandang udara. Cuaca 20 (bawah air) & extra colour (>= 21) tetap asli.
    if(!s_FarClipTab) return;
    s_Raised = 0;
    for(int t = 0; t < kSamples; ++t)
        for(int w = 0; w < 20; ++w)
            if(s_FarClipTab[t][w] > 0 && s_FarClipTab[t][w] < 3000) { s_FarClipTab[t][w] = 3000; ++s_Raised; }
    Log("[game] timecyc: tabel far clip %d nilai dinaikkan ke 3000 m", s_Raised);
}

void H_Calc(Vec coors, ColourSet* res)
{
    O_Calc(coors, res);
    if(res && s_Calc)
    {
        float c[3] = { coors.x, coors.y, coors.z };
        s_Calc(c, res, res == s_Cur);
    }
}

void H_SetLights(void* world)
{
    O_SetLights(world);
    if(s_Lights) s_Lights();
}

} // namespace

bool Install(CalcFn calc, LightsFn lights)
{
    s_Calc = calc;
    s_Lights = lights;
    uintptr_t pCalc = 0, pSetLights = 0, pInit = 0;
    const Ref refs[] =
    {
        { "_ZN10CTimeCycle19CalcColoursForPointE7CVectorP10CColourSet", &pCalc },
        { "_ZN10CTimeCycle16m_CurrentColoursE",                &s_Cur },
        { "_ZN10CTimeCycle10InitialiseEb",                     &pInit },
        { "_ZN10CTimeCycle10m_fFarClipE",                      &s_FarClipTab },
        { "_ZN10CTimeCycle13m_VectorToSunE",                   &s_VectorToSun },
        { "_ZN10CTimeCycle20m_CurrentStoredValueE",            &s_StoredIdx },
        { "_ZN10CTimeCycle15m_fShadowFrontXE",                 &s_ShFrontX },
        { "_ZN10CTimeCycle15m_fShadowFrontYE",                 &s_ShFrontY },
        { "_ZN10CTimeCycle14m_fShadowSideXE",                  &s_ShSideX },
        { "_ZN10CTimeCycle14m_fShadowSideYE",                  &s_ShSideY },
        { "_ZN10CTimeCycle22m_fShadowDisplacementXE",          &s_ShDispX },
        { "_ZN10CTimeCycle22m_fShadowDisplacementYE",          &s_ShDispY },
        { "_ZN10CTimeCycle19m_vecDirnLightToSunE",             &s_DirnLightToSun },
        { "_ZN10CTimeCycle18m_ExtraColourInterE",              &s_ExtraInter },
        { "_ZN10CTimeCycle18m_BelowHorizonGreyE",              &s_BelowHorizonGrey },
        { "_ZN10CTimeCycle29m_BrightnessAddedToAmbientRedE",   &s_BrightAddR },
        { "_ZN10CTimeCycle31m_BrightnessAddedToAmbientGreenE", &s_BrightAddG },
        { "_ZN10CTimeCycle30m_BrightnessAddedToAmbientBlueE",  &s_BrightAddB },
        { "_ZN14MobileSettings8settingsE",                     &s_MobileSettings },
        { "_ZN8CCoronas10LightsMultE",                         &s_LightsMult },
        { "_ZN12CPostEffects16IsVisionFXActiveEv",             &s_IsVisionFX },
        { "_ZN8CShadows19CalcPedShadowValuesE7CVectorPfS1_S1_S1_S1_S1_", &s_CalcPedShadowValues },
        { "_Z28SetLightsWithTimeOfDayColourP7RpWorld",         &pSetLights },
        { "DirectionalLightColourForFrame",                    &s_DirFrame },
        { "pDirect",                                           &s_pDirect },
        { "_Z15RpLightSetColorP7RpLightPK10RwRGBAReal",        &s_RpLightSetColor },
    };
    int miss = Resolve("timecyc", refs, IRIS_COUNTOF(refs));
    if(!s_BrightAddR || !s_BrightAddG || !s_BrightAddB) s_BrightAddR = s_BrightAddG = s_BrightAddB = nullptr;
    if(!pCalc || !s_Cur || !hook::Inline("timecyc", "CTimeCycle::CalcColoursForPoint", pCalc, (void*)H_Calc, (void**)&O_Calc))
    {
        Log("[game] timecyc: CalcColoursForPoint tidak bisa di-hook -> timecyc asli game");
        return false;
    }
    if(pInit && s_FarClipTab) hook::Inline("timecyc", "CTimeCycle::Initialise", pInit, (void*)H_Init, (void**)&O_Init);
    if(pSetLights) hook::Inline("timecyc", "SetLightsWithTimeOfDayColour", pSetLights, (void*)H_SetLights, (void**)&O_SetLights);
    Log("[game] timecyc: hook terpasang, %d simbol tidak ada", miss);
    return true;
}

bool  VisionFX()          { return s_IsVisionFX && s_IsVisionFX(); }
float ExtraColourInter()  { return s_ExtraInter ? *s_ExtraInter : 0.0f; }
float CoronaLightsMult()  { return s_LightsMult ? *s_LightsMult : 1.0f; }
int   FarClipRaised()     { return s_Raised; }

int BrightnessSetting()
{
    int32_t v = 60;
    if(s_MobileSettings) memcpy(&v, s_MobileSettings + kMsBrightness * 40 + 16, 4);
    return v;
}

void SetBrightnessAdded(float r, float g, float b)
{
    if(!s_BrightAddR) return;
    *s_BrightAddR = r; *s_BrightAddG = g; *s_BrightAddB = b;
}

void SetSunVectors(const float sunDir[3], const float keyDir[3])
{
    if(!s_VectorToSun || !s_StoredIdx) return;
    uint32_t i = *s_StoredIdx & (kStored - 1);
    float l = sqrtf(sunDir[0] * sunDir[0] + sunDir[1] * sunDir[1] + sunDir[2] * sunDir[2]);
    if(l > 1e-6f) s_VectorToSun[i] = { sunDir[0] / l, sunDir[1] / l, sunDir[2] / l };
    Vec key = { keyDir[0], keyDir[1], keyDir[2] };
    if(s_CalcPedShadowValues && s_ShFrontX && s_ShFrontY && s_ShSideX && s_ShSideY && s_ShDispX && s_ShDispY)
        s_CalcPedShadowValues(key, &s_ShFrontX[i], &s_ShFrontY[i], &s_ShSideX[i], &s_ShSideY[i], &s_ShDispX[i], &s_ShDispY[i]);
    if(s_DirnLightToSun) *s_DirnLightToSun = key;
}

bool SetBelowHorizonGrey(const float rgb[3], float wv)
{
    if(!s_BelowHorizonGrey) return false;
    for(int c = 0; c < 3; ++c)
        s_BelowHorizonGrey[c] = (uint8_t)Clamp(Lerp(rgb[c], (float)s_BelowHorizonGrey[c], wv) + 0.5f, 0.0f, 255.0f);
    return true;
}

bool SetDirectionalForFrame(const float rgb[3], float wv)
{
    if(!s_DirFrame || !s_pDirect || !*s_pDirect || !s_RpLightSetColor) return false;
    float* d = &s_DirFrame->r;
    for(int c = 0; c < 3; ++c) d[c] = Lerp(rgb[c], d[c], wv);
    s_RpLightSetColor(*s_pDirect, s_DirFrame);
    return true;
}

void ResetForTest() { s_Calc = nullptr; s_Lights = nullptr; s_Raised = 0; O_Calc = nullptr; O_SetLights = nullptr; O_Init = nullptr; }

} // namespace iris::game::timecyc
