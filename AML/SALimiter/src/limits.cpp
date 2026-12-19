// Kategori 4 - Limit Adjuster (tahap 1: pantau saja)
#include "salimiter.h"
#include <stdlib.h>

// ---- Pool: ukuran dibaca langsung dari game ----
struct GamePool { void* objects; uint8_t* flags; int size; int firstFree; }; // CPool 64-bit

struct PoolItem { const char* name; const char* sym; int original; GamePool** var; Peak peak; Usage last; };
static PoolItem s_pools[] = {
    {"Ped",              "_ZN6CPools11ms_pPedPoolE",              140},
    {"Kendaraan",        "_ZN6CPools15ms_pVehiclePoolE",          110},
    {"Objek",            "_ZN6CPools14ms_pObjectPoolE",           350},
    {"Bangunan",         "_ZN6CPools16ms_pBuildingPoolE",       14000},
    {"Dummy",            "_ZN6CPools13ms_pDummyPoolE",           3500},
    {"ColModel",         "_ZN6CPools16ms_pColModelPoolE",       10150},
    {"TXD",              "_ZN9CTxdStore11ms_pTxdPoolE",          5000},
    {"COL file",         "_ZN9CColStore11ms_pColPoolE",           255},
    {"IPL biner",        "_ZN9CIplStore8ms_pPoolE",               256},
    {"PtrNode single",   "_ZN6CPools25ms_pPtrNodeSingleLinkPoolE", 75000},
    {"PtrNode double",   "_ZN6CPools25ms_pPtrNodeDoubleLinkPoolE", 6000},
    {"EntryInfoNode",    "_ZN6CPools21ms_pEntryInfoNodePoolE",    500},
    {"Task",             "_ZN6CPools12ms_pTaskPoolE",             500},
    {"Event",            "_ZN6CPools13ms_pEventPoolE",            200},
    {"PedIntelligence",  "_ZN6CPools23ms_pPedIntelligencePoolE",  140},
    {"TaskAllocator",    "_ZN6CPools21ms_pTaskAllocatorPoolE",     16},
    {"PointRoute",       "_ZN6CPools18ms_pPointRoutePoolE",        64},
    {"PatrolRoute",      "_ZN6CPools19ms_pPatrolRoutePoolE",       32},
    {"NodeRoute",        "_ZN6CPools17ms_pNodeRoutePoolE",         64},
    {"PedAttractor",     "_ZN6CPools20ms_pPedAttractorPoolE",      64},
};

static bool ReadPool(GamePool* p, Usage& out) {
    static uint8_t buf[4096];
    GamePool a, b;
    if (!p || !SafeRead(&a, p, sizeof a) || !a.flags || a.size <= 0 || a.size > 2000000) return false;
    int used = 0;
    for (int i = 0; i < a.size; ) {
        int c = a.size - i < (int)sizeof buf ? a.size - i : (int)sizeof buf;
        if (!SafeRead(buf, a.flags + i, (size_t)c)) return false;
        for (int j = 0; j < c; j++) used += !(buf[j] & 0x80); // bit 7 = slot kosong
        i += c;
    }
    if (!SafeRead(&b, p, sizeof b) || b.flags != a.flags || b.size != a.size) return false;
    out = {used, a.size};
    return true;
}

// ---- Array statis: kapasitas dari ukuran simbolnya ----
struct CountItem { const char* name; const char* sym; int limit; volatile int* var; Peak peak; };
static CountItem s_counts[] = {
    {"Entity terlihat",  "_ZN9CRenderer23ms_nNoOfVisibleEntitiesE",   1000},
    {"LOD terlihat",     "_ZN9CRenderer19ms_nNoOfVisibleLodsE",       1000},
    {"SuperLOD",         "_ZN9CRenderer24ms_nNoOfVisibleSuperLodsE",    50},
    {"Entity tersembunyi","_ZN9CRenderer25ms_nNoOfInVisibleEntitiesE", 150},
    {"Corona",           "_ZN8CCoronas10NumCoronasE",                   64},
};

