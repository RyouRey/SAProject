// Kategori 4 - limit FLA tahap D: data yang ikut tersimpan di save game.
//
// Susunan berkas save TIDAK diubah: fungsi Save/Load game tetap mengurus jumlah aslinya (620 pickup, 250 ikon radar, dst).
// Kelebihannya ditulis sebagai satu blok tambahan di ekor berkas, sesudah bagian terakhir yang dibaca game.
// Save lama tetap terbaca, dan save baru tetap bisa dibuka game tanpa library ini (hanya kelebihannya yang hilang).
#include "limitadjustment.h"
#include <stdlib.h>
#include <string.h>

struct Rule { uint32_t off, word; uint8_t mult, shift; };
static const Rule kPickup[] = {
    {0x3E4124, 0x52804D88, 1, 5}, {0x3E4208, 0xF109B29F, 1, 10}, {0x3E4218, 0x52804D89, 1, 5}, {0x3E4330, 0x52804D89, 1, 5},
    {0x3E4344, 0x1109B129, 1, 10}, {0x3E4540, 0x52804D8B, 1, 5}, {0x3E454C, 0x1109B10B, 1, 10}, {0x3E64F0, 0x528AE589, 36, 5},
    {0x3E64F8, 0x52804D88, 1, 5}, {0x3E652C, 0xF109AF7F, 1, 10}, {0x3E6550, 0xF109AF7F, 1, 10}, {0x3E6578, 0xF109AF7F, 1, 10},
    {0x3E6590, 0x7109AF7F, 1, 10}, {0x3E69D4, 0xF109AD5F, 1, 10}, {0x3E7640, 0xF109AD3F, 1, 10}, {0x3E7A44, 0xF109AD5F, 1, 10},
    {0x3E7AC8, 0xF109AD5F, 1, 10}, {0x3E7F4C, 0xF109AD5F, 1, 10}, {0x3E89DC, 0xF109B29F, 1, 10}, {0x3E8D74, 0xF109AD5F, 1, 10},
    {0x3E90BC, 0xF109A93F, 1, 10}, {0x3E917C, 0xF109A91F, 1, 10}, {0x3E9504, 0xF109B2DF, 1, 10}, {0x3E97D0, 0xF109B27F, 1, 10},
    {0x3E9868, 0xF109B27F, 1, 10}, {0x40A530, 0xF109B11F, 1, 10}, {0x41C474, 0xF109B11F, 1, 10}, {0x3E6D38, 0x52804D96, 1, 5},
    {0x3E9374, 0x52804D89, 1, 5}, {0x3E9678, 0x52804D93, 1, 5},
};
static const Rule kCarGen[] = {
    {0x6905CC, 0xF107C29F, 1, 10}, {0x690634, 0xF107CD1F, 1, 10}, {0x690774, 0x52803E88, 1, 5}, {0x690860, 0x52803E89, 1, 5},
};
static const Rule kRadar[] = {
    {0x52314C, 0x52801F48, 1, 5}, {0x527C08, 0x52801F48, 1, 5}, {0x5231F4, 0x7103E41F, 1, 10}, {0x524250, 0xF103EABF, 1, 10},
    {0x5242E4, 0xF103EABF, 1, 10}, {0x5246F8, 0x7103E53F, 1, 10}, {0x52492C, 0x7103E59F, 1, 10}, {0x5249AC, 0xF103E5BF, 1, 10},
    {0x5249BC, 0xF103E5BF, 1, 10}, {0x5277B0, 0xF103EADF, 1, 10}, {0x527A1C, 0x7103E53F, 1, 10}, {0x527A2C, 0x7103E53F, 1, 10},
    {0x527AAC, 0xF103E55F, 1, 10}, {0x527ABC, 0xF103E55F, 1, 10}, {0x527B80, 0x7103E53F, 1, 10}, {0x527B90, 0x7103E53F, 1, 10},
    {0x527C98, 0x7103E51F, 1, 10},
};
template <int N>
static bool ApplyRules(uintptr_t base, const char* name, const Rule (&r)[N], int delta, const Word* more = nullptr, int nMore = 0) {
    Word w[N + 4];
    for (int i = 0; i < N; i++) w[i] = {r[i].off, r[i].word, r[i].word + ((uint32_t)(r[i].mult * delta) << r[i].shift)};
    for (int i = 0; i < nMore; i++) w[N + i] = more[i];
    return PatchWords(base, name, w, N + nMore);
}
static uint8_t* Move(const char* name, uint32_t slot, uint32_t old, size_t bytes) {
    void *mem = calloc(1, bytes), *prev;
    return mem && HookSlot(name, slot, old, mem, &prev) ? (uint8_t*)mem : nullptr;
}

