// exposure.cpp - lihat exposure.h
#include "core/exposure.h"
#include "core/frame.h"
#include "core/gpuprof.h"
#include "core/pass.h"
#include "core/shader.h"
#include "core/world.h"
#include "platform/gl.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

namespace iris::exposure {

Settings g_Exposure;

static const cfg::Key kKeys[] =
{
    cfg::Bool("Metering", &g_Exposure.metering, true, cfg::RESTART, "Exposure ikut layar",
              "exposure mengikuti luminans rata-rata layar (bobot tengah), bukan hanya cahaya di tempat pemain:\n"
              "kolong/terowongan perlahan terang, keluar ke tempat terang sempat silau"),
    cfg::Float("Weight", &g_Exposure.weight, 0.75f, 0.0f, 1.0f, 0.05f, cfg::LIVE, "Bobot layar",
               "0..1: seberapa jauh EV mengikuti layar (0 = light meter insiden saja)"),
    cfg::Float("Key", &g_Exposure.key, 0.18f, 0.05f, 0.5f, 0.01f, cfg::LIVE, "Reflektansi rata-rata (key)",
               "reflektansi rata-rata adegan untuk kalibrasi (0.18 = kartu abu-abu, sama dengan light meter insiden)"),
    cfg::Float("MaxBrighten", &g_Exposure.maxBrighten, 2.0f, 0.0f, 5.0f, 0.1f, cfg::LIVE, "Batas dinaikkan saat gelap",
               "batas beda EV layar terhadap light meter insiden saat layar gelap (EV)"),
    cfg::Float("MaxDarken", &g_Exposure.maxDarken, 1.5f, 0.0f, 5.0f, 0.1f, cfg::LIVE, "Batas diturunkan saat terang",
               "batas beda EV layar terhadap light meter insiden saat layar terang (EV)"),
    cfg::Float("AdaptBright", &g_Exposure.adaptBright, 0.8f, 0.1f, 10.0f, 0.1f, cfg::LIVE, "Adaptasi ke terang",
               "waktu adaptasi ke tempat lebih terang (detik nyata, mata cepat)"),
    cfg::Float("AdaptDark", &g_Exposure.adaptDark, 4.0f, 0.1f, 20.0f, 0.1f, cfg::LIVE, "Adaptasi ke gelap",
               "waktu adaptasi ke tempat lebih gelap (detik nyata, mata lambat)"),
};
const cfg::Section kSection = { "Exposure", "Exposure dari luminans layar (EXPOSURE.md).", kKeys, IRIS_COUNTOF(kKeys) };

// ================================================================== bagian murni
float TargetOffset(float log2L, float evIncident)
{
    // light meter pantulan yang dikalibrasi sama dengan light meter insiden (C = 250, ISO 100):
    // adegan rata-rata ber-reflektansi "key" di bawah iluminansi E -> L = key E / pi -> EV = log2(pi L / (key 2.5))
    const Settings& g = g_Exposure;
    float key = g.key > 0.01f ? g.key : 0.18f;
    float evScreen = log2L + log2f(3.14159265f / (key * 2.5f));
    float d = evScreen - evIncident;
    float lo = -fabsf(g.maxBrighten), hi = fabsf(g.maxDarken);
    d = d < lo ? lo : d > hi ? hi : d;
    float w = g.weight < 0.0f ? 0.0f : g.weight > 1.0f ? 1.0f : g.weight;
    return d * w;
}

float Adapt(float offset, float target, float dt)
{
    // target lebih rendah = EV turun = exposure naik = pindah ke tempat lebih gelap: adaptasi gelap (lambat)
    float tau = target < offset ? g_Exposure.adaptDark : g_Exposure.adaptBright;
    if(tau < 0.01f) tau = 0.01f;
    if(dt < 0.0f) dt = 0.0f;
    if(dt > 1.0f) dt = 1.0f;
    return offset + (target - offset) * (1.0f - expf(-dt / tau));
}

// ================================================================== hasil ukur (antar thread)
static int64_t  s_ResNs;                     // waktu hasil diambil (CLOCK_MONOTONIC, ns), 0 = belum ada
static uint32_t s_ResBits;                   // log2 L (float)
static int64_t NowNs() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (int64_t)t.tv_sec * 1000000000ll + t.tv_nsec; }

void Publish(float log2L)
{
    uint32_t b; memcpy(&b, &log2L, 4);
    __atomic_store_n(&s_ResBits, b, __ATOMIC_RELAXED);
    __atomic_store_n(&s_ResNs, NowNs(), __ATOMIC_RELEASE);
}

bool Measured(float* log2L, float* ageSec)
{
    int64_t ns = __atomic_load_n(&s_ResNs, __ATOMIC_ACQUIRE);
    if(!ns) return false;
    uint32_t b = __atomic_load_n(&s_ResBits, __ATOMIC_RELAXED);
    float v; memcpy(&v, &b, 4);
    if(!isfinite(v)) return false;
    if(log2L) *log2L = v;
    if(ageSec) *ageSec = (float)((double)(NowNs() - ns) * 1e-9);
    return true;
}

