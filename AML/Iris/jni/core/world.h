// world.h - WorldState: pusat besaran fisika dunia per frame.
//   thread game  : Update(potret game) tiap frame (event PROCESS_AFTER) -> Get()
//   thread render: AcquireRender() mengambil yang terbaru (triple buffer tanpa kunci); UBO "CoreWorld" diunggah
//                  lewat pass::AddSync.
// Turunannya: waktu game kontinu, model fisika (math/physics), kebasahan & genangan (waktu game), sel foto lampu
// kota, adaptasi exposure (waktu nyata, + koreksi dari layar lewat core/exposure).
#pragma once
#include "game/state.h"
#include "math/worldstate.h"
#include "platform/config.h"
#include <stdint.h>

namespace iris::world {

struct Settings                          // [World]
{
    float latitude, solarNoon;
    int   dayOfYear;                     // 0 = kalender game
    float minEV, maxEV, adaptSeconds;
    float moonPhaseOffset;
    float groundAlbedo;
    float lampOnLux, lampOffLux, lampAdaptLux;
    float aerosol;
};
extern Settings g_World;
extern const cfg::Section kSection;

// koreksi exposure dari luminans layar (diisi core/exposure); nullptr = tanpa koreksi
struct ScreenExposure
{
    bool  (*measured)(float* log2Lum, float* ageSeconds);
    float (*targetOffset)(float log2Lum, float incidentEV);
    float (*adapt)(float current, float target, float dtSeconds);
};
void SetScreenExposure(const ScreenExposure* se);
// warna cahaya langit (luminans 1) dari peta langit (core/skydome), menggantikan perkiraan math/physics; nullptr = perkiraan
void SetSkyColor(const float rgb[3]);
// bagian cahaya luar yang masih ada di tempat kamera (feature/water: 1 di atas air, turun menurut kedalaman): mata ikut menyesuaikan
void SetLightReach(float fraction);

enum { UBO_BINDING = 7 };

void Init();
void Update(const game::State& s);          // thread game
const WorldState& Get();                    // thread game
// untuk awan volumetrik: iluminansi tanpa awan (lux), angin game (CWeather::Wind), waktu game (ms, berhenti saat jeda)
struct Outdoor { float sunLux, skyLux, moonLux, wind; uint32_t gameMs; };
const Outdoor& Clear();                     // thread game
bool AcquireRender(WorldState& out, uint32_t* seq);   // thread render: true + out diisi kalau ada yang baru
const WorldState& Render();                 // thread render: isi UBO CoreWorld sekarang (sky[3] 0 = belum ada)
const char* GLSL();                         // blok uniform CoreWorld untuk shader
unsigned UBO();                             // buffer GL di konteks sekarang (0 = belum)
void RenderSync(bool newContext);           // pass::AddSync: unggah WorldState baru ke UBO

// ---- uji: waktu nyata palsu (detik); < 0 = jam monoton asli
void SetClockForTest(double seconds);

} // namespace iris::world
