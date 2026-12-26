// shaderflags.cpp - teks shader asli game (RQShader BuildVertexSource / BuildPixelSource, libGTASA 2.10 arm64), lihat
// shaderflags.h. Alur cabang dari disassembly; semua string apa adanya dari rodata libGTASA (alamat di tabel).
// Seperti game: setiap baris disambung tanpa newline.
#include "game/shaderflags.h"
#include "game/sym.h"
#include "platform/iris.h"
#include "platform/mem.h"
#include "platform/plat.h"
#include "platform/log.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace iris::game::shaderflags {

namespace {

struct VStr { unsigned addr; const char* s; };
const VStr kStr[] = {
    { 0x710ee9, "TexCoord0" },
    { 0x710efa, "GlobalColor" },
    { 0x710f24, "/*ATBEGIN*/" },
    { 0x710f3c, "/*ATEND*/" },
    { 0x710f50, "precision mediump float;" },
    { 0x710f69, "uniform sampler2D Diffuse;" },
    { 0x710f84, "varying mediump vec2 Out_Tex0;" },
    { 0x710fa3, "uniform sampler2D EnvMap;" },
    { 0x710fbd, "uniform lowp float EnvMapCoefficient;" },
    { 0x710fe3, "varying mediump vec2 Out_Tex1;" },
    { 0x711002, "varying mediump vec3 Out_Refl;" },
    { 0x711021, "uniform float DetailTiling;" },
    { 0x71103d, "varying mediump float Out_FogAmt;" },
    { 0x71105f, "uniform lowp vec3 FogColor;" },
    { 0x71107b, "varying lowp vec4 Out_Color;" },
    { 0x711098, "varying lowp vec3 Out_Spec;" },
    { 0x7110b4, "uniform lowp float AlphaModulate;" },
    { 0x7110d6, "varying mediump vec2 Out_WaterDetail;" },
    { 0x7110fc, "varying mediump vec2 Out_WaterDetail2;" },
    { 0x711123, "varying mediump float Out_WaterAlphaBlend;" },
    { 0x71114e, "void main()" },
    { 0x71115a, "lowp vec4 fcolor;" },
    { 0x71116c, "lowp vec4 diffuseColor = texture2D(Diffuse, Out_Tex0, -1.5);" },
    { 0x7111a9, "lowp vec4 diffuseColor = texture2D(Diffuse, Out_Tex0);" },
    { 0x7111e0, "lowp vec4 diffuseColor = texture2D(Diffuse, Out_Tex0, -0.5);" },
    { 0x71121d, "fcolor = diffuseColor;" },
    { 0x711234, "float waterDetail = texture2D(EnvMap, Out_WaterDetail, -1.0).x + texture2D(EnvMap, Out_WaterDetail2, -1.0).x;" },
    { 0x7112a2, "fcolor *= vec4(Out_Color.xyz * waterDetail * 1.1, Out_Color.w);" },
    { 0x7112e2, "fcolor *= vec4(Out_Color.xyz * texture2D(EnvMap, Out_Tex0.xy * DetailTiling, -0.5).xyz * 2.0, Out_Color.w);" },
    { 0x71134e, "fcolor *= Out_Color;" },
    { 0x711363, "fcolor.a += Out_WaterAlphaBlend;" },
    { 0x711384, "fcolor.xyz = mix(fcolor.xyz, texture2D(EnvMap, Out_Tex1).xyz, EnvMapCoefficient);" },
    { 0x7113d6, "fcolor = Out_Color;" },
    { 0x7113ea, "fcolor = 0.0;" },
    { 0x7113f8, "vec2 ReflPos = normalize(Out_Refl.xy) * (Out_Refl.z * 0.5 + 0.5);" },
    { 0x71143a, "ReflPos = (ReflPos * vec2(0.5,0.5)) + vec2(0.5,0.5);" },
    { 0x71146f, "lowp vec4 ReflTexture =  texture2D(EnvMap, ReflPos);" },
    { 0x7114a4, "fcolor.xyz = mix(fcolor.xyz,ReflTexture.xyz, EnvMapCoefficient);" },
    { 0x7114e5, "fcolor.w += ReflTexture.b * 0.125;" },
    { 0x711508, "fcolor.xyz += Out_Spec;" },
    { 0x711520, "fcolor.xyz = mix(fcolor.xyz, FogColor, Out_FogAmt);" },
    { 0x711554, "fcolor.xyz += fcolor.xyz * 0.5;" },
    { 0x711574, "gl_FragColor = fcolor;" },
    { 0x71158b, "if (diffuseColor.a < 0.8) { discard; }" },
    { 0x7115b2, "gl_FragColor.a = Out_Color.a;" },
    { 0x7115d0, "if (diffuseColor.a < 0.5) { discard; }" },
    { 0x7115f7, "if (diffuseColor.a < 0.2) { discard; }" },
    { 0x71161c, "}" },
    { 0x71161e, "if (gl_FragColor.a < 0.8) { discard; }" },
    { 0x711645, "if (gl_FragColor.a < 0.5) { discard; }" },
    { 0x71166c, "if (gl_FragColor.a < 0.2) { discard; }" },
    { 0x711693, "gl_FragColor.a *= AlphaModulate;" },
    { 0x7116b4, "#version 100\n" },
    { 0x7116c2, "precision highp float;" },
    { 0x7116d9, "uniform mat4 ProjMatrix;" },
    { 0x7116f2, "uniform mat4 ViewMatrix;" },
    { 0x71170b, "uniform mat4 ObjMatrix;" },
    { 0x711723, "uniform lowp vec3 AmbientLightColor;" },
    { 0x711748, "uniform lowp vec4 MaterialEmissive;" },
    { 0x71176c, "uniform lowp vec4 MaterialAmbient;" },
    { 0x71178f, "uniform lowp vec4 MaterialDiffuse;" },
    { 0x7117b2, "uniform lowp vec3 DirLightDiffuseColor;" },
    { 0x7117da, "uniform vec3 DirLightDirection;" },
    { 0x7117fa, "uniform vec3 DirBackLightDirection;" },
    { 0x71181e, "uniform lowp vec3 DirLight2DiffuseColor;" },
    { 0x711847, "uniform vec3 DirLight2Direction;" },
    { 0x711868, "uniform lowp vec3 DirLight3DiffuseColor;" },
    { 0x711891, "uniform vec3 DirLight3Direction;" },
    { 0x7118b2, "attribute vec3 Position;" },
    { 0x7118cb, "attribute vec3 Normal;" },
    { 0x7118e2, "attribute vec4 TexCoord0;" },
    { 0x7118fc, "attribute vec2 TexCoord0;" },
    { 0x711916, "attribute vec4 GlobalColor;" },
    { 0x711932, "attribute vec4 BoneWeight;" },
    { 0x71194d, "attribute vec4 BoneIndices;" },
    { 0x711969, "uniform highp vec4 Bones[%d];" },
    { 0x711987, "uniform mat3 NormalMatrix;" },
    { 0x7119a2, "uniform vec3 CameraPosition;" },
    { 0x7119bf, "uniform vec3 FogDistances;" },
    { 0x7119da, "uniform vec3 WaterSpecs;" },
    { 0x7119f3, "attribute vec4 Color2;" },
    { 0x711a0a, "uniform lowp float ColorInterp;" },
    { 0x711a2a, "void main() {" },
    { 0x711a36, "{" },
    { 0x711a38, "\tivec4 BlendIndexArray = ivec4(BoneIndices);" },
    { 0x711a65, "\tmat4 BoneToLocal;" },
    { 0x711a78, "\tBoneToLocal[0] = Bones[BlendIndexArray.x*3] * BoneWeight.x;" },
    { 0x711ab5, "\tBoneToLocal[1] = Bones[BlendIndexArray.x*3+1] * BoneWeight.x;" },
    { 0x711af4, "\tBoneToLocal[2] = Bones[BlendIndexArray.x*3+2] * BoneWeight.x;" },
    { 0x711b33, "\tBoneToLocal[3] = vec4(0.0,0.0,0.0,1.0);" },
    { 0x711b5c, "\tBoneToLocal[0] += Bones[BlendIndexArray.y*3] * BoneWeight.y;" },
    { 0x711b9a, "\tBoneToLocal[1] += Bones[BlendIndexArray.y*3+1] * BoneWeight.y;" },
    { 0x711bda, "\tBoneToLocal[2] += Bones[BlendIndexArray.y*3+2] * BoneWeight.y;" },
    { 0x711c1a, "\tBoneToLocal[0] += Bones[BlendIndexArray.z*3] * BoneWeight.z;" },
    { 0x711c58, "\tBoneToLocal[1] += Bones[BlendIndexArray.z*3+1] * BoneWeight.z;" },
    { 0x711c98, "\tBoneToLocal[2] += Bones[BlendIndexArray.z*3+2] * BoneWeight.z;" },
    { 0x711cd8, "\tBoneToLocal[0] += Bones[BlendIndexArray.w*3] * BoneWeight.w;" },
    { 0x711d16, "\tBoneToLocal[1] += Bones[BlendIndexArray.w*3+1] * BoneWeight.w;" },
    { 0x711d56, "\tBoneToLocal[2] += Bones[BlendIndexArray.w*3+2] * BoneWeight.w;" },
    { 0x711d96, "\tvec4 WorldPos = ObjMatrix * (vec4(Position,1.0) * BoneToLocal);" },
    { 0x711dd7, "\tvec4 WorldPos = ObjMatrix * vec4(Position,1.0);" },
    { 0x711e08, "    vec3 ReflVector = WorldPos.xyz - CameraPosition.xyz;" },
    { 0x711e41, "\tvec3 ReflPos = normalize(ReflVector);" },
    { 0x711e68, "    ReflPos.xy = normalize(ReflPos.xy) * (ReflPos.z * 0.5 + 0.5);" },
    { 0x711eaa, "\tgl_Position = vec4(ReflPos.xy, length(ReflVector) * 0.002, 1.0);" },
    { 0x711eec, "\tvec4 ViewPos = ViewMatrix * WorldPos;" },
    { 0x711f13, "\tgl_Position = ProjMatrix * ViewPos;" },
    { 0x711f38, "vec3 WorldNormal = normalize(vec3(WorldPos.xy - CameraPosition.xy, 0.0001)) * 0.85;" },
    { 0x711f8c, "vec3 WorldNormal = mat3(ObjMatrix) * (Normal * mat3(BoneToLocal));" },
    { 0x711fcf, "vec3 WorldNormal = (ObjMatrix * vec4(Normal,0.0)).xyz;" },
    { 0x712006, "vec3 WorldNormal = vec3(0.0, 0.0, 0.0);" },
    { 0x71202e, "Out_FogAmt = clamp((length(WorldPos.xyz - CameraPosition.xyz) - FogDistances.x) * FogDistances.z, 0.0, 0.90);" },
    { 0x71209c, "TexCoord0.xy / TexCoord0.w" },
    { 0x7120b7, "TexCoord0 / 512.0" },
    { 0x7120c9, "Out_Tex0 = (NormalMatrix * vec3(%s, 1.0)).xy;" },
    { 0x7120f7, "Out_Tex0 = %s;" },
    { 0x712106, "vec3 reflVector = normalize(WorldPos.xyz - CameraPosition.xyz);" },
    { 0x712146, "reflVector = reflVector - 2.0 * dot(reflVector, WorldNormal) * WorldNormal;" },
    { 0x712192, "Out_Refl = reflVector;" },
    { 0x7121a9, "Out_Tex1 = vec2(length(reflVector.xy), (reflVector.z * 0.5) + 0.25);" },
    { 0x7121ee, "lowp vec4 InterpColor = mix(GlobalColor, Color2, ColorInterp);" },
    { 0x71222d, "InterpColor" },
    { 0x712239, "vec3 Out_LightingColor;" },
    { 0x712251, "Out_LightingColor = AmbientLightColor * MaterialAmbient.xyz * 1.5;" },
    { 0x712294, "Out_LightingColor = AmbientLightColor * MaterialAmbient.xyz + %s.xyz;" },
    { 0x7122da, "Out_LightingColor = AmbientLightColor * MaterialAmbient.xyz + MaterialEmissive.xyz;" },
    { 0x71232e, "Out_LightingColor += (max(dot(DirLightDirection, WorldNormal), 0.0) + max(dot(DirBackLightDirection, WorldNormal), 0.0)) * DirLightDiffuseColor;" },
    { 0x7123bf, "Out_LightingColor += max(dot(DirLightDirection, WorldNormal), 0.0) * DirLightDiffuseColor;" },
    { 0x71241a, "Out_LightingColor += max(dot(DirLight2Direction, WorldNormal), 0.0) * DirLight2DiffuseColor;" },
    { 0x712477, "Out_LightingColor += max(dot(DirLight3Direction, WorldNormal), 0.0) * DirLight3DiffuseColor;" },
    { 0x7124d4, "Out_Color = vec4((Out_LightingColor.xyz + %s.xyz * 1.5) * MaterialDiffuse.xyz, (MaterialAmbient.w) * %s.w);" },
    { 0x712540, "Out_Color = vec4(Out_LightingColor * MaterialDiffuse.xyz, MaterialAmbient.w * %s.w);" },
    { 0x712595, "Out_Color = clamp(Out_Color, 0.0, 1.0);" },
    { 0x7125bd, "Out_Color = %s;" },
    { 0x7125cd, "float specAmt = max(pow(dot(reflVector, DirLightDirection), %.1f), 0.0) * EnvMapCoefficient * 2.0;" },
    { 0x712630, "Out_Spec = specAmt * DirLightDiffuseColor;" },
    { 0x71265b, "float specAmt = max(pow(dot(reflVector, DirLightDirection), %.1f), 0.0) * 0.125;" },
    { 0x7126ac, "Out_WaterDetail = (Out_Tex0 * 4.0) + vec2(WaterSpecs.x * -0.3, WaterSpecs.x * 0.21);" },
    { 0x712701, "Out_WaterDetail2 = (Out_Tex0 * -8.0) + vec2(WaterSpecs.x * 0.12, WaterSpecs.x * -0.05);" },
    { 0x712759, "Out_WaterAlphaBlend = distance(WorldPos.xy, CameraPosition.xy) * WaterSpecs.y;" },
};

// JPatch menulis rodata libGTASA saat OnModLoad: 6 spasi menimpa ", -1.5" / ", -0.5" / ", -1.0" (bias texture2D,
// NoShaderTextureBias) dan "1.00" menimpa "0.90" (batas Out_FogAmt, FixFogWall). Offset = alamat tulis - awal string.
struct VEdit { unsigned addr; unsigned off; const char* old; const char* neu; bool fog; };
const VEdit kJPEdits[] = {
    { 0x71116c, 52, ", -1.5", "      ", false }, { 0x7111e0, 52, ", -0.5", "      ", false },
    { 0x711234, 53, ", -1.0", "      ", false }, { 0x711234, 99, ", -1.0", "      ", false },
    { 0x7112e2, 75, ", -0.5", "      ", false }, { 0x71202e, 103, "0.90", "1.00", true },
};

struct Ctx
{
    const Caps& c;
    char buf[8][512];
    int  bi = 0;
    explicit Ctx(const Caps& caps) : c(caps) {}
};

const char* Raw(unsigned a)
{
    for(const VStr& v : kStr) if(v.addr == a) return v.s;
    return "";
}

const char* VS_(Ctx& x, unsigned a)
{
    const char* s = Raw(a);
    char* o = nullptr;
    for(const VEdit& e : kJPEdits)
    {
        if(e.addr != a || !(e.fog ? x.c.jpFogWall : x.c.jpNoBias)) continue;
        if(!o) { o = x.buf[x.bi++ & 7]; snprintf(o, 512, "%s", s); }
        if(strlen(o) >= e.off + strlen(e.old) && !strncmp(o + e.off, e.old, strlen(e.old))) memcpy(o + e.off, e.neu, strlen(e.neu));
    }
    return o ? o : s;
}
void L_(Ctx& x, SB& s, unsigned a) { s.add(VS_(x, a)); }
void LF_(Ctx& x, SB& s, unsigned a, ...)
{
    char buf[1024];
    va_list ap; va_start(ap, a); vsnprintf(buf, sizeof(buf), VS_(x, a), ap); va_end(ap);
    s.add(buf);
}

} // namespace

