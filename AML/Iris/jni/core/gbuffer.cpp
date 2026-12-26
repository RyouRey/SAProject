// gbuffer.cpp - lihat gbuffer.h
#include "core/gbuffer.h"
#include "core/frame.h"
#include "core/hdr.h"
#include "core/shader.h"
#include "core/world.h"
#include "game/camera.h"
#include "game/rwmaterial.h"
#include "game/sym.h"
#include "platform/gl.h"
#include "platform/hook.h"
#include "platform/iris.h"
#include "platform/log.h"
#include "platform/mem.h"
#include "platform/util.h"
#include <dlfcn.h>
#include <math.h>
#include <string.h>

namespace iris::gbuffer {

namespace {

// ================================================================== status thread render
struct Render
{
    // UBO CoreMode (per konteks)
    unsigned serial;
    GLuint   modeUbo[3];
    int      boundMode;
    // kedalaman frame
    GLuint   depthTex, depthFbo, srcFb;
    int      fullW, fullH;
    GLenum   depthFmt;
    bool     packed, depthFailed, blitChecked;
    FrameDepth fd;
    bool     fdValid;
    unsigned fdSerial;
    // G-buffer
    GLuint   gE, gA, gAlb, gN;
    int      gw, gh;
    bool     gFailed, logged;
    bool     sceneOK;            // frame dunia ini boleh deferred (kamera terbaca, bukan interior)
    bool     attached;           // G-buffer terpasang sekarang
    bool     written;            // G-buffer ditulis frame ini (sampai susun adegan)
    bool     layerFrame;         // G-buffer terpasang frame ini (target 1 = transmisi lapisan, sampai adegan berikutnya)
    bool     marked;             // MarkLayers frame ini
    GLuint   diagFbo;            // baca target 1 (diagnosa)
    GLuint   worldFb;
    // pass cahaya deferred
    unsigned progSerial;
    bool     progFailed, progLogged;
    GLuint   prog;
    GLint    uView, uProj, uMap, uParams, uCS, uCV, uCamPos, uCamR, uCamU, uCamF;
};
Render R;

// ---- keadaan blending/target game (hook GOT, thread render)
struct Mode
{
    bool      world;             // RT dunia dengan G-buffer terpasang
    GLuint    mainFb, curFb;
    bool      blend;
    GLenum    srcRGB, dstRGB, srcA, dstA;
    GLboolean cm[4];
    int       queried;           // 0 belum, 1 mampu, -1 tidak
    int       maxDraw;
    bool      after;             // sesudah MarkLayers: alpha target 0 = transmisi lapisan
};
Mode D;
// keadaan per target terakhir dipasang: mask 0 = tidak diketahui, 1 = semua target = glColorMask game,
// 2 = mode blending (target 1 alpha saja, 2-4 terkunci)
struct Applied { int mask; GLboolean a; bool dstOK; GLenum dst; };
Applied A;
bool s_Hooked, s_Wanted;
uint64_t s_Frames, s_ModeSwitch, s_Clears, s_MulBlend, s_Composed, s_DepthCopies;

void (*O_Enable)(GLenum);
void (*O_Disable)(GLenum);
void (*O_BlendFunc)(GLenum, GLenum);
void (*O_BlendFuncSeparate)(GLenum, GLenum, GLenum, GLenum);
void (*O_ColorMask)(GLboolean, GLboolean, GLboolean, GLboolean);
void (*O_BindFramebuffer)(GLenum, GLuint);
void (*O_Clear)(GLbitfield);
void (*P_ColorMaski)(GLuint, GLboolean, GLboolean, GLboolean, GLboolean);
void (*P_BlendFuncSeparatei)(GLuint, GLenum, GLenum, GLenum, GLenum);

constexpr int kMaxFn = 8;
constexpr int AO_UNIT = 16, DEPTH_UNIT = 18;          // hdr_deferred (17 = water SHAFT_UNIT)
DepthFn s_DepthFn[kMaxFn]; int s_NDepth;
InputFn s_InputFn[kMaxFn]; int s_NInput;

int WantMode()
{
    if(!D.world || D.curFb != D.mainFb) return 0;
    return D.blend ? 2 : 1;
}

void BindModeUbo(int m)
{
    if(m == R.boundMode || !R.modeUbo[m]) return;
    gl.glBindBufferBase(GL_UNIFORM_BUFFER, MODE_BINDING, R.modeUbo[m]);
    R.boundMode = m;
    ++s_ModeSwitch;
}

// keadaan per target sesuai mode (target 0 selalu milik game). FBO lain (mode 0): target 1-4 tidak ada, dibiarkan.
void Apply()
{
    int m = WantMode();
    BindModeUbo(m);
    if(!P_ColorMaski || !P_BlendFuncSeparatei || !D.world || m == 0) return;
    const GLboolean* c = D.cm;
    if(m == 2)
    {
        if(A.mask != 2 || A.a != c[3])
        {
            P_ColorMaski(1, GL_FALSE, GL_FALSE, GL_FALSE, c[3]);
            for(GLuint i = 2; i <= 4; ++i) P_ColorMaski(i, GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
            A.mask = 2; A.a = c[3];
        }
        // transmisi: T' = T x faktor tujuan game (dihitung dari alpha keluaran target 1 = alpha permukaan)
        if(!A.dstOK || A.dst != D.dstRGB)
        {
            if(D.srcRGB == GL_DST_COLOR || D.srcRGB == GL_ONE_MINUS_DST_COLOR) ++s_MulBlend;   // blend kali warna
            P_BlendFuncSeparatei(1, GL_ZERO, GL_ZERO, GL_ZERO, D.dstRGB);
            if(D.after) P_BlendFuncSeparatei(0, D.srcRGB, D.dstRGB, GL_ZERO, D.dstRGB);
            A.dstOK = true; A.dst = D.dstRGB;
        }
    }
    else if(A.mask != 1)
    {
        for(GLuint i = 1; i <= 4; ++i) P_ColorMaski(i, c[0], c[1], c[2], c[3]);
        A.mask = 1;
    }
}

void H_Enable(GLenum cap)
{
    O_Enable(cap);
    if(cap == GL_BLEND && D.world && !D.blend) { D.blend = true; Apply(); }
}
void H_Disable(GLenum cap)
{
    O_Disable(cap);
    if(cap == GL_BLEND && D.world && D.blend) { D.blend = false; Apply(); }
}
void H_BlendFunc(GLenum s, GLenum d)
{
    O_BlendFunc(s, d);                                    // fungsi semua target (target 1 juga) diganti
    D.srcRGB = D.srcA = s; D.dstRGB = D.dstA = d;
    A.dstOK = false;
    if(D.world && D.blend) Apply();
}
void H_BlendFuncSeparate(GLenum sr, GLenum dr, GLenum sa, GLenum da)
{
    O_BlendFuncSeparate(sr, dr, sa, da);
    D.srcRGB = sr; D.dstRGB = dr; D.srcA = sa; D.dstA = da;
    A.dstOK = false;
    if(D.world && D.blend) Apply();
}
void H_ColorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a)
{
    O_ColorMask(r, g, b, a);                              // mask semua target diganti: sama dengan game
    D.cm[0] = r; D.cm[1] = g; D.cm[2] = b; D.cm[3] = a;
    A.mask = 1;
    if(D.world && D.blend) Apply();
}
void H_BindFramebuffer(GLenum target, GLuint fb)
{
    O_BindFramebuffer(target, fb);
    if(target == GL_FRAMEBUFFER || target == GL_DRAW_FRAMEBUFFER)
    {
        D.curFb = fb;
        if(D.world) Apply();
    }
}
void H_Clear(GLbitfield mask)
{
    O_Clear(mask);
    if(!(mask & GL_COLOR_BUFFER_BIT) || WantMode() == 0 || !P_ColorMaski) return;
    // G-buffer ikut kosong (bukan warna clear game): tanpa permukaan deferred di bawah apa pun yang digambar sesudahnya
    for(GLuint i = 1; i <= 4; ++i) P_ColorMaski(i, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    const float z[4] = { 0, 0, 0, 0 };
    for(GLint i = 1; i <= 4; ++i) gl.glClearBufferfv(GL_COLOR, i, z);
    ++s_Clears;
    A.mask = 0;
    Apply();
}

const char* const kSym[7] = { "glEnable", "glDisable", "glBlendFunc", "glBlendFuncSeparate", "glColorMask", "glBindFramebuffer", "glClear" };
void* const kFn[7] = { (void*)H_Enable, (void*)H_Disable, (void*)H_BlendFunc, (void*)H_BlendFuncSeparate, (void*)H_ColorMask,
                       (void*)H_BindFramebuffer, (void*)H_Clear };
void** const kOrig[7] = { (void**)&O_Enable, (void**)&O_Disable, (void**)&O_BlendFunc, (void**)&O_BlendFuncSeparate,
                          (void**)&O_ColorMask, (void**)&O_BindFramebuffer, (void**)&O_Clear };

// wajib: blending & FBO game. Lainnya boleh tidak ada: fungsi yang tidak diimpor libGTASA tidak pernah dipanggil game
// (libGTASA 2.10 tidak mengimpor glColorMask sama sekali -> mask warna game selalu terbuka). Sampai Iris 1.0.1 semua 7
// wajib, jadi di HP deferred (dan kedalaman frame) tidak pernah aktif.
constexpr unsigned kRequired = (1u << 0) | (1u << 1) | (1u << 2) | (1u << 5);   // glEnable, glDisable, glBlendFunc, glBindFramebuffer

// semua slot dicek dulu; gagal di tengah -> yang sudah terpasang dikembalikan
bool InstallSlots(const uintptr_t* in)
{
    uintptr_t sl[7];
    SB absent;
    for(int i = 0; i < 7; ++i)
    {
        sl[i] = in[i];
        if(sl[i] && mem::IsMapped(sl[i], 8) && *(void**)sl[i]) continue;
        if(kRequired & (1u << i))
        {
            Log("[gbuffer] slot GOT %s di libGTASA tidak ditemukan -> deferred tidak dipakai (dunia forward)", kSym[i]);
            return false;
        }
        sl[i] = 0;
        absent.fmt("%s%s", absent.len ? ", " : "", kSym[i]);
    }
    for(int i = 0; i < 7; ++i)
        if(sl[i] && !hook::Got("gbuffer", kSym[i], sl[i], kFn[i], kOrig[i]))
        {
            for(int j = 0; j < i; ++j) if(sl[j]) { void* o = *kOrig[j]; mem::Write("gbuffer", sl[j], &o, sizeof(o)); }
            Log("[gbuffer] slot GOT %s tidak bisa ditulis -> deferred tidak dipakai", kSym[i]);
            return false;
        }
    if(absent.len) Log("[gbuffer] tidak diimpor libGTASA (tidak pernah dipanggil game, tidak perlu di-hook): %s", absent.c_str());
    return true;
}

// keadaan GL sebenarnya (pass Iris & pemulihannya memakai GL langsung, tidak lewat hook)
void SyncState()
{
    D.blend = gl.glIsEnabled(GL_BLEND);
    GLint v = 0;
    gl.glGetIntegerv(GL_BLEND_SRC_RGB, &v); D.srcRGB = (GLenum)v;
    gl.glGetIntegerv(GL_BLEND_DST_RGB, &v); D.dstRGB = (GLenum)v;
    gl.glGetIntegerv(GL_BLEND_SRC_ALPHA, &v); D.srcA = (GLenum)v;
    gl.glGetIntegerv(GL_BLEND_DST_ALPHA, &v); D.dstA = (GLenum)v;
    gl.glGetBooleanv(GL_COLOR_WRITEMASK, D.cm);
    gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &v); D.curFb = (GLuint)v;
}

void ModeBegin(GLuint fb)
{
    D.world = true; D.mainFb = fb; D.after = false;
    A.mask = 0; A.dstOK = false;
    SyncState();
    Apply();
}

void ModeEnd()
{
    if(!D.world) return;
    if(P_ColorMaski) for(GLuint i = 1; i <= 4; ++i) P_ColorMaski(i, D.cm[0], D.cm[1], D.cm[2], D.cm[3]);
    if(P_BlendFuncSeparatei) for(GLuint i = 0; i <= 1; ++i) P_BlendFuncSeparatei(i, D.srcRGB, D.dstRGB, D.srcA, D.dstA);
    D.world = false;
    BindModeUbo(0);
}

// setelah penjaga state GL pass Iris (glColorMask/glBlendFunc non-indeks dipulihkan): keadaan per target lagi
void Reapply()
{
    if(!D.world) return;
    A.mask = 0; A.dstOK = false;
    SyncState();
    Apply();
}

// ================================================================== tekstur
GLuint MakeTex(GLenum fmt, int w, int h, GLenum filter)
{
    GLuint t = 0;
    gl.glGenTextures(1, &t);
    gl.glBindTexture(GL_TEXTURE_2D, t);
    gl.glTexStorage2D(GL_TEXTURE_2D, 1, fmt, w, h);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, (GLint)filter);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, (GLint)filter);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

const char* DepthName(GLenum f)
{
    switch(f)
    {
        case GL_DEPTH_COMPONENT16:  return "DEPTH16";
        case GL_DEPTH_COMPONENT24:  return "DEPTH24";
        case GL_DEPTH24_STENCIL8:   return "DEPTH24_STENCIL8";
        case GL_DEPTH_COMPONENT32F: return "DEPTH32F";
        case GL_DEPTH32F_STENCIL8:  return "DEPTH32F_STENCIL8";
    }
    return "?";
}

void FreeDepth()
{
    if(R.depthTex) gl.glDeleteTextures(1, &R.depthTex);
    if(R.depthFbo) gl.glDeleteFramebuffers(1, &R.depthFbo);
    R.depthTex = R.depthFbo = 0;
}

// format tekstur kedalaman = format kedalaman game (syarat glBlitFramebuffer; DEPTH24 / DEPTH16 "LowAcc")
bool EnsureDepth(GLuint srcFb, int w, int h)
{
    if(R.depthTex && R.srcFb == srcFb && R.fullW == w && R.fullH == h) return true;
    if(R.depthFailed && R.srcFb == srcFb && R.fullW == w && R.fullH == h) return false;
    FreeDepth();
    R.srcFb = srcFb; R.fullW = w; R.fullH = h;
    R.depthFailed = true; R.blitChecked = false;
    while(gl.glGetError() != 0) {}
    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, srcFb);
    GLenum att = srcFb ? GL_DEPTH_ATTACHMENT : GL_DEPTH;
    GLint type = 0, dbits = 0, sbits = 0, ctype = 0;
    gl.glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, att, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &type);
    if(type == 0) { Log("[gbuffer] FBO dunia %u tanpa buffer kedalaman -> tanpa kedalaman frame", srcFb); return false; }
    gl.glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, att, GL_FRAMEBUFFER_ATTACHMENT_DEPTH_SIZE, &dbits);
    gl.glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, srcFb ? att : (GLenum)0x1802 /*GL_STENCIL*/, GL_FRAMEBUFFER_ATTACHMENT_STENCIL_SIZE, &sbits);
    gl.glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, att, GL_FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE, &ctype);
    while(gl.glGetError() != 0) {}            // sebagian driver menolak kueri stensil pada lampiran kedalaman: abaikan
    if(ctype == GL_FLOAT) R.depthFmt = sbits > 0 ? GL_DEPTH32F_STENCIL8 : GL_DEPTH_COMPONENT32F;
    else if(dbits <= 16)  R.depthFmt = GL_DEPTH_COMPONENT16;
    else                  R.depthFmt = sbits > 0 ? GL_DEPTH24_STENCIL8 : GL_DEPTH_COMPONENT24;
    R.packed = R.depthFmt == GL_DEPTH24_STENCIL8 || R.depthFmt == GL_DEPTH32F_STENCIL8;
    gl.glActiveTexture(GL_TEXTURE0);
    R.depthTex = MakeTex(R.depthFmt, w, h, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_NONE);
    gl.glGenFramebuffers(1, &R.depthFbo);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, R.depthFbo);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, R.packed ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, R.depthTex, 0);
    GLenum none = GL_NONE;
    gl.glDrawBuffers(1, &none);
    gl.glReadBuffer(GL_NONE);
    bool ok = gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    GLenum err = gl.glGetError();
    if(!ok || err)
    {
        Log("[gbuffer] GAGAL: salinan kedalaman %s %dx%d tidak lengkap (0x%X) -> tanpa kedalaman frame", DepthName(R.depthFmt), w, h, err);
        FreeDepth();
        return false;
    }
    R.depthFailed = false;
    Log("[gbuffer] kedalaman dunia: FBO %u %dx%d %s (%d bit, stensil %d) -> salinan per frame", srcFb, w, h, DepthName(R.depthFmt), dbits, sbits);
    return true;
}

