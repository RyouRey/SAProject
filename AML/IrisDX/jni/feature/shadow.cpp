// shadow.cpp - lihat shadow.h
#include "feature/shadow.h"
#include "core/caster.h"
#include "core/frame.h"
#include "core/gpuprof.h"
#include "core/pass.h"
#include "core/shader.h"
#include "dx/env.h"
#include "game/camera.h"
#include "game/entity.h"
#include "game/rtshadow.h"
#include "game/scene.h"
#include "platform/gl.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

namespace iris::shadow {

Settings g_Shadow;

static const cfg::Key kKeys[] =
{
    cfg::Bool("Enabled", &g_Shadow.enabled, true, cfg::RESTART, "Bayangan dinamis",
              "bayangan matahari & bulan untuk bangunan, pohon, orang, kendaraan. 0 = tanpa bayangan (bayangan asli game kembali)"),
    cfg::Int("Resolution", &g_Shadow.resolution, 2048, 512, 4096, cfg::RESTART, "Resolusi peta",
             "ketajaman bayangan (1024 lebih ringan, 4096 lebih tajam)"),
    cfg::Float("Near", &g_Shadow.nearRadius, 12.0f, 5.0f, 60.0f, 1.0f, cfg::LIVE, "Jangkauan bayangan tajam",
               "setengah sisi daerah bayangan paling tajam di sekitar kamera (m)"),
    cfg::Float("Ratio", &g_Shadow.ratio, 2.8f, 1.5f, 8.0f, 0.1f, cfg::LIVE, "Kelipatan jangkauan",
               "dua daerah berikutnya = sebelumnya x nilai ini (12 -> 34 -> 94 m). SA_DOX: 10, 25, 60 m"),
    cfg::Int("Cascades", &g_Shadow.cascades, 3, 1, kMaxCascades, cfg::RESTART, "Jumlah tingkat",
             "1 = dekat saja (paling ringan), 3 = sampai jauh"),
    cfg::Bool("Stagger", &g_Shadow.stagger, true, cfg::LIVE, "Bayangan jauh bergiliran",
              "1 = daerah jauh digambar bergiliran (tengah tiap 2 frame, jauh tiap 4), jauh lebih ringan"),
    cfg::Bool("Moon", &g_Shadow.moon, true, cfg::LIVE, "Bayangan bulan", "bayangan bulan di malam hari. 0 = malam lebih ringan"),
    cfg::Bool("Offscreen", &g_Shadow.offscreen, true, cfg::LIVE, "Benda di luar layar berbayang",
              "bangunan & objek di samping / belakang kamera ikut memberi bayangan"),
    cfg::Int("MaxCasters", &g_Shadow.maxCasters, 600, 100, 2000, cfg::LIVE, "Batas benda per cascade",
             "batas entitas yang digambar ulang per cascade (turunkan kalau FPS turun)"),
    cfg::Bool("Soft", &g_Shadow.soft, true, cfg::RESTART, "Tepi halus", "tepi bayangan dekat dihaluskan (4 sampel, 0 = 1 sampel seperti SA_DOX)"),
    cfg::Float("Strength", &g_Shadow.strength, 1.0f, 0.0f, 1.5f, 0.05f, cfg::LIVE, "Kekuatan bayangan", "0 = tak terlihat, 1 = penuh"),
};
const cfg::Section kSection = { "Shadows", "Bayangan matahari & bulan: peta kedalaman tiga tingkat di sekitar kamera.",
                                kKeys, IRIS_COUNTOF(kKeys) };

constexpr float kDepthRange = 400.0f;      // setengah rentang kedalaman (m): penghalang setinggi ini masih tercatat

Layout CurrentLayout()
{
    Layout l;
    l.cascades = g_Shadow.cascades < 1 ? 1 : g_Shadow.cascades > kMaxCascades ? kMaxCascades : g_Shadow.cascades;
    l.radius = g_Shadow.nearRadius * 2.5f; l.nearRadius = g_Shadow.nearRadius; l.ratio = g_Shadow.ratio; l.depthRange = kDepthRange;
    return l;
}

namespace {

// ================================================================== thread render
// Tiap cascade = tekstur kedalaman 2D sendiri (unit 13/14/15), selalu di-clear PENUH saat digambar.
struct Render
{
    unsigned  serial;                 // konteks tempat UBO, dummy & peta dibuat
    GLuint    ubo, dummy;
    GLuint    tex[kMaxCascades], fbo[kMaxCascades];
    int       res, n, cfgRes, cfgN;
    bool      mapsFailed;
    // state game yang diubah pass (dikembalikan di akhir)
    GLint     fbo0, vp[4];
    GLboolean scissor, depthMask, polyFill;
    GLfloat   polyFactor, polyUnits;
    bool      recv;                   // UBO berisi data terima (render utama memakai peta)
    UBO       mirror;                 // salinan isi UBO (uji, ringkasan)
};
Render R;

struct Slot      { UBO u; float lightVP[16]; int layer; };
struct FrameSlot { bool maps; };
Slot      s_Slots[32];     uint32_t s_SlotIdx;
FrameSlot s_FSlots[8];     uint32_t s_FIdx;
int       s_NeedFull;      // thread render -> game: peta baru dibuat (semua cascade harus digambar ulang)
int       s_EffRes;        // thread render -> game: sisi cascade sebenarnya (snap texel)
bool      s_Wanted;        // peta bayangan dipakai (Init berhasil, [Shadows] Enabled=1)

int  s_Prof = -1;               // segmen [GPU] peta cascade
bool s_ProfOpen;
bool s_Abl;                     // [Debug] GpuTimer=2: frame ini tanpa bayangan matahari/bulan di shader

void UboWrite(const void* data, int off, int size)
{
    if(data != (const char*)&R.mirror + off) memcpy((char*)&R.mirror + off, data, (size_t)size);
    UBO lay;
    if(s_Abl) { lay = R.mirror; lay.params[1] = 0.0f; data = &lay; off = 0; size = (int)sizeof(UBO); }   // GPU berlapis, mirror utuh
    GLint prev = 0; gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prev);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, R.ubo);
    gl.glBufferSubData(GL_UNIFORM_BUFFER, off, size, data);
    gl.glBindBufferBase(GL_UNIFORM_BUFFER, UBO_BINDING, R.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prev);
}

