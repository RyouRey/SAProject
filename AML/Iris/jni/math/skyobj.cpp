// skyobj.cpp - lihat skyobj.h
#include "math/skyobj.h"
#include "math/physics.h"
#include <math.h>
#include <string.h>

namespace iris::skyobj {

static const float kPI = 3.14159265f;
static const float kStarE0 = 2.54e-6f;                // lux untuk magnitudo V = 0


// ================================================================== astronomi (murni)
float LST(float hours, float dayOfYear, float solarNoon)
{
    // sama dengan math/worldstate: deklinasi matahari = 23.44 sin(2 pi (284 + N) / 365) -> bujur ekliptika
    // lambda = 2 pi (N - 81) / 365; sudut jam matahari = 15 deg/jam dari tengah hari
    const float eps = 23.44f * kPI / 180.0f;
    float lam = 2.0f * kPI * (dayOfYear - 81.0f) / 365.0f;
    float ra  = atan2f(cosf(eps) * sinf(lam), cosf(lam));
    float H   = 2.0f * kPI / 24.0f * (hours - solarNoon);
    return H + ra;
}

void EqToWorld(float lst, float latDeg, float m[9])
{
    // h = LST - RA:  timur = -cos d sin h,  utara = cos p sin d - sin p cos d cos h,  atas = sin p sin d + cos p cos d cos h
    float sl = sinf(lst), cl = cosf(lst), p = latDeg * kPI / 180.0f, sp = sinf(p), cp = cosf(p);
    // kolom mayor: m[c * 3 + r]
    m[0] = -sl;      m[3] = cl;       m[6] = 0.0f;   // baris timur
    m[1] = -sp * cl; m[4] = -sp * sl; m[7] = cp;     // baris utara
    m[2] = cp * cl;  m[5] = cp * sl;  m[8] = sp;     // baris atas
}

// peta maria (sama persis dengan skyMoonAlbedo di sky.glsl): lintang, bujur selenografis (derajat),
// jari-jari (derajat), kegelapan (negatif = kawah terang)
struct Mare { float lat, lon, r, k; };
static const Mare kMaria[] = {
    { 18.0f, -57.0f, 22.0f, 0.40f }, {  5.0f, -60.0f, 15.0f, 0.40f },   // Oceanus Procellarum
    { 33.0f, -16.0f, 16.0f, 0.45f },                                    // Imbrium
    { 28.0f,  17.5f, 10.0f, 0.45f },                                    // Serenitatis
    {  8.5f,  31.0f, 12.0f, 0.48f },                                    // Tranquillitatis
    { 17.0f,  59.0f,  7.5f, 0.45f },                                    // Crisium
    { -8.0f,  51.0f, 10.0f, 0.40f },                                    // Fecunditatis
    {-15.0f,  35.0f,  5.5f, 0.40f },                                    // Nectaris
    {-21.0f, -17.0f, 10.0f, 0.38f },                                    // Nubium
    {-24.0f, -39.0f,  6.0f, 0.40f },                                    // Humorum
    { 56.0f,   1.0f,  6.0f, 0.35f }, { 57.0f, -20.0f, 6.0f, 0.35f }, { 55.0f, 25.0f, 5.0f, 0.35f },   // Frigoris
    { 13.0f,   4.0f,  4.5f, 0.38f },                                    // Vaporum
    {  7.0f, -31.0f,  8.0f, 0.35f },                                    // Insularum
    {-10.0f, -23.0f,  5.0f, 0.35f },                                    // Cognitum
    {-43.0f, -11.0f,  2.5f, -0.35f }, {-43.0f, -11.0f, 12.0f, -0.08f },  // Tycho + sinar
    {  9.6f, -20.0f,  2.0f, -0.25f },                                   // Copernicus
    {  8.0f, -38.0f,  1.5f, -0.20f },                                   // Kepler
    { 24.0f, -47.5f,  1.2f, -0.30f },                                   // Aristarchus
};
static const int kMariaCount = (int)(sizeof(kMaria) / sizeof(kMaria[0]));
static const float kMoonAlbedoNorm = 1.0f / 0.86f;   // rata-rata piringan dekat ~1

static float Smoothstep(float a, float b, float x) { float t = (x - a) / (b - a); t = t < 0 ? 0 : (t > 1 ? 1 : t); return t * t * (3 - 2 * t); }

float MoonAlbedo(const float nL[3])
{
    float a = 1.0f;
    for(int i = 0; i < kMariaCount; ++i)
    {
        float la = kMaria[i].lat * kPI / 180.0f, lo = kMaria[i].lon * kPI / 180.0f;
        float c[3] = { cosf(la) * sinf(lo), sinf(la), cosf(la) * cosf(lo) };
        float d = nL[0] * c[0] + nL[1] * c[1] + nL[2] * c[2];
        d = d > 1.0f ? 1.0f : (d < -1.0f ? -1.0f : d);
        float ang = acosf(d) * 180.0f / kPI;
        a *= 1.0f - kMaria[i].k * (1.0f - Smoothstep(kMaria[i].r * 0.7f, kMaria[i].r * 1.1f, ang));
    }
    return a * kMoonAlbedoNorm;
}

static void Norm3(float v[3]) { float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if(l > 1e-12f) { v[0] /= l; v[1] /= l; v[2] /= l; } }
static float Dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float Luma(const float c[3]) { return 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]; }

