// world.h - keadaan dunia IrisDX per frame (thread game), seluruhnya dari data game:
//   game/clock   : jam -> arah matahari, tanggal -> fase bulan, waktu & jeda -> kebasahan, ombak, awan
//   game/weather : jenis cuaca lama / baru -> kejernihan udara & tutupan awan; hujan, angin, kabut, badai pasir, kilat, kamera menyelam
//   game/zones   : interior -> shader asli game; terowongan & zona tanpa hujan -> eksposur mata dan daerah kering
//   game/water   : laut / danau / kolam -> warna air; kekuatan ombak
//   game/entity  : cahaya tabrakan di bawah pemain -> mata menyesuaikan di tempat teduh
// Hasilnya blok DXFrame (besaran fisika x eksposur) dan warna bawaan game yang masih dipakai efek (kabut partikel, colorcycle).
#pragma once
#include "game/camera.h"
#include "platform/config.h"

namespace iris::dx {

// blok uniform DXFrame (std140, urutan = shader/dx.glsl)
struct FrameUBO
{
    float cam[4], key[4], keyE[4], skyE[4], groundE[4], wallC[4], wallL[4], wallQ[4];
    float sun[4], sunL[4], moon[4], airR[4], airM[4], wet[4], city[4], glow[4], misc[4], look[4], count[4];
    float zoneA[8][4], zoneB[8][4], pool[8][4];
};
static_assert(sizeof(FrameUBO) == (19 + 24) * 16, "DXFrame = 43 vec4");

struct LookSettings { float brightness, saturation, night, clouds, fog; };        // [Look]
extern LookSettings g_Look;
extern const cfg::Section kLookSection;

struct World
{
    bool  active;            // dunia luar, bukan interior, bukan night / infrared vision
    int   light;             // cahaya berbayangan: 0 tidak ada, 1 matahari, 2 bulan
    float toLight[3];
    float lamps;             // lampu kota menyala 0..1 (sel foto: menurut gelapnya langit)
    float pre;               // lux -> satuan layar (eksposur mata)
    float rain;              // hujan 0..1
};
const World& GetWorld();

bool WorldInit();                                                        // pertama di antara modul dx
void WorldFrame(const game::camera::View& v, FrameUBO& out);             // blok untuk kamera ini (key[3] diisi dx/render)
void WorldSetShadowsReplaced(bool on);                                   // bayangan game dinolkan selama bayangan IrisDX aktif
void WorldFeedLamps(int lampsNear, bool ownHeadlights);                  // dx/lights: lampu 2dfx di sekitar kamera, lampu depan pemain
void WorldLogSummary();

} // namespace iris::dx