// [Debug] GpuTimer=2 (thread render, satu frame): render utama tidak menerima bayangan; false kalau tidak dipakai
bool Ablate(bool on)
{
    if(on && (!R.ubo || !R.recv || R.mirror.params[1] < 0.5f)) return false;
    if(s_Abl == on) return true;
    s_Abl = on;
    if(R.ubo) UboWrite(&R.mirror, 0, (int)sizeof(UBO));
    return true;
}

void BindMapUnit(int k, GLuint tex)
{
    GLint act = 0; gl.glGetIntegerv(GL_ACTIVE_TEXTURE, &act);
    gl.glActiveTexture(GL_TEXTURE0 + MAP_UNIT0 + k);
    gl.glBindTexture(GL_TEXTURE_2D, tex);
    gl.glActiveTexture((GLenum)act);
}

GLuint MakeDepthTex(int res)
{
    GLuint t = 0;
    gl.glGenTextures(1, &t);
    gl.glBindTexture(GL_TEXTURE_2D, t);
    gl.glTexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT24, res, res);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    return t;
}

// FBO kedalaman saja untuk tekstur t; false kalau tidak lengkap
bool AttachDepth(GLuint fbo, GLuint t)
{
    gl.glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, t, 0);
    GLenum none = GL_NONE;
    gl.glDrawBuffers(1, &none);
    gl.glReadBuffer(GL_NONE);
    return gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

