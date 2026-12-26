// dx.glsl - bagian bersama semua shader IrisDX: nilai per frame, bayangan, kode target G-buffer.
//
// Cara kerjanya mengikuti gagasan SA_DOX 2.0 (kodenya ditulis sendiri): matahari & bayangan dihitung langsung saat
// dunia digambar, lalu satu pass layar penuh menambah pantulan, celah gelap, air, lampu, dan kabut. Tiap piksel hanya
// menyimpan 3 data 32 bit:
//   target 0  warna yang sudah kena matahari (sebelum kurva akhir)
//   target 1  arah permukaan (air: tinggi muka air)
//   target 2  r jenis permukaan + koefisien pantul, g matahari yang sampai, b keterbukaan ke hujan
#ifndef DX_GLSL
#define DX_GLSL
#include "dx_config.glsl"

#if IRIS_COREWORLD
layout(std140, binding = IRIS_COREWORLD_BINDING) uniform DXFrame     // urutan = dx/env.h UBO
{
    highp vec4 fxLight;     // xyz arah ke cahaya utama (matahari / bulan), w malam 0..1
    highp vec4 fxTint;      // rgb warna cahaya, w kekuatan bayangan 0..1
    highp vec4 fxAmb;       // rgb cahaya sekitar, w 1 = dunia luar (0 = interior / belum siap: shader asli)
    highp vec4 fxTop;       // rgb langit atas, w tutupan awan 0..1
    highp vec4 fxHor;       // rgb langit bawah, w kilat 0..1
    highp vec4 fxSun;       // rgb warna matahari untuk kilau & piringan, w berkas matahari 0..1
    highp vec4 fxSunDir;    // xyz arah matahari, w tampak 0..1
    highp vec4 fxMoonDir;   // xyz arah bulan, w bulan & bintang tampak 0..1
    highp vec4 fxRain;      // x hujan, y basah, z genangan, w angin 0..1
    highp vec4 fxFogCol;    // rgb kabut, w kepadatan (1/m)
    highp vec4 fxFog;       // x awal pudar jauh (m), y 1 / rentang, z penurunan menurut tinggi (1/m), w kamera di dalam air
    highp vec4 fxTime;      // x detik (0..1000), y geser awan (m), z lux -> layar, w kontras akhir
    highp vec4 fxCam;       // xyz kamera (m), w terang akhir
    highp vec4 fxMisc;      // x terang air, y kejenuhan, zw cadangan
};
bool dxActive() { return fxAmb.w > 0.5; }
#else
bool dxActive() { return false; }
#endif

#ifndef IRIS_CASTER
#define IRIS_CASTER 0
#endif
#if IRIS_CASTER
layout(std140, binding = IRIS_CASTER_BINDING) uniform CoreCaster
{
    highp mat4 ccLightVP;   // dunia -> clip peta yang sedang digambar
    highp vec4 ccParams;    // x pass caster
};
bool dxCasting() { return ccParams.x > 0.5; }
#else
bool dxCasting() { return false; }
#endif

#ifndef IRIS_SHADOWS
#define IRIS_SHADOWS 0
#endif
#if IRIS_SHADOWS
layout(std140, binding = IRIS_SHADOW_BINDING) uniform CoreShadow     // urutan = feature/shadow.h UBO
{
    highp mat4 csShadowVP;  // dunia -> uv & kedalaman [0,1] tingkat 0
    highp vec4 csParams;    // y terima bayangan, z ukuran texel tingkat 0 (m), w kekuatan
    highp vec4 csParams2;   // w jari-jari sampel (texel)
    highp vec4 csLight;
    highp vec4 csCScale[3]; // uv_k = uv_0 x xyz + csCOff[k].xyz; w geser normal (m)
    highp vec4 csCOff[3];   // xyz offset, w bias kedalaman
    highp vec4 csInfo;      // x jumlah tingkat
};
#if IRIS_STAGE_FRAGMENT
layout(binding = 13) uniform highp sampler2DShadow dxMap0;
layout(binding = 14) uniform highp sampler2DShadow dxMap1;
layout(binding = 15) uniform highp sampler2DShadow dxMap2;
#endif
#endif

highp vec3 dxShadowCoord(highp vec3 w)
{
#if IRIS_SHADOWS
    return (csShadowVP * vec4(w, 1.0)).xyz;
#else
    return vec3(0.0);
#endif
}

