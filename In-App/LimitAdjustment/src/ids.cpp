// Kategori 4 - limit FLA tahap E: sistem ID streaming.
//
// Semua berkas di IMG berbagi satu deret nomor: model (DFF) mulai 0, TXD 20000, COL 25000, IPL 25255, path 25511,
// IFP 25575, rekaman kendaraan 25755, script 26230, lalu 4 penanda daftar. Menambah satu jenis berarti menggeser semua
// jenis sesudahnya, dan nomor itu tertanam di kode game. Nomor urut antar berkas disimpan 16 bit bertanda: total 32767.
#include "limitadjustment.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

struct IdWord  { uint32_t off, word; uint8_t edge; int8_t sign; };
struct IdPair  { uint32_t lo, loWord, hi, hiWord; uint8_t edge, mult; };
struct CapWord { uint32_t off, word; uint8_t kind, mult, shift; };
#include "ids_table.h"

enum { TXD, COL, IPL, DAT, IFP, RRR, SCM, LIST, EDGES }; // batas = awal jenis itu; LIST = penanda daftar
static const int kStart[EDGES + 1] = {20000, 25000, 25255, 25511, 25575, 25755, 26230, 26312, 26316};
static const int kMaxIds = 32767, kInfoSize = 20;

static int s_shift[EDGES];       // pergeseran awal tiap jenis
static int s_add[EDGES];         // tambahan isi tiap jenis
static int s_models = 20000;
static uint8_t *s_info, *s_scripts;
static void** s_modelPtrs;
static void (*s_colInit)(), (*s_txdInit)();
static void (*s_addCacheCol)(int, const uint8_t*);
static bool (*s_write)(void*, int), (*s_read)(void*, int);

void** ModelPtrs(int* count) {
    if (!s_modelPtrs) s_modelPtrs = (void**)GameSym("_ZN10CModelInfo16ms_modelInfoPtrsE");
    *count = s_models;
    return s_modelPtrs;
}

// ---- Penyimpan COL dan TXD: dibuat game, lalu dibesarkan beserta isinya ----
static void ColInit_Hook() {
    s_colInit();
    void** p = (void**)GameSym("_ZN9CColStore11ms_pColPoolE");
    if (p && PoolGrowCopy(*p, 44, 255, 255 + s_add[COL])) Log("File COL: 255 -> %d", 255 + s_add[COL]);
}
static void TxdInit_Hook() {
    s_txdInit();
    void** p = (void**)GameSym("_ZN9CTxdStore11ms_pTxdPoolE");
    if (p && PoolGrowCopy(*p, 64, 5000, 5000 + s_add[TXD])) Log("TXD: 5000 -> %d", 5000 + s_add[TXD]);
}

// ---- Save: satu byte per ID. Tetap ditulis menurut nomor asli supaya save lama dan baru saling cocok ----
static uint8_t* OldInfo(int id) {
    int k = -1;
    while (k + 1 < EDGES && id >= kStart[k + 1]) k++;
    return s_info + (id + (k < 0 ? 0 : s_shift[k])) * kInfoSize;
}
static bool StreamingSave_Hook() {
    for (int i = 0; i < kStart[EDGES]; i++) {
        const uint8_t* e = OldInfo(i);
        uint8_t b = e[0x10] == 1 ? e[6] : 0xFF; // 1 = sudah dimuat
        s_write(&b, 1);
    }
    return true;
}
static bool StreamingLoad_Hook() {
    for (int i = 0; i < kStart[EDGES]; i++) {
        uint8_t b = 0xFF, *e = OldInfo(i);
        s_read(&b, 1);
        if (e[0x10] == 1 && b != 0xFF) e[6] |= b;
    }
    return true;
}

// ---- Script yang dimuat dari IMG: susunannya N x 40 byte lalu penghitung ----
static void ScriptsInit_Hook(uint8_t* s) {
    int n = 82 + s_add[SCM];
    memset(s, 0, (size_t)n * 40 + 8);
    for (int i = 0; i < n; i++) *(uint16_t*)(s + i * 40 + 0xA) = 0xFFFF;
}
static void ScriptsReInit_Hook(uint8_t* s) {
    for (int i = 0; i < 82 + s_add[SCM]; i++) s[i * 40 + 8] = 0;
}

