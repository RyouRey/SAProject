// shadow.h - bayangan matahari & bulan: peta kedalaman tiga tingkat di sekitar kamera ([Shadows])
//   thread game (awal RenderScene utama, sesudah game membuat daftar entitas terlihat, sebelum dunia digambar):
//     1. cahaya frame ini dari dx/world, matriks ortografis tiap tingkat
//     2. per tingkat (jauh dulu): pass mulai (FBO kedalaman + core/caster) -> entitas digambar ulang lewat pipeline game sendiri
//        (RenderOneNonRoad: rangka orang, kendaraan, daun berlubang otomatis benar) -> pass selesai, peta di unit tekstur 13-15
//     yang memberi bayangan: entitas & LOD terlihat + bangunan & objek di luar layar yang bayangannya jatuh ke daerah itu
//   thread render: blok CoreShadow (binding 8) & peta kosong ada sebelum draw pertama. Hanya pass cahaya yang membacanya: 1 - 4 sampel, sekali per piksel layar.
#pragma once
#include "math/shadow.h"
#include "platform/config.h"

namespace iris::shadow {

struct Settings                      // [Shadows]
{
    bool  enabled;
    int   resolution;                // sisi peta tiap tingkat (texel)
    int   cascades;                  // 1..3
    float nearRadius, ratio;         // setengah sisi tingkat dekat (m), kelipatan tingkat berikut
    bool  stagger;                   // tingkat jauh digambar bergiliran
    bool  moon;
    bool  offscreen;                 // bangunan & objek di luar layar ikut memberi bayangan
    int   maxCasters;                // per tingkat
    bool  soft;                      // tepi dekat 4 sampel
    float strength;
};
extern Settings g_Shadow;
extern const cfg::Section kSection;

enum { UBO_BINDING = 8, MAP_UNIT0 = 13 };

// isi blok CoreShadow (std140, urutan = shader/shadow.glsl)
struct UBO
{
    float shadowVP[16];              // dunia -> [0,1]^3 cascade 0
    float params[4];                 // x cadangan, y terima, z texel cascade 0 (m), w kekuatan
    float params2[4];                // x awal transisi tepi, y m per satuan kedalaman cascade 0, z cadangan, w jari-jari PCF (texel)
    float light[4];                  // xyz arah ke cahaya, w 1 matahari / 2 bulan
    float cScale[kMaxCascades][4];   // xyz relasi ke cascade 0, w geser normal (m)
    float cOff[kMaxCascades][4];     // xyz offset, w bias kedalaman (satuan peta cascade k)
    float info[4];                   // x jumlah cascade, yzw cadangan
};
static_assert(sizeof(UBO) == 224, "CoreShadow std140 = 14 vec4");

Layout CurrentLayout();              // dari g_Shadow

// sebelum dx/render (urutan handler awal adegan) dan sebelum shader::Init (blok CoreShadow)
bool Init();
void RenderSync(bool newContext);    // pass::AddSync: UBO & peta dummy sebelum draw pertama
bool MapsActive();                   // thread game: peta digambar frame terakhir
void LogSummary();

// ---- uji
struct TestInfo
{
    unsigned ubo, tex[kMaxCascades];
    int      res, n;
    bool     receiving;              // render utama memakai peta
    unsigned lastCascades;           // bit cascade yang digambar frame terakhir (thread game)
    int      lastCasters[kMaxCascades];
    UBO      mirror;                 // isi UBO terakhir (CPU)
};
void GetTestInfo(TestInfo* out);
void ResetForTest();

} // namespace iris::shadow
