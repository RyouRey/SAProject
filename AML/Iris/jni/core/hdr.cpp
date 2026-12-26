// hdr.cpp - lihat hdr.h
#include "core/hdr.h"
#include "core/frame.h"
#include "core/gpuprof.h"
#include "core/shader.h"
#include "game/rendertarget.h"
#include "platform/gl.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <string.h>

namespace iris::hdr {

namespace {

namespace rt = game::rendertarget;

struct FrameUBO { float hdr[4]; float bloom[4]; };   // blok CoreFrame (std140)

struct State
{
    unsigned serial;             // konteks UBO
    GLuint   ubo;
    float    last[4];
    // program resolve (per konteks)
    unsigned progSerial;
    bool     progFailed;
    GLuint   progResolve;
    GLint    rParams, rSize, rRaysOn, rSunT, rSunE, rVW, rOpt, rAur, rNF, rStreak, rVig, rPurk;
    // RT dunia game
    GLuint   rtTex, failTex;
    GLenum   rtFmt, origFmt;
    int      rtW, rtH;
    bool     on;                 // frame ini menulis HDR
    bool     loggedNoRT, loggedFb;
    GLuint   loggedFbo;
    // salinan adegan
    GLuint   sceneTex, sceneFbo;
    int      sw, sh;
    bool     sceneFailed;
};
State H;

constexpr int kMaxFn = 8;
WorldFn    s_Begin[kMaxFn];  int s_NBegin;
WorldEndFn s_End[kMaxFn];    int s_NEnd;
StageFn    s_Stage[kMaxFn];  int s_NStage;  int s_StageSeg[kMaxFn];
AfterFn    s_After[kMaxFn];  int s_NAfter;  int s_AfterSeg[kMaxFn];
int        s_SegCompose = -1, s_SegResolve = -1;
ComposeFn  s_Compose;

bool     s_Active, s_Scene, s_WasOn;
uint64_t s_Frames, s_SceneOn, s_Resolved, s_Composed;

template<typename T> void Add(T* list, int& n, T fn, int* seg = nullptr, const char* prof = nullptr)
{
    for(int i = 0; i < n; ++i) if(list[i] == fn) return;
    if(n >= kMaxFn) return;
    if(seg) seg[n] = gpuprof::Segment(prof);
    list[n++] = fn;
}

bool s_Water;

void UboWrite(float on)
{
    const float p[8] = { on, 0.98f, on > 0.0f && s_Water ? 1.0f : 0.0f, 0, 0, 0, 0, 0 };      // y = batas balik kurva (PHYS_HDR_INV_LIMIT), informasi
    gl.glBindBuffer(GL_UNIFORM_BUFFER, H.ubo);
    gl.glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(p), p);
    gl.glBindBufferBase(GL_UNIFORM_BUFFER, UBO_BINDING, H.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, 0);
    memcpy(H.last, p, sizeof(H.last));
}

const char* FmtName(GLenum f)
{
    switch(f)
    {
        case GL_RGB8: return "RGB8"; case GL_RGBA8: return "RGBA8"; case GL_RGB565: return "RGB565";
        case GL_RGBA16F: return "RGBA16F"; case GL_R11F_G11F_B10F: return "R11F_G11F_B10F";
        case GL_RGB: return "RGB"; case GL_RGBA: return "RGBA";
    }
    return "?";
}
bool IsFloat(GLenum f) { return f == GL_RGBA16F || f == GL_R11F_G11F_B10F; }

bool EnsureProgram(unsigned serial)
{
    if(H.progSerial == serial && H.progResolve) return true;
    if(H.progSerial == serial && H.progFailed) return false;
    H.progSerial = serial; H.progFailed = true; H.progResolve = 0;
    shader::Program pg; SB err;
    int r = shader::ComposePass("hdr_resolve", 0, pg, err);
    char log[1024] = {};
    if(r == 1) H.progResolve = pass::CompileProgram(pg.vs, pg.fs, log, sizeof(log));
    shader::ProgramFree(pg);
    if(!H.progResolve)
    {
        Log("[HDR] hdr_resolve %s: %s -> RT dunia tetap 8 bit", r == 1 ? "gagal compile/link" : "tidak tersusun",
            r == 1 ? log : err.c_str());
        return false;
    }
    GLuint p = H.progResolve;
    H.rParams = gl.glGetUniformLocation(p, "uParams"); H.rSize = gl.glGetUniformLocation(p, "uSize");
    H.rRaysOn = gl.glGetUniformLocation(p, "uRaysOn");
    H.rSunT = gl.glGetUniformLocation(p, "uSunT"); H.rSunE = gl.glGetUniformLocation(p, "uSunE");
    H.rVW = gl.glGetUniformLocation(p, "uVW"); H.rOpt = gl.glGetUniformLocation(p, "uOpt");
    H.rAur = gl.glGetUniformLocation(p, "uAur"); H.rNF = gl.glGetUniformLocation(p, "uNF");
    H.rStreak = gl.glGetUniformLocation(p, "uStarL"); H.rVig = gl.glGetUniformLocation(p, "uVig");
    H.rPurk = gl.glGetUniformLocation(p, "uPurk");
    H.progFailed = false;
    return true;
}

// tekstur warna FBO gambar sekarang -> format float (sekali per tekstur). FBO harus terikat sebagai DRAW.
bool EnsureFloatRT(GLuint fb)
{
    GLint type = 0, name = 0;
    gl.glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &type);
    if(type != GL_TEXTURE)
    {
        if(!H.loggedNoRT) { Log("[HDR] warna FBO %u bukan tekstur (0x%X) -> RT dunia tetap 8 bit", fb, type); H.loggedNoRT = true; }
        return false;
    }
    gl.glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &name);
    if((GLuint)name == H.rtTex && IsFloat(H.rtFmt)) return true;
    if((GLuint)name == H.failTex) return false;

    GLint act = 0, prevTex = 0;
    gl.glGetIntegerv(GL_ACTIVE_TEXTURE, &act);
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
    gl.glBindTexture(GL_TEXTURE_2D, (GLuint)name);
    GLint w = 0, h = 0, fmt = 0, immut = 0;
    while(gl.glGetError() != 0) {}
    gl.glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
    gl.glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
    gl.glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &fmt);
    gl.glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_IMMUTABLE_FORMAT, &immut);
    bool ok = false;
    if(IsFloat((GLenum)fmt)) ok = true;
    else if(immut || w < 16 || h < 16 || gl.glGetError() != 0)
        Log("[HDR] tekstur RT %d (%dx%d %s%s) tidak bisa diganti -> RT dunia tetap 8 bit", name, w, h, FmtName((GLenum)fmt),
            immut ? ", immutable" : "");
    else
    {
        static const struct { GLenum fmt, pix; } kTry[] = { { GL_RGBA16F, GL_RGBA }, { GL_R11F_G11F_B10F, GL_RGB } };
        for(const auto& t : kTry)
        {
            gl.glTexImage2D(GL_TEXTURE_2D, 0, (GLint)t.fmt, w, h, 0, t.pix, GL_HALF_FLOAT, nullptr);
            if(gl.glGetError() == 0 && gl.glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE)
            {
                Log("[HDR] render target dunia: FBO %u tekstur %d %dx%d %s -> %s%s", fb, name, w, h, FmtName((GLenum)fmt),
                    FmtName(t.fmt), t.fmt == GL_R11F_G11F_B10F ? " (presisi warna lebih rendah)" : "");
                H.origFmt = (GLenum)fmt; fmt = (GLint)t.fmt; ok = true;
                break;
            }
        }
        if(!ok)
        {
            // kembalikan format semula supaya game tetap jalan seperti biasa
            bool rgba = fmt == GL_RGBA8 || fmt == GL_RGBA;
            gl.glTexImage2D(GL_TEXTURE_2D, 0, rgba ? GL_RGBA : GL_RGB, w, h, 0, rgba ? GL_RGBA : GL_RGB, GL_UNSIGNED_BYTE, nullptr);
            while(gl.glGetError() != 0) {}
            Log("[HDR] GAGAL: RT float (RGBA16F / R11F_G11F_B10F) tidak bisa dipakai FBO %u -> format semula dikembalikan", fb);
        }
    }
    gl.glBindTexture(GL_TEXTURE_2D, (GLuint)prevTex);
    gl.glActiveTexture((GLenum)act);
    if(ok) { H.rtTex = (GLuint)name; H.rtFmt = (GLenum)fmt; H.rtW = w; H.rtH = h; }
    else H.failTex = (GLuint)name;
    return ok;
}

