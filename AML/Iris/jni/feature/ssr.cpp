// ssr.cpp - lihat ssr.h
#include "feature/ssr.h"
#include "core/gbuffer.h"
#include "core/gpuprof.h"
#include "core/hdr.h"
#include "core/pass.h"
#include "core/shader.h"
#include "core/timecyc.h"
#include "core/world.h"
#include "platform/gl.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <math.h>
#include <string.h>

namespace iris::ssr {

Settings g_SSR;

static const cfg::Key kKeys[] =
{
    cfg::Bool("Enabled", &g_SSR.enabled, true, cfg::RESTART, "Pantulan layar (SSR)",
              "genangan, jalan basah, kaca, cat mobil & air memantulkan gedung, mobil & lampu yang terlihat di layar (dari\n"
              "frame sebelumnya); di luar layar probe pantulan, lalu langit fisika"),
    cfg::Float("MaxDistance", &g_SSR.maxDist, 80.0f, 10.0f, 200.0f, 5.0f, cfg::LIVE, "Jarak sinar maks", "jarak sinar pantul maks (m)"),
    cfg::Int("Steps", &g_SSR.steps, 20, 4, 32, cfg::LIVE, "Langkah sinar",
             "langkah sinar (4..32) + 5 bagi dua; lebih banyak = lebih tepat, lebih berat"),
    cfg::Float("MaxRoughness", &g_SSR.maxRough, 0.45f, 0.1f, 0.8f, 0.05f, cfg::LIVE, "Kekasaran maks",
               "permukaan lebih kasar: probe/langit saja (aspal kering & dinding tidak kena biaya SSR)"),
    cfg::Bool("Probe", &g_SSR.probe, true, cfg::RESTART, "Probe pantulan",
              "cubemap 64 px di sekitar kamera, diisi dari layar satu sisi per frame & mengingat yang pernah terlihat ->\n"
              "mobil, kaca & air memantulkan gedung di luar layar (belakang kamera). Dibuat ulang kalau kamera pindah > 40 m"),
};
const cfg::Section kSection = { "SSR", "Pantulan layar & probe pantulan (SSR.md).", kKeys, IRIS_COUNTOF(kKeys) };

namespace {

constexpr float kProbeReset = 40.0f;           // m dari pusat probe

struct Render
{
    unsigned serial;
    GLuint   ubo, dummy, dummyCube;
    // peta pantulan
    GLuint   tex, fbo, prog;
    GLint    uProj;
    int      w, h, levels;
    bool     tried, logged;
    // probe
    GLuint   cube, scratch, scratchFbo, probeProg;
    GLint    pFace, pC, pCam, pSR, pUp, pAt, pVW;
    bool     probeTried, probeValid, probeLogged, interior;
    float    center[3];
    int      face, faces;
    UBO      mirror;
};
Render   R;
bool     s_Active;
uint64_t s_Captured, s_Invalid, s_ProbeFaces, s_ProbeResets;

GLuint BuildProgram(const char* base)
{
    shader::Program pg; SB err;
    int r = shader::ComposePass(base, 0, pg, err);
    char log[1024] = {};
    GLuint p = r == 1 ? pass::CompileProgram(pg.vs, pg.fs, log, sizeof(log)) : 0;
    if(!p) Log("[SSR] %s %s: %s", base, r == 1 ? "gagal compile/link" : "tidak tersusun", r == 1 ? log : err.c_str());
    shader::ProgramFree(pg);
    return p;
}

bool s_Abl;                     // [Debug] GpuTimer=2: frame ini tanpa sinar SSR (probe tetap)

void Upload(const UBO& u)
{
    if(&u != &R.mirror) R.mirror = u;
    UBO lay = u;
    if(s_Abl) lay.cam[3] = 0.0f;                                 // ssCam.w < 0.5: tanpa penelusuran sinar
    GLint prev = 0; gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prev);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, R.ubo);
    gl.glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(UBO), &lay);
    gl.glBindBufferBase(GL_UNIFORM_BUFFER, UBO_BINDING, R.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prev);
}

bool Ablate(bool on)
{
    if(on && (!R.ubo || R.mirror.cam[3] < 0.5f)) return false;
    if(s_Abl == on) return true;
    s_Abl = on;
    if(R.ubo) Upload(R.mirror);
    return true;
}

