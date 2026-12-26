// lights.cpp - lihat lights.h
#include "dx/lights.h"
#include "core/frame.h"
#include "core/pass.h"
#include "core/shader.h"
#include "dx/world.h"
#include "game/camera.h"
#include "game/clock.h"
#include "game/entity.h"
#include "game/lights.h"
#include "game/ground.h"
#include "game/renderer.h"
#include "game/searchlight.h"
#include "game/traffic.h"
#include "game/vehicle.h"
#include "platform/gl.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace iris::dx {

using namespace iris::light;
LightSettings g_Lights;

static const cfg::Key kKeys[] =
{
    cfg::Bool("Enabled", &g_Lights.enabled, true, cfg::RESTART, "Cahaya lampu",
              "lampu jalan, rumah, api, ledakan, dan kendaraan menerangi dunia. 0 = lampu hanya titik cahaya seperti game asli"),
    cfg::Int("MaxLights", &g_Lights.maxLights, 24, 4, kMaxLights, cfg::LIVE, "Lampu per frame", "yang paling terang di sekitar kamera didahulukan"),
    cfg::Float("MaxDistance", &g_Lights.maxDistance, 90.0f, 30.0f, 150.0f, 5.0f, cfg::LIVE, "Jarak lampu (m)", "lampu lebih jauh dari ini tidak menerangi"),
    cfg::Float("Strength", &g_Lights.strength, 1.0f, 0.0f, 4.0f, 0.1f, cfg::LIVE, "Terang lampu", "pengali semua lampu"),
    cfg::Bool("Headlights", &g_Lights.headlights, true, cfg::RESTART, "Lampu depan kendaraan", "menyorot jalan & dinding, menggantikan gambar cahaya di aspal"),
    cfg::Float("HeadlightCd", &g_Lights.headlightCd, 11000.0f, 1000.0f, 60000.0f, 500.0f, cfg::LIVE, "Kekuatan lampu depan", "candela per lampu"),
    cfg::Bool("RearLights", &g_Lights.rearLights, true, cfg::RESTART, "Lampu belakang & rem", "pendar merah di belakang kendaraan"),
    cfg::Bool("ReverseLights", &g_Lights.reverseLights, true, cfg::RESTART, "Lampu mundur", "lampu putih saat mobil mundur (tidak ada di game asli)"),
    cfg::Bool("TrafficLights", &g_Lights.trafficLights, true, cfg::RESTART, "Lampu lalu lintas", "warna lampu merah / kuning / hijau jatuh ke jalan"),
    cfg::Bool("Searchlights", &g_Lights.searchlights, true, cfg::RESTART, "Sorot heli & menara", "sorot helikopter polisi dan lampu sorot misi"),
    cfg::Bool("Photocell", &g_Lights.photocell, true, cfg::RESTART, "Lampu kota menurut gelap",
              "lampu jalan & jendela menyala saat langit mulai gelap, bukan tepat jam 20:00"),
};
const cfg::Section kLightsSection = { "Lights", "Lampu yang benar-benar menerangi dunia (terlihat kuat malam hari).", kKeys, IRIS_COUNTOF(kKeys) };

namespace {

constexpr float kEdgeLux = 2.0f;               // cahaya di batas jangkauan lampu game
const float kGameIn = 0.8660254f, kGameOut = 0.5f;      // sorot jenis 1 game: 30 / 60 derajat

bool  s_Active, s_HeadOn, s_RearOn, s_RevOn, s_SLOn, s_TrafficOn;
volatile float s_Photocell = 0.0f;             // dibaca kode game (sel foto)

// ================================================================== thread render
struct Render { unsigned serial; GLuint ubo; };
Render R;
UBO      s_Slots[8]; uint32_t s_SlotIdx;

void UploadPass(const pass::Context& c, void* user)
{
    if(!R.ubo || R.serial != c.contextSerial) return;
    GLint prev = 0; gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prev);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, R.ubo);
    gl.glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(UBO), user);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prev);
}

