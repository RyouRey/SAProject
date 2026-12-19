// Kategori 4 - limit FLA tahap E: berkas IPL biner di IMG (asli 256).
//
// Tiap benda di dunia menyimpan nomor berkas IPL asalnya dalam 1 byte (+0x4A), begitu juga tiap titik parkir (+0x1C).
// Byte kedua dititipkan di tempat yang tidak dipakai game: +0x5B di benda dan +0x1E di titik parkir.
// Byte pertama sengaja tidak pernah 0 untuk nomor IPL apa pun, karena di banyak tempat game mengartikan 0 sebagai
// "bukan dari IPL biner". Nomor di bawah 256 ditulis persis seperti aslinya.
#include "limitadjustment.h"
#include <string.h>

struct IplDef {
    float   box[4];
    char    name[18];
    int16_t building[2], dummy[2], related; // pertama & terakhir
    uint8_t interior, loaded, required, ignore, farAway, dynamic;
};
static_assert(sizeof(IplDef) == 52 && __builtin_offsetof(IplDef, loaded) == 0x2D, "IplDef");
struct Pool { uint8_t* objects; uint8_t* flags; int size, firstFree; };

static int s_count = 256, s_loading; // s_loading = IPL yang bendanya sedang dibuat
static int s_carHigh = -1;
static Pool **s_ipls, **s_buildings, **s_dummies, **s_objects;
static int* s_cacheState;
static void (*s_init)(), (*s_removeEntity)(void*), (*s_addEntity)(void*), (*s_request)(int), (*s_remove)(int);
static int  (*s_add)(const char*);
static bool (*s_load)(int, uint8_t*, int);
static void *(*s_instText)(const char*), *(*s_instBin)(void*, const char*);
static void (*s_updateDummy)(uint8_t*, uint8_t*), (*s_setCache)(int, const void*);
static void (*s_loadCar)(void*, int), (*s_carOn)(uint8_t*);

static uint8_t Low(int id)  { return (uint8_t)(id < 256 ? id : 1 + (id - 256) % 255); }
static uint8_t High(int id) { return (uint8_t)(id < 256 ? 0 : 1 + (id - 256) / 255); }
static int Id(uint8_t low, uint8_t high) { return !low || !high ? low : 256 + (high - 1) * 255 + low - 1; }
static int EntityIpl(const uint8_t* e) { return Id(e[0x4A], e[0x5B]); }

static IplDef* Def(int id) {
    Pool* p = s_ipls ? *s_ipls : nullptr;
    return p && id >= 0 && id < p->size && !(p->flags[id] & 0x80) ? (IplDef*)p->objects + id : nullptr;
}

static void Init_Hook() {
    s_init();
    static bool logged;
    if (PoolGrowCopy(*s_ipls, 52, 256, s_count) && !logged) { logged = true; Log("File IPL biner: 256 -> %d", s_count); }
}

static int Add_Hook(const char* name) {
    Pool* p = *s_ipls;
    bool room = false;
    for (int i = 0; i < p->size && !room; i++) room = p->flags[i] & 0x80;
    if (!room) { // aslinya langsung crash
        static bool told;
        if (!told) Log("!  IPL biner penuh (%d), %s dan sesudahnya dilewati. Naikkan ipl_files", p->size, name);
        told = true;
        return 0;
    }
    int id = s_add(name);
    if (id >= 256 && s_cacheState && *s_cacheState == 2) { // CINFO.BIN hanya mengenal 256 IPL
        *s_cacheState = 0;
        Log("CINFO.BIN tidak dipakai karena ada lebih dari 256 IPL biner");
    }
    return id;
}

// ---- Benda ----
static bool Load_Hook(int id, uint8_t* data, int size) {
    int before = s_loading;
    s_loading = id;
    bool r = s_load(id, data, size);
    s_loading = before;
    return r;
}
static void* Mark(void* e) {
    if (e && s_loading > 0) { ((uint8_t*)e)[0x4A] = Low(s_loading); ((uint8_t*)e)[0x5B] = High(s_loading); }
    return e;
}
static void* InstText_Hook(const char* line)           { return Mark(s_instText(line)); }
static void* InstBin_Hook(void* inst, const char* name) { return Mark(s_instBin(inst, name)); }

