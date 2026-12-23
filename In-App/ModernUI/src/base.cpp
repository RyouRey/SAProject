// Dasar: mencari libGTASA.so, log, .ini, hook, mode aman.
#include "mu.h"
#include <dlfcn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <android/log.h>

Config g_cfg;
static void* s_game;
static uintptr_t s_base;
#ifndef MU_EMBED
static char s_dir[320];
static FILE* s_log;
#endif

void* GameSym(const char* name) { return s_game ? dlsym(s_game, name) : nullptr; }
uintptr_t GameBase() { return s_base; }

#ifndef MU_EMBED
void Log(const char* fmt, ...) {
    char msg[600];
    va_list a;
    va_start(a, fmt);
    vsnprintf(msg, sizeof msg, fmt, a);
    va_end(a);
    __android_log_print(ANDROID_LOG_INFO, "ModernUI", "%s", msg);
    if (!s_log) return;
    time_t t = time(nullptr);
    struct tm tmv;
    localtime_r(&t, &tmv);
    fprintf(s_log, "[%02d:%02d:%02d] %s\n", tmv.tm_hour, tmv.tm_min, tmv.tm_sec, msg);
    fflush(s_log);
}
#endif

bool PatchWord(const char* name, uint32_t addr, uint32_t expect, uint32_t value) {
    uint32_t* p = (uint32_t*)(s_base + addr);
    if (*p == value) return true;
    if (*p != expect) { Log("LEWATI %s: kodenya sudah diubah mod lain", name); return false; }
    uintptr_t page = (uintptr_t)getpagesize(), a = (uintptr_t)p & ~(page - 1);
    if (mprotect((void*)a, page, PROT_READ | PROT_WRITE | PROT_EXEC) != 0) { Log("GAGAL %s: tidak bisa ditulis", name); return false; }
    *(volatile uint32_t*)p = value;
    mprotect((void*)a, page, PROT_READ | PROT_EXEC);
#if defined(__aarch64__)
    __asm__ volatile("dc cvau, %0\n dsb ish\n ic ivau, %0\n dsb ish\n isb" ::"r"(p) : "memory");
#endif
    return true;
}

bool WriteCode(uint32_t addr, const uint32_t* w, int n) {
    uint32_t* p = (uint32_t*)(s_base + addr);
    const uintptr_t page = (uintptr_t)getpagesize(), a = (uintptr_t)p & ~(page - 1), len = (uintptr_t)(p + n) - a;
    if (mprotect((void*)a, len, PROT_READ | PROT_WRITE | PROT_EXEC) != 0) { Log("GAGAL menulis kode di %X", addr); return false; }
    for (int i = 0; i < n; i++) {
        ((volatile uint32_t*)p)[i] = w[i];
#if defined(__aarch64__)
        __asm__ volatile("dc cvau, %0\n dsb ish\n ic ivau, %0\n dsb ish\n isb" ::"r"(p + i) : "memory");
#endif
    }
    mprotect((void*)a, len, PROT_READ | PROT_EXEC);
    return true;
}

bool SwapSlot(uint32_t slot, void* to, void** orig) {
    void** p = (void**)(s_base + slot);
    const uintptr_t page = (uintptr_t)getpagesize(), a = (uintptr_t)p & ~(page - 1);
    if (mprotect((void*)a, page, PROT_READ | PROT_WRITE) != 0) { Log("GAGAL slot %X: tidak bisa ditulis", slot); return false; }
    *orig = *p;
    *(void* volatile*)p = to;
    return true; // dibiarkan bisa ditulis: mod lain masih memasang hook di halaman yang sama
}

bool HookSlot(const char* name, uint32_t slot, uint32_t func, void* to, void** orig) {
    void** p = (void**)(s_base + slot);
    if ((uintptr_t)*p != s_base + func) {
        if (*p == to) return true;
        Log("LEWATI %s: tempatnya sudah diubah mod lain", name);
        return false;
    }
    uintptr_t page = (uintptr_t)getpagesize(), a = (uintptr_t)p & ~(page - 1);
    if (mprotect((void*)a, page, PROT_READ | PROT_WRITE) != 0) { Log("GAGAL %s: tidak bisa ditulis", name); return false; }
    *orig = *p;
    *(void* volatile*)p = to;
    mprotect((void*)a, page, PROT_READ);
    return true;
}

