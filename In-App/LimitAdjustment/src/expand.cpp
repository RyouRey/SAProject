// Kategori 4 - Limit Adjuster.
//  a) jumlah yang ada di dunia    : pool dibuat game seperti biasa, lalu diganti yang lebih besar selagi kosong
//  b) jumlah jenis model         : model di atas kapasitas asli dibuat satu per satu di memori sendiri
#include "limitadjustment.h"
#include <stdlib.h>
#include <string.h>

struct GamePool { uint8_t* objects; uint8_t* flags; int size; int firstFree; bool owns; };

static uintptr_t s_base;
static void* (*s_newArray)(size_t);   // operator new[] / delete[] yang dipakai game
static void  (*s_delArray)(void*);

// ---- a) Pool ----
static bool Grow(GamePool* p, int stride, int expect, int want) {
    if (!p || want <= expect || p->size != expect) return false; // sudah diubah pihak lain: jangan disentuh
    for (int i = 0; i < p->size; i++) if (!(p->flags[i] & 0x80)) return false; // harus benar-benar kosong
    uint8_t* obj = (uint8_t*)s_newArray((size_t)stride * (size_t)want);
    uint8_t* flg = (uint8_t*)s_newArray((size_t)want);
    if (!obj || !flg) return false;
    memset(flg, 0x80, (size_t)want);
    uint8_t *oldObj = p->objects, *oldFlg = p->flags;
    p->objects = obj; p->flags = flg; p->size = want; p->firstFree = -1;
    s_delArray(oldObj); s_delArray(oldFlg);
    return true;
}

bool PoolGrowCopy(void* pool, int stride, int expect, int want) {
    GamePool* p = (GamePool*)pool;
    if (!p || want <= expect || p->size != expect || !s_newArray || !s_delArray) return false;
    uint8_t* obj = (uint8_t*)s_newArray((size_t)stride * (size_t)want);
    uint8_t* flg = (uint8_t*)s_newArray((size_t)want);
    if (!obj || !flg) return false;
    memset(obj, 0, (size_t)stride * (size_t)want);
    memcpy(obj, p->objects, (size_t)stride * (size_t)expect);
    memset(flg, 0x80, (size_t)want);
    memcpy(flg, p->flags, (size_t)expect);
    uint8_t *oldObj = p->objects, *oldFlg = p->flags;
    p->objects = obj; p->flags = flg; p->size = want;
    s_delArray(oldObj); s_delArray(oldFlg);
    return true;
}
bool PoolGrow(void* pool, int stride, int expect, int want) { return Grow((GamePool*)pool, stride, expect, want); }

struct PoolDef { const char* sym; int stride, original, want; };
static PoolDef s_defs[] = {
    {"_ZN6CPools11ms_pPedPoolE",              2504,  140, 0},
    {"_ZN6CPools15ms_pVehiclePoolE",          3176,  110, 0},
    // pendukung: ikut dinaikkan supaya tidak habis duluan
    {"_ZN6CPools23ms_pPedIntelligencePoolE",  1088,  140, 0},
    {"_ZN6CPools12ms_pTaskPoolE",              168,  500, 0},
    {"_ZN6CPools13ms_pEventPoolE",              88,  200, 0},
    {"_ZN6CPools21ms_pTaskAllocatorPoolE",      48,   16, 0},
    {"_ZN6CPools18ms_pPointRoutePoolE",        100,   64, 0},
    {"_ZN6CPools17ms_pNodeRoutePoolE",          36,   64, 0},
    {"_ZN6CPools20ms_pPedAttractorPoolE",      236,   64, 0},
    {"_ZN6CPools21ms_pEntryInfoNodePoolE",      40,  500, 0},
    {"_ZN6CPools25ms_pPtrNodeDoubleLinkPoolE",  24, 6000, 0},
    // dunia & tabrakan
    {"_ZN6CPools14ms_pObjectPoolE",            544,   350, 0},
    {"_ZN6CPools16ms_pBuildingPoolE",           96, 14000, 0},
    {"_ZN6CPools13ms_pDummyPoolE",              96,  3500, 0},
    {"_ZN6CPools16ms_pColModelPoolE",           56, 10150, 0}, // kalau habis, game crash
    {"_ZN6CPools25ms_pPtrNodeSingleLinkPoolE",  16, 75000, 0},
};
enum { P_PED, P_VEH, P_ENTRY = 9, P_DOUBLE, P_OBJECT, P_BUILDING, P_DUMMY, P_COL, P_SINGLE };
static int s_matrices;