static void Widen(int16_t* range, int i) {
    if (i < range[0]) range[0] = (int16_t)i;
    if (i > range[1]) range[1] = (int16_t)i;
}
static void Include_Hook(int, uint8_t* e) {
    IplDef* d = Def(EntityIpl(e));
    int type = e[0x5A] & 7;
    if (!d || (type != 1 && type != 5)) return;
    Widen(type == 1 ? d->building : d->dummy, (int)((e - (type == 1 ? *s_buildings : *s_dummies)->objects) / 96));
}
// Objek yang dikembalikan menjadi dummy. Aslinya membaca penyimpan IPL memakai byte pertama saja.
static void UpdateDummy_Hook(uint8_t* dummy, uint8_t* obj) {
    uint8_t low = obj[0x4A];
    IplDef* d = low ? Def(EntityIpl(obj)) : nullptr;
    obj[0x4A] = 0;
    s_updateDummy(dummy, obj);
    obj[0x4A] = low;
    if (!d || !d->ignore) return;
    const uint64_t keep = 1u << 9 | 1u << 7 | 1u;
    uint64_t a, b;
    memcpy(&a, dummy + 0x28, 8); memcpy(&b, obj + 0x28, 8);
    a = (a & ~keep) | (b & keep);
    memcpy(dummy + 0x28, &a, 8);
}

static void Delete(uint8_t* e) {
    s_removeEntity(e);
    (*(void (***)(void*))e)[1](e); // destruktor yang sekaligus membebaskan
}
static void DeleteRange(Pool* p, const int16_t* range, int id) {
    for (int i = range[0]; i <= range[1]; i++) {
        uint8_t* e = p->objects + (intptr_t)i * 96;
        if (!(p->flags[i] & 0x80) && EntityIpl(e) == id) Delete(e);
    }
}
static void Remove_Hook(int id) {
    IplDef* d = Def(id);
    if (!d) return;
    d->loaded = 0;
    DeleteRange(*s_buildings, d->building, id);
    Pool* o = *s_objects;
    for (int i = 0; i < o->size; i++) {
        uint8_t* e = o->objects + (intptr_t)i * 544;
        if ((o->flags[i] & 0x80) || EntityIpl(e) != id) continue;
        void* dummy; memcpy(&dummy, e + 0x1E8, 8);
        if (dummy) s_addEntity(dummy);
        Delete(e);
    }
    DeleteRange(*s_dummies, d->dummy, id);
    int n, *used;
    uint8_t* g = CarGens(&n, &used);
    for (int i = 0; i < n; i++, g += 32)
        if (Id(g[0x1C], g[0x1E]) == id) { g[0x1C] = g[0x1D] = g[0x1E] = 0; --*used; }
}

// ---- Titik parkir ----
static void LoadCar_Hook(void* file, int id) {
    s_carHigh = High(id);
    s_loadCar(file, Low(id));
    s_carHigh = -1;
}
static void CarOn_Hook(uint8_t* g) {
    if (s_carHigh >= 0) g[0x1E] = (uint8_t)s_carHigh;
    s_carOn(g);
}

static void SetCache_Hook(int id, const void* def) { if (id < 256) s_setCache(id, def); }

// ---- Save: aslinya menulis 1 byte untuk slot 1-255. Sisanya lewat blok tambahan, dicari menurut nama ----
int IplSaveNext(int i, uint8_t* out) {
    for (i = i < 256 ? 256 : i; i < s_count; i++)
        if (IplDef* d = Def(i)) {
            out[0] = d->loaded && d->ignore;
            memcpy(out + 1, d->name, 18);
            return i;
        }
    return -1;
}
bool IplRestore(const uint8_t* in) {
    if (s_count <= 256 || !s_request || !s_remove) return false;
    for (int i = 1; i < s_count; i++) {
        IplDef* d = Def(i);
        if (!d || strncmp(d->name, (const char*)in + 1, 18)) continue;
        if (in[0]) s_request(i);
        else if (d->loaded && d->ignore) s_remove(i);
        return true;
    }
    return false;
}

// ---- Pemasangan ----
struct Slot { const char* name; uint32_t slot, old; void* to; void** orig; };
static void* s_unused;
static const Slot s_slots[] = {
    {"IPL: mulai",        0x8443A8, 0x33ADC8, (void*)Init_Hook,        (void**)&s_init},
    {"IPL: daftar",       0x841D38, 0x33AED8, (void*)Add_Hook,         (void**)&s_add},
    {"IPL: muat",         0x83E168, 0x33B5F4, (void*)Load_Hook,        (void**)&s_load},
    {"IPL: lepas",        0x847F70, 0x33B320, (void*)Remove_Hook,      &s_unused},
    {"IPL: catat benda",  0x83EB68, 0x33C034, (void*)Include_Hook,     &s_unused},
    {"IPL: benda teks",   0x849898, 0x4D206C, (void*)InstText_Hook,    (void**)&s_instText},
    {"IPL: benda biner",  0x849D58, 0x4D20FC, (void*)InstBin_Hook,     (void**)&s_instBin},
    {"IPL: dummy",        0x848570, 0x53B32C, (void*)UpdateDummy_Hook, (void**)&s_updateDummy},
    {"IPL: cache",        0x847808, 0x551910, (void*)SetCache_Hook,    (void**)&s_setCache},
    {"IPL: titik parkir", 0x841ED0, 0x4D25F0, (void*)LoadCar_Hook,     (void**)&s_loadCar},
    {"IPL: parkir aktif", 0x83FAB0, 0x68F52C, (void*)CarOn_Hook,       (void**)&s_carOn},
};

