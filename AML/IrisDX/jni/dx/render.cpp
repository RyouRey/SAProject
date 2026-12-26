// render.cpp - lihat render.h
#include "dx/render.h"
#include "core/frame.h"
#include "core/gpuprof.h"
#include "dx/env.h"
#include "dx/gpu.h"
#include "dx/post.h"
#include "dx/sky.h"
#include "game/camera.h"
#include "game/reflmap.h"
#include "game/rendertarget.h"
#include "game/sym.h"
#include "platform/hook.h"
#include "platform/iris.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace iris::dx {

RenderSettings g_Render;
SceneSettings  g_Scene;

static const cfg::Key kRenderKeys[] =
{
    cfg::Float("Scale", &g_Render.scale, 1.0f, 0.5f, 1.0f, 0.05f, cfg::RESTART, "Skala resolusi dunia",
               "1.0 = resolusi penuh. 0.75 = seperti SA_DOX (dunia digambar 75%, jauh lebih ringan, sedikit lebih lembut). HUD tetap tajam"),
};
const cfg::Section kRenderSection = { "Render", "Resolusi gambar dunia.", kRenderKeys, IRIS_COUNTOF(kRenderKeys) };

static const cfg::Key kSceneKeys[] =
{
    cfg::Bool("Reflections", &g_Scene.ssr, true, cfg::RESTART, "Pantulan layar",
              "mobil, jalan basah, genangan & air memantulkan benda di layar. 0 = hanya langit (lebih ringan)"),
    cfg::Int("ReflectionSteps", &g_Scene.ssrSteps, 20, 6, 48, cfg::RESTART, "Ketelitian pantulan", "langkah pencarian pantulan per piksel (SA_DOX: 32)"),
    cfg::Float("AO", &g_Scene.ao, 1.0f, 0.0f, 2.0f, 0.1f, cfg::RESTART, "Celah gelap", "sudut & celah menggelap (SSAO). 0 = mati (lebih ringan)"),
    cfg::Int("AOSteps", &g_Scene.aoSteps, 10, 4, 24, cfg::RESTART, "Ketelitian celah gelap", "sampel per piksel (SA_DOX: 13)"),
    cfg::Int("CloudSteps", &g_Scene.cloudSteps, 40, 12, 96, cfg::RESTART, "Ketelitian awan", "langkah per piksel peta awan (SA_DOX: 80)"),
    cfg::Float("Relief", &g_Scene.relief, 1.0f, 0.0f, 3.0f, 0.1f, cfg::RESTART, "Timbul lantai",
               "kerikil & retakan jalan jadi timbul, dibaca dari gambar teksturnya sendiri. 0 = rata"),
    cfg::Float("Specular", &g_Scene.spec, 1.0f, 0.0f, 3.0f, 0.1f, cfg::RESTART, "Kilau matahari", "kilau matahari di jalan, mobil, dan air"),
    cfg::Float("Puddles", &g_Scene.puddle, 1.0f, 0.0f, 1.8f, 0.1f, cfg::RESTART, "Genangan", "luas genangan saat hujan"),
    cfg::Float("Foam", &g_Scene.foam, 1.0f, 0.0f, 2.0f, 0.1f, cfg::RESTART, "Busa air", "busa di tepi pantai & sekitar benda di air"),
    cfg::Float("TreeSway", &g_Scene.sway, 1.0f, 0.0f, 3.0f, 0.1f, cfg::RESTART, "Daun bergoyang", "goyangan daun & palem menurut angin game. 0 = diam"),
    cfg::Bool("CarDrops", &g_Scene.carDrops, true, cfg::RESTART, "Tetes air di mobil", "butir air di badan & kaca mobil saat hujan"),
};
const cfg::Section kSceneSection = { "Scene", "Efek di dunia.", kSceneKeys, IRIS_COUNTOF(kSceneKeys) };

