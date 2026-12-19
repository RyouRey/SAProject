// Kategori 4 - limit FLA tahap D bagian 2: script (main.scm).
//
// Memori script = bagian MAIN (270000 byte di versi Android) lalu satu misi (69000 byte). Letak misi ikut tersimpan
// di save yang dibuat di tengah misi, jadi ukuran MAIN hanya berubah bila diminta lewat .ini.
#include "limitadjustment.h"
#include <stdlib.h>
#include <string.h>

struct Rule { uint32_t off, word; uint8_t mult, shift; };
static const Rule kCleanup[] = {
    {0x33CC44, 0xF10962DF, 8, 10}, {0x3A5D8C, 0xF10962DF, 8, 10}, {0x3EF7D4, 0x3909601F, 8, 10}, {0x3EF7E0, 0xF109611F, 8, 10},
    {0x3EFAE0, 0x39496008, 8, 10}, {0x3EFAE8, 0x39096008, 8, 10}, {0x3EFC40, 0x394962A8, 8, 10}, {0x3EFC48, 0x390962A8, 8, 10},
    {0x3F2BB8, 0x3909613F, 8, 10}, {0x3F2BC4, 0xF109611F, 8, 10}, {0x3F55A8, 0x394962E8, 8, 10}, {0x3F55B0, 0x390962E8, 8, 10},
    {0x3F5CAC, 0x394962E8, 8, 10}, {0x3F5CB4, 0x390962E8, 8, 10}, {0x3F62E0, 0x39496109, 8, 10}, {0x3F62EC, 0x39096109, 8, 10},
    {0x3F6868, 0x394962C8, 8, 10}, {0x3F6870, 0x390962C8, 8, 10}, {0x3F6E74, 0x39496188, 8, 10}, {0x3F6E7C, 0x39096188, 8, 10},
    {0x3F7194, 0x39496109, 8, 10}, {0x3F719C, 0x39096109, 8, 10}, {0x3F726C, 0x39496109, 8, 10}, {0x3F7274, 0x39096109, 8, 10},
    {0x3EF808, 0x71012D3F, 1, 10}, {0x3EFA84, 0x71012D1F, 1, 10}, {0x3EFAC4, 0x71012D5F, 1, 10}, {0x3EFC54, 0x71012D1F, 1, 10},
    {0x3F063C, 0x71012D1F, 1, 10}, {0x3F55C0, 0x71012D1F, 1, 10}, {0x3F5CC4, 0x71012D1F, 1, 10}, {0x3F62C4, 0x71012D9F, 1, 10},
    {0x3F6880, 0x71012D1F, 1, 10}, {0x3F6E88, 0x71012D1F, 1, 10}, {0x3F6FDC, 0x71012D9F, 1, 10}, {0x3F7174, 0x71012D9F, 1, 10},
    {0x3F71FC, 0x71012D7F, 1, 10}, {0x3F7250, 0x71012D7F, 1, 10},
};
static const Rule kBrain[] = {
    {0x3F9218, 0xF115E11F, 20, 10}, {0x3F9260, 0xF115E11F, 20, 10}, {0x3F9290, 0x7101159F, 1, 10}, {0x3F9320, 0x7101159F, 1, 10},
    {0x3F941C, 0xF1011ADF, 1, 10}, {0x3F998C, 0xF1011A7F, 1, 10}, {0x3F99FC, 0xF1011ADF, 1, 10}, {0x3F9A80, 0xF1011ABF, 1, 10},
    {0x3F9B38, 0xF1011ABF, 1, 10}, {0x3F9BB8, 0xF1011ABF, 1, 10}, {0x3F9C60, 0xF1011AFF, 1, 10},
};
template <int N>
static bool ApplyRules(uintptr_t base, const char* name, const Rule (&r)[N], int delta) {
    Word w[N];
    for (int i = 0; i < N; i++) w[i] = {r[i].off, r[i].word, r[i].word + ((uint32_t)(r[i].mult * delta) << r[i].shift)};
    return PatchWords(base, name, w, N);
}
static uint8_t* Move(const char* name, uint32_t slot, uint32_t old, size_t bytes) {
    void *mem = calloc(1, bytes), *prev;
    return mem && HookSlot(name, slot, old, mem, &prev) ? (uint8_t*)mem : nullptr;
}

static const int kMain = 270000, kMission = 69000, kBrains = 70;
static uint8_t *s_space, *s_brains, *s_cleanup, *s_scripts;
static int s_main = kMain, s_mission = kMission, s_nBrains = kBrains, s_nCleanup, s_nScripts, s_peakCleanup, s_peakScripts;

