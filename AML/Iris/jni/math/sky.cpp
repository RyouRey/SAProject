// sky.cpp - langit, matahari, awan, kabut & cahaya dunia untuk timecyc buatan (murni, tanpa akses game)
//
// Semua besaran dari WorldState (pre-exposed: nilai fisika x exposure). Keluarannya nilai TAMPILAN untuk shader
// asli game, yang menghitung di ruang warna layar (gamma), tanpa tone mapping. Jadi setiap nilai dilewatkan ke
// kamera yang sama dengan physics.glsl: kompensasi EV -> tone mapping -> sRGB. Hasilnya, kategori yang masih
// memakai shader asli tampil konsisten dengan bangunan berpencahayaan fisika.
//
// Model:
//  - radiansi langit : peta langit math/atmo (atmosfer bola, hamburan multi, awan, kabut), rata-rata azimut di atas
//                      (35-75 derajat) dan di horizon (1.5 derajat = warna kabut game)
//  - matahari        : piringan = iradiansi normal / sudut ruang piringan (6.8e-5 sr); aureol = hamburan maju
//                      aerosol pada 4 deg dari matahari.
//  - awan            : albedo 0.7, disinari matahari di ketinggian awan (1500 m: transmisi lebih tinggi, tetap
//                      kena matahari sampai 1.2 deg di bawah horizon), diredam udara ke arah horizon.
//  - kabut           : Koschmieder (WorldState), kabut linear game dicocokkan ke kabut eksponensial.
//  - shader asli     : warna = tekstur x (ambient + arah x N.L). Ambient = tampilan(E_amb / pi),
//                      arah = tampilan((E_amb + E_utama) / pi) - ambient, sehingga sisi yang menghadap
//                      matahari dan sisi bayangan sama dengan hasil fisika untuk albedo 1.
#include "math/sky.h"
#include "math/physics.h"
#include <math.h>
#include <string.h>