namespace {

namespace rt = game::rendertarget;

struct Slot { FrameUBO ubo; CamInfo cam; uintptr_t rt; bool active, rain; };

// lampiran asli FBO dunia game (dipasang lagi di akhir)
struct Orig { GLuint colour; GLenum depthType, stencilType; GLuint depth, stencil; };

struct Render
{
    unsigned serial;
    GLuint   ubo;
    bool     uboOn;                   // isi UBO sekarang: aktif
    bool     failed;                  // perangkat tidak mampu / shader gagal: jalur asli selamanya
    // target
    int      gw, gh, w, h;            // ukuran tekstur game & target (setelah skala)
    GLuint   gameTex;                 // tekstur game yang ukurannya sudah dibaca
    GLenum   colFmt;
    bool     stencil, checked;
    bool     restoredOk;              // FBO game sudah dicek lengkap sesudah dikembalikan
    GLuint   t[3], depth;             // 3 data per piksel + kedalaman
    GLuint   s[2], sF[2];             // layar IrisDX frame ini & frame lalu
    GLuint   lin, linF;               // jarak pandang (m), setengah ukuran
    // frame
    bool     world, scene;            // target terpasang; pass adegan sudah jalan
    GLuint   fb;
    Orig     orig;
    int      vp[4], sv[4];            // viewport game & setelah skala
    bool     whole;
    Slot     cur;
    int      i;                       // indeks layar frame ini
    CamInfo  prev;
    bool     prevOk;
};
Render R;
Prog s_Scene = { "scene", shader::NEED_LIGHTS, 0, 0, false, {}, 0 }, s_Depth = { "depth", 0, 0, 0, false, {}, 0 };
int  s_SegScene = -1;
bool s_Scaled;                        // hook glViewport terpasang
float s_Scale = 1.0f;
uint64_t s_Worlds, s_Finals, s_Late;
bool s_LoggedFb;

Slot     s_Slots[8]; uint32_t s_SlotIdx;
CamInfo  s_Cams[8];  uint32_t s_CamIdx;

// ================================================================== thread render
void Upload(const FrameUBO& u)
{
    GLint prev = 0; gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prev);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, R.ubo);
    gl.glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(FrameUBO), &u);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prev);
    R.uboOn = u.amb[3] > 0.5f;
}

void UboOff(const pass::Context& c, void*)
{
    if(!R.ubo || R.serial != c.contextSerial || !R.uboOn) return;
    static const FrameUBO zero = {};
    Upload(zero);
}

void FreeTargets()
{
    gl.glDeleteTextures(3, R.t); gl.glDeleteTextures(1, &R.depth); gl.glDeleteTextures(2, R.s); gl.glDeleteTextures(1, &R.lin);
    gl.glDeleteFramebuffers(2, R.sF); gl.glDeleteFramebuffers(1, &R.linF);
    memset(R.t, 0, sizeof(R.t)); R.depth = 0; memset(R.s, 0, sizeof(R.s)); memset(R.sF, 0, sizeof(R.sF)); R.lin = R.linF = 0;
    R.w = R.h = 0; R.checked = false; R.prevOk = false;
}

