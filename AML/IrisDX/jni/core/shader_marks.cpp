// shader_marks.cpp - makro IRIS_* yang menandai baris shader asli game mana saja yang ada untuk satu kombinasi
// flag. Teksnya dibangun IrisDX sendiri dari data game (game/shaderflags), bukan dibaca dari memori yang bisa diubah mod.
// File shader IrisDX berisi semua baris asli game yang dijaga makro ini, sehingga jalur asli sama dengan shader game.
#include "core/shader_marks.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace iris::shader {

const char* const g_CatNames[CAT_COUNT] =
{
    "building", "water", "ped", "vehicle", "object", "reflection", "generic", "untextured", "effect", "post"
};
const char* const g_PostNames[POST_COUNT]   = { "contrast", "grading", "blur", "shadow" };

static const char* find(const char* s, const char* n) { return s ? strstr(s, n) : nullptr; }
static bool has(const char* s, const char* n) { return find(s, n) != nullptr; }

// ---- teks dinormalkan (mod lain boleh mengubah spasi & bias di source game)
// (teks dari game/shaderflags dengan opsi JPatch) JPatch NoShaderTextureBias menimpa ", -1.5" di rodata game dengan 6 spasi ("texture2D(Diffuse, Out_Tex0      );"),
// FixFogWall mengganti "0.90" batas kabut dengan "1.00". Pola di tabel tetap ditulis seperti source asli;
// pencocokan memakai bentuk normal: s1 = tanpa spasi/tab/baris baru, s2 = s1 tanpa argumen ke-3 (bias) texture2D.
static size_t Squeeze(const char* s, char* out, size_t cap)
{
    size_t o = 0;
    for(; *s; ++s)
    {
        if(*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') continue;
        if(o + 1 >= cap) break;
        out[o++] = *s;
    }
    out[o] = 0;
    return o;
}

// buang argumen ketiga tingkat atas setiap "texture2D(" (in-place aman: hasil tidak lebih panjang)
static void StripBias(const char* s, char* out)
{
    static const char kT[] = "texture2D(";
    const size_t kTL = sizeof(kT) - 1;
    size_t o = 0;
    while(*s)
    {
        if(strncmp(s, kT, kTL) != 0) { out[o++] = *s++; continue; }
        memmove(out + o, s, kTL); o += kTL; s += kTL;
        int depth = 0, commas = 0;
        bool skip = false;
        while(*s)
        {
            char c = *s;
            if(c == '(') ++depth;
            else if(c == ')')
            {
                if(depth == 0) { out[o++] = ')'; ++s; break; }
                --depth;
            }
            else if(c == ',' && depth == 0 && ++commas == 2) skip = true;
            if(!skip) out[o++] = c;
            ++s;
        }
    }
    out[o] = 0;
}

struct NormText
{
    char* s1 = nullptr;   // tanpa spasi
    char* s2 = nullptr;   // tanpa spasi & bias
    explicit NormText(const char* s)
    {
        size_t n = strlen(s) + 1;
        s1 = (char*)malloc(n); s2 = (char*)malloc(n);
        if(!s1 || !s2) { free(s1); free(s2); s1 = s2 = nullptr; return; }
        Squeeze(s, s1, n);
        StripBias(s1, s2);
    }
    ~NormText() { free(s1); free(s2); }
    NormText(const NormText&) = delete;
    NormText& operator=(const NormText&) = delete;
};

// pola dinormalkan sama seperti teksnya, lalu dicari di s2
static bool hasN(const NormText& t, const char* needle)
{
    if(!t.s2) return false;
    char a[512], b[512];
    Squeeze(needle, a, sizeof(a));
    StripBias(a, b);
    return strstr(t.s2, b) != nullptr;
}
static const char* findS1(const NormText& t, const char* needleNoSpace) { return t.s1 ? strstr(t.s1, needleNoSpace) : nullptr; }

// sesudah "texture2D(<sampler>,<coord>": 1 ada bias (','), 2 tanpa bias (')'), 0 baris tidak ada
static int BiasAfter(const NormText& t, const char* key, float* bias = nullptr)
{
    const char* q = findS1(t, key);
    if(!q) return 0;
    q += strlen(key);
    if(*q == ')') return 2;
    if(*q == ',') { if(bias) *bias = strtof(q + 1, nullptr); return 1; }
    return 0;
}

// salin teks di antara prefix & term
static bool between(const char* s, const char* prefix, const char* term, char* out, size_t n)
{
    const char* a = find(s, prefix);
    if(!a) return false;
    a += strlen(prefix);
    const char* b = strstr(a, term);
    if(!b || (size_t)(b - a) + 1 > n) return false;
    memcpy(out, a, (size_t)(b - a));
    out[b - a] = 0;
    return true;
}

// tanda baris: (nama makro, potongan teks asli yang dicari)
struct Mark { const char* name; const char* needle; };

// ---- deklarasi vertex
static const Mark kVD[] =
{
    { "IRIS_VD_AmbientLightColor",     "uniform lowp vec3 AmbientLightColor;" },
    { "IRIS_VD_MaterialEmissive",      "uniform lowp vec4 MaterialEmissive;" },
    { "IRIS_VD_MaterialAmbient",       "uniform lowp vec4 MaterialAmbient;" },
    { "IRIS_VD_MaterialDiffuse",       "uniform lowp vec4 MaterialDiffuse;" },
    { "IRIS_VD_DirLightDiffuseColor",  "uniform lowp vec3 DirLightDiffuseColor;" },
    { "IRIS_VD_DirLightDirection",     "uniform vec3 DirLightDirection;" },
    { "IRIS_VD_DirBackLightDirection", "uniform vec3 DirBackLightDirection;" },
    { "IRIS_VD_DirLight2DiffuseColor", "uniform lowp vec3 DirLight2DiffuseColor;" },
    { "IRIS_VD_DirLight2Direction",    "uniform vec3 DirLight2Direction;" },
    { "IRIS_VD_DirLight3DiffuseColor", "uniform lowp vec3 DirLight3DiffuseColor;" },
    { "IRIS_VD_DirLight3Direction",    "uniform vec3 DirLight3Direction;" },
    { "IRIS_VD_Normal",                "attribute vec3 Normal;" },
    { "IRIS_VD_GlobalColor",           "attribute vec4 GlobalColor;" },
    { "IRIS_VD_BoneWeight",            "attribute vec4 BoneWeight;" },
    { "IRIS_VD_BoneIndices",           "attribute vec4 BoneIndices;" },
    { "IRIS_VD_Bones",                 "uniform highp vec4 Bones[" },
    { "IRIS_VD_NormalMatrix",          "uniform mat3 NormalMatrix;" },
    { "IRIS_VD_CameraPosition",        "uniform vec3 CameraPosition;" },
    { "IRIS_VD_FogDistances",          "uniform vec3 FogDistances;" },
    { "IRIS_VD_WaterSpecs",            "uniform vec3 WaterSpecs;" },
    { "IRIS_VD_Color2",                "attribute vec4 Color2;" },
    { "IRIS_VD_ColorInterp",           "uniform lowp float ColorInterp;" },
    { "IRIS_VD_EnvMapCoefficient",     "uniform lowp float EnvMapCoefficient;" },
    { "IRIS_VD_Out_Tex0",              "varying mediump vec2 Out_Tex0;" },
    { "IRIS_VD_Out_Tex1",              "varying mediump vec2 Out_Tex1;" },
    { "IRIS_VD_Out_Refl",              "varying mediump vec3 Out_Refl;" },
    { "IRIS_VD_Out_FogAmt",            "varying mediump float Out_FogAmt;" },
    { "IRIS_VD_Out_Color",             "varying lowp vec4 Out_Color;" },
    { "IRIS_VD_Out_Spec",              "varying lowp vec3 Out_Spec;" },
    { "IRIS_VD_Out_WaterDetail",       "varying mediump vec2 Out_WaterDetail;" },
    { "IRIS_VD_Out_WaterDetail2",      "varying mediump vec2 Out_WaterDetail2;" },
    { "IRIS_VD_Out_WaterAlphaBlend",   "varying mediump float Out_WaterAlphaBlend;" },
};

// ---- isi main() vertex
static const Mark kV[] =
{
    { "IRIS_V_SKIN",           "ivec4 BlendIndexArray = ivec4(BoneIndices);" },
    { "IRIS_V_BONE_Y",         "Bones[BlendIndexArray.y*3]" },
    { "IRIS_V_BONE_Z",         "Bones[BlendIndexArray.z*3]" },
    { "IRIS_V_BONE_W",         "Bones[BlendIndexArray.w*3]" },
    { "IRIS_V_WORLDPOS_SKIN",  "vec4 WorldPos = ObjMatrix * (vec4(Position,1.0) * BoneToLocal);" },
    { "IRIS_V_WORLDPOS",       "vec4 WorldPos = ObjMatrix * vec4(Position,1.0);" },
    { "IRIS_V_SPHERE_XFORM",   "ReflPos.xy = normalize(ReflPos.xy) * (ReflPos.z * 0.5 + 0.5);" },
    { "IRIS_V_VIEWPOS",        "vec4 ViewPos = ViewMatrix * WorldPos;" },
    { "IRIS_V_FOG",            "Out_FogAmt = clamp(" },
    { "IRIS_V_REFLVEC",        "vec3 reflVector = normalize(WorldPos.xyz - CameraPosition.xyz);" },
    { "IRIS_V_REFLECT",        "reflVector = reflVector - 2.0 * dot(reflVector, WorldNormal) * WorldNormal;" },
    { "IRIS_V_OUT_REFL",       "Out_Refl = reflVector;" },
    { "IRIS_V_OUT_TEX1",       "Out_Tex1 = vec2(length(reflVector.xy)" },
    { "IRIS_V_INTERPCOLOR",    "lowp vec4 InterpColor = mix(GlobalColor, Color2, ColorInterp);" },
    { "IRIS_V_LIGHTING",       "vec3 Out_LightingColor;" },
    { "IRIS_V_BACKLIGHT",      "+ max(dot(DirBackLightDirection, WorldNormal), 0.0)) * DirLightDiffuseColor;" },
    { "IRIS_V_LIGHT1",         "Out_LightingColor += max(dot(DirLightDirection, WorldNormal), 0.0) * DirLightDiffuseColor;" },
    { "IRIS_V_LIGHT2",         "Out_LightingColor += max(dot(DirLight2Direction, WorldNormal), 0.0) * DirLight2DiffuseColor;" },
    { "IRIS_V_LIGHT3",         "Out_LightingColor += max(dot(DirLight3Direction, WorldNormal), 0.0) * DirLight3DiffuseColor;" },
    { "IRIS_V_CLAMP",          "Out_Color = clamp(Out_Color, 0.0, 1.0);" },
    { "IRIS_V_OUT_SPEC",       "Out_Spec = specAmt * DirLightDiffuseColor;" },
    { "IRIS_V_WATERDETAIL",    "Out_WaterDetail = (Out_Tex0 * 4.0)" },
    { "IRIS_V_WATERDETAIL2",   "Out_WaterDetail2 = (Out_Tex0 * -8.0)" },
    { "IRIS_V_WATERALPHA",     "Out_WaterAlphaBlend = distance(WorldPos.xy, CameraPosition.xy) * WaterSpecs.y;" },
};

// ---- deklarasi pixel
static const Mark kPD[] =
{
    { "IRIS_PD_Diffuse",             "uniform sampler2D Diffuse;" },
    { "IRIS_PD_Out_Tex0",            "varying mediump vec2 Out_Tex0;" },
    { "IRIS_PD_EnvMap",              "uniform sampler2D EnvMap;" },
    { "IRIS_PD_EnvMapCoefficient",   "uniform lowp float EnvMapCoefficient;" },
    { "IRIS_PD_Out_Tex1",            "varying mediump vec2 Out_Tex1;" },
    { "IRIS_PD_Out_Refl",            "varying mediump vec3 Out_Refl;" },
    { "IRIS_PD_DetailTiling",        "uniform float DetailTiling;" },
    { "IRIS_PD_Out_FogAmt",          "varying mediump float Out_FogAmt;" },
    { "IRIS_PD_FogColor",            "uniform lowp vec3 FogColor;" },
    { "IRIS_PD_Out_Color",           "varying lowp vec4 Out_Color;" },
    { "IRIS_PD_Out_Spec",            "varying lowp vec3 Out_Spec;" },
    { "IRIS_PD_AlphaModulate",       "uniform lowp float AlphaModulate;" },
    { "IRIS_PD_Out_WaterDetail",     "varying mediump vec2 Out_WaterDetail;" },
    { "IRIS_PD_Out_WaterDetail2",    "varying mediump vec2 Out_WaterDetail2;" },
    { "IRIS_PD_Out_WaterAlphaBlend", "varying mediump float Out_WaterAlphaBlend;" },
};

// ---- isi main() pixel
static const Mark kP[] =
{
    { "IRIS_P_FCOLOR_DIFFUSE", "fcolor = diffuseColor;" },
    { "IRIS_P_WATERDETAIL",    "float waterDetail = texture2D(EnvMap, Out_WaterDetail, -1.0).x" },
    { "IRIS_P_WATERMUL",       "fcolor *= vec4(Out_Color.xyz * waterDetail * 1.1, Out_Color.w);" },
    { "IRIS_P_DETAILMUL",      "texture2D(EnvMap, Out_Tex0.xy * DetailTiling, -0.5).xyz * 2.0, Out_Color.w);" },
    { "IRIS_P_MULCOLOR",       "fcolor *= Out_Color;" },
    { "IRIS_P_WATERALPHA",     "fcolor.a += Out_WaterAlphaBlend;" },
    { "IRIS_P_ENVTEX1",        "fcolor.xyz = mix(fcolor.xyz, texture2D(EnvMap, Out_Tex1).xyz, EnvMapCoefficient);" },
    { "IRIS_P_COLORONLY",      "fcolor = Out_Color;" },
    { "IRIS_P_ZERO",           "fcolor = 0.0;" },
    { "IRIS_P_SPHERE",         "vec2 ReflPos = normalize(Out_Refl.xy) * (Out_Refl.z * 0.5 + 0.5);" },
    { "IRIS_P_SPHERE_REMAP",   "ReflPos = (ReflPos * vec2(0.5,0.5)) + vec2(0.5,0.5);" },
    { "IRIS_P_REFLTEX",        "lowp vec4 ReflTexture =  texture2D(EnvMap, ReflPos);" },
    { "IRIS_P_REFLMIX",        "fcolor.xyz = mix(fcolor.xyz,ReflTexture.xyz, EnvMapCoefficient);" },
    { "IRIS_P_REFLALPHA",      "fcolor.w += ReflTexture.b * 0.125;" },
    { "IRIS_P_SPEC",           "fcolor.xyz += Out_Spec;" },
    { "IRIS_P_FOG",            "fcolor.xyz = mix(fcolor.xyz, FogColor, Out_FogAmt);" },
    { "IRIS_P_BRIGHTEN",       "fcolor.xyz += fcolor.xyz * 0.5;" },
    { "IRIS_P_ALPHA_FROM_COLOR", "gl_FragColor.a = Out_Color.a;" },
    { "IRIS_P_ALPHAMOD",       "gl_FragColor.a *= AlphaModulate;" },
};

static void Emit(SB& d, const NormText& src, const Mark* m, int n)
{
    for(int i = 0; i < n; ++i) d.fmt("#define %s %d\n", m[i].name, hasN(src, m[i].needle) ? 1 : 0);
}

void ProbeVanilla(const char* pxl, const char* vtx, Probe& p)
{
    if(!pxl) pxl = "";
    if(!vtx) vtx = "";
    SB& d = p.defines;
    NormText P(pxl), V(vtx);
    p.edits = 0;

    Emit(d, V, kVD, sizeof(kVD) / sizeof(kVD[0]));
    Emit(d, V, kV,  sizeof(kV)  / sizeof(kV[0]));
    Emit(d, P, kPD, sizeof(kPD) / sizeof(kPD[0]));
    Emit(d, P, kP,  sizeof(kP)  / sizeof(kP[0]));

    // TexCoord0: vec4 / vec2 / tidak ada
    d.fmt("#define IRIS_VD_TexCoord0 %d\n", hasN(V, "attribute vec4 TexCoord0;") ? 4 : hasN(V, "attribute vec2 TexCoord0;") ? 2 : 0);

    // ukuran array Bones[] (RQMaxBones * 3)
    int bones = 0;
    if(const char* b = find(vtx, "uniform highp vec4 Bones[")) bones = atoi(b + strlen("uniform highp vec4 Bones["));
    d.fmt("#define IRIS_BONES %d\n", bones > 0 ? bones : 1);

    // WorldNormal: 1 kamera, 2 skinned, 3 objek, 4 nol
    int nrm = 0;
    if     (hasN(V, "vec3 WorldNormal = normalize(vec3(WorldPos.xy - CameraPosition.xy, 0.0001)) * 0.85;")) nrm = 1;
    else if(hasN(V, "vec3 WorldNormal = mat3(ObjMatrix) * (Normal * mat3(BoneToLocal));"))                   nrm = 2;
    else if(hasN(V, "vec3 WorldNormal = (ObjMatrix * vec4(Normal,0.0)).xyz;"))                               nrm = 3;
    else if(hasN(V, "vec3 WorldNormal = vec3(0.0, 0.0, 0.0);"))                                              nrm = 4;
    d.fmt("#define IRIS_V_NORMAL %d\n", nrm);

    // Out_Tex0: 1 langsung, 2 lewat NormalMatrix  (+ sumber texcoord, isi %s asli)
    char tex[96] = "TexCoord0";
    int tk = 0;
    if(between(vtx, "Out_Tex0 = (NormalMatrix * vec3(", ", 1.0)).xy;", tex, sizeof(tex))) tk = 2;
    else if(between(vtx, "Out_Tex0 = ", ";", tex, sizeof(tex)))                             tk = 1;
    d.fmt("#define IRIS_V_TEX0 %d\n#define IRIS_TEXCOORD_SRC %s\n", tk, tex);

    // sumber warna vertex (isi %s asli: GlobalColor / InterpColor / ...)
    char col[64] = {0};
    bool got = between(vtx, "(MaterialAmbient.w) * ", ".w);", col, sizeof(col))
            || between(vtx, "MaterialAmbient.w * ", ".w);", col, sizeof(col));
    if(!got && between(vtx, "AmbientLightColor * MaterialAmbient.xyz + ", ".xyz;", col, sizeof(col))
            && strcmp(col, "MaterialEmissive") != 0) got = true;
    if(!got)
    {
        col[0] = 0;
        const char* o = vtx;
        while((o = strstr(o, "Out_Color = ")) != nullptr)          // "Out_Color = %s;"
        {
            o += strlen("Out_Color = ");
            if(strncmp(o, "vec4(", 5) != 0 && strncmp(o, "clamp(", 6) != 0)
            {
                const char* e = strchr(o, ';');
                if(e && e - o < 63) { memcpy(col, o, (size_t)(e - o)); col[e - o] = 0; }
                break;
            }
        }
    }
    if(!col[0]) strcpy(col, has(vtx, "InterpColor") ? "InterpColor" : "GlobalColor");
    d.fmt("#define IRIS_COLOR_SRC %s\n", col);

    // ambient: 1 x1.5, 2 + warna vertex, 3 + MaterialEmissive
    int amb = 0;
    if(hasN(V, "Out_LightingColor = AmbientLightColor * MaterialAmbient.xyz * 1.5;"))                   amb = 1;
    else if(hasN(V, "Out_LightingColor = AmbientLightColor * MaterialAmbient.xyz + MaterialEmissive.xyz;")) amb = 3;
    else if(hasN(V, "Out_LightingColor = AmbientLightColor * MaterialAmbient.xyz + "))                  amb = 2;
    d.fmt("#define IRIS_V_AMBIENT %d\n", amb);

    // Out_Color: 1 (L + c*1.5)*diffuse, 2 L*diffuse, 3 = warna vertex langsung
    int oc = 0;
    if(hasN(V, "Out_Color = vec4((Out_LightingColor.xyz + "))           oc = 1;
    else if(hasN(V, "Out_Color = vec4(Out_LightingColor * MaterialDiffuse.xyz")) oc = 2;
    else
    {
        const char* o = vtx;
        while((o = strstr(o, "Out_Color = ")) != nullptr)
        {
            o += strlen("Out_Color = ");
            if(strncmp(o, "vec4(", 5) && strncmp(o, "clamp(", 6)) { oc = 3; break; }
        }
    }
    d.fmt("#define IRIS_V_OUTCOLOR %d\n", oc);

    // specular: 1 * EnvMapCoefficient * 2.0, 2 * 0.125  (+ eksponen, isi %.1f asli)
    int sp = findS1(V, "),0.0)*EnvMapCoefficient*2.0;") ? 1 : findS1(V, "),0.0)*0.125;") ? 2 : 0;
    float pw = 8.0f;
    if(const char* s = findS1(V, "pow(dot(reflVector,DirLightDirection),")) pw = strtof(s + strlen("pow(dot(reflVector,DirLightDirection),"), nullptr);
    d.fmt("#define IRIS_V_SPEC %d\n#define IRIS_SPEC_POW %.1f\n", sp, pw);

    // texture Diffuse: 1 bias -1.5, 2 tanpa bias, 3 bias -0.5. Bias dibaca dari teks tanpa spasi, jadi
    // "texture2D(Diffuse, Out_Tex0      );" (bias dihapus JPatch) = 2
    float db = 0.0f;
    int dk = BiasAfter(P, "texture2D(Diffuse,Out_Tex0", &db);
    int df = dk == 2 ? 2 : dk == 1 ? (db < -1.0f ? 1 : db < 0.0f ? 3 : 2) : 0;
    if(dk == 1 && db != -1.5f && db != -0.5f) p.edits |= PROBE_EDIT_NOBIAS;          // bias lain dari mod
    if(!df && findS1(P, "texture2D(Diffuse,")) p.edits |= PROBE_EDIT_DIFFUSE;        // sampel diffuse bentuk lain
    d.fmt("#define IRIS_P_DIFFUSE %d\n", df);

    // bias tekstur air & detail (asli -1.0 / -0.5). Dihapus mod lain -> IRIS_BIAS(b) kosong, shader mengikuti
    int bw = BiasAfter(P, "texture2D(EnvMap,Out_WaterDetail");
    int bd = BiasAfter(P, "*DetailTiling");
    bool noBias = bw == 2 || bd == 2;
    if(noBias) p.edits |= PROBE_EDIT_NOBIAS;
    d.fmt("#define IRIS_BIAS(b) %s\n", noBias ? "" : ", b");

    // batas kabut verteks (asli 0.90; JPatch FixFogWall 1.00)
    p.fogMax = 0.90f;
    if(const char* f = findS1(V, "FogDistances.z,0.0,"))
    {
        float v = strtof(f + strlen("FogDistances.z,0.0,"), nullptr);
        if(v > 0.0f && v <= 1.0f) p.fogMax = v;
    }
    if(fabsf(p.fogMax - 0.90f) > 1e-4f) p.edits |= PROBE_EDIT_FOG;
    d.fmt("#define IRIS_FOG_MAX %.4f\n", p.fogMax);

    // alpha test: 1 diffuseColor.a, 2 gl_FragColor.a  + nilai ambang + urutan terhadap "a = Out_Color.a"
    int at = 0; float ref = 0.0f;
    const char* da = findS1(P, "if(diffuseColor.a<");
    const char* fa = findS1(P, "if(gl_FragColor.a<");
    if(da)      { at = 1; ref = strtof(da + strlen("if(diffuseColor.a<"), nullptr); }
    else if(fa) { at = 2; ref = strtof(fa + strlen("if(gl_FragColor.a<"), nullptr); }
    const char* ac = findS1(P, "gl_FragColor.a=Out_Color.a;");
    const char* dc = da ? da : fa;
    d.fmt("#define IRIS_P_ALPHATEST %d\n#define IRIS_ALPHA_REF %.1f\n#define IRIS_P_ALPHA_FROM_COLOR_FIRST %d\n",
          at, ref, (ac && dc && ac < dc) ? 1 : 0);

    // specular skinned dihapus (JPatch FixPedSpecInShaders): verteks masih mendeklarasikan Out_Spec, piksel tidak
    if(hasN(V, "varying lowp vec3 Out_Spec;") && !hasN(P, "varying lowp vec3 Out_Spec;")) p.edits |= PROBE_EDIT_PEDSPEC;

    // ringkasan
    p.skin        = hasN(V, "ivec4 BlendIndexArray");
    p.boneInfl    = hasN(V, "BlendIndexArray.w") ? 4 : hasN(V, "BlendIndexArray.z") ? 3 : hasN(V, "BlendIndexArray.y") ? 2 : p.skin ? 1 : 0;
    p.sphereXform = hasN(V, "ReflPos.xy = normalize");
    p.lighting    = amb != 0;
    p.envmap      = hasN(P, "Out_Tex1).xyz") || hasN(P, "ReflTexture");
    p.spec        = hasN(P, "+= Out_Spec");
    p.tex0        = df != 0;
    p.fog         = hasN(P, "FogColor, Out_FogAmt");
    p.water       = hasN(P, "waterDetail") || hasN(P, "Out_WaterAlphaBlend;");
    p.alphaTest   = at != 0;
    p.alphaRef    = ref;
}

// Klasifikasi dari bit flag (lebih pasti daripada membaca source):
//  reflection : render ke peta pantulan bola (SPHEREXF)
//  water      : WATER
//  ped        : skinning (BONE3/BONE4)
//  building   : pipeline bangunan dunia. Bangunan tidak pernah memakai lampu arah game (hanya ambient
//               + prelight), jadi: tanpa DIRLIGHT dan salah satu dari
//                 - COLOR2 (prelight siang/malam, termasuk bangunan ber-env FX),
//                 - DETAIL (tekstur detail dunia), atau
//                 - verteks terkompresi + tekstur + kabut dengan prelight
//                   (lighting+EMISSIVE, atau warna verteks tanpa lighting)
//  vehicle    : lighting + env map / sphere env / specular
//  object     : geometri lain yang di-lighting game
//  effect     : bertekstur + kabut, tanpa lighting (partikel, bayangan, efek)
//  generic    : bertekstur tanpa kabut (2D, langit, dll)
//  untextured : sisanya
int Classify(uint32_t f, const Probe& p)
{
    if(f & SF_SPHEREXF) return CAT_REFLECTION;
    if(f & SF_WATER)    return CAT_WATER;
    if(f & SF_SKIN)     return CAT_PED;
    const bool lit    = (f & SF_LIGHTING) != 0;
    const bool env    = (f & (SF_ENVMAP | SF_SPHEREENV)) != 0;
    const bool prelit = (lit && (f & SF_EMISSIVE)) || (!lit && (f & SF_COLOR));
    const bool world  = (f & SF_TEXCOMP) && (f & SF_TEX0) && (f & SF_FOG) && prelit;
    if(!(f & SF_DIRLIGHTS) && ((f & SF_COLOR2) || (!env && ((f & SF_DETAIL) || world)))) return CAT_BUILDING;
    if(lit && (env || p.spec))  return CAT_VEHICLE;
    if(lit)                     return CAT_OBJECT;
    if((f & SF_TEX0) && (f & SF_FOG)) return CAT_EFFECT;
    if(f & SF_TEX0)             return CAT_GENERIC;
    return CAT_UNTEXTURED;
}

} // namespace iris::shader