void BindUnit(GLenum target, int unit, GLuint tex)
{
    GLint act = 0; gl.glGetIntegerv(GL_ACTIVE_TEXTURE, &act);
    gl.glActiveTexture(GL_TEXTURE0 + unit);
    gl.glBindTexture(target, tex);
    gl.glActiveTexture((GLenum)act);
}

bool EnsureTarget(int w, int h)
{
    if(!R.prog)
    {
        if(R.tried) return false;
        R.tried = true;
        R.prog = BuildProgram("ssr_capture");
        if(!R.prog) { Log("[SSR] ssr_capture tidak siap -> pantulan layar mati (probe & langit tetap)"); return false; }
        R.uProj = gl.glGetUniformLocation(R.prog, "uProj");
    }
    const int tw = (w + 1) / 2, th = (h + 1) / 2;
    if(R.tex && R.w == tw && R.h == th) return true;
    if(R.tex) { BindUnit(GL_TEXTURE_2D, MAP_UNIT, R.dummy); gl.glDeleteTextures(1, &R.tex); gl.glDeleteFramebuffers(1, &R.fbo); R.tex = R.fbo = 0; }
    int lv = 1;
    for(int m = tw > th ? tw : th; m > 1 && lv < 6; m >>= 1) ++lv;
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glGenTextures(1, &R.tex);
    gl.glBindTexture(GL_TEXTURE_2D, R.tex);
    gl.glTexStorage2D(GL_TEXTURE_2D, lv, GL_RGBA16F, tw, th);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, lv - 1);
    gl.glGenFramebuffers(1, &R.fbo);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, R.fbo);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, R.tex, 0);
    GLenum db = GL_COLOR_ATTACHMENT0;
    gl.glDrawBuffers(1, &db);
    if(gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    {
        Log("[SSR] target %dx%d tidak lengkap -> pantulan layar mati", tw, th);
        gl.glDeleteTextures(1, &R.tex); gl.glDeleteFramebuffers(1, &R.fbo); R.tex = R.fbo = 0; R.prog = 0;
        return false;
    }
    R.w = tw; R.h = th; R.levels = lv;
    return true;
}

// ---- probe pantulan: satu sisi per frame, dari peta pantulan yang baru dibuat
bool ProbeEnsure()
{
    if(!g_SSR.probe) return false;
    if(R.probeProg) return true;
    if(R.probeTried) return false;
    R.probeTried = true;
    if(!gl.glCopyImageSubData) { Log("[SSR] glCopyImageSubData tidak ada -> probe mati"); return false; }
    R.probeProg = BuildProgram("probe_update");
    if(!R.probeProg) { Log("[SSR] probe_update tidak siap -> probe mati"); return false; }
    R.pFace = gl.glGetUniformLocation(R.probeProg, "uFace"); R.pC = gl.glGetUniformLocation(R.probeProg, "uC");
    R.pCam = gl.glGetUniformLocation(R.probeProg, "uCam"); R.pSR = gl.glGetUniformLocation(R.probeProg, "uSR");
    R.pUp = gl.glGetUniformLocation(R.probeProg, "uUp"); R.pAt = gl.glGetUniformLocation(R.probeProg, "uAt");
    R.pVW = gl.glGetUniformLocation(R.probeProg, "uVW");
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glGenTextures(1, &R.cube);
    gl.glBindTexture(GL_TEXTURE_CUBE_MAP, R.cube);
    gl.glTexStorage2D(GL_TEXTURE_CUBE_MAP, PROBE_LEVELS, GL_RGBA16F, PROBE_SIZE, PROBE_SIZE);
    gl.glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAX_LEVEL, PROBE_LEVELS - 1);
    gl.glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    gl.glGenTextures(1, &R.scratch);
    gl.glBindTexture(GL_TEXTURE_2D, R.scratch);
    gl.glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA16F, PROBE_SIZE, PROBE_SIZE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl.glGenFramebuffers(1, &R.scratchFbo);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, R.scratchFbo);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, R.scratch, 0);
    GLenum db = GL_COLOR_ATTACHMENT0;
    gl.glDrawBuffers(1, &db);
    if(gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    {
        Log("[SSR] probe: target tidak lengkap -> probe mati");
        R.probeProg = 0;
        return false;
    }
    R.probeValid = false;
    Log("[SSR] probe pantulan: kubus %d px (%d mip) RGBA16F di unit %d, satu sisi per frame", PROBE_SIZE, PROBE_LEVELS, PROBE_UNIT);
    return true;
}