struct Pool { uint8_t* objects; uint8_t* flags; int size, firstFree; };
template <class T> static T* Sym(const char* n) { return (T*)GameSym(n); }

static uint8_t *s_pickups, *s_collected, *s_gens, *s_blips, *s_pieces, *s_hosp, *s_hospHead, *s_hospWhen, *s_pol, *s_polHead, *s_polWhen;
static int s_nPickups = 620, s_nGens = 500, s_nBlips = 250, s_nPieces = 210, s_nRestarts = 10;
static const int kCollected = 100;
static int *s_numPieces, *s_numGens, *s_numJumps;
static uint16_t *s_numHosp, *s_numPol, *s_collectedPos;
static Pool **s_jumpPool, **s_exitPool;
static Peak s_peakPickup, s_peakBlip;

// ---------- Blok tambahan ----------
static const char kMagic[8] = {'L', 'A', 'D', 'J', 'S', 'A', 'V', '1'};
enum { T_PICKUP = 1, T_CARGEN, T_BLIP, T_PIECE, T_JUMP, T_EXIT, T_HOSPITAL, T_POLICE, T_BRAIN, T_MISSION, T_IPL };
struct Head { char magic[8]; uint32_t bytes, sum; };
struct Rec  { uint16_t type, size; int32_t index; }; // diikuti size byte data

static bool (*s_write)(void*, int);
static bool (*s_read)(void*, int);
static uint8_t* s_fence;
static int*     s_bufPos;

static uint8_t* s_out; static uint32_t s_outLen, s_outCap;
static void* Put(int type, int index, const void* data, int size) {
    uint32_t need = s_outLen + (uint32_t)sizeof(Rec) + (uint32_t)size;
    if (need > s_outCap) {
        uint32_t cap = need * 2 + 4096;
        uint8_t* n = (uint8_t*)malloc(cap);
        if (!n) return nullptr;
        if (s_out) { memcpy(n, s_out, s_outLen); free(s_out); }
        s_out = n; s_outCap = cap;
    }
    Rec r = {(uint16_t)type, (uint16_t)size, index};
    memcpy(s_out + s_outLen, &r, sizeof r);
    void* p = memcpy(s_out + s_outLen + sizeof r, data, (size_t)size);
    s_outLen = need;
    return p;
}
static uint32_t Sum(const uint8_t* p, uint32_t n) { uint32_t s = 2166136261u; while (n--) s = (s ^ *p++) * 16777619u; return s; }

static int PoolIndex(Pool* p, const void* obj, int stride) {
    intptr_t d = (const uint8_t*)obj - p->objects;
    if (!obj || d < 0 || d >= (intptr_t)p->size * stride) return -1;
    int i = (int)(d / stride);
    return p->flags[i] & 0x80 ? -1 : i;
}

