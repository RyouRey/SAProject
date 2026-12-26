// sky.cpp - lihat sky.h
#include "dx/sky.h"
#include "core/gpuprof.h"
#include "dx/gpu.h"
#include "dx/noise.h"
#include "platform/iris.h"
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

namespace iris::dx {

namespace {

constexpr int kCols = 32, kColW = 66, kMapH = 512;       // satu peta = 32 lajur 64 piksel + tepi kiri-kanan

// ---- derau (thread latar -> thread render)
uint8_t* s_Shape; uint8_t* s_Noise; uint8_t* s_Waves;
int      s_Ready;                                        // 1 = ketiganya jadi
bool     s_Started;

void* MakeAll(void*)
{
    s_Shape = (uint8_t*)malloc((size_t)kShapeN * kShapeN * kShapeN * 2);
    s_Noise = (uint8_t*)malloc((size_t)kNoiseN * kNoiseN * 4);
    s_Waves = (uint8_t*)malloc((size_t)kWaveN * kWaveN * 4);
    if(!s_Shape || !s_Noise || !s_Waves) return nullptr;
    MakeShape(s_Shape); MakeNoise(s_Noise); MakeWaves(s_Waves);
    __atomic_store_n(&s_Ready, 1, __ATOMIC_RELEASE);
    return nullptr;
}

struct Render
{
    unsigned serial;
    GLuint   shape, noise, waves;
    GLuint   clouds, cloudFbo;
    int      oldMap, newMap, workMap;    // dua peta jadi & peta yang sedang digambar
    int      col;                        // lajur berikutnya
    int      done;                       // peta selesai (0 = belum ada awan)
    GLuint   ripple, rippleFbo;
    bool     rippleOn, cloudFail;
};
Render R;
Prog s_Cloud = { "cloud", 0, 0, 0, false, {}, 0 }, s_Sky = { "sky", 0, 0, 0, false, {}, 0 }, s_Ripple = { "ripple", 0, 0, 0, false, {}, 0 };
int  s_Prof = -1;
uint64_t s_Cols, s_Ripples;

GLuint Upload2D(const uint8_t* px, int n)
{
    GLuint t = 0; int lv = 1;
    while((n >> lv) > 0) ++lv;
    gl.glGenTextures(1, &t);
    gl.glBindTexture(GL_TEXTURE_2D, t);
    gl.glTexStorage2D(GL_TEXTURE_2D, lv, GL_RGBA8, n, n);
    if(px) gl.glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, n, n, GL_RGBA, GL_UNSIGNED_BYTE, px);
    gl.glGenerateMipmap(GL_TEXTURE_2D);
    TexParams(GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_REPEAT, GL_REPEAT);
    return t;
}

bool Ensure(unsigned serial)
{
    if(R.serial != serial) { memset(&R, 0, sizeof(R)); R.serial = serial; R.oldMap = 0; R.newMap = 1; R.workMap = 2; }
    if(R.shape) return true;
    if(!__atomic_load_n(&s_Ready, __ATOMIC_ACQUIRE)) return false;
    gl.glActiveTexture(GL_TEXTURE0);
    GLint pbo = 0; gl.glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &pbo);
    if(pbo) gl.glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    GLint al = 4; gl.glGetIntegerv(GL_UNPACK_ALIGNMENT, &al);
    gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gl.glGenTextures(1, &R.shape);
    gl.glBindTexture(GL_TEXTURE_3D, R.shape);
    gl.glTexStorage3D(GL_TEXTURE_3D, 1, GL_RG8, kShapeN, kShapeN, kShapeN);
    gl.glTexSubImage3D(GL_TEXTURE_3D, 0, 0, 0, 0, kShapeN, kShapeN, kShapeN, GL_RG, GL_UNSIGNED_BYTE, s_Shape);
    TexParams(GL_TEXTURE_3D, GL_LINEAR, GL_LINEAR, GL_REPEAT, GL_REPEAT);
    gl.glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_REPEAT);
    gl.glBindTexture(GL_TEXTURE_3D, 0);
    R.noise = Upload2D(s_Noise, kNoiseN);
    R.waves = Upload2D(s_Waves, kWaveN);
    // riak: netral (128 = datar) sampai hujan pertama
    uint8_t* flat = (uint8_t*)malloc(256 * 256 * 4);
    if(flat) memset(flat, 128, 256 * 256 * 4);
    R.ripple = Upload2D(flat, 256);
    free(flat);
    R.rippleFbo = MakeFbo(R.ripple);
    // peta awan
    gl.glGenTextures(1, &R.clouds);
    gl.glBindTexture(GL_TEXTURE_2D_ARRAY, R.clouds);
    gl.glTexStorage3D(GL_TEXTURE_2D_ARRAY, 1, GL_RGBA8, kColW, kMapH, kCols * 3);
    TexParams(GL_TEXTURE_2D_ARRAY, GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
    gl.glGenFramebuffers(1, &R.cloudFbo);
    gl.glPixelStorei(GL_UNPACK_ALIGNMENT, al);
    if(pbo) gl.glBindBuffer(GL_PIXEL_UNPACK_BUFFER, (GLuint)pbo);
    Log("[langit] derau & peta awan siap (3 x %d lajur %dx%d, konteks #%u)", kCols, kColW, kMapH, serial);
    return true;
}

} // namespace

