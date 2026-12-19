// Kategori 4 - limit FLA tahap A: referensi, oklusi, cull zone, object.dat, bayangan, env map, cache tabrakan.
// Tidak ada yang mengubah format save.
#include "limitadjustment.h"
#include <stdlib.h>
#include <string.h>

static uintptr_t s_base;

static uint32_t CmpW(int rn, int n) { return 0x7100001Fu | (uint32_t)n << 10 | (uint32_t)rn << 5; }
static uint32_t CmpX(int rn, int n) { return 0xF100001Fu | (uint32_t)n << 10 | (uint32_t)rn << 5; }
static uint32_t CmpXHi(int rn, int n) { return 0xF140001Fu | (uint32_t)(n >> 12) << 10 | (uint32_t)rn << 5; } // n kelipatan 4096
static uint32_t TstXBit(int rn, int bit) { return 0xF240001Fu | (uint32_t)((64 - bit) & 63) << 16 | (uint32_t)rn << 5; }
static int Scale(int v, int num, int den) { return (int)((int64_t)v * num / den); }

// Pasang semua patch angka + pindahkan array; kalau pemindahan gagal, angka dikembalikan.
static uint8_t* Move(const char* name, uint32_t slot, uint32_t old, size_t bytes, const Word* w, int n) {
    uint8_t* mem = (uint8_t*)calloc(1, bytes);
    void* prev;
    if (!mem || !PatchWords(s_base, name, w, n)) return nullptr;
    if (HookSlot(name, slot, old, mem, &prev)) return mem;
    for (int i = 0; i < n; i++) { Word b = {w[i].off, w[i].value, w[i].expect}; PatchWords(s_base, name, &b, 1); }
    return nullptr;
}

// ---- Referensi antar-entity. Simpul 16 byte, next di +0 ----
static uint8_t* s_refMem;
static void (*s_refInit)();
static void RefInit_Hook() {
    s_refInit();
    uint8_t** empty = (uint8_t**)GameSym("_ZN11CReferences10pEmptyListE");
    int extra = g_cfg.referenceLimit - 3000;
    if (!empty || (!s_refMem && !(s_refMem = (uint8_t*)calloc((size_t)extra, 16)))) return;
    for (int i = 0; i < extra; i++) {
        uint8_t* n = s_refMem + i * 16;
        *(uint8_t**)n = *empty; *(void**)(n + 8) = nullptr;
        *empty = n;
    }
}

// ---- Cache segitiga tabrakan (CLinkList) ----
static uint8_t* s_colMem;
static void (*s_colInit)();
static void ColInit_Hook() {
    s_colInit();
    ListGrow("_ZN10CCollision16ms_colModelCacheE", 8, &s_colMem, g_cfg.collisionLinks - 50);
}

// ---- Pool env map kendaraan ----
static int (*s_envCreate)();
static int EnvCreate_Hook() {
    int r = s_envCreate();
    const struct { const char* sym; int stride, original; } p[] = {
        {"_ZN24CCustomCarEnvMapPipeline24m_gEnvMapPipeMatDataPoolE",  16, 4096},
        {"_ZN24CCustomCarEnvMapPipeline24m_gEnvMapPipeAtmDataPoolE",  12, 1024},
        {"_ZN24CCustomCarEnvMapPipeline25m_gSpecMapPipeMatDataPoolE", 16, 4096},
    };
    if (r & 1)
        for (auto& i : p) {
            void** v = (void**)GameSym(i.sym);
            if (v && !PoolGrow(*v, i.stride, i.original, Scale(i.original, g_cfg.envMapLimit, 4096)))
                Log("LEWATI pool %s", i.sym);
        }
    return r;
}

