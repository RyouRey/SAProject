// water_common.glsl - masukan & alat bersama tahap air (WATER.md): water_compose (dilihat dari atas) & water_under (kamera menyelam)
layout(binding = 0) uniform highp sampler2D uScene;       // salinan adegan (sRGB diperluas); a 1 = ada permukaan deferred
layout(binding = 1) uniform highp sampler2D uRT;          // target 0 dunia: rgb lapisan, a transmisi lapisan sesudah air
layout(binding = 2) uniform highp sampler2D uLayer;       // target 1: a transmisi semua lapisan
layout(binding = 3) uniform highp sampler2D uDepth;       // kedalaman dunia (tanpa air)
layout(binding = 4) uniform highp sampler2D uSurf;        // water_surface, setengah resolusi
layout(binding = 5) uniform highp sampler2DArray uWaves;  // 0 kemiringan riak, 1 renda busa, 2 peta pantai
layout(binding = 11) uniform highp sampler2DArray uDyn;    // lapis 0 kaustik: terang relatif (rata-rata 1) di 4 kedalaman; 1 riak hujan
uniform vec4 uP;            // x near, y far, zw asal viewport di RT
uniform vec4 uSz;           // xy ukuran viewport, zw 1 / ukuran
uniform vec4 uCam;          // xyz kamera, w radian per piksel
uniform vec4 uCR, uCU, uCF; // sumbu kamera; w = view window x, y, awal kabut (m)
uniform vec4 uWave[4];      // riak: xy arah rambat / panjang petak, zw geseran (petak)
uniform vec4 uOpt;          // x ragam kemiringan laut terbuka, z 1 / kejernihan, w kekuatan pembiasan
uniform vec4 uCaustic;      // x 1 / petak (m), 0 = mati; yz arah angin, w kekuatan
uniform vec4 uRain;         // x hujan 0..1 (0 = tanpa peta), y pengali kemiringan, w ragam kemiringan tetes kecil
#include "water_shore.glsl"
uniform vec4 uLens;         // muka air di depan lensa: x tinggi (m) di kamera, yz kemiringan, w 0 = lensa di atas air, 1 = terendam, 2 = setengah
uniform vec4 uBody;         // air di kamera: x jenis (1 + keterbukaan, 3 kolam), y tinggi rata-rata (m), z tebal meniskus di lensa (m), w nomor frame

vec3 rayAt(vec2 uv) { vec2 q = (uv * 2.0 - 1.0) * vec2(uCR.w, uCU.w); return uCF.xyz + uCR.xyz * q.x + uCU.xyz * q.y; }   // panjang 1 di arah pandang
float viewZw(float zw) { return zw >= 0.99999 ? 1.0e5 : uP.x * uP.y / max(uP.y - zw * (uP.y - uP.x), 1e-6); }
float viewZ(ivec2 p) { return viewZw(texelFetch(uDepth, p, 0).r); }
// kedalaman di antara piksel: kedalaman jendela linear di layar untuk bidang datar, jadi interpolasinya tepat. Di tepi benda: piksel terdekat
float viewZs(vec2 uv)
{
    vec2 g = uv * uSz.xy - 0.5, b = floor(g), f = g - b;
    vec4 d = textureGather(uDepth, (b + 1.0) * uSz.zw);
    float a = viewZw(min(min(d.x, d.y), min(d.z, d.w))), c = viewZw(max(max(d.x, d.y), max(d.z, d.w)));
    if(c > a * 1.15 + 0.2) return viewZw(f.y > 0.5 ? (f.x > 0.5 ? d.y : d.x) : (f.x > 0.5 ? d.z : d.w));
    return viewZw(mix(mix(d.w, d.z, f.x), mix(d.x, d.y, f.x), f.y));
}

