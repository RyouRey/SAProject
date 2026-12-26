// traffic.cpp - lihat traffic.h. FindTrafficLightType: 1 = utara-selatan (LightForCars1), 2 = barat-timur (Cars2).
#include "game/traffic.h"
#include "game/entity.h"
#include "game/sym.h"
#include "platform/hook.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <math.h>
#include <string.h>

namespace iris::game::traffic {

namespace {
uint8_t (*s_Cars1)() = nullptr;
uint8_t (*s_Cars2)() = nullptr;
uint8_t (*s_Peds)() = nullptr;
int     (*s_Type)(const void*) = nullptr;

struct CVec { float x, y, z; };
void (*O_Display)(void*) = nullptr;
bool (*O_StoreStatic)(uint64_t, uint8_t, void*, CVec*, float, float, float, float, int16_t, uint8_t, uint8_t, uint8_t, float,
                      float, float, bool, float) = nullptr;
bool (*s_SkipGround)() = nullptr;
const void* s_Cur = nullptr;

void H_Display(void* e)
{
    const void* prev = s_Cur;
    s_Cur = e;
    O_Display(e);
    s_Cur = prev;
}

bool GroundAllowed() { return !(s_Cur && s_SkipGround && s_SkipGround()); }

bool H_StoreStatic(uint64_t id, uint8_t type, void* tex, CVec* pos, float fx, float fy, float sx, float sy, int16_t inten,
                   uint8_t r, uint8_t g, uint8_t b, float z, float scale, float dist, bool tmp, float up)
{
    if(!GroundAllowed()) return false;
    return O_StoreStatic(id, type, tex, pos, fx, fy, sx, sy, inten, r, g, b, z, scale, dist, tmp, up);
}
}

bool Init()
{
    const Ref refs[] =
    {
        { "_ZN14CTrafficLights20LightForCars1_VisualEv",      &s_Cars1 },
        { "_ZN14CTrafficLights20LightForCars2_VisualEv",      &s_Cars2 },
        { "_ZN14CTrafficLights12LightForPedsEv",              &s_Peds },
        { "_ZN14CTrafficLights20FindTrafficLightTypeEP7CEntity", &s_Type },
    };
    int miss = Resolve("traffic", refs, IRIS_COUNTOF(refs));
    return miss == 0;
}

int CarLight(const void* e)
{
    if(!e || !s_Type || !s_Cars1 || !s_Cars2) return -1;
    return s_Type(e) == 1 ? s_Cars1() : s_Cars2();           // sama dengan DisplayActualLight
}

int PedLight() { return s_Peds ? s_Peds() : -1; }

bool InstallDisplayHooks(bool (*skipGround)())
{
    s_SkipGround = skipGround;
    uintptr_t dal = Sym("_ZN14CTrafficLights18DisplayActualLightEP7CEntity");
    uintptr_t sss = Sym("_ZN8CShadows17StoreStaticShadowEyhP9RwTextureP7CVectorffffshhhfffbf");
    bool ok = dal && hook::Inline("lalu lintas", "CTrafficLights::DisplayActualLight", dal, (void*)H_Display, (void**)&O_Display);
    bool ground = ok && sss && hook::Inline("lalu lintas", "CShadows::StoreStaticShadow", sss, (void*)H_StoreStatic, (void**)&O_StoreStatic);
    Log("[game] lampu lalu lintas: DisplayActualLight %s, genangan tekstur %s", ok ? "terpasang" : "GAGAL",
        ground ? "bisa dilewati" : "TETAP (hook gagal)");
    return ok;
}

const void* CurrentEntity() { return s_Cur; }

int Heads(const void* e, int state, Head* out, int max)
{
    int mi = entity::ModelIndex(e);
    float R[9], P[3];
    if(mi < 0 || !entity::Transform(e, R, P)) return 0;
    float fwd[2] = { R[3], R[4] };
    float fl = sqrtf(fwd[0] * fwd[0] + fwd[1] * fwd[1]);
    if(!(fl > 1e-3f)) return 0;
    fwd[0] /= fl; fwd[1] /= fl;
    int n = 0, num = entity::Num2dEffects(mi);
    for(int i = 0; i < num && n < max; ++i)
    {
        const uint8_t* fx = entity::Effect2d(mi, i);
        if(!fx || fx[0x0C] != 0) continue;
        int col = fx[0x10] > 200 ? (fx[0x11] > 100 ? AMBER : RED) : GREEN;
        if(col != state) continue;
        float lp[3]; memcpy(lp, fx, 12);
        Head& h = out[n++];
        for(int c = 0; c < 3; ++c) h.pos[c] = R[c] * lp[0] + R[3 + c] * lp[1] + R[6 + c] * lp[2] + P[c];
        float sg = lp[1] > 0.0f ? 1.0f : -1.0f;
        h.dir[0] = fwd[0] * sg; h.dir[1] = fwd[1] * sg; h.dir[2] = 0.0f;
    }
    return n;
}

void TestDisplay(const void* e, void (*body)()) { const void* p = s_Cur; s_Cur = e; if(body) body(); s_Cur = p; }
bool TestGroundAllowed() { return GroundAllowed(); }
void ResetForTest() { s_SkipGround = nullptr; s_Cur = nullptr; }

} // namespace iris::game::traffic