#ifndef MU_EMBED
// ---- .ini ----
struct Key { const char* name; int* v; int lo, hi; bool hex; const char* note; };
static const Key kKeys[] = {
    {"enabled", &g_cfg.enabled, 0, 1, false, "0 = matikan ModernUI"},
    {"modern_menu", &g_cfg.modernMenu, 0, 1, false, "1 = menu utama, pause, dan daftar pengaturan memakai tampilan baru"},
    {"show_logo", &g_cfg.showLogo, 0, 1, false, "1 = logo di menu utama, 0 = judul teks"},
    {"accent", &g_cfg.accent, 0, 0xFFFFFF, true, "Warna utama dalam hex RRGGBB. Bawaan F9BE2E (emas)"},
    {"font_style", &g_cfg.fontStyle, 0, 1, false, "1 = font GTA SA (Pricedown untuk judul, Diploma untuk nama kategori), 0 = font modern"},
    {"modern_settings", &g_cfg.modernSettings, 0, 1, false, "1 = isi pengaturan (Game, Display, Audio, Controls, Language) memakai tampilan baru"},
    {"modern_loading", &g_cfg.modernLoading, 0, 1, false, "1 = layar loading baru (logo, bar progres) menggantikan gambar loading game"},
    {"modern_pause", &g_cfg.modernPause, 0, 1, false, "1 = menu pause digabung dengan pengaturan (peta, kategori pengaturan, stats, brief di satu layar). Perlu modern_settings=1"},
};
static void ConfigLoad() {
    char path[400];
    snprintf(path, sizeof path, "%s/ModernUI.ini", s_dir);
    bool seen[sizeof kKeys / sizeof *kKeys] = {};
    if (FILE* f = fopen(path, "r")) {
        char line[256];
        while (fgets(line, sizeof line, f)) {
            if (line[0] == ';' || line[0] == '#') continue;
            char* eq = strchr(line, '=');
            if (!eq) continue;
            *eq = 0;
            char* k = line; while (*k == ' ') k++;
            for (char* e = eq - 1; e >= k && (*e == ' ' || *e == '\t'); e--) *e = 0;
            for (size_t i = 0; i < sizeof kKeys / sizeof *kKeys; i++) {
                if (strcmp(k, kKeys[i].name)) continue;
                long v = strtol(eq + 1, nullptr, kKeys[i].hex ? 16 : 10);
                if (v >= kKeys[i].lo && v <= kKeys[i].hi) *kKeys[i].v = (int)v;
                seen[i] = true;
            }
        }
        fclose(f);
    }
    FILE* f = nullptr;
    for (size_t i = 0; i < sizeof kKeys / sizeof *kKeys; i++) {
        if (seen[i]) continue;
        if (!f && !(f = fopen(path, "a"))) return;
        if (kKeys[i].hex) fprintf(f, "\n; %s\n%s=%06X\n", kKeys[i].note, kKeys[i].name, *kKeys[i].v);
        else fprintf(f, "\n; %s\n%s=%d\n", kKeys[i].note, kKeys[i].name, *kKeys[i].v);
    }
    if (f) fclose(f);
}

// ---- Mode aman: dua kali crash sebelum menu tampil = menu asli ----
static int s_frames = -1;
static void BootPath(char* p, size_t n) { snprintf(p, n, "%s/ModernUI.boot", s_dir); }
void BootFrame() {
    if (s_frames < 0 || ++s_frames != 120) return;
    char p[400]; BootPath(p, sizeof p);
    remove(p);
    Log("Menu baru tampil normal, mode aman tidak diperlukan");
}

