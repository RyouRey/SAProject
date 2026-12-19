// Kategori 2 & 4 - array dan daftar milik renderer serta streaming.
// Semua array di sini hanya diakses game lewat GOT, jadi cukup alamatnya yang dialihkan ke array lebih besar.
// Mod lain yang membaca array ini harus mengambil alamatnya dari GOT juga, bukan dari dlsym.
#include "limitadjustment.h"
#include <stdlib.h>
#include <string.h>

static uintptr_t s_base;

static void* Relocate(const char* name, uint32_t slot, uint32_t old, size_t bytes) {
    void *mem = calloc(1, bytes), *prev;
    if (!mem || !HookSlot(name, slot, old, mem, &prev)) return nullptr;
    return mem;
}

// ---- Entity per frame. Game tidak memeriksa batasnya: lewat dari 1000 = memori lain tertimpa ----
static bool ApplyVisible() {
    int n = g_cfg.visibleLimit;
    if (n <= 1000) return false;
    struct { const char* name; const char* counter; uint32_t slot, old; int original; } a[] = {
        {"entity terlihat",    "_ZN9CRenderer23ms_nNoOfVisibleEntitiesE",   0x84D210, 0xBCF900, 1000},
        {"LOD terlihat",       "_ZN9CRenderer19ms_nNoOfVisibleLodsE",       0x84A958, 0xBD1840, 1000},
        {"SuperLOD",           "_ZN9CRenderer24ms_nNoOfVisibleSuperLodsE",  0x84B6A0, 0xBD3780, 50},
        {"entity tersembunyi", "_ZN9CRenderer25ms_nNoOfInVisibleEntitiesE", 0x84F738, 0xBD3940, 150},
    };
    for (auto& i : a) {
        int want = (int)((int64_t)i.original * n / 1000);
        if (Relocate(i.name, i.slot, i.old, (size_t)want * 8)) LimitsSetCount(i.counter, want);
    }
    Log("Entity terlihat per frame: 1000 -> %d (LOD, SuperLOD, tersembunyi ikut)", n);
    return true;
}

// ---- Corona (cahaya lampu) ----
static uint8_t* s_coronas;
static void (*s_coronasInit)();
static void CoronasInit_Hook() { // versi asli hanya membersihkan 64 yang pertama
    memset(s_coronas, 0, (size_t)g_cfg.coronaLimit * 80);
    s_coronasInit();
}
static uint32_t CmpW(int rn, int n) { return 0x7100001Fu | (uint32_t)n << 10 | (uint32_t)rn << 5; }
static uint32_t CmpX(int rn, int n) { return 0xF100001Fu | (uint32_t)n << 10 | (uint32_t)rn << 5; }
static uint32_t MovW(int rd, int n) { return 0x52800000u | (uint32_t)n << 5 | (uint32_t)rd; }

static bool ApplyCoronas() {
    int n = g_cfg.coronaLimit;
    if (n <= 64) return false;
    const Word w[] = {
        {0x6C5CA4, 0x321A03F4, MovW(20, n)},  // Update
        {0x6C6440, 0xF10102FF, CmpX(23, n)},  // Render
        {0x6C67DC, 0xF10102DF, CmpX(22, n)},  // RenderReflections
        {0x6C6834, 0x321A03E8, MovW(8, n)},   // RenderReflections
        {0x6C7380, 0x710101DF, CmpW(14, n)},  // RegisterCorona: cari yang sama
        {0x6C73B4, 0x710101DF, CmpW(14, n)},  // RegisterCorona: cari yang kosong
        {0x6C75B4, 0x7101019F, CmpW(12, n)},  // UpdateCoronaCoors
        {0x6C822C, 0xF101011F, CmpX(8, n)},   // ProcessLightsForEntity
        {0x6C823C, 0x7101013F, CmpW(9, n)},   // ProcessLightsForEntity
    };
    s_coronas = (uint8_t*)calloc((size_t)n, 80);
    void* prev;
    if (!s_coronas || !PatchWords(s_base, "corona_limit", w, 9)) return false;
    if (!HookSlot("corona", 0x84B8D0, 0xCC6A80, s_coronas, &prev)) {
        Word back[9];
        for (int i = 0; i < 9; i++) back[i] = {w[i].off, w[i].value, w[i].expect};
        PatchWords(s_base, "corona_limit", back, 9);
        return false;
    }
    HookSlot("CCoronas::Init", 0x840320, 0x6C7004, (void*)CoronasInit_Hook, (void**)&s_coronasInit);
    LimitsSetCount("_ZN8CCoronas10NumCoronasE", n);
    Log("Corona: 64 -> %d", n);
    return true;
}

