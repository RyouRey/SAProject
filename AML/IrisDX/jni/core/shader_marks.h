// shader_marks.h - kategori shader dan makro baris shader asli (lihat shader_marks.cpp)
#pragma once
#include "game/shaderflags.h"
#include "platform/util.h"
#include <stdint.h>

namespace iris::shader {

using namespace game::shaderflags;          // SF_*

// kategori (= nama file shader)
enum
{
    CAT_BUILDING, CAT_WATER, CAT_PED, CAT_VEHICLE, CAT_OBJECT,
    CAT_REFLECTION, CAT_GENERIC, CAT_UNTEXTURED, CAT_EFFECT, CAT_POST, CAT_COUNT
};
extern const char* const g_CatNames[CAT_COUNT];

enum { POST_CONTRAST, POST_GRADING, POST_BLUR, POST_SHADOW, POST_COUNT };
extern const char* const g_PostNames[POST_COUNT];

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