void ProbeClear()
{
    gl.glBindFramebuffer(GL_FRAMEBUFFER, R.scratchFbo);
    gl.glViewport(0, 0, PROBE_SIZE, PROBE_SIZE);
    const float z[4] = { 0, 0, 0, 0 };
    gl.glClearBufferfv(GL_COLOR, 0, z);
    for(int f = 0; f < 6; ++f)
        gl.glCopyImageSubData(R.scratch, GL_TEXTURE_2D, 0, 0, 0, 0, R.cube, GL_TEXTURE_CUBE_MAP, 0, 0, 0, f, PROBE_SIZE, PROBE_SIZE, 1);
}

void ProbeUpdate(const gbuffer::FrameDepth& fd, float exposure, bool interior)
{
    if(!ProbeEnsure()) return;
    const float dx = fd.pos[0] - R.center[0], dy = fd.pos[1] - R.center[1], dz = fd.pos[2] - R.center[2];
    if(!R.probeValid || dx * dx + dy * dy + dz * dz > kProbeReset * kProbeReset || interior != R.interior)
    {
        R.interior = interior;
        ProbeClear();
        memcpy(R.center, fd.pos, sizeof(R.center));
        R.probeValid = true; R.face = 0; R.faces = 0;
        ++s_ProbeResets;
    }
    gl.glBindFramebuffer(GL_FRAMEBUFFER, R.scratchFbo);
    pass::Discard(1);
    gl.glViewport(0, 0, PROBE_SIZE, PROBE_SIZE);
    gl.glUseProgram(R.probeProg);
    gl.glActiveTexture(GL_TEXTURE0 + 1); gl.glBindTexture(GL_TEXTURE_CUBE_MAP, R.cube);
    gl.glActiveTexture(GL_TEXTURE0); gl.glBindTexture(GL_TEXTURE_2D, R.tex);
    const float fu[4] = { (float)R.face, (float)PROBE_SIZE, 0, 0 };
    const float cu[4] = { R.center[0], R.center[1], R.center[2], 1.0f / (exposure * 1000.0f) };
    const float cam[4] = { fd.pos[0], fd.pos[1], fd.pos[2], 0 }, sr[4] = { fd.sr[0], fd.sr[1], fd.sr[2], 0 };
    const float up[4] = { fd.up[0], fd.up[1], fd.up[2], 0 }, at[4] = { fd.at[0], fd.at[1], fd.at[2], 0 };
    const float vw[4] = { fd.vw[0], fd.vw[1], fd.nearZ, fd.farZ };
    gl.glUniform4fv(R.pFace, 1, fu); gl.glUniform4fv(R.pC, 1, cu); gl.glUniform4fv(R.pCam, 1, cam);
    gl.glUniform4fv(R.pSR, 1, sr); gl.glUniform4fv(R.pUp, 1, up); gl.glUniform4fv(R.pAt, 1, at); gl.glUniform4fv(R.pVW, 1, vw);
    pass::DrawFullscreen();
    gl.glActiveTexture(GL_TEXTURE0 + 1); gl.glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glCopyImageSubData(R.scratch, GL_TEXTURE_2D, 0, 0, 0, 0, R.cube, GL_TEXTURE_CUBE_MAP, 0, 0, 0, R.face, PROBE_SIZE, PROBE_SIZE, 1);
    GLint act = 0; gl.glGetIntegerv(GL_ACTIVE_TEXTURE, &act);
    gl.glActiveTexture(GL_TEXTURE0 + PROBE_UNIT);
    gl.glBindTexture(GL_TEXTURE_CUBE_MAP, R.cube);
    gl.glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    gl.glActiveTexture((GLenum)act);
    R.face = (R.face + 1) % 6; ++R.faces; ++s_ProbeFaces;
    if(!R.probeLogged && R.faces >= 6)
    {
        R.probeLogged = true;
        Log("[SSR] probe pantulan lengkap 6 sisi di (%.1f, %.1f, %.1f)", R.center[0], R.center[1], R.center[2]);
    }
}

