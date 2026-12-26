// water.cpp - lihat water.h
#include "feature/water.h"
#include "core/frame.h"
#include "core/gpuprof.h"
#include "core/hdr.h"
#include "core/pass.h"
#include "core/shader.h"
#include "core/timecyc.h"
#include "core/world.h"
#include "feature/water/caustic.h"
#include "feature/water/rain.h"
#include "feature/water/surf.h"
#include "game/camera.h"
#include "game/ground.h"
#include "game/water.h"
#include "math/water.h"
#include "platform/gl.h"
#include "platform/iris.h"
#include "platform/log.h"
#include "platform/util.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace iris::water {

Settings g_Water;

static const cfg::Key kKeys[] =
{
    cfg::Bool("Enabled", &g_Water.enabled, true, cfg::RESTART, "Kedalaman & refraksi air",
              "warna air dari kedalaman sebenarnya, dasar terlihat (terbiaskan) di air dangkal & kolam, bagian benda di bawah\n"
              "permukaan ikut terserap. 0 = air satu lapis tanpa kedalaman"),
    cfg::Float("Clarity", &g_Water.clarity, 1.0f, 0.2f, 4.0f, 0.1f, cfg::LIVE, "Kejernihan air",
               "pengali jarak pandang di dalam air (1 = laut pesisir ~8 m, kolam ~30 m)"),
    cfg::Float("Refraction", &g_Water.refraction, 1.0f, 0.0f, 1.0f, 0.1f, cfg::LIVE, "Pembiasan",
               "1 = hukum Snell (dasar tampak lebih dangkal & bergoyang oleh riak), 0 = lurus"),
    cfg::Float("Ripples", &g_Water.ripples, 1.0f, 0.0f, 2.0f, 0.1f, cfg::LIVE, "Riak",
               "pengali kemiringan riak; 1 = menurut angin cuaca game"),
    cfg::Float("Caustics", &g_Water.caustics, 1.0f, 0.0f, 2.0f, 0.1f, cfg::LIVE, "Kaustik",
               "pola cahaya matahari yang dikumpulkan riak di dasar air dangkal & kolam; 1 = fisika, 0 = mati"),
    cfg::Float("Rain", &g_Water.rain, 1.0f, 0.0f, 2.0f, 0.1f, cfg::LIVE, "Riak hujan di air",
               "cincin tetesan hujan di laut, sungai & kolam; pengali kemiringannya, 0 = hanya lebih kasar"),
    cfg::Float("Surf", &g_Water.surf, 1.0f, 0.0f, 2.0f, 0.1f, cfg::LIVE, "Ombak & busa pantai",
               "ombak yang melambat, pecah & berbusa di air dangkal lalu menyapu pasir; pengali tinggi ombaknya, 0 = mati"),
    cfg::Float("Shafts", &g_Water.shafts, 1.5f, 0.0f, 3.0f, 0.1f, cfg::LIVE, "Berkas matahari di dalam air",
               "saat menyelam: berkas cahaya yang dikumpulkan riak; 1 = fisika, lebih dari 1 = ditonjolkan, 0 = merata"),
};
const cfg::Section kSection = { "Water", "Air: kedalaman, warna & pembiasan dari data air game (WATER.md).", kKeys, IRIS_COUNTOF(kKeys) };

