// water.cpp - lihat water.h
#include "math/water.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace iris::water {

namespace {
constexpr float TAU = 6.28318531f;
const float kMultX[8] = { 1.0f, 0.85f, 0.73f, 0.77f, 0.75f, 0.8f, 0.73f, 0.8f };
const float kMultY[8] = { 0.75f, 0.9f, 0.95f, 0.82f, 0.7f, 0.75f, 0.9f, 1.0f };
inline float Min(float a, float b) { return a < b ? a : b; }
inline float Max(float a, float b) { return a > b ? a : b; }

float At(const float c[4], const Body& b, float x, float y)
{
    const float u = (x - b.x0) / (b.x1 - b.x0), w = (y - b.y0) / (b.y1 - b.y0);
    return (c[0] * (1 - u) + c[1] * u) * (1 - w) + (c[2] * (1 - u) + c[3] * u) * w;
}

void Cut(const Body& b, float x0, float y0, float x1, float y1, Piece& p)
{
    p.rect[0] = x0; p.rect[1] = y0; p.rect[2] = x1; p.rect[3] = y1;
    const float X[4] = { x0, x1, x0, x1 }, Y[4] = { y0, y0, y1, y1 };
    for(int c = 0; c < 4; ++c) { p.z[c] = At(b.z, b, X[c], Y[c]); p.big[c] = At(b.big, b, X[c], Y[c]); p.small[c] = At(b.small, b, X[c], Y[c]); }
    float wav = 0; for(int c = 0; c < 4; ++c) wav += fabsf(b.big[c]) + fabsf(b.small[c]);
    p.misc[0] = b.limited && wav < 1e-3f ? 1.0f : 0.0f; p.misc[1] = p.misc[2] = 0.0f; p.misc[3] = 1.0f;
    if(b.missing)
    {
        // jarak ternormalkan dari sudut yang tidak ada: u + w >= 1 = di dalam segitiga
        const int m = b.missing - 1;
        const float w = b.x1 - b.x0, h = b.y1 - b.y0;
        const bool r = m & 1, t = m & 2;
        p.misc[1] = (r ? -1.0f : 1.0f) / w; p.misc[2] = (t ? -1.0f : 1.0f) / h;
        p.misc[3] = -1.0f - p.misc[1] * (r ? b.x1 : b.x0) - p.misc[2] * (t ? b.y1 : b.y0);
    }
}

// kotak (dengan ketebalan ombak) di dalam kerucut pandang & jarak pandang
bool Visible(const Piece& p, const View& v)
{
    float zl = p.z[0], zh = p.z[0];
    for(int c = 1; c < 4; ++c) { zl = Min(zl, p.z[c]); zh = Max(zh, p.z[c]); }
    zl -= 4.0f; zh += 4.0f;
    const float cx = 0.5f * (p.rect[0] + p.rect[2]) - v.pos[0], cy = 0.5f * (p.rect[1] + p.rect[3]) - v.pos[1], cz = 0.5f * (zl + zh) - v.pos[2];
    const float ex = 0.5f * (p.rect[2] - p.rect[0]), ey = 0.5f * (p.rect[3] - p.rect[1]), ez = 0.5f * (zh - zl);
    for(int k = 0; k < 6; ++k)
    {
        float n[3], d = 0.0f;                                            // di dalam: n . x + d >= 0
        for(int i = 0; i < 3; ++i)
            n[i] = k == 0 ? v.at[i] : k == 1 ? -v.at[i] : k == 2 ? v.at[i] * v.vw[0] + v.sr[i] : k == 3 ? v.at[i] * v.vw[0] - v.sr[i]
                 : k == 4 ? v.at[i] * v.vw[1] + v.up[i] : v.at[i] * v.vw[1] - v.up[i];
        if(k == 1) d = v.farZ;
        if(n[0] * cx + n[1] * cy + n[2] * cz + fabsf(n[0]) * ex + fabsf(n[1]) * ey + fabsf(n[2]) * ez + d < 0.0f) return false;
    }
    return true;
}
} // namespace