// ---- Cache tabrakan (models/cinfo.bin): nomor slot di atas 255 dititipkan di bit kosong ----
static void AddCacheCol_Hook(int model, const uint8_t* col) {
    int* n = (int*)GameSym("_ZN9CColAccel14m_iNumColItemsE");
    uint8_t** items = (uint8_t**)GameSym("_ZN9CColAccel15mp_caccColItemsE");
    int before = n ? *n : 0;
    s_addCacheCol(model, col);
    if (!n || !items || *n != before + 1) return;
    uint8_t* e = *items + before * 48;
    int slot = *(const uint16_t*)(col + 0x2A);
    e[0x2C] = (uint8_t)slot;
    e[0x2D] = (uint8_t)((col[0x29] & 1) | (slot >> 8) << 1);
}
static void CacheLoadCol_Hook() {
    auto alloc   = (void* (*)(size_t))GameSym("_ZN9CColModelnwEm");
    auto make    = (void (*)(void*))GameSym("_ZN9CColModelC1Ev");
    auto set     = (void (*)(void*, void*, bool))GameSym("_ZN14CBaseModelInfo11SetColModelEP9CColModelb");
    auto include = (void (*)(int, int))GameSym("_ZN9CColStore17IncludeModelIndexEii");
    int *state = (int*)GameSym("_ZN9CColAccel13m_iCacheStateE"), *n = (int*)GameSym("_ZN9CColAccel14m_iNumColItemsE");
    uint8_t** items = (uint8_t**)GameSym("_ZN9CColAccel15mp_caccColItemsE");
    if (!state || *state != 2) return;
    for (int i = 0; i < *n; i++) {
        const uint8_t* e = *items + i * 48;
        int model = *(const int*)(e + 0x28), slot = e[0x2C] | (e[0x2D] >> 1) << 8;
        uint8_t* c = (uint8_t*)alloc(56);
        make(c);
        memcpy(c, e, 0x28); // kotak, bola
        *(uint16_t*)(c + 0x2A) = (uint16_t)slot;
        c[0x29] = (uint8_t)((c[0x29] & ~1) | (e[0x2D] & 1));
        set(s_modelPtrs[model], c, true);
        include(slot, model);
    }
}

// ---- Pemasangan ----
struct Slot { const char* name; uint32_t slot, old; void* to; void** orig; };
static void* s_unused;

static int Extra(int want, int original, int hi, int* room) { // tambahan, dibatasi sisa nomor
    int n = want > original ? (want > hi ? hi : want) - original : 0;
    if (n > *room) n = *room;
    *room -= n;
    return n;
}

void IdsTable() {
    if (s_scripts) { int n = *(uint16_t*)(s_scripts + (82 + s_add[SCM]) * 40 + 4); TableRow("Script di IMG", n, n, 82 + s_add[SCM]); }
}

// Ringkasan isi streaming yang sudah dimuat (1) dan yang sedang diminta (2-4), per jenis
void IdsStatus(char* out, size_t n) {
    uint8_t* info = s_info ? s_info : (uint8_t*)GameSym("_ZN10CStreaming16ms_aInfoForModelE");
    if (!info) { out[0] = 0; return; }
    int loaded[EDGES + 1] = {0}, wait[EDGES + 1] = {0};
    int k = -1;
    const int total = kStart[EDGES] + (s_info ? s_shift[EDGES - 1] + s_add[EDGES - 1] : 0);
    for (int id = 0; id < total; id++) {
        while (k + 1 < EDGES && id >= kStart[k + 1] + s_shift[k + 1]) k++;
        const uint8_t st = info[id * kInfoSize + 0x10];
        if (st == 1) loaded[k + 1]++; else if (st >= 2 && st <= 4) wait[k + 1]++;
    }
    snprintf(out, n, "dimuat: model %d, TXD %d, COL %d, IPL %d (menunggu COL %d, IPL %d)",
             loaded[0], loaded[TXD + 1], loaded[COL + 1], loaded[IPL + 1], wait[COL + 1], wait[IPL + 1]);
}

// Tabrakan di sekitar pemain: slot COL yang kotaknya memuat posisi pemain, dan keadaannya
struct V3 { float x, y, z; };
void IdsColProbe() {
    static V3 (*coors)(int) = (V3 (*)(int))GameSym("_Z15FindPlayerCoorsi");
    void** poolp = (void**)GameSym("_ZN9CColStore11ms_pColPoolE");
    uint8_t* info = s_info ? s_info : (uint8_t*)GameSym("_ZN10CStreaming16ms_aInfoForModelE");
    if (!coors || !poolp || !*poolp || !info) return;
    struct Pool { uint8_t* obj; uint8_t* flags; int size, top; };
    Pool* p = (Pool*)*poolp;
    if (!p->obj || p->size <= 0) return;
    V3 v = coors(-1);
    if (v.x == 0 && v.y == 0) return;
    int used = 0, loaded = 0, here = 0;
    char list[512]; size_t k = 0; list[0] = 0;
    const int base = kStart[COL] + s_shift[COL];
    for (int i = 1; i < p->size; i++) {
        if (p->flags[i] & 0x80) continue;
        used++;
        const uint8_t* d = p->obj + i * 44;
        if (d[0x28]) loaded++;
        const float* r = (const float*)d;
        if (v.x >= r[0] - 50 && v.x <= r[2] + 50 && v.y >= r[3] - 50 && v.y <= r[1] + 50) here++;
        (void)base;
    }
    // dicatat hanya kalau tidak ada satu pun file tabrakan di sekitar pemain (pemain bisa jatuh menembus tanah)
    static int warned;
    if (here == 0 && used > 0 && warned < 3) {
        warned++;
        Log("!  Tidak ada file tabrakan (COL) di sekitar pemain, posisi %.0f %.0f %.0f (slot %d, dimuat %d)", v.x, v.y, v.z, used, loaded);
    }
    (void)list; (void)k;
}

