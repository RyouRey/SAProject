// cloud.glsl - kerapatan awan volumetrik (CLOUDS.md), dipakai pass volume cahaya & peta awan.
//   kerangka awan : q = posisi dunia - geseran angin (m), jadi pola diam di kerangka ini dan bergerak bersama angin
//   tutupan       : peta 2D berdistribusi rata; ambangnya = tutupan awan WorldState
//   bentuk        : dasar rata di ketinggian kondensasi, puncak membulat setinggi kekuatan lokal, lalu dikikis noise 3D
//   air           : kandungan air naik dari dasar (adiabatik) -> ekstingsi sigma x (0.4 .. 1)
#ifndef IRIS_CLOUD_GLSL
#define IRIS_CLOUD_GLSL 1
#include "physics.glsl"

layout(binding = 0) uniform highp sampler2D uWeather;     // r tutupan, g tinggi puncak, b cirrus
layout(binding = 1) uniform highp sampler3D uShape;       // noise bentuk
layout(binding = 2) uniform highp sampler3D uDetail;      // noise rincian
uniform highp vec4 uC0;     // x dasar (m), y tebal (m), z ekstingsi (1/m), w stratus 0..1
uniform highp vec4 uC1;     // x ambang tutupan, y 1 / lebar, z kikisan rincian, w evolusi (m)
uniform highp vec4 uC2;     // xy arah angin, z miring puncak (m), w kosong
uniform highp vec4 uL0;     // xyz arah ke cahaya utama, w elevasi z minimum yang dipakai

const highp float CL_PERIOD = 10240.0;                    // = math/cloud
const highp float CL_SHAPE  = CL_PERIOD / 6.0;
const highp float CL_DETAIL = CL_SHAPE / 8.0;
const highp float CL_VOXEL  = CL_SHAPE / 128.0;           // m per voxel noise bentuk (rincian: 1/4-nya)

// kekuatan awan kolom q (0 = langit) & tinggi puncak relatif
highp vec2 cloudColumn(highp vec2 q, highp float lod)
{
    highp vec4 w = textureLod(uWeather, q / CL_PERIOD, lod);
    highp float c = clamp((w.r - uC1.x) * uC1.y, 0.0, 1.0);
    // cumulus: puncak setinggi kekuatan kolom (kubah); stratus: lembaran rata bergelombang
    highp float top = mix((0.30 + 0.70 * w.g) * c, 0.55 + 0.45 * w.g, uC0.w);
    return vec2(c, top);
}
// kerapatan tanpa rincian 0..1 di tinggi relatif h
highp float cloudShape(highp vec3 q, highp float h, highp vec2 col, highp float lod)
{
    highp float v = 1.0 - h / max(col.y, 0.04);
    if(v <= 0.0 || col.x <= 0.0) return 0.0;
    highp float prof = smoothstep(0.0, mix(0.06, 0.14, uC0.w), h) * smoothstep(0.0, mix(0.45, 0.30, uC0.w), v);
    highp float k = prof * mix(min(col.x * 1.25, 1.0), 0.55 + 0.45 * col.x, uC0.w);
    highp float s = textureLod(uShape, vec3(q.xy, q.z - uC1.w) / CL_SHAPE, lod).r;
    s = mix(s, 0.4 + 0.6 * s, smoothstep(0.65, 0.9, uC0.w) * smoothstep(0.6, 1.0, k));     // nimbostratus & stratus menyambung: tanpa rongga besar di dalamnya
    return clamp((s - (1.0 - k)) / max(k, 1e-3), 0.0, 1.0) * smoothstep(0.0, 0.25, k);
}
highp vec3 cloudPos(highp vec3 q, highp float h) { return vec3(q.xy - uC2.xy * (uC2.z * h), q.z); }
highp float cloudWater(highp float h) { return 0.4 + 0.6 * sqrt(clamp(h * 1.6, 0.0, 1.0)); }
// kikisan rincian e (0..1) pada kerapatan d
highp float cloudErode(highp float d, highp float e)
{
    highp float k = uC1.z * e * (1.0 - 0.4 * d);
    return clamp((d - k) / (1.0 - k) * 1.7, 0.0, 1.0);
}
// noise rincian di p, ld = tingkat mip
highp float cloudDetail(highp vec3 p, highp float ld)
{
    highp vec3 pd = vec3(p.xy, p.z - uC1.w * 2.0) / CL_DETAIL;
    return textureLod(uDetail, pd * 0.3137, clamp(ld - 1.67, 0.0, 4.0)).r * 0.6 + textureLod(uDetail, pd, clamp(ld, 0.0, 4.0)).r * 0.4;
}
// kikisan tepi dari noise n: gumpalan di atas, serabut di dasar; k = ketegasan lekuk
highp float cloudEdge(highp vec3 p, highp float h, highp float n, highp float k)
{
    n = clamp(0.48 + (n - 0.48) * mix(k, 1.0 + (k - 1.0) * 0.18, uC0.w), 0.0, 1.0);
    return mix(n, 1.0 - n, clamp(h * 6.0, 0.0, 1.0));
}
// kerapatan kasar (volume cahaya, bayangan sendiri dekat): rincian diganti kikisan rata-ratanya
highp float cloudCoarse(highp vec3 q, highp float h, highp float lod)
{
    if(h <= 0.0 || h >= 1.0) return 0.0;
    highp vec3 p = cloudPos(q, h);
    highp vec2 col = cloudColumn(p.xy, max(lod - 0.6, 0.0));
    if(col.x <= 0.0) return 0.0;
    return cloudErode(cloudShape(p, h, col, lod), 0.45) * cloudWater(h);
}