static void (*s_poolsInit)();
static void PoolsInit_Hook() { // dipanggil lagi tiap new game / load
    s_poolsInit();
    for (auto& d : s_defs) {
        GamePool** v = (GamePool**)GameSym(d.sym);
        if (v && d.want > d.original && !Grow(*v, d.stride, d.original, d.want))
            Log("LEWATI pool %s: ukurannya bukan %d atau tidak kosong", d.sym, d.original);
    }
}

static void (*s_matrixInit)();
static void (*s_matrixListInit)(void*, int);
static void MatrixInit_Hook() { // versi asli selalu membuat 900 matriks
    void* list = GameSym("gMatrixList");
    if (list && s_matrixListInit && s_matrices > 900) s_matrixListInit(list, s_matrices);
    else s_matrixInit();
}

// Struktur per model kendaraan yang sedang dimuat. Asli 50; kalau habis, game crash.
static const int kVehStructs = 200;
static void (*s_loadBoxes)();
static void LoadBoxes_Hook() { // dipanggil tepat setelah pool ini dibuat
    GamePool** v = (GamePool**)GameSym("_ZN17CVehicleModelInfo17CVehicleStructure11m_pInfoPoolE");
    if (v) Grow(*v, 864, 50, kVehStructs);
    ListsAfterStreamingInit();
    s_loadBoxes();
}

// ---- b) Jenis model ----
typedef void* (*AddModelFn)(int);
typedef void (*ModelCall)(void*);
static ModelCall VCall(void* m, int off) { return *(ModelCall*)(*(uint8_t**)m + off); } // 0x38 Init, 0x40 Shutdown

struct ModelKind {
    const char* name; uint32_t countOff; int original; size_t size; const char* vtable;
    uint32_t slot, func; void* hook;
    int limit; AddModelFn orig; void** extra; int used, made; bool warned; void* scrap;
};
extern ModelKind s_kinds[7];

static void* NewModel(ModelKind& k) {
    void* m = calloc(1, k.size);
    if (!m) return nullptr;
    // sama dengan cara game menyiapkan penyimpannya sendiri; sisanya nol dari calloc
    if (!k.vtable) ((ModelCall)GameSym("_ZN17CVehicleModelInfoC1Ev"))(m);
    else {
        ((ModelCall)GameSym("_ZN14CBaseModelInfoC2Ev"))(m);
        *(uint8_t**)m = (uint8_t*)GameSym(k.vtable) + 0x10;
        if (k.countOff == 0xAFDE30) *(uint16_t*)((uint8_t*)m + 0x4A) = 0xFFFF; // model waktu: belum ada pasangan
    }
    return m;
}
static void* Add(ModelKind& k, int id) {
    if (*(int*)(s_base + k.countOff) < k.original) return k.orig(id);
    if (k.used >= k.limit - k.original) {
        // Tidak muat: datanya ditampung di objek buangan, tidak didaftarkan, memori lain tetap utuh
        if (!k.warned) { k.warned = true; Log("!! PENUH: model %s %d, model ID %d dst. diabaikan", k.name, k.limit, id); }
        if (!k.scrap) k.scrap = NewModel(k);
        if (k.scrap) VCall(k.scrap, 0x38)(k.scrap);
        return k.scrap;
    }
    if (k.used == k.made) {
        void* n = NewModel(k);
        if (!n) return nullptr;
        k.extra[k.made++] = n;
    }
    void* m = k.extra[k.used++];
    VCall(m, 0x38)(m);
    int ids;
    void** ptrs = ModelPtrs(&ids);
    if (id >= 0 && id < ids) ptrs[id] = m;
    return m;
}
template <int K> static void* Add_Hook(int id) { return Add(s_kinds[K], id); }

