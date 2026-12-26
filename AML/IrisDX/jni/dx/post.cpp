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
    cfg::Float("Bloom", &g_Post.bloom, 0.13f, 0.0f, 1.0f, 0.01f, cfg::LIVE, "Pendar", "cahaya terang berpendar ke sekitarnya. 0 = mati (lebih ringan)"),
    cfg::Bool("FXAA", &g_Post.fxaa, true, cfg::RESTART, "Tepi halus (FXAA)", "tepi benda tidak bergerigi"),
    cfg::Bool("LensDrops", &g_Post.lensDrops, true, cfg::RESTART, "Tetes air di layar", "tetesan air di kamera saat hujan"),
    cfg::Bool("RainStreaks", &g_Post.streaks, true, cfg::RESTART, "Garis hujan", "garis hujan di depan kamera (di atas hujan bawaan game)"),
    cfg::Float("Vignette", &g_Post.vignette, 0.12f, 0.0f, 1.0f, 0.02f, cfg::LIVE, "Pinggir gelap", "pinggir layar sedikit lebih gelap. 0 = mati"),
    cfg::Bool("DepthOfField", &g_Post.dof, false, cfg::RESTART, "Kabur jauh", "benda jauh sedikit kabur seperti foto"),
    cfg::Bool("MotionBlur", &g_Post.motion, false, cfg::RESTART, "Kabur gerak", "layar kabur saat kamera bergerak cepat"),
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
    GLuint   ray[2], rayF[2];
    int      rw, rh;
};
Render R;
Prog s_Bloom = { "bloom", 0, 0, 0, false, {}, 0 }, s_Rays = { "rays", 0, 0, 0, false, {}, 0 }, s_Final = { "final", 0, 0, 0, false, {}, 0 };
int s_SegRays = -1, s_SegBloom = -1, s_SegFinal = -1;

void Free()
{
    gl.glDeleteTextures(NB, R.down); gl.glDeleteTextures(NB - 1, R.up); gl.glDeleteTextures(2, R.ray);
    gl.glDeleteFramebuffers(NB, R.downF); gl.glDeleteFramebuffers(NB - 1, R.upF); gl.glDeleteFramebuffers(2, R.rayF);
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
    R.rw = w / 4 > 1 ? w / 4 : 1; R.rh = h / 4 > 1 ? h / 4 : 1;
    for(int i = 0; i < 2; ++i) { R.ray[i] = MakeTex(GL_R8, R.rw, R.rh, GL_LINEAR); R.rayF[i] = MakeFbo(R.ray[i]); }
    Log("[akhir] pendar %dx%d x %d tingkat, berkas matahari %dx%d", R.bw[0], R.bh[0], NB, R.rw, R.rh);
}

float Dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// 0 = tanpa berkas (matahari di belakang / tertutup / jauh di luar layar)
float RunRays(const pass::Context& c, const PostIn& in)
{
    const float* s = in.frame->sunDir;
    const float z = Dot(s, in.cam.f), str = in.frame->sun[3];
    if(z < 0.05f || str < 0.01f || in.frame->fog[3] > 0.5f) return 0.0f;
    const float x = Dot(s, in.cam.r) / z / in.cam.tx * 0.5f + 0.5f, y = Dot(s, in.cam.u) / z / in.cam.ty * 0.5f + 0.5f;
    const float out = fmaxf(fmaxf(-x, x - 1.0f), fmaxf(-y, y - 1.0f));
    const float edge = 1.0f - fmaxf(out, 0.0f) * 1.4f;
    if(edge <= 0.02f || !ProgUse(s_Rays, c.contextSerial)) return 0.0f;
    gpuprof::Scope prof(s_SegRays);
    const float asp = in.view[2] / in.view[3];
    for(int k = 0; k < 2; ++k)
    {
        BeginPass(R.rayF[k], R.rw, R.rh);
        Set4(s_Rays, "uSun", x, y, asp, (float)(k + 1));
        Set4(s_Rays, "uSize", 1.0f / (float)R.rw, 1.0f / (float)R.rh, in.cam.fz * 0.98f);
        Set4(s_Rays, "uTex", in.tex[0], in.tex[1], in.tex[2], in.tex[3]);
        BindTex(0, k ? R.ray[0] : in.lin);
        pass::DrawFullscreen();
    }
    return (edge < 1.0f ? edge : 1.0f) * str * 0.5f;
}

