// light.h - lampu titik & sorot fisika dari lampu game ([PointLights], [Lights], POINTLIGHTS.md)
//   sumber (data game, tanpa daftar per model):
//     - CPointLights::AddLight (game/lights): kelas dari fungsi pemanggil (rentang fungsi game, #1), pemilik 2dfx
//       & ukuran corona (ProcessLightsForEntity), lampu yang ditolak game (jauh/daftar penuh) tetap dipakai sampai
//       MaxLightDistance. Jenis 0 = bola, jenis 1 = sorot ke arah game.
//     - lampu kendaraan (game/vehicle): lampu depan low beam / kereta, lampu belakang & rem, lampu mundur
//     - lampu lalu lintas (game/traffic, #5): status dari LightForCars*_Visual + FindTrafficLightType, tiap kepala
//       lampu yang menyala = sorot mendatar
//     - lampu sorot besar (game/searchlight): heli polisi & skrip
//     - sel foto (#3, [Lights] Photocell): lampu 2dfx & jendela bangunan menyala menurut cahaya WorldState
//   thread game (awal RenderScene utama, setelah bayangan matahari): calon -> fisika (math/light) -> pilih maks 32
//     -> peta bayangan kubus untuk lampu terpenting (6 muka lewat core/caster, caster di bola jangkauan; tiang lampu
//     dari data game (#2) tidak membayangi lampunya; peta dipakai ulang selama lampu & semua caster diam)
//     -> UBO CoreLights (binding 11), cube map array kedalaman (unit 11).
//   Lampu yang dihitung shader dilewati GenerateLightsAffectingObject (lampu arah tambahan verteks game).
#pragma once
#include "math/light.h"
#include "platform/config.h"

namespace iris::light {

struct Settings                      // [PointLights]
{
    bool  enabled;
    int   maxLights;
    float maxDistance, edgeLux, minLux;
    float mult[CLASS_COUNT];
    bool  shadows;
    int   shadowLights, shadowRes;
    float shadowRange, sizeFromCorona;
    bool  headlights; float headlightCd, headlightKelvin, headlightRadius;
    bool  rearLights; float tailLightCd, brakeLightCd, rearLightRadius;
    bool  reverseLights; float reverseLightCd, reverseLightKelvin;
    bool  searchlights; float heliLumen, scriptLumen, searchlightKelvin, searchlightRadius, trainCd, trainAngle;
    bool  trafficLights; float trafficCd;
    float shadowContrast;
    bool  shadowReuse;
    bool  photocell;                 // [Lights] Photocell
};
extern Settings g_PL;
extern const cfg::Section kSection;           // [PointLights]
extern const cfg::Section kLightsSection;     // [Lights]

enum { UBO_BINDING = 11, SHADOW_UNIT = 11 };

bool Init();                         // setelah shadow::Init (urutan handler awal adegan), sebelum gbuffer & shader::Init
void RenderSync(bool newContext);    // UBO (jumlah 0) & cube array dummy sebelum draw pertama
void LogSummary();

// ---- uji
struct TestInfo
{
    int      n, shadowed;
    Light    last[kMaxLights];
    int      layer[kMaxLights];
    uint32_t handled;
    unsigned ubo, cube, faces, reused, sigReused, dim;
    UBO      mirror;
    float    photocell;
};
void GetTestInfo(TestInfo* out);
void ResetForTest();

} // namespace iris::light