static void Collect() {
    s_outLen = 0;
    for (int i = 620; i < s_nPickups; i++) {
        uint8_t* p = s_pickups + i * 36;
        if (!p[0x20]) continue;
        uint8_t* c = (uint8_t*)Put(T_PICKUP, i, p, 36);
        static const uint8_t none[8] = {};
        if (c && memcmp(c + 4, none, 8)) { memset(c + 4, 0, 8); c[0x21] &= 0xF7; } // objeknya dibuat ulang, sama seperti CPickups::Load
    }
    for (int i = 500; i < s_nGens; i++) {
        uint8_t* g = s_gens + i * 32;
        if (!g[0x1C] && g[0x1D]) Put(T_CARGEN, i, g, 32); // yang berasal dari IPL tidak disimpan, sama seperti game
    }
    const uint8_t* mission = Sym<uint8_t>("IsMissionSave");
    for (int i = 250; i < s_nBlips; i++) {
        uint8_t* b = s_blips + i * 48;
        uint16_t f; memcpy(&f, b + 0x29, 2);
        if (!(f & 2)) continue;
        if (!(mission && *mission) && (f & 0x3800) != 0x1000) continue; // di luar misi, game hanya menyimpan ikon bertitik tetap
        uint8_t* c = (uint8_t*)Put(T_BLIP, i, b, 48);
        if (!c) continue;
        void* door; memcpy(&door, b + 0x20, 8);
        int64_t idx = s_exitPool && *s_exitPool ? PoolIndex(*s_exitPool, door, 64) + 1 : 0;
        memcpy(c + 0x20, &idx, 8);
    }
    if (s_pieces) for (int i = 210; i < *s_numPieces && i < s_nPieces; i++) Put(T_PIECE, i, s_pieces + i * 32, 32);
    if (s_jumpPool && *s_jumpPool)
        for (int i = 256; i < (*s_jumpPool)->size; i++)
            if (!((*s_jumpPool)->flags[i] & 0x80)) Put(T_JUMP, i, (*s_jumpPool)->objects + i * 68, 68);
    if (s_exitPool && *s_exitPool) {
        Pool* p = *s_exitPool;
        for (int i = 455; i < p->size; i++) {
            if (p->flags[i] & 0x80) continue;
            void* link; memcpy(&link, p->objects + i * 64 + 0x38, 8);
            int16_t v[2] = {*(int16_t*)(p->objects + i * 64 + 0x30), (int16_t)PoolIndex(p, link, 64)};
            Put(T_EXIT, i, v, 4);
        }
    }
    auto restarts = [](int type, uint8_t* at, uint8_t* head, uint8_t* when, uint16_t* n) {
        if (at) for (int i = 10; i < *n && i < s_nRestarts; i++) {
            uint8_t v[20];
            memcpy(v, at + i * 12, 12); memcpy(v + 12, head + i * 4, 4); memcpy(v + 16, when + i * 4, 4);
            Put(type, i, v, 20);
        }
    };
    int nBrains;
    if (uint8_t* b = ScmBrains(&nBrains))
        for (int i = 70; i < nBrains; i++) if (*(int16_t*)(b + i * 20) != -1) Put(T_BRAIN, i, b + i * 20, 20);
    uint8_t* m; // ekor kode misi yang sedang berjalan
    for (int at = 0, n = ScmMissionExtra(&m); at < n; at += 32768) Put(T_MISSION, at, m + at, n - at < 32768 ? n - at : 32768);
    uint8_t ipl[19];
    for (int i = IplSaveNext(256, ipl); i >= 0; i = IplSaveNext(i + 1, ipl)) Put(T_IPL, i, ipl, 19);
    restarts(T_HOSPITAL, s_hosp, s_hospHead, s_hospWhen, s_numHosp);
    restarts(T_POLICE, s_pol, s_polHead, s_polWhen, s_numPol);
}

