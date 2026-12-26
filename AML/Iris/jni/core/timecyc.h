// timecyc.h - timecyc & colorcycle buatan: nilai CTimeCycle (langit, matahari, ambient, cahaya arah, kabut, awan,
// air, bayangan game, corona) dihitung tiap frame dari WorldState lewat math/sky, menimpa hasil
// CalcColoursForPoint. Nilai asli game tetap dipakai sesuai bobotnya di interior, extra colour (misi), terowongan,
// dan vision FX (cahaya di sana belum dimodelkan); bawah air hanya kalau feature/water tidak menyusunnya. Colorcycle selalu netral.
#pragma once
#include "platform/config.h"

namespace iris::timecyc {

struct Settings                          // [Timecyc]
{
    bool  sunPosition;                   // posisi matahari & arah cahaya fisika untuk game (sprite, bayangan ped)
    float evComp;                        // kompensasi exposure kamera (EV), sama dengan shader
    int   tonemap;                       // 0 potong, 1 netral, 2 ACES, 3 Khronos PBR Neutral
    float edgeFog;                       // awal pita kabut tepi jarak pandang (pecahan far clip) saat udara jernih
    bool  logHourly;                     // satu baris log per jam game (maks 48)
};
extern Settings g_Timecyc;
extern const cfg::Section kSection;

bool Init();                             // pasang hook game/timecyc

// ---- diatur fitur lain
void SetGameShadowsReplaced(bool on);    // bayangan dinamis Iris aktif -> bayangan game (statis, tiang) 0
void SetUnderwaterReplaced(bool on);     // feature/water menyusun pandangan di dalam air sendiri -> nilai asli game tidak dipakai di sana
void SetWeightForTest(float w);          // uji: < 0 = asli
float FogWeight();                       // 1 - bobot nilai asli game (terowongan, misi): langit & kabut Iris
void SetVolumetricClouds(bool on);        // sprite awan game (awan rendah & gumpalan 160-190 m) tidak digambar
void SetPhysicalSun(bool on);            // matahari fisika Iris digambar -> corona & inti matahari game 0

void LogSummary();

} // namespace iris::timecyc