namespace {

constexpr int kSlopeN = 256, kBatch = 204, kMaxFlat = 408, kMaxDetail = 32, PIECE_BINDING = 17, CAUSTIC_UNIT = 11, SHAFT_UNIT = 17;
constexpr float RAIN_MSS = 0.03f;            // rata-rata kuadrat kemiringan cincin saat hujan sangat lebat (terukur ~0,01-0,03)
constexpr int kVert = GRID + 1, kIndex = GRID * GRID * 6;

struct Slot
{
    bool  on;                        // false: frame ini tidak ada air di layar (tahap HDR dilewati)
    int   nDetail, nFlat;
    Piece detail[kMaxDetail], flat[kMaxFlat];
    float cam[4], sr[4], up[4], at[4], wave[4]; int origin[2];
    float slopes[16], opt[4];
    float rain[4];                   // x intensitas 0..1 (0 = tidak digambar), y pengali kemiringan, z waktu (dtk), w ragam kemiringan tetes kecil
    caustic::Phases caus; float caustic[4];                  // x 1 / petak (0 = mati), yz arah angin, w kekuatan
    const surf::Map* shore; float surfOpt[3];       // peta pantai; x fase (ombak), y periode (dtk), z tinggi ombak (m)
    float topRow;                    // bagian layar (0..1) di bawah horizon tertinggi
    bool  below; Level lens;         // kamera di / dekat muka air bidang ini (game: UnderWaterness): lensa boleh terendam
    float dive[4];                   // x kekuatan berkas, y tinggi dasar di bawah kamera (m), zw geseran pola berkas (petak)
};
Slot     s_Slots[4];
uint32_t s_SlotIdx;
bool     s_Emitted;                  // thread game: pass permukaan sudah dikirim untuk adegan ini

struct Render
{
    unsigned serial;
    bool     tried, ok, logged, dived, tFailed, copyFailed;
    GLuint   surfProg, vao, ibo, ubo, slope;
    GLint    gCam, gR, gU, gF, gG, gT;
    struct { GLuint id; GLint P, Sz, Cam, CR, CU, CF, Wave, Opt, Caustic, Shore, Surf, Rain, Lens, Body, Dive; } prog[3];     // dari atas, menyelam, berkas matahari
    GLuint   surf, depth, fbo; int w, h;                 // permukaan (setengah resolusi)
    GLuint   shaft, shaftFbo; int sw, sh;                // berkas matahari (1/4)
    GLuint   copy, copyFbo; int cw, ch;
    bool     drawn;                                      // permukaan frame ini siap
    unsigned drawnFrame, stageFrame;
    unsigned shoreSerial; float shore[3];                // isi peta pantai yang sudah diunggah
    unsigned frame;
    Slot     cur;
};
Render   R;
int      s_Ready;                    // thread render: shader, G-buffer & kedalaman terbukti jalan (atomik)
unsigned s_NSurf, s_NComposed, s_NUnder;
int      s_NoDive;                   // thread render: program / target menyelam ditolak driver -> air game saat menyelam (atomik)
int      s_Lens;                     // frame terakhir: 0 lensa di atas air, 1 terendam, 2 setengah
float*   s_Slope;                    // 2 lapis: kemiringan riak, renda busa
double   s_SurfTime, s_SurfPhase;    // thread game
int      s_Prof, s_ProfCaus, s_ProfShaft;
float    s_Drift[2];                 // kecepatan rata-rata riak kaustik (m/s, searah & melintang angin)
bool     s_Active;

GLuint BuildProgram(const char* base, unsigned needs)
{
    shader::Program pg; SB err;
    const int r = shader::ComposePass(base, needs, pg, err);
    char log[1024] = {};
    const GLuint p = r == 1 ? pass::CompileProgram(pg.vs, pg.fs, log, sizeof(log)) : 0;
    if(!p) Log("[air] %s %s: %s", base, r == 1 ? "gagal compile/link" : "tidak tersusun", r == 1 ? log : err.c_str());
    shader::ProgramFree(pg);
    return p;
}

void Tex2D(GLuint& t, GLenum fmt, int w, int h, GLenum filter)
{
    gl.glGenTextures(1, &t);
    gl.glBindTexture(GL_TEXTURE_2D, t);
    gl.glTexStorage2D(GL_TEXTURE_2D, 1, fmt, w, h);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, (GLint)filter);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, (GLint)filter);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

bool EnsureGL()
{
    if(R.tried) return R.ok;
    R.tried = true; __atomic_store_n(&s_NoDive, 0, __ATOMIC_RELEASE);
    R.surfProg = BuildProgram("water_surface", 0);
    static const char* const kProg[3] = { "water_compose", "water_under", "water_shafts" };
    for(int k = 0; k < 3; ++k) R.prog[k].id = BuildProgram(kProg[k], k == 2 ? shader::NEED_SHADOWS : shader::NEED_SHADOWS | shader::NEED_SKY | shader::NEED_CLOUDS | shader::NEED_SSR | shader::NEED_ZONES);
    if(!R.prog[1].id || !R.prog[2].id) { __atomic_store_n(&s_NoDive, 1, __ATOMIC_RELEASE); Log("[air] pandangan di dalam air tidak dipakai -> air game saat menyelam"); }
    if(!R.surfProg || !R.prog[0].id) { Log("[air] kedalaman & refraksi tidak dipakai -> air satu lapis"); return false; }
    auto U = [](GLuint p, const char* n) { return gl.glGetUniformLocation(p, n); };
    GLuint p = R.surfProg;
    R.gCam = U(p, "uCam"); R.gR = U(p, "uR"); R.gU = U(p, "uU"); R.gF = U(p, "uF"); R.gG = U(p, "uG"); R.gT = U(p, "uT");
    for(auto& q : R.prog)
    {
        p = q.id;
        q.P = U(p, "uP"); q.Sz = U(p, "uSz"); q.Cam = U(p, "uCam"); q.CR = U(p, "uCR"); q.CU = U(p, "uCU"); q.CF = U(p, "uCF"); q.Wave = U(p, "uWave"); q.Opt = U(p, "uOpt");
        q.Caustic = U(p, "uCaustic"); q.Shore = U(p, "uShore"); q.Surf = U(p, "uSurfOpt"); q.Rain = U(p, "uRain"); q.Lens = U(p, "uLens"); q.Body = U(p, "uBody"); q.Dive = U(p, "uDive");
    }
    while(gl.glGetError() != 0) {}
    // kisi ombak: titik dari gl_VertexID, jadi hanya butuh indeks
    gl.glGenVertexArrays(1, &R.vao); gl.glBindVertexArray(R.vao);
    uint16_t* ix = (uint16_t*)malloc(sizeof(uint16_t) * kIndex);
    if(!ix) return false;
    int n = 0;
    for(int y = 0; y < GRID; ++y) for(int x = 0; x < GRID; ++x)
    {
        // diagonal seperti CWaterLevel::AddWaveToResult: (x+1,y) - (x,y+1)
        const uint16_t a = (uint16_t)(y * kVert + x), b = (uint16_t)(a + 1), c = (uint16_t)(a + kVert), d = (uint16_t)(c + 1);
        ix[n++] = a; ix[n++] = b; ix[n++] = c; ix[n++] = c; ix[n++] = b; ix[n++] = d;
    }
    gl.glGenBuffers(1, &R.ibo); gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, R.ibo);
    gl.glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(uint16_t) * kIndex, ix, GL_STATIC_DRAW);
    free(ix);
    gl.glGenBuffers(1, &R.ubo); gl.glBindBuffer(GL_UNIFORM_BUFFER, R.ubo);
    gl.glBufferData(GL_UNIFORM_BUFFER, sizeof(Piece) * kBatch, nullptr, GL_DYNAMIC_DRAW);
    // larik 2D: 0 kemiringan riak, 1 renda busa, 2 peta pantai (128 x 128 di sudut, tanpa mip; diisi saat terbit)
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glGenTextures(1, &R.slope); gl.glBindTexture(GL_TEXTURE_2D_ARRAY, R.slope);
    int lv = 1; for(int k = kSlopeN; k > 1; k >>= 1) ++lv;
    gl.glTexStorage3D(GL_TEXTURE_2D_ARRAY, lv, GL_RGBA16F, kSlopeN, kSlopeN, 3);
    GLint unpack = 0; gl.glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpack);
    if(unpack) gl.glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    gl.glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, 0, kSlopeN, kSlopeN, 2, GL_RGBA, GL_FLOAT, s_Slope);
    if(unpack) gl.glBindBuffer(GL_PIXEL_UNPACK_BUFFER, (GLuint)unpack);
    gl.glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    gl.glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    const GLenum e = gl.glGetError();
    R.ok = !e;
    if(e) Log("[air] sumber GL ditolak (0x%X) -> air satu lapis", e);
    return R.ok;
}