// ================================================================== thread game: sumber
int ClassOf(int src, const void* owner)
{
    namespace S = game::lights;
    switch(src)
    {
    case S::SRC_ENTITY_2DFX:      return LAMP;
    case S::SRC_ENTITY_PRERENDER: return PROJECTILE;
    case S::SRC_FIRE:             return FIRE;
    case S::SRC_EXPLOSION:        return EXPLOSION;
    case S::SRC_WEAPON:
    case S::SRC_PLANE_GUN:        return MUZZLE;
    case S::SRC_VEHICLE_LIGHTS:
    case S::SRC_AUTOMOBILE:
    case S::SRC_BIKE:             return VEHICLE;
    case S::SRC_TRAFFIC:          return TRAFFIC;
    case S::SRC_SCRIPT:           return SCRIPT;
    default:                      return owner ? LAMP : OTHER;   // mod lain membelokkan ProcessLightsForEntity: pemilik 2dfx
    }
}

// slot daftar game -> keterangan dari panggilan AddLight (posisi sama = isi slot belum diganti)
struct Tag { float pos[3]; int cls; const void* owner; float size, height; uint8_t vehRep; float rgb[3]; };   // vehRep: 1 depan, 2 rem, 3 lalu lintas
Tag s_Tag[32];
// lampu yang ditolak AddLight game tapi masih dalam MaxLightDistance (frame ini)
struct Extra { float pos[3], dir[3], range, rgb[3]; uint8_t type; int cls; const void* owner; float size, height; };
Extra    s_Extra[256]; int s_NExtra; uint32_t s_ExtraFrame = 0xFFFFFFFFu;
// lampu kendaraan & kepala lampu lalu lintas frame ini
enum { VL_HEAD = 0, VL_TRAIN = 1, VL_REAR = 2, VL_REVERSE = 3, VL_TRAFFIC = 4 };
struct Lamp { float pos[3], dir[3]; const void* veh; int kind; float cd, kelvin, rgb[3]; };
Lamp     s_Lamp[96]; int s_NLamp; uint32_t s_LampFrame = 0xFFFFFFFFu;
float    s_CamPos[3];                     // kamera adegan terakhir (untuk lampu yang ditolak game)
uint64_t s_ClassCount[CLASS_COUNT], s_Frames, s_SumLights, s_SumTiles, s_MaxSeen;

// tinggi lampu 2dfx di atas tanah (m), 0 = tidak diketahui. Tanah dari model tabrakan game di bawah lampu itu; kalau belum dimuat,
// dasar modelnya sendiri. Lampu diam, jadi diingat per tempat.
float LampHeight(const void* e, const float p[3])
{
    struct Entry { float x, y, z, h; };
    static Entry s_Cache[256];
    const uint32_t k = ((uint32_t)(int32_t)lrintf(p[0] * 4.0f) * 73856093u ^ (uint32_t)(int32_t)lrintf(p[1] * 4.0f) * 19349663u) >> 7 & 255u;
    Entry& c = s_Cache[k];
    if(fabsf(c.x - p[0]) + fabsf(c.y - p[1]) + fabsf(c.z - p[2]) < 0.2f && c.h > 0.0f) return c.h;
    float gz = 0.0f, h = 0.0f, mn[3], mx[3], q[3];
    if(game::ground::Below(p[0], p[1], p[2] - 0.4f, &gz)) h = p[2] - gz;
    else if(game::entity::BoundBox(game::entity::ModelIndex(e), mn, mx) && mn[2] > -200.0f && mn[2] < 200.0f)
    {
        game::renderer::Pos(e, q);
        h = p[2] - (q[2] + mn[2]);
    }
    h = h > 0.0f && h < 500.0f ? h : 0.0f;
    c = { p[0], p[1], p[2], h };
    return h;
}