// tahap post core/hdr: peta pantulan untuk frame berikutnya. Tanpa kedalaman frame: peta tidak berlaku (probe tetap)
void Stage(const hdr::Scene& s, hdr::ResolveInputs& in)
{
    if(!R.ubo || R.serial != s.ctx->contextSerial) return;
    UBO u; memset(&u, 0, sizeof(u));
    const WorldState& w = world::Render();
    gbuffer::FrameDepth fd;
    const bool ok = w.sky[3] > 0.0f && gbuffer::Depth(*s.ctx, &fd) && fd.w == s.w && fd.h == s.h && EnsureTarget(s.w, s.h);
    if(!ok)
    {
        if(R.probeValid && R.cube) { memcpy(u.probe, R.center, sizeof(R.center)); u.probe[3] = 1.0f; }
        Upload(u); BindUnit(GL_TEXTURE_2D, MAP_UNIT, R.dummy); ++s_Invalid;
        return;
    }
    gl.glBindFramebuffer(GL_FRAMEBUFFER, R.fbo);
    pass::Discard(1);
    gl.glViewport(0, 0, R.w, R.h);
    gl.glUseProgram(R.prog);
    gl.glActiveTexture(GL_TEXTURE0 + 1); gl.glBindTexture(GL_TEXTURE_2D, fd.depth);
    gl.glActiveTexture(GL_TEXTURE0); gl.glBindTexture(GL_TEXTURE_2D, s.sceneTex);
    const float pj[4] = { fd.nearZ, fd.farZ, exp2f(-timecyc::g_Timecyc.evComp), 0.0f };
    gl.glUniform4fv(R.uProj, 1, pj);
    BindUnit(GL_TEXTURE_2D, MAP_UNIT, R.dummy);               // peta yang sedang ditulis tidak terikat untuk dibaca
    pass::DrawFullscreen();
    gl.glBindTexture(GL_TEXTURE_2D, R.tex);
    gl.glGenerateMipmap(GL_TEXTURE_2D);
    gl.glActiveTexture(GL_TEXTURE0 + 1); gl.glBindTexture(GL_TEXTURE_2D, 0);
    gl.glActiveTexture(GL_TEXTURE0);
    for(int i = 0; i < 3; ++i) { u.cam[i] = fd.pos[i]; u.sr[i] = fd.sr[i]; u.up[i] = fd.up[i]; u.at[i] = fd.at[i]; }
    u.cam[3] = 1.0f;
    u.vw[0] = fd.vw[0]; u.vw[1] = fd.vw[1]; u.vw[2] = fd.nearZ; u.vw[3] = fd.farZ;
    u.params[0] = w.sky[3]; u.params[1] = g_SSR.maxDist; u.params[2] = (float)g_SSR.steps; u.params[3] = g_SSR.maxRough;
    u.size[0] = (float)R.w; u.size[1] = (float)R.h; u.size[2] = 1.0f / (float)R.w; u.size[3] = 1.0f / (float)R.h;
    if(!in.underwater) ProbeUpdate(fd, w.sky[3], w.surface[2] > 0.5f);        // di dalam air: probe tetap mengingat dunia di atasnya
    if(R.probeValid && R.cube) { memcpy(u.probe, R.center, sizeof(R.center)); u.probe[3] = 1.0f; }
    Upload(u);
    BindUnit(GL_TEXTURE_2D, MAP_UNIT, R.tex);
    ++s_Captured;
    if(!R.logged) { R.logged = true; Log("[SSR] peta pantulan %dx%d (%d mip) dari adegan %dx%d + kedalaman frame", R.w, R.h, R.levels, s.w, s.h); }
}

// pass cahaya deferred: sinar SSR sekali per piksel dari peta frame lalu (sama dengan yang dipakai shader benda frame ini;
// Stage di bawahnya baru menulis peta berikutnya)
void Input(const pass::Context& c, const gbuffer::FrameDepth&, gbuffer::DeferredInputs& in)
{
    if(!R.ubo || R.serial != c.contextSerial) return;
    const bool ok = R.tex && R.mirror.cam[3] > 0.5f;
    gl.glBindBufferBase(GL_UNIFORM_BUFFER, UBO_BINDING, R.ubo);
    BindUnit(GL_TEXTURE_2D, MAP_UNIT, ok ? R.tex : R.dummy);
    in.ssr = true;
}

} // namespace