bool EnsureSurface(int w, int h)
{
    if(R.surf && R.w == w && R.h == h) return true;
    if(R.tFailed) return false;
    if(R.surf) { gl.glDeleteTextures(1, &R.surf); gl.glDeleteTextures(1, &R.depth); gl.glDeleteFramebuffers(1, &R.fbo); R.surf = R.depth = R.fbo = 0; }
    while(gl.glGetError() != 0) {}
    gl.glActiveTexture(GL_TEXTURE0);
    Tex2D(R.surf, GL_RGBA16F, w, h, GL_NEAREST);
    Tex2D(R.depth, GL_DEPTH_COMPONENT24, w, h, GL_NEAREST);
    gl.glBindTexture(GL_TEXTURE_2D, 0);
    gl.glGenFramebuffers(1, &R.fbo); gl.glBindFramebuffer(GL_FRAMEBUFFER, R.fbo);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, R.surf, 0);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, R.depth, 0);
    const bool ok = gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE && gl.glGetError() == 0;
    R.w = w; R.h = h;
    if(!ok) { R.tFailed = true; Log("[air] target permukaan %d x %d ditolak driver -> air satu lapis", w, h); }
    return ok;
}

bool EnsureShafts(int w, int h)
{
    if(R.shaft && R.sw == w && R.sh == h) return true;
    if(R.shaft) { gl.glDeleteTextures(1, &R.shaft); gl.glDeleteFramebuffers(1, &R.shaftFbo); R.shaft = R.shaftFbo = 0; }
    gl.glActiveTexture(GL_TEXTURE0);
    Tex2D(R.shaft, GL_RG16F, w, h, GL_NEAREST);
    gl.glGenFramebuffers(1, &R.shaftFbo); gl.glBindFramebuffer(GL_FRAMEBUFFER, R.shaftFbo);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, R.shaft, 0);
    R.sw = w; R.sh = h;
    if(gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) return true;
    __atomic_store_n(&s_NoDive, 1, __ATOMIC_RELEASE); Log("[air] target berkas %d x %d ditolak driver -> air game saat menyelam", w, h);
    return false;
}

void UploadShore(const surf::Map* m)
{
    if(!m || m->serial == R.shoreSerial) return;
    GLint unpack = 0; gl.glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpack);
    if(unpack) gl.glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    gl.glActiveTexture(GL_TEXTURE0); gl.glBindTexture(GL_TEXTURE_2D_ARRAY, R.slope);
    gl.glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, 2, shore::N, shore::N, 1, GL_RGBA, GL_FLOAT, m->px);
    gl.glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    if(unpack) gl.glBindBuffer(GL_PIXEL_UNPACK_BUFFER, (GLuint)unpack);
    R.shoreSerial = m->serial; R.shore[0] = m->x; R.shore[1] = m->y; R.shore[2] = m->level;
}