static void FindFolder() {
    char pkg[128] = {0};
    if (FILE* f = fopen("/proc/self/cmdline", "r")) { size_t n = fread(pkg, 1, sizeof pkg - 1, f); pkg[n] = 0; fclose(f); }
    if (char* c = strchr(pkg, ':')) *c = 0;
#ifdef MU_TEST_DIR
    snprintf(s_dir, sizeof s_dir, "%s", MU_TEST_DIR);
#else
    snprintf(s_dir, sizeof s_dir, "/storage/emulated/%d/Android/data/%s/files", (int)(getuid() / 100000), pkg);
#endif
}

#else
void BootFrame() {}
#endif

__attribute__((constructor)) static void Start() {
    // ditanam di APK + masih ada salinan di folder mods = dua salinan; yang kedua berhenti
    // sebelum menyentuh log, supaya ModernUI.log milik salinan pertama tidak tertimpa
    Dl_info self = {};
    dladdr((void*)&GameSym, &self);
    if (getenv("MODERNUI_ACTIVE")) {
#ifndef MU_EMBED
        __android_log_print(ANDROID_LOG_INFO, "ModernUI", "Salinan lain sudah aktif (%s), salinan %s tidak dipakai", getenv("MODERNUI_ACTIVE"), self.dli_fname ? self.dli_fname : "?");
#endif
        return;
    }
    setenv("MODERNUI_ACTIVE", self.dli_fname ? self.dli_fname : "?", 1);
#ifndef MU_EMBED
    FindFolder();
    char path[400], prev[400];
    snprintf(path, sizeof path, "%s/ModernUI.log", s_dir);
    snprintf(prev, sizeof prev, "%s/ModernUI.prev.log", s_dir);
    rename(path, prev);
    s_log = fopen(path, "w");
    Log("ModernUI v%s", MU_VERSION);
    if (self.dli_fname) Log("Dimuat dari %s", self.dli_fname);
    ConfigLoad();
    if (!g_cfg.enabled) { Log("Dimatikan lewat enabled=0"); return; }
#endif
    s_game = dlopen("libGTASA.so", RTLD_NOW | RTLD_NOLOAD);
    Dl_info info;
    void* p = GameSym("_ZN10MobileMenu6RenderEv");
    if (!p || !dladdr(p, &info)) { Log("GAGAL: libGTASA.so belum dimuat. Baris loadLibrary harus sesudah GTASA"); return; }
    s_base = (uintptr_t)info.dli_fbase;
    if ((uintptr_t)p != s_base + 0x355DFC) { Log("GAGAL: libGTASA.so bukan versi 2.10 arm64 yang dikenal"); return; }

    if (!g_cfg.modernMenu) { Log("Menu baru dimatikan lewat modern_menu=0"); return; }
#ifndef MU_EMBED
    char boot[400]; BootPath(boot, sizeof boot);
    int tries = 0;
    if (FILE* f = fopen(boot, "r")) { if (fscanf(f, "%d", &tries) != 1) tries = 0; fclose(f); }
    if (tries >= 2) {
        Log("MODE AMAN: dua start terakhir gagal sebelum menu tampil. Menu asli dipakai. Hapus ModernUI.boot untuk mencoba lagi");
        return;
    }
    if (FILE* f = fopen(boot, "w")) { fprintf(f, "%d\n", tries + 1); fclose(f); }
    s_frames = 0;
#endif
    if (MenuInstall()) {
        Log("Menu baru terpasang");
        if (PopupInstall()) Log("Popup baru terpasang");
        if (!g_cfg.modernLoading) Log("Layar loading baru dimatikan lewat modern_loading=0");
        else if (LoadingInstall()) Log("Layar loading baru terpasang");
        if (!g_cfg.modernSettings) Log("Isi pengaturan baru dimatikan lewat modern_settings=0");
        else if (SettingsInstall()) {
            Log("Isi pengaturan baru terpasang");
            ModsInstall();
            SautilsRegister(self.dli_fname);
            if (!g_cfg.modernPause) Log("Pause gabungan dimatikan lewat modern_pause=0");
            else if (HubInstall()) Log("Pause gabungan terpasang");
        }
    }
#ifndef MU_EMBED
    else { remove(boot); s_frames = -1; }
#endif
}
