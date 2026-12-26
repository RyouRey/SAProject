// cloud.cpp - lihat cloud.h
#include "feature/cloud.h"
#include "core/frame.h"
#include "core/gbuffer.h"
#include "core/gpuprof.h"
#include "core/hdr.h"
#include "core/pass.h"
#include "core/shader.h"
#include "core/skydome.h"
#include "core/timecyc.h"
#include "core/world.h"
#include "game/camera.h"
#include "game/sky.h"
#include "math/cloud.h"
#include "platform/gl.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

namespace iris::cloud {

Settings g_Clouds;

static const cfg::Key kKeys[] =
{
    cfg::Bool("Enabled", &g_Clouds.enabled, true, cfg::RESTART, "Awan volumetrik",
              "awan 3D yang diterangi matahari/bulan, langit & tanah, mengikuti cuaca game; menggantikan sprite awan game.\n"
              "Terlihat di langit, pantulan, menutupi matahari/bulan/bintang & membayangi tanah. 0 = awan game"),
    cfg::Int("Quality", &g_Clouds.quality, 2, 1, 3, cfg::RESTART, "Ketajaman awan",
             "ukuran peta awan: 1 = 1024 x 256, 2 = 2048 x 512, 3 = 3072 x 768 (GPU & memori lebih berat)"),
    cfg::Int("UpdateFrames", &g_Clouds.updateFrames, 32, 8, 64, cfg::LIVE, "Frame per pembaruan",
             "peta awan dicicil selama sekian frame: lebih besar = lebih ringan, perubahan cahaya awan lebih lambat"),
    cfg::Float("Density", &g_Clouds.density, 1.0f, 0.2f, 3.0f, 0.05f, cfg::LIVE, "Kepekatan awan", "pengali air dalam awan (1 = fisika)"),
    cfg::Float("Detail", &g_Clouds.detail, 0.8f, 0.0f, 1.0f, 0.05f, cfg::LIVE, "Rincian tepi", "kikisan tepi awan oleh turbulensi (0 = halus)"),
    cfg::Float("WindSpeed", &g_Clouds.wind, 10.0f, 0.0f, 60.0f, 1.0f, cfg::LIVE, "Angin awan",
               "kecepatan awan (m/s) saat angin game sedang; badai lebih cepat"),
    cfg::Float("Cirrus", &g_Clouds.cirrus, 1.0f, 0.0f, 3.0f, 0.1f, cfg::LIVE, "Cirrus", "pengali awan serat tipis di 8,5 km (0 = tanpa)"),
    cfg::Bool("FlyThrough", &g_Clouds.nearOn, true, cfg::LIVE, "Tembus awan",
              "awan dihitung per piksel layar saat kamera mendekati, di dalam, atau di atas lapisan awan: bisa ditembus &\n"
              "menutupi benda di belakangnya (GPU lebih berat hanya saat itu). 0 = awan selalu di belakang dunia"),
    cfg::Bool("Shadows", &g_Clouds.shadows, true, cfg::LIVE, "Bayangan awan",
              "awan membayangi tanah & bangunan; di celahnya matahari cerah penuh. 0 = matahari redup rata menurut cuaca"),
};
const cfg::Section kSection = { "Clouds", "Awan volumetrik menurut cuaca game (CLOUDS.md).", kKeys, IRIS_COUNTOF(kKeys) };

namespace {

constexpr int kWeatherN = 512, kShapeN = 128, kDetailN = 64, kVolN = 256, kShadowN = 1024, kShadowLevels = 6;
constexpr int kNoiseSlices = kShapeN + kDetailN;
constexpr float kShadowHistory = 0.15f;           // sama, untuk peta bayangan di sekitar kamera
constexpr float kHistory = 0.30f;                 // bobot hasil baru saat dicampur dengan peta sebelumnya

struct Block4 { float v[4]; };
struct Near                                       // awan per piksel frame ini
{
    float weight;                                 // 0 = mati
    float o[4], w[4], es[4], ea[4], eg[4];
    double cam[3], wind[2];
    float mul;                                    // exposure x acuan
};
struct Pass                                       // uniform satu frame (sama untuk semua petak & lapisan)
{
    float c0[4], c1[4], c2[4], l0[4];
};
struct Tile { int index; float jitter; };
struct Slot
{
    unsigned serial;                              // serial jadwal (naik saat jadwal diulang)
    int   noise0, noiseN;                         // irisan noise frame ini
    int   slice0, sliceN;                         // lapisan volume cahaya
    int   sh[8], shN; float shW, shRef; bool shMip;   // petak peta bayangan, bobot hasil baru, tinggi acuan, buat mip
    Pass  p;
    int   target, hist;                           // indeks peta yang ditulis / riwayat (-1 tanpa)
    int   nTiles; Tile tiles[TILES];
    float o[4], w[4], h[4], es[4], ea[4], eg[4];
    int   showA, showB;                           // peta yang tampil sesudah frame ini
    Near  near;
    UBO   ubo;
};
Slot     s_Slots[8];
uint32_t s_SlotIdx;

// ================================================================== thread render
struct Render
{
    unsigned serial;
    bool     progTried, ok, noiseDone, direct;    // direct: petak digambar langsung ke peta (driver tanpa salin tekstur float)
    GLuint   progNoise, progLight, progMap, vao;
    GLint    nN;
    GLint    lC0, lC1, lC2, lL0, lV;
    GLint    mC0, mC1, mC2, mL0, mTile, mO, mW, mH, mES, mEA, mEG;
    GLuint   weather, shape, detail, vol, map[3], tile, fbo, tileFbo, ubo;
    GLuint   progShadow, shadow, shTile, shFbo; bool shDirect;
    GLint    sC0, sC1, sC2, sL0, sS, sR;
    int      showA, showB;
    bool     logged;
    // ---- awan per piksel
    Near     near; Pass nearPass; unsigned nearFrame, stageFrame;
    bool     nTried, nOk, nLogged, tFailed;
    GLuint   nMarch, nResolve, nApply;
    GLint    aC0, aC1, aC2, aL0, aO, aW, aES, aEA, aEG, aP, aCR, aCU, aCF, aSz;
    GLint    rP, rCR, rCU, rCF, rQR, rQU, rQF, rMove, rSz;
    GLint    cP, cCV, cSz;
    int      w, h;                                // ukuran viewport penuh target sekarang
    GLuint   low[2], lowFbo, hist[2][2], histFbo[2], copy, copyFbo;
    int      cur; bool histOk; unsigned histFrame;
    float    qr[3], qu[3], qf[3], qvw[2]; double qcam[3], qwind[2];
};
Render   R;
UBO      s_Mirror;
int      s_Ready, s_Failed, s_Lost;               // render -> game (atomik)
unsigned s_NTiles, s_NSlices, s_NMaps, s_NNear, s_NShadow;
uint8_t* s_Weather;                               // peta tutupan (CPU, sekali)
int      s_Prof;
int      s_NearReady;                          // thread render: shader, target & kedalaman untuk awan per piksel siap
bool     s_Active, s_Used;
int      s_W, s_H;

GLuint BuildProgram(const char* base, unsigned needs)
{
    shader::Program pg; SB err;
    int r = shader::ComposePass(base, needs, pg, err);
    char log[1024] = {};
    GLuint p = r == 1 ? pass::CompileProgram(pg.vs, pg.fs, log, sizeof(log)) : 0;
    if(!p) Log("[awan] %s %s: %s", base, r == 1 ? "gagal compile/link" : "tidak tersusun", r == 1 ? log : err.c_str());
    shader::ProgramFree(pg);
    return p;
}

GLuint Tex(GLenum target, GLenum fmt, int w, int h, int d, int levels, GLenum wrapS, GLenum wrapT)
{
    GLuint t = 0;
    gl.glGenTextures(1, &t);
    gl.glBindTexture(target, t);
    if(target == GL_TEXTURE_3D) gl.glTexStorage3D(target, levels, fmt, w, h, d);
    else gl.glTexStorage2D(target, levels, fmt, w, h);
    gl.glTexParameteri(target, GL_TEXTURE_MIN_FILTER, levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    gl.glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glTexParameteri(target, GL_TEXTURE_WRAP_S, (GLint)wrapS);
    gl.glTexParameteri(target, GL_TEXTURE_WRAP_T, (GLint)wrapT);
    if(target == GL_TEXTURE_3D) gl.glTexParameteri(target, GL_TEXTURE_WRAP_R, levels > 1 ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    return t;
}

int Levels(int n) { int l = 1; while(n > 1) { n >>= 1; ++l; } return l; }

void BindMaps()
{
    const GLuint a = R.map[R.showA], b = R.map[R.showB];
    gl.glActiveTexture(GL_TEXTURE0 + MAP_UNIT);     gl.glBindTexture(GL_TEXTURE_2D, a);
    gl.glActiveTexture(GL_TEXTURE0 + MAP_UNIT + 1); gl.glBindTexture(GL_TEXTURE_2D, b);
    gl.glActiveTexture(GL_TEXTURE0 + SHADOW_UNIT);  gl.glBindTexture(GL_TEXTURE_2D, R.shadow);
}

void WriteUBO(const UBO& u)
{
    GLint prev = 0; gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prev);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, R.ubo);
    gl.glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(UBO), &u);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prev);
    s_Mirror = u;
}

