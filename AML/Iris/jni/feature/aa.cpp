// aa.cpp - lihat aa.h
#include "feature/aa.h"
#include "core/hdr.h"
#include "core/pass.h"
#include "core/shader.h"
#include "platform/gl.h"
#include "platform/iris.h"
#include "platform/log.h"

namespace iris::aa {

Settings g_AA;

static const cfg::Key kKeys[] =
{
    cfg::Bool("FXAA", &g_AA.fxaa, true, cfg::LIVE, "Anti-aliasing tepi", "1 = tepi dihaluskan setelah tone mapping. 0 = mati"),
};
const cfg::Section kSection = { "AntiAliasing", "Anti-aliasing tepi (HDR.md).", kKeys, IRIS_COUNTOF(kKeys) };

namespace {
GLuint             s_Prog;
GLint              s_View;
bool               s_Tried;
unsigned long long s_Frames, s_Miss;

// program milik konteks lama hilang bersama konteksnya
void RenderSync(bool newContext)
{
    if(newContext) { s_Prog = 0; s_Tried = false; }
}

// RT berisi nilai layar 0..1 -> salinan ke sceneTex (tidak dipakai lagi frame ini), FXAA dari salinan kembali ke RT
void Fxaa(const hdr::Scene& s)
{
    if(!g_AA.fxaa) return;
    if(!s_Tried)
    {
        s_Tried = true;
        shader::Program pg; SB err;
        char log[1024] = {};
        int r = shader::ComposePass("aa_fxaa", 0, pg, err);
        s_Prog = r == 1 ? pass::CompileProgram(pg.vs, pg.fs, log, sizeof(log)) : 0;
        shader::ProgramFree(pg);
        if(s_Prog) { s_View = gl.glGetUniformLocation(s_Prog, "uView"); Log("[AA] FXAA setelah resolve %dx%d", s.w, s.h); }
        else Log("[AA] FXAA %s: %s -> tanpa anti-aliasing", r == 1 ? "gagal compile/link" : "tidak tersusun", r == 1 ? log : err.c_str());
    }
    if(!s_Prog) { ++s_Miss; return; }
    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, s.fb);
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s.sceneFbo);
    pass::Discard(1, false, pass::FBO_DRAW);
    gl.glBlitFramebuffer(s.vx, s.vy, s.vx + s.w, s.vy + s.h, 0, 0, s.w, s.h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, s.fb);
    gl.glViewport(s.vx, s.vy, s.w, s.h);
    gl.glUseProgram(s_Prog);
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glBindTexture(GL_TEXTURE_2D, s.sceneTex);
    const float v[4] = { (float)s.vx, (float)s.vy, 1.0f / (float)s.w, 1.0f / (float)s.h };
    gl.glUniform4fv(s_View, 1, v);
    if(s.whole) pass::Discard(1);
    pass::DrawFullscreen();
    ++s_Frames;
}
} // namespace

void Init()
{
    pass::AddSync(RenderSync);
    hdr::AddAfterResolve(Fxaa, "FXAA");
    Log("[AA] FXAA %s", g_AA.fxaa ? "aktif" : "mati");
}

void LogSummary() { Log("[AA] FXAA %llu frame%s", s_Frames, s_Miss ? " (shader gagal)" : ""); }

} // namespace iris::aa