static int Restore(const uint8_t* p, uint32_t n) {
    int used = 0, lost = 0;
    while (n >= sizeof(Rec)) {
        Rec r; memcpy(&r, p, sizeof r); p += sizeof r; n -= (uint32_t)sizeof r;
        if (r.size > n) break;
        int i = r.index; bool ok = false;
        auto fits = [&](const void* arr, int first, int count, int size) { return ok = arr && i >= first && i < count && r.size == size; };
        switch (r.type) {
        case T_PICKUP: if (fits(s_pickups, 620, s_nPickups, 36)) memcpy(s_pickups + i * 36, p, 36); break;
        case T_CARGEN: if (fits(s_gens, 500, s_nGens, 32)) { memcpy(s_gens + i * 32, p, 32); ++*s_numGens; } break;
        case T_BLIP:
            if (fits(s_blips, 250, s_nBlips, 48)) {
                uint8_t* b = s_blips + i * 48;
                memcpy(b, p, 48);
                int64_t idx; memcpy(&idx, p + 0x20, 8);
                void* door = nullptr;
                Pool* e = s_exitPool ? *s_exitPool : nullptr;
                if (e && idx > 0 && idx <= e->size && !(e->flags[idx - 1] & 0x80)) door = e->objects + (idx - 1) * 64;
                memcpy(b + 0x20, &door, 8);
            }
            break;
        case T_PIECE: if (fits(s_pieces, 210, s_nPieces, 32)) { memcpy(s_pieces + i * 32, p, 32); if (*s_numPieces <= i) *s_numPieces = i + 1; } break;
        case T_JUMP: {
            Pool* j = s_jumpPool ? *s_jumpPool : nullptr;
            if (j && fits(j->objects, 256, j->size, 68) && (ok = (j->flags[i] & 0x80) != 0)) {
                j->flags[i] = 1; memcpy(j->objects + i * 68, p, 68); ++*s_numJumps;
            }
            break;
        }
        case T_EXIT: {
            Pool* e = s_exitPool ? *s_exitPool : nullptr;
            if (e && fits(e->objects, 455, e->size, 4) && (ok = !(e->flags[i] & 0x80))) {
                int16_t v[2]; memcpy(v, p, 4);
                void* link = v[1] >= 0 && v[1] < e->size && !(e->flags[v[1]] & 0x80) ? e->objects + v[1] * 64 : nullptr;
                memcpy(e->objects + i * 64 + 0x30, &v[0], 2);
                memcpy(e->objects + i * 64 + 0x38, &link, 8);
            }
            break;
        }
        case T_BRAIN: {
            int count; uint8_t* b = ScmBrains(&count);
            if (fits(b, 70, count, 20)) memcpy(b + i * 20, p, 20);
            break;
        }
        case T_IPL: ok = r.size == 19 && IplRestore(p); break;
        case T_MISSION: {
            int room; uint8_t* m = ScmMissionSpace(&room);
            if ((ok = m && i >= 0 && i <= room && r.size <= room - i)) memcpy(m + i, p, r.size);
            break;
        }
        case T_HOSPITAL: case T_POLICE: {
            bool h = r.type == T_HOSPITAL;
            uint16_t* c = h ? s_numHosp : s_numPol;
            if (fits(h ? s_hosp : s_pol, 10, s_nRestarts, 20)) {
                memcpy((h ? s_hosp : s_pol) + i * 12, p, 12);
                memcpy((h ? s_hospHead : s_polHead) + i * 4, p + 12, 4);
                memcpy((h ? s_hospWhen : s_polWhen) + i * 4, p + 16, 4);
                if (*c <= i) *c = (uint16_t)(i + 1);
            }
            break;
        }
        }
        ok ? used++ : lost++;
        p += r.size; n -= r.size;
    }
    if (lost) Log("!  Save: %d data tambahan tidak muat (limit diturunkan?)", lost);
    return used;
}

static void (*s_saveBriefs)();
static void SaveBriefs_Hook() {
    s_saveBriefs();
    uint8_t fence = *s_fence;
    *s_fence = 0;
    Collect();
    Head h; memcpy(h.magic, kMagic, 8); h.bytes = s_outLen; h.sum = Sum(s_out, s_outLen);
    bool ok = s_write(&h, (int)sizeof h) && (!s_outLen || s_write(s_out, (int)s_outLen));
    // bug bawaan game: bila isi penyangga berhenti di 64997-65000, checksum tidak ditulis dan save dianggap rusak
    static uint8_t pad[8];
    if (ok && *s_bufPos > 64996) s_write(pad, 8);
    *s_fence = fence;
    Log("Save ditulis (data tambahan %u byte)%s", s_outLen, ok ? "" : " - data tambahan GAGAL ditulis");
}