Lamp* AddLamp(const void* veh, const float P[3], int kind)
{
    uint32_t fc = game::clock::Frame();
    if(fc != s_LampFrame) { s_LampFrame = fc; s_NLamp = 0; }
    for(int i = 0; i < s_NLamp; ++i)
        if(s_Lamp[i].veh == veh && s_Lamp[i].kind == kind &&
           fabsf(s_Lamp[i].pos[0] - P[0]) + fabsf(s_Lamp[i].pos[1] - P[1]) + fabsf(s_Lamp[i].pos[2] - P[2]) < 0.05f) return nullptr;
    if(s_NLamp >= (int)IRIS_COUNTOF(s_Lamp)) return nullptr;
    Lamp& l = s_Lamp[s_NLamp++];
    memset(&l, 0, sizeof(l));
    memcpy(l.pos, P, 12); l.veh = veh; l.kind = kind;
    return &l;
}

bool OnVehicleLamp(const game::vehicle::Lamp& v)
{
    namespace V = game::vehicle;
    const bool want = (v.kind == V::HEAD || v.kind == V::TRAIN) ? s_HeadOn : v.kind == V::REAR ? s_RearOn : s_RevOn;
    if(!want) return false;
    const int kind = v.kind == V::HEAD ? VL_HEAD : v.kind == V::TRAIN ? VL_TRAIN : v.kind == V::REAR ? VL_REAR : VL_REVERSE;
    Lamp* l = AddLamp(v.veh, v.pos, kind);
    if(!l) return true;                                       // lampu kembar di titik sama: sudah tercatat
    memcpy(l->dir, v.dir, 12);
    l->rgb[0] = l->rgb[1] = l->rgb[2] = 1.0f;
    switch(kind)
    {
    case VL_HEAD:  l->cd = g_Lights.headlightCd; l->kelvin = 4300.0f; break;
    case VL_TRAIN: l->cd = g_Lights.headlightCd * 6.0f; l->kelvin = 4300.0f; break;
    case VL_REAR:
        l->cd = (v.brake ? 90.0f : 18.0f) / (v.twin ? 2.0f : 1.0f);
        l->rgb[0] = 1.0f; l->rgb[1] = 0.10f; l->rgb[2] = 0.05f;
        break;
    default: l->cd = 160.0f; l->kelvin = 3600.0f; break;
    }
    return true;
}

// kepala lampu lalu lintas yang menyala (status dari game) -> sorot mendatar
int RecordTrafficHeads(const void* ent)
{
    const int state = game::traffic::CarLight(ent);
    if(state < game::traffic::GREEN || state > game::traffic::RED) return 0;
    static const float kCol[3][3] = { { 0.15f, 1.0f, 0.55f }, { 1.0f, 0.62f, 0.10f }, { 1.0f, 0.12f, 0.06f } };   // hijau, kuning, merah
    game::traffic::Head h[16];
    int n = game::traffic::Heads(ent, state, h, 16), k = 0;
    for(int i = 0; i < n; ++i)
    {
        Lamp* l = AddLamp(ent, h[i].pos, VL_TRAFFIC);
        if(!l) continue;
        memcpy(l->dir, h[i].dir, 12);
        l->cd = 320.0f;
        memcpy(l->rgb, kCol[state], 12);
        ++k;
    }
    return k;
}