// awal adegan (sebelum RT dunia terpasang): permukaan air yang terlihat
void SurfacePass(const pass::Context& c, void* user)
{
    R.drawn = false;
    hdr::SetWaterStage(false);
    if(!s_Active) return;
    if(R.serial != c.contextSerial) { memset(&R, 0, sizeof(R)); R.serial = c.contextSerial; __atomic_store_n(&s_Ready, 0, __ATOMIC_RELEASE); }
    if(c.frame - R.stageFrame > 2) __atomic_store_n(&s_Ready, 0, __ATOMIC_RELEASE);       // tahap HDR tidak berjalan (RT biasa)
    if(!user || !EnsureGL() || !__atomic_load_n(&s_Ready, __ATOMIC_ACQUIRE)) return;
    R.cur = *(const Slot*)user;
    const Slot& s = R.cur;
    if(!s.on) { hdr::SetWaterStage(true); R.drawn = true; R.drawnFrame = c.frame; return; }      // tidak ada air: air game juga tidak perlu
    gpuprof::Scope prof(s_Prof);
    const int w = (c.viewport[2] + 1) / 2, h = (c.viewport[3] + 1) / 2;
    if(w < 8 || h < 8 || !EnsureSurface(w, h)) return;
    gl.glBindFramebuffer(GL_FRAMEBUFFER, R.fbo);
    gl.glViewport(0, 0, w, h);
    gl.glDisable(GL_SCISSOR_TEST); gl.glDisable(GL_BLEND); gl.glDisable(GL_CULL_FACE); gl.glDisable(GL_STENCIL_TEST);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl.glEnable(GL_DEPTH_TEST); gl.glDepthMask(GL_TRUE); gl.glDepthFunc(GL_LESS);
    const float zero[4] = { 0, 0, 0, 0 }, one = 1.0f;
    gl.glClearBufferfv(GL_COLOR, 0, zero); gl.glClearBufferfv(GL_DEPTH, 0, &one);
    gl.glUseProgram(R.surfProg); gl.glBindVertexArray(R.vao);
    const float cam[4] = { s.cam[0], s.cam[1], s.cam[2], WAVE_RANGE };
    gl.glUniform4fv(R.gCam, 1, cam); gl.glUniform4fv(R.gR, 1, s.sr); gl.glUniform4fv(R.gU, 1, s.up); gl.glUniform4fv(R.gF, 1, s.at); gl.glUniform4fv(R.gT, 1, s.wave);
    GLint prev = 0; gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prev);
    gl.glBindBufferBase(GL_UNIFORM_BUFFER, PIECE_BINDING, R.ubo);
    float g[4] = { (float)s.origin[0], (float)s.origin[1], 0.0f, 0.0f };
    for(int i = 0; i < s.nFlat; i += kBatch)
    {
        const int n = s.nFlat - i < kBatch ? s.nFlat - i : kBatch;
        gl.glBufferData(GL_UNIFORM_BUFFER, sizeof(Piece) * kBatch, nullptr, GL_DYNAMIC_DRAW);
        gl.glBufferSubData(GL_UNIFORM_BUFFER, 0, (GLsizeiptr)(sizeof(Piece) * (size_t)n), s.flat + i);
        gl.glUniform4fv(R.gG, 1, g);
        gl.glDrawArrays(GL_TRIANGLES, 0, 6 * n);
    }
    if(s.nDetail > 0)
    {
        gl.glBufferData(GL_UNIFORM_BUFFER, sizeof(Piece) * kBatch, nullptr, GL_DYNAMIC_DRAW);
        gl.glBufferSubData(GL_UNIFORM_BUFFER, 0, (GLsizeiptr)(sizeof(Piece) * (size_t)s.nDetail), s.detail);
        g[2] = 1.0f;
        for(int i = 0; i < s.nDetail; ++i) { g[3] = (float)i; gl.glUniform4fv(R.gG, 1, g); gl.glDrawElements(GL_TRIANGLES, kIndex, GL_UNSIGNED_SHORT, nullptr); }
    }
    pass::Discard(0, true);                                         // kedalaman permukaan air hanya untuk pass ini
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prev);
    UploadShore(s.shore);
    if(s.caus.on || s.rain[0] > 0.0f)
    {
        gpuprof::Scope pc(s_ProfCaus);
        const bool ok = caustic::Ready(c.contextSerial);
        if(!ok || !s.caus.on || !caustic::Render(c.contextSerial, s.caus)) R.cur.caustic[0] = 0.0f;
        if(!ok || !(s.rain[0] > 0.0f) || !rain::Render(c.contextSerial, caustic::LayerFbo(1), s.rain[2], s.rain[0])) R.cur.rain[0] = 0.0f;
        if(ok) caustic::Finish();
    }
    R.drawn = true; R.drawnFrame = c.frame; ++s_NSurf;
    hdr::SetWaterStage(true);
}

// sebelum air game: lapisan sesudah ini (jejak kapal, percikan, kaca) dicatat terpisah
void MarkPass(uint64_t) { if(R.drawn && R.cur.on) gbuffer::MarkLayers(); }

// lensa (= bidang dekat kamera) terhadap muka air: 0 di atas, 1 terendam seluruhnya, 2 garis air melintas. men = tebal garis air (m)
int LensState(const Slot& s, const gbuffer::FrameDepth& fd, float* men)
{
    *men = 0.024f * fd.nearZ * fd.vw[1];                                 // 1,2% tinggi layar
    if(!s.below) return 0;
    float lo = 1e9f, hi = -1e9f;
    for(int c = 0; c < 4; ++c)
    {
        const float x = (c & 1 ? 1.0f : -1.0f) * fd.vw[0], y = (c & 2 ? 1.0f : -1.0f) * fd.vw[1];
        float q[3]; for(int k = 0; k < 3; ++k) q[k] = fd.nearZ * (fd.at[k] + fd.sr[k] * x + fd.up[k] * y);
        const float side = fd.pos[2] + q[2] - s.lens.h - s.lens.gx * q[0] - s.lens.gy * q[1];
        lo = fminf(lo, side); hi = fmaxf(hi, side);
    }
    return lo >= 0.0f ? 0 : hi <= -*men ? 1 : 2;
}

