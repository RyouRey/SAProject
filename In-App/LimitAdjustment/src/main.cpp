#include "limitadjustment.h"
#include "fix/fix.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <dirent.h>

bool g_patched = false;
static char s_dir[320];
static bool s_gameOk;

static uint64_t NowMs() {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}

static void FindFolder() {
    char pkg[128] = {0};
    if (FILE* f = fopen("/proc/self/cmdline", "r")) {
        size_t n = fread(pkg, 1, sizeof pkg - 1, f);
        pkg[n] = 0;
        fclose(f);
    }
    if (char* c = strchr(pkg, ':')) *c = 0;
#ifdef LA_TEST_DIR
    snprintf(s_dir, sizeof s_dir, "%s", LA_TEST_DIR);
#else
    snprintf(s_dir, sizeof s_dir, "/storage/emulated/%d/Android/data/%s/files", (int)(getuid() / 100000), pkg);
#endif
}

static bool s_iniRead;

// ---- Mode aman: penanda start yang belum selesai ----
static void BootPath(char* out, size_t n) { snprintf(out, n, "%s/LimitAdjustment.boot", s_dir); }
static int BootRead() {
    char p[400]; BootPath(p, sizeof p);
    int c = 0;
    if (FILE* f = fopen(p, "r")) { char b[16] = {0}; if (fgets(b, sizeof b, f)) c = atoi(b); fclose(f); }
    return c;
}
static void BootWrite(int c) {
    char p[400]; BootPath(p, sizeof p);
    if (FILE* f = fopen(p, "w")) { fprintf(f, "%d\n", c); fclose(f); }
}
static void BootClear() { char p[400]; BootPath(p, sizeof p); remove(p); }

static void* Worker(void*) {
    for (int i = 0; i < 60 && !LogOpen(s_dir); i++) usleep(500000);
    if (!s_iniRead) { // tandai pengaturan yang sudah ada supaya tidak ditulis dobel (nilainya baru berlaku di start berikutnya)
        Config applied = g_cfg;
        if (ConfigLoad(s_dir)) Log("!  LimitAdjustment.ini sekarang terbaca. Isinya berlaku mulai start berikutnya");
        g_cfg = applied;
    }
    ConfigWriteMissing(s_dir);
    if (!g_cfg.enabled || !s_gameOk) return nullptr;

    MemoryInit(); StreamingInit(); LimitsInit(); PerfInit();

    uint64_t start = NowMs(), second = start, status = start, table = start, cores = 0;
    bool bootPending = g_patched;
    for (;;) {
        usleep(10000);
        uint64_t now = NowMs();
        MemoryTick();
        PerfTick(now);
        LimitsTick();
        if (now - second >= 1000) {
            second = now;
            MemorySecond(); StreamingSecond(); LimitsSecond(); CrashSecond();
            if (bootPending && now - start >= 15000 && PerfFrames() > 150) {
                bootPending = false;
                BootClear();
                Log("Start berhasil, mode aman tidak diperlukan");
            }
        }
        if (g_patched && g_cfg.cpuAllCores && now - cores >= 3000) { cores = now; PerfFreeCores(); }
        if (now - status >= (uint64_t)g_cfg.statusInterval * 1000) {
            status = now;
            char a[160], b[120], c[160];
            PerfStatus(now, a, sizeof a);
            MemoryStatus(b, sizeof b);
            IdsStatus(c, sizeof c);
            Log("%s | %s | %s", a, b, c);
            if (g_patched) IdsColProbe();
        }
        if (now - table >= (uint64_t)g_cfg.tableInterval * 1000) {
            table = now;
            Log("======== detik ke-%d ========", (int)((now - start) / 1000));
            MemoryTable(); StreamingTable(); LimitsTable(); FrameTable();
        }
    }
}

__attribute__((constructor)) static void Start() {
    if (getenv("LIMITADJUSTMENT_LOADED")) return; // sudah dimuat (misalnya di APK + folder mods)
    setenv("LIMITADJUSTMENT_LOADED", "1", 1);

    FindFolder();
    // Saat library dimuat sangat awal, folder Android/data kadang belum bisa dibaca.
    // Tanpa menunggu, LimitAdjustment.ini tidak terbaca dan semua nilai bawaan dipakai diam-diam.
    int waited = 0;
    for (; waited < 3000; waited += 50) {
        if (DIR* d = opendir(s_dir)) { closedir(d); break; }
        usleep(50000);
    }
    LogOpen(s_dir);
    s_iniRead = ConfigLoad(s_dir);
    Log("LimitAdjustment v%s", LA_VERSION);
    if (waited) Log("Folder files/ baru bisa dibaca setelah %d ms", waited);
    if (!s_iniRead) Log("!  LimitAdjustment.ini tidak terbaca saat start: nilai bawaan dipakai");

    // Patch dipasang di sini, sebelum kode game sempat berjalan.
    if (!g_cfg.enabled) Log("enabled=0, tidak ada yang diubah");
    else if (!(s_gameOk = GameInit())) Log("libGTASA.so belum dimuat. Library ini harus dimuat SETELAH GTASA");
    else if (!GameLayoutOk()) Log("Build libGTASA.so berbeda dari yang didukung: hanya memantau");
    else {
        int failed = BootRead();
        if (failed >= 2) {
            Log("MODE AMAN: 2 start terakhir tidak selesai, semua memakai nilai asli.");
            Log("Ubah LimitAdjustment.ini, lalu hapus LimitAdjustment.boot untuk mencoba lagi.");
        } else {
            BootWrite(failed + 1);
            PatchesApply(GameBase());
            CrashApply(GameBase(), s_dir);
            if (g_cfg.gameFixes) { // sesudah semua limit: sebagian fix menyambung hook limit
                int skipped = 0;
                const int ok = FixesApply(&skipped);
                Log("Perbaikan game: %d titik terpasang, %d dilewati", ok, skipped);
            }
            g_patched = true;
            // files_first dulu di sini; sejak v0.26 semua urusan file dipegang libAbsolutePath.so
            if (!getenv("ABSOLUTEPATH_LOADED")) Log("!  libAbsolutePath.so tidak dimuat: isi APK didahulukan dari folder files/, OBB mod tidak dimuat");
        }
    }
    pthread_t t;
    if (pthread_create(&t, nullptr, Worker, nullptr) == 0) pthread_detach(t);
}

// Supaya file yang sama juga diterima AML dari folder mods (tata letak ModInfo AML).
struct AmlModInfo {
    char guid[48], name[48], version[24], author[48];
    unsigned short ver[4];
};
static AmlModInfo s_aml = {"sa.limitadjustment", "LimitAdjustment", LA_VERSION, "LimitAdjustment", {0, 26, 0, 0}};
extern "C" __attribute__((visibility("default"))) AmlModInfo* __GetModInfo() { return &s_aml; }
