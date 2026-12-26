// frame.cpp - lihat frame.h
#include "core/frame.h"
#include "core/pass.h"
#include "game/rq.h"
#include "platform/iris.h"
#include "platform/log.h"

namespace iris::frame {

namespace {

struct G { GameFn fn; void* user; };
struct R { RenderFn fn; void* user; };
G   s_G[game::events::COUNT][24];
int s_NG[game::events::COUNT];
R   s_R[RENDER_EVENT_COUNT][8];
int s_NR[RENDER_EVENT_COUNT];

void Dispatch(const game::events::Info& info, void*)
{
    // RenderQueue bisa dibuat ulang: pasang tabel lagi sebelum frame & scene
    if(info.event == game::events::PROCESS_BEFORE || info.event == game::events::SCENE_BEFORE) game::rq::EnsurePatched();
    int e = info.event;
    if(e < 0 || e >= game::events::COUNT) return;
    for(int i = 0; i < s_NG[e]; ++i) s_G[e][i].fn(info, s_G[e][i].user);
}

void Render(int e)
{
    for(int i = 0; i < s_NR[e]; ++i) s_R[e][i].fn(s_R[e][i].user);
}

void C_Select()     { pass::Sync(false); }
void C_BeforeSwap() { Render(BEFORE_SWAP); }
void C_AfterSwap()
{
    pass::FrameAdvance();
    pass::Sync(true);                        // konteks EGL bisa berganti di sekitar swap
    Render(AFTER_SWAP);
}
void C_Call(uint64_t fn, uint64_t user, uint32_t flags)
{
    pass::Run((pass::Fn)(uintptr_t)fn, (void*)(uintptr_t)user, (int)flags);
}

} // namespace

// pasangan (fn, user) yang sama tidak didaftar dua kali (Init modul boleh dipanggil ulang)
void On(int e, GameFn fn, void* user)
{
    if(!fn || e < 0 || e >= game::events::COUNT) return;
    for(int i = 0; i < s_NG[e]; ++i) if(s_G[e][i].fn == fn && s_G[e][i].user == user) return;
    if(s_NG[e] < IRIS_COUNTOF(s_G[0])) s_G[e][s_NG[e]++] = { fn, user };
}

void OnRender(int e, RenderFn fn, void* user)
{
    if(!fn || e < 0 || e >= RENDER_EVENT_COUNT) return;
    for(int i = 0; i < s_NR[e]; ++i) if(s_R[e][i].fn == fn && s_R[e][i].user == user) return;
    if(s_NR[e] < IRIS_COUNTOF(s_R[0])) s_R[e][s_NR[e]++] = { fn, user };
}

bool Init()
{
    game::rq::Handlers h = { C_Select, C_BeforeSwap, C_AfterSwap, C_Call };
    bool rq = game::rq::Init(h);
    bool ev = game::events::Install(Dispatch, nullptr);
    Log("[frame] event game %s, RenderQueue %s", ev ? "terpasang" : "GAGAL", rq ? "terpasang" : "GAGAL");
    return ev;
}

void ResetForTest()
{
    for(int i = 0; i < game::events::COUNT; ++i) s_NG[i] = 0;
    for(int i = 0; i < RENDER_EVENT_COUNT; ++i) s_NR[i] = 0;
}

void DispatchForTest(const game::events::Info& info) { Dispatch(info, nullptr); }
void RenderForTest(int e)
{
    if(e == AFTER_SWAP) C_AfterSwap();
    else C_BeforeSwap();
}

} // namespace iris::frame
