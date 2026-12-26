// skyobj.cpp - lihat skyobj.h
#include "feature/skyobj.h"
#include "core/frame.h"
#include "core/gbuffer.h"
#include "core/hdr.h"
#include "core/pass.h"
#include "core/shader.h"
#include "core/skydome.h"
#include "core/timecyc.h"
#include "core/world.h"
#include "game/camera.h"
#include "game/sky.h"
#include "platform/gl.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace iris::skyobj {

Settings g_SkyObj;

static const cfg::Key kKeys[] =
{
    cfg::Bool("Enabled", &g_SkyObj.enabled, true, cfg::RESTART, "Langit fisika",
              "kubah langit, matahari, bulan & bintang fisika menggantikan milik game. 0 = semuanya asli game"),
    cfg::Bool("Dome", &g_SkyObj.dome, true, cfg::RESTART, "Kubah langit fisika",
              "warna langit dihitung per arah pandang (hamburan multi, ozon, bayangan Bumi): sisi matahari lebih terang, senja\n"
              "jingga di barat & pita merah muda di timur; kabut jauh & tepi jarak pandang menyatu dengan langit di arah\n"
              "itu. 0 = gradasi dua warna & warna kabut game"),
    cfg::Bool("Sun", &g_SkyObj.sun, true, cfg::RESTART, "Matahari fisika",
              "piringan 0.53 derajat dari WorldState (energi = cahaya yang menerangi dunia); silau & bloom muncul dari\n"
              "energinya. Corona & lens flare sprite matahari game tidak didaftarkan"),
    cfg::Float("SunAureole", &g_SkyObj.aureole, 1.0f, 0.0f, 3.0f, 0.05f, cfg::LIVE, "Aureol aerosol",
               "debu/kabut di udara menghamburkan cahaya matahari ke depan -> langit di sekitar matahari jauh lebih terang\n"
               "(makin berkabut makin lebar & terang, pagi/sore jingga). Ada apa pun arah kamera (resolve HDR). 1 = fisika"),
    cfg::Bool("Moon", &g_SkyObj.moon, true, cfg::RESTART, "Bulan fisika",
              "posisi & fase WorldState, diterangi matahari sungguhan, peta maria; energi = cahaya bulan dunia"),
    cfg::Float("MoonScale", &g_SkyObj.moonScale, 2.5f, 1.0f, 6.0f, 0.1f, cfg::LIVE, "Ukuran bulan",
               "ukuran piringan bulan relatif ukuran nyata (0.52 derajat); kecerahan permukaan tetap"),
    cfg::Float("MoonAdaptLuminance", &g_SkyObj.moonAdaptLum, 0.8f, 0.0f, 2.0f, 0.05f, cfg::LIVE, "Adaptasi mata ke bulan",
               "adaptasi lokal mata: luminans bagian terang bulan di malam hari (0 = kamera murni, bulan putih rata)"),
    cfg::Bool("Stars", &g_SkyObj.stars, true, cfg::RESTART, "Bintang fisika",
              "Yale Bright Star Catalog, berputar menurut jam & hari game dan lintang [World]"),
    cfg::Float("StarSize", &g_SkyObj.starSize, 0.55f, 0.3f, 2.0f, 0.05f, cfg::LIVE, "Ukuran titik bintang",
               "sigma titik bintang (piksel layar)"),
    cfg::Float("StarLimitMag", &g_SkyObj.starLimitMag, 6.5f, 3.0f, 8.0f, 0.1f, cfg::RESTART, "Bintang terlemah",
               "magnitudo bintang terlemah yang digambar (6.5 = batas mata di langit gelap)"),
    cfg::Float("StarBrightness", &g_SkyObj.starGain, 1.0f, 0.2f, 5.0f, 0.1f, cfg::RESTART, "Kecerahan bintang",
               "pengali kecerahan bintang (1 = fisika)"),
    cfg::Float("Twinkle", &g_SkyObj.twinkle, 0.25f, 0.0f, 1.0f, 0.05f, cfg::LIVE, "Kedip bintang",
               "kekuatan kedip (sintilasi) di dekat horizon"),
};
const cfg::Section kSection = { "SkyObjects", "Kubah langit, matahari, bulan & bintang fisika menggantikan milik game (SKY.md).",
                                kKeys, IRIS_COUNTOF(kKeys) };

