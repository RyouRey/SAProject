// shadow.h - bagian murni bayangan cascade (tanpa game/GL): pemilihan sumber cahaya, matriks ortografis cahaya
// (pusat di-snap ke kisi texel: tepi bayangan tidak berkilau saat kamera bergerak), relasi antar cascade,
// jangkauan cascade, jadwal gambar ulang bergiliran.
#pragma once
#include "math/worldstate.h"
#include <stdint.h>

namespace iris::shadow {

constexpr int kMaxCascades = 3;

struct Mats
{
    float lightVP[16];     // dunia -> clip cahaya (kolom mayor)
    float shadowVP[16];    // dunia -> [0,1]^3 (uv peta, kedalaman)
    float center[3];       // pusat (sudah di-snap)
    float lx[3], ly[3], lz[3];
    float texelWorld;      // ukuran 1 texel di dunia (m)
};

struct Layout               // pengaturan jangkauan ([Shadows])
{
    int   cascades;         // 1..3
    float radius;           // Cascades=1: setengah sisi (m)
    float nearRadius;       // setengah sisi cascade terdekat (m)
    float ratio;            // cascade berikut = sebelumnya x ratio
    float depthRange;       // setengah rentang kedalaman minimal (m)
};

int   PickLight(const WorldState& w, bool allowMoon, float toLight[3]);    // 0 tidak ada, 1 matahari, 2 bulan
void  Matrices(const float center[3], const float toLight[3], float halfSize, float depthHalf, int res, Mats& o);
void  Transform(const float m[16], const float p[3], float out[3]);
// uv_k = uv_0 x skala + offset (orientasi cahaya sama), offset dijangkar di pusat cascade k
void  CascadeRelation(const Mats& m0, const Mats& mk, float scale[3], float off[3]);
float CascadeRadius(const Layout& l, int k);
float CascadeDepth(const Layout& l, int k);
// cascade yang digambar ulang frame ini (bit k): 0 selalu, tengah tiap 2 frame, jauh tiap 4 (bergiliran)
unsigned CascadeSchedule(uint64_t tick, int n, bool stagger, unsigned validMask);

} // namespace iris::shadow
