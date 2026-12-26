// caustic.cpp - lihat caustic.h
#include "feature/water/caustic.h"
#include "core/pass.h"
#include "core/shader.h"
#include "platform/log.h"
#include "platform/util.h"
#include <stdlib.h>
#include <string.h>

namespace iris::water::caustic {

namespace {

constexpr int kSide = GRID_N + 2 * GRID_M, kVert = kSide + 1, kIndex = kSide * kSide * 6;
static_assert(kVert * kVert <= 65535, "indeks 16 bit");

struct Gl
{
    unsigned serial;
    bool   tried, ok;
    GLuint slopeProg, prog, vao, ibo, slope, map, slopeFbo, mapFbo[2], msFbo, msRb;
    GLint  uW, uN, uX;
};
Gl         R;
RippleWave s_Wave[RIPPLE_WAVES];

GLuint Build(const char* base)
{
    shader::Program pg; SB err;
    const int r = shader::ComposePass(base, 0, pg, err);
    char log[1024] = {};
    const GLuint p = r == 1 ? pass::CompileProgram(pg.vs, pg.fs, log, sizeof(log)) : 0;
    if(!p) Log("[air] %s %s: %s", base, r == 1 ? "gagal compile/link" : "tidak tersusun", r == 1 ? log : err.c_str());
    shader::ProgramFree(pg);
    return p;
}

bool Target(GLuint& t, GLuint& f, GLenum fmt, int n)
{
    gl.glGenTextures(1, &t); gl.glBindTexture(GL_TEXTURE_2D, t);
    gl.glTexStorage2D(GL_TEXTURE_2D, 1, fmt, n, n);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl.glBindTexture(GL_TEXTURE_2D, 0);
    gl.glGenFramebuffers(1, &f); gl.glBindFramebuffer(GL_FRAMEBUFFER, f);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
    return gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

bool Ensure()
{
    if(R.tried) return R.ok;
    R.tried = true;
    R.slopeProg = Build("water_ripple"); R.prog = Build("water_caustic");
    if(!R.slopeProg || !R.prog) { Log("[air] kaustik tidak dipakai"); return false; }
    R.uW = gl.glGetUniformLocation(R.slopeProg, "uW"); R.uN = gl.glGetUniformLocation(R.slopeProg, "uN"); R.uX = gl.glGetUniformLocation(R.prog, "uX");
    while(gl.glGetError() != 0) {}
    uint16_t* ix = (uint16_t*)malloc(sizeof(uint16_t) * kIndex);
    if(!ix) return false;
    int n = 0;
    for(int y = 0; y < kSide; ++y) for(int x = 0; x < kSide; ++x)
    {
        const uint16_t a = (uint16_t)(y * kVert + x), b = (uint16_t)(a + 1), c = (uint16_t)(a + kVert), d = (uint16_t)(c + 1);
        ix[n++] = a; ix[n++] = b; ix[n++] = c; ix[n++] = c; ix[n++] = b; ix[n++] = d;
    }
    gl.glGenVertexArrays(1, &R.vao); gl.glBindVertexArray(R.vao);
    gl.glGenBuffers(1, &R.ibo); gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, R.ibo);
    gl.glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(uint16_t) * kIndex, ix, GL_STATIC_DRAW);
    free(ix);
    gl.glActiveTexture(GL_TEXTURE0);
    int lv = 1; for(int k = MAP; k > 1; k >>= 1) ++lv;
    bool t = Target(R.slope, R.slopeFbo, GL_RG16F, GRID_N);
    gl.glGenTextures(1, &R.map); gl.glBindTexture(GL_TEXTURE_2D_ARRAY, R.map);
    gl.glTexStorage3D(GL_TEXTURE_2D_ARRAY, lv, GL_RGBA16F, MAP, MAP, 2);
    gl.glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); gl.glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    for(int i = 0; i < 2; ++i)
    {
        gl.glGenFramebuffers(1, &R.mapFbo[i]); gl.glBindFramebuffer(GL_FRAMEBUFFER, R.mapFbo[i]);
        gl.glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, R.map, 0, i);
        t = t && gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    }
    const GLenum e = gl.glGetError();
    R.ok = t && !e;
    // jaring yang terlipat jadi segitiga lebih tipis dari satu texel: 4 sampel supaya garis fokusnya tidak berkedip (murah di GPU ubin)
    if(R.ok)
    {
        GLint prev = 0; gl.glGetIntegerv(0x8CA7 /*GL_RENDERBUFFER_BINDING*/, &prev);
        gl.glGenRenderbuffers(1, &R.msRb); gl.glBindRenderbuffer(GL_RENDERBUFFER, R.msRb);
        gl.glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_RGBA16F, MAP, MAP);
        gl.glGenFramebuffers(1, &R.msFbo); gl.glBindFramebuffer(GL_FRAMEBUFFER, R.msFbo);
        gl.glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, R.msRb);
        const bool ms = gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE && gl.glGetError() == 0;
        gl.glBindRenderbuffer(GL_RENDERBUFFER, (GLuint)prev);
        if(!ms) R.msFbo = 0;
        while(gl.glGetError() != 0) {}
        Log("[air] kaustik: peta %d x %d, %d gelombang per %.0f m, 4 kedalaman%s", MAP, MAP, RIPPLE_WAVES, (double)RIPPLE_TILE, ms ? ", 4 sampel" : "");
    }
    if(!R.ok) Log("[air] peta kaustik ditolak driver (0x%X) -> dasar tanpa pola cahaya", e);
    return R.ok;
}

} // namespace