static void (*s_loadBriefs)();
static void LoadBriefs_Hook() {
    s_loadBriefs();
    uint8_t fence = *s_fence;
    *s_fence = 0;
    Head h;
    Log("Save dimuat");
    if (s_read(h.magic, 8) && !memcmp(h.magic, kMagic, 8) && s_read(&h.bytes, 8)) { // selain itu: save lama, tidak ada tambahan
        uint8_t* d = h.bytes && h.bytes < (4u << 20) ? (uint8_t*)malloc(h.bytes) : nullptr;
        if (d && s_read(d, (int)h.bytes) && Sum(d, h.bytes) == h.sum) Log("Save: %d data tambahan dipulihkan", Restore(d, h.bytes));
        else if (h.bytes) Log("!  Save: data tambahan rusak, dilewati");
        free(d);
    }
    *s_fence = fence;
}

// ---------- Penghitung yang tidak boleh melebihi jumlah asli di bagian save milik game ----------
static bool (*s_savePickups)(); static bool SavePickups_Hook() {
    uint16_t n = *s_collectedPos; if (n >= 20) *s_collectedPos = 0;
    bool r = s_savePickups(); *s_collectedPos = n; return r;
}
static bool (*s_savePieces)(); static bool SavePieces_Hook() {
    int n = *s_numPieces; if (n > 210) *s_numPieces = 210;
    bool r = s_savePieces(); *s_numPieces = n; return r;
}
static bool (*s_saveJumps)(); static bool SaveJumps_Hook() {
    int n = *s_numJumps, first = 0;
    if (Pool* p = *s_jumpPool) for (int i = 0; i < 256 && i < p->size; i++) first += !(p->flags[i] & 0x80);
    *s_numJumps = first;
    bool r = s_saveJumps(); *s_numJumps = n; return r;
}
static bool (*s_saveRestarts)(); static bool SaveRestarts_Hook() {
    uint16_t h = *s_numHosp, p = *s_numPol;
    if (h > 10) *s_numHosp = 10;
    if (p > 10) *s_numPol = 10;
    bool r = s_saveRestarts(); *s_numHosp = h; *s_numPol = p; return r;
}

// ---------- Pool dibuat di Init masing-masing ----------
static void (*s_jumpInit)(); static void JumpInit_Hook() {
    s_jumpInit();
    if (!PoolGrow(*s_jumpPool, 68, 256, g_cfg.stuntJumpLimit)) return;
    const Word w[] = {{0x430748, 0xF104013F, 0xF100013Fu | (uint32_t)g_cfg.stuntJumpLimit << 10}};
    if (*(uint32_t*)(GameBase() + w[0].off) != w[0].value && PatchWords(GameBase(), "stunt_jump_limit", w, 1))
        Log("Stunt jump: 256 -> %d", g_cfg.stuntJumpLimit);
}
static void (*s_exitInit)(); static void ExitInit_Hook() {
    s_exitInit();
    static bool logged;
    if (PoolGrow(*s_exitPool, 64, 455, g_cfg.entryExitLimit) && !logged) { logged = true; Log("Pintu masuk/keluar: 455 -> %d", g_cfg.entryExitLimit); }
}

static int IsCollected_Hook(int id) {
    int* a = (int*)s_collected;
    for (int i = 0; i < kCollected; i++) if (a[i] == id) { a[i] = 0; return 1; }
    return 0;
}

static int UsedPickups() { int n = 0; for (int i = 0; s_pickups && i < s_nPickups; i++) n += s_pickups[i * 36 + 0x20] != 0; return n; }
static int UsedBlips()   { int n = 0; for (int i = 0; s_blips && i < s_nBlips; i++) n += s_blips[i * 48 + 0x29] >> 1 & 1; return n; }
void SaveSecond() {
    if (s_pickups) ReportUsage("Pickup", {UsedPickups(), s_nPickups}, s_peakPickup);
    if (s_blips)   ReportUsage("Ikon radar", {UsedBlips(), s_nBlips}, s_peakBlip);
}
uint8_t* CarGens(int* count, int** used) {
    static uint8_t* original;
    if (!s_gens && !original) original = Sym<uint8_t>("_ZN17CTheCarGenerators17CarGeneratorArrayE");
    *count = s_nGens; *used = s_numGens;
    return s_gens ? s_gens : original;
}
void SaveTable() {
    if (s_pickups) TableRow("Pickup", UsedPickups(), s_peakPickup.used, s_nPickups);
    if (s_blips)   TableRow("Ikon radar", UsedBlips(), s_peakBlip.used, s_nBlips);
}

