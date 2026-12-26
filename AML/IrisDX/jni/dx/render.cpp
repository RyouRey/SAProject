// render.cpp - lihat render.h
#include "dx/render.h"
#include "core/frame.h"
#include "core/gpuprof.h"
#include "dx/gpu.h"
#include "dx/post.h"
#include "dx/sky.h"
#include "dx/world.h"
#include "game/camera.h"
#include "game/renderer.h"
#include "game/rendertarget.h"
#include "game/rq.h"
#include "game/sym.h"
#include "platform/hook.h"
#include "platform/iris.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace iris::dx {

RenderSettings g_Render;

static const cfg::Key kKeys[] =
{
    cfg::Float("Scale", &g_Render.scale, 1.0f, 0.5f, 1.0f, 0.05f, cfg::RESTART, "Skala resolusi dunia",
               "1.0 = resolusi penuh. 0.75 = dunia digambar 75% (jauh lebih ringan, sedikit lebih lembut). HUD tetap tajam"),
    cfg::Bool("TileLighting", &g_Render.tile, true, cfg::RESTART, "Cahaya di dalam ubin GPU",
              "1 = data per piksel dibaca langsung dari memori ubin GPU kalau perangkatnya lolos uji (paling ringan). 0 = selalu lewat tekstur.\n"
              "Gambarnya sama; yang dipakai tertulis di IrisDX.log"),
    cfg::Bool("Reflections", &g_Render.ssr, true, cfg::RESTART, "Pantulan layar",
              "air, jalan basah & mobil memantulkan benda di layar. 0 = hanya langit (lebih ringan)"),
    cfg::Int("ReflectionSteps", &g_Render.ssrSteps, 14, 6, 40, cfg::RESTART, "Ketelitian pantulan", "langkah pencarian pantulan per piksel"),
    cfg::Float("AO", &g_Render.ao, 1.0f, 0.0f, 2.0f, 0.1f, cfg::RESTART, "Celah gelap", "sudut & celah menggelap. 0 = mati (lebih ringan)"),
    cfg::Float("Relief", &g_Render.relief, 1.0f, 0.0f, 3.0f, 0.1f, cfg::RESTART, "Timbul permukaan",
               "bata, aspal & tanah jadi timbul, dibaca dari gambar teksturnya sendiri. 0 = rata"),
    cfg::Int("CloudSteps", &g_Render.cloudSteps, 40, 12, 96, cfg::RESTART, "Ketelitian awan", "langkah per piksel peta awan"),
};
const cfg::Section kRenderSection = { "Render", "Cara dunia digambar: 4 data x 32 bit = 128 bit per piksel, cahaya sekali per piksel.", kKeys, IRIS_COUNTOF(kKeys) };

namespace {

namespace rt = game::rendertarget;

// blok DXFrame: satu isi per tahap gambar dalam satu buffer, dipilih dengan glBindBufferRange. Nol = shader asli game; dunia dibagi
// menurut keadaan gambar game: tercampur biasa, lapisan (sama, tapi tanpa menulis kedalaman: noda, coretan, bayangan), padat (tanpa
// campuran), menggelapkan (nol, 1 - warna), menambah cahaya (x, 1)
enum Stage { ST_OFF, ST_WORLD, ST_DECAL, ST_SOLID, ST_DARKEN, ST_GLOW, ST_EFFECT, ST_COUNT };
constexpr float kStage[ST_COUNT] = { 0.0f, 1.0f, 1.1f, 1.25f, 1.35f, 1.45f, 2.0f };          // fxKey.w, lihat dx.glsl
constexpr int kStride = 768;                 // kelipatan 256 (batas perataan terbesar GLES)
static_assert(sizeof(FrameUBO) <= kStride, "DXFrame <= 768");

struct Slot { FrameUBO ubo; CamInfo cam; uintptr_t rt; bool active, rain; };
struct Orig { GLuint colour; GLenum depthType, stencilType; GLuint depth, stencil; };       // lampiran asli FBO dunia game

struct Render
{
    unsigned serial;
    GLuint   ubo;
    int      stage;
    bool     failed;                  // perangkat tidak mampu / shader gagal: jalur asli selamanya
    bool     tested, fetch;           // uji baca ubin sudah jalan; lolos
    // target
    int      gw, gh, w, h, hw, hh;    // ukuran tekstur game, target (setelah skala), setengah
    GLuint   gameTex;                 // tekstur game yang ukurannya sudah dibaca
    GLenum   colFmt;
    bool     stencil, checked;
    bool     restoredOk;              // FBO game sudah dicek lengkap sesudah dikembalikan
    GLuint   t[4], depth;             // data 1 (hanya jalur tekstur) .. 4, kedalaman
    GLuint   s[2], sF[2];             // gambar IrisDX frame ini & frame lalu (jalur ubin: sekaligus data 1)
    GLuint   half[2], halfF[2];       // jarak (m) & celah gelap, setengah ukuran
    GLuint   vao;
    // frame
    bool     world, lit;              // target terpasang; pass cahaya sudah jalan
    GLuint   fb;
    Orig     orig;
    int      vp[4], sv[4];            // viewport game & setelah skala
    bool     whole;
    Slot     cur;
    int      i, hi;                   // indeks gambar & peta setengah frame ini
    unsigned n;                       // nomor frame dunia
    CamInfo  prev; float prevPre;
    bool     prevOk;
};
Render R;
Prog s_LightTile = { "light", shader::NEED_SHADOWS | shader::NEED_LIGHTS | shader::NEED_FETCH, 0, 0, false, {}, 0 };
Prog s_LightTex  = { "light", shader::NEED_SHADOWS | shader::NEED_LIGHTS, 0, 0, false, {}, 0 };
Prog s_Half = { "half", 0, 0, 0, false, {}, 0 }, s_Test = { "fetchtest", 0, 0, 0, false, {}, 0 }, s_Fill = { "fetchfill", 0, 0, 0, false, {}, 0 };
int  s_SegLight = -1, s_SegHalf = -1;
bool s_Scaled;                        // hook glViewport terpasang
float s_Scale = 1.0f;
uint64_t s_Worlds, s_Finals, s_Late;
bool s_LoggedFb;

Slot     s_Slots[8]; uint32_t s_SlotIdx;
CamInfo  s_Cams[8];  uint32_t s_CamIdx;

const GLenum kBufs[4] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2, GL_COLOR_ATTACHMENT3 };