void FreeMaps()
{
    for(int k = 0; k < kMaxCascades; ++k)
    {
        if(R.fbo[k]) gl.glDeleteFramebuffers(1, &R.fbo[k]);
        if(R.tex[k]) gl.glDeleteTextures(1, &R.tex[k]);
        R.fbo[k] = R.tex[k] = 0;
        BindMapUnit(k, R.dummy);
    }
    R.recv = false;
}

// peta kedalaman cascade (sekali per konteks; pengaturan berubah di uji: dibuat ulang)
bool EnsureMaps()
{
    if(!R.ubo) return false;
    const int wantN = CurrentLayout().cascades;
    const bool same = R.cfgRes == g_Shadow.resolution && R.cfgN == wantN;
    if(R.tex[0] && same) return true;
    if(R.mapsFailed && same) return false;
    if(R.tex[0]) FreeMaps();
    R.mapsFailed = false;
    R.cfgRes = g_Shadow.resolution; R.cfgN = wantN;
    R.n = wantN; R.res = g_Shadow.resolution;
    GLint maxTex = 0; gl.glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTex);
    if(maxTex > 0) while(R.res > 256 && R.res > maxTex) R.res /= 2;

    GLint prevAct = 0, prevFbo = 0, prevTex = 0;
    gl.glGetIntegerv(GL_ACTIVE_TEXTURE, &prevAct);
    gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevFbo);
    gl.glActiveTexture(GL_TEXTURE0 + MAP_UNIT0);
    gl.glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
    while(gl.glGetError() != 0) {}
    bool ok = true;
    gl.glGenFramebuffers(R.n, R.fbo);
    for(int k = 0; k < R.n && ok; ++k)
    {
        R.tex[k] = MakeDepthTex(R.res);
        ok = AttachDepth(R.fbo[k], R.tex[k]);
    }
    GLenum err = gl.glGetError();
    gl.glBindTexture(GL_TEXTURE_2D, (GLuint)prevTex);
    gl.glActiveTexture((GLenum)prevAct);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);
    if(!ok || err)
    {
        Log("[bayangan] GAGAL: FBO kedalaman %dx%d tidak lengkap (0x%X) -> bayangan nonaktif", R.res, R.res, err);
        FreeMaps(); R.mapsFailed = true;
        return false;
    }
    for(int k = 0; k < R.n; ++k) BindMapUnit(k, R.dummy);          // belum terisi: dummy sampai pass cascade itu selesai
    __atomic_store_n(&s_EffRes, R.res, __ATOMIC_RELEASE);
    __atomic_store_n(&s_NeedFull, 1, __ATOMIC_RELEASE);
    Log("[bayangan] peta kedalaman %d cascade x %dx%d DEPTH24 (unit %d-%d, UBO CoreShadow binding %d)",
        R.n, R.res, R.res, MAP_UNIT0, MAP_UNIT0 + R.n - 1, UBO_BINDING);
    return true;
}

// awal adegan utama tanpa peta: dunia tidak menerima bayangan
void FrameBegin(const pass::Context& c, void* user)
{
    const FrameSlot* f = (const FrameSlot*)user;
    if(!f->maps && R.recv && R.ubo && R.serial == c.contextSerial)
    {
        const float p[2] = { 0.0f, 0.0f };
        UboWrite(p, (int)offsetof(UBO, params), sizeof(p));
        R.recv = false;
    }
}

bool s_Discard;                // pass tanpa peta: caster frame ini tetap dikirim game -> dibuang (matriks nol)