// Kapasitas 256 (cmp) -> count; IplStore::Save/Load sengaja tetap 256 supaya save lama dan baru saling cocok
static const struct { uint32_t off, word; } kCap[] = {
    {0x33B028, 0xF104027F}, {0x33B104, 0xF104027F}, {0x33B228, 0xF104027F}, {0x33CCCC, 0xF104031F}, {0x33CE90, 0xF10402FF},
    {0x33CF84, 0xF10402BF}, {0x33D1D0, 0xF104027F}, {0x33D064, 0xF103FD3F}, {0x33D084, 0x7103FD3F}, {0x33D0AC, 0xF103F93F},
    {0x33D0CC, 0xF103F93F}, {0x394524, 0x7104011F}, {0x395260, 0x7103FC1F},
};
static const uint32_t kNop = 0xD503201F, kPltRemove = 0x22DD80;
static uint32_t Bl(uint32_t at, uint32_t to) { return 0x94000000u | ((to - at) / 4 & 0x3FFFFFF); }

int IplPrepare(uintptr_t base, int extra, Word* w) { // jumlah kata yang harus ikut ditulis, atau -1
    s_ipls      = (Pool**)GameSym("_ZN9CIplStore8ms_pPoolE");
    s_buildings = (Pool**)GameSym("_ZN6CPools16ms_pBuildingPoolE");
    s_dummies   = (Pool**)GameSym("_ZN6CPools13ms_pDummyPoolE");
    s_objects   = (Pool**)GameSym("_ZN6CPools14ms_pObjectPoolE");
    s_removeEntity = (void (*)(void*))GameSym("_ZN6CWorld6RemoveEP7CEntity");
    s_addEntity    = (void (*)(void*))GameSym("_ZN6CWorld3AddEP7CEntity");
    s_request = (void (*)(int))GameSym("_ZN9CIplStore20RequestIplAndIgnoreEi");
    s_remove  = (void (*)(int))GameSym("_ZN9CIplStore18RemoveIplAndIgnoreEi");
    s_cacheState = (int*)GameSym("_ZN9CColAccel13m_iCacheStateE");
    if (!s_ipls || !s_buildings || !s_dummies || !s_objects || !s_removeEntity || !s_addEntity) return -1;
    for (auto& s : s_slots)
        if (*(uintptr_t*)(base + s.slot) != base + s.old) { Log("LEWATI ipl_files: %s sudah diubah pihak lain", s.name); return -1; }
    int n = 0;
    for (auto& c : kCap) w[n++] = {c.off, c.word, c.word + ((uint32_t)extra << 10)};
    w[n++] = {0x33B07C, 0x940000A9, Bl(0x33B07C, kPltRemove)}; // panggilan langsung -> lewat tabel supaya kena hook
    w[n++] = {0x33B278, 0x9400002A, Bl(0x33B278, kPltRemove)};
    w[n++] = {0x33B7F8, 0x39012AB4, kNop}; // nomornya sudah ditulis Mark()
    w[n++] = {0x33B9DC, 0x39012AF4, kNop};
    w[n++] = {0x33BC5C, 0x39012A93, kNop};
    w[n++] = {0x33BE74, 0x39012AB3, kNop};
    // dummy <-> objek: salin +0x4A (2 byte: nomor dan kode area) dan +0x5B
    w[n++] = {0x53B26C, 0x39412A80, 0x79409688}; // ldrh w8,[x20,#0x4a]
    w[n++] = {0x53B274, 0x39012A60, 0x79009668}; // strh w8,[x19,#0x4a]
    w[n++] = {0x53B278, 0x39412E88, 0x39416E88}; // ldrb w8,[x20,#0x5b]
    w[n++] = {0x53B27C, 0x39012E68, 0x39016E68}; // strb w8,[x19,#0x5b]
    w[n++] = {0x53BD48, 0x39412A88, 0x79409688};
    w[n++] = {0x53BD50, 0x39012A68, 0x79009668};
    w[n++] = {0x53BD54, 0x39412E88, 0x39416E88};
    w[n++] = {0x53BD58, 0x39012E68, 0x39016E68};
    return n;
}
void IplInstall(int extra) {
    s_count = 256 + extra;
    for (auto& s : s_slots) HookSlot(s.name, s.slot, s.old, s.to, s.orig);
}