void MakeTargets(int w, int h, bool stencil)
{
    if(R.w) FreeTargets();
    if(!R.colFmt) R.colFmt = GL_R11F_G11F_B10F;
    gl.glActiveTexture(GL_TEXTURE0);
    R.t[0] = MakeTex(R.colFmt, w, h, GL_LINEAR);
    R.t[1] = MakeTex(GL_RGB10_A2, w, h, GL_NEAREST);
    R.t[2] = MakeTex(GL_RGBA8, w, h, GL_NEAREST);
    R.depth = MakeTex(stencil ? GL_DEPTH24_STENCIL8 : GL_DEPTH_COMPONENT24, w, h, GL_NEAREST);
    for(int i = 0; i < 2; ++i) { R.s[i] = MakeTex(R.colFmt, w, h, GL_LINEAR); R.sF[i] = MakeFbo(R.s[i]); }
    R.lin = MakeTex(GL_R32F, (w + 1) / 2, (h + 1) / 2, GL_NEAREST); R.linF = MakeFbo(R.lin);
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

const GLenum kBufs[3] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2 };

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
    Attach(GL_COLOR_ATTACHMENT0, GL_TEXTURE, R.orig.colour);
    Attach(GL_COLOR_ATTACHMENT1, GL_NONE, 0); Attach(GL_COLOR_ATTACHMENT2, GL_NONE, 0);
    if(R.stencil) gl.glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
    Attach(GL_DEPTH_ATTACHMENT, R.orig.depthType, R.orig.depth);
    if(R.orig.stencilType) Attach(GL_STENCIL_ATTACHMENT, R.orig.stencilType, R.orig.stencil);
}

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
    // semua pass harus jadi sebelum dunia dialihkan (gagal = jalur asli, bukan layar hitam)
    if(!ProgUse(s_Scene, c.contextSerial) || !ProgUse(s_Depth, c.contextSerial)) { R.failed = true; return false; }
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
    if(!f.active || !Ready(c, f)) { UboOff(c, nullptr); return; }
    R.cur = f;
    Upload(f.ubo);
    SkyPrepare(c, f.rain);

    // 3 target & kedalaman IrisDX menggantikan lampiran game; isi lama (gradien langit game) tidak dipakai
    R.fb = c.drawFbo;
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R.fb);
    const bool whole = c.viewport[0] == 0 && c.viewport[1] == 0 && c.viewport[2] == R.gw && c.viewport[3] == R.gh;
    pass::Discard(whole ? 1 : 0, true, pass::FBO_DRAW);
again:
    for(int i = 0; i < 3; ++i) Attach(kBufs[i], GL_TEXTURE, R.t[i]);
    AttachDepth(R.depth);
    gl.glDrawBuffers(3, kBufs);
    if(!R.checked)
    {
        GLenum st = gl.glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER), err = gl.glGetError();
        if(st == GL_FRAMEBUFFER_COMPLETE && !err)
        {
            // target pass sendiri
            for(int i = 0; i < 3 && st == GL_FRAMEBUFFER_COMPLETE; ++i)
            {
                gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, i < 2 ? R.sF[i] : R.linF);
                st = gl.glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
            }
            gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R.fb);
        }
        if(st != GL_FRAMEBUFFER_COMPLETE || err)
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
            Log("[dx] GAGAL: 3 target %dx%d ditolak driver (0x%X, 0x%X) -> shader asli game", w, h, st, err);
            FreeTargets();
            R.failed = true;
            UboOff(c, nullptr);
            return;
        }
        R.checked = true;
        Log("[dx] dunia: FBO %u %dx%d -> %dx%d, 3 data per piksel (warna %s, arah RGB10A2, jenis RGBA8 = %d bit) + kedalaman 24 bit%s",
            R.fb, R.gw, R.gh, R.w, R.h, R.colFmt == GL_R11F_G11F_B10F ? "R11G11B10F" : "RGBA16F", R.colFmt == GL_R11F_G11F_B10F ? 96 : 128,
            R.stencil ? " + stensil" : "");
    }
    const float kx = (float)R.w / (float)R.gw, ky = (float)R.h / (float)R.gh;
    memcpy(R.vp, c.viewport, sizeof(R.vp));
    R.sv[0] = (int)lrintf((float)R.vp[0] * kx); R.sv[1] = (int)lrintf((float)R.vp[1] * ky);
    R.sv[2] = (int)lrintf((float)R.vp[2] * kx); R.sv[3] = (int)lrintf((float)R.vp[3] * ky);
    R.whole = whole;

    gl.glDisable(GL_SCISSOR_TEST); gl.glDisable(GL_BLEND); gl.glDisable(GL_CULL_FACE); gl.glDisable(GL_STENCIL_TEST);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl.glDepthMask(GL_TRUE);
    static const float zero[4] = { 0, 0, 0, 0 }, one = 1.0f;
    for(int i = 0; i < 3; ++i) gl.glClearBufferfv(GL_COLOR, i, zero);
    gl.glClearBufferfv(GL_DEPTH, 0, &one);
    gl.glDisable(GL_DEPTH_TEST);
    gl.glViewport(R.sv[0], R.sv[1], R.sv[2], R.sv[3]);
    const float view[4] = { (float)R.sv[0], (float)R.sv[1], (float)R.sv[2], (float)R.sv[3] };
    SkyDraw(c, view, f.cam.r, f.cam.u, f.cam.f, f.cam.tx, f.cam.ty);
    R.world = true; R.scene = false;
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
void ViewportScaled(const pass::Context&, void*) { if(R.world) gl.glViewport(R.sv[0], R.sv[1], R.sv[2], R.sv[3]); }
void ViewportFull(const pass::Context&, void* user) { if(R.vp[2] && !R.world) { (void)user; gl.glViewport(R.vp[0], R.vp[1], R.vp[2], R.vp[3]); } }