void BuildVS(uint32_t f, const Caps& c, SB& s)
{
    Ctx ctx(c);
    const bool light = f & 0x2, skin = f & 0x180, env = f & 0x1000040;
    L_(ctx, s, 0x7116b4); L_(ctx, s, 0x7116c2); L_(ctx, s, 0x7116d9); L_(ctx, s, 0x7116f2); L_(ctx, s, 0x71170b);
    if(light)
    {
        L_(ctx, s, 0x711723); L_(ctx, s, 0x711748); L_(ctx, s, 0x71176c); L_(ctx, s, 0x71178f);
        if(f & 0x2000)
        {
            L_(ctx, s, 0x7117b2); L_(ctx, s, 0x7117da);
            if((f & 0x1180) && c.effect == 3) L_(ctx, s, 0x7117fa);
        }
        if(f & 0x4000) { L_(ctx, s, 0x71181e); L_(ctx, s, 0x711847); }
        if(f & 0x8000) { L_(ctx, s, 0x711868); L_(ctx, s, 0x711891); }
    }
    L_(ctx, s, 0x7118b2); L_(ctx, s, 0x7118cb);
    if(f & 0x20) L_(ctx, s, (f & 0x40000) ? 0x7118e2 : 0x7118fc);
    L_(ctx, s, 0x711916);
    if(skin) { L_(ctx, s, 0x711932); L_(ctx, s, 0x71194d); LF_(ctx, s, 0x711969, c.maxBones * 3); }
    if(f & 0x20) L_(ctx, s, 0x710f84);
    if(f & 0x2000000) L_(ctx, s, 0x711987);
    if(env) { L_(ctx, s, (f & 0x40) ? 0x710fe3 : 0x711002); L_(ctx, s, 0x710fbd); }
    if(f & 0x18807c0) L_(ctx, s, 0x7119a2);
    if(f & 0x400) { L_(ctx, s, 0x71103d); L_(ctx, s, 0x7119bf); }
    if(f & 0x80000) { L_(ctx, s, 0x7119da); L_(ctx, s, 0x7110d6); L_(ctx, s, 0x7110fc); L_(ctx, s, 0x711123); }
    if(f & 0x100000) { L_(ctx, s, 0x7119f3); L_(ctx, s, 0x711a0a); }
    if(f & 0x12) L_(ctx, s, 0x71107b);
    if((f & 0x10001c0) && (f & 0x2000)) L_(ctx, s, 0x711098);
    L_(ctx, s, 0x711a2a);
    if(skin)
    {
        L_(ctx, s, 0x711a38); L_(ctx, s, 0x711a65); L_(ctx, s, 0x711a78); L_(ctx, s, 0x711ab5); L_(ctx, s, 0x711af4); L_(ctx, s, 0x711b33);
        L_(ctx, s, 0x711b5c); L_(ctx, s, 0x711b9a); L_(ctx, s, 0x711bda); L_(ctx, s, 0x711c1a); L_(ctx, s, 0x711c58); L_(ctx, s, 0x711c98);
        if(f & 0x100) { L_(ctx, s, 0x711cd8); L_(ctx, s, 0x711d16); L_(ctx, s, 0x711d56); }
        L_(ctx, s, 0x711d96);
    }
    else L_(ctx, s, 0x711dd7);
    if(f & 0x800000) { L_(ctx, s, 0x711e08); L_(ctx, s, 0x711e41); L_(ctx, s, 0x711e68); L_(ctx, s, 0x711eaa); }
    else { L_(ctx, s, 0x711eec); L_(ctx, s, 0x711f13); }
    if(light)
    {
        if((f & 0x201) == 0x201 && (f & 0xe000)) L_(ctx, s, 0x711f38);
        else L_(ctx, s, skin ? 0x711f8c : 0x711fcf);
    }
    else if(env) L_(ctx, s, 0x712006);
    if(!c.noFog && (f & 0x400)) L_(ctx, s, 0x71202e);
    if(f & 0x20)
    {
        const char* src = (f & 0x40000) ? VS_(ctx, 0x71209c) : (f & 0x20000) ? VS_(ctx, 0x7120b7) : VS_(ctx, 0x710ee9);
        LF_(ctx, s, (f & 0x2000000) ? 0x7120c9 : 0x7120f7, src);
    }
    if(env)
    {
        L_(ctx, s, 0x712106); L_(ctx, s, 0x712146);
        L_(ctx, s, (f & 0x1000000) ? 0x712192 : 0x7121a9);
    }
    const char* col = (f & 0x100000) ? VS_(ctx, 0x71222d) : VS_(ctx, 0x710efa);
    if(f & 0x100000) L_(ctx, s, 0x7121ee);
    if(light)
    {
        L_(ctx, s, 0x712239);
        if(!(f & 0x8)) L_(ctx, s, 0x7122da);
        else if(!(f & 0x200)) LF_(ctx, s, 0x712294, col);
        else L_(ctx, s, 0x712251);
        if(f & 0x2000) L_(ctx, s, ((f & 0x1180) && c.effect == 3) ? 0x71232e : 0x7123bf);
        if(f & 0x4000) L_(ctx, s, 0x71241a);
        if(f & 0x8000) L_(ctx, s, 0x712477);
    }
    if(f & 0x12)
    {
        if(light)
        {
            if(f & 0x10) LF_(ctx, s, 0x7124d4, col, col);
            else LF_(ctx, s, 0x712540, col);
            L_(ctx, s, 0x712595);
        }
        else LF_(ctx, s, 0x7125bd, col);
    }
    if(!c.noFog && (f & 0x2000))
    {
        bool emit = false;
        if(env) { LF_(ctx, s, 0x7125cd, c.specAlt ? 9.0 : 10.0); emit = true; }
        else if(skin && !c.jpPedSpec) { L_(ctx, s, 0x712106); L_(ctx, s, 0x712146); LF_(ctx, s, 0x71265b, c.specAlt ? 5.0 : 4.0); emit = true; }   // JPatch FixPedSpecInShaders: B 0x264b34
        if(emit) L_(ctx, s, 0x712630);
    }
    if(f & 0x80000) { L_(ctx, s, 0x7126ac); L_(ctx, s, 0x712701); L_(ctx, s, 0x712759); }
    L_(ctx, s, 0x71161c);
}

