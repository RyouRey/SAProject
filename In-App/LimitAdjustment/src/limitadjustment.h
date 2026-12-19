// LimitAdjustment - pengganti FLA & threadfix (GTA SA Android 2.10 arm64)
#pragma once
#include <stddef.h>
#include <stdint.h>

#define LA_VERSION "0.24"

struct Config {
    int enabled        = 1;    // 0 = library diam total
    int modelMemoryMb  = 384;  // batas BAWAH budget model; nilai stream.ini yang lebih besar dibiarkan
    int textureBudget  = 128;  // setara jumlah texture 1024x1024, asli 45. 0 = asli
    int textureSpeed   = 1500; // ribu texel per detik, asli 768. 0 = asli
    int filesFirst     = 1;    // file di files/ didahulukan dari isi APK
    int gameCache      = 0;    // 1 = pakai CINFO.BIN dan MINFO.BIN bawaan game (bisa basi)
    int pedLimit       = 280;  // ped hidup bersamaan, asli 140
    int vehicleLimit   = 220;  // kendaraan hidup bersamaan, asli 110
    int pedModels      = 1000; // jenis model ped, asli 278
    int vehicleModels  = 1000; // jenis model kendaraan, asli 212
    int objectLimit    = 700;   // asli 350
    int buildingLimit  = 20000; // asli 14000
    int dummyLimit     = 7000;  // asli 3500
    int colModelLimit  = 14000; // asli 10150
    int extraModels    = 2000;  // tambahan untuk model atomic/rusak/waktu/senjata/clump
    int visibleLimit   = 3000; // entity digambar per frame, asli 1000
    int alphaLimit     = 1000; // objek transparan, asli 200
    int coronaLimit    = 256;  // asli 64
    int imgLimit       = 32;   // arsip IMG, asli 8
    int instanceLimit  = 3000; // objek aktif di streaming, asli 1500
    int referenceLimit  = 8000;  // asli 3000
    int shadowLimit     = 128;   // asli 48
    int rtShadows       = 80;    // asli 40 slot
    int rtShadowsShown  = 20;    // asli 12 terdekat
    int occluderLimit   = 4000;  // asli 1000
    int activeOccluders = 64;    // asli 28
    int cullZoneLimit   = 3000;  // asli 1300
    int objectInfoLimit = 1000;  // asli 160
    int collisionLinks  = 200;   // asli 50
    int envMapLimit     = 16384; // asli 4096
    int waterLimit      = 4000; // vertex air, asli 1021 (quad, segitiga, daftar ikut)
    int waterBlocks     = 150;  // asli 70
    int carColors       = 256;  // asli 128
    int timecycBoxes    = 256;  // asli 32
    int particleLimit   = 3000; // asli 1000
    int handlingLimit   = 300;  // nama handling tambahan di luar 210
    int handlingAnimGroups = 60; // asli 30
    int pedsPerGroup    = 42;   // asli 21
    int carsPerGroup    = 31;   // asli 23, maksimum 31
    int zoneLimit       = 1000; // asli 380
    int mapZoneLimit    = 128;  // asli 39, dibulatkan ke kelipatan 128
    int audioZoneLimit  = 500;  // asli 158
    int coverLimit      = 512;  // asli 100, dibulatkan ke kelipatan 512
    int meleeCombos     = 1;    // asli 13, aktif = 30
    int iplIndexLimit   = 200;  // asli 40
    int iplInstLimit    = 16384; // asli 4096
    int specialDir      = 2000; // asli 550
    int cutsceneDir     = 2000; // asli 512
    int clothesDir      = 2000; // asli 550
    int pickupLimit     = 1500; // asli 620
    int carGenLimit     = 1500; // asli 500
    int radarLimit      = 500;  // asli 250
    int entryExitLimit  = 1000; // asli 455
    int stuntJumpLimit  = 512;  // asli 256
    int setPieceLimit   = 1000; // asli 210
    int restartLimit    = 50;   // asli 10 (rumah sakit dan polisi masing-masing)
    int scmMainSize     = 0;      // asli 270000; mengubahnya membuat save di tengah misi tidak cocok
    int scmMissionSize  = 200000; // asli 69000
    int runningScripts  = 200;  // asli 96
    int missionCleanup  = 127;  // asli 75
    int usedObjects     = 2000; // asli 395
    int scriptBrains    = 120;  // asli 70
    int switchCases     = 1;    // asli 75, aktif = 255
    int idSystem       = 1;    // 0 = semua kunci ID di bawah diabaikan
    int modelIds       = 22000; // asli 20000
    int txdFiles       = 7000;  // asli 5000
    int colFiles       = 1000;  // asli 255
    int iplFiles       = 800;   // asli 256
    int ifpFiles       = 400;   // asli 180
    int carRecordings  = 1000;  // asli 475
    int imgScripts     = 200;   // asli 82
    int animations     = 5000;  // asli 2500
    int worldSize      = 12000; // asli 6000
    int tracksBig      = 1;     // tracks.dat asli maks 46384 byte
    int framePacing    = 1;
    int fpsLimit       = 0;     // 0 = ikut game (30)
    int fpsRejected    = 0;     // fps_limit di bawah 20 yang ditolak
    int exactClock     = 1;     // jam game tidak membuang pecahan milidetik
    int vsync          = 1;     // 1 = jangan diubah
    int cpuAllCores    = 1;    // thread game boleh memakai semua core
    int assetCrashLog  = 1;    // assetscrash.log
    int dyno           = 1;    // ukur waktu tiap bagian frame, tulis ke log
    int dynoInterval   = 15;   // detik
    int statusInterval = 10;
    int tableInterval  = 60;
    int warnPercent    = 90;
};
extern Config g_cfg;
extern bool   g_patched; // false = mode aman / build tidak cocok / dimatikan