void FreeG()
{
    GLuint g[4] = { R.gE, R.gA, R.gAlb, R.gN };
    for(int i = 0; i < 4; ++i) if(g[i]) gl.glDeleteTextures(1, &g[i]);
    R.gE = R.gA = R.gAlb = R.gN = 0; R.gw = R.gh = 0;
}

bool EnsureProgram(unsigned serial)
{
    if(R.progSerial == serial && R.prog) return true;
    if(R.progSerial == serial && R.progFailed) return false;
    R.progSerial = serial; R.progFailed = true; R.prog = 0;
    shader::Program pg; SB err;
    int r = shader::ComposePass("hdr_deferred", shader::NEED_SHADOWS | shader::NEED_LIGHTS | shader::NEED_CLOUDS | shader::NEED_SKY |
                                shader::NEED_SSR, pg, err);
    char log[1024] = {};
    if(r == 1) R.prog = pass::CompileProgram(pg.vs, pg.fs, log, sizeof(log));
    shader::ProgramFree(pg);
    if(!R.prog)
    {
        Log("[gbuffer] hdr_deferred %s: %s -> dunia forward", r == 1 ? "gagal compile/link" : "tidak tersusun", r == 1 ? log : err.c_str());
        return false;
    }
    GLuint p = R.prog;
    R.uView = gl.glGetUniformLocation(p, "uView"); R.uProj = gl.glGetUniformLocation(p, "uProj");
    R.uMap = gl.glGetUniformLocation(p, "uMap"); R.uParams = gl.glGetUniformLocation(p, "uParams");
    R.uCS = gl.glGetUniformLocation(p, "uCS"); R.uCV = gl.glGetUniformLocation(p, "uCV");
    R.uCamPos = gl.glGetUniformLocation(p, "uCamPos"); R.uCamR = gl.glGetUniformLocation(p, "uCamR");
    R.uCamU = gl.glGetUniformLocation(p, "uCamU"); R.uCamF = gl.glGetUniformLocation(p, "uCamF");
    R.progFailed = false;
    return true;
}

