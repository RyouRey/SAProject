// post.cpp - lihat post.h
#include "feature/post.h"
#include "core/gbuffer.h"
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

namespace iris::post {

Settings g_Post;

static const cfg::Key kKeys[] =
{
    cfg::Bool("Bloom", &g_Post.bloom, true, cfg::RESTART, "Bloom",
              "sebagian kecil cahaya tersebar di lensa/mata (lampu malam, kilau matahari di kaca & cat mobil);\n"
              "hemat energi: bidang rata tidak berubah"),
    cfg::Float("BloomStrength", &g_Post.strength, 0.04f, 0.0f, 0.5f, 0.005f, cfg::LIVE, "Kekuatan bloom",
               "bagian cahaya yang tersebar (0.04 = 4%)"),
    cfg::Float("BloomRadius", &g_Post.radius, 0.65f, 0.0f, 0.95f, 0.05f, cfg::LIVE, "Lebar bloom", "0..0.95: makin besar, pendar makin lebar"),
    cfg::Int("BloomLevels", &g_Post.levels, 6, 2, kMaxLevels, cfg::RESTART, "Tingkat bloom", "tingkat setengah-resolusi (2..8)"),
    cfg::Float("Starburst", &g_Post.starburst, 0.0f, 0.0f, 0.01f, 0.0005f, cfg::LIVE, "Starburst",
               "bagian cahaya yang didifraksikan tepi bilah bukaan menjadi jari-jari cahaya, untuk SEMUA sumber terang\n"
               "(lampu jalan, lampu mobil, pantulan matahari). 0 = mati; kamera nyata ~0.001. Lampu selain matahari butuh Bloom=1"),
    cfg::Int("ApertureBlades", &g_Post.blades, 6, 3, 12, cfg::LIVE, "Bilah bukaan lensa",
             "genap N -> N jari, ganjil N -> 2N jari; juga bentuk hantu lens flare"),
    cfg::Float("LensFlare", &g_Post.lensFlare, 0.0f, 0.0f, 1.0f, 0.05f, cfg::LIVE, "Lens flare",
               "hantu pantulan ganda dua permukaan lensa = gambar bukaan segienam, fluks R^2 E. 0 = mati"),
    cfg::Float("LensReflect", &g_Post.lensReflect, 0.5f, 0.0f, 4.0f, 0.1f, cfg::LIVE, "Pantulan permukaan lensa (%)",
               "0.3-0.5 lapisan multi modern, 1-2 kamera HP/lapisan tunggal, 4 tanpa lapisan"),
    cfg::Float("SunGlare", &g_Post.sunGlare, 0.01f, 0.0f, 0.1f, 0.002f, cfg::LIVE, "Silau lensa",
               "veiling glare: bagian cahaya matahari yang dihamburkan lensa ke ekor PSF 1/sudut^2 (0.01 = 1%, lensa\n"
               "bagus), menimpa seluruh gambar selama piringan terlihat"),
    cfg::Bool("Purkinje", &g_Post.purkinje, true, cfg::LIVE, "Penglihatan malam",
              "efek Purkinje: di bawah ~3 cd/m2 batang retina mengambil alih -> warna memudar, merah menggelap & biru\n"
              "menerang; di bawah ~0.01 cd/m2 hampir abu-abu kebiruan. Dari luminans mutlak tiap piksel (lampu terang\n"
              "tetap berwarna). Interior tidak (cahaya game)"),
    cfg::Float("Vignetting", &g_Post.vignetting, 1.0f, 0.0f, 1.0f, 0.05f, cfg::LIVE, "Vignetting alami",
               "cos^4: tepi & sudut gambar lebih gelap karena cahaya masuk bukaan dengan miring. 1 = fisika penuh,\n"
               "0 = mati. Pusat gambar & exposure tidak berubah"),
};
const cfg::Section kSection = { "HDR", "Efek kamera & mata di render target HDR: bloom, starburst, lensa, penglihatan malam (HDR.md).",
                                kKeys, IRIS_COUNTOF(kKeys) };

namespace {

struct Render
{
    unsigned serial;
    bool     progFailed, streakTried, logged, streakLogged;
    GLuint   progDown, progUp, progStreak;
    GLint    dParams, uParams, uRadius, sStar, sSize, sTexel;
    int      w, h, nReq, n;
    bool     targetFailed;
    GLuint   down[kMaxLevels], downFbo[kMaxLevels], up[kMaxLevels], upFbo[kMaxLevels];
    int      lw[kMaxLevels], lh[kMaxLevels];
    GLuint   streakTex, streakFbo; int sw, sh;
    float    lastVW[2];
    // uji
    bool     bloomOn, streakOn, vigOn, purkOn;
    float    purk[4], vig[4], opt[4];
};
Render R;
bool     s_Active;
uint64_t s_Frames, s_Bloom, s_Streak, s_Purk, s_Vig;

GLuint BuildProgram(const char* base)
{
    shader::Program pg; SB err;
    int r = shader::ComposePass(base, 0, pg, err);
    char log[1024] = {};
    GLuint p = r == 1 ? pass::CompileProgram(pg.vs, pg.fs, log, sizeof(log)) : 0;
    if(!p) Log("[post] %s %s: %s", base, r == 1 ? "gagal compile/link" : "tidak tersusun", r == 1 ? log : err.c_str());
    shader::ProgramFree(pg);
    return p;
}

GLuint MakeTarget(int w, int h, GLuint& fbo)
{
    GLuint t = 0;
    gl.glGenTextures(1, &t);
    gl.glBindTexture(GL_TEXTURE_2D, t);
    gl.glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA16F, w, h);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.glGenFramebuffers(1, &fbo);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
    GLenum db = GL_COLOR_ATTACHMENT0;
    gl.glDrawBuffers(1, &db);
    return t;
}

void FreeTargets()
{
    for(int i = 0; i < kMaxLevels; ++i)
    {
        if(R.down[i]) gl.glDeleteTextures(1, &R.down[i]);
        if(R.up[i]) gl.glDeleteTextures(1, &R.up[i]);
        if(R.downFbo[i]) gl.glDeleteFramebuffers(1, &R.downFbo[i]);
        if(R.upFbo[i]) gl.glDeleteFramebuffers(1, &R.upFbo[i]);
        R.down[i] = R.up[i] = R.downFbo[i] = R.upFbo[i] = 0;
    }
    if(R.streakTex) { gl.glDeleteTextures(1, &R.streakTex); gl.glDeleteFramebuffers(1, &R.streakFbo); }
    R.streakTex = R.streakFbo = 0; R.sw = R.sh = 0;
    R.n = 0;
}

bool EnsurePrograms(unsigned serial)
{
    if(R.serial != serial)
    {
        memset(&R, 0, sizeof(R));                    // konteks baru: nama GL lama tidak berlaku
        R.serial = serial;
    }
    if(R.progFailed) return false;
    if(R.progDown) return true;
    R.progDown = BuildProgram("hdr_down");
    R.progUp = BuildProgram("hdr_up");
    if(!R.progDown || !R.progUp) { R.progFailed = true; Log("[post] shader bloom tidak siap -> tanpa bloom & starburst lampu"); return false; }
    R.dParams = gl.glGetUniformLocation(R.progDown, "uParams");
    R.uParams = gl.glGetUniformLocation(R.progUp, "uParams"); R.uRadius = gl.glGetUniformLocation(R.progUp, "uRadius");
    return true;
}

bool EnsureTargets(int w, int h)
{
    const int want = g_Post.levels;
    if(R.n && R.w == w && R.h == h && R.nReq == want) return true;
    if(R.targetFailed && R.w == w && R.h == h && R.nReq == want) return false;
    FreeTargets();
    R.w = w; R.h = h; R.nReq = want; R.targetFailed = true;
    while(gl.glGetError() != 0) {}
    gl.glActiveTexture(GL_TEXTURE0);
    bool ok = true;
    int lw = w, lh = h, n = 0;
    for(int i = 0; i < want && ok; ++i)
    {
        lw = (lw + 1) / 2; lh = (lh + 1) / 2;
        if(lw < 2 || lh < 2) break;
        R.lw[i] = lw; R.lh[i] = lh;
        R.down[i] = MakeTarget(lw, lh, R.downFbo[i]);
        ok = ok && gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        R.up[i] = MakeTarget(lw, lh, R.upFbo[i]);
        ok = ok && gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        ++n;
    }
    gl.glBindTexture(GL_TEXTURE_2D, 0);
    GLenum e = gl.glGetError();
    if(!ok || e || !n)
    {
        Log("[post] GAGAL: rantai bloom RGBA16F dari %dx%d tidak lengkap (0x%X) -> tanpa bloom", w, h, e);
        FreeTargets();
        return false;
    }
    R.n = n; R.targetFailed = false;
    Log("[post] rantai bloom %d tingkat dari %dx%d (terkecil %dx%d)", n, w, h, R.lw[n - 1], R.lh[n - 1]);
    return true;
}

// starburst semua sumber terang (hdr_streak): jari difraksi dari rantai turun tingkat 0..4, target ukuran tingkat 1
bool StreakPass()
{
    const int n = R.n;
    if(!(g_Post.starburst > 0.0f) || n < 2) return false;
    if(!R.progStreak)
    {
        if(R.streakTried) return false;
        R.streakTried = true;
        R.progStreak = BuildProgram("hdr_streak");
        if(!R.progStreak) { Log("[post] hdr_streak tidak siap -> starburst lampu mati (matahari tetap)"); return false; }
        R.sStar = gl.glGetUniformLocation(R.progStreak, "uStar");
        R.sSize = gl.glGetUniformLocation(R.progStreak, "uSize");
        R.sTexel = gl.glGetUniformLocation(R.progStreak, "uTexel");
    }
    const int tw = R.lw[1], th = R.lh[1];
    if(!R.streakTex || R.sw != tw || R.sh != th)
    {
        if(R.streakTex) { gl.glDeleteTextures(1, &R.streakTex); gl.glDeleteFramebuffers(1, &R.streakFbo); R.streakTex = R.streakFbo = 0; }
        gl.glActiveTexture(GL_TEXTURE0);
        R.streakTex = MakeTarget(tw, th, R.streakFbo);
        R.sw = tw; R.sh = th;
        if(gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        {
            Log("[post] target starburst %dx%d tidak lengkap -> starburst lampu mati", tw, th);
            gl.glDeleteTextures(1, &R.streakTex); gl.glDeleteFramebuffers(1, &R.streakFbo); R.streakTex = R.streakFbo = 0;
            R.progStreak = 0;
            return false;
        }
    }
    const int levels = n < 5 ? n : 5;
    const int blades = g_Post.blades;
    int lines = (blades & 1) ? blades : blades / 2;           // genap N: N jari (N/2 garis); ganjil: 2N jari (N garis)
    if(lines > 8) lines = 8;
    // energi sama per tingkat: jari tingkat L 2^L kali lebih panjang DAN lebih lebar -> di garis tengah ~ 1/t^2,
    // lebar ~ t (sama dengan starburst analitik matahari)
    float tx[5 * 4] = {};
    for(int L = 0; L < levels; ++L)
    {
        tx[L * 4 + 0] = 1.0f / (float)R.lw[L]; tx[L * 4 + 1] = 1.0f / (float)R.lh[L];
        tx[L * 4 + 2] = 1.0f / (float)levels;
    }
    const float st[4] = { (float)lines, 0.2618f, (float)levels, 0.0f }, sz[4] = { 1.0f / (float)tw, 1.0f / (float)th, 0, 0 };
    gl.glBindFramebuffer(GL_FRAMEBUFFER, R.streakFbo);
    pass::Discard(1);
    gl.glViewport(0, 0, tw, th);
    gl.glUseProgram(R.progStreak);
    for(int L = 0; L < 5; ++L) { gl.glActiveTexture(GL_TEXTURE0 + L); gl.glBindTexture(GL_TEXTURE_2D, R.down[L < levels ? L : 0]); }
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glUniform4fv(R.sStar, 1, st); gl.glUniform4fv(R.sSize, 1, sz); gl.glUniform4fv(R.sTexel, 5, tx);
    pass::DrawFullscreen();
    if(!R.streakLogged)
    {
        R.streakLogged = true;
        Log("[post] starburst semua sumber terang: %.4f cahaya ke %d jari (%d bilah), %d tingkat rantai bloom, target %dx%d",
            g_Post.starburst, lines * 2, blades, levels, tw, th);
    }
    ++s_Streak;
    return true;
}

// ---- thread render: tahap post core/hdr
void Stage(const hdr::Scene& s, hdr::ResolveInputs& in)
{
    R.bloomOn = R.streakOn = R.vigOn = R.purkOn = false;
    if(!EnsurePrograms(s.ctx->contextSerial)) return;
    ++s_Frames;
    // lensa: masukan optik matahari (energi dari feature/skyobj; tanpa matahari Iris tidak berefek)
    const float Rl = g_Post.lensReflect * 0.01f;
    in.opt[0] = g_Post.sunGlare; in.opt[1] = g_Post.starburst; in.opt[2] = Rl * Rl * g_Post.lensFlare; in.opt[3] = (float)g_Post.blades;
    memcpy(R.opt, in.opt, sizeof(R.opt));

    // bloom (rantai turun juga untuk starburst semua sumber terang)
    const float str = g_Post.bloom ? g_Post.strength : 0.0f;
    const bool wantStar = g_Post.bloom && g_Post.starburst > 0.0f;
    if((str > 0.0f || wantStar) && EnsureTargets(s.w, s.h))
    {
        const int n = R.n;
        gl.glUseProgram(R.progDown);
        gl.glActiveTexture(GL_TEXTURE0);
        for(int i = 0; i < n; ++i)
        {
            const int sw = i ? R.lw[i - 1] : s.w, sh = i ? R.lh[i - 1] : s.h;
            gl.glBindFramebuffer(GL_FRAMEBUFFER, R.downFbo[i]);
            pass::Discard(1);
            gl.glViewport(0, 0, R.lw[i], R.lh[i]);
            gl.glBindTexture(GL_TEXTURE_2D, i ? R.down[i - 1] : s.sceneTex);
            const float p[4] = { 1.0f / (float)sw, 1.0f / (float)sh, i ? 0.0f : 1.0f, 0.0f };
            gl.glUniform4fv(R.dParams, 1, p);
            pass::DrawFullscreen();
        }
        if(str > 0.0f)
        {
            gl.glUseProgram(R.progUp);
            gl.glUniform1f(R.uRadius, g_Post.radius);
            for(int i = n - 2; i >= 0; --i)
            {
                const GLuint low = i + 1 == n - 1 ? R.down[n - 1] : R.up[i + 1];
                gl.glBindFramebuffer(GL_FRAMEBUFFER, R.upFbo[i]);
                pass::Discard(1);
                gl.glViewport(0, 0, R.lw[i], R.lh[i]);
                gl.glActiveTexture(GL_TEXTURE0); gl.glBindTexture(GL_TEXTURE_2D, R.down[i]);
                gl.glActiveTexture(GL_TEXTURE0 + 1); gl.glBindTexture(GL_TEXTURE_2D, low);
                const float p[4] = { 1.0f / (float)R.lw[i], 1.0f / (float)R.lh[i], 1.0f / (float)R.lw[i + 1], 1.0f / (float)R.lh[i + 1] };
                gl.glUniform4fv(R.uParams, 1, p);
                pass::DrawFullscreen();
            }
            gl.glActiveTexture(GL_TEXTURE0);
            in.bloomTex = n > 1 ? R.up[0] : R.down[0];
            in.bloom = str;
            R.bloomOn = true; ++s_Bloom;
        }
        if(wantStar && StreakPass()) { in.streakTex = R.streakTex; in.starburst = g_Post.starburst; R.streakOn = true; }
        if(!R.logged) { R.logged = true; Log("[post] bloom %.1f%% (radius %.2f, %d tingkat)", str * 100.0f, g_Post.radius, n); }
    }

    // penglihatan malam: nilai RT (pre-exposed x 2^EVcomp) -> luminans mutlak (cd/m2) lewat exposure WorldState
    const WorldState& w = world::Render();
    if(g_Post.purkinje && w.surface[2] < 0.5f && w.sky[3] > 0.0f)
    {
        in.purk[0] = 1.0f / (w.sky[3] * exp2f(timecyc::g_Timecyc.evComp));
        in.purk[1] = 1.0f;
        R.purkOn = true; ++s_Purk;
    }
    // vignetting alami cos^4 dari view window kamera dunia (frame tanpa kedalaman: view window terakhir)
    gbuffer::FrameDepth fd;
    if(gbuffer::Depth(*s.ctx, &fd)) { R.lastVW[0] = fd.vw[0]; R.lastVW[1] = fd.vw[1]; }
    if(g_Post.vignetting > 0.0f && R.lastVW[0] > 1e-4f && R.lastVW[1] > 1e-4f)
    {
        in.vig[0] = R.lastVW[0]; in.vig[1] = R.lastVW[1]; in.vig[2] = 2.0f * g_Post.vignetting; in.vig[3] = 1.0f;
        R.vigOn = true; ++s_Vig;
    }
    memcpy(R.purk, in.purk, sizeof(R.purk)); memcpy(R.vig, in.vig, sizeof(R.vig));
}

} // namespace

bool Init()
{
    s_Active = false;
    hdr::AddStage(Stage, "bloom & lensa");
    s_Active = true;
    Log("[post] aktif: bloom %s (%.1f%%, radius %.2f, %d tingkat), starburst %.4f (%d bilah), silau %.3f, hantu %.2f x (%.1f%%)^2, "
        "Purkinje %s, vignetting %.2f", g_Post.bloom ? "ya" : "tidak", g_Post.strength * 100.0f, g_Post.radius, g_Post.levels,
        g_Post.starburst, g_Post.blades, g_Post.sunGlare, g_Post.lensFlare, g_Post.lensReflect, g_Post.purkinje ? "ya" : "tidak",
        g_Post.vignetting);
    return true;
}

void LogSummary()
{
    if(!s_Active || !s_Frames) return;
    Log("[post] %llu frame: bloom %llu, starburst lampu %llu, penglihatan malam %llu, vignetting %llu",
        (unsigned long long)s_Frames, (unsigned long long)s_Bloom, (unsigned long long)s_Streak, (unsigned long long)s_Purk,
        (unsigned long long)s_Vig);
}

void GetTestInfo(TestInfo* out)
{
    memset(out, 0, sizeof(*out));
    out->levels = R.n;
    for(int i = 0; i < kMaxLevels; ++i) { out->down[i] = R.down[i]; out->up[i] = R.up[i]; out->lw[i] = R.lw[i]; out->lh[i] = R.lh[i]; }
    out->streak = R.streakTex;
    out->bloomOn = R.bloomOn; out->streakOn = R.streakOn; out->vigOn = R.vigOn; out->purkOn = R.purkOn;
    memcpy(out->purk, R.purk, sizeof(R.purk)); memcpy(out->vig, R.vig, sizeof(R.vig)); memcpy(out->opt, R.opt, sizeof(R.opt));
}

void ResetForTest()
{
    memset(&R, 0, sizeof(R));
    s_Active = false;
    s_Frames = s_Bloom = s_Streak = s_Purk = s_Vig = 0;
}

} // namespace iris::post