void Origin(const float cam[3], int o[2])
{
    for(int k = 0; k < 2; ++k) o[k] = 2 * (int)floorf(cam[k] * 0.5f + 0.5f) - GRID;       // GRID sel x 2 m, kamera di tengah
}

void Split(const Body* b, int n, const View& v, Piece* detail, int maxD, int* nd, Piece* flat, int maxF, int* nf)
{
    *nd = *nf = 0;
    int o[2]; Origin(v.pos, o);
    const float gx0 = (float)o[0], gy0 = (float)o[1], gx1 = gx0 + 2.0f * GRID, gy1 = gy0 + 2.0f * GRID;
    auto Add = [&](const Body& q, float x0, float y0, float x1, float y1, Piece* out, int max, int* cnt)
    {
        if(x1 <= x0 || y1 <= y0 || *cnt >= max) return;
        Piece p; Cut(q, x0, y0, x1, y1, p);
        if(Visible(p, v)) out[(*cnt)++] = p;
    };
    for(int i = 0; i < n; ++i)
    {
        const Body& q = b[i];
        bool calm = true;
        for(int c = 0; c < 4; ++c) calm = calm && fabsf(q.big[c]) + fabsf(q.small[c]) < 1e-3f;
        const float ix0 = Max(q.x0, gx0), iy0 = Max(q.y0, gy0), ix1 = Min(q.x1, gx1), iy1 = Min(q.y1, gy1);
        if(calm || ix1 <= ix0 || iy1 <= iy0) { Add(q, q.x0, q.y0, q.x1, q.y1, flat, maxF, nf); continue; }
        Add(q, ix0, iy0, ix1, iy1, detail, maxD, nd);
        Add(q, q.x0, q.y0, q.x1, iy0, flat, maxF, nf);                   // bawah, atas, kiri, kanan kisi
        Add(q, q.x0, iy1, q.x1, q.y1, flat, maxF, nf);
        Add(q, q.x0, iy0, ix0, iy1, flat, maxF, nf);
        Add(q, ix1, iy0, q.x1, iy1, flat, maxF, nf);
    }
}

void WavePhase(uint32_t ms, float out[3])
{
    out[0] = (float)(ms % 5000u) * (TAU / 5000.0f);
    out[1] = (float)(ms % 3500u) * (TAU / 3500.0f);
    out[2] = (float)(ms % 3000u) * (TAU / 3000.0f);
}

float WaveHeight(int x, int y, float big, float small, float wavyness, uint32_t ms)
{
    if(x < 0) x = -x;
    if(y < 0) y = -y;
    float t[3]; WavePhase(ms, t);
    const float m = kMultX[(x / 2) & 7] * kMultY[(y / 2) & 7] * wavyness;
    return m * (2.0f * big * sinf(t[0] + (float)x * (TAU / 64.0f) + (float)y * (TAU / 64.0f)) +
                small * sinf(t[1] + (float)x * (TAU / 26.0f) + (float)y * (TAU / 52.0f)) + 0.5f * small * sinf(t[2] + (float)y * (TAU / 20.0f)));
}