// ---- Arsip IMG ----
struct ImgFile { char name[40]; uint8_t notPlayer; uint8_t pad[3]; int handle; }; // CStreaming::ms_files
static_assert(sizeof(ImgFile) == 48, "ImgFile");
static const int kHandles = 32; // gImgHandleArray
static ImgFile* s_img;
static int s_imgMax = 8;
static void (*s_imgInit)();
static int (*s_cdOpen)(const char*, bool);
static int (*s_imgAddOrig)(const char*, bool);

// Asli: tiap new game/load membuka ulang semua IMG di slot baru sampai 32 slot habis lalu menimpa memori.
static int CdOpen_Hook(const char* name, bool b) {
    const char* names = (const char*)GameSym("gCdImageNames");
    void** handles = (void**)(s_base + 0x8EAA40);
    int freeSlot = -1;
    for (int i = 0; i < kHandles; i++) {
        if (!handles[i]) { if (freeSlot < 0) freeSlot = i; }
        else if (names && !strcmp(names + i * 64, name)) return (int)((uint32_t)i << 24);
    }
    if (freeSlot < 0) { Log("!! PENUH: slot file IMG %d, %s tidak dibuka", kHandles, name); return 0; }
    return s_cdOpen(name, b);
}
static void ImgInit_Hook() {
    memset(s_img, 0, sizeof(ImgFile) * (size_t)(s_imgMax + 1));
    s_imgInit();
}
static int ImgAdd_Hook(const char* name, bool notPlayer) {
    size_t len = strlen(name);
    for (int i = 0; i < s_imgMax; i++) {
        if (s_img[i].name[0]) continue;
        if (len >= sizeof s_img[i].name) { Log("IMG dilewati, nama terlalu panjang: %s", name); return 0; }
        memcpy(s_img[i].name, name, len + 1);
        s_img[i].handle = CdOpen_Hook(name, false);
        s_img[i].notPlayer = notPlayer;
        Log("IMG %d: %s", i, name);
        return i;
    }
    Log("!! PENUH: arsip IMG %d, %s dilewati", s_imgMax, name);
    return 0;
}
static bool ApplyImg() {
    int n = g_cfg.imgLimit;
    if (n <= 8) return false;
    const Word w[] = { // dua loop pembaca direktori: cmp x19, #(jumlah - 2)
        {0x5578BC, 0xF1001A7F, CmpX(19, n - 2)},
        {0x55768C, 0xF1001A7F, CmpX(19, n - 2)},
    };
    s_img = (ImgFile*)calloc((size_t)n + 1, sizeof(ImgFile)); // +1: game mengintip satu entri setelah batas
    void* prev;
    if (!s_img || !HookSlot("CdStreamOpen", 0x840FE8, 0x38AF9C, (void*)CdOpen_Hook, (void**)&s_cdOpen)) return false;
    if (!PatchWords(s_base, "img_limit", w, 2)) return true;
    s_imgMax = n;
    HookSlot("ms_files", 0x84B5D0, 0x972BEC, s_img, &prev);
    HookSlot("InitImageList", 0x848000, 0x3913F8, (void*)ImgInit_Hook, (void**)&s_imgInit);
    HookSlot("AddImageToList", 0x8453A8, 0x39155C, (void*)ImgAdd_Hook, (void**)&s_imgAddOrig);
    Log("Arsip IMG: 8 -> %d", n);
    return true;
}