namespace {

constexpr float kSunQuadTan = 0.0175f;          // kotak matahari: 1 derajat (piringan 0.27 + ruang bidik)

// piringan di RT HDR dibatasi (pre-exposed): tembok, daun & pagar beralpha < 1 tidak meneruskan ~3e4 x langit;
// seluruh energi piringan ditambahkan pass sunclip hanya di piksel langit yang terlihat
constexpr float kDiscCap = 0.001f;
constexpr float kSunR    = 0.0046531f;

bool  s_Dome, s_Sun, s_Moon, s_Stars;

// ================================================================== thread render
struct Render
{
    unsigned serial;
    bool     domeTried, sunTried, moonTried, starsTried;
    GLuint   progDome, progSun, progMoon, progStars, vao, vaoStars, vboStars;
    int      starCount;
    GLint    dR, dU, dF, dVW, dView, dWeight;
    GLint    sR, sU, sF, sVW, sDir, sRight, sUp, sTan, sCap;
    GLint    mR, mU, mF, mVW, mDir, mRight, mUp, mTan, mL;
    GLint    tR, tU, tF, tVW, tEq, tP, tMoon;
    // optik matahari & sunclip (tahap post core/hdr)
    bool     clipTried, opticsLogged;
    GLuint   progClip;
    GLint    cClip, cSunT, cSunE, cVW, cMode;
    bool     capped;                 // piringan frame ini digambar dengan batas (sisa energinya milik sunclip)
    float    cloudGain;              // awan volumetrik: matahari cerah / rata-rata WorldState (transmisi awannya di G-buffer)
    bool     layerMarked;            // pass langit frame ini menulis transmisi 1 di seluruh langit (G-buffer target 1)
    unsigned clipCalls, diagLogs;
    // uji
    bool     lastOptics, lastClip, lastLayer;
    float    lastSunT[4], lastSunE[4], lastAur[4], lastCap;
};
Render R;
unsigned s_Passes, s_DomeDrawn, s_SunDrawn, s_MoonDrawn, s_StarsDrawn, s_Optics, s_Clips;
bool     s_LastDome, s_LastSun, s_LastMoon;
int      s_LastStars;
float    s_LastPixelSr;

GLuint BuildProgram(const char* base)
{
    shader::Program pg; SB err;
    int r = shader::ComposePass(base, shader::NEED_GBUFFER | shader::NEED_SKY | shader::NEED_CLOUDS, pg, err);
    char log[1024] = {};
    GLuint p = r == 1 ? pass::CompileProgram(pg.vs, pg.fs, log, sizeof(log)) : 0;
    if(!p) Log("[langit] %s %s: %s -> tidak digambar", base, r == 1 ? "gagal compile/link" : "tidak tersusun", r == 1 ? log : err.c_str());
    shader::ProgramFree(pg);
    return p;
}

struct CamLoc { GLint r, u, f, vw; };
CamLoc CamUniforms(GLuint p)
{
    return { gl.glGetUniformLocation(p, "uCamR"), gl.glGetUniformLocation(p, "uCamU"), gl.glGetUniformLocation(p, "uCamF"),
             gl.glGetUniformLocation(p, "uCamVW") };
}

void EnsureGL(unsigned serial)
{
    if(R.serial != serial) { memset(&R, 0, sizeof(R)); R.serial = serial; }   // konteks baru: nama GL lama tidak berlaku
    if(!R.vao) gl.glGenVertexArrays(1, &R.vao);
    if((s_Dome || s_Sun) && !R.domeTried)
    {
        R.domeTried = true;
        if((R.progDome = BuildProgram("sky_dome")))
        {
            CamLoc c = CamUniforms(R.progDome); R.dR = c.r; R.dU = c.u; R.dF = c.f; R.dVW = c.vw;
            R.dView = gl.glGetUniformLocation(R.progDome, "uView"); R.dWeight = gl.glGetUniformLocation(R.progDome, "uWeight");
            Log("[langit] kubah langit siap (%s)", s_Dome ? "gradasi langit game ditimpa" : "hanya penanda G-buffer, Dome=0");
        }
    }
    if(s_Sun && !R.sunTried)
    {
        R.sunTried = true;
        if((R.progSun = BuildProgram("sky_sun")))
        {
            CamLoc c = CamUniforms(R.progSun); R.sR = c.r; R.sU = c.u; R.sF = c.f; R.sVW = c.vw;
            R.sDir = gl.glGetUniformLocation(R.progSun, "uSunDir"); R.sRight = gl.glGetUniformLocation(R.progSun, "uSunRight");
            R.sUp = gl.glGetUniformLocation(R.progSun, "uSunUp"); R.sTan = gl.glGetUniformLocation(R.progSun, "uQuadTan");
            R.sCap = gl.glGetUniformLocation(R.progSun, "uDiscCap");
            Log("[langit] matahari fisika siap (piringan 0.53 derajat)");
        }
    }
    if(s_Sun && !R.clipTried)
    {
        R.clipTried = true;
        if((R.progClip = BuildProgram("hdr_sunclip")))
        {
            R.cClip = gl.glGetUniformLocation(R.progClip, "uClip"); R.cSunT = gl.glGetUniformLocation(R.progClip, "uSunT");
            R.cSunE = gl.glGetUniformLocation(R.progClip, "uSunE"); R.cVW = gl.glGetUniformLocation(R.progClip, "uVW");
            R.cMode = gl.glGetUniformLocation(R.progClip, "uMode");
            Log("[langit] piringan matahari: di RT HDR dibatasi %.3g (pre-exposed), seluruh energi ditambah hanya di piksel langit "
                "yang terlihat (kedalaman jauh, tembus = transmisi lapisan G-buffer); benda di depan matahari dibatasi (langit + E/10)/pi",
                kDiscCap);
        }
        else Log("[langit] hdr_sunclip tidak siap -> piringan utuh di RT (benda beralpha < 1 bisa meneruskan matahari)");
    }
    if(s_Moon && !R.moonTried)
    {
        R.moonTried = true;
        if((R.progMoon = BuildProgram("sky_moon")))
        {
            CamLoc c = CamUniforms(R.progMoon); R.mR = c.r; R.mU = c.u; R.mF = c.f; R.mVW = c.vw;
            R.mDir = gl.glGetUniformLocation(R.progMoon, "uMoonDir"); R.mRight = gl.glGetUniformLocation(R.progMoon, "uMoonRight");
            R.mUp = gl.glGetUniformLocation(R.progMoon, "uMoonUp"); R.mTan = gl.glGetUniformLocation(R.progMoon, "uMoonTan");
            R.mL = gl.glGetUniformLocation(R.progMoon, "uMoonL");
            Log("[langit] bulan siap (%.2f x ukuran nyata)", g_SkyObj.moonScale);
        }
    }
    if(s_Stars && !R.starsTried)
    {
        R.starsTried = true;
        if((R.progStars = BuildProgram("sky_stars")))
        {
            int n = BuildStarVB(g_SkyObj.starLimitMag, g_SkyObj.starGain, nullptr);
            float* vb = (float*)malloc(sizeof(float) * 7 * (size_t)(n > 0 ? n : 1));
            BuildStarVB(g_SkyObj.starLimitMag, g_SkyObj.starGain, vb);
            gl.glGenVertexArrays(1, &R.vaoStars); gl.glGenBuffers(1, &R.vboStars);
            gl.glBindVertexArray(R.vaoStars);
            gl.glBindBuffer(GL_ARRAY_BUFFER, R.vboStars);
            gl.glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(sizeof(float) * 7 * (size_t)n), vb, GL_STATIC_DRAW);
            gl.glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 28, (const void*)0);
            gl.glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 28, (const void*)12);
            gl.glEnableVertexAttribArray(0); gl.glEnableVertexAttribArray(1);
            gl.glBindVertexArray(0);
            gl.glBindBuffer(GL_ARRAY_BUFFER, 0);
            free(vb);
            R.starCount = n;
            CamLoc c = CamUniforms(R.progStars); R.tR = c.r; R.tU = c.u; R.tF = c.f; R.tVW = c.vw;
            R.tEq = gl.glGetUniformLocation(R.progStars, "uEqToWorld"); R.tP = gl.glGetUniformLocation(R.progStars, "uStarP");
            R.tMoon = gl.glGetUniformLocation(R.progStars, "uMoonP");
            Log("[langit] bintang siap: %d bintang sampai magnitudo %.1f", n, g_SkyObj.starLimitMag);
        }
    }
}

