// physics.cpp - model fisika WorldState (murni, tanpa akses game)
//
// Waktu yang dipakai = waktu di dalam game (jam game dianggap waktu matahari lokal).
// Satuan: lux, meter, radian. Sumber model:
//  - posisi matahari   : deklinasi Cooper, sudut jam 15 deg/jam, lintang lokasi
//  - massa udara       : Kasten & Young (1989)
//  - transmisi         : Beer-Lambert per kanal RGB (680/550/440 nm):
//                        Rayleigh (beta laut, H=8 km), aerosol Angstrom (alpha 1.3), ozon (pita Chappuis)
//  - iluminansi        : konstanta iluminansi matahari 128 klx x koreksi jarak Bumi-Matahari
//  - langit senja      : kurva log-iluminansi senja sipil/nautika/astronomis
//  - awan              : Kasten & Czeplak (global = clear x (1 - 0.75 C^3.4))
//  - bulan             : fase sinodik 29.53 hari, magnitudo vs sudut fase (Allen), purnama 0.267 lux
//  - kabut             : Koschmieder, beta = 3.912 / jarak pandang
//  - warna langit difus: hamburan tunggal per kanal (1 - T_hambur) + 35% netral (hamburan ganda),
//                        senja biru (Chappuis), awan -> netral
//  - koefisien kabut   : Rayleigh permukaan laut (Bruneton 2017) + aerosol (Angstrom, mengecil di kabut tebal)
#include "math/physics.h"
#include <math.h>
#include <string.h>

