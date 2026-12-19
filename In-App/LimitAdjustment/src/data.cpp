// Kategori 4 - limit FLA tahap C: pedgrp/cargrp, zona peta & audio, cover point,
// melee combo, data IPL, dan direktori IMG khusus.
#include "limitadjustment.h"
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static bool Move(const char* name, uint32_t slot, uint32_t old, size_t bytes) {
    void *mem = calloc(1, bytes), *prev;
    return mem && HookSlot(name, slot, old, mem, &prev);
}

// ---- pedgrp.dat / cargrp.dat ----
// Angka di instruksi bertambah mult x (isi baru - isi lama), digeser ke posisi imm-nya.
struct Rule { uint32_t off, word; uint8_t mult, shift; };
static const Rule kPed[] = {
    {0x3936CC, 0x52800557, 2, 5}, {0x393C74, 0x5280054E, 2, 5}, {0x393E20, 0x5280054E, 2, 5}, {0x39A3B8, 0x5280054F, 2, 5},
    {0x39A3E0, 0x5280054F, 2, 5}, {0x39A440, 0x5280055B, 2, 5}, {0x39A588, 0x5280054F, 2, 5}, {0x39A5D4, 0x5280054F, 2, 5},
    {0x39A624, 0x5280054F, 2, 5}, {0x39A660, 0x5280054F, 2, 5}, {0x39AF48, 0x52800559, 2, 5}, {0x39BA00, 0x5280054C, 2, 5},
    {0x39BADC, 0x52800558, 2, 5}, {0x39BB5C, 0x5280054C, 2, 5}, {0x3D2214, 0x5280054D, 2, 5}, {0x3D2250, 0x52800548, 2, 5},
    {0x3D22B8, 0x5280054C, 2, 5}, {0x3D22F4, 0x52800549, 2, 5}, {0x3D2420, 0x5280054B, 2, 5}, {0x3D24D4, 0x5280054B, 2, 5},
    {0x3D256C, 0x52800554, 2, 5}, {0x3D30F0, 0x5280054C, 2, 5}, {0x3D3124, 0x52800549, 2, 5}, {0x3D32E0, 0x52800554, 2, 5},
    {0x3D3A98, 0x5280054C, 2, 5}, {0x3D3B30, 0x5280054F, 2, 5}, {0x594C40, 0x52800549, 2, 5}, {0x594CB0, 0x52800558, 2, 5},
    {0x5CAA14, 0x52800559, 2, 5}, {0x5CAEDC, 0x5280055C, 2, 5}, {0x5CB16C, 0x5280054E, 2, 5}, {0x5CB1F8, 0x5280054D, 2, 5},
    {0x5CB240, 0x5280054E, 2, 5}, {0x5CB284, 0x5280054B, 2, 5}, {0x56181C, 0x5280054A, 2, 5}, {0x561708, 0x9100A9CE, 2, 10},
    {0x561714, 0x9100AB39, 2, 10}, {0x561830, 0x710052BF, 1, 10}, {0x56184C, 0x7100527F, 1, 10}, {0x561860, 0xF100511F, 1, 10},
    {0x5618BC, 0xF100511F, 1, 10}, {0x561864, 0x52800289, 1, 5},
};
static const Rule kCar[] = {
    {0x39A638, 0x528005CA, 2, 5}, {0x3AE0BC, 0x528005C9, 2, 5}, {0x3B027C, 0x528005C9, 2, 5}, {0x561ACC, 0x528005CA, 2, 5},
    {0x3957B4, 0x9100BAF7, 2, 10}, {0x39A874, 0x9100B94A, 2, 10}, {0x39ADA0, 0x9100B9AD, 2, 10}, {0x39ADF0, 0x9100B96B, 2, 10},
    {0x5619B8, 0x9100B98C, 2, 10}, {0x5619C0, 0x9100B908, 2, 10}, {0x39576C, 0x910CF117, 36, 10}, {0x39A70C, 0x910DA14A, 36, 10},
    {0x39ADAC, 0x910CF16B, 36, 10}, {0x395708, 0x794A6D6B, 29, 10}, {0x39AAE4, 0x7941716B, 4, 10}, {0x39AB40, 0x7941156B, 3, 10},
    {0x39ABA8, 0x794AC908, 30, 10}, {0x39AC0C, 0x794B2508, 31, 10}, {0x39AC70, 0x794B8108, 32, 10}, {0x39ACD4, 0x794BDD08, 33, 10},
    {0x3ADEEC, 0x794A1108, 28, 10}, {0x561AE0, 0x71005B3F, 1, 10}, {0x561B10, 0x71005A7F, 1, 10}, {0x561B20, 0xF100591F, 1, 10},
    {0x561B9C, 0xF100591F, 1, 10}, {0x561B24, 0x528002C9, 1, 5}, {0x3AE0C8, 0x1E26F009, 1, 13},
};
template <int N>
static bool ApplyRules(uintptr_t base, const char* name, const Rule (&r)[N], int delta, const Word* more, int nMore) {
    Word w[N + 4];
    for (int i = 0; i < N; i++) w[i] = {r[i].off, r[i].word, r[i].word + ((uint32_t)(r[i].mult * delta) << r[i].shift)};
    for (int i = 0; i < nMore; i++) w[N + i] = more[i];
    return PatchWords(base, name, w, N + nMore);
}

