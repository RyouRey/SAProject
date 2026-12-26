// post.cpp - lihat post.h
#include "dx/post.h"
#include "core/gpuprof.h"
#include "dx/gpu.h"
#include "platform/iris.h"
#include <math.h>
#include <string.h>

namespace iris::dx {

PostSettings g_Post;

static const cfg::Key kKeys[] =
{
    cfg::Float("Glow", &g_Post.bloom, 0.05f, 0.0f, 0.5f, 0.01f, cfg::LIVE, "Pendar", "cahaya sangat terang berpendar ke sekitarnya. 0 = mati (lebih ringan)"),
    cfg::Bool("FXAA", &g_Post.fxaa, true, cfg::RESTART, "Tepi halus (FXAA)", "tepi benda tidak bergerigi"),
};
const cfg::Section kPostSection = { "Post", "Sentuhan akhir di layar.", kKeys, IRIS_COUNTOF(kKeys) };

namespace {

constexpr int NB = 5;
struct Render
{
    unsigned serial;
    int      w, h;
    GLuint   down[NB], downF[NB], up[NB - 1], upF[NB - 1];
    int      bw[NB], bh[NB];
    bool     filled;
};
Render R;
Prog s_Bloom = { "bloom", 0, 0, 0, false, {}, 0 }, s_Final = { "final", 0, 0, 0, false, {}, 0 };
int s_SegBloom = -1, s_SegFinal = -1;

void Free()
{
    gl.glDeleteTextures(NB, R.down); gl.glDeleteTextures(NB - 1, R.up);
    gl.glDeleteFramebuffers(NB, R.downF); gl.glDeleteFramebuffers(NB - 1, R.upF);
}

void Ensure(unsigned serial, int w, int h)
{
    if(R.serial == serial && R.w == w && R.h == h) return;
    if(R.serial == serial && R.w) Free();
    memset(&R, 0, sizeof(R));
    R.serial = serial; R.w = w; R.h = h;
    gl.glActiveTexture(GL_TEXTURE0);
    for(int i = 0; i < NB; ++i)
    {
        R.bw[i] = w >> (2 + i) > 1 ? w >> (2 + i) : 1; R.bh[i] = h >> (2 + i) > 1 ? h >> (2 + i) : 1;
        R.down[i] = MakeTex(GL_R11F_G11F_B10F, R.bw[i], R.bh[i], GL_LINEAR); R.downF[i] = MakeFbo(R.down[i]);
        if(i < NB - 1) { R.up[i] = MakeTex(GL_R11F_G11F_B10F, R.bw[i], R.bh[i], GL_LINEAR); R.upF[i] = MakeFbo(R.up[i]); }
    }
    Log("[akhir] pendar %dx%d x %d tingkat", R.bw[0], R.bh[0], NB);
}

bool RunBloom(const pass::Context& c, const PostIn& in)
{
    if(!ProgUse(s_Bloom, c.contextSerial)) return false;
    gpuprof::Scope prof(s_SegBloom);
    const bool on = g_Post.bloom > 0.0f;                     // tanpa pendar: dua tingkat pertama saja, untuk pantulan kasar
    for(int i = 0; i < (on ? NB : 2); ++i)
    {
        BeginPass(R.downF[i], R.bw[i], R.bh[i]);
        Set4(s_Bloom, "uSize", 1.0f / (float)R.bw[i], 1.0f / (float)R.bh[i]);
        if(i == 0) Set4(s_Bloom, "uParams", 1.0f / (float)in.sw, 1.0f / (float)in.sh, 0.0f);
        else       Set4(s_Bloom, "uParams", 1.0f / (float)R.bw[i - 1], 1.0f / (float)R.bh[i - 1], 1.0f);
        BindTex(0, i ? R.down[i - 1] : in.scene);
        pass::DrawFullscreen();
    }
    R.filled = true;
    if(!on) return false;
    GLuint low = R.down[NB - 1];
    for(int i = NB - 2; i >= 0; --i)
    {
        BeginPass(R.upF[i], R.bw[i], R.bh[i]);
        Set4(s_Bloom, "uSize", 1.0f / (float)R.bw[i], 1.0f / (float)R.bh[i]);
        Set4(s_Bloom, "uParams", 1.0f / (float)R.bw[i + 1], 1.0f / (float)R.bh[i + 1], 2.0f, 0.55f);
        BindTex(1, low); BindTex(0, R.down[i]);
        pass::DrawFullscreen();
        low = R.up[i];
    }
    return true;
}

} // namespace

void PostInit()
{
    shader::Define("DX_FXAA", g_Post.fxaa ? "1" : "0");
    s_SegBloom = gpuprof::Segment("pendar");
    s_SegFinal = gpuprof::Segment("pass akhir (tepi halus, kurva layar)");
}

unsigned PostBlurred() { return R.filled && R.serial == pass::ContextSerial() ? R.down[1] : 0; }

void PostRun(const pass::Context& c, const PostIn& in)
{
    Ensure(c.contextSerial, in.sw, in.sh);
    gl.glDisable(GL_SCISSOR_TEST); gl.glDisable(GL_BLEND); gl.glDisable(GL_DEPTH_TEST); gl.glDisable(GL_CULL_FACE); gl.glDisable(GL_STENCIL_TEST);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    const bool bloom = RunBloom(c, in);
    gpuprof::Scope prof(s_SegFinal);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, in.fbo);
    gl.glViewport((GLint)in.view[0], (GLint)in.view[1], (GLsizei)in.view[2], (GLsizei)in.view[3]);
    if(!ProgUse(s_Final, c.contextSerial)) return;
    if(in.whole) pass::Discard(1);
    Set4(s_Final, "uView", in.view[0], in.view[1], 1.0f / in.view[2], 1.0f / in.view[3]);
    Set4(s_Final, "uTex", in.tex[0], in.tex[1], in.tex[2], in.tex[3]);
    Set4(s_Final, "uParams", bloom ? g_Post.bloom : 0.0f);
    BindTex(1, bloom ? R.up[0] : R.down[0]); BindTex(0, in.scene);
    pass::DrawFullscreen();
}

} // namespace iris::dx
