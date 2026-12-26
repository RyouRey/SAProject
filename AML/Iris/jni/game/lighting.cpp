// lighting.cpp - lihat lighting.h
#include "game/lighting.h"
#include "game/entity.h"
#include "game/sym.h"
#include "platform/hook.h"
#include "platform/log.h"

namespace iris::game::lighting {

namespace {

typedef bool (*SetupFn)(void*);
typedef void (*RemoveFn)(void*, bool);

Sink         s_Sink;
const float* s_DN;
SetupFn      O_Setup[3];
RemoveFn     O_Remove[3];

template<int K> bool H_Setup(void* e)
{
    bool r = O_Setup[K](e);
    if(s_Sink.setup) s_Sink.setup(e);
    return r;
}
template<int K> void H_Remove(void* e, bool b)
{
    if(s_Sink.remove) s_Sink.remove(e);
    O_Remove[K](e, b);
}

struct Pair { const char* setup; const char* remove; const char* hs; const char* hr; void* fs; void* fr; };
const Pair kPairs[3] =
{
    { "_ZN4CPed13SetupLightingEv",     "_ZN4CPed14RemoveLightingEb",     "CPed::SetupLighting",     "CPed::RemoveLighting",
      (void*)&H_Setup<0>, (void*)&H_Remove<0> },
    { "_ZN8CVehicle13SetupLightingEv", "_ZN8CVehicle14RemoveLightingEb", "CVehicle::SetupLighting", "CVehicle::RemoveLighting",
      (void*)&H_Setup<1>, (void*)&H_Remove<1> },
    { "_ZN7CObject13SetupLightingEv",  "_ZN7CObject14RemoveLightingEb",  "CObject::SetupLighting",  "CObject::RemoveLighting",
      (void*)&H_Setup<2>, (void*)&H_Remove<2> },
};
bool s_Ok[3];

} // namespace

bool Install(const Sink& s)
{
    s_Sink = s;
    const Ref refs[] = { { "_ZN25CCustomBuildingDNPipeline17m_fDNBalanceParamE", &s_DN } };
    Resolve("cahaya entitas", refs, 1);
    int ok = 0;
    for(int k = 0; k < 3; ++k)
    {
        const uintptr_t a = Sym(kPairs[k].setup), b = Sym(kPairs[k].remove);
        s_Ok[k] = a && b && hook::Inline("cahaya entitas", kPairs[k].hs, a, kPairs[k].fs, (void**)&O_Setup[k]) &&
                  hook::Inline("cahaya entitas", kPairs[k].hr, b, kPairs[k].fr, (void**)&O_Remove[k]);
        ok += s_Ok[k];
    }
    Log("[game] cahaya entitas: SetupLighting ped %s, kendaraan %s, objek %s; offset cahaya tabrakan %d, keseimbangan siang/malam %s",
        s_Ok[0] ? "ya" : "TIDAK", s_Ok[1] ? "ya" : "TIDAK", s_Ok[2] ? "ya" : "TIDAK", entity::LightingOffset(), s_DN ? "ada" : "TIDAK ada");
    return ok > 0;
}

float DayNightBalance() { return s_DN ? *s_DN : -1.0f; }

float SkyOpenness(const void* e)
{
    const float L = entity::LightingFromCollision(e);
    const float dn = DayNightBalance();
    if(!(L >= 0.0f) || !(dn >= 0.0f) || dn > 0.5f) return -1.0f;
    const float v = 2.0f * L;                       // 0.5 x nibble/15 (siang dominan)
    return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

void* HookFnForTest(int kind, bool setup) { return kind >= 0 && kind < 3 ? (setup ? kPairs[kind].fs : kPairs[kind].fr) : nullptr; }

void ResetForTest()
{
    s_Sink = Sink{ nullptr, nullptr };
    s_DN = nullptr;
    for(int k = 0; k < 3; ++k) { O_Setup[k] = nullptr; O_Remove[k] = nullptr; s_Ok[k] = false; }
}

} // namespace iris::game::lighting