void FreeScene()
{
    if(H.sceneTex) gl.glDeleteTextures(1, &H.sceneTex);
    if(H.sceneFbo) gl.glDeleteFramebuffers(1, &H.sceneFbo);
    H.sceneTex = H.sceneFbo = 0; H.sw = H.sh = 0;
}

bool EnsureScene(int w, int h)
{
    if(H.sceneTex && H.sw == w && H.sh == h) return true;
    if(H.sceneFailed && H.sw == w && H.sh == h) return false;
    FreeScene();
    H.sw = w; H.sh = h; H.sceneFailed = true;
    while(gl.glGetError() != 0) {}
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glGenTextures(1, &H.sceneTex);
    gl.glBindTexture(GL_TEXTURE_2D, H.sceneTex);
    gl.glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA16F, w, h);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.glGenFramebuffers(1, &H.sceneFbo);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, H.sceneFbo);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, H.sceneTex, 0);
    GLenum db = GL_COLOR_ATTACHMENT0;
    gl.glDrawBuffers(1, &db);
    bool ok = gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    GLenum e = gl.glGetError();
    if(!ok || e)
    {
        Log("[HDR] GAGAL: salinan adegan RGBA16F %dx%d tidak lengkap (0x%X) -> resolve dilewati", w, h, e);
        FreeScene(); H.sw = w; H.sh = h;
        return false;
    }
    H.sceneFailed = false;
    Log("[HDR] salinan adegan %dx%d RGBA16F", w, h);
    return true;
}