bool Compose(const gbuffer::FrameDepth& fd, unsigned sceneFbo, unsigned rtTex, unsigned layerTex, int vx, int vy, int w, int h)
{
    if(R.copy == 0 || R.cw != w || R.ch != h)
    {
        if(R.copyFailed) return false;
        if(R.copy) { gl.glDeleteTextures(1, &R.copy); gl.glDeleteFramebuffers(1, &R.copyFbo); R.copy = R.copyFbo = 0; }
        gl.glActiveTexture(GL_TEXTURE0);
        Tex2D(R.copy, GL_RGBA16F, w, h, GL_LINEAR);
        gl.glGenFramebuffers(1, &R.copyFbo); gl.glBindFramebuffer(GL_FRAMEBUFFER, R.copyFbo);
        gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, R.copy, 0);
        R.cw = w; R.ch = h;
        if(gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { R.copyFailed = true; Log("[air] salinan adegan %d x %d ditolak driver -> air satu lapis", w, h); return false; }
    }
    const Slot& s = R.cur;
    float men; const int lens = LensState(s, fd, &men); s_Lens = lens;
    int top = (int)ceilf(s.topRow * (float)h) + 2; if(top > h) top = h;
    if(top < 1) return true;
    const int qw = (w + 3) / 4, qh = (h + 3) / 4;
    if(lens && !EnsureShafts(qw, qh)) return false;
    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, sceneFbo); gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R.copyFbo);
    pass::Discard(1, false, pass::FBO_DRAW);
    gl.glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    if(world::UBO()) gl.glBindBufferBase(GL_UNIFORM_BUFFER, world::UBO_BINDING, world::UBO());
    gl.glDisable(GL_BLEND);
    const float fog = fd.farZ * 0.7f, start = s.at[3] > 0.0f && s.at[3] < fd.farZ ? s.at[3] : fog;
    const float up[4] = { fd.nearZ, fd.farZ, (float)vx, (float)vy }, sz[4] = { (float)w, (float)h, 1.0f / (float)w, 1.0f / (float)h };
    const float cam[4] = { fd.pos[0], fd.pos[1], fd.pos[2], 2.0f * fd.vw[1] / (float)h };
    const float cr[4] = { fd.sr[0], fd.sr[1], fd.sr[2], fd.vw[0] }, cu[4] = { fd.up[0], fd.up[1], fd.up[2], fd.vw[1] }, cf[4] = { fd.at[0], fd.at[1], fd.at[2], start };
    const float off[4] = { 0, 1, 0, 0 }, dry[4] = { 0, 0, 0, s.rain[3] };
    const GLuint caus = s.caustic[0] > 0.0f || s.rain[0] > 0.0f ? caustic::Texture() : 0;
    const float sh[4] = { R.shore[0], R.shore[1], 1.0f / shore::SPAN, s.shore && R.shoreSerial && s.surfOpt[2] > 0.0f ? 1.0f : 0.0f };
    const float so[4] = { s.surfOpt[0], s.surfOpt[1], s.surfOpt[2], R.shore[2] };
    const float le[4] = { s.lens.h, s.lens.gx, s.lens.gy, (float)lens }, bo[4] = { s.lens.kind, s.lens.mean, men, (float)(R.frame++ & 63) };
    const float upq[4] = { fd.nearZ, fd.farZ, 1.0f / (float)qw, 1.0f / (float)qh };
    for(int k = 0; k < 3; ++k)
    {
        if(k == 0 ? lens == 1 : lens == 0) continue;
        const auto& q = R.prog[k];
        gl.glUseProgram(q.id);
        gl.glUniform4fv(q.P, 1, k == 2 ? upq : up); gl.glUniform4fv(q.Sz, 1, sz); gl.glUniform4fv(q.Cam, 1, cam);
        gl.glUniform4fv(q.CR, 1, cr); gl.glUniform4fv(q.CU, 1, cu); gl.glUniform4fv(q.CF, 1, cf);
        gl.glUniform4fv(q.Wave, 4, s.slopes); gl.glUniform4fv(q.Opt, 1, s.opt);
        gl.glUniform4fv(q.Caustic, 1, caus && s.caustic[0] > 0.0f ? s.caustic : off);
        gl.glUniform4fv(q.Rain, 1, caus ? s.rain : dry);
        gl.glUniform4fv(q.Shore, 1, sh); gl.glUniform4fv(q.Surf, 1, so); gl.glUniform4fv(q.Lens, 1, le); gl.glUniform4fv(q.Body, 1, bo);
        gl.glUniform4fv(q.Dive, 1, s.dive);
    }
    gl.glActiveTexture(GL_TEXTURE0 + CAUSTIC_UNIT); gl.glBindTexture(GL_TEXTURE_2D_ARRAY, caus);
    gl.glActiveTexture(GL_TEXTURE0 + 5); gl.glBindTexture(GL_TEXTURE_2D_ARRAY, R.slope);
    const GLuint tex[5] = { R.copy, rtTex, layerTex, fd.depth, R.surf };
    for(int i = 4; i >= 0; --i) { gl.glActiveTexture(GL_TEXTURE0 + (GLenum)i); gl.glBindTexture(GL_TEXTURE_2D, tex[i]); }
    // tekstur RT game dibaca texelFetch: filter mip game (kalau ada) diganti sementara supaya lengkap
    GLint minF = 0;
    gl.glActiveTexture(GL_TEXTURE0 + 1);
    gl.glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &minF); gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    if(lens)
    {
        gpuprof::Scope ps(s_ProfShaft);
        gl.glBindFramebuffer(GL_FRAMEBUFFER, R.shaftFbo); gl.glViewport(0, 0, qw, qh);
        pass::Discard(1);
        gl.glUseProgram(R.prog[2].id); pass::DrawFullscreen();
        gl.glActiveTexture(GL_TEXTURE0 + SHAFT_UNIT); gl.glBindTexture(GL_TEXTURE_2D, R.shaft);
    }
    gl.glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo); gl.glViewport(0, 0, w, h);
    gl.glEnable(GL_SCISSOR_TEST); gl.glScissor(0, 0, w, top);              // di atas horizon tidak ada air
    for(int k = 0; k < 2; ++k) if(k == 0 ? lens != 1 : lens != 0) { gl.glUseProgram(R.prog[k].id); pass::DrawFullscreen(); }
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glActiveTexture(GL_TEXTURE0 + 1); gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minF);
    if(lens) { gl.glActiveTexture(GL_TEXTURE0 + SHAFT_UNIT); gl.glBindTexture(GL_TEXTURE_2D, 0); }
    gl.glActiveTexture(GL_TEXTURE0 + CAUSTIC_UNIT); gl.glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    gl.glActiveTexture(GL_TEXTURE0 + 5); gl.glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    for(int i = 4; i >= 0; --i) { gl.glActiveTexture(GL_TEXTURE0 + (GLenum)i); gl.glBindTexture(GL_TEXTURE_2D, 0); }
    ++s_NComposed; if(lens) ++s_NUnder;
    if(!R.logged) { R.logged = true; Log("[air] kedalaman & refraksi aktif: permukaan %d x %d dari %d bidang datar + %d bidang berombak, disusun %d x %d", R.w, R.h, s.nFlat, s.nDetail, w, h); }
    if(lens == 1 && !R.dived) { R.dived = true; Log("[air] menyelam: kedalaman %.1f m, air %s, berkas matahari %.1f", s.lens.h - fd.pos[2], s.lens.kind > 2.5f ? "kolam" : s.lens.kind > 1.5f ? "laut" : "sungai / danau", s.dive[0]); }
    return true;
}

