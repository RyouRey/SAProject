// ao.cpp - lihat ao.h
#include "feature/ao.h"
#include "core/gbuffer.h"
#include "core/gpuprof.h"
#include "core/pass.h"
#include "core/shader.h"
#include "math/ao.h"
#include "platform/gl.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace iris::ao {

Settings g_AO;

static const cfg::Key kKeys[] =
{
    cfg::Bool("Enabled", &g_AO.enabled, true, cfg::RESTART, "AO (GTAO)",
              "GTAO: oklusi cahaya langit/tanah & pantulan lingkungan dari kedalaman layar frame ini (sudut, kolong\n"
              "mobil, sela gedung, kaki ped). Cahaya matahari/bulan & lampu tidak diredam. Hanya di luar ruangan"),
    cfg::Float("Radius", &g_AO.radius, 1.5f, 0.2f, 5.0f, 0.1f, cfg::LIVE, "Jari-jari", "jari-jari pencarian penghalang di dunia (m)"),
    cfg::Int("Directions", &g_AO.directions, 2, 1, 4, cfg::RESTART, "Irisan per piksel",
             "irisan per piksel (1..4): lebih banyak = halus tapi berat"),
    cfg::Int("Steps", &g_AO.steps, 4, 1, 8, cfg::RESTART, "Langkah per irisan", "langkah per sisi irisan (1..8)"),
    cfg::Int("Resolution", &g_AO.resolution, 2, 1, 2, cfg::RESTART, "Resolusi",
             "2 = setengah resolusi layar (disarankan di HP), 1 = penuh"),
    cfg::Float("Strength", &g_AO.strength, 1.0f, 0.1f, 3.0f, 0.05f, cfg::LIVE, "Kepekatan", "pangkat hasil (1 = fisika, 2 = lebih pekat)"),
    cfg::Float("Temporal", &g_AO.temporal, 0.85f, 0.0f, 0.95f, 0.05f, cfg::LIVE, "Filter temporal",
               "bobot riwayat frame lalu (0 = mati, noise lebih terlihat)"),
    cfg::Float("MaxPixels", &g_AO.maxPixels, 48.0f, 4.0f, 128.0f, 2.0f, cfg::LIVE, "Batas jari-jari di layar",
               "batas jari-jari di layar (texel peta AO) untuk benda sangat dekat kamera"),
    cfg::Float("FadeStart", &g_AO.fadeStart, 120.0f, 20.0f, 400.0f, 5.0f, cfg::LIVE, "Mulai memudar", "AO mulai memudar ke nol (m)"),
    cfg::Float("FadeEnd", &g_AO.fadeEnd, 200.0f, 25.0f, 500.0f, 5.0f, cfg::LIVE, "Habis di jarak", "AO habis di jarak ini (m)"),
};
const cfg::Section kSection = { "AO", "GTAO: oklusi cahaya tidak langsung dari kedalaman layar frame ini (AO.md).", kKeys,
                                IRIS_COUNTOF(kKeys) };

