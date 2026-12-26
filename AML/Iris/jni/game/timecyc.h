// timecyc.h - CTimeCycle game (libGTASA 2.10 arm64, cocok decomp gtasa-android-matching):
//   CTimeCycle::Update -> CalcColoursForPoint(posisi kamera, &m_CurrentColours): tabel timecyc (8 jam x 23 cuaca)
//     + kotak timecyc + extra colour (interior/misi) + bawah air + terowongan + kecerahan + vision FX
//   SetLightsWithTimeOfDayColour: cahaya arah frame = DirectionalLightColourForFrame (abu-abu di game)
//   m_VectorToSun[16]: posisi matahari untuk sprite, pantulan, bayangan, kilau kendaraan
// Hook memanggil fungsi asli dulu (fitur game tetap jalan), lalu handler Iris boleh menimpa hasilnya.
#pragma once
#include <stdint.h>

namespace iris::game::timecyc {

struct Quad { float x, y, z, w; };
struct ColourSet                          // CColourSet, 220 byte
{
    float    ambR, ambG, ambB;                    // 0x00
    float    ambObjR, ambObjG, ambObjB;           // 0x0c
    float    ambBBR, ambBBG, ambBBB;              // 0x18 sebelum pengaturan kecerahan
    uint16_t skyTop[3];                           // 0x24
    uint16_t skyBot[3];                           // 0x2a
    uint16_t sunCore[3];                          // 0x30
    uint16_t sunCorona[3];                        // 0x36
    float    sunSize;                             // 0x3c
    float    spriteSize;                          // 0x40
    float    spriteBrightness;                    // 0x44
    int16_t  shadow, lightShadow, poleShadow;     // 0x48
    float    farClip;                             // 0x50
    float    fogStart;                            // 0x54
    float    lightsOnGround;                      // 0x58
    uint16_t lowClouds[3];                        // 0x5c
    uint16_t cloudBottom[3];                      // 0x62
    float    water[4];                            // 0x68
    float    postFx1[4];                          // 0x78
    float    postFx2[4];                          // 0x88
    float    cloudAlpha;                          // 0x98
    int32_t  highLightMin;                        // 0x9c
    uint16_t waterFogAlpha;                       // 0xa0
    float    dirMult;                             // 0xa4
    float    lodMult;                             // 0xa8
    Quad     gradeR, gradeG, gradeB;              // 0xac colorcycle
};
static_assert(sizeof(ColourSet) == 220, "CColourSet 2.10 arm64 = 220 byte");

typedef void (*CalcFn)(const float coors[3], ColourSet* res, bool main);   // main = m_CurrentColours
typedef void (*LightsFn)();

// hook CalcColoursForPoint (wajib), SetLightsWithTimeOfDayColour, CTimeCycle::Initialise (tabel far clip)
bool Install(CalcFn calc, LightsFn lights);

// ---- data & aksi game (thread game)
bool  VisionFX();                        // night/infrared vision aktif
float ExtraColourInter();                // bobot extra colour (interior/misi) 0..1
int   BrightnessSetting();               // slider kecerahan menu (MobileSettings), 60 kalau tidak ada
void  SetBrightnessAdded(float r, float g, float b);
void  SetSunVectors(const float sunDir[3], const float keyDir[3]);   // m_VectorToSun, bayangan ped, m_vecDirnLightToSun
bool  SetBelowHorizonGrey(const float rgb255[3], float vanillaWeight);
float CoronaLightsMult();                // CCoronas::LightsMult
bool  SetDirectionalForFrame(const float rgb[3], float vanillaWeight);  // DirectionalLightColourForFrame + RpLightSetColor

int   FarClipRaised();                   // nilai tabel far clip yang dinaikkan saat Initialise
void  ResetForTest();

} // namespace iris::game::timecyc