// ---- Bayangan ----
static const int kBunch = 112; // CPolyBunch, next di +0x58
static uint8_t *s_static, *s_perm, *s_bunchMem;
static int s_staticN = 48, s_permN = 48;
static void (*s_shadowInit)();
static void (*s_shadowTidy)();
static void ShadowInit_Hook() { // versi asli hanya membersihkan 48 yang pertama
    if (s_static) memset(s_static, 0, (size_t)s_staticN * 80);
    if (s_perm)   memset(s_perm, 0, (size_t)s_permN * 64);
    s_shadowInit();
    uint8_t** empty = (uint8_t**)GameSym("_ZN8CShadows15pEmptyBunchListE");
    int extra = Scale(360, g_cfg.shadowLimit, 48) - 360;
    if (!empty || (!s_bunchMem && !(s_bunchMem = (uint8_t*)calloc((size_t)extra, kBunch)))) return;
    for (int i = 0; i < extra; i++) {
        uint8_t* n = s_bunchMem + i * kBunch;
        *(uint8_t**)(n + 0x58) = *empty;
        *empty = n;
    }
}
static void ShadowTidy_Hook() {
    for (int i = 48; s_perm && i < s_permN; i++) s_perm[i * 64 + 0x3A] = 0;
    s_shadowTidy();
}

static bool ApplyShadows() {
    int n = g_cfg.shadowLimit;
    if (n <= 48) return false;
    const Word stored[] = {
        {0x6DDC3C, 0xF100BD3F, CmpX(9, n - 1)},  {0x6DDC5C, 0xF100BD3F, CmpX(9, n - 1)},
        {0x6DDC7C, 0xF100BD3F, CmpX(9, n - 1)},  {0x6DDC9C, 0xF100BD3F, CmpX(9, n - 1)},
        {0x6DDCBC, 0xF100BD3F, CmpX(9, n - 1)},  {0x6DDCE8, 0xF100BD3F, CmpX(9, n - 1)},
        {0x6DDD74, 0xF100BD3F, CmpX(9, n - 1)},  {0x6DE328, 0x7100BD5F, CmpW(10, n - 1)},
        {0x6DE37C, 0x7100BD5F, CmpW(10, n - 1)}, {0x6DE738, 0xF100BD5F, CmpX(10, n - 1)},
        {0x6DEA5C, 0xF100BD3F, CmpX(9, n - 1)},  {0x6E2480, 0x7100BD3F, CmpW(9, n - 1)},
        {0x6E24A4, 0x7100BD3F, CmpW(9, n - 1)},
    };
    if (Move("bayangan sesaat", 0x84D7F8, 0xCEB228, (size_t)n * 64, stored, 13))
        LimitsSetCount("_ZN8CShadows25ShadowsStoredToBeRenderedE", n);

    const Word fixed[] = {
        {0x6DD798, 0xF100BD1F, CmpX(8, n - 1)},  {0x6DD7C4, 0x7100BD7F, CmpW(11, n - 1)},
        {0x6DD7D4, 0x7100C17F, CmpW(11, n)},     {0x6E024C, 0xF100C25F, CmpX(18, n)},
        {0x6E0260, 0xF100C29F, CmpX(20, n)},     {0x6E1BB4, 0xF100C11F, CmpX(8, n)},
    };
    if ((s_static = Move("bayangan statis", 0x8511F8, 0xCF5BA8, (size_t)n * 80, fixed, 6))) s_staticN = n;

    int bit = 6; // jumlah permanen harus pangkat dua karena bentuk loop aslinya
    while ((2 << bit) <= n) bit++;
    const int p = 1 << bit;
    if (p <= n) {
        const Word perm[] = {
            {0x6DD5DC, 0xF100BD5F, CmpX(10, p - 1)}, {0x6DD638, 0xF100C15F, CmpX(10, p)},
            {0x6DD644, 0x7100C13F, CmpW(9, p)},      {0x6E1E44, 0xF13002DF, CmpXHi(22, p * 64)},
            {0x6E1F0C, 0xF100C11F, CmpX(8, p)},      {0x6E1FDC, 0xF100C11F, CmpX(8, p)},
            {0x6E2024, 0xF100C2DF, CmpX(22, p)},
            {0x6E2048, 0xF130E91F, TstXBit(8, bit + 6)}, {0x6E204C, 0x54FFFF41, 0x54FFFF40}, // b.ne -> b.eq
            {0x6E20CC, 0xF130011F, CmpXHi(8, p * 64)}, {0x6E2198, 0xF100C27F, CmpX(19, p)},
        };
        if ((s_perm = Move("bayangan permanen", 0x851FD8, 0xCF6AB0, (size_t)p * 64, perm, 11))) {
            s_permN = p;
            HookSlot("TidyUpShadows", 0x848408, 0x6E2528, (void*)ShadowTidy_Hook, (void**)&s_shadowTidy);
        }
    }
    HookSlot("CShadows::Init", 0x83EFC0, 0x6DD170, (void*)ShadowInit_Hook, (void**)&s_shadowInit);
    Log("Bayangan: 48 -> %d (permanen %d, poligon 360 -> %d)", n, s_permN, Scale(360, n, 48));
    return true;
}