// blok & tekstur harus ada sebelum draw pertama shader dunia (Mali membuang draw tanpa UBO)
void RenderSync(bool newContext)
{
    if(!s_Active) return;
    const unsigned serial = pass::ContextSerial();
    if(R.ubo && R.serial == serial && !newContext) return;
    if(R.ubo) __atomic_store_n(&s_Lost, 1, __ATOMIC_RELEASE);      // konteks lama hilang: jadwal diulang dari noise
    const bool logged = R.logged;
    memset(&R, 0, sizeof(R)); R.serial = serial; R.logged = logged; R.showB = 1;
    __atomic_store_n(&s_Ready, 0, __ATOMIC_RELEASE);
    GLint prev = 0, act = 0, fbo = 0;
    gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prev); gl.glGetIntegerv(GL_ACTIVE_TEXTURE, &act); gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &fbo);
    memset(&s_Mirror, 0, sizeof(s_Mirror));
    s_Mirror.a[3] = 1500.0f; s_Mirror.light[2] = 1.0f; s_Mirror.mix[3] = 1.0f;
    gl.glGenBuffers(1, &R.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, R.ubo);
    gl.glBufferData(GL_UNIFORM_BUFFER, sizeof(UBO), &s_Mirror, GL_DYNAMIC_DRAW);
    gl.glBindBufferBase(GL_UNIFORM_BUFFER, UBO_BINDING, R.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prev);
    gl.glActiveTexture(GL_TEXTURE0 + MAP_UNIT);
    gl.glGenFramebuffers(1, &R.fbo);
    for(GLuint& m : R.map) m = Tex(GL_TEXTURE_2D, GL_RGBA16F, s_W, s_H, 1, 1, GL_REPEAT, GL_CLAMP_TO_EDGE);
    gl.glActiveTexture(GL_TEXTURE0 + SHADOW_UNIT);
    R.shadow = Tex(GL_TEXTURE_2D, GL_RG16F, kShadowN, kShadowN, 1, kShadowLevels, GL_REPEAT, GL_REPEAT);
    BindMaps();
    gl.glActiveTexture((GLenum)act);
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)fbo);
}

bool EnsureGL()
{
    if(!R.progTried)
    {
        R.progTried = true;
        R.progNoise = BuildProgram("cloud_noise", 0);
        R.progLight = BuildProgram("cloud_light", shader::NEED_SKY);
        R.progMap = BuildProgram("cloud_map", shader::NEED_SKY);
        R.progShadow = BuildProgram("cloud_shadow", shader::NEED_SKY);
        if(R.progNoise && R.progLight && R.progMap && R.progShadow)
        {
            auto U = [](GLuint p, const char* n) { return gl.glGetUniformLocation(p, n); };
            R.nN = U(R.progNoise, "uN");
            R.lC0 = U(R.progLight, "uC0"); R.lC1 = U(R.progLight, "uC1"); R.lC2 = U(R.progLight, "uC2"); R.lL0 = U(R.progLight, "uL0"); R.lV = U(R.progLight, "uV");
            GLuint m = R.progMap;
            R.mC0 = U(m, "uC0"); R.mC1 = U(m, "uC1"); R.mC2 = U(m, "uC2"); R.mL0 = U(m, "uL0"); R.mTile = U(m, "uTile"); R.mO = U(m, "uO");
            m = R.progShadow; R.sC0 = U(m, "uC0"); R.sC1 = U(m, "uC1"); R.sC2 = U(m, "uC2"); R.sL0 = U(m, "uL0"); R.sS = U(m, "uS"); R.sR = U(m, "uR"); m = R.progMap;
            R.mW = U(m, "uW"); R.mH = U(m, "uH"); R.mES = U(m, "uES"); R.mEA = U(m, "uEA"); R.mEG = U(m, "uEG");
            gl.glGenVertexArrays(1, &R.vao);
            while(gl.glGetError() != 0) {}
            gl.glActiveTexture(GL_TEXTURE0);
            R.weather = Tex(GL_TEXTURE_2D, GL_RGBA8, kWeatherN, kWeatherN, 1, Levels(kWeatherN), GL_REPEAT, GL_REPEAT);
            GLint unpack = 0; gl.glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpack);
            if(unpack) gl.glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
            gl.glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kWeatherN, kWeatherN, GL_RGBA, GL_UNSIGNED_BYTE, s_Weather);
            if(unpack) gl.glBindBuffer(GL_PIXEL_UNPACK_BUFFER, (GLuint)unpack);
            gl.glGenerateMipmap(GL_TEXTURE_2D);
            R.shape  = Tex(GL_TEXTURE_3D, GL_R8, kShapeN, kShapeN, kShapeN, 6, GL_REPEAT, GL_REPEAT);
            R.detail = Tex(GL_TEXTURE_3D, GL_R8, kDetailN, kDetailN, kDetailN, 5, GL_REPEAT, GL_REPEAT);
            R.vol    = Tex(GL_TEXTURE_3D, GL_RG16F, kVolN, kVolN, LEVELS, 1, GL_REPEAT, GL_REPEAT);
            R.shTile = Tex(GL_TEXTURE_2D, GL_RG16F, kShadowN / 8, kShadowN / 8, 1, 1, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
            R.tile   = Tex(GL_TEXTURE_2D, GL_RGBA16F, s_W / 8, s_H / 8, 1, 1, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
            gl.glGenFramebuffers(1, &R.shFbo);
            gl.glBindFramebuffer(GL_FRAMEBUFFER, R.shFbo);
            gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, R.shTile, 0);
            const bool shOk = gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
            gl.glGenFramebuffers(1, &R.tileFbo);
            gl.glBindFramebuffer(GL_FRAMEBUFFER, R.tileFbo);
            gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, R.tile, 0);
            bool ok = shOk && gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
            gl.glBindFramebuffer(GL_FRAMEBUFFER, R.fbo);
            const GLuint vols[2] = { R.shape, R.vol };
            for(GLuint t : vols)
            {
                gl.glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, t, 0, 0);
                ok = ok && gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
            }
            // salin petak -> peta (RGBA16F): dicoba sekali, kalau ditolak driver petak digambar langsung
            const GLenum e = gl.glGetError();
            gl.glBindFramebuffer(GL_FRAMEBUFFER, R.tileFbo);
            gl.glBindTexture(GL_TEXTURE_2D, R.map[2]);
            gl.glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, 4, 4);
            R.direct = gl.glGetError() != 0;
            gl.glBindFramebuffer(GL_FRAMEBUFFER, R.shFbo);
            gl.glBindTexture(GL_TEXTURE_2D, R.shadow);
            gl.glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, 4, 4);
            R.shDirect = gl.glGetError() != 0;
            gl.glBindTexture(GL_TEXTURE_2D, 0); gl.glBindTexture(GL_TEXTURE_3D, 0);
            R.ok = ok && !e;
            if(!R.ok) Log("[awan] tekstur 3D / framebuffer tidak didukung (FBO %s, galat 0x%X)", ok ? "lengkap" : "tidak lengkap", e);
        }
        if(!R.ok) { __atomic_store_n(&s_Failed, 1, __ATOMIC_RELEASE); Log("[awan] awan volumetrik tidak dipakai -> awan game"); }
        else if(!R.logged)
        {
            R.logged = true;
            Log("[awan] awan volumetrik: peta %d x %d (%.0f MB, 3 buah), volume cahaya %dx%dx%d, bayangan %d x %d (%.0f m per titik), noise %d^3 + %d^3 dibuat di GPU",
                s_W, s_H, (double)s_W * s_H * 24.0 / 1048576.0, kVolN, kVolN, (int)LEVELS, kShadowN, kShadowN, (double)PERIOD / kShadowN, kShapeN, kDetailN);
            if(R.direct || R.shDirect) Log("[awan] driver menolak salin tekstur float -> petak digambar langsung ke peta");
        }
    }
    return R.ok;
}