ModelKind s_kinds[7] = {
    {"kendaraan", 0xB041B8,   212, 1712, nullptr,                     0x842C10, 0x45CBBC, (void*)Add_Hook<0>, 0, nullptr, nullptr, 0, 0, false, nullptr},
    {"ped",       0xB5CB80,   278,  120, "_ZTV13CPedModelInfo",          0x849C08, 0x45CC18, (void*)Add_Hook<1>, 0, nullptr, nullptr, 0, 0, false, nullptr},
    {"atomic",    0xA06668, 14000,   72, "_ZTV16CAtomicModelInfo",       0x849258, 0x45C2AC, (void*)Add_Hook<2>, 0, nullptr, nullptr, 0, 0, false, nullptr},
    {"rusak",     0xAFC7F0,    70,   80, "_ZTV22CDamageAtomicModelInfo", 0x8497F0, 0x45C994, (void*)Add_Hook<3>, 0, nullptr, nullptr, 0, 0, false, nullptr},
    {"waktu",     0xAFDE30,   169,   80, "_ZTV14CTimeModelInfo",         0x840E78, 0x45CA4C, (void*)Add_Hook<4>, 0, nullptr, nullptr, 0, 0, false, nullptr},
    {"senjata",   0xB01360,    51,   88, "_ZTV16CWeaponModelInfo",       0x8465C0, 0x45CB04, (void*)Add_Hook<5>, 0, nullptr, nullptr, 0, 0, false, nullptr},
    {"clump",     0xB024F0,    92,   80, "_ZTV15CClumpModelInfo",        0x845728, 0x45CB60, (void*)Add_Hook<6>, 0, nullptr, nullptr, 0, 0, false, nullptr},
};

static void (*s_modelShutdown)();
static void ModelShutdown_Hook() {
    for (auto& k : s_kinds) {
        for (int i = 0; i < k.used; i++) VCall(k.extra[i], 0x40)(k.extra[i]);
        k.used = 0;
    }
    s_modelShutdown();
}

// Data suara kendaraan hanya ada untuk ID 400-630. ID lain meminjam suara sejenis.
static void (*s_audioInit)(void*, void*);
static int (*s_vehType)(int);
static void AudioInit_Hook(void* self, void* entity) {
    short* id = (short*)((uint8_t*)entity + 0x32);
    short real = *id;
    if (real >= 400 && real <= 630) { s_audioInit(self, entity); return; }
    static const short like[] = {401, 444, 471, 487, 513, 473, 537, 501, 464, 461, 509, 435};
    int t = s_vehType ? s_vehType(real) : 0;
    *id = like[t >= 0 && t < 12 ? t : 0];
    s_audioInit(self, entity);
    *id = real;
}

static const ModelKind* Find(uintptr_t countOff) {
    for (auto& k : s_kinds) if (k.countOff == countOff) return &k;
    return nullptr;
}
int ModelExtra(uintptr_t countOff) { const ModelKind* k = Find(countOff); return k ? k->used : 0; }
int ModelLimit(uintptr_t countOff) { const ModelKind* k = Find(countOff); return !k ? 0 : k->orig ? k->limit : k->original; }

static int Scale(int v, int num, int den) { return (int)(((int64_t)v * num + den - 1) / den); }
static int Max(int a, int b) { return a > b ? a : b; }

