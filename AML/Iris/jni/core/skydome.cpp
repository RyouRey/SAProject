// skydome.cpp - lihat skydome.h
#include "core/skydome.h"
#include "core/pass.h"
#include "core/shader.h"
#include "core/timecyc.h"
#include "core/world.h"
#include "math/atmo.h"
#include "platform/gl.h"
#include "platform/log.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

namespace iris::skydome {

namespace {

constexpr int kUnits = 2, kUnitsFast = 12;      // satuan kerja per frame (~80 per peta); waktu dipercepat: lebih banyak
constexpr unsigned kJumpEvery = 120;            // lompatan dihitung sekaligus paling sering tiap 120 frame (jam yang diputar cepat dicicil)
constexpr int kBlendFrames = 4;                 // peta baru dicampur bertahap (tiap 4 frame), jadi senja berubah tanpa loncatan

// ---- game -> render: satu kotak surat (tanpa menunggu). s_State: 0 kosong (milik game), 1 penuh (milik render)
struct Mail { uint16_t px[atmo::NE][atmo::NA][4]; };                // half float, siap unggah
Mail     s_Mail;
int      s_State;
int      s_Resend;                              // render -> game: tekstur baru (konteks EGL baru), kirim ulang peta
unsigned s_Sent;                                // serial peta tampil terakhir yang dikirim
// thread game: peta yang tampil = campuran peta sebelumnya -> peta terbaru atmo selama satu masa hitung peta
atmo::Map s_Shown, s_From;
atmo::Mean s_Mean;                              // s_Shown + tutupan awan sekarang
float    s_CloudGain = 1.0f;
float    s_T, s_LenFrames;
unsigned s_SinceMap, s_SinceJump;
UBO      s_Now;                                 // thread game: isi blok terbaru (bobot berubah tiap frame)
UBO      s_Slot[8]; unsigned s_SlotIdx; UBO* s_Latest;

// render
struct Render { unsigned serial; GLuint tex, ubo; UBO cur; bool logged; };
Render   R;

unsigned s_Maps, s_Jumps, s_Uploads, s_Frames;
double   s_Cpu, s_CpuMax;
bool     s_Active, s_Dome;

// float -> half (nilai positif normal; < 6e-5 -> 0, > 65504 -> 65504)
uint16_t Half(float f)
{
    uint32_t u; memcpy(&u, &f, 4);
    if(!(f > 6.104e-5f)) return 0;
    if(f >= 65504.0f) return 0x7BFF;
    return (uint16_t)((u + 0x1000u - 0x38000000u) >> 13);
}

void Blend(float t)
{
    constexpr size_t n = offsetof(atmo::Map, in) / sizeof(float);       // px, warna, sumbu, dinding, rata-rata
    const float* a = (const float*)&s_From; const float* b = (const float*)&atmo::Current(); float* o = (float*)&s_Shown;
    for(size_t i = 0; i < n; ++i) o[i] = a[i] + (b[i] - a[i]) * t;
    ++s_Shown.serial;
}

double Now() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }

void WriteUBO(const UBO& u)
{
    GLint prev = 0; gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prev);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, R.ubo);
    gl.glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(UBO), &u);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prev);
    R.cur = u;
}

} // namespace

void Init()
{
    s_Active = true;
    s_State = 0; s_Sent = 0; s_Latest = nullptr; s_SlotIdx = 0;
    s_Maps = s_Jumps = s_Uploads = s_Frames = 0; s_Cpu = s_CpuMax = 0;
    memset(&s_Shown, 0, sizeof(s_Shown)); s_T = 1.0f; s_SinceMap = 0; s_SinceJump = kJumpEvery;
    memset(&s_Now, 0, sizeof(s_Now)); s_Now.wallC[3] = 1.0f;
    const double t = Now();
    atmo::Init();
    Log("[langit] atmosfer bola: tabel kolom udara %.1f ms; peta langit %dx%d (unit %d, blok CoreSky binding %d), %d satuan per frame",
        (Now() - t) * 1e3, atmo::NA, atmo::NE, MAP_UNIT, UBO_BINDING, kUnits);
    pass::AddSync(RenderSync);
    shader::SetBinding(shader::BLOCK_SKY, UBO_BINDING);
}

