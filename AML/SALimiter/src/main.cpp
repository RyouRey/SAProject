#include "salimiter.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static uint64_t NowMs() {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}

// files/ milik game; folder ini dibuat game sendiri, jadi ditunggu sebentar.
static bool OpenFolder(char* dir, size_t n) {
    char pkg[128] = {0};
    if (FILE* f = fopen("/proc/self/cmdline", "r")) { fread(pkg, 1, sizeof pkg - 1, f); fclose(f); }
    if (char* c = strchr(pkg, ':')) *c = 0;
#ifdef SAL_TEST_DIR
    snprintf(dir, n, "%s", SAL_TEST_DIR);
#else
    snprintf(dir, n, "/storage/emulated/%d/Android/data/%s/files", (int)(getuid() / 100000), pkg);
#endif
    for (int i = 0; i < 60; i++) {
        if (LogOpen(dir)) return true;
        usleep(500000);
    }
    return false;
}

static void* Worker(void*) {
    char dir[320];
    bool file = OpenFolder(dir, sizeof dir);
    bool hadIni = file && ConfigLoad(dir);
    Log("SALimiter v%s - tahap 1: hanya memantau, tidak ada limit yang diubah", SAL_VERSION);
    if (!file) Log("Folder %s tidak bisa ditulis, log hanya di logcat", dir);
    else if (!hadIni) Log("SALimiter.ini dibuat dengan nilai bawaan");
    if (!g_cfg.enabled) { Log("enabled=0, berhenti"); return nullptr; }
    if (!GameInit()) { Log("libGTASA.so tidak ditemukan atau bukan versi yang didukung, berhenti"); return nullptr; }

    MemoryInit(); StreamingInit(); LimitsInit(); PerfInit();

    uint64_t start = NowMs(), second = start, status = start, table = start;
    for (;;) {
        usleep(10000);
        uint64_t now = NowMs();
        PerfTick(now);
        LimitsTick();
        if (now - second >= 1000) { second = now; MemorySecond(); StreamingSecond(); LimitsSecond(); }
        if (now - status >= (uint64_t)g_cfg.statusInterval * 1000) {
            status = now;
            char a[160], b[80];
            PerfStatus(now, a, sizeof a);
            MemoryStatus(b, sizeof b);
            Log("%s | %s", a, b);
        }
        if (now - table >= (uint64_t)g_cfg.tableInterval * 1000) {
            table = now;
            Log("======== detik ke-%d ========", (int)((now - start) / 1000));
            MemoryTable(); StreamingTable(); LimitsTable();
        }
    }
}

__attribute__((constructor)) static void Start() {
    if (getenv("SALIMITER_LOADED")) return; // sudah dimuat (misalnya di APK + folder mods)
    setenv("SALIMITER_LOADED", "1", 1);
    pthread_t t;
    if (pthread_create(&t, nullptr, Worker, nullptr) == 0) pthread_detach(t);
}

// Supaya file yang sama juga diterima AML dari folder mods (tata letak ModInfo AML).
struct AmlModInfo {
    char guid[48], name[48], version[24], author[48];
    unsigned short ver[4];
};
static AmlModInfo s_aml = {"sa.limiter", "SALimiter", SAL_VERSION, "SALimiter", {0, 1, 0, 0}};
extern "C" __attribute__((visibility("default"))) AmlModInfo* __GetModInfo() { return &s_aml; }
