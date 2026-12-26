// wet.cpp - lihat wet.h
#include "feature/wet.h"
#include "core/frame.h"
#include "core/pass.h"
#include "core/shader.h"
#include "game/camera.h"
#include "game/events.h"
#include "game/lighting.h"
#include "game/water.h"
#include "game/zones.h"
#include "platform/gl.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <math.h>
#include <string.h>

namespace iris::wet {

namespace {

// ================================================================== thread render
struct Render { unsigned serial; GLuint ubo; ZonesUBO mirror; float attrib[2]; };
Render R;

void UploadZones(const pass::Context& c, void* user)
{
    if(!R.ubo || R.serial != c.contextSerial || !user) return;
    R.mirror = *(const ZonesUBO*)user;
    GLint prev = 0; gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prev);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, R.ubo);
    gl.glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(ZonesUBO), &R.mirror);
    gl.glBindBufferBase(GL_UNIFORM_BUFFER, UBO_BINDING, R.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prev);
}

// atribut konstan per entitas (tanpa Sync/penjaga state: dipanggil di antara draw game)
void ApplyAttrib(uint64_t v)
{
    const float x = (float)(v & 0xFFFFu) * (1.0f / 65535.0f), y = (v >> 16) & 1u ? 1.0f : 0.0f;
    gl.glVertexAttrib4f(ATTRIB, x, y, 0.0f, 1.0f);
    R.attrib[0] = x; R.attrib[1] = y;
}

// ================================================================== thread game
bool     s_Active, s_ZonesOn, s_AttrOn;
uint64_t s_Last = ~0ull;
unsigned s_Emits;
uint64_t s_Setups, s_Known;
ZonesUBO s_Slots[4]; uint32_t s_SlotIdx;
ZonesUBO s_LastZones;
bool     s_HaveLast;
int      s_Resend;                 // thread render -> game: UBO baru (konteks baru), zona dikirim ulang
float    s_LastPos[3];
int      s_NZones;
uint64_t s_ZoneUploads;

void Emit(uint64_t v)
{
    if(v == s_Last) return;
    if(pass::EmitRaw(ApplyAttrib, v)) { s_Last = v; ++s_Emits; }
}

void OnSetup(const void* e)
{
    ++s_Setups;
    const float o = game::lighting::SkyOpenness(e);
    if(o < 0.0f) { Emit(0); return; }
    ++s_Known;
    Emit((1ull << 16) | (uint64_t)lrintf(o * 65535.0f));
}
void OnRemove(const void*) { Emit(0); }

// di bawah permukaan air game (CWaterLevel) tidak ada genangan & tetes hujan: bidang air di dekat kamera = zona tertutup
int AddWater(const float p[3], game::zones::Zone* z, int n, int max)
{
    static water::Body b[320];
    const int m = game::water::Read(b, IRIS_COUNTOF(b));
    for(int k = 0; k < m && n < max; ++k)
    {
        const water::Body& w = b[k];
        if(w.missing) continue;
        const float dx = fmaxf(fmaxf(w.x0 - p[0], p[0] - w.x1), 0.0f), dy = fmaxf(fmaxf(w.y0 - p[1], p[1] - w.y1), 0.0f);
        if(dx * dx + dy * dy > kZoneRadius * kZoneRadius) continue;
        game::zones::Zone& o = z[n++];
        memset(&o, 0, sizeof(o));
        o.corner[0] = w.x0; o.corner[1] = w.y0; o.v1[0] = w.x1 - w.x0; o.v2[1] = w.y1 - w.y0;
        o.minZ = -1000.0f; o.maxZ = fminf(fminf(w.z[0], w.z[1]), fminf(w.z[2], w.z[3])) - 0.3f;
    }
    return n;
}

