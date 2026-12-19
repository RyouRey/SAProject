// Kategori 4 - limit FLA tahap E: bayangan real-time (asli 40 slot, 12 terlihat).
//
// Daftarnya tertanam di dalam objek pengelola (g_realTimeShadowMan +0x08), tepat sebelum dua kamera bantu yang dipakai
// kode lain. Maka objeknya dibiarkan di tempat, dan hanya daftarnya yang dipindah: semua fungsi yang menyentuh daftar
// itu ditulis ulang di sini. Aslinya bayangan urutan ke-13 dan seterusnya selalu dipudarkan sampai hilang, jadi batas
// yang terasa di layar adalah 12, bukan 40.
#include "limitadjustment.h"
#include <stdlib.h>
#include <string.h>

struct Camera { uint8_t* cam; void* texture; };
struct Shadow {            // CRealTimeShadow, 80 byte
    uint8_t* owner;        // CPhysical
    uint8_t  wanted;       // diminta frame ini
    int8_t   alpha;        // 0-100
    Camera*  camera;
    uint8_t  keep, p0[3];
    int      blur;
    uint8_t  gradient, p1[3];
    int      kind;
    void*    light;
    float    spheres[8];
};
static_assert(sizeof(Shadow) == 80 && __builtin_offsetof(Shadow, light) == 0x28, "CRealTimeShadow");

static const int kMax = 200;
static Shadow* s_list[kMax]; // 0 = khusus pemain
static int s_count, s_visible;
static Peak s_peakUsed, s_peakShown;
static volatile int s_used, s_shown;

static void (*s_create)(void*, int, bool, int, bool), (*s_destroyCam)(void*), (*s_gradient)(void*), (*s_update)(void*);
static void* (*s_createCam)(void*, int);
static bool (*s_setOwner)(void*, void*);
static bool (*s_store)(void*, float, float, float, float, float, float);
static int  (*s_compare)(const void*, const void*);
static void (*s_setFrame)(void*, void*);
static void (*s_destroyFrame)(void*), (*s_destroyLight)(void*);
static void (**s_delete)(void*);
static uint8_t** s_settings; // MobileSettings::settings

static int Quality() { return *(int*)(*s_settings + 0xD8); } // 0 = mati, 1 = pemain saja, 2 = semua
static void Release(Shadow* s) {
    if (s->owner) memset(s->owner + 0x190, 0, 8);
    s->owner = nullptr;
}

static void Init_Hook(uint8_t* m) {
    if (m[0]) return;
    for (int i = 0; i < s_count; i++) {
        Shadow* s = s_list[i] = (Shadow*)calloc(1, sizeof(Shadow));
        if (!s) continue;
        s->kind = -1;
        s_create(s, i < 4 ? 0 : i < s_visible ? 1 : 2, false, 4, true); // 512, 256, 16 piksel
    }
    s_createCam(m + 0x150, 7);
    s_createCam(m + 0x160, 7);
    s_gradient(m + 0x160);
    m[0] = 1;
}

static void Exit_Hook(uint8_t* m) {
    if (!m[0]) return;
    for (int i = 0; i < s_count; i++) {
        Shadow* s = s_list[i];
        s_list[i] = nullptr;
        if (!s) continue;
        if (s->camera) { s_destroyCam(s->camera); (*s_delete)(s->camera); }
        if (s->light) {
            void* frame = *(void**)((uint8_t*)s->light + 8);
            s_setFrame(s->light, nullptr);
            s_destroyFrame(frame);
            s_destroyLight(s->light);
        }
        free(s);
    }
    s_destroyCam(m + 0x150);
    s_destroyCam(m + 0x160);
    m[0] = 0;
}

static void Want_Hook(uint8_t* m, uint8_t* e) {
    const bool player = (e[0x5A] & 7) == 3 && *(int*)(e + 0x720) == 0;
    if (!player && Quality() != 2) return;
    Shadow* s;
    memcpy(&s, e + 0x190, 8);
    if (s) { s->wanted = 1; return; }
    if (!m[0]) return;
    if (player) s = s_list[0];
    else for (int i = s_count - 1; i > 0 && !s; i--) if (s_list[i] && !s_list[i]->owner && s_list[i]->camera) s = s_list[i];
    if (!s || !s->camera) return; // aslinya crash kalau kameranya gagal dibuat
    if (s->owner && s->owner != e) memset(s->owner + 0x190, 0, 8); // dua pemain
    s_setOwner(s, e);
    if (!s->owner) return;
    memcpy(e + 0x190, &s, 8);
    s->wanted = 1;
    s->alpha = 0;
}