static bool ApplyGroups(uintptr_t base) {
    bool any = false;
    int p = g_cfg.pedsPerGroup, c = g_cfg.carsPerGroup;
    if (p > 21) {
        const Word more[] = { // giliran ped gang: sisa bagi 21 -> kembali ke 0 sesudah p
            {0x393C68, 0x528002AB, 0x710001BFu | (uint32_t)p << 10}, // cmp w13, #p
            {0x393C6C, 0x0B090108, 0x1A8DA3E8},                     // csel w8, wzr, w13, ge
            {0x393C7C, 0x1B0BB508, 0xD503201F},                     // nop
        };
        // array yang lebih besar aman untuk langkah lama, jadi dipindah dulu
        if (Move("pedgrp", 0x84C780, 0xC90AE8, (size_t)p * 2 * 64) && ApplyRules(base, "peds_per_group", kPed, p - 21, more, 3)) {
            any = true; Log("pedgrp.dat: 21 -> %d ped per grup", p);
        }
    }
    if (c > 23)
        if (Move("cargrp", 0x84C700, 0xC91442, (size_t)c * 2 * 40) && ApplyRules(base, "cars_per_group", kCar, c - 23, nullptr, 0)) {
            any = true; Log("cargrp.dat: 23 -> %d kendaraan per grup", c);
        }
    return any;
}

// ---- Zona peta (map.zon / info.zon) dan zona audio ----
static bool ApplyZones(uintptr_t base) {
    bool any = false;
    int n = g_cfg.zoneLimit;
    if (n > 380) {
        uint32_t d = (uint32_t)(n - 380) << 5;
        const Word w[] = {{0x51207C, 0x52802F88, 0x52802F88 + d}, {0x5120A0, 0x52802F89, 0x52802F89 + d}, {0x5121F4, 0x52802F89, 0x52802F89 + d}};
        if (Move("zona navigasi", 0x84EAB8, 0xC19010, (size_t)n * 32) && Move("info zona", 0x84E3C8, 0xC1BFFC, (size_t)n * 17 + 16) &&
            PatchWords(base, "zone_limit", w, 3)) {
            LimitsSetCount("_ZN9CTheZones28TotalNumberOfNavigationZonesE", n);
            LimitsSetCount("_ZN9CTheZones22TotalNumberOfZoneInfosE", n);
            any = true; Log("Zona navigasi: 380 -> %d", n);
        }
    }
    if (g_cfg.mapZoneLimit > 39) { // batas loop harus kelipatan 4096 byte = 128 zona
        n = (g_cfg.mapZoneLimit + 127) / 128 * 128;
        const Word w[] = {{0x51216C, 0xF113813F, 0xF140013Fu | (uint32_t)(n * 32 >> 12) << 10}};
        if (Move("zona peta", 0x84D018, 0xC1D940, (size_t)n * 32) && PatchWords(base, "map_zone_limit", w, 1)) {
            LimitsSetCount("_ZN9CTheZones21TotalNumberOfMapZonesE", n);
            any = true; Log("Zona peta: 39 -> %d", n);
        }
    }
    n = g_cfg.audioZoneLimit;
    if (n > 158) {
        int s = n / 10, act = 32;
        uint32_t d = (uint32_t)(act - 10) << 10;
        const Word w[] = {{0x49BCC4, 0x7100259F, 0x7100259F + d}, {0x49BDC8, 0x7100257F, 0x7100257F + d}};
        if (Move("audio: kotak", 0x84B9F8, 0xBB95A4, (size_t)n * 24)) LimitsSetCount("_ZN11CAudioZones10m_NumBoxesE", n);
        if (Move("audio: bola", 0x84D810, 0xBB9550, (size_t)s * 28))  LimitsSetCount("_ZN11CAudioZones12m_NumSpheresE", s);
        if (Move("audio: bola aktif", 0x851290, 0xBBA484, (size_t)act * 4) && Move("audio: kotak aktif", 0x84CDA0, 0xBBA4AC, (size_t)act * 4) &&
            PatchWords(base, "zona audio aktif", w, 2)) {
            LimitsSetCount("_ZN11CAudioZones18m_NumActiveSpheresE", act);
            LimitsSetCount("_ZN11CAudioZones16m_NumActiveBoxesE", act);
        }
        any = true; Log("Zona audio: kotak 158 -> %d, bola 3 -> %d, aktif 10 -> %d", n, s, act);
    }
    return any;
}