float PixelSolidAngle(const float vw[2], int vpW, int vpH)
{
    // satu piksel di tengah layar: atan(2 tan setengah sudut / piksel) per sumbu
    if(vpW < 1) vpW = 1;
    if(vpH < 1) vpH = 1;
    float sr = atanf(2.0f * vw[0] / (float)vpW) * atanf(2.0f * vw[1] / (float)vpH);
    return sr > 1e-14f ? sr : 1e-7f;
}

void ComputeFrame(const WorldState& w, const FrameIn& in, Frame& f, MoonCache* cache)
{
    memset(&f, 0, sizeof(f));
    EqToWorld(LST(w.time[0], w.time[1], in.solarNoon), in.latitude, f.eqToWorld);

    // titik bintang = PSF mata/tampilan (~1 menit busur, < 1 piksel HP): lebar tetap dalam piksel, bukan ikut
    // resolusi. Layar lebih tajam -> sudut ruang piksel lebih kecil -> bintang lebih terang per piksel (seperti nyata)
    f.starSigmaPx = fmaxf(0.4f, in.starSize);

    // ---- bulan: basis piringan (kanan, utara langit, arah pandang)
    float fd[3] = { w.moonDir[0], w.moonDir[1], w.moonDir[2] };
    Norm3(fd);
    float p = in.latitude * kPI / 180.0f;
    float pole[3] = { 0.0f, cosf(p), sinf(p) };
    float k = Dot3(pole, fd);
    float up[3] = { pole[0] - k * fd[0], pole[1] - k * fd[1], pole[2] - k * fd[2] };
    if(Dot3(up, up) < 1e-8f) { up[0] = 0; up[1] = 0; up[2] = 1; }
    Norm3(up);
    float rt[3] = { fd[1] * up[2] - fd[2] * up[1], fd[2] * up[0] - fd[0] * up[2], fd[0] * up[1] - fd[1] * up[0] };
    Norm3(rt);
    memcpy(f.moonDir, fd, sizeof(fd)); memcpy(f.moonUp, up, sizeof(up)); memcpy(f.moonRight, rt, sizeof(rt));
    float scale = in.moonScale > 0.1f ? in.moonScale : 0.1f;
    f.moonTan = tanf(kMoonRadius * scale);
    f.moonCosHide = cosf(kMoonRadius * scale * 1.05f);

    // ---- energi: rata-rata bentuk (Lommel-Seeliger x albedo) di piringan -> radiansi per satuan bentuk
    float sun[3] = { w.sunDir[0], w.sunDir[1], w.sunDir[2] };
    Norm3(sun);
    float sL[3] = { Dot3(sun, rt), Dot3(sun, up), -Dot3(sun, fd) };   // lokal: kanan, utara, ke pengamat
    float mean = 0.0f, meanLit = 0.0f;
    if(cache && cache->valid && Dot3(cache->sL, sL) > 0.9999995f) { mean = cache->mean; meanLit = cache->meanLit; }
    else
    {
        const int G = 48;
        double sum = 0, lit = 0; int n = 0, nLit = 0;
        for(int j = 0; j < G; ++j) for(int i = 0; i < G; ++i)
        {
            float x = (i + 0.5f) / G * 2.0f - 1.0f, y = (j + 0.5f) / G * 2.0f - 1.0f, r2 = x * x + y * y;
            if(r2 >= 1.0f) continue;
            float nL[3] = { x, y, sqrtf(1.0f - r2) };
            float mu0 = Dot3(nL, sL), mu = nL[2];
            float ls = mu0 > 0.0f ? mu0 / (mu0 + mu + 1e-4f) : 0.0f;
            float v = ls * MoonAlbedo(nL);
            sum += v; ++n;
            if(ls > 0.0f) { lit += v; ++nLit; }
        }
        mean = n ? (float)(sum / n) : 0.0f;
        meanLit = nLit ? (float)(lit / nLit) : 0.0f;
        if(cache) { cache->valid = true; memcpy(cache->sL, sL, sizeof(sL)); cache->mean = mean; cache->meanLit = meanLit; ++cache->computed; }
    }
    float E[3] = { w.moonIrr[0], w.moonIrr[1], w.moonIrr[2] };      // pre-exposed (sudah ekstingsi & awan)
    const float omega = kPI * kMoonRadius * kMoonRadius;           // sudut ruang piringan nyata
    if(mean > 1e-5f && Luma(E) > 1e-12f && fd[2] > -0.03f)
    {
        for(int c = 0; c < 3; ++c) f.moonL[c] = E[c] / (omega * mean);
        float lumLit = Luma(f.moonL) * meanLit;
        f.moonL[3] = (in.moonAdaptLum > 0.0f && lumLit > in.moonAdaptLum) ? in.moonAdaptLum / lumLit : 1.0f;
        f.moonVisible = true;
    }
}