bool LevelAt(const Body* b, int n, const float cam[3], float wavyness, uint32_t ms, Level* out)
{
    const Body* q = nullptr; float mean = 0.0f;
    for(int i = 0; i < n; ++i)
    {
        const Body& t = b[i];
        if(cam[0] < t.x0 || cam[0] > t.x1 || cam[1] < t.y0 || cam[1] > t.y1) continue;
        if(t.missing)
        {
            Piece p; Cut(t, t.x0, t.y0, t.x1, t.y1, p);
            if(p.misc[1] * cam[0] + p.misc[2] * cam[1] + p.misc[3] < 0.0f) continue;
        }
        const float z = At(t.z, t, cam[0], cam[1]);
        if(z < cam[2] - 3.5f) continue;                                  // ombak game paling tinggi 3,5 m
        if(!q || z < mean) { q = &t; mean = z; }
    }
    if(!q) return false;
    float wav = 0.0f; for(int c = 0; c < 4; ++c) wav += fabsf(q->big[c]) + fabsf(q->small[c]);
    const float big = At(q->big, *q, cam[0], cam[1]), small = At(q->small, *q, cam[0], cam[1]), sum = big + small;
    out->mean = out->h = mean; out->gx = out->gy = 0.0f;
    out->kind = q->limited && wav < 1e-3f ? 3.0f : 1.0f + Min(Max(sum, 0.0f), 1.0f);
    const int x = 2 * (int)floorf(cam[0] * 0.5f), y = 2 * (int)floorf(cam[1] * 0.5f);
    float z[4];
    for(int c = 0; c < 4; ++c)
    {
        const int px = x + (c & 1) * 2, py = y + (c >> 1) * 2;
        const float cx = Min(Max((float)px, q->x0), q->x1), cy = Min(Max((float)py, q->y0), q->y1);
        z[c] = At(q->z, *q, cx, cy) + (wav < 1e-3f ? 0.0f : WaveHeight(px, py, At(q->big, *q, cx, cy), At(q->small, *q, cx, cy), wavyness, ms));
    }
    const float u = (cam[0] - (float)x) * 0.5f, w = (cam[1] - (float)y) * 0.5f;
    if(u + w <= 1.0f) { out->gx = (z[1] - z[0]) * 0.5f; out->gy = (z[2] - z[0]) * 0.5f; out->h = z[0] + (z[1] - z[0]) * u + (z[2] - z[0]) * w; }
    else { out->gx = (z[3] - z[2]) * 0.5f; out->gy = (z[3] - z[1]) * 0.5f; out->h = z[3] - (z[3] - z[2]) * (1.0f - u) - (z[3] - z[1]) * (1.0f - w); }
    return true;
}

void SlopeMap(float* o, int n)
{
    const int W = 72;
    float sn[1024];
    for(int i = 0; i < 1024; ++i) sn[i] = sinf((float)i * (TAU / 1024.0f));
    uint32_t r = 0x9E3779B9u;
    auto Rnd = [&]() { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return (float)(r >> 8) * (1.0f / 16777216.0f); };
    memset(o, 0, sizeof(float) * 4 * (size_t)n * (size_t)n);
    const float s = sqrtf(2.0f / (float)W), k0 = 2.0f, k1 = (float)n / 8.0f;
    for(int w = 0; w < W; ++w)
    {
        const float k = k0 * powf(k1 / k0, ((float)w + 0.5f) / (float)W);
        float a; do { a = (Rnd() - 0.5f) * 3.14159265f; } while(Rnd() > cosf(a) * cosf(a));
        int kx = (int)lroundf(k * cosf(a)), ky = (int)lroundf(k * sinf(a));
        if(kx <= 0) kx = 1;
        const float len = sqrtf((float)(kx * kx + ky * ky)), dx = (float)kx / len * s, dy = (float)ky / len * s, hh = s / (TAU * len);
        const int ph = (int)(Rnd() * 1024.0f);
        for(int y = 0; y < n; ++y)
        {
            float* p = o + (size_t)y * (size_t)n * 4;
            for(int x = 0; x < n; ++x, p += 4)
            {
                const int i = ((kx * x + ky * y) * (1024 / n) + ph) & 1023;
                const float c = sn[(i + 256) & 1023];
                p[0] += dx * c; p[1] += dy * c; p[3] += hh * sn[i];
            }
        }
    }
    for(int i = 0; i < n * n; ++i) o[i * 4 + 2] = o[i * 4] * o[i * 4] + o[i * 4 + 1] * o[i * 4 + 1];
}