void PassBegin(const pass::Context& c, void* user)
{
    Slot* s = (Slot*)user;
    if(R.serial != c.contextSerial || !EnsureMaps() || s->layer < 0 || s->layer >= R.n)
    {
        static const float kZero[16] = {};
        s_Discard = caster::Begin(kZero);                       // w = 0: semua primitif terpotong, tidak tergambar di layar
        return;
    }
    gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &R.fbo0);
    gl.glGetIntegerv(GL_VIEWPORT, R.vp);
    R.scissor = gl.glIsEnabled(GL_SCISSOR_TEST);
    R.polyFill = gl.glIsEnabled(GL_POLYGON_OFFSET_FILL);
    gl.glGetBooleanv(GL_DEPTH_WRITEMASK, &R.depthMask);
    gl.glGetFloatv(GL_POLYGON_OFFSET_FACTOR, &R.polyFactor);
    gl.glGetFloatv(GL_POLYGON_OFFSET_UNITS, &R.polyUnits);

    s_ProfOpen = gpuprof::Begin(s_Prof);                // [GPU] sampai PassEnd
    BindMapUnit(s->layer, R.dummy);                             // tidak membaca peta yang sedang ditulis
    gl.glBindFramebuffer(GL_FRAMEBUFFER, R.fbo[s->layer]);
    gl.glViewport(0, 0, R.res, R.res);
    gl.glDisable(GL_SCISSOR_TEST);                              // clear PENUH
    gl.glDepthMask(GL_TRUE);
    gl.glClearDepthf(1.0f);
    gl.glClear(GL_DEPTH_BUFFER_BIT);
    gl.glEnable(GL_POLYGON_OFFSET_FILL);
    gl.glPolygonOffset(1.1f, 2.0f);                              // bias kemiringan saat menulis
    UboWrite(&s->u, 0, sizeof(UBO));                            // data terima frame ini (cascade lain tetap terbaca)
    caster::Begin(s->lightVP);
}

void PassEnd(const pass::Context& c, void* user)
{
    Slot* s = (Slot*)user;
    if(s_ProfOpen) { gpuprof::End(); s_ProfOpen = false; }
    if(s_Discard) { s_Discard = false; caster::End(); return; }
    if(R.serial != c.contextSerial || !R.tex[0] || s->layer < 0 || s->layer >= R.n) return;
    caster::End();
    const float p[2] = { 0.0f, 1.0f };                          // render utama menerima bayangan
    UboWrite(p, (int)offsetof(UBO, params), sizeof(p));
    R.recv = true;
    gl.glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)R.fbo0);
    gl.glViewport(R.vp[0], R.vp[1], R.vp[2], R.vp[3]);
    if(R.scissor) gl.glEnable(GL_SCISSOR_TEST); else gl.glDisable(GL_SCISSOR_TEST);
    gl.glDepthMask(R.depthMask);
    if(R.polyFill) gl.glEnable(GL_POLYGON_OFFSET_FILL); else gl.glDisable(GL_POLYGON_OFFSET_FILL);
    gl.glPolygonOffset(R.polyFactor, R.polyUnits);
    BindMapUnit(s->layer, R.tex[s->layer]);
}

// ================================================================== thread game
struct Region { Mats m; float h, margin; };

Mats     s_CM[kMaxCascades];      // matriks saat cascade terakhir digambar
float    s_CL[3];                 // arah cahaya saat cascade digambar
int      s_CWhich;
unsigned s_CValid, s_LastTodo;
uint64_t s_Tick;
bool     s_WasOn;
int      s_LastCasters[kMaxCascades];
uint64_t s_Frames, s_Passes, s_SumCasters, s_SumOff, s_MaxCasters;

int   s_nCast, s_CastLimit;
void* s_Cast[2048];
const Region* s_Reg;

bool InRegion(const Region& r, const void* e)
{
    float p[3], rad = 0.0f;
    bool hasB = game::entity::BoundSphereFast(e, p, &rad);
    if(!hasB) game::scene::Pos(e, p);
    float d[3] = { p[0] - r.m.center[0], p[1] - r.m.center[1], p[2] - r.m.center[2] };
    float a = d[0] * r.m.lx[0] + d[1] * r.m.lx[1] + d[2] * r.m.lx[2];
    float b = d[0] * r.m.ly[0] + d[1] * r.m.ly[1] + d[2] * r.m.ly[2];
    // bola batas (terowongan, jalan layang & potongan tanah panjang: titik asal jauh dari bagian yang menaungi kamera)
    float lim = r.h + r.margin + rad;
    return fabsf(a) < lim && fabsf(b) < lim;
}