void SceneNow(const pass::Context& c, const CamInfo& cam)
{
    gpuprof::Scope prof(s_SegScene);
    R.cur.cam = cam;
    // layar baru dipasang ke FBO game untuk efek sesudah ini; target dunia dilepas supaya bisa dibaca
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R.fb);
    gl.glDrawBuffers(1, kBufs);
    Attach(GL_COLOR_ATTACHMENT0, GL_TEXTURE, R.s[R.i]);
    Attach(GL_COLOR_ATTACHMENT1, GL_NONE, 0); Attach(GL_COLOR_ATTACHMENT2, GL_NONE, 0);

    gl.glDisable(GL_SCISSOR_TEST); gl.glDisable(GL_BLEND); gl.glDisable(GL_DEPTH_TEST); gl.glDisable(GL_CULL_FACE); gl.glDisable(GL_STENCIL_TEST);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    ProgUse(s_Depth, c.contextSerial);
    BeginPass(R.linF, (R.w + 1) / 2, (R.h + 1) / 2);
    Set4(s_Depth, "uProj", cam.n, cam.fz);
    BindTex(0, R.depth);
    pass::DrawFullscreen();

    ProgUse(s_Scene, c.contextSerial);
    BeginPass(R.sF[R.i], R.w, R.h);
    if(!R.whole) { static const float zero[4] = { 0, 0, 0, 0 }; gl.glClearBufferfv(GL_COLOR, 0, zero); }
    gl.glViewport(R.sv[0], R.sv[1], R.sv[2], R.sv[3]);
    Prog& p = s_Scene;
    Set4(p, "uView", (float)R.sv[0], (float)R.sv[1], 1.0f / (float)R.sv[2], 1.0f / (float)R.sv[3]);
    Set4(p, "uTex", (float)R.sv[0] / (float)R.w, (float)R.sv[1] / (float)R.h, (float)R.sv[2] / (float)R.w, (float)R.sv[3] / (float)R.h);
    Set4(p, "uProj", cam.n, cam.fz, cam.tx, cam.ty);
    Set4(p, "uR", cam.r, 0); Set4(p, "uU", cam.u, 0); Set4(p, "uF", cam.f, 0);
    // layar frame lalu untuk pantulan; kamera melompat (ganti adegan) -> tidak dipakai
    const CamInfo& q = R.prevOk ? R.prev : cam;
    const float d[3] = { q.pos[0] - cam.pos[0], q.pos[1] - cam.pos[1], q.pos[2] - cam.pos[2] };
    const bool ok = R.prevOk && d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < 15.0f * 15.0f && q.f[0] * cam.f[0] + q.f[1] * cam.f[1] + q.f[2] * cam.f[2] > 0.5f;
    Set4(p, "uPC", d, ok ? 1.0f : 0.0f);
    Set4(p, "uPR", q.r[0] / q.tx, q.r[1] / q.tx, q.r[2] / q.tx); Set4(p, "uPU", q.u[0] / q.ty, q.u[1] / q.ty, q.u[2] / q.ty); Set4(p, "uPF", q.f, 0);
    SkyBind(p);
    BindTex(7, R.lin); BindTex(6, SkyRipples()); BindTex(5, SkyWaves()); BindTex(4, R.s[R.i ^ 1]);
    BindTex(3, R.depth); BindTex(2, R.t[2]); BindTex(1, R.t[1]); BindTex(0, R.t[0]);
    static GLuint vao; static unsigned vaoSerial;
    if(!vao || vaoSerial != c.contextSerial) { gl.glGenVertexArrays(1, &vao); vaoSerial = c.contextSerial; }
    gl.glBindVertexArray(vao);
    gl.glDrawArraysInstanced(GL_TRIANGLES, 0, 6, 12 * 8);
    R.scene = true;
}