// ================================================================== thread render: blok uniform
void Select(int stage)
{
    if(R.stage == stage) return;
    GLint prev = 0; gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prev);
    gl.glBindBufferRange(GL_UNIFORM_BUFFER, FRAME_BINDING, R.ubo, (GLintptr)(stage * kStride), sizeof(FrameUBO));
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prev);
    R.stage = stage;
}

void Upload(const FrameUBO& u)
{
    static uint8_t b[(ST_COUNT - 1) * kStride];
    for(int i = 1; i < ST_COUNT; ++i)
    {
        FrameUBO* w = (FrameUBO*)(b + (i - 1) * kStride);
        *w = u; w->key[3] = kStage[i]; w->count[2] = game::rq::StateTracked() ? 1.0f : 0.0f;
    }
    GLint prev = 0; gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prev);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, R.ubo);
    gl.glBufferSubData(GL_UNIFORM_BUFFER, ST_WORLD * kStride, sizeof(b), b);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prev);
}

// Campuran alfa selama dunia digambar. Rumus warna milik game; rumus alfanya diganti supaya alfa data 3 = bagian piksel yang tertutup
// benda: tepi daun & kaca di depan langit tercampur benar di pass cahaya. Campuran selain "alfa biasa" tidak boleh menyentuh arah &
// jenis permukaan (data 2 & 4): shadernya diberi tahu lewat tahap, jadi yang aditif masuk ke data 1 sebagai cahaya.
struct { bool on, zw; GLenum s, d; } s_Blend;
int BlendStage()
{
    if(!s_Blend.on || (s_Blend.s == GL_ONE && s_Blend.d == GL_ZERO)) return ST_SOLID;
    return s_Blend.d == GL_ONE ? ST_GLOW : s_Blend.s == GL_ZERO ? ST_DARKEN : s_Blend.zw ? ST_WORLD : ST_DECAL;
}
void OnDepthWrite(bool on)
{
    if(!R.world || R.lit) return;
    s_Blend.zw = on;
    Select(BlendStage());
}
void OnBlend(bool on)
{
    if(!R.world || R.lit) return;
    s_Blend.on = on;
    Select(BlendStage());
}
void OnBlendFunc()
{
    if(!R.world || R.lit) return;
    GLint s = GL_ONE, d = GL_ZERO;
    gl.glGetIntegerv(GL_BLEND_SRC_RGB, &s); gl.glGetIntegerv(GL_BLEND_DST_RGB, &d);
    s_Blend.s = (GLenum)s; s_Blend.d = (GLenum)d;
    const bool cover = d != GL_ONE && s != GL_ZERO;
    gl.glBlendFuncSeparate(s_Blend.s, s_Blend.d, cover ? GL_ONE : GL_ZERO, !cover ? GL_ONE : d == GL_ZERO ? GL_ZERO : GL_ONE_MINUS_SRC_ALPHA);
    Select(BlendStage());
}

void StageOff(const pass::Context& c, void*) { if(R.ubo && R.serial == c.contextSerial) Select(ST_OFF); }

// ================================================================== target
void FreeTargets()
{
    gl.glDeleteTextures(4, R.t); gl.glDeleteTextures(1, &R.depth); gl.glDeleteTextures(2, R.s); gl.glDeleteTextures(2, R.half);
    gl.glDeleteFramebuffers(2, R.sF); gl.glDeleteFramebuffers(2, R.halfF);
    memset(R.t, 0, sizeof(R.t)); R.depth = 0; memset(R.s, 0, sizeof(R.s)); memset(R.sF, 0, sizeof(R.sF));
    memset(R.half, 0, sizeof(R.half)); memset(R.halfF, 0, sizeof(R.halfF));
    R.w = R.h = 0; R.checked = false; R.prevOk = false;
}

