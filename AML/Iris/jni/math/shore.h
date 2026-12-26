// shore.h - peta pantai di sekitar kamera (WATER.md), tanpa GL & tanpa game:
//   kedalaman dasar di kisi 2,5 m -> waktu tempuh ombak ke pantai (persamaan eikonal |grad T| = 1 / sqrt(g d), sapuan cepat):
//   garis T sama = puncak ombak yang datang. Membelok sejajar pantai & melambat di dangkal seperti ombak sungguhan.
#pragma once
#include <stdint.h>

namespace iris::shore {

constexpr int   N = 128;
constexpr float CELL = 2.5f, SPAN = CELL * N;
constexpr float T_NONE = 1.0e6f;
enum State : uint8_t { UNKNOWN, SEA, LAND, COVER };         // COVER: tanpa dasar terlihat dari permukaan, tetapi ada sesuatu di atasnya

struct Map
{
    int     ox, oy;                 // sel sudut kiri bawah (dunia / CELL)
    bool    valid;
    int     cursor;                 // urutan sel yang belum diketahui (dekat kamera dulu)
    int     phase;                  // 0 diam, 1..8 sapuan, 9 terbit, 10..20 isi peta
    bool    dirty;                  // ada sel baru sejak hitungan terakhir dimulai
    uint8_t st[N * N], land[N * N]; // land: 1 = daratan untuk ombak
    float   h[N * N];               // tinggi dasar terhadap permukaan air (m), + = di atas air
    float   t[N * N], tw[N * N];    // waktu tempuh terbit / yang sedang dihitung (dtk)
};

void  Reset(Map& m);
void  Recenter(Map& m, float x, float y);            // jendela mengikuti kamera; sel lama digeser, yang baru UNKNOWN
int   Next(Map& m, int* cell, int max);              // sel UNKNOWN berikutnya
void  CellPos(const Map& m, int cell, float* x, float* y);
void  Set(Map& m, int cell, State s, float h);
// satu langkah kecil per frame (21 langkah, masing-masing ~0,1 ms di PC). true = rgba selesai diisi, N x N x 4:
// kedalaman (m, - = di atas air), waktu tempuh (dtk, - = di darat), arah ke pantai xy x keterbukaan laut 0..1
bool  Step(Map& m, float* rgba);
void  Prime();                                       // siapkan urutan sel (sekali, saat mulai)
inline float Speed(float depth) { return __builtin_sqrtf(9.81f * (depth > 0.12f ? depth : 0.12f)); }

} // namespace iris::shore
