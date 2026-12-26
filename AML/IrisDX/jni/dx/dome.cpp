// dome.cpp - lihat dome.h
#include "dx/dome.h"
#include "core/pass.h"
#include "dx/gpu.h"
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

namespace iris::dx {

namespace {

constexpr int kUnits = 2, kUnitsFast = 12;      // satuan kerja per frame (~80 per peta); waktu dipercepat: lebih banyak
constexpr unsigned kJumpEvery = 120;            // lompatan dihitung sekaligus paling sering tiap 120 frame
constexpr int kBlendFrames = 4;                 // peta baru dicampur bertahap tiap 4 frame

// thread game -> render: satu kotak surat. 0 kosong (milik game), 1 penuh (milik render)
uint16_t  s_Mail[atmo::NE][atmo::NA][4];
int       s_Full, s_Resend;
unsigned  s_Sent;
atmo::Map  s_Shown, s_From;                     // yang tampil = campuran peta sebelumnya -> peta terbaru
atmo::Mean s_Mean;
float     s_T = 1.0f, s_Len = 1.0f;
unsigned  s_SinceMap, s_SinceJump = kJumpEvery;
unsigned  s_Maps, s_Jumps, s_Uploads, s_Frames;
double    s_Cpu, s_CpuMax;

struct Render { unsigned serial; GLuint tex; } R;

uint16_t Half(float f)                          // float positif -> half (< 6e-5 -> 0, > 65504 -> 65504)
{
    uint32_t u; memcpy(&u, &f, 4);
    if(!(f > 6.104e-5f)) return 0;
    if(f >= 65504.0f) return 0x7BFF;
    return (uint16_t)((u + 0x1000u - 0x38000000u) >> 13);
}

void Blend(float t)
{
    constexpr size_t n = offsetof(atmo::Map, in) / sizeof(float);
    const float* a = (const float*)&s_From; const float* b = (const float*)&atmo::Current(); float* o = (float*)&s_Shown;
    for(size_t i = 0; i < n; ++i) o[i] = a[i] + (b[i] - a[i]) * t;
    ++s_Shown.serial;
}

// isi peta untuk shader (sky.glsl): mata melihat langit sedikit lebih biru & terang dari alat ukur; a = kedekatan ke cakrawala
void Look(const float* p, int row, float o[4])
{
    const float u = (float)row / (float)(atmo::NE - 1), v = u * u, l = p[0] * 0.2126f + p[1] * 0.7152f + p[2] * 0.0722f;
    for(int c = 0; c < 3; ++c) { const float x = (l + (p[c] - l) * 1.20f) * 1.42f; o[c] = x > 0.0f ? x : 0.0f; }
    o[3] = expf(-5.0f * v * (2.0f - v));
}

double Now() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }

} // namespace

void DomeInit()
{
    atmo::Init();
    s_Shown.serial = 0; s_Sent = 0; s_Full = 0; s_T = 1.0f; s_SinceMap = 0; s_SinceJump = kJumpEvery;
    pass::AddSync(DomeSync);
}

const atmo::Mean* DomeMean() { return s_Shown.serial ? &s_Mean : nullptr; }
const float*      DomeAxis() { return s_Shown.axis; }

float DomeGlare(const float d[3])
{
    if(!s_Shown.serial) return 1.0f;
    float s = 0.0f;
    static const float up[3] = { 0.05f, 0.20f, 0.45f };
    for(float z : up)
    {
        const float l = d[0] * d[0] + d[1] * d[1], k = l > 1e-6f ? sqrtf((1.0f - z * z) / l) : 0.0f, v[3] = { d[0] * k, d[1] * k, z };
        float c[3]; atmo::Sample(s_Shown, v, c);
        s += c[0] * 0.2126f + c[1] * 0.7152f + c[2] * 0.0722f;
    }
    return s * (3.14159265f / 3.0f);
}

