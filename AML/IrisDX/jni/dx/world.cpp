// world.cpp - lihat world.h
#include "dx/world.h"
#include "core/frame.h"
#include "dx/dome.h"
#include "game/clock.h"
#include "game/entity.h"
#include "game/sky.h"
#include "game/sym.h"
#include "game/timecyc.h"
#include "game/vehicle.h"
#include "game/water.h"
#include "game/weather.h"
#include "game/zones.h"
#include "math/physics.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <math.h>
#include <string.h>

namespace iris::dx {

namespace G = game;
LookSettings g_Look;

static const cfg::Key kKeys[] =
{
    cfg::Float("Exposure", &g_Look.brightness, 1.0f, 0.4f, 2.5f, 0.05f, cfg::LIVE, "Terang gambar", "terang akhir seluruh gambar"),
    cfg::Float("Saturation", &g_Look.saturation, 1.05f, 0.0f, 2.0f, 0.05f, cfg::LIVE, "Kejenuhan warna", "0 = hitam putih, 1 = apa adanya"),
    cfg::Float("Night", &g_Look.night, 1.0f, 0.2f, 4.0f, 0.1f, cfg::LIVE, "Terang malam", "cahaya sekitar saat malam (cahaya kota & bulan)"),
    cfg::Float("Clouds", &g_Look.clouds, 1.0f, 0.0f, 2.0f, 0.1f, cfg::LIVE, "Awan", "banyaknya awan. 0 = tanpa awan (sedikit lebih ringan)"),
    cfg::Float("Fog", &g_Look.fog, 1.0f, 0.0f, 4.0f, 0.1f, cfg::LIVE, "Kabut udara", "tebalnya udara di kejauhan. Cuaca game tetap menentukan dasarnya"),
};
const cfg::Section kLookSection = { "Look", "Rupa gambar. 1 = bawaan.", kKeys, IRIS_COUNTOF(kKeys) };

namespace {

constexpr float  kLatitude = 34.0f;         // Los Angeles
constexpr int    kSeason = 105;             // pertengahan April: terbit ~5.40, terbenam ~18.25, seperti jam terang game
constexpr double kCloudWrap = 46656.0;      // geser awan berulang tiap jarak ini (kelipatan petak derau)
constexpr float  kRadius = 400.0f;          // m: zona & kolam di sekitar kamera

G::clock::Time   s_Clock;
G::weather::Now  s_Wx;
World    s_W;
phys::PhysOut s_P;
bool     s_First = true, s_ShadowsReplaced, s_Hooked, s_NoCorona, s_Under, s_HeadOn;
float    s_Wet, s_Puddle, s_Flash, s_RainAbove, s_EV, s_City, s_Glare, s_Tunnel, s_PrevHours = -1.0f, s_CityIn;
float     s_Dust;                          // badai pasir 0..1
double   s_Shift, s_Seconds;
uint32_t s_PrevMs;
uint64_t s_Frames, s_ActiveFrames, s_Neutral;
void*  (*s_PlayerPed)(int);

// zona kering & kolam di sekitar kamera: dikumpulkan ulang tiap kamera bergeser 20 m
struct Near { float at[2]; bool ok; int zones, pools; float a[8][4], b[8][4], p[8][4]; } s_Near;

inline float Clamp(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float Smooth(float a, float b, float x) { const float t = Clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
inline float Luma(const float c[3]) { return c[0] * 0.2126f + c[1] * 0.7152f + c[2] * 0.0722f; }

// tutupan awan yang terlihat per cuaca game (peta awan); kejernihan udara & redupnya cahaya di math/physics
const float kCover[23] = { .22f, .38f, .18f, .32f, .84f, .44f, .26f, .86f, 1.0f, .92f, .26f, .10f, .78f, .28f, .42f, .86f, 1.0f, .08f, .22f, .50f, .40f, .40f, .40f };
float Cover()
{
    const auto At = [](int i) { return kCover[i >= 0 && i < 23 ? i : 1]; };
    return Clamp(Lerp(At(s_Wx.oldType), At(s_Wx.newType), Clamp(s_Wx.interp, 0.0f, 1.0f)) * g_Look.clouds, 0.0f, 1.0f);
}

// warna x lux -> rgb dengan luminans lux x k
void Irr(float o[3], const float col[3], float lux, float k)
{
    const float l = Luma(col), s = l > 1e-6f ? lux * k / l : 0.0f;
    for(int c = 0; c < 3; ++c) o[c] = Clamp(col[c] * s, 0.0f, 3000.0f);          // batas: eksposur malam bertemu siang (jam melompat)
}

// cahaya linear x eksposur -> warna layar 0..1 (kurva yang sama dengan pass akhir)
void Display(const float in[3], float o[3])
{
    float x[3], p = 0.0f;
    for(int c = 0; c < 3; ++c) { x[c] = in[c] * 1.51571657f * g_Look.brightness; p = fmaxf(p, x[c]); }
    const float k = p > 0.80f ? (1.0f - 0.04f / (p - 0.60f)) / p : 1.0f;
    for(int c = 0; c < 3; ++c) { const float v = Clamp(x[c] * k, 0.0f, 1.0f); o[c] = v < 0.0031308f ? v * 12.92f : 1.055f * powf(v, 1.0f / 2.4f) - 0.055f; }
}

const float kCityTint[3] = { 1.00f, 0.95f, 0.92f };          // lampu kota yang terpantul di udara & awan
const float kLampTint[3] = { 1.00f, 0.93f, 0.84f };
const float kDustTint[3] = { 1.12f, 0.92f, 0.64f };          // badai pasir gurun: debu menyerap biru

struct Light { float key[3], sky[3], ground[3], sunTop[3], glow[3], skyClear; bool sun; };
void Lights(Light& L)
{
    const float pre = s_W.pre, sz = fmaxf(s_P.sunDir[2], 0.0f), mz = fmaxf(s_P.moonDir[2], 0.0f), night = s_W.lamps * g_Look.night;
    float sun[3], moon[3], sky[3];
    Irr(sun, s_P.sunColor, s_P.sunLux, pre);
    // mata di malam hari menerima bulan ~3x lebih terang dari alat ukur (penglihatan senja)
    const float mk = Lerp(1.0f, 3.0f, s_W.lamps) * (0.3f + 0.7f * g_Look.night);
    Irr(moon, s_P.moonColor, s_P.moonLux, pre * mk);
    const atmo::Mean* m = DomeMean();
    Irr(sky, m ? m->color : s_P.skyColor, s_P.skyLux, pre * Lerp(1.0f, mk, s_W.lamps));
    for(int c = 0; c < 3; ++c) { const float k = Lerp(1.0f, kDustTint[c], s_Dust); sky[c] *= k; sun[c] *= k * k; moon[c] *= k * k; }
    L.sun = s_P.sunLux * fmaxf(sz, 0.02f) > s_P.moonLux * fmaxf(mz, 0.02f);
    // langit kota: awan & debu memantulkan lampu, lebih terang saat mendung
    const float glow = night * (0.16f + (0.40f + 0.35f * s_P.cloud) * s_City) * pre;
    static const float tint[3] = { 1.04f, 1.00f, 0.93f };
    for(int c = 0; c < 3; ++c)
    {
        L.key[c] = L.sun ? sun[c] : moon[c];
        L.glow[c] = glow * kCityTint[c];
        L.sky[c] = sky[c] + L.glow[c];
        L.ground[c] = 0.20f * tint[c] * (sun[c] * sz + moon[c] * mz + L.sky[c]) + (night * s_City * 0.35f * pre) * kLampTint[c];     // + jalan yang diterangi lampu
        const float top = (L.sun ? s_P.sunLux0 * s_P.sunColor[c] : s_P.moonLux0 * s_P.moonColor[c] * mk) * Lerp(1.0f, kDustTint[c], s_Dust);
        L.sunTop[c] = Clamp(top * pre, 0.0f, 3000.0f);
    }
    L.skyClear = s_P.skyLux0 * pre * Lerp(1.0f, mk, s_W.lamps);
}

void OnColours(G::timecyc::ColourSet* r, bool)
{
    if(!s_W.active) return;                                   // interior, night vision: warna asli game
    ++s_Neutral;
    Light L; Lights(L);
    const atmo::Mean* m = DomeMean();
    float hor[3], top[3], a[3];
    const float E = Luma(L.sky);
    for(int c = 0; c < 3; ++c) a[c] = m ? m->horizon[c] * E : L.sky[c] * 0.3183f;
    Display(a, hor);
    for(int c = 0; c < 3; ++c) a[c] = m ? m->top[c] * E : L.sky[c] * 0.3183f;
    Display(a, top);
    for(int i = 0; i < 3; ++i)
    {
        // kabut & langit yang masih dipakai efek game (partikel, sprite) = udara IrisDX
        r->skyTop[i] = (uint16_t)(top[i] * 255.0f); r->skyBot[i] = (uint16_t)(hor[i] * 255.0f);
        if(s_NoCorona) r->sunCore[i] = r->sunCorona[i] = 0;     // matahari digambar langit IrisDX
        r->lowClouds[i] = 0;                                    // awan gepeng game diganti awan IrisDX
    }
    r->cloudAlpha = 0.0f;
    if(s_ShadowsReplaced) r->shadow = r->poleShadow = 0;        // tidak dobel dengan bayangan IrisDX
    // colorcycle netral: warna akhir sudah jadi di pass akhir IrisDX
    r->gradeR = { 1, 0, 0, 0 }; r->gradeG = { 0, 1, 0, 0 }; r->gradeB = { 0, 0, 1, 0 };
    for(int k = 0; k < 4; ++k) r->postFx1[k] = r->postFx2[k] = 128.0f;
}

void Update()
{
    G::clock::Read(&s_Clock); G::weather::Read(&s_Wx);
    ++s_Frames;
    if(!s_Clock.valid || !s_Wx.valid) { s_W.active = false; return; }
    const float dt = s_First ? 0.0f : (float)(int32_t)(s_Clock.ms - s_PrevMs) * 0.001f;       // berhenti saat jeda
    const float step = Clamp(dt, 0.0f, 0.25f);
    s_PrevMs = s_Clock.ms;
    const int area = G::zones::Area();
    const G::zones::Flags fl = G::zones::Current();
    s_W.active = area == 0 && !G::timecyc::VisionFX();

    // ---- matahari, bulan, udara
    phys::PhysIn in = {};
    in.hours = s_Clock.hours; in.dayOfYear = kSeason; in.latitudeDeg = kLatitude; in.solarNoon = 12.0f;
    in.moonPhaseOffset = (float)(phys::DayOfYear(s_Clock.day, s_Clock.month) - kSeason);         // fase bulan dari kalender game
    in.oldWeather = s_Wx.oldType; in.newWeather = s_Wx.newType; in.weatherInterp = s_Wx.interp;
    in.sandstorm = s_Wx.sandstorm; in.fog = s_Wx.foggyness; in.aerosolScale = 1.0f;
    phys::Compute(in, s_P);

    // ---- hujan: game mengecilkannya saat kamera menyelam, di atas air hujannya tetap turun
    float rain = Clamp(s_Wx.rain, 0.0f, 1.0f);
    if(s_Wx.underWater > 0.0f && rain < s_RainAbove) rain = s_RainAbove; else s_RainAbove = rain;
    s_W.rain = rain;
    // basah penuh ~12 detik hujan lebat & kering ~2 menit, genangan terisi ~50 detik & surut ~5 menit. Jalan yang menurut game masih
    // basah (WetRoads: baru memuat simpanan, cuaca diatur misi) tetap basah
    const float road = Clamp(s_Wx.wetRoads, 0.0f, 1.0f);
    if(s_First || dt < 0.0f || dt > 5.0f) { s_Wet = rain > 0.05f ? 1.0f : road; s_Puddle = Clamp(fmaxf(rain * 1.2f, road * 0.7f), 0.0f, 1.0f); }
    else if(area == 0)
    {
        s_Wet = fmaxf(Clamp(s_Wet + dt * (rain > 0.05f ? rain / 12.0f : -1.0f / 120.0f), 0.0f, 1.0f), road * 0.8f);
        s_Puddle = Clamp(s_Puddle + dt * (rain > 0.05f ? rain / 50.0f : -1.0f / 300.0f), 0.0f, 1.0f);
    }
    s_Seconds = fmod(s_Seconds + step, 1000.0);
    s_Shift = fmod(s_Shift + (5.0 + 18.0 * Clamp(s_Wx.wind, 0.0f, 1.5f)) * step, kCloudWrap);
    s_Flash = s_Wx.lightning ? 1.0f : Clamp(s_Flash - step * 5.0f, 0.0f, 1.0f);
    s_Under = s_Wx.underWater > 0.5f;
    const float in1 = Clamp(s_Wx.interp, 0.0f, 1.0f);
    s_Dust = Clamp(fmaxf(s_Wx.sandstorm, (s_Wx.oldType == 19 ? 1.0f - in1 : 0.0f) + (s_Wx.newType == 19 ? in1 : 0.0f)), 0.0f, 1.0f);

    // ---- lampu kota: menyala saat cahaya alami redup (sel foto), bukan tepat jam 20:00
    s_W.lamps = 1.0f - Smooth(20.0f, 60.0f, s_P.totalLux);
    s_City += (s_CityIn - s_City) * (s_First ? 1.0f : 1.0f - expf(-step / 3.0f));

    // ---- eksposur mata: cahaya luar x bagian yang sampai di tempat pemain (terowongan, kolong, gang: data game) + cahaya kota
    float open = 1.0f;
    if(void* ped = s_PlayerPed ? s_PlayerPed(-1) : nullptr)
    {
        const void* veh = G::vehicle::PlayerVehicle();
        const float o = G::entity::SkyOpenness(veh ? veh : ped);
        if(o >= 0.0f) open = Lerp(0.30f, 1.0f, Smooth(0.15f, 0.65f, o));
    }
    s_Tunnel += (Clamp(fmaxf(s_Wx.tunnel, (fl.camera & G::zones::TUNNEL) ? 1.0f : 0.0f), 0.0f, 1.0f) - s_Tunnel) * (1.0f - expf(-step / 0.5f));
    const float reach = open * (1.0f - 0.90f * s_Tunnel) * (s_Under ? 0.45f : 1.0f);
    // melihat ke langit terang (matahari terbenam): mata ikut menyempit
    G::camera::View view;
    if(G::camera::Read(&view) && view.valid)
    {
        const float at[3] = { (float)view.at[0], (float)view.at[1], (float)view.at[2] };
        s_Glare += (Clamp(DomeGlare(at) - 1.0f, 0.0f, 6.0f) * (1.0f - 0.7f * s_P.cloud) - s_Glare) * (s_First ? 1.0f : 1.0f - expf(-step / 0.6f));
    }
    const float lux = (s_P.totalLux + 0.45f * s_Glare * s_P.skyLux) * reach + s_W.lamps * (1.30f + 4.15f * s_City + (s_HeadOn ? 1.2f : 0.0f));      // + batas: malam tetap terasa malam
    // mendung & hujan sengaja sedikit lebih gelap: suasananya tidak "dinetralkan" mata
    const float ev = Clamp(log2f(fmaxf(lux, 1e-4f) / 2.5f) + 0.55f * s_P.cloud * s_P.cloud, -3.0f, 16.0f);
    const float dh = s_PrevHours < 0.0f ? 0.0f : (s_Clock.hours - s_PrevHours) * 60.0f;             // menit game yang lewat
    s_PrevHours = s_Clock.hours;
    if(s_First || dh > 5.0f || (dh < -0.5f && dh > -720.0f)) s_EV = ev;                              // tidur, muat simpanan: langsung
    else s_EV += (ev - s_EV) * (1.0f - expf(-step / (ev > s_EV ? 0.8f : 1.8f)));                    // silau cepat, gelap lambat
    s_W.pre = 1.0f / (1.2f * exp2f(s_EV));
    s_First = false;

    // ---- langit menurut arah
    if(area == 0)
    {
        atmo::In a;
        memcpy(a.sunDir, s_P.sunDir, 12); memcpy(a.moonDir, s_P.moonDir, 12);
        a.moonLux = s_P.moonLux0; a.haze = s_P.haze; a.visibility = s_P.visibility; a.mieG = s_P.mieG; a.mieAlbedo = s_P.mieAlbedo; a.groundAlbedo = 0.20f;
        float tint[3];
        for(int c = 0; c < 3; ++c) tint[c] = Lerp(1.0f, kDustTint[c], s_Dust);
        DomeUpdate(a, s_P.cloud, s_P.skyLux0, s_P.skyLux, tint);
    }
    if(s_W.active) ++s_ActiveFrames;

    // cahaya yang memberi bayangan: hanya kalau masih terlihat di antara cahaya langit (mendung & malam kota: tanpa peta bayangan)
    Light L; Lights(L);
    const float* dir = L.sun ? s_P.sunDir : s_P.moonDir;
    memcpy(s_W.toLight, dir, 12);
    s_W.light = s_W.active && dir[2] > 0.02f && Luma(L.key) * fmaxf(dir[2], 0.15f) > 0.06f * Luma(L.sky) ? (L.sun ? 1 : 2) : 0;
}
void OnProcess(const G::events::Info&, void*) { Update(); }

void Collect(const float cam[3])
{
    const float dx = cam[0] - s_Near.at[0], dy = cam[1] - s_Near.at[1];
    if(s_Near.ok && dx * dx + dy * dy < 400.0f) return;
    memset(&s_Near, 0, sizeof(s_Near));
    s_Near.ok = true; s_Near.at[0] = cam[0]; s_Near.at[1] = cam[1];
    G::zones::Zone z[8];
    s_Near.zones = G::zones::Near(cam, kRadius, G::zones::NORAIN | G::zones::TUNNEL, z, 8);
    for(int i = 0; i < s_Near.zones; ++i)
    {
        const float a[4] = { z[i].corner[0], z[i].corner[1], z[i].v1[0], z[i].v1[1] }, b[4] = { z[i].v2[0], z[i].v2[1], z[i].minZ, z[i].maxZ };
        memcpy(s_Near.a[i], a, 16); memcpy(s_Near.b[i], b, 16);
    }
    // kolam (kedalaman terbatas) & danau (ombak besar hampir nol di water.dat); sisanya laut
    static G::water::Body w[320];
    const int n = G::water::Read(w, IRIS_COUNTOF(w));
    float dist[8]; int k = 0;
    for(int i = 0; i < n; ++i)
    {
        const G::water::Body& q = w[i];
        const float big = fmaxf(fmaxf(q.big[0], q.big[1]), fmaxf(q.big[2], q.big[3]));
        if(!q.limited && big > 0.12f) continue;
        const float ex = fmaxf(fmaxf(q.x0 - cam[0], cam[0] - q.x1), 0.0f), ey = fmaxf(fmaxf(q.y0 - cam[1], cam[1] - q.y1), 0.0f), d = ex * ex + ey * ey;
        if(d > kRadius * kRadius || (k == 8 && d >= dist[7])) continue;
        int j = k < 8 ? k++ : 7;
        for(; j > 0 && dist[j - 1] > d; --j) { dist[j] = dist[j - 1]; memcpy(s_Near.p[j], s_Near.p[j - 1], 16); }
        dist[j] = d;
        // danau ditandai dengan x yang ditukar
        const float r[4] = { q.limited ? q.x0 : q.x1, q.y0, q.limited ? q.x1 : q.x0, q.y1 };
        memcpy(s_Near.p[j], r, 16);
    }
    s_Near.pools = k;
}

} // namespace

const World& GetWorld() { return s_W; }
void WorldSetShadowsReplaced(bool on) { s_ShadowsReplaced = on; }
void WorldFeedLamps(int n, bool head) { s_CityIn = Clamp((float)n / 14.0f, 0.0f, 1.0f); s_HeadOn = head; }

bool WorldInit()
{
    memset(&s_W, 0, sizeof(s_W)); memset(&s_Near, 0, sizeof(s_Near));
    s_First = true; s_W.pre = 1.0f;
    const bool clock = G::clock::Init(), wx = G::weather::Init(), zones = G::zones::Init(), water = G::water::Init();
    const G::Ref p[] = { { "_Z13FindPlayerPedi", &s_PlayerPed } };
    G::Resolve("dunia", p, 1);
    DomeInit();
    // langit bawaan game yang diganti: bulan, bintang, corona matahari (cabang game dijadikan "tidak digambar")
    const bool moon = G::sky::SkipMoon(), stars = G::sky::SkipStars();
    s_NoCorona = G::sky::SkipSunCorona();
    s_Hooked = G::timecyc::Install(OnColours);
    frame::On(G::events::PROCESS_AFTER, OnProcess);
    Log("[dunia] data game: jam %s, cuaca %s, zona %s, air %s, pemain %s | langit game dilewati: bulan %s, bintang %s, corona matahari %s | colorcycle %s",
        clock ? "ya" : "TIDAK", wx ? "ya" : "TIDAK", zones ? "ya" : "tidak", water ? "ya" : "tidak", s_PlayerPed ? "ya" : "tidak",
        moon ? "ya" : "tidak", stars ? "ya" : "tidak", s_NoCorona ? "ya" : "tidak", s_Hooked ? "netral" : "asli game");
    return clock && wx;
}

void WorldFrame(const G::camera::View& v, FrameUBO& u)
{
    memset(&u, 0, sizeof(u));
    Light L; Lights(L);
    const float pre = s_W.pre;
    float cam[3];
    for(int c = 0; c < 3; ++c) cam[c] = u.cam[c] = (float)v.pos[c];
    u.cam[3] = (float)s_Seconds;
    memcpy(u.key, L.sun ? s_P.sunDir : s_P.moonDir, 12);
    memcpy(u.keyE, L.key, 12); u.keyE[3] = 1.0f;
    memcpy(u.skyE, L.sky, 12); u.skyE[3] = L.skyClear;
    memcpy(u.groundE, L.ground, 12); u.groundE[3] = s_W.lamps;
    if(const atmo::Mean* m = DomeMean())
    {
        // suku dinding berlaku untuk cahaya alami; cahaya kota merata ke semua arah
        const float n = Luma(L.sky), k = n > 1e-9f ? 1.0f - Luma(L.glow) / n : 1.0f;
        for(int c = 0; c < 3; ++c) { u.wallC[c] = m->wallC[c] * k; u.wallL[c] = m->wallL[c] * k; u.wallQ[c] = m->wallQ[c] * k; }
        u.wallC[3] = DomeAxis()[0]; u.wallL[3] = DomeAxis()[1];
    }
    u.wallQ[3] = Clamp(s_P.cloud, 0.0f, 1.0f);
    const float vis = Smooth(-0.02f, 0.02f, s_P.sunDir[2]) * powf(1.0f - Clamp(s_P.cloud, 0.0f, 1.0f), 0.5f);
    memcpy(u.sun, s_P.sunDir, 12); u.sun[3] = L.sun ? vis : 0.0f;
    memcpy(u.sunL, L.sunTop, 12);
    u.sunL[3] = fmaxf((Luma(L.sunTop) * fmaxf(u.key[2], 0.1f) + Luma(L.sky)) * 0.3183f, 1e-7f);
    memcpy(u.moon, s_P.moonDir, 12);
    u.moon[3] = s_W.lamps * (1.0f - 0.95f * Smooth(0.45f, 0.95f, s_P.cloud));
    const float far = v.farZ > 50.0f ? v.farZ : 50.0f;
    for(int c = 0; c < 3; ++c) { u.airR[c] = s_P.fogRay[c] * g_Look.fog; u.airM[c] = s_P.fogMie[c] * g_Look.fog; }
    u.airR[3] = far * 0.62f; u.airM[3] = 1.0f / (far * 0.36f);
    // hujan di layar & riak: tidak di terowongan / zona tanpa hujan
    const bool dry = (G::zones::Current().camera & G::zones::NORAIN) != 0;
    u.wet[0] = dry ? 0.0f : s_RainAbove * (1.0f - s_Tunnel); u.wet[1] = s_Wet; u.wet[2] = s_Puddle; u.wet[3] = Clamp(s_Wx.wind, 0.0f, 1.0f);
    // cahaya lampu di prelight malam: mata menyesuaikan ke tempat gelap (pedesaan), tapi jendela & dinding berlampu tidak ikut menyilaukan
    const float lampPre = fminf(pre, 0.59f);
    for(int c = 0; c < 3; ++c) { u.city[c] = 26.0f * 0.3183f * lampPre * s_W.lamps * kLampTint[c]; u.glow[c] = L.glow[c]; }
    u.city[3] = s_Flash;
    u.glow[3] = s_Tunnel;
    u.misc[0] = pre; u.misc[1] = s_Under ? 1.0f : 0.0f; u.misc[2] = Clamp(G::water::Wavyness(), 0.0f, 1.0f); u.misc[3] = (float)s_Shift;
    u.look[0] = g_Look.brightness; u.look[1] = g_Look.saturation; u.look[3] = Cover();
    Collect(cam);
    u.count[0] = (float)s_Near.zones; u.count[1] = (float)s_Near.pools;
    memcpy(u.zoneA, s_Near.a, sizeof(u.zoneA)); memcpy(u.zoneB, s_Near.b, sizeof(u.zoneB)); memcpy(u.pool, s_Near.p, sizeof(u.pool));
}

void WorldLogSummary()
{
    Log("[dunia] %llu frame, %llu dengan IrisDX aktif, warna game dinetralkan %llux | jam %.2f cuaca %d->%d, %.0f lux (matahari %.0f, langit %.0f), "
        "EV %.1f, kota %.2f, terowongan %.2f, basah %.2f genangan %.2f, zona kering %d, kolam & danau %d",
        (unsigned long long)s_Frames, (unsigned long long)s_ActiveFrames, (unsigned long long)s_Neutral, s_Clock.hours, s_Wx.oldType, s_Wx.newType,
        s_P.totalLux, s_P.sunLux, s_P.skyLux, s_EV, s_City, s_Tunnel, s_Wet, s_Puddle, s_Near.zones, s_Near.pools);
    DomeLogSummary();
}

} // namespace iris::dx
