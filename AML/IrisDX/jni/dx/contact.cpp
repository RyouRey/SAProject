// contact.cpp - lihat contact.h
#include "dx/contact.h"
#include "core/frame.h"
#include "core/pass.h"
#include "core/shader.h"
#include "dx/world.h"
#include "game/camera.h"
#include "game/entity.h"
#include "game/renderer.h"
#include "platform/gl.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <math.h>
#include <string.h>

namespace iris::dx {

namespace {

constexpr float kFar = 55.0f, kFarObject = 28.0f;          // m: lebih jauh dari ini gelapnya tidak terlihat
struct { unsigned serial; GLuint ubo; } R;
BoxUBO   s_Slots[8]; uint32_t s_SlotIdx;
bool     s_WasOn, s_Ready;
uint64_t s_Frames, s_Sum;

void Upload(const pass::Context& c, void* user)
{
    if(!R.ubo || R.serial != c.contextSerial) return;
    GLint prev = 0; gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prev);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, R.ubo);
    gl.glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(BoxUBO), user);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prev);
}

void Emit(BoxUBO& u, bool on)
{
    if(!on && !s_WasOn) return;
    pass::Emit(Upload, &u, pass::KEEP_STATE);
    s_WasOn = on;
}

// benda lepas (tong sampah, kotak, hidran, bangku ...): model yang punya data object.dat, bukan tiang / pohon / kaca. Per model: tetap
bool LooseObject(int mi)
{
    namespace E = game::entity;
    static uint8_t s_Class[20000];                                  // 0 belum dicek, 1 bukan, 2 ya
    if(mi < 0 || mi >= IRIS_COUNTOF(s_Class)) return false;
    if(!s_Class[mi]) s_Class[mi] = E::CollisionSpecial(mi) >= 0 && !E::IsLampPost(mi) && !E::IsAnyTree(mi) && !E::IsGlass(mi) ? 2 : 1;
    return s_Class[mi] == 2;
}

void OnScene(const game::events::Info& info, void*)
{
    if(info.sceneDepth != 1) return;
    namespace E = game::entity;
    BoxUBO& u = s_Slots[s_SlotIdx++ & 7];
    memset(&u, 0, sizeof(u));
    game::camera::View v;
    if(!info.sceneArg || !GetWorld().active || !game::camera::Read(&v) || !v.valid) { Emit(u, false); return; }
    light::ViewInfo vi;
    for(int i = 0; i < 3; ++i) { vi.pos[i] = (float)v.pos[i]; vi.right[i] = (float)v.sr[i]; vi.up[i] = (float)v.up[i]; vi.at[i] = (float)v.at[i]; }
    vi.tanX = v.vw[0]; vi.tanY = v.vw[1]; vi.nearZ = v.nearZ;

    // yang terdekat didahulukan
    void* const* list; const int n = game::renderer::Visible(&list);
    void* near[kMaxBoxes]; float dist[kMaxBoxes]; int k = 0;
    for(int i = 0; i < n; ++i)
    {
        void* e = list[i];
        if(!e) continue;
        const int t = game::renderer::Type(e);
        if((t != E::VEHICLE && t != E::PED && t != E::OBJECT) || !game::renderer::HasRw(e)) continue;
        float p[3]; game::renderer::Pos(e, p);
        const float d[3] = { p[0] - vi.pos[0], p[1] - vi.pos[1], p[2] - vi.pos[2] }, d2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
        if(d2 > (t == E::OBJECT ? kFarObject * kFarObject : kFar * kFar) || (k == kMaxBoxes && d2 >= dist[k - 1])) continue;
        if(t == E::OBJECT && !LooseObject(E::ModelIndex(e))) continue;
        int j = k < kMaxBoxes ? k++ : k - 1;
        for(; j > 0 && dist[j - 1] > d2; --j) { dist[j] = dist[j - 1]; near[j] = near[j - 1]; }
        dist[j] = d2; near[j] = e;
    }
    int m = 0;
    for(int i = 0; i < k; ++i)
    {
        const int type = game::renderer::Type(near[i]);
        const bool ped = type == E::PED;
        float A[9], P[3], mn[3], mx[3], h[3], c[3];
        if(!E::Transform(near[i], A, P)) continue;
        if(ped || !E::BoundBox(E::ModelIndex(near[i]), mn, mx))
        {
            if(!ped) continue;
            mn[0] = mn[1] = -0.30f; mx[0] = mx[1] = 0.30f; mn[2] = -1.0f; mx[2] = 0.85f;       // orang: pusatnya 1 m di atas telapak kaki
        }
        for(int q = 0; q < 3; ++q) h[q] = (mx[q] - mn[q]) * 0.5f;
        if(!(h[0] > 0.05f && h[1] > 0.05f && h[2] > 0.05f) || h[0] > 12.0f || h[1] > 25.0f || h[2] > 8.0f) continue;
        if(type == E::OBJECT && (h[0] > 3.0f || h[1] > 3.0f || h[2] > 2.5f)) continue;              // pagar & papan: sudah dari celah gelap
        for(int q = 0; q < 3; ++q)
        {
            c[q] = P[q] - vi.pos[q];
            for(int a = 0; a < 3; ++a) c[q] += A[a * 3 + q] * (mn[a] + mx[a]) * 0.5f;
        }
        const float range = ped ? 0.26f : type == E::OBJECT ? fminf(0.12f + 0.45f * fminf(h[0], h[1]), 0.8f) : fminf(0.30f + 0.35f * h[2] + 0.12f * h[0], 1.2f);
        const float rad = sqrtf(h[0] * h[0] + h[1] * h[1] + h[2] * h[2]) + 3.0f * range;
        int t[4];
        if(!light::Tiles(c, rad, vi, t)) continue;
        for(int q = 0; q < 3; ++q) { u.x[m][q] = A[q]; u.y[m][q] = A[3 + q]; u.z[m][q] = A[6 + q]; u.h[m][q] = h[q]; }
        u.x[m][3] = c[0]; u.y[m][3] = c[1]; u.z[m][3] = c[2]; u.h[m][3] = range;
        for(int y = t[1]; y <= t[3]; ++y) for(int x = t[0]; x <= t[2]; ++x) u.mask[y * light::kTilesX + x] |= 1u << m;
        ++m;
    }
    Emit(u, m > 0);
    ++s_Frames; s_Sum += (uint64_t)m;
}

} // namespace

void ContactSync(bool newContext)
{
    const unsigned serial = pass::ContextSerial();
    if(R.ubo && R.serial == serial && !newContext) return;
    static const BoxUBO zero = {};
    R.serial = serial;
    GLint prev = 0; gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prev);
    gl.glGenBuffers(1, &R.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, R.ubo);
    gl.glBufferData(GL_UNIFORM_BUFFER, sizeof(BoxUBO), &zero, GL_DYNAMIC_DRAW);
    gl.glBindBufferBase(GL_UNIFORM_BUFFER, BOXES_BINDING, R.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prev);
}

bool ContactInit()
{
    s_Ready = false;
    if(!game::renderer::Init() || !game::camera::Init()) return false;
    pass::AddSync(ContactSync);
    shader::SetBinding(shader::BLOCK_BOXES, BOXES_BINDING);
    frame::On(game::events::SCENE_BEFORE, OnScene);
    return s_Ready = true;
}

void ContactLogSummary()
{
    if(s_Ready && s_Frames) Log("[tempelan] rata-rata %.1f kendaraan, orang & benda lepas per frame", (double)s_Sum / (double)s_Frames);
}

} // namespace iris::dx