void BuildPS(uint32_t f, const Caps& c, SB& s)
{
    Ctx ctx(c);
    const uint32_t specMask = c.jpPedSpec ? 0x1000040 : 0x10001c0;   // JPatch FixPedSpecInShaders: "add w8, w23, #0x180" -> "mov w8, w23"
    const bool env = f & 0x1000040, col = f & 0x12;
    L_(ctx, s, 0x710f50);
    if(f & 0x20) { L_(ctx, s, 0x710f69); L_(ctx, s, 0x710f84); }
    if(env) { L_(ctx, s, 0x710fa3); L_(ctx, s, 0x710fbd); L_(ctx, s, (f & 0x40) ? 0x710fe3 : 0x711002); }
    else if(f & 0x10000) { L_(ctx, s, 0x710fa3); L_(ctx, s, 0x711021); }
    if(f & 0x400) { L_(ctx, s, 0x71103d); L_(ctx, s, 0x71105f); }
    if(col) L_(ctx, s, 0x71107b);
    if((f & 0x2000) && (f & specMask)) L_(ctx, s, 0x711098);
    if(f & 0x4) L_(ctx, s, 0x7110b4);
    if(f & 0x80000) { L_(ctx, s, 0x7110d6); L_(ctx, s, 0x7110fc); L_(ctx, s, 0x711123); }
    L_(ctx, s, 0x71114e); L_(ctx, s, 0x711a36); L_(ctx, s, 0x71115a);
    if(f & 0x20)
    {
        L_(ctx, s, (f & 0x800) ? 0x71116c : c.noBias ? 0x7111a9 : 0x7111e0);
        L_(ctx, s, 0x71121d);
        if(col && (f & 0x10000))
        {
            if(f & 0x80000) { L_(ctx, s, 0x711234); L_(ctx, s, 0x7112a2); L_(ctx, s, 0x711363); }
            else L_(ctx, s, 0x7112e2);
        }
        else
        {
            if(col) L_(ctx, s, 0x71134e);
            if(f & 0x80000) L_(ctx, s, 0x711363);
        }
        if(f & 0x40) L_(ctx, s, 0x711384);
    }
    else
    {
        L_(ctx, s, col ? 0x7113d6 : 0x7113ea);
        if(f & 0x40) L_(ctx, s, 0x711384);
    }
    if(f & 0x1000000) { L_(ctx, s, 0x7113f8); L_(ctx, s, 0x71143a); L_(ctx, s, 0x71146f); L_(ctx, s, 0x7114a4); L_(ctx, s, 0x7114e5); }
    if((f & specMask) && (f & 0x2000) && !c.noFog) L_(ctx, s, 0x711508);
    if(!c.noFog && (f & 0x400)) L_(ctx, s, 0x711520);
    if(f & 0x4000000) L_(ctx, s, 0x711554);
    L_(ctx, s, 0x711574);
    if(f & 0x1)
    {
        L_(ctx, s, 0x710f24);
        if(c.chip == 0xd && (f & 0x20))
        {
            if(f & 0x800) L_(ctx, s, 0x71158b);
            else if(f & 0x200) { L_(ctx, s, 0x7115b2); L_(ctx, s, 0x7115d0); }
            else L_(ctx, s, 0x7115f7);
        }
        else
        {
            if(f & 0x800) L_(ctx, s, 0x71161e);
            else if(f & 0x200) { L_(ctx, s, 0x711645); L_(ctx, s, 0x7115b2); }
            else L_(ctx, s, 0x71166c);
        }
        L_(ctx, s, 0x710f3c);
    }
    if(f & 0x4) L_(ctx, s, 0x711693);
    L_(ctx, s, 0x71161c);
}