void Init() { RippleWaves(s_Wave); }
void Fill(Phases& p, double t) { p.on = true; RipplePhases(s_Wave, t, p.w); }

bool Ready(unsigned serial)
{
    if(R.serial != serial) { memset(&R, 0, sizeof(R)); R.serial = serial; }
    return Ensure();
}
GLuint LayerFbo(int i) { return R.mapFbo[i]; }
void Finish()
{
    gl.glActiveTexture(GL_TEXTURE0); gl.glBindTexture(GL_TEXTURE_2D_ARRAY, R.map); gl.glGenerateMipmap(GL_TEXTURE_2D_ARRAY); gl.glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
}

bool Render(unsigned serial, const Phases& p)
{
    if(!p.on || !Ready(serial)) return false;
    gl.glDisable(GL_SCISSOR_TEST); gl.glDisable(GL_CULL_FACE); gl.glDisable(GL_STENCIL_TEST); gl.glDisable(GL_DEPTH_TEST); gl.glDepthMask(GL_FALSE);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE); gl.glDisable(GL_BLEND);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, R.slopeFbo); gl.glViewport(0, 0, GRID_N, GRID_N);
    pass::Discard(1);
    gl.glUseProgram(R.slopeProg); gl.glUniform4fv(R.uW, RIPPLE_WAVES, p.w); gl.glUniform1f(R.uN, (float)GRID_N);
    pass::DrawFullscreen();
    gl.glBindFramebuffer(GL_FRAMEBUFFER, R.msFbo ? R.msFbo : R.mapFbo[0]); gl.glViewport(0, 0, MAP, MAP);
    const float zero[4] = { 0, 0, 0, 0 }; gl.glClearBufferfv(GL_COLOR, 0, zero);
    gl.glEnable(GL_BLEND); gl.glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE);
    gl.glActiveTexture(GL_TEXTURE0); gl.glBindTexture(GL_TEXTURE_2D, R.slope);
    gl.glUseProgram(R.prog); gl.glUniform4fv(R.uX, 1, SHIFT); gl.glBindVertexArray(R.vao);
    gl.glDrawElementsInstanced(GL_TRIANGLES, kIndex, GL_UNSIGNED_SHORT, nullptr, 4);
    gl.glDisable(GL_BLEND);
    if(R.msFbo)
    {
        gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, R.msFbo); gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R.mapFbo[0]);
        gl.glBlitFramebuffer(0, 0, MAP, MAP, 0, 0, MAP, MAP, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        const GLenum inv = GL_COLOR_ATTACHMENT0; gl.glInvalidateFramebuffer(GL_READ_FRAMEBUFFER, 1, &inv);
    }
    gl.glBindTexture(GL_TEXTURE_2D, 0);
    return true;
}

GLuint Texture() { return R.ok ? R.map : 0; }
void   ResetForTest() { memset(&R, 0, sizeof(R)); }
GLuint SlopeTexForTest() { return R.slope; }

} // namespace iris::water::caustic