void MakeTargets(int w, int h, bool stencil)
{
    if(R.w) FreeTargets();
    if(!R.colFmt) R.colFmt = GL_R11F_G11F_B10F;
    gl.glActiveTexture(GL_TEXTURE0);
    if(!R.fetch) R.t[0] = MakeTex(R.colFmt, w, h, GL_NEAREST);
    R.t[1] = MakeTex(GL_RGB10_A2, w, h, GL_NEAREST);
    R.t[2] = MakeTex(GL_RGBA8, w, h, GL_NEAREST);
    R.t[3] = MakeTex(GL_RGBA8, w, h, GL_NEAREST);
    R.depth = MakeTex(stencil ? GL_DEPTH24_STENCIL8 : GL_DEPTH_COMPONENT24, w, h, GL_NEAREST);
    R.hw = (w + 1) / 2; R.hh = (h + 1) / 2;
    for(int i = 0; i < 2; ++i)
    {
        R.s[i] = MakeTex(R.colFmt, w, h, GL_LINEAR); R.sF[i] = MakeFbo(R.s[i]);
        R.half[i] = MakeTex(GL_RG16F, R.hw, R.hh, GL_NEAREST); R.halfF[i] = MakeFbo(R.half[i]);
    }
    R.w = w; R.h = h; R.stencil = stencil;
}

GLint Att(GLenum att, GLenum what)
{
    GLint v = 0;
    gl.glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, att, what, &v);
    return v;
}

void Attach(GLenum att, GLenum type, GLuint name)
{
    if(type == GL_RENDERBUFFER) gl.glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, att, GL_RENDERBUFFER, name);
    else gl.glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, att, GL_TEXTURE_2D, type == GL_TEXTURE ? name : 0, 0);
}

void AttachDepth(GLuint tex)
{
    // satu jenis lampiran saja: kedalaman & stensil game dilepas dulu
    if(R.orig.stencilType) Attach(GL_STENCIL_ATTACHMENT, GL_NONE, 0);
    gl.glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, R.stencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, tex, 0);
}

// FBO game kembali seperti semula
void RestoreGame()
{
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R.fb);
    gl.glDrawBuffers(1, kBufs);
    Attach(kBufs[0], GL_TEXTURE, R.orig.colour);
    for(int i = 1; i < 4; ++i) Attach(kBufs[i], GL_NONE, 0);
    if(R.stencil) gl.glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
    Attach(GL_DEPTH_ATTACHMENT, R.orig.depthType, R.orig.depth);
    if(R.orig.stencilType) Attach(GL_STENCIL_ATTACHMENT, R.orig.stencilType, R.orig.stencil);
}

void PlainState()
{
    gl.glDisable(GL_SCISSOR_TEST); gl.glDisable(GL_BLEND); gl.glDisable(GL_DEPTH_TEST); gl.glDisable(GL_CULL_FACE); gl.glDisable(GL_STENCIL_TEST);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
}

