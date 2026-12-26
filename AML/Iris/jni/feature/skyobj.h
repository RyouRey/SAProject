// skyobj.h - kubah langit, matahari, bulan & bintang fisika menggantikan langit game ([SkyObjects], SKY.md)
//   thread game : awal RenderScene utama (setelah gradasi langit game, sebelum jejak pesawat & awan): kamera dunia + data frame
//                 (math/skyobj: arah bintang, piringan & energi bulan) -> satu pass RenderQueue.
//                 Bulan & bintang game tidak digambar, corona & lens flare matahari game tidak didaftarkan
//                 (game/sky: cabang game sendiri dijadikan tanpa syarat).
//   thread render: sky_dome (kubah langit menurut arah, menimpa gradasi game; transmisi lapisan G-buffer = 1),
//                 sky_sun (piringan 0.53 derajat), sky_stars (titik GL), sky_moon (piringan Lommel-Seeliger) ditambahkan
//                 di atasnya.
//                 Dengan HDR piringan di RT dibatasi; tahap post core/hdr: optik matahari untuk resolve (posisi di
//                 bidang singgung kamera, iradiansi, aureol aerosol) + hdr_sunclip (sisa energi piringan di piksel
//                 langit yang terlihat, benda di depan matahari dibatasi).
#pragma once
#include "math/skyobj.h"
#include "platform/config.h"

namespace iris::skyobj {

struct Settings                      // [SkyObjects]
{
    bool  enabled;
    bool  dome;                      // kubah langit per arah (core/skydome)
    bool  sun;
    float aureole;                   // pengali aureol aerosol di resolve (1 = fisika, 0 = mati)
    bool  moon;
    float moonScale, moonAdaptLum;
    bool  stars;
    float starSize, starLimitMag, starGain, twinkle;
};
extern Settings g_SkyObj;
extern const cfg::Section kSection;

bool Init();                         // setelah core/world
bool SunActive();                    // matahari fisika digambar (corona game mati)
void LogSummary();

// ---- uji
struct TestInfo
{
    bool     dome, lastDome;         // kubah aktif / digambar di pass terakhir
    bool     sun, moon, stars;       // fitur aktif
    unsigned passes;                 // pass yang dijalankan thread render
    bool     lastSun, lastMoon;      // digambar di pass terakhir
    int      lastStars;              // jumlah titik bintang di pass terakhir (0 = tidak digambar)
    float    lastPixelSr;
    bool     lastOptics, lastClip;   // tahap post terakhir: optik matahari diisi, sunclip dijalankan
    bool     lastLayer;              // sunclip terakhir memakai transmisi lapisan G-buffer
    float    lastCap;                // batas piringan pass langit terakhir
    float    sunT[4], sunE[4], aur[4];
};
void GetTestInfo(TestInfo* out);
void ResetForTest();

} // namespace iris::skyobj
