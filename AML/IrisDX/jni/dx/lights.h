// lights.h - lampu dari game ([Lights]): lampu jalan & rumah, api, ledakan, kilatan senjata, lampu kendaraan, lampu lalu lintas, sorot
// heli. Dipilih maks 32 per frame yang paling terang di sekitar kamera, lalu dibagi per petak layar (math/light) untuk light.fragment.
//   sumber (data game, tanpa daftar per model):
//     - CPointLights::AddLight (game/lights): kelas dari fungsi pemanggil; yang ditolak game (jauh / daftar penuh) tetap dipakai
//       sampai MaxDistance
//     - lampu kendaraan (game/vehicle): depan, belakang & rem, mundur; lampu lalu lintas (game/traffic); sorot besar (game/searchlight)
//     - sel foto: lampu & jendela kota menyala menurut gelapnya langit IrisDX, bukan jam 20:00 - 07:00
#pragma once
#include "math/light.h"
#include "platform/config.h"

namespace iris::dx {

struct LightSettings                 // [Lights]
{
    bool  enabled;
    int   maxLights;
    float maxDistance, strength;
    bool  headlights, rearLights, reverseLights, searchlights, trafficLights, photocell;
    float headlightCd;
};
extern LightSettings g_Lights;
extern const cfg::Section kLightsSection;

enum { LIGHTS_BINDING = 11 };

bool LightsInit();                   // sesudah shadow::Init, sebelum dx/render & shader::Init
void LightsRenderSync(bool newContext);
void LightsLogSummary();

} // namespace iris::dx
