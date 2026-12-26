// caustic.h - pola cahaya di dasar air (WATER.md): bagian dari feature/water
//   thread game : fase gelombang riak menurut waktu game
//   thread render: kemiringan riak (96^2) -> jaring cahaya terbias di 4 kedalaman -> peta 256^2 berulang dengan mip
#pragma once
#include "math/water.h"
#include "platform/gl.h"

namespace iris::water::caustic {

constexpr int   GRID_N = 96, GRID_M = 14, MAP = 256;
// geseran cahaya di dasar per satuan kemiringan (petak) untuk ke-4 kanal; rasio 2,5
constexpr float SHIFT[4] = { 0.0025f, 0.00625f, 0.015625f, 0.0390625f };

struct Phases { bool on; float w[RIPPLE_WAVES * 4]; };

void Init();
void Fill(Phases& p, double seconds);                    // thread game
bool Render(unsigned contextSerial, const Phases& p);     // thread render, keadaan GL dijaga pemanggil; false = peta tidak ada
// peta dinamis frame ini = larik 2D: lapis 0 kaustik, lapis 1 riak hujan (feature/water/rain). Mip dibuat sekali sesudah keduanya
bool   Ready(unsigned contextSerial);                     // siapkan larik & program; false = tidak ada
GLuint LayerFbo(int layer);
void   Finish();                                          // mip
GLuint Texture();                                         // 0 = tidak ada

// ---- uji
void ResetForTest();
GLuint SlopeTexForTest();

} // namespace iris::water::caustic