int StringCount() { return IRIS_COUNTOF(kStr); }

// teks di rodata sudah diganti mod lain? Awal string harus cocok dulu (versi libGTASA lain -> false)
static bool Edited(uintptr_t base, unsigned addr)
{
    if(!base) return false;
    for(const VEdit& e : kJPEdits)
    {
        if(e.addr != addr) continue;
        const char* s = (const char*)(base + addr);
        const size_t n = strlen(e.neu);
        return mem::IsMapped((uintptr_t)s, e.off + n) && !memcmp(s, Raw(addr), e.off) && !memcmp(s + e.off, e.neu, n);
    }
    return false;
}

// BuildPixelSource: "add w8, w23, #0x180" sudah menjadi "mov w8, w23"
static bool PedSpecRemoved()
{
    uintptr_t lo, hi;
    if(!FuncRange("_Z16BuildPixelSourcej", &lo, &hi) || !mem::IsMapped(lo, hi - lo)) return false;
    bool orig = false, moved = false;
    for(const uint32_t* w = (const uint32_t*)lo; w < (const uint32_t*)hi; ++w)
    {
        orig |= *w == 0x110602E8u;
        moved |= *w == 0x2A1703E8u;
    }
    return moved && !orig;
}

bool ReadCaps(Caps* c)
{
    *c = Caps();
    uint8_t* caps = nullptr;
    int32_t* maxBones = nullptr;
    int (*chip)() = nullptr;
    int (*effect)() = nullptr;
    const Ref refs[] =
    {
        { "RQCaps",                       &caps },
        { "RQMaxBones",                   &maxBones },
        { "_Z13OS_SystemChipv",           &chip },
        { "_Z22GetMobileEffectSettingv",  &effect },
    };
    int miss = Resolve("shaderflags", refs, IRIS_COUNTOF(refs));
    if(caps) { c->noFog = caps[0x8] != 0; c->specAlt = caps[0xd] != 0; c->noBias = caps[0xe] != 0; }
    if(maxBones && *maxBones > 0) c->maxBones = *maxBones;
    if(chip) c->chip = chip();
    if(effect) c->effect = effect();
    // dibaca dari keadaan libGTASA sekarang, jadi berlaku untuk JPatch, LimitAdjustment, atau mod lain yang menulis hal sama
    const uintptr_t base = plat::LibBase("libGTASA.so");
    c->jpNoBias  = Edited(base, 0x7111e0);
    c->jpFogWall = Edited(base, 0x71202e);
    c->jpPedSpec = PedSpecRemoved();
    return miss == 0;
}

} // namespace iris::game::shaderflags