// ---- thread render
// awal dunia (KEEP_STATE): FBO gambar = FBO backTarget & float -> shader menulis HDR
void ScenePass(const pass::Context& c, void* user)
{
    if(!H.ubo || H.serial != c.contextSerial) return;
    unsigned mainFb = rt::Framebuffer((uintptr_t)user);
    bool ok = false;
    if(c.drawFbo && c.drawFbo == mainFb) ok = EnsureProgram(c.contextSerial) && EnsureFloatRT(c.drawFbo);
    else if(!H.loggedFb || H.loggedFbo != c.drawFbo)
    {
        Log("[HDR] dunia digambar ke FBO %u, render target dunia game FBO %u -> frame ini 8 bit", c.drawFbo, mainFb);
        H.loggedFb = true; H.loggedFbo = c.drawFbo;
    }
    H.on = ok;
    UboWrite(ok ? 1.0f : 0.0f);
    if(!ok) return;
    ++s_SceneOn;
    for(int i = 0; i < s_NBegin; ++i) s_Begin[i](c, H.rtW, H.rtH);
}

void WorldEnd(const pass::Context& c)
{
    for(int i = 0; i < s_NEnd; ++i) s_End[i](c);
}

void OffPass(const pass::Context& c, void*)
{
    WorldEnd(c);
    if(!H.ubo || H.serial != c.contextSerial) return;
    H.on = false;
    UboWrite(0.0f);
}