// Kamera dibagi ulang tiap frame: yang besar untuk kendaraan terdekat, sisanya menurut jarak
static void ShareCameras() {
    Camera *sorted[kMax], *byKind[3][kMax];
    int n[3] = {}, total = 0;
    for (int i = 0; i < s_count; i++)
        if (Camera* c = s_list[i] ? s_list[i]->camera : nullptr) {
            int w = *(int*)(*(uint8_t**)(c->cam + 0x80) + 0x18);
            int k = w > 256 ? 0 : w == 16 ? 2 : 1;
            byKind[k][n[k]++] = c;
        }
    for (int k = 0; k < 3; k++) for (int i = 0; i < n[k]; i++) sorted[total++] = byKind[k][i];
    for (int i = 2; i < s_count; i++) { // hampir selalu sudah urut dari frame sebelumnya
        Shadow* s = s_list[i];
        int j = i;
        for (; j > 1 && s_compare(&s_list[j - 1], &s) > 0; j--) s_list[j] = s_list[j - 1];
        s_list[j] = s;
    }
    int at = 0;
    for (int i = 0; i < s_count; i++) {
        Shadow* s = s_list[i];
        bool car = s->owner && (s->owner[0x5A] & 7) == 2;
        s->camera = car && at < 4 && at < total ? sorted[at++] : nullptr;
    }
    for (int i = 0; i < s_count; i++)
        if (!s_list[i]->camera) s_list[i]->camera = at < total ? sorted[at++] : nullptr;
}

static void Update_Hook(uint8_t* m) {
    if (!Quality() || !m[0]) return;
    for (int i = 0; i < s_count; i++) if (!s_list[i]) return;
    ShareCameras();
    m[0x148] = 1;
    int used = 0, shown = 0;
    for (int i = 0; i < s_count; i++) {
        Shadow* s = s_list[i];
        if (!s->owner) continue;
        used++;
        if (i < s_visible && s->wanted) s->alpha = s->alpha < 90 ? (int8_t)(s->alpha + 10) : 100;
        else s->alpha = s->alpha > 10 ? (int8_t)(s->alpha - 10) : 0;
        if (!s->alpha) { Release(s); continue; }
        if (s->camera && s_store(s->owner, 0, 0, 0, 0, 0, 0)) { s_update(s); shown++; }
    }
    m[0x148] = 0;
    for (int i = 0; i < s_count; i++) s_list[i]->wanted = 0;
    s_used = used; s_shown = shown;
}

void ShadowsTable() {
    if (!s_count) return;
    if (s_used > s_peakUsed.used) s_peakUsed.used = s_used;
    if (s_shown > s_peakShown.used) s_peakShown.used = s_shown;
    TableRow("Bayangan real-time", s_used, s_peakUsed.used, s_count);
    TableRow("  yang digambar", s_shown, s_peakShown.used, s_visible);
}
void ShadowsSecond() { // puncaknya dicatat tiap detik, bukan hanya saat tabel ditulis
    if (s_used > s_peakUsed.used) s_peakUsed.used = s_used;
    if (s_shown > s_peakShown.used) s_peakShown.used = s_shown;
}

bool ShadowsApply(uintptr_t base) {
    int n = g_cfg.rtShadows > 40 ? g_cfg.rtShadows : 40, v = g_cfg.rtShadowsShown ? g_cfg.rtShadowsShown : 12;
    if (n > kMax) n = kMax;
    if (v > n) v = n;
    if (n == 40 && v == 12) return false;
    #define GET(var, sym) *(void**)&var = GameSym(sym)
    GET(s_create, "_ZN15CRealTimeShadow6CreateEibib");
    GET(s_destroyCam, "_ZN13CShadowCamera7DestroyEv");
    GET(s_createCam, "_ZN13CShadowCamera6CreateEi");
    GET(s_gradient, "_ZN13CShadowCamera18MakeGradientRasterEv");
    GET(s_setOwner, "_ZN15CRealTimeShadow17SetShadowedObjectEP9CPhysical");
    GET(s_update, "_ZN15CRealTimeShadow6UpdateEv");
    GET(s_store, "_ZN8CShadows19StoreRealTimeShadowEP9CPhysicalffffff");
    GET(s_compare, "_ZN22CRealTimeShadowManager11CamDistCompEPKvS1_");
    GET(s_setFrame, "_Z25_rwObjectHasFrameSetFramePvP7RwFrame");
    GET(s_destroyFrame, "_Z14RwFrameDestroyP7RwFrame");
    GET(s_destroyLight, "_Z14RpLightDestroyP7RpLight");
    #undef GET
    s_settings = (uint8_t**)(base + 0x851498);
    s_delete = (void (**)(void*))(base + 0x841580);
    if (!s_create || !s_destroyCam || !s_createCam || !s_gradient || !s_setOwner || !s_update || !s_store || !s_compare ||
        !s_setFrame || !s_destroyFrame || !s_destroyLight) { Log("LEWATI bayangan real-time: simbol tidak lengkap"); return false; }
    static void* unused;
    const struct { const char* name; uint32_t slot, old; void* to; } slots[] = {
        {"bayangan real-time: mulai",   0x844678, 0x6DC9F0, (void*)Init_Hook},
        {"bayangan real-time: selesai", 0x845918, 0x6DCAB8, (void*)Exit_Hook},
        {"bayangan real-time: frame",   0x847EF0, 0x6DCC30, (void*)Update_Hook},
        {"bayangan real-time: minta",   0x841208, 0x6DCFD8, (void*)Want_Hook},
    };
    for (auto& s : slots) // semuanya atau tidak sama sekali
        if (*(uintptr_t*)(base + s.slot) != base + s.old) { Log("LEWATI %s: sudah diubah pihak lain", s.name); return false; }
    s_count = n; s_visible = v;
    for (auto& s : slots) HookSlot(s.name, s.slot, s.old, s.to, &unused);
    Log("Bayangan real-time: 40 -> %d slot, 12 -> %d yang digambar", n, v);
    return true;
}