// ================================================================== uji baca ubin
// Tiruan kecil frame sungguhan: satu gambar biasa mengisi 4 data & kedalaman, lalu shader layar penuh membacanya dari ubin yang sama.
// Hasilnya dibandingkan dengan hitungan: salah nilai, kedalaman kurang teliti, atau gambar pertama dibuang driver (dikira tertutup)
// semuanya ketahuan.
bool TestFetch(unsigned serial)
{
    if(!g_Render.tile) { Log("[dx] TileLighting=0 -> data per piksel lewat tekstur"); return false; }
    const char* ext = (const char*)gl.glGetString(GL_EXTENSIONS);
    const bool a = ext && strstr(ext, "GL_EXT_shader_framebuffer_fetch"), b = ext && strstr(ext, "GL_ARM_shader_framebuffer_fetch_depth_stencil");
    if(!a || !b) { Log("[dx] GPU tanpa baca ubin (warna %s, kedalaman %s) -> data per piksel lewat tekstur", a ? "ada" : "tidak", b ? "ada" : "tidak"); return false; }
    if(!ProgUse(s_Fill, serial) || !ProgUse(s_Test, serial) || !ProgUse(s_LightTile, serial)) { Log("[dx] shader baca ubin ditolak driver -> data per piksel lewat tekstur"); return false; }
    GLint draw = 0, read = 0, vp[4], pk = 0;
    gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw); gl.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read); gl.glGetIntegerv(GL_VIEWPORT, vp);
    gl.glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pk); if(pk) gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    while(gl.glGetError() != 0) {}
    gl.glActiveTexture(GL_TEXTURE0);
    const GLenum f[4] = { GL_R11F_G11F_B10F, GL_RGB10_A2, GL_RGBA8, GL_RGBA8 };
    constexpr int kN = 128;
    static const float zero[4] = { 0, 0, 0, 0 }, one = 1.0f;
    const float zRef = 0.7312345f;
    GLuint t[4], d, fb = 0;
    gl.glGenFramebuffers(1, &fb);
    for(int i = 0; i < 4; ++i) t[i] = MakeTex(f[i], kN, kN, GL_NEAREST);
    d = MakeTex(GL_DEPTH_COMPONENT24, kN, kN, GL_NEAREST);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, fb);
    for(int i = 0; i < 4; ++i) gl.glFramebufferTexture2D(GL_FRAMEBUFFER, kBufs[i], GL_TEXTURE_2D, t[i], 0);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, d, 0);
    gl.glDrawBuffers(4, kBufs);
    float px[4] = { 0, 0, 0, 0 };
    GLenum err = 0; const bool whole = FboOk();                     // state lain dikembalikan penjaga pass
    if(whole)
    {
        GLint func = GL_LEQUAL; gl.glGetIntegerv(GL_DEPTH_FUNC, &func);
        PlainState(); gl.glDepthMask(GL_TRUE); gl.glViewport(0, 0, kN, kN);
        for(int i = 0; i < 4; ++i) gl.glClearBufferfv(GL_COLOR, i, zero);
        gl.glClearBufferfv(GL_DEPTH, 0, &one);
        gl.glEnable(GL_DEPTH_TEST); gl.glDepthFunc(GL_LEQUAL);
        ProgUse(s_Fill, serial);
        Set4(s_Fill, "uRef", zRef);
        pass::DrawFullscreen();
        gl.glDepthMask(GL_FALSE); gl.glDepthFunc(GL_ALWAYS);
        ProgUse(s_Test, serial);
        Set4(s_Test, "uRef", zRef);
        pass::DrawFullscreen();
        gl.glDisable(GL_DEPTH_TEST); gl.glDepthFunc((GLenum)func);
        gl.glReadBuffer(GL_COLOR_ATTACHMENT0);
        gl.glReadPixels(kN / 2 + 3, kN / 2 + 5, 1, 1, GL_RGBA, GL_FLOAT, px);
        err = gl.glGetError();
    }
    const float want[3] = { 0.75f + 0.2f + 1.0f, 2.8f + 0.25f, 1.0f };
    const bool ok = whole && !err && fabsf(px[0] - want[0]) < 0.04f && fabsf(px[1] - want[1]) < 0.06f && fabsf(px[2] - want[2]) < 0.03f;
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)draw); gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)read);
    gl.glDeleteFramebuffers(1, &fb); gl.glDeleteTextures(4, t); gl.glDeleteTextures(1, &d);
    gl.glViewport(vp[0], vp[1], vp[2], vp[3]);
    if(pk) gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)pk);
    if(ok) Log("[dx] uji baca ubin GPU LOLOS -> cahaya dihitung di dalam ubin, 96 dari 128 bit per piksel tidak keluar ke memori");
    else   Log("[dx] uji baca ubin GPU gagal (%.3f %.3f %.3f, seharusnya %.3f %.3f %.3f, 0x%X) -> data per piksel lewat tekstur, gambarnya sama",
               px[0], px[1], px[2], want[0], want[1], want[2], err);
    return ok;
}

// ================================================================== alur frame
Prog& LightProg() { return R.fetch ? s_LightTile : s_LightTex; }

// tujuan dunia frame ini cocok & target siap? (FBO game terikat sebagai DRAW)
bool Ready(const pass::Context& c, const Slot& f)
{
    if(R.failed || !R.ubo) return false;
    const unsigned want = rt::Framebuffer(f.rt);
    if(!c.drawFbo || c.drawFbo != want)
    {
        if(!s_LoggedFb) { s_LoggedFb = true; Log("[dx] dunia digambar ke FBO %u, layar dunia game FBO %u -> frame ini jalur asli", c.drawFbo, want); }
        return false;
    }
    if(Att(GL_COLOR_ATTACHMENT0, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE) != GL_TEXTURE)
    {
        R.failed = true;
        Log("[dx] warna layar dunia bukan tekstur -> IrisDX tidak bisa dipasang, shader asli game");
        return false;
    }
    const GLuint tex = (GLuint)Att(GL_COLOR_ATTACHMENT0, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME);
    if(tex != R.gameTex || c.viewport[2] > R.gw || c.viewport[3] > R.gh || pass::Frame() % 120 == 0)
    {
        GLint prev = 0, w = 0, h = 0;
        gl.glActiveTexture(GL_TEXTURE0);
        gl.glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
        gl.glBindTexture(GL_TEXTURE_2D, tex);
        gl.glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
        gl.glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
        gl.glBindTexture(GL_TEXTURE_2D, (GLuint)prev);
        R.gameTex = tex; R.gw = w; R.gh = h;
    }
    if(R.gw < 64 || R.gh < 64 || c.viewport[2] < 64 || c.viewport[3] < 64) return false;
    if(!R.tested) { R.tested = true; R.fetch = TestFetch(c.contextSerial); }
    // semua pass harus jadi sebelum dunia dialihkan (gagal = jalur asli, bukan layar hitam)
    if(!ProgUse(LightProg(), c.contextSerial) || !ProgUse(s_Half, c.contextSerial)) { R.failed = true; return false; }
    Orig& o = R.orig;
    o.colour = tex;
    o.depthType = (GLenum)Att(GL_DEPTH_ATTACHMENT, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE);
    o.depth = o.depthType ? (GLuint)Att(GL_DEPTH_ATTACHMENT, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME) : 0;
    o.stencilType = (GLenum)Att(GL_STENCIL_ATTACHMENT, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE);
    o.stencil = o.stencilType ? (GLuint)Att(GL_STENCIL_ATTACHMENT, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME) : 0;
    const int w = (int)lrintf((float)R.gw * s_Scale), h = (int)lrintf((float)R.gh * s_Scale);
    const bool st = o.stencilType != 0;
    if(R.w != w || R.h != h || R.stencil != st) MakeTargets(w, h, st);
    return true;
}