void SetResolveUniforms(const ResolveInputs& in, const Scene& s)
{
    float rp[4] = { in.bloom, 0.0f, (float)s.vx, (float)s.vy }, rs[4] = { 1.0f / (float)s.w, 1.0f / (float)s.h, 0, 0 };
    gl.glUniform4fv(H.rParams, 1, rp); gl.glUniform4fv(H.rSize, 1, rs);
    gl.glUniform1f(H.rRaysOn, in.rays ? 1.0f : 0.0f);
    float st[4]; memcpy(st, in.sunT, sizeof(st)); st[3] = (in.layerTex ? 1.0f : 0.0f) + (in.sceneAlpha ? 2.0f : 0.0f);
    gl.glUniform4fv(H.rSunT, 1, st); gl.glUniform4fv(H.rSunE, 1, in.sunE); gl.glUniform4fv(H.rVW, 1, in.vw);
    gl.glUniform4fv(H.rOpt, 1, in.opt); gl.glUniform4fv(H.rAur, 1, in.aur); gl.glUniform4fv(H.rNF, 1, in.nf);
    const float stl[4] = { in.starburst, 0, 0, 0 };
    gl.glUniform4fv(H.rStreak, 1, stl);
    gl.glUniform4fv(H.rVig, 1, in.vig); gl.glUniform4fv(H.rPurk, 1, in.purk);
    const GLuint tex[6] = { s.sceneTex, in.bloomTex, in.raysTex, in.streakTex, in.depthTex, in.layerTex };
    for(int i = 0; i < 6; ++i) { gl.glActiveTexture(GL_TEXTURE0 + i); gl.glBindTexture(GL_TEXTURE_2D, tex[i] ? tex[i] : s.sceneTex); }
    gl.glActiveTexture(GL_TEXTURE0);
}

// sebelum post-effect game (penjaga state aktif): adegan -> tahap post -> resolve ke RT dunia
void PostPass(const pass::Context& c, void*)
{
    WorldEnd(c);
    if(!H.ubo || H.serial != c.contextSerial) return;
    if(!H.on) { UboWrite(0.0f); return; }
    H.on = false;
    UboWrite(0.0f);
    GLint name = 0;
    gl.glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &name);
    int vx = c.viewport[0], vy = c.viewport[1], w = c.viewport[2], h = c.viewport[3];
    if((GLuint)name != H.rtTex || w < 16 || h < 16) return;
    if(!EnsureScene(w, h))
    {
        // tanpa resolve isi RT tetap HDR: RT ini tidak dipakai lagi di konteks ini (kembali 8 bit mulai frame berikut)
        H.failTex = H.rtTex; H.rtTex = 0;
        return;
    }
    Scene s = { &c, c.drawFbo, H.rtTex, vx, vy, w, h, H.sceneTex, H.sceneFbo,
                vx == 0 && vy == 0 && w == H.rtW && h == H.rtH };
    gl.glDisable(GL_SCISSOR_TEST); gl.glDisable(GL_BLEND); gl.glDisable(GL_DEPTH_TEST);
    gl.glDisable(GL_CULL_FACE); gl.glDisable(GL_STENCIL_TEST);
    gl.glDepthMask(GL_FALSE);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

    // 1. adegan: cahaya deferred (core/gbuffer) atau salinan RT
    gpuprof::Scope prof(s_SegCompose);
    if(s_Compose && s_Compose(s)) ++s_Composed;
    else
    {
        gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, c.drawFbo);
        gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, H.sceneFbo);
        pass::Discard(1, false, pass::FBO_DRAW);
        gl.glBlitFramebuffer(vx, vy, vx + w, vy + h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    // 2. tahap post
    ResolveInputs in;
    ResolveDefaults(s, in);
    for(int i = 0; i < s_NStage; ++i) { gpuprof::Swap(s_StageSeg[i]); s_Stage[i](s, in); }
    // 3. resolve ke RT dunia
    gpuprof::Swap(s_SegResolve);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, c.drawFbo);
    gl.glViewport(vx, vy, w, h);
    gl.glDisable(GL_SCISSOR_TEST); gl.glDisable(GL_BLEND);
    gl.glUseProgram(H.progResolve);
    SetResolveUniforms(in, s);
    if(s.whole) pass::Discard(1);
    pass::DrawFullscreen();
    ++s_Resolved;
    for(int i = 0; i < s_NAfter; ++i) { gpuprof::Swap(s_AfterSeg[i]); s_After[i](s); }
}

// ---- thread game
void OnScene(const game::events::Info& i, void*)
{
    if(i.sceneDepth != 1 || !i.sceneArg) return;
    s_Scene = true; s_WasOn = true;
    pass::Emit(ScenePass, (void*)rt::Back(), pass::KEEP_STATE);
}

void OnPost(const game::events::Info&, void*)
{
    bool sc = s_Scene;
    s_Scene = false;
    if(sc) pass::Emit(PostPass, nullptr);
    else if(s_WasOn) { pass::Emit(OffPass, nullptr, pass::KEEP_STATE); s_WasOn = false; }
    if(sc) ++s_Frames;
}

} // namespace