namespace {

struct Render
{
    unsigned serial;
    bool     progFailed;
    GLuint   progAO, progFilter;
    GLint    aProj, aSize, aParams, aParams2;
    GLint    fProj, fSize, fParams, fHistVP;
    int      fullW, fullH, aoW, aoH, down;
    bool     targetFailed, logged;
    GLuint   rawTex, rawFbo, acc[2], accFbo[2];
    int      cur;
    bool     haveMap;
    unsigned mapSeq;             // frame dunia (FrameDepth.seq) peta sekarang
    bool     history;
    Camera   prev;
};
Render R;
uint64_t s_Maps, s_Hist, s_Used;
bool     s_Active;

GLuint BuildProgram(const char* base)
{
    shader::Program pg; SB err;
    int r = shader::ComposePass(base, 0, pg, err);
    char log[1024] = {};
    GLuint p = r == 1 ? pass::CompileProgram(pg.vs, pg.fs, log, sizeof(log)) : 0;
    if(!p) Log("[AO] %s %s: %s", base, r == 1 ? "gagal compile/link" : "tidak tersusun", r == 1 ? log : err.c_str());
    shader::ProgramFree(pg);
    return p;
}

void FreeTargets()
{
    GLuint t[3] = { R.rawTex, R.acc[0], R.acc[1] }, f[3] = { R.rawFbo, R.accFbo[0], R.accFbo[1] };
    for(int i = 0; i < 3; ++i) { if(t[i]) gl.glDeleteTextures(1, &t[i]); if(f[i]) gl.glDeleteFramebuffers(1, &f[i]); }
    R.rawTex = R.acc[0] = R.acc[1] = R.rawFbo = R.accFbo[0] = R.accFbo[1] = 0;
    R.haveMap = false;
}

bool EnsureGL(unsigned serial, int w, int h)
{
    if(R.serial != serial)
    {
        memset(&R, 0, sizeof(R));                   // konteks baru: nama GL lama tidak berlaku
        R.serial = serial;
    }
    if(!R.progAO && !R.progFailed)
    {
        R.progAO = BuildProgram("gtao");
        R.progFilter = BuildProgram("gtao_filter");
        if(!R.progAO || !R.progFilter) { R.progFailed = true; Log("[AO] shader GTAO tidak siap -> tanpa AO layar"); return false; }
        R.aProj = gl.glGetUniformLocation(R.progAO, "uProj"); R.aSize = gl.glGetUniformLocation(R.progAO, "uSize");
        R.aParams = gl.glGetUniformLocation(R.progAO, "uParams"); R.aParams2 = gl.glGetUniformLocation(R.progAO, "uParams2");
        R.fProj = gl.glGetUniformLocation(R.progFilter, "uProj"); R.fSize = gl.glGetUniformLocation(R.progFilter, "uSize");
        R.fParams = gl.glGetUniformLocation(R.progFilter, "uParams"); R.fHistVP = gl.glGetUniformLocation(R.progFilter, "uHistVP");
    }
    if(R.progFailed) return false;
    int down = g_AO.resolution >= 2 ? 2 : 1;
    if(R.rawTex && R.fullW == w && R.fullH == h && R.down == down) return true;
    if(R.targetFailed && R.fullW == w && R.fullH == h && R.down == down) return false;
    FreeTargets();
    R.fullW = w; R.fullH = h; R.down = down; R.targetFailed = true;
    R.aoW = (w + down - 1) / down; R.aoH = (h + down - 1) / down;
    while(gl.glGetError() != 0) {}
    gl.glActiveTexture(GL_TEXTURE0);
    bool ok = true;
    auto make = [&](GLuint& tex, GLuint& fbo, GLenum filter)
    {
        gl.glGenTextures(1, &tex);
        gl.glBindTexture(GL_TEXTURE_2D, tex);
        gl.glTexStorage2D(GL_TEXTURE_2D, 1, GL_RG16F, R.aoW, R.aoH);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, (GLint)filter);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, (GLint)filter);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl.glGenFramebuffers(1, &fbo);
        gl.glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        GLenum db = GL_COLOR_ATTACHMENT0;
        gl.glDrawBuffers(1, &db);
        ok = ok && gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    };
    make(R.rawTex, R.rawFbo, GL_NEAREST);
    make(R.acc[0], R.accFbo[0], GL_LINEAR);
    make(R.acc[1], R.accFbo[1], GL_LINEAR);
    gl.glBindTexture(GL_TEXTURE_2D, 0);
    GLenum err = gl.glGetError();
    if(!ok || err)
    {
        Log("[AO] GAGAL: peta AO RG16F %dx%d tidak lengkap (0x%X) -> tanpa AO layar", R.aoW, R.aoH, err);
        FreeTargets();
        return false;
    }
    R.targetFailed = false; R.cur = 0;
    if(!R.logged) { R.logged = true; Log("[AO] kedalaman %dx%d -> peta AO %dx%d RG16F", w, h, R.aoW, R.aoH); }
    return true;
}

Camera FromDepth(const gbuffer::FrameDepth& fd)
{
    Camera c;
    c.valid = true;
    for(int i = 0; i < 3; ++i) { c.pos[i] = fd.pos[i]; c.sr[i] = fd.sr[i]; c.up[i] = fd.up[i]; c.at[i] = fd.at[i]; }
    c.vw[0] = fd.vw[0]; c.vw[1] = fd.vw[1];
    return c;
}

// thread render, tepat setelah salinan kedalaman (pass dengan penjaga state)
int s_Prof = -1;

