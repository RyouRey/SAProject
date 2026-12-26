// surf.h - ombak & busa pantai (WATER.md): bagian dari feature/water, thread game
//   dasar laut di sekitar kamera dari model tabrakan game (game/ground), sedikit tiap frame -> math/shore (waktu tempuh ombak)
#pragma once
#include "math/shore.h"
#include "math/water.h"

namespace iris::water::surf {

struct Map { float px[iris::shore::N * iris::shore::N * 4]; float x, y, level; unsigned serial; };      // xy sudut jendela (m), tinggi muka air

bool Init();                                                     // false: tinggi dasar tidak terbaca
void Tick(const float cam[3], const Body* b, int n);             // satu kali per adegan utama
const Map* Latest();                                             // peta terbit terakhir (isinya tetap selama >= 2 terbitan), nullptr = belum ada
struct Info { unsigned queries, published; int known; };
void GetInfo(Info* o);
void ResetForTest();

} // namespace iris::water::surf