void Common(const Slot& s, GLint c0, GLint c1, GLint c2, GLint l0)
{
    gl.glUniform4fv(c0, 1, s.p.c0); gl.glUniform4fv(c1, 1, s.p.c1); gl.glUniform4fv(c2, 1, s.p.c2); gl.glUniform4fv(l0, 1, s.p.l0);
    gl.glActiveTexture(GL_TEXTURE0);     gl.glBindTexture(GL_TEXTURE_2D, R.weather);
    gl.glActiveTexture(GL_TEXTURE0 + 1); gl.glBindTexture(GL_TEXTURE_3D, R.shape);
    gl.glActiveTexture(GL_TEXTURE0 + 2); gl.glBindTexture(GL_TEXTURE_3D, R.detail);
}

void CloudPass(const pass::Context& c, void* user)
{
    const Slot& s = *(const Slot*)user;
    if(!s_Active || R.serial != c.contextSerial || __atomic_load_n(&s_Failed, __ATOMIC_ACQUIRE)) return;
    gpuprof::Scope prof(s_Prof);
    if(!EnsureGL()) return;
    if(world::UBO()) gl.glBindBufferBase(GL_UNIFORM_BUFFER, world::UBO_BINDING, world::UBO());
    gl.glDisable(GL_DEPTH_TEST); gl.glDepthMask(GL_FALSE); gl.glDisable(GL_CULL_FACE); gl.glDisable(GL_STENCIL_TEST);
    gl.glDisable(GL_SCISSOR_TEST); gl.glDisable(GL_BLEND);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl.glBindVertexArray(R.vao);

    // ---- noise 3D (sekali)
    if(s.noiseN > 0 && !R.noiseDone)
    {
        gl.glUseProgram(R.progNoise);
        gl.glBindFramebuffer(GL_FRAMEBUFFER, R.fbo);
        for(int i = s.noise0; i < s.noise0 + s.noiseN && i < kNoiseSlices; ++i)
        {
            const bool det = i >= kShapeN;
            const int n = det ? kDetailN : kShapeN, z = det ? i - kShapeN : i;
            gl.glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, det ? R.detail : R.shape, 0, z);
            gl.glViewport(0, 0, n, n);
            const float u[4] = { 1.0f / (float)n, (float)z, 0.0f, det ? 1.0f : 0.0f };
            gl.glUniform4fv(R.nN, 1, u);
            gl.glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        if(s.noise0 + s.noiseN >= kNoiseSlices)
        {
            gl.glActiveTexture(GL_TEXTURE0);
            gl.glBindTexture(GL_TEXTURE_3D, R.shape); gl.glGenerateMipmap(GL_TEXTURE_3D);
            gl.glBindTexture(GL_TEXTURE_3D, R.detail); gl.glGenerateMipmap(GL_TEXTURE_3D);
            gl.glBindTexture(GL_TEXTURE_3D, 0);
            R.noiseDone = true;
            __atomic_store_n(&s_Ready, 1, __ATOMIC_RELEASE);
        }
    }
    // ---- volume cahaya
    if(s.sliceN > 0 && R.noiseDone)
    {
        gl.glUseProgram(R.progLight);
        Common(s, R.lC0, R.lC1, R.lC2, R.lL0);
        gl.glActiveTexture(GL_TEXTURE0 + 4); gl.glBindTexture(GL_TEXTURE_3D, 0);             // yang ditulis tidak terikat untuk dibaca
        gl.glBindFramebuffer(GL_FRAMEBUFFER, R.fbo);
        gl.glViewport(0, 0, kVolN, kVolN);
        for(int i = 0; i < s.sliceN; ++i)
        {
            const int k = (s.slice0 + i) % LEVELS;
            gl.glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, R.vol, 0, k);
            const float v[4] = { 1.0f / (float)kVolN, (float)k, (float)LEVELS, 0.0f };
            gl.glUniform4fv(R.lV, 1, v);
            gl.glDrawArrays(GL_TRIANGLES, 0, 3);
            ++s_NSlices;
        }
    }
    // ---- petak peta bayangan: seperti petak peta awan (digambar ke target kecil, dicampur dengan isi lama, disalin)
    if(s.shN > 0 && R.noiseDone)
    {
        const int n = kShadowN / 8;
        gl.glUseProgram(R.progShadow);
        Common(s, R.sC0, R.sC1, R.sC2, R.sL0);
        const float ref[4] = { s.shRef, 0, 0, 0 };
        gl.glUniform4fv(R.sR, 1, ref);
        gl.glActiveTexture(GL_TEXTURE0 + 3); gl.glBindTexture(GL_TEXTURE_2D, R.shDirect ? 0 : R.shadow);
        gl.glBindFramebuffer(GL_FRAMEBUFFER, R.shDirect ? R.fbo : R.shFbo);
        if(R.shDirect) gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, R.shadow, 0);
        else gl.glViewport(0, 0, n, n);
        for(int i = 0; i < s.shN; ++i)
        {
            const int x = (s.sh[i] % 8) * n, y = (s.sh[i] / 8) * n;
            if(R.shDirect) gl.glViewport(x, y, n, n);
            const float t[4] = { R.shDirect ? 0.0f : (float)x, R.shDirect ? 0.0f : (float)y, 1.0f / (float)kShadowN, R.shDirect ? 1.0f : s.shW };
            gl.glUniform4fv(R.sS, 1, t);
            if(!R.shDirect) pass::Discard(1);
            gl.glDrawArrays(GL_TRIANGLES, 0, 3);
            if(!R.shDirect) gl.glCopyTexSubImage2D(GL_TEXTURE_2D, 0, x, y, 0, 0, n, n);
            ++s_NShadow;
        }
        if(s.shMip) { gl.glBindTexture(GL_TEXTURE_2D, R.shadow); gl.glGenerateMipmap(GL_TEXTURE_2D); }
        gl.glBindTexture(GL_TEXTURE_2D, 0);
    }
    // ---- petak peta awan: digambar ke target kecil lalu disalin (GPU tile tidak perlu memuat ulang seluruh peta)
    if(s.nTiles > 0 && R.noiseDone)
    {
        const int tw = s_W / 8, th = s_H / 8;
        gl.glUseProgram(R.progMap);
        Common(s, R.mC0, R.mC1, R.mC2, R.mL0);
        gl.glActiveTexture(GL_TEXTURE0 + 3); gl.glBindTexture(GL_TEXTURE_2D, R.map[s.hist >= 0 ? s.hist : (s.target + 1) % 3]);
        gl.glActiveTexture(GL_TEXTURE0 + 4); gl.glBindTexture(GL_TEXTURE_3D, R.vol);
        gl.glUniform4fv(R.mW, 1, s.w); gl.glUniform4fv(R.mH, 1, s.h);
        gl.glUniform4fv(R.mES, 1, s.es); gl.glUniform4fv(R.mEA, 1, s.ea); gl.glUniform4fv(R.mEG, 1, s.eg);
        if(R.direct)
        {
            gl.glBindFramebuffer(GL_FRAMEBUFFER, R.fbo);
            gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, R.map[s.target], 0);
            gl.glActiveTexture(GL_TEXTURE0 + 5);
        }
        else
        {
            gl.glBindFramebuffer(GL_FRAMEBUFFER, R.tileFbo);
            gl.glViewport(0, 0, tw, th);
            gl.glActiveTexture(GL_TEXTURE0 + 5); gl.glBindTexture(GL_TEXTURE_2D, R.map[s.target]);
        }
        for(int i = 0; i < s.nTiles; ++i)
        {
            const int x = (s.tiles[i].index % 8) * tw, y = (s.tiles[i].index / 8) * th;
            if(R.direct) gl.glViewport(x, y, tw, th);
            const float t[4] = { R.direct ? 0.0f : (float)x, R.direct ? 0.0f : (float)y, 1.0f / (float)s_W, 1.0f / (float)s_H }, o[4] = { s.o[0], s.o[1], s.o[2], s.tiles[i].jitter };
            gl.glUniform4fv(R.mTile, 1, t); gl.glUniform4fv(R.mO, 1, o);
            if(!R.direct) pass::Discard(1);
            gl.glDrawArrays(GL_TRIANGLES, 0, 3);
            if(!R.direct) gl.glCopyTexSubImage2D(GL_TEXTURE_2D, 0, x, y, 0, 0, tw, th);
            ++s_NTiles;
        }
        gl.glBindTexture(GL_TEXTURE_2D, 0);
        gl.glActiveTexture(GL_TEXTURE0 + 4); gl.glBindTexture(GL_TEXTURE_3D, 0);
        gl.glActiveTexture(GL_TEXTURE0 + 3); gl.glBindTexture(GL_TEXTURE_2D, 0);
    }
    for(int u = 1; u <= 2; ++u) { gl.glActiveTexture(GL_TEXTURE0 + (GLenum)u); gl.glBindTexture(GL_TEXTURE_3D, 0); }
    gl.glBindVertexArray(0);
    R.showA = s.showA; R.showB = s.showB;
    BindMaps();
    if(memcmp(&s.ubo, &s_Mirror, sizeof(UBO)) != 0) WriteUBO(s.ubo);
    R.near = s.near; R.nearPass = s.p; R.nearFrame = c.frame;
    if(c.frame - R.stageFrame > 2) __atomic_store_n(&s_NearReady, 0, __ATOMIC_RELEASE);     // tahap HDR tidak berjalan (RT biasa)
}