void Add(void* e)
{
    if(s_nCast < s_CastLimit && game::scene::SetInsert(e)) s_Cast[s_nCast++] = e;
}

void AddIfInside(void* e, void*) { if(InRegion(*s_Reg, e)) Add(e); }

// bangunan & objek statis di luar layar: jejak area di tanah = sudut kotak cahaya digeser sepanjang arah cahaya ke
// rentang ketinggian kota
void ScanOffscreen(const Region& r, float camZ, float depthRange)
{
    float mn[2] = { 1e9f, 1e9f }, mx[2] = { -1e9f, -1e9f };
    const float zl[2] = { camZ - 150.0f, camZ + 250.0f };
    const float* lx = r.m.lx; const float* ly = r.m.ly; const float* lz = r.m.lz;
    const float lim = r.h + r.margin;
    for(int i = 0; i < 4; ++i) for(int k = 0; k < 2; ++k)
    {
        float a = (i & 1) ? lim : -lim, b = (i & 2) ? lim : -lim;
        float base[3] = { r.m.center[0] + lx[0] * a + ly[0] * b, r.m.center[1] + lx[1] * a + ly[1] * b, r.m.center[2] + lx[2] * a + ly[2] * b };
        float t = fabsf(lz[2]) > 0.05f ? (zl[k] - base[2]) / lz[2] : 0.0f;
        t = fmaxf(-depthRange, fminf(depthRange, t));
        float x = base[0] + lz[0] * t, y = base[1] + lz[1] * t;
        mn[0] = fminf(mn[0], x); mn[1] = fminf(mn[1], y); mx[0] = fmaxf(mx[0], x); mx[1] = fmaxf(mx[1], y);
    }
    s_Reg = &r;
    game::scene::ScanSectors(mn[0], mn[1], mx[0], mx[1], 16, true, true, AddIfInside, nullptr);   // maks ~800 m
}

// daftar caster cascade k; kembali: jumlah dari daftar terlihat game
int CollectCasters(const Region& r, int k, int n, float camZ)
{
    game::scene::SetBegin();
    s_nCast = 0;
    s_CastLimit = g_Shadow.maxCasters < (int)IRIS_COUNTOF(s_Cast) ? g_Shadow.maxCasters : (int)IRIS_COUNTOF(s_Cast);
    const bool far = n >= 3 && k >= 2;      // cascade jauh: bangunan & LOD saja (ped, kendaraan, objek kecil tak terlihat dari jauh)
    void* const* l;
    int nv = game::scene::VisibleEntities(&l);
    for(int i = 0; i < nv; ++i)
    {
        void* e = l[i];
        if(!e || !game::scene::HasRw(e)) continue;
        int t = game::scene::Type(e);
        if(t < 1 || t > 4 || (far && t != 1) || !InRegion(r, e)) continue;
        Add(e);
    }
    nv = game::scene::VisibleLods(&l);
    for(int i = 0; i < nv; ++i)
        if(l[i] && game::scene::HasRw(l[i]) && InRegion(r, l[i])) Add(l[i]);
    int vis = s_nCast;
    if(g_Shadow.offscreen && !far) ScanOffscreen(r, camZ, kDepthRange);
    return vis;
}

void EmitFrame(bool maps)
{
    FrameSlot& f = s_FSlots[s_FIdx++ & 7];
    f.maps = maps;
    pass::Emit(FrameBegin, &f, pass::KEEP_STATE);
}

void MapsOff()
{
    s_CValid = 0; s_LastTodo = 0; s_WasOn = false;
    memset(s_LastCasters, 0, sizeof(s_LastCasters));
}