void OnAddLight(const game::lights::Light& g, void*)
{
    if(!s_Active) return;
    if(g.traffic && g.type == 0 && s_TrafficOn)
    {
        // lampu lalu lintas: daftar game tetap diisi (logika game), cahayanya dari kepala lampu
        const int heads = RecordTrafficHeads(g.traffic);
        if(g.slot >= 0)
        {
            Tag& t = s_Tag[g.slot];
            memset(&t, 0, sizeof(t));
            memcpy(t.pos, g.pos, 12); memcpy(t.rgb, g.rgb, 12);
            t.cls = TRAFFIC; t.owner = g.traffic; t.vehRep = heads > 0 ? 3 : 0;
        }
        return;
    }
    const float size = g.corona > 0.0f ? RadiusFromCorona(g.corona, 0.12f) : 0.0f;
    const int cls = ClassOf(g.source, g.owner);
    const float height = cls == LAMP && g.owner ? LampHeight(g.owner, g.pos) : 0.0f;
    int heads = 0, rears = 0;
    if(g.vehicle) game::vehicle::Current(nullptr, &heads, &rears);
    if(g.slot >= 0)
    {
        Tag& t = s_Tag[g.slot];
        memcpy(t.pos, g.pos, 12); memcpy(t.rgb, g.rgb, 12);
        t.cls = cls; t.owner = g.owner; t.size = size; t.height = height;
        t.vehRep = 0;
        // lampu arah dari DoVehicleLights: sorot pusat mobil diganti lampu depannya, lampu rem merah diganti lampu belakangnya
        if(g.vehicle) { t.vehRep = g.vehicleFront ? (heads > 0 ? 1 : 0) : (rears > 0 ? 2 : 0); t.owner = g.vehicle; }
        return;
    }
    // ditolak game: simpan kalau sumber cahaya sungguhan dalam MaxDistance
    if((g.type != 0 && g.type != 1) || !(g.range > 0.0f) || !(g.rgb[0] > 0.0f || g.rgb[1] > 0.0f || g.rgb[2] > 0.0f)) return;
    if(g.vehicle && (g.vehicleFront ? heads > 0 : rears > 0)) return;
    const float d[3] = { g.pos[0] - s_CamPos[0], g.pos[1] - s_CamPos[1], g.pos[2] - s_CamPos[2] };
    if(d[0] * d[0] + d[1] * d[1] + d[2] * d[2] >= g_Lights.maxDistance * g_Lights.maxDistance) return;
    const uint32_t fc = game::clock::Frame();
    if(fc != s_ExtraFrame) { s_ExtraFrame = fc; s_NExtra = 0; }
    if(s_NExtra >= (int)IRIS_COUNTOF(s_Extra)) return;
    Extra& e = s_Extra[s_NExtra++];
    memcpy(e.pos, g.pos, 12); memcpy(e.dir, g.dir, 12); memcpy(e.rgb, g.rgb, 12);
    e.range = g.range; e.type = (uint8_t)g.type; e.cls = cls; e.owner = g.vehicle ? g.vehicle : g.owner; e.size = size; e.height = height;
}

void OnProcess(const game::events::Info&, void*) { s_Photocell = GetWorld().lamps; }

// ================================================================== thread game: per adegan
bool MakeGameLight(int type, const float pos[3], const float dir[3], float range, const float rgb[3], int cls, float size, float height, const void* owner,
                   int src, const Params& P, const float cam[3], light::Light& out)
{
    Input in; memset(&in, 0, sizeof(in));
    memcpy(in.pos, pos, 12); in.range = range; memcpy(in.rgb, rgb, 12);
    in.cls = cls; in.size = size; in.ignore = owner; in.src = src;
    if(type == 1)
    {
        if(!(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2] > 1e-6f)) return false;
        in.kind = CONE; memcpy(in.dir, dir, 12); in.cosIn = kGameIn; in.cosOut = kGameOut;
    }
    else if(cls == LAMP) { float soft; in.cd = LampCandela(range, height, rgb, &in.maxCut, &soft); in.size = fmaxf(size, soft); }   // terang menurut tingginya
    if(!light::Make(in, P, cam, out)) return false;
    ++s_ClassCount[out.cls];
    return true;
}

int32_t s_SLId[12]; int s_NSL;