CamInfo Camera(const game::camera::View& v)
{
    CamInfo c;
    for(int i = 0; i < 3; ++i) { c.pos[i] = (float)v.pos[i]; c.r[i] = (float)v.sr[i]; c.u[i] = (float)v.up[i]; c.f[i] = (float)v.at[i]; }
    c.tx = v.vw[0]; c.ty = v.vw[1]; c.n = v.nearZ; c.fz = v.farZ;
    return c;
}

bool Complete(GLenum* st, GLenum* err)
{
    *st = gl.glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER); *err = gl.glGetError();
    for(int i = 0; i < 4 && *st == GL_FRAMEBUFFER_COMPLETE && !*err; ++i)               // target pass sendiri
    {
        gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, i < 2 ? R.sF[i] : R.halfF[i - 2]);
        *st = gl.glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
    }
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R.fb);
    return *st == GL_FRAMEBUFFER_COMPLETE && !*err;
}

// awal dunia
void WorldBegin(const pass::Context& c, void* user)
{
    const Slot& f = *(const Slot*)user;
    if(R.world)                                                     // frame lalu terputus sebelum pass akhir
    {
        RestoreGame();
        R.world = false; ++s_Late;
        gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, c.drawFbo);
    }
    while(gl.glGetError() != 0) {}
    if(!f.active || !Ready(c, f)) { StageOff(c, nullptr); return; }
    R.cur = f;
    Upload(f.ubo); R.stage = -1; Select(ST_WORLD);
    SkyPrepare(c, f.rain, f.ubo.misc[3], f.ubo.look[3]);

    // 4 data & kedalaman IrisDX menggantikan lampiran game; isi lama (gradien langit game) tidak dipakai
    R.fb = c.drawFbo;
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R.fb);
    const bool whole = c.viewport[0] == 0 && c.viewport[1] == 0 && c.viewport[2] == R.gw && c.viewport[3] == R.gh;
    pass::Discard(whole ? 1 : 0, true, pass::FBO_DRAW);
again:
    Attach(kBufs[0], GL_TEXTURE, R.fetch ? R.s[R.i] : R.t[0]);
    for(int i = 1; i < 4; ++i) Attach(kBufs[i], GL_TEXTURE, R.t[i]);
    AttachDepth(R.depth);
    gl.glDrawBuffers(4, kBufs);
    if(!R.checked)
    {
        GLenum st, err;
        if(!Complete(&st, &err))
        {
            RestoreGame();
            const bool sten = R.stencil; const int w = R.w, h = R.h;
            if(R.colFmt == GL_R11F_G11F_B10F)
            {
                Log("[dx] warna R11G11B10F ditolak driver (0x%X, 0x%X) -> RGBA16F", st, err);
                R.colFmt = GL_RGBA16F;
                FreeTargets(); MakeTargets(w, h, sten);
                gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R.fb);
                goto again;
            }
            Log("[dx] GAGAL: 4 target %dx%d ditolak driver (0x%X, 0x%X) -> shader asli game", w, h, st, err);
            FreeTargets();
            R.failed = true;
            StageOff(c, nullptr);
            return;
        }
        R.checked = true;
        Log("[dx] dunia: FBO %u %dx%d -> %dx%d, 4 data per piksel (%s, RGB10A2, RGBA8, RGBA8) = %d bit + kedalaman 24 bit%s, %s", R.fb, R.gw, R.gh,
            R.w, R.h, R.colFmt == GL_R11F_G11F_B10F ? "R11G11B10F" : "RGBA16F", R.colFmt == GL_R11F_G11F_B10F ? 128 : 160,
            R.stencil ? " + stensil" : "", R.fetch ? "dibaca di ubin GPU" : "dibaca lewat tekstur");
    }
    const float kx = (float)R.w / (float)R.gw, ky = (float)R.h / (float)R.gh;
    memcpy(R.vp, c.viewport, sizeof(R.vp));
    R.sv[0] = (int)lrintf((float)R.vp[0] * kx); R.sv[1] = (int)lrintf((float)R.vp[1] * ky);
    R.sv[2] = (int)lrintf((float)R.vp[2] * kx); R.sv[3] = (int)lrintf((float)R.vp[3] * ky);
    R.whole = whole;

    PlainState();
    gl.glDepthMask(GL_TRUE);
    static const float zero[4] = { 0, 0, 0, 0 }, one = 1.0f;
    for(int i = 0; i < 4; ++i) gl.glClearBufferfv(GL_COLOR, i, zero);
    gl.glClearBufferfv(GL_DEPTH, 0, &one);
    gl.glViewport(R.sv[0], R.sv[1], R.sv[2], R.sv[3]);
    R.world = true; R.lit = false;
    ++s_Worlds;
}

