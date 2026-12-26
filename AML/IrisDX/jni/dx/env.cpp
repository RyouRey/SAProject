// env.cpp - lihat env.h
#include "dx/env.h"
#include "game/sky.h"
#include "game/sym.h"
#include "game/timecyc.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <math.h>
#include <string.h>

namespace iris::dx {

namespace GT = game::timecyc;
EnvSettings g_Env;

static const cfg::Key kKeys[] =
{
    cfg::Float("Contrast", &g_Env.look.contrast, 1.55f, 1.0f, 2.5f, 0.05f, cfg::LIVE, "Kontras",
               "kontras akhir. 1.55 = khas SA_DOX, 1.0 = datar seperti game asli"),
    cfg::Float("Brightness", &g_Env.look.gain, 1.90f, 0.5f, 5.0f, 0.05f, cfg::LIVE, "Terang akhir", "terang gambar jadi (bagian terang tidak terbakar putih)"),
    cfg::Float("Saturation", &g_Env.look.saturation, 1.05f, 0.0f, 2.0f, 0.05f, cfg::LIVE, "Kejenuhan warna", "0 = hitam putih, 1 = apa adanya"),
    cfg::Float("Sun", &g_Env.look.sun, 1.0f, 0.0f, 3.0f, 0.05f, cfg::LIVE, "Matahari", "terang cahaya matahari"),
    cfg::Float("Ambient", &g_Env.look.ambient, 1.0f, 0.2f, 3.0f, 0.05f, cfg::LIVE, "Cahaya sekitar", "terang bagian yang teduh"),
    cfg::Float("Night", &g_Env.look.night, 1.0f, 0.2f, 3.0f, 0.05f, cfg::LIVE, "Terang malam", "cahaya bulan & sekitar saat malam"),
    cfg::Float("Sky", &g_Env.look.sky, 1.0f, 0.3f, 1.5f, 0.05f, cfg::LIVE, "Langit", "terang langit"),
    cfg::Float("Clouds", &g_Env.look.clouds, 1.0f, 0.0f, 2.0f, 0.1f, cfg::LIVE, "Awan", "banyaknya awan. 0 = tanpa awan (lebih ringan)"),
    cfg::Float("Fog", &g_Env.look.fog, 1.0f, 0.0f, 4.0f, 0.1f, cfg::LIVE, "Kabut", "tebalnya kabut udara"),
    cfg::Float("SunRays", &g_Env.look.rays, 1.0f, 0.0f, 2.0f, 0.1f, cfg::LIVE, "Berkas matahari", "sinar yang menembus pohon & gedung saat melihat ke matahari. 0 = mati"),
    cfg::Float("Water", &g_Env.look.water, 1.0f, 0.2f, 3.0f, 0.1f, cfg::LIVE, "Warna air", "terang warna air laut"),
    cfg::Bool("TimecycDat", &g_Env.timecyc, false, cfg::LIVE, "Warna dari timecyc.dat",
              "0 = palet warna IrisDX sendiri. 1 = warna jam & cuaca dibaca dari timecyc.dat yang terpasang di game, dengan cara baca\n"
              "SA_DOX. Hanya cocok kalau timecyc.dat-nya memang dibuat untuk SA_DOX (timecyc asli game jadi gelap)"),
};
const cfg::Section kLookSection = { "Look", "Rupa gambar. 1 = bawaan.", kKeys, IRIS_COUNTOF(kKeys) };

namespace {

game::State s_G;
Env      s_Env;
bool     s_First = true, s_ShadowsReplaced, s_Hooked, s_NoCorona;
float    s_Wet, s_Puddle, s_Flash, s_Hours, s_RainAbove;
double   s_Shift;
uint32_t s_PrevMs;
const bool* s_LightningFlash;
uint64_t s_Frames, s_ActiveFrames, s_Neutral;

// nilai asli timecyc frame ini (sebelum ditimpa), untuk [Look] TimecycDat
struct Raw { bool valid; float amb[3], top[3], bot[3], sun[3], shadow; } s_Raw;

inline float Clamp(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

// jam game kontinu: jam game hanya maju per menit, pecahan menit dari timer game
float GameHours(const game::State& s)
{
    float h = (float)s.clock.hours + (float)s.clock.minutes / 60.0f;
    if(s.clock.msPerGameMinute > 0) h += Clamp((float)(int32_t)(s.timer.ms - s.clock.lastTick) / (float)s.clock.msPerGameMinute, 0.0f, 0.999f) / 60.0f;
    return fmodf(h, 24.0f);
}

void OnColours(GT::ColourSet* r, bool main)
{
    if(main)
    {
        const float a[3] = { r->ambBBR, r->ambBBG, r->ambBBB };
        for(int i = 0; i < 3; ++i)
        {
            s_Raw.amb[i] = a[i]; s_Raw.top[i] = r->skyTop[i] / 255.0f; s_Raw.bot[i] = r->skyBot[i] / 255.0f; s_Raw.sun[i] = r->sunCore[i] / 255.0f;
        }
        s_Raw.shadow = r->shadow / 255.0f; s_Raw.valid = true;
    }
    if(!s_Env.active) return;                                 // interior, night vision: warna asli game
    ++s_Neutral;
    LookIn in = {}; in.hours = s_Hours; in.oldWeather = s_G.weather.oldType; in.newWeather = s_G.weather.newType;
    in.interp = s_G.weather.interp; in.farZ = 1000.0f;
    FrameUBO u; Compute(in, g_Env.look, u);
    for(int i = 0; i < 3; ++i)
    {
        // kabut & langit yang masih dipakai efek game (partikel, sprite) = kabut IrisDX
        r->skyTop[i] = (uint16_t)(Clamp(u.top[i], 0.0f, 1.0f) * 255.0f);
        r->skyBot[i] = (uint16_t)(Clamp(u.fogCol[i], 0.0f, 1.0f) * 255.0f);
        if(s_NoCorona) r->sunCore[i] = r->sunCorona[i] = 0;     // matahari digambar langit IrisDX
        r->lowClouds[i] = 0;                                    // awan gepeng game diganti awan IrisDX
    }
    r->cloudAlpha = 0.0f;
    if(s_ShadowsReplaced) r->shadow = r->poleShadow = 0;        // tidak dobel dengan bayangan IrisDX
    // colorcycle netral: warna akhir sudah jadi di pass akhir IrisDX
    r->gradeR = { 1, 0, 0, 0 }; r->gradeG = { 0, 1, 0, 0 }; r->gradeB = { 0, 0, 1, 0 };
    for(int k = 0; k < 4; ++k) r->postFx1[k] = r->postFx2[k] = 128.0f;
}

// [Look] TimecycDat=1: angka timecyc.dat dibaca dengan arti yang sama seperti di SA_DOX (matahari x (sekitar + arah))
void ApplyTimecyc(FrameUBO& u)
{
    if(!g_Env.timecyc || !s_Raw.valid) return;
    static const float kMoonSun[3] = { 0.34f, 0.40f, 0.40f };
    const bool day = u.light[2] == u.sunDir[2] && u.light[0] == u.sunDir[0];
    const float up = Clamp(u.sunDir[2] / 0.10f, 0.0f, 1.0f);
    for(int i = 0; i < 3; ++i)
    {
        const float n = s_Env.night;
        const float s = (s_Raw.sun[i] * (1.0f - n) + kMoonSun[i] * n) * g_Env.look.sun + 0.1f * s_Raw.amb[i];
        u.amb[i] = s * s_Raw.amb[i] * g_Env.look.ambient * (1.0f + (g_Env.look.night - 1.0f) * n);
        u.tint[i] = s * (day ? up : n);
        u.top[i] = s_Raw.top[i] * g_Env.look.sky; u.hor[i] = s_Raw.bot[i] * g_Env.look.sky; u.fogCol[i] = u.hor[i] * 0.95f;
        u.sun[i] = s_Raw.sun[i];
    }
    u.tint[3] = Clamp((day ? s_Raw.shadow : 0.5f) * g_Env.look.shadow, 0.0f, 1.0f);
}

} // namespace

const Env& GetEnv() { return s_Env; }
void EnvSetShadowsReplaced(bool on) { s_ShadowsReplaced = on; }

bool EnvInit()
{
    g_Env.look.shadow = 1.0f;
    s_First = true; s_Shift = 0.0; memset(&s_Env, 0, sizeof(s_Env)); memset(&s_Raw, 0, sizeof(s_Raw));
    s_LightningFlash = (const bool*)game::Sym("_ZN8CWeather14LightningFlashE");
    // langit bawaan game yang diganti: bulan, bintang, corona matahari (cabang game dijadikan "tidak digambar")
    const bool moon = game::sky::SkipMoon(), stars = game::sky::SkipStars();
    s_NoCorona = game::sky::SkipSunCorona();
    s_Hooked = GT::Install(OnColours);
    Log("[rupa] palet %s, kontras %.2f, terang %.2f, jenuh %.2f | langit game dilewati: bulan %s, bintang %s, corona matahari %s | colorcycle %s",
        g_Env.timecyc ? "timecyc.dat game (cara SA_DOX)" : "IrisDX", g_Env.look.contrast, g_Env.look.gain, g_Env.look.saturation,
        moon ? "ya" : "tidak", stars ? "ya" : "tidak", s_NoCorona ? "ya" : "tidak", s_Hooked ? "netral" : "asli game");
    return s_Hooked;
}

void EnvUpdate(const game::State& s)
{
    s_G = s;
    ++s_Frames;
    if(!s.valid) { s_Env.active = false; return; }
    const float dt = s_First ? 0.0f : (float)(int32_t)(s.timer.ms - s_PrevMs) * 0.001f;       // berhenti saat jeda
    s_PrevMs = s.timer.ms;
    s_Hours = GameHours(s);

    // hujan: game mengecilkannya saat kamera menyelam, di atas air hujannya tetap turun
    float rain = Clamp(s.weather.rain, 0.0f, 1.0f);
    if(s.weather.underWaterness > 0.0f && rain < s_RainAbove) rain = s_RainAbove; else s_RainAbove = rain;
    // basah penuh ~12 detik hujan lebat & kering ~2 menit, genangan terisi ~50 detik & surut ~5 menit
    if(s_First || dt < 0.0f || dt > 5.0f) { s_Wet = rain > 0.05f ? 1.0f : 0.0f; s_Puddle = rain > 0.05f ? Clamp(rain * 1.2f, 0.0f, 1.0f) : 0.0f; }
    else if(s.area == 0)
    {
        s_Wet = Clamp(s_Wet + dt * (rain > 0.05f ? rain / 12.0f : -1.0f / 120.0f), 0.0f, 1.0f);
        s_Puddle = Clamp(s_Puddle + dt * (rain > 0.05f ? rain / 50.0f : -1.0f / 300.0f), 0.0f, 1.0f);
    }
    const float step = Clamp(dt, 0.0f, 0.25f);
    s_Shift = fmod(s_Shift + (5.0 + 18.0 * Clamp(s.weather.wind, 0.0f, 1.5f)) * step, kCloudWrap);
    s_Flash = s_LightningFlash && *s_LightningFlash ? 1.0f : Clamp(s_Flash - step * 5.0f, 0.0f, 1.0f);
    s_First = false;

    Env& e = s_Env;
    e.active = s.area == 0 && !GT::VisionFX();
    e.night = NightFactor(s_Hours);
    e.lamps = Clamp(e.night * 1.8f, 0.0f, 1.0f);
    e.lampLux = 0.0022f * powf(9.0f, e.night);
    e.rain = rain;
    if(e.active) ++s_ActiveFrames;

    // cahaya yang memberi bayangan: hanya kalau masih cukup terang (hujan & senja akhir: tanpa peta bayangan)
    game::camera::View v = {}; v.farZ = 1000.0f;
    FrameUBO u; EnvFrame(v, u);
    const float lum = u.tint[0] * 0.3f + u.tint[1] * 0.59f + u.tint[2] * 0.11f;
    memcpy(e.toLight, u.light, sizeof(e.toLight));
    const bool day = u.light[0] == u.sunDir[0] && u.light[2] == u.sunDir[2];
    e.light = e.active && lum * u.tint[3] > 0.05f && u.light[2] > 0.02f ? (day ? 1 : 2) : 0;
}

void EnvFrame(const game::camera::View& v, FrameUBO& out)
{
    LookIn in = {};
    in.hours = s_Hours;
    in.oldWeather = s_G.weather.oldType; in.newWeather = s_G.weather.newType; in.interp = s_G.weather.interp;
    // garis & tetes hujan di layar: tidak di terowongan / zona tanpa hujan
    const bool dry = (s_G.zones.camera & game::ZONE_NORAIN) != 0;
    in.rain = dry ? 0.0f : s_RainAbove * (1.0f - Clamp(s_G.weather.inTunnelness, 0.0f, 1.0f));
    in.wet = s_Wet; in.puddle = s_Puddle; in.wind = Clamp(s_G.weather.wind, 0.0f, 1.0f); in.flash = s_Flash;
    in.farZ = v.farZ;
    for(int i = 0; i < 3; ++i) in.cam[i] = (float)v.pos[i];
    in.underwater = s_G.weather.underWaterness > 0.5f;
    in.seconds = (double)s_G.timer.ms * 0.001;
    in.cloudShift = s_Shift;
    Compute(in, g_Env.look, out);
    ApplyTimecyc(out);
}

void EnvLogSummary()
{
    Log("[rupa] %llu frame, %llu dengan IrisDX aktif, warna game dinetralkan %llux | jam %.2f cuaca %d->%d, basah %.2f genangan %.2f",
        (unsigned long long)s_Frames, (unsigned long long)s_ActiveFrames, (unsigned long long)s_Neutral, s_Hours, s_G.weather.oldType,
        s_G.weather.newType, s_Wet, s_Puddle);
}

} // namespace iris::dx
