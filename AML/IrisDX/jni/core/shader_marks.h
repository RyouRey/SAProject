// shader_marks.h - kategori shader, bit flag RQShader game, dan makro baris shader asli (lihat shader_marks.cpp)
#pragma once
#include "platform/util.h"
#include <stdint.h>

namespace iris::shader {

// kategori (= nama file shader)
enum
{
    CAT_BUILDING, CAT_WATER, CAT_PED, CAT_VEHICLE, CAT_OBJECT,
    CAT_REFLECTION, CAT_GENERIC, CAT_UNTEXTURED, CAT_EFFECT, CAT_POST, CAT_COUNT
};
extern const char* const g_CatNames[CAT_COUNT];

enum { POST_CONTRAST, POST_GRADING, POST_BLUR, POST_SHADOW, POST_COUNT };
extern const char* const g_PostNames[POST_COUNT];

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

// hasil membaca teks shader asli untuk satu kombinasi flag
struct Probe
{
    SB   defines;        // blok "#define IRIS_..." yang disuntikkan
    bool skin, sphereXform, lighting, envmap, spec, tex0, fog, water, alphaTest;
    int  boneInfl;
    float alphaRef;
    uint32_t edits;      // PROBE_EDIT_*: bentuk teks yang berbeda dari game asli (dari opsi JPatch)
    float fogMax;        // batas Out_FogAmt (asli 0.90)
};
enum
{
    PROBE_EDIT_NOBIAS  = 1,   // argumen bias texture2D dihapus (JPatch NoShaderTextureBias)
    PROBE_EDIT_FOG     = 2,   // batas kabut bukan 0.90 (JPatch FixFogWall)
    PROBE_EDIT_DIFFUSE = 4,   // baris diffuse tidak dikenali
    PROBE_EDIT_PEDSPEC = 8,   // specular ped/skinned dihapus (JPatch FixPedSpecInShaders)
};

void ProbeVanilla(const char* pxl, const char* vtx, Probe& p);
int  Classify(uint32_t flags, const Probe& p);

} // namespace iris::shader
