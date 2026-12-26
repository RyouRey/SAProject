// renderer.cpp - lihat renderer.h
#include "game/renderer.h"
#include "game/sym.h"
#include "platform/hook.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <string.h>

namespace iris::game::renderer {

namespace {
// ---- daftar entitas
int32_t* s_nVis;  void** s_aVis;
int32_t* s_nLod;  void** s_aLod;
uint8_t* s_Sectors;               // CSector[120*120] { CPtrList buildings, dummies } (16 byte)
uint8_t* s_Repeat;                // CRepeatSector[16*16] { CPtrList vehicles, peds, objects } (24 byte)
int32_t* s_CurrArea;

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
        if(area >= 0 && AreaOf(e) != area && AreaOf(e) != 13) continue;
        fn(e, user);
    }
}

int Clamp1000(const int32_t* n) { int v = n ? *n : 0; return v < 0 ? 0 : v > 1000 ? 1000 : v; }

// ---- menggambar ulang
void   (*s_RenderOne)(void*);
void   (*s_RSSet)(int, void*);
void   (*s_RSGet)(int, void*);
void   (*s_NoCull)(char*&);
uint8_t* s_CullVar;               // cullDisabled
int      s_CullPrev;
bool     s_Done, s_Ok;
// rwRENDERSTATE: 6 ztest, 8 zwrite, 10 src blend, 11 dst blend, 12 vertex alpha, 14 fog, 20 cull mode, 30 alpha ref
const int kStates[8] = { 6, 8, 10, 11, 12, 14, 20, 30 };

// ---- bagian game yang digantikan
bool s_Skip, s_SkipShadow, s_Defer, s_Pending, s_HaveWakes;
void (*O_Reflections)();
void (*O_CoronaRefl)();
void (*O_SunRefl)();
void (*O_CloudBottom)();
void (*O_ShadowBind)();
void (*O_ShadowResolve)(float);
void (*O_Wakes)();
void (*O_DoShadow)(void*, void*);
void H_Reflections() { if(!s_Skip) O_Reflections(); }
void H_CoronaRefl()  { if(!s_Skip) O_CoronaRefl(); }
void H_SunRefl()     { if(!s_Skip) O_SunRefl(); }
void H_CloudBottom() { if(!s_Skip) O_CloudBottom(); }
void H_ShadowBind()  { if(!s_Skip) O_ShadowBind(); }                 // Skip hanya berubah di antara frame: selalu sepasang
void H_ShadowResolve(float k) { if(!s_Skip) O_ShadowResolve(k); }
void H_Wakes()       { if(s_Defer) s_Pending = true; else O_Wakes(); }
void H_DoShadow(void* self, void* physical) { if(!s_SkipShadow) O_DoShadow(self, physical); }
} // namespace

bool Init()
{
    if(s_Done) return s_Ok;
    s_Done = true;
    const Ref refs[] =
    {
        { "_ZN9CRenderer23ms_nNoOfVisibleEntitiesE",    &s_nVis },
        { "_ZN9CRenderer21ms_aVisibleEntityPtrsE",      &s_aVis },
        { "_ZN9CRenderer19ms_nNoOfVisibleLodsE",        &s_nLod },
        { "_ZN9CRenderer18ms_aVisibleLodPtrsE",         &s_aLod },
        { "_ZN5CGame8currAreaE",                        &s_CurrArea },
        { "_ZN6CWorld11ms_aSectorsE",                   &s_Sectors },
        { "_ZN6CWorld17ms_aRepeatSectorsE",             &s_Repeat },
        { "_ZN9CRenderer16RenderOneNonRoadEP7CEntity",  &s_RenderOne },
        { "_Z16RwRenderStateSet13RwRenderStatePv",      &s_RSSet },
        { "_Z16RwRenderStateGet13RwRenderStatePv",      &s_RSGet },
        { "_Z24RQ_Command_rqDisableCullRPc",            &s_NoCull },
        { "cullDisabled",                               &s_CullVar },
    };
    const int miss = Resolve("renderer", refs, IRIS_COUNTOF(refs));
    s_Ok = s_nVis && s_aVis && s_nLod && s_aLod && s_RenderOne && s_RSSet && s_RSGet;
    Log("[game] renderer: daftar entitas & gambar ulang %s, sektor dunia %s, culling paksa mati %s (%d simbol tidak ada)", s_Ok ? "ada" : "TIDAK ada",
        s_Sectors && s_Repeat ? "ada" : "TIDAK ada", s_NoCull ? "ada" : "TIDAK ada", miss);
    return s_Ok;
}

bool HaveNoCull() { return s_NoCull != nullptr; }

int Visible(void* const** list)     { *list = s_aVis; return s_aVis ? Clamp1000(s_nVis) : 0; }
int VisibleLods(void* const** list) { *list = s_aLod; return s_aLod ? Clamp1000(s_nLod) : 0; }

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