// sorot dari sumber ke sasaran; radius100 = jari-jari berkas game di 100 m
void GatherSearchlights(light::Light* L, int& m, const Params& P, const float cam[3])
{
    s_NSL = 0;
    if(!s_SLOn || !game::searchlight::Any()) return;
    game::searchlight::Light sl[12];
    const int n = game::searchlight::Gather(sl, 12);
    for(int i = 0; i < n && m < kMaxCand && s_NSL < 12; ++i)
    {
        const game::searchlight::Light& s = sl[i];
        float d[3] = { s.tgt[0] - s.src[0], s.tgt[1] - s.src[1], s.tgt[2] - s.src[2] };
        const float dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        const float tc[3] = { s.tgt[0] - cam[0], s.tgt[1] - cam[1], s.tgt[2] - cam[2] };
        if(!(dist > 0.1f) || !(s.radius100 > 0.0f) || tc[0] * tc[0] + tc[1] * tc[1] + tc[2] * tc[2] > g_Lights.maxDistance * g_Lights.maxDistance) continue;
        Input in; memset(&in, 0, sizeof(in));
        memcpy(in.pos, s.src, 12);
        for(int c = 0; c < 3; ++c) { in.dir[c] = d[c] / dist; in.rgb[c] = 1.0f; }
        const float ang = atanf(s.radius100 / 100.0f);
        in.kind = CONE; in.cosOut = cosf(ang * 1.15f); in.cosIn = cosf(ang * 0.75f);
        // terang tetap di sasaran (lux), berapa pun jauhnya heli
        in.cd = (s.heli ? 60.0f * fminf(s.bright, 1.0f) : 40.0f) * dist * dist;
        in.kelvin = 6000.0f; in.cls = s.heli ? VEHICLE : SCRIPT; in.ignore = s.ignore; in.range = dist * 1.2f + 8.0f; in.src = -2 - s_NSL; in.boost = true;
        if(!light::Make(in, P, cam, L[m])) continue;
        L[m].cut = fminf(dist * 1.2f + 8.0f, 300.0f);
        s_SLId[s_NSL++] = s.id; ++s_ClassCount[L[m].cls]; ++m;
    }
}

bool s_WasOn;
void EmitOff()
{
    game::lights::SetHandled(0);
    if(!s_WasOn) return;
    UBO& u = s_Slots[s_SlotIdx++ & 7];
    memset(&u, 0, sizeof(u));
    pass::Emit(UploadPass, &u, pass::KEEP_STATE);
    s_WasOn = false;
}