namespace iris::phys {

namespace {

static const float kPI = 3.14159265358979f;
static inline float D2R(float d) { return d * kPI / 180.0f; }
static inline float R2D(float r) { return r * 180.0f / kPI; }
static inline float Clamp(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }
static inline float Smooth(float e0, float e1, float x) { float t = Clamp((x - e0) / (e1 - e0), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

} // namespace

int DayOfYear(int day, int month)
{
    static const int cum[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    if(month < 1 || month > 12 || day < 1 || day > 31) return 172;   // default 21 Juni
    return cum[month - 1] + day;
}

// ------------------------------------------------------------------ cuaca GTA SA -> parameter fisika
struct WeatherPhys { float cloud, haze, visibility; };
static const WeatherPhys kWeather[23] =
{
    { 0.05f, 1.0f, 25000 },  //  0 EXTRASUNNY_LA
    { 0.20f, 1.2f, 20000 },  //  1 SUNNY_LA
    { 0.05f, 3.0f,  8000 },  //  2 EXTRASUNNY_SMOG_LA
    { 0.20f, 3.5f,  6000 },  //  3 SUNNY_SMOG_LA
    { 0.80f, 1.5f, 12000 },  //  4 CLOUDY_LA
    { 0.25f, 1.3f, 18000 },  //  5 SUNNY_SF
    { 0.05f, 1.0f, 25000 },  //  6 EXTRASUNNY_SF
    { 0.85f, 1.6f, 10000 },  //  7 CLOUDY_SF
    { 1.00f, 2.0f,  3000 },  //  8 RAINY_SF
    { 0.90f, 6.0f,   300 },  //  9 FOGGY_SF
    { 0.15f, 1.1f, 30000 },  // 10 SUNNY_VEGAS
    { 0.00f, 0.9f, 40000 },  // 11 EXTRASUNNY_VEGAS
    { 0.75f, 1.3f, 15000 },  // 12 CLOUDY_VEGAS
    { 0.05f, 0.9f, 35000 },  // 13 EXTRASUNNY_COUNTRYSIDE
    { 0.20f, 1.0f, 30000 },  // 14 SUNNY_COUNTRYSIDE
    { 0.80f, 1.4f, 15000 },  // 15 CLOUDY_COUNTRYSIDE
    { 1.00f, 2.0f,  3000 },  // 16 RAINY_COUNTRYSIDE
    { 0.00f, 1.2f, 40000 },  // 17 EXTRASUNNY_DESERT
    { 0.10f, 1.4f, 30000 },  // 18 SUNNY_DESERT
    { 0.60f, 10.f,   200 },  // 19 SANDSTORM_DESERT
    { 0.50f, 1.0f,    50 },  // 20 UNDERWATER
    { 0.00f, 1.0f, 20000 },  // 21 EXTRACOLOURS_1 (interior)
    { 0.00f, 1.0f, 20000 },  // 22 EXTRACOLOURS_2 (interior)
};
static WeatherPhys WeatherAt(int id) { return kWeather[(id < 0 || id > 22) ? 0 : id]; }

// ------------------------------------------------------------------ geometri langit
// arah dunia GTA: +X timur, +Y utara, +Z atas; azimut dari utara searah jarum jam
static void SkyPos(float lat, float decl, float hourAngle, float dir[3], float& elev, float& azim)
{
    float sinEl = sinf(lat) * sinf(decl) + cosf(lat) * cosf(decl) * cosf(hourAngle);
    elev = asinf(Clamp(sinEl, -1.0f, 1.0f));
    float cosEl = cosf(elev);
    float cosAz = (sinf(decl) - sinf(elev) * sinf(lat)) / (cosEl * cosf(lat) + 1e-6f);
    azim = acosf(Clamp(cosAz, -1.0f, 1.0f));
    if(sinf(hourAngle) > 0.0f) azim = 2.0f * kPI - azim;   // setelah tengah hari -> barat
    dir[0] = sinf(azim) * cosEl;
    dir[1] = cosf(azim) * cosEl;
    dir[2] = sinf(elev);
}

// massa udara relatif (Kasten & Young), elevasi dibatasi sedikit di bawah horizon
float AirMass(float elevRad)
{
    float elevDeg = Clamp(R2D(elevRad), -0.5f, 90.0f);
    float z = 90.0f - elevDeg;
    return 1.0f / (cosf(D2R(z)) + 0.50572f * powf(96.07995f - z, -1.6364f));
}

// kedalaman optik zenit per kanal (R 680, G 550, B 440 nm)
static const float kTauRayleigh[3] = { 0.0464f, 0.1085f, 0.2648f };   // beta laut x 8 km
static const float kTauAerosol[3]  = { 0.0660f, 0.0870f, 0.1163f };   // Angstrom beta 0.04, alpha 1.3
static const float kTauOzone[3]    = { 0.0160f, 0.0300f, 0.0030f };   // 300 DU, pita Chappuis
static const float kLumW[3]        = { 0.2126f, 0.7152f, 0.0722f };    // luminans Rec.709 linear


void Tau(float haze, float tauR[3], float tauM[3], float tauO[3])
{
    for(int c = 0; c < 3; ++c) { tauR[c] = kTauRayleigh[c]; tauM[c] = kTauAerosol[c] * haze; tauO[c] = kTauOzone[c]; }
}

static float Transmit(float elevRad, float haze, float T[3])
{
    float m = AirMass(elevRad);
    for(int c = 0; c < 3; ++c)
        T[c] = expf(-(kTauRayleigh[c] + kTauAerosol[c] * haze + kTauOzone[c]) * m);
    return T[0] * kLumW[0] + T[1] * kLumW[1] + T[2] * kLumW[2];
}

static const float kBetaRayleigh[3] = { 5.802e-6f, 13.558e-6f, 33.1e-6f };   // 1/m, permukaan laut
static const float kTwilightColor[3] = { 0.55f, 0.70f, 1.00f };              // langit senja/biru (ozon)
static const float kNightSkyColor[3] = { 0.75f, 0.85f, 1.00f };              // langit malam/bulan

static float Luma3(const float v[3]) { return v[0] * kLumW[0] + v[1] * kLumW[1] + v[2] * kLumW[2]; }
static void  ToLuma1(float v[3])
{
    float l = Luma3(v);
    if(l > 1e-9f) { v[0] /= l; v[1] /= l; v[2] /= l; }
    else          { v[0] = v[1] = v[2] = 1.0f; }
}

static void Normalize3(float v[3])
{
    float m = v[0] > v[1] ? (v[0] > v[2] ? v[0] : v[2]) : (v[1] > v[2] ? v[1] : v[2]);
    if(m > 1e-9f) { v[0] /= m; v[1] /= m; v[2] /= m; }
}

// iluminansi difus langit saat senja (matahari di sekitar/bawah horizon), lux
static float TwilightLux(float elevDeg)
{
    static const float e[] = {   6.0f, 0.0f, -1.0f, -2.0f, -3.0f, -4.0f, -5.0f, -6.0f, -8.0f, -10.0f, -12.0f, -14.0f, -16.0f, -18.0f };
    static const float l[] = {  3.30f, 2.60f, 2.25f, 1.85f, 1.45f, 1.05f, 0.75f, 0.53f, -0.35f, -1.25f, -2.10f, -2.65f, -2.95f, -3.10f };
    const int n = sizeof(e) / sizeof(e[0]);
    if(elevDeg >= e[0]) return powf(10.0f, l[0]);
    if(elevDeg <= e[n - 1]) return powf(10.0f, l[n - 1]);
    for(int i = 0; i < n - 1; ++i)
        if(elevDeg <= e[i] && elevDeg >= e[i + 1])
        {
            float t = (elevDeg - e[i]) / (e[i + 1] - e[i]);
            return powf(10.0f, Lerp(l[i], l[i + 1], t));
        }
    return 0.0f;
}

void Compute(const PhysIn& in, PhysOut& o)
{
    memset(&o, 0, sizeof(o));
    const float N   = (float)in.dayOfYear;
    const float lat = D2R(in.latitudeDeg);

    // ---------------- cuaca
    WeatherPhys wa = WeatherAt(in.oldWeather), wb = WeatherAt(in.newWeather);
    float t = Clamp(in.weatherInterp, 0.0f, 1.0f);
    o.cloud = Lerp(wa.cloud, wb.cloud, t);
    o.haze  = Lerp(wa.haze,  wb.haze,  t);
    o.visibility = expf(Lerp(logf(wa.visibility), logf(wb.visibility), t));
    if(in.fog > 0.0f && o.visibility > 260.0f) o.visibility = expf(Lerp(logf(o.visibility), logf(260.0f), Clamp(in.fog, 0.0f, 1.0f)));
    if(in.sandstorm > 0.0f)
    {
        o.visibility = expf(Lerp(logf(o.visibility), logf(150.0f), Clamp(in.sandstorm, 0.0f, 1.0f)));
        o.haze += 8.0f * Clamp(in.sandstorm, 0.0f, 1.0f);
    }
    if(in.aerosolScale > 0.0f) o.haze *= in.aerosolScale;
    o.fogBeta = 3.912f / o.visibility;
    for(int c = 0; c < 3; ++c) o.tau[c] = kTauRayleigh[c] + kTauAerosol[c] * o.haze + kTauOzone[c];
    o.tauMie = kTauAerosol[1] * o.haze;

    const float C = Clamp(o.cloud, 0.0f, 1.0f);
    const float cloudGlobal = 1.0f - 0.75f * powf(C, 3.4f);     // Kasten & Czeplak
    const float cloudDirect = powf(1.0f - C, 1.5f);

    // ---------------- matahari
    float decl = D2R(23.44f) * sinf(2.0f * kPI * (284.0f + N) / 365.0f);
    float H    = D2R(15.0f * (in.hours - in.solarNoon));
    SkyPos(lat, decl, H, o.sunDir, o.sunElev, o.sunAzim);

    float T[3];
    float Tv = Transmit(o.sunElev, o.haze, T);
    o.sunColor[0] = T[0]; o.sunColor[1] = T[1]; o.sunColor[2] = T[2];
    Normalize3(o.sunColor);

    const float E0   = 128000.0f * (1.0f + 0.033f * cosf(2.0f * kPI * N / 365.0f));
    const float disk = Smooth(-0.0145f, 0.0145f, o.sunElev);          // piringan +-0.83 deg melewati horizon
    const float sinEl = sinf(o.sunElev);

    float Edn   = E0 * Tv * disk;                                     // normal langsung, cerah
    float Dh    = Edn * (sinEl > 0.0f ? sinEl : 0.0f);                // horizontal langsung
    float Esky  = 0.5f * E0 * (sinEl > 0.0f ? sinEl : 0.0f) * (1.0f - Tv);
    float Etw   = TwilightLux(R2D(o.sunElev));
    float e3 = Esky * Esky * Esky, t3 = Etw * Etw * Etw;
    float shareDay = (e3 + t3) > 0.0f ? e3 / (e3 + t3) : 0.0f;        // porsi cahaya langit siang vs senja
    Esky = cbrtf(e3 + t3);                                             // gabungan halus (p-norm 3), tanpa patahan

    // warna cahaya langit dari matahari: hamburan tunggal (tanpa ozon, ozon menyerap bukan menghambur)
    float skySun[3];
    {
        float m = AirMass(o.sunElev > 0.0f ? o.sunElev : 0.0f);
        float day[3];
        for(int c = 0; c < 3; ++c) day[c] = 1.0f - expf(-(kTauRayleigh[c] + kTauAerosol[c] * o.haze) * m);
        ToLuma1(day);
        // hamburan ganda + pantulan tanah-langit spektrumnya lebih datar: ~35% cahaya langit dianggap netral
        for(int c = 0; c < 3; ++c) day[c] = Lerp(day[c], 1.0f, 0.35f);
        float tw[3] = { kTwilightColor[0], kTwilightColor[1], kTwilightColor[2] };
        ToLuma1(tw);
        for(int c = 0; c < 3; ++c) skySun[c] = Lerp(tw[c], day[c], shareDay);
        for(int c = 0; c < 3; ++c) skySun[c] = Lerp(skySun[c], 1.0f, C);   // awan menetralkan warna
        ToLuma1(skySun);
    }

    float Gclear = Dh + Esky;
    float Gc     = Gclear * cloudGlobal;
    float Dhc    = Dh * cloudDirect;
    float Diff   = Gc - Dhc; if(Diff < 0.0f) Diff = 0.0f;
    o.sunLux = Edn * cloudDirect;

    // ---------------- bulan
    float phase = fmodf((N + in.moonPhaseOffset) / 29.530588f, 1.0f);
    if(phase < 0.0f) phase += 1.0f;
    o.moonPhase = phase;
    float declM = decl * cosf(2.0f * kPI * phase);
    float Hm    = H - 2.0f * kPI * phase;
    float moonAzim = 0.0f;
    SkyPos(lat, declM, Hm, o.moonDir, o.moonElev, moonAzim);

    float alpha = fabsf(180.0f - 360.0f * phase);                     // sudut fase (deg), 0 = purnama
    float Em0   = 0.267f * powf(10.0f, -0.4f * (0.026f * alpha + 4e-9f * powf(alpha, 4.0f)));
    float Tm[3];
    float Tvm   = Transmit(o.moonElev, o.haze, Tm);
    o.moonColor[0] = Tm[0] * 1.00f; o.moonColor[1] = Tm[1] * 0.96f; o.moonColor[2] = Tm[2] * 0.90f;  // albedo bulan kemerahan
    Normalize3(o.moonColor);
    float diskM = Smooth(-0.0145f, 0.0145f, o.moonElev);
    float sinM  = sinf(o.moonElev) > 0.0f ? sinf(o.moonElev) : 0.0f;
    o.moonLux   = Em0 * Tvm * diskM * cloudDirect;
    float moonSky = 0.5f * Em0 * sinM * (1.0f - Tvm) * cloudGlobal;

    // ---------------- total
    const float nightFloor = 0.0005f * (1.0f - 0.6f * C);             // cahaya bintang + airglow
    o.skyLux   = Diff + moonSky + nightFloor;
    o.sunLux0  = Edn;
    o.moonLux0 = Em0 * Tvm * diskM;
    o.skyLux0  = Esky + 0.5f * Em0 * sinM * (1.0f - Tvm) + 0.0005f;
    o.totalLux = Dhc + o.moonLux * sinM + o.skyLux;

    // warna gabungan cahaya langit (rata-rata berbobot luminans)
    {
        float night[3] = { kNightSkyColor[0], kNightSkyColor[1], kNightSkyColor[2] };
        ToLuma1(night);
        float wn = moonSky + nightFloor;
        for(int c = 0; c < 3; ++c) o.skyColor[c] = (Diff * skySun[c] + wn * night[c]) / (Diff + wn > 0.0f ? Diff + wn : 1.0f);
        ToLuma1(o.skyColor);
    }

    // ---------------- koefisien kabut dekat tanah
    {
        float clear = Smooth(500.0f, 5000.0f, o.visibility);            // 0 kabut tebal (tetes air), 1 udara jernih
        float alpha = 1.3f * clear;                                      // Angstrom: tetes kabut besar -> netral
        float betaM = o.fogBeta - kBetaRayleigh[1];
        if(betaM < 1e-7f) betaM = 1e-7f;
        static const float lam[3] = { 680.0f, 550.0f, 440.0f };
        for(int c = 0; c < 3; ++c)
        {
            o.fogRay[c] = kBetaRayleigh[c];
            o.fogMie[c] = betaM * powf(550.0f / lam[c], alpha);
        }
        o.mieG      = Lerp(0.85f, 0.70f, clear);
        o.mieAlbedo = Lerp(1.00f, 0.90f, clear);
    }
    o.ev100Raw = log2f((o.totalLux > 1e-6f ? o.totalLux : 1e-6f) / 2.5f);   // light meter insiden, C = 250
}

} // namespace iris::phys