struct Slot
{
    float sr[3], up[3], at[3], vw[2];
    bool  sun, moon, stars;
    float cloudGain;
    float weight;                    // bobot kubah Iris (0 = gradasi game; pass tetap menandai G-buffer)
    float sunD[3], sunR[3], sunU[3];
    Frame f;
};
Slot     s_Slots[8];
uint32_t s_SlotIdx;

void SetCam(const Slot& s, GLint r, GLint u, GLint f, GLint vw)
{
    gl.glUniform3fv(r, 1, s.sr); gl.glUniform3fv(u, 1, s.up); gl.glUniform3fv(f, 1, s.at); gl.glUniform2fv(vw, 1, s.vw);
}

// pass dengan penjaga state GL: kubah langit (menimpa gradasi game), benda langit, sebelum awan
void SkyPass(const pass::Context& c, void* user)
{
    const Slot& s = *(const Slot*)user;
    EnsureGL(c.contextSerial);
    ++s_Passes;
    s_LastDome = s_LastSun = s_LastMoon = false; s_LastStars = 0;
    if(world::UBO()) gl.glBindBufferBase(GL_UNIFORM_BUFFER, world::UBO_BINDING, world::UBO());
    gl.glDisable(GL_DEPTH_TEST);
    gl.glDepthMask(GL_FALSE);
    gl.glDisable(GL_CULL_FACE);
    gl.glDisable(GL_STENCIL_TEST);
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glEnable(GL_BLEND);
    gl.glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
    gl.glBindVertexArray(R.vao);

    // kubah menandai seluruh langit: G-buffer target 1 alpha = transmisi 1 (awal hitungan: tiap lapisan yang digambar
    // nanti mengalikannya dengan faktor tujuan blending game; lapisan tanpa blending -> 0). Optik matahari di resolve &
    // sunclip memakai transmisi ini, bukan alpha RT: di HP alpha RT di langit selalu 1 (ditimpa game).
    R.layerMarked = false; R.cloudGain = s.cloudGain;
    if(R.progDome && (s.weight > 0.0f || gbuffer::WorldActive()))
    {
        if(s.weight >= 1.0f) gl.glDisable(GL_BLEND);             // tanpa blending: GPU tile boleh membuang piksel yang tertutup dunia
        gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        gl.glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ZERO);   // bobot < 1: sebagian langit game
        gl.glUseProgram(R.progDome);
        SetCam(s, R.dR, R.dU, R.dF, R.dVW);
        const float vp[4] = { (float)c.viewport[0], (float)c.viewport[1], 1.0f / (float)c.viewport[2], 1.0f / (float)c.viewport[3] };
        gl.glUniform4fv(R.dView, 1, vp);
        gl.glUniform1f(R.dWeight, s.weight);
        gl.glDrawArrays(GL_TRIANGLES, 0, 3);
        R.layerMarked = gbuffer::WorldActive();
        gl.glEnable(GL_BLEND);
        if(s.weight > 0.0f) { s_LastDome = true; ++s_DomeDrawn; }
    }
    if(s.sun && R.progSun)
    {
        gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        gl.glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ZERO);
        gl.glUseProgram(R.progSun);
        SetCam(s, R.sR, R.sU, R.sF, R.sVW);
        gl.glUniform3fv(R.sDir, 1, s.sunD); gl.glUniform3fv(R.sRight, 1, s.sunR); gl.glUniform3fv(R.sUp, 1, s.sunU);
        gl.glUniform1f(R.sTan, kSunQuadTan);
        R.capped = hdr::On() && R.progClip;                  // tanpa HDR / sunclip: piringan utuh
        gl.glUniform1f(R.sCap, R.capped ? kDiscCap : 0.0f);
        R.lastCap = R.capped ? kDiscCap : 0.0f;
        gl.glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        s_LastSun = true; ++s_SunDrawn;
    }
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    gl.glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE);
    const bool moonShown = s.moon && R.progMoon && s.f.moonVisible;
    if(s.stars && R.progStars && R.starCount)
    {
        s_LastPixelSr = PixelSolidAngle(s.vw, c.viewport[2], c.viewport[3]);
        gl.glUseProgram(R.progStars);
        SetCam(s, R.tR, R.tU, R.tF, R.tVW);
        gl.glUniformMatrix3fv(R.tEq, 1, GL_FALSE, s.f.eqToWorld);
        const float sp[4] = { s_LastPixelSr, s.f.starSigmaPx, g_SkyObj.twinkle, g_SkyObj.starLimitMag };
        gl.glUniform4fv(R.tP, 1, sp);
        const float mp[4] = { s.f.moonDir[0], s.f.moonDir[1], s.f.moonDir[2], moonShown ? s.f.moonCosHide : 2.0f };
        gl.glUniform4fv(R.tMoon, 1, mp);
        gl.glBindVertexArray(R.vaoStars);
        gl.glDrawArrays(GL_POINTS, 0, R.starCount);
        gl.glBindVertexArray(R.vao);
        s_LastStars = R.starCount; ++s_StarsDrawn;
    }
    if(moonShown)
    {
        gl.glUseProgram(R.progMoon);
        SetCam(s, R.mR, R.mU, R.mF, R.mVW);
        gl.glUniform3fv(R.mDir, 1, s.f.moonDir); gl.glUniform3fv(R.mRight, 1, s.f.moonRight); gl.glUniform3fv(R.mUp, 1, s.f.moonUp);
        gl.glUniform1f(R.mTan, s.f.moonTan);
        gl.glUniform4fv(R.mL, 1, s.f.moonL);
        gl.glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        s_LastMoon = true; ++s_MoonDrawn;
    }
    gl.glBindVertexArray(0);
}