void Compute(const pass::Context& c, const gbuffer::FrameDepth& fd)
{
    gpuprof::Scope prof(s_Prof);
    if(!EnsureGL(c.contextSerial, fd.w, fd.h)) return;
    Camera cur = FromDepth(fd);
    // 1. GTAO
    gl.glDisable(GL_SCISSOR_TEST); gl.glDisable(GL_BLEND); gl.glDisable(GL_DEPTH_TEST); gl.glDisable(GL_CULL_FACE);
    gl.glDisable(GL_STENCIL_TEST); gl.glDepthMask(GL_FALSE);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, R.rawFbo);
    pass::Discard(1);
    gl.glViewport(0, 0, R.aoW, R.aoH);
    gl.glUseProgram(R.progAO);
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glBindTexture(GL_TEXTURE_2D, fd.depth);
    const float proj[4] = { fd.vw[0], fd.vw[1], fd.nearZ, fd.farZ };
    const float size[4] = { (float)fd.w, (float)fd.h, (float)R.aoW, (float)R.aoH };
    const float par[4] = { g_AO.radius, (float)g_AO.directions, (float)g_AO.steps, (float)(fd.seq & 1023u) };
    float fadeEnd = g_AO.fadeEnd > g_AO.fadeStart ? g_AO.fadeEnd : g_AO.fadeStart + 1.0f;
    const float par2[4] = { g_AO.maxPixels, g_AO.strength, g_AO.fadeStart, fadeEnd };
    gl.glUniform4fv(R.aProj, 1, proj); gl.glUniform4fv(R.aSize, 1, size);
    gl.glUniform4fv(R.aParams, 1, par); gl.glUniform4fv(R.aParams2, 1, par2);
    pass::DrawFullscreen();
    // 2. penghalus + riwayat terreproyeksi
    bool hist = R.haveMap && R.mapSeq + 1 == fd.seq && g_AO.temporal > 0.0f && !CameraCut(R.prev, cur);
    float histVP[16] = {};
    if(hist) { double B[9]; ViewBasis(cur, B); MapMatrix(R.prev, cur.pos, B, histVP); }
    int nxt = R.cur ^ 1;
    gl.glBindFramebuffer(GL_FRAMEBUFFER, R.accFbo[nxt]);
    pass::Discard(1);
    gl.glUseProgram(R.progFilter);
    gl.glActiveTexture(GL_TEXTURE0); gl.glBindTexture(GL_TEXTURE_2D, R.rawTex);
    gl.glActiveTexture(GL_TEXTURE0 + 1); gl.glBindTexture(GL_TEXTURE_2D, R.acc[R.cur]);
    const float fpar[4] = { hist ? g_AO.temporal : 0.0f, hist ? 1.0f : 0.0f, 0.10f, 0.15f };
    gl.glUniform4fv(R.fProj, 1, proj); gl.glUniform4fv(R.fSize, 1, size); gl.glUniform4fv(R.fParams, 1, fpar);
    gl.glUniformMatrix4fv(R.fHistVP, 1, GL_FALSE, histVP);
    pass::DrawFullscreen();
    gl.glActiveTexture(GL_TEXTURE0);
    R.cur = nxt; R.haveMap = true; R.mapSeq = fd.seq; R.prev = cur; R.history = hist;
    ++s_Maps; if(hist) ++s_Hist;
}

// pass cahaya deferred: peta frame ini
void Input(const pass::Context& c, const gbuffer::FrameDepth& fd, gbuffer::DeferredInputs& in)
{
    if(R.serial != c.contextSerial || !R.haveMap || R.mapSeq != fd.seq) return;
    in.aoMap = R.acc[R.cur]; in.aoW = R.aoW; in.aoH = R.aoH;
    ++s_Used;
}

} // namespace

bool Init()
{
    s_Active = false;
    if(!g_AO.enabled) { Log("[AO] nonaktif ([AO] Enabled=0)"); return false; }
    gbuffer::OnDepth(Compute);
    s_Prof = gpuprof::Segment("AO (GTAO)");
    gbuffer::AddInput(Input);
    s_Active = true;
    Log("[AO] aktif: GTAO frame ini, jari-jari %.2f m, %d arah x %d langkah, resolusi 1/%d, temporal %.2f, kekuatan %.2f, pudar %.0f-%.0f m",
        g_AO.radius, g_AO.directions, g_AO.steps, g_AO.resolution, g_AO.temporal, g_AO.strength, g_AO.fadeStart, g_AO.fadeEnd);
    return true;
}

void LogSummary()
{
    if(!s_Active) return;
    Log("[AO] %llu peta dihitung (%llu dengan riwayat temporal), %llu dipakai pass cahaya deferred",
        (unsigned long long)s_Maps, (unsigned long long)s_Hist, (unsigned long long)s_Used);
}

bool LastMap(TestInfo* out)
{
    if(out) { out->map = R.haveMap ? R.acc[R.cur] : 0; out->w = R.aoW; out->h = R.aoH; out->seq = R.mapSeq; out->history = R.history; }
    return R.haveMap;
}

void ResetForTest()
{
    memset(&R, 0, sizeof(R));
    s_Maps = s_Hist = s_Used = 0;
    s_Active = false;
}

} // namespace iris::ao