// ---- Daftar berantai CLinkList: tambahkan simpul ke daftar kosongnya ----
// Simpul = data, prev, next. Daftar = kepala & ekor terpakai, kepala & ekor kosong.
static void Append(uint8_t* list, int data, uint8_t* mem, int count) {
    const int link = data + 16;
    uint8_t* head = list + 2 * link;
#define PREV(p) (*(uint8_t**)((p) + data))
#define NEXT(p) (*(uint8_t**)((p) + data + 8))
    for (int i = 0; i < count; i++) {
        uint8_t *n = mem + i * link, *next = NEXT(head);
        NEXT(n) = next; PREV(next) = n;
        PREV(n) = head; NEXT(head) = n;
    }
}
static bool ListFresh(uint8_t* list, int data) { // baru dibuat game: belum ada yang terpakai
    const int link = data + 16;
    return NEXT(list) == list + link && NEXT(list + 2 * link) != nullptr;
}
bool ListGrow(const char* sym, int data, uint8_t** mem, int extra) {
    uint8_t* list = (uint8_t*)GameSym(sym);
    if (extra <= 0 || !list || !ListFresh(list, data)) return false;
    if (!*mem && !(*mem = (uint8_t*)calloc((size_t)extra, (size_t)data + 16))) return false;
    Append(list, data, *mem, extra);
    return true;
}
#undef PREV
#undef NEXT

// Objek yang model 3D-nya sedang aktif. Asli 1500; kalau habis, objek lama dibuang.
static uint8_t* s_instMem;
void ListsAfterStreamingInit() {
    bool first = !s_instMem;
    if (ListGrow("_ZN10CStreaming20ms_rwObjectInstancesE", 8, &s_instMem, g_cfg.instanceLimit - 1500) && first)
        Log("Objek aktif (streaming): 1500 -> %d", g_cfg.instanceLimit);
}

// Objek transparan yang harus diurutkan. Kalau habis, objek digambar tanpa urutan (tampak salah tembus).
static const char* const kAlpha[] = {
    "_ZN18CVisibilityPlugins17m_alphaEntityListE", // 200
    "_ZN18CVisibilityPlugins11m_alphaListE", "_ZN18CVisibilityPlugins21m_alphaBoatAtomicListE",
    "_ZN18CVisibilityPlugins27m_alphaUnderwaterEntityListE", "_ZN18CVisibilityPlugins25m_alphaReallyDrawLastListE",
};
static uint8_t* s_alphaMem[5];
static void (*s_visInit)();
static void VisInit_Hook() {
    s_visInit();
    for (int i = 0; i < 5; i++)
        ListGrow(kAlpha[i], 24, &s_alphaMem[i], (g_cfg.alphaLimit - 200) / (i ? 4 : 1));
    static uint8_t* weaponMem; // ped pemegang senjata yang digambar, asli 100
    ListGrow("_ZN18CVisibilityPlugins18ms_weaponPedsForPCE", 8, &weaponMem, (g_cfg.alphaLimit - 200) / 2);
}

int ListsImgUsed()  { int n = 0; if (s_img) while (n < s_imgMax && s_img[n].name[0]) n++; return n; }
int ListsImgLimit() { return s_imgMax; }

bool ListsApply(uintptr_t base) {
    s_base = base;
    bool any = ApplyVisible();
    any |= ApplyCoronas();
    any |= ApplyImg();
    if (g_cfg.alphaLimit > 200 &&
        HookSlot("CVisibilityPlugins", 0x846808, 0x6F954C, (void*)VisInit_Hook, (void**)&s_visInit)) {
        any = true;
        Log("Objek transparan: 200 -> %d (daftar lain ikut)", g_cfg.alphaLimit);
    }
    return any;
}
