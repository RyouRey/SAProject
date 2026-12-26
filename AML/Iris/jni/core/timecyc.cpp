// timecyc.cpp - lihat timecyc.h
#include "core/timecyc.h"
#include "core/shader.h"
#include "core/skydome.h"
#include "core/world.h"
#include "game/state.h"
#include "game/timecyc.h"
#include "math/sky.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <math.h>
#include <string.h>

namespace iris::timecyc {

Settings g_Timecyc;

namespace {

namespace GT = iris::game::timecyc;

const cfg::Key kKeys[] =
{
    cfg::Bool("SunPosition", &g_Timecyc.sunPosition, true, cfg::LIVE, "Posisi matahari fisika",
              "1 = posisi matahari & arah cahaya untuk game (sprite matahari, bayangan ped, cahaya arah) dari\n"
              "lintang/deklinasi. Malam: bulan"),
    cfg::Float("ExposureComp", &g_Timecyc.evComp, 0.6f, -4.0f, 4.0f, 0.1f, cfg::RESTART, "Kompensasi exposure (EV)",
               "kamera (shader fisika & nilai timecyc untuk shader asli): EV, +1 = 2x lebih terang"),
    cfg::Int("Tonemap", &g_Timecyc.tonemap, 1, 0, 3, cfg::RESTART, "Tone mapping",
             "kamera: 0 potong, 1 netral, 2 ACES, 3 Khronos PBR Neutral"),
    cfg::Float("EdgeFog", &g_Timecyc.edgeFog, 0.5f, 0.0f, 1.0f, 0.05f, cfg::LIVE, "Kabut tepi",
               "udara jernih: kabut tepi mulai di pecahan far clip ini (menyembunyikan ujung jarak pandang).\n"
               "Kabut tebal: 0"),
    cfg::Bool("LogHourly", &g_Timecyc.logHourly, true, cfg::LIVE, "Log per jam",
              "satu baris [timecyc] per jam game di Iris.log (maks 48)"),
};

bool       s_ShadowsReplaced = false, s_PhysSun = false;
bool       s_Clouds = false;
sky::SkyOut s_Last;
float      s_LastWv = 1.0f;
bool       s_Underwater = false;                                         // air Iris menangani kamera yang menyelam
bool       s_LastValid = false;
unsigned   s_Calls = 0, s_Phys = 0, s_Vanilla = 0;
int        s_LoggedHour = -1, s_HourLogs = 0;

float Clamp(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
float Lerp(float a, float b, float t) { return a + (b - a) * t; }
float Maxf(float a, float b) { return a > b ? a : b; }

// bobot nilai asli game 0..1 (1 = asli penuh)
float VanillaWeight()
{
    if(GT::VisionFX()) return 1.0f;
    game::State s;
    game::Capture(&s);
    if(s.area != 0) return 1.0f;                                         // interior: cahaya belum dimodelkan
    float w = Maxf(GT::ExtraColourInter(), Maxf(s.weather.inTunnelness, s_Underwater ? 0.0f : s.weather.underWaterness));
    return Clamp(w, 0.0f, 1.0f);
}

// salinan logika pengaturan kecerahan game (CalcColoursForPoint): slider menu tetap bekerja
void ApplyBrightness(GT::ColourSet* r)
{
    float R = r->ambBBR, G = r->ambBBG, B = r->ambBBB;
    int bs = GT::BrightnessSetting();
    float mult;
    if(bs < 60) { mult = bs / 60.0f * 0.8f + 0.2f; R *= mult; G *= mult; B *= mult; }
    else
    {
        mult = (bs - 60.0f) * 2.0f / 40.0f + 1.0f;
        float hi = Maxf(Maxf(R, G), B);
        float add = hi * mult - hi;
        R += add; G += add; B += add;
    }
    if(mult > 1.0f)
    {
        float minAmb = (mult - 1.0f) * 0.12f * 0.5f;
        float mx = Maxf(Maxf(R, G), B);
        float oR = R, oG = G, oB = B;
        if(mx == 0.0f) { R = G = B = 0.001f; mx = 0.001f; }
        if(minAmb > mx) { float k = minAmb / mx; R *= k; G *= k; B *= k; }
        GT::SetBrightnessAdded(R - oR, G - oG, B - oB);
    }
    r->ambR = R; r->ambG = G; r->ambB = B;
}

void LogHour(const sky::SkyOut& o, float wv, int h)
{
    if(!g_Timecyc.logHourly || h < 0 || h > 23 || h == s_LoggedHour || s_HourLogs >= 48) return;
    s_LoggedHour = h; ++s_HourLogs;
    Log("[timecyc] %02d:00 langit atas %3.0f,%3.0f,%3.0f bawah %3.0f,%3.0f,%3.0f (%.4g / %.4g cd/m2) | ambient %.2f,%.2f,%.2f "
        "arah %.2f,%.2f,%.2f (%s) | kabut %.0f-%.0f m | bayangan %.0f | corona %.2f | asli %.0f%%",
        h, o.skyTop[0], o.skyTop[1], o.skyTop[2], o.skyBottom[0], o.skyBottom[1], o.skyBottom[2],
        o.skyLumTop, o.skyLumBottom, o.ambient[0], o.ambient[1], o.ambient[2],
        o.directional[0], o.directional[1], o.directional[2], o.keyIsMoon ? "bulan" : "matahari",
        o.fogStart, o.farClip, o.shadow, o.spriteBrightness, wv * 100.0f);
}

void OnCalc(const float coors[3], GT::ColourSet* res, bool main)
{
    ++s_Calls;
    const WorldState& w = world::Get();
    if(!(w.sky[3] > 0.0f)) { ++s_Vanilla; return; }                    // WorldState belum terisi (loading)
    float wv = VanillaWeight();
    if(main) { s_LastWv = wv; s_LastValid = false; }
    if(wv >= 0.999f) { ++s_Vanilla; return; }

    sky::SkyIn in;
    in.w = w;
    in.camZ = coors[2];
    in.evComp = g_Timecyc.evComp;
    in.tonemap = g_Timecyc.tonemap;
    in.adaptLux = world::g_World.lampAdaptLux;
    in.drawFar = res->farClip;                     // far clip asli (pengaturan jarak pandang, kotak, tinggi kamera)
    in.edgeFog = g_Timecyc.edgeFog;
    const bool haveDome = skydome::Shown().serial != 0;                 // belum ada -> langit merata
    const atmo::Mean& dome = skydome::Average();
    for(int c = 0; c < 3; ++c)
    {
        in.domeTop[c]     = haveDome ? dome.top[c]     : 0.3183099f;
        in.domeHorizon[c] = haveDome ? dome.horizon[c] : 0.3183099f;
    }
    sky::SkyOut o;
    sky::Compute(in, o);
    ++s_Phys;

    auto U16 = [&](uint16_t& f, float v) { f = (uint16_t)Clamp(Lerp(v, (float)f, wv) + 0.5f, 0.0f, 255.0f); };
    auto I16 = [&](int16_t& f, float v)  { f = (int16_t)Clamp(Lerp(v, (float)f, wv) + 0.5f, 0.0f, 255.0f); };
    auto F   = [&](float& f, float v)     { f = Lerp(v, f, wv); };
    for(int c = 0; c < 3; ++c)
    {
        U16(res->skyTop[c], o.skyTop[c]);
        U16(res->skyBot[c], o.skyBottom[c]);
        U16(res->sunCore[c], s_PhysSun ? 0.0f : o.sunCore[c]);          // matahari fisika: tanpa corona game
        U16(res->sunCorona[c], s_PhysSun ? 0.0f : o.sunCorona[c]);
        U16(res->lowClouds[c], s_Clouds ? 0.0f : o.lowClouds[c]);       // awan volumetrik: sprite awan game tidak tampak
        U16(res->cloudBottom[c], o.cloudBottom[c]);
        F(res->water[c], o.water[c]);
    }
    F(res->sunSize, o.sunSize);
    if(s_Clouds) F(res->cloudAlpha, 0.0f);                              // gumpalan awan 160-190 m (RenderBottomFromHeight)
    F(res->spriteBrightness, o.spriteBrightness * 10.0f);
    I16(res->shadow, s_ShadowsReplaced ? 0.0f : o.shadow);             // bayangan dinamis Iris: tidak dobel
    I16(res->poleShadow, s_ShadowsReplaced ? 0.0f : o.poleShadow);
    I16(res->lightShadow, o.lightShadow);
    F(res->farClip, o.farClip);
    F(res->fogStart, o.fogStart);
    F(res->lightsOnGround, o.lightsOnGround * 10.0f);
    // shader asli: ambient benda = m_fAmbient*_Obj x 1.5, arah = m_fDirectionalLightMultiplier x 255/256 x 1.5
    F(res->ambBBR, o.ambient[0]); F(res->ambBBG, o.ambient[1]); F(res->ambBBB, o.ambient[2]);
    F(res->ambObjR, o.ambient[0] / 1.5f); F(res->ambObjG, o.ambient[1] / 1.5f); F(res->ambObjB, o.ambient[2] / 1.5f);
    float dirLuma = o.directional[0] * 0.2126f + o.directional[1] * 0.7152f + o.directional[2] * 0.0722f;
    F(res->dirMult, dirLuma / 1.5f * 256.0f / 255.0f);
    ApplyBrightness(res);
    // colorcycle netral: grading identitas; warna postfx abu-abu sama (faktor (|c|+1.5)x0.4 = 1)
    const GT::Quad id[3] = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 } };
    GT::Quad* q[3] = { &res->gradeR, &res->gradeG, &res->gradeB };
    for(int i = 0; i < 3; ++i)
    {
        F(q[i]->x, id[i].x); F(q[i]->y, id[i].y); F(q[i]->z, id[i].z); F(q[i]->w, id[i].w);
    }
    for(int k = 0; k < 4; ++k) { F(res->postFx1[k], 128.0f); F(res->postFx2[k], 128.0f); }

