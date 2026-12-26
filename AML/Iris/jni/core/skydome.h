// skydome.h - langit menurut arah untuk semua pemakai (SKY.md):
//   thread game  : sesudah WorldState (PROCESS_AFTER) math/atmo dicicil beberapa satuan per frame; lompatan waktu/cuaca
//                  dihitung sekaligus, selain itu peta baru dicampur bertahap (tanpa loncatan saat senja). Hasil: warna cahaya langit untuk WorldState, rata-rata untuk timecyc, peta untuk GL
//   thread render: tekstur RGBA16F (unit 12) + blok CoreSky (binding 15) selalu ada sebelum draw pertama
// Dipakai shader: kubah langit (feature/skyobj), udara & kabut jauh, pantulan lingkungan, cahaya langit dinding.
#pragma once
#include "math/atmo.h"

namespace iris::skydome {

enum { UBO_BINDING = 15, MAP_UNIT = 12 };

struct UBO                              // blok CoreSky (std140, urutan = physics.glsl)
{
    float p[4];                         // x 1 = peta fisika, y bobot langit Iris (1 - nilai asli game), z tutupan awan, w bagian kabut
    float wallC[4];                     // rgb suku tetap dinding, w sumbu x
    float wallL[4];                     // rgb suku cos, w sumbu y
    float wallQ[4];                     // rgb suku cos^2, w iluminansi langit cerah (pre-exposed)
};

void Init();                            // sesudah world::Init, sebelum shader::Init
bool DomeOn();                          // kubah Iris digambar (feature/skyobj)
void SetDome(bool on);                  // feature/skyobj: kubah Iris digambar -> kabut jauh menuju peta langit (0 = warna kabut game)
const atmo::Mean& Average();            // thread game: rata-rata langit yang tampil, termasuk tutupan awan
// feature/cloud: awan volumetrik tampil. gain = matahari cerah / rata-rata WorldState (celah awan); 1 = tanpa awan volumetrik
void SetCloudGain(float gain);
float CloudGain();
const atmo::Map& Shown();               // thread game: peta yang sedang tampil (serial 0 = belum ada)
void Update();                          // thread game, sesudah world::Update
void RenderSync(bool newContext);       // pass::AddSync
void LogSummary();

// ---- uji
struct TestInfo { unsigned tex, ubo, uploads, maps, jumps; UBO mirror; };
void GetTestInfo(TestInfo* out);
void ResetForTest();

} // namespace iris::skydome
