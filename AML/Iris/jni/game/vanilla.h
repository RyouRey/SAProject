// vanilla.h - teks shader asli game untuk satu kombinasi flag, dibangun ulang dari data game: bit flag RQShader +
// kemampuan perangkat yang dibaca game sendiri (RQCaps, OS_SystemChip, GetMobileEffectSetting, RQMaxBones) +
// perubahan JPatch dari JPatch.ini. Tidak bergantung pada teks di memori yang bisa diubah mod lain.
#pragma once
#include "platform/util.h"
#include <stdint.h>

namespace iris::game::vanilla {

struct Caps
{
    bool noFog    = false;   // RQCaps+0x8 : tanpa kabut & specular per piksel
    bool specAlt  = false;   // RQCaps+0xd : pangkat specular 9/5 (bukan 10/4)
    bool noBias   = false;   // RQCaps+0xe : texture2D tanpa bias
    int  chip     = 0;       // OS_SystemChip() (0xd = varian alpha test diffuseColor)
    int  effect   = 0;       // GetMobileEffectSetting() (3 = lampu balik)
    int  maxBones = 64;      // RQMaxBones
    bool jpNoBias = false;   // JPatch NoShaderTextureBias: bias texture2D diganti spasi
    bool jpFogWall = false;  // JPatch FixFogWall: batas kabut 0.90 -> 1.00
    bool jpPedSpec = false;  // JPatch FixPedSpecInShaders: specular ped/skinned tidak dibangun
};

// baca kemampuan dari game + perubahan mod lain yang terbaca di libGTASA. false kalau simbol inti tidak ada (nilai bawaan dipakai).
bool ReadCaps(Caps* c);

void BuildVS(uint32_t flags, const Caps& c, SB& out);
void BuildPS(uint32_t flags, const Caps& c, SB& out);
int  StringCount();

} // namespace iris::game::vanilla