void RenderMaps(int which, const float L[3], const game::camera::View& v)
{
    const Layout lay = CurrentLayout();
    const int n = lay.cascades;
    float camPos[3] = { (float)v.pos[0], (float)v.pos[1], (float)v.pos[2] }, fwd[2] = { (float)v.at[0], (float)v.at[1] };
    float fl = sqrtf(fwd[0] * fwd[0] + fwd[1] * fwd[1]);
    if(fl > 1e-3f) { fwd[0] /= fl; fwd[1] /= fl; } else { fwd[0] = fwd[1] = 0.0f; }

    // peta baru di thread render, ganti sumber cahaya, atau arah cahaya bergeser > ~0.5 derajat: semua digambar ulang
    if(__atomic_exchange_n(&s_NeedFull, 0, __ATOMIC_ACQ_REL)) s_CValid = 0;
    if(which != s_CWhich || L[0] * s_CL[0] + L[1] * s_CL[1] + L[2] * s_CL[2] < 0.99996f) s_CValid = 0;
    if(s_CValid >> n) s_CValid = 0;                                          // jumlah cascade berubah (uji)

    const unsigned todo = CascadeSchedule(s_Tick++, n, g_Shadow.stagger, s_CValid);
    const int effRes = __atomic_load_n(&s_EffRes, __ATOMIC_ACQUIRE);
    Region reg[kMaxCascades];
    for(int k = 0; k < n; ++k)
    {
        if(!(todo & (1u << k))) continue;
        float rad = CascadeRadius(lay, k);
        // pusat di depan kamera (bayangan paling berguna di area yang terlihat)
        float center[3] = { camPos[0] + fwd[0] * rad * 0.35f, camPos[1] + fwd[1] * rad * 0.35f, camPos[2] };
        Matrices(center, L, rad, CascadeDepth(lay, k), effRes > 0 ? effRes : g_Shadow.resolution, reg[k].m);
        reg[k].h = rad; reg[k].margin = fminf(40.0f, rad);
        s_CM[k] = reg[k].m;
    }
    s_CValid |= todo;
    s_LastTodo = todo;
    s_CWhich = which; memcpy(s_CL, L, sizeof(s_CL));

    // data terima (sama untuk semua pass frame ini): cascade 0 + relasi tiap cascade dari matriks terakhirnya
    UBO u; memset(&u, 0, sizeof(u));
    memcpy(u.shadowVP, s_CM[0].shadowVP, sizeof(u.shadowVP));
    u.params[1] = 1.0f; u.params[2] = s_CM[0].texelWorld; u.params[3] = g_Shadow.strength;
    u.params2[0] = 0.80f;                                                    // transisi di 20% tepi luar tiap cascade
    u.params2[1] = 2.0f * CascadeDepth(lay, 0);                              // m per satuan kedalaman [0,1] cascade 0
    u.params2[3] = 1.5f;
    u.light[0] = L[0]; u.light[1] = L[1]; u.light[2] = L[2]; u.light[3] = (float)which;
    u.info[0] = (float)n;
    for(int k = 0; k < n; ++k)
    {
        CascadeRelation(s_CM[0], s_CM[k], u.cScale[k], u.cOff[k]);
        u.cScale[k][3] = 1.5f * s_CM[k].texelWorld;                                        // geser normal (m)
        u.cOff[k][3] = 1.5f * s_CM[k].texelWorld / (2.0f * CascadeDepth(lay, k));          // bias kedalaman
    }

    caster::Group grp;
    caster::GroupBegin(grp);
    int total = 0, totalOff = 0;
    for(int k = n - 1; k >= 0; --k)                                          // jauh dulu, cascade 0 terakhir
    {
        if(!(todo & (1u << k))) { s_LastCasters[k] = 0; continue; }
        int vis = CollectCasters(reg[k], k, n, camPos[2]);
        Slot& s = s_Slots[s_SlotIdx++ & 31];
        s.u = u;
        memcpy(s.lightVP, reg[k].m.lightVP, sizeof(s.lightVP));
        s.layer = k;
        pass::Emit(PassBegin, &s, pass::KEEP_STATE);
        caster::Draw(s_Cast, s_nCast);
        pass::Emit(PassEnd, &s, pass::KEEP_STATE);
        s_LastCasters[k] = s_nCast;
        total += s_nCast; totalOff += s_nCast - vis;
        ++s_Passes;
    }
    caster::GroupEnd(grp);
    s_WasOn = true;
    ++s_Frames; s_SumCasters += (uint64_t)total; s_SumOff += (uint64_t)totalOff;
    if((uint64_t)total > s_MaxCasters) s_MaxCasters = (uint64_t)total;
}

