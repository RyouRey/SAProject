// pass.cpp - lihat pass.h
#include "core/pass.h"
#include "game/rq.h"
#include "platform/gl.h"
#include "platform/glstate.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <string.h>
#include <time.h>

namespace iris::pass {

namespace {

bool     s_Ready = false;
int      s_Units = 6;
void*    s_Ctx = nullptr;
unsigned s_Serial = 0;
unsigned s_Frame = 0;
GLuint   s_FsVAO = 0;
bool     s_Direct = false;
const ProgramCache* s_Cache = nullptr;

void (*s_Sync[16])(bool);
int    s_NSync = 0;
void (*s_After[8])();
int    s_NAfter = 0;

const char kFullscreenVS[] =
    "#version 320 es\n"
    "out vec2 vUV;\n"
    "void main()\n"
    "{\n"
    "    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
    "    vUV = p;\n"
    "    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";

// konteks sekarang; *fresh = konteks baru (objek GL lama ikut hilang bersama konteksnya: dilupakan, tidak dihapus)
bool CurrentContext(bool* fresh)
{
    *fresh = false;
    void* ctx = gl.eglGetCurrentContext();
    if(!ctx) return false;
    if(ctx != s_Ctx)
    {
        s_Ctx = ctx;
        s_FsVAO = 0;
        ++s_Serial;
        *fresh = true;
        Log("[pass] konteks GL %s (#%u)", s_Serial == 1 ? "terdeteksi" : "baru", s_Serial);
    }
    return true;
}

void Fill(pass::Context& c)
{
    c.frame = s_Frame;
    c.contextSerial = s_Serial;
    gl.glGetIntegerv(GL_VIEWPORT, c.viewport);
    GLint d = 0, r = 0;
    gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &d);
    gl.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &r);
    c.drawFbo = (unsigned)d;
    c.readFbo = (unsigned)r;
}

GLuint CompileStage(GLenum type, const char* src, char* log, int logSize)
{
    GLuint sh = gl.glCreateShader(type);
    gl.glShaderSource(sh, 1, &src, nullptr);
    gl.glCompileShader(sh);
    GLint ok = 0;
    gl.glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if(ok) return sh;
    if(log && logSize > 0) gl.glGetShaderInfoLog(sh, logSize, nullptr, log);
    gl.glDeleteShader(sh);
    return 0;
}

void RTForget(RT& rt)
{
    rt.texture = rt.framebuffer = 0;
    rt.width = rt.height = 0;
    rt.contextSerial = s_Serial;
}

} // namespace

bool Init(int snapshotUnits)
{
    s_Units = snapshotUnits;
    s_Ready = GLLoad();
    if(!s_Ready) Log("[pass] GLES 3 / EGL tidak lengkap -> pekerjaan render IrisDX mati");
    return s_Ready;
}

bool Ready() { return s_Ready; }

// daftar tanpa duplikat (Init modul boleh dipanggil ulang)
void AddSync(void (*fn)(bool))
{
    for(int i = 0; i < s_NSync; ++i) if(s_Sync[i] == fn) return;
    if(fn && s_NSync < IRIS_COUNTOF(s_Sync)) s_Sync[s_NSync++] = fn;
}
void AddAfterRestore(void (*fn)())
{
    for(int i = 0; i < s_NAfter; ++i) if(s_After[i] == fn) return;
    if(fn && s_NAfter < IRIS_COUNTOF(s_After)) s_After[s_NAfter++] = fn;
}

void Sync(bool checkContext)
{
    if(!s_Ready) return;
    bool fresh = false;
    if((checkContext || !s_Ctx) && !CurrentContext(&fresh)) return;
    for(int i = 0; i < s_NSync; ++i) s_Sync[i](fresh);
}

bool CheckContext()
{
    bool fresh = false;
    if(!s_Ready || !CurrentContext(&fresh)) return false;
    if(fresh) for(int i = 0; i < s_NSync; ++i) s_Sync[i](true);
    return true;
}

unsigned ContextSerial() { return s_Serial; }
unsigned Frame() { return s_Frame; }
void FrameAdvance() { ++s_Frame; }

bool Emit(Fn fn, void* user, int flags)
{
    if(!fn) return false;
    if(s_Direct) { Run(fn, user, flags); return true; }
    return game::rq::EmitCall((uint64_t)(uintptr_t)fn, (uint64_t)(uintptr_t)user, (uint32_t)flags);
}

bool EmitRaw(RawFn fn, uint64_t value)
{
    if(!fn) return false;
    if(s_Direct) { if(s_Ready) fn(value); return true; }
    return game::rq::EmitCall((uint64_t)(uintptr_t)fn, value, RAW);
}

void Run(Fn fn, void* user, int flags)
{
    if(!s_Ready || !fn) return;
    if(flags & RAW) { reinterpret_cast<RawFn>(reinterpret_cast<uintptr_t>(fn))((uint64_t)(uintptr_t)user); return; }
    Sync(false);
    if(!CheckContext()) return;
    pass::Context c;
    Fill(c);
    GLSnapshot snap;
    bool guard = !(flags & KEEP_STATE);
    if(guard) GLSave(snap, s_Units);
    fn(c, user);
    if(guard) GLRestore(snap);
    for(int i = 0; i < s_NAfter; ++i) s_After[i]();
}

const char* FullscreenVS() { return kFullscreenVS; }

void DrawFullscreen()
{
    if(!s_Ready || !CheckContext()) return;
    if(!s_FsVAO) gl.glGenVertexArrays(1, &s_FsVAO);
    gl.glBindVertexArray(s_FsVAO);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
}

