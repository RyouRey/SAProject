// Kategori 4 - Limit Adjuster (pemantau; pengubahnya di expand.cpp)
#include "limitadjustment.h"
#include <stdlib.h>
#include <string.h>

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
    {"Pintu (enex)",     "_ZN17CEntryExitManager17mp_poolEntryExitsE",  455},
    {"Stunt jump",       "_ZN17CStuntJumpManager17mp_poolStuntJumpsE",  256},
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
struct CountItem { const char* name; const char* sym; int limit; bool half; volatile int* var; Peak peak; };
static int CountNow(const CountItem& i) { return i.half ? *(volatile uint16_t*)i.var : *i.var; }
static CountItem s_counts[] = {
    {"Entity terlihat",  "_ZN9CRenderer23ms_nNoOfVisibleEntitiesE",   1000},
    {"LOD terlihat",     "_ZN9CRenderer19ms_nNoOfVisibleLodsE",       1000},
    {"SuperLOD",         "_ZN9CRenderer24ms_nNoOfVisibleSuperLodsE",    50},
    {"Entity tersembunyi","_ZN9CRenderer25ms_nNoOfInVisibleEntitiesE", 150},
    {"Corona",           "_ZN8CCoronas10NumCoronasE",                   64},
    {"Bayangan",         "_ZN8CShadows25ShadowsStoredToBeRenderedE",       48},
    {"Occluder aktif",   "_ZN10COcclusion18NumActiveOccludersE",           28},
    {"Occluder peta",    "_ZN10COcclusion17NumOccludersOnMapE",          1000},
    {"Occluder interior","_ZN10COcclusion25NumInteriorOccludersOnMapE",    40},
    {"Cull zone",        "_ZN10CCullZones17NumAttributeZonesE",          1300},
    {"Cull terowongan",  "_ZN10CCullZones23NumTunnelAttributeZonesE",      40},
    {"Cull cermin",      "_ZN10CCullZones23NumMirrorAttributeZonesE",      72},
    {"Air: vertex",      "_ZN11CWaterLevel21m_nNumOfWaterVerticesE",     1021},
    {"Air: quad",        "_ZN11CWaterLevel18m_nNumOfWaterQuadsE",         301},
    {"Air: segitiga",    "_ZN11CWaterLevel22m_nNumOfWaterTrianglesE",       6},
    {"Air: daftar",      "_ZN11CWaterLevel33m_ElementsOnQuadsAndTrianglesListE", 700},
    {"Air: luar peta",   "_ZN11CWaterLevel35m_NumBlocksOutsideWorldToBeRenderedE", 70},
    {"Kotak timecyc",    "_ZN10CTimeCycle10m_NumBoxesE", 32},
    {"Zona navigasi",    "_ZN9CTheZones28TotalNumberOfNavigationZonesE", 380, true},
    {"Info zona",        "_ZN9CTheZones22TotalNumberOfZoneInfosE",       380, true},
    {"Zona peta",        "_ZN9CTheZones21TotalNumberOfMapZonesE",         39, true},
    {"Zona audio kotak", "_ZN11CAudioZones10m_NumBoxesE",                158},
    {"Zona audio bola",  "_ZN11CAudioZones12m_NumSpheresE",                3},
    {"Audio kotak aktif","_ZN11CAudioZones16m_NumActiveBoxesE",           10},
    {"Audio bola aktif", "_ZN11CAudioZones18m_NumActiveSpheresE",         10},
    {"Cover point",      "_ZN6CCover11m_NumPointsE",                     100},
    {"Car generator",    "_ZN17CTheCarGenerators18NumOfCarGeneratorsE",   500},
    {"Set piece",        "_ZN10CSetPieces12NumSetPiecesE",               210},
    {"Restart RS",       "_ZN8CRestart24NumberOfHospitalRestartsE",       10, true},
    {"Restart polisi",   "_ZN8CRestart22NumberOfPoliceRestartsE",         10, true},
    {"Blok animasi",     "_ZN12CAnimManager16ms_numAnimBlocksE",       180},
    {"Animasi",          "_ZN12CAnimManager16ms_numAnimationsE",      2500},
    {"Rekaman kendaraan","_ZN17CVehicleRecording16NumPlayBackFilesE",  475},
    {"SCM: MAIN",        "_ZN11CTheScripts14MainScriptSizeE",         270000},
    {"SCM: misi terbesar","_ZN11CTheScripts24LargestMissionScriptSizeE", 69000},
    {"SCM: objek",       "_ZN11CTheScripts19NumberOfUsedObjectsE",       395, true},
    {"Indeks IPL",       "@8BE3D0",                                       40}, // simbol lokal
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

static int StoreUsed(const StoreItem& i)  { return *(volatile int*)(GameBase() + i.off) + ModelExtra(i.off); }
static int StoreLimit(const StoreItem& i) { return ModelLimit(i.off); }

static void** s_modelPtrs;
static int s_modelIds = 20000;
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

void LimitsSetCount(const char* sym, int limit) {
    for (auto& i : s_counts) if (!strcmp(i.sym, sym)) i.limit = limit;
}

// Dipanggil saat crash: isi pool dihitung ulang lewat read() yang aman, tanpa pipa milik thread pemantau
void LimitsEach(bool (*read)(void*, const void*, size_t), void (*f)(const char* name, int used, int limit, int peak)) {
    static uint8_t buf[4096];
    for (auto& i : s_pools) {
        GamePool* p; GamePool a;
        if (!i.var || !read(&p, (const void*)i.var, sizeof p) || !p || !read(&a, p, sizeof a) || !a.flags || a.size <= 0 || a.size > 2000000) continue;
        int used = 0;
        for (int k = 0; k < a.size;) {
            const int c = a.size - k < (int)sizeof buf ? a.size - k : (int)sizeof buf;
            if (!read(buf, a.flags + k, (size_t)c)) { used = i.last.used; break; }
            for (int j = 0; j < c; j++) used += !(buf[j] & 0x80);
            k += c;
        }
        f(i.name, used, a.size, i.peak.used);
    }
    for (auto& i : s_counts) if (i.var) { const int v = CountNow(i); if (v >= 0 && v < 10000000) f(i.name, v, i.limit, i.peak.used); }
    if (ListsImgUsed()) f("Arsip IMG", ListsImgUsed(), ListsImgLimit(), 0);
    // model hanya bisa bertambah saat memuat IDE. Pas penuh = wajar, jadi baru dilaporkan kalau penghitungnya melewati batas
    if (s_storesOk) for (auto& i : s_stores) { const int v = StoreUsed(i), l = StoreLimit(i); if (v > l) f(i.name, v, l, 0); }
}

void LimitsInit() {
    int missing = 0;
    for (auto& i : s_pools)  if (!(i.var = (GamePool**)GameSym(i.sym)))    { missing++; Log("Simbol hilang: %s", i.sym); }
    for (auto& i : s_counts) {
        if (i.sym[0] == '@') { if (GameLayoutOk()) i.var = (volatile int*)(GameBase() + strtoul(i.sym + 1, nullptr, 16)); continue; }
        if (!(i.var = (volatile int*)GameSym(i.sym))) { missing++; Log("Simbol hilang: %s", i.sym); }
    }
    s_modelPtrs = ModelPtrs(&s_modelIds);
    s_storesOk  = GameLayoutOk();
    Log("Simbol limit: %d hilang | susunan libGTASA.so: %s", missing,
        s_storesOk ? "cocok dengan 2.10 yang dianalisis" : "BERBEDA (penyimpan model dilewati)");
}

void LimitsTick() { // sering, karena penghitung render di-nol-kan tiap frame
    for (auto& i : s_counts)
        if (i.var) { int v = CountNow(i); if (v > 0 && v < 10000000) ReportUsage(i.name, {v, i.limit}, i.peak); }
}

void LimitsSecond() {
    SaveSecond();
    ShadowsSecond();
    for (auto& i : s_pools) {
        Usage u;
        if (!i.var || !ReadPool(*(GamePool* volatile*)i.var, u)) continue;
        if (u.limit != i.last.limit && u.limit != i.original)
            Log("%s: limit %d (asli %d)", i.name, u.limit, i.original);
        i.last = u;
        ReportUsage(i.name, u, i.peak);
    }
    if (s_storesOk)
        for (auto& i : s_stores) {
            int v = StoreUsed(i);
            // penyimpan model memang diisi pas; hanya catat puncaknya
            if (v > i.peak.used && v < 1000000) i.peak.used = v;
        }
}

void TableRow(const char* name, int now, int peak, int limit) {
    int pc = Percent(peak, limit);
    Log("    %-20s %6d / %-6d puncak %6d (%3d%%)%s", name, now, limit, peak, pc,
        pc >= 100 ? "  <== PENUH" : pc >= g_cfg.warnPercent ? "  <== hampir penuh" : "");
}

void LimitsTable() {
    Log("[4] LIMIT POOL (dipakai / limit)");
    for (auto& i : s_pools) if (i.last.limit) TableRow(i.name, i.last.used, i.peak.used, i.last.limit);
    Log("[4] LIMIT ARRAY RENDER & PETA");
    for (auto& i : s_counts) if (i.var) TableRow(i.name, CountNow(i), i.peak.used, i.limit);
    if (ListsImgUsed()) TableRow("Arsip IMG", ListsImgUsed(), ListsImgUsed(), ListsImgLimit());
    ShadowsTable();
    DataTable();
    SaveTable();
    ScmTable();
    IdsTable();
    Log("[4] LIMIT MODEL");
    if (s_modelPtrs) {
        int n = 0;
        for (int k = 0; k < s_modelIds; k++) n += s_modelPtrs[k] != nullptr;
        if (n > s_modelPeak.used) s_modelPeak.used = n;
        TableRow("Model ID", n, s_modelPeak.used, s_modelIds);
    }
    if (s_storesOk)
        for (auto& i : s_stores) TableRow(i.name, StoreUsed(i), i.peak.used, StoreLimit(i));
}
