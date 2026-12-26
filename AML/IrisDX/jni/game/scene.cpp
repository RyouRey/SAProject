// scene.cpp - lihat scene.h
#include "game/scene.h"
#include "game/sym.h"
#include "platform/log.h"
#include <string.h>

namespace iris::game::scene {

namespace {
int32_t* s_nVis;  void** s_aVis;
int32_t* s_nLod;  void** s_aLod;
uint8_t* s_Sectors;               // CSector[120*120] { CPtrList buildings, dummies } (16 byte)
uint8_t* s_Repeat;                // CRepeatSector[16*16] { CPtrList vehicles, peds, objects } (24 byte)
int32_t* s_CurrArea;
bool     s_Done, s_Ok;

constexpr int kSetBits = 13;
void*    s_Set[1 << kSetBits];
uint16_t s_SetGen[1 << kSetBits];
uint16_t s_Gen;

// CPtrNode (arm64): item 0x00, next 0x08
void ScanList(void* head, int wantType, EntityFn fn, void* user)
{
    const int area = s_CurrArea ? (uint8_t)*s_CurrArea : -1;
    int guard = 0;
    for(const uint8_t* node = (const uint8_t*)head; node && guard < 20000; node = *(const uint8_t* const*)(node + 8), ++guard)
    {
        void* e = *(void* const*)node;
        if(!e || Type(e) != wantType || !HasRw(e) || !IsVisible(e) || LodChildren(e) != 0) continue;   // induk LOD: lewat daftar LOD
        if(area >= 0 && Area(e) != area && Area(e) != 13) continue;
        fn(e, user);
    }
}

int Clamp1000(const int32_t* n) { int v = n ? *n : 0; return v < 0 ? 0 : v > 1000 ? 1000 : v; }
} // namespace

bool Init()
{
    if(s_Done) return s_Ok;
    s_Done = true;
    Ref refs[] =
    {
        { "_ZN9CRenderer23ms_nNoOfVisibleEntitiesE", &s_nVis },
        { "_ZN9CRenderer21ms_aVisibleEntityPtrsE",   &s_aVis },
        { "_ZN9CRenderer19ms_nNoOfVisibleLodsE",     &s_nLod },
        { "_ZN9CRenderer18ms_aVisibleLodPtrsE",      &s_aLod },
        { "_ZN5CGame8currAreaE",                     &s_CurrArea },
        { "_ZN6CWorld11ms_aSectorsE",                &s_Sectors },
        { "_ZN6CWorld17ms_aRepeatSectorsE",          &s_Repeat },
    };
    Resolve("scene", refs, (int)(sizeof(refs) / sizeof(refs[0])));
    s_Ok = s_nVis && s_aVis && s_nLod && s_aLod;
    Log("[game] scene: daftar terlihat %s, sektor dunia %s", s_Ok ? "ada" : "TIDAK ada", HaveSectors() ? "ada" : "TIDAK ada");
    return s_Ok;
}

bool HaveSectors() { return s_Sectors && s_Repeat; }

int VisibleEntities(void* const** list) { *list = s_aVis; return s_aVis ? Clamp1000(s_nVis) : 0; }
int VisibleLods(void* const** list)     { *list = s_aLod; return s_aLod ? Clamp1000(s_nLod) : 0; }
int CurrArea() { return s_CurrArea ? *s_CurrArea : 0; }

void ScanSectors(float x0, float y0, float x1, float y1, int maxCells, bool buildings, bool objects, EntityFn fn, void* user)
{
    if(!(x0 <= x1) || !(y0 <= y1)) return;                           // NaN / kotak kosong
    float c[4] = { x0 / 50.0f + 60.0f, y0 / 50.0f + 60.0f, x1 / 50.0f + 60.0f, y1 / 50.0f + 60.0f };
    int s[4];
    for(int i = 0; i < 4; ++i) s[i] = c[i] < 0.0f ? 0 : c[i] > 119.0f ? 119 : (int)c[i];
    if(s[2] - s[0] > maxCells) s[2] = s[0] + maxCells;
    if(s[3] - s[1] > maxCells) s[3] = s[1] + maxCells;
    for(int sy = s[1]; sy <= s[3]; ++sy) for(int sx = s[0]; sx <= s[2]; ++sx)
    {
        if(buildings && s_Sectors) ScanList(*(void**)(s_Sectors + (size_t)(sx + sy * 120) * 16), 1, fn, user);
        if(objects && s_Repeat)    ScanList(*(void**)(s_Repeat + (size_t)((sx & 15) + (sy & 15) * 16) * 24 + 16), 4, fn, user);
    }
}

void SetBegin()
{
    if(++s_Gen == 0) { memset(s_SetGen, 0, sizeof(s_SetGen)); s_Gen = 1; }
}

bool SetInsert(void* p)
{
    uint32_t h = (uint32_t)(((uintptr_t)p >> 4) * 2654435761u) >> (32 - kSetBits);
    for(int n = 0; n < (1 << kSetBits); ++n, h = (h + 1) & ((1 << kSetBits) - 1))
    {
        if(s_SetGen[h] != s_Gen) { s_SetGen[h] = s_Gen; s_Set[h] = p; return true; }
        if(s_Set[h] == p) return false;
    }
    return false;
}

void ResetForTest()
{
    s_nVis = s_nLod = s_CurrArea = nullptr; s_aVis = s_aLod = nullptr; s_Sectors = s_Repeat = nullptr;
    s_Gen = 0; memset(s_SetGen, 0, sizeof(s_SetGen)); s_Done = s_Ok = false;
}

} // namespace iris::game::scene
