// water.h - data air game (CWaterLevel, libGTASA 2.10; thread game). Semua dari water.dat yang sudah dimuat game:
//   m_aQuads / m_aTriangles / m_aVertices : bidang air sejajar sumbu, tiap sudut punya tinggi, kekuatan ombak besar & kecil
//   tanda di water.dat: bit 1 = terlihat, bit 2 = kedalaman terbatas (kolam & air dangkal; game sendiri menganggap airnya
//   hanya sedalam 6 m)
//   ombak: CWeather::Wavyness, waktu CTimer - m_nWaterTimeOffset (sama dengan yang mengapungkan kapal)
//   di luar peta (|x| atau |y| > 3000) laut datar tinggi 0 dengan ombak besar 1, kecil 0 (CRenPar::SetOutSideWorldValues)
#pragma once
#include <stdint.h>

namespace iris::game::water {

// bidang air sejajar sumbu; urutan sudut: (x0,y0) (x1,y0) (x0,y1) (x1,y1)
struct Body
{
    float x0, y0, x1, y1;
    float z[4], big[4], small[4];                // tinggi (m), kekuatan ombak besar & kecil
    bool  limited;                               // kedalaman terbatas: kolam
    int   missing;                               // segitiga: sudut yang tidak ada + 1 (0 = persegi)
};

bool Init();                                     // false kalau simbol tidak ada
int  Read(Body* out, int max);                    // bidang yang terlihat (tanpa interior z > 900), + laut di luar peta
float    Wavyness();
uint32_t WaveMs();                               // milidetik ombak
bool     Seen();                                 // CGame::CanSeeWaterFromCurrArea

} // namespace iris::game::water