// skala < 1: game mengatur viewport ukuran penuh, dikecilkan selama FBO dunia terpasang
void (*O_Viewport)(GLint, GLint, GLsizei, GLsizei);
void H_Viewport(GLint x, GLint y, GLsizei w, GLsizei h)
{
    if(R.world)
    {
        GLint fb = 0; gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &fb);
        if((GLuint)fb == R.fb)
        {
            const float kx = (float)R.w / (float)R.gw, ky = (float)R.h / (float)R.gh;
            x = (GLint)lrintf((float)x * kx); y = (GLint)lrintf((float)y * ky);
            w = (GLsizei)lrintf((float)w * kx); h = (GLsizei)lrintf((float)h * ky);
        }
    }
    O_Viewport(x, y, w, h);
}
// state game yang ikut berubah selama dunia (di luar penjaga state pass): viewport & rumus campuran
void WorldState(const pass::Context&, void*)
{
    if(!R.world) return;
    if(s_Scaled) gl.glViewport(R.sv[0], R.sv[1], R.sv[2], R.sv[3]);
    GLint zw = 1; gl.glGetIntegerv(GL_DEPTH_WRITEMASK, &zw);
    s_Blend.on = gl.glIsEnabled(GL_BLEND); s_Blend.zw = zw != 0;
    OnBlendFunc();
}
void GameState(const pass::Context&, void*)
{
    if(R.world) return;
    if(s_Scaled && R.vp[2]) gl.glViewport(R.vp[0], R.vp[1], R.vp[2], R.vp[3]);
    GLint s = GL_ONE, d = GL_ZERO;
    gl.glGetIntegerv(GL_BLEND_SRC_RGB, &s); gl.glGetIntegerv(GL_BLEND_DST_RGB, &d);
    gl.glBlendFuncSeparate((GLenum)s, (GLenum)d, (GLenum)s, (GLenum)d);
}

void SetTex(Prog& p)
{
    Set4(p, "uTex", (float)R.sv[0] / (float)R.w, (float)R.sv[1] / (float)R.h, (float)R.sv[2] / (float)R.w, (float)R.sv[3] / (float)R.h);
}

float Dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// data frame lalu masih berlaku untuk kamera cam? (ganti adegan = lompat)
bool PrevUsable(const CamInfo& cam)
{
    const CamInfo& q = R.prev;
    const float d[3] = { q.pos[0] - cam.pos[0], q.pos[1] - cam.pos[1], q.pos[2] - cam.pos[2] };
    return R.prevOk && Dot(d, d) < 15.0f * 15.0f && Dot(q.f, cam.f) > 0.5f;
}

// cahaya dunia, sekali per piksel
void LightNow(const pass::Context& c, const CamInfo& cam)
{
    gpuprof::Scope prof(s_SegLight);
    R.cur.cam = cam;
    Prog& p = LightProg();
    if(!R.fetch)
    {
        // gambar baru dipasang ke FBO game untuk efek sesudah ini; 4 data dilepas supaya bisa dibaca
        gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R.fb);
        gl.glDrawBuffers(1, kBufs);
        Attach(kBufs[0], GL_TEXTURE, R.s[R.i]);
        for(int i = 1; i < 4; ++i) Attach(kBufs[i], GL_NONE, 0);
        BeginPass(R.sF[R.i], R.w, R.h);
        if(!R.whole) { static const float zero[4] = { 0, 0, 0, 0 }; gl.glClearBufferfv(GL_COLOR, 0, zero); }
    }
    PlainState();
    gl.glDepthMask(GL_FALSE);
    if(R.fetch) { gl.glEnable(GL_DEPTH_TEST); gl.glDepthFunc(GL_ALWAYS); }          // kedalaman ubin ikut "terpakai" di pass ini
    gl.glViewport(R.sv[0], R.sv[1], R.sv[2], R.sv[3]);
    ProgUse(p, c.contextSerial);
    const CamInfo& q = R.prev;
    const bool ok = PrevUsable(cam);
    Set4(p, "uProj", cam.n, cam.fz, 2.0f * cam.tx / (float)R.sv[2]);
    Set4(p, "uR", cam.r, cam.tx); Set4(p, "uU", cam.u, cam.ty); Set4(p, "uF", cam.f, 0);
    Set4(p, "uPC", q.pos[0] - cam.pos[0], q.pos[1] - cam.pos[1], q.pos[2] - cam.pos[2], ok ? 1.0f : 0.0f);
    if(ok)
    {
        const float pre = R.cur.ubo.misc[0], k = R.prevPre > 0.0f ? pre / R.prevPre : 1.0f;
        Set4(p, "uPR", q.r[0] / q.tx, q.r[1] / q.tx, q.r[2] / q.tx); Set4(p, "uPU", q.u[0] / q.ty, q.u[1] / q.ty, q.u[2] / q.ty); Set4(p, "uPF", q.f, k);
    }
    SetTex(p);
    SkyBind(p);
    BindTex(12, PostBlurred() ? PostBlurred() : R.s[R.i ^ 1]); BindTex(11, SkyRipples()); BindTex(7, R.half[R.hi]); BindTex(6, R.s[R.i ^ 1]); BindTex(5, SkyWaves());
    if(!R.fetch) { BindTex(4, R.depth); for(int i = 3; i >= 0; --i) BindTex(i, R.t[i]); }
    if(!R.vao) gl.glGenVertexArrays(1, &R.vao);
    gl.glBindVertexArray(R.vao);
    gl.glDrawArraysInstanced(GL_TRIANGLES, 0, 6, 12 * 8);
    R.lit = true;
    Select(ST_EFFECT);
}