// radiansi sebelum air di piksel q: adegan tanpa lapisan yang digambar sesudah air. post = lapisan itu, Tp = transmisinya
vec3 under(ivec2 q, out vec3 post, out float Tp)
{
    ivec2 r = q + ivec2(uP.zw);
    vec4 S = texelFetch(uScene, q, 0), c = texelFetch(uRT, r, 0);
    Tp = clamp(c.a, 0.0, 1.0);
    float Tt = clamp(texelFetch(uLayer, r, 0).a, 0.0, 1.0);
    if(S.a < 0.5)
    {
        // tanpa permukaan (dasar di luar jarak pandang): di belakang lapisan hanya langit bawah horizon
        vec3 b = physSrgbExt(vec3(physPreShoulder(vec3(physBackdrop(physLights(), normalize(rayAt((vec2(q) + 0.5) * uSz.zw))).rgb))));
        post = max(c.rgb - Tp * b - 0.004, 0.0);
    }
    else
    {
        float T0 = clamp(Tt / max(Tp, 1e-3), 0.0, 1.0);                    // transmisi lapisan sebelum air (tanaman, kabut tepi)
        if(T0 > 0.99) post = c.rgb;
        else if(Tp > 0.99) post = vec3(0.0);
        else post = max(c.rgb - Tp * (1.0 - T0) * (S.rgb - c.rgb) / max(Tt, 0.02), 0.0);
    }
    return physLinearExt(max(S.rgb - post, 0.0) / max(Tp, 0.05)) / exp2(float(PHYS_EV_COMP));
}
// sama, di antara piksel: disaring halus kalau tidak ada lapisan di sana. T = transmisi lapisannya
vec3 underAt(vec2 u, out float T)
{
    vec3 post, c = under(ivec2(u * uSz.xy), post, T);
    return T > 0.99 && dot(post, vec3(1.0)) < 1e-3 ? physLinearExt(textureLod(uScene, u, 0.0).rgb) / exp2(float(PHYS_EV_COMP)) : c;
}
// kemiringan riak di titik dunia xy, jejak piksel fp (m). z = ragam yang tidak terurai
vec3 ripples(vec2 w, float fp, float mss)
{
    const float WT[4] = float[4](0.24, 0.22, 0.20, 0.14);                  // sisanya riak kapiler di bawah petak terkecil
    vec3 r = vec3(0.0, 0.0, 0.20 * mss);
    for(int i = 0; i < 4; ++i)
    {
        vec2 d = uWave[i].xy, uv = vec2(dot(w, d), dot(w, vec2(-d.y, d.x))) - uWave[i].zw;
        float k = length(d);                                               // 1 / panjang petak
        vec4 s = textureLod(uWaves, vec3(uv, 0.0), max(log2(fp * k * 256.0), 0.0));
        float a = WT[i] * mss; d /= k;
        r.xy += sqrt(a) * (d * s.x + vec2(-d.y, d.x) * s.y);
        r.z += a * max(s.z - dot(s.xy, s.xy), 0.0);
    }
    return r;
}
// riak tetes hujan: dua petak (2 m & 2,74 m, diputar) dijumlahkan. xy kemiringan, z ragam yang tidak terurai, w percikan
vec4 rainRipples(vec2 w, float fp, float open)
{
    vec4 r = vec4(0.0, 0.0, uRain.w * open, 0.0);
    if(uRain.x <= 0.0 || open <= 0.0) return r;
    vec2 u = vec2(0.8 * w.x + 0.6 * w.y, 0.8 * w.y - 0.6 * w.x) * 0.365 + 0.41;
    vec4 a = textureLod(uDyn, vec3(w * 0.5, 1.0), max(log2(fp * 128.0), 0.0)), b = textureLod(uDyn, vec3(u, 1.0), max(log2(fp * 93.4), 0.0));
    b.xy = vec2(0.8 * b.x - 0.6 * b.y, 0.6 * b.x + 0.8 * b.y);
    float k = uRain.y * open;
    r.xy = (a.xy + b.xy) * k; r.z += max(a.z + b.z - dot(a.xy, a.xy) - dot(b.xy, b.xy), 0.0) * k * k; r.w = (a.w + b.w) * open * min(uRain.y, 1.0);
    return r;
}
// permukaan air di uv: rata-rata 4 texel air (tepi: yang ada saja). w = jenis texel terdekat
vec4 surfaceAt(vec2 uv)
{
    vec2 sz = vec2(textureSize(uSurf, 0)), g = uv * sz - 0.5; ivec2 b = ivec2(floor(g)), m = ivec2(sz) - 1; vec2 f = g - vec2(b);
    vec4 a = vec4(0.0); float sw = 0.0, bw = 0.0, kind = 0.0;
    for(int i = 0; i < 4; ++i)
    {
        ivec2 d = ivec2(i & 1, i >> 1); vec4 s = texelFetch(uSurf, clamp(b + d, ivec2(0), m), 0);
        if(s.w <= 0.0) continue;
        float w = (d.x == 1 ? f.x : 1.0 - f.x) * (d.y == 1 ? f.y : 1.0 - f.y) + 1e-4;
        if(w > bw) { bw = w; kind = s.w; }
        a += s * w; sw += w;
    }
    return sw > 0.0 ? vec4(a.xyz / sw, kind) : vec4(0.0);
}

// seberapa jauh (m) titik lensa di uv di atas muka air
float lensSide(vec2 uv) { vec3 q = rayAt(uv) * uP.x; return uCam.z + q.z - uLens.x - dot(uLens.yz, q.xy); }