void SetDome(bool on) { s_Dome = on; }
bool DomeOn() { return s_Dome; }

const atmo::Map& Shown() { return s_Shown; }
const atmo::Mean& Average() { return s_Mean; }
void SetCloudGain(float g) { s_CloudGain = g; }
float CloudGain() { return s_CloudGain; }

void Update()
{
    if(!s_Active) return;
    const WorldState& w = world::Get();
    if(!(w.sky[3] > 0.0f)) return;                                   // WorldState belum ada
    if(w.surface[2] < 0.5f)                                          // interior: langit tidak dihitung ulang
    {
        atmo::In in;
        for(int c = 0; c < 3; ++c) { in.sunDir[c] = w.sunDir[c]; in.moonDir[c] = w.moonDir[c]; }
        in.moonLux = w.moonColor[3];
        in.haze = w.atmos[1]; in.visibility = w.atmos[3];
        in.mieG = w.fogRay[3]; in.mieAlbedo = w.fogMie[3]; in.groundAlbedo = w.groundIrr[3];
        const double t = Now();
        const bool far = atmo::NeedsJump(in), jump = far && (s_SinceJump >= kJumpEvery || !s_Shown.serial);
        atmo::Request(in);
        if(jump) { atmo::Restart(); ++s_Jumps; s_SinceJump = 0; }
        else ++s_SinceJump;
        ++s_SinceMap;
        if(atmo::Step(jump ? -1 : far ? 2 * kUnitsFast : atmo::Moved() > 0.6f ? kUnitsFast : kUnits))
        {
            ++s_Maps;
            if(jump || !s_Shown.serial) { s_T = 1.0f; Blend(1.0f); }
            else { s_From = s_Shown; s_T = 0.0f; s_LenFrames = s_SinceMap > 90 ? 90.0f : (float)s_SinceMap; }
            s_SinceMap = 0;
        }
        if(s_T < 1.0f && s_SinceMap % kBlendFrames == 0)
        {
            s_T += (float)kBlendFrames / s_LenFrames;
            if(s_T > 0.999f) s_T = 1.0f;
            Blend(s_T);
        }
        const double dt = Now() - t;
        s_Cpu += dt; if(!jump && dt > s_CpuMax) s_CpuMax = dt;
        ++s_Frames;
    }
    const atmo::Map& m = s_Shown;
    if(!m.serial) return;
    const float Eclear = world::Clear().skyLux;
    atmo::Average(m, w.atmos[0], Eclear, w.sky[0], s_Mean);
    s_Now.wallQ[3] = Eclear * w.sky[3];
    world::SetSkyColor(s_Mean.color);
    s_Now.p[2] = w.atmos[0]; s_Now.p[3] = m.fogIso;
    s_Now.p[0] = 1.0f; s_Now.p[1] = s_Dome ? timecyc::FogWeight() : 0.0f;
    for(int c = 0; c < 3; ++c) { s_Now.wallC[c] = s_Mean.wallC[c]; s_Now.wallL[c] = s_Mean.wallL[c]; s_Now.wallQ[c] = s_Mean.wallQ[c]; }
    s_Now.wallC[3] = m.axis[0]; s_Now.wallL[3] = m.axis[1];
    if(__atomic_exchange_n(&s_Resend, 0, __ATOMIC_ACQ_REL)) s_Sent = 0;
    if(m.serial != s_Sent && __atomic_load_n(&s_State, __ATOMIC_ACQUIRE) == 0)
    {
        const float* src = &m.px[0][0][0]; uint16_t* dst = &s_Mail.px[0][0][0];
        for(int i = 0; i < atmo::NE * atmo::NA * 4; ++i) dst[i] = Half(src[i]);
        s_Sent = m.serial;
        __atomic_store_n(&s_State, 1, __ATOMIC_RELEASE);
    }
    UBO* u = &s_Slot[s_SlotIdx++ & 7];
    *u = s_Now;
    __atomic_store_n(&s_Latest, u, __ATOMIC_RELEASE);
}