    if(main)
    {
        GT::SetBelowHorizonGrey(o.belowHorizon, wv);
        if(g_Timecyc.sunPosition) GT::SetSunVectors(w.sunDir, o.keyDir);
        s_Last = o;
        s_LastValid = true;
        LogHour(o, wv, (int)w.time[0]);
    }
}

// cahaya arah berwarna (game: abu-abu), sekali per frame sebelum dunia digambar
void OnLights()
{
    if(!s_LastValid) return;
    float lm = GT::CoronaLightsMult();
    float rgb[3] = { s_Last.directional[0] * lm, s_Last.directional[1] * lm, s_Last.directional[2] * lm };
    GT::SetDirectionalForFrame(rgb, s_LastWv);
}

} // namespace

const cfg::Section kSection = { "Timecyc", "Timecyc & colorcycle buatan dari WorldState (langit, matahari, ambient, kabut,\n"
                                "awan, air, bayangan game, corona). Nilai asli game hanya dipakai di interior, terowongan,\n"
                                "extra colour misi, dan vision FX (TIMECYC.md).", kKeys, IRIS_COUNTOF(kKeys) };

bool Init()
{
    s_Calls = s_Phys = s_Vanilla = 0; s_LoggedHour = -1; s_HourLogs = 0; s_LastValid = false;
    // kamera fisika: satu sumber nilai untuk shader Iris (iris_config.glsl memakai #ifndef)
    char v[24];
    snprintf(v, sizeof(v), "%.4f", g_Timecyc.evComp); shader::Define("PHYS_EV_COMP", v);
    snprintf(v, sizeof(v), "%d", g_Timecyc.tonemap);  shader::Define("PHYS_TONEMAP", v);
    bool ok = game::timecyc::Install(OnCalc, OnLights);
    Log("[timecyc] timecyc buatan %s: EV %+.1f, tonemap %d, kabut tepi %.2f", ok ? "aktif" : "TIDAK aktif",
        g_Timecyc.evComp, g_Timecyc.tonemap, g_Timecyc.edgeFog);
    return ok;
}

void SetUnderwaterReplaced(bool on) { s_Underwater = on; }
static float s_TestWeight = -1.0f;
void SetWeightForTest(float w) { s_TestWeight = w; }
float FogWeight() { if(s_TestWeight >= 0.0f) return s_TestWeight; return s_LastValid ? Clamp(1.0f - s_LastWv, 0.0f, 1.0f) : 0.0f; }

void SetGameShadowsReplaced(bool on) { s_ShadowsReplaced = on; }
void SetPhysicalSun(bool on)         { s_PhysSun = on; }
void SetVolumetricClouds(bool on) { s_Clouds = on; }

void LogSummary()
{
    Log("[timecyc] ringkasan: CalcColoursForPoint %ux, fisika %ux, asli %ux (interior/vision/WorldState belum siap)",
        s_Calls, s_Phys, s_Vanilla);
}

} // namespace iris::timecyc