void OnScene(const game::events::Info& i, void*)
{
    if(i.sceneDepth != 1 || !i.sceneArg) return;
    const dx::Env& e = dx::GetEnv();
    const int which = e.light == 2 && !g_Shadow.moon ? 0 : e.light;
    game::camera::View v;
    const bool maps = s_Wanted && which && game::camera::Read(&v) && v.valid;
    if(maps || s_WasOn) EmitFrame(maps);
    if(maps) RenderMaps(which, e.toLight, v);
    else MapsOff();
    // bayangan bawaan game digantikan selama dunia IrisDX aktif (juga saat cahaya terlalu redup untuk berbayang)
    dx::EnvSetShadowsReplaced(e.active);
    game::rtshadow::Skip(e.active);
}

} // namespace

void RenderSync(bool newContext)
{
    if(!s_Wanted) return;
    unsigned serial = pass::ContextSerial();
    if(R.serial == serial && R.ubo && !newContext) return;
    memset(&R, 0, sizeof(R));                           // konteks baru: semua nama GL lama tidak berlaku
    R.serial = serial;
    __atomic_store_n(&s_NeedFull, 1, __ATOMIC_RELEASE);

    // Dasar yang wajib ada SEBELUM draw pertama: semua shader kategori mendeklarasikan blok CoreShadow & sampler
    // unit 13-15. Blok uniform tanpa buffer = hasil tak terdefinisi (driver Mali membuang draw -> layar hitam).
    GLint prevUbo = 0, prevAct = 0, prevFbo = 0;
    GLboolean dm = GL_TRUE, sc = gl.glIsEnabled(GL_SCISSOR_TEST);
    gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prevUbo);
    gl.glGetIntegerv(GL_ACTIVE_TEXTURE, &prevAct);
    gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevFbo);
    gl.glGetBooleanv(GL_DEPTH_WRITEMASK, &dm);
    gl.glGenBuffers(1, &R.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, R.ubo);
    gl.glBufferData(GL_UNIFORM_BUFFER, sizeof(UBO), &R.mirror, GL_DYNAMIC_DRAW);      // nol: bukan pass, tidak menerima
    gl.glBindBufferBase(GL_UNIFORM_BUFFER, UBO_BINDING, R.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prevUbo);

    // peta dummy 1x1 berisi kedalaman 1 (= tanpa bayangan) di semua unit cascade: sampler selalu punya tekstur lengkap
    gl.glActiveTexture(GL_TEXTURE0 + MAP_UNIT0);
    R.dummy = MakeDepthTex(1);
    GLuint f = 0;
    gl.glGenFramebuffers(1, &f);
    if(AttachDepth(f, R.dummy))
    {
        gl.glDisable(GL_SCISSOR_TEST);
        gl.glDepthMask(GL_TRUE);
        gl.glClearDepthf(1.0f);
        gl.glClear(GL_DEPTH_BUFFER_BIT);
    }
    gl.glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);
    gl.glDeleteFramebuffers(1, &f);
    gl.glDepthMask(dm);
    if(sc) gl.glEnable(GL_SCISSOR_TEST);
    for(int k = 0; k < kMaxCascades; ++k) BindMapUnit(k, R.dummy);
    gl.glActiveTexture((GLenum)prevAct);
    Log("[bayangan] UBO CoreShadow (binding %d) & peta dummy siap untuk konteks #%u", UBO_BINDING, serial);
}