void ScenePass(const pass::Context& c, void* user)
{
    if(!R.world || R.scene || R.serial != c.contextSerial) return;
    SceneNow(c, *(const CamInfo*)user);
}

// sebelum efek akhir game: gambar jadi ke tekstur game
void FinalPass(const pass::Context& c, void*)
{
    if(!R.world || R.serial != c.contextSerial) return;
    if(!R.scene) SceneNow(c, R.cur.cam);
    R.world = false;
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R.fb);
    if(!PostNeedsDepth()) pass::Discard(0, true, pass::FBO_DRAW);          // kedalaman dunia tidak dipakai lagi
    RestoreGame();
    if(!R.restoredOk)
    {
        R.restoredOk = true;
        const GLenum st = gl.glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
        if(st != GL_FRAMEBUFFER_COMPLETE) Log("[dx] PERHATIAN: FBO game tidak lengkap sesudah dikembalikan (0x%X)", st);
    }
    PostIn in = {};
    in.scene = R.s[R.i]; in.lin = R.lin; in.depth = R.depth; in.sw = R.w; in.sh = R.h;
    for(int i = 0; i < 4; ++i) in.view[i] = (float)R.vp[i];
    in.tex[0] = (float)R.sv[0] / (float)R.w; in.tex[1] = (float)R.sv[1] / (float)R.h; in.tex[2] = (float)R.sv[2] / (float)R.w; in.tex[3] = (float)R.sv[3] / (float)R.h;
    in.fbo = R.fb; in.whole = R.whole;
    in.cam = R.cur.cam; in.prev = R.prev; in.prevOk = R.prevOk; in.frame = &R.cur.ubo;
    PostRun(c, in);
    R.prev = R.cur.cam; R.prevOk = true; R.i ^= 1;
    ++s_Finals;
}

void RenderSync(bool newContext)
{
    const unsigned serial = pass::ContextSerial();
    if(R.ubo && R.serial == serial && !newContext) return;
    memset(&R, 0, sizeof(R));                                       // konteks baru: semua nama GL lama tidak berlaku
    R.serial = serial;
    static const FrameUBO zero = {};
    GLint prev = 0; gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prev);
    gl.glGenBuffers(1, &R.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, R.ubo);
    gl.glBufferData(GL_UNIFORM_BUFFER, sizeof(FrameUBO), &zero, GL_DYNAMIC_DRAW);      // nol = jalur asli sampai dunia pertama
    gl.glBindBufferBase(GL_UNIFORM_BUFFER, FRAME_BINDING, R.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prev);
}

// ================================================================== thread game
bool s_InScene;

void OnProcess(const game::events::Info&, void*)
{
    game::State s;
    game::Capture(&s);
    EnvUpdate(s);
    game::reflmap::SkipReflections(GetEnv().active);
}