// ================================================================== awan per piksel (tahap HDR, sesudah optik matahari)
void FreeNear()
{
    GLuint t[7] = { R.low[0], R.low[1], R.hist[0][0], R.hist[0][1], R.hist[1][0], R.hist[1][1], R.copy }, f[4] = { R.lowFbo, R.histFbo[0], R.histFbo[1], R.copyFbo };
    for(GLuint& x : t) if(x) gl.glDeleteTextures(1, &x);
    for(GLuint& x : f) if(x) gl.glDeleteFramebuffers(1, &x);
    memset(R.low, 0, sizeof(R.low)); memset(R.hist, 0, sizeof(R.hist)); memset(R.histFbo, 0, sizeof(R.histFbo)); R.lowFbo = R.copy = R.copyFbo = 0;
    R.histOk = false; R.w = R.h = 0;
}

bool EnsureNearPrograms()
{
    if(!R.nTried)
    {
        R.nTried = true;
        R.nMarch = BuildProgram("cloud_near", shader::NEED_SKY); R.nResolve = BuildProgram("cloud_near_resolve", 0); R.nApply = BuildProgram("cloud_near_apply", 0);
        R.nOk = R.nMarch && R.nResolve && R.nApply;
        auto U = [](GLuint p, const char* n) { return gl.glGetUniformLocation(p, n); };
        GLuint m = R.nMarch;
        R.aC0 = U(m, "uC0"); R.aC1 = U(m, "uC1"); R.aC2 = U(m, "uC2"); R.aL0 = U(m, "uL0"); R.aO = U(m, "uO"); R.aW = U(m, "uW"); R.aES = U(m, "uES");
        R.aEA = U(m, "uEA"); R.aEG = U(m, "uEG"); R.aP = U(m, "uP"); R.aCR = U(m, "uCR"); R.aCU = U(m, "uCU"); R.aCF = U(m, "uCF"); R.aSz = U(m, "uSz");
        m = R.nResolve;
        R.rP = U(m, "uP"); R.rCR = U(m, "uCR"); R.rCU = U(m, "uCU"); R.rCF = U(m, "uCF"); R.rQR = U(m, "uQR"); R.rQU = U(m, "uQU"); R.rQF = U(m, "uQF");
        R.rMove = U(m, "uMove"); R.rSz = U(m, "uSz");
        m = R.nApply; R.cP = U(m, "uP"); R.cCV = U(m, "uCV"); R.cSz = U(m, "uSz");
        if(!R.nOk) Log("[awan] shader awan per piksel tidak siap -> awan tidak bisa ditembus");
    }
    return R.nOk && !R.tFailed;
}

