// searchlight.h - lampu sorot besar game (thread game):
//   heli polisi: CHeli::HeliSearchLights[4] (0x4C per lampu: sumber 0x00, sasaran 0x0C, jari-jari berkas di 100 m
//                0x18, kecerahan 0x1C, id 0x20), jumlah CHeli::NumberOfSearchLights
//   skrip      : CTheScripts::ScriptSearchLightArray[8] (0x98: dipakai 0x00, sumber 0x08 (lokal terhadap entitas
//                sumber 0x48 / bola lampu 0x68 kalau ada), sasaran 0x14, jari-jari di 100 m 0x20, jari-jari sumber
//                0x24, rumah lampu 0x60), id = 534 + indeks
//   CHeli::SearchLightCone (sesudah adegan: berkas di udara, corona, genangan tekstur aditif di tanah): genangan
//                dilewati untuk lampu yang dihitung IrisDX frame ini.
#pragma once
#include <stdint.h>

namespace iris::game::searchlight {

struct Light
{
    int32_t     id;
    bool        heli;
    float       src[3], tgt[3];
    float       radius100;           // jari-jari berkas di 100 m (m)
    float       bright;              // heli: kecerahan game 0..1; skrip: 1
    float       srcRadius;           // skrip: jari-jari sumber (m); heli: 0
    const void* ignore;              // skrip: bola lampu / rumah lampu (tidak membayangi berkasnya)
};

bool Install();                      // false kalau array / SearchLightCone tidak ada
bool Any();                          // ada lampu sorot aktif
int  Gather(Light* out, int max);
void KeepGroundOff(const int32_t* ids, int n);   // genangan tekstur game lampu ini dilewati frame ini

// ---- uji
bool TestConeGround(int32_t id);     // true = genangan digambar
void ResetForTest();

} // namespace iris::game::searchlight
