// dx.glsl - bagian bersama semua shader IrisDX: keadaan dunia per frame (dari data game) dan kode 4 data per piksel.
//
// Tiap piksel dunia menyimpan 4 data x 32 bit = 128 bit, ukuran ubin penuh GPU Mali:
//   data 1  R11G11B10F  cahaya sendiri (jendela, lampu) -> sesudah pass cahaya: gambar jadi
//   data 2  RGB10A2     arah permukaan (oktahedral), keterbukaan ke langit. Air: tinggi muka air
//   data 3  RGBA8       warna dasar, alfa = bagian piksel yang tertutup benda (sisanya langit: tepi daun, kaca)
//   data 4  RGBA8       jenis + daya serap air, kekasaran, daya pantul
// Alfa keluaran data 2 & 4: 1 = timpa, 0 = biarkan yang di bawahnya. Data 1 & 3 bercampur biasa (daun, coretan, stiker).
#ifndef DX_GLSL
#define DX_GLSL
#include "dx_config.glsl"

#if IRIS_COREWORLD
layout(std140, binding = IRIS_COREWORLD_BINDING) uniform DXFrame     // urutan = dx/world.h FrameUBO
{
    highp vec4 fxCam;       // xyz kamera (m), w detik (0..1000)
    highp vec4 fxKey;       // xyz arah ke cahaya utama (matahari / bulan), w tahap gambar (dx/render.cpp Stage)
    highp vec4 fxKeyE;      // rgb cahaya utama tegak lurus (lux x eksposur), w kekuatan bayangan
    highp vec4 fxSkyE;      // rgb cahaya langit mendatar, w cahaya langit cerah di celah awan
    highp vec4 fxGroundE;   // rgb pantulan tanah, w lampu kota menyala 0..1
    highp vec4 fxWallC;     // cahaya langit dinding menurut arah: suku tetap, w sumbu terang x
    highp vec4 fxWallL;     //   suku cos, w sumbu terang y
    highp vec4 fxWallQ;     //   suku cos^2, w tutupan awan 0..1
    highp vec4 fxSun;       // xyz arah matahari, w tampak 0..1
    highp vec4 fxSunL;      // rgb matahari / bulan di atas awan (tegak lurus), w terang acuan peta awan
    highp vec4 fxMoon;      // xyz arah bulan, w bulan & bintang tampak 0..1
    highp vec4 fxAirR;      // rgb hamburan Rayleigh (1/m), w awal pudar jauh (m)
    highp vec4 fxAirM;      // rgb kabut & debu (1/m), w 1 / rentang pudar jauh
    highp vec4 fxWet;       // x hujan, y basah, z genangan, w angin 0..1
    highp vec4 fxCity;      // rgb cahaya lampu yang dipanggang di prelight malam (nilai 1.0), w kilat
    highp vec4 fxGlow;      // rgb cahaya kota di langit malam (iradiansi), w terowongan 0..1
    highp vec4 fxMisc;      // x lux -> satuan layar, y kamera di dalam air, z ombak 0..1, w geser awan (m)
    highp vec4 fxLook;      // x terang akhir, y kejenuhan, z pendar, w cadangan
    highp vec4 fxCount;     // x jumlah zona kering, y jumlah kolam, z 1 = alfa data 3 berisi liputan piksel
    highp vec4 fxZoneA[8];  // zona tanpa hujan & terowongan (cull.ipl): sudut xy, sisi 1
    highp vec4 fxZoneB[8];  //   sisi 2, z bawah, z atas
    highp vec4 fxPool[8];   // kolam & air dangkal (water.dat): x0 y0 x1 y1
};
// tahap: 0 shader asli | 1 permukaan dunia, 1.1 lapisan di atasnya (tanpa menulis kedalaman), 1.25 tanpa campuran alfa | 1.35 menggelapkan,
// 1.45 menambah cahaya | 2 efek sesudah pass cahaya
bool dxActive()  { return fxKey.w > 0.5; }
bool dxSurface() { return fxKey.w > 0.5 && fxKey.w < 1.3; }
bool dxSolid()   { return fxKey.w > 1.2; }                      // di dalam dxSurface
bool dxDecal()   { return fxKey.w > 1.05 && fxKey.w < 1.2; }
bool dxDarken()  { return fxKey.w > 1.3 && fxKey.w < 1.4; }
#else
bool dxActive() { return false; }
bool dxSurface() { return false; }
#endif