// ---- Penyimpan model: simbol lokal, jadi hanya dipakai bila susunan game cocok ----
struct StoreItem { const char* name; uintptr_t off; int limit; Peak peak; };
static StoreItem s_stores[] = {
    {"Model atomic",     0xA06668, 14000},
    {"Model rusak",      0xAFC7F0,    70},
    {"Model waktu",      0xAFDE30,   169},
    {"Model senjata",    0xB01360,    51},
    {"Model clump",      0xB024F0,    92},
    {"Model kendaraan",  0xB041B8,   212},
    {"Model ped",        0xB5CB80,   278},
};
static bool s_storesOk;

static void** s_modelPtrs;
static const int kModelIds = 20000;
static Peak s_modelPeak;

static int Percent(int used, int limit) { return limit > 0 ? (int)((int64_t)used * 100 / limit) : 0; }

void ReportUsage(const char* name, Usage u, Peak& p) {
    if (u.used > p.used) p.used = u.used;
    if (u.used >= u.limit && !p.full) {
        p.full = p.warned = true;
        Log("!! PENUH: %s %d/%d", name, u.used, u.limit);
    } else if (!p.warned && Percent(u.used, u.limit) >= g_cfg.warnPercent) {
        p.warned = true;
        Log("!  Hampir penuh: %s %d/%d (%d%%)", name, u.used, u.limit, Percent(u.used, u.limit));
    }
}

void LimitsInit() {
    int missing = 0;
    for (auto& i : s_pools)  if (!(i.var = (GamePool**)GameSym(i.sym)))    { missing++; Log("Simbol hilang: %s", i.sym); }
    for (auto& i : s_counts) if (!(i.var = (volatile int*)GameSym(i.sym))) { missing++; Log("Simbol hilang: %s", i.sym); }
    s_modelPtrs = (void**)GameSym("_ZN10CModelInfo16ms_modelInfoPtrsE");
    s_storesOk  = GameLayoutOk();
    Log("Simbol limit: %d hilang | susunan libGTASA.so: %s", missing,
        s_storesOk ? "cocok dengan 2.10 yang dianalisis" : "BERBEDA (penyimpan model dilewati)");
}

void LimitsTick() { // sering, karena penghitung render di-nol-kan tiap frame
    for (auto& i : s_counts)
        if (i.var) { int v = *i.var; if (v > 0 && v < 100000) ReportUsage(i.name, {v, i.limit}, i.peak); }
}

void LimitsSecond() {
    for (auto& i : s_pools) {
        Usage u;
        if (!i.var || !ReadPool(*(GamePool* volatile*)i.var, u)) continue;
        if (u.limit != i.last.limit && u.limit != i.original)
            Log("%s: limit sekarang %d (asli %d), sudah diubah mod lain", i.name, u.limit, i.original);
        i.last = u;
        ReportUsage(i.name, u, i.peak);
    }
    if (s_storesOk)
        for (auto& i : s_stores) {
            int v = *(volatile int*)(GameBase() + i.off);
            // penyimpan model memang diisi pas; hanya catat puncaknya
            if (v > i.peak.used && v < 1000000) i.peak.used = v;
        }
}

static void Row(const char* name, int now, int peak, int limit) {
    int pc = Percent(peak, limit);
    Log("    %-20s %6d / %-6d puncak %6d (%3d%%)%s", name, now, limit, peak, pc,
        pc >= 100 ? "  <== PENUH" : pc >= g_cfg.warnPercent ? "  <== hampir penuh" : "");
}

void LimitsTable() {
    Log("[4] LIMIT POOL (dipakai / limit)");
    for (auto& i : s_pools) if (i.last.limit) Row(i.name, i.last.used, i.peak.used, i.last.limit);
    Log("[4] LIMIT ARRAY RENDER (per frame)");
    for (auto& i : s_counts) if (i.var) Row(i.name, *i.var, i.peak.used, i.limit);
    Log("[4] LIMIT MODEL");
    if (s_modelPtrs) {
        int n = 0;
        for (int k = 0; k < kModelIds; k++) n += s_modelPtrs[k] != nullptr;
        if (n > s_modelPeak.used) s_modelPeak.used = n;
        Row("Model ID", n, s_modelPeak.used, kModelIds);
    }
    if (s_storesOk)
        for (auto& i : s_stores) Row(i.name, *(volatile int*)(GameBase() + i.off), i.peak.used, i.limit);
}