// Pasangan movz/movk: angka 32-bit dipecah dua
struct Pair { uint32_t lo, loWord, hi, hiWord; int kind; }; // kind: 0 = MAIN, 1 = MAIN + setengah misi, 2 = total, 3 = misi
static const Pair kPairs[] = {
    {0x3F2CE0, 0x5283D602, 0x3F2CE4, 0x72A00082, 0},
    {0x3F2D54, 0x5283D602, 0x3F2D58, 0x72A00082, 0},
    {0x41A658, 0x5283D609, 0x41A65C, 0x72A00089, 0},
    {0x41AC50, 0x5283D608, 0x41AC5C, 0x72A00088, 0},
    {0x41ACE0, 0x5283D608, 0x41ACE4, 0x72A00088, 0},
    {0x41AD58, 0x5283D609, 0x41AD5C, 0x72A00089, 0},
    {0x57E0F0, 0x5283D609, 0x57E0FC, 0x72A00089, 0},
    {0x57EC48, 0x5283D60A, 0x57EC54, 0x72A0008A, 0},
    {0x57ED10, 0x5283D608, 0x57ED14, 0x72A00088, 0},
    {0x57E0F4, 0x5294AE8A, 0x57E100, 0x72A0008A, 1},
    {0x57EC4C, 0x5294AE89, 0x57EC58, 0x72A00089, 1},
    {0x3F2AD4, 0x52858702, 0x3F2AD8, 0x72A000A2, 2},
    {0x41A660, 0x5281B102, 0x41A668, 0x72A00022, 3},
    {0x41ACB4, 0x5281B102, 0x41ACB8, 0x72A00022, 3},
    {0x41AD60, 0x5281B102, 0x41AD68, 0x72A00022, 3},
};
static bool ApplySpace(uintptr_t base) {
    int m = g_cfg.scmMainSize > kMain ? g_cfg.scmMainSize & ~3 : kMain;
    int s = g_cfg.scmMissionSize > kMission ? g_cfg.scmMissionSize & ~3 : kMission;
    if (m == kMain && s == kMission) return false;
    const int n = (int)(sizeof kPairs / sizeof *kPairs);
    Word w[n * 2];
    for (int i = 0; i < n; i++) {
        const Pair& p = kPairs[i];
        uint32_t v = (uint32_t)(p.kind == 0 ? m : p.kind == 1 ? m + kMission / 2 : p.kind == 2 ? m + s : s);
        w[i * 2]     = {p.lo, p.loWord, 0x52800000u | (v & 0xFFFF) << 5 | (p.loWord & 31)};
        w[i * 2 + 1] = {p.hi, p.hiWord, 0x72A00000u | (v >> 16) << 5 | (p.hiWord & 31)};
    }
    uint8_t* mem = Move("memori script", 0x84A0F0, 0x9A2038, (size_t)(m + s) + 64);
    if (!mem || !PatchWords(base, "ukuran script", w, n * 2)) return false;
    s_space = mem; s_main = m; s_mission = s;
    LimitsSetCount("_ZN11CTheScripts14MainScriptSizeE", m);
    LimitsSetCount("_ZN11CTheScripts24LargestMissionScriptSizeE", s);
    Log("Memori script: MAIN %d -> %d byte, misi %d -> %d byte", kMain, m, kMission, s);
    return true;
}

// Dipakai save.cpp
int ScmMissionExtra(uint8_t** at) { // byte misi yang tidak muat di bagian save milik game
    uint8_t* running = (uint8_t*)GameSym("_ZN11CTheScripts29bAlreadyRunningAMissionScriptE");
    int* largest = (int*)GameSym("_ZN11CTheScripts24LargestMissionScriptSizeE");
    if (!s_space || !running || !*running || !largest) return 0;
    int n = (*largest < s_mission ? *largest : s_mission) - kMission;
    *at = s_space + s_main + kMission;
    return n > 0 ? n : 0;
}
uint8_t* ScmMissionSpace(int* size) { *size = s_space ? s_mission - kMission : 0; return s_space ? s_space + s_main + kMission : nullptr; }
uint8_t* ScmBrains(int* count) { *count = s_nBrains; return s_brains; }

void ScmTable() {
    if (s_cleanup) {
        int n = s_cleanup[s_nCleanup * 8];
        if (n > s_peakCleanup) s_peakCleanup = n;
        TableRow("Cleanup misi", n, s_peakCleanup, s_nCleanup);
    }
    if (s_scripts) {
        int n = 0;
        for (int i = 0; i < s_nScripts; i++) n += s_scripts[i * 304 + 0x114] != 0; // bIsActive
        if (n > s_peakScripts) s_peakScripts = n;
        TableRow("Script aktif", n, s_peakScripts, s_nScripts);
    }
    if (s_brains) {
        int n = 0;
        for (int i = 0; i < s_nBrains; i++) n += *(int16_t*)(s_brains + i * 20) != -1;
        TableRow("Script brain", n, n, s_nBrains);
    }
}

// ---- Pengaman memuat save: script dari save yang tidak punya tempat ----
// Save menyimpan nomor slot tiap script yang berjalan. Save yang dibuat saat running_scripts lebih besar (atau saat
// limit ini aktif) bisa berisi slot di atas jumlah slot sekarang. Game tidak memeriksanya: StartNewScript memberi
// null lalu CTheScripts::Load langsung memakainya (crash). Di sini script dipindah ke slot kosong lain; bila tidak ada
// slot kosong sama sekali, script itu dibuang ke tempat penampung agar save tetap bisa dimuat.
static bool s_inLoad;
static int s_moved, s_dropped;
alignas(16) static uint8_t s_spare[304 + 64];
static void (*s_load)();
static uint8_t* (*s_startAt)(uint8_t*, uint16_t);
static uint8_t* (*s_startStreamed)(void*, int);