static bool ApplyPools(uintptr_t base) {
    int ped = Max(g_cfg.pedLimit, 140), veh = Max(g_cfg.vehicleLimit, 110), obj = Max(g_cfg.objectLimit, 350);
    for (int i = P_PED; i <= P_DOUBLE; i++) s_defs[i].want = Scale(s_defs[i].original, ped, 140);
    s_defs[P_VEH].want = veh;
    for (int i = P_ENTRY; i <= P_DOUBLE; i++) // dipakai bersama semua benda bergerak
        s_defs[i].want = Max(s_defs[i].want, Max(Scale(s_defs[i].original, veh, 110), Scale(s_defs[i].original, obj, 350)));
    s_defs[P_OBJECT].want   = obj;
    s_defs[P_BUILDING].want = Max(g_cfg.buildingLimit, 14000);
    s_defs[P_DUMMY].want    = Max(g_cfg.dummyLimit, 3500);
    s_defs[P_COL].want      = Max(g_cfg.colModelLimit, 10150);
    s_defs[P_SINGLE].want   = Scale(75000, s_defs[P_BUILDING].want, 14000);
    s_matrices = 900 + (ped - 140) + (veh - 110) * 2 + (obj - 350);

    bool need = false;
    for (auto& d : s_defs) need |= d.want > d.original;
    if (!need) return false;
    if (ped > 140) { // CPed::IsPointerValid mematok 140 di dalam kode: cmp w8, #139
        const Word w[] = {{0x59DF9C, 0x71022D1F, 0x7100011Fu | ((uint32_t)(ped - 1) << 10)}};
        if (!PatchWords(base, "ped_limit", w, 1)) return false;
    }
    if (!HookSlot("CPools::Initialise", 0x843F18, 0x4F1364, (void*)PoolsInit_Hook, (void**)&s_poolsInit)) return false;
    s_matrixListInit = (void (*)(void*, int))GameSym("_ZN15CMatrixLinkList4InitEi");
    HookSlot("InitMatrixArray", 0x848EB0, 0x4EC1D4, (void*)MatrixInit_Hook, (void**)&s_matrixInit);
    Log("Ped 140 -> %d | Kendaraan 110 -> %d | Objek 350 -> %d", ped, veh, obj);
    Log("Bangunan 14000 -> %d | Dummy 3500 -> %d | ColModel 10150 -> %d",
        s_defs[P_BUILDING].want, s_defs[P_DUMMY].want, s_defs[P_COL].want);
    return true;
}

static bool ApplyModels(uintptr_t base) {
    s_kinds[0].limit = g_cfg.vehicleModels;
    s_kinds[1].limit = g_cfg.pedModels;
    for (int i = 2; i < 7; i++) s_kinds[i].limit = s_kinds[i].original + g_cfg.extraModels;
    bool need = false;
    for (auto& k : s_kinds) need |= k.limit > k.original;
    if (!need || !HookSlot("CModelInfo::ShutDown", 0x83FF10, 0x45C350, (void*)ModelShutdown_Hook, (void**)&s_modelShutdown))
        return false;
    for (auto& k : s_kinds) {
        if (k.limit <= k.original) continue;
        k.extra = (void**)calloc((size_t)(k.limit - k.original), sizeof(void*));
        if (k.extra && HookSlot(k.name, k.slot, k.func, k.hook, (void**)&k.orig))
            Log("Jenis model %s: %d -> %d", k.name, k.original, k.limit);
    }
    if (s_kinds[0].orig) {
        s_vehType = (int (*)(int))GameSym("_ZN10CModelInfo18IsVehicleModelTypeEi");
        HookSlot("suara kendaraan", 0x83EE28, 0x48928C, (void*)AudioInit_Hook, (void**)&s_audioInit);
        // Titik parkir (car generator) menolak ID di atas 630: cmp w8, #230 -> cmp w8, #16384
        const Word w[] = {{0x690608, 0x7103991F, 0x7140111F}};
        PatchWords(base, "car_generator", w, 1);
    }
    return true;
}

bool ExpandApply(uintptr_t base) {
    s_base = base;
    s_newArray = *(void* (**)(size_t))(base + 0x847A90);
    s_delArray = *(void (**)(void*))(base + 0x83FFE0);
    if (!s_newArray || !s_delArray) return false;
    bool any = ApplyPools(base);
    if (HookSlot("CVehicleStructure", 0x83EE50, 0x3A6480, (void*)LoadBoxes_Hook, (void**)&s_loadBoxes)) {
        any = true;
        Log("Model kendaraan yang dimuat bersamaan: 50 -> %d", kVehStructs);
    }
    return ApplyModels(base) || any;
}
