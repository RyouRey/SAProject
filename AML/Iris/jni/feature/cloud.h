// cloud.h - awan volumetrik ([Clouds], CLOUDS.md)
//   Data     : tutupan awan, cuaca (jenis awan), matahari/bulan, kabut & exposure dari WorldState; angin dari CWeather::Wind.
//   thread game : awal RenderScene utama (sebelum G-buffer): jadwal frame ini (irisan noise, lapisan volume cahaya, petak
//                 peta awan) + isi blok CoreClouds -> satu pass RenderQueue
//   thread render: noise 3D (sekali), volume cahaya 256 x 256 x 16, peta awan W x W/4 menurut arah: 64 petak dicicil,
//                 dicampur dengan peta sebelumnya; tampil = campuran dua peta terakhir (unit 8 & 9), peta bayangan
//                 awan 1024 x 1024 (10 m per titik, unit 10): satu petak per frame
//                 Kamera dekat / di dalam / di atas lapisan awan: sinar per piksel layar di tahap HDR (kedalaman dunia,
//                 1/4 x 1/4 resolusi + riwayat), jadi awan bisa ditembus & menutupi benda di belakangnya
//   Dipakai  : kubah langit, tepi jarak pandang, pantulan (physDome), bayangan awan di tanah (physCloudShadow), transmisi
//              ke matahari/bulan/bintang. Sprite awan game tidak digambar (timecyc).
#pragma once
#include "core/gbuffer.h"
#include "platform/config.h"

namespace iris::cloud {

struct Settings                      // [Clouds]
{
    bool  enabled;
    int   quality;                   // 1..3: lebar peta 1024 / 2048 / 3072
    int   updateFrames;              // frame per peta penuh
    float density;                   // pengali ekstingsi
    float detail;                    // kikisan rincian 0..1
    float wind;                      // m/s di ketinggian awan (angin sedang)
    float cirrus;                    // pengali cirrus
    bool  nearOn;                    // tembus awan (per piksel di dekat lapisan)
    bool  shadows;                   // bayangan awan di tanah
};
extern Settings g_Clouds;
extern const cfg::Section kSection;

enum { UBO_BINDING = 16, MAP_UNIT = 8, SHADOW_UNIT = 10, TILES = 64 };

struct UBO                           // blok CoreClouds (std140, urutan = physics.glsl)
{
    float cam[4], mix[4], a[4], b[4], light[4], wind[4];
};

bool Init();                         // sesudah skydome::Init, sebelum gbuffer::Init & shader::Init
void AddStages();                    // tahap HDR awan per piksel: sesudah skyobj::Init (optik matahari), sebelum ssr & post
void LogSummary();

// ---- uji
struct TestInfo { bool active, ready, failed; int width, height; unsigned maps, tiles, slices, near; float nearWeight; float weight; unsigned tex[3], vol, shadow, shadowTiles, noise[2]; UBO mirror; };
void GetTestInfo(TestInfo* out);
void SetDirectForTest(bool on);      // petak digambar langsung ke peta (jalur cadangan driver)
void NearForTest(const gbuffer::FrameDepth& fd, unsigned layerTex, unsigned sceneFbo, int w, int h);   // tahap per piksel langsung
void ResetForTest();

} // namespace iris::cloud