void RenderSync(bool newContext)
{
    if(!s_Active) return;
    const unsigned serial = pass::ContextSerial();
    if(!R.ubo || R.serial != serial || newContext)
    {
        const bool logged = R.logged;
        memset(&R, 0, sizeof(R)); R.serial = serial; R.logged = logged;
        // blok & tekstur harus punya isi sebelum draw pertama (Mali membuang draw tanpa UBO): langit merata 1/pi
        GLint prev = 0; gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prev);
        R.cur.wallC[3] = 1.0f;
        gl.glGenBuffers(1, &R.ubo);
        gl.glBindBuffer(GL_UNIFORM_BUFFER, R.ubo);
        gl.glBufferData(GL_UNIFORM_BUFFER, sizeof(UBO), &R.cur, GL_DYNAMIC_DRAW);
        gl.glBindBufferBase(GL_UNIFORM_BUFFER, UBO_BINDING, R.ubo);
        gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prev);
        GLint act = 0; gl.glGetIntegerv(GL_ACTIVE_TEXTURE, &act);
        gl.glActiveTexture(GL_TEXTURE0 + MAP_UNIT);
        gl.glGenTextures(1, &R.tex);
        gl.glBindTexture(GL_TEXTURE_2D, R.tex);
        gl.glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA16F, atmo::NA, atmo::NE);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);             // azimut melingkar
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        float row[atmo::NA][4];
        for(auto& p : row) { p[0] = p[1] = p[2] = 0.3183099f; p[3] = 1.0f; }
        for(int i = 0; i < atmo::NE; ++i) gl.glTexSubImage2D(GL_TEXTURE_2D, 0, 0, i, atmo::NA, 1, GL_RGBA, GL_FLOAT, row);
        __atomic_store_n(&s_Resend, 1, __ATOMIC_RELEASE);
        gl.glActiveTexture((GLenum)act);
        if(!R.logged) { R.logged = true; Log("[langit] peta langit siap untuk konteks #%u", serial); }
    }
    if(__atomic_load_n(&s_State, __ATOMIC_ACQUIRE) == 1)
    {
        GLint act = 0, unpack = 0; gl.glGetIntegerv(GL_ACTIVE_TEXTURE, &act);
        gl.glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpack);
        if(unpack) gl.glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
        gl.glActiveTexture(GL_TEXTURE0 + MAP_UNIT);
        gl.glBindTexture(GL_TEXTURE_2D, R.tex);
        gl.glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, atmo::NA, atmo::NE, GL_RGBA, GL_HALF_FLOAT, s_Mail.px);
        gl.glActiveTexture((GLenum)act);
        if(unpack) gl.glBindBuffer(GL_PIXEL_UNPACK_BUFFER, (GLuint)unpack);
        ++s_Uploads;
        __atomic_store_n(&s_State, 0, __ATOMIC_RELEASE);
    }
    UBO* u = __atomic_exchange_n(&s_Latest, (UBO*)nullptr, __ATOMIC_ACQ_REL);
    if(u && memcmp(u, &R.cur, sizeof(UBO)) != 0) WriteUBO(*u);
}

void LogSummary()
{
    if(!s_Active || !s_Frames) return;
    Log("[langit] peta langit: %u peta dihitung (%u sekaligus karena waktu/cuaca melompat), %u diunggah | CPU rata %.3f ms/frame, maks %.2f ms",
        s_Maps, s_Jumps, s_Uploads, s_Cpu * 1e3 / s_Frames, s_CpuMax * 1e3);
}

void GetTestInfo(TestInfo* o)
{
    o->tex = R.tex; o->ubo = R.ubo; o->uploads = s_Uploads; o->maps = s_Maps; o->jumps = s_Jumps; o->mirror = R.cur;
}

void ResetForTest()
{
    s_Active = s_Dome = false; s_CloudGain = 1.0f; memset(&R, 0, sizeof(R)); s_State = 0; s_Sent = 0; s_Latest = nullptr; s_Uploads = s_Maps = s_Jumps = 0;
    memset(&s_Shown, 0, sizeof(s_Shown)); s_T = 1.0f;
    atmo::Reset(); world::SetSkyColor(nullptr);
}

} // namespace iris::skydome