void OnScene(const game::events::Info& info, void*)
{
    if(info.sceneDepth != 1) return;
    const World& e = GetWorld();
    game::camera::View v;
    if(!info.sceneArg || !e.active || !game::camera::Read(&v) || !v.valid) { EmitOff(); return; }
    ViewInfo vi;
    for(int i = 0; i < 3; ++i) { vi.pos[i] = (float)v.pos[i]; vi.right[i] = (float)v.sr[i]; vi.up[i] = (float)v.up[i]; vi.at[i] = (float)v.at[i]; }
    vi.tanX = v.vw[0]; vi.tanY = v.vw[1]; vi.nearZ = v.nearZ;
    memcpy(s_CamPos, vi.pos, 12);
    const uint32_t fc = game::clock::Frame();
    const bool lamps = s_LampFrame == fc && s_NLamp > 0;
    const int n = game::lights::RegisteredCount();

    Params P;
    P.edgeLux = kEdgeLux; P.lux = e.pre * g_Lights.strength;
    static const float kMult[CLASS_COUNT] = { 1.0f, 5.0f, 20.0f, 25.0f, 3.0f, 1.0f, 3.0f, 2.5f, 2.5f };     // ledakan & kilatan sangat terang sesaat
    memcpy(P.mult, kMult, sizeof(kMult));

    static light::Light L[kMaxCand]; int m = 0;
    uint32_t replaced = 0;                                    // lampu game yang diganti lampu kendaraan / lalu lintas
    for(int i = 0; i < n && i < 32; ++i)
    {
        game::lights::Light g;
        if(!game::lights::Registered(i, &g)) continue;
        const Tag& t = s_Tag[i];
        const bool tagged = !memcmp(t.pos, g.pos, 12);
        if((g.type == 1 || t.vehRep == 3) && lamps && tagged && t.vehRep) { replaced |= 1u << i; continue; }
        if(g.type != 0 && g.type != 1) continue;                 // anti-cahaya & kabut saja: bukan sumber cahaya
        // warna sebelum pudar jarak game: lampu tidak meredup di batas jarak game
        if(MakeGameLight(g.type, g.pos, g.dir, g.range, tagged ? t.rgb : g.rgb, tagged ? t.cls : OTHER, tagged ? t.size : 0.0f,
                         tagged ? t.height : 0.0f, tagged ? t.owner : nullptr, i, P, vi.pos, L[m])) ++m;
    }
    if(s_ExtraFrame == fc)
        for(int k = 0; k < s_NExtra && m < kMaxCand; ++k)
        {
            const Extra& x = s_Extra[k];
            if(MakeGameLight(x.type, x.pos, x.dir, x.range, x.rgb, x.cls, x.size, x.height, x.owner, -1, P, vi.pos, L[m])) ++m;
        }
    if(lamps)
    {
        const void* player = game::vehicle::PlayerVehicle();
        for(int i = 0; i < s_NLamp && m < kMaxCand; ++i)
        {
            const Lamp& h = s_Lamp[i];
            Input in; memset(&in, 0, sizeof(in));
            memcpy(in.pos, h.pos, 12); memcpy(in.rgb, h.rgb, 12); memcpy(in.dir, h.dir, 12);
            in.range = 2.0f; in.cls = h.kind == VL_TRAFFIC ? TRAFFIC : VEHICLE; in.ignore = h.veh; in.src = -1;
            in.size = h.kind == VL_REAR ? 0.35f : 0.12f; in.cd = h.cd; in.kelvin = h.kelvin;
            in.kind = h.kind == VL_HEAD || h.kind == VL_TRAIN ? HEADLIGHT : CONE;
            in.cosIn = h.kind == VL_TRAFFIC ? 0.94f : 0.80f; in.cosOut = h.kind == VL_TRAFFIC ? 0.60f : h.kind == VL_REAR ? 0.05f : 0.35f;
            in.boost = player && h.veh == player;
            if(light::Make(in, P, vi.pos, L[m])) { ++s_ClassCount[L[m].cls]; ++m; }
        }
    }
    GatherSearchlights(L, m, P, vi.pos);
    {   // seberapa kota tempat ini (lampu 2dfx dalam 80 m) & lampu depan pemain: cahaya langit malam & eksposur mata (dx/world)
        int near = 0; bool head = false;
        for(int i = 0; i < m; ++i)
        {
            const float d[3] = { L[i].pos[0] - vi.pos[0], L[i].pos[1] - vi.pos[1], L[i].pos[2] - vi.pos[2] };
            if(L[i].cls == LAMP && d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < 80.0f * 80.0f) ++near;
        }
        const void* player = lamps ? game::vehicle::PlayerVehicle() : nullptr;
        for(int i = 0; player && i < s_NLamp && !head; ++i) head = s_Lamp[i].veh == player && s_Lamp[i].kind == VL_HEAD;
        WorldFeedLamps(near, head);
    }
    {   // batas jarak & lampu yang jangkauannya di belakang kamera
        int k = 0;
        for(int i = 0; i < m; ++i)
        {
            const float d[3] = { L[i].pos[0] - vi.pos[0], L[i].pos[1] - vi.pos[1], L[i].pos[2] - vi.pos[2] };
            if(L[i].src > -2 && d[0] * d[0] + d[1] * d[1] + d[2] * d[2] >= g_Lights.maxDistance * g_Lights.maxDistance) continue;
            if(d[0] * vi.at[0] + d[1] * vi.at[1] + d[2] * vi.at[2] < -L[i].cut) continue;
            if(k != i) L[k] = L[i];
            ++k;
        }
        m = k;
    }
    m = Select(L, m, g_Lights.maxLights);
    {   // sorot besar terpilih: genangan tekstur game-nya dilewati
        int32_t kept[12]; int nk = 0;
        for(int j = 0; j < m; ++j) { const int k = -2 - L[j].src; if(L[j].src <= -2 && k < s_NSL && nk < 12) kept[nk++] = s_SLId[k]; }
        game::searchlight::KeepGroundOff(kept, nk);
    }
    if(m <= 0) { EmitOff(); game::lights::SetHandled(replaced); return; }

    UBO& u = s_Slots[s_SlotIdx++ & 7];
    Pack(L, m, vi, P.lux, u);
    uint32_t handled = replaced;
    for(int i = 0; i < m; ++i) if(L[i].src >= 0) handled |= 1u << L[i].src;
    game::lights::SetHandled(handled);
    pass::Emit(UploadPass, &u, pass::KEEP_STATE);
    s_WasOn = true;
    ++s_Frames; s_SumLights += (uint64_t)m;
    for(uint32_t q : u.mask) s_SumTiles += (uint64_t)__builtin_popcount(q);
    if((uint64_t)m > s_MaxSeen) s_MaxSeen = (uint64_t)m;
}

} // namespace