void LightPass(const pass::Context& c, void* user)
{
    if(!R.world || R.lit || R.serial != c.contextSerial) return;
    LightNow(c, *(const CamInfo*)user);
}

// jarak & celah gelap dari kedalaman frame ini, untuk pantulan & cahaya frame berikutnya
void HalfPass(const pass::Context& c)
{
    gpuprof::Scope prof(s_SegHalf);
    const CamInfo& a = R.cur.cam; const CamInfo& q = R.prev;
    const bool ok = PrevUsable(a);
    ProgUse(s_Half, c.contextSerial);
    const int to = R.hi ^ 1;
    BeginPass(R.halfF[to], R.hw, R.hh);
    Set4(s_Half, "uProj", a.n, a.fz, a.tx, a.ty);
    SetTex(s_Half);
    Set4(s_Half, "uSize", (float)R.w, (float)R.h, 1.0f / (float)R.hw, 1.0f / (float)R.hh);
    Set4(s_Half, "uTime", (float)(R.n & 63u), ok ? 1.0f : 0.0f);
    if(ok)
    {
        const float d[3] = { a.pos[0] - q.pos[0], a.pos[1] - q.pos[1], a.pos[2] - q.pos[2] };
        const float* ax[3] = { q.r, q.u, q.f }; const float k[3] = { 1.0f / q.tx, 1.0f / q.ty, 1.0f };
        static const char* const nm[3] = { "uA0", "uA1", "uA2" };
        for(int i = 0; i < 3; ++i) Set4(s_Half, nm[i], Dot(ax[i], a.r) * k[i], Dot(ax[i], a.u) * k[i], Dot(ax[i], a.f) * k[i], Dot(ax[i], d) * k[i]);
    }
    BindTex(1, R.half[R.hi]); BindTex(0, R.depth);
    pass::DrawFullscreen();
    R.hi = to;
}

// sebelum efek akhir game: gambar jadi ke tekstur game
void FinalPass(const pass::Context& c, void*)
{
    if(!R.world || R.serial != c.contextSerial) return;
    if(!R.lit) LightNow(c, R.cur.cam);
    R.world = false;
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R.fb);
    if(R.fetch) gl.glInvalidateFramebuffer(GL_DRAW_FRAMEBUFFER, 3, kBufs + 1);          // data 2-4 sudah selesai dipakai: tidak ditulis ke memori
    RestoreGame();
    if(!R.restoredOk)
    {
        R.restoredOk = true;
        const GLenum st = gl.glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
        if(st != GL_FRAMEBUFFER_COMPLETE) Log("[dx] PERHATIAN: FBO game tidak lengkap sesudah dikembalikan (0x%X)", st);
    }
    PlainState();
    HalfPass(c);
    PostIn in = {};
    in.scene = R.s[R.i]; in.sw = R.w; in.sh = R.h;
    for(int i = 0; i < 4; ++i) in.view[i] = (float)R.vp[i];
    in.tex[0] = (float)R.sv[0] / (float)R.w; in.tex[1] = (float)R.sv[1] / (float)R.h; in.tex[2] = (float)R.sv[2] / (float)R.w; in.tex[3] = (float)R.sv[3] / (float)R.h;
    in.fbo = R.fb; in.whole = R.whole;
    PostRun(c, in);
    Select(ST_OFF);                                                  // HUD & menu: shader asli game
    R.prev = R.cur.cam; R.prevPre = R.cur.ubo.misc[0]; R.prevOk = true; R.i ^= 1; ++R.n;
    ++s_Finals;
}

void RenderSync(bool newContext)
{
    const unsigned serial = pass::ContextSerial();
    if(R.ubo && R.serial == serial && !newContext) return;
    memset(&R, 0, sizeof(R));                                       // konteks baru: semua nama GL lama tidak berlaku
    R.serial = serial;
    static const uint8_t zero[ST_COUNT * kStride] = {};
    GLint prev = 0; gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prev);
    gl.glGenBuffers(1, &R.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, R.ubo);
    gl.glBufferData(GL_UNIFORM_BUFFER, sizeof(zero), zero, GL_DYNAMIC_DRAW);       // nol = jalur asli sampai dunia pertama
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prev);
    R.stage = -1;
    Select(ST_OFF);
}

