// ao.h - GTAO: oklusi cahaya tidak langsung dari kedalaman layar frame ini ([AO], AO.md)
//   thread render, tepat setelah core/gbuffer menyalin kedalaman dunia (OnDepth):
//     1. gtao.fragment        : horizon per irisan (ground-truth AO, Jimenez 2016) di resolusi 1/Resolution
//     2. gtao_filter.fragment : penghalus 3x3 peka kedalaman + riwayat terreproyeksi (filter temporal)
//   pass cahaya deferred (AddInput): peta frame ini -> cahaya langit/tanah & pantulan lingkungan x min(oklusi lama,
//   pantulan berulang(AO)). Matahari/bulan & lampu tidak diredam. Hanya di luar ruangan (jalur fisika).
#pragma once
#include "platform/config.h"

namespace iris::ao {

struct Settings                      // [AO]
{
    bool  enabled;
    float radius;                    // jari-jari dunia (m)
    int   directions;                // irisan per piksel (1..4)
    int   steps;                     // langkah per sisi irisan (1..8)
    int   resolution;                // 1 = penuh, 2 = setengah
    float strength;                  // pangkat hasil (1 = fisika)
    float temporal;                  // bobot riwayat (0 = tanpa filter temporal)
    float maxPixels;                 // batas jari-jari layar (texel AO)
    float fadeStart, fadeEnd;        // AO memudar ke 1 di jarak ini (m)
};
extern Settings g_AO;
extern const cfg::Section kSection;

bool Init();
void LogSummary();

// ---- uji
struct TestInfo { unsigned map; int w, h; unsigned seq; bool history; };
bool LastMap(TestInfo* out);
void ResetForTest();

} // namespace iris::ao