// pola cahaya di titik dasar: q = tempat sinarnya masuk di permukaan (m), path = jalan sinar di dalam air (m), fp = tapak piksel (m).
// Cahaya hanya terkumpul: rata-ratanya 1. Yang mengaburkan: riak kapiler, hamburan air (b per m), piringan matahari, tapak piksel
float causticAt(vec2 q, float path, float mss, float b, float fp)
{
    if(uCaustic.x <= 0.0) return 1.0;
    float X = 0.25 * path * sqrt(0.8 * mss) * uCaustic.x;                  // geseran rata-rata (petak); peta: 0,0025 x 2,5^i
    float i = clamp(log2(max(X, 1e-6) / 0.0025) * 0.756471, 0.0, 3.0), over = max(X * X - 0.0390625 * 0.0390625, 0.0);
    vec4 w = max(1.0 - abs(vec4(i) - vec4(0.0, 1.0, 2.0, 3.0)), 0.0);
    float blur = sqrt(0.0125 * mss * path * path + 2.2e-5 * path * path) * uCaustic.x;
    float lod = log2(max(max(fp * uCaustic.x, 2.0 * sqrt(blur * blur + over)) * 256.0, 1.0));      // tingkat mip L merata-ratakan sigma ~ 2^L / 2 texel
    vec2 u = vec2(dot(q, uCaustic.yz), dot(q, vec2(-uCaustic.z, uCaustic.y))) * uCaustic.x;
    // dua potongan berbeda dari petak yang sama, bergantian tempat: pengulangan 4 m tidak terbaca dari atas
    float m = smoothstep(0.35, 0.65, 0.5 + 0.25 * (sin(q.x * 0.61 + 1.3 * sin(q.y * 0.37)) + sin(q.y * 0.53 + 1.7 * sin(q.x * 0.29 + 1.0))));
    float c = mix(dot(textureLod(uDyn, vec3(u, 0.0), lod), w), dot(textureLod(uDyn, vec3(vec2(0.8 * u.x + 0.6 * u.y, 0.8 * u.y - 0.6 * u.x) + 0.37, 0.0), lod), w), m);
    return max(1.0 + (c - 1.0) * min(X / 0.0025, 1.0) * exp(-b * path) * uCaustic.w, 0.0);
}
// normal benda di uv dari kedalaman 2 x 2 piksel, menghadap kamera
vec3 bedNormal(vec2 uv)
{
    vec2 b = floor(uv * uSz.xy - 0.5) + 0.5; vec4 d = textureGather(uDepth, (b + 0.5) * uSz.zw);
    vec3 p = rayAt(b * uSz.zw) * viewZw(d.w), x = rayAt((b + vec2(1.0, 0.0)) * uSz.zw) * viewZw(d.z) - p, y = rayAt((b + vec2(0.0, 1.0)) * uSz.zw) * viewZw(d.x) - p;
    vec3 n = cross(x, y); float l = length(n);
    return l > 1e-12 ? n * (dot(n, p) > 0.0 ? -1.0 : 1.0) / l : vec3(0.0, 0.0, 1.0);
}

// busa: hamburan putih gelembung, cahaya dari atas
vec3 foamColor(float thick, vec3 E) { return E * (PHYS_INV_PI * mix(0.42, 0.85, thick)); }

// cahaya yang sampai di benda sedalam D (bed relatif kamera, di uv) dibanding yang sudah dihitung dunia seolah tanpa air: bagian
// langsung menurut arah permukaannya & bayangannya sendiri, dikumpulkan riak (kaustik); bagian langit menyebar
vec3 downLight(PhysLights L, vec3 bed, vec2 uv, float D, vec3 K, float mss, float b, float mu)
{
    bool sunny = L.sun.g * L.sunDir.z >= L.moon.g * L.moonDir.z; vec3 l = sunny ? L.sunDir : L.moonDir, n = bedNormal(uv), Sn = sunny ? L.sun : L.moon;
    float shF = physCloudShadow(bed); bool shIn;
#if IRIS_SHADOWS
    shF *= physShadow(physShadowCoord(uCam.xyz + bed), n, shIn);
#endif
    vec3 Fd = Sn * (max(dot(n, l), 0.0) * shF), Fs = vec3(L.sky) * (0.5 + 0.5 * n.z) + 1e-7;      // 1e-7: gelap total = redup seperti cahaya langit
    float path = D / mu, t = length(bed);
    float c = causticAt(uCam.xy + bed.xy + l.xy * (D / (1.333 * mu)), path, mss, b, uCam.w * t / sqrt(max(abs(dot(n, bed / t)), 0.02)));
    return (Fd * c * exp(-K * path) + Fs * exp(-K * (D * 1.2))) / (Fd + Fs);
}