// ================================================================== awal / akhir dunia (core/hdr, RT dunia terikat DRAW)
void WorldBegin(const pass::Context& c, int w, int h)
{
    R.attached = R.written = false;
    GLuint fb = c.drawFbo;
    if(!R.sceneOK || R.gFailed || !fb || w < 16 || h < 16 || !Available()) return;
    if(!EnsureProgram(c.contextSerial)) return;
    while(gl.glGetError() != 0) {}
    static bool s_A11 = true;                                // target 2 = R11G11B10F (G-buffer 256 bit); ditolak driver -> RGBA16F
again:
    if(!R.gE || R.gw != w || R.gh != h)
    {
        FreeG();
        GLint act = 0, prev = 0;
        gl.glGetIntegerv(GL_ACTIVE_TEXTURE, &act);
        gl.glActiveTexture(GL_TEXTURE0);
        gl.glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
        R.gE = MakeTex(GL_RGBA16F, w, h, GL_NEAREST);        // radiansi forward lain, transmisi
        R.gA = MakeTex(s_A11 ? GL_R11F_G11F_B10F : GL_RGBA16F, w, h, GL_NEAREST);   // cahaya sekitar yang ikut AO
        R.gAlb = MakeTex(GL_RGBA8, w, h, GL_NEAREST);        // albedo / F0 logam sRGB, visibilitas matahari
        R.gN = MakeTex(GL_RGBA16F, w, h, GL_NEAREST);        // normal oktahedral, data permukaan (physSurfPack)
        gl.glBindTexture(GL_TEXTURE_2D, (GLuint)prev);
        gl.glActiveTexture((GLenum)act);
        R.gw = w; R.gh = h;
    }
    const GLuint g[4] = { R.gE, R.gA, R.gAlb, R.gN };
    for(int i = 0; i < 4; ++i) gl.glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT1 + i, GL_TEXTURE_2D, g[i], 0);
    const GLenum bufs[5] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT1 + 1, GL_COLOR_ATTACHMENT1 + 2, GL_COLOR_ATTACHMENT1 + 3 };
    gl.glDrawBuffers(5, bufs);
    GLenum st = gl.glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER), err = gl.glGetError();
    if(st != GL_FRAMEBUFFER_COMPLETE || err)
    {
        gl.glDrawBuffers(1, bufs);
        for(int i = 1; i <= 4; ++i) gl.glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + i, GL_TEXTURE_2D, 0, 0);
        while(gl.glGetError() != 0) {}
        FreeG();
        if(s_A11)
        {
            s_A11 = false;
            Log("[gbuffer] target R11G11B10F ditolak driver (status 0x%X, error 0x%X) -> RGBA16F", st, err);
            goto again;
        }
        R.gFailed = true;
        Log("[gbuffer] GAGAL: G-buffer di FBO %u ditolak driver (status 0x%X, error 0x%X) -> dunia forward", fb, st, err);
        return;
    }
    // kosongkan target tambahan (clear ikut scissor & color mask: dibuka lalu dikembalikan)
    GLboolean sc = gl.glIsEnabled(GL_SCISSOR_TEST), cm[4] = { 1, 1, 1, 1 };
    gl.glGetBooleanv(GL_COLOR_WRITEMASK, cm);
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    const float zero[4] = { 0, 0, 0, 0 };
    for(int i = 1; i <= 4; ++i) gl.glClearBufferfv(GL_COLOR, i, zero);
    gl.glColorMask(cm[0], cm[1], cm[2], cm[3]);
    if(sc) gl.glEnable(GL_SCISSOR_TEST);
    R.attached = R.written = R.layerFrame = true; R.worldFb = fb;
    ++s_Frames;
    ModeBegin(fb);
    if(!R.logged)
    {
        R.logged = true;
        Log("[gbuffer] RT dunia FBO %u + G-buffer (radiansi forward RGBA16F, cahaya sekitar %s, albedo RGBA8, normal & permukaan RGBA16F) %dx%d, %d bit per piksel",
            fb, s_A11 ? "R11G11B10F" : "RGBA16F", w, h, s_A11 ? 256 : 288);
    }
}

