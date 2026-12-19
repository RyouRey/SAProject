// Kategori 4 - handling.cfg: nama handling baru di luar 210 bawaan.
//
// Tabel game tetap utuh di alamat lamanya di dalam blok yang lebih besar. Nama baru diberi ID mulai s_first,
// dipilih cukup jauh supaya tempat datanya (mobil, motor, terbang) yang dihitung game tidak saling menimpa.
// ID di kode game dibaca 1 byte, jadi semua pembacanya diubah ke 2 byte.
#include "limitadjustment.h"
#include <stdlib.h>
#include <string.h>

static const int kOld = 210, kObject = 50724;
static const int kCar = 0x14, kCarSize = 0xE0, kBike = 36692, kBikeSize = 64, kFly = 31524, kFlySize = 88;
static const int kFly0 = 47892, kBoat0 = 50004, kBoatSize = 60;

static int   s_first, s_max, s_used, s_lastWord = -1;
static char (*s_names)[16];
static int16_t* s_prefix;          // nama lama yang jadi awalan nama baru (cara game mencocokkan), -1 = tidak ada
static bool  s_seen[kOld], s_done, s_fullLogged;
static uint8_t *s_obj, *s_boats;
static const char* s_table;        // VehicleNames: 210 x 14 byte
static int      (*s_findWord)(void*, const char*, const char*, int, int);
static int      (*s_getId)(void*, const char*);
static uint8_t* (*s_getFly)(void*, int);
static uint8_t* (*s_getBoat)(void*, int);

int HandlingUsed() { return s_used; }
int HandlingMax()  { return s_max; }

static int Exact(const char* name) {
    for (int i = 0; i < kOld; i++) if (!strncmp(name, s_table + i * 14, 14)) return i;
    return -1;
}
static int Custom(const char* name) {
    for (int i = 0; i < s_used; i++) if (!strncmp(name, s_names[i], 13)) return s_first + i;
    return -1;
}

static int FindWord_Hook(void* self, const char* name, const char* table, int stride, int count) {
    if (table != s_table || count != kOld) return s_findWord(self, name, table, stride, count);
    int id = Exact(name);
    if (id >= 0) { s_seen[id] = true; return s_lastWord = id; }
    if ((id = Custom(name)) >= 0) return s_lastWord = id;
    if (s_used >= s_max) {
        if (!s_fullLogged) { s_fullLogged = true; Log("!! handling.cfg: nama baru melebihi %d, naikkan handling_limit", s_max); }
        return s_lastWord = s_first + s_max; // tempat buangan
    }
    int p = s_findWord(self, name, table, stride, count);
    s_prefix[s_used] = (int16_t)(p < kOld ? p : -1);
    strncpy(s_names[s_used], name, 13);
    Log("handling.cfg: nama baru %s (ID %d)", s_names[s_used], s_first + s_used);
    return s_lastWord = s_first + s_used++;
}

// vehicles.ide dibaca setelah handling.cfg selesai
static int GetId_Hook(void* self, const char* name) {
    s_lastWord = -1;
    if (!s_done) {
        s_done = true;
        for (int i = 0; i < s_used; i++) { // game asli: baris bernama lebih panjang ikut mengisi nama awalannya
            int p = s_prefix[i];
            if (p < 0 || s_seen[p]) continue;
            memcpy(s_obj + kCar + p * kCarSize, s_obj + kCar + (s_first + i) * kCarSize, (size_t)kCarSize);
            *(int*)(s_obj + kCar + p * kCarSize) = p;
            s_seen[p] = true;
        }
    }
    int id = Exact(name);
    if (id < 0) id = Custom(name);
    if (id < 0) { Log("!! handling %s tidak ada di handling.cfg, memakai LANDSTAL", name); id = 0; }
    return id;
}
static uint8_t* GetFly_Hook(void* self, int id) {
    id &= 0xFFFF;
    if (id < s_first) return s_getFly(self, id);
    uint8_t* p = (uint8_t*)self + kFly + id * kFlySize;
    return *(int*)p == id ? p : (uint8_t*)self + kFly0; // tanpa baris $ = data terbang pertama, sama seperti game
}
static uint8_t* GetBoat_Hook(void* self, int id) {
    id &= 0xFFFF;
    if (id < s_first) return s_getBoat(self, id);
    uint8_t* p = s_boats + (id - s_first) * kBoatSize;
    if (s_lastWord == id) { s_lastWord = -1; return p; } // sedang memuat baris % handling.cfg
    return *(int*)p == id ? p : (uint8_t*)self + kBoat0;
}

