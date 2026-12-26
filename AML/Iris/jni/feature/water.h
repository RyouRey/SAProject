// water.h - kedalaman & refraksi air ([Water], WATER.md)
//   Data        : bidang air CWaterLevel (tinggi, ombak, kedalaman terbatas), CWeather::Wavyness & Wind, WorldState.
//   thread game : awal RenderScene utama: bidang yang terlihat dipotong (math/water) -> pass permukaan; sebelum
//                 CWaterLevel::RenderWater: tanda lapisan (core/gbuffer MarkLayers). Air game sendiri tidak menggambar warna.
//   thread render: permukaan -> buffer setengah resolusi (tinggi, kemiringan ombak, jenis); tahap HDR pertama (sesudah cahaya
//                 deferred): dasar terbiaskan, serapan menurut kedalaman, pantulan, riak dari angin
//   menyelam    : kamera di bawah muka air (CWeather::UnderWaterness + bidang & ombak CWaterLevel): water_under menyusun seluruh layar
//                 (warna laut, berkas matahari, permukaan dari bawah). Lensa setengah terendam: dibagi di garis air.
//   Air game (forward) tetap dipakai di cermin & pantulan lingkungan, di interior, dan kalau G-buffer tidak ada.
#pragma once
#include "core/gbuffer.h"
#include "platform/config.h"

namespace iris::water {

struct Settings                      // [Water]
{
    bool  enabled;
    float clarity;                   // pengali jarak pandang di dalam air
    float refraction;                // kekuatan pembiasan 0..1
    float ripples;                   // pengali kemiringan riak
    float caustics;                  // kekuatan pola cahaya di dasar (1 = fisika)
    float rain;                      // riak tetes hujan (1 = menurut hujan game, 0 = mati)
    float surf;                      // ombak & busa pantai (1 = menurut data game, 0 = mati)
    float shafts;                    // berkas matahari di dalam air (1 = fisika, bawaan sedikit ditonjolkan, 0 = merata)
};
extern Settings g_Water;
extern const cfg::Section kSection;

bool Init();                         // sebelum gbuffer::Init & hdr::Init (pass permukaan sebelum RT dunia terpasang)
void AddStages();                    // tahap HDR pertama: sebelum shadow::AddStages dkk.
void LogSummary();

// ---- uji
struct TestInfo { bool active, ready, on; int w, h, detail, flat; unsigned surfaces, composed; unsigned surf, slope, caustic; int lens; };
void GetTestInfo(TestInfo* out);
struct TestTargets { unsigned sceneFbo, rtTex, layerTex; int w, h; };
bool ComposeForTest(const gbuffer::FrameDepth& fd, const TestTargets& t);
void SetNoDiveForTest(bool on);       // seolah driver menolak program menyelam
void ResetForTest();

} // namespace iris::water