// ================================================================== thread render
namespace {

constexpr int kW = 256, kH = 128, kLevels = 9, kRing = 3;
struct GLRes
{
    unsigned serial;
    bool     failed, blitChecked, logged;
    GLuint   prog;
    GLint    uSize;
    GLuint   copyTex, copyFbo, meterTex, meterFbo, topFbo;
    GLuint   pbo[kRing];
    void*    fence[kRing];
    uint32_t issued[kRing];
    uint32_t next;
    GLuint   srcFb;
};
GLRes M;
uint64_t s_Measured, s_Skipped, s_Frames;
bool     s_Active, s_Scene;

bool MakeFbo(GLuint& fbo, GLuint tex, int level)
{
    gl.glGenFramebuffers(1, &fbo);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, level);
    GLenum db = GL_COLOR_ATTACHMENT0;
    gl.glDrawBuffers(1, &db);
    gl.glReadBuffer(GL_COLOR_ATTACHMENT0);
    return gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

bool EnsureGL(unsigned serial)
{
    if(M.serial == serial && M.prog) return true;
    if(M.serial == serial && M.failed) return false;
    memset(&M, 0, sizeof(M));                 // konteks baru: nama GL lama tidak berlaku lagi
    M.serial = serial;
    M.failed = true;

    shader::Program pg; SB err;
    int r = shader::ComposePass("exposure_meter", 0, pg, err);
    if(r != 1)
    {
        Log("[exposure] exposure_meter: %s -> pengukur layar nonaktif", r == 0 ? "file shader tidak ada" : err.c_str());
        shader::ProgramFree(pg);
        return false;
    }
    char log[1024] = {};
    M.prog = pass::CompileProgram(pg.vs, pg.fs, log, sizeof(log));
    shader::ProgramFree(pg);
    if(!M.prog) { Log("[exposure] exposure_meter gagal compile/link: %s", log); return false; }
    M.uSize = gl.glGetUniformLocation(M.prog, "uSize");

    while(gl.glGetError() != 0) {}
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glGenTextures(1, &M.copyTex);
    gl.glBindTexture(GL_TEXTURE_2D, M.copyTex);
    gl.glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA16F, kW, kH);      // float: RT HDR tidak terpotong di 1
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl.glGenTextures(1, &M.meterTex);
    gl.glBindTexture(GL_TEXTURE_2D, M.meterTex);
    gl.glTexStorage2D(GL_TEXTURE_2D, kLevels, GL_RG16F, kW, kH);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl.glBindTexture(GL_TEXTURE_2D, 0);
    bool ok = MakeFbo(M.copyFbo, M.copyTex, 0);
    ok = MakeFbo(M.meterFbo, M.meterTex, 0) && ok;
    ok = MakeFbo(M.topFbo, M.meterTex, kLevels - 1) && ok;
    gl.glGenBuffers(kRing, M.pbo);
    for(int i = 0; i < kRing; ++i)
    {
        gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, M.pbo[i]);
        gl.glBufferData(GL_PIXEL_PACK_BUFFER, 16, nullptr, GL_STREAM_READ);
    }
    gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    GLenum e = gl.glGetError();
    if(!ok || e)
    {
        Log("[exposure] GAGAL: target ukur (RGBA16F %dx%d, RG16F + mipmap) tidak lengkap (0x%X) -> pengukur layar nonaktif", kW, kH, e);
        return false;
    }
    M.failed = false;
    return true;
}

// ambil hasil yang sudah selesai di GPU (tanpa menunggu), terbaru menang
void Poll()
{
    uint32_t best = 0; float bestV = 0; bool have = false;
    for(int i = 0; i < kRing; ++i)
    {
        if(!M.fence[i]) continue;
        GLenum r = gl.glClientWaitSync(M.fence[i], 0, 0);
        if(r != GL_ALREADY_SIGNALED && r != GL_CONDITION_SATISFIED) continue;
        gl.glDeleteSync(M.fence[i]); M.fence[i] = nullptr;
        gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, M.pbo[i]);
        const float* p = (const float*)gl.glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, 16, GL_MAP_READ_BIT);
        if(p)
        {
            float v = p[1] > 1e-6f ? p[0] / p[1] : NAN;
            gl.glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
            if(isfinite(v) && (!have || M.issued[i] > best)) { best = M.issued[i]; bestV = v; have = true; }
        }
    }
    gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    if(have) { Publish(bestV); ++s_Measured; }
}

// pass dengan penjaga state GL (pass::Run): binding & state yang diubah di sini dipulihkan
int s_Prof = -1;

