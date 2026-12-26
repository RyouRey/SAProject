// searchlight.cpp - lihat searchlight.h
#include "game/searchlight.h"
#include "game/entity.h"
#include "game/state.h"
#include "game/sym.h"
#include "platform/hook.h"
#include "platform/log.h"
#include "platform/mem.h"
#include <string.h>

namespace iris::game::searchlight {

namespace {
struct CVec { float x, y, z; };
uint8_t*  s_Heli;
uint32_t* s_NumHeli;
uint8_t*  s_Script;
int32_t   s_Kept[12];
int       s_NKept;
uint32_t  s_KeptFrame = 0xFFFFFFFFu;
void (*O_Cone)(int32_t, CVec, CVec, float, float, uint8_t, uint8_t, CVec*, CVec*, CVec*, bool, float, float, float, float);

bool GroundAllowed(int32_t id)
{
    if(s_KeptFrame != game::FrameCounter()) return true;
    for(int i = 0; i < s_NKept; ++i) if(s_Kept[i] == id) return false;
    return true;
}

void H_Cone(int32_t id, CVec pos, CVec tgt, float radius, float bright, uint8_t clip, uint8_t ground, CVec* ec, CVec* ef,
            CVec* es, bool fromScript, float topR, float nx, float ny, float nz)
{
    if(ground && !GroundAllowed(id)) ground = 0;
    O_Cone(id, pos, tgt, radius, bright, clip, ground, ec, ef, es, fromScript, topR, nx, ny, nz);
}
} // namespace

bool Install()
{
    s_Heli = (uint8_t*)Sym("_ZN5CHeli16HeliSearchLightsE");
    s_NumHeli = (uint32_t*)Sym("_ZN5CHeli20NumberOfSearchLightsE");
    s_Script = (uint8_t*)Sym("_ZN11CTheScripts22ScriptSearchLightArrayE");
    uintptr_t cone = Sym("_ZN5CHeli15SearchLightConeEi7CVectorS0_ffhhPS0_S1_S1_bffff");
    bool ok = ((s_Heli && s_NumHeli) || s_Script) && cone &&
              hook::Inline("sorot", "CHeli::SearchLightCone", cone, (void*)H_Cone, (void**)&O_Cone);
    Log("[game] lampu sorot besar: heli %s, skrip %s, genangan tekstur %s", s_Heli && s_NumHeli ? "ada" : "TIDAK",
        s_Script ? "ada" : "TIDAK", ok ? "bisa dilewati" : "TIDAK (hook gagal)");
    if(!ok) s_Heli = nullptr, s_NumHeli = nullptr, s_Script = nullptr;
    return ok;
}

bool Any()
{
    if(s_NumHeli && s_Heli && *s_NumHeli > 0) return true;
    if(s_Script) for(int i = 0; i < 8; ++i) if(s_Script[i * 0x98]) return true;
    return false;
}

int Gather(Light* out, int max)
{
    int n = 0;
    uint32_t nh = s_NumHeli ? *s_NumHeli : 0;
    if(nh > 4) nh = 4;
    for(uint32_t i = 0; s_Heli && i < nh && n < max; ++i)
    {
        const uint8_t* e = s_Heli + i * 0x4C;
        Light& l = out[n];
        memset(&l, 0, sizeof(l));
        memcpy(l.src, e, 12); memcpy(l.tgt, e + 0x0C, 12); memcpy(&l.radius100, e + 0x18, 4); memcpy(&l.bright, e + 0x1C, 4);
        memcpy(&l.id, e + 0x20, 4);
        l.heli = true;
        if(l.bright > 0.0f) ++n;
    }
    for(int i = 0; s_Script && i < 8 && n < max; ++i)
    {
        const uint8_t* e = s_Script + i * 0x98;
        if(!e[0]) continue;
        Light& l = out[n];
        memset(&l, 0, sizeof(l));
        memcpy(l.src, e + 0x08, 12); memcpy(l.tgt, e + 0x14, 12); memcpy(&l.radius100, e + 0x20, 4); memcpy(&l.srcRadius, e + 0x24, 4);
        const void* srcEnt = *(void* const*)(e + 0x48);
        const void* bulb = *(void* const*)(e + 0x68);
        const void* housing = *(void* const*)(e + 0x60);
        const void* ent = srcEnt ? srcEnt : bulb;
        if(ent)                                   // sumber lokal terhadap entitas (seperti RenderAllSearchLights)
        {
            float R[9], P[3];
            if(entity::Transform(ent, R, P))
            {
                float w[3];
                for(int c = 0; c < 3; ++c) w[c] = R[c] * l.src[0] + R[3 + c] * l.src[1] + R[6 + c] * l.src[2] + P[c];
                memcpy(l.src, w, 12);
            }
        }
        l.id = 534 + i; l.bright = 1.0f; l.ignore = bulb ? bulb : housing;
        ++n;
    }
    return n;
}

void KeepGroundOff(const int32_t* ids, int n)
{
    s_NKept = n < 12 ? n : 12;
    memcpy(s_Kept, ids, sizeof(int32_t) * (size_t)s_NKept);
    s_KeptFrame = game::FrameCounter();
}

bool TestConeGround(int32_t id) { return GroundAllowed(id); }
void ResetForTest() { s_Heli = nullptr; s_NumHeli = nullptr; s_Script = nullptr; s_NKept = 0; s_KeptFrame = 0xFFFFFFFFu; }

} // namespace iris::game::searchlight