// tahap post core/hdr (setelah adegan tersusun, sebelum peta pantulan & bloom): optik matahari untuk resolve + sisa
// energi piringan di piksel langit yang terlihat (hdr_sunclip, scissor kotak piringan)
void SunStage(const hdr::Scene& s, hdr::ResolveInputs& in)
{
    const bool capped = R.capped, marked = R.layerMarked;
    R.capped = R.layerMarked = false; R.lastOptics = R.lastClip = R.lastLayer = false;
    if(in.underwater || !s_Sun || R.serial != s.ctx->contextSerial) return;
    const WorldState& w = world::Render();
    if(!(w.sunIrr[3] > 0.0f) || w.surface[2] > 0.5f || w.sunDir[2] < -0.02f) return;
    gbuffer::FrameDepth fd;
    if(!gbuffer::Depth(*s.ctx, &fd) || fd.w != s.w || fd.h != s.h) return;
    float t[3];
    if(!SunOnTangentPlane(w.sunDir, fd.sr, fd.up, fd.at, fd.vw, t)) return;
    in.sunT[0] = t[0]; in.sunT[1] = t[1]; in.sunT[2] = t[2]; in.sunT[3] = 0.0f;
    for(int c = 0; c < 3; ++c) in.sunE[c] = w.sunIrr[c] * (marked ? R.cloudGain : 1.0f);   // x exp2(PHYS_EV_COMP) di shader
    in.sunE[3] = 1.0f;
    in.vw[0] = fd.vw[0]; in.vw[1] = fd.vw[1];
    AureoleParams(w, g_SkyObj.aureole, in.aur);
    in.nf[0] = fd.nearZ; in.nf[1] = fd.farZ;
    in.depthTex = fd.depth;
    // tembus langit = transmisi lapisan dari G-buffer (hanya kalau pass langit frame ini menandainya)
    const unsigned layer = marked ? gbuffer::LayerTex(s.w, s.h) : 0;
    in.layerTex = layer;
    R.lastOptics = true; ++s_Optics;
    memcpy(R.lastSunT, in.sunT, sizeof(R.lastSunT)); memcpy(R.lastSunE, in.sunE, sizeof(R.lastSunE)); memcpy(R.lastAur, in.aur, sizeof(R.lastAur));
    if(!R.opticsLogged)
    {
        R.opticsLogged = true;
        Log("[langit] optik matahari: aureol aerosol k %.3g (x%.2f), E %.3g pre-exposed", in.aur[0], g_SkyObj.aureole, in.sunE[1]);
    }
    if(!R.progClip) return;
    // kotak piringan (+3 piksel)
    const float cx = (t[0] / fd.vw[0] * 0.5f + 0.5f) * (float)s.w, cy = (t[1] / fd.vw[1] * 0.5f + 0.5f) * (float)s.h;
    const float rx = kSunR / fd.vw[0] * 0.5f * (float)s.w + 3.0f, ry = kSunR / fd.vw[1] * 0.5f * (float)s.h + 3.0f;
    int x0 = (int)floorf(cx - rx), x1 = (int)ceilf(cx + rx), y0 = (int)floorf(cy - ry), y1 = (int)ceilf(cy + ry);
    if(x0 < 0) x0 = 0;
    if(y0 < 0) y0 = 0;
    if(x1 > s.w) x1 = s.w;
    if(y1 > s.h) y1 = s.h;
    if(x1 <= x0 || y1 <= y0) return;
    gl.glBindFramebuffer(GL_FRAMEBUFFER, s.sceneFbo);
    gl.glViewport(0, 0, s.w, s.h);
    gl.glEnable(GL_SCISSOR_TEST); gl.glScissor(x0, y0, x1 - x0, y1 - y0);
    gl.glUseProgram(R.progClip);
    if(world::UBO()) gl.glBindBufferBase(GL_UNIFORM_BUFFER, world::UBO_BINDING, world::UBO());
    // tekstur RT game dibaca texelFetch: filter mip game (kalau ada) diganti sementara supaya lengkap
    GLint minF = 0;
    gl.glActiveTexture(GL_TEXTURE0); gl.glBindTexture(GL_TEXTURE_2D, s.rtTex);
    gl.glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &minF);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl.glActiveTexture(GL_TEXTURE0 + 4); gl.glBindTexture(GL_TEXTURE_2D, fd.depth);
    // tanpa G-buffer: piksel langit (kedalaman jauh) tembus penuh. Unit 5 selalu berisi tekstur (Mali).
    gl.glActiveTexture(GL_TEXTURE0 + 5); gl.glBindTexture(GL_TEXTURE_2D, layer ? layer : fd.depth);
    // sisi belakang benda: cahaya langit + tembusan daun (~10% matahari), dibagi pi (Lambert)
    const float mx = fmaxf(w.sunIrr[0], fmaxf(w.sunIrr[1], w.sunIrr[2])), ms = fmaxf(w.skyIrr[0], fmaxf(w.skyIrr[1], w.skyIrr[2]));
    const float cu[4] = { (float)s.vx, (float)s.vy, (ms + 0.1f * mx) / 3.14159265f, capped ? kDiscCap : 0.0f };
    const float cv[4] = { fd.vw[0], fd.vw[1], 1.0f / (float)s.w, 1.0f / (float)s.h };
    const float cm[4] = { layer ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f };
    gl.glUniform4fv(R.cClip, 1, cu); gl.glUniform4fv(R.cSunT, 1, in.sunT); gl.glUniform4fv(R.cSunE, 1, in.sunE); gl.glUniform4fv(R.cVW, 1, cv);
    gl.glUniform4fv(R.cMode, 1, cm);
    pass::DrawFullscreen();
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glActiveTexture(GL_TEXTURE0 + 5); gl.glBindTexture(GL_TEXTURE_2D, 0);
    gl.glActiveTexture(GL_TEXTURE0 + 4); gl.glBindTexture(GL_TEXTURE_2D, 0);
    gl.glActiveTexture(GL_TEXTURE0); gl.glBindTexture(GL_TEXTURE_2D, s.rtTex);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minF);
    R.lastClip = true; R.lastLayer = layer != 0; ++s_Clips;
    // diagnosa di HP (sesekali, menunggu GPU): alpha RT & transmisi lapisan di pusat matahari
    const int px = (int)cx, py = (int)cy;
    if(R.diagLogs < 4 && (R.clipCalls++ % 600) == 0 && px >= 0 && py >= 0 && px < s.w && py < s.h)
    {
        float rt[4] = { -1, -1, -1, -1 }, ly[4] = { -1, -1, -1, -1 };
        GLint prev = 0; gl.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prev);
        gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, s.fb);
        while(gl.glGetError() != 0) {}
        gl.glReadPixels(s.vx + px, s.vy + py, 1, 1, GL_RGBA, GL_FLOAT, rt);
        bool okRT = gl.glGetError() == 0;
        gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)prev);
        bool okL = layer && gbuffer::LayerAt(s.vx + px, s.vy + py, ly);
        const float T = okL ? ly[3] : 1.0f, t = fminf(fmaxf((T - 0.2f) / 0.8f, 0.0f), 1.0f);
        ++R.diagLogs;
        Log("[langit] diagnosa matahari: piksel (%d,%d) | alpha RT %.3f (tidak dipakai) | transmisi lapisan %.3f%s -> tembus %.0f%%",
            px, py, okRT ? rt[3] : -1.0f, T, okL ? "" : " (tanpa G-buffer)", t * 100.0f);
    }
}

