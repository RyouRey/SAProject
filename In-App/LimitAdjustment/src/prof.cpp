// Dyno: mengukur waktu tiap bagian frame, supaya bore up mesin diarahkan ke bagian yang benar-benar berat.
// Semua lewat slot GOT libGTASA.so (panggilan @plt), urutan dan nama fungsi mengikuti Idle() di Main.cpp
// (source: github.com/Almamu/gtasa-android-matching).
#include "limitadjustment.h"
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <dlfcn.h>

typedef int64_t ns;
static ns Now() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (ns)t.tv_sec * 1000000000 + t.tv_nsec; }

typedef uint64_t (*Fn)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                       double, double, double, double, double, double, double, double);
#define ARGS uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6, uint64_t a7, \
             double f0, double f1, double f2, double f3, double f4, double f5, double f6, double f7
#define PASS a0, a1, a2, a3, a4, a5, a6, a7, f0, f1, f2, f3, f4, f5, f6, f7

enum { kGame, kStream, kScript, kColl, kPath, kPop, kCarGen, kWorld, kCam, kCars, kFx, kWeapon, kPickup, kInterior,
       kProcObj, kCorona, kAudio, kShow, kScan, kPre, kRtShadow, kFlush, kMirror, kRefl, kCount };

struct Sec {
    const char* label; const char* sym; uint32_t slot, func; int parent; // parent -1 = bagian utama
    Fn orig; ns frame, sum, max;
};
static Sec s[kCount] = {
    {"Proses game (CGame::Process)", "_ZN5CGame7ProcessEv", 0x840198, 0x4D62D4, -1},
    {"streaming", "_ZN10CStreaming6UpdateEv", 0x845FD0, 0x392478, kGame},
    {"script", "_ZN11CTheScripts7ProcessEv", 0x845438, 0x3F3AD8, kGame},
    {"muat collision", "_ZN10CCollision6UpdateEv", 0x842B38, 0x39C3D8, kGame},
    {"muat jalur", "_ZN9CPathFind15UpdateStreamingEb", 0x843A40, 0x3E0208, kGame},
    {"populasi ped", "_ZN11CPopulation6UpdateEb", 0x842228, 0x5CB5E0, kGame},
    {"titik parkir", "_ZN17CTheCarGenerators7ProcessEv", 0x83FF00, 0x690560, kGame},
    {"dunia: fisika + AI", "_ZN6CWorld7ProcessEv", 0x843FB0, 0x50BE40, kGame},
    {"kamera", "_ZN7CCamera7ProcessEv", 0x8429D8, 0x4BAB78, kGame},
    {"mobil acak", "_ZN8CCarCtrl18GenerateRandomCarsEv", 0x83EFD0, 0x3ABB3C, kGame},
    {"partikel", "_ZN4Fx_c6UpdateEP8RwCameraf", 0x8484F8, 0x433F48, kGame},
    {"senjata", "_ZN7CWeapon13UpdateWeaponsEv", 0x846CF0, 0x700AF4, kGame},
    {"pickup", "_ZN8CPickups6UpdateEv", 0x83D818, 0x3E4308, kGame},
    {"interior", "_ZN17InteriorManager_c6UpdateEv", 0x846988, 0x53392C, kGame},
    {"objek prosedural", "_ZN15ProcObjectMan_c6UpdateEv", 0x847D78, 0x54077C, kGame},
    {"corona", "_ZN8CCoronas6UpdateEv", 0x849568, 0x6C5BE0, kGame},
    {"Audio", "_ZN12CAudioEngine7ServiceEv", 0x848748, 0x49A900, -1},
    {"Tampilkan frame lalu", "_Z18RsCameraShowRasterP8RwCamera", 0x8402B8, 0x5D48F4, -1},
    {"Scan dunia (daftar gambar)", "_ZN9CRenderer19ConstructRenderListEv", 0x83EE30, 0x4F4A48, -1},
    {"PreRender", "_ZN9CRenderer9PreRenderEv", 0x848850, 0x4F4CCC, -1},
    {"Bayangan real-time", "_ZN22CRealTimeShadowManager6UpdateEv", 0x847EF0, 0x6DCC30, -1},
    {"tunggu render thread", "_ZN11RenderQueue5FlushEv", 0x849C78, 0x267878, -2}, // bisa di dalam bagian lain
    {"", "_ZN8CMirrors18RenderMirrorBufferEb", 0x842070, 0x6E974C, -3},             // penanda, bukan bagian
    {"", "_ZN8CMirrors16RenderReflBufferEb", 0x83FD80, 0x6E95F4, -3},
};
// bagian di antara penanda
enum { kScene, kEffects, kMark };
static const char* const kMarkLabel[kMark] = {"Gambar dunia (RenderScene)", "Efek + layar 2D"};
static ns s_markFrame[kMark], s_markSum[kMark], s_markMax[kMark];
static ns s_afterMirror0, s_afterMirror1;

