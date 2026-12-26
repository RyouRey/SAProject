// world.cpp - lihat world.h
#include "core/world.h"
#include "core/shader.h"
#include "math/physics.h"
#include "platform/gl.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

namespace iris::world {

Settings g_World;

namespace {

const cfg::Key kKeys[] =
{
    cfg::Float("Latitude", &g_World.latitude, 34.0f, -90.0f, 90.0f, 0.5f, cfg::LIVE, "Lintang (derajat)",
               "lintang lokasi (derajat). San Andreas ~ Los Angeles"),
    cfg::Float("SolarNoon", &g_World.solarNoon, 12.0f, 0.0f, 24.0f, 0.25f, cfg::LIVE, "Tengah hari (jam game)",
               "jam game saat matahari tertinggi"),
    cfg::Int("DayOfYear", &g_World.dayOfYear, 0, 0, 365, cfg::LIVE, "Hari dalam tahun",
             "0 = tanggal dari kalender game, 1..365 = paksa hari tertentu (mis. 172 = 21 Juni)"),
    cfg::Float("MinEV", &g_World.minEV, -6.0f, -12.0f, 10.0f, 0.5f, cfg::LIVE, "EV minimum",
               "batas bawah adaptasi exposure (EV100)"),
    cfg::Float("MaxEV", &g_World.maxEV, 16.0f, 0.0f, 24.0f, 0.5f, cfg::LIVE, "EV maksimum",
               "batas atas adaptasi exposure (EV100)"),
    cfg::Float("AdaptSeconds", &g_World.adaptSeconds, 1.5f, 0.05f, 30.0f, 0.05f, cfg::LIVE, "Adaptasi mata (detik)",
               "kecepatan adaptasi mata (detik nyata)"),
    cfg::Float("MoonPhaseOffset", &g_World.moonPhaseOffset, 0.0f, -30.0f, 30.0f, 0.5f, cfg::LIVE, "Geser fase bulan",
               "geser fase bulan (hari)"),
    cfg::Float("GroundAlbedo", &g_World.groundAlbedo, 0.20f, 0.0f, 1.0f, 0.01f, cfg::LIVE, "Albedo tanah",
               "albedo rata-rata tanah/kota (cahaya pantulan dari bawah)"),
    cfg::Float("LampOnLux", &g_World.lampOnLux, 20.0f, 0.0f, 10000.0f, 1.0f, cfg::LIVE, "Lampu kota menyala (lux)",
               "lampu kota (sel foto): menyala penuh di bawah LampOnLux (lux horizontal total)"),
    cfg::Float("LampOffLux", &g_World.lampOffLux, 60.0f, 0.0f, 10000.0f, 1.0f, cfg::LIVE, "Lampu kota mati (lux)",
               "lampu kota mati di atas LampOffLux (lux horizontal total)"),
    cfg::Float("LampAdaptLux", &g_World.lampAdaptLux, 3.0f, 0.0f, 1000.0f, 0.5f, cfg::LIVE, "Adaptasi cahaya kota (lux)",
               "cahaya buatan kota yang ikut dihitung adaptasi mata saat lampu menyala (lux)"),
    cfg::Float("Aerosol", &g_World.aerosol, 1.0f, 0.1f, 5.0f, 0.05f, cfg::LIVE, "Kekeruhan udara",
               "pengali kekeruhan aerosol semua cuaca. 1 = tabel cuaca (LA berkabut tipis), 0.5 = udara lebih\n"
               "bersih, langit lebih biru, matahari terbenam kurang merah"),
};

const float kLuma[3] = { 0.2126f, 0.7152f, 0.0722f };
const float kPudFill = 0.04f;
const int   NEW_BIT = 4;

WorldState s_Cur;                    // milik thread game
Outdoor s_Clear;
WorldState s_Slots[3];               // triple buffer ke thread render
int        s_WriteIdx = 0, s_ReadIdx = 1, s_Latest = 2;
uint32_t   s_Seq = 0;
bool       s_First = true;
float      s_Reach = 1.0f;
float      s_RainAbove = 0.0f;                         // hujan terakhir sebelum kamera menyelam
float      s_Wet = 0.0f, s_Puddle = 0.0f, s_PrevGameMin = -1.0f, s_PrevHours = -1.0f;
float      s_EVSmooth = 0.0f, s_EVOffset = 0.0f;
double     s_T0 = 0.0, s_TPrev = 0.0, s_TestClock = -1.0;
const ScreenExposure* s_Screen = nullptr;
float      s_SkyColor[3];
bool       s_HaveSkyColor = false;

// render
WorldState s_RW;
GLuint     s_UBO = 0;
char       s_GLSL[1024];

float Clamp(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
float SmoothStep(float e0, float e1, float x)
{
    if(e1 <= e0) return x < e0 ? 0.0f : 1.0f;
    float t = Clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

double Now()
{
    if(s_TestClock >= 0.0) return s_TestClock;
    timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

// rgb (warna) x iluminansi (lux) x pre-exposure -> rgb dengan luminans = lux x pre
void Irr(float out[4], const float col[3], float lux, float pre, float w)
{
    float l = col[0] * kLuma[0] + col[1] * kLuma[1] + col[2] * kLuma[2];
    float k = l > 1e-6f ? lux * pre / l : 0.0f;
    out[0] = col[0] * k; out[1] = col[1] * k; out[2] = col[2] * k; out[3] = w;
}

// jam game kontinu: jam game hanya maju per menit, pecahan menit dari timer game
float GameHours(const game::State& s)
{
    float h = (float)s.clock.hours + (float)s.clock.minutes / 60.0f;
    if(s.clock.msPerGameMinute > 0)
    {
        float frac = (float)(int32_t)(s.timer.ms - s.clock.lastTick) / (float)s.clock.msPerGameMinute;
        h += Clamp(frac, 0.0f, 0.999f) / 60.0f;
    }
    return fmodf(h, 24.0f);
}

// kebasahan permukaan & genangan (per menit game):
//   dW/dt = a*hujan*(1-W) - b*W,  a = 0.15 (basah penuh ~7 menit game hujan lebat),
//                                b = 0.004 (malam) .. 0.016 (terik) -> kering 1-4 jam game
//   dP/dt = c*hujan*(1-P) - d*P,  c = 0.04 (penuh ~1 jam game), d = 0.0012..0.005 (kering 3-14 jam game)
float PudDry(float directHorizLux) { return 0.0012f + 0.0038f * Clamp(directHorizLux / 100000.0f, 0.0f, 1.0f); }

void UpdateWetness(float gameMin, float rain, float directHorizLux, bool interior)
{
    if(s_PrevGameMin < 0.0f)
    {
        s_PrevGameMin = gameMin;
        s_Wet = rain > 0.05f ? 1.0f : 0.0f;
        s_Puddle = rain > 0.05f ? (kPudFill * rain) / (kPudFill * rain + PudDry(directHorizLux)) : 0.0f;
        return;
    }
    float dt = gameMin - s_PrevGameMin;
    if(dt < -720.0f) dt += 1440.0f;                 // lewat tengah malam
    s_PrevGameMin = gameMin;
    if(interior) return;
    float a = 0.15f;
    float b = 0.004f + 0.012f * Clamp(directHorizLux / 100000.0f, 0.0f, 1.0f);
    if(dt < 0.0f || dt > 120.0f)                    // lompatan waktu (tidur, load save): kesetimbangan
    {
        float r = Clamp(rain, 0.0f, 1.0f);
        s_Wet = (a * r) / (a * r + b);
        s_Puddle = (kPudFill * r) / (kPudFill * r + PudDry(directHorizLux));
        return;
    }
    float d = PudDry(directHorizLux);
    while(dt > 0.0f)                                // Euler, langkah maks 1 menit game
    {
        float h = dt > 1.0f ? 1.0f : dt;
        s_Wet    += (a * rain * (1.0f - s_Wet) - b * s_Wet) * h;
        s_Puddle += (kPudFill * rain * (1.0f - s_Puddle) - d * s_Puddle) * h;
        dt -= h;
    }
    s_Wet = Clamp(s_Wet, 0.0f, 1.0f);
    s_Puddle = Clamp(s_Puddle, 0.0f, 1.0f);
}

} // namespace

const cfg::Section kSection = { "World", "Dunia fisika: lokasi, waktu, exposure, lampu kota (sel foto), udara (TIMECYC.md).", kKeys,
                                IRIS_COUNTOF(kKeys) };

void SetScreenExposure(const ScreenExposure* se) { s_Screen = se; }
void SetLightReach(float f) { s_Reach = f > 1e-6f ? (f < 1.0f ? f : 1.0f) : 1e-6f; }
void SetSkyColor(const float rgb[3])
{
    s_HaveSkyColor = rgb != nullptr;
    if(rgb) memcpy(s_SkyColor, rgb, sizeof(s_SkyColor));
}

void Init()
{
    memset(&s_Cur, 0, sizeof(s_Cur));
    memset(s_Slots, 0, sizeof(s_Slots));
    s_WriteIdx = 0; s_ReadIdx = 1; s_Latest = 2; s_Seq = 0;
    s_First = true; s_HaveSkyColor = false;
    s_Wet = s_Puddle = s_RainAbove = 0.0f; s_Reach = 1.0f; s_PrevGameMin = s_PrevHours = -1.0f;
    s_EVSmooth = s_EVOffset = 0.0f;
    s_T0 = s_TPrev = Now();
    s_UBO = 0;
    snprintf(s_GLSL, sizeof(s_GLSL),
        "layout(std140, binding = %d) uniform CoreWorld\n{\n"
        "    highp vec4 cwTime;\n    highp vec4 cwSunDir;\n    highp vec4 cwSunColor;\n    highp vec4 cwMoonDir;\n"
        "    highp vec4 cwMoonColor;\n    highp vec4 cwSky;\n    highp vec4 cwAtmos;\n    highp vec4 cwScatter;\n"
        "    highp vec4 cwWeather;\n    highp vec4 cwSurface;\n    highp vec4 cwSunIrr;\n    highp vec4 cwSkyIrr;\n"
        "    highp vec4 cwGroundIrr;\n    highp vec4 cwMoonIrr;\n    highp vec4 cwFogRay;\n    highp vec4 cwFogMie;\n};\n",
        UBO_BINDING);
    shader::SetBinding(shader::BLOCK_WORLD, UBO_BINDING);
}

const WorldState& Get() { return s_Cur; }
const Outdoor& Clear() { return s_Clear; }
const char* GLSL() { return s_GLSL; }
unsigned UBO() { return s_UBO; }
void SetClockForTest(double seconds) { s_TestClock = seconds; }

void Update(const game::State& s)
{
    if(!s.valid) return;
    double now = Now();
    float dtReal = (float)(now - s_TPrev);
    s_TPrev = now;
    const Settings& g = g_World;

    phys::PhysIn in;
    in.hours = GameHours(s);
    in.dayOfYear = g.dayOfYear > 0 ? g.dayOfYear : phys::DayOfYear(s.clock.day, s.clock.month);
    in.latitudeDeg = g.latitude;
    in.solarNoon = g.solarNoon;
    in.moonPhaseOffset = g.moonPhaseOffset;
    in.oldWeather = s.weather.oldType;
    in.newWeather = s.weather.newType;
    in.weatherInterp = s.weather.interp;
    in.sandstorm = s.weather.sandstorm;
    in.aerosolScale = g.aerosol > 0.0f ? g.aerosol : 1.0f;
    phys::PhysOut o;
    phys::Compute(in, o);
    if(s_HaveSkyColor) memcpy(o.skyColor, s_SkyColor, sizeof(o.skyColor));

    float rain = Clamp(s.weather.rain, 0.0f, 1.0f);
    // game: Rain = min(Rain, 1 - UnderWaterness) (di telinga kamera). Di atas air hujannya tetap turun
    if(s.weather.underWaterness > 0.0f && rain < s_RainAbove) rain = s_RainAbove;
    else s_RainAbove = rain;
    bool interior = s.area != 0;
    float directHoriz = o.sunLux * (o.sunDir[2] > 0.0f ? o.sunDir[2] : 0.0f);
    UpdateWetness(in.hours * 60.0f, rain, directHoriz, interior);

    // lampu kota: menyala saat cahaya alami horizontal di bawah ambang (sel foto)
    float lampsOn = 1.0f - SmoothStep(g.lampOnLux, g.lampOffLux, o.totalLux);
    // adaptasi exposure (waktu nyata, mata pemain); saat lampu menyala mata ikut beradaptasi ke cahaya kota
    float meterLux = (o.totalLux + lampsOn * g.lampAdaptLux) * s_Reach;
    float ev = Clamp(log2f((meterLux > 1e-6f ? meterLux : 1e-6f) / 2.5f), g.minEV, g.maxEV);
    // jam game yang dilompati (tidur, load, skip misi) bukan dialami mata: langsung exposure baru. Jam dipercepat:
    // adaptasi ikut dipercepat sebanding (1 menit game/detik = normal).
    float dGameMin = s_PrevHours < 0.0f ? 0.0f : (in.hours - s_PrevHours) * 60.0f;
    if(dGameMin < -720.0f) dGameMin += 1440.0f;
    s_PrevHours = in.hours;
    bool jumped = dGameMin > 5.0f || dGameMin < -0.5f;
    if(s_First || jumped) s_EVSmooth = ev;
    else
    {
        float rate = dtReal > 1e-4f ? dGameMin / dtReal : 1.0f;
        float dtAdapt = Clamp(dtReal, 0.0f, 1.0f) * (rate > 1.0f ? rate : 1.0f);
        float k = 1.0f - expf(-dtAdapt / (g.adaptSeconds > 0.01f ? g.adaptSeconds : 0.01f));
        s_EVSmooth += (ev - s_EVSmooth) * k;
    }
    // koreksi dari layar (terowongan, kolong, langit): terbatas, hasil lama (> 0.5 s) -> kembali 0
    {
        float lg = 0.0f, age = 1e9f, target = 0.0f;
        if(s_Screen && !interior && s_Screen->measured(&lg, &age) && age < 0.5f) target = s_Screen->targetOffset(lg, ev);
        if(s_First || !s_Screen) s_EVOffset = target;
        else s_EVOffset = s_Screen->adapt(s_EVOffset, target, dtReal);
    }
    const float evUsed = Clamp(s_EVSmooth + s_EVOffset, g.minEV, g.maxEV);
    s_First = false;

    WorldState& w = s_Cur;
    w.time[0] = in.hours;
    w.time[1] = (float)in.dayOfYear;
    w.time[2] = o.moonPhase;
    w.time[3] = (float)fmod(now - s_T0, 3600.0);
    for(int c = 0; c < 3; ++c)
    {
        w.sunDir[c] = o.sunDir[c]; w.sunColor[c] = o.sunColor[c];
        w.moonDir[c] = o.moonDir[c]; w.moonColor[c] = o.moonColor[c];
        w.scatter[c] = o.tau[c];
    }
    w.sunDir[3] = o.sunElev; w.sunColor[3] = o.sunLux;
    w.moonDir[3] = o.moonElev; w.moonColor[3] = o.moonLux;
    w.sky[0] = o.skyLux;
    w.sky[1] = o.totalLux;
    w.sky[2] = evUsed;
    w.sky[3] = 1.0f / (1.2f * powf(2.0f, evUsed));
    w.atmos[0] = o.cloud; w.atmos[1] = o.haze; w.atmos[2] = o.fogBeta; w.atmos[3] = o.visibility;
    w.scatter[3] = o.tauMie;
    w.weather[0] = (float)in.oldWeather; w.weather[1] = (float)in.newWeather;
    w.weather[2] = in.weatherInterp;     w.weather[3] = rain;
    w.surface[0] = s_Wet;
    w.surface[1] = s.weather.wetRoads;
    w.surface[2] = interior ? 1.0f : 0.0f;
    w.surface[3] = s.weather.underWaterness;

    s_Clear = { o.sunLux0, o.skyLux0, o.moonLux0, s.weather.wind, s.timer.ms };
    const float pre = w.sky[3];
    Irr(w.sunIrr,  o.sunColor,  o.sunLux,  pre, pre);
    Irr(w.skyIrr,  o.skyColor,  o.skyLux,  pre, lampsOn);
    Irr(w.moonIrr, o.moonColor, o.moonLux, pre, s_Puddle);
    {
        float sz = o.sunDir[2]  > 0.0f ? o.sunDir[2]  : 0.0f;
        float mz = o.moonDir[2] > 0.0f ? o.moonDir[2] : 0.0f;
        static const float tint[3] = { 1.04f, 1.00f, 0.93f };     // tanah/kota sedikit hangat
        float a = Clamp(g.groundAlbedo, 0.0f, 1.0f);
        for(int c = 0; c < 3; ++c)
            w.groundIrr[c] = a * tint[c] * (w.sunIrr[c] * sz + w.skyIrr[c] + w.moonIrr[c] * mz);
        w.groundIrr[3] = a;
    }
    for(int c = 0; c < 3; ++c) { w.fogRay[c] = o.fogRay[c]; w.fogMie[c] = o.fogMie[c]; }
    w.fogRay[3] = o.mieG;
    w.fogMie[3] = o.mieAlbedo;

    // terbitkan ke thread render
    s_Slots[s_WriteIdx] = w;
    __atomic_add_fetch(&s_Seq, 1, __ATOMIC_RELEASE);
    s_WriteIdx = __atomic_exchange_n(&s_Latest, s_WriteIdx | NEW_BIT, __ATOMIC_ACQ_REL) & 3;
}

const WorldState& Render() { return s_RW; }

bool AcquireRender(WorldState& out, uint32_t* seq)
{
    if(!(__atomic_load_n(&s_Latest, __ATOMIC_ACQUIRE) & NEW_BIT)) return false;    // tidak ada yang baru: out tetap
    s_ReadIdx = __atomic_exchange_n(&s_Latest, s_ReadIdx, __ATOMIC_ACQ_REL) & 3;
    out = s_Slots[s_ReadIdx];
    if(seq) *seq = __atomic_load_n(&s_Seq, __ATOMIC_ACQUIRE);
    return true;
}

void RenderSync(bool newContext)
{
    if(newContext) s_UBO = 0;                          // objek konteks lama ikut hilang
    bool fresh = AcquireRender(s_RW, nullptr);
    if(s_UBO && !fresh) return;                        // jalur cepat (tiap rqSelectShader)
    GLint prev = 0;
    gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prev);
    if(!s_UBO)
    {
        gl.glGenBuffers(1, &s_UBO);
        gl.glBindBuffer(GL_UNIFORM_BUFFER, s_UBO);
        gl.glBufferData(GL_UNIFORM_BUFFER, sizeof(WorldState), &s_RW, GL_DYNAMIC_DRAW);
        Log("[world] UBO CoreWorld dibuat (buffer %u, binding %d)", s_UBO, UBO_BINDING);
    }
    else
    {
        gl.glBindBuffer(GL_UNIFORM_BUFFER, s_UBO);
        gl.glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(WorldState), &s_RW);
    }
    gl.glBindBufferBase(GL_UNIFORM_BUFFER, UBO_BINDING, s_UBO);   // binding umum ikut berubah: kembalikan
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prev);
}

} // namespace iris::world