// akhir dunia (pass post HDR / off): target dilepas (draw buffer 1, lampiran kosong: ukuran RT game bebas berubah)
void WorldEnd(const pass::Context&)
{
    if(!R.attached) return;
    R.attached = false;
    GLint prevDraw = 0; gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDraw);
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R.worldFb);
    const GLenum b0 = GL_COLOR_ATTACHMENT0;
    gl.glDrawBuffers(1, &b0);
    for(int i = 1; i <= 4; ++i) gl.glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + i, GL_TEXTURE_2D, 0, 0);
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)prevDraw);
    ModeEnd();
}

// ================================================================== adegan HDR dari G-buffer (core/hdr SetCompose)
bool Compose(const hdr::Scene& s)
{
    bool written = R.written;
    R.written = false;
    if(!written) return false;
    const pass::Context& c = *s.ctx;
    if(!R.fdValid || R.fdSerial != c.contextSerial || R.fd.w != s.w || R.fd.h != s.h || !R.prog || R.gw != s.w || R.gh != s.h)
    {
        Log("[gbuffer] G-buffer frame ini tanpa kedalaman yang cocok (%dx%d vs %dx%d) -> cahaya langsung dilewati",
            R.fd.w, R.fd.h, s.w, s.h);
        return false;
    }
    const FrameDepth& fd = R.fd;
    DeferredInputs in = {};
    gl.glBindFramebuffer(GL_FRAMEBUFFER, s.sceneFbo);
    pass::Discard(1);
    gl.glViewport(0, 0, s.w, s.h);
    gl.glUseProgram(R.prog);
    if(world::UBO()) gl.glBindBufferBase(GL_UNIFORM_BUFFER, world::UBO_BINDING, world::UBO());
    for(int i = 0; i < s_NInput; ++i) s_InputFn[i](c, fd, in);
    // unit 6 & 7 berisi probe & peta SSR (dibaca pass ini juga): AO & kedalaman di unit sendiri
    GLint minF = 0;
    gl.glActiveTexture(GL_TEXTURE0 + AO_UNIT); gl.glBindTexture(GL_TEXTURE_2D, in.aoMap ? in.aoMap : R.gA);
    gl.glActiveTexture(GL_TEXTURE0 + DEPTH_UNIT); gl.glBindTexture(GL_TEXTURE_2D, fd.depth);
    // tekstur RT dibaca texelFetch: filter mip game (kalau ada) diganti sementara supaya lengkap
    gl.glActiveTexture(GL_TEXTURE0); gl.glBindTexture(GL_TEXTURE_2D, s.rtTex);
    gl.glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &minF);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl.glActiveTexture(GL_TEXTURE0 + 1); gl.glBindTexture(GL_TEXTURE_2D, R.gE);
    gl.glActiveTexture(GL_TEXTURE0 + 2); gl.glBindTexture(GL_TEXTURE_2D, R.gA);
    gl.glActiveTexture(GL_TEXTURE0 + 3); gl.glBindTexture(GL_TEXTURE_2D, R.gAlb);
    gl.glActiveTexture(GL_TEXTURE0 + 5); gl.glBindTexture(GL_TEXTURE_2D, R.gN);
    const float vw[4] = { (float)s.vx, (float)s.vy, 1.0f / (float)s.w, 1.0f / (float)s.h };
    const float pj[4] = { fd.nearZ, fd.farZ, 0.10f, 0.15f };
    float mp[4] = { 1, 1, 1, 1 };
    if(in.aoMap && in.aoW > 0 && in.aoH > 0) { mp[0] = (float)in.aoW; mp[1] = (float)in.aoH; mp[2] = 1.0f / (float)in.aoW; mp[3] = 1.0f / (float)in.aoH; }
    float cs[4] = { 0, 0, 1, 0 };
    const float cv[4] = { fd.vw[0], fd.vw[1], 0, 0 };
    float pr[4] = { in.aoMap ? 1.0f : 0.0f, 0, 0, 0 };
    if(in.contact)
    {
        const float* L = in.lightDir;
        cs[0] = L[0] * fd.sr[0] + L[1] * fd.sr[1] + L[2] * fd.sr[2];
        cs[1] = L[0] * fd.up[0] + L[1] * fd.up[1] + L[2] * fd.up[2];
        cs[2] = L[0] * fd.at[0] + L[1] * fd.at[1] + L[2] * fd.at[2];
        cs[3] = 1.0f; pr[1] = 1.0f;
    }
    const float cp[4] = { fd.pos[0], fd.pos[1], fd.pos[2], 0 };
    const float cr[4] = { fd.sr[0], fd.sr[1], fd.sr[2], 0 }, cu[4] = { fd.up[0], fd.up[1], fd.up[2], 0 }, cf[4] = { fd.at[0], fd.at[1], fd.at[2], 0 };
    gl.glUniform4fv(R.uView, 1, vw); gl.glUniform4fv(R.uProj, 1, pj); gl.glUniform4fv(R.uMap, 1, mp);
    gl.glUniform4fv(R.uParams, 1, pr); gl.glUniform4fv(R.uCS, 1, cs); gl.glUniform4fv(R.uCV, 1, cv);
    gl.glUniform4fv(R.uCamPos, 1, cp); gl.glUniform4fv(R.uCamR, 1, cr); gl.glUniform4fv(R.uCamU, 1, cu); gl.glUniform4fv(R.uCamF, 1, cf);
    pass::DrawFullscreen();
    gl.glActiveTexture(GL_TEXTURE0); gl.glBindTexture(GL_TEXTURE_2D, s.rtTex);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minF);
    gl.glActiveTexture(GL_TEXTURE0 + AO_UNIT); gl.glBindTexture(GL_TEXTURE_2D, 0);
    gl.glActiveTexture(GL_TEXTURE0 + DEPTH_UNIT); gl.glBindTexture(GL_TEXTURE_2D, 0);
    gl.glActiveTexture(GL_TEXTURE0);
    ++s_Composed;
    if(!R.progLogged)
    {
        R.progLogged = true;
        Log("[gbuffer] cahaya deferred: matahari/bulan + bayangan + lampu titik + AO%s sekali per piksel (%dx%d)%s%s",
            in.ssr ? " + SSR" : "", s.w, s.h, in.aoMap ? ", AO frame ini" : "", in.contact ? ", contact shadow" : "");
    }
    return true;
}