static pthread_t s_main, s_render;
static bool s_haveMain, s_haveRender;
static ns s_frameStart, s_winStart;
static int s_frames;
static ns s_frameSum, s_frameMax, s_workSum, s_workMax;
// render thread (hanya ditulis render thread, dibaca worker)
static ns s_rSleep, s_rSwap; static uint64_t s_draws, s_tris;
static ns s_rSleepBase, s_rSwapBase; static uint64_t s_drawsBase, s_trisBase;

static inline bool OnMain() { return s_haveMain && pthread_equal(pthread_self(), s_main); }

static void EndFrame(ns now) {
    if (!s_frameStart) { s_frameStart = now; return; }
    ns d = now - s_frameStart, work = 0;
    s_frameStart = now;
    if (d <= 0 || d > 1000000000) return; // jeda (menu, loading)
    for (int i = 0; i < kCount; i++) {
        if (s[i].parent == -1) work += s[i].frame;
        s[i].sum += s[i].frame;
        if (s[i].frame > s[i].max) s[i].max = s[i].frame;
        s[i].frame = 0;
    }
    for (int m = 0; m < kMark; m++) {
        work += s_markFrame[m];
        s_markSum[m] += s_markFrame[m];
        if (s_markFrame[m] > s_markMax[m]) s_markMax[m] = s_markFrame[m];
        s_markFrame[m] = 0;
    }
    s_frames++;
    s_frameSum += d; if (d > s_frameMax) s_frameMax = d;
    s_workSum += work; if (work > s_workMax) s_workMax = work;
}

template <int N> static uint64_t Wrap(ARGS) {
    if (N == kGame && !OnMain()) { s_main = pthread_self(); s_haveMain = true; }
    if (!OnMain()) return s[N].orig(PASS);
    ns t = Now();
    if (N == kGame) EndFrame(t);
    if (N == kMirror && (a0 & 0xFF) && s_afterMirror0) { s_markFrame[kScene] += t - s_afterMirror0; s_afterMirror0 = 0; }
    if (N == kRefl && s_afterMirror1) { s_markFrame[kEffects] += t - s_afterMirror1; s_afterMirror1 = 0; }
    uint64_t r = s[N].orig(PASS);
    ns e = Now();
    s[N].frame += e - t;
    if (N == kMirror) { if (!(a0 & 0xFF)) s_afterMirror0 = e; else s_afterMirror1 = e; }
    return r;
}