bool SaveApply(uintptr_t base) {
    s_write     = (bool (*)(void*, int))GameSym("_ZN19CGenericGameStorage21_SaveDataToWorkBufferEPvi");
    s_read      = (bool (*)(void*, int))GameSym("_ZN19CGenericGameStorage23_LoadDataFromWorkBufferEPvi");
    s_fence     = Sym<uint8_t>("UseDataFence");
    s_bufPos    = Sym<int>("_ZN19CGenericGameStorage16ms_WorkBufferPosE");
    s_numPieces = Sym<int>("_ZN10CSetPieces12NumSetPiecesE");
    s_numGens   = Sym<int>("_ZN17CTheCarGenerators18NumOfCarGeneratorsE");
    s_numJumps  = Sym<int>("_ZN17CStuntJumpManager11m_iNumJumpsE");
    s_numHosp   = Sym<uint16_t>("_ZN8CRestart24NumberOfHospitalRestartsE");
    s_numPol    = Sym<uint16_t>("_ZN8CRestart22NumberOfPoliceRestartsE");
    s_collectedPos = Sym<uint16_t>("_ZN8CPickups20CollectedPickUpIndexE");
    s_jumpPool  = Sym<Pool*>("_ZN17CStuntJumpManager17mp_poolStuntJumpsE");
    s_exitPool  = Sym<Pool*>("_ZN17CEntryExitManager17mp_poolEntryExitsE");
    if (!s_write || !s_read || !s_fence || !s_bufPos || !s_numPieces || !s_numGens || !s_numJumps || !s_numHosp || !s_numPol ||
        !s_collectedPos || !s_jumpPool || !s_exitPool) { Log("LEWATI limit save: simbol game tidak lengkap"); return false; }
    const bool any = g_cfg.pickupLimit > 620 || g_cfg.carGenLimit > 500 || g_cfg.radarLimit > 250 || g_cfg.setPieceLimit > 210 ||
                     g_cfg.stuntJumpLimit > 256 || g_cfg.entryExitLimit > 455 || g_cfg.restartLimit > 10 ||
                     g_cfg.scriptBrains > 70 || g_cfg.scmMissionSize > 69000 || (g_cfg.idSystem && g_cfg.iplFiles > 256);
    if (!any) return false;

    // Blok tambahan harus siap lebih dulu. Tanpa itu kelebihannya akan hilang tiap save.
    if (!HookSlot("save: tulis tambahan", 0x843E58, 0x582370, (void*)SaveBriefs_Hook, (void**)&s_saveBriefs)) return false;
    if (!HookSlot("save: baca tambahan", 0x841280, 0x582780, (void*)LoadBriefs_Hook, (void**)&s_loadBriefs)) return true;

    if (g_cfg.pickupLimit > 620) {
        int n = g_cfg.pickupLimit;
        uint8_t* m = Move("pickup", 0x84F818, 0x991AB8, (size_t)n * 36);
        if (m && ApplyRules(base, "pickup_limit", kPickup, n - 620)) {
            s_pickups = m; s_nPickups = n;
            Log("Pickup: 620 -> %d", n);
        }
        const Word w[] = {
            {0x3E415C, 0x52800A02, 0x52800002u | (kCollected * 4) << 5}, {0x3E4244, 0x52800A02, 0x52800002u | (kCollected * 4) << 5},
            {0x3E6474, 0x71004D9F, 0x7100019Fu | (kCollected - 1) << 10}, {0x3E45F4, 0x71004D1F, 0x7100011Fu | (kCollected - 1) << 10},
        };
        void* old;
        // pembaca dan penyimpan baru dipasang dulu, baru batas cincinnya dinaikkan
        if ((s_collected = Move("pickup diambil", 0x84C690, 0x99746C, kCollected * 4)) &&
            HookSlot("pickup: cek diambil", 0x83F668, 0x3E6AB4, (void*)IsCollected_Hook, &old) &&
            HookSlot("pickup: save", 0x8435D0, 0x57F314, (void*)SavePickups_Hook, (void**)&s_savePickups) &&
            PatchWords(base, "pickup diambil", w, 4)) Log("Pickup yang baru diambil: 20 -> %d", kCollected);
    }
    if (g_cfg.carGenLimit > 500) {
        int n = g_cfg.carGenLimit & ~3; // game memprosesnya bergiliran per 4
        uint8_t* m = Move("car generator", 0x84CCB0, 0xCA27B0, (size_t)n * 32);
        if (m && ApplyRules(base, "car_generator_limit", kCarGen, n - 500)) {
            s_gens = m; s_nGens = n; LimitsSetCount("_ZN17CTheCarGenerators18NumOfCarGeneratorsE", n);
            Log("Titik parkir (car generator): 500 -> %d", n);
        }
    }
    if (g_cfg.radarLimit > 250) {
        int n = g_cfg.radarLimit;
        uint8_t* m = Move("ikon radar", 0x84C7D0, 0xC21728, (size_t)n * 48);
        if (m && ApplyRules(base, "radar_limit", kRadar, n - 250)) { s_blips = m; s_nBlips = n; Log("Ikon radar: 250 -> %d", n); }
    }
    if (g_cfg.setPieceLimit > 210) {
        int n = g_cfg.setPieceLimit;
        const Word w[] = {{0x42CCA8, 0x7103453F, 0x7100013Fu | (uint32_t)(n - 1) << 10}};
        if (HookSlot("set piece: save", 0x83F5E0, 0x580934, (void*)SavePieces_Hook, (void**)&s_savePieces)) {
            uint8_t* m = Move("set piece", 0x84C0E8, 0xA00858, (size_t)n * 32);
            if (m && PatchWords(base, "set_piece_limit", w, 1)) {
                s_pieces = m; s_nPieces = n; LimitsSetCount("_ZN10CSetPieces12NumSetPiecesE", n);
                Log("Set piece: 210 -> %d", n);
            }
        }
    }
    if (g_cfg.stuntJumpLimit > 256 &&
        HookSlot("stunt jump: save", 0x8418E8, 0x581440, (void*)SaveJumps_Hook, (void**)&s_saveJumps))
        HookSlot("stunt jump", 0x847C88, 0x430300, (void*)JumpInit_Hook, (void**)&s_jumpInit);
    if (g_cfg.entryExitLimit > 455) HookSlot("pintu", 0x844498, 0x3C9D1C, (void*)ExitInit_Hook, (void**)&s_exitInit);
    if (g_cfg.restartLimit > 10 && HookSlot("restart: save", 0x8496D0, 0x57F5A8, (void*)SaveRestarts_Hook, (void**)&s_saveRestarts)) {
        size_t n = (size_t)g_cfg.restartLimit; // game tidak memeriksa batasnya sama sekali
        uint8_t* a = Move("rumah sakit", 0x851010, 0x99A3FC, n * 12);      uint8_t* b = Move("rumah sakit: arah", 0x84BCE0, 0x99A474, n * 4);
        uint8_t* c = Move("rumah sakit: syarat", 0x84DA58, 0x99A49C, n * 4); uint8_t* d = Move("kantor polisi", 0x84CBC0, 0x99A4C4, n * 12);
        uint8_t* e = Move("kantor polisi: arah", 0x84CC70, 0x99A53C, n * 4); uint8_t* f = Move("kantor polisi: syarat", 0x84DC98, 0x99A564, n * 4);
        if (a && b && c && d && e && f) {
            s_hosp = a; s_hospHead = b; s_hospWhen = c; s_pol = d; s_polHead = e; s_polWhen = f; s_nRestarts = (int)n;
            LimitsSetCount("_ZN8CRestart24NumberOfHospitalRestartsE", (int)n); LimitsSetCount("_ZN8CRestart22NumberOfPoliceRestartsE", (int)n);
            Log("Titik muncul kembali (rumah sakit, polisi): 10 -> %d", (int)n);
        }
    }
    return true;
}