// ================================================================== thread game (awal RenderScene: sesudah gradasi langit
// game, sebelum jejak pesawat (CMovingThings::Render_BeforeClouds) & awan, jadi keduanya tetap di depan langit Iris)
MoonCache s_Cache;

void OnScene(const game::events::Info& i, void*)
{
    if(i.sceneDepth != 1 || !i.sceneArg || !game::sky::SceneHasSky()) return;
    const WorldState& w = world::Get();
    if(!(w.sunIrr[3] > 0.0f) || w.surface[2] > 0.5f) return;             // WorldState belum ada / interior
    game::camera::View v;
    if(!game::camera::Read(&v) || !v.valid) return;
    Slot& s = s_Slots[s_SlotIdx++ & 7];
    for(int k = 0; k < 3; ++k) { s.sr[k] = (float)v.sr[k]; s.up[k] = (float)v.up[k]; s.at[k] = (float)v.at[k]; }
    s.vw[0] = v.vw[0]; s.vw[1] = v.vw[1];
    s.sun = s_Sun && SunBasis(w.sunDir, s.sunD, s.sunR, s.sunU) && s.sunD[2] > -0.02f;
    s.moon = s_Moon; s.stars = s_Stars;
    s.cloudGain = skydome::CloudGain();
    s.weight = s_Dome && skydome::Shown().serial ? timecyc::FogWeight() : 0.0f;
    if(s.moon || s.stars)
    {
        const FrameIn in = { world::g_World.latitude, world::g_World.solarNoon, g_SkyObj.moonScale, g_SkyObj.moonAdaptLum,
                             g_SkyObj.starSize };
        ComputeFrame(w, in, s.f, &s_Cache);
    }
    pass::Emit(SkyPass, &s, 0);
}

} // namespace

