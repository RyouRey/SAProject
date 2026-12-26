// noise.cpp - lihat noise.h
#include "dx/noise.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace iris::dx {

namespace {

inline uint32_t Hash(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}
inline uint32_t Hash3(int x, int y, int z, uint32_t s) { return Hash((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u ^ s * 2654435761u); }
inline float U(uint32_t h) { return (float)(h >> 8) * (1.0f / 16777216.0f); }
inline float Fade(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }
inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float Clamp(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
inline int   Wrap(int i, int n) { i %= n; return i < 0 ? i + n : i; }

float Grad(int x, int y, int z, float fx, float fy, float fz, uint32_t s)
{
    uint32_t h = Hash3(x, y, z, s);
    float a = U(h) * 6.2831853f, c = U(Hash(h)) * 2.0f - 1.0f, r = sqrtf(1.0f - c * c);
    return cosf(a) * r * fx + sinf(a) * r * fy + c * fz;
}
// Perlin berulang tiap n sel, kira-kira -1..1
float Perlin(float x, float y, float z, int n, uint32_t s)
{
    int xi = (int)floorf(x), yi = (int)floorf(y), zi = (int)floorf(z);
    float fx = x - xi, fy = y - yi, fz = z - zi, u = Fade(fx), v = Fade(fy), w = Fade(fz);
    float q[8];
    for(int i = 0; i < 8; ++i)
    {
        int dx = i & 1, dy = (i >> 1) & 1, dz = i >> 2;
        q[i] = Grad(Wrap(xi + dx, n), Wrap(yi + dy, n), Wrap(zi + dz, n), fx - dx, fy - dy, fz - dz, s);
    }
    float a = Lerp(Lerp(q[0], q[1], u), Lerp(q[2], q[3], u), v), b = Lerp(Lerp(q[4], q[5], u), Lerp(q[6], q[7], u), v);
    return Lerp(a, b, w) * 1.55f;
}
// jarak ke titik acak terdekat (sel), berulang tiap n sel; F1 & F2
void Worley(float x, float y, float z, int n, uint32_t s, bool flat, float* f1, float* f2)
{
    int xi = (int)floorf(x), yi = (int)floorf(y), zi = (int)floorf(z);
    float a = 9.0f, b = 9.0f;
    for(int k = flat ? 0 : -1; k <= (flat ? 0 : 1); ++k) for(int j = -1; j <= 1; ++j) for(int i = -1; i <= 1; ++i)
    {
        uint32_t h = Hash3(Wrap(xi + i, n), Wrap(yi + j, n), Wrap(zi + k, n), s);
        float px = xi + i + U(h) - x, py = yi + j + U(Hash(h ^ 0x51u)) - y, pz = flat ? 0.0f : zi + k + U(Hash(h ^ 0xA7u)) - z;
        float d = px * px + py * py + pz * pz;
        if(d < a) { b = a; a = d; } else if(d < b) b = d;
    }
    *f1 = sqrtf(a);
    if(f2) *f2 = sqrtf(b);
}
inline uint8_t B(float v) { return (uint8_t)(Clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); }

} // namespace

void MakeShape(uint8_t* rg)
{
    const int N = kShapeN;
    for(int z = 0; z < N; ++z) for(int y = 0; y < N; ++y) for(int x = 0; x < N; ++x)
    {
        float u = (float)x / N, v = (float)y / N, w = (float)z / N;
        float p = 0.0f, amp = 0.55f;
        for(int o = 0, n = 4; o < 4; ++o, n *= 2, amp *= 0.5f) p += Perlin(u * n, v * n, w * n, n, 11u + o) * amp;
        p = Clamp(p * 0.5f + 0.5f, 0.0f, 1.0f);
        float a, b, c;
        Worley(u * 4, v * 4, w * 4, 4, 3u, false, &a, nullptr);
        Worley(u * 8, v * 8, w * 8, 8, 5u, false, &b, nullptr);
        Worley(u * 16, v * 16, w * 16, 16, 7u, false, &c, nullptr);
        float cell = (1.0f - Clamp(a, 0, 1)) * 0.60f + (1.0f - Clamp(b, 0, 1)) * 0.27f + (1.0f - Clamp(c, 0, 1)) * 0.13f;
        // gumpalan bulat: Perlin diangkat oleh sel (Perlin-Worley)
        float s = Clamp((p - (0.62f - cell) * 0.75f) * 1.25f, 0.0f, 1.0f);
        uint8_t* o = rg + ((z * N + y) * N + x) * 2;
        o[0] = B(s);
        o[1] = B((1.0f - Clamp(b, 0, 1)) * 0.45f + (1.0f - Clamp(c, 0, 1)) * 0.55f);
    }
}

void MakeNoise(uint8_t* rgba)
{
    const int N = kNoiseN;
    float* r = (float*)malloc(sizeof(float) * N * N);
    float lo = 1e9f, hi = -1e9f;
    for(int y = 0; y < N; ++y) for(int x = 0; x < N; ++x)
    {
        float u = (float)x / N, v = (float)y / N, p = 0.0f, amp = 0.5f;
        for(int o = 0, n = 5; o < 5; ++o, n *= 2, amp *= 0.52f) p += Perlin(u * n, v * n, 0.5f, n, 101u + o) * amp;
        r[y * N + x] = p; lo = fminf(lo, p); hi = fmaxf(hi, p);
    }
    for(int y = 0; y < N; ++y) for(int x = 0; x < N; ++x)
    {
        float u = (float)x / N, v = (float)y / N, a, b, c, d;
        Worley(u * 12, v * 12, 0, 12, 21u, true, &a, &b);
        Worley(u * 29, v * 29, 0, 29, 23u, true, &c, &d);
        float h = 0.0f, amp = 0.5f;
        for(int o = 0, n = 32; o < 3; ++o, n *= 2, amp *= 0.6f) h += Perlin(u * n, v * n, 0.5f, n, 201u + o) * amp;
        uint8_t* o = rgba + (y * N + x) * 4;
        o[0] = B((r[y * N + x] - lo) / (hi - lo));
        o[1] = B((1.0f - Clamp((b - a) * 2.4f, 0, 1)) * 0.6f + (1.0f - Clamp((d - c) * 2.2f, 0, 1)) * 0.4f);     // jaring busa
        o[2] = (uint8_t)(Hash3(x, y, 9, 77u) >> 24);
        o[3] = B(h * 0.5f + 0.5f);
    }
    free(r);
}

void MakeWaves(uint8_t* rgba)
{
    const int N = kWaveN, K = 48;
    float* h = (float*)calloc((size_t)N * N, sizeof(float));
    // jumlah gelombang sinus dengan bilangan bulat periode per petak (berulang), arah menyebar di sekitar angin
    for(int k = 0; k < K; ++k)
    {
        uint32_t a = Hash(900u + k), b = Hash(a), c = Hash(b);
        float f = 2.0f + powf((float)k / K, 1.4f) * 26.0f, th = (U(a) - 0.5f) * 3.6f + 0.6f;
        int kx = (int)lrintf(cosf(th) * f), ky = (int)lrintf(sinf(th) * f);
        if(!kx && !ky) kx = 2;
        float fr = sqrtf((float)(kx * kx + ky * ky)), amp = 1.0f / powf(fr, 1.35f), ph = U(b) * 6.2831853f;
        (void)c;
        float* cx = (float*)malloc(sizeof(float) * N * 2);
        for(int x = 0; x < N; ++x) { float t = 6.2831853f * kx * x / N; cx[x * 2] = cosf(t); cx[x * 2 + 1] = sinf(t); }
        for(int y = 0; y < N; ++y)
        {
            float t = 6.2831853f * ky * y / N + ph, cy = cosf(t), sy = sinf(t);
            for(int x = 0; x < N; ++x)
            {
                float s = cx[x * 2 + 1] * cy + cx[x * 2] * sy;       // sin(a + b)
                h[y * N + x] += amp * (1.0f - fabsf(s)) * 1.3f * (k & 1 ? 1.0f : 0.0f) + amp * s * (k & 1 ? 0.0f : 1.0f);
            }
        }
        free(cx);
    }
    float lo = 1e9f, hi = -1e9f, mg = 0.0f;
    for(int i = 0; i < N * N; ++i) { lo = fminf(lo, h[i]); hi = fmaxf(hi, h[i]); }
    for(int y = 0; y < N; ++y) for(int x = 0; x < N; ++x)
    {
        float gx = h[y * N + Wrap(x + 1, N)] - h[y * N + Wrap(x - 1, N)], gy = h[Wrap(y + 1, N) * N + x] - h[Wrap(y - 1, N) * N + x];
        mg += gx * gx + gy * gy;
    }
    float gs = 0.16f / sqrtf(mg / (N * N) * 0.5f);       // simpangan baku kemiringan 0.16 (skala 0.5 = 1)
    for(int y = 0; y < N; ++y) for(int x = 0; x < N; ++x)
    {
        float gx = h[y * N + Wrap(x + 1, N)] - h[y * N + Wrap(x - 1, N)], gy = h[Wrap(y + 1, N) * N + x] - h[Wrap(y - 1, N) * N + x];
        // kaustik: garis terang di batas sel dua lapis yang berkelok
        float u = (float)x / N, v = (float)y / N, a, b;
        float wx = sinf(6.2831853f * (v * 2 + u)) * 0.09f, wy = sinf(6.2831853f * (u * 2 - v)) * 0.09f;
        Worley((u + wx * 0.3f) * 9 + 9, (v + wy * 0.3f) * 9 + 9, 0, 9, 41u, true, &a, &b);
        float cz = powf(Clamp(a, 0, 1), 2.6f);
        uint8_t* o = rgba + (y * N + x) * 4;
        o[0] = B(gx * gs + 0.5f); o[1] = B(gy * gs + 0.5f);
        o[2] = B((h[y * N + x] - lo) / (hi - lo));
        o[3] = B(cz);
    }
    free(h);
}

} // namespace iris::dx