// ================================================================== thread game
bool s_InScene;

void OnProcess(const game::events::Info&, void*) { game::renderer::SkipReplaced(GetWorld().active); }

void OnSceneBefore(const game::events::Info& i, void*)
{
    if(i.sceneDepth != 1) return;
    if(!i.sceneArg) { pass::Emit(StageOff, nullptr, pass::KEEP_STATE); return; }     // peta pantulan game: shader asli
    Slot& f = s_Slots[s_SlotIdx++ & 7];
    memset(&f, 0, sizeof(f));
    game::camera::View v;
    f.active = GetWorld().active && game::camera::Read(&v) && v.valid;
    if(f.active) { f.cam = Camera(v); WorldFrame(v, f.ubo); f.rain = f.ubo.wet[0] > 0.02f; }
    f.rt = rt::Back();
    pass::Emit(WorldBegin, &f);
    if(f.active) pass::Emit(WorldState, nullptr, pass::KEEP_STATE);
    game::renderer::DeferWakes(f.active);
    s_InScene = true;
}

void OnSceneAfter(const game::events::Info& i, void*)
{
    if(i.sceneDepth != 1 || !i.sceneArg || !s_InScene) return;
    game::camera::View v;
    if(game::camera::Read(&v) && v.valid)                            // near kamera sudah dinaikkan RenderScene
    {
        CamInfo& c = s_Cams[s_CamIdx++ & 7];
        c = Camera(v);
        pass::Emit(LightPass, &c);
    }
    game::renderer::FlushWakes();
}

// efek akhir game, atau HUD kalau game melewatinya (layar memudar saat memuat)
void OnFinal(const game::events::Info&, void*)
{
    if(!s_InScene) return;
    s_InScene = false;
    pass::Emit(FinalPass, nullptr);
    pass::Emit(GameState, nullptr, pass::KEEP_STATE);
}

void DefineF(const char* n, float v) { char b[24]; snprintf(b, sizeof(b), "%.3f", v); shader::Define(n, b); }
void DefineI(const char* n, int v)   { char b[16]; snprintf(b, sizeof(b), "%d", v); shader::Define(n, b); }

} // namespace

bool RenderInit()
{
    DefineF("DX_RELIEF", g_Render.relief); DefineF("DX_AO", g_Render.ao); DefineI("DX_SSR", g_Render.ssr ? 1 : 0);
    DefineI("DX_SSR_STEPS", g_Render.ssrSteps); DefineI("DX_CLOUD_STEPS", g_Render.cloudSteps);
    PostInit();
    frame::On(game::events::PROCESS_AFTER, OnProcess);
    if(!rt::Init() || !game::camera::Init()) { Log("[dx] layar dunia / kamera game tidak terbaca -> shader asli game"); return false; }
    s_Scale = g_Render.scale;
    if(s_Scale < 0.995f)
    {
        const uintptr_t slot = game::ImportSlot("glViewport");
        s_Scaled = slot && hook::Got("dx", "glViewport", slot, (void*)H_Viewport, (void**)&O_Viewport);
        if(!s_Scaled) { s_Scale = 1.0f; Log("[dx] glViewport game tidak bisa di-hook -> resolusi penuh"); }
    }
    else s_Scale = 1.0f;
    s_SegLight = gpuprof::Segment("pass cahaya (sekali per piksel)", gpuprof::SHADING);
    s_SegHalf = gpuprof::Segment("jarak & celah gelap");
    pass::AddSync(RenderSync);
    shader::SetBinding(shader::BLOCK_WORLD, FRAME_BINDING);
    game::rq::OnState({ OnDepthWrite, OnBlend, OnBlendFunc });
    SkyInit();
    frame::On(game::events::SCENE_BEFORE, OnSceneBefore);
    frame::On(game::events::SCENE_AFTER, OnSceneAfter);
    frame::On(game::events::POST_BEFORE, OnFinal);
    frame::On(game::events::HUD_BEFORE, OnFinal);
    Log("[dx] aktif: skala %.2f, pantulan %s (%d langkah), celah gelap %.1f, timbul %.1f, awan %d langkah, pendar %.2f, FXAA %s", s_Scale,
        g_Render.ssr ? "layar" : "langit saja", g_Render.ssrSteps, g_Render.ao, g_Render.relief, g_Render.cloudSteps, g_Post.bloom, g_Post.fxaa ? "ya" : "tidak");
    return true;
}

void RenderLogSummary()
{
    Log("[dx] %llu dunia, %llu gambar jadi, %llu terputus%s | %dx%d, 128 bit per piksel %s", (unsigned long long)s_Worlds, (unsigned long long)s_Finals,
        (unsigned long long)s_Late, R.failed ? ", GAGAL (lihat di atas)" : "", R.w, R.h, R.fetch ? "di ubin GPU" : "lewat tekstur");
    SkyLogSummary();
}

} // namespace iris::dx