void MeterPass(const pass::Context& c, void*)
{
    gpuprof::Scope prof(s_Prof);
    if(!EnsureGL(c.contextSerial)) return;
    Poll();
    int slot = (int)(M.next % kRing);
    if(M.fence[slot]) { ++s_Skipped; return; }                   // GPU masih jauh tertinggal: lewati frame ini
    int vx = c.viewport[0], vy = c.viewport[1], w = c.viewport[2], h = c.viewport[3];
    if(w < 16 || h < 16) return;

    // 1. salin warna RT dunia (filter linear = rata-rata kotak kasar)
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, c.drawFbo);
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, M.copyFbo);
    pass::Discard(1, false, pass::FBO_DRAW);
    if(!M.blitChecked) while(gl.glGetError() != 0) {}
    gl.glBlitFramebuffer(vx, vy, vx + w, vy + h, 0, 0, kW, kH, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    if(!M.blitChecked)
    {
        GLenum e = gl.glGetError();
        if(e)
        {
            Log("[exposure] GAGAL: salin warna FBO %u ditolak driver (0x%X) -> pengukur layar nonaktif", c.drawFbo, e);
            M.failed = true; gl.glDeleteProgram(M.prog); M.prog = 0;
            return;
        }
        M.blitChecked = true;
    }
    if(!M.logged || M.srcFb != c.drawFbo)
    {
        Log("[exposure] warna dunia: FBO %u %dx%d -> ukur %dx%d, rata-rata log berbobot tengah", c.drawFbo, w, h, kW, kH);
        M.logged = true; M.srcFb = c.drawFbo;
    }

    // 2. luminans mutlak per texel
    gl.glDisable(GL_BLEND); gl.glDisable(GL_DEPTH_TEST); gl.glDisable(GL_CULL_FACE); gl.glDisable(GL_STENCIL_TEST);
    gl.glDepthMask(GL_FALSE);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, M.meterFbo);
    pass::Discard(1);
    gl.glViewport(0, 0, kW, kH);
    gl.glUseProgram(M.prog);
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glBindTexture(GL_TEXTURE_2D, M.copyTex);
    const float size[4] = { (float)kW, (float)kH, 0, 0 };
    gl.glUniform4fv(M.uSize, 1, size);
    pass::DrawFullscreen();

    // 3. rata-rata: mipmap sampai 1x1
    gl.glBindTexture(GL_TEXTURE_2D, M.meterTex);
    gl.glGenerateMipmap(GL_TEXTURE_2D);

    // 4. baca 1x1 ke PBO (asinkron)
    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, M.topFbo);
    gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, M.pbo[slot]);
    gl.glReadPixels(0, 0, 1, 1, GL_RGBA, GL_FLOAT, nullptr);
    gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    M.fence[slot] = gl.glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    M.issued[slot] = ++M.next;
}

// ================================================================== thread game
void OnScene(const game::events::Info& i, void*)
{
    if(i.sceneDepth == 1 && i.sceneArg) s_Scene = true;
}

void OnPost(const game::events::Info&, void*)
{
    bool sc = s_Scene;
    s_Scene = false;
    if(!sc) return;
    const WorldState& w = world::Get();
    if(!(w.sunIrr[3] > 0.0f) || w.surface[2] > 0.5f) return;      // interior: jalur asli game, tanpa ukur
    pass::Emit(MeterPass, nullptr);
    ++s_Frames;
}

const world::ScreenExposure kScreen = { Measured, TargetOffset, Adapt };

} // namespace

bool Init()
{
    s_Active = false;
    s_Scene = false;
    world::SetScreenExposure(nullptr);
    if(!g_Exposure.metering)
    {
        Log("[exposure] pengukur layar nonaktif ([Exposure] Metering=0): exposure dari light meter insiden saja");
        return false;
    }
    frame::On(game::events::SCENE_BEFORE, OnScene);
    frame::On(game::events::POST_BEFORE, OnPost);
    s_Prof = gpuprof::Segment("exposure");
    world::SetScreenExposure(&kScreen);
    s_Active = true;
    Log("[exposure] pengukur layar aktif: bobot %.2f, kunci %.2f, batas +%.1f / -%.1f EV, adaptasi terang %.1f s / gelap %.1f s",
        g_Exposure.weight, g_Exposure.key, fabsf(g_Exposure.maxBrighten), fabsf(g_Exposure.maxDarken), g_Exposure.adaptBright,
        g_Exposure.adaptDark);
    return true;
}

void LogSummary()
{
    if(!s_Active) return;
    float lg = 0, age = 0;
    if(!Measured(&lg, &age)) { Log("[exposure] %llu frame: belum ada hasil ukur", (unsigned long long)s_Frames); return; }
    float evScreen = lg + log2f(3.14159265f / ((g_Exposure.key > 0.01f ? g_Exposure.key : 0.18f) * 2.5f));
    Log("[exposure] %llu frame, %llu ukur (%llu dilewati): layar %.1f cd/m2 (rata-rata log, EV %.2f), EV dipakai %.2f",
        (unsigned long long)s_Frames, (unsigned long long)s_Measured, (unsigned long long)s_Skipped, exp2f(lg), evScreen,
        world::Get().sky[2]);
}

void ResetResultForTest()
{
    __atomic_store_n(&s_ResNs, (int64_t)0, __ATOMIC_RELEASE);
    s_Scene = false;
}

void ResetForTest()
{
    __atomic_store_n(&s_ResNs, (int64_t)0, __ATOMIC_RELEASE);
    memset(&M, 0, sizeof(M));
    s_Measured = s_Skipped = s_Frames = 0;
    s_Active = s_Scene = false;
}

} // namespace iris::exposure
