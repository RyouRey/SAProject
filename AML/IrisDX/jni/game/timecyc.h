// timecyc.h - CTimeCycle game (libGTASA 2.10 arm64, cocok decomp gtasa-android-matching):
//   CTimeCycle::Update -> CalcColoursForPoint(posisi kamera, &m_CurrentColours): tabel timecyc (8 jam x 23 cuaca) + kotak timecyc +
//   extra colour (interior / misi) + bawah air + terowongan + kecerahan + vision FX.
// Hook memanggil fungsi asli dulu, lalu handler IrisDX boleh menimpa hasilnya. Jarak pandang & tabel game tidak disentuh.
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

typedef void (*CalcFn)(ColourSet* res, bool main);         // main = m_CurrentColours

bool Install(CalcFn calc);               // hook CalcColoursForPoint
bool VisionFX();                         // night / infrared vision aktif
void ResetForTest();

} // namespace iris::game::timecyc
