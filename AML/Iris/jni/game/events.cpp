// events.cpp - lihat events.h
#include "game/events.h"
#include "game/sym.h"
#include "platform/hook.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <sys/syscall.h>
#include <unistd.h>

namespace iris::game::events {

namespace {

Handler s_H = nullptr;
void*   s_User = nullptr;
int     s_GameTid = 0;
int     s_Depth = 0;
bool    s_SceneArg = false;

int Tid() { return (int)syscall(SYS_gettid); }

void Fire(int e)
{
    if(!s_H) return;
    Info i = { e, s_Depth, s_SceneArg };
    s_H(i, s_User);
}

int  (*O_Init)(const char*) = nullptr;
void (*O_Process)() = nullptr;
void (*O_Scene)(bool) = nullptr;
void (*O_Opaque)() = nullptr;
void (*O_Water)() = nullptr;
void (*O_Post)() = nullptr;
void (*O_Hud)() = nullptr;

int H_Init(const char* dat)
{
    Fire(GAME_INIT_BEFORE);
    int r = O_Init ? O_Init(dat) : 0;
    Fire(GAME_INIT_AFTER);
    return r;
}

void H_Process()
{
    NoteGameThread();
    Fire(PROCESS_BEFORE);
    if(O_Process) O_Process();
    Fire(PROCESS_AFTER);
}

void H_Scene(bool b)
{
    NoteGameThread();
    if(++s_Depth == 1) s_SceneArg = b;
    Fire(SCENE_BEFORE);
    if(O_Scene) O_Scene(b);
    Fire(SCENE_AFTER);
    --s_Depth;
}

void H_Opaque() { if(O_Opaque) O_Opaque(); Fire(OPAQUE_AFTER); }
void H_Water()  { Fire(WATER_BEFORE); if(O_Water) O_Water(); Fire(WATER_AFTER); }
void H_Post()   { NoteGameThread(); Fire(POST_BEFORE); if(O_Post) O_Post(); Fire(POST_AFTER); }
void H_Hud()    { NoteGameThread(); Fire(HUD_BEFORE); if(O_Hud) O_Hud(); Fire(HUD_AFTER); }

struct H { const char* sym; const char* name; void* fn; void** orig; };
const H kHooks[] =
{
    { "_ZN5CGame10InitialiseEPKc",                  "CGame::Initialise",                   (void*)H_Init,    (void**)&O_Init },
    { "_ZN5CGame7ProcessEv",                        "CGame::Process",                      (void*)H_Process, (void**)&O_Process },
    { "_Z11RenderSceneb",                           "RenderScene",                         (void*)H_Scene,   (void**)&O_Scene },
    { "_ZN9CRenderer24RenderEverythingBarRoadsEv",  "CRenderer::RenderEverythingBarRoads", (void*)H_Opaque,  (void**)&O_Opaque },
    { "_ZN11CWaterLevel11RenderWaterEv",            "CWaterLevel::RenderWater",            (void*)H_Water,   (void**)&O_Water },
    { "_ZN12CPostEffects12MobileRenderEv",          "CPostEffects::MobileRender",          (void*)H_Post,    (void**)&O_Post },
    { "_Z13Render2dStuffv",                         "Render2dStuff",                       (void*)H_Hud,     (void**)&O_Hud },
};

} // namespace

const char* Name(int e)
{
    static const char* const k[COUNT] =
    {
        "init-sebelum", "init-sesudah", "proses-sebelum", "proses-sesudah", "scene-sebelum", "scene-sesudah",
        "padat-sesudah", "air-sebelum", "air-sesudah", "post-sebelum",
        "post-sesudah", "hud-sebelum", "hud-sesudah",
    };
    return (e >= 0 && e < COUNT) ? k[e] : "?";
}

void NoteGameThread() { __atomic_store_n(&s_GameTid, Tid(), __ATOMIC_RELAXED); }
bool IsGameThread()
{
    int t = __atomic_load_n(&s_GameTid, __ATOMIC_RELAXED);
    return t && t == Tid();
}

bool Install(Handler h, void* user)
{
    s_H = h;
    s_User = user;
    int ok = 0;
    bool process = false;
    for(const H& k : kHooks)
    {
        uintptr_t a = game::Sym(k.sym);
        bool r = a && hook::Inline("events", k.name, a, k.fn, k.orig);
        if(!r) Log("[game] events: hook %s GAGAL", k.name);
        ok += r;
        if(k.orig == (void**)&O_Process) process = r;
    }
    Log("[game] events: %d dari %d titik waktu terpasang", ok, IRIS_COUNTOF(kHooks));
    return process;
}

void TestCall(int e, bool b)
{
    switch(e)
    {
        case GAME_INIT_BEFORE: H_Init(""); break;
        case PROCESS_BEFORE:   H_Process(); break;
        case SCENE_BEFORE:     H_Scene(b); break;
        case OPAQUE_AFTER:     H_Opaque(); break;
        case WATER_BEFORE:     H_Water(); break;
        case POST_BEFORE:      H_Post(); break;
        case HUD_BEFORE:       H_Hud(); break;
        default: break;
    }
}

} // namespace iris::game::events