// render thread
static void (*o_sleep)(int);
static void Sleep_Hook(int us) {
    if (!s_haveRender || !pthread_equal(pthread_self(), s_render)) { o_sleep(us); return; }
    ns t = Now();
    o_sleep(us);
    __atomic_fetch_add(&s_rSleep, Now() - t, __ATOMIC_RELAXED);
}
static void (*o_drawElements)(unsigned, int, unsigned, const void*);
static void DrawElements_Hook(unsigned mode, int count, unsigned type, const void* idx) {
    if (!s_haveRender) { s_render = pthread_self(); s_haveRender = true; }
    __atomic_fetch_add(&s_draws, 1, __ATOMIC_RELAXED);
    if (mode == 4) __atomic_fetch_add(&s_tris, (uint64_t)count / 3, __ATOMIC_RELAXED);      // GL_TRIANGLES
    else if (mode == 5 && count > 2) __atomic_fetch_add(&s_tris, (uint64_t)count - 2, __ATOMIC_RELAXED); // STRIP
    o_drawElements(mode, count, type, idx);
}
static void (*o_drawArrays)(unsigned, int, int);
static void DrawArrays_Hook(unsigned mode, int first, int count) {
    __atomic_fetch_add(&s_draws, 1, __ATOMIC_RELAXED);
    if (mode == 4) __atomic_fetch_add(&s_tris, (uint64_t)count / 3, __ATOMIC_RELAXED);
    else if ((mode == 5 || mode == 6) && count > 2) __atomic_fetch_add(&s_tris, (uint64_t)count - 2, __ATOMIC_RELAXED);
    o_drawArrays(mode, first, count);
}
void ProfSwap(ns d) { if (g_cfg.dyno) __atomic_fetch_add(&s_rSwap, d, __ATOMIC_RELAXED); }

// slot fungsi impor (glDraw*): isi aslinya alamat di libGLESv2, bukan di libGTASA
static bool HookImport(const char* name, uint32_t slot, void* to, void** orig) {
    void** p = (void**)(GameBase() + slot);
    void* want = dlsym(RTLD_DEFAULT, name);
    if (!*p || (want && *p != want)) Log("%s sudah di-hook mod lain, disambung", name);
    if (!*p) return false;
    uintptr_t page = (uintptr_t)getpagesize(), a = (uintptr_t)p & ~(page - 1);
    if (mprotect((void*)a, page, PROT_READ | PROT_WRITE) != 0) return false;
    *orig = *p;
    *(void* volatile*)p = to;
    mprotect((void*)a, page, PROT_READ);
    return true;
}

template <int N> struct Fill { static void Run(void** t) { t[N] = (void*)Wrap<N>; Fill<N + 1>::Run(t); } };
template <> struct Fill<kCount> { static void Run(void**) {} };

bool ProfApply(uintptr_t base) {
    if (!g_cfg.dyno) return false;
    void* wraps[kCount];
    Fill<0>::Run(wraps);
    int ok = 0;
    for (int i = 0; i < kCount; i++) {
        void* sym = GameSym(s[i].sym);
        if (!sym || (uintptr_t)sym != base + s[i].func) { Log("Dyno: %s tidak ditemukan, dilewati", s[i].sym); continue; }
        void* o = nullptr;
        if (HookSlot(s[i].label[0] ? s[i].label : s[i].sym, s[i].slot, s[i].func, wraps[i], &o)) { s[i].orig = (Fn)o; ok++; }
    }
    if (GameSym("_Z14OS_ThreadSleepi")) HookSlot("OS_ThreadSleep", 0x842678, 0x31FE08, (void*)Sleep_Hook, (void**)&o_sleep);
    HookImport("glDrawElements", 0x843860, (void*)DrawElements_Hook, (void**)&o_drawElements);
    HookImport("glDrawArrays", 0x83D9B0, (void*)DrawArrays_Hook, (void**)&o_drawArrays);
    Log("Dyno aktif: %d bagian frame diukur, laporan tiap %d detik", ok, g_cfg.dynoInterval);
    return ok > 0;
}

static double Ms(ns v, int n) { return n ? (double)v / n / 1e6 : 0; }