bool EnsureNear(int w, int h)
{
    if(!EnsureNearPrograms()) return false;
    if(R.w == w && R.h == h) return !R.tFailed;
    FreeNear();
    R.w = w; R.h = h; R.tFailed = true;
    while(gl.glGetError() != 0) {}
    gl.glActiveTexture(GL_TEXTURE0);
    const int hw = (w + 1) / 2, hh = (h + 1) / 2, lw = (hw + 1) / 2, lh = (hh + 1) / 2;
    bool ok = true;
    auto Fbo = [&](GLuint a, GLuint b)
    {
        GLuint f = 0; gl.glGenFramebuffers(1, &f); gl.glBindFramebuffer(GL_FRAMEBUFFER, f);
        gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, a, 0);
        if(b) gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + 1, GL_TEXTURE_2D, b, 0);
        const GLenum db[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT0 + 1 };
        gl.glDrawBuffers(b ? 2 : 1, db);
        ok = ok && gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        return f;
    };
    auto T2 = [&](GLenum fmt, int tw, int th) { return Tex(GL_TEXTURE_2D, fmt, tw, th, 1, 1, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE); };
    R.low[0] = T2(GL_RGBA16F, lw, lh); R.low[1] = T2(GL_RG16F, lw, lh); R.lowFbo = Fbo(R.low[0], R.low[1]);
    for(int k = 0; k < 2; ++k) { R.hist[k][0] = T2(GL_RGBA16F, hw, hh); R.hist[k][1] = T2(GL_RG16F, hw, hh); R.histFbo[k] = Fbo(R.hist[k][0], R.hist[k][1]); }
    R.copy = T2(GL_RGBA16F, w, h); R.copyFbo = Fbo(R.copy, 0);
    gl.glBindTexture(GL_TEXTURE_2D, 0);
    const GLenum e = gl.glGetError();
    R.tFailed = !ok || e;
    if(R.tFailed) { Log("[awan] target awan per piksel %d x %d gagal (0x%X)", w, h, e); FreeNear(); R.w = w; R.h = h; }
    else if(!R.nLogged) { R.nLogged = true; Log("[awan] tembus awan: per piksel aktif di dekat lapisan awan (hitung %d x %d per frame, riwayat %d x %d)", lw, lh, hw, hh); }
    return !R.tFailed;
}

bool NearDraw(const pass::Context& c, const gbuffer::FrameDepth& fd, unsigned layerTex, int vx, int vy, unsigned sceneFbo, int w, int h)
{
    const Near& n = R.near;
    if(!(n.weight > 0.0f) || R.nearFrame != c.frame || !R.noiseDone || fd.w != w || fd.h != h) { R.histOk = false; return false; }
    if(!EnsureNear(w, h)) { __atomic_store_n(&s_NearReady, 0, __ATOMIC_RELEASE); return false; }
    if(world::UBO()) gl.glBindBufferBase(GL_UNIFORM_BUFFER, world::UBO_BINDING, world::UBO());
    gl.glDisable(GL_SCISSOR_TEST); gl.glDisable(GL_BLEND);
    const int hw = (w + 1) / 2, hh = (h + 1) / 2, lw = (hw + 1) / 2, lh = (hh + 1) / 2;
    static const float kOff[4][2] = { { 0, 0 }, { 1, 1 }, { 1, 0 }, { 0, 1 } };
    const float* off = kOff[s_NNear & 3];
    const float sz[4] = { (float)w, (float)h, 1.0f / (float)w, 1.0f / (float)h };
    auto Cam = [&](GLint r, GLint u, GLint f)
    {
        const float a[4] = { fd.sr[0], fd.sr[1], fd.sr[2], fd.vw[0] }, b[4] = { fd.up[0], fd.up[1], fd.up[2], fd.vw[1] };
        const float d[4] = { fd.at[0], fd.at[1], fd.at[2], 2.0f * fd.vw[0] / (float)hw };
        gl.glUniform4fv(r, 1, a); gl.glUniform4fv(u, 1, b); gl.glUniform4fv(f, 1, d);
    };
    auto Bind = [](int unit, GLenum target, GLuint t) { gl.glActiveTexture(GL_TEXTURE0 + (GLenum)unit); gl.glBindTexture(target, t); };
    // 1. sinar: 1 dari 4 piksel setengah resolusi
    gl.glUseProgram(R.nMarch);
    const Pass& p = R.nearPass;
    gl.glUniform4fv(R.aC0, 1, p.c0); gl.glUniform4fv(R.aC1, 1, p.c1); gl.glUniform4fv(R.aC2, 1, p.c2); gl.glUniform4fv(R.aL0, 1, p.l0);
    const float o[4] = { n.o[0], n.o[1], n.o[2], (float)fmod((double)(s_NNear / 4) * 0.61803398875, 1.0) }, np[4] = { fd.nearZ, fd.farZ, off[0], off[1] };
    gl.glUniform4fv(R.aO, 1, o); gl.glUniform4fv(R.aW, 1, n.w); gl.glUniform4fv(R.aES, 1, n.es); gl.glUniform4fv(R.aEA, 1, n.ea); gl.glUniform4fv(R.aEG, 1, n.eg);
    gl.glUniform4fv(R.aP, 1, np); gl.glUniform4fv(R.aSz, 1, sz); Cam(R.aCR, R.aCU, R.aCF);
    Bind(0, GL_TEXTURE_2D, R.weather); Bind(1, GL_TEXTURE_3D, R.shape); Bind(2, GL_TEXTURE_3D, R.detail); Bind(3, GL_TEXTURE_2D, fd.depth); Bind(4, GL_TEXTURE_3D, R.vol);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, R.lowFbo); gl.glViewport(0, 0, lw, lh);
    pass::Discard(2);
    pass::DrawFullscreen();
    Bind(1, GL_TEXTURE_3D, 0); Bind(2, GL_TEXTURE_3D, 0); Bind(4, GL_TEXTURE_3D, 0);
    // 2. gabung dengan riwayat
    const int old = R.cur, cur = R.cur ^ 1;
    const bool hist = R.histOk && R.histFrame + 1 == c.frame;
    gl.glUseProgram(R.nResolve);
    gl.glUniform4fv(R.rP, 1, np); gl.glUniform4fv(R.rSz, 1, sz); Cam(R.rCR, R.rCU, R.rCF);
    const float qr[4] = { R.qr[0], R.qr[1], R.qr[2], R.qvw[0] }, qu[4] = { R.qu[0], R.qu[1], R.qu[2], R.qvw[1] }, qf[4] = { R.qf[0], R.qf[1], R.qf[2], 0 };
    gl.glUniform4fv(R.rQR, 1, qr); gl.glUniform4fv(R.rQU, 1, qu); gl.glUniform4fv(R.rQF, 1, qf);
    const float mv[4] = { (float)((n.cam[0] - R.qcam[0]) - (n.wind[0] - R.qwind[0])), (float)((n.cam[1] - R.qcam[1]) - (n.wind[1] - R.qwind[1])),
                          (float)(n.cam[2] - R.qcam[2]), hist ? 1.0f : 0.0f };
    gl.glUniform4fv(R.rMove, 1, mv);
    Bind(0, GL_TEXTURE_2D, R.low[0]); Bind(1, GL_TEXTURE_2D, R.low[1]); Bind(2, GL_TEXTURE_2D, R.hist[old][0]); Bind(3, GL_TEXTURE_2D, R.hist[old][1]); Bind(4, GL_TEXTURE_2D, fd.depth);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, R.histFbo[cur]); gl.glViewport(0, 0, hw, hh);
    pass::Discard(2);
    pass::DrawFullscreen();
    // 3. di atas adegan (linear: butuh salinan adegan)
    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, sceneFbo); gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R.copyFbo);
    pass::Discard(1, false, pass::FBO_DRAW);
    gl.glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    gl.glUseProgram(R.nApply);
    const float ap[4] = { fd.nearZ, fd.farZ, n.mul, n.weight }, cv[4] = { fd.vw[0], fd.vw[1], layerTex ? (float)vx : -1.0f, (float)vy };
    gl.glUniform4fv(R.cP, 1, ap); gl.glUniform4fv(R.cCV, 1, cv); gl.glUniform4fv(R.cSz, 1, sz);
    Bind(0, GL_TEXTURE_2D, R.copy); Bind(1, GL_TEXTURE_2D, R.hist[cur][0]); Bind(2, GL_TEXTURE_2D, R.hist[cur][1]); Bind(3, GL_TEXTURE_2D, fd.depth); Bind(4, GL_TEXTURE_2D, layerTex);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo); gl.glViewport(0, 0, w, h);
    pass::Discard(1);                                              // adegan sudah disalin ke R.copy, seluruhnya ditulis ulang
    pass::DrawFullscreen();
    for(int u = 4; u >= 0; --u) Bind(u, GL_TEXTURE_2D, 0);
    R.cur = cur; R.histOk = true; R.histFrame = c.frame;
    for(int k = 0; k < 3; ++k) { R.qr[k] = fd.sr[k]; R.qu[k] = fd.up[k]; R.qf[k] = fd.at[k]; R.qcam[k] = n.cam[k]; }
    R.qvw[0] = fd.vw[0]; R.qvw[1] = fd.vw[1]; R.qwind[0] = n.wind[0]; R.qwind[1] = n.wind[1];
    ++s_NNear;
    return true;
}

