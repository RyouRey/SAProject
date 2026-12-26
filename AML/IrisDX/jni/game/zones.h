// zones.h - zona atribut cull.ipl (CCullZones): daerah tanpa hujan (NoRain) & terowongan dari data peta game.
//   CCullZones::aAttributeZones (flag 0x8 = NoRain) & aTunnelAttributeZones (0x800 terowongan, 0x80 peralihan
//   terowongan: luar ikut digambar), tiap zona CAttributeZone 18 byte: CZoneDef (sudut xy, vektor 1 xy, vektor 2 xy,
//   z bawah, z atas; int16) + flag int16 (zonecull.h decomp, ukuran array dari tabel simbol libGTASA 2.10).
//   Titik di dalam zona = uji CZoneDef::IsPointWithin game (proyeksi ke kedua vektor, z di antara batas).
//   Flags: zona tempat kamera & pemain sekarang (CurrentFlags_Camera / _Player). Area: interior (CGame::currArea, 0 = luar).
#pragma once
#include <stdint.h>

namespace iris::game::zones {

enum : uint16_t { NORAIN = 0x8, TUNNEL_TRANSITION = 0x80, TUNNEL = 0x800, INTUNNELNESS = 0x2000 };

struct Zone
{
    float    corner[2], v1[2], v2[2];
    float    minZ, maxZ;
    uint16_t flags;
    bool     tunnelList;             // dari aTunnelAttributeZones
};

bool Init();                         // false kalau array zona tidak ada
int  Count();                        // zona atribut + terowongan yang terbaca
bool IsPointWithin(const Zone& z, const float p[3]);
// zona dengan flag (mask) yang kotak batasnya dalam radius dari titik xy, terdekat dulu; hasil = jumlah
int  Near(const float p[3], float radius, uint16_t mask, Zone* out, int maxOut);
bool Read(int i, Zone* out);         // 0..Count()-1: atribut dulu, lalu terowongan

struct Flags { uint32_t camera, player; };
Flags Current();                     // zona kamera & pemain sekarang (0 = tidak ada / tidak terbaca)
int   Area();                        // CGame::currArea: 0 = luar, > 0 = interior

} // namespace iris::game::zones