// ================================================================== pass dari thread game
struct SceneSlot { bool ok; };
struct DepthSlot { FrameDepth fd; };
SceneSlot s_SSlots[8];
DepthSlot s_DSlots[8];
uint32_t  s_SIdx, s_DIdx, s_Seq;

// awal RenderScene utama (KEEP_STATE, sebelum pass scene core/hdr)
void ScenePass(const pass::Context&, void* user)
{
    R.sceneOK = user && ((const SceneSlot*)user)->ok;
    R.layerFrame = R.marked = false;
    R.fdValid = false;                                   // kedalaman frame lalu tidak berlaku lagi
}

// sebelum post-effect game: salin kedalaman dunia frame ini
void DepthPass(const pass::Context& c, void* user)
{
    const DepthSlot* s = (const DepthSlot*)user;
    int w = c.viewport[2], h = c.viewport[3];
    if(!s || w < 16 || h < 16 || !EnsureDepth(c.drawFbo, w, h)) return;
    gl.glDisable(GL_SCISSOR_TEST);                       // scissor berlaku juga untuk blit
    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, c.drawFbo);
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R.depthFbo);
    pass::Discard(0, true, pass::FBO_DRAW);
    if(!R.blitChecked) while(gl.glGetError() != 0) {}
    gl.glBlitFramebuffer(c.viewport[0], c.viewport[1], c.viewport[0] + w, c.viewport[1] + h, 0, 0, w, h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    if(!R.blitChecked)
    {
        GLenum err = gl.glGetError();
        if(err)
        {
            Log("[gbuffer] GAGAL: salin kedalaman (%s) ditolak driver (0x%X) -> tanpa kedalaman frame", DepthName(R.depthFmt), err);
            FreeDepth(); R.depthFailed = true;
            return;
        }
        R.blitChecked = true;
    }
    R.fd = s->fd;
    R.fd.depth = R.depthTex; R.fd.w = w; R.fd.h = h;
    R.fdValid = true; R.fdSerial = c.contextSerial;
    ++s_DepthCopies;
    for(int i = 0; i < s_NDepth; ++i) s_DepthFn[i](c, R.fd);
}

