// shadow.h - bayangan dinamis matahari & bulan: peta kedalaman bertingkat (cascade) + PCF ([Shadows], SHADOW.md)
//   thread game (awal RenderScene utama, setelah game membuat daftar entitas terlihat; sebelum handler core/gbuffer
//   & core/hdr):
//     1. pilih cahaya (matahari, atau bulan di malam hari), matriks ortografis tiap cascade di sekitar kamera
//     2. per cascade (jauh dulu): pass mulai (FBO kedalaman + pass caster core/caster) -> entitas digambar ulang
//        lewat pipeline game sendiri (CRenderer::RenderOneNonRoad: skinning ped, kendaraan, daun berlubang otomatis
//        benar; shader Iris mengganti posisi layar dengan ccLightVP x WorldPos dan hanya menjalankan alpha test)
//        -> pass selesai (FBO & state game dikembalikan, peta di unit tekstur 13-15)
//     caster: entitas & LOD terlihat + bangunan & objek statis di luar layar yang bayangannya jatuh ke area cascade
//   thread render: blok CoreShadow (binding 8) & peta dummy ada sebelum draw pertama (semua shader dunia
//     mendeklarasikannya); render utama & pass cahaya deferred mengambil sampel peta (PCF).
//   contact shadow (kedalaman layar, core/gbuffer) ke arah cahaya yang sama.
//   sinar matahari volumetrik (god rays): tahap post core/hdr, setengah resolusi, udara di bayangan cascade tidak
//     menghamburkan cahaya matahari (godrays.fragment, koreksi <= 0 di resolve).
#pragma once
#include "math/shadow.h"
#include "platform/config.h"

namespace iris::shadow {

struct Settings                      // [Shadows]
{
    bool  enabled;
    int   resolution;                // sisi peta tiap cascade (texel)
    int   cascades;                  // 1..3
    float nearRadius, ratio;         // setengah sisi cascade dekat (m), kelipatan cascade berikut
    bool  stagger;                   // cascade jauh digambar bergiliran
    float radius;                    // Cascades=1: setengah sisi (m)
    float depthRange;                // setengah rentang kedalaman minimal (m)
    bool  moon;
    bool  offscreen;                 // bangunan & objek di luar layar ikut memberi bayangan
    int   maxCasters;                // per cascade
    float softness;                  // jari-jari PCF (texel)
    float strength;                  // 1 = fisika
    bool  contact;                   // contact shadow (kedalaman layar)
    bool  replaceGame;               // bayangan bawaan game (statis, tiang) dimatikan selama bayangan dinamis aktif
    bool  godRays;                   // sinar matahari volumetrik dari peta cascade (tahap post core/hdr)
    float rayStrength;               // 1 = hamburan udara fisika WorldState
};
extern Settings g_Shadow;
extern const cfg::Section kSection;

enum { UBO_BINDING = 8, MAP_UNIT0 = 13 };

// isi blok CoreShadow (std140, urutan = physics.glsl)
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

// sebelum core/gbuffer::Init & core/hdr::Init (urutan handler awal adegan) dan sebelum shader::Init (blok CoreShadow)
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
    int      light;                  // 0, 1 matahari, 2 bulan (frame terakhir di thread render, contact shadow)
    float    lightDir[3];
    unsigned lastCascades;           // bit cascade yang digambar frame terakhir (thread game)
    int      lastCasters[kMaxCascades];
    UBO      mirror;                 // isi UBO terakhir (CPU)
    unsigned raysTex; int raysW, raysH;
    bool     raysOn;                 // tahap post terakhir menghasilkan sinar
    float    rayRange;               // jangkauan udara (m) = setengah sisi cascade terjauh
};
void GetTestInfo(TestInfo* out);
void ResetForTest();

} // namespace iris::shadow