void LightsRenderSync(bool newContext)
{
    const unsigned serial = pass::ContextSerial();
    if(R.ubo && R.serial == serial && !newContext) return;
    static const UBO zero = {};
    R.serial = serial;
    GLint prev = 0; gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prev);
    gl.glGenBuffers(1, &R.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, R.ubo);
    gl.glBufferData(GL_UNIFORM_BUFFER, sizeof(UBO), &zero, GL_DYNAMIC_DRAW);
    gl.glBindBufferBase(GL_UNIFORM_BUFFER, LIGHTS_BINDING, R.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prev);
}

bool LightsInit()
{
    s_Active = false;
    if(g_Lights.photocell && game::lights::InstallPhotocell(&s_Photocell)) frame::On(game::events::PROCESS_AFTER, OnProcess);
    if(!g_Lights.enabled) { Log("[lampu] nonaktif ([Lights] Enabled=0)"); return false; }
    if(!game::camera::Init() || !game::lights::Install(OnAddLight, nullptr)) { Log("[lampu] hook CPointLights::AddLight gagal -> nonaktif"); return false; }
    game::lights::InstallShading();
    game::lights::InstallEntityLights();
    game::traffic::Init();
    game::ground::Init();
    const bool vehOk = game::vehicle::Install(game::vehicle::Handlers{ OnVehicleLamp }, g_Lights.headlights, g_Lights.rearLights || g_Lights.reverseLights);
    s_HeadOn = vehOk && g_Lights.headlights && game::vehicle::HaveHead();
    s_RearOn = vehOk && g_Lights.rearLights && game::vehicle::HaveRear();
    s_RevOn  = vehOk && g_Lights.reverseLights && game::vehicle::HaveRear();
    s_SLOn = g_Lights.searchlights && game::searchlight::Install();
    s_TrafficOn = g_Lights.trafficLights && game::traffic::InstallDisplayHooks([] { return s_TrafficOn; });
    s_Active = true;
    pass::AddSync(LightsRenderSync);
    shader::SetBinding(shader::BLOCK_LIGHTS, LIGHTS_BINDING);
    frame::On(game::events::SCENE_BEFORE, OnScene);
    Log("[lampu] aktif: maks %d lampu sampai %.0f m | depan %s, belakang %s, mundur %s, lalu lintas %s, sorot %s, sel foto %s", g_Lights.maxLights,
        g_Lights.maxDistance, s_HeadOn ? "ya" : "tidak", s_RearOn ? "ya" : "tidak", s_RevOn ? "ya" : "tidak", s_TrafficOn ? "ya" : "tidak",
        s_SLOn ? "ya" : "tidak", g_Lights.photocell ? "ya" : "tidak");
    return true;
}

void LightsLogSummary()
{
    if(!s_Active || !s_Frames) return;
    char c[400]; int o = 0; c[0] = 0;
    for(int k = 0; k < CLASS_COUNT; ++k)
        if(s_ClassCount[k] && o < (int)sizeof(c) - 40) o += snprintf(c + o, sizeof(c) - (size_t)o, "%s%s %llu", o ? ", " : "", ClassName(k), (unsigned long long)s_ClassCount[k]);
    const double f = (double)s_Frames;
    Log("[lampu] %llu frame: rata-rata %.1f lampu (maks %llu), %.1f lampu per petak layar | %s", (unsigned long long)s_Frames, (double)s_SumLights / f,
        (unsigned long long)s_MaxSeen, (double)s_SumTiles / f / (kTilesX * kTilesY), o ? c : "-");
}

} // namespace iris::dx