game::camera::View s_Cur;
bool s_SceneSeen, s_NearLogged;

bool WorldOK()
{
    const WorldState& w = world::Get();
    return w.sunIrr[3] > 0.0f && w.surface[2] < 0.5f;     // WorldState siap, bukan interior (jalur asli game)
}

void OnScene(const game::events::Info& i, void*)
{
    if(i.sceneDepth != 1 || !i.sceneArg) return;
    s_SceneSeen = true;
    game::camera::Read(&s_Cur);
    SceneSlot& sl = s_SSlots[s_SIdx++ & 7];
    sl.ok = s_Cur.valid && WorldOK();
    pass::Emit(ScenePass, &sl, pass::KEEP_STATE);
}

void OnPost(const game::events::Info&, void*)
{
    bool scene = s_SceneSeen;
    s_SceneSeen = false;
    if(!scene || !s_Cur.valid || !WorldOK()) return;
    DepthSlot& sl = s_DSlots[s_DIdx++ & 7];
    FrameDepth& fd = sl.fd;
    memset(&fd, 0, sizeof(fd));
    fd.vw[0] = s_Cur.vw[0]; fd.vw[1] = s_Cur.vw[1];
    for(int k = 0; k < 3; ++k)
    {
        fd.sr[k] = (float)s_Cur.sr[k]; fd.up[k] = (float)s_Cur.up[k]; fd.at[k] = (float)s_Cur.at[k]; fd.pos[k] = (float)s_Cur.pos[k];
    }
    // bidang dekat yang benar-benar dipakai dunia: RenderScene menaikkannya (n += (f - n) / 16384, "gBufferFix" di
    // Main.cpp) setelah titik baca kamera di awal RenderScene. Dibaca ulang dari kamera sekarang; kalau tidak bisa,
    // rumus yang sama.
    float nUsed = s_Cur.nearZ + (s_Cur.farZ - s_Cur.nearZ) * (1.0f / 16384.0f), fUsed = s_Cur.farZ;
    float n = 0, f = 0;
    if(game::camera::Planes(&n, &f) && fabsf(f - s_Cur.farZ) <= 0.01f * s_Cur.farZ) { nUsed = n; fUsed = f; }
    if(!s_NearLogged)
    {
        s_NearLogged = true;
        Log("[gbuffer] bidang dekat kamera: %.4f m di awal RenderScene, %.4f m dipakai dunia (far %.0f m)", s_Cur.nearZ, nUsed, fUsed);
    }
    fd.nearZ = nUsed; fd.farZ = fUsed;
    fd.seq = ++s_Seq;
    pass::Emit(DepthPass, &sl);
}

} // namespace