void OnSceneBefore(const game::events::Info& i, void*)
{
    if(i.sceneDepth != 1) return;
    if(!i.sceneArg) { pass::Emit(UboOff, nullptr, pass::KEEP_STATE); return; }     // peta pantulan game: shader asli
    Slot& f = s_Slots[s_SlotIdx++ & 7];
    memset(&f, 0, sizeof(f));
    const Env& e = GetEnv();
    game::camera::View v;
    f.active = e.active && game::camera::Read(&v) && v.valid;
    if(f.active) { f.cam = Camera(v); EnvFrame(v, f.ubo); f.rain = f.ubo.rain[0] > 0.02f; }
    f.rt = rt::Back();
    pass::Emit(WorldBegin, &f);
    if(s_Scaled) pass::Emit(ViewportScaled, nullptr, pass::KEEP_STATE);
    game::reflmap::DeferWakes(f.active);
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
        pass::Emit(ScenePass, &c);
    }
    game::reflmap::FlushWakes();
}

// efek akhir game, atau HUD kalau game melewatinya (layar memudar saat memuat)
void OnFinal(const game::events::Info&, void*)
{
    if(!s_InScene) return;
    s_InScene = false;
    pass::Emit(FinalPass, nullptr);
    if(s_Scaled) pass::Emit(ViewportFull, nullptr, pass::KEEP_STATE);
}

void DefineF(const char* n, float v) { char b[24]; snprintf(b, sizeof(b), "%.3f", v); shader::Define(n, b); }
void DefineI(const char* n, int v)   { char b[16]; snprintf(b, sizeof(b), "%d", v); shader::Define(n, b); }

} // namespace

bool RenderInit()
{
    DefineF("DX_RELIEF", g_Scene.relief); DefineF("DX_SWAY", g_Scene.sway); DefineF("DX_AO", g_Scene.ao); DefineF("DX_SPEC", g_Scene.spec);
    DefineF("DX_PUDDLE", g_Scene.puddle); DefineF("DX_FOAM", g_Scene.foam); DefineI("DX_SSR", g_Scene.ssr ? 1 : 0);
    DefineI("DX_SSR_STEPS", g_Scene.ssrSteps); DefineI("DX_AO_STEPS", g_Scene.aoSteps); DefineI("DX_CLOUD_STEPS", g_Scene.cloudSteps);
    DefineI("DX_CARDROPS", g_Scene.carDrops ? 1 : 0);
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
    s_SegScene = gpuprof::Segment("pass adegan (pantulan, celah gelap, lampu, air, kabut)", gpuprof::SHADING);
    game::reflmap::Install();
    pass::AddSync(RenderSync);
    shader::SetBinding(shader::BLOCK_WORLD, FRAME_BINDING);
    SkyInit();
    frame::On(game::events::SCENE_BEFORE, OnSceneBefore);
    frame::On(game::events::SCENE_AFTER, OnSceneAfter);
    frame::On(game::events::POST_BEFORE, OnFinal);
    frame::On(game::events::HUD_BEFORE, OnFinal);
    Log("[dx] aktif: skala %.2f, pantulan %s (%d langkah), celah gelap %.1f (%d), awan %d langkah, pendar %.2f, FXAA %s", s_Scale,
        g_Scene.ssr ? "layar" : "langit saja", g_Scene.ssrSteps, g_Scene.ao, g_Scene.aoSteps, g_Scene.cloudSteps, g_Post.bloom, g_Post.fxaa ? "ya" : "tidak");
    return true;
}

void RenderLogSummary()
{
    Log("[dx] %llu dunia, %llu gambar jadi, %llu terputus%s | %dx%d", (unsigned long long)s_Worlds, (unsigned long long)s_Finals,
        (unsigned long long)s_Late, R.failed ? ", GAGAL (lihat di atas)" : "", R.w, R.h);
    SkyLogSummary();
}

} // namespace iris::dx