void RenderSync(bool newContext)
{
    if(!s_Active) return;
    const unsigned serial = pass::ContextSerial();
    if(R.ubo && R.serial == serial && !newContext) return;
    memset(&R, 0, sizeof(R));                          // konteks baru: nama GL lama tidak berlaku
    R.serial = serial;
    // blok CoreSSR & unit 6/7 harus punya isi sebelum draw pertama (Mali membuang draw tanpa UBO)
    GLint prev = 0; gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prev);
    gl.glGenBuffers(1, &R.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, R.ubo);
    gl.glBufferData(GL_UNIFORM_BUFFER, sizeof(UBO), &R.mirror, GL_DYNAMIC_DRAW);
    gl.glBindBufferBase(GL_UNIFORM_BUFFER, UBO_BINDING, R.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prev);
    GLint act = 0; gl.glGetIntegerv(GL_ACTIVE_TEXTURE, &act);
    gl.glActiveTexture(GL_TEXTURE0 + MAP_UNIT);
    gl.glGenTextures(1, &R.dummy);
    gl.glBindTexture(GL_TEXTURE_2D, R.dummy);
    const uint16_t px[4] = { 0, 0, 0, 0x7BFF };                // a = 65504: tidak pernah kena
    gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, 1, 1, 0, GL_RGBA, GL_HALF_FLOAT, px);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl.glActiveTexture(GL_TEXTURE0 + PROBE_UNIT);
    gl.glGenTextures(1, &R.dummyCube);
    gl.glBindTexture(GL_TEXTURE_CUBE_MAP, R.dummyCube);
    const uint16_t z4[4] = { 0, 0, 0, 0 };                     // a = 0: kosong
    for(int f = 0; f < 6; ++f) gl.glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, 0, GL_RGBA16F, 1, 1, 0, GL_RGBA, GL_HALF_FLOAT, z4);
    gl.glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl.glActiveTexture((GLenum)act);
    Log("[SSR] UBO CoreSSR (binding %d) & peta dummy (unit %d, probe unit %d) siap untuk konteks #%u", UBO_BINDING, MAP_UNIT,
        PROBE_UNIT, serial);
}

bool Init()
{
    s_Active = false;
    if(!g_SSR.enabled) { Log("[SSR] nonaktif ([SSR] Enabled=0): pantulan langit fisika saja"); return false; }
    s_Active = true;
    pass::AddSync(RenderSync);
    gpuprof::AddAblation("SSR (penelusuran sinar)", Ablate);
    shader::SetBinding(shader::BLOCK_SSR, UBO_BINDING);
    gbuffer::AddInput(Input);
    hdr::AddStage(Stage, "SSR (peta pantulan & probe)");
    Log("[SSR] aktif: sinar sampai %.0f m, %d langkah + 5 bagi dua, kekasaran maks %.2f, peta setengah resolusi frame sebelumnya "
        "(unit %d, UBO binding %d), probe %s", g_SSR.maxDist, g_SSR.steps, g_SSR.maxRough, MAP_UNIT, UBO_BINDING,
        g_SSR.probe ? "ya" : "tidak");
    return true;
}

void LogSummary()
{
    if(!s_Active) return;
    Log("[SSR] %llu frame peta pantulan dibuat, %llu tanpa kedalaman frame (pantulan langit saja) | probe: %llu sisi diperbarui, "
        "%llu kali dibuat ulang", (unsigned long long)s_Captured, (unsigned long long)s_Invalid, (unsigned long long)s_ProbeFaces,
        (unsigned long long)s_ProbeResets);
}

void GetTestInfo(TestInfo* out)
{
    memset(out, 0, sizeof(*out));
    out->ubo = R.ubo; out->map = R.tex; out->dummy = R.dummy; out->cube = R.cube; out->dummyCube = R.dummyCube;
    out->w = R.w; out->h = R.h; out->levels = R.levels;
    memcpy(out->center, R.center, sizeof(R.center));
    out->faces = R.faces; out->face = R.face;
    out->mirror = R.mirror;
}

void ResetForTest()
{
    memset(&R, 0, sizeof(R));
    s_Active = false;
    s_Captured = s_Invalid = s_ProbeFaces = s_ProbeResets = 0;
}

} // namespace iris::ssr
