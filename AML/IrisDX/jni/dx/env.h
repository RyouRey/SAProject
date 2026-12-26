// env.h - keadaan dunia IrisDX per frame (thread game): jam, cuaca, kebasahan, cahaya utama -> blok warna (dx/look), dan warna bawaan
// game yang masih dipakai efek (kabut partikel, colorcycle) disamakan supaya tidak dobel.
#pragma once
#include "dx/look.h"
#include "game/camera.h"
#include "game/state.h"
#include "platform/config.h"

namespace iris::dx {

struct EnvSettings { bool timecyc; LookSet look; };
extern EnvSettings g_Env;
extern const cfg::Section kLookSection;        // [Look]

struct Env
{
    bool   active;           // dunia luar, bukan interior, bukan night / infrared vision
    int    light;            // cahaya berbayangan: 0 tidak ada, 1 matahari, 2 bulan
    float  toLight[3];
    float  night;            // 0 siang .. 1 malam
    float  lamps;            // lampu kota menyala 0..1
    float  lampLux;          // lux -> satuan layar (malam lampu terlihat kuat, siang hampir tidak)
    float  rain;
};
const Env& GetEnv();

bool EnvInit();
void EnvUpdate(const game::State& s);                                    // sekali per frame, sesudah CGame::Process
void EnvFrame(const game::camera::View& v, FrameUBO& out);               // blok warna untuk kamera ini
void EnvSetShadowsReplaced(bool on);                                     // bayangan game dinolkan selama bayangan IrisDX aktif
void EnvLogSummary();

} // namespace iris::dx