// warna bintang dari suhu (benda hitam pada 610/550/465 nm, putih D65 ~6504 K), luminans 1
void StarColor(float K, float out[3])
{
    static const float lam[3] = { 610e-9f, 550e-9f, 465e-9f };
    float c[3];
    for(int i = 0; i < 3; ++i)
    {
        double x = lam[i] / 550e-9, c2 = 0.014388 / lam[i];
        double b = 1.0 / (pow(x, 5.0) * (exp(c2 / K) - 1.0));
        double wt = 1.0 / (pow(x, 5.0) * (exp(c2 / 6504.0) - 1.0));
        c[i] = (float)(b / wt);
    }
    float l = Luma(c);
    for(int i = 0; i < 3; ++i) out[i] = c[i] / l;
}

// buffer verteks bintang: per bintang 7 float (arah ekuator xyz, rgb iluminansi mikro-lux, magnitudo V),
// bintang sampai batas magnitudo (larik terurut terang -> redup). out boleh nullptr (hanya hitung).
int BuildStarVB(float limitMag, float gain, float* out)
{
    int n = 0;
    while(n < kStarCount && kStars[n].vmag100 <= (int)lroundf(limitMag * 100.0f)) ++n;
    if(!out) return n;
    for(int i = 0; i < n; ++i)
    {
        const StarRec& s = kStars[i];
        float* v = out + i * 7;
        v[0] = s.x / 32767.0f; v[1] = s.y / 32767.0f; v[2] = s.z / 32767.0f;
        float m = s.vmag100 / 100.0f, col[3];
        StarColor((float)s.kelvin, col);
        float E = kStarE0 * powf(10.0f, -0.4f * m) * 1e6f * gain;
        v[3] = col[0] * E; v[4] = col[1] * E; v[5] = col[2] * E; v[6] = m;
    }
    return n;
}