void LaceMap(float* o, int n)
{
    uint32_t r = 0xC2B2AE35u;
    auto Rnd = [&]() { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return (float)(r >> 8) * (1.0f / 16777216.0f); };
    // titik sel berulang & kisi derau
    static float cell[2][32 * 32][2], grid[4][16 * 16];
    const int C[2] = { 13, 31 }, G[4] = { 5, 9, 4, 6 };
    for(int k = 0; k < 2; ++k) for(int i = 0; i < C[k] * C[k]; ++i) { cell[k][i][0] = Rnd(); cell[k][i][1] = Rnd(); }
    for(int k = 0; k < 4; ++k) for(int i = 0; i < G[k] * G[k]; ++i) grid[k][i] = Rnd() * 2.0f - 1.0f;
    auto Noise = [&](int k, float u, float v)
    {
        const int g = G[k]; u *= (float)g; v *= (float)g;
        const int x = (int)floorf(u), y = (int)floorf(v); float a = u - (float)x, b = v - (float)y;
        a = a * a * a * (a * (a * 6 - 15) + 10); b = b * b * b * (b * (b * 6 - 15) + 10);
        auto At2 = [&](int i, int j) { return grid[k][((j % g + g) % g) * g + (i % g + g) % g]; };
        return (At2(x, y) * (1 - a) + At2(x + 1, y) * a) * (1 - b) + (At2(x, y + 1) * (1 - a) + At2(x + 1, y + 1) * a) * b;
    };
    auto Edge = [&](int k, float u, float v, float* f1)                    // jarak ke titik terdekat kedua - pertama: 0 di dinding sel
    {
        const int g = C[k]; u *= (float)g; v *= (float)g; const int x = (int)floorf(u), y = (int)floorf(v); float a = 9, b = 9;
        for(int j = y - 1; j <= y + 1; ++j) for(int i = x - 1; i <= x + 1; ++i)
        {
            const float* c = cell[k][((j % g + g) % g) * g + (i % g + g) % g];
            const float dx = (float)i + c[0] - u, dy = (float)j + c[1] - v, d = dx * dx + dy * dy;
            if(d < a) { b = a; a = d; } else if(d < b) b = d;
        }
        *f1 = sqrtf(a);
        return sqrtf(b) - sqrtf(a);
    };
    int* hist = (int*)calloc(4096, sizeof(int));
    if(!hist) { memset(o, 0, sizeof(float) * 4 * (size_t)n * (size_t)n); return; }
    for(int y = 0; y < n; ++y) for(int x = 0; x < n; ++x)
    {
        float* p = o + ((size_t)y * (size_t)n + (size_t)x) * 4;
        const float u = ((float)x + 0.5f) / (float)n, v = ((float)y + 0.5f) / (float)n;
        const float n0 = Noise(0, u, v), n1 = Noise(1, v, u);
        const float uu = u + 0.035f * n1 + 0.02f * n0, vv = v + 0.035f * n0 - 0.02f * n1;      // sel terseret arus: tidak bulat
        float f0, f1; const float e0 = Edge(0, uu, vv, &f0), e1 = Edge(1, uu, vv, &f1);
        p[0] = 0.62f * expf(-5.0f * e0) + 0.28f * expf(-3.5f * e1) + 0.12f * n0;
        p[1] = Min(Max(0.35f + 0.5f * (1.0f - f1) + 0.25f * n1, 0.0f), 1.0f);
        p[2] = Noise(2, u, v); p[3] = Noise(3, v, u);
        int b = (int)((p[0] + 0.2f) * 3300.0f); b = b < 0 ? 0 : b > 4095 ? 4095 : b; ++hist[b];
    }
    for(int i = 1; i < 4096; ++i) hist[i] += hist[i - 1];
    for(int i = 0; i < n * n; ++i) { int b = (int)((o[i * 4] + 0.2f) * 3300.0f); b = b < 0 ? 0 : b > 4095 ? 4095 : b; o[i * 4] = (float)hist[b] / (float)(n * n); }
    free(hist);
}

