// shore.cpp - lihat shore.h
#include "math/shore.h"
#include <math.h>
#include <string.h>

namespace iris::shore {

namespace {
inline float Min(float a, float b) { return a < b ? a : b; }
inline float Max(float a, float b) { return a > b ? a : b; }
constexpr int NN = N * N;

const uint16_t* Order()                                       // sel dari tengah ke luar
{
    static uint16_t o[NN]; static bool done;
    if(done) return o;
    int cnt[2052] = {};                          // urut hitung menurut kuadrat jarak / 2
    auto Key = [](int i) { const int x = i % N - N / 2, y = i / N - N / 2; return (x * x + y * y) / 4; };
    const int K = (int)(sizeof(cnt) / sizeof(cnt[0]));
    for(int i = 0; i < NN; ++i) { int k = Key(i); if(k > K - 2) k = K - 2; ++cnt[k + 1]; }
    for(int k = 1; k < K; ++k) cnt[k] += cnt[k - 1];
    for(int i = 0; i < NN; ++i) { int k = Key(i); if(k > K - 2) k = K - 2; o[cnt[k]++] = (uint16_t)i; }
    done = true;
    return o;
}

template<class T> void Shift(T* a, int dx, int dy, T fill)     // isi sel (x, y) baru = (x + dx, y + dy) lama
{
    for(int j = 0; j < N; ++j)
    {
        const int y = dy >= 0 ? j : N - 1 - j, sy = y + dy;
        for(int i = 0; i < N; ++i)
        {
            const int x = dx >= 0 ? i : N - 1 - i, sx = x + dx;
            a[y * N + x] = sx >= 0 && sx < N && sy >= 0 && sy < N ? a[sy * N + sx] : fill;
        }
    }
}

// daratan untuk ombak: LAND, dan COVER yang tersambung ke daratan / air dangkal (tebing); COVER di tengah laut = jembatan
void Prepare(Map& m)
{
    for(int i = 0; i < NN; ++i) m.land[i] = m.st[i] == LAND;
    auto Near = [&](int x, int y) { return x >= 0 && x < N && y >= 0 && y < N && (m.land[y * N + x] || (m.st[y * N + x] == SEA && m.h[y * N + x] > -2.5f)); };
    for(int pass = 0; pass < 2; ++pass) for(int k = 0; k < NN; ++k)
    {
        const int i = pass ? NN - 1 - k : k, x = i % N, y = i / N;
        if(m.st[i] == COVER && !m.land[i]) m.land[i] = Near(x - 1, y) || Near(x + 1, y) || Near(x, y - 1) || Near(x, y + 1);
    }
    // garis air di antara dua sel: jaraknya dari perbandingan tinggi
    for(int i = 0; i < NN; ++i)
    {
        m.tw[i] = T_NONE;
        if(m.st[i] != SEA) continue;
        const int x = i % N, y = i / N, n[4] = { x > 0 ? i - 1 : -1, x < N - 1 ? i + 1 : -1, y > 0 ? i - N : -1, y < N - 1 ? i + N : -1 };
        const float d = Max(-m.h[i], 0.02f);
        for(int k : n) if(k >= 0 && m.land[k]) m.tw[i] = Min(m.tw[i], CELL * d / (d + Max(Min(m.h[k], 4.0f), 0.05f)) / Speed(0.5f * d));
    }
}

void Sweep(Map& m, int dir)
{
    float* T = m.tw;
    const int sx = dir & 1 ? -1 : 1, sy = dir & 2 ? -1 : 1;
    for(int j = 0, y = sy > 0 ? 0 : N - 1; j < N; ++j, y += sy) for(int i = 0, x = sx > 0 ? 0 : N - 1; i < N; ++i, x += sx)
    {
        const int k = y * N + x;
        if(m.st[k] != SEA) continue;
        const float a = Min(x > 0 ? T[k - 1] : T_NONE, x < N - 1 ? T[k + 1] : T_NONE), b = Min(y > 0 ? T[k - N] : T_NONE, y < N - 1 ? T[k + N] : T_NONE);
        if(a >= T_NONE && b >= T_NONE) continue;
        // kelambatan rata-rata sel ini & sel asal ombaknya (orde dua: dasar miring tepat)
        const int ka = x > 0 && T[k - 1] <= a ? k - 1 : k + 1, kb = y > 0 && T[k - N] <= b ? k - N : k + N, from = a <= b ? ka : kb;
        const float f = 0.5f * CELL * (1.0f / Speed(-m.h[k]) + 1.0f / Speed(-m.h[from]));
        const float t = fabsf(a - b) >= f ? Min(a, b) + f : 0.5f * (a + b + sqrtf(2.0f * f * f - (a - b) * (a - b)));
        if(t < T[k]) T[k] = t;
    }
}
} // namespace

void Prime() { Order(); }

void Reset(Map& m)
{
    memset(&m, 0, sizeof(m));
    for(float& t : m.t) t = T_NONE;
    for(float& h : m.h) h = -12.0f;
}

void Recenter(Map& m, float x, float y)
{
    const int cx = (int)floorf(x / CELL) - N / 2, cy = (int)floorf(y / CELL) - N / 2, dx = cx - m.ox, dy = cy - m.oy;
    if(m.valid && dx > -8 && dx < 8 && dy > -8 && dy < 8) return;
    if(!m.valid || dx <= -N || dx >= N || dy <= -N || dy >= N) { Reset(m); m.valid = true; }
    else { Shift<uint8_t>(m.st, dx, dy, UNKNOWN); Shift(m.h, dx, dy, -12.0f); Shift(m.t, dx, dy, T_NONE); m.phase = 0; m.dirty = true; }
    m.ox = cx; m.oy = cy; m.cursor = 0;
}

int Next(Map& m, int* cell, int max)
{
    const uint16_t* o = Order();
    int n = 0;
    while(m.cursor < NN && n < max) { const int i = o[m.cursor]; if(m.st[i] == UNKNOWN) cell[n++] = i; ++m.cursor; }
    return n;
}

void CellPos(const Map& m, int c, float* x, float* y) { *x = ((float)(m.ox + c % N) + 0.5f) * CELL; *y = ((float)(m.oy + c / N) + 0.5f) * CELL; }
void Set(Map& m, int c, State s, float h) { m.st[c] = s; m.h[c] = h < -40.0f ? -40.0f : h > 8.0f ? 8.0f : h; m.dirty = true; }

namespace { void Gradient(const Map& m, int y0, int y1); void Pack(const Map& m, float* o, int y0, int y1); void Inland(const Map& m, float* q); }

bool Step(Map& m, float* rgba)
{
    if(m.phase == 0)
    {
        if(!m.dirty) return false;
        m.dirty = false; Prepare(m); m.phase = 1;
        return false;
    }
    const int ph = m.phase++;
    if(ph <= 8) { Sweep(m, (ph - 1) & 3); return false; }
    if(ph >= 10)
    {
        if(ph < 18) Gradient(m, (ph - 10) * N / 8, (ph - 9) * N / 8);
        else if(ph < 20) Pack(m, rgba, (ph - 18) * N / 2, (ph - 17) * N / 2);
        else { Inland(m, rgba); m.phase = 0; return true; }
        return false;
    }
    // terbit; perubahan kecil dihaluskan supaya garis ombak tidak meloncat saat sel baru masuk
    for(int i = 0; i < NN; ++i) m.t[i] = m.t[i] >= T_NONE || m.tw[i] >= T_NONE || fabsf(m.t[i] - m.tw[i]) > 3.0f ? m.tw[i] : m.t[i] + 0.5f * (m.tw[i] - m.t[i]);
    return false;
}

namespace {
float gx[NN], gy[NN], ex[NN], tm[NN];
inline bool SeaAt(const Map& m, int x, int y) { return x >= 0 && x < N && y >= 0 && y < N && m.st[y * N + x] == SEA && m.t[y * N + x] < T_NONE; }

void Gradient(const Map& m, int y0, int y1)
{
    auto Sea = [&](int x, int y) { return SeaAt(m, x, y); };
    for(int i = y0 * N; i < y1 * N; ++i)
    {
        const int x = i % N, y = i / N;
        gx[i] = gy[i] = ex[i] = 0.0f; tm[i] = 60.0f;
        if(!Sea(x, y)) continue;
        // waktu tempuh dirata-ratakan dengan tetangga lautnya: garis ombak tidak mengikuti tangga kisi
        float s = 4.0f * m.t[i], w = 4.0f;
        for(int k = 0; k < 4; ++k) { const int X = x + (k == 0) - (k == 1), Y = y + (k == 2) - (k == 3); if(Sea(X, Y)) { s += m.t[Y * N + X]; w += 1.0f; } }
        tm[i] = Min(s / w, 60.0f);
        const float l = Sea(x - 1, y) ? m.t[i - 1] : m.t[i], r = Sea(x + 1, y) ? m.t[i + 1] : m.t[i], d = Sea(x, y - 1) ? m.t[i - N] : m.t[i], u = Sea(x, y + 1) ? m.t[i + N] : m.t[i];
        float vx = l - r, vy = d - u; const float n = sqrtf(vx * vx + vy * vy);
        if(n < 1e-5f) continue;
        vx /= n; vy /= n; gx[i] = vx; gy[i] = vy;
        // keterbukaan: seberapa jauh laut di depan pantai (ombak butuh bentang). 25 m = selokan, 110 m = laut
        if(m.t[i] > 20.0f) { ex[i] = 1.0f; continue; }
        int f = 0; for(; f < 44; ++f) { const int X = (int)floorf((float)x + 0.5f - vx * (float)f), Y = (int)floorf((float)y + 0.5f - vy * (float)f); if(X < 0 || X >= N || Y < 0 || Y >= N) { f = 44; break; } if(m.st[Y * N + X] != SEA && m.st[Y * N + X] != UNKNOWN && m.land[Y * N + X]) break; }
        const float e = ((float)f * CELL - 25.0f) / 85.0f; ex[i] = e < 0.0f ? 0.0f : e > 1.0f ? 1.0f : e;
    }
}

void Pack(const Map& m, float* out, int y0, int y1)
{
    auto Sea = [&](int x, int y) { return SeaAt(m, x, y); };
    float* o = out + y0 * N * 4;
    for(int i = y0 * N; i < y1 * N; ++i, o += 4)
    {
        const int x = i % N, y = i / N;
        o[0] = m.st[i] == UNKNOWN ? 12.0f : -m.h[i];
        if(o[0] > 12.0f) o[0] = 12.0f;
        if(o[0] < -3.0f) o[0] = -3.0f;
        o[1] = tm[i];
        float sx = 0, sy = 0, se = 0, w = 0, tl = -1e9f; const bool sea = Sea(x, y);
        for(int Y = y - 1; Y <= y + 1; ++Y) for(int X = x - 1; X <= x + 1; ++X) if(Sea(X, Y))
        {
            const int k = Y * N + X; const float g = X == x && Y == y ? 4.0f : X == x || Y == y ? 2.0f : 1.0f;
            sx += g * gx[k]; sy += g * gy[k]; se += g * ex[k]; w += g;
            if(!sea && (X == x || Y == y))                                      // darat di tepi air: waktu negatif, nol tepat di garis air
            {
                const float d = Max(-m.h[k], 0.02f), hl = Max(Min(m.h[i], 4.0f), 0.05f);
                tl = Max(tl, -CELL * hl / (d + hl) / Speed(0.5f * d));
            }
        }
        const float n = sqrtf(sx * sx + sy * sy), e = w > 0.0f ? se / w : 0.0f;
        if(!sea) { o[1] = tl > -1e8f ? tl : m.st[i] == UNKNOWN || (m.st[i] == COVER && !m.land[i]) ? 60.0f : -4.0f; }
        o[2] = n > 1e-5f ? sx / n * e : 0.0f; o[3] = n > 1e-5f ? sy / n * e : 0.0f;
    }
}

// arah & keterbukaan diteruskan 10 m ke darat: di sana sapuan ombak & air yang naik saat ombak game tinggi
void Inland(const Map& m, float* q)
{
    static uint8_t has[NN];
    for(int i = 0; i < NN; ++i) has[i] = q[i * 4 + 2] != 0.0f || q[i * 4 + 3] != 0.0f ? 1 : 0;
    for(int pass = 2; pass < 6; ++pass) for(int i = 0; i < NN; ++i)
    {
        if(has[i] || !m.land[i]) continue;
        const int x = i % N, y = i / N; float sx = 0, sy = 0, w = 0;
        for(int k = 0; k < 4; ++k) { const int X = x + (k == 0) - (k == 1), Y = y + (k == 2) - (k == 3); if(X < 0 || X >= N || Y < 0 || Y >= N) continue; const int j = Y * N + X; if(has[j] && has[j] < pass) { sx += q[j * 4 + 2]; sy += q[j * 4 + 3]; w += 1.0f; } }
        if(w > 0.0f) { q[i * 4 + 2] = sx / w; q[i * 4 + 3] = sy / w; has[i] = (uint8_t)pass; }
    }
}
} // namespace

} // namespace iris::shore
