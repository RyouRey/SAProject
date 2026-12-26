// look.cpp - lihat look.h
#include "dx/look.h"
#include <math.h>
#include <string.h>

namespace iris::dx {

namespace {

inline float Clamp(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float Smooth(float a, float b, float x) { float t = Clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

// hari cerah menurut jam. amb & sun = pengali warna tekstur (sebelum kurva akhir); top & hor = warna langit di layar (0..255)
struct Key { float h, amb[3], sun[3], top[3], hor[3]; };
const Key kDay[] =
{
    {  0.0f, { .40f, .47f, .50f }, { .00f, .00f, .00f }, {   7,  11,  21 }, {  17,  25,  38 } },
    {  4.6f, { .40f, .46f, .50f }, { .30f, .20f, .18f }, {   9,  14,  28 }, {  28,  34,  54 } },
    {  5.4f, { .48f, .47f, .52f }, { .66f, .42f, .30f }, {  34,  46,  84 }, { 158, 102,  90 } },
    {  6.1f, { .62f, .54f, .50f }, { .94f, .64f, .40f }, {  52,  86, 140 }, { 250, 176, 110 } },
    {  7.2f, { .72f, .66f, .60f }, { 1.08f, .86f, .60f }, {  58, 110, 182 }, { 250, 216, 166 } },
    {  9.0f, { .80f, .82f, .83f }, { 1.08f, .98f, .83f }, {  48, 110, 202 }, { 206, 224, 238 } },
    { 12.5f, { .83f, .87f, .91f }, { 1.06f, 1.04f, .97f }, {  40, 102, 206 }, { 182, 214, 240 } },
    { 15.5f, { .83f, .85f, .86f }, { 1.08f, .99f, .84f }, {  46, 106, 200 }, { 198, 218, 232 } },
    { 17.2f, { .78f, .69f, .60f }, { 1.12f, .86f, .56f }, {  58, 102, 174 }, { 250, 210, 150 } },
    { 18.2f, { .73f, .55f, .43f }, { 1.10f, .66f, .34f }, {  66,  84, 134 }, { 255, 168,  82 } },
    { 18.8f, { .62f, .45f, .38f }, { .90f, .44f, .20f }, {  50,  54,  94 }, { 244, 122,  62 } },
    { 19.6f, { .45f, .39f, .41f }, { .30f, .16f, .12f }, {  22,  26,  52 }, { 118,  68,  76 } },
    { 20.6f, { .40f, .47f, .50f }, { .00f, .00f, .00f }, {   9,  13,  25 }, {  26,  30,  46 } },
    { 24.0f, { .40f, .47f, .50f }, { .00f, .00f, .00f }, {   7,  11,  21 }, {  17,  25,  38 } },
};
const float kMoon[3] = { .28f, .37f, .41f };

// sifat cuaca
struct Wx { float cover, grey, amb, sun, shadow, fog, skyGrey, skyDark, tint[3]; };     // fog dalam 1/km
const Wx kWx[23] =
{
    { .24f, .00f, 1.00f, 1.03f, 1.00f,  .10f, .00f, 1.00f, { 1.02f, 1.00f,  .95f } },    //  0 LA sangat cerah
    { .40f, .00f, 1.00f, 1.00f, 1.00f,  .16f, .04f, 1.00f, { 1.01f, 1.00f,  .97f } },    //  1 LA cerah
    { .18f, .10f,  .97f,  .97f,  .95f,  .55f, .28f, 1.00f, { 1.06f, 1.00f,  .87f } },    //  2 LA kabut asap
    { .32f, .14f,  .97f,  .94f,  .95f,  .65f, .32f, 1.00f, { 1.05f, 1.00f,  .89f } },    //  3 LA kabut asap, berawan tipis
    { .86f, .58f,  .93f,  .42f,  .60f,  .38f, .72f,  .95f, {  .99f, 1.00f, 1.02f } },    //  4 LA mendung
    { .46f, .04f, 1.00f,  .98f, 1.00f,  .24f, .06f, 1.00f, {  .97f, 1.00f, 1.04f } },    //  5 SF cerah
    { .28f, .00f, 1.00f, 1.02f, 1.00f,  .16f, .00f, 1.00f, {  .98f, 1.00f, 1.03f } },    //  6 SF sangat cerah
    { .88f, .60f,  .92f,  .38f,  .55f,  .55f, .76f,  .94f, {  .97f, 1.00f, 1.04f } },    //  7 SF mendung
    { 1.0f, .78f,  .80f,  .14f,  .30f, 1.10f, .94f,  .86f, {  .96f, 1.00f, 1.05f } },    //  8 SF hujan
    { .90f, .72f,  .84f,  .16f,  .30f, 10.0f, .95f,  .92f, {  .98f, 1.00f, 1.02f } },    //  9 SF kabut
    { .26f, .00f, 1.02f, 1.02f, 1.00f,  .16f, .04f, 1.00f, { 1.06f, 1.01f,  .90f } },    // 10 Vegas cerah
    { .10f, .00f, 1.02f, 1.05f, 1.00f,  .12f, .00f, 1.00f, { 1.07f, 1.01f,  .89f } },    // 11 Vegas sangat cerah
    { .80f, .50f,  .92f,  .46f,  .60f,  .35f, .66f,  .88f, { 1.03f, 1.00f,  .96f } },    // 12 Vegas mendung
    { .30f, .00f, 1.00f, 1.02f, 1.00f,  .20f, .00f, 1.00f, {  .99f, 1.02f,  .95f } },    // 13 desa sangat cerah
    { .44f, .02f, 1.00f, 1.00f, 1.00f,  .26f, .05f, 1.00f, {  .99f, 1.02f,  .96f } },    // 14 desa cerah
    { .88f, .58f,  .92f,  .40f,  .55f,  .55f, .74f,  .94f, {  .98f, 1.01f, 1.00f } },    // 15 desa mendung
    { 1.0f, .76f,  .80f,  .14f,  .30f, 1.20f, .94f,  .86f, {  .96f, 1.01f, 1.03f } },    // 16 desa hujan
    { .08f, .00f, 1.02f, 1.05f, 1.00f,  .16f, .04f, 1.00f, { 1.08f, 1.00f,  .85f } },    // 17 gurun sangat cerah
    { .22f, .02f, 1.02f, 1.02f, 1.00f,  .22f, .06f, 1.00f, { 1.07f, 1.00f,  .87f } },    // 18 gurun cerah
    { .50f, .30f,  .88f,  .34f,  .30f, 15.0f, .92f,  .86f, { 1.28f,  .98f,  .60f } },    // 19 badai pasir
    { .40f, .00f, 1.00f, 1.00f, 1.00f,  .16f, .04f, 1.00f, { 1.00f, 1.00f, 1.00f } },    // 20 bawah air
    { .40f, .00f, 1.00f, 1.00f, 1.00f,  .16f, .04f, 1.00f, { 1.00f, 1.00f, 1.00f } },    // 21 warna khusus 1
    { .40f, .00f, 1.00f, 1.00f, 1.00f,  .16f, .04f, 1.00f, { 1.00f, 1.00f, 1.00f } },    // 22 warna khusus 2
};

void MixWx(const LookIn& in, Wx& o)
{
    const Wx& a = kWx[in.oldWeather >= 0 && in.oldWeather < 23 ? in.oldWeather : 1];
    const Wx& b = kWx[in.newWeather >= 0 && in.newWeather < 23 ? in.newWeather : 1];
    const float t = Clamp(in.interp, 0.0f, 1.0f);
    const float* pa = (const float*)&a; const float* pb = (const float*)&b; float* po = (float*)&o;
    for(unsigned i = 0; i < sizeof(Wx) / sizeof(float); ++i) po[i] = Lerp(pa[i], pb[i], t);
}

float Luma(const float c[3]) { return c[0] * 0.299f + c[1] * 0.587f + c[2] * 0.114f; }

} // namespace

void SunDirection(float hours, float o[3])
{
    const float a = hours * (6.2831853f / 24.0f);
    float d[3] = { sinf(a) + 0.7f, -0.7f, 0.2f - cosf(a) };
    const float l = 1.0f / sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    for(int i = 0; i < 3; ++i) o[i] = d[i] * l;
}

void MoonDirection(float hours, float o[3])
{
    const float h = hours < 12.0f ? hours + 24.0f : hours;                 // 19 .. 30
    const float p = Clamp((h - 24.6f) / 5.8f, -1.0f, 1.0f);
    const float az = p * 0.95f, el = 0.66f - 0.30f * p * p;
    o[0] = sinf(az) * cosf(el); o[1] = -cosf(az) * cosf(el); o[2] = sinf(el);
}

float NightFactor(float h) { return h < 12.0f ? 1.0f - Smooth(4.7f, 6.2f, h) : Smooth(18.9f, 20.6f, h); }

float Uncurve(float v, float contrast, float gain)
{
    v = Clamp(v, 0.0f, 0.985f);
    return powf(-logf(1.0f - v) / gain, 1.0f / contrast);
}

void Compute(const LookIn& in, const LookSet& set, FrameUBO& u)
{
    memset(&u, 0, sizeof(u));
    const float h = Clamp(in.hours, 0.0f, 23.9999f);
    int k = 0;
    const int n = (int)(sizeof(kDay) / sizeof(kDay[0]));
    while(k < n - 2 && h >= kDay[k + 1].h) ++k;
    const Key& a = kDay[k]; const Key& b = kDay[k + 1];
    const float t = (h - a.h) / (b.h - a.h);
    Wx w; MixWx(in, w);
    const float cover = Clamp(w.cover * set.clouds, 0.0f, 1.0f);

    float sd[3], md[3];
    SunDirection(h, sd); MoonDirection(h, md);
    const float night = NightFactor(h);
    const float sunUp = Smooth(0.0f, 0.17f, sd[2]);                        // nol tepat saat cahaya utama berganti ke bulan
    const bool  day = sd[2] > 0.0f;
    const float moonUp = night * (h < 12.0f ? 1.0f - Smooth(4.6f, 5.1f, h) : Smooth(19.0f, 20.4f, h));

    float amb[3], sun[3], top[3], hor[3];
    for(int i = 0; i < 3; ++i)
    {
        amb[i] = Lerp(a.amb[i], b.amb[i], t); sun[i] = Lerp(a.sun[i], b.sun[i], t);
        top[i] = Lerp(a.top[i], b.top[i], t) / 255.0f; hor[i] = Lerp(a.hor[i], b.hor[i], t) / 255.0f;
    }
    const float la = Luma(amb), ls = Luma(sun);
    // langit kelabu: terangnya mengikuti jam
    const float lt = Luma(top), lh = Luma(hor);
    const float gT = (lt * 0.55f + lh * 0.45f) * w.skyDark, gH = (lh * 0.80f + lt * 0.20f) * w.skyDark;
    // malam mendung: awan rendah memantulkan cahaya kota, jadi langit & jalan basah tidak hitam pekat
    const float glow = night * w.skyGrey;
    static const float kGlow[3] = { 0.058f, 0.056f, 0.076f };
    const float nightK = Lerp(1.0f, set.night, night);
    for(int i = 0; i < 3; ++i)
    {
        const float tint = Lerp(w.tint[i], 1.0f, night * 0.7f);
        amb[i] = Lerp(amb[i], la, w.grey) * w.amb * tint * set.ambient * nightK * (1.0f + 0.22f * glow);
        sun[i] = Lerp(sun[i], ls, w.grey * 0.7f) * tint;
        const float cool = i == 0 ? 0.97f : i == 2 ? 1.04f : 1.0f;
        top[i] = Clamp((Lerp(top[i], gT * cool * w.tint[i], w.skyGrey) + kGlow[i] * glow * 0.7f) * set.sky, 0.0f, 1.0f);
        hor[i] = Clamp((Lerp(hor[i], gH * cool * w.tint[i], w.skyGrey) + kGlow[i] * glow) * set.sky, 0.0f, 1.0f);
    }

    const float clear = 1.0f - Smooth(0.55f, 0.95f, cover);
    for(int i = 0; i < 3; ++i)
    {
        u.light[i] = day ? sd[i] : md[i];
        u.tint[i] = day ? sun[i] * w.sun * sunUp * set.sun
                        : kMoon[i] * moonUp * (0.35f + 0.65f * clear) * set.night;
        u.amb[i] = amb[i];
        u.top[i] = Uncurve(top[i], set.contrast, set.gain);
        u.hor[i] = Uncurve(hor[i], set.contrast, set.gain);
        u.fogCol[i] = Uncurve(Clamp(hor[i] * 0.86f + top[i] * 0.10f, 0.0f, 1.0f), set.contrast, set.gain);
        // piringan & kilau: warna matahari tanpa redup dekat cakrawala
        u.sun[i] = sun[i] * w.sun * set.sun;
        u.sunDir[i] = sd[i]; u.moonDir[i] = md[i];
    }
    u.light[3] = night;
    u.tint[3] = Clamp((day ? w.shadow : 0.75f * w.shadow) * set.shadow, 0.0f, 1.0f);
    u.amb[3] = 1.0f;
    u.top[3] = cover;
    u.hor[3] = Clamp(in.flash, 0.0f, 1.0f);
    const float sunVis = Smooth(-0.07f, 0.03f, sd[2]) * (0.06f + 0.94f * clear) * (1.0f - Clamp(in.rain, 0.0f, 1.0f));
    u.sun[3] = Clamp(sunVis * set.rays, 0.0f, 2.0f);
    u.sunDir[3] = sunVis;
    u.moonDir[3] = (h < 12.0f ? 1.0f - Smooth(4.5f, 5.6f, h) : Smooth(19.3f, 20.8f, h)) * (1.0f - Smooth(0.45f, 0.95f, cover) * 0.95f);

    u.rain[0] = Clamp(in.rain, 0.0f, 1.0f); u.rain[1] = Clamp(in.wet, 0.0f, 1.0f);
    u.rain[2] = Clamp(in.puddle, 0.0f, 1.0f); u.rain[3] = Clamp(in.wind, 0.0f, 1.0f);

    const float mist = 1.0f + 1.6f * Smooth(4.0f, 5.6f, h) * (1.0f - Smooth(7.0f, 9.0f, h));
    u.fogCol[3] = w.fog * 0.001f * mist * set.fog;
    const float far = in.farZ > 50.0f ? in.farZ : 50.0f;
    u.fog[0] = far * 0.60f; u.fog[1] = 1.0f / (far * 0.37f);
    u.fog[2] = w.fog > 5.0f ? 0.006f : 0.014f;
    u.fog[3] = in.underwater ? 1.0f : 0.0f;

    u.time[0] = (float)fmod(in.seconds, kTimeWrap);
    u.time[1] = (float)fmod(in.cloudShift, kCloudWrap);
    u.time[3] = set.contrast;
    u.cam[0] = in.cam[0]; u.cam[1] = in.cam[1]; u.cam[2] = in.cam[2]; u.cam[3] = set.gain;
    u.misc[0] = set.water; u.misc[1] = set.saturation;
}

} // namespace iris::dx