void NearStage(const hdr::Scene& s, hdr::ResolveInputs& in)
{
    if(!s_Active || R.serial != s.ctx->contextSerial) return;
    gbuffer::FrameDepth fd;
    // disiapkan sebelum dibutuhkan (kompilasi shader tidak tersendat saat pertama kali masuk awan)
    const bool ok = g_Clouds.nearOn && R.noiseDone && gbuffer::Depth(*s.ctx, &fd) && EnsureNearPrograms();
    __atomic_store_n(&s_NearReady, ok ? 1 : 0, __ATOMIC_RELEASE); R.stageFrame = s.ctx->frame;
    if(!ok || in.underwater || !(R.near.weight > 0.0f)) { R.histOk = false; return; }
    in.sceneAlpha = NearDraw(*s.ctx, fd, gbuffer::LayerTex(s.w, s.h), s.vx, s.vy, s.sceneFbo, s.w, s.h);
}

// ================================================================== thread game
struct Epoch { double o[3], w[2]; };              // asal kamera & geseran angin saat peta dibuat
struct Sched
{
    int      noise;                               // irisan noise berikutnya
    int      slice, burst;                        // lapisan volume berikutnya; sisa lapisan yang harus dikejar
    int      map[3];                              // tekstur: 0 lama (A), 1 baru (B), 2 sedang dibuat (C)
    Epoch    e[3];
    int      valid;                               // peta jadi yang tampil (0..2)
    int      tile;                                // petak berikutnya di C
    bool     fresh;                               // C tanpa riwayat (lompatan)
    int      shTile; unsigned shFrame; bool shFresh;                // petak peta bayangan berikutnya; tanpa riwayat (cahaya / cuaca melompat)
    unsigned gen, odd;
    double   wind[2], evolve;
    float    weight;
    uint32_t lastMs; bool haveMs;
    float    light[3]; bool haveLight;
    Shape    shape; float cover;
};
Sched S;

void ResetSched(bool keepNoise)
{
    const int noise = keepNoise ? S.noise : 0;
    const double w0 = S.wind[0], w1 = S.wind[1], ev = S.evolve;
    memset(&S, 0, sizeof(S));
    S.noise = noise; S.wind[0] = w0; S.wind[1] = w1; S.evolve = ev;
    S.map[0] = 0; S.map[1] = 1; S.map[2] = 2; S.fresh = true; S.burst = LEVELS; S.shFresh = true;
}