// ldrb w, [x, #0x7a] -> ldrh: ID handling di model kendaraan
static const struct { uint32_t off, word; } kModelReads[] = {
    {0x3D46F4, 0x3941E908}, {0x3D4F9C, 0x3941E908}, {0x3D8CF0, 0x3941E908}, {0x40839C, 0x3941E908},
    {0x408404, 0x3941E908}, {0x40A6E8, 0x3941E929}, {0x45E3E4, 0x3941EA6A}, {0x45F9F8, 0x3941E815},
    {0x460954, 0x3941E928}, {0x4AFD2C, 0x3941E901}, {0x4B0634, 0x3941E901}, {0x66E5A0, 0x3941EAD7},
    {0x674E28, 0x3941E901}, {0x67D34C, 0x3941EA88}, {0x68145C, 0x3941EAB7}, {0x68CC70, 0x3941EA96},
    {0x68DCB8, 0x3941E908}, {0x69A9BC, 0x3941E901}, {0x69DA6C, 0x3941E908}, {0x69FE5C, 0x3941EA88},
};
// ldrb w, [x] -> ldrh: ID di awal data handling
static const struct { uint32_t off, word; } kDataReads[] = {
    {0x4DD6D8, 0x39400108}, {0x675B28, 0x39400129}, {0x675B58, 0x39400129}, {0x6772A4, 0x39400168},
};

bool HandlingApply(uintptr_t base) {
    int n = g_cfg.handlingLimit;
    if (n <= 0 || !(s_table = (const char*)GameSym("VehicleNames"))) return false;
    // motor harus berakhir sebelum terbang, terbang sebelum mobil (+1 tempat buangan)
    int a = (kBike - kFly + kBikeSize * (n + 1)) / (kFlySize - kBikeSize) + 1;
    int b = (kFly - kCar + kFlySize * (n + 1)) / (kCarSize - kFlySize) + 1;
    s_first = a > b ? a : b;
    if (s_first < 256) s_first = 256;

    s_obj    = (uint8_t*)calloc(1, (size_t)(kCar + (s_first + n + 1) * kCarSize));
    s_boats  = (uint8_t*)calloc((size_t)n + 1, (size_t)kBoatSize);
    s_names  = (char (*)[16])calloc((size_t)n, 16);
    s_prefix = (int16_t*)calloc((size_t)n, sizeof(int16_t));
    if (!s_obj || !s_boats || !s_names || !s_prefix) return false;

    const int nm = (int)(sizeof kModelReads / sizeof *kModelReads), nd = (int)(sizeof kDataReads / sizeof *kDataReads);
    Word w[nm + nd];
    for (int i = 0; i < nm; i++) w[i] = {kModelReads[i].off, kModelReads[i].word, 0x7940F400u | (kModelReads[i].word & 0x3FF)};
    for (int i = 0; i < nd; i++) w[nm + i] = {kDataReads[i].off, kDataReads[i].word, kDataReads[i].word + 0x40000000u};
    if (!PatchWords(base, "handling_limit", w, nm + nd)) return false;

    memcpy(s_obj, (void*)(base + 0xCA6844), (size_t)kObject);
    void* old;
    if (!HookSlot("handling: data", 0x84CFB8, 0xCA6844, s_obj, &old)) return false;
    bool ok = HookSlot("handling: terbang", 0x847FF0, 0x69370C, (void*)GetFly_Hook, (void**)&s_getFly) &&
              HookSlot("handling: kapal", 0x847040, 0x693738, (void*)GetBoat_Hook, (void**)&s_getBoat) &&
              HookSlot("handling: baca nama", 0x83F658, 0x693260, (void*)FindWord_Hook, (void**)&s_findWord) &&
              HookSlot("handling: cari ID", 0x845780, 0x693378, (void*)GetId_Hook, (void**)&s_getId);
    if (!ok) return true; // data sudah pindah dan tetap sah; nama baru saja yang tidak aktif
    s_max = n;
    int g = g_cfg.handlingAnimGroups;
    void* anim = g > 30 ? calloc((size_t)g, 148) : nullptr;
    if (anim) {
        memcpy(anim, (void*)(base + 0xCB33E8), 4440);
        for (int i = 30; i < g; i++) memcpy((uint8_t*)anim + i * 148, (uint8_t*)anim, 148);
        if (HookSlot("handling: grup animasi", 0x84B0F0, 0xCB33E8, anim, &old)) Log("Grup animasi kendaraan: 30 -> %d", g);
    }
    Log("handling.cfg: 210 -> %d nama (ID baru mulai %d)", 210 + n, s_first);
    return true;
}