// ---- Cover point: ukuran array harus kelipatan 4096 byte agar muat di satu instruksi (512 x 40) ----
static bool ApplyCover(uintptr_t base) {
    if (g_cfg.coverLimit <= 100) return false;
    int n = (g_cfg.coverLimit + 511) / 512 * 512;
    uint32_t end = 0xF140001Fu | (uint32_t)(n * 40 >> 12) << 10, last = (uint32_t)(n - 1) << 10;
    const Word w[] = {
        {0x5D5600, 0xF13E811F, end | 8 << 5}, {0x5D5708, 0xF13E829F, end | 20 << 5}, {0x5D59C4, 0xF13E837F, end | 27 << 5},
        {0x5D5EE8, 0xF13E82BF, end | 21 << 5}, {0x5D66A4, 0xF13E833F, end | 25 << 5},
        {0x5D5C60, 0x71018D1F, 0x7100011F | last}, {0x5D5D38, 0xF1018DDF, 0xF10001DF | last},
    };
    if (!Move("cover point", 0x850200, 0xC9B390, (size_t)n * 40) || !PatchWords(base, "cover_limit", w, 7)) return false;
    LimitsSetCount("_ZN6CCover11m_NumPointsE", n);
    Log("Cover point: 100 -> %d", n);
    return true;
}

// ---- Melee combo: data ke-14 dan seterusnya di melee.dat dipanggil dari weapon.dat dengan nama COMBO_14, COMBO_15, ... ----
static const int kCombos = 30;
static int (*s_comboType)(const char*);
static int ComboType_Hook(const char* name) {
    if (!strncmp(name, "COMBO_", 6)) {
        int n = atoi(name + 6);
        if (n >= 14 && n <= kCombos) return n + 3; // nomor combo game mulai dari 4
    }
    return s_comboType(name);
}
static bool ApplyMelee(uintptr_t base) {
    if (!g_cfg.meleeCombos) return false;
    const Word w[] = {{0x55EF7C, 0xF11BA11F, 0xF100011Fu | (uint32_t)(kCombos * 136) << 10}};
    if (!Move("melee combo", 0x8501F8, 0xC9C368, (size_t)kCombos * 136) || !PatchWords(base, "melee_combos", w, 1) ||
        !HookSlot("nama melee combo", 0x843618, 0x5DCDD4, (void*)ComboType_Hook, (void**)&s_comboType)) return false;
    Log("Melee combo: 13 -> %d", kCombos);
    return true;
}