void Stage(const hdr::Scene& s, hdr::ResolveInputs& in)
{
    if(!s_Active || R.serial != s.ctx->contextSerial) return;
    gbuffer::FrameDepth fd;
    const unsigned layer = gbuffer::LayerTex(s.w, s.h);
    const bool ok = layer && gbuffer::Depth(*s.ctx, &fd) && fd.w == s.w && fd.h == s.h && EnsureGL() && !R.tFailed && !R.copyFailed;
    __atomic_store_n(&s_Ready, ok ? 1 : 0, __ATOMIC_RELEASE); R.stageFrame = s.ctx->frame;
    if(!ok || !R.drawn || R.drawnFrame != s.ctx->frame || !R.cur.on || !gbuffer::LayersMarked()) return;
    if(!Compose(fd, s.sceneFbo, s.rtTex, layer, s.vx, s.vy, s.w, s.h)) __atomic_store_n(&s_Ready, 0, __ATOMIC_RELEASE);
    else in.underwater = s_Lens != 0;
}

// ================================================================== thread game
float RowOfHorizon(const View& v, float x)
{
    // tinggi layar (0..1) tempat sinar pandang mendatar, di kolom x (-1..1)
    const float a = v.at[2] + v.sr[2] * x * v.vw[0], b = v.up[2] * v.vw[1];
    if(b < 1e-3f) return 1.0f;
    const float y = -a / b * 0.5f + 0.5f;
    return y < 0.0f ? 0.0f : y > 1.0f ? 1.0f : y;
}