static uint8_t* Spare() { memset(s_spare, 0, sizeof s_spare); return s_spare; }
static int Slots() { return s_scripts ? s_nScripts : 96; }

static uint8_t* StartAt_Hook(uint8_t* ip, uint16_t index) {
    uint8_t* r = s_startAt(ip, index);
    if (r || !s_inLoad) return r;
    uint8_t** idle = (uint8_t**)GameSym("_ZN11CTheScripts12pIdleScriptsE");
    uint8_t* array = *(uint8_t**)(GameBase() + 0x850CC0);
    if (idle && *idle && array) {
        const long k = (long)((*idle - array) / 304);
        if (k >= 0 && k < Slots() && (r = s_startAt(ip, (uint16_t)k))) {
            s_moved++;
            Log("!  Save: script di slot %d tidak muat (slot sekarang %d), dipindah ke slot %ld", index, Slots(), k);
            return r;
        }
    }
    s_dropped++;
    Log("!  Save: script di slot %d dibuang, semua %d slot sudah terpakai", index, Slots());
    return Spare();
}
static uint8_t* StartStreamed_Hook(void* self, int index) {
    uint8_t* r = s_startStreamed(self, index);
    if (r || !s_inLoad) return r;
    s_dropped++;
    Log("!  Save: script IMG nomor %d tidak bisa dijalankan (belum dimuat atau di luar daftar), dibuang", index);
    return Spare();
}
static void Load_Hook() {
    s_inLoad = true; s_moved = s_dropped = 0;
    Log("Save: memuat script (%d slot script berjalan)", Slots());
    s_load();
    s_inLoad = false;
    if (s_moved || s_dropped) Log("!  Save: %d script dipindah slot, %d script dibuang. Misi yang sedang berjalan di save mungkin perlu diulang", s_moved, s_dropped);
}
static bool GuardApply() {
    void* old;
    if (!HookSlot("save: script dimuat", 0x843EC8, 0x57E500, (void*)Load_Hook, (void**)&s_load)) return false;
    if (!HookSlot("save: slot script", 0x83E068, 0x3F39B4, (void*)StartAt_Hook, (void**)&s_startAt)) return false;
    HookSlot("save: script IMG", 0x844858, 0x3FFA10, (void*)StartStreamed_Hook, (void**)&s_startStreamed);
    (void)old;
    return true;
}

bool ScmApply(uintptr_t base) {
    bool any = GuardApply();
    any = ApplySpace(base) || any;
    int n = g_cfg.runningScripts;
    if (n > 96) {
        const Word w[] = {{0x3F2B18, 0x321B07F5, 0x52800015u | (uint32_t)n << 5}};
        uint8_t* m = Move("script berjalan", 0x850CC0, 0x99AE28, (size_t)n * 304);
        if (m && PatchWords(base, "running_scripts", w, 1)) { s_scripts = m; s_nScripts = n; any = true; Log("Script berjalan: 96 -> %d", n); }
    }
    n = g_cfg.missionCleanup;
    if (n > 75) {
        uint8_t* m = Move("cleanup misi", 0x84C668, 0x9F5C70, (size_t)n * 8 + 8);
        if (m && ApplyRules(base, "mission_cleanup", kCleanup, n - 75)) { s_cleanup = m; s_nCleanup = n; any = true; Log("Cleanup misi: 75 -> %d", n); }
    }
    n = g_cfg.usedObjects;
    if (n > 395) {
        const Word w[] = {{0x3F2DB4, 0x52803169, 0x52800009u | (uint32_t)n << 5}};
        if (Move("objek script", 0x851F88, 0x9F8404, (size_t)n * 28) && PatchWords(base, "used_objects", w, 1)) {
            LimitsSetCount("_ZN11CTheScripts19NumberOfUsedObjectsE", n);
            any = true; Log("Objek yang dipakai script: 395 -> %d", n);
        }
    }
    n = g_cfg.scriptBrains;
    if (n > kBrains) {
        uint8_t* m = Move("script brain", 0x84CCA8, 0x9F613C, (size_t)n * 20);
        if (m) for (int i = 0; i < n; i++) memset(m + i * 20, 0xFF, 4); // -1 = kosong, sampai CTheScripts::Init mengisinya
        if (m && ApplyRules(base, "script_brains", kBrain, n - kBrains)) { s_brains = m; s_nBrains = n; any = true; Log("Script brain: 70 -> %d", n); }
    }
    // Pembacanya memakai indeks 8-bit, jadi 255 adalah batas atasnya. Game tidak memeriksa kelebihannya.
    if (g_cfg.switchCases && Move("switch", 0x84AD18, 0x9FFF54, 256 * 8)) { any = true; Log("Case per switch: 75 -> 255"); }
    return any;
}