void ResolveDefaults(const Scene& s, ResolveInputs& in)
{
    memset(&in, 0, sizeof(in));
    in.bloomTex = in.raysTex = in.streakTex = in.depthTex = s.sceneTex;
    in.vw[0] = in.vw[1] = 1.0f;
    in.opt[3] = 6.0f;
    in.aur[1] = in.aur[2] = 1.0f;
    in.nf[0] = 0.1f; in.nf[1] = 1000.0f;
}

void OnWorldBegin(WorldFn fn)     { Add(s_Begin, s_NBegin, fn); }
void OnWorldEnd(WorldEndFn fn)    { Add(s_End, s_NEnd, fn); }
void SetCompose(ComposeFn fn)     { s_Compose = fn; }
void SetWaterStage(bool on) { s_Water = on; }
void AddStage(StageFn fn, const char* prof)         { Add(s_Stage, s_NStage, fn, s_StageSeg, prof); }
void AddAfterResolve(AfterFn fn, const char* prof)  { Add(s_After, s_NAfter, fn, s_AfterSeg, prof); }

void RenderSync(bool newContext)
{
    if(!s_Active) return;
    unsigned serial = pass::ContextSerial();
    if(H.ubo && H.serial == serial && !newContext) return;
    memset(&H, 0, sizeof(H));                  // konteks baru: semua nama GL lama tidak berlaku
    H.serial = serial;
    const FrameUBO zero = {};
    gl.glGenBuffers(1, &H.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, H.ubo);
    gl.glBufferData(GL_UNIFORM_BUFFER, sizeof(FrameUBO), &zero, GL_DYNAMIC_DRAW);
    gl.glBindBufferBase(GL_UNIFORM_BUFFER, UBO_BINDING, H.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, 0);
    Log("[HDR] UBO CoreFrame (binding %d) siap untuk konteks #%u", UBO_BINDING, serial);
}

bool Init()
{
    s_Active = s_Scene = s_WasOn = false;
    if(!rt::Init())
    {
        Log("[HDR] render target dunia game tidak terbaca -> RT 8 bawaan, tanpa CoreFrame");
        return false;
    }
    frame::On(game::events::SCENE_BEFORE, OnScene);
    frame::On(game::events::POST_BEFORE, OnPost);
    pass::AddSync(RenderSync);
    shader::SetBinding(shader::BLOCK_FRAME, UBO_BINDING);
    s_SegCompose = gpuprof::Segment("cahaya deferred & adegan (matahari, bayangan, lampu, AO, SSR)", gpuprof::SHADING);
    s_SegResolve = gpuprof::Segment("resolve HDR & tonemap");
    s_Active = true;
    Log("[HDR] aktif: RT dunia float (backTarget game), resolve kurva layar sebelum post-effect game");
    return true;
}

bool On() { return H.on; }

void LogSummary()
{
    if(!s_Active) return;
    Log("[HDR] %llu frame dunia: %llu dengan RT float, %llu resolve (%llu adegan dari cahaya deferred) | RT %s",
        (unsigned long long)s_Frames, (unsigned long long)s_SceneOn, (unsigned long long)s_Resolved,
        (unsigned long long)s_Composed, H.rtTex ? FmtName(H.rtFmt) : "belum/gagal");
}

void LastFrameParams(float out[4]) { memcpy(out, H.last, sizeof(H.last)); }

bool RTInfo(unsigned* tex, unsigned* format, int* w, int* h)
{
    if(tex) *tex = H.rtTex;
    if(format) *format = H.rtFmt;
    if(w) *w = H.rtW;
    if(h) *h = H.rtH;
    return H.rtTex && IsFloat(H.rtFmt);
}

void ResetForTest()
{
    memset(&H, 0, sizeof(H));
    s_NBegin = s_NEnd = s_NStage = s_NAfter = 0; s_Compose = nullptr;
    s_Active = s_Scene = s_WasOn = false;
    s_Frames = s_SceneOn = s_Resolved = s_Composed = 0;
}

} // namespace iris::hdr