// ---- IPL: dua array ini dipanggil lewat alamat langsung (adrp, jangkauan 4 GB), jadi memorinya harus dekat library ----
uint8_t* NearAlloc(uintptr_t base, size_t bytes) {
    size_t page = (size_t)getpagesize();
    bytes = (bytes + page - 1) & ~(page - 1);
    for (int i = 1; i <= 96; i++) {
        uintptr_t step = (uintptr_t)i * (16u << 20), hint = i % 2 ? base - step : base + step;
        void* p = mmap((void*)(hint & ~(uintptr_t)(page - 1)), bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (p == MAP_FAILED) return nullptr;
        intptr_t far = (intptr_t)((uintptr_t)p - base);
        if (far > -(3LL << 30) && far < (3LL << 30)) return (uint8_t*)p;
        munmap(p, bytes);
    }
    return nullptr;
}
Word PointAdrp(uintptr_t base, const Ref& r, const uint8_t* to) {
    int64_t pages = (int64_t)(((uintptr_t)to >> 12) - ((base + r.adrp) >> 12));
    uint32_t v = (uint32_t)pages & 0x1FFFFF;
    return {r.adrp, r.adrpWord, 0x90000000u | (v & 3) << 29 | (v >> 2) << 5 | (r.adrpWord & 31)};
}
static bool Repoint(uintptr_t base, const char* name, const Ref* r, int n, size_t bytes, const Word* more, int nMore) {
    uint8_t* mem = NearAlloc(base, bytes);
    if (!mem) { Log("LEWATI %s: tidak ada memori dekat library game", name); return false; }
    Word w[16];
    int k = 0;
    for (int i = 0; i < n; i++) {
        w[k++] = PointAdrp(base, r[i], mem);
        w[k++] = {r[i].add, r[i].addWord, r[i].addWord & ~(0xFFFu << 10)}; // memori rata halaman: sisa alamat 0
    }
    for (int i = 0; i < nMore; i++) w[k++] = more[i];
    return PatchWords(base, name, w, k);
}
static bool ApplyIpl(uintptr_t base) {
    bool any = false;
    int n = g_cfg.iplIndexLimit;
    if (n > 40) {
        const Ref r[] = {
            {0x33B170, 0xF0002C16, 0x33B178, 0x910F82D6}, {0x33B750, 0xF0002C09, 0x33B754, 0x910F8129},
            {0x33BBA4, 0xF0002C09, 0x33BBA8, 0x910F8129}, {0x33C024, 0xD0002C08, 0x33C028, 0x910F8108},
            {0x33D330, 0xB0002C0A, 0x33D334, 0x910F814A},
        };
        // pembuat cache tabrakan menyimpan satu angka per indeks (asli 64)
        const Word cache[] = {{0x551208, 0x321803E0, 0x52800000u | (uint32_t)(n * 4) << 5}};
        if (Repoint(base, "ipl_index_limit", r, 5, (size_t)n * 8, cache, n > 64)) {
            LimitsSetCount("@8BE3D0", n);
            any = true; Log("Entity index array (IPL teks + biner): 40 -> %d", n);
        }
    }
    n = g_cfg.iplInstLimit;
    if (n > 4096) {
        const Ref r[] = {
            {0x553F04, 0xD000378A, 0x553F08, 0x912DC14A}, {0x5543C0, 0xB000378B, 0x5543C8, 0x912DC16B},
            {0x5543E8, 0xB000378B, 0x5543EC, 0x912DC16B}, {0x554410, 0xB0003795, 0x554414, 0x912DC2B5},
            {0x55459C, 0xB0003793, 0x5545A0, 0x912DC273},
        };
        if (Repoint(base, "ipl_inst_limit", r, 5, (size_t)n * 8, nullptr, 0)) {
            any = true; Log("Baris inst per file IPL: 4096 -> %d", n);
        }
    }
    return any;
}

// ---- Direktori gta3 tambahan (objek khusus), cutscene, baju CJ: 32 byte per file ----
struct Directory { uint8_t* items; int max, count; };
static void (*s_dirNew)(Directory*, int);
static void (*s_dirInit)(Directory*, int, void*);
static uint8_t* s_clothes;
static void DirNew_Hook(Directory* d, int n) {
    if (n == 550) n = g_cfg.specialDir > n ? g_cfg.specialDir : n;
    if (n == 512) n = g_cfg.cutsceneDir > n ? g_cfg.cutsceneDir : n;
    s_dirNew(d, n);
}
static void DirInit_Hook(Directory* d, int n, void* mem) {
    if (n == 550 && s_clothes) { n = g_cfg.clothesDir; mem = s_clothes; }
    s_dirInit(d, n, mem);
}
static bool ApplyDirs() {
    bool any = false;
    if (g_cfg.specialDir > 550 || g_cfg.cutsceneDir > 512)
        if (HookSlot("direktori", 0x846BA8, 0x4CA0C0, (void*)DirNew_Hook, (void**)&s_dirNew)) {
            any = true; Log("Isi direktori: objek khusus 550 -> %d, cutscene 512 -> %d",
                            g_cfg.specialDir > 550 ? g_cfg.specialDir : 550, g_cfg.cutsceneDir > 512 ? g_cfg.cutsceneDir : 512);
        }
    if (g_cfg.clothesDir > 550 && (s_clothes = (uint8_t*)calloc((size_t)g_cfg.clothesDir, 32)) &&
        HookSlot("direktori baju", 0x840A88, 0x4CA124, (void*)DirInit_Hook, (void**)&s_dirInit)) {
        any = true; Log("Isi player.img (baju): 550 -> %d", g_cfg.clothesDir);
    }
    return any;
}
static void DirRow(const char* name, const char* sym) {
    void* var = GameSym(sym);
    Directory *p = nullptr, d;
    if (var && SafeRead(&p, var, sizeof p) && p && SafeRead(&d, p, sizeof d) && d.max > 0 && d.count >= 0 && d.count <= d.max)
        TableRow(name, d.count, d.count, d.max);
}
void DataTable() {
    if (!GameLayoutOk()) return;
    DirRow("Dir objek khusus", "_ZN10CStreaming19ms_pExtraObjectsDirE");
    DirRow("Dir cutscene", "_ZN12CCutsceneMgr15ms_pCutsceneDirE");
    if (HandlingMax()) TableRow("Handling baru", HandlingUsed(), HandlingUsed(), HandlingMax());
}

bool DataApply(uintptr_t base) {
    bool any = ApplyGroups(base);
    if (ApplyZones(base)) any = true;
    if (ApplyCover(base)) any = true;
    if (ApplyMelee(base)) any = true;
    if (ApplyIpl(base))   any = true;
    if (ApplyDirs())      any = true;
    if (HandlingApply(base)) any = true;
    return any;
}