// config.cpp
bool ConfigLoad(const char* dir);        // false bila .ini belum ada
void ConfigWriteMissing(const char* dir); // buat .ini / tambah kunci yang belum ada

// log.cpp - pesan sebelum LogOpen ditampung dulu
bool LogOpen(const char* dir);
void Log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

// game.cpp
bool      GameInit();
void*     GameSym(const char* name);
uintptr_t GameBase();
bool      GameLayoutOk();
bool      SafeRead(void* dst, const void* src, size_t n);

// patch.cpp
struct Word { uint32_t off, expect, value; };
bool PatchWords(uintptr_t base, const char* name, const Word* w, int n); // semua cocok atau tidak sama sekali
bool PatchesApply(uintptr_t base);
// Mengganti isi satu slot GOT libGTASA.so (fungsi maupun alamat data). func = offset isi aslinya.
bool HookSlot(const char* name, uint32_t slot, uint32_t func, void* to, void** orig);

// world.cpp
bool WorldApply(uintptr_t base);

// visual.cpp
bool VisualApply(uintptr_t base);

// data.cpp
bool DataApply(uintptr_t base);
void DataTable();

// handling.cpp
bool HandlingApply(uintptr_t base);
int  HandlingUsed();
int  HandlingMax();

// save.cpp
bool SaveApply(uintptr_t base);
void SaveSecond();
void SaveTable();
uint8_t* CarGens(int* count, int** used); // titik parkir yang sedang dipakai game

// scm.cpp
bool ScmApply(uintptr_t base);
void ScmTable();
int      ScmMissionExtra(uint8_t** at);
uint8_t* ScmMissionSpace(int* size);
uint8_t* ScmBrains(int* count);

// ids.cpp
bool   IdsApply(uintptr_t base);
void   IdsTable();
const char* IdsKind(int id);
void   IdsStatus(char* out, size_t n);
void   IdsColProbe();
void** ModelPtrs(int* count); // daftar model yang sedang dipakai game

// ipl.cpp - ikut dipasang oleh ids.cpp
int  IplPrepare(uintptr_t base, int extra, Word* out);
void IplInstall(int extra);
int  IplSaveNext(int from, uint8_t* out19); // nomor IPL berikutnya yang tidak muat di save asli, -1 = habis
bool IplRestore(const uint8_t* in19);

// frame.cpp
bool FrameApply(uintptr_t base);
bool FrameStats(int* frames, double* avgMs, double* maxMs, int* late);
void FrameTable();

// shadows.cpp
bool ShadowsApply(uintptr_t base);
void ShadowsSecond();
void ShadowsTable();

// clock.cpp
bool ClockApply(uintptr_t base);
bool CacheApply(uintptr_t base);

// crash.cpp
bool CrashApply(uintptr_t base, const char* dir);
void CrashSecond();

// prof.cpp (dyno)
bool ProfApply(uintptr_t base);
void ProfReport(uint64_t nowMs);
void ProfSwap(int64_t ns);

// map.cpp
bool MapApply(uintptr_t base);

// pembantu bersama
struct Ref { uint32_t adrp, adrpWord, add, addWord; };                    // pasangan adrp + add/ldr
Word     PointAdrp(uintptr_t base, const Ref& r, const uint8_t* to);      // arahkan adrp ke halaman lain (data.cpp)
uint8_t* NearAlloc(uintptr_t base, size_t bytes);                         // memori dalam jangkauan adrp (data.cpp)
bool PoolGrowCopy(void* pool, int stride, int expect, int want);          // CPool yang sudah ada isinya (expand.cpp)
bool PoolGrow(void* pool, int stride, int expect, int want);              // CPool yang masih kosong (expand.cpp)
bool ListGrow(const char* sym, int dataSize, uint8_t** mem, int extra);   // CLinkList yang masih kosong (lists.cpp)

// lists.cpp
bool ListsApply(uintptr_t base);
void ListsAfterStreamingInit();
int  ListsImgUsed();
int  ListsImgLimit();

// files.cpp
bool FilesHook(uintptr_t base);

// expand.cpp (penyimpan model dikenali dari alamat penghitungnya)
bool ExpandApply(uintptr_t base);
int  ModelExtra(uintptr_t countOff);
int  ModelLimit(uintptr_t countOff);

struct Usage { int used; int limit; };
struct Peak  { int used = 0; bool warned = false; bool full = false; };
void ReportUsage(const char* name, Usage u, Peak& p);

void MemoryInit();      void MemoryTick();       void MemorySecond();  void MemoryTable();   void MemoryStatus(char* out, size_t n);
void StreamingInit();   void StreamingSecond();  void StreamingTable();
void TableRow(const char* name, int now, int peak, int limit);
void LimitsSetCount(const char* sym, int limit);
bool LimitsFull(void (*found)(const char*, int, int));
void LimitsInit();      void LimitsTick();       void LimitsSecond();  void LimitsTable();
void PerfInit();        void PerfTick(uint64_t nowMs); void PerfStatus(uint64_t nowMs, char* out, size_t n);
void PerfFreeCores();   uint32_t PerfFrames();