void SkyInit()
{
    if(s_Started) return;
    s_Started = true;
    s_Prof = gpuprof::Segment("awan & riak hujan");
    pthread_t t;
    if(pthread_create(&t, nullptr, MakeAll, nullptr) == 0) pthread_detach(t);
    else MakeAll(nullptr);
}

void SkyPrepare(const pass::Context& c, bool rain)
{
    if(!Ensure(c.contextSerial)) return;
    gpuprof::Scope prof(s_Prof);
    gl.glDisable(GL_SCISSOR_TEST); gl.glDisable(GL_BLEND); gl.glDisable(GL_DEPTH_TEST); gl.glDisable(GL_CULL_FACE);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    if(!R.cloudFail && ProgUse(s_Cloud, c.contextSerial))
    {
        BindTex(0, R.shape, GL_TEXTURE_3D);
        gl.glBindFramebuffer(GL_FRAMEBUFFER, R.cloudFbo);
        const GLenum b = GL_COLOR_ATTACHMENT0;
        // peta pertama dikejar 8 lajur per frame, sesudahnya satu lajur per frame
        for(int k = R.done ? 1 : 8; k > 0; --k)
        {
            gl.glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, R.clouds, 0, R.workMap * kCols + R.col);
            if(!s_Cols)
            {
                gl.glDrawBuffers(1, &b);
                if(!FboOk()) { R.cloudFail = true; Log("[langit] peta awan ditolak driver -> langit tanpa awan"); break; }
            }
            pass::Discard(1);
            gl.glViewport(0, 0, kColW, kMapH);
            Set4(s_Cloud, "uSize", (float)R.col, 1.0f / (float)kMapH);
            pass::DrawFullscreen();
            ++s_Cols;
            if(++R.col < kCols) continue;
            R.col = 0; ++R.done;
            const int t = R.oldMap; R.oldMap = R.newMap; R.newMap = R.workMap; R.workMap = t;
            if(R.done == 1) R.oldMap = R.newMap;           // peta pertama: belum ada pembanding
            if(R.done == 2) for(int m = 0; m < 3; ++m) if(m != R.oldMap && m != R.newMap) R.workMap = m;
            break;
        }
    }
    if(rain && ProgUse(s_Ripple, c.contextSerial))
    {
        BeginPass(R.rippleFbo, 256, 256);
        pass::DrawFullscreen();
        BindTex(0, R.ripple);
        gl.glGenerateMipmap(GL_TEXTURE_2D);
        ++s_Ripples;
    }
}

void SkyBind(Prog& p)
{
    BindTex(8, R.clouds, GL_TEXTURE_2D_ARRAY);
    BindTex(10, R.noise);
    // campuran dua peta jadi mengikuti lajur peta berikutnya: awan bergerak halus tanpa lompatan
    Set4(p, "uCloudMix", (float)R.col / (float)kCols, R.done > 0 ? 1.0f : 0.0f, (float)(R.oldMap * kCols), (float)(R.newMap * kCols));
}

void SkyDraw(const pass::Context& c, const float view[4], const float r[3], const float u[3], const float f[3], float tx, float ty)
{
    if(!ProgUse(s_Sky, c.contextSerial)) return;
    SkyBind(s_Sky);
    Set4(s_Sky, "uSize", 1.0f / view[2], 1.0f / view[3], view[0], view[1]);
    Set4(s_Sky, "uR", r, tx); Set4(s_Sky, "uU", u, ty); Set4(s_Sky, "uF", f, 0.0f);
    pass::DrawFullscreen();
}

unsigned SkyWaves()   { return R.waves; }
unsigned SkyRipples() { return R.ripple; }

void SkyLogSummary()
{
    Log("[langit] %d peta awan jadi, %llu lajur, %llu gambar riak hujan", R.done, (unsigned long long)s_Cols, (unsigned long long)s_Ripples);
}

} // namespace iris::dx