bool Init()
{
    s_Dome = s_Sun = s_Moon = s_Stars = false;
    if(!g_SkyObj.enabled) { Log("[langit] nonaktif ([SkyObjects] Enabled=0): matahari, bulan & bintang asli game"); return false; }
    if(!game::camera::Init()) { Log("[langit] kamera game tidak terbaca -> benda langit asli game"); return false; }
    s_Dome = g_SkyObj.dome;
    skydome::SetDome(s_Dome);
    if(g_SkyObj.sun)
    {
        s_Sun = true;
        game::sky::SkipSunCorona();                     // gagal: corona tetap terdaftar tapi berwarna 0 (timecyc)
        timecyc::SetPhysicalSun(true);
    }
    if(g_SkyObj.moon) s_Moon = game::sky::SkipMoon();   // gagal: bulan game tetap (tidak ada dua bulan)
    if(g_SkyObj.stars) s_Stars = game::sky::SkipStars();
    if(!s_Dome && !s_Sun && !s_Moon && !s_Stars) { Log("[langit] tidak ada benda langit fisika yang dipakai"); return false; }
    frame::On(game::events::SCENE_BEFORE, OnScene);         // sesudah core/gbuffer & core/hdr (urutan Init)
    if(s_Sun) hdr::AddStage(SunStage, "optik matahari");
    Log("[langit] aktif: kubah %s, matahari %s, bulan %s, bintang %s (katalog %d bintang sampai magnitudo %.1f)",
        s_Dome ? "fisika per arah" : "game", s_Sun ? "fisika" : "game", s_Moon ? "fisika" : "game", s_Stars ? "fisika" : "game",
        BuildStarVB(g_SkyObj.starLimitMag, 1.0f, nullptr), g_SkyObj.starLimitMag);
    return true;
}