bool SunBasis(const float sunDir[3], float d[3], float r[3], float u[3])
{
    float l = sqrtf(sunDir[0] * sunDir[0] + sunDir[1] * sunDir[1] + sunDir[2] * sunDir[2]);
    if(l < 1e-6f) return false;
    for(int i = 0; i < 3; ++i) d[i] = sunDir[i] / l;
    r[0] = d[1]; r[1] = -d[0]; r[2] = 0.0f;
    float rl = sqrtf(r[0] * r[0] + r[1] * r[1]);
    if(rl < 1e-4f) { r[0] = 1; r[1] = 0; rl = 1; }
    r[0] /= rl; r[1] /= rl;
    u[0] = r[1] * d[2] - r[2] * d[1]; u[1] = r[2] * d[0] - r[0] * d[2]; u[2] = r[0] * d[1] - r[1] * d[0];
    return true;
}

void AureoleParams(const WorldState& w, float gain, float out[4])
{
    const float th0 = 0.0087f, thM = 0.21f, f = 0.05f;               // 0.5 derajat, 12 derajat
    out[0] = 0.0f; out[1] = th0 * th0; out[2] = 1.0f / (thM * thM); out[3] = 0.0f;
    const float dl = sqrtf(w.sunDir[0] * w.sunDir[0] + w.sunDir[1] * w.sunDir[1] + w.sunDir[2] * w.sunDir[2]);
    if(!(gain > 0.0f) || dl < 1e-6f) return;
    const float elev = asinf(fmaxf(-1.0f, fminf(1.0f, w.sunDir[2] / dl)));
    const float m = phys::AirMass(fmaxf(elev, 0.0f));
    const float tau = w.scatter[3] * m;                              // kedalaman optik aerosol miring (sama dengan peredup matahari)
    const float om = w.fogMie[3] > 0.0f ? w.fogMie[3] : 0.9f;
    double a = (double)th0 * th0 / ((double)thM * thM), e1 = -0.5772156649 - log(a), term = 1.0;
    for(int k = 1; k < 12; ++k) { term *= -a / k; e1 -= term / k; }  // E1(a) = -gamma - ln a - sum (-a)^k / (k k!)
    const double N = 3.14159265358979 * exp(a) * e1;
    out[0] = (float)(gain * om * fminf(tau, 0.8f) * f / N);
    out[3] = 1.0f / (1200.0f * m);
}

bool SunOnTangentPlane(const float sunDir[3], const float sr[3], const float up[3], const float at[3], const float vw[2],
                       float out[3])
{
    const float dl = sqrtf(sunDir[0] * sunDir[0] + sunDir[1] * sunDir[1] + sunDir[2] * sunDir[2]);
    if(!(dl > 1e-6f)) return false;
    float d[3]; for(int i = 0; i < 3; ++i) d[i] = sunDir[i] / dl;
    const float x = sr[0] * d[0] + sr[1] * d[1] + sr[2] * d[2];
    const float y = up[0] * d[0] + up[1] * d[1] + up[2] * d[2];
    const float z = at[0] * d[0] + at[1] * d[1] + at[2] * d[2];
    if(!(z > 0.17f)) return false;                                   // di depan (< 80 derajat dari arah pandang)
    out[0] = x / z; out[1] = y / z;
    out[2] = (fabsf(out[0]) < vw[0] && fabsf(out[1]) < vw[1]) ? 1.0f : 0.0f;
    return true;
}

} // namespace iris::skyobj