#ifndef IRIS_CASTER
#define IRIS_CASTER 0
#endif
#if IRIS_CASTER
layout(std140, binding = IRIS_CASTER_BINDING) uniform CoreCaster
{
    highp mat4 ccLightVP;   // dunia -> clip peta yang sedang digambar
    highp vec4 ccParams;    // x pass bayangan
};
bool dxCasting() { return ccParams.x > 0.5; }
#else
bool dxCasting() { return false; }
#endif

mediump float dxLuma(mediump vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
mediump vec3  dxLinear(mediump vec3 c)                         // sRGB 0..1 -> linear (galat < 0,002)
{
    return c * (c * (c * 0.305306011 + 0.682171111) + 0.012522878);
}

// ---- arah permukaan: oktahedral 2 x 10 bit
mediump vec2 dxOct(highp vec3 n)
{
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    highp vec2 e = n.z >= 0.0 ? n.xy : (1.0 - abs(n.yx)) * vec2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
    return e * 0.5 + 0.5;
}
highp vec3 dxUnOct(highp vec2 e)
{
    e = e * 2.0 - 1.0;
    highp vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
    highp float t = max(-n.z, 0.0);
    n.xy -= vec2(n.x >= 0.0 ? t : -t, n.y >= 0.0 ? t : -t);
    return normalize(n);
}
// ---- jenis + daya serap air (0..1 dalam 5 bit)
mediump float dxPack(int kind, mediump float por) { return (float(kind) * 32.0 + floor(clamp(por, 0.0, 1.0) * 31.0 + 0.5)) * (1.0 / 255.0); }
int           dxKind(mediump float r)             { return int(r * 255.0 + 0.5) >> 5; }
mediump float dxPor(mediump float r)              { return float(int(r * 255.0 + 0.5) & 31) * (1.0 / 31.0); }
// ---- daya pantul: 0..0.23 dielektrik, 1.0 = logam (pantulannya sewarna bahan)
#define DX_METAL 1.0
mediump float dxPackF0(mediump float f0) { return min(f0 * 4.0, 0.92); }
// ---- tinggi muka air (10 + 10 bit, -100..1100 m, ketelitian ~1 mm)
highp vec2  dxPackHeight(highp float z)  { highp float h = clamp((z + 100.0) * (1.0 / 1200.0), 0.0, 1.0) * 1023.0; highp float a = min(floor(h), 1022.0); return vec2(a * (1.0 / 1023.0), h - a); }
highp float dxHeight(highp vec2 e)       { return (floor(e.x * 1023.0 + 0.5) + e.y) * (1200.0 / 1023.0) - 100.0; }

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

// ---- kurva layar: linear sampai 0.80 lalu puncaknya dikompresi halus, warna tidak bergeser (= Iris)
mediump vec3 dxShoulder(mediump vec3 x)
{
    mediump float p = max(x.r, max(x.g, x.b));
    if(p < 0.80) return x;
    mediump float q = 1.0 - 0.04 / (p - 0.60);
    x *= q / p;
    mediump float g = 1.0 - 1.0 / (0.22 * max(p - 1.0, 0.0) + 1.0);      // makin terang makin memutih, seperti di mata & kamera
    return mix(x, vec3(q), g);
}
// kebalikannya, untuk efek game (asap, corona, api): warna layar yang dimaksud game -> cahaya sebelum kurva akhir
highp vec3 dxFromDisplay(highp vec3 c)
{
    highp vec3 t = dxLinear(clamp(c, 0.0, 1.0));
    highp float m = max(t.r, max(t.g, t.b));
    if(m > 0.98) { t *= 0.98 / m; m = 0.98; }
    if(m > 0.80) t *= (0.04 / (1.0 - m) + 0.60) / m;
#if IRIS_COREWORLD
    return t * (1.0 / DX_EV) / max(fxLook.x, 0.05);
#else
    return t;
#endif
}
#endif