void Fill(Slot& s, const View& v, float fogZ, float underWaterness)
{
    static Body body[320];
    memset(&s, 0, sizeof(s));
    const int n = game::water::Seen() ? game::water::Read(body, IRIS_COUNTOF(body)) : 0;
    if(n > 0 && g_Water.surf > 0.0f) { surf::Tick(v.pos, body, n); s.shore = surf::Latest(); }
    Split(body, n, v, s.detail, kMaxDetail, &s.nDetail, s.flat, kMaxFlat, &s.nFlat);
    // lensa terendam: keputusan game (UnderWaterness; di bawah permukaan laut tanpa air = terowongan), atau di dalam puncak ombak
    const uint32_t ms = game::water::WaveMs(); const float wavy = game::water::Wavyness();
    s.below = LevelAt(body, n, v.pos, wavy, ms, &s.lens) && (underWaterness > 0.0f || v.pos[2] > s.lens.mean) && v.pos[2] < s.lens.h + 1.5f && !__atomic_load_n(&s_NoDive, __ATOMIC_ACQUIRE);
    s.on = s.nDetail + s.nFlat > 0 || s.below;
    if(!s.on) return;
    Origin(v.pos, s.origin);
    for(int k = 0; k < 3; ++k) { s.cam[k] = v.pos[k]; s.sr[k] = v.sr[k]; s.up[k] = v.up[k]; s.at[k] = v.at[k]; }
    s.sr[3] = v.vw[0]; s.up[3] = v.vw[1]; s.at[3] = fogZ;
    WavePhase(ms, s.wave); s.wave[3] = wavy;
    // riak: 4 lapis menyimpang dari arah angin (sama dengan arah awan), merambat dengan kecepatan gelombang ~1/5 petaknya
    static const float kTile[4] = { 23.0f, 16.0f, 4.3f, 2.9f }, kTurn[4] = { 0.31f, -0.52f, 0.72f, -0.27f };
    const double t = (double)world::Clear().gameMs * 1e-3;
    for(int i = 0; i < 4; ++i)
    {
        const float a = -0.46365f + kTurn[i], speed = sqrtf(9.81f * kTile[i] / 5.0f / 6.2831853f);
        s.slopes[i * 4] = cosf(a) / kTile[i]; s.slopes[i * 4 + 1] = sinf(a) / kTile[i];
        s.slopes[i * 4 + 2] = (float)fmod(t * (double)speed / (double)kTile[i], 1.0); s.slopes[i * 4 + 3] = 0.27f * (float)i;
    }
    const WorldState& w = world::Get();
    const float wind = fminf(fmaxf(world::Clear().wind, 0.0f), 2.0f), rain = fminf(fmaxf(w.weather[3], 0.0f), 1.0f), k = g_Water.ripples * g_Water.ripples;
    // hujan meredam riak angin yang pendek ("hujan menenangkan laut") dan menggantinya dengan cincin tetesan
    s.opt[0] = SlopeVariance(2.0f + 8.0f * wind) * k * (1.0f - 0.35f * rain);
    const float kr = g_Water.ripples * g_Water.rain;
    if(rain > 0.02f && kr > 0.0f) { s.rain[0] = rain; s.rain[1] = kr; s.rain[2] = (float)fmod(t, 4096.0); }
    s.rain[3] = (kr > 0.0f ? 0.25f : 1.0f) * RAIN_MSS * rain * k;           // tetes kecil: terlalu rapat untuk terlihat satu per satu
    s.opt[2] = 1.0f / g_Water.clarity; s.opt[3] = g_Water.refraction;
    // ombak pantai: periode & tinggi dari Wavyness (angin cuaca). Fase dijumlahkan, jadi tidak meloncat saat periodenya berubah
    const float wav = fminf(fmaxf(s.wave[3], 0.0f), 1.0f), period = 5.0f + 3.5f * wav;
    double dt = t - s_SurfTime; s_SurfTime = t; if(!(dt > 0.0)) dt = 0.0;
    if(dt > 0.25) dt = 0.25;
    s_SurfPhase = fmod(s_SurfPhase + dt / (double)period, 1024.0);
    s.surfOpt[0] = (float)s_SurfPhase; s.surfOpt[1] = period; s.surfOpt[2] = (0.12f + 0.55f * wav) * g_Water.surf;
    // kaustik: hanya cahaya langsung (matahari / bulan) yang bisa difokuskan
    auto Lum = [](const float* c) { return 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]; };
    const float direct = fmaxf(Lum(w.sunIrr) * w.sunDir[2], Lum(w.moonIrr) * w.moonDir[2]), sky = Lum(w.skyIrr);
    if(g_Water.caustics > 0.0f && k > 0.0f && direct > 0.05f * sky)
    {
        caustic::Fill(s.caus, t);
        s.caustic[0] = 1.0f / RIPPLE_TILE; s.caustic[1] = cosf(-0.46365f); s.caustic[2] = sinf(-0.46365f); s.caustic[3] = g_Water.caustics;
    }
    if(s.below)
    {
        s.dive[0] = g_Water.shafts; s.dive[1] = -1e4f;
        float z; if(game::ground::Below(v.pos[0], v.pos[1], fminf(v.pos[2], s.lens.mean), &z)) s.dive[1] = z;
        // berkas di air dalam = petak kaustik diperbesar 3x: gelombang 3x lebih panjang merambat akar(3) lebih cepat, bukan 3x -> 42% geseran
        // rata-ratanya dilepas
        for(int k = 0; k < 2; ++k) s.dive[2 + k] = (float)fmod(t * (double)(0.42265f * s_Drift[k] / RIPPLE_TILE), 1.0);
    }
    s.topRow = fmaxf(RowOfHorizon(v, -1.0f), RowOfHorizon(v, 1.0f));
    float top = -1e9f;
    for(int i = 0; i < s.nDetail; ++i) for(float z : s.detail[i].z) top = fmaxf(top, z);
    for(int i = 0; i < s.nFlat; ++i) for(float z : s.flat[i].z) top = fmaxf(top, z);
    if(s.below || v.pos[2] < top + 5.0f) s.topRow = 1.0f;                           // puncak ombak / air yang lebih tinggi dari kamera
}