#if IRIS_STAGE_FRAGMENT
// matahari yang sampai 0..1. Tiga tingkat peta ([Shadows] Near & Ratio); satu fetch = 2x2 perbandingan perangkat keras.
mediump float dxShadow(highp vec3 sc0, mediump vec3 N)
{
#if IRIS_SHADOWS && IRIS_COREWORLD
    if(csParams.y < 0.5) return 1.0;
    highp vec3 n0 = mat3(csShadowVP) * vec3(N);
    highp vec3 a = sc0 * csCScale[0].xyz + csCOff[0].xyz;
    highp vec2 e = abs(a.xy - 0.5);
    mediump float s = 1.0;
    if(max(e.x, e.y) < 0.485)
    {
        a += n0 * csCScale[0].xyz * csCScale[0].w; a.z -= csCOff[0].w;
#if DX_SHADOW_SOFT
        highp vec2 t = csParams2.w / vec2(textureSize(dxMap0, 0));
        s = 0.25 * (textureLod(dxMap0, vec3(a.xy + vec2(-0.7, -0.2) * t, a.z), 0.0) + textureLod(dxMap0, vec3(a.xy + vec2(0.2, -0.7) * t, a.z), 0.0) +
                    textureLod(dxMap0, vec3(a.xy + vec2(0.7, 0.2) * t, a.z), 0.0) + textureLod(dxMap0, vec3(a.xy + vec2(-0.2, 0.7) * t, a.z), 0.0));
#else
        s = textureLod(dxMap0, a, 0.0);
#endif
    }
    else
    {
        highp vec3 b = sc0 * csCScale[1].xyz + csCOff[1].xyz;
        e = abs(b.xy - 0.5);
        if(csInfo.x > 1.5 && max(e.x, e.y) < 0.485)
        {
            b += n0 * csCScale[1].xyz * csCScale[1].w; b.z -= csCOff[1].w;
            s = textureLod(dxMap1, b, 0.0);
        }
        else if(csInfo.x > 2.5)
        {
            highp vec3 c = sc0 * csCScale[2].xyz + csCOff[2].xyz;
            e = abs(c.xy - 0.5);
            highp float m = max(e.x, e.y);
            if(m < 0.485)
            {
                c += n0 * csCScale[2].xyz * csCScale[2].w; c.z -= csCOff[2].w;
                s = mix(textureLod(dxMap2, c, 0.0), 1.0, smoothstep(0.40, 0.485, m));
            }
        }
    }
    return mix(1.0, s, clamp(fxTint.w * csParams.w, 0.0, 1.0));
#else
    return 1.0;
#endif
}
#endif

mediump float dxLuma(mediump vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

// ---- kode target 2
mediump float dxPack(int kind, mediump float coef) { return (float(kind) * 32.0 + floor(clamp(coef, 0.0, 1.0) * 31.0 + 0.5)) * (1.0 / 255.0); }
int           dxKind(mediump float r)              { return int(r * 255.0 + 0.5) >> 5; }
mediump float dxCoef(mediump float r)              { return float(int(r * 255.0 + 0.5) & 31) * (1.0 / 31.0); }

// ---- tinggi muka air di target 1 (10 + 10 bit, -100..1100 m, ketelitian ~1 mm)
highp vec2  dxPackHeight(highp float z)  { highp float h = clamp((z + 100.0) * (1.0 / 1200.0), 0.0, 1.0) * 1023.0; highp float a = min(floor(h), 1022.0); return vec2(a * (1.0 / 1023.0), h - a); }
highp float dxHeight(highp vec2 e)       { return (floor(e.x * 1023.0 + 0.5) + e.y) * (1200.0 / 1023.0) - 100.0; }

// ---- peta langit: u = arah mata angin, v = pow(sin tinggi, 1/1.5) (lebih rapat di cakrawala)
highp vec2 dxSkyUV(highp vec3 d)
{
    highp float a = abs(d.x) + abs(d.y) > 1e-5 ? atan(d.y, d.x) * 0.15915494 : 0.0;
    return vec2(a, clamp(pow(clamp(d.z, 0.0, 1.0), 0.66667), 0.002, 0.998));
}
highp vec3 dxSkyDir(highp vec2 uv)
{
    highp float a = uv.x * 6.2831853, z = pow(clamp(uv.y, 0.0, 1.0), 1.5), r = sqrt(max(1.0 - z * z, 0.0));
    return vec3(cos(a) * r, sin(a) * r, z);
}

highp float dxHash12(highp vec2 p)
{
    highp vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
highp vec2 dxHash22(highp vec2 p)
{
    highp vec3 q = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yzx + 33.33);
    return fract((q.xx + q.yz) * q.zy);
}
#endif
