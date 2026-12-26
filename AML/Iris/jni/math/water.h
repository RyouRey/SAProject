// water.h - geometri & gelombang air (WATER.md), tanpa GL & tanpa game
#pragma once
#include <stdint.h>

namespace iris::water {

// bidang air sejajar sumbu; urutan sudut: (x0,y0) (x1,y0) (x0,y1) (x1,y1)
struct Body
{
    float x0, y0, x1, y1;
    float z[4], big[4], small[4];    // tinggi (m), kekuatan ombak besar & kecil
    bool  limited;                   // kedalaman terbatas: kolam
    int   missing;                   // segitiga: sudut yang tidak ada + 1 (0 = persegi)
};
// potongan yang digambar (blok uniform std140 shader water_surface: 5 vec4)
struct Piece
{
    float rect[4], z[4], big[4], small[4];
    float misc[4];                   // x 1 = terbatas, yzw: digambar kalau y X + z Y + w >= 0 (segitiga)
};
struct View { float pos[3], sr[3], up[3], at[3], vw[2], farZ; };

constexpr float WAVE_RANGE = 96.0f;  // m: ombak digambar sampai sini, memudar di seperempat terakhir (game: 48)
constexpr int   GRID = 96;           // sel 2 m sejajar kisi game, dari titik asal Origin

// titik asal kisi ombak (genap, seperti kisi game)
void Origin(const float cam[3], int o[2]);
// bidang yang terlihat dipotong: detail[] di dalam kisi ombak, flat[] sisanya. Mengembalikan jumlah lewat *nd, *nf
void Split(const Body* b, int n, const View& v, Piece* detail, int maxD, int* nd, Piece* flat, int maxF, int* nf);

// CWaterLevel::CalculateWavesOnlyForCoordinate: tambahan tinggi di titik kisi genap (acuan uji & shader water_surface)
float WaveHeight(int x, int y, float big, float small, float wavyness, uint32_t ms);
void  WavePhase(uint32_t ms, float out[3]);

// muka air tepat di kamera: bidang yang memuat xy-nya dan tidak jauh di bawahnya (yang terendah kalau bertumpuk), dengan ombak
// seperti yang digambar water_surface (segitiga kisi 2 m)
struct Level
{
    float h, gx, gy;                 // tinggi (m) di kamera & kemiringannya
    float mean;                      // tinggi tanpa ombak
    float kind;                      // 1 + keterbukaan laut (0..1), 3 = kolam (= w water_surface)
};
bool LevelAt(const Body* b, int n, const float cam[3], float wavyness, uint32_t ms, Level* out);

// peta kemiringan riak (berulang), n x n x 4: xy kemiringan, z kuadratnya, w tinggi (satuan petak). Rata-rata kuadrat = 1.
// Gelombang merambat ke +x, tersebar cos^2; ragam sama besar tiap oktaf (2 .. n/8 gelombang per petak).
void  SlopeMap(float* rgba, int n);
// tekstur busa berulang, n x n x 4: x renda (0..1 merata: ambang 1 - c menutup tepat bagian c luasnya; tinggi = dinding sel yang
// bertahan paling lama), y tebal gelembung 0..1, zw dua derau halus -1..1
void  LaceMap(float* rgba, int n);
// serapan cahaya hijau per meter (yang paling jauh di laut & danau; sama dengan WATER_K_* iris_config.glsl) menurut Level::kind
inline float Extinction(float kind) { return kind > 2.5f ? 0.048f : 0.520f + (0.150f - 0.520f) * (kind < 1.0f ? 0.0f : kind > 2.0f ? 1.0f : kind - 1.0f); }
// rata-rata kuadrat kemiringan laut bersih menurut angin di 12,5 m (Cox & Munk 1954)
inline float SlopeVariance(float windMs) { return 0.003f + 0.00512f * windMs; }

// riak untuk kaustik: jumlah gelombang sinus yang berulang tiap RIPPLE_TILE meter, masing-masing dengan kecepatan aslinya
// (dispersi air dalam: w^2 = g k + sigma/rho k^3), jadi polanya berubah bentuk, bukan hanya bergeser. Rata-rata kuadrat kemiringan = 1.
constexpr int   RIPPLE_WAVES = 40;
constexpr float RIPPLE_TILE = 4.0f;
struct RippleWave { int kx, ky; float amp, phase; double omega; };      // kx, ky gelombang per petak; amp kemiringan puncak; omega rad/s
void RippleWaves(RippleWave* w);
// n x 4 untuk shader water_ripple pada waktu t (detik): kx, ky, amp / |k|, fase 0..2 pi
void RipplePhases(const RippleWave* w, double t, float* out);
void RippleDrift(float v[2]);        // kecepatan rambat rata-rata (m/s)

// tetes hujan di permukaan air: tiap tetes melepas paket gelombang kapiler-gravitasi. Paketnya menjauh dengan kecepatan grup terkecil
// (0,18 m/s; semua energi menumpuk di sana), puncaknya dengan kecepatan fase 0,26 m/s, panjang gelombang 4,2 cm. Umur 1 detik.
constexpr float RAIN_TILE = 2.0f, RAIN_LIFE = 1.0f, RAIN_K = 150.0f, RAIN_CG = 0.18f, RAIN_CP = 0.26f;
constexpr int   RAIN_DROPS = 220;                    // tetes besar hidup bersamaan di satu petak saat hujan penuh
inline float RainWidth(float age) { return 0.010f + 0.018f * age; }                            // lebar paket (m), melebar oleh dispersi
// kemiringan ke arah luar di jarak r (m) pada umur age (dtk), amplitudo 1 (= shader water_rain)
float RainSlope(float r, float age);
// amplitudo supaya petak penuh punya rata-rata kuadrat kemiringan mss
float RainAmplitude(float mss);

} // namespace iris::water