void OnScene(const game::events::Info& i, void*)
{
    if(i.sceneDepth != 1 || !i.sceneArg || !game::sky::SceneHasSky()) return;
    // tanpa kubah Iris ([SkyObjects] Dome=0) atau gagal di GPU ini: awan game
    const bool use = skydome::DomeOn() && !__atomic_load_n(&s_Failed, __ATOMIC_ACQUIRE);
    if(use != s_Used) { s_Used = use; timecyc::SetVolumetricClouds(use); if(!use) skydome::SetCloudGain(1.0f); }
    if(!use) return;                                                      // bobot di blok CoreClouds tetap 0
    const WorldState& w = world::Get();
    if(!(w.sunIrr[3] > 0.0f) || w.surface[2] > 0.5f) return;             // WorldState belum ada / interior
    game::camera::View v;
    if(!game::camera::Read(&v) || !v.valid) return;
    if(__atomic_exchange_n(&s_Lost, 0, __ATOMIC_ACQ_REL)) ResetSched(false);

    Slot& s = s_Slots[s_SlotIdx++ & 7];
    memset(&s, 0, sizeof(s));
    s.hist = -1;

    // ---- cuaca & angin
    const Shape sh = Blend(Weather((int)w.weather[0]), Weather((int)w.weather[1]), w.weather[2]);
    const float C = w.atmos[0];
    const world::Outdoor& cl = world::Clear();
    const uint32_t ms = cl.gameMs;
    float dt = S.haveMs ? (float)(int32_t)(ms - S.lastMs) * 1e-3f : 0.0f;
    S.lastMs = ms; S.haveMs = true;
    if(!(dt > 0.0f)) dt = 0.0f;
    if(dt > 0.2f) dt = 0.2f;
    const float gust = fminf(fmaxf(cl.wind, 0.0f), 2.0f), speed = g_Clouds.wind * SCALE * (0.6f + 0.8f * gust);     // CWeather::Wind 0..1+
    static const float kDir[2] = { 0.8944f, -0.4472f };                    // angin atas barat -> timur (sedikit ke selatan)
    S.wind[0] += (double)(kDir[0] * speed * dt); S.wind[1] += (double)(kDir[1] * speed * dt);
    S.evolve += (double)(dt * (0.4f + 0.12f * speed));

    // ---- lompatan (teleport, ganti cuaca paksa, tidur): peta dihitung ulang tanpa riwayat
    const double cam[3] = { v.pos[0], v.pos[1], v.pos[2] };
    const bool sun = w.sunDir[3] > -0.07f || !(w.moonDir[2] > 0.05f);    // cahaya utama awan: matahari sampai -4 derajat
    const float* ld = sun ? w.sunDir : w.moonDir;
    //      Dibandingkan dengan peta yang sedang dibuat ulang (kalau ada), bukan yang tampil: satu lompatan = satu ulangan
    if(S.valid > 0 && !(S.fresh && S.tile == 0))
    {
        const Epoch& e = S.fresh ? S.e[2] : S.e[1];
        const double dx = cam[0] - e.o[0], dy = cam[1] - e.o[1];
        const float dl = S.haveLight ? S.light[0] * ld[0] + S.light[1] * ld[1] + S.light[2] * ld[2] : 1.0f;
        const bool env = dl < 0.996f || fabsf(C - S.cover) > 0.08f || fabsf(sh.base - S.shape.base) > 100.0f;
        if(env) { S.shTile = 0; S.shFresh = true; }                       // teleport saja: peta bayangan tetap berlaku (kerangka awan)
        if(env || dx * dx + dy * dy > 350.0 * 350.0)
        {
            S.tile = 0; S.fresh = true; S.burst = LEVELS; ++S.gen;
        }
    }
    if(S.tile == 0) { for(int k = 0; k < 3; ++k) S.light[k] = ld[k]; S.haveLight = true; S.cover = C; S.shape = sh; }

    const float base = sh.base;
    float thr, wid; Coverage(C, sh.strat, &thr, &wid);
    auto Mod = [](double x) { double m = fmod(x, (double)PERIOD); return (float)(m < 0 ? m + PERIOD : m); };
    const float evolve = (float)fmod(S.evolve, (double)SHAPE_PERIOD);
    const float c0[4] = { base, sh.thick, sh.sigma * g_Clouds.density, sh.strat }, c1[4] = { thr, 1.0f / wid, g_Clouds.detail, evolve };
    const float c2[4] = { kDir[0], kDir[1], 0.35f * sh.thick * (1.0f - sh.strat), 0.0f }, l0[4] = { ld[0], ld[1], ld[2], 0.03f };
    memcpy(s.p.c0, c0, 16); memcpy(s.p.c1, c1, 16); memcpy(s.p.c2, c2, 16); memcpy(s.p.l0, l0, 16);

    // ---- cahaya: iluminansi acuan = cahaya global tanpa awan (lux)
    const float Eref = fmaxf(cl.sunLux * fmaxf(w.sunDir[2], 0.0f) + cl.moonLux * fmaxf(w.moonDir[2], 0.0f) + cl.skyLux, 1e-4f), pre = w.sky[3];
    float E[3];
    if(sun) SunAt(base + 0.5f * sh.thick, w.sunDir[3], w.atmos[1], E);
    else for(int k = 0; k < 3; ++k) E[k] = w.moonColor[k] * cl.moonLux;
    const float* sc = skydome::Shown().color;
    for(int k = 0; k < 3; ++k)
    {
        s.es[k] = E[k] / Eref;
        s.ea[k] = (skydome::Shown().serial ? sc[k] : 1.0f) * cl.skyLux / Eref;
        s.eg[k] = w.groundIrr[k] / (pre * Eref);
    }
    s.es[3] = 1.0f / (pre * Eref);
    // ---- dekat, di dalam, atau di atas lapisan awan: per piksel; peta tetap untuk pantulan & silau (dicicil lebih jarang)
    const float nearW = g_Clouds.nearOn && S.valid > 0 && __atomic_load_n(&s_NearReady, __ATOMIC_ACQUIRE) ? fminf(fmaxf(((float)cam[2] - (base - 130.0f)) / 60.0f, 0.0f), 1.0f) : 0.0f;
    const float refAlt = base + 0.3f * sh.thick;                          // ketinggian acuan geseran peta
    s.ea[3] = refAlt; s.eg[3] = CIRRUS_ALT;
    s.o[0] = (float)cam[0]; s.o[1] = (float)cam[1]; s.o[2] = (float)cam[2];

    // ---- jadwal
    const bool ready = __atomic_load_n(&s_Ready, __ATOMIC_ACQUIRE) != 0;
    if(S.noise < kNoiseSlices) { s.noise0 = S.noise; s.noiseN = 4; S.noise += 4; }
    else if(ready)
    {
        if(g_Clouds.shadows)
        {
            // peta bayangan: semuanya dalam 8 frame setelah lompatan, lalu satu petak per frame. Bergantian: 4 petak (1280 m) di
            // sekitar kamera, tiap petak 8 frame sekali, jadi perubahan bentuknya halus di dekat pemain; dan sisanya berurutan
            s.shRef = 0.3f * sh.thick;
            const unsigned fr = S.shFrame++;
            if(!S.shFresh && (fr & 1u) == 0)
            {
                const float k = (base + s.shRef - (float)cam[2]) / fmaxf(ld[2], 0.06f), t = PERIOD / 8.0f;
                const int x = (int)floorf(Mod(cam[0] + (double)(ld[0] * k) - S.wind[0]) / t - 0.5f) + (int)(fr >> 1 & 1u);
                const int y = (int)floorf(Mod(cam[1] + (double)(ld[1] * k) - S.wind[1]) / t - 0.5f) + (int)(fr >> 2 & 1u);
                s.shN = 1; s.shW = kShadowHistory; s.sh[0] = (y & 7) * 8 + (x & 7);
            }
            else
            {
                s.shN = S.shFresh ? 8 : 1; s.shW = S.shFresh ? 1.0f : 2.0f * kShadowHistory;
                for(int k = 0; k < s.shN; ++k) s.sh[k] = ((S.shTile + k) * 37 + 5) % TILES;
                S.shTile += s.shN; s.shMip = S.shFresh ? S.shTile >= TILES : S.shTile % 8 == 0;
                if(S.shTile >= TILES) { S.shTile = 0; S.shFresh = false; }
            }
        }
        s.slice0 = S.slice; s.sliceN = S.burst > 0 ? 8 : (int)(++S.odd & 1u);        // setelah lengkap: satu lapisan tiap dua frame
        S.slice = (S.slice + s.sliceN) % LEVELS; if(S.burst > 0) S.burst -= s.sliceN;
        if(S.burst <= 0)
        {
            const bool rush = S.fresh;
            int n = (TILES + g_Clouds.updateFrames - 1) / g_Clouds.updateFrames;
            if(nearW >= 1.0f) n = (n + 1) / 2;
            if(rush && n < 8) n = 8;
            if(S.tile == 0) { Epoch& e = S.e[2]; for(int k = 0; k < 3; ++k) e.o[k] = cam[k]; e.w[0] = S.wind[0]; e.w[1] = S.wind[1]; }
            const Epoch& c = S.e[2]; const Epoch& b = S.e[1];
            // semua petak satu peta memakai asal yang sama: tidak ada sambungan antar petak
            s.o[0] = (float)c.o[0]; s.o[1] = (float)c.o[1]; s.o[2] = (float)c.o[2];
            s.w[0] = Mod(c.w[0]); s.w[1] = Mod(c.w[1]); s.w[2] = 40000.0f; s.w[3] = sh.cirrus * g_Clouds.cirrus * 1.5f;
            const bool hist = S.valid > 0 && !S.fresh;
            s.target = S.map[2]; s.hist = hist ? S.map[1] : -1;
            if(hist)
            {
                s.h[0] = (float)((c.o[0] - b.o[0]) - (c.w[0] - b.w[0])); s.h[1] = (float)((c.o[1] - b.o[1]) - (c.w[1] - b.w[1]));
                s.h[2] = (float)(c.o[2] - b.o[2]);
            }
            s.h[3] = hist ? kHistory : 1.0f;
            for(int k = 0; k < n && S.tile < TILES; ++k)
            {
                Tile& t = s.tiles[s.nTiles++];
                t.index = (S.tile * 37 + 5) % TILES;
                t.jitter = (float)fmod((double)S.gen * 0.61803398875, 1.0);
                ++S.tile;
            }
        }
    }
    // ---- peta selesai: B -> A, C -> B
    if(S.tile >= TILES)
    {
        const int old = S.map[0]; const Epoch eo = S.e[0];
        if(S.valid == 0 || S.fresh)                                       // pertama / lompatan: langsung tampil
        {
            const int cur = S.map[2];
            S.map[2] = S.map[1]; S.map[1] = cur; S.e[1] = S.e[2]; S.map[0] = old; S.e[0] = S.e[1];
            S.valid = 1;
        }
        else
        {
            S.map[0] = S.map[1]; S.e[0] = S.e[1];
            S.map[1] = S.map[2]; S.e[1] = S.e[2];
            S.map[2] = old; S.e[2] = eo; S.valid = 2;
        }
        S.tile = 0; S.fresh = false; ++S.gen; ++s_NMaps;
    }

    // ---- tampil
    const float want = S.valid > 0 ? 1.0f : 0.0f;
    S.weight = S.weight < want ? fminf(S.weight + fmaxf(dt, 0.008f) * 1.5f, want) : want;
    s.showA = S.valid == 2 ? S.map[0] : S.map[1]; s.showB = S.map[1];
    UBO& u = s.ubo;
    const float gain = DirectGain(C);
    u.cam[0] = (float)cam[0]; u.cam[1] = (float)cam[1]; u.cam[2] = (float)cam[2]; u.cam[3] = S.weight;
    u.mix[0] = S.valid == 2 ? (float)S.tile / (float)TILES : 1.0f; u.mix[1] = pre * Eref; u.mix[2] = nearW; u.mix[3] = gain;
    for(int m = 0; m < 2; ++m)
    {
        const Epoch& e = S.valid == 2 && m == 0 ? S.e[0] : S.e[1];
        float* d = m ? u.b : u.a;
        d[0] = (float)((cam[0] - e.o[0]) - (S.wind[0] - e.w[0])); d[1] = (float)((cam[1] - e.o[1]) - (S.wind[1] - e.w[1])); d[2] = (float)(cam[2] - e.o[2]);
    }
    u.a[3] = refAlt; u.b[3] = g_Clouds.shadows ? 1.0f : 0.0f;
    u.light[0] = ld[0]; u.light[1] = ld[1]; u.light[2] = ld[2]; u.light[3] = base;
    u.wind[0] = Mod(S.wind[0]); u.wind[1] = Mod(S.wind[1]); u.wind[2] = 1.0f / PERIOD; u.wind[3] = sh.thick;
    skydome::SetCloudGain(1.0f + (gain - 1.0f) * S.weight);
    Near& nr = s.near;
    nr.weight = nearW * S.weight; nr.mul = pre * Eref;
    for(int k = 0; k < 3; ++k) { nr.cam[k] = cam[k]; nr.o[k] = (float)cam[k]; }
    nr.wind[0] = S.wind[0]; nr.wind[1] = S.wind[1];
    nr.w[0] = u.wind[0]; nr.w[1] = u.wind[1]; nr.w[2] = 40000.0f; nr.w[3] = sh.cirrus * g_Clouds.cirrus * 1.5f;
    memcpy(nr.es, s.es, 16); memcpy(nr.ea, s.ea, 16); memcpy(nr.eg, s.eg, 16);
    pass::Emit(CloudPass, &s, 0);
}

} // namespace

