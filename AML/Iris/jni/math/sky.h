// sky.h - langit, matahari, awan, kabut & cahaya dunia untuk timecyc buatan (murni). Semua dari WorldState;
// keluarannya nilai TAMPILAN untuk bagian game yang masih memakai nilai timecyc (shader asli, sprite, kabut).
#pragma once
#include "math/worldstate.h"

namespace iris::sky {

struct SkyIn
{
    WorldState w;         // snapshot WorldState (pre-exposed)
    float camZ;           // tinggi titik (m)
    float evComp;         // kompensasi exposure (EV), sama dengan shader
    int   tonemap;        // 0 potong, 1 netral, 2 ACES, 3 Khronos PBR Neutral (sama dengan shader)
    float adaptLux;       // cahaya buatan yang ikut diukur adaptasi mata saat lampu menyala (LampAdaptLux)
    float drawFar;        // jarak pandang dari pengaturan game (far clip, m)
    float edgeFog;        // 0..1: awal pita kabut di tepi jarak pandang saat udara jernih
    float domeTop[3];     // radiansi langit atas & horizon, rata-rata azimut, per luminans iradiansi langit (atmo::Map)
    float domeHorizon[3];
};

struct SkyOut
{
    float skyTop[3], skyBottom[3];          // 0..255 (sky bottom = warna kabut)
    float sunCore[3], sunCorona[3];         // 0..255
    float sunSize;                          // nilai timecyc (radius inti = sunSize/10 x 27.335)
    float lowClouds[3], cloudBottom[3];     // 0..255
    float water[3];                         // 0..255
    float belowHorizon[3];                  // 0..255
    float ambient[3];                       // 0..1 tampilan (shader asli: AmbientLightColor)
    float directional[3];                   // 0..1 tampilan (shader asli: DirLightDiffuseColor)
    float keyDir[3];                        // arah ke sumber cahaya utama (matahari/bulan)
    int   keyIsMoon;
    float shadow, poleShadow, lightShadow;  // 0..255
    float lightsOnGround;                   // 0..1
    float spriteBrightness;                 // 0..1
    float farClip, fogStart;                // m
    float skyLumTop, skyLumBottom;          // cd/m2 (luminans, untuk log)
};

void Compute(const SkyIn& in, SkyOut& out);
void Display(const float L[3], float evComp, int tonemap, float out[3]);   // radiansi pre-exposed -> sRGB 0..1

} // namespace iris::sky