void OnScene(const game::events::Info& i, void*)
{
    if(i.sceneDepth != 1) return;
    s_Last = ~0ull;                                  // konteks GL bisa baru: atribut konstan kembali ke bawaan
    if(!s_ZonesOn || !i.sceneArg) return;
    game::camera::View v;
    if(!game::camera::Read(&v) || !v.valid) return;
    const float p[3] = { (float)v.pos[0], (float)v.pos[1], (float)v.pos[2] };
    if(__atomic_exchange_n(&s_Resend, 0, __ATOMIC_ACQ_REL)) s_HaveLast = false;
    const float dx = p[0] - s_LastPos[0], dy = p[1] - s_LastPos[1];
    if(s_HaveLast && dx * dx + dy * dy < 20.0f * 20.0f) return;       // zona statis: dikumpulkan ulang tiap 20 m
    game::zones::Zone z[kMaxZones];
    int n = game::zones::Near(p, kZoneRadius, game::zones::NORAIN | game::zones::TUNNEL, z, kMaxZones);
    n = AddWater(p, z, n, kMaxZones);
    ZonesUBO& u = s_Slots[s_SlotIdx++ & 3];
    memset(&u, 0, sizeof(u));
    u.info[0] = (float)n;
    for(int k = 0; k < n; ++k)
    {
        u.a[k][0] = z[k].corner[0]; u.a[k][1] = z[k].corner[1]; u.a[k][2] = z[k].v1[0]; u.a[k][3] = z[k].v1[1];
        u.b[k][0] = z[k].v2[0];     u.b[k][1] = z[k].v2[1];     u.b[k][2] = z[k].minZ;  u.b[k][3] = z[k].maxZ;
    }
    memcpy(s_LastPos, p, sizeof(s_LastPos));
    const bool same = s_HaveLast && !memcmp(&u, &s_LastZones, sizeof(u));
    s_HaveLast = true;
    s_NZones = n;
    if(same) return;
    s_LastZones = u;
    if(pass::Emit(UploadZones, &u, pass::KEEP_STATE)) ++s_ZoneUploads;
}

} // namespace

void RenderSync(bool newContext)
{
    if(!s_ZonesOn) return;
    const unsigned serial = pass::ContextSerial();
    if(R.ubo && R.serial == serial && !newContext) return;
    memset(&R, 0, sizeof(R));
    R.serial = serial;
    GLint prev = 0; gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prev);
    gl.glGenBuffers(1, &R.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, R.ubo);
    gl.glBufferData(GL_UNIFORM_BUFFER, sizeof(ZonesUBO), &R.mirror, GL_DYNAMIC_DRAW);    // 0 zona
    gl.glBindBufferBase(GL_UNIFORM_BUFFER, UBO_BINDING, R.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prev);
    __atomic_store_n(&s_Resend, 1, __ATOMIC_RELEASE);                // isi ulang di adegan berikut
    Log("[basah] UBO CoreZones (binding %d) siap untuk konteks #%u", UBO_BINDING, serial);
}

bool Init()
{
    s_Active = s_ZonesOn = s_AttrOn = false;
    s_AttrOn = game::lighting::Install(game::lighting::Sink{ OnSetup, OnRemove });
    s_ZonesOn = game::zones::Init() && game::camera::Init();
    if(!s_AttrOn && !s_ZonesOn) { Log("[basah] cahaya tabrakan entitas & zona cull tidak ada -> keterbukaan dari prelight saja"); return false; }
    s_Active = true;
    frame::On(game::events::SCENE_BEFORE, OnScene);
    game::water::Init();                             // tanpa data air: hanya zona cull
    if(s_ZonesOn)
    {
        pass::AddSync(RenderSync);
        shader::SetBinding(shader::BLOCK_ZONES, UBO_BINDING);
    }
    Log("[basah] keterbukaan ke hujan: ped/kendaraan/objek %s, zona tanpa hujan & terowongan %s (maks %d dalam %.0f m)",
        s_AttrOn ? "dari cahaya tabrakan game (atribut 8)" : "TIDAK (selalu terbuka)", s_ZonesOn ? "ya" : "tidak", kMaxZones, kZoneRadius);
    return true;
}

void LogSummary()
{
    if(!s_Active) return;
    Log("[basah] %llu entitas digambar dengan cahaya tabrakan (%llu diketahui), %u perubahan atribut | zona: %d dekat kamera, "
        "%llu kali diunggah", (unsigned long long)s_Setups, (unsigned long long)s_Known, s_Emits, s_NZones,
        (unsigned long long)s_ZoneUploads);
}

void GetTestInfo(TestInfo* out)
{
    memset(out, 0, sizeof(*out));
    out->ubo = R.ubo; out->mirror = R.mirror; out->lastAttrib[0] = R.attrib[0]; out->lastAttrib[1] = R.attrib[1];
    out->emits = s_Emits; out->zones = s_NZones;
}

void ResetForTest()
{
    memset(&R, 0, sizeof(R));
    s_Active = s_ZonesOn = s_AttrOn = false;
    s_Last = ~0ull; s_Emits = 0; s_Setups = s_Known = 0;
    s_SlotIdx = 0; s_HaveLast = false; s_Resend = 0; memset(s_LastPos, 0, sizeof(s_LastPos)); s_NZones = 0; s_ZoneUploads = 0;
    memset(&s_LastZones, 0, sizeof(s_LastZones));
}

} // namespace iris::wet