void RenderEntity(void* e) { if(s_RenderOne && e) s_RenderOne(e); }

void CasterStatesSave(CasterStates* saved)
{
    for(int i = 0; i < 8; ++i) { saved->v[i] = nullptr; s_RSGet(kStates[i], &saved->v[i]); }
}

void CasterStatesApply()
{
    // ztest & zwrite on, vertex alpha on (alpha test daun/pagar), fog on, cull 1 = tanpa culling (+ ForceNoCull di
    // thread render), alpha ref 140
    s_RSSet(6, (void*)1); s_RSSet(8, (void*)1); s_RSSet(12, (void*)1); s_RSSet(14, (void*)1); s_RSSet(20, (void*)1);
    s_RSSet(30, (void*)140);
}

void CasterStatesRestore(const CasterStates& saved)
{
    for(int i = 0; i < 8; ++i) s_RSSet(kStates[i], saved.v[i]);
}

void ForceNoCull(bool on)
{
    if(!s_NoCull) return;
    int v;
    if(on) { s_CullPrev = s_CullVar ? (*s_CullVar ? 1 : 0) : 0; v = 1; }
    else v = s_CullPrev;
    char* q = (char*)&v;
    s_NoCull(q);
}

bool InstallReplaced()
{
    struct Item { const char* sym; const char* name; void* fn; void** orig; };
    const Item it[] =
    {
        { "_ZN8CMirrors17RenderReflectionsEv",       "CMirrors::RenderReflections",       (void*)H_Reflections,   (void**)&O_Reflections },
        { "_ZN8CCoronas17RenderReflectionsEv",       "CCoronas::RenderReflections",       (void*)H_CoronaRefl,    (void**)&O_CoronaRefl },
        { "_ZN8CCoronas19RenderSunReflectionEv",     "CCoronas::RenderSunReflection",     (void*)H_SunRefl,       (void**)&O_SunRefl },
        { "_ZN7CClouds22RenderBottomFromHeightEv",   "CClouds::RenderBottomFromHeight",   (void*)H_CloudBottom,   (void**)&O_CloudBottom },
        { "_Z26emu_BindShadowRenderTargetv",         "emu_BindShadowRenderTarget",        (void*)H_ShadowBind,    (void**)&O_ShadowBind },
        { "_Z23emu_ResolveShadowTargetf",            "emu_ResolveShadowTarget",           (void*)H_ShadowResolve, (void**)&O_ShadowResolve },
        { "_ZN22CRealTimeShadowManager17DoShadowThisFrameEP9CPhysical", "CRealTimeShadowManager::DoShadowThisFrame", (void*)H_DoShadow, (void**)&O_DoShadow },
    };
    int bad = 0;
    for(const Item& i : it)
    {
        // lewat tabel impor game (kode fungsinya tidak disentuh, mod lain tetap berantai); kalau slotnya tidak ada: sisipan biasa
        if(HookImport("renderer", i.sym, i.fn, i.orig)) continue;
        const uintptr_t a = Sym(i.sym);
        if(a && hook::Inline("renderer", i.name, a, i.fn, i.orig)) continue;
        ++bad; Log("[game] renderer: %s tidak bisa dilewati", i.name);
    }
    const uintptr_t w = Sym("_ZN11CWaterLevel15RenderBoatWakesEv");
    s_HaveWakes = w && s_Ok && hook::Inline("renderer", "CWaterLevel::RenderBoatWakes", w, (void*)H_Wakes, (void**)&O_Wakes);
    Log("[game] renderer: %d dari %d bagian yang digantikan bisa dilewati (peta pantulan mobil, pantulan corona & matahari, awan bawah, "
        "target & bayangan real-time), jejak perahu %s", IRIS_COUNTOF(it) - bad, IRIS_COUNTOF(it), s_HaveWakes ? "ditunda" : "tidak ditunda");
    return !bad && s_HaveWakes;
}

void SkipReplaced(bool on)        { s_Skip = on; }
void SkipRealtimeShadows(bool on) { s_SkipShadow = on; }
void DeferWakes(bool on)          { s_Defer = on && s_HaveWakes; if(on) s_Pending = false; }

void FlushWakes()
{
    s_Defer = false;
    if(!s_Pending) return;
    s_Pending = false;
    CasterStates st;
    CasterStatesSave(&st);
    // lapisan tembus pandang di atas dunia: uji kedalaman saja, campur alpha biasa, tanpa culling
    s_RSSet(6, (void*)1); s_RSSet(8, (void*)0); s_RSSet(10, (void*)5); s_RSSet(11, (void*)6); s_RSSet(12, (void*)1);
    s_RSSet(14, (void*)1); s_RSSet(20, (void*)1);
    O_Wakes();
    CasterStatesRestore(st);
}

} // namespace iris::game::renderer
