// cloud.h - awan volumetrik, bagian murni (CLOUDS.md): bentuk awan per cuaca game, peta tutupan, geometri selubung Bumi,
// cahaya matahari di ketinggian awan. Tutupan awan sendiri = WorldState (math/physics), jadi awan yang terlihat selalu
// sama dengan yang meredupkan matahari & langit dunia.
#pragma once
#include <stdint.h>

namespace iris::cloud {

// Pesawat game kehilangan daya angkat mulai 800 m (CVehicle::HeightAboveCeiling), jadi lapisan awan berada di bawah itu supaya
// bisa ditembus. Ukuran mendatar, tebal & ekstingsi ikut diskalakan (SCALE), sehingga dari tanah tampak seperti awan sungguhan
// di ketinggian 1 / SCALE kalinya.
constexpr float SCALE = 10240.0f / 24576.0f;
constexpr float PERIOD = 10240.0f;          // m: pola tutupan berulang (6 x periode bentuk)
constexpr float SHAPE_PERIOD = PERIOD / 6.0f;       // m: noise bentuk 3D
constexpr float DETAIL_PERIOD = SHAPE_PERIOD / 8.0f;    // m: noise rincian 3D
constexpr float CIRRUS_ALT = 8500.0f;       // m
constexpr int   LEVELS = 16;                // lapisan volume cahaya

struct Shape
{
    float base;                             // m, dasar awan (titik kondensasi, diskalakan)
    float thick;                            // m, tebal lapisan
    float sigma;                            // 1/m, ekstingsi tetes air
    float strat;                            // 0 cumulus (terpisah, menggumpal) .. 1 stratus (lembaran rata)
    float cirrus;                           // kedalaman optik cirrus di bagian tertebal
};
Shape Weather(int type);                                    // eWeatherType game 0..22
Shape Blend(const Shape& a, const Shape& b, float t);

// tutupan C (bagian langit) -> ambang & lebar pada peta tutupan berdistribusi rata (dikalibrasi supaya bagian langit yang
// tertutup sama dengan C; lihat uji cloud)
void Coverage(float C, float strat, float* threshold, float* width);
// 1 / rata-rata transmisi langsung WorldState (1 - C)^1.5: matahari di celah awan = matahari cerah penuh
float DirectGain(float C);

// peta tutupan n x n RGBA8 (berulang): r tutupan berdistribusi rata 0..1, g tinggi puncak, b cirrus, a cadangan
void CoverageMap(uint8_t* rgba, int n);

// jarak dari ketinggian z0 (m) ke ketinggian z1 > z0 pada arah dengan sin elevasi s (Bumi bulat)
float ShellDistance(float z0, float z1, float s);
// iradiansi matahari (lux, rgb, tegak lurus) di ketinggian alt (m): udara di atasnya saja, horizon turun
void  SunAt(float alt, float sunElev, float haze, float E[3]);

} // namespace iris::cloud
