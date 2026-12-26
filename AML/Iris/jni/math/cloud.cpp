// cloud.cpp - lihat cloud.h
#include "math/cloud.h"
#include "math/physics.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace iris::cloud {

namespace {

inline float Clamp(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float Smooth(float a, float b, float x) { float t = Clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

// jenis awan per cuaca game. Dasar cumulus = tinggi kondensasi: udara kering gurun lebih tinggi. Mendung: stratocumulus;
// hujan: nimbostratus tebal; kabut & badai pasir: stratus. Puncak cumulus biasa ~700-800 m: pesawat bisa ke atasnya.
const Shape kShape[23] =
{
    { 560, 260, 0.110f, 0.00f, 0.10f },  //  0 EXTRASUNNY_LA
    { 500, 440, 0.120f, 0.05f, 0.12f },  //  1 SUNNY_LA
    { 540, 250, 0.096f, 0.05f, 0.08f },  //  2 EXTRASUNNY_SMOG_LA
    { 500, 380, 0.110f, 0.10f, 0.10f },  //  3 SUNNY_SMOG_LA
    { 440, 420, 0.120f, 0.65f, 0.15f },  //  4 CLOUDY_LA
    { 460, 420, 0.120f, 0.15f, 0.12f },  //  5 SUNNY_SF
    { 520, 290, 0.110f, 0.05f, 0.10f },  //  6 EXTRASUNNY_SF
    { 420, 420, 0.120f, 0.75f, 0.15f },  //  7 CLOUDY_SF
    { 420, 920, 0.108f, 0.90f, 0.10f },  //  8 RAINY_SF
    { 420, 250, 0.096f, 1.00f, 0.00f },  //  9 FOGGY_SF
    { 580, 480, 0.120f, 0.00f, 0.15f },  // 10 SUNNY_VEGAS
    { 620, 300, 0.096f, 0.00f, 0.12f },  // 11 EXTRASUNNY_VEGAS
    { 560, 500, 0.120f, 0.50f, 0.20f },  // 12 CLOUDY_VEGAS
    { 560, 320, 0.110f, 0.00f, 0.14f },  // 13 EXTRASUNNY_COUNTRYSIDE
    { 500, 500, 0.120f, 0.05f, 0.14f },  // 14 SUNNY_COUNTRYSIDE
    { 450, 480, 0.120f, 0.60f, 0.15f },  // 15 CLOUDY_COUNTRYSIDE
    { 420, 980, 0.108f, 0.90f, 0.10f },  // 16 RAINY_COUNTRYSIDE
    { 620, 300, 0.096f, 0.00f, 0.12f },  // 17 EXTRASUNNY_DESERT
    { 580, 500, 0.120f, 0.00f, 0.15f },  // 18 SUNNY_DESERT
    { 520, 320, 0.096f, 0.80f, 0.05f },  // 19 SANDSTORM_DESERT
    { 500, 420, 0.120f, 0.30f, 0.10f },  // 20 UNDERWATER
    { 500, 420, 0.120f, 0.10f, 0.10f },  // 21 EXTRACOLOURS_1
    { 500, 420, 0.120f, 0.10f, 0.10f },  // 22 EXTRACOLOURS_2
};

// ---- noise berulang untuk peta tutupan (hash bilangan bulat, hasil sama di semua mesin)
inline uint32_t Hash(uint32_t x, uint32_t y, uint32_t s)
{
    uint32_t h = x * 0x9E3779B1u ^ y * 0x85EBCA77u ^ s * 0xC2B2AE3Du;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return h;
}
inline float H01(uint32_t h) { return (float)(h >> 8) * (1.0f / 16777216.0f); }

float s_Grad[256][2];                                           // 256 arah gradien, diisi CoverageMap
float Perlin(float x, float y, int px, int py, uint32_t seed)   // 0..1 (rata-rata 0.5), berulang tiap px x py sel
{
    const int xi = (int)floorf(x), yi = (int)floorf(y);
    const float fx = x - (float)xi, fy = y - (float)yi;
    auto G = [&](int ix, int iy, float dx, float dy)
    {
        const float* g = s_Grad[Hash((uint32_t)(((ix % px) + px) % px), (uint32_t)(((iy % py) + py) % py), seed) >> 24];
        return g[0] * dx + g[1] * dy;
    };
    auto Q = [](float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); };
    const float u = Q(fx), v = Q(fy);
    const float n = Lerp(Lerp(G(xi, yi, fx, fy), G(xi + 1, yi, fx - 1, fy), u), Lerp(G(xi, yi + 1, fx, fy - 1), G(xi + 1, yi + 1, fx - 1, fy - 1), u), v);
    return 0.5f + 0.7071f * n;
}
float FbmXY(float x, float y, int px, int py, int oct, float gain, uint32_t seed)
{
    float s = 0.0f, a = 1.0f, t = 0.0f;
    for(int i = 0; i < oct; ++i) { s += a * Perlin(x, y, px, py, seed + (uint32_t)i * 17u); t += a; a *= gain; x *= 2.0f; y *= 2.0f; px *= 2; py *= 2; }
    return s / t;
}
float Fbm(float x, float y, int per, int oct, float gain, uint32_t seed) { return FbmXY(x, y, per, per, oct, gain, seed); }
float Worley(float x, float y, int per, uint32_t seed)          // 1 di titik sel, 0 jauh
{
    const int xi = (int)floorf(x), yi = (int)floorf(y);
    float d2 = 4.0f;
    for(int j = -1; j <= 1; ++j) for(int i = -1; i <= 1; ++i)
    {
        const int cx = xi + i, cy = yi + j;
        const uint32_t h = Hash((uint32_t)(((cx % per) + per) % per), (uint32_t)(((cy % per) + per) % per), seed);
        const float dx = (float)cx + H01(h) - x, dy = (float)cy + H01(h * 0x9E3779B1u) - y, d = dx * dx + dy * dy;
        if(d < d2) d2 = d;
    }
    return 1.0f - fminf(sqrtf(d2), 1.0f);
}

} // namespace

Shape Weather(int type) { return kShape[(type < 0 || type > 22) ? 1 : type]; }

Shape Blend(const Shape& a, const Shape& b, float t)
{
    t = Clamp(t, 0.0f, 1.0f);
    return { Lerp(a.base, b.base, t), Lerp(a.thick, b.thick, t), Lerp(a.sigma, b.sigma, t), Lerp(a.strat, b.strat, t), Lerp(a.cirrus, b.cirrus, t) };
}

void Coverage(float C, float strat, float* threshold, float* width)
{
    C = Clamp(C, 0.0f, 1.0f);
    // bagian peta yang boleh berawan: lebih besar dari C karena bentuk 3D mengikis tepinya
    const float area = Clamp(C * Lerp(2.15f, 0.85f, strat) + 0.35f * Smooth(0.85f, 1.0f, C), 0.0f, 1.6f);
    *width = Lerp(fminf(0.45f, 0.10f + area * 0.8f), 0.30f, strat * Smooth(0.3f, 0.7f, C));
    *threshold = 1.0f - area;
}

float DirectGain(float C)
{
    const float t = powf(1.0f - Clamp(C, 0.0f, 1.0f), 1.5f);
    return 1.0f / fmaxf(t, 0.03f);
}

void CoverageMap(uint8_t* out, int n)
{
    float* r = (float*)calloc((size_t)(n * n), sizeof(float));
    if(!r) { memset(out, 128, (size_t)(n * n * 4)); return; }
    for(int i = 0; i < 256; ++i) { const float a = (float)i * 6.2831853f / 256.0f; s_Grad[i][0] = cosf(a); s_Grad[i][1] = sinf(a); }
    for(int y = 0; y < n; ++y) for(int x = 0; x < n; ++x)
    {
        const float u = (x + 0.5f) / n, v = (y + 0.5f) / n;
        // gugus (6-12 km) x sel konveksi (~1.5-2 km) x rincian: cumulus berkelompok dengan celah biru, bukan taburan rata
        const float big = Fbm(u * 3, v * 3, 3, 3, 0.5f, 11), mid = Fbm(u * 14, v * 14, 14, 4, 0.5f, 23);
        const float cell = 0.7f * Worley(u * 16, v * 16, 16, 5) + 0.3f * Worley(u * 37, v * 37, 37, 9);
        r[y * n + x] = 0.50f * (big - 0.5f) * 2.0f + 0.45f * (mid - 0.5f) * 2.0f + 0.62f * cell;
        uint8_t* p = &out[(y * n + x) * 4];
        const float top = Fbm(u * 9 + 0.3f, v * 9 + 0.7f, 9, 2, 0.5f, 71);
        p[1] = (uint8_t)(Clamp((top - 0.5f) * 1.9f + 0.5f, 0.0f, 1.0f) * 255.0f + 0.5f);
        // cirrus: serat panjang searah angin atas (regangan 5:1, ditekuk noise besar)
        const float bend = (Fbm(u * 4, v * 4, 4, 2, 0.5f, 41) - 0.5f) * 0.10f;
        const float fib = FbmXY(u * 6, (v + bend) * 36, 6, 36, 4, 0.62f, 53);
        const float patch = Smooth(0.42f, 0.68f, Fbm(u * 3, v * 3, 3, 3, 0.5f, 97));
        p[2] = (uint8_t)(Clamp((fib - 0.38f) * 2.2f, 0.0f, 1.0f) * patch * 255.0f + 0.5f);
        p[3] = 255;
    }
    // distribusi rata: ambang 1 - A selalu membuka tepat bagian A dari peta
    float lo = r[0], hi = r[0];
    for(int i = 1; i < n * n; ++i) { lo = fminf(lo, r[i]); hi = fmaxf(hi, r[i]); }
    enum { BINS = 4096 };
    static unsigned h[BINS + 1];
    memset(h, 0, sizeof(h));
    const float k = (float)(BINS - 1) / fmaxf(hi - lo, 1e-6f);
    for(int i = 0; i < n * n; ++i) ++h[(int)((r[i] - lo) * k) + 1];
    for(int i = 0; i < BINS; ++i) h[i + 1] += h[i];
    for(int i = 0; i < n * n; ++i)
    {
        const float f = (r[i] - lo) * k; const int b = (int)f;
        const float c = Lerp((float)h[b], (float)h[b + 1], f - (float)b) / (float)(n * n);
        out[i * 4] = (uint8_t)(Clamp(c, 0.0f, 1.0f) * 255.0f + 0.5f);
    }
    free(r);
}

float ShellDistance(float z0, float z1, float s)
{
    const float R = 6.371e6f, H = z1 - z0;
    if(H <= 0.0f) return 0.0f;
    const float b = (R + z0) * s, c = H * (2.0f * (R + z0) + H);
    return c / (sqrtf(b * b + c) + b);
}

void SunAt(float alt, float sunElev, float haze, float E[3])
{
    float tR[3], tM[3], tO[3];
    phys::Tau(haze, tR, tM, tO);
    // massa udara kolom di atas alt; di bawah mendatar sinar menukik lewat udara yang lebih rendah & padat dulu
    const float dip = sqrtf(2.0f * alt / 6.371e6f), disk = Smooth(-0.0145f, 0.0145f, sunElev + dip);
    const float m = phys::AirMass(sunElev > 0.0f ? sunElev : 0.0f) * (sunElev < 0.0f ? 1.0f + 1.2f * fminf(-sunElev / dip, 1.2f) : 1.0f);
    for(int c = 0; c < 3; ++c)
        E[c] = 128000.0f * disk * expf(-(tR[c] * expf(-alt / 8000.0f) + tM[c] * expf(-alt / 1200.0f) + tO[c]) * m);
    // tiap kanal sRGB menerima pita panjang gelombang yang lebar, bukan satu garis: warna senja tidak sepekat hitungan 3 garis
    const float Y = 0.2126f * E[0] + 0.7152f * E[1] + 0.0722f * E[2];
    for(int c = 0; c < 3; ++c) E[c] = Lerp(E[c], Y, 0.22f);
}

} // namespace iris::cloud