static bool ApplyOccluders() {
    bool any = false;
    int n = g_cfg.occluderLimit, in = Scale(40, n, 1000), act = g_cfg.activeOccluders;
    if (n > 1000) {
        const Word a[] = {{0x6D31C8, 0x710F9D9F, CmpW(12, n - 1)}}, b[] = {{0x6D3140, 0x71009D9F, CmpW(12, in - 1)}};
        if (Move("occluder", 0x84E8A0, 0xCE3EE8, (size_t)n * 18, a, 1)) {
            LimitsSetCount("_ZN10COcclusion17NumOccludersOnMapE", n); any = true;
        }
        if (Move("occluder interior", 0x8503C8, 0xCE853C, (size_t)in * 18, b, 1))
            LimitsSetCount("_ZN10COcclusion25NumInteriorOccludersOnMapE", in);
        Log("Occluder: 1000 -> %d (interior 40 -> %d)", n, in);
    }
    if (act > 28) {
        const Word w[] = {{0x6D3300, 0x71006D1F, CmpW(8, act - 1)}, {0x6D3318, 0x71006D1F, CmpW(8, act - 1)},
                          {0x6D354C, 0x71006D1F, CmpW(8, act - 1)}};
        if (Move("occluder aktif", 0x84BB20, 0xCE8810, (size_t)act * 172, w, 3)) {
            LimitsSetCount("_ZN10COcclusion18NumActiveOccludersE", act); any = true;
            Log("Occluder aktif: 28 -> %d", act);
        }
    }
    return any;
}

static bool ApplyCullZones() { // game tidak memeriksa batasnya sama sekali
    int n = g_cfg.cullZoneLimit, t = Scale(40, n, 1300), m = Scale(72, n, 1300);
    if (n <= 1300) return false;
    if (Move("cull zone", 0x84D120, 0xD21976, (size_t)n * 18, nullptr, 0)) LimitsSetCount("_ZN10CCullZones17NumAttributeZonesE", n);
    if (Move("cull zone terowongan", 0x84A460, 0xD274DE, (size_t)t * 18, nullptr, 0)) LimitsSetCount("_ZN10CCullZones23NumTunnelAttributeZonesE", t);
    if (Move("cull zone cermin", 0x851278, 0xD277B0, (size_t)m * 24, nullptr, 0)) LimitsSetCount("_ZN10CCullZones23NumMirrorAttributeZonesE", m);
    Log("Cull zone: 1300 -> %d (terowongan %d, cermin %d)", n, t, m);
    return true;
}

bool WorldApply(uintptr_t base) {
    s_base = base;
    bool any = ApplyShadows();
    any |= ApplyOccluders();
    any |= ApplyCullZones();
    if (g_cfg.objectInfoLimit > 160 && // juga tidak diperiksa batasnya
        Move("object.dat", 0x84C988, 0xC32F18, (size_t)g_cfg.objectInfoLimit * 88, nullptr, 0)) {
        any = true; Log("Data object.dat: 160 -> %d", g_cfg.objectInfoLimit);
    }
    if (g_cfg.referenceLimit > 3000 && HookSlot("CReferences::Init", 0x8457F0, 0x4F3B04, (void*)RefInit_Hook, (void**)&s_refInit)) {
        any = true; Log("Referensi entity: 3000 -> %d", g_cfg.referenceLimit);
    }
    if (g_cfg.collisionLinks > 50 && HookSlot("CCollision::Init", 0x8433E8, 0x39C2C0, (void*)ColInit_Hook, (void**)&s_colInit)) {
        any = true; Log("Cache tabrakan: 50 -> %d", g_cfg.collisionLinks);
    }
    if (g_cfg.envMapLimit > 4096 && HookSlot("env map", 0x849618, 0x38D88C, (void*)EnvCreate_Hook, (void**)&s_envCreate)) {
        any = true; Log("Env map kendaraan: 4096 -> %d", g_cfg.envMapLimit);
    }
    return any;
}