const char* IdsKind(int id) {
    static const char* const k[] = {"model", "texture TXD", "tabrakan", "peta IPL", "jalur", "animasi", "rekaman kendaraan", "script", "penanda"};
    int i = 0;
    while (i < EDGES && id >= kStart[i] + s_shift[i]) i++;
    return k[i];
}

bool IdsApply(uintptr_t base) {
    if (!g_cfg.idSystem) return false;
    int room = kMaxIds - kStart[EDGES];
    s_add[COL] = Extra(g_cfg.colFiles, 255, 2000, &room);
    s_add[IFP] = Extra(g_cfg.ifpFiles, 180, 1000, &room);
    s_add[SCM] = Extra(g_cfg.imgScripts, 82, 200, &room);
    s_add[RRR] = Extra(g_cfg.carRecordings, 475, 3000, &room);
    s_add[TXD] = Extra(g_cfg.txdFiles, 5000, 11000, &room) & ~7; // game memeriksa batasnya per 8
    static Word ipl[40];
    s_add[IPL] = Extra(g_cfg.iplFiles, 256, 2000, &room);
    int nIpl = s_add[IPL] ? IplPrepare(base, s_add[IPL], ipl) : 0;
    if (nIpl < 0) { room += s_add[IPL]; nIpl = s_add[IPL] = 0; }
    int models = Extra(g_cfg.modelIds, 20000, 26000, &room);
    int sum = models;
    for (int k = 0; k < EDGES; k++) { s_shift[k] = sum; sum += s_add[k]; }
    int anims = g_cfg.animations > 2500 ? g_cfg.animations : 2500;
    if (!sum && anims == 2500) return false;

    // Memori baru
    int nScm = 82 + s_add[SCM], nIfp = 180 + s_add[IFP], total = kStart[EDGES] + sum;
    s_write = (bool (*)(void*, int))GameSym("_ZN19CGenericGameStorage21_SaveDataToWorkBufferEPvi");
    s_read  = (bool (*)(void*, int))GameSym("_ZN19CGenericGameStorage23_LoadDataFromWorkBufferEPvi");
    auto animMake = (void (*)(void*))GameSym("_ZN19CAnimBlendHierarchyC1Ev");
    uint8_t* info = (uint8_t*)calloc((size_t)total, kInfoSize);
    void** ptrs   = (void**)calloc((size_t)(20000 + models), 8);
    uint8_t* scr  = (uint8_t*)calloc(1, (size_t)nScm * 40 + 8);
    uint8_t* rrr  = (uint8_t*)calloc((size_t)(475 + s_add[RRR]), 24);
    uint8_t* blk  = (uint8_t*)calloc((size_t)nIfp, 32);
    uint8_t* ani  = (uint8_t*)calloc((size_t)anims, 40);
    if (!info || !ptrs || !scr || !rrr || !blk || !ani || !s_write || !s_read || !animMake) { Log("GAGAL sistem ID: memori atau simbol"); return false; }

    const Slot slots[] = {
        {"ID: daftar streaming",  0x84DBD0, 0x8F2184, info, &s_unused},
        {"ID: daftar model",      0x850DB8, 0xB666E0, ptrs, &s_unused},
        {"ID: script di IMG",     0x84A3D0, 0x9F6DC0, scr,  &s_unused},
        {"ID: rekaman kendaraan", 0x851700, 0x997770, rrr,  &s_unused},
        {"ID: blok animasi",      0x850780, 0xBA7220, blk,  &s_unused},
        {"ID: animasi",           0x84C3D8, 0xB8EB80, ani,  &s_unused},
        {"ID: save",              0x83EFC8, 0x579470, (void*)StreamingSave_Hook, &s_unused},
        {"ID: load",              0x840B50, 0x5794D8, (void*)StreamingLoad_Hook, &s_unused},
        {"ID: script mulai",      0x846ED8, 0x3FF6F0, (void*)ScriptsInit_Hook,   &s_unused},
        {"ID: script ulang",      0x844900, 0x3FF728, (void*)ScriptsReInit_Hook, &s_unused},
        {"ID: COL",               0x83F118, 0x3A50C8, (void*)ColInit_Hook,       (void**)&s_colInit},
        {"ID: TXD",               0x844CB0, 0x6F8928, (void*)TxdInit_Hook,       (void**)&s_txdInit},
        {"ID: cache COL tulis",   0x842828, 0x5516F0, (void*)AddCacheCol_Hook,   (void**)&s_addCacheCol},
        {"ID: cache COL baca",    0x8463E8, 0x551760, (void*)CacheLoadCol_Hook,  &s_unused},
    };
    // Semuanya harus masih asli: sebagian berubah dan sebagian tidak akan membuat game salah memuat berkas
    for (auto& s : slots)
        if (*(uintptr_t*)(base + s.slot) != base + s.old) { Log("LEWATI sistem ID: %s sudah diubah pihak lain", s.name); return false; }

    const int nId = sizeof kId / sizeof *kId, nPair = sizeof kIdPair / sizeof *kIdPair, nCap = sizeof kCap / sizeof *kCap,
              nCol = sizeof kCol16 / sizeof *kCol16;
    static Word w[nId + nPair * 2 + nCap + nCol + 43];
    int n = 0;
    for (auto& r : kId) {
        uint32_t imm = (r.word >> 5 & 0xFFFF) + (uint32_t)(r.sign * s_shift[r.edge]);
        w[n++] = {r.off, r.word, (r.word & ~(0xFFFFu << 5)) | (imm & 0xFFFF) << 5};
    }
    for (auto& r : kIdPair) {
        uint32_t v = ((r.loWord >> 5 & 0xFFFF) | (r.hiWord >> 5 & 0xFFFF) << 16) + (uint32_t)(r.mult * s_shift[r.edge]);
        w[n++] = {r.lo, r.loWord, (r.loWord & ~(0xFFFFu << 5)) | (v & 0xFFFF) << 5};
        w[n++] = {r.hi, r.hiWord, (r.hiWord & ~(0xFFFFu << 5)) | (v >> 16) << 5};
    }
    for (auto& r : kCap)   w[n++] = {r.off, r.word, r.word + ((uint32_t)(r.mult * s_add[r.kind]) << r.shift)};
    for (auto& r : kCol16) w[n++] = r;
    w[n++] = {0x394BA0, 0x7109C11F, 0x7109C11F + ((uint32_t)(s_add[TXD] / 8) << 10)};                   // TXD tanpa antrean
    w[n++] = {0x551264, 0x321507E0, 0x52800000u | (uint32_t)((256 + s_add[COL]) * 24) << 5};            // kotak batas COL di cache

    for (int i = 0; i < nIpl; i++) w[n++] = ipl[i];

    memcpy(ani, (void*)(base + 0xB8EB80), 100000);
    for (int i = 2500; i < anims; i++) animMake(ani + i * 40);
    memcpy(blk, (void*)(base + 0xBA7220), 180 * 32);
    s_info = info;
    if (!PatchWords(base, "sistem ID", w, n)) { s_info = nullptr; return false; }
    for (auto& s : slots) HookSlot(s.name, s.slot, s.old, s.to, s.orig);
    if (nIpl) IplInstall(s_add[IPL]);
    s_modelPtrs = ptrs; s_models = 20000 + models; s_scripts = scr;
    int* cacheIpl = (int*)(base + 0x88B7B8); // benda IPL di cache tabrakan, tidak diperiksa kelebihannya
    if (*cacheIpl == 20000) *cacheIpl = 60000;

    LimitsSetCount("_ZN12CAnimManager16ms_numAnimBlocksE", nIfp);
    LimitsSetCount("_ZN12CAnimManager16ms_numAnimationsE", anims);
    LimitsSetCount("_ZN17CVehicleRecording16NumPlayBackFilesE", 475 + s_add[RRR]);
    Log("Sistem ID: model 20000 -> %d, TXD 5000 -> %d, COL 255 -> %d, IPL 256 -> %d, IFP 180 -> %d, rekaman 475 -> %d, script IMG 82 -> %d, animasi 2500 -> %d",
        s_models, 5000 + s_add[TXD], 255 + s_add[COL], 256 + s_add[IPL], nIfp, 475 + s_add[RRR], nScm, anims);
    Log("Sistem ID: total %d -> %d (maksimum %d), %d tempat di kode disesuaikan", kStart[EDGES], total, kMaxIds, n);
    return true;
}