bool Init()
{
    s_Active = false;
    if(!g_Clouds.enabled) { Log("[awan] nonaktif ([Clouds] Enabled=0): awan game"); return false; }
    if(!game::camera::Init()) { Log("[awan] kamera game tidak terbaca -> awan game"); return false; }
    s_W = 1024 * g_Clouds.quality; s_H = s_W / 4;
    s_Weather = (uint8_t*)malloc((size_t)(kWeatherN * kWeatherN * 4));
    if(!s_Weather) return false;
    timespec t0, t1; clock_gettime(CLOCK_MONOTONIC, &t0);
    CoverageMap(s_Weather, kWeatherN);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    ResetSched(false);
    s_Active = true;
    pass::AddSync(RenderSync);
    shader::SetBinding(shader::BLOCK_CLOUDS, UBO_BINDING);
    frame::On(game::events::SCENE_BEFORE, OnScene);                       // sebelum core/gbuffer (urutan Init)
    s_Prof = gpuprof::Segment("awan volumetrik", gpuprof::PASSES);
    Log("[awan] aktif: tutupan & jenis awan dari cuaca game, dasar 420-620 m, pembaruan tiap %d frame, bayangan awan %s (peta tutupan %.0f ms)",
        g_Clouds.updateFrames, g_Clouds.shadows ? "ya" : "tidak", (double)(t1.tv_sec - t0.tv_sec) * 1e3 + (double)(t1.tv_nsec - t0.tv_nsec) * 1e-6);
    return true;
}

void AddStages() { if(s_Active) hdr::AddStage(NearStage, "awan per piksel"); }

void LogSummary()
{
    if(!s_Active) return;
    Log("[awan] %u peta selesai, %u petak, %u lapisan volume cahaya, %u petak bayangan, %u frame per piksel (terbang di awan); tutupan %.2f, dasar %.0f m, tebal %.0f m%s", s_NMaps, s_NTiles, s_NSlices, s_NShadow, s_NNear,
        S.cover, S.shape.base, S.shape.thick, __atomic_load_n(&s_Failed, __ATOMIC_ACQUIRE) ? " | GAGAL di GPU ini -> awan game" : "");
}

void NearForTest(const gbuffer::FrameDepth& fd, unsigned layerTex, unsigned sceneFbo, int w, int h)
{
    pass::Context c; memset(&c, 0, sizeof(c)); c.frame = R.nearFrame; c.contextSerial = R.serial;
    s_NearReady = EnsureNearPrograms(); R.stageFrame = c.frame;
    if(w > 0) NearDraw(c, fd, layerTex, 0, 0, sceneFbo, w, h);
}

void SetDirectForTest(bool on) { R.direct = on; }

void GetTestInfo(TestInfo* o)
{
    o->active = s_Active; o->ready = s_Ready != 0; o->failed = s_Failed != 0; o->width = s_W; o->height = s_H;
    o->near = s_NNear; o->nearWeight = R.near.weight; o->maps = s_NMaps; o->tiles = s_NTiles; o->slices = s_NSlices; o->weight = S.weight;
    for(int k = 0; k < 3; ++k) o->tex[k] = R.map[k];
    o->shadow = R.shadow; o->shadowTiles = s_NShadow; o->vol = R.vol; o->noise[0] = R.shape; o->noise[1] = R.detail; o->mirror = s_Mirror;
}

void ResetForTest()
{
    s_Active = s_Used = false; memset(&R, 0, sizeof(R)); memset(&S, 0, sizeof(S)); s_Ready = s_Failed = s_Lost = s_NearReady = 0;
    s_NTiles = s_NSlices = s_NMaps = s_NNear = s_NShadow = 0; s_SlotIdx = 0;
    free(s_Weather); s_Weather = nullptr;
    timecyc::SetVolumetricClouds(false); skydome::SetCloudGain(1.0f);
}

} // namespace iris::cloud
