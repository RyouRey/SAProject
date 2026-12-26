// atmo.cpp - lihat atmo.h
//
// Koefisien = math/physics (kedalaman optik zenit: Rayleigh, aerosol Angstrom x kekeruhan, ozon Chappuis), jadi warna
// langit, warna matahari, dan kabut dunia berasal dari udara yang sama. Profil: Rayleigh exp(-h/8 km), aerosol
// exp(-h/1.2 km), ozon segitiga 10-40 km. Bumi 6371 km, puncak atmosfer 100 km. Matahari di bawah horizon: bayangan Bumi
// dari geometri bola (senja, pita Venus) dengan penumbra selebar piringan matahari.
#include "math/atmo.h"
#include "math/physics.h"
#include <math.h>
#include <string.h>

namespace iris::atmo {

namespace {

const float kPI = 3.14159265358979f;
const float kR = 6371000.0f, kTop = 100000.0f, kH0 = 200.0f;      // jari-jari bumi, puncak atmosfer, tinggi pengamat
const float kHR = 8000.0f, kHM = 1200.0f;
const float kSunHalf = 0.00465f;                                  // setengah sudut piringan matahari (rad)
const float kLumW[3] = { 0.2126f, 0.7152f, 0.0722f };

inline float Clamp(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float Smooth(float a, float b, float x) { float t = Clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
inline float Luma(const float v[3]) { return v[0] * kLumW[0] + v[1] * kLumW[1] + v[2] * kLumW[2]; }
inline float D2R(float d) { return d * kPI / 180.0f; }

// exp(-x), x >= 0 (galat relatif < 1e-5): bagian terpanas
inline float ExpN(float x)
{
    if(x > 80.0f) return 0.0f;
    const float y = -x * 1.44269504f;                             // log2 e
    int i = (int)y; if((float)i > y) --i;
    const float f = y - (float)i;
    const float p = 1.0f + f * (0.693147181f + f * (0.240226507f + f * (0.0555041087f + f * (0.00961812911f + f * 0.00133335581f))));
    union { int k; float v; } u; u.k = (i + 127) << 23;
    return p * u.v;
}

inline float DensO(float h) { float t = 1.0f - fabsf(h - 25000.0f) * (1.0f / 15000.0f); return t > 0.0f ? t : 0.0f; }

// ------------------------------------------------------------------ transmisi ke sumber
constexpr int TH = 40, TM = 64;
float s_Col[TH][TM][3];                    // kolom kerapatan (m): Rayleigh, Mie, ozon
float s_T[TH][TM][3];                      // transmisi rgb
bool  s_ColReady;

inline float RowH(int i) { float t = (float)i / (TH - 1); return kTop * t * t; }
inline float MuHor(float h) { float q = kR / (kR + h); return -sqrtf(1.0f - q * q); }

void Columns(float h, float mu, float out[3])
{
    const float r = kR + h, rt = kR + kTop;
    const float disc = r * r * (mu * mu - 1.0f) + rt * rt;
    const float tEnd = -r * mu + sqrtf(disc > 0.0f ? disc : 0.0f);
    const float t0 = mu < 0.0f ? Clamp(-r * mu, 0.0f, tEnd) : 0.0f;    // titik terendah
    double a[3] = { 0, 0, 0 };
    for(int side = 0; side < 2; ++side)
    {
        const float len = side ? tEnd - t0 : t0;
        if(!(len > 0.0f)) continue;
        const int n = 64;
        for(int i = 0; i < n; ++i)
        {
            const float u0 = (float)i / n, u1 = (float)(i + 1) / n, um = (i + 0.5f) / n;
            const float d = len * um * um * um, dt = len * (u1 * u1 * u1 - u0 * u0 * u0);   // rapat di titik terendah
            const float t = side ? t0 + d : t0 - d;
            float hh = sqrtf(r * r + t * t + 2.0f * r * mu * t) - kR; if(hh < 0.0f) hh = 0.0f;
            a[0] += expf(-hh / kHR) * dt; a[1] += expf(-hh / kHM) * dt; a[2] += DensO(hh) * dt;
        }
    }
    for(int c = 0; c < 3; ++c) out[c] = (float)a[c];
}

struct Air
{
    float bR[3], bM[3], bMs[3], bO[3];     // 1/m di permukaan: Rayleigh, ekstingsi Mie, hamburan Mie, puncak ozon
    float g, albedo;
};

void MakeAir(const In& in, Air& a)
{
    float tR[3], tM[3], tO[3];
    phys::Tau(in.haze, tR, tM, tO);
    for(int c = 0; c < 3; ++c)
    {
        a.bR[c] = tR[c] / kHR; a.bM[c] = tM[c] / kHM; a.bMs[c] = a.bM[c] * in.mieAlbedo; a.bO[c] = tO[c] / 15000.0f;
    }
    // serapan ozon untuk merah layar (primer sRGB ~570-650 nm, puncak pita Chappuis 600 nm: ~0.04 per 300 DU), bukan
    // 680 nm. Jalur menyinggung stratosfer saat senja melewati ozon ~40x lebih tebal: inilah yang membuat langit senja
    // biru; dengan nilai 680 nm langitnya jadi ungu. Siang (massa udara 1-2) hampir tidak berubah.
    a.bO[0] = 0.038f / 15000.0f;
    a.g = Clamp(in.mieG, 0.0f, 0.95f);
    a.albedo = Clamp(in.groundAlbedo, 0.0f, 1.0f);
}

void TransRow(const Air& a, int i)
{
    for(int j = 0; j < TM; ++j)
        for(int c = 0; c < 3; ++c)
            s_T[i][j][c] = ExpN(a.bR[c] * s_Col[i][j][0] + a.bM[c] * s_Col[i][j][1] + a.bO[c] * s_Col[i][j][2]);
}

// transmisi dari ketinggian h ke sumber di kosinus zenit mu, termasuk bayangan Bumi (penumbra)
inline void SunT(float h, float mu, float out[3])
{
    const float mh = MuHor(h);
    const float vis = Smooth(-kSunHalf, kSunHalf, mu - mh);
    if(vis <= 0.0f) { out[0] = out[1] = out[2] = 0.0f; return; }
    float fy = sqrtf(Clamp(h / kTop, 0.0f, 1.0f)) * (TH - 1);
    float fx = sqrtf(Clamp((mu - mh) / (1.0f - mh), 0.0f, 1.0f)) * (TM - 1);
    int y = (int)fy, x = (int)fx;
    if(y > TH - 2) y = TH - 2;
    if(x > TM - 2) x = TM - 2;
    fy -= (float)y; fx -= (float)x;
    const float w00 = (1 - fx) * (1 - fy) * vis, w10 = fx * (1 - fy) * vis, w01 = (1 - fx) * fy * vis, w11 = fx * fy * vis;
    for(int c = 0; c < 3; ++c)
        out[c] = s_T[y][x][c] * w00 + s_T[y][x + 1][c] * w10 + s_T[y + 1][x][c] * w01 + s_T[y + 1][x + 1][c] * w11;
}

// ------------------------------------------------------------------ hamburan multi
constexpr int MH = 8, MS = 16, MDIR = 64;
float s_Psi[MH][MS][3];
float s_Dir[MDIR][3];

inline float MsMu(int j) { float t = (float)j / (MS - 1) * 2.0f - 1.0f; return (t < 0 ? -1.0f : 1.0f) * t * t; }   // rapat di horizon
inline float MsRowH(int i) { float t = (float)i / (MH - 1); return 1.0f + (kTop - 1000.0f) * t * t; }

void PsiCell(const Air& a, int i, int j)
{
    const float h0 = MsRowH(i), r0 = kR + h0, muS = MsMu(j);
    const float sun[3] = { sqrtf(1.0f - muS * muS), 0.0f, muS };
    float L2[3] = { 0, 0, 0 }, F[3] = { 0, 0, 0 };
    for(int k = 0; k < MDIR; ++k)
    {
        const float* d = s_Dir[k];
        const float mu = d[2];
        const float dg = r0 * r0 * (mu * mu - 1.0f) + kR * kR;
        const bool ground = mu < 0.0f && dg >= 0.0f;
        const float tEnd = ground ? -r0 * mu - sqrtf(dg) : -r0 * mu + sqrtf(r0 * r0 * (mu * mu - 1.0f) + (kR + kTop) * (kR + kTop));
        float Tv[3] = { 1, 1, 1 };
        const int n = 16;
        for(int s = 0; s < n; ++s)
        {
            const float u0 = (float)s / n, u1 = (float)(s + 1) / n, um = (s + 0.5f) / n;
            const float t = tEnd * um * um, dt = tEnd * (u1 * u1 - u0 * u0);
            const float r = sqrtf(r0 * r0 + t * t + 2.0f * r0 * mu * t);
            float h = r - kR; if(h < 0.0f) h = 0.0f;
            const float ms = (r0 * sun[2] + t * (d[0] * sun[0] + d[2] * sun[2])) / r;
            float Ts[3]; SunT(h, ms, Ts);
            const float dR = ExpN(h / kHR), dM = ExpN(h / kHM), dO = DensO(h);
            for(int c = 0; c < 3; ++c)
            {
                const float sc = a.bR[c] * dR + a.bMs[c] * dM, ex = a.bR[c] * dR + a.bM[c] * dM + a.bO[c] * dO + 1e-12f;
                const float seg = ExpN(ex * dt), w = Tv[c] * (1.0f - seg) / ex * sc;
                L2[c] += w * Ts[c] * (1.0f / (4.0f * kPI));
                F[c] += w;
                Tv[c] *= seg;
            }
        }
        if(ground)
        {
            const float r = kR, ms = (r0 * sun[2] + tEnd * (d[0] * sun[0] + d[2] * sun[2])) / r;
            float Ts[3]; SunT(0.0f, ms, Ts);
            for(int c = 0; c < 3; ++c) L2[c] += Tv[c] * a.albedo / kPI * (ms > 0.0f ? ms : 0.0f) * Ts[c];
        }
    }
    for(int c = 0; c < 3; ++c)
        s_Psi[i][j][c] = sqrtf(sqrtf((L2[c] / MDIR) / (1.0f - fminf(F[c] / MDIR, 0.95f))));   // akar 4: turun ribuan kali saat senja
}

inline void Psi(float h, float mu, float out[3])
{
    float fy = sqrtf(Clamp((h - 1.0f) / (kTop - 1000.0f), 0.0f, 1.0f)) * (MH - 1);
    const float t = (mu < 0 ? -1.0f : 1.0f) * sqrtf(fabsf(mu));
    float fx = (Clamp(t, -1.0f, 1.0f) * 0.5f + 0.5f) * (MS - 1);
    int y = (int)fy, x = (int)fx;
    if(y > MH - 2) y = MH - 2;
    if(x > MS - 2) x = MS - 2;
    fy -= (float)y; fx -= (float)x;
    for(int c = 0; c < 3; ++c)
    {
        const float q = Lerp(Lerp(s_Psi[y][x][c], s_Psi[y][x + 1][c], fx), Lerp(s_Psi[y + 1][x][c], s_Psi[y + 1][x + 1][c], fx), fy);
        out[c] = q * q * q * q;
    }
}

// ------------------------------------------------------------------ tabel langit per sumber
constexpr int SE = 32, SA = 17;            // elevasi (akar sin) x azimut relatif 0..180
struct Source
{
    float R[SE][SA][3], M[SE][SA][3], P[SE][SA][3];   // per satuan iluminansi sumber di puncak atmosfer, tanpa fase (R, M)
    float dir[3], elev;
    float invE;                            // 1 / luminans integral kosinus (langit cerah sumber ini)
};
Source s_Src[2];                           // 0 matahari, 1 bulan

inline float RowSin(int i) { float t = (float)i / (SE - 1); return t * t; }

// satu sinar pandang: elevasi sin = z, azimut relatif sumber
void SkyRay(const Air& a, float srcElev, float z, float az, float oR[3], float oM[3], float oP[3])
{
    const float r0 = kR + kH0, cz = sqrtf(1.0f - z * z), ce = cosf(srcElev), se = sinf(srcElev);
    const float vs = cz * cosf(az) * ce + z * se;                 // pandang . sumber
    const float tEnd = -r0 * z + sqrtf(r0 * r0 * (z * z - 1.0f) + (kR + kTop) * (kR + kTop));
    float Tv[3] = { 1, 1, 1 };
    for(int c = 0; c < 3; ++c) oR[c] = oM[c] = oP[c] = 0.0f;
    const int n = 32;
    for(int s = 0; s < n; ++s)
    {
        const float u0 = (float)s / n, u1 = (float)(s + 1) / n, um = (s + 0.5f) / n;
        const float t = tEnd * um * um, dt = tEnd * (u1 * u1 - u0 * u0);
        const float r = sqrtf(r0 * r0 + t * t + 2.0f * r0 * z * t);
        float h = r - kR; if(h < 0.0f) h = 0.0f;
        const float ms = (r0 * se + t * vs) / r;
        float Ts[3], ps[3];
        SunT(h, ms, Ts); Psi(h, ms, ps);
        const float dR = ExpN(h / kHR), dM = ExpN(h / kHM), dO = DensO(h);
        for(int c = 0; c < 3; ++c)
        {
            const float ex = a.bR[c] * dR + a.bM[c] * dM + a.bO[c] * dO + 1e-12f;
            const float seg = ExpN(ex * dt), w = Tv[c] * (1.0f - seg) / ex;
            oR[c] += w * a.bR[c] * dR * Ts[c];
            oM[c] += w * a.bMs[c] * dM * Ts[c];
            oP[c] += w * (a.bR[c] * dR + a.bMs[c] * dM) * ps[c];
            Tv[c] *= seg;
        }
    }
}

inline float PhaseR(float mu) { return 0.0596831f * (1.0f + mu * mu); }
inline float PhaseM(float mu, float g) { float d = 1.0f + g * g - 2.0f * g * mu; return 0.0795775f * (1.0f - g * g) / (d * sqrtf(d)); }

// radiansi langit cerah sumber s ke arah (sin elevasi z, azimut relatif az 0..pi, mu = pandang . sumber)
inline void SourceAt(const Source& s, float g, float z, float az, float mu, float out[3])
{
    float fy = sqrtf(z > 0.0f ? z : 0.0f) * (SE - 1), fx = az * (1.0f / kPI) * (SA - 1);
    int y = (int)fy, x = (int)fx;
    if(y > SE - 2) y = SE - 2;
    if(x > SA - 2) x = SA - 2;
    fy -= (float)y; fx -= (float)x;
    const float w00 = (1 - fx) * (1 - fy), w10 = fx * (1 - fy), w01 = (1 - fx) * fy, w11 = fx * fy;
    const float pr = PhaseR(mu), pm = PhaseM(mu, g);
    for(int c = 0; c < 3; ++c)
    {
        const float r = s.R[y][x][c] * w00 + s.R[y][x + 1][c] * w10 + s.R[y + 1][x][c] * w01 + s.R[y + 1][x + 1][c] * w11;
        const float m = s.M[y][x][c] * w00 + s.M[y][x + 1][c] * w10 + s.M[y + 1][x][c] * w01 + s.M[y + 1][x + 1][c] * w11;
        const float p = s.P[y][x][c] * w00 + s.P[y][x + 1][c] * w10 + s.P[y + 1][x][c] * w01 + s.P[y + 1][x + 1][c] * w11;
        out[c] = r * pr + m * pm + p;
    }
}

// integral kosinus belahan langit cerah satu sumber (per satuan iluminansi puncak atmosfer)
void Irradiance(const Source& s, float g, float out[3])
{
    out[0] = out[1] = out[2] = 0.0f;
    const int ne = 24, na = 24;
    const float ce = cosf(s.elev), se = sinf(s.elev);
    for(int i = 0; i < ne; ++i)
    {
        const float s0 = (float)i / ne, s1 = (float)(i + 1) / ne, sm = (i + 0.5f) / ne;
        const float z = sm * sm, cz = sqrtf(1.0f - z * z), dw = (s1 * s1 * s1 * s1 - s0 * s0 * s0 * s0) * 0.5f;   // integral z dz
        for(int j = 0; j < na; ++j)
        {
            const float az = (j + 0.5f) * kPI / na;
            float L[3]; SourceAt(s, g, z, az, cz * cosf(az) * ce + z * se, L);
            for(int c = 0; c < 3; ++c) out[c] += L[c] * dw * (2.0f * kPI / na);
        }
    }
}

// ------------------------------------------------------------------ pekerjaan bertahap
enum Phase { IDLE, TRANS, PSI, SKY0, SKY1, BAKE };
struct Job
{
    int   phase, i;
    In    in;
    Air   air;
    float wSun, wMoon, wIso, twilight, fogIso;
    float axis[2];
    double sum[3], front[3], back[3], side[3], top[3], topW;
};
Job   s_Job;
In    s_Req; bool s_HaveReq;
Map   s_Map[2]; int s_Front;
float s_AirKey[4]; bool s_AirReady;        // kekeruhan, g, albedo hamburan, albedo tanah saat T & Psi dihitung
unsigned s_Serial;

bool Differs(float a, float b, float rel) { return fabsf(a - b) > rel * fmaxf(fabsf(b), 1e-3f); }
bool AirChanged(const In& in)
{
    return !s_AirReady || Differs(in.haze, s_AirKey[0], 0.02f) || Differs(in.mieAlbedo, s_AirKey[2], 0.01f) || Differs(in.groundAlbedo, s_AirKey[3], 0.05f);
}
float DirDelta(const float a[3], const float b[3]) { float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; return 1.0f - d; }

bool Changed(const In& a, const In& b)
{
    // 1 - cos: 0.05 derajat = 3.8e-7 (di bawah ketelitian float kecil), dipakai selisih komponen
    auto Moved = [](const float x[3], const float y[3], float eps) { return fabsf(x[0] - y[0]) + fabsf(x[1] - y[1]) + fabsf(x[2] - y[2]) > eps; };
    return Moved(a.sunDir, b.sunDir, 0.0008f) || Moved(a.moonDir, b.moonDir, 0.004f) ||
           Differs(a.haze, b.haze, 0.01f) || Differs(a.visibility, b.visibility, 0.02f) || Differs(a.mieG, b.mieG, 0.01f) ||
           Differs(a.mieAlbedo, b.mieAlbedo, 0.01f) || Differs(a.groundAlbedo, b.groundAlbedo, 0.05f) ||
           (a.moonLux > 0.002f) != (b.moonLux > 0.002f);
}

void SetSource(Source& s, const float d[3])
{
    memcpy(s.dir, d, 12);
    s.elev = asinf(Clamp(d[2], -1.0f, 1.0f));
}

void SkyRow(const Air& a, Source& s, int i)
{
    const float z = RowSin(i);
    // senja jauh: di bawah -14 derajat bentuknya tidak dipakai lagi (bobot matahari 0)
    const float el = s.elev < D2R(-14.0f) ? D2R(-14.0f) : s.elev;
    for(int j = 0; j < SA; ++j) SkyRay(a, el, z, (float)j / (SA - 1) * kPI, s.R[i][j], s.M[i][j], s.P[i][j]);
}

void FinishSource(const Air& a, Source& s)
{
    float e[3]; Irradiance(s, a.g, e);
    const float l = Luma(e);
    s.invE = l > 1e-30f ? 1.0f / l : 0.0f;
}

// arah texel peta (kebalikan PseudoAz)
// baris peta -> sin elevasi: rapat di horizon (~v^2) dan rata dalam sudut di dekat zenit; baris 0 tepat horizon, baris
// terakhir tepat zenit (semua azimut bertemu, tanpa jepitan)
inline float MapZ(float row)
{
    const float v = Clamp(row / (NE - 1), 0.0f, 1.0f), u = v * v;
    return u * (2.0f - u);
}
inline float MapRow(float z) { return sqrtf(z / (1.0f + sqrtf(1.0f - z))) * (NE - 1); }

void TexelDir(int i, int j, float d[3])
{
    const float z = MapZ((float)i), cz = sqrtf(fmaxf(1.0f - z * z, 0.0f));
    float a = (j + 0.5f) / NA * 4.0f;                              // 0..4: +x -> +y -> -x -> -y
    float x, y;
    if(a < 1.0f)      { x = 1.0f - a; y = a; }
    else if(a < 2.0f) { x = 1.0f - a; y = 2.0f - a; }
    else if(a < 3.0f) { x = a - 3.0f; y = 2.0f - a; }
    else              { x = a - 3.0f; y = a - 4.0f; }
    const float l = cz / sqrtf(x * x + y * y);
    d[0] = x * l; d[1] = y * l; d[2] = z;
}

void BakeRow(Job& J, Map& m, int i)
{
    const float dz = MapZ(i + 0.5f) - MapZ(i - 0.5f);
    const float iso = 1.0f / kPI;
    static const float kNight[3] = { 0.75f, 0.85f, 1.00f };        // langit malam (airglow + bintang), = math/physics
    static const float kTwi[3]   = { 0.55f, 0.70f, 1.00f };        // hamburan orde tinggi senja: biru ozon
    const float ln = Luma(kNight), lt = Luma(kTwi);
    float hsun[2] = { s_Src[0].dir[0], s_Src[0].dir[1] }, hmoon[2] = { s_Src[1].dir[0], s_Src[1].dir[1] };
    auto Az = [](const float d[3], const float h[2])
    {
        const float a = sqrtf(d[0] * d[0] + d[1] * d[1]), b = sqrtf(h[0] * h[0] + h[1] * h[1]);
        if(a < 1e-5f || b < 1e-5f) return 0.0f;
        return acosf(Clamp((d[0] * h[0] + d[1] * h[1]) / (a * b), -1.0f, 1.0f));
    };
    float prevA = 0.0f;
    for(int j = 0; j < NA; ++j)
    {
        float d[3]; TexelDir(i, j, d);
        float clear[3] = { 0, 0, 0 };
        const float muS = d[0] * s_Src[0].dir[0] + d[1] * s_Src[0].dir[1] + d[2] * s_Src[0].dir[2];
        const float muM = d[0] * s_Src[1].dir[0] + d[1] * s_Src[1].dir[1] + d[2] * s_Src[1].dir[2];
        if(J.wSun > 0.0f)
        {
            float L[3]; SourceAt(s_Src[0], J.air.g, d[2], Az(d, hsun), muS, L);
            // senja dalam: hamburan orde tinggi mengisi langit yang sudah di dalam bayangan Bumi
            for(int c = 0; c < 3; ++c) clear[c] += J.wSun * Lerp(L[c] * s_Src[0].invE, kTwi[c] / lt * iso, J.twilight);
        }
        if(J.wMoon > 0.0f)
        {
            float L[3]; SourceAt(s_Src[1], J.air.g, d[2], Az(d, hmoon), muM, L);
            for(int c = 0; c < 3; ++c) clear[c] += J.wMoon * L[c] * s_Src[1].invE;
        }
        for(int c = 0; c < 3; ++c)
        {
            clear[c] += J.wIso * kNight[c] / ln * iso;
            m.px[i][j][c] = Lerp(clear[c], iso, J.fogIso);
        }
        m.px[i][j][3] = 1.0f;
        // lebar azimut texel (sudut semu tidak rata)
        float e0, e1;
        {
            const float a0 = (float)j / NA * 4.0f, a1 = (float)(j + 1) / NA * 4.0f;
            auto Ang = [](float a) { const float q = floorf(a), f = a - q; return (q + atan2f(f, 1.0f - f) * (2.0f / kPI)) * (0.5f * kPI); };
            e0 = j ? prevA : Ang(a0); e1 = Ang(a1); prevA = e1;
        }
        const float dw = dz * (e1 - e0);
        for(int c = 0; c < 3; ++c)
        {
            const double L = (double)m.px[i][j][c] * dw;
            J.sum[c]   += L * d[2];
            // dinding menghadap sisi terang / membelakangi / menyamping (rata-rata kiri & kanan)
            const float w = d[0] * J.axis[0] + d[1] * J.axis[1];
            if(w > 0.0f) J.front[c] += L * w; else J.back[c] -= L * w;
            J.side[c] += 0.5 * L * fabsf(d[0] * J.axis[1] - d[1] * J.axis[0]);
        }
        const float el = d[2];
        if(muS < 0.9063f && muM < 0.9063f && el > 0.5736f && el < 0.9659f)          // 35..75 derajat, > 25 dari sumber
        {
            for(int c = 0; c < 3; ++c) J.top[c] += (double)m.px[i][j][c] * dw;
            J.topW += dw;
        }
    }
}

void StartJob()
{
    Job& J = s_Job;
    memset(&J, 0, sizeof(J));
    J.in = s_Req;
    MakeAir(J.in, J.air);
    SetSource(s_Src[0], J.in.sunDir);
    SetSource(s_Src[1], J.in.moonDir);
    const float se = s_Src[0].elev, me = s_Src[1].elev;
    J.wSun  = Smooth(D2R(-16.0f), D2R(-10.0f), se);
    J.wMoon = (1.0f - J.wSun) * Smooth(D2R(-2.0f), D2R(4.0f), me) * Clamp(J.in.moonLux / 0.01f, 0.0f, 1.0f);
    J.wIso  = 1.0f - J.wSun - J.wMoon;
    J.twilight = 0.85f * (1.0f - Smooth(D2R(-9.0f), D2R(-1.5f), se));
    J.fogIso = 1.0f - Smooth(300.0f, 3000.0f, J.in.visibility);
    {
        const float* d = J.wSun > 0.0f ? J.in.sunDir : J.in.moonDir;
        const float l = sqrtf(d[0] * d[0] + d[1] * d[1]);
        J.axis[0] = l > 1e-4f ? d[0] / l : 1.0f; J.axis[1] = l > 1e-4f ? d[1] / l : 0.0f;
    }
    J.phase = AirChanged(J.in) ? TRANS : SKY0;
    if(J.phase == TRANS) s_AirReady = false;                      // tabel ditimpa bertahap: tidak sah sampai selesai
    J.i = 0;
}

void Publish()
{
    Job& J = s_Job;
    Map& m = s_Map[s_Front ^ 1];
    float e[3] = { (float)J.sum[0], (float)J.sum[1], (float)J.sum[2] };
    const float k = 1.0f / fmaxf(Luma(e), 1e-20f);
    for(int i = 0; i < NE; ++i) for(int j = 0; j < NA; ++j) for(int c = 0; c < 3; ++c) m.px[i][j][c] *= k;
    for(int c = 0; c < 3; ++c)
    {
        m.color[c] = e[c] * k;
        // dinding: nilai tepat di sisi terang, sisi seberang & samping
        const float f = (float)J.front[c] * k, b = (float)J.back[c] * k, s = (float)J.side[c] * k;
        m.wallC[c] = s - 0.5f * m.color[c];
        m.wallL[c] = 0.5f * (f - b);
        m.wallQ[c] = 0.5f * (f + b) - s;
        m.top[c] = J.topW > 0.0 ? (float)(J.top[c] / J.topW) * k : m.color[c] / kPI;
    }
    // horizon 1.5 derajat: rata-rata azimut sesungguhnya
    double h[3] = { 0, 0, 0 };
    for(int j = 0; j < 72; ++j)
    {
        const float a = (j + 0.5f) / 72.0f * 2.0f * kPI, ce = cosf(D2R(1.5f));
        const float d[3] = { cosf(a) * ce, sinf(a) * ce, sinf(D2R(1.5f)) };
        float L[3]; Sample(m, d, L);
        for(int c = 0; c < 3; ++c) h[c] += L[c];
    }
    for(int c = 0; c < 3; ++c) m.horizon[c] = (float)(h[c] / 72.0);
    m.axis[0] = J.axis[0]; m.axis[1] = J.axis[1];
    m.fogIso = J.fogIso;
    m.in = J.in;
    m.serial = ++s_Serial;
    s_Front ^= 1;
    J.phase = IDLE;
}

} // namespace

void Init()
{
    if(!s_ColReady)
    {
        for(int i = 0; i < TH; ++i)
        {
            const float h = RowH(i), mh = MuHor(h);
            for(int j = 0; j < TM; ++j)
            {
                const float u = (float)j / (TM - 1);
                Columns(h, mh + (1.0f - mh) * u * u, s_Col[i][j]);
            }
        }
        for(int k = 0; k < MDIR; ++k)                              // Fibonacci
        {
            const float z = 1.0f - (k + 0.5f) * 2.0f / MDIR, r = sqrtf(1.0f - z * z), a = 2.39996323f * k;
            s_Dir[k][0] = r * cosf(a); s_Dir[k][1] = r * sinf(a); s_Dir[k][2] = z;
        }
        s_ColReady = true;
    }
    Reset();
}

void Reset()
{
    memset(&s_Job, 0, sizeof(s_Job));
    s_HaveReq = s_AirReady = false; s_Serial = 0; s_Front = 0;
    s_Map[0].serial = s_Map[1].serial = 0;
}

void Request(const In& in) { s_Req = in; s_HaveReq = true; }

bool NeedsJump(const In& in)
{
    const Map& m = s_Map[s_Front];
    if(!m.serial) return true;
    return DirDelta(in.sunDir, m.in.sunDir) > 0.0014f /* 3 derajat */ || Differs(in.haze, m.in.haze, 0.35f);
}

void Restart() { s_Job.phase = IDLE; }

float Moved()
{
    const Map& m = s_Map[s_Front];
    if(!m.serial || !s_HaveReq) return 180.0f;
    const float x = s_Req.sunDir[0] - m.in.sunDir[0], y = s_Req.sunDir[1] - m.in.sunDir[1], z = s_Req.sunDir[2] - m.in.sunDir[2];
    return sqrtf(x * x + y * y + z * z) * 57.29578f;
}

float Overcast(float z, float fogIso)
{
    return Lerp(9.0f / (7.0f * kPI) * (1.0f + 2.0f * Clamp(z, 0.0f, 1.0f)) / 3.0f, 1.0f / kPI, fogIso);   // CIE overcast
}

void Average(const Map& m, float C, float Eclear, float E, Mean& o)
{
    C = Clamp(C, 0.0f, 1.0f);
    const float q = E > 0.0f ? (1.0f - C) * Eclear / E : 1.0f - C, r = Clamp(q, 0.0f, 1.0f);      // bagian langit cerah
    const float hz = Overcast(0.0262f, m.fogIso), tp = Overcast(0.82f, m.fogIso);
    const float wall = Lerp(0.396f, 0.5f, m.fogIso) - 0.5f;            // iradiansi dinding langit CIE overcast / horizontal
    for(int c = 0; c < 3; ++c)
    {
        o.color[c] = Lerp(1.0f, m.color[c], r);
        o.wallC[c] = Lerp(wall, m.wallC[c], r);
        o.wallL[c] = m.wallL[c] * r; o.wallQ[c] = m.wallQ[c] * r;
        o.horizon[c] = m.horizon[c] * q + hz * C; o.top[c] = m.top[c] * q + tp * C;
    }
}

const Map& Current() { return s_Map[s_Front]; }
int UnitsPerMap() { return SE + NE; }

bool Step(int units)
{
    if(!s_ColReady || !s_HaveReq) return false;
    Job& J = s_Job;
    if(J.phase == IDLE)
    {
        const Map& m = s_Map[s_Front];
        if(m.serial && !Changed(s_Req, m.in)) return false;
        StartJob();
    }
    for(int left = units < 0 ? 1 << 30 : units; left > 0; )
        switch(J.phase)
        {
        case TRANS:                                               // murah: 8 baris per satuan
            for(int k = 0; k < 8 && J.i < TH; ++k) TransRow(J.air, J.i++);
            --left;
            if(J.i >= TH) { J.phase = PSI; J.i = 0; }
            break;
        case PSI:
            for(int k = 0; k < 2 && J.i < MH * MS; ++k, ++J.i) PsiCell(J.air, J.i / MS, J.i % MS);
            --left;
            if(J.i >= MH * MS)
            {
                s_AirReady = true;
                s_AirKey[0] = J.in.haze; s_AirKey[1] = J.in.mieG; s_AirKey[2] = J.in.mieAlbedo; s_AirKey[3] = J.in.groundAlbedo;
                J.phase = SKY0; J.i = 0;
            }
            break;
        case SKY0:
        case SKY1:
        {
            const int k = J.phase == SKY0 ? 0 : 1;
            if((k ? J.wMoon : J.wSun) > 0.0f)
            {
                SkyRow(J.air, s_Src[k], J.i++);
                --left;
                if(J.i < SE) break;
                FinishSource(J.air, s_Src[k]);
            }
            J.phase = k ? BAKE : SKY1; J.i = 0;
            break;
        }
        case BAKE:
            BakeRow(J, s_Map[s_Front ^ 1], J.i++);
            --left;
            if(J.i >= NE) { Publish(); return true; }
            break;
        default: return false;
        }
    return false;
}

float PseudoAz(float x, float y)
{
    const float s = fabsf(x) + fabsf(y);
    if(s < 1e-6f) return 0.0f;
    const float p = x / s;                                        // 1 .. -1
    return (y >= 0.0f ? 1.0f - p : 3.0f + p) * 0.25f;
}

void Sample(const Map& m, const float d[3], float out[3])
{
    const float z = Clamp(d[2], 0.0f, 1.0f);
    float fx = PseudoAz(d[0], d[1]) * NA - 0.5f, fy = MapRow(z);
    int x = (int)floorf(fx), y = (int)fy;
    fx -= (float)x;
    if(y > NE - 2) y = NE - 2;
    fy -= (float)y;
    const int x0 = (x + NA) % NA, x1 = (x + 1 + NA) % NA;
    for(int c = 0; c < 3; ++c)
        out[c] = Lerp(Lerp(m.px[y][x0][c], m.px[y][x1][c], fx), Lerp(m.px[y + 1][x0][c], m.px[y + 1][x1][c], fx), fy);
}

float ClearSkyLux(float elev, float E0, float haze, float g, float omega, float albedo, float color[3])
{
    In in; memset(&in, 0, sizeof(in));
    in.haze = haze; in.mieG = g; in.mieAlbedo = omega; in.groundAlbedo = albedo;
    Air a; MakeAir(in, a);
    for(int i = 0; i < TH; ++i) TransRow(a, i);
    for(int i = 0; i < MH * MS; ++i) PsiCell(a, i / MS, i % MS);
    s_AirReady = false;                                            // tabel bersama ditimpa: hitung ulang di pekerjaan berikutnya
    static Source s;
    const float d[3] = { cosf(elev), 0.0f, sinf(elev) };
    SetSource(s, d);
    for(int i = 0; i < SE; ++i) for(int j = 0; j < SA; ++j) SkyRay(a, elev, RowSin(i), (float)j / (SA - 1) * kPI, s.R[i][j], s.M[i][j], s.P[i][j]);
    float e[3]; Irradiance(s, a.g, e);
    const float l = Luma(e);
    if(color) for(int c = 0; c < 3; ++c) color[c] = l > 0.0f ? e[c] / l : 1.0f;
    return l * E0;
}

} // namespace iris::atmo