void DomeUpdate(const atmo::In& in, float cover, float clearLux, float skyLux, const float tint[3])
{
    const double t0 = Now();
    const bool far = atmo::NeedsJump(in), jump = far && (s_SinceJump >= kJumpEvery || !s_Shown.serial);
    atmo::Request(in);
    if(jump) { atmo::Restart(); ++s_Jumps; s_SinceJump = 0; } else ++s_SinceJump;
    ++s_SinceMap;
    if(atmo::Step(jump ? -1 : far ? 2 * kUnitsFast : atmo::Moved() > 0.6f ? kUnitsFast : kUnits))
    {
        ++s_Maps;
        if(jump || !s_Shown.serial) { s_T = 1.0f; Blend(1.0f); }
        else { s_From = s_Shown; s_T = 0.0f; s_Len = s_SinceMap > 90 ? 90.0f : (float)s_SinceMap; }
        s_SinceMap = 0;
    }
    if(s_T < 1.0f && s_SinceMap % kBlendFrames == 0)
    {
        s_T += (float)kBlendFrames / s_Len;
        if(s_T > 0.999f) s_T = 1.0f;
        Blend(s_T);
    }
    const double dt = Now() - t0;
    s_Cpu += dt; if(!jump && dt > s_CpuMax) s_CpuMax = dt;
    ++s_Frames;
    if(!s_Shown.serial) return;
    atmo::Average(s_Shown, cover, clearLux, skyLux, s_Mean);
    if(__atomic_exchange_n(&s_Resend, 0, __ATOMIC_ACQ_REL)) s_Sent = 0;
    if(s_Shown.serial != s_Sent && __atomic_load_n(&s_Full, __ATOMIC_ACQUIRE) == 0)
    {
        for(int i = 0; i < atmo::NE; ++i) for(int j = 0; j < atmo::NA; ++j)
        {
            float o[4]; Look(s_Shown.px[i][j], i, o);
            for(int c = 0; c < 4; ++c) s_Mail[i][j][c] = Half(c < 3 ? o[c] * tint[c] : o[c]);
        }
        s_Sent = s_Shown.serial;
        __atomic_store_n(&s_Full, 1, __ATOMIC_RELEASE);
    }
}

void DomeSync(bool newContext)
{
    const unsigned serial = pass::ContextSerial();
    const bool fresh = !R.tex || R.serial != serial || newContext, mail = __atomic_load_n(&s_Full, __ATOMIC_ACQUIRE) == 1;
    if(!fresh && !mail) return;                                      // jalur cepat (tiap rqSelectShader)
    GLint act = 0, unpack = 0;
    gl.glGetIntegerv(GL_ACTIVE_TEXTURE, &act);
    gl.glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpack);
    if(unpack) gl.glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    gl.glActiveTexture(GL_TEXTURE0 + DOME_UNIT);
    if(fresh)
    {
        R.serial = serial;
        R.tex = MakeTex(GL_RGBA16F, atmo::NA, atmo::NE, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);              // azimut melingkar
        float row[atmo::NA][4];
        const float even[3] = { 0.3183099f, 0.3183099f, 0.3183099f };                 // langit merata sampai peta pertama
        for(int i = 0; i < atmo::NE; ++i)
        {
            for(auto& p : row) Look(even, i, p);
            gl.glTexSubImage2D(GL_TEXTURE_2D, 0, 0, i, atmo::NA, 1, GL_RGBA, GL_FLOAT, row);
        }
        __atomic_store_n(&s_Resend, 1, __ATOMIC_RELEASE);
        Log("[langit] peta langit %dx%d siap untuk konteks #%u", atmo::NA, atmo::NE, serial);
    }
    if(mail)
    {
        gl.glBindTexture(GL_TEXTURE_2D, R.tex);
        gl.glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, atmo::NA, atmo::NE, GL_RGBA, GL_HALF_FLOAT, s_Mail);
        ++s_Uploads;
        __atomic_store_n(&s_Full, 0, __ATOMIC_RELEASE);
    }
    gl.glActiveTexture((GLenum)act);
    if(unpack) gl.glBindBuffer(GL_PIXEL_UNPACK_BUFFER, (GLuint)unpack);
}

void DomeLogSummary()
{
    if(!s_Frames) return;
    Log("[langit] %u peta langit dihitung (%u sekaligus karena waktu/cuaca melompat), %u diunggah | CPU rata-rata %.3f ms/frame, maks %.2f ms",
        s_Maps, s_Jumps, s_Uploads, s_Cpu * 1e3 / s_Frames, s_CpuMax * 1e3);
}

} // namespace iris::dx