// dipanggil worker thread; angka main thread dibaca tanpa kunci (bisa meleset satu frame, cukup untuk laporan)
void ProfReport(uint64_t nowMs) {
    if (!g_cfg.dyno || !g_patched) return;
    ns now = (ns)nowMs * 1000000;
    if (!s_winStart) { s_winStart = now; return; }
    if (now - s_winStart < (ns)g_cfg.dynoInterval * 1000000000) return;
    ns wall = now - s_winStart;
    s_winStart = now;
    int n = s_frames;
    ns rSleep = __atomic_load_n(&s_rSleep, __ATOMIC_RELAXED), rSwap = __atomic_load_n(&s_rSwap, __ATOMIC_RELAXED);
    uint64_t draws = __atomic_load_n(&s_draws, __ATOMIC_RELAXED), tris = __atomic_load_n(&s_tris, __ATOMIC_RELAXED);
    ns dSleep = rSleep - s_rSleepBase, dSwap = rSwap - s_rSwapBase;
    uint64_t dDraws = draws - s_drawsBase, dTris = tris - s_trisBase;
    s_rSleepBase = rSleep; s_rSwapBase = rSwap; s_drawsBase = draws; s_trisBase = tris;
    if (n < 10) { // sedang di menu / loading
        s_frames = 0; s_frameSum = s_frameMax = s_workSum = s_workMax = 0;
        for (auto& x : s) x.sum = x.max = 0;
        for (int m = 0; m < kMark; m++) s_markSum[m] = s_markMax[m] = 0;
        return;
    }
    double frame = Ms(s_frameSum, n), work = Ms(s_workSum, n);
    Log("==== Dyno: %d frame dalam %.1f detik, rata-rata %.2f ms (%.1f FPS), terlama %.1f ms ====",
        n, wall / 1e9, frame, frame > 0 ? 1000.0 / frame : 0, s_frameMax / 1e6);
    Log("Main thread bekerja %.2f ms/frame (%.0f%%), terberat %.1f ms; sisanya menunggu jadwal frame",
        work, frame > 0 ? work * 100 / frame : 0, s_workMax / 1e6);
    struct Row { const char* label; double avg, max; bool child; };
    Row rows[kCount + kMark]; int r = 0;
    for (int i = 0; i < kCount; i++) {
        if (s[i].parent == -3 || !s[i].orig) continue;
        if (s[i].parent == kGame) continue;
        rows[r++] = {s[i].label, Ms(s[i].sum, n), s[i].max / 1e6, false};
        if (i == kRtShadow) // bagian di antara penanda, urutan mengikuti Idle()
            for (int m = 0; m < kMark; m++) rows[r++] = {kMarkLabel[m], Ms(s_markSum[m], n), s_markMax[m] / 1e6, false};
    }
    for (int k = 0; k < r; k++) {
        const Row& w = rows[k];
        bool wait = !strcmp(w.label, s[kFlush].label);
        Log("  %-30s %6.2f ms  %3.0f%%  (terlama %5.1f)%s", w.label, w.avg, work > 0 ? w.avg * 100 / work : 0, w.max,
            wait ? "  <- termasuk di bagian lain" : "");
        if (w.label == s[kGame].label) { // rincian proses game, terbesar dulu
            int idx[kCount], c = 0;
            for (int i = 0; i < kCount; i++) if (s[i].parent == kGame && s[i].orig) idx[c++] = i;
            for (int a = 0; a < c; a++) for (int b = a + 1; b < c; b++) if (s[idx[b]].sum > s[idx[a]].sum) { int t = idx[a]; idx[a] = idx[b]; idx[b] = t; }
            ns rest = s[kGame].sum;
            for (int a = 0; a < c; a++) {
                rest -= s[idx[a]].sum;
                Log("      %-26s %6.2f ms  (terlama %5.1f)", s[idx[a]].label, Ms(s[idx[a]].sum, n), s[idx[a]].max / 1e6);
            }
            Log("      %-26s %6.2f ms", "lain-lain", Ms(rest > 0 ? rest : 0, n));
        }
    }
    if (s_haveRender) {
        double busy = (double)(wall - dSleep - dSwap) / n / 1e6;
        Log("Render thread: kerja %.2f ms/frame, tunggu GPU/layar (swap) %.2f ms, %llu draw call dan %llu ribu segitiga per frame",
            busy > 0 ? busy : 0, Ms(dSwap, n), (unsigned long long)(dDraws / n), (unsigned long long)(dTris / n / 1000));
    }
    s_frames = 0; s_frameSum = s_frameMax = s_workSum = s_workMax = 0;
    for (auto& x : s) x.sum = x.max = 0;
    for (int m = 0; m < kMark; m++) s_markSum[m] = s_markMax[m] = 0;
}