bool Init()
{
    s_Wanted = false;
    if(!g_Shadow.enabled) { Log("[bayangan] nonaktif ([Shadows] Enabled=0): bayangan bawaan game"); return false; }
    if(!game::scene::Init() || !game::camera::Init() || !caster::Init())
    {
        Log("[bayangan] daftar entitas / RenderOneNonRoad / kamera game tidak ada -> tanpa peta bayangan");
        return false;
    }
    s_Wanted = true;
    pass::AddSync(RenderSync);
    s_Prof = gpuprof::Segment("peta bayangan", gpuprof::PASSES);
    gpuprof::AddAblation("bayangan matahari/bulan di shader", Ablate);
    shader::SetBinding(shader::BLOCK_SHADOW, UBO_BINDING);
    shader::Define("DX_SHADOW_SOFT", g_Shadow.soft ? "1" : "0");
    if(!game::rtshadow::Install()) Log("[bayangan] bayangan real-time game tetap dihitung (tidak terlihat): fungsinya tidak ditemukan");
    frame::On(game::events::SCENE_BEFORE, OnScene);
    const Layout l = CurrentLayout();
    char r[96];
    int p = snprintf(r, sizeof(r), "%.0f", CascadeRadius(l, 0));
    for(int k = 1; k < l.cascades && p > 0 && p < (int)sizeof(r); ++k) p += snprintf(r + p, sizeof(r) - (size_t)p, " -> %.0f", CascadeRadius(l, k));
    Log("[bayangan] aktif: %d tingkat x %d texel (%s m), jauh %s, bulan %s, luar layar %s, maks %d benda, tepi %s, kekuatan %.2f",
        l.cascades, g_Shadow.resolution, r, g_Shadow.stagger ? "bergiliran" : "tiap frame", g_Shadow.moon ? "ya" : "tidak",
        g_Shadow.offscreen ? "ya" : "tidak", g_Shadow.maxCasters, g_Shadow.soft ? "halus" : "tajam", g_Shadow.strength);
    return true;
}

bool MapsActive() { return s_WasOn; }

void LogSummary()
{
    if(!s_Wanted) return;
    if(!s_Frames) { Log("[bayangan] belum ada frame dengan peta (malam tanpa bulan / interior / belum di dunia)"); return; }
    Log("[bayangan] %llu frame dengan peta, %llu pass cascade, rata-rata %.0f caster/frame (%.0f dari luar layar), maks %llu",
        (unsigned long long)s_Frames, (unsigned long long)s_Passes,
        (double)s_SumCasters / (double)s_Frames, (double)s_SumOff / (double)s_Frames, (unsigned long long)s_MaxCasters);
}

void GetTestInfo(TestInfo* out)
{
    memset(out, 0, sizeof(*out));
    out->ubo = R.ubo; out->res = R.res; out->n = R.n; out->receiving = R.recv;
    for(int k = 0; k < kMaxCascades; ++k) { out->tex[k] = R.tex[k]; out->lastCasters[k] = s_LastCasters[k]; }
    out->lastCascades = s_LastTodo;
    out->mirror = R.mirror;
}

void ResetForTest()
{
    memset(&R, 0, sizeof(R));
    s_Discard = false;
    s_SlotIdx = s_FIdx = 0; s_NeedFull = s_EffRes = 0; s_Wanted = false;
    memset(s_CM, 0, sizeof(s_CM)); memset(s_CL, 0, sizeof(s_CL)); s_CWhich = 0; s_CValid = s_LastTodo = 0; s_Tick = 0;
    s_WasOn = false; memset(s_LastCasters, 0, sizeof(s_LastCasters));
    s_Frames = s_Passes = s_SumCasters = s_SumOff = s_MaxCasters = 0;
}

} // namespace iris::shadow