void Discard(int colors, bool depth, unsigned target)
{
#ifdef IRIS_DISCARD_TEST                                        // uji host: isi "dibuang" diganti sampah, jadi yang masih terpakai ketahuan
    extern void DiscardForTest(int, bool, unsigned); DiscardForTest(colors, depth, target);
#else
    GLenum a[4]; GLsizei n = 0;
    for(int i = 0; i < colors && i < 2; ++i) a[n++] = GL_COLOR_ATTACHMENT0 + (GLenum)i;
    if(depth) { a[n++] = GL_DEPTH_ATTACHMENT; a[n++] = GL_STENCIL_ATTACHMENT; }        // lampiran yang tidak ada diabaikan GL
    if(n) gl.glInvalidateFramebuffer(target, n, a);
#endif
}

void SetProgramCache(const ProgramCache* pc) { s_Cache = pc; }

unsigned CompileProgram(const char* vs, const char* fs, char* log, int logSize)
{
    if(log && logSize > 0) log[0] = 0;
    if(!s_Ready || !vs || !fs || !CheckContext()) return 0;
    if(s_Cache && s_Cache->load)
        if(GLuint p = s_Cache->load(vs, fs)) return p;
    timespec t0; clock_gettime(CLOCK_MONOTONIC, &t0);
    GLuint v = CompileStage(GL_VERTEX_SHADER, vs, log, logSize);
    if(!v) return 0;
    GLuint f = CompileStage(GL_FRAGMENT_SHADER, fs, log, logSize);
    if(!f) { gl.glDeleteShader(v); return 0; }
    GLuint p = gl.glCreateProgram();
    gl.glAttachShader(p, v);
    gl.glAttachShader(p, f);
    if(s_Cache && s_Cache->hint) s_Cache->hint(p);
    gl.glLinkProgram(p);
    gl.glDeleteShader(v);                     // dilepas otomatis saat program dihapus
    gl.glDeleteShader(f);
    GLint ok = 0;
    gl.glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if(!ok)
    {
        if(log && logSize > 0) gl.glGetProgramInfoLog(p, logSize, nullptr, log);
        gl.glDeleteProgram(p);
        return 0;
    }
    timespec t1; clock_gettime(CLOCK_MONOTONIC, &t1);
    if(s_Cache && s_Cache->save)
        s_Cache->save(p, vs, fs, (float)((t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6));
    return p;
}

bool RTEnsure(RT& rt, int w, int h, int format)
{
    if(w <= 0 || h <= 0 || !s_Ready || !CheckContext()) return false;
    if(format != RT_RGBA16F) format = RT_RGBA8;
    if(rt.contextSerial != s_Serial) RTForget(rt);
    if(rt.texture && rt.framebuffer && rt.width == w && rt.height == h && rt.format == format) return true;
    RTRelease(rt);
    GLint prevTex = 0, prevDraw = 0;
    gl.glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
    gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDraw);
    GLuint tex = 0, fbo = 0;
    gl.glGenTextures(1, &tex);
    gl.glBindTexture(GL_TEXTURE_2D, tex);
    gl.glTexStorage2D(GL_TEXTURE_2D, 1, format == RT_RGBA16F ? GL_RGBA16F : GL_RGBA8, w, h);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.glGenFramebuffers(1, &fbo);
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    gl.glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    GLenum st = gl.glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)prevDraw);
    gl.glBindTexture(GL_TEXTURE_2D, (GLuint)prevTex);
    if(st != GL_FRAMEBUFFER_COMPLETE)
    {
        gl.glDeleteFramebuffers(1, &fbo);
        gl.glDeleteTextures(1, &tex);
        Log("[pass] render target %dx%d format %d tidak lengkap (0x%x)", w, h, format, st);
        return false;
    }
    rt.texture = tex; rt.framebuffer = fbo;
    rt.width = w; rt.height = h; rt.format = format;
    rt.contextSerial = s_Serial;
    return true;
}

bool RTCopy(RT& rt)
{
    if(!s_Ready || !CheckContext()) return false;
    GLint vp[4] = { 0, 0, 0, 0 };
    gl.glGetIntegerv(GL_VIEWPORT, vp);
    if(!RTEnsure(rt, vp[2], vp[3], RT_RGBA8)) return false;
    GLint prevDraw = 0;
    gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDraw);
    GLboolean sc = gl.glIsEnabled(GL_SCISSOR_TEST);
    if(sc) gl.glDisable(GL_SCISSOR_TEST);                          // blit ikut terpotong scissor
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, rt.framebuffer);
    gl.glBlitFramebuffer(vp[0], vp[1], vp[0] + vp[2], vp[1] + vp[3], 0, 0, vp[2], vp[3], GL_COLOR_BUFFER_BIT, GL_NEAREST);
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)prevDraw);
    if(sc) gl.glEnable(GL_SCISSOR_TEST);
    return true;
}

void RTBind(const RT& rt)
{
    if(!s_Ready || !rt.framebuffer || rt.contextSerial != s_Serial) return;
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, rt.framebuffer);
    gl.glViewport(0, 0, rt.width, rt.height);
}

void RTRelease(RT& rt)
{
    if(s_Ready && rt.contextSerial == s_Serial && s_Ctx && gl.eglGetCurrentContext() == s_Ctx)
    {
        if(rt.framebuffer) gl.glDeleteFramebuffers(1, &rt.framebuffer);
        if(rt.texture) gl.glDeleteTextures(1, &rt.texture);
    }
    int keep = rt.format;
    RTForget(rt);
    rt.format = keep;
}

void SetDirectForTest(bool on) { s_Direct = on; }
void ResetForTest() { s_Ctx = nullptr; s_NSync = s_NAfter = 0; s_Frame = 0; s_Cache = nullptr; s_Direct = false; }

} // namespace iris::pass