#ifdef IRIS_CLOUD_MARCH
// ---------------------------------------------------------------- sinar pandang menembus lapisan awan
layout(binding = 4) uniform highp sampler3D uVol;         // volume cahaya
uniform highp vec4 uO;      // xyz kamera (dunia), w jitter 0..1
uniform highp vec4 uW;      // xy geseran angin (m), z jarak pandang awan terjauh (m), w kedalaman optik cirrus
uniform highp vec4 uES;     // rgb iradiansi cahaya utama di ketinggian awan / acuan, w 1 / (exposure x acuan)
uniform highp vec4 uEA;     // rgb iradiansi langit cerah / acuan, w ketinggian acuan geser (m)
uniform highp vec4 uEG;     // rgb iradiansi pantulan tanah / acuan, w ketinggian cirrus (m)

highp float cloudHG(highp float mu, highp float g) { highp float d = 1.0 + g * g - 2.0 * g * mu; return 0.0795775 * (1.0 - g * g) / (d * sqrt(d)); }
highp float cloudIGN(highp vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }     // jitter: tetangga tersebar rata
// jarak ke ketinggian h dari z0 pada sin elevasi s (Bumi bulat): x akar terdekat, y akar terjauh (< 0 = tidak kena)
highp vec2 cloudHit(highp float z0, highp float h, highp float s)
{
    highp float k = (1.0 - s * s) * 1.5696e-7, dh = h - z0, disc = s * s + 2.0 * k * dh;     // tinggi(t) = z0 + s t + k t^2 / 2
    if(disc < 0.0) return vec2(-1.0);
    highp float r = sqrt(disc);
    if(dh >= 0.0) return vec2(2.0 * dh / max(s + r, 1e-9), -1.0);
    if(s >= 0.0) return vec2(-1.0);
    return vec2(2.0 * dh / (s - r), (-s + r) / max(k, 1e-12));
}
// bagian sinar di dalam lapisan [dasar, puncak]; y <= x = tidak kena
highp vec2 cloudSpan(highp float z0, highp float s)
{
    highp float lo = uC0.x, hi = uC0.x + uC0.y;
    if(z0 < lo) return s < 0.0 ? vec2(0.0) : vec2(cloudHit(z0, lo, s).x, cloudHit(z0, hi, s).x);
    if(z0 <= hi)
    {
        if(s < 0.0) { highp float t = cloudHit(z0, lo, s).x; if(t >= 0.0) return vec2(0.0, t); }
        return vec2(0.0, cloudHit(z0, hi, s).x);
    }
    highp vec2 a = cloudHit(z0, hi, s);
    if(a.x < 0.0) return vec2(0.0);
    highp float b = cloudHit(z0, lo, s).x;
    return vec2(a.x, b >= 0.0 ? b : a.y);
}
// udara di depan / di antara awan: cerah kalau kamera di atas lapisan (di bawahnya langit mendung)
highp vec3 cloudAir(highp vec3 v)
{
    highp vec3 J = physSkyMap(physLights(), v);
#if IRIS_SKY
    J = mix(J, physSkyClear(v) * ckWallQ.w, smoothstep(uC0.x + 0.5 * uC0.y, uC0.x + uC0.y, uO.z));
#endif
    return J * uES.w;
}
// awan rendah sepanjang v dari t0 ke t1 dengan langkah s0 + s1 t; fine < 1: langkah itu hanya untuk ruang kosong, di dalam awan
// dikalikan fine (mundur satu langkah begitu bertemu awan, jadi tepinya tepat). Keluaran rgb radiansi / acuan (sesudah udara), a transmisi;
// dist = jarak rata-rata awan yang terlihat (m)
highp vec4 cloudMarch(highp vec3 v, highp float t0, highp float t1, highp float s0, highp float s1, highp float fine, highp float jitter, highp float footprint,
                      highp vec3 J, out highp float dist)
{
    highp float muS = dot(v, uL0.xyz), phase = mix(cloudHG(muS, 0.82), cloudHG(muS, -0.25), 0.25);
    highp vec3 Lsum = vec3(0.0);
    highp float T = 1.0, wd = 0.0, wt = 0.0, ds = s0 + s1 * t0, t = t0 + min(ds, t1 - t0) * jitter;
    const highp float S = CL_PERIOD / 24576.0;
    bool in_ = fine >= 1.0; int miss = 0;
    for(int i = 0; i < 110; ++i)
    {
        if(t >= t1 || T < 0.01) break;
        ds = (s0 + s1 * t) * (in_ ? fine : 1.0);
        highp float shape = 0.0;
        highp float w = min(ds, t1 - t + ds * 0.5);                                 // langkah terakhir tidak melewati batas (benda / tepi)
        // tinggi di atas tanah (Bumi bulat) & posisi di kerangka awan
        highp float alt = uO.z + v.z * t + (1.0 - v.z * v.z) * t * t * 7.848e-8, h = (alt - uC0.x) / uC0.y;
        if(h > 0.0 && h < 1.0)
        {
            highp vec3 q = vec3(uO.xy + v.xy * t - uW.xy, h * uC0.y), p = cloudPos(q, h);
            highp float lod = clamp(log2(max(footprint * t, ds * 0.15) / CL_VOXEL), 0.0, 5.0);
            highp vec2 col = cloudColumn(p.xy, max(lod - 0.6, 0.0));
            if(col.x > 0.0)
            {
                highp float d = cloudShape(p, h, col, lod);
                shape = d;
                if(!in_ && d > 0.0) { t = max(t - ds * (1.0 - fine * jitter), t0); in_ = true; miss = 0; continue; }
                if(d > 0.0)
                {
                    highp float near = 1.0 - smoothstep(12.0 * S, 60.0 * S, footprint * t), e = 0.48, lump = 1.0;
                    if(near > 0.0)
                    {
                        highp float ld = log2(max(footprint * t, ds * 0.05) / (CL_VOXEL * 0.25)), n = cloudDetail(p, ld);
                        // dekat kamera (terbang): satu skala lebih halus, dan kepadatan yang bergumpal (gerak terasa di dalam awan)
                        highp float cl = fine < 1.0 ? 1.0 - smoothstep(80.0, 320.0, t) : 0.0;
                        if(cl > 0.0)
                        {
                            highp float n3 = textureLod(uDetail, vec3(p.xy, p.z - uC1.w * 2.0) * (3.71 / CL_DETAIL) + 0.37, clamp(ld + 1.9, 0.0, 4.0)).r;
                            n = mix(n, n * 0.72 + n3 * 0.28, cl); lump = mix(1.0, 0.35 + 1.3 * n, cl);
                        }
                        // dilihat dari dekat: lekuk lebih tegas; jauh: rata-ratanya
                        e = mix(e, cloudEdge(p, h, n, mix(2.1, 1.0, smoothstep(500.0, 2500.0, t))), near);
                    }
                    d = cloudErode(d, e) * cloudWater(h) * lump;
                }
                if(d > 0.002)
                {
                    // ekstingsi diskalakan bersama ukuran awan; di dekat kamera nilai aslinya (jarak pandang di dalam awan ~80 m)
                    highp float sig = d * uC0.z * mix(S, 1.0, smoothstep(30.0, 250.0, t));
                    highp vec2 tau = textureLod(uVol, vec3(q.xy / CL_PERIOD, h), 0.0).rg;
                    // bayangan sendiri jarak dekat (volume cahaya ~40 m): dua sampel ke arah cahaya
                    highp vec3 l1 = q + uL0.xyz * (45.0 * S), l2 = q + uL0.xyz * (140.0 * S), vf = q + uL0.xyz * (200.0 * S);
                    highp float near2 = (cloudCoarse(l1, l1.z / uC0.y, lod) * (80.0 * S) + cloudCoarse(l2, l2.z / uC0.y, max(lod, 1.0)) * (120.0 * S)) * uC0.z;
                    highp float far = textureLod(uVol, vec3(vf.xy / CL_PERIOD, vf.z / uC0.y), 0.0).r * step(vf.z, uC0.y);
                    highp float ts = mix(tau.r, near2 + far, 0.7);
                    // tunggal (tepi perak di dekat matahari) + multi: di permukaan awan tebal ~E/(4 pi) x 3.5 (albedo ~0.8); orde
                    // rendah hilang seperti exp(-0.5 tau) (sebaran ke depan masih searah sinar), sisanya berdifusi,
                    // 1 / (1 + 0.75 (1 - g) tau). Cumulus yang terpisah bocor ke samping: albedo lebih kecil
                    highp float ms = (0.06 * exp(-0.5 * ts) + 0.24 / (1.0 + 0.11 * ts)) * mix(0.85, 1.0, uC0.w) * (0.5 + 0.5 * min(d * 3.0, 1.0));
                    highp vec3 Ss = uES.rgb * (phase * exp(-ts) + ms);
                    Ss += uEA.rgb * (0.255 / (1.0 + 0.11 * tau.g));
                    Ss += uEG.rgb * (0.16 * exp(-2.0 * h));
                    highp float tr = exp(-sig * w), a = T * (1.0 - tr);
                    Lsum += Ss * a;
                    T *= tr; wd += a * t; wt += a;
                }
            }
        }
        if(fine < 1.0 && in_) { miss = shape > 0.0 ? 0 : miss + 1; if(float(miss) * fine > 1.1) in_ = false; }
        t += ds;
    }
    dist = wt > 0.0 ? wd / wt : t1;
    if(wt > 0.0)
    {
        // udara sampai awan jauh: jaraknya ikut skala awan, supaya awan di horizon larut seperti yang sesungguhnya
        highp vec3 Ta = vec3(physTransmittance(v * (dist * mix(1.0, 1.0 / S, smoothstep(800.0, 6000.0, dist))), uO.z));
        Lsum = Lsum * Ta + J * (1.0 - Ta) * (1.0 - T);
    }
    if(T < 0.012) T = 0.0;
    return vec4(Lsum, T);
}
// cirrus: kristal es tipis, satu lapisan di belakang awan rendah r
highp vec4 cloudCirrus(highp vec4 r, highp vec3 v, highp float footprint, highp vec3 J)
{
    if(uW.w <= 0.0 || r.a <= 0.0 || v.z <= 0.0) return r;
    highp float t = cloudHit(uO.z, uEG.w, v.z).x, muS = dot(v, uL0.xyz);
    if(t > 180000.0) return r;
    const highp float P = 41779.0;
    highp vec2 q = uO.xy + v.xy * t - uW.xy * 2.0;
    highp float lod = clamp(log2(footprint * t / 48.0), 0.0, 7.0);
    highp float c = textureLod(uWeather, q / P, lod).b * (0.35 + 0.65 * smoothstep(0.35, 0.75, textureLod(uWeather, q / (P * 1.7) + 0.21, lod + 3.0).g));
    highp float tau = uW.w * c / max(v.z, 0.12), a = 1.0 - exp(-tau);
    highp vec3 S = uES.rgb * (mix(cloudHG(muS, 0.80), cloudHG(muS, 0.2), 0.45) + 0.03) + uEA.rgb * 0.16 + uEG.rgb * 0.08;
    highp vec3 Ta = vec3(physTransmittance(v * t, uO.z));
    return vec4(r.rgb + r.a * a * (S * Ta + J * (1.0 - Ta)), r.a * (1.0 - a));
}
#endif
#endif