// ================================================================== API
bool Depth(const pass::Context& c, FrameDepth* out)
{
    bool ok = R.fdValid && R.fdSerial == c.contextSerial && R.fd.depth;
    if(ok && out) *out = R.fd;
    return ok;
}

void OnDepth(DepthFn fn)  { for(int i = 0; i < s_NDepth; ++i) if(s_DepthFn[i] == fn) return; if(s_NDepth < kMaxFn) s_DepthFn[s_NDepth++] = fn; }
void AddInput(InputFn fn) { for(int i = 0; i < s_NInput; ++i) if(s_InputFn[i] == fn) return; if(s_NInput < kMaxFn) s_InputFn[s_NInput++] = fn; }

bool Available()
{
    if(!s_Wanted) return false;
    if(D.queried == 0)
    {
        GLint md = 0; gl.glGetIntegerv(GL_MAX_DRAW_BUFFERS, &md);
        D.maxDraw = md;
        void* g = dlopen("libGLESv3.so", RTLD_NOW);
        if(!g) g = dlopen("libGLESv2.so", RTLD_NOW);
        if(g)
        {
            *(void**)&P_ColorMaski = dlsym(g, "glColorMaski");
            *(void**)&P_BlendFuncSeparatei = dlsym(g, "glBlendFuncSeparatei");
            if(!P_ColorMaski) *(void**)&P_ColorMaski = dlsym(g, "glColorMaskiEXT");
            if(!P_BlendFuncSeparatei) *(void**)&P_BlendFuncSeparatei = dlsym(g, "glBlendFuncSeparateiEXT");
        }
        bool ok = md >= 5 && P_ColorMaski && P_BlendFuncSeparatei;
        D.queried = ok ? 1 : -1;
        if(ok) Log("[gbuffer] GL: %d draw buffer, glColorMaski & glBlendFuncSeparatei ada -> deferred dipakai", md);
        else Log("[gbuffer] GL tidak mendukung (draw buffer %d, butuh 5; glColorMaski %s, glBlendFuncSeparatei %s) -> dunia forward",
                 md, P_ColorMaski ? "ada" : "tidak ada", P_BlendFuncSeparatei ? "ada" : "tidak ada");
    }
    return D.queried > 0;
}

bool WorldActive() { return R.attached; }

unsigned LayerTex(int w, int h) { return R.layerFrame && R.gE && R.gw == w && R.gh == h ? R.gE : 0; }

bool MarkLayers()
{
    if(!D.world || D.curFb != D.mainFb || !P_ColorMaski || !P_BlendFuncSeparatei) return false;
    const GLboolean sc = gl.glIsEnabled(GL_SCISSOR_TEST);
    if(sc) gl.glDisable(GL_SCISSOR_TEST);
    P_ColorMaski(0, GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
    const float one[4] = { 0, 0, 0, 1 };
    gl.glClearBufferfv(GL_COLOR, 0, one);
    P_ColorMaski(0, D.cm[0], D.cm[1], D.cm[2], D.cm[3]);
    if(sc) gl.glEnable(GL_SCISSOR_TEST);
    D.after = true; A.dstOK = false; R.marked = true;
    Apply();
    return true;
}
bool LayersMarked() { return R.marked; }

bool LayerAt(int x, int y, float out[4])
{
    if(!R.layerFrame || !R.gE || x < 0 || y < 0 || x >= R.gw || y >= R.gh) return false;
    GLint prev = 0; gl.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prev);
    if(!R.diagFbo) gl.glGenFramebuffers(1, &R.diagFbo);
    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, R.diagFbo);
    gl.glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, R.gE, 0);
    gl.glReadBuffer(GL_COLOR_ATTACHMENT0);
    while(gl.glGetError() != 0) {}
    gl.glReadPixels(x, y, 1, 1, GL_RGBA, GL_FLOAT, out);
    bool ok = gl.glGetError() == 0;
    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)prev);
    return ok;
}