float RainSlope(float r, float age)
{
    const float x = (r - 0.01f - RAIN_CG * age) / RainWidth(age);
    if(x * x > 16.0f) return 0.0f;
    const float in = age * 25.0f < 1.0f ? age * 25.0f : 1.0f, out = 1.0f - age / RAIN_LIFE;
    return expf(-x * x) * sinf(RAIN_K * (r - RAIN_CP * age)) * sqrtf(0.02f / (r + 0.02f)) * in * out;
}
float RainAmplitude(float mss)
{
    double e = 0;                                      // energi satu tetes: integral kuadrat kemiringan di bidang, rata-rata umur & kekuatan
    const int A = 200, B = 400;
    for(int a = 0; a < A; ++a) for(int b = 0; b < B; ++b)
    {
        const float age = ((float)a + 0.5f) / (float)A * RAIN_LIFE, r = ((float)b + 0.5f) / (float)B * 0.4f, s = RainSlope(r, age);
        e += (double)(s * s * TAU * r) * (0.4 / B) / A;
    }
    e *= 1.0 / 3.0 * (1.5 * 1.5 * 1.5 - 0.5 * 0.5 * 0.5);        // kekuatan merata 0,5..1,5
    return sqrtf(mss * RAIN_TILE * RAIN_TILE / (float)((double)RAIN_DROPS * e));
}

void RippleWaves(RippleWave* w)
{
    uint32_t r = 0x51ED270Bu;
    auto Rnd = [&]() { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return (float)(r >> 8) * (1.0f / 16777216.0f); };
    const float k0 = 2.0f, k1 = 22.0f;                                   // 2 m .. 18 cm: yang fokusnya di dasar dangkal
    for(int i = 0; i < RIPPLE_WAVES; ++i)
    {
        const float k = k0 * powf(k1 / k0, ((float)i + 0.5f) / (float)RIPPLE_WAVES);
        // kebanyakan searah angin (+x), sebagian memantul & menyilang: sel tertutup, bukan garis sejajar
        float a; do { a = (Rnd() * 2.0f - 1.0f) * 3.14159265f; } while(Rnd() > 0.25f + 0.75f * cosf(a * 0.5f) * cosf(a * 0.5f));
        RippleWave& o = w[i];
        o.kx = (int)lroundf(k * cosf(a)); o.ky = (int)lroundf(k * sinf(a));
        if(!o.kx && !o.ky) o.kx = 1;
        const double q = 6.283185307179586 / (double)RIPPLE_TILE * sqrt((double)(o.kx * o.kx + o.ky * o.ky));
        o.omega = sqrt(9.81 * q + 7.4e-5 * q * q * q);
        o.amp = sqrtf(2.0f / (float)RIPPLE_WAVES);
        o.phase = Rnd() * TAU;
    }
}
void RippleDrift(float v[2])
{
    RippleWave w[RIPPLE_WAVES]; RippleWaves(w); double s[2] = {}, e = 0.0;
    for(const RippleWave& o : w)
    {
        const double k2 = (double)(o.kx * o.kx + o.ky * o.ky), a = (double)(o.amp * o.amp), c = o.omega * (double)RIPPLE_TILE / 6.283185307179586 / k2;
        s[0] += a * c * o.kx; s[1] += a * c * o.ky; e += a;
    }
    v[0] = (float)(s[0] / e); v[1] = (float)(s[1] / e);
}
void RipplePhases(const RippleWave* w, double t, float* o)
{
    for(int i = 0; i < RIPPLE_WAVES; ++i, o += 4)
    {
        o[0] = (float)w[i].kx; o[1] = (float)w[i].ky;
        o[2] = w[i].amp / sqrtf((float)(w[i].kx * w[i].kx + w[i].ky * w[i].ky));
        o[3] = (float)fmod((double)w[i].phase + 6.283185307179586 - fmod(w[i].omega * t, 6.283185307179586), 6.283185307179586);
    }
}

} // namespace iris::water