namespace iris::sky {

static const float kPI = 3.14159265358979f;
static inline float D2R(float d) { return d * kPI / 180.0f; }
static inline float Clamp(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }
static inline float Smooth(float e0, float e1, float x) { float t = Clamp((x - e0) / (e1 - e0), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
static const float kLumW[3] = { 0.2126f, 0.7152f, 0.0722f };
static inline float Luma(const float v[3]) { return v[0] * kLumW[0] + v[1] * kLumW[1] + v[2] * kLumW[2]; }

// ------------------------------------------------------------------ kamera (salinan physics.glsl)
static float ToSrgb(float c)
{
    c = Clamp(c, 0.0f, 1.0f);
    return c < 0.0031308f ? c * 12.92f : 1.055f * powf(c, 1.0f / 2.4f) - 0.055f;
}

static void Tonemap(float x[3], float evComp, int mode)
{
    float k = exp2f(evComp);
    for(int c = 0; c < 3; ++c) x[c] = (x[c] > 0.0f ? x[c] : 0.0f) * k;
    if(mode == 1 || mode == 3)
    {
        float startC = 0.80f;
        if(mode == 3)
        {
            startC = 0.76f;
            float m = fminf(x[0], fminf(x[1], x[2]));
            float off = m < 0.08f ? m - 6.25f * m * m : 0.04f;
            for(int c = 0; c < 3; ++c) x[c] -= off;
        }
        const float desat = 0.15f;
        float peak = fmaxf(x[0], fmaxf(x[1], x[2]));
        if(peak < startC) return;
        float d = 1.0f - startC;
        float newPeak = 1.0f - d * d / (peak + d - startC);
        for(int c = 0; c < 3; ++c) x[c] *= newPeak / peak;
        // sama dengan physShoulder (physics.glsl): desaturasi mulai di atas puncak PHYS_HDR_INV_LIMIT 0.98
        const float pd = d * d / (1.0f - 0.98f) - d + startC;
        float gg = 1.0f - 1.0f / (desat * fmaxf(peak - pd, 0.0f) + 1.0f);
        for(int c = 0; c < 3; ++c) x[c] = Lerp(x[c], newPeak, gg);
    }
    else if(mode == 2)
    {
        // ACES (fit RRT+ODT, Stephen Hill) - matriks baris = kolom mat3 GLSL
        static const float aIn[3][3]  = { { 0.59719f, 0.35458f, 0.04823f }, { 0.07600f, 0.90834f, 0.01566f }, { 0.02840f, 0.13383f, 0.83777f } };
        static const float aOut[3][3] = { { 1.60475f, -0.53108f, -0.07367f }, { -0.10208f, 1.10813f, -0.00605f }, { -0.00327f, -0.07276f, 1.07602f } };
        float c[3], r[3];
        for(int i = 0; i < 3; ++i) c[i] = aIn[i][0] * x[0] + aIn[i][1] * x[1] + aIn[i][2] * x[2];
        for(int i = 0; i < 3; ++i)
        {
            float a = c[i] * (c[i] + 0.0245786f) - 0.000090537f;
            float b = c[i] * (0.983729f * c[i] + 0.4329510f) + 0.238081f;
            r[i] = a / b;
        }
        for(int i = 0; i < 3; ++i) x[i] = Clamp(aOut[i][0] * r[0] + aOut[i][1] * r[1] + aOut[i][2] * r[2], 0.0f, 1.0f);
    }
    else
        for(int c = 0; c < 3; ++c) x[c] = Clamp(x[c], 0.0f, 1.0f);
}

void Display(const float L[3], float evComp, int tonemap, float out[3])
{
    float x[3] = { L[0], L[1], L[2] };
    for(int c = 0; c < 3; ++c) if(!(x[c] < 1e30f)) x[c] = 1e30f;   // inf/NaN -> sangat terang
    Tonemap(x, evComp, tonemap);
    for(int c = 0; c < 3; ++c) out[c] = ToSrgb(x[c]);
}

struct Atmos
{
    float tauR[3], tauM[3], tauO[3];
    float g, omegaM;
};

static float PhaseR(float mu) { return 0.0596831f * (1.0f + mu * mu); }                 // 3/(16 pi)
static float PhaseHG(float mu, float g)
{
    float g2 = g * g;
    float d = 1.0f + g2 - 2.0f * g * mu;
    return 0.0795775f * (1.0f - g2) / (d * sqrtf(d));                                 // 1/(4 pi)
}

// ------------------------------------------------------------------ utama
void Compute(const SkyIn& in, SkyOut& o)
{
    memset(&o, 0, sizeof(o));
    const WorldState& w = in.w;
    const float pre   = w.sky[3];                     // exposure (pre-exposure)
    const float ev    = in.evComp;
    const int   tm    = in.tonemap;
    const float cloud = Clamp(w.atmos[0], 0.0f, 1.0f);
    const float haze  = w.atmos[1] > 0.0f ? w.atmos[1] : 1.0f;
    const float lampsOn = Clamp(w.skyIrr[3], 0.0f, 1.0f);

    Atmos a;
    phys::Tau(haze, a.tauR, a.tauM, a.tauO);
    a.g = w.fogRay[3] > 0.0f ? w.fogRay[3] : 0.7f;
    a.omegaM = w.fogMie[3] > 0.0f ? w.fogMie[3] : 0.9f;

    float sunDir[3]  = { w.sunDir[0],  w.sunDir[1],  w.sunDir[2] };
    float moonDir[3] = { w.moonDir[0], w.moonDir[1], w.moonDir[2] };
    const float sunElev  = w.sunDir[3];
    const float moonElev = w.moonDir[3];

    // ---------------- cahaya (pre-exposed)
    float Esky[3], Egnd[3], Esun[3], Emoon[3];
    for(int c = 0; c < 3; ++c)
    {
        Esky[c]  = w.skyIrr[c];
        Egnd[c]  = w.groundIrr[c];
        Esun[c]  = w.sunIrr[c];
        Emoon[c] = w.moonIrr[c];
    }

    // ---------------- langit: rata-rata azimut dari peta langit (math/atmo) x luminans cahaya langit WorldState
    const float Elum = Luma(Esky);
    float Ltop[3], Lbot[3];
    for(int c = 0; c < 3; ++c) { Ltop[c] = in.domeTop[c] * Elum; Lbot[c] = in.domeHorizon[c] * Elum; }

    float Dtop[3], Dbot[3];
    Display(Ltop, ev, tm, Dtop);
    Display(Lbot, ev, tm, Dbot);
    for(int c = 0; c < 3; ++c) { o.skyTop[c] = Dtop[c] * 255.0f; o.skyBottom[c] = Dbot[c] * 255.0f; }
    o.skyLumTop    = pre > 0.0f ? Luma(Ltop) / pre : 0.0f;
    o.skyLumBottom = pre > 0.0f ? Luma(Lbot) / pre : 0.0f;

    // ---------------- sumber cahaya utama (matahari, malam: bulan)
    float lumSun = Luma(Esun), lumMoon = Luma(Emoon);
    o.keyIsMoon = (sunElev <= 0.0f && lumMoon > lumSun) ? 1 : 0;
    const float* Ekey = o.keyIsMoon ? Emoon : Esun;
    const float* kd   = o.keyIsMoon ? moonDir : sunDir;
    {
        float l = sqrtf(kd[0] * kd[0] + kd[1] * kd[1] + kd[2] * kd[2]);
        for(int c = 0; c < 3; ++c) o.keyDir[c] = l > 1e-6f ? kd[c] / l : (c == 2 ? 1.0f : 0.0f);
    }
    const float keyElev = o.keyIsMoon ? moonElev : sunElev;

    // ---------------- ambient & arah (shader asli)
    float Eup[3], Lamb[3], Llit[3], Damb[3], Dlit[3];
    for(int c = 0; c < 3; ++c)
    {
        Eup[c]  = Esky[c];
        Lamb[c] = 0.5f * (Eup[c] + Egnd[c]) / kPI;                    // rata-rata belahan atas & bawah
        Llit[c] = Lamb[c] + Ekey[c] / kPI;
    }
    Display(Lamb, ev, tm, Damb);
    Display(Llit, ev, tm, Dlit);
    for(int c = 0; c < 3; ++c)
    {
        o.ambient[c] = Damb[c];
        o.directional[c] = Dlit[c] > Damb[c] ? Dlit[c] - Damb[c] : 0.0f;
    }

    // ---------------- bayangan di tanah datar: rasio terang tampil bayangan / disinari
    {
        const float A = 0.2f;
        float sk = sinf(keyElev) > 0.0f ? sinf(keyElev) : 0.0f;
        float Lsh[3], Lli[3], Dsh[3], Dli[3];
        for(int c = 0; c < 3; ++c) { Lsh[c] = A * Eup[c] / kPI; Lli[c] = A * (Eup[c] + Ekey[c] * sk) / kPI; }
        Display(Lsh, ev, tm, Dsh);
        Display(Lli, ev, tm, Dli);
        float ls = Luma(Dsh), ll = Luma(Dli);
        float ratio = ll > 1e-6f ? Clamp(ls / ll, 0.0f, 1.0f) : 1.0f;
        o.shadow = o.poleShadow = 255.0f * (1.0f - ratio);
    }

    // ---------------- lampu: kolam cahaya di tanah, lampu lalu lintas, corona
    {
        float Enat = w.sky[1];                                          // lux alami total (horizontal)
        const float Epool = 20.0f, Etraffic = 3.0f;
        o.lightShadow    = 100.0f * lampsOn * Epool / (Epool + Enat);
        o.lightsOnGround = Etraffic / (Etraffic + Enat);
        // corona = silau lampu: kecerahan tampil ~ luminans lampu x exposure, jenuh sampai 6 EV di atas
        // adaptasi malam kota
        float evCity = log2f((in.adaptLux > 0.01f ? in.adaptLux : 0.01f) / 2.5f) + 6.0f;
        o.spriteBrightness = 0.3f * Clamp(exp2f(evCity - w.sky[2]), 0.0f, 1.0f);
    }

    // ---------------- kabut (game: linear dari fogStart ke far clip, maks 0.9)
    {
        float z = in.camZ > 0.0f ? in.camZ : 0.0f;
        float beta = w.fogRay[1] * expf(-z / 8000.0f) + w.fogMie[1] * expf(-z / 1200.0f);
        if(beta < 1e-6f) beta = 1e-6f;
        float Fp = 1.8f / beta;                                         // kabut linear ~ 1 - exp(-beta d)
        float F  = fminf(in.drawFar > 50.0f ? in.drawFar : 50.0f, Fp);
        if(F < 30.0f) F = 30.0f;
        float r  = Fp / F;                                              // >1: udara lebih jernih dari jarak pandang
        float S  = F * Clamp(in.edgeFog, 0.0f, 0.95f) * (1.0f - 1.0f / r);
        o.farClip = F;
        o.fogStart = fminf(S, F - 10.0f);
    }

    // ---------------- matahari
    {
        float ms = phys::AirMass(sunElev > 0.0f ? sunElev : 0.0f);
        float mu = cosf(D2R(4.0f));
        float Ldisc[3], Laur[3], Dd[3], Da[3];
        for(int c = 0; c < 3; ++c)
        {
            Ldisc[c] = Esun[c] / 6.8e-5f;
            Laur[c]  = Esun[c] * (a.tauR[c] * PhaseR(mu) + a.omegaM * a.tauM[c] * PhaseHG(mu, a.g)) * ms;
        }
        Display(Ldisc, ev, tm, Dd);
        Display(Laur, ev, tm, Da);
        for(int c = 0; c < 3; ++c) { o.sunCore[c] = Dd[c] * 255.0f; o.sunCorona[c] = Da[c] * 255.0f; }
        // silau piringan: radius tampak membesar dengan log kecerahan (0.27 deg = radius piringan asli)
        float B = Luma(Ldisc) * exp2f(ev);
        float alpha = D2R(0.27f) * (1.0f + 0.3f * log2f(B > 1.0f ? B : 1.0f));
        if(alpha > D2R(3.0f)) alpha = D2R(3.0f);
        o.sunSize = 10.0f * 0.95f * o.farClip * tanf(alpha) / 27.335f;
    }

    // ---------------- awan
    {
        const float hc = 1500.0f;
        const float dip = sqrtf(2.0f * hc / 6.371e6f);                  // horizon turun dilihat dari awan
        float e = sunElev + dip;
        float m = phys::AirMass(e > 0.0f ? e : 0.0f);
        float disk = Smooth(-0.0145f, 0.0145f, e);
        float E0 = 128000.0f * pre;
        float Ldirect[3], Lc[3], Db[3], Dc[3];
        float mh = phys::AirMass(D2R(5.0f));
        for(int c = 0; c < 3; ++c)
        {
            float tc = a.tauR[c] * expf(-hc / 8000.0f) + a.tauM[c] * expf(-hc / 1200.0f) + a.tauO[c];
            Ldirect[c] = E0 * expf(-tc * m) * disk * powf(1.0f - cloud, 1.5f);
            float Lcloud = 0.7f / kPI * (0.5f * Ldirect[c] + Esky[c]);
            float T = expf(-(a.tauR[c] * (1.0f - expf(-hc / 8000.0f)) + a.tauM[c] * (1.0f - expf(-hc / 1200.0f))) * mh);
            Lc[c] = Lcloud * T + Lbot[c] * (1.0f - T);
        }
        Display(Lc, ev, tm, Dc);
        for(int c = 0; c < 3; ++c) o.lowClouds[c] = Clamp(Dc[c] - Dbot[c], 0.0f, 1.0f) * 255.0f;   // digambar aditif
        // dasar awan (dilihat dari bawah): cahaya dari bawah + sedikit tembus matahari
        float Lb[3];
        float sh = sinf(sunElev) > 0.0f ? sinf(sunElev) : 0.0f;
        for(int c = 0; c < 3; ++c) Lb[c] = 0.6f / kPI * (Esky[c] + Egnd[c] + 0.1f * Esun[c] * sh);   // Egnd sudah termasuk pantulan lampu
        Display(Lb, ev, tm, Db);
        for(int c = 0; c < 3; ++c) o.cloudBottom[c] = Clamp(Db[c] / 0.75f, 0.0f, 1.0f) * 255.0f;   // game mengalikan 3/4
    }

    // ---------------- air & tanah jauh
    {
        float sh = sinf(sunElev) > 0.0f ? sinf(sunElev) : 0.0f;
        float shm = sinf(moonElev) > 0.0f ? sinf(moonElev) : 0.0f;
        static const float Rw[3] = { 0.010f, 0.030f, 0.035f };          // reflektansi tubuh air pesisir
        const float Fr = 0.12f;                                         // Fresnel rata-rata sudut pandang
        const float texMean = 0.55f;                                    // rata-rata tekstur air game
        float Lw[3], Dw[3], Lg[3], Dg[3];
        float beta = w.fogRay[1] + w.fogMie[1];
        float Tg = expf(-beta * 3000.0f);
        for(int c = 0; c < 3; ++c)
        {
            float Edown = Esun[c] * sh + Emoon[c] * shm + Esky[c];
            float Lrefl = 0.5f * (Ltop[c] + Lbot[c]);
            Lw[c] = Fr * Lrefl + (1.0f - Fr) * Rw[c] / kPI * Edown;
            Lg[c] = (0.2f / kPI * Edown) * Tg + Lbot[c] * (1.0f - Tg);
        }
        Display(Lw, ev, tm, Dw);
        Display(Lg, ev, tm, Dg);
        for(int c = 0; c < 3; ++c)
        {
            o.water[c] = Clamp(Dw[c] / texMean, 0.0f, 1.0f) * 255.0f;
            o.belowHorizon[c] = Dg[c] * 255.0f;
        }
    }
}

} // namespace iris::sky
