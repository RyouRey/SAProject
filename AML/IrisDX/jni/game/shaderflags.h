// shaderflags.h - bit flag shader game (RQShader) dan teks shader asli untuk satu kombinasi flag, dibangun ulang dari data game: flag +
// kemampuan perangkat yang dibaca game sendiri (RQCaps, OS_SystemChip, GetMobileEffectSetting, RQMaxBones) +
// perubahan JPatch dari JPatch.ini. Tidak bergantung pada teks di memori yang bisa diubah mod lain.
#pragma once
#include "platform/util.h"
#include <stdint.h>

namespace iris::game::shaderflags {

// bit flag shader game (RQShader, BuildVertexSource/BuildPixelSource libGTASA 2.10; SHADERFLAG_* di decomp)
enum : uint32_t
{
    SF_ALPHATEST  = 0x00000001, SF_LIGHTING   = 0x00000002, SF_ALPHAMOD   = 0x00000004,
    SF_EMISSIVE   = 0x00000008,   // warna verteks dipakai sebagai emisif/prelight saat lighting
    SF_COLOR      = 0x00000010, SF_TEX0       = 0x00000020, SF_ENVMAP     = 0x00000040,
    SF_BONE3      = 0x00000080, SF_BONE4      = 0x00000100, SF_CAMNORMAL  = 0x00000200,
    SF_FOG        = 0x00000400, SF_TEXBIAS    = 0x00000800,   // TEXBIAS = ENHANCEDDETAIL (bias -1.5, alpha ref 0.8)
    SF_BACKLIGHT  = 0x00001000,   // lampu balik berlawanan lampu arah 1 (GetMobileEffectSetting 3)
    SF_DIRLIGHT1  = 0x00002000, SF_DIRLIGHT2  = 0x00004000, SF_DIRLIGHT3  = 0x00008000,
    SF_DETAIL     = 0x00010000, SF_TEXCOMP    = 0x00020000, SF_TEXPROJ    = 0x00040000,
    SF_WATER      = 0x00080000, SF_COLOR2     = 0x00100000,   // prelight malam (pipeline bangunan siang/malam)
    SF_GLOBALCOLOR = 0x00200000,  // tanpa array warna verteks: warna global konstan
    SF_BYTENORMALS = 0x00400000,  // normal verteks unsigned byte
    SF_SPHEREXF   = 0x00800000, SF_SPHEREENV  = 0x01000000, SF_TEXMATRIX  = 0x02000000,
    SF_GAMMA      = 0x04000000,
    SF_DIRLIGHTS  = SF_DIRLIGHT1 | SF_DIRLIGHT2 | SF_DIRLIGHT3,
    SF_SKIN       = SF_BONE3 | SF_BONE4,
};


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

} // namespace iris::game::shaderflags