bool SunActive() { return s_Sun; }

void LogSummary()
{
    if(!s_Dome && !s_Sun && !s_Moon && !s_Stars) return;
    Log("[langit] %u pass: kubah %u, matahari %u, bintang %u, bulan %u kali digambar; energi piringan bulan dihitung %u kali; optik "
        "matahari %u frame, sisa piringan (sunclip) %u", s_Passes, s_DomeDrawn, s_SunDrawn, s_StarsDrawn, s_MoonDrawn, s_Cache.computed, s_Optics,
        s_Clips);
}

void GetTestInfo(TestInfo* out)
{
    out->dome = s_Dome; out->lastDome = s_LastDome;
    out->sun = s_Sun; out->moon = s_Moon; out->stars = s_Stars;
    out->passes = s_Passes; out->lastSun = s_LastSun; out->lastMoon = s_LastMoon; out->lastStars = s_LastStars;
    out->lastPixelSr = s_LastPixelSr;
    out->lastOptics = R.lastOptics; out->lastClip = R.lastClip; out->lastLayer = R.lastLayer; out->lastCap = R.lastCap;
    memcpy(out->sunT, R.lastSunT, sizeof(out->sunT)); memcpy(out->sunE, R.lastSunE, sizeof(out->sunE));
    memcpy(out->aur, R.lastAur, sizeof(out->aur));
}

void ResetForTest()
{
    memset(&R, 0, sizeof(R));
    s_Dome = s_Sun = s_Moon = s_Stars = false;
    s_Optics = s_Clips = 0;
    s_Passes = s_DomeDrawn = s_SunDrawn = s_MoonDrawn = s_StarsDrawn = 0; s_LastSun = s_LastMoon = false; s_LastStars = 0; s_LastPixelSr = 0;
    s_SlotIdx = 0; memset(&s_Cache, 0, sizeof(s_Cache));
    timecyc::SetPhysicalSun(false); skydome::SetDome(false);
}

} // namespace iris::skyobj