void OnScene(const game::events::Info& i, void*)
{
    if(i.sceneDepth != 1 || !i.sceneArg) return;
    s_Emitted = false;
    if(!s_Active) return;
    const WorldState& w = world::Get();
    game::camera::View c;
    // interior, WorldState belum ada: air game
    const bool own = w.sunIrr[3] > 0.0f && w.surface[2] <= 0.5f && !(w.surface[3] > 0.0f && __atomic_load_n(&s_NoDive, __ATOMIC_ACQUIRE)) && game::camera::Read(&c) && c.valid;
    timecyc::SetUnderwaterReplaced(own && __atomic_load_n(&s_Ready, __ATOMIC_ACQUIRE));                 // langit & cahaya fisika juga saat menyelam
    if(!own) { world::SetLightReach(1.0f); pass::Emit(SurfacePass, nullptr, pass::KEEP_STATE); return; }
    View v;
    for(int k = 0; k < 3; ++k) { v.pos[k] = (float)c.pos[k]; v.sr[k] = (float)c.sr[k]; v.up[k] = (float)c.up[k]; v.at[k] = (float)c.at[k]; }
    v.vw[0] = c.vw[0]; v.vw[1] = c.vw[1]; v.farZ = c.farZ;
    Slot& s = s_Slots[s_SlotIdx++ & 3];
    Fill(s, v, c.fogZ, w.surface[3]);
    // mata menyesuaikan diri dengan cahaya di kedalaman itu, tidak sepenuhnya: yang dalam tetap terasa lebih gelap
    const float depth = s.below ? s.lens.h - v.pos[2] : 0.0f;
    world::SetLightReach(depth > 0.0f ? expf(-0.8f * 1.2f * Extinction(s.lens.kind) / g_Water.clarity * depth) : 1.0f);
    pass::Emit(SurfacePass, &s);
    s_Emitted = true;
}

void OnWater(const game::events::Info& i, void*) { if(i.sceneDepth == 1 && i.sceneArg && s_Emitted) pass::EmitRaw(MarkPass, 0); }

} // namespace

bool Init()
{
    s_Active = false;
    if(!g_Water.enabled) { Log("[air] nonaktif ([Water] Enabled=0): air satu lapis"); return false; }
    if(!game::camera::Init() || !game::water::Init()) { Log("[air] data air game tidak terbaca -> air satu lapis"); return false; }
    if(!s_Slope) s_Slope = (float*)malloc(sizeof(float) * 8 * kSlopeN * kSlopeN);
    if(!s_Slope) return false;
    SlopeMap(s_Slope, kSlopeN); LaceMap(s_Slope + 4 * kSlopeN * kSlopeN, kSlopeN);
    if(!surf::Init()) Log("[air] tinggi dasar dari tabrakan game tidak terbaca -> ombak & busa pantai tidak ada");
    RippleDrift(s_Drift);
    caustic::Init(); rain::Init(0.5f * RAIN_MSS);                         // dua lapis petak, masing-masing separuh energi
    frame::On(game::events::SCENE_BEFORE, OnScene);
    frame::On(game::events::WATER_BEFORE, OnWater);
    s_Prof = gpuprof::Segment("permukaan air", gpuprof::PASSES);
    s_ProfCaus = gpuprof::Segment("kaustik & riak hujan", gpuprof::PASSES);
    s_ProfShaft = gpuprof::Segment("berkas di dalam air", gpuprof::PASSES);
    s_Active = true;
    Log("[air] aktif: bidang air & ombak dari CWaterLevel, riak dari angin cuaca, kedalaman dari dunia");
    return true;
}

void AddStages() { if(g_Water.enabled) hdr::AddStage(Stage, "air (kedalaman & refraksi)"); }

void LogSummary()
{
    if(!s_Active) return;
    Log("[air] %u frame permukaan, %u disusun (%u menyelam)%s", s_NSurf, s_NComposed, s_NUnder, __atomic_load_n(&s_Ready, __ATOMIC_ACQUIRE) ? "" : " | belum/tidak siap -> air satu lapis");
}

void GetTestInfo(TestInfo* o)
{
    o->active = s_Active; o->ready = s_Ready != 0; o->on = R.cur.on; o->w = R.w; o->h = R.h; o->detail = R.cur.nDetail; o->flat = R.cur.nFlat;
    o->surfaces = s_NSurf; o->composed = s_NComposed; o->surf = R.surf; o->slope = R.slope; o->caustic = caustic::Texture(); o->lens = s_Lens;
}
bool ComposeForTest(const gbuffer::FrameDepth& fd, const TestTargets& t)
{
    s_Ready = EnsureGL() ? 1 : 0; R.stageFrame = pass::Frame();
    return t.w > 0 && R.drawn && R.cur.on && Compose(fd, t.sceneFbo, t.rtTex, t.layerTex, 0, 0, t.w, t.h);
}
void SetNoDiveForTest(bool on) { s_NoDive = on; }
void ResetForTest()
{
    timecyc::SetUnderwaterReplaced(false); world::SetLightReach(1.0f);
    memset(&R, 0, sizeof(R)); caustic::ResetForTest(); surf::ResetForTest(); rain::ResetForTest(); s_SurfTime = s_SurfPhase = 0; s_Ready = 0; s_Active = s_Emitted = false; s_NSurf = s_NComposed = s_NUnder = 0; s_Lens = s_NoDive = 0; s_SlotIdx = 0;
    free(s_Slope); s_Slope = nullptr; hdr::SetWaterStage(false);
}

} // namespace iris::water
