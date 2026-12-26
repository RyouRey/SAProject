// gpu.h - alat kecil thread render untuk modul dx/: program pass (sekali per konteks GL, lokasi uniform diingat) & tekstur.
#pragma once
#include "core/pass.h"
#include "core/shader.h"
#include "platform/gl.h"
#include "platform/log.h"

namespace iris::dx {

struct Prog
{
    const char* name;                // <name>.fragment (+ <name>.vertex kalau ada)
    unsigned    needs;               // shader::NEED_*
    unsigned    serial;              // konteks GL
    GLuint      id;
    bool        failed;
    struct { const char* n; GLint l; } loc[20];
    int         nLoc;
};

inline bool ProgUse(Prog& p, unsigned serial)
{
    if(p.serial != serial) { p.serial = serial; p.id = 0; p.failed = false; p.nLoc = 0; }
    if(!p.id)
    {
        if(p.failed) return false;
        shader::Program src; SB err;
        char log[1024] = {};
        const int r = shader::ComposePass(p.name, p.needs, src, err);
        if(r == 1) p.id = pass::CompileProgram(src.vs, src.fs, log, sizeof(log));
        shader::ProgramFree(src);
        if(!p.id)
        {
            p.failed = true;
            Log("[dx] shader %s GAGAL %s: %s", p.name, r == 1 ? "compile/link" : "disusun", r == 1 ? log : err.c_str());
            return false;
        }
    }
    gl.glUseProgram(p.id);
    return true;
}

// nama = literal string (dibandingkan lewat pointer)
inline GLint ProgLoc(Prog& p, const char* n)
{
    for(int i = 0; i < p.nLoc; ++i) if(p.loc[i].n == n) return p.loc[i].l;
    const GLint l = gl.glGetUniformLocation(p.id, n);
    if(p.nLoc < 20) { p.loc[p.nLoc].n = n; p.loc[p.nLoc++].l = l; }
    return l;
}
inline void Set4(Prog& p, const char* n, float a, float b = 0.0f, float c = 0.0f, float d = 0.0f)
{
    const float v[4] = { a, b, c, d };
    gl.glUniform4fv(ProgLoc(p, n), 1, v);
}
inline void Set4(Prog& p, const char* n, const float v[3], float w) { Set4(p, n, v[0], v[1], v[2], w); }

inline void BindTex(int unit, GLuint tex, GLenum target = GL_TEXTURE_2D)
{
    gl.glActiveTexture(GL_TEXTURE0 + (GLenum)unit);
    gl.glBindTexture(target, tex);
}

inline void TexParams(GLenum target, GLenum minF, GLenum magF, GLenum wrapS, GLenum wrapT)
{
    gl.glTexParameteri(target, GL_TEXTURE_MIN_FILTER, (GLint)minF);
    gl.glTexParameteri(target, GL_TEXTURE_MAG_FILTER, (GLint)magF);
    gl.glTexParameteri(target, GL_TEXTURE_WRAP_S, (GLint)wrapS);
    gl.glTexParameteri(target, GL_TEXTURE_WRAP_T, (GLint)wrapT);
}

// tekstur 2D di unit aktif (tetap terikat)
inline GLuint MakeTex(GLenum fmt, int w, int h, GLenum filter)
{
    GLuint t = 0;
    gl.glGenTextures(1, &t);
    gl.glBindTexture(GL_TEXTURE_2D, t);
    gl.glTexStorage2D(GL_TEXTURE_2D, 1, fmt, w, h);
    TexParams(GL_TEXTURE_2D, filter, filter, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
    return t;
}

// FBO satu warna untuk tekstur t
inline GLuint MakeFbo(GLuint t)
{
    GLuint f = 0;
    gl.glGenFramebuffers(1, &f);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, f);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
    const GLenum b = GL_COLOR_ATTACHMENT0;
    gl.glDrawBuffers(1, &b);
    return f;
}
inline bool FboOk() { return gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE; }

// pass layar penuh ke FBO f, isi lama dibuang (seluruh ukuran ditimpa)
inline void BeginPass(GLuint f, int w, int h)
{
    gl.glBindFramebuffer(GL_FRAMEBUFFER, f);
    pass::Discard(1);
    gl.glViewport(0, 0, w, h);
}

} // namespace iris::dx