// thread render, sebelum draw pertama konteks baru: blok CoreMode harus punya buffer (Mali membuang draw tanpa UBO)
void RenderSync(bool newContext)
{
    if(!s_Wanted) return;
    unsigned serial = pass::ContextSerial();
    if(R.serial == serial && R.modeUbo[0] && !newContext) return;
    memset(&R, 0, sizeof(R));                    // konteks baru: semua nama GL lama tidak berlaku
    R.serial = serial;
    gl.glGenBuffers(3, R.modeUbo);
    for(int m = 0; m < 3; ++m)
    {
        const float v[4] = { (float)m, 0, 0, 0 };
        gl.glBindBuffer(GL_UNIFORM_BUFFER, R.modeUbo[m]);
        gl.glBufferData(GL_UNIFORM_BUFFER, sizeof(v), v, GL_STATIC_DRAW);
    }
    gl.glBindBuffer(GL_UNIFORM_BUFFER, 0);
    R.boundMode = -1;
    D.world = false;
    BindModeUbo(0);
    Log("[gbuffer] UBO CoreMode (binding %d) siap untuk konteks #%u", MODE_BINDING, serial);
}

// piringan baling-baling / rotor yang berputar & kaca kendaraan tidak menulis kedalaman: di baliknya ada langit, awan, laut & jok
// yang masih harus dihitung (awan per piksel, air, bayangan, AO). Game menggambarnya paling akhir & jauh ke dekat, jadi tidak
// ada yang menimpanya dengan salah.
void SheerDepth(uint64_t begin)
{
    static GLboolean was;
    if(begin) { was = GL_FALSE; gl.glGetBooleanv(GL_DEPTH_WRITEMASK, &was); if(was) gl.glDepthMask(GL_FALSE); }
    else if(was) { gl.glDepthMask(GL_TRUE); was = GL_FALSE; }
}
void OnSheer(bool begin) { pass::EmitRaw(SheerDepth, begin ? 1 : 0); }

bool Init()
{
    s_Wanted = false;
    if(!game::camera::Init()) { Log("[gbuffer] kamera game tidak terbaca -> dunia forward, tanpa kedalaman frame"); return false; }
    // kedalaman frame (AO, SSR, sunclip, sinar matahari) tidak bergantung pada hook deferred
    frame::On(game::events::SCENE_BEFORE, OnScene);
    frame::On(game::events::POST_BEFORE, OnPost);
    game::rwmaterial::OnSheer(OnSheer);
    if(!s_Hooked)
    {
        uintptr_t sl[7];
        for(int i = 0; i < 7; ++i) sl[i] = game::ImportSlot(kSym[i]);
        if(!InstallSlots(sl)) { Log("[gbuffer] kedalaman frame tetap disalin (AO/SSR/matahari), dunia forward"); return true; }
        s_Hooked = true;
    }
    D.srcRGB = D.srcA = 1; D.dstRGB = D.dstA = GL_ZERO;
    D.cm[0] = D.cm[1] = D.cm[2] = D.cm[3] = GL_TRUE;
    D.queried = 0;
    s_Wanted = true;
    pass::AddSync(RenderSync);
    pass::AddAfterRestore(Reapply);
    hdr::OnWorldBegin(WorldBegin);
    hdr::OnWorldEnd(WorldEnd);
    hdr::SetCompose(Compose);
    shader::SetBinding(shader::BLOCK_MODE, MODE_BINDING, Available);
    Log("[gbuffer] hook GOT blending/FBO/clear game terpasang; G-buffer 4 target di RT dunia, cahaya langsung sekali per piksel "
        "(hdr_deferred)");
    return true;
}

void LogSummary()
{
    if(!s_Wanted) return;
    Log("[gbuffer] %llu frame dunia deferred, %llu adegan dari cahaya deferred, %llu salinan kedalaman, %llu ganti mode, "
        "%llu clear game ikut mengosongkan G-buffer, %llu blending kali warna (tidak terwakili transmisi)",
        (unsigned long long)s_Frames, (unsigned long long)s_Composed, (unsigned long long)s_DepthCopies,
        (unsigned long long)s_ModeSwitch, (unsigned long long)s_Clears, (unsigned long long)s_MulBlend);
}

int ModeForTest() { return R.boundMode; }

int HookTableForTest(const char* const** names, unsigned* requiredMask)
{
    if(names) *names = kSym;
    if(requiredMask) *requiredMask = kRequired;
    return 7;
}

bool InstallSlotsForTest(uintptr_t* slots7)
{
    if(!InstallSlots(slots7)) return false;
    s_Hooked = true;
    return true;
}

void ResetForTest()
{
    memset(&R, 0, sizeof(R)); memset(&D, 0, sizeof(D)); memset(&A, 0, sizeof(A));
    s_Hooked = s_Wanted = false;
    s_Frames = s_ModeSwitch = s_Clears = s_MulBlend = s_Composed = s_DepthCopies = 0;
    s_NDepth = s_NInput = 0;
    s_SceneSeen = s_NearLogged = false;
    s_SIdx = s_DIdx = s_Seq = 0;
    P_ColorMaski = nullptr; P_BlendFuncSeparatei = nullptr;
}

} // namespace iris::gbuffer