bool RunBloom(const pass::Context& c, const PostIn& in)
{
    if(g_Post.bloom <= 0.0f || !ProgUse(s_Bloom, c.contextSerial)) return false;
    gpuprof::Scope prof(s_SegBloom);
    for(int i = 0; i < NB; ++i)
    {
        BeginPass(R.downF[i], R.bw[i], R.bh[i]);
        Set4(s_Bloom, "uSize", 1.0f / (float)R.bw[i], 1.0f / (float)R.bh[i]);
        if(i == 0) Set4(s_Bloom, "uParams", 1.0f / (float)in.sw, 1.0f / (float)in.sh, 0.0f);
        else       Set4(s_Bloom, "uParams", 1.0f / (float)R.bw[i - 1], 1.0f / (float)R.bh[i - 1], 1.0f);
        BindTex(0, i ? R.down[i - 1] : in.scene);
        pass::DrawFullscreen();
    }
    GLuint low = R.down[NB - 1];
    for(int i = NB - 2; i >= 0; --i)
    {
        BeginPass(R.upF[i], R.bw[i], R.bh[i]);
        Set4(s_Bloom, "uSize", 1.0f / (float)R.bw[i], 1.0f / (float)R.bh[i]);
        Set4(s_Bloom, "uParams", 1.0f / (float)R.bw[i + 1], 1.0f / (float)R.bh[i + 1], 2.0f, 0.9f);
        BindTex(1, low); BindTex(0, R.down[i]);
        pass::DrawFullscreen();
        low = R.up[i];
    }
    return true;
}

} // namespace

bool PostNeedsDepth() { return g_Post.dof || g_Post.motion; }

void PostInit()
{
    shader::Define("DX_FXAA", g_Post.fxaa ? "1" : "0");
    shader::Define("DX_LENSDROPS", g_Post.lensDrops ? "1" : "0");
    shader::Define("DX_STREAKS", g_Post.streaks ? "1" : "0");
    shader::Define("DX_DOF", g_Post.dof ? "1" : "0");
    shader::Define("DX_MOTION", g_Post.motion ? "1" : "0");
    s_SegRays = gpuprof::Segment("berkas matahari"); s_SegBloom = gpuprof::Segment("pendar");
    s_SegFinal = gpuprof::Segment("pass akhir (FXAA, warna, hujan)");
}

void PostRun(const pass::Context& c, const PostIn& in)
{
    Ensure(c.contextSerial, in.sw, in.sh);
    gl.glDisable(GL_SCISSOR_TEST); gl.glDisable(GL_BLEND); gl.glDisable(GL_DEPTH_TEST); gl.glDisable(GL_CULL_FACE); gl.glDisable(GL_STENCIL_TEST);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    const float rays = RunRays(c, in);
    const bool bloom = RunBloom(c, in);
    gpuprof::Scope prof(s_SegFinal);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, in.fbo);
    gl.glViewport((GLint)in.view[0], (GLint)in.view[1], (GLsizei)in.view[2], (GLsizei)in.view[3]);
    if(!ProgUse(s_Final, c.contextSerial)) return;
    if(in.whole) pass::Discard(1);
    Set4(s_Final, "uView", in.view[0], in.view[1], 1.0f / in.view[2], 1.0f / in.view[3]);
    Set4(s_Final, "uTex", in.tex[0], in.tex[1], in.tex[2], in.tex[3]);
    Set4(s_Final, "uParams", bloom ? g_Post.bloom : 0.0f, rays, in.view[2] / in.view[3], g_Post.vignette);
    if(PostNeedsDepth())
    {
        const CamInfo& a = in.cam; const CamInfo& p = in.prev;
        Set4(s_Final, "uProj", a.n, a.fz, a.tx, a.ty);
        if(g_Post.motion)
        {
            Set4(s_Final, "uR", a.r, 0); Set4(s_Final, "uU", a.u, 0); Set4(s_Final, "uF", a.f, 0);
            Set4(s_Final, "uPC", p.pos[0] - a.pos[0], p.pos[1] - a.pos[1], p.pos[2] - a.pos[2], in.prevOk ? 1.0f : 0.0f);
            Set4(s_Final, "uPR", p.r[0] / p.tx, p.r[1] / p.tx, p.r[2] / p.tx); Set4(s_Final, "uPU", p.u[0] / p.ty, p.u[1] / p.ty, p.u[2] / p.ty);
            Set4(s_Final, "uPF", p.f, 0);
        }
        BindTex(3, in.depth);
    }
    BindTex(2, rays > 0.0f ? R.ray[1] : R.ray[0]); BindTex(1, bloom ? R.up[0] : R.down[0]); BindTex(0, in.scene);
    pass::DrawFullscreen();
}

} // namespace iris::dx
