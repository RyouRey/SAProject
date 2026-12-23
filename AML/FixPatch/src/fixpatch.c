// libFixPatch.so - perbaikan bug libGTASA.so (GTA SA Android 2.10 arm64).
// Sumber fix: SilentPatch (MIT, Silent) lewat catatan sa_modern. Lihat plans/FixKode-libGTASA.md.
//
// Mod AML: taruh libFixPatch.so di folder mods AML (di luar APK). AML memuatnya setelah libGTASA.so,
// lalu semua patch dipasang di constructor .so ini.
//
// Cara kerja:
//  - Setiap alamat dicocokkan dulu dengan isi aslinya. Kalau beda (sudah diubah mod lain), patch itu dilewati.
//  - Tiga jenis patch:
//      1. ganti 1..n instruksi di tempat;
//      2. ganti tujuan panggilan di GOT libGTASA (panggilan internal game memang lewat PLT);
//      3. lompat ke stub asm di .so ini (16 byte: LDR X16,#8 / BR X16 / alamat), stub kembali lewat X16.
//  - Hasil tiap fix ditulis ke Android/data/<paket>/cache/FixPatch.log dan logcat (tag FixPatch).
#include <android/log.h>
#include <android/looper.h>
#include <android/sensor.h>
#include <dlfcn.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <strings.h>
#include <math.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <pthread.h>
#include <jni.h>
#include <dirent.h>
#include <fcntl.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <time.h>
#include <stdatomic.h>

#define FIXPATCH_VERSION "1.78"
#define TAG "FixPatch"

static FILE* g_log;

static void LogOpen(void) {
    char pkg[128] = {0}, dir[320], path[400];
    FILE* f = fopen("/proc/self/cmdline", "r");
    if (f) { fread(pkg, 1, sizeof pkg - 1, f); fclose(f); }
    char* c = strchr(pkg, ':');
    if (c) *c = 0;
    snprintf(dir, sizeof dir, "/storage/emulated/%d/Android/data/%s/cache", (int)(getuid() / 100000), pkg);
    mkdir(dir, 0777); // biasanya sudah dibuat game/launcher
    snprintf(path, sizeof path, "%s/FixPatch.log", dir);
    g_log = fopen(path, "w");
}

static void LogV(int prio, const char* fmt, ...) {
    char msg[512];
    va_list a;
    va_start(a, fmt);
    vsnprintf(msg, sizeof msg, fmt, a);
    va_end(a);
    __android_log_print(prio, TAG, "%s", msg);
    if (g_log) { fprintf(g_log, "%s\n", msg); fflush(g_log); }
}
#define LOGI(...) LogV(ANDROID_LOG_INFO, __VA_ARGS__)
#define LOGW(...) LogV(ANDROID_LOG_WARN, __VA_ARGS__)

typedef struct { uint32_t off, expect, value; } Word;

static uintptr_t g_base;
static int g_ok, g_skip;

// ---------------------------------------------------------------- penulisan kode
static void FlushCode(uintptr_t a, size_t n) {
    for (uintptr_t p = a & ~15ul; p < a + n; p += 16) __asm__ volatile("dc cvau, %0" ::"r"(p));
    __asm__ volatile("dsb ish");
    for (uintptr_t p = a & ~15ul; p < a + n; p += 16) __asm__ volatile("ic ivau, %0" ::"r"(p));
    __asm__ volatile("dsb ish\n isb");
}

static bool MakeWritable(uintptr_t a, size_t n) {
    uintptr_t page = (uintptr_t)getpagesize(), p = a & ~(page - 1), e = (a + n + page - 1) & ~(page - 1);
    return mprotect((void*)p, e - p, PROT_READ | PROT_WRITE | PROT_EXEC) == 0;
}
static void MakeCode(uintptr_t a, size_t n) {
    uintptr_t page = (uintptr_t)getpagesize(), p = a & ~(page - 1), e = (a + n + page - 1) & ~(page - 1);
    mprotect((void*)p, e - p, PROT_READ | PROT_EXEC);
}

// Semua kata dicek dulu, baru ditulis. Gagal di tengah = semua dikembalikan.
static bool PatchWords(const char* name, const Word* w, int n) {
    for (int i = 0; i < n; i++) {
        uint32_t cur = *(volatile uint32_t*)(g_base + w[i].off);
        if (cur != w[i].expect) {
            LOGW("LEWATI %s: 0x%X berisi %08X, bukan %08X (sudah diubah mod lain?)", name, w[i].off, cur, w[i].expect);
            g_skip++;
            return false;
        }
    }
    for (int i = 0; i < n; i++) {
        uintptr_t a = g_base + w[i].off;
        if (!MakeWritable(a, 4)) {
            LOGW("GAGAL %s: memori kode tidak bisa ditulis", name);
            for (int k = 0; k < i; k++) {
                uintptr_t b = g_base + w[k].off;
                if (MakeWritable(b, 4)) *(volatile uint32_t*)b = w[k].expect;
                MakeCode(b, 4);
                FlushCode(b, 4);
            }
            g_skip++;
            return false;
        }
        *(volatile uint32_t*)a = w[i].value;
        MakeCode(a, 4);
        FlushCode(a, 4);
    }
    LOGI("OK %s", name);
    g_ok++;
    return true;
}

// Lompatan 16 byte ke stub: LDR X16,#8 ; BR X16 ; .quad tujuan. 'old' = 4 kata asli di tempat itu.
static bool PatchJump(const char* name, uint32_t off, const uint32_t old[4], void* to) {
    uint64_t t = (uint64_t)(uintptr_t)to;
    Word w[4] = {
        // tanpa data di dalam kode: mod lain (GlossHook dll.) yang meng-hook fungsi yang sama sesudah kita memindahkan
        // 4 instruksi ini ke tempat lain, dan "ldr x16, #8" rusak kalau dipindah
        {off + 0, old[0], 0xD2800010u | (uint32_t)(t & 0xFFFF) << 5},         // movz x16, #0-15
        {off + 4, old[1], 0xF2A00010u | (uint32_t)(t >> 16 & 0xFFFF) << 5},   // movk x16, #16-31
        {off + 8, old[2], 0xF2C00010u | (uint32_t)(t >> 32 & 0xFFFF) << 5},   // movk x16, #32-47
        {off + 12, old[3], 0xD61F0200u},                                      // br x16
    };
    return PatchWords(name, w, 4);
}

// Kembalikan halaman GOT/vtable jadi baca-saja, kecuali halaman itu (ikut) memuat .data yang masih ditulis game.
static void LockSlotPage(uintptr_t a, uintptr_t page) {
    if (a + page <= g_base + 0x852000) mprotect((void*)a, page, PROT_READ); // .data mulai 0x852000
}

// Ganti isi satu slot GOT libGTASA. 'func' = offset fungsi asli (dipakai untuk mengenali hook mod lain);
// 0 untuk fungsi impor dari library lain (libc/libm).
static bool HookSlot(const char* name, uint32_t slot, uint32_t func, void* to, void** orig) {
    void** p = (void**)(g_base + slot);
    if (!*p) { LOGW("LEWATI %s: slot GOT kosong", name); g_skip++; return false; }
    if (func && (uintptr_t)*p != g_base + func) LOGI("%s sudah di-hook mod lain, disambung", name);
    uintptr_t page = (uintptr_t)getpagesize(), a = (uintptr_t)p & ~(page - 1);
    if (mprotect((void*)a, page, PROT_READ | PROT_WRITE) != 0) { LOGW("GAGAL %s: GOT tidak bisa ditulis", name); g_skip++; return false; }
    *orig = *p;
    *(void* volatile*)p = to;
    LockSlotPage(a, page);
    LOGI("OK %s", name);
    g_ok++;
    return true;
}

// ---------------------------------------------------------------- C1: garis pandang dengan koordinat rusak
// PC/Android: koordinat NaN/tak hingga/sangat jauh membuat pencarian sektor berputar lama atau membaca di luar array.
// Fix (SilentPatch): koordinat x/y awal & akhir harus di (-100000, 100000), kalau tidak dianggap terhalang.
static bool CoordOk(const float* v) { return v[0] > -100000.0f && v[0] < 100000.0f && v[1] > -100000.0f && v[1] < 100000.0f; }

typedef bool (*PLOS_t)(const float*, const float*, void*, void**, bool, bool, bool, bool, bool, bool, bool, bool);
static PLOS_t o_ProcessLineOfSight;
static void* g_rawLOS;
static bool h_ProcessLineOfSight(const float* s, const float* e, void* cp, void** ent, bool b1, bool b2, bool b3, bool b4,
                                 bool b5, bool b6, bool b7, bool b8) {
    if (!CoordOk(s) || !CoordOk(e)) {
        *ent = NULL;
        return false;
    }
    return o_ProcessLineOfSight(s, e, cp, ent, b1, b2, b3, b4, b5, b6, b7, b8);
}

typedef bool (*GLOS_t)(const float*, const float*, bool, bool, bool, bool, bool, bool, bool);
static GLOS_t o_GetIsLineOfSightClear;
static bool h_GetIsLineOfSightClear(const float* s, const float* e, bool b1, bool b2, bool b3, bool b4, bool b5, bool b6,
                                    bool b7) {
    if (!CoordOk(s) || !CoordOk(e)) return false;
    return o_GetIsLineOfSightClear(s, e, b1, b2, b3, b4, b5, b6, b7);
}

// ---------------------------------------------------------------- C2: data ColModel sementara berisi sampah
// CColModel::AllocateData(...) memakai CMemoryMgr::Malloc dan tidak mengosongkan flag & data bayangan.
// Model sementara (ped, pintu/bumper/kap yang lepas) bisa membaca pointer sampah: crash saat mobil meledak.
typedef void (*Alloc_t)(void*, int, int, int, int, int, bool);
static Alloc_t o_AllocateData;
static void h_AllocateData(void* self, int sph, int box, int lin, int vtx, int tri, bool disks) {
    o_AllocateData(self, sph, box, lin, vtx, tri, disks);
    uint8_t* d = *(uint8_t**)((uint8_t*)self + 0x30); // m_pColData
    if (!d) return;
    d[7] &= 1;                    // flag: hanya bUsesDisks yang ditulis game, sisanya 0
    *(int32_t*)(d + 0x38) = 0;    // m_nNoOfShadTriangles
    *(int32_t*)(d + 0x3C) = 0;    // m_nNoOfShadTriangleVerts
    *(void**)(d + 0x40) = NULL;   // m_pTriCompressedShadVectorArray
    *(void**)(d + 0x48) = NULL;   // m_pShadTriangleArray
}

// ---------------------------------------------------------------- C3: pool objek penuh -> CObject::Create NULL
// Game hanya membuang objek sementara yang tidak terlihat. Kalau semuanya terlihat, Create gagal dan pemanggil
// (skrip, mesin minuman) memakai NULL tanpa cek. Fix: putaran kedua juga membuang objek sementara yang terlihat.
static void** g_objPool;                // CPools::ms_pObjectPool
static void (*g_WorldRemove)(void*);    // CWorld::Remove(CEntity*)

static int FreeTempObjectsAny(int num) {
    uint8_t* pool = (uint8_t*)*g_objPool;
    if (!pool) return 0;
    uint8_t* objs = *(uint8_t**)pool;
    int8_t* map = *(int8_t**)(pool + 8);
    int size = *(int32_t*)(pool + 0x10), freed = 0;
    for (int i = size - 1; i >= 0 && num > 0; i--) {
        if (map[i] < 0) continue;              // slot kosong
        uint8_t* o = objs + (size_t)i * 0x220; // sizeof(CObject)
        if (o[0x1A0] != 3) continue;           // ObjectCreatedBy == TEMP_OBJECT
        g_WorldRemove(o);
        void (**vt)(void*) = *(void (***)(void*))o;
        vt[1](o);                              // delete (destructor + operator delete)
        num--;
        freed++;
    }
    return freed;
}

typedef void* (*CreateI_t)(int, bool);
typedef void* (*CreateD_t)(void*);
static CreateI_t o_CreateI;
static CreateD_t o_CreateD;
static void* h_CreateI(int model, bool rw) {
    void* r = o_CreateI(model, rw);
    if (!r && FreeTempObjectsAny(5)) r = o_CreateI(model, rw);
    return r;
}
static void* h_CreateD(void* dummy) {
    void* r = o_CreateD(dummy);
    if (!r && FreeTempObjectsAny(5)) r = o_CreateD(dummy);
    return r;
}

// ---------------------------------------------------------------- G1: musuh terlalu jitu setelah pemain naik mobil
// m_pMyVehicle tetap terisi setelah ped turun, jadi jangkauan tembak penembak dikali 3 walau target jalan kaki.
// Fix: selama memanggil fungsi asli, m_pMyVehicle disembunyikan bila ped tidak sedang di kendaraan.
typedef float (*TWRM_t)(void*, void*);
static TWRM_t o_TWRM;
static float h_TWRM(void* target, void* owner) {
    uint8_t* t = (uint8_t*)target;
    if (t && owner && (t[0x5A] & 7) == 3 && !(t[0x585] & 1) && *(void**)(t + 0x708)) {
        void* v = *(void**)(t + 0x708);
        *(void**)(t + 0x708) = NULL;
        float r = o_TWRM(target, owner);
        *(void**)(t + 0x708) = v;
        return r;
    }
    return o_TWRM(target, owner);
}

// ---------------------------------------------------------------- C4: eskalator crash saat pemiliknya dibuang
// CStreaming::AddEntity membuang RwObject entity lama saat daftar penuh. Kalau entity itu pemilik eskalator aktif,
// anak tangganya ikut dihapus padahal sedang dipakai (crash dekat eskalator, misalnya mal Commerce).
// Fix: entity pemilik eskalator aktif dilewati. Fungsi ditulis ulang utuh (kecil), sama seperti aslinya.
typedef struct Link { void* item; struct Link *prev, *next; } Link;
static uint8_t** g_rwInstGot;   // slot GOT game untuk CStreaming::ms_rwObjectInstances
static uint8_t** g_escGot;      // slot GOT game untuk CEscalators::aArray
static void* (*o_AddEntity)(uint8_t*);

static bool OwnsActiveEscalator(void* e) {
    uint8_t* a = *g_escGot;
    for (int i = 0; i < 32; i++, a += 0x208) // sizeof(CEscalator)
        if (a[0x80] && a[0x81] && *(void**)(a + 0xB0) == e) return true; // bUsed, bActive, pOwnerEntity
    return false;
}
static Link* ListInsert(uint8_t* L, void* e) {
    Link *head = (Link*)L, *freeHead = (Link*)(L + 0x30), *freeTail = (Link*)(L + 0x48);
    Link* n = freeHead->next;
    if (n == freeTail) return NULL;
    n->item = e;
    n->next->prev = n->prev; // keluar dari daftar kosong
    n->prev->next = n->next;
    n->next = head->next;    // masuk di depan daftar terpakai
    head->next->prev = n;
    n->prev = head;
    head->next = n;
    return n;
}
static void* h_AddEntity(uint8_t* e) {
    if ((e[0x5A] & 6) == 2) return NULL; // ped & kendaraan tidak dicatat
    uint8_t* L = *g_rwInstGot;
    Link* n = ListInsert(L, e);
    if (n) return n;
    Link *head = (Link*)L, *tail = (Link*)(L + 0x18);
    for (Link* p = tail->prev; p != head; p = p->prev) {
        uint8_t* ent = (uint8_t*)p->item;
        if (ent[0x29] & 0x24) continue; // bImBeingRendered | bStreamingDontDelete
        if (OwnsActiveEscalator(ent)) continue;
        void (**vt)(void*) = *(void (***)(void*))ent;
        vt[0x48 / 8](ent); // DeleteRwObject
        break;
    }
    return ListInsert(L, e);
}

// ---------------------------------------------------------------- G6: mobil acak masuk impound, bukan mobil pemain
// Kendaraan yang dihapus streamer tetap tercatat di daftar "kendaraan menarik"; kendaraan baru di slot pool yang
// sama lalu dianggap milik pemain dan disimpan di garasi impound. Fix: destructor CVehicle menghapusnya dari daftar.
static void (*g_RemoveInteresting)(void*);
static void (*o_VehicleDtor)(void*);
static void h_VehicleDtor(void* v) {
    g_RemoveInteresting(v);
    o_VehicleDtor(v);
}

// ---------------------------------------------------------------- G12: mobil car generator di interior tidak terlihat
// Interior dibangun di atas peta (z >= 950), tapi kendaraan generator dibuat di area 0 (luar), jadi tidak pernah
// digambar di tempatnya (misalnya dua mobil di rumah Madd Dogg). Fix (SilentPatch): kendaraan itu masuk semua area.
__attribute__((visibility("hidden"))) void fp_cargen_area(uint8_t* v) {
    float* m = *(float**)(v + 0x18);
    float z = m ? m[14] : *(float*)(v + 0x10);
    if (z >= 950.0f) v[0x4B] = 13; // m_areaCode = semua area
}

// ---------------------------------------------------------------- G13: lengan ped (IK) jadi NaN, tembakannya ikut NaN
// IKChain_c::MoveBonesToTarget memanggil acos dengan dot product yang bisa sedikit di bawah -1 (normalisasi kurang
// presisi), hasilnya NaN dan menetap di tulang lengan. Fix: input acos dijepit ke [-1, 1] untuk semua panggilan acosf
// di libGTASA (di luar rentang itu acos selalu NaN, jadi hasil normal tidak berubah). Bagian kedua di QuatToEuler (stub).
static float (*o_acosf)(float);
static float h_acosf(float x) {
    if (x < -1.0f) x = -1.0f;
    else if (x > 1.0f) x = 1.0f;
    return o_acosf(x);
}

// ---------------------------------------------------------------- V5: semburan jet Hydra kadang hilang
// CPlane::PreRender memberi efek nozzle matriks hasil CMatrix operator*, yang word flag-nya berisi sisa stack.
// Kalau kebetulan bernilai "identity", RenderWare menggambar semburan di titik (0,0,0) peta. Fix: flag dikosongkan,
// hanya untuk panggilan dari CPlane::PreRender (alamat kembali dicek).
static void (*o_FxSetMatrix)(void*, void*);
static void h_FxSetMatrix(void* fx, void* mat) {
    uintptr_t ra = (uintptr_t)__builtin_return_address(0);
    if (mat && ra >= g_base + 0x69AA14 && ra < g_base + 0x69BDE0) *(volatile uint32_t*)((uint8_t*)mat + 0xC) = 0;
    o_FxSetMatrix(fx, mat);
}

// ---------------------------------------------------------------- G15: polisi motor tetap menembak tanpa bintang
// Sopir motor polisi diberi urutan tugas (naik motor + drive-by ke pemain). Saat motornya kembali patroli karena
// bintang hilang, urutan itu tidak dibatalkan. Fix (SilentPatch): urutan yang berisi drive-by dibatalkan di situ.
static bool (*g_SeqContains)(void*, int);
__attribute__((visibility("hidden"))) void fp_bike_abort(uint8_t* v) {
    uint8_t* ped = *(uint8_t**)(v + 0x5A0);           // pDriver
    if (!ped || !g_SeqContains) return;
    uint8_t* intel = *(uint8_t**)(ped + 0x538);       // CPedIntelligence
    if (!intel) return;
    void* task = *(void**)(intel + 0x20);             // tugas primer (TASK_PRIORITY_PRIMARY)
    if (!task) return;
    void** vt = *(void***)task;
    if (((int (*)(void*))vt[5])(task) != 244) return; // GetTaskType == TASK_COMPLEX_SEQUENCE
    if (!g_SeqContains(task, 1022)) return;           // berisi TASK_SIMPLE_GANG_DRIVEBY
    ((bool (*)(void*, void*, int, void*))vt[7])(task, ped, 1, NULL); // MakeAbortable(URGENT)
}

// ---------------------------------------------------------------- G16: mobil meledak selalu kehilangan roda kiri depan
// CDamageManager::FuckCarCompletely memilih roda yang lepas dari 0..2 (roda kanan belakang tidak pernah), lalu
// CAutomobile::BlowUpCar selalu melempar & menyembunyikan roda kiri depan, apa pun yang dipilih. Fix: pilihan 0..3, dan
// roda yang dilempar adalah roda yang dicatat lepas (roda tengah kendaraan 6 roda tidak diurus).
static void* (*g_FrameGetLTM)(void*);
extern __attribute__((visibility("hidden"))) uintptr_t fp_wh_spawn, fp_wh_forall, fp_wh_cb;
__attribute__((visibility("hidden"))) int fp_wheel_node(uint8_t* car) {
    static const int node[4] = {5, 7, 2, 4};     // FL, RL, FR, RR -> CAR_WHEEL_LF, _LR, _RF, _RR
    int first = -1;
    for (int i = 0; i < 4 && first < 0; i++)
        if (car[0x75D + i] == 2 && *(void**)(car + 0x800 + node[i] * 8)) first = i; // m_Wheel[i] == DT_WHEEL_MISSING
    if (first < 0) return 5;
    // Q3 AllowMultipleWheelsBeExploded (JPatch): sampai 3 roda lain ikut lepas (roda pertama diurus fp_wh_stub)
    for (int n = 0; n < 3; n++) {
        int i = rand() & 3;
        void* frame = *(void**)(car + 0x800 + node[i] * 8);
        if (i == first || car[0x75D + i] == 2 || !frame) continue;
        car[0x75D + i] = 2;
        ((void* (*)(void*, int, unsigned))fp_wh_spawn)(car, node[i], 1);
        uint8_t* atomic = NULL;
        ((void* (*)(void*, void*, void*))fp_wh_forall)(frame, (void*)fp_wh_cb, &atomic);
        if (atomic) atomic[2] = 0; // sembunyikan, sama seperti BlowUpCar
    }
    return node[first];
}

// ---------------------------------------------------------------- G18: trailer artict3 tidak bisa disambung berantai
// CTrailer::GetTowBarPos hanya memberi titik derek bila diminta posisi umum, jadi trailer lain tidak pernah bisa
// menempel ke artict3. Fix (SilentPatch): artict3 memberi kait misc_b di belakangnya.
__attribute__((visibility("hidden"))) int fp_artict3(uint8_t* t, float* out) {
    if (*(int16_t*)(t + 0x32) != 591 || !g_FrameGetLTM) return 0; // MODEL_ARTICT3
    void* f = *(void**)(t + 0x8A8);                                // m_aCarNodes[CAR_MISC_B]
    if (!f) return 0;
    float* m = (float*)g_FrameGetLTM(f);
    out[0] = m[12]; out[1] = m[13]; out[2] = m[14];
    return 1;
}

// ---------------------------------------------------------------- G19: New Game mewarisi sisa game sebelumnya
// CGame::ReInitGameObjectVariables tidak mengembalikan variabel ini ke nilai awal, jadi New Game / load dari game
// yang sedang jalan mewarisinya: senjata tetap setelah mati/ditangkap (pacar), respray & bom gratis, timer ambulans,
// pemadam & pengemudi gila, teks bantuan keluar mobil, penghitung skill, dan setelan misi yang terputus (latihan gang
// war, zona militer, detonasi jarak jauh, SAM Area 51/kapal induk). Fix (SilentPatch): diset ke nilai awal dulu;
// load lalu membaca nilai yang tersimpan seperti biasa.
typedef struct { const char* sym; int size; uint32_t value; } ResetVar;
static const ResetVar kReset[] = {
    {"_ZN10CGameLogic23bPenaltyForDeathAppliesE", 1, 1},
    {"_ZN10CGameLogic24bPenaltyForArrestAppliesE", 1, 1},
    {"_ZN8CGarages15RespraysAreFreeE", 1, 0},
    {"_ZN8CGarages12BombsAreFreeE", 1, 0},
    {"_ZN8CCarCtrl24LastTimeAmbulanceCreatedE", 4, 0},
    {"_ZN8CCarCtrl24LastTimeFireTruckCreatedE", 4, 0},
    {"_ZN10CPlayerPed39bHasDisplayedPlayerQuitEnterCarHelpTextE", 1, 0},
    {"_ZN6CStats19m_CycleSkillCounterE", 4, 0},
    {"_ZN6CStats23m_SwimUnderWaterCounterE", 4, 0},
    {"_ZN6CStats15m_WeaponCounterE", 4, 0},
    {"_ZN6CStats21m_LastWeaponTypeFiredE", 4, 0},
    {"_ZN6CStats14m_DeathCounterE", 4, 0},
    {"_ZN6CStats18m_MaxHealthCounterE", 4, 0},
    {"_ZN6CStats20m_AddToHealthCounterE", 4, 0},
    {"_ZN9CGangWars16bTrainingMissionE", 1, 0},
    {"_ZN9CGangWars32bCanTriggerGangWarWhenOnAMissionE", 1, 0},
    {"_ZN10CCullZones22bMilitaryZonesDisabledE", 1, 0},
    {"_ZN8CVehicle24bDisableRemoteDetonationE", 1, 0},
    {"_ZN8CVehicle33bDisableRemoteDetonationOnContactE", 1, 0},
    {"_ZN7CObject22bArea51SamSiteDisabledE", 1, 0},
    {"_ZN7CObject31bAircraftCarrierSamSiteDisabledE", 1, 1},
};
static void* g_resetAddr[sizeof kReset / sizeof kReset[0]];
static float* g_madDriver;
static uint32_t g_rng = 12345;
__attribute__((visibility("hidden"))) void fp_newgame_reset(void) {
    for (unsigned i = 0; i < sizeof kReset / sizeof kReset[0]; i++) {
        if (!g_resetAddr[i]) continue;
        if (kReset[i].size == 1) *(uint8_t*)g_resetAddr[i] = (uint8_t)kReset[i].value;
        else *(uint32_t*)g_resetAddr[i] = kReset[i].value;
    }
    if (g_madDriver) { // CGeneral::GetRandomNumberInRange(600.0f, 1200.0f)
        g_rng = g_rng * 1103515245u + 12345u;
        *g_madDriver = 600.0f + (float)((g_rng >> 16) & 0xFFFF) / 65536.0f * 600.0f;
    }
}

// ---------------------------------------------------------------- G20: garasi impound tidak berfungsi
// Bagian 1: hanya mobil & motor yang disimpan di impound (helikopter, pesawat, trailer, perahu tidak muat/tidak bisa
// dikeluarkan). Bagian 2 & 3 berupa patch kata di pemasangan.
static void (*o_StoreImpound)(uint8_t*);
static void h_StoreImpound(uint8_t* v) {
    int base = *(int32_t*)(v + 0x734), type = *(int32_t*)(v + 0x738);
    bool ok = base == 9 || (base == 0 && type != 3 && type != 4 && type != 11); // BIKE; AUTOMOBILE bukan HELI/PLANE/TRAILER
    if (ok) o_StoreImpound(v);
}

// ---------------------------------------------------------------- V9: frame model dengan nama typo tidak ditemukan
// Beberapa model bawaan memberi nama frame berbeda dari tabel game, jadi bagiannya tidak pernah ditemukan: roda tengah
// kiri DFT-30, suspensi Dumper, lampu belakang Uranus, sikat Sweeper, radar Predator/Tropic, elevator kanan Dodo.
// Fix (SilentPatch): pencocokan nama juga menerima nama typo itu.
static const char* const kFrameTypos[][2] = {
    {"wheel_lm_dummy", "wheel_lm"}, {"transmission_f", "transmision_f"}, {"transmission_r", "transmision_r"},
    {"taillights", "tailights"},    {"taillights2", "tailights2"},       {"misc_a", "misca"},
    {"misc_b", "miscb"},            {"boat_moving_hi", "boat_moving"},   {"elevator_r", "elevator"},
};
__attribute__((visibility("hidden"))) int fp_frame_match(const char* name, const char* node) {
    if (!name || !node) return 1;
    if (strcasecmp(name, node) == 0) return 0;
    for (unsigned i = 0; i < sizeof kFrameTypos / sizeof kFrameTypos[0]; i++)
        if (strcasecmp(kFrameTypos[i][0], name) == 0 && strcasecmp(kFrameTypos[i][1], node) == 0) return 0;
    return 1;
}

// ---------------------------------------------------------------- V10: bagian bergerak yang tidak pernah bergerak
// Dipanggil setelah CAutomobile::PreRender. Scoop kap Phoenix membuka dengan gas lalu bergetar, sikat Sweeper berputar
// (mesin hidup) dan parabola Newsvan berputar. Fix (SilentPatch); butuh V9 untuk sikat Sweeper (nama frame misca/miscb).
static void (*g_SetCompRot)(void*, void*, int, float, bool);
static void* (*g_GetFrameFromId)(void*, int);
static void** g_modelInfo;
static float* g_timeStep;
static uint32_t* g_timeMs;
static void* (*g_FrameUpdate)(void*);
static void Dirty(void* f) { if (f && g_FrameUpdate) g_FrameUpdate(f); }
__attribute__((visibility("hidden"))) void fp_moving_parts(uint8_t* car) {
    int model = *(int16_t*)(car + 0x32);
    if (model != 603 && model != 574 && model != 582) return;
    int status = car[0x5A] >> 3;
    bool engine = car[0x568] & 0x10;                       // bEngineOn
    bool driven = status == 0 || status == 2 || status == 3; // PLAYER, SIMPLE, PHYSICS
    void* miscA = *(void**)(car + 0x8A0);
    void* miscB = *(void**)(car + 0x8A8);
    float ts = *g_timeStep;
    float* prop = (float*)(car + 0xB8C);                    // PropRotate
    float* gun = (float*)(car + 0xB80);                     // GunOrientation
    if (model == 603 && miscA && engine) {                  // Phoenix: scoop kap (misc_a)
        uint8_t* mi = (uint8_t*)g_modelInfo[model];
        void* mframe = mi ? g_GetFrameFromId(*(void**)(mi + 0x40), 20) : NULL;
        if (mframe) memcpy((uint8_t*)miscA + 0x20, (uint8_t*)mframe + 0x20, 0x40); // matriks frame model
        float angle = 0.0f, gas = *(float*)(car + 0x608);
        if (fabsf(gas) > 0.0f) {
            if (*prop < 1.3f) angle = *prop = fminf(*prop + 0.1f * ts, 1.3f);
            else angle = *prop + sinf((float)(*g_timeMs % 10000) / 70.0f) * 0.13f;
        } else if (*prop > 0.0f) {
            angle = *prop = fmaxf(*prop - 0.05f * ts, 0.0f);
        }
        g_SetCompRot(car, miscA, 0, angle, false);
        Dirty(miscA);
    } else if (model == 574 && engine && driven) {         // Sweeper: sikat (misc_a, misc_b)
        float a = ts * 0.3f;
        g_SetCompRot(car, miscA, 2, a, false);
        g_SetCompRot(car, miscB, 2, -a, false);
        Dirty(miscA);
        Dirty(miscB);
    } else if (model == 582 && driven && miscA) {          // Newsvan: parabola (misc_a)
        *gun += ts * 0.05f;
        if (*gun > 6.2831853f) *gun -= 6.2831853f;
        g_SetCompRot(car, miscA, 2, *gun, true);
        Dirty(miscA);
    }
}

// ---------------------------------------------------------------- C5: kereta yang tersimpan di garasi membuat crash
// CStoredCar::RestoreCar tidak punya kasus kereta, jadi kereta yang tersimpan (lewat mod/trik) dibuat sebagai
// CAutomobile dan game crash. Fix: kereta tidak dikeluarkan, slot garasinya dikosongkan.
__attribute__((visibility("hidden"))) int fp_stored_train(uint8_t* sc) {
    int model = *(uint16_t*)(sc + 0x12);
    uint8_t* mi = model ? (uint8_t*)g_modelInfo[model] : NULL;
    if (!mi || *(int32_t*)(mi + 0x6C) != 6) return 0; // VEHICLE_TYPE_TRAIN
    *(uint16_t*)(sc + 0x12) = 0;
    LOGW("C5: kereta (model %d) di garasi dibuang agar tidak crash", model);
    return 1;
}

// ---------------------------------------------------------------- V11: LOD muncul terlalu dekat dengan kendaraan RC
// CRenderer::ConstructRenderList menghitung skala jarak LOD dari posisi CJ, padahal kamera mengikuti kendaraan RC
// (misi Supply Lines, mobil RC). Fix (SilentPatch): kendaraan pemain/RC dipakai di tempat CJ untuk tes itu.
static void* (*g_FindPlayerPed)(int);
static void* (*g_FindPlayerVehicle)(int, bool);
__attribute__((visibility("hidden"))) void* fp_lod_focus(void) {
    void* ped = g_FindPlayerPed(-1);
    void* veh = g_FindPlayerVehicle(-1, true); // kendaraan RC bila ada, kalau tidak kendaraan yang dinaiki
    return veh ? veh : ped;
}

// ---------------------------------------------------------------- V12: kamera WASTED amblas ke tanah
// Tulang punggung ped yang mati bisa sedikit di bawah collision tanah, jadi garis kamera dari punggung langsung
// menabrak tanah dan seluruh adegan WASTED dilihat dari bawah peta. Fix (SilentPatch): bila ada permukaan sampai
// 0.25 m di atas punggung, titik punggung untuk kamera diangkat 0.1 m di atas permukaan itu.
static void** g_ignoreEntity;
__attribute__((visibility("hidden"))) void fp_dead_spine(void* ped, float* pos) {
    PLOS_t los = o_ProcessLineOfSight ? o_ProcessLineOfSight : (PLOS_t)g_rawLOS;
    if (!los || !g_ignoreEntity) return;
    float start[3] = {pos[0], pos[1], pos[2] + 0.25f};
    uint8_t cp[64];
    void* hit = NULL;
    *g_ignoreEntity = ped;
    if (los(start, pos, cp, &hit, true, false, false, true, false, false, true, false)) pos[2] = ((float*)cp)[2] + 0.1f;
    *g_ignoreEntity = NULL;
}

// ---------------------------------------------------------------- G25: mobil yang diperbaiki tidak kembali seperti semula
// Dipanggil di akhir CAutomobile::Fix (respray, cheat, skrip), menggantikan reset 3 bouncing panel aslinya.
// Fix (SilentPatch): pintu, bumper, panel & bagian misc kembali ke frame model (bukan hanya rotasinya dinolkan, yang
// membengkokkan bagian yang di model memang miring, mis. bumper depan Rumpo); kait derek Towtruck/Tractor (bouncing
// panel 0) tetap ada; roda tengah Rhino disembunyikan lagi.
static void* (*g_GetFirstObject)(void*);
__attribute__((visibility("hidden"))) void fp_fix_after(uint8_t* car) {
    int model = *(int16_t*)(car + 0x32);
    void** nodes = (void**)(car + 0x800);
    uint8_t* mi = (uint8_t*)g_modelInfo[model];
    void* clump = mi ? *(void**)(mi + 0x40) : NULL;
    for (int i = 8; i < 25; i++) { // CAR_DOOR_RF .. CAR_MISC_E
        void* mf = (nodes[i] && clump) ? g_GetFrameFromId(clump, i) : NULL;
        if (!mf) continue;
        memcpy((uint8_t*)nodes[i] + 0x20, (uint8_t*)mf + 0x20, 0x40);
        *(uint32_t*)((uint8_t*)nodes[i] + 0x2C) &= ~0x20003u; // RwMatrixUpdate
        Dirty(nodes[i]);
    }
    bool keepHitch = (model == 525 && nodes[21]) || (model == 531 && nodes[17]); // TOWTRUCK misc_b, TRACTOR boot
    if (!keepHitch) *(int16_t*)(car + 0x8C8) = -1;
    *(int16_t*)(car + 0x8E8) = -1;
    *(int16_t*)(car + 0x908) = -1;
    if (model == 432 && g_GetFirstObject) { // RHINO: roda tengah (WHEEL_RM, WHEEL_LM)
        for (int k = 0; k < 2; k++) {
            void* f = nodes[k ? 6 : 3];
            uint8_t* obj = f ? (uint8_t*)g_GetFirstObject(f) : NULL;
            if (obj) obj[2] = 0; // rwObjectSetFlags(obj, 0)
        }
    }
}

// ---------------------------------------------------------------- G26: New Game tanpa pemadam, car generator IPL, stunt jump
// Pickup (termasuk pemadam api), car generator dan stunt jump dari IPL teks hanya dibaca sekali saat game pertama
// dimuat, tapi New Game dari game yang sedang jalan menghapus semuanya. Fix (SilentPatch): barisnya disimpan saat
// IPL dibaca, lalu dibaca ulang di New Game (CCranes::InitCranes dari CGame::ReInitGameObjectVariables, cabang
// bukan-load). Load tetap mengambilnya dari save.
typedef struct { char* line; int arg; } IplLine;
static IplLine* g_ipl[3];
static int g_iplN[3], g_iplCap[3];
static bool g_iplReloading;
uintptr_t fp_lp_fn, fp_lc_fn, fp_ls_fn;
__attribute__((visibility("hidden"))) void fp_ipl_capture(int kind, const char* line, int arg) {
    if (g_iplReloading || !line) return;
    if (g_iplN[kind] == g_iplCap[kind]) {
        int cap = g_iplCap[kind] ? g_iplCap[kind] * 2 : 64;
        IplLine* n = (IplLine*)realloc(g_ipl[kind], cap * sizeof(IplLine));
        if (!n) return;
        g_ipl[kind] = n;
        g_iplCap[kind] = cap;
    }
    char* c = strdup(line);
    if (!c) return;
    g_ipl[kind][g_iplN[kind]].line = c;
    g_ipl[kind][g_iplN[kind]].arg = arg;
    g_iplN[kind]++;
}
static void (*o_InitCranes)(void);
static void h_InitCranes(void) {
    if ((uintptr_t)__builtin_return_address(0) == g_base + 0x4D5EA8) { // dari ReInitGameObjectVariables (New Game)
        g_iplReloading = true;
        for (int i = 0; i < g_iplN[0]; i++) ((void (*)(const char*))fp_lp_fn)(g_ipl[0][i].line);
        for (int i = 0; i < g_iplN[1]; i++) ((void (*)(const char*, int))fp_lc_fn)(g_ipl[1][i].line, g_ipl[1][i].arg);
        for (int i = 0; i < g_iplN[2]; i++) ((void (*)(const char*))fp_ls_fn)(g_ipl[2][i].line);
        g_iplReloading = false;
        LOGI("G26: New Game membaca ulang %d pickup, %d car generator, %d stunt jump", g_iplN[0], g_iplN[1], g_iplN[2]);
    }
    o_InitCranes();
}

// ---------------------------------------------------------------- V13: animasi ganti radio menggerakkan seluruh badan CJ
// CVehicle::ProcessDrivingAnims memutar animasi radio (dibuat untuk duduk di mobil biasa) ke seluruh badan, juga di
// Kart. Fix (SilentPatch, Wesser, B1ack_Wh1te): tidak ada animasi radio di Kart; di tempat lain hanya kepala dan
// lengan kanan yang ikut, dan di perahu yang dikemudikan berdiri animasinya tidak parsial.
static void* (*g_GetAssoc)(void*, unsigned);
static void* (*g_BlendAnim)(void*, int, int, float);
__attribute__((visibility("hidden"))) void* fp_radio_anim(void* clump) {
    if (g_GetAssoc(clump, 95)) return NULL;           // ANIM_STD_CAR_SIT_KART
    uint8_t* a = (uint8_t*)g_BlendAnim(clump, 0, 189, 4.0f); // ANIM_STD_PED, ANIM_STD_CAR_RADIO
    if (!a) return NULL;
    int n = *(int16_t*)(a + 0x18);
    uint8_t* nodes = *(uint8_t**)(a + 0x20);
    for (int i = 0; nodes && i < n; i++) {
        uint8_t* node = nodes + i * 0x20;
        uint8_t* seq = *(uint8_t**)(node + 0x10);
        if (!seq || !(seq[4] & 0x10)) continue;          // SEQ_HAS_BONETAG
        switch (*(int16_t*)seq) {
        case 5: case 21: case 22: case 23: case 24: case 25: case 26: case 301: break; // kepala, lengan & tangan kanan
        default: *(void**)(node + 0x10) = NULL; break;
        }
    }
    if (g_GetAssoc(clump, 81)) *(uint16_t*)(a + 0x46) &= ~0x10; // ANIM_STD_BOAT_DRIVE: bukan ABA_FLAG_ISPARTIAL
    return a;
}

// ---------------------------------------------------------------- A7: penumpang berkomentar saat menabrak ped
// Penumpang hanya berkomentar CAR_HIT_PED di CAutomobile::VehicleDamage, saat ped yang terdorong ke dinding merusak
// mobil; menabrak ped sampai jatuh jarang memicunya. Fix (SilentPatch): komentarnya diucapkan saat kendaraan pemain
// menjatuhkan ped (CPed::KillPedWithCar), dengan TAXI_HIT_PED sebagai cadangan (suara ped biasa tidak punya
// CAR_HIT_PED); VehicleDamage tidak lagi mengucapkannya untuk ped.
static void* (*g_PickPassenger)(void*);
static int16_t (*g_Say)(void*, uint16_t, uint32_t, float, uint8_t, uint8_t, uint8_t);
__attribute__((visibility("hidden"))) void fp_hit_comment(void* vehicle) {
    void* p = g_PickPassenger(vehicle);
    if (p && g_Say(p, 36, 0, 1.0f, 0, 0, 0) < 0) g_Say(p, 223, 0, 1.0f, 0, 0, 0); // CAR_HIT_PED, TAXI_HIT_PED
}

// ---------------------------------------------------------------- A8: kalimat suara yang salah tempat di tabel suara
// Fix (SilentPatch): (1) kalimat yang tersimpan di konteks yang salah dipindah ke konteks yang dicari game, untuk
// suara yang punya kalimat di konteks pertama dan tidak di konteks kedua: VBFYST2 (CHA/RUN_FROM_FIGH/SAVE/SHOCKE),
// VWMOTR1 (MUGGING -> MUGGED), pemilik toko (SHOOT_GENERIC -> SHOP_CLOSED, CAR_ON_FIRE -> CAR_FIRE), CJ
// (JACKING_CAR_FEMALE -> JACKING_CAR_FEM), FAM3 (ATTACK_PLAYER_LIKE -> ATTACK_BY_PLAYER_LIKE), LAPDM1
// (ARREST_CRIMINAL -> ARREST_CRIM). (2) konteks global yang tidak terhubung ke tabel tipe ped padahal kalimatnya ada:
// obrolan pacar & pemilik toko, sorakan CJ saat merebut wilayah, ejekan geng ke Triad, Rifa & Da Nang.
static void* Sym(void* h, const char* s);
static bool MakeDataWritable(void* p, size_t n) {
    uintptr_t page = (uintptr_t)getpagesize(), a = (uintptr_t)p & ~(page - 1), e = ((uintptr_t)p + n + page - 1) & ~(page - 1);
    return mprotect((void*)a, e - a, PROT_READ | PROT_WRITE) == 0;
}
static int MoveCtx8(uint8_t* t, int voices, int voice, int from, int to) {
    uint8_t* f = t + (from * voices + voice) * 2; uint8_t* d = t + (to * voices + voice) * 2;
    if (f[0] == 255 || f[1] == 255 || d[0] != 255 || d[1] != 255) return 0;
    d[0] = f[0]; d[1] = f[1]; f[0] = f[1] = 255;
    return 1;
}
static int MoveCtx16(int16_t* t, int voices, int voice, int from, int to) {
    int16_t* f = t + (from * voices + voice) * 2; int16_t* d = t + (to * voices + voice) * 2;
    if (f[0] == -1 || f[1] == -1 || d[0] != -1 || d[1] != -1) return 0;
    d[0] = f[0]; d[1] = f[1]; f[0] = f[1] = -1;
    return 1;
}
static const int16_t kSpecific[][3] = { // konteks global, tipe ped audio, konteks spesifik
    {56, 4, 9}, // CONV_IGNORED
    {114, 4, 64}, // GUN_COOL
    {133, 4, 67}, // LIKE_DISMISS_REPLY
    {161, 4, 68}, // PCONV_AGREE_BAD
    {162, 4, 69}, // PCONV_AGREE_GOOD
    {163, 4, 70}, // PCONV_ANS_NO
    {164, 4, 71}, // PCONV_DISMISS
    {165, 4, 72}, // PCONV_GREET_FEM
    {166, 4, 73}, // PCONV_GREET_MALE
    {167, 4, 74}, // PCONV_PART_FEM
    {168, 4, 75}, // PCONV_PART_MALE
    {169, 4, 76}, // PCONV_QUESTION
    {170, 4, 77}, // PCONV_STATE_BAD
    {171, 4, 78}, // PCONV_STATE_GOOD
    {179, 4, 80}, // SAVED
    {181, 4, 82}, // SHOCKED
    {227, 4, 83}, // TRAPPED
    {115, 4, 107}, // GUN_RUN
    {208, 2, 102}, // TAKE_TURF_LAS_COLINAS
    {209, 2, 104}, // TAKE_TURF_LOS_FLORES
    {210, 2, 96}, // TAKE_TURF_EAST_BEACH
    {211, 2, 97}, // TAKE_TURF_EAST_LS
    {212, 2, 101}, // TAKE_TURF_JEFFERSON
    {213, 2, 99}, // TAKE_TURF_GLEN_PARK
    {214, 2, 100}, // TAKE_TURF_IDLEWOOD
    {215, 2, 98}, // TAKE_TURF_GANTON
    {216, 2, 103}, // TAKE_TURF_LITTLE_MEXICO
    {217, 2, 107}, // TAKE_TURF_WILLOWFIELD
    {218, 2, 105}, // TAKE_TURF_PLAYA_DEL_SEVILLE
    {219, 2, 106}, // TAKE_TURF_TEMPLE
    {5, 3, 67}, // ABUSE_TRIAD
    {7, 3, 66}, // ABUSE_RIFA
    {8, 3, 109}, // ABUSE_DA_NANG
};
static void FixSpeechTables(void* h) {
    uint8_t* gen = (uint8_t*)Sym(h, "gGenSpeechLookup");
    int16_t* gfd = (int16_t*)Sym(h, "gGfdSpeechLookup");
    int16_t* ply = (int16_t*)Sym(h, "gPlySpeechLookup");
    int16_t* gng = (int16_t*)Sym(h, "gGngSpeechLookup");
    int16_t* emg = (int16_t*)Sym(h, "gEmgSpeechLookup");
    int16_t* ctx = (int16_t*)Sym(h, "gSpeechContextLookup");
    if (!gen || !gfd || !ply || !gng || !emg || !ctx) { g_skip++; return; }
    // ukuran tabel 2.10: GEN 103x209 (byte), GFD 120x18, PLY 111x20, GNG 112x52, EMG 34x46, konteks 360x8
    if (!MakeDataWritable(gen, 103 * 209 * 2) || !MakeDataWritable(gfd, 120 * 18 * 4) || !MakeDataWritable(ply, 111 * 20 * 4) ||
        !MakeDataWritable(gng, 112 * 52 * 4) || !MakeDataWritable(emg, 34 * 46 * 4) || !MakeDataWritable(ctx, 360 * 16)) {
        LOGW("GAGAL A8: tabel suara tidak bisa ditulis"); g_skip++; return;
    }
    int moved = 0, linked = 0;
    for (int v = 0; v < 209; v++) {
        moved += MoveCtx8(gen, 209, v, 98, 22);   // CHA -> CHAT
        moved += MoveCtx8(gen, 209, v, 99, 49);   // RUN_FROM_FIGH -> RUN_FROM_FIGHT
        moved += MoveCtx8(gen, 209, v, 100, 18);  // SAVE -> SAVED
        moved += MoveCtx8(gen, 209, v, 101, 19);  // SHOCKE -> SHOCKED
    }
    moved += MoveCtx8(gen, 209, 153, 92, 16);     // VWMOTR1: MUGGING -> MUGGED
    for (int v = 0; v < 18; v++) {
        moved += MoveCtx16(gfd, 18, v, 86, 117);  // SHOOT_GENERIC -> SHOP_CLOSED
        moved += MoveCtx16(gfd, 18, v, 110, 3);   // CAR_ON_FIRE -> CAR_FIRE
    }
    for (int v = 0; v < 20; v++) moved += MoveCtx16(ply, 20, v, 11, 26);  // JACKING_CAR_FEMALE -> JACKING_CAR_FEM
    for (int v = 0; v < 52; v++) moved += MoveCtx16(gng, 52, v, 105, 52); // ATTACK_PLAYER_LIKE -> ATTACK_BY_PLAYER_LIKE
    for (int v = 0; v < 46; v++) moved += MoveCtx16(emg, 46, v, 32, 23);  // ARREST_CRIMINAL -> ARREST_CRIM
    for (unsigned k = 0; k < sizeof kSpecific / sizeof kSpecific[0]; k++) {
        for (int i = 0; i < 360 && ctx[i * 8] != -1; i++) {
            if (ctx[i * 8] != kSpecific[k][0]) continue;
            int16_t* cell = &ctx[i * 8 + kSpecific[k][1] + 1];
            if (*cell == -1) { *cell = kSpecific[k][2]; linked++; }
            break;
        }
    }
    LOGI("OK A8 tabel suara: %d kalimat dipindah, %d konteks dihubungkan", moved, linked);
    g_ok++;
}

// ---------------------------------------------------------------- A9: CJ diam saat menjawab obrolan cuaca
// Jawaban cuaca CJ hanya direkam di mood CD dan CF, dan cadangan mood (GetNextMoodToUse) tidak pernah ke CD, jadi
// di mood lain CJ diam. Fix (SilentPatch): untuk jawaban cuaca, mood selain CF memakai CD.
__attribute__((visibility("hidden"))) int fp_cj_mood(int ctx, int mood) {
    if ((ctx == 67 || ctx == 68) && mood != 3) return 2; // PLY_WEATHER_DISL/LIKE_REPLY: bukan MOOD_CF -> MOOD_CD
    return mood;
}

// ---------------------------------------------------------------- A10: CJ tidak pernah membalas polisi di bintang 1
// Kalimat CJ saat dikejar (CHASED) hanya menjawab kalimat SOLO polisi di tugas membunuh, padahal di bintang 1 polisi
// menangkap (CTaskComplexArrestPed), yang juga mengucapkan SOLO tanpa dijawab. Fix (SilentPatch): CJ menjawab di sini
// juga, hanya saat jalan kaki, 3,5 detik kemudian, dengan peluang 0,6.
__attribute__((visibility("hidden"))) void fp_arrest_solo(uint8_t* task, int said) {
    uint8_t* target = *(uint8_t**)(task + 0x20);
    if ((int16_t)said >= 0 && target && !(target[0x585] & 1)) g_Say(target, 44, 3500, 0.6f, 0, 0, 0); // CHASED
}

// ---------------------------------------------------------------- A11: polisi tidak pernah meminta dilindungi/menyerah
// CTaskComplexKillPedOnFootArmed mengucapkan COVER_ME dan SURROUNDED hanya untuk ped dalam grup, dan polisi tidak
// dalam grup. Fix (SilentPatch): polisi dianggap punya teman untuk diteriaki bila lebih dari satu polisi mengejar.
// Hanya di 4 tempat itu (alamat kembali dicek); hasilnya hanya dites null di sana.
static void* (*o_GetPedsGroup)(void*);
static uint8_t* (*g_FindPlayerWanted)(int);
static void* h_GetPedsGroup(void* ped) {
    uintptr_t ra = (uintptr_t)__builtin_return_address(0) - g_base;
    void* r = o_GetPedsGroup(ped);
    if ((ra == 0x5E62DC || ra == 0x5E70C8 || ra == 0x5E7A98 || ra == 0x5E7B98) && ped && *(int32_t*)((uint8_t*)ped + 0x720) == 6) {
        uint8_t* w = g_FindPlayerWanted(-1);
        return (w && w[0x18] > 1) ? (r ? r : ped) : NULL; // m_nCopsInPursuit
    }
    return r;
}

// ---------------------------------------------------------------- stub asm
// Alamat kembali diisi saat patch dipasang.
uintptr_t fp_ret_nitro, fp_gun_out, fp_gun_gang, fp_gun_crim;
uintptr_t fp_plane_fn, fp_ret_plane, fp_star_state, fp_star_xform, fp_ret_star;
void fp_nitro_stub(void);
void fp_gun_stub(void);
void fp_plane_stub(void);
void fp_star_stub(void);
uintptr_t fp_bmx_findplayer, fp_bmx_onfire, fp_bmx_go, fp_bmx_skip;
uintptr_t fp_gw_ingroup, fp_gw_go, fp_gw_skip;
uintptr_t fp_dmg_ret;
uintptr_t fp_cg_ret1, fp_cg_add, fp_cg_go, fp_cg_skip;
void fp_bmx_stub(void);
void fp_gw_stub(void);
void fp_dmg_stub(void);
void fp_cg_stub1(void);
void fp_cg_stub2(void);
uintptr_t fp_q2e_ret;
void fp_q2e_stub(void);
uintptr_t fp_rd_ret, fp_dr_ret, fp_bk_join, fp_bk_ret;
void fp_rd_stub(void);
void fp_dr_stub(void);
void fp_bk_stub(void);
uintptr_t fp_wh_spawn, fp_wh_forall, fp_wh_cb, fp_wh_ret, fp_tb_ltm, fp_tb_none, fp_tb_ret, fp_tr_ret;
void fp_wh_stub(void);
void fp_tb_stub(void);
void fp_tr_stub(void);
uintptr_t fp_ng_x19, fp_ng_ret;
void fp_ng_stub(void);
uintptr_t fp_wt_ret, fp_wt_topic, fp_wt_say, fp_wt_back, fp_wt_fem, fp_sp_say, fp_sp_other;
void fp_wt_stub1(void);
void fp_wt_stub2(void);
void fp_sp_stub(void);
uintptr_t fp_ex_used, fp_ex_touse, fp_ex_ret, fp_fr_hit, fp_fr_miss;
void fp_ex_stub(void);
void fp_fr_stub(void);
uintptr_t fp_pr_cont;
void fp_pr_stub(void);
uintptr_t fp_sc_cont, fp_lod_none, fp_lod_ret;
void fp_sc_stub(void);
void fp_lod_stub(void);
uintptr_t fp_ds_bone, fp_ds_ret;
void fp_ds_stub(void);
uintptr_t fp_hm_onmission, fp_hm_isplayer, fp_hm_skip, fp_hm_ret;
void fp_cop_stub(void);
void fp_hm_stub(void);
uintptr_t fp_fx_ret, fp_lp_ret, fp_lp_x1, fp_lc_ret, fp_ls_ret, fp_ls_x1;
void fp_fx_stub(void);
void fp_lp_stub(void);
void fp_lc_stub(void);
void fp_ls_stub(void);
uintptr_t fp_ra_ret;
void fp_ra_stub(void);
uintptr_t fp_ab_say, fp_ab_ret, fp_ab_none, fp_at_isplayer, fp_at_ret7, fp_at_say, fp_at_none, fp_kp_getpad, fp_kp_ret;
void fp_ab_stub(void);
void fp_at_stub(void);
void fp_kp_stub(void);
uintptr_t fp_md_back, fp_md_mood, fp_md_x22, fp_md_ret, fp_as_say, fp_as_ret;
void fp_md_stub(void);
void fp_as_stub(void);

__asm__(
    ".text\n"
    ".p2align 2\n"
    ".hidden fp_nitro_stub\n"
    ".globl fp_nitro_stub\n"
    "fp_nitro_stub:\n"
    // CAutomobile::NitrousControl: pendinginan = max(0.25, 1 - max(0, gas)). Gas negatif (mundur) tidak lagi
    // membuat nitro terisi sampai 2x lebih cepat.
    "  ldr s3, [x19, #0x608]\n" // m_fGasPedal
    "  movi d5, #0\n"
    "  fmaxnm s3, s3, s5\n"
    "  ldr s4, [x8, #0x1e0]\n"
    "  fmov s5, #0.25\n"
    "  fsub s3, s1, s3\n"
    "  adrp x16, fp_ret_nitro\n"
    "  ldr x16, [x16, :lo12:fp_ret_nitro]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_gun_stub\n"
    ".globl fp_gun_stub\n"
    "fp_gun_stub:\n"
    // CTaskSimpleGunControl::ProcessPed: pegangan miring ala gangster untuk GANG1..GANG10 & DEALER (7..17),
    // dan CRIMINAL (20) lewat cek tambahan asli game. Polisi (6) tidak lagi.
    "  cmp w8, #7\n"
    "  b.lt 1f\n"
    "  cmp w8, #18\n"
    "  b.lt 2f\n"
    "  cmp w8, #20\n"
    "  b.eq 3f\n"
    "1: adrp x16, fp_gun_out\n"
    "  ldr x16, [x16, :lo12:fp_gun_out]\n"
    "  br x16\n"
    "2: adrp x16, fp_gun_gang\n"
    "  ldr x16, [x16, :lo12:fp_gun_gang]\n"
    "  br x16\n"
    "3: adrp x16, fp_gun_crim\n"
    "  ldr x16, [x16, :lo12:fp_gun_crim]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_plane_stub\n"
    ".globl fp_plane_stub\n"
    "fp_plane_stub:\n"
    // CPlane::FindPlaneCreationCoors: CheckCameraCollisionBuildings meminta nomor sektor, bukan koordinat.
    // sektor = floor(x / 50 + 60). x2..x4 sudah diisi game sebelum titik ini.
    "  mov w16, #50\n"
    "  scvtf s6, w16\n"
    "  mov w16, #60\n"
    "  scvtf s7, w16\n"
    "  fdiv s0, s0, s6\n"
    "  fdiv s1, s1, s6\n"
    "  fadd s0, s0, s7\n"
    "  fadd s1, s1, s7\n"
    "  fcvtms w0, s0\n"
    "  fcvtms w1, s1\n"
    "  add x5, sp, #0x8\n"
    "  adrp x16, fp_plane_fn\n"
    "  ldr x16, [x16, :lo12:fp_plane_fn]\n"
    "  blr x16\n"
    "  adrp x16, fp_ret_plane\n"
    "  ldr x16, [x16, :lo12:fp_ret_plane]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_star_stub\n"
    ".globl fp_star_stub\n"
    "fp_star_stub:\n"
    // CClouds::Render, bintang jatuh: tekstur dilepas dulu (RwRenderStateSet(TEXTURERASTER, NULL)), lalu
    // RwIm3DTransform seperti aslinya. Tanpa ini garisnya memakai tekstur sisa dan tampak hitam.
    "  str s16, [x0, #0x8]\n"
    "  stp s2, s3, [x0, #0x24]\n"
    "  str s0, [x0, #0x2c]\n"
    "  sub sp, sp, #32\n"
    "  stp x0, x1, [sp]\n"
    "  stp x2, x3, [sp, #16]\n"
    "  mov w0, #1\n"
    "  mov x1, xzr\n"
    "  adrp x16, fp_star_state\n"
    "  ldr x16, [x16, :lo12:fp_star_state]\n"
    "  blr x16\n"
    "  ldp x2, x3, [sp, #16]\n"
    "  ldp x0, x1, [sp]\n"
    "  add sp, sp, #32\n"
    "  adrp x16, fp_star_xform\n"
    "  ldr x16, [x16, :lo12:fp_star_xform]\n"
    "  blr x16\n"
    "  adrp x16, fp_ret_star\n"
    "  ldr x16, [x16, :lo12:fp_ret_star]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_bmx_stub\n"
    ".globl fp_bmx_stub\n"
    "fp_bmx_stub:\n"
    // CFire::ProcessFire, BMX dekat api: CJ ikut terbakar hanya kalau dia pengendara BMX itu (x22 = BMX).
    "  mov w0, #-1\n"
    "  adrp x16, fp_bmx_findplayer\n"
    "  ldr x16, [x16, :lo12:fp_bmx_findplayer]\n"
    "  blr x16\n"
    "  ldr x8, [x22, #0x5a0]\n"
    "  cmp x8, x0\n"
    "  b.ne 1f\n"
    "  adrp x16, fp_bmx_onfire\n"
    "  ldr x16, [x16, :lo12:fp_bmx_onfire]\n"
    "  blr x16\n"
    "  mov w0, #-1\n"
    "  adrp x16, fp_bmx_go\n"
    "  ldr x16, [x16, :lo12:fp_bmx_go]\n"
    "  br x16\n"
    "1:\n"
    "  adrp x16, fp_bmx_skip\n"
    "  ldr x16, [x16, :lo12:fp_bmx_skip]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_gw_stub\n"
    ".globl fp_gw_stub\n"
    "fp_gw_stub:\n"
    // CGangWars::ReleasePedsInAttackWave: anggota grup pemain (x22) tetap punya blip saat gang war selesai.
    "  sub sp, sp, #32\n"
    "  stp x10, x11, [sp]\n"
    "  str x12, [sp, #16]\n"
    "  mov x0, x22\n"
    "  adrp x16, fp_gw_ingroup\n"
    "  ldr x16, [x16, :lo12:fp_gw_ingroup]\n"
    "  blr x16\n"
    "  ldp x10, x11, [sp]\n"
    "  ldr x12, [sp, #16]\n"
    "  add sp, sp, #32\n"
    "  tbnz w0, #0, 1f\n"
    "  ldr x8, [x23]\n"
    "  mov x10, #0x9d09\n"
    "  movk x10, #0x3940, lsl #16\n"
    "  movk x10, #0xf8a, lsl #32\n"
    "  adrp x16, fp_gw_go\n"
    "  ldr x16, [x16, :lo12:fp_gw_go]\n"
    "  br x16\n"
    "1:\n"
    "  adrp x16, fp_gw_skip\n"
    "  ldr x16, [x16, :lo12:fp_gw_skip]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_dmg_stub\n"
    ".globl fp_dmg_stub\n"
    "fp_dmg_stub:\n"
    // CPhysical::SetDamagedPieceRecord: entity kedua (s8 = fReverseNormal < 0) memakai pieceB, bukan pieceA.
    "  fcmp s8, #0.0\n"
    "  b.mi 1f\n"
    "  ldrb w8, [x21, #0x21]\n"
    "  b 2f\n"
    "1: ldrb w8, [x21, #0x24]\n"
    "2: ldr x0, [x19, #0x128]\n"
    "  add x22, x19, #0x128\n"
    "  str s0, [x19, #0x124]\n"
    "  adrp x16, fp_dmg_ret\n"
    "  ldr x16, [x16, :lo12:fp_dmg_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_cg_stub1\n"
    ".globl fp_cg_stub1\n"
    "fp_cg_stub1:\n"
    "  ldrb w8, [x19, #0xd]\n"
    "  orr w8, w8, #1\n"
    "  strb w8, [x19, #0xd]\n"
    "  mov x0, x21\n"
    "  bl fp_cargen_area\n"
    "  mov x0, x21\n"
    "  adrp x16, fp_cg_ret1\n"
    "  ldr x16, [x16, :lo12:fp_cg_ret1]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_cg_stub2\n"
    ".globl fp_cg_stub2\n"
    "fp_cg_stub2:\n"
    "  mov x0, x21\n"
    "  bl fp_cargen_area\n"
    "  mov x0, x21\n"
    "  adrp x16, fp_cg_add\n"
    "  ldr x16, [x16, :lo12:fp_cg_add]\n"
    "  blr x16\n"
    "  cmp w20, #0x24c\n"
    "  b.ne 1f\n"
    "  adrp x16, fp_cg_go\n"
    "  ldr x16, [x16, :lo12:fp_cg_go]\n"
    "  br x16\n"
    "1:\n"
    "  adrp x16, fp_cg_skip\n"
    "  ldr x16, [x16, :lo12:fp_cg_skip]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_q2e_stub\n"
    ".globl fp_q2e_stub\n"
    "fp_q2e_stub:\n"
    // BoneNode_c::QuatToEuler: sy (s11) dijepit ke [-1, 1] sebelum sqrt(1 - sy*sy); s0 = -sy seperti aslinya.
    "  fmov s2, #1.0\n"
    "  fminnm s11, s11, s2\n"
    "  fmov s2, #-1.0\n"
    "  fmaxnm s11, s11, s2\n"
    "  fneg s0, s11\n"
    "  fmsub s1, s11, s11, s10\n"
    "  fsqrt s8, s1\n"
    "  mov v1.16b, v8.16b\n"
    "  adrp x16, fp_q2e_ret\n"
    "  ldr x16, [x16, :lo12:fp_q2e_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_rd_stub\n"
    ".globl fp_rd_stub\n"
    "fp_rd_stub:\n"
    // CVehicle::RemoveDriver: kendaraan yang sudah hancur (status 5) tetap hancur, tidak diubah jadi ABANDONED.
    "  add x19, x20, #0x5a0\n"
    "  and w9, w8, #0xf8\n"
    "  cmp w9, #0x28\n"
    "  b.eq 1f\n"
    "  orr w9, wzr, #0x20\n"
    "  bfxil w9, w8, #0, #3\n"
    "  strb w9, [x20, #0x5a]\n"
    "1:\n"
    "  adrp x16, fp_rd_ret\n"
    "  ldr x16, [x16, :lo12:fp_rd_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_dr_stub\n"
    ".globl fp_dr_stub\n"
    "fp_dr_stub:\n"
    // CTaskComplexCarSlowBeDraggedOut::PrepareVehicleForPedExit: sama, status hancur dipertahankan.
    "  ldrb w10, [x8, #0x5a]\n"
    "  and w11, w10, #0xf8\n"
    "  cmp w11, #0x28\n"
    "  b.eq 1f\n"
    "  and w10, w10, #0x7\n"
    "  orr w9, w10, w9\n"
    "  strb w9, [x8, #0x5a]\n"
    "1:\n"
    "  adrp x16, fp_dr_ret\n"
    "  ldr x16, [x16, :lo12:fp_dr_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_bk_stub\n"
    ".globl fp_bk_stub\n"
    "fp_bk_stub:\n"
    // CCarAI::BackToCruisingIfNoWantedLevel: setelah JoinCarWithRoadSystem, batalkan drive-by sopir.
    "  mov x0, x19\n"
    "  adrp x16, fp_bk_join\n"
    "  ldr x16, [x16, :lo12:fp_bk_join]\n"
    "  blr x16\n"
    "  mov x0, x19\n"
    "  bl fp_bike_abort\n"
    "  add x8, x19, #0x4e9\n"
    "  orr w9, wzr, #0x100\n"
    "  adrp x16, fp_bk_ret\n"
    "  ldr x16, [x16, :lo12:fp_bk_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_wh_stub\n"
    ".globl fp_wh_stub\n"
    "fp_wh_stub:\n"
    // CAutomobile::BlowUpCar: roda yang dilempar & disembunyikan = roda yang lepas (x20 = mobil).
    "  sub sp, sp, #16\n"
    "  mov x0, x20\n"
    "  bl fp_wheel_node\n"
    "  str w0, [sp]\n"
    "  mov w1, w0\n"
    "  orr w2, wzr, #1\n"
    "  mov x0, x20\n"
    "  adrp x16, fp_wh_spawn\n"
    "  ldr x16, [x16, :lo12:fp_wh_spawn]\n"
    "  blr x16\n"
    "  ldr w9, [sp]\n"
    "  add sp, sp, #16\n"
    "  add x10, x20, #0x800\n"
    "  ldr x0, [x10, w9, uxtw #3]\n"
    "  str xzr, [sp, #8]\n"
    "  adrp x16, fp_wh_cb\n"
    "  ldr x1, [x16, :lo12:fp_wh_cb]\n"
    "  add x2, sp, #8\n"
    "  adrp x16, fp_wh_forall\n"
    "  ldr x16, [x16, :lo12:fp_wh_forall]\n"
    "  blr x16\n"
    "  adrp x16, fp_wh_ret\n"
    "  ldr x16, [x16, :lo12:fp_wh_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_tb_stub\n"
    ".globl fp_tb_stub\n"
    "fp_tb_stub:\n"
    // CAutomobile::GetTowBarPos: tanpa misc_a, kait derek memakai misc_b (Tug).
    "  ldr x8, [x0, #0x8a0]\n"
    "  cbnz x8, 1f\n"
    "  ldr x8, [x0, #0x8a8]\n"
    "  cbnz x8, 1f\n"
    "  adrp x16, fp_tb_none\n"
    "  ldr x16, [x16, :lo12:fp_tb_none]\n"
    "  br x16\n"
    "1: mov x0, x8\n"
    "  adrp x16, fp_tb_ltm\n"
    "  ldr x16, [x16, :lo12:fp_tb_ltm]\n"
    "  blr x16\n"
    "  adrp x16, fp_tb_ret\n"
    "  ldr x16, [x16, :lo12:fp_tb_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_tr_stub\n"
    ".globl fp_tr_stub\n"
    "fp_tr_stub:\n"
    // CTrailer::GetTowBarPos (awal fungsi): artict3 memberi kaitnya sendiri, selain itu fungsi asli.
    "  stp x29, x30, [sp, #-48]!\n"
    "  stp x0, x1, [sp, #16]\n"
    "  stp x2, x3, [sp, #32]\n"
    "  bl fp_artict3\n"
    "  cbz w0, 1f\n"
    "  ldp x29, x30, [sp], #48\n"
    "  mov w0, #1\n"
    "  ret\n"
    "1: ldp x2, x3, [sp, #32]\n"
    "  ldp x0, x1, [sp, #16]\n"
    "  ldp x29, x30, [sp], #48\n"
    "  str x19, [sp, #-0x20]!\n"
    "  stp x29, x30, [sp, #0x10]\n"
    "  add x29, sp, #0x10\n"
    "  mov x19, x1\n"
    "  adrp x16, fp_tr_ret\n"
    "  ldr x16, [x16, :lo12:fp_tr_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_ng_stub\n"
    ".globl fp_ng_stub\n"
    "fp_ng_stub:\n"
    // CGame::ReInitGameObjectVariables (awal fungsi): reset variabel dulu, lalu prolog asli (adrp diganti alamat jadi).
    "  stp x29, x30, [sp, #-16]!\n"
    "  bl fp_newgame_reset\n"
    "  ldp x29, x30, [sp], #16\n"
    "  str x19, [sp, #-0x20]!\n"
    "  stp x29, x30, [sp, #0x10]\n"
    "  add x29, sp, #0x10\n"
    "  adrp x19, fp_ng_x19\n"
    "  ldr x19, [x19, :lo12:fp_ng_x19]\n"
    "  adrp x16, fp_ng_ret\n"
    "  ldr x16, [x16, :lo12:fp_ng_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_wt_stub1\n"
    ".globl fp_wt_stub1\n"
    "fp_wt_stub1:\n"
    // CPedToPlayerConversations::Update: topik dipilih dari 0..7 (cuaca ikut), bukan 0..6.
    "  scvtf s0, w8\n"
    "  fmul s0, s0, s1\n"
    "  fmov s16, #8.0\n"
    "  fmul s0, s0, s16\n"
    "  fcvtzs w1, s0\n"
    "  adrp x16, fp_wt_ret\n"
    "  ldr x16, [x16, :lo12:fp_wt_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_wt_stub2\n"
    ".globl fp_wt_stub2\n"
    "fp_wt_stub2:\n"
    // Jawaban "ya" untuk pembuka negatif: topik cuaca dijawab WEATHER_DISL_REPLY, bukan kalimat menolak.
    "  adrp x16, fp_wt_topic\n"
    "  ldr x16, [x16, :lo12:fp_wt_topic]\n"
    "  ldr w16, [x16]\n"
    "  cmp w16, #7\n"
    "  b.ne 1f\n"
    "  fmov s0, #1.0\n"
    "  mov w1, #0xe9\n"
    "  adrp x16, fp_wt_say\n"
    "  ldr x16, [x16, :lo12:fp_wt_say]\n"
    "  br x16\n"
    "1: ldr x8, [x23]\n"
    "  ldr w8, [x8, #0x720]\n"
    "  cmp w8, #0x16\n"
    "  b.eq 2f\n"
    "  adrp x16, fp_wt_back\n"
    "  ldr x16, [x16, :lo12:fp_wt_back]\n"
    "  br x16\n"
    "2:\n"
    "  adrp x16, fp_wt_fem\n"
    "  ldr x16, [x16, :lo12:fp_wt_fem]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_sp_stub\n"
    ".globl fp_sp_stub\n"
    "fp_sp_stub:\n"
    // CPedDamageResponseCalculator::ComputeWillKillPed: gas air mata, pilox, pemadam -> PAIN_SPRAYED.
    "  fmov s0, #1.0\n"
    "  cmp w8, #0x35\n"
    "  b.ne 1f\n"
    "  mov w1, #0x165\n"
    "  adrp x16, fp_sp_say\n"
    "  ldr x16, [x16, :lo12:fp_sp_say]\n"
    "  br x16\n"
    "1: mov w1, #0x15c\n"
    "  cmp w8, #17\n"
    "  b.eq 2f\n"
    "  cmp w8, #41\n"
    "  b.eq 2f\n"
    "  cmp w8, #42\n"
    "  b.eq 2f\n"
    "  adrp x16, fp_sp_other\n"
    "  ldr x16, [x16, :lo12:fp_sp_other]\n"
    "  br x16\n"
    "2:\n"
    "  adrp x16, fp_sp_say\n"
    "  ldr x16, [x16, :lo12:fp_sp_say]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_ex_stub\n"
    ".globl fp_ex_stub\n"
    "fp_ex_stub:\n"
    // CVehicleModelInfo::CreateInstance, model tanpa extras: permintaan extras (ms_compsToUse) ikut dihapus.
    "  adrp x8, fp_ex_used\n"
    "  ldr x8, [x8, :lo12:fp_ex_used]\n"
    "  orr w22, wzr, #0xff\n"
    "  strb w22, [x8]\n"
    "  adrp x9, fp_ex_touse\n"
    "  ldr x9, [x9, :lo12:fp_ex_touse]\n"
    "  mov w10, #0xfe\n"
    "  strb w10, [x9]\n"
    "  strb w10, [x9, #1]\n"
    "  adrp x16, fp_ex_ret\n"
    "  ldr x16, [x16, :lo12:fp_ex_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_fr_stub\n"
    ".globl fp_fr_stub\n"
    "fp_fr_stub:\n"
    // CClumpModelInfo::FindFrameFromNameWithoutIdCB: strcasecmp diganti pencocokan yang menerima nama typo.
    "  mov x1, x0\n"
    "  mov x0, x21\n"
    "  bl fp_frame_match\n"
    "  cbnz w0, 1f\n"
    "  adrp x16, fp_fr_hit\n"
    "  ldr x16, [x16, :lo12:fp_fr_hit]\n"
    "  br x16\n"
    "1:\n"
    "  adrp x16, fp_fr_miss\n"
    "  ldr x16, [x16, :lo12:fp_fr_miss]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_pr_stub\n"
    ".globl fp_pr_stub\n"
    "fp_pr_stub:\n"
    // CAutomobile::PreRender (awal fungsi): jalankan fungsi asli, lalu fp_moving_parts(this).
    "  stp x29, x30, [sp, #-32]!\n"
    "  mov x29, sp\n"
    "  str x0, [sp, #16]\n"
    "  bl 1f\n"
    "  ldr x0, [sp, #16]\n"
    "  bl fp_moving_parts\n"
    "  ldp x29, x30, [sp], #32\n"
    "  ret\n"
    "1: sub sp, sp, #0x1e0\n"
    "  stp d15, d14, [sp, #0x140]\n"
    "  stp d13, d12, [sp, #0x150]\n"
    "  stp d11, d10, [sp, #0x160]\n"
    "  adrp x16, fp_pr_cont\n"
    "  ldr x16, [x16, :lo12:fp_pr_cont]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_sc_stub\n"
    ".globl fp_sc_stub\n"
    "fp_sc_stub:\n"
    // CStoredCar::RestoreCar (awal fungsi): kereta -> NULL, selain itu fungsi asli.
    "  stp x29, x30, [sp, #-32]!\n"
    "  mov x29, sp\n"
    "  str x0, [sp, #16]\n"
    "  bl fp_stored_train\n"
    "  cbz w0, 1f\n"
    "  ldp x29, x30, [sp], #32\n"
    "  mov x0, xzr\n"
    "  ret\n"
    "1: ldr x0, [sp, #16]\n"
    "  ldp x29, x30, [sp], #32\n"
    "  str x21, [sp, #-0x30]!\n"
    "  stp x20, x19, [sp, #0x10]\n"
    "  stp x29, x30, [sp, #0x20]\n"
    "  add x29, sp, #0x20\n"
    "  adrp x16, fp_sc_cont\n"
    "  ldr x16, [x16, :lo12:fp_sc_cont]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_lod_stub\n"
    ".globl fp_lod_stub\n"
    "fp_lod_stub:\n"
    // CRenderer::ConstructRenderList: "pemain" untuk tes area & ketinggian = kendaraan pemain/RC bila ada.
    "  bl fp_lod_focus\n"
    "  mov x20, x0\n"
    "  cbnz x20, 1f\n"
    "  adrp x16, fp_lod_none\n"
    "  ldr x16, [x16, :lo12:fp_lod_none]\n"
    "  br x16\n"
    "1: ldrb w8, [x20, #0x4b]\n"
    "  adrp x16, fp_lod_ret\n"
    "  ldr x16, [x16, :lo12:fp_lod_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_ds_stub\n"
    ".globl fp_ds_stub\n"
    "fp_ds_stub:\n"
    // CCam::ProcessPedsDeadBaby: GetBonePosition(SPINE1) lalu fp_dead_spine(ped, &posisi). x1 = &posisi.
    "  sub sp, sp, #16\n"
    "  stp x8, x1, [sp]\n"
    "  mov x0, x8\n"
    "  orr w2, wzr, #0x3\n"
    "  orr w3, wzr, #0x1\n"
    "  adrp x16, fp_ds_bone\n"
    "  ldr x16, [x16, :lo12:fp_ds_bone]\n"
    "  blr x16\n"
    "  ldp x0, x1, [sp]\n"
    "  bl fp_dead_spine\n"
    "  add sp, sp, #16\n"
    "  adrp x16, fp_ds_ret\n"
    "  ldr x16, [x16, :lo12:fp_ds_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_cop_stub\n"
    ".globl fp_cop_stub\n"
    "fp_cop_stub:\n"
    // CRunningScript::GetCorrectPedModelIndexForEmergencyServiceType, lapd1/sfpd1/lvpd1/lapdm1: polisi skrip
    // memakai COPTYPE_MOTORCYCLE (1) untuk lapdm1 (model 284), COPTYPE_NORMAL (0) untuk lainnya.
    "  cmp w1, #0x6\n"
    "  b.ne 1f\n"
    "  ldr w8, [x2]\n"
    "  cmp w8, #284\n"
    "  cset w8, eq\n"
    "  str w8, [x2]\n"
    "1: ret\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_hm_stub\n"
    ".globl fp_hm_stub\n"
    "fp_hm_stub:\n"
    // CPlane::DoPlaneGenerationAndRemoval (Maverick polisi saat kerusuhan): ped dalam grup tidak disuruh kabur
    // sendiri selama pemain menjalankan misi (x21 = grup ped, x20 = ped).
    "  cbz x21, 1f\n"
    "  adrp x16, fp_hm_onmission\n"
    "  ldr x16, [x16, :lo12:fp_hm_onmission]\n"
    "  blr x16\n"
    "  tbz w0, #0, 1f\n"
    "  adrp x16, fp_hm_skip\n"
    "  ldr x16, [x16, :lo12:fp_hm_skip]\n"
    "  br x16\n"
    "1: mov x0, x20\n"
    "  adrp x16, fp_hm_isplayer\n"
    "  ldr x16, [x16, :lo12:fp_hm_isplayer]\n"
    "  blr x16\n"
    "  tbz w0, #0, 2f\n"
    "  adrp x16, fp_hm_skip\n"
    "  ldr x16, [x16, :lo12:fp_hm_skip]\n"
    "  br x16\n"
    "2: ldrb w8, [x20, #0x548]\n"
    "  adrp x16, fp_hm_ret\n"
    "  ldr x16, [x16, :lo12:fp_hm_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_fx_stub\n"
    ".globl fp_fx_stub\n"
    "fp_fx_stub:\n"
    // CAutomobile::Fix (akhir): ganti reset bouncing panel asli dengan fp_fix_after(this).
    "  mov x0, x19\n"
    "  bl fp_fix_after\n"
    "  adrp x16, fp_fx_ret\n"
    "  ldr x16, [x16, :lo12:fp_fx_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_lp_stub\n"
    ".globl fp_lp_stub\n"
    "fp_lp_stub:\n"
    // CFileLoader::LoadPickup (awal): simpan baris IPL, lalu prolog asli (adrp diganti alamat jadi).
    "  stp x29, x30, [sp, #-32]!\n"
    "  mov x29, sp\n"
    "  stp x0, x1, [sp, #16]\n"
    "  mov x1, x0\n"
    "  mov w0, #0\n"
    "  ldr w2, [sp, #24]\n"
    "  bl fp_ipl_capture\n"
    "  ldp x0, x1, [sp, #16]\n"
    "  ldp x29, x30, [sp], #32\n"
    "  sub sp, sp, #0x20\n"
    "  stp x29, x30, [sp, #0x10]\n"
    "  add x29, sp, #0x10\n"
    "  adrp x1, fp_lp_x1\n"
    "  ldr x1, [x1, :lo12:fp_lp_x1]\n"
    "  adrp x16, fp_lp_ret\n"
    "  ldr x16, [x16, :lo12:fp_lp_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_lc_stub\n"
    ".globl fp_lc_stub\n"
    "fp_lc_stub:\n"
    // CFileLoader::LoadCarGenerator(const char*, int) (awal): simpan baris IPL & argumennya, lalu prolog asli.
    "  stp x29, x30, [sp, #-32]!\n"
    "  mov x29, sp\n"
    "  stp x0, x1, [sp, #16]\n"
    "  mov x1, x0\n"
    "  mov w0, #1\n"
    "  ldr w2, [sp, #24]\n"
    "  bl fp_ipl_capture\n"
    "  ldp x0, x1, [sp, #16]\n"
    "  ldp x29, x30, [sp], #32\n"
    "  sub sp, sp, #0x80\n"
    "  str x19, [sp, #0x60]\n"
    "  stp x29, x30, [sp, #0x70]\n"
    "  add x29, sp, #0x70\n"
    "  adrp x16, fp_lc_ret\n"
    "  ldr x16, [x16, :lo12:fp_lc_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_ls_stub\n"
    ".globl fp_ls_stub\n"
    "fp_ls_stub:\n"
    // CFileLoader::LoadStuntJump (awal): simpan baris IPL, lalu prolog asli (adrp diganti alamat jadi).
    "  stp x29, x30, [sp, #-32]!\n"
    "  mov x29, sp\n"
    "  stp x0, x1, [sp, #16]\n"
    "  mov x1, x0\n"
    "  mov w0, #2\n"
    "  ldr w2, [sp, #24]\n"
    "  bl fp_ipl_capture\n"
    "  ldp x0, x1, [sp, #16]\n"
    "  ldp x29, x30, [sp], #32\n"
    "  sub sp, sp, #0xe0\n"
    "  stp x29, x30, [sp, #0xd0]\n"
    "  add x29, sp, #0xd0\n"
    "  adrp x1, fp_ls_x1\n"
    "  ldr x1, [x1, :lo12:fp_ls_x1]\n"
    "  adrp x16, fp_ls_ret\n"
    "  ldr x16, [x16, :lo12:fp_ls_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_ra_stub\n"
    ".globl fp_ra_stub\n"
    "fp_ra_stub:\n"
    // CVehicle::ProcessDrivingAnims: BlendAnimation(radio) diganti fp_radio_anim(clump); x0 = clump.
    "  bl fp_radio_anim\n"
    "  adrp x16, fp_ra_ret\n"
    "  ldr x16, [x16, :lo12:fp_ra_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_ab_stub\n"
    ".globl fp_ab_stub\n"
    "fp_ab_stub:\n"
    // CTaskComplexGangLeader::DoGangAbuseSpeech: ejekan untuk Vagos (PEDTYPE_GANG3 = 9) -> ABUSE_GANG_LSV (2).
    "  ldr w8, [x20, #0x720]\n"
    "  cmp w8, #9\n"
    "  b.ne 1f\n"
    "  fmov s0, #1.0\n"
    "  mov w1, #2\n"
    "  adrp x16, fp_ab_say\n"
    "  ldr x16, [x16, :lo12:fp_ab_say]\n"
    "  br x16\n"
    "1: sub w8, w8, #0xa\n"
    "  cmp w8, #0x4\n"
    "  b.ls 2f\n"
    "  adrp x16, fp_ab_none\n"
    "  ldr x16, [x16, :lo12:fp_ab_none]\n"
    "  br x16\n"
    "2:\n"
    "  adrp x16, fp_ab_ret\n"
    "  ldr x16, [x16, :lo12:fp_ab_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_at_stub\n"
    ".globl fp_at_stub\n"
    "fp_at_stub:\n"
    // CTaskComplexGangLeader::DoGangAttackSpeech: anggota geng yang menyerang CJ -> ATTACK_PLAYER (20).
    "  cmp w8, #0x7\n"
    "  b.ne 1f\n"
    "  fmov s0, #1.0\n"
    "  mov w1, #0x11\n"
    "  adrp x16, fp_at_ret7\n"
    "  ldr x16, [x16, :lo12:fp_at_ret7]\n"
    "  br x16\n"
    "1: mov x0, x20\n"
    "  adrp x16, fp_at_isplayer\n"
    "  ldr x16, [x16, :lo12:fp_at_isplayer]\n"
    "  blr x16\n"
    "  tbnz w0, #0, 2f\n"
    "  adrp x16, fp_at_none\n"
    "  ldr x16, [x16, :lo12:fp_at_none]\n"
    "  br x16\n"
    "2: fmov s0, #1.0\n"
    "  mov w1, #0x14\n"
    "  adrp x16, fp_at_say\n"
    "  ldr x16, [x16, :lo12:fp_at_say]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_kp_stub\n"
    ".globl fp_kp_stub\n"
    "fp_kp_stub:\n"
    // CPed::KillPedWithCar (kendaraan pemain): komentar penumpang (x19 = kendaraan), lalu GetPad(0) asli.
    "  udiv w24, w8, w22\n"
    "  mov x0, x19\n"
    "  bl fp_hit_comment\n"
    "  mov w0, wzr\n"
    "  adrp x16, fp_kp_getpad\n"
    "  ldr x16, [x16, :lo12:fp_kp_getpad]\n"
    "  blr x16\n"
    "  mov w1, w24\n"
    "  adrp x16, fp_kp_ret\n"
    "  ldr x16, [x16, :lo12:fp_kp_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_md_stub\n"
    ".globl fp_md_stub\n"
    "fp_md_stub:\n"
    // CAEPedSpeechAudioEntity::GetSoundAndBankIDs: mood CJ lewat fp_cj_mood(w21 = konteks PLY, mood).
    "  cmp w21, #0x6f\n"
    "  b.le 1f\n"
    "  adrp x16, fp_md_back\n"
    "  ldr x16, [x16, :lo12:fp_md_back]\n"
    "  br x16\n"
    "1:\n"
    "  adrp x16, fp_md_mood\n"
    "  ldr x16, [x16, :lo12:fp_md_mood]\n"
    "  blr x16\n"
    "  mov w1, w0\n"
    "  mov w0, w21\n"
    "  bl fp_cj_mood\n"
    "  adrp x22, fp_md_x22\n"
    "  ldr x22, [x22, :lo12:fp_md_x22]\n"
    "  adrp x16, fp_md_ret\n"
    "  ldr x16, [x16, :lo12:fp_md_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_as_stub\n"
    ".globl fp_as_stub\n"
    "fp_as_stub:\n"
    // CTaskComplexArrestPed::ControlSubTask: Say(SOLO) lalu fp_arrest_solo(task x19, hasil Say).
    "  mov w3, wzr\n"
    "  mov w4, wzr\n"
    "  mov w5, wzr\n"
    "  adrp x16, fp_as_say\n"
    "  ldr x16, [x16, :lo12:fp_as_say]\n"
    "  blr x16\n"
    "  mov w1, w0\n"
    "  mov x0, x19\n"
    "  bl fp_arrest_solo\n"
    "  adrp x16, fp_as_ret\n"
    "  ldr x16, [x16, :lo12:fp_as_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_hu_stub\n"
    ".globl fp_hu_stub\n"
    "fp_hu_stub:\n"
    // CVehicleModelInfo::SetClump: fp_hunter(mi), lalu ReduceMaterialsInVehicle(mi) dan FindEditableMaterialList(mi) seperti asli.
    "  mov x0, x19\n"
    "  bl fp_hunter\n"
    "  mov x0, x19\n"
    "  adrp x16, fp_hu_reduce\n"
    "  ldr x16, [x16, :lo12:fp_hu_reduce]\n"
    "  blr x16\n"
    "  mov x0, x19\n"
    "  adrp x16, fp_hu_find\n"
    "  ldr x16, [x16, :lo12:fp_hu_find]\n"
    "  blr x16\n"
    "  adrp x16, fp_hu_ret\n"
    "  ldr x16, [x16, :lo12:fp_hu_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_sh_stub\n"
    ".globl fp_sh_stub\n"
    "fp_sh_stub:\n"
    // CShadows::CastShadowEntityXY: fp_shadow_xform(entity, aTempShadowPoly, jumlah titik) ganti loop asli.
    "  ldr x0, [sp, #0x68]\n"
    "  adrp x16, fp_sh_list\n"
    "  ldr x1, [x16, :lo12:fp_sh_list]\n"
    "  mov w2, w23\n"
    "  bl fp_shadow_xform\n"
    "  ldr x0, [sp, #0x68]\n"
    "  ldr x10, [sp, #0x58]\n"
    "  cmp w23, #1\n"
    "  b.lt 1f\n"
    "  ldr x26, [sp, #0x60]\n"
    "1:\n"
    "  adrp x16, fp_sh_ret\n"
    "  ldr x16, [x16, :lo12:fp_sh_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_pl_stub\n"
    ".globl fp_pl_stub\n"
    "fp_pl_stub:\n"
    // CVehicle::SetModelIndex (TextureCreate inline): fp_plate_create(veh x19, modelinfo x21).
    "  mov x0, x19\n"
    "  mov x1, x21\n"
    "  bl fp_plate_create\n"
    "  adrp x16, fp_pl_ret\n"
    "  ldr x16, [x16, :lo12:fp_pl_ret]\n"
    "  br x16\n"
    "\n"
    ".p2align 2\n"
    ".hidden fp_wn_stub\n"
    ".globl fp_wn_stub\n"
    "fp_wn_stub:\n"
    // CPed::Render, sesudah ped dimasukkan ke daftar senjata: gambar senjatanya sekarang (fp_weapon_now).
    "  mov x0, x19\n"
    "  bl fp_weapon_now\n"
    "  ldrsh w8, [x19, #0x670]\n"
    "  cmp w8, #0\n"
    "  b.gt 1f\n"
    "  ldrsh w8, [x19, #0x674]\n"
    "  adrp x16, fp_wn_ret\n"
    "  ldr x16, [x16, :lo12:fp_wn_ret]\n"
    "  br x16\n"
    "1:\n"
    "  adrp x16, fp_wn_retgt\n"
    "  ldr x16, [x16, :lo12:fp_wn_retgt]\n"
    "  br x16\n");


// ---------------------------------------------------------------- batch 19 (rendering)
// V14: pintu Hunter (door_lf) tidak lagi ditandai bagian kiri, supaya kabin tidak hilang lewat kaca.
static int (*g_MiAnimFile)(void*);
static int (*g_AnimBlockIndex)(const char*);
static void* (*g_ClumpForAllAtomics)(void*, void* (*)(void*, void*), void*);
static const char* (*g_FrameNodeName)(void*);
static void (*g_ClearAtomicFlag)(void*, uint16_t);
uintptr_t fp_hu_reduce, fp_hu_find, fp_hu_ret;
void fp_hu_stub(void);
static void* fp_hu_atomic(void* atomic, void* data) {
    (void)data;
    void* frame = *(void**)((char*)atomic + 0x8);
    const char* name = frame ? g_FrameNodeName(frame) : NULL;
    if (name && strncmp(name, "door_lf", 7) == 0) g_ClearAtomicFlag(atomic, 4); // VEHICLE_ATOMIC_LEFT
    return atomic;
}
__attribute__((visibility("hidden"))) void fp_hunter(void* mi) {
    int idx = g_MiAnimFile(mi);
    if (idx == -1 || idx != g_AnimBlockIndex("rustler")) return;
    void* clump = *(void**)((char*)mi + 0x40);
    if (clump) g_ClumpForAllAtomics(clump, fp_hu_atomic, NULL);
}

// V15: sorot lampu mobil mengembalikan render state seperti semula (jendela tidak hilang dari dalam).
static int (*g_RsGet)(int, void*);
static int (*g_RsSet)(int, void*);
static void (*o_HeadLightBeam)(void*, int, void*, uint8_t);
static void h_HeadLightBeam(void* veh, int type, void* mat, uint8_t right) {
    static const int st[] = {6, 7, 8, 10, 11, 12, 20, 29, 30};
    void* v[9]; int ok[9];
    for (int i = 0; i < 9; i++) { v[i] = 0; ok[i] = g_RsGet(st[i], &v[i]); }
    o_HeadLightBeam(veh, type, mat, right);
    for (int i = 0; i < 9; i++) if (ok[i]) g_RsSet(st[i], v[i]);
}

// V16: panah checkpoint balapan langsung memakai warnanya (geometri diberi flag modulate).
static uint32_t* g_userMarkerColor;
static void* fp_marker_cb(void* atomic, void* data) {
    (void)data;
    char* geo = *(char**)((char*)atomic + 0x30);
    *(uint32_t*)(geo + 0x10) |= 0x40; // rpGEOMETRYMODULATEMATERIALCOLOR
    char* mat = **(char***)(geo + 0x28);
    *(uint32_t*)(mat + 0x8) = *g_userMarkerColor;
    return NULL;
}


// V17: titik bayangan/cahaya di objek miring dikembalikan lewat matriks penuh objeknya.
uintptr_t fp_sh_list, fp_sh_ret;
void fp_sh_stub(void);
__attribute__((visibility("hidden"))) void fp_shadow_xform(char* ent, float* p, int n) {
    const float* m = *(const float**)(ent + 0x18);
    const float* pos = (const float*)(ent + 0x8);
    float c = 1.0f, sn = 0.0f;
    if (!m) { float hd = *(const float*)(ent + 0x14); c = cosf(hd); sn = sinf(hd); }
    for (int i = 0; i < n; i++, p += 3) {
        float x = p[0], y = p[1], z = p[2];
        if (m) {
            p[0] = m[0] * x + m[4] * y + m[8] * z + m[12];
            p[1] = m[1] * x + m[5] * y + m[9] * z + m[13];
            p[2] = m[2] * x + m[6] * y + m[10] * z + m[14];
        } else {
            p[0] = c * x - sn * y + pos[0];
            p[1] = sn * x + c * y + pos[1];
            p[2] = z + pos[2];
        }
    }
}

// V18: atomic ber-skin (parasut) tetap memakai pipeline skin, animasinya tampil.
static void* (*g_SkinPipe)(int);
static void* (*o_BuildingAtomicSetup)(void*);
static void* h_BuildingAtomicSetup(void* atomic) {
    void* pipe = *(void**)((char*)atomic + 0xA0);
    if (pipe && (pipe == g_SkinPipe(1) || pipe == g_SkinPipe(2))) return atomic;
    return o_BuildingAtomicSetup(atomic);
}

// V19: bagian mobil yang lepas diterangi seperti objek dan digambar dua sisi.
static void (*o_EntityRender)(void*);
static void h_EntityRender(void* ent) {
    char* e = (char*)ent;
    if ((e[0x5A] & 7) == 4 && *(int16_t*)(e + 0x1AE) != -1 && (uint8_t)e[0x1A0] == 3 &&
        (*(uint32_t*)(e + 0x1A4) & 0x80)) {
        uint32_t* fl = (uint32_t*)(e + 0x28);
        *fl = (*fl & ~(1u << 27)) | (1u << 28); // bBackfaceCulled=0, bLightObject=1
        void* cull = 0;
        int ok = g_RsGet(20, &cull);
        g_RsSet(20, (void*)1); // rwCULLMODECULLNONE
        o_EntityRender(ent);
        if (ok) g_RsSet(20, cull);
        return;
    }
    o_EntityRender(ent);
}


// V20: tiap kendaraan punya plat nomor sendiri (motor juga), dipasang di semua material "carplate".
static void* (*g_CreatePlateTex)(char*, uint8_t);
static void (*g_GeneratePlateText)(char*, int);
static char* (*g_GetPlateText)(void*);
static void (*g_SetPlateText)(void*, char*);
static void* (*g_GeomForAllMats)(void*, void* (*)(void*, void*), void*);
uintptr_t fp_pl_ret;
void fp_pl_stub(void);
__attribute__((visibility("hidden"))) void fp_plate_create(char* veh, char* mi) {
    char text[9];
    char* custom = g_GetPlateText(mi);
    if (custom) { strncpy(text, custom, 8); } else g_GeneratePlateText(text, 8);
    text[8] = 0;
    *(void**)(veh + 0x728) = g_CreatePlateTex(text, (uint8_t)mi[0x61]);
    g_SetPlateText(mi, NULL);
    mi[0x61] = (char)0xFF; // CARPLATE_DESIGN_DEFAULT
}
static struct { void** slot; void* tex; } s_plateSwap[48];
static int s_plateSwapN;
struct PlateCtx { void* tex; const char* name; };
static void* fp_plate_mat(void* mat, void* data) {
    struct PlateCtx* c = (struct PlateCtx*)data;
    void** slot = (void**)mat; // RpMaterial::texture
    char* tex = (char*)*slot;
    // material plat: nama "carplate", atau nama teks plat model (SetupClump mengganti texture-nya)
    if (tex && tex != c->tex && s_plateSwapN < 48 &&
        (strncasecmp(tex + 0x20, "carplate", 9) == 0 || (c->name && strncmp(tex + 0x20, c->name, 32) == 0))) {
        s_plateSwap[s_plateSwapN].slot = slot;
        s_plateSwap[s_plateSwapN++].tex = tex;
        *slot = c->tex;
    }
    return mat;
}
static void* fp_plate_atomic(void* atomic, void* data) {
    void* geo = *(void**)((char*)atomic + 0x30);
    if (geo) g_GeomForAllMats(geo, fp_plate_mat, data);
    return atomic;
}
static void fp_plate_swap(char* veh) {
    s_plateSwapN = 0;
    struct PlateCtx c = { *(void**)(veh + 0x728), NULL };
    void* clump = *(void**)(veh + 0x20);
    if (!c.tex || !clump) return;
    char* mi = (char*)g_modelInfo[*(int16_t*)(veh + 0x32)];
    void** mat = mi ? *(void***)(mi + 0x50) : NULL; // pCustomPlateMaterial
    if (mat && *mat) c.name = (const char*)*mat + 0x20;
    g_ClumpForAllAtomics(clump, fp_plate_atomic, &c);
}
static void fp_plate_restore(void) {
    while (s_plateSwapN > 0) { s_plateSwapN--; *s_plateSwap[s_plateSwapN].slot = s_plateSwap[s_plateSwapN].tex; }
}
static void h_PlateBefore(void* car, void* mi) { (void)mi; fp_plate_swap((char*)car); }
static void h_PlateAfter(void* car, void* mi) { (void)car; (void)mi; fp_plate_restore(); }
static void* o_plB; static void* o_plA; static void* o_wpPC;
static void (*o_SetupRender)(void*);
static void (*o_ResetAfterRender)(void*);
static void h_SetupRender(void* veh) {
    o_SetupRender(veh);
    if (*(int*)((char*)veh + 0x734) != 0) fp_plate_swap((char*)veh); // mobil lewat h_PlateBefore
}
static void h_ResetAfterRender(void* veh) {
    if (*(int*)((char*)veh + 0x734) != 0) fp_plate_restore();
    o_ResetAfterRender(veh);
}


// V21: senjata digambar bersama ped (di bawah cahayanya) sehingga terlihat lewat jendela mobil; lintasan akhir
// hanya menggambar kilatan moncong, dan cahaya tiap ped dilepas lagi sesudahnya.
static void* (*g_HierFromClump)(void*);
static char* (*g_HierMatrices)(void*);
static int (*g_HAnimIndex)(void*, int);
static void* (*g_MatTranslate)(void*, const void*, int);
static void* (*g_MatRotate)(void*, const void*, float, int);
static void (*g_ClumpRender)(void*);
static int (*g_WeaponSkill)(void*);
static char* (*g_WeaponInfo)(int, int);
static void (*g_SetGunFlash)(void*, bool);
static void (*g_ResetGunFlash)(void*);
static void (*g_RemoveLighting)(void*, bool);
uintptr_t fp_wn_ret, fp_wn_retgt;
void fp_wn_stub(void);
struct AtomFlags { void* a[16]; uint8_t f[16]; int n; void* keep; };
static void* fp_save_atomic(void* a, void* d) {
    struct AtomFlags* s = (struct AtomFlags*)d;
    if (s->n < 16) { s->a[s->n] = a; s->f[s->n++] = ((uint8_t*)a)[2]; }
    if (a != s->keep) ((uint8_t*)a)[2] = 0;
    return a;
}
static void fp_restore_atomics(struct AtomFlags* s) { for (int i = 0; i < s->n; i++) ((uint8_t*)s->a[i])[2] = s->f[i]; }

// mode 1: senjata saja; mode 2: kilatan saja
static void fp_render_one(char* ped, void* clump, void* frame, int mode, bool left) {
    g_FrameUpdate(frame);
    void* ff = *(void**)(ped + 0x658);
    void* flash = ff ? g_GetFirstObject(ff) : NULL;
    if (mode == 1) {
        uint8_t fl = flash ? ((uint8_t*)flash)[2] : 0;
        if (flash) ((uint8_t*)flash)[2] = 0;
        g_ClumpRender(clump);
        if (flash) ((uint8_t*)flash)[2] = fl;
    } else if (flash) {
        g_SetGunFlash(ped, left);
        if (((uint8_t*)flash)[2] & 4) { // rpATOMICRENDER
            struct AtomFlags st; st.n = 0; st.keep = flash;
            g_ClumpForAllAtomics(clump, fp_save_atomic, &st);
            g_ClumpRender(clump);
            fp_restore_atomics(&st);
        }
    }
}
static void fp_render_weapon(char* ped, int mode) {
    void* clump = *(void**)(ped + 0x650);
    void* pclump = *(void**)(ped + 0x20);
    if (!clump || !pclump) return;
    void* hier = g_HierFromClump(pclump);
    if (!hier) return;
    int wtype = *(int*)(ped + 0x730 + (int)(int8_t)ped[0x8DC] * 32);
    char* frame = *(char**)((char*)clump + 0x8);
    char* mat = frame + 0x20;
    memcpy(mat, g_HierMatrices(hier) + 64 * g_HAnimIndex(hier, wtype == 46 ? 3 : 24), 64);
    if (wtype == 46) { // parasut
        g_MatTranslate(mat, (void*)(g_base + 0x88F630), 1);
        g_MatRotate(mat, *(void**)(g_base + 0x84F6B8), 90.0f, 1);
    }
    fp_render_one(ped, clump, frame, mode, false);
    char* wi = g_WeaponInfo(wtype, g_WeaponSkill(ped));
    if (wi && (wi[0x19] & 8)) { // pistol ganda
        memcpy(mat, g_HierMatrices(hier) + 64 * g_HAnimIndex(hier, 34), 64);
        g_MatRotate(mat, (void*)(g_base + 0x88F63C), 180.0f, 1);
        g_MatTranslate(mat, (void*)(g_base + 0x88F648), 1);
        fp_render_one(ped, clump, frame, mode, true);
    }
}
__attribute__((visibility("hidden"))) void fp_weapon_now(char* ped) { fp_render_weapon(ped, 1); }
static void h_RenderWeaponPedsForPC(void) {
    g_RsSet(6, (void*)1); g_RsSet(8, (void*)1); g_RsSet(14, (void*)1);
    g_RsSet(10, (void*)5); g_RsSet(11, (void*)6); g_RsSet(30, (void*)20);
    char* list = *(char**)(g_base + 0x851A08);
    for (char* link = *(char**)(list + 0x20); link && link != list; link = *(char**)(link + 0x8)) {
        char* ped = *(char**)link;
        if (!ped || !*(void**)(ped + 0x650)) continue;
        bool (*setup)(void*) = *(bool (**)(void*))(*(char**)ped + 0xA0);
        bool reset = setup(ped);
        fp_render_weapon(ped, 2);
        g_ResetGunFlash(ped);
        g_RemoveLighting(ped, reset);
    }
}

// ---------------------------------------------------------------- pemasangan
// ================================================================ Batch 23: fix & fitur dari JPatch (RusJJ)
// Titik patch dan cara patch disamakan dengan JPatch (dibaca dari log AMLSpy dan disassembly
// libJPatch64.so); kodenya ditulis ulang di sini. Lihat plans/FixKode-libGTASA.md bagian kredit.

// --- trampolin di dekat libGTASA (dipakai untuk mengganti satu instruksi BL dan hook di awal fungsi)
static uint8_t* g_tr;
static size_t g_trUsed;
#define TR_SIZE 0x8000
static void* TrampAlloc(size_t n) {
    if (!g_tr) {
        for (int k = 1; k <= 64 && !g_tr; k++) {
            uintptr_t hint[2] = {g_base - (uintptr_t)k * 0x200000, g_base + 0x1000000 + (uintptr_t)k * 0x200000};
            for (int j = 0; j < 2 && !g_tr; j++) {
                void* p = mmap((void*)hint[j], TR_SIZE, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
                if (p == MAP_FAILED) continue;
                intptr_t d = (intptr_t)p - (intptr_t)(g_base + 0x700000);
                if (d > -0x7000000 && d < 0x7000000) g_tr = (uint8_t*)p;
                else munmap(p, TR_SIZE);
            }
        }
        if (!g_tr) return NULL;
    }
    n = (n + 15) & ~(size_t)15;
    if (g_trUsed + n > TR_SIZE) return NULL;
    void* r = g_tr + g_trUsed;
    g_trUsed += n;
    return r;
}

// ldr x16, #8 ; br x16 ; .quad tujuan
static uint32_t* TrampJump(uint32_t* t, uintptr_t to) {
    t[0] = 0x58000050u;
    t[1] = 0xD61F0200u;
    t[2] = (uint32_t)to;
    t[3] = (uint32_t)((uint64_t)to >> 32);
    return t + 4;
}

// Ganti satu instruksi BL (cara HookBL AML). *orig = tujuan BL asli.
static bool PatchBL(const char* name, uint32_t off, uint32_t expect, void* to, void** orig) {
    if ((expect & 0xFC000000u) != 0x94000000u) { LOGW("LEWATI %s: bukan BL", name); g_skip++; return false; }
    int32_t imm = (int32_t)(expect << 6) >> 6;
    uintptr_t at = g_base + off;
    uint32_t* t = (uint32_t*)TrampAlloc(16);
    if (!t) { LOGW("LEWATI %s: trampolin tidak tersedia", name); g_skip++; return false; }
    TrampJump(t, (uintptr_t)to);
    FlushCode((uintptr_t)t, 16);
    intptr_t d = (intptr_t)(uintptr_t)t - (intptr_t)at;
    if (d < -0x8000000 || d >= 0x8000000) { LOGW("LEWATI %s: trampolin terlalu jauh", name); g_skip++; return false; }
    *orig = (void*)(at + (intptr_t)imm * 4);
    Word w[1] = {{off, expect, 0x94000000u | ((uint32_t)(d >> 2) & 0x03FFFFFFu)}};
    return PatchWords(name, w, 1);
}

// Sama seperti PatchBL, untuk satu instruksi B (lompat tanpa kembali, cara HookB AML).
static bool PatchB(const char* name, uint32_t off, uint32_t expect, void* to) {
    uintptr_t at = g_base + off;
    uint32_t* t = (uint32_t*)TrampAlloc(16);
    if (!t) { LOGW("LEWATI %s: trampolin tidak tersedia", name); g_skip++; return false; }
    TrampJump(t, (uintptr_t)to);
    FlushCode((uintptr_t)t, 16);
    intptr_t d = (intptr_t)(uintptr_t)t - (intptr_t)at;
    if (d < -0x8000000 || d >= 0x8000000) { LOGW("LEWATI %s: trampolin terlalu jauh", name); g_skip++; return false; }
    Word w[1] = {{off, expect, 0x14000000u | ((uint32_t)(d >> 2) & 0x03FFFFFFu)}};
    return PatchWords(name, w, 1);
}

// Hook di awal fungsi (cara Hook AML): 4 instruksi asli disalin ke trampolin, lalu lompat ke fungsi+16.
// 4 instruksi itu tidak boleh relatif PC (dicek lewat 'old').
static bool HookHead(const char* name, uint32_t off, const uint32_t old[4], void* to, void** orig) {
    uint32_t* t = (uint32_t*)TrampAlloc(32);
    if (!t) { LOGW("LEWATI %s: trampolin tidak tersedia", name); g_skip++; return false; }
    for (int i = 0; i < 4; i++) t[i] = old[i];
    TrampJump(t + 4, g_base + off + 16);
    FlushCode((uintptr_t)t, 32);
    *orig = t;
    return PatchJump(name, off, old, to);
}

// Tulis satu kata kode tanpa pengecekan (untuk kode yang dinyalakan/dimatikan saat main).
static void SetCodeWord(uint32_t off, uint32_t v) {
    uintptr_t a = g_base + off;
    if (*(volatile uint32_t*)a == v) return;
    if (!MakeWritable(a, 4)) return;
    *(volatile uint32_t*)a = v;
    MakeCode(a, 4);
    FlushCode(a, 4);
}

// --- F1 SprintOnAnySurface: SurfaceInfos_c::CantSprintOn selalu false (Redirect di JPatch)
static bool fp_CantSprintOn(void* self, uint32_t surface) { (void)self; (void)surface; return false; }

// --- W5 FixVehicleAlphaDepth: mesh kendaraan transparan (dari CCustomCarEnvMapPipeline::CustomPipeRenderCB)
// digambar tanpa menulis z, supaya objek di belakang kaca tidak hilang.
static void (*o_DrawStored)(void*);
static uintptr_t g_dsCaller;
static void h_DrawStored(void* inst) {
    uintptr_t ra = (uintptr_t)__builtin_return_address(0) & ~(uintptr_t)1;
    uint8_t* mat = inst ? *(uint8_t**)((char*)inst + 0x48) : NULL;
    if (ra != g_dsCaller || !mat || mat[0xB] == 0xFF) { o_DrawStored(inst); return; }
    uintptr_t z = 0;
    g_RsGet(8, &z); // rwRENDERSTATEZWRITEENABLE
    if ((uint32_t)z) g_RsSet(8, (void*)0);
    o_DrawStored(inst);
    if ((uint32_t)z) g_RsSet(8, (void*)1);
}

// --- F3 ImmediatelyLeaveTheCar: CVehicle::CanPedStepOutCar tanpa syarat kendaraan berhenti berputar
static bool fp_CanPedStepOutCar(char* veh, bool ignoreSpeedUpright) {
    float upZ = (*(float**)(veh + 0x18))[10]; // matriks->at.z
    if (upZ > 0.1f || upZ < -0.1f) {
        if (*(int*)(veh + 0x734) == 5) return true; // kapal
        if (ignoreSpeedUpright) return true;
    }
    const float* v = (const float*)(veh + 0x68); // m_vecMoveSpeed
    if (fabsf(v[2]) > 0.05f) return false;
    if (sqrtf(v[0] * v[0] + v[1] * v[1]) >= 0.01f) return false;
    return true;
}

// --- F4 TaxiLights: lampu taksi menyala hanya bila mesin hidup, ada sopir, tanpa penumpang
static void (*o_AutoRender)(void*);
static void (*g_SetTaxiLight)(void*, bool);
static void h_AutoRender(char* a) {
    o_AutoRender(a);
    uint16_t mi = *(uint16_t*)(a + 0x32);
    if (mi != 420 && mi != 438) return; // TAXI, CABBIE
    bool on = (a[0x568] & 0x10) && *(void**)(a + 0x5A0) && !a[0x5E8] && *(float*)(a + 0x634) > 0.0f;
    g_SetTaxiLight(a, on);
}

// --- F5 FixVehicleShadows: kereta & kapal menyimpan bayangan mobil
static void (*o_TrainPreRender)(void*);
static void (*o_BoatPreRender)(void*);
static void (*g_StoreVehShadow)(void*, int);
static void h_TrainPreRender(void* v) { o_TrainPreRender(v); g_StoreVehShadow(v, 0); }
static void h_BoatPreRender(void* v) { o_BoatPreRender(v); g_StoreVehShadow(v, 0); }

// --- F6 PCCamera: kamera tidak langsung kembali ke belakang selama 1 detik setelah digeser.
// Saat ada input kamera, beberapa instruksi di Process_FollowPed_SA / Process_FollowCar_SA diganti
// (sama dengan JPatch); setelah jeda habis instruksi asli dipasang lagi.
typedef struct { uint32_t off, orig, mod; } Toggle;
static const Toggle kCamPed[] = {
    {0x4A2C1C, 0x1E20296C, 0x1E20410C}, {0x4A352C, 0xBD405FED, 0xBD40030D}, {0x4A3548, 0x1E2A8921, 0x1E2C1000},
    {0x4A354C, 0x1E216800, 0x1E200960}, {0x4A34C4, 0xBD408A60, 0xBD408A61}, {0x4A34C8, 0xBD4093E1, 0xBD4093E0},
};
static const Toggle kCamCar[] = {
    {0x4A063C, 0x1E212949, 0x1E204249}, {0x4A12F4, 0x1E212960, 0x1F020400}, {0x4A0D80, 0x540000ED, 0x14000007},
    {0x4A11B0, 0xBD4093E3, 0xBD408663}, {0x4A1208, 0x1F012161, 0x1E204101},
};
#define NTOG(t) ((int)(sizeof(t) / sizeof((t)[0])))
static uint32_t g_camDelayPed = 1000, g_camDelayCar = 1000, g_camTPed, g_camTCar;
static bool g_camStPed, g_camStCar;
// Tabel setelan & tabel widget yang SEDANG dipakai game. SAUtils memindahkan keduanya ke tabelnya sendiri sesudah
// FixPatch dimuat, jadi alamatnya dibaca lewat GOT tiap kali dipakai, bukan disimpan sekali dari simbolnya.
#define GAME_SETTINGS (*(char**)(g_base + 0x851498)) // MobileSettings::settings, 40 byte per setelan
#define GAME_WIDGETS (*(void***)(g_base + 0x850910)) // CTouchInterface::m_pWidgets
#define g_widgets GAME_WIDGETS
static float* g_mouseDelta;
static uint32_t* g_timeMs;
static void (*o_CamProcess)(void*);
static void CamApply(const Toggle* t, int n, bool orig) {
    for (int i = 0; i < n; i++) SetCodeWord(t[i].off, orig ? t[i].orig : t[i].mod);
}
static void h_CamProcess(void* cam) {
    uint32_t now = *g_timeMs;
    if (g_camTPed > now + 30000) g_camTPed = 0;
    if (g_camTCar > now + 30000) g_camTCar = 0;
    bool input = false;
    void* w = g_widgets[175]; // widget kamera layar sentuh
    if (w) {
        float v[2] = {0.0f, 0.0f};
        bool (*get)(void*, float*) = (*(bool (***)(void*, float*))w)[20];
        if (get(w, v) && (v[0] != 0.0f || v[1] != 0.0f)) input = true;
    }
    if (!input && (g_mouseDelta[0] != 0.0f || g_mouseDelta[1] != 0.0f)) input = true;
    if (input) { g_camTPed = now + g_camDelayPed; g_camTCar = now + g_camDelayCar; }
    bool st = g_camDelayPed && g_camTPed < now;
    if (st != g_camStPed) { g_camStPed = st; CamApply(kCamPed, NTOG(kCamPed), st); }
    st = g_camDelayCar && g_camTCar < now;
    if (st != g_camStCar) { g_camStCar = st; CamApply(kCamCar, NTOG(kCamCar), st); }
    o_CamProcess(cam);
}

// --- F7 BackPolesLightShadow + BuffDistForLightShadows: lampu jalan/tiang kembali memberi
// bayangan cahaya di tanah (seperti PC). AddLight di ProcessLightsForEntity menerima flag lampu
// menyala lewat argumen ke-4 (mov w3, w26), lalu bayangan statis disimpan dari data 2dEffect.
typedef struct { float x, y, z; } V3f;
static void* g_plEnt;
static int g_plIdx;
static char* g_plFx;
static void (*o_PL)(void*);
static void h_PL(void* e) { g_plEnt = e; g_plFx = NULL; o_PL(e); }
static char* (*o_Get2dFx)(void*, int);
static char* h_Get2dFx(void* mi, int i) {
    char* r = o_Get2dFx(mi, i);
    g_plIdx = i;
    g_plFx = r;
    return r;
}
typedef void (*AddLight_t)(uint8_t, V3f, V3f, float, float, float, float, uint8_t, bool, void*);
static AddLight_t o_AddLightA, o_AddLightB;
static float g_lightShDist = 40.0f;
static float* g_spriteBright;
static bool (*g_StoreStaticShadowFx)(uint64_t, uint8_t, void*, V3f*, float, float, float, float, int16_t, uint8_t, uint8_t,
                                      uint8_t, float, float, float, bool, float);
static void LightShadow(V3f pos, uintptr_t on) {
    char* fx = g_plFx;
    if (!fx) return;
    float size = *(float*)(fx + 0x20);
    if (size == 0.0f) return;
    uint8_t zd = (uint8_t)fx[0x2A];
    float zDist = zd ? (float)zd : 15.0f;
    void* tex = *(void**)(fx + 0x38);
    uint64_t id = (uint64_t)(uintptr_t)g_plEnt + (int64_t)g_plIdx;
    if (!(on & 1)) {
        g_StoreStaticShadowFx(id, 2, tex, &pos, size, 0.0f, 0.0f, -size, 0, 0, 0, 0, zDist, 1.0f, g_lightShDist, false, 0.0f);
    } else {
        float k = (float)(uint8_t)fx[0x29] * 0.125f * *g_spriteBright * (1.0f / 256.0f);
        g_StoreStaticShadowFx(id, 2, tex, &pos, size, 0.0f, 0.0f, -size, 128, (uint8_t)(int)(k * (uint8_t)fx[0x10]),
                              (uint8_t)(int)(k * (uint8_t)fx[0x11]), (uint8_t)(int)(k * (uint8_t)fx[0x12]), zDist, 1.0f,
                              g_lightShDist, false, 0.0f);
    }
}
static void h_AddLightA(uint8_t type, V3f pos, V3f dir, float rad, float r, float g, float b, uint8_t fog, bool extra, void* on) {
    o_AddLightA(type, pos, dir, rad, r, g, b, fog, extra, NULL);
    LightShadow(pos, (uintptr_t)on);
}
static void h_AddLightB(uint8_t type, V3f pos, V3f dir, float rad, float r, float g, float b, uint8_t fog, bool extra, void* on) {
    o_AddLightB(type, pos, dir, rad, r, g, b, fog, extra, NULL);
    LightShadow(pos, (uintptr_t)on);
}

// --- F8 NotForcedToCloseVehDoor: CJ batal menutup pintu kendaraan bila stik jalan digerakkan
static bool (*o_GetTargetDoor)(void*, bool);
static int16_t (*g_WalkLR)(void*);
static int16_t (*g_WalkUD)(void*);
static bool h_GetTargetDoor(void* pad, bool b) {
    if (o_GetTargetDoor(pad, b)) return true;
    if (g_WalkLR(pad)) return true;
    return g_WalkUD(pad) != 0;
}

static void InstallJPatchBatch(void* h) {
    // S1 RLEDecompressCrashFix: buffer tekstur dialokasikan lebih besar
    {
        static const Word w[] = {{0x2858CC, 0x51001114, 0x11008114}}; // sub w20, w8, #4 -> add w20, w8, #0x20
        PatchWords("S1 crash memuat tekstur RLE", w, 1);
    }
    {   // F1
        const uint32_t old[4] = {0x321E07E8, 0x9BA80028, 0xB8492108, 0x531C7100};
        PatchJump("F1 sprint di semua permukaan", 0x501C68, old, (void*)fp_CantSprintOn);
    }
    {   // F2 RemoveAskingToRate: lewati Menu_ShowNag di opcode skrip
        static const Word w[] = {{0x411ACC, 0x97F85AE5, 0x14000003}}; // bl strcmp -> b +12
        PatchWords("F2 tanpa layar minta rating", w, 1);
    }
    {   // W1 BikeFrontEnteringFix
        static const Word w[] = {{0x61AE04, 0x1E252847, 0x1E2238A7}};
        PatchWords("W1 masuk motor dari depan tidak amblas", w, 1);
    }
    {   // W2 AllowCrouchWith1HP + AllowJetpackWith1HP: syarat HP >= 1 menjadi HP > 0
        static const Word d[] = {{0x660DC8, 0x1E2E1001, 0x1E2703E1}, {0x660DD0, 0x5400022A, 0x5400022C}};
        PatchWords("W2 jongkok di HP 1", d, 2);
        static const Word j[] = {{0x64AD50, 0x1E2E1008, 0x1E2703E8}, {0x64AD58, 0x5400066A, 0x5400066C}};
        PatchWords("W2 jetpack di HP 1", j, 2);
    }
    {   // W4 FixShadowInWater
        static const Word w[] = {{0x59C5A8, 0x37000B88, 0xD503201F}};
        PatchWords("W4 bayangan ped tidak hilang di air", w, 1);
    }
    g_RsGet = (int (*)(int, void*))Sym(h, "_Z16RwRenderStateGet13RwRenderStatePv");
    g_RsSet = (int (*)(int, void*))Sym(h, "_Z16RwRenderStateSet13RwRenderStatePv");
    g_dsCaller = g_base + 0x38D750;
    if (g_RsGet && g_RsSet) HookSlot("W5 objek tidak hilang di belakang kaca kendaraan", 0x849DF8, 0x2CD634, (void*)h_DrawStored, (void**)&o_DrawStored);
    else g_skip++;
    {   // F3
        const uint32_t old[4] = {0xF9400C08, 0xF0000349, 0xBD451521, 0xBD402900};
        PatchJump("F3 langsung keluar kendaraan", 0x6A8D78, old, (void*)fp_CanPedStepOutCar);
    }
    {   // F4
        g_SetTaxiLight = (void (*)(void*, bool))Sym(h, "_ZN11CAutomobile12SetTaxiLightEb");
        const uint32_t old[4] = {0xD10243FF, 0x6D0423E9, 0xA9055FF8, 0xA90657F6};
        if (g_SetTaxiLight) HookHead("F4 lampu taksi menyala saat kosong", 0x67C21C, old, (void*)h_AutoRender, (void**)&o_AutoRender);
        else g_skip++;
    }
    {   // F5: semua tipe kendaraan lewat jalur bayangan mobil + kereta & kapal menyimpan bayangan
        static const Word w[] = {
            {0x6DDEFC, 0x54000163, 0xD503201F}, {0x6DDF04, 0x54000120, 0xD503201F},
            {0x6DDF14, 0x54000641, 0x14000032}, {0x6DE028, 0x34FFF968, 0xD503201F},
        };
        PatchWords("F5 bayangan kendaraan seragam", w, 4);
        g_StoreVehShadow = (void (*)(void*, int))Sym(h, "_ZN8CShadows21StoreShadowForVehicleEP8CVehicle12VEH_SHD_TYPE");
        if (g_StoreVehShadow) {
            HookSlot("F5 bayangan kereta", 0x83D0E8, 0x6A017C, (void*)h_TrainPreRender, (void**)&o_TrainPreRender);
            HookSlot("F5 bayangan kapal", 0x83C330, 0x68CFEC, (void*)h_BoatPreRender, (void**)&o_BoatPreRender);
        } else g_skip += 2;
    }
    {   // F6
        g_mouseDelta = (float*)Sym(h, "_ZN4CPad13vecMouseDeltaE");
        g_timeMs = (uint32_t*)Sym(h, "_ZN6CTimer22m_snTimeInMillisecondsE");
        bool ok = g_widgets && g_mouseDelta && g_timeMs;
        for (int i = 0; ok && i < NTOG(kCamPed); i++) ok = *(uint32_t*)(g_base + kCamPed[i].off) == kCamPed[i].orig;
        for (int i = 0; ok && i < NTOG(kCamCar); i++) ok = *(uint32_t*)(g_base + kCamCar[i].off) == kCamCar[i].orig;
        static const Word w[] = {{0x5FDD3C, 0xBD000280, 0xD503201F}, {0x5FDD60, 0xBD000260, 0xD503201F}};
        const uint32_t old[4] = {0xD101C3FF, 0xFD0013EA, 0x6D02A3E9, 0xF9001FF7};
        if (!ok) { LOGW("LEWATI F6 kamera ala PC: kode kamera sudah diubah mod lain"); g_skip++; }
        else if (HookHead("F6 kamera ala PC (jeda sebelum kembali ke belakang)", 0x49EEBC, old, (void*)h_CamProcess, (void**)&o_CamProcess))
            PatchWords("F6 kamera saat masuk kendaraan tidak ditarik stik", w, 2);
    }
    {   // F7
        g_spriteBright = (float*)Sym(h, "_ZN10CTimeCycle16m_CurrentColoursE");
        if (g_spriteBright) g_spriteBright = (float*)((char*)g_spriteBright + 0x44); // m_fSpriteBrightness
        g_StoreStaticShadowFx = (bool (*)(uint64_t, uint8_t, void*, V3f*, float, float, float, float, int16_t, uint8_t,
                                          uint8_t, uint8_t, float, float, float, bool, float))
            Sym(h, "_ZN8CShadows17StoreStaticShadowEyhP9RwTextureP7CVectorffffshhhfffbf");
        static const Word dist[] = {{0x4331A4, 0xBD40B506, 0xBD419506}, {0x4D3904, 0xBD40B508, 0xBD419508}}; // 40 -> 120
        if (PatchWords("F7 jarak bayangan cahaya lampu lalu lintas & api", dist, 2)) g_lightShDist = 120.0f;
        static const Word arg[] = {{0x6C84EC, 0xAA1F03E3, 0x2A1A03E3}, {0x6C8560, 0xAA1F03E3, 0x2A1A03E3}}; // mov x3, xzr -> mov w3, w26
        if (g_spriteBright && g_StoreStaticShadowFx &&
            HookSlot("F7 bayangan cahaya lampu tiang: entitas", 0x849858, 0x6C7904, (void*)h_PL, (void**)&o_PL) &&
            PatchBL("F7 bayangan cahaya lampu tiang: 2dEffect", 0x6C7AC0, 0x97ED8D64, (void*)h_Get2dFx, (void**)&o_Get2dFx) &&
            PatchBL("F7 bayangan cahaya lampu tiang: lampu mati", 0x6C84F8, 0x97ED6D62, (void*)h_AddLightA, (void**)&o_AddLightA) &&
            PatchBL("F7 bayangan cahaya lampu tiang: lampu nyala", 0x6C8564, 0x97ED6D47, (void*)h_AddLightB, (void**)&o_AddLightB))
            PatchWords("F7 bayangan cahaya lampu tiang: flag nyala", arg, 2);
        else g_skip++;
    }
    {   // F8
        g_WalkLR = (int16_t (*)(void*))Sym(h, "_ZN4CPad19GetPedWalkLeftRightEv");
        g_WalkUD = (int16_t (*)(void*))Sym(h, "_ZN4CPad16GetPedWalkUpDownEv");
        if (g_WalkLR && g_WalkUD)
            PatchBL("F8 tidak dipaksa menutup pintu kendaraan", 0x60F990, 0x97F02814, (void*)h_GetTargetDoor, (void**)&o_GetTargetDoor);
        else g_skip++;
    }
}

// ================================================================ Batch 24: crash & audio dari JPatch (RusJJ)
// --- C2 FixSaveLoadingCrash1: model dimuat dulu sebelum SetModelIndexNoCreate
static uint8_t** g_infoForModel; // CStreaming::ms_aInfoForModel (20 byte per model, +0x10 = status)
static void (*g_RequestModel)(int, int);
static void (*g_LoadAllRequested)(bool);
static void (*o_SetMINoCreate)(void*, uint32_t);
static void h_SetMINoCreate(void* ent, uint32_t mi) {
    uint8_t* info = (uint8_t*)g_infoForModel + (size_t)mi * 20;
    if (info[0x10] != 1) { // belum LOADED
        g_RequestModel((int)mi, 0x10);
        g_LoadAllRequested(true);
    }
    o_SetMINoCreate(ent, mi);
}

// --- C3 FixFXLeak: tekstur FX dihancurkan saat FxInfoManager dibongkar
static void (*o_FxInfoDtor)(void*);
static int (*g_RwTextureDestroy)(void*);
static void h_FxInfoDtor(char* self) {
    void** tex = (void**)(self - 0x28);
    if (*tex) { g_RwTextureDestroy(*tex); *tex = NULL; }
    o_FxInfoDtor(self);
}

// --- C4 CollisionCacheSizeBump: cache model kolisi 50 -> 128 entri
typedef struct CLink { void* data; struct CLink* prev; struct CLink* next; } CLink;
static char* g_colCache; // CCollision::ms_colModelCache (CLinkList<CColModel*>)
static void* (*g_newArr)(size_t);
static int g_colCacheSize = 128;
static void (*o_ColInit)(void);
static void h_ColInit(void) {
    CLink* usedHead = (CLink*)(g_colCache + 0x00);
    CLink* usedTail = (CLink*)(g_colCache + 0x18);
    CLink* freeHead = (CLink*)(g_colCache + 0x30);
    CLink* freeTail = (CLink*)(g_colCache + 0x48);
    usedHead->next = usedTail;
    usedTail->prev = usedHead;
    freeHead->next = freeTail;
    freeTail->prev = freeHead;
    int n = g_colCacheSize;
    CLink* links = (CLink*)g_newArr((size_t)n * sizeof(CLink));
    *(CLink**)(g_colCache + 0x60) = links;
    for (int i = n - 1; i >= 0; i--) { // masukkan di depan daftar kosong
        CLink* l = &links[i];
        l->next = freeHead->next;
        freeHead->next->prev = l;
        l->prev = freeHead;
        freeHead->next = l;
    }
    o_ColInit(); // sisa CCollision::Init (lompat melewati pembuatan cache bawaan)
}

static void InstallJPatchBatch2(void* h) {
    {   // C1 Fix210Crash: offset super block pipeline dihitung 64-bit, bukan 32-bit
        static const Word w[] = {
            {0x278E50, 0x8B29C108, 0x8B090108}, // add x8, x8, w9, sxtw -> add x8, x8, x9
            {0x278E60, 0x8B29C108, 0x8B090108},
            {0x278E70, 0x93407D29, 0xAA0903E9}, // sxtw x9, w9 -> mov x9, x9
            {0x278B90, 0xB9482308, 0xF9441308}, // ldr w8, [x24, #0x820] -> ldr x8
            {0x278B94, 0xB9403269, 0xF9401A69}, // ldr w9, [x19, #0x30] -> ldr x9
            {0x278B9C, 0x4B090101, 0xCB090101}, // sub w1, w8, w9 -> sub x1, x8, x9
        };
        PatchWords("C1 crash pipeline RenderWare (Fix210Crash)", w, 6);
    }
    g_infoForModel = (uint8_t**)Sym(h, "_ZN10CStreaming16ms_aInfoForModelE");
    g_RequestModel = (void (*)(int, int))Sym(h, "_ZN10CStreaming12RequestModelEii");
    g_LoadAllRequested = (void (*)(bool))Sym(h, "_ZN10CStreaming22LoadAllRequestedModelsEb");
    if (g_infoForModel && g_RequestModel && g_LoadAllRequested)
        HookSlot("C2 crash memuat save (model belum dimuat)", 0x845F50, 0x4CA7C4, (void*)h_SetMINoCreate, (void**)&o_SetMINoCreate);
    else g_skip++;
    g_RwTextureDestroy = (int (*)(void*))Sym(h, "_Z16RwTextureDestroyP9RwTexture");
    if (g_RwTextureDestroy) HookSlot("C3 kebocoran tekstur FX", 0x841D00, 0x439BA8, (void*)h_FxInfoDtor, (void**)&o_FxInfoDtor);
    else g_skip++;
    {   // C4
        g_colCache = (char*)Sym(h, "_ZN10CCollision16ms_colModelCacheE");
        g_newArr = (void* (*)(size_t))dlsym(RTLD_DEFAULT, "_Znam"); // operator new[] (dibebaskan delete[] di Shutdown)
        if (!g_newArr) g_newArr = malloc;
        static const Word w[] = {{0x39C2C8, 0x52809600, 0x14000026}}; // mov w0, #0x4b0 -> b 0x39C360
        if (g_colCache && g_newArr &&
            HookSlot("C4 cache kolisi 128 model", 0x8433E8, 0x39C2C0, (void*)h_ColInit, (void**)&o_ColInit))
            PatchWords("C4 cache kolisi: lewati cache bawaan", w, 1);
        else g_skip++;
    }
    {   // A1 FixAudioPauseRestart: saat pause, suara dijeda (OALSource::Pause), bukan di-fade lalu dihentikan
        static const Word ch[] = {
            {0x46C068, 0xD0001668, 0xF9400660}, // ldr x0, [x19, #8]
            {0x46C06C, 0x90001F00, 0x97F6BFB5}, // bl OALSource::Pause
            {0x46C070, 0xF9400661, 0x52800034}, // mov w20, #1
            {0x46C074, 0xBD4B6D00, 0x1400003C}, // b 0x46C164
        };
        PatchWords("A1 suara dijeda saat pause, tidak mulai ulang", ch, 4);
        static const Word st[] = {{0x4867E4, 0x900015A8, 0x14000009}}; // lewati fade -> langsung Pause
        PatchWords("A1 radio/stream dijeda saat pause, tidak mulai ulang", st, 1);
    }
}

// ================================================================ Batch 25: rendering dari JPatch (RusJJ)
// --- R8 PS2CoronaRotation: sudut putar corona = argumen ke-6 (yang dikali 20), argumen ke-6 dikembalikan.
void fp_ps2cor_stub(void);
uintptr_t fp_ps2cor_orig;
__asm__(
    ".text\n"
    ".hidden fp_ps2cor_stub\n"
    ".globl fp_ps2cor_stub\n"
    "fp_ps2cor_stub:\n"
    "  fmov s6, s5\n"
    "  movz w16, #0xcccd\n"
    "  movk w16, #0x3d4c, lsl #16\n" // 0.05
    "  fmov s5, w16\n"
    "  fmul s5, s6, s5\n"
    "  adrp x16, fp_ps2cor_orig\n"
    "  ldr x16, [x16, :lo12:fp_ps2cor_orig]\n"
    "  br x16\n");

// --- R9 FixWrongCarDetailsColor: warna material bagian mobil dikembalikan setelah dirender
static void (*o_ObjEntityRender)(void*);
static uint8_t* g_matColList; // daftar {alamat warna, ?, nilai asli} 0x18 byte, diisi SetEditableMaterialsCB
static void h_ObjEntityRender(char* obj) {
    o_ObjEntityRender(obj);
    if (*(int16_t*)(obj + 0x1AE) == -1) return;
    if (!(obj[0x1A4] & 0x80)) return;
    if ((uint8_t)obj[0x1A0] != 3) return;
    uint8_t* rw = *(uint8_t**)(obj + 0x20);
    if (!rw || rw[0] != 1) return; // atomic
    uint8_t* e = g_matColList;
    while (*(uint64_t**)e) {
        **(uint64_t**)e = *(uint64_t*)(e + 0x10);
        e += 0x18;
    }
    *(void**)g_matColList = NULL;
}

// --- R10 FixGreenTextures: tekstur detail bawaan tidak dipasang sebagai detail (hijau)
static void (*o_SetDetailTex)(void*, uint32_t);
static char* g_detailTextures; // TextureDatabaseRuntime::detailTextures
static int* g_rasterExtOffset;
static int* g_textureDetail;
static void h_SetDetailTex(void* tex, uint32_t unk) {
    if (!tex) { o_SetDetailTex(NULL, 0); return; }
    char* p1 = *(char**)(g_detailTextures + 8);
    char* p2 = p1 ? *(char**)(p1 + 0x68) : NULL;
    char* p3 = p2 ? *(char**)p2 : NULL;
    void* first = p3 ? *(void**)(p3 + *g_rasterExtOffset) : NULL;
    if (first == tex) { *g_textureDetail = 0; o_SetDetailTex(NULL, 0); return; }
    o_SetDetailTex(tex, unk);
    *g_textureDetail = 1;
}

// --- R11 DirectionalSunLight: arah cahaya matahari mengikuti posisi matahari
static void (*o_GameProcess)(void);
static float* g_dirnLightToSun;
static float* g_vectorToSun;
static int* g_curStored;
static void h_GameProcess(void) {
    o_GameProcess();
    const float* v = g_vectorToSun + (size_t)*g_curStored * 3;
    g_dirnLightToSun[0] = v[0];
    g_dirnLightToSun[1] = v[1];
    g_dirnLightToSun[2] = fabsf(v[2]);
}

static void InstallJPatchBatch3(void* h) {
    {   // R1 FixClassicCJShadow: bayangan CJ real-time tidak dimatikan di setelan bayangan klasik
        static const Word w[] = {{0x6DCFF0, 0x71000D1F, 0x14000009}};
        PatchWords("R1 bayangan CJ di setelan klasik", w, 1);
    }
    {   // R2 MoveShadowsToTheGround
        static const Word w[] = {
            {0x6DFCF8, 0xB0000309, 0x52A79EC9}, {0x6DFD14, 0xBD45492D, 0x1E27012D},
            {0x6E162C, 0xF00002EE, 0x52A79ECE}, {0x6E1738, 0xBD4549C1, 0x1E2701C1},
        };
        PatchWords("R2 bayangan menempel ke tanah", w, 4);
    }
    {   // R3 BuffDistForLightCoronas: corona lampu terlihat lebih jauh
        static const Word w[] = {
            {0x6C7A68, 0xD0000389, 0xF0000389}, {0x6C7A78, 0xBD419520, 0xBD4C1520}, {0x432DF8, 0xBD4BB108, 0xBD4C1508},
            {0x6864C0, 0xF000058A, 0x900005AA}, {0x6864E8, 0xBD40B541, 0xBD4C1541}, {0x686434, 0xF000058A, 0x900005AA},
            {0x68645C, 0xBD40B541, 0xBD4C1541}, {0x695F18, 0xF0000509, 0x1E22100B}, {0x695F3C, 0xBD4F6D29, 0x1E204089},
            {0x69601C, 0x4EA91D21, 0x1E2B0921}, {0x67ADC0, 0xF00005E8, 0x90000608}, {0x67ADD0, 0xBD409903, 0xBD4C1503},
            {0x67B0B4, 0xD00005E9, 0xF00005E9}, {0x67B0C8, 0xBD40992B, 0xBD4C152B}, {0x67C1AC, 0xB00005E8, 0xD00005E8},
            {0x67C1B4, 0xBD409901, 0xBD4C1501},
        };
        PatchWords("R3 jarak corona lampu", w, 16);
    }
    {   // R4 FixSecondSiren
        static const Word w[] = {{0x6B41E8, 0x37380068, 0xD503201F}, {0x6B4214, 0x9250F908, 0xD503201F}};
        PatchWords("R4 sirene kedua", w, 2);
    }
    {   // R5 FixReflectionsCenter
        static const Word w[] = {{0x6E9508, 0x34000268, 0xD503201F}, {0x6E8F60, 0x321703E9, 0x52808009}};
        PatchWords("R5 pantulan cermin di tengah", w, 2);
    }
    {   // R6 FixPedSpecInShaders
        static const Word w[] = {{0x263810, 0x110602E8, 0x2A1703E8}, {0x264A94, 0x34000516, 0x14000028}};
        PatchWords("R6 specular ped di shader", w, 2);
    }
    {   // R7 FixCoronasStretching
        static const Word w[] = {{0x6C6120, 0x1E220824, 0x1E204044}};
        PatchWords("R7 corona tidak melar", w, 1);
    }
    PatchBL("R8 putaran corona ala PS2", 0x6C6158, 0x97EDAA0E, (void*)fp_ps2cor_stub, (void**)&fp_ps2cor_orig);
    g_matColList = (uint8_t*)(g_base + 0xC32718);
    PatchBL("R9 warna detail bagian mobil", 0x53E17C, 0x97F37A51, (void*)h_ObjEntityRender, (void**)&o_ObjEntityRender);
    {   // R10
        g_detailTextures = (char*)Sym(h, "_ZN22TextureDatabaseRuntime14detailTexturesE");
        g_rasterExtOffset = (int*)Sym(h, "RasterExtOffset");
        g_textureDetail = (int*)Sym(h, "textureDetail");
        static const Word w[] = {{0x2418B8, 0xB9000109, 0xD503201F}};
        if (g_detailTextures && g_rasterExtOffset && g_textureDetail &&
            HookSlot("R10 tekstur hijau", 0x8482F8, 0x24FF28, (void*)h_SetDetailTex, (void**)&o_SetDetailTex))
            PatchWords("R10 tekstur hijau: flag detail", w, 1);
        else g_skip++;
    }
    {   // R11
        g_dirnLightToSun = (float*)Sym(h, "_ZN10CTimeCycle19m_vecDirnLightToSunE");
        g_vectorToSun = (float*)Sym(h, "_ZN10CTimeCycle13m_VectorToSunE");
        g_curStored = (int*)Sym(h, "_ZN10CTimeCycle20m_CurrentStoredValueE");
        if (g_dirnLightToSun && g_vectorToSun && g_curStored)
            HookSlot("R11 arah cahaya matahari", 0x840198, 0x4D62D4, (void*)h_GameProcess, (void**)&o_GameProcess);
        else g_skip++;
    }
}

// ================================================================ Batch 26: rendering lanjutan dari JPatch (RusJJ)
// --- E1 FixEntityFadeOut: alpha modulate bertingkat (objek memudar di dalam objek memudar), dan
// material yang alpha-nya sama dengan nilai modulate tidak dikali dua kali.
#define FADE_MAX 32
static int g_fadeDepth;
static float g_fadePrev[FADE_MAX], g_fadeParam[FADE_MAX];
static float* g_curAlphaMod;
static void (*o_EnableAlphaMod)(float);
static void (*o_DisableAlphaMod)(void);
static void (*o_SetMatProps)(const void*, uint32_t);
static float* (*g_GetMatParam)(uint32_t);
static void h_EnableAlphaMod(float a) {
    int d = g_fadeDepth;
    if (d >= FADE_MAX) {
        a *= *g_curAlphaMod;
    } else if (d >= 1) {
        g_fadePrev[d] = *g_curAlphaMod;
        g_fadeParam[d] = a;
        a *= g_fadePrev[d];
    } else if (d == 0) {
        g_fadePrev[0] = 1.0f;
        g_fadeParam[0] = a;
    }
    g_fadeDepth = d + 1;
    o_EnableAlphaMod(a);
}
static void h_DisableAlphaMod(void) {
    o_DisableAlphaMod();
    int d = g_fadeDepth;
    if (d < 1) return;
    g_fadeDepth = d - 1;
    if (d <= FADE_MAX) *g_curAlphaMod = g_fadePrev[d - 1];
}
static void h_SetMatProps(const void* mat, uint32_t flags) {
    o_SetMatProps(mat, flags);
    if (!(flags & 0x40)) return; // rpGEOMETRYMODULATEMATERIALCOLOR
    const uint8_t* m = (const uint8_t*)mat;
    if (*(const uint32_t*)(m + 8) == 0xFFFFFFFFu) return;
    uint32_t k = (uint32_t)(g_fadeDepth - 1);
    if (k > FADE_MAX - 1) return;
    float v = fabsf(g_fadeParam[k] + (float)m[0xB] / -255.0f);
    if (v < 0.001f) g_GetMatParam(0x1200)[3] = 1.0f; // alpha material = 1
}

// --- E2 BuffStaticShadowsCount: 48 -> 256 bayangan statis/tersimpan, PolyBunch +6144
#define SH_COUNT 256
#define PB_EXTRA 6144
static uint8_t* g_shStored;  // pengganti CShadows::asShadowsStored (0x40 per entri)
static uint8_t* g_shStatic;  // pengganti CShadows::aStaticShadows (0x50 per entri)
static uint8_t* g_pbPool;    // PolyBunch tambahan (0x70 per entri, next di +0x58)
static uint8_t* g_polyBunches;
static void (*o_RenderStaticShadows)(bool);
static void (*o_ShadowsInit)(void);
static void h_RenderStaticShadows(bool b) {
    for (int i = 48; i < SH_COUNT; i++) g_shStatic[i * 0x50 + 0x47] = 0;
    o_RenderStaticShadows(b);
}
static void h_ShadowsInit(void) {
    o_ShadowsInit();
    for (int i = 0; i < PB_EXTRA - 1; i++) *(uint8_t**)(g_pbPool + i * 0x70 + 0x58) = g_pbPool + (i + 1) * 0x70;
    *(uint8_t**)(g_pbPool + (PB_EXTRA - 1) * 0x70 + 0x58) = NULL;
    *(uint8_t**)(g_polyBunches + 359 * 0x70 + 0x58) = g_pbPool; // ujung daftar kosong bawaan -> pool tambahan
}
// Ganti isi slot GOT data (alamat variabel) bila masih menunjuk ke variabel aslinya.
static bool SetGotData(const char* name, uint32_t slot, uint32_t var, void* to) {
    void** p = (void**)(g_base + slot);
    if ((uintptr_t)*p != g_base + var) { LOGW("LEWATI %s: slot GOT sudah diubah", name); g_skip++; return false; }
    uintptr_t page = (uintptr_t)getpagesize(), a = (uintptr_t)p & ~(page - 1);
    if (mprotect((void*)a, page, PROT_READ | PROT_WRITE) != 0) { LOGW("GAGAL %s: GOT tidak bisa ditulis", name); g_skip++; return false; }
    *(void* volatile*)p = to;
    LockSlotPage(a, page);
    LOGI("OK %s", name);
    g_ok++;
    return true;
}

static void InstallJPatchBatch4(void* h) {
    {   // E1
        g_curAlphaMod = (float*)Sym(h, "curAlphaModulate");
        g_GetMatParam = (float* (*)(uint32_t))Sym(h, "_Z20GetMaterialParameterj");
        static const Word w[] = {
            {0x253514, 0x37B80089, 0x14000004}, // EvaluateRenderFlags: flag alpha tidak dibuang
            {0x6E76F4, 0x97ECFBFB, 0xD503201F}, // C3dMarker::Render tanpa alpha modulate
            {0x6E7748, 0x97ECDDA6, 0xD503201F},
        };
        if (g_curAlphaMod && g_GetMatParam &&
            HookSlot("E1 objek memudar: enable", 0x844420, 0x24D834, (void*)h_EnableAlphaMod, (void**)&o_EnableAlphaMod) &&
            HookSlot("E1 objek memudar: disable", 0x8407A0, 0x24D804, (void*)h_DisableAlphaMod, (void**)&o_DisableAlphaMod) &&
            HookSlot("E1 objek memudar: material", 0x845F18, 0x2CCED0, (void*)h_SetMatProps, (void**)&o_SetMatProps))
            PatchWords("E1 objek memudar dengan benar", w, 3);
        else g_skip++;
    }
    {   // E2
        g_polyBunches = (uint8_t*)Sym(h, "_ZN8CShadows12aPolyBunchesE");
        g_shStored = (uint8_t*)calloc(SH_COUNT, 0x40);
        g_shStatic = (uint8_t*)calloc(SH_COUNT, 0x50);
        g_pbPool = (uint8_t*)calloc(PB_EXTRA, 0x70);
        static const Word w[] = {
            {0x6DDC3C, 0xF100BD3F, 0xF103F93F}, {0x6DDC5C, 0xF100BD3F, 0xF103F93F}, {0x6DDC7C, 0xF100BD3F, 0xF103F93F},
            {0x6DDC9C, 0xF100BD3F, 0xF103F93F}, {0x6DDCBC, 0xF100BD3F, 0xF103F93F}, {0x6DDCE8, 0xF100BD3F, 0xF103F93F},
            {0x6DDD74, 0xF100BD3F, 0xF103F93F}, {0x6DE328, 0x7100BD5F, 0x7103F95F}, {0x6DE37C, 0x7100BD5F, 0x7103F95F},
            {0x6DE738, 0xF100BD5F, 0xF103F95F}, {0x6DEA5C, 0xF100BD3F, 0xF103F93F}, {0x6E2480, 0x7100BD3F, 0x7103F93F},
            {0x6E24A4, 0x7100BD3F, 0x7103F93F}, {0x6DD798, 0xF100BD1F, 0xF103FD1F}, {0x6DD7C4, 0x7100BD7F, 0x7103FD7F},
            {0x6DD7D4, 0x7100C17F, 0x7104017F}, {0x6E024C, 0xF100C25F, 0xF104025F}, {0x6E0260, 0xF100C29F, 0xF104029F},
            {0x6E1BB4, 0xF100C11F, 0xF104011F},
        };
        bool same = true;
        for (int i = 0; i < 19; i++) if (*(uint32_t*)(g_base + w[i].off) != w[i].expect) {
            LOGW("LEWATI E2 batas 48 -> 256 bayangan: 0x%X berisi %08X, bukan %08X (batas bayangan sudah diubah mod lain, mis. LimitAdjustment)", w[i].off, *(uint32_t*)(g_base + w[i].off), w[i].expect);
            same = false; break; }
        if (same && g_polyBunches && g_shStored && g_shStatic && g_pbPool &&
            HookSlot("E2 bayangan statis: render", 0x846A00, 0x6DFC60, (void*)h_RenderStaticShadows, (void**)&o_RenderStaticShadows) &&
            HookSlot("E2 bayangan statis: init", 0x83EFC0, 0x6DD170, (void*)h_ShadowsInit, (void**)&o_ShadowsInit) &&
            PatchWords("E2 batas 48 -> 256 bayangan", w, 19)) {
            SetGotData("E2 array bayangan tersimpan 256", 0x84D7F8, 0xCEB228, g_shStored);
            SetGotData("E2 array bayangan statis 256", 0x8511F8, 0xCF5BA8, g_shStatic);
        } else { g_skip++; free(g_shStored); free(g_shStatic); free(g_pbPool); g_shStored = g_shStatic = g_pbPool = NULL; }
    }
}

// ================================================================ Batch 27: bayangan real-time dari JPatch (RusJJ)
// FixRealTimeShadows: bayangan real-time (CJ, ped, kendaraan) digambar langsung ke segitiga & kotak kolisi
// bangunan/objek, diproyeksikan lewat kamera bayangan; RealTimeShadowsOnObjects: objek di repeat sector ikut.
typedef struct { float right[3], up[3], at[3], pos[3], light[3], scale, atDot; uint32_t color; } RtProj;
typedef struct { float pos[3], nrm[3]; uint32_t color; float u, v; } RtVtx; // 36 byte, format TempVertexBuffer
static int* g_tbVerts;
static int* g_tbIdx;
static RtVtx* g_tbVtxBuf;
static uint16_t* g_tbIdxBuf;
static void (*g_RenderStuffInBuffer)(void);
static void (*g_GetTriPoint)(void*, float*, int);
static void** g_rtModelInfo;

static void RtCastTri(const RtProj* S, const float* a, const float* b, const float* c) {
    float e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    float e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
    float n[3] = {e1[2] * e2[1] - e1[1] * e2[2], e1[0] * e2[2] - e1[2] * e2[0], e1[1] * e2[0] - e1[0] * e2[1]};
    if (n[0] * S->at[0] + n[1] * S->at[1] + S->at[2] * n[2] > 0.0f) return; // menghadap menjauh
    if (n[0] * (S->light[0] - a[0]) + n[1] * (S->light[1] - a[1]) + n[2] * (S->light[2] - a[2]) < 0.0f) return;
    float len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (len < 1e-6f) return;
    n[0] /= len; n[1] /= len; n[2] /= len;
    RtVtx in[3], out[4];
    float dist[3];
    int c0 = 0, c1 = 0, c2 = 0, c3 = 0, c4 = 0;
    const float* src[3] = {a, b, c};
    for (int k = 0; k < 3; k++) {
        RtVtx* v = &in[k];
        float p[3] = {src[k][0] + n[0] * 0.028f, src[k][1] + n[1] * 0.028f, src[k][2] + n[2] * 0.028f};
        v->pos[0] = p[0]; v->pos[1] = p[1]; v->pos[2] = p[2];
        v->nrm[0] = n[0]; v->nrm[1] = n[1]; v->nrm[2] = n[2];
        v->color = S->color;
        float d0 = p[0] - S->pos[0], d1 = p[1] - S->pos[1], d2 = p[2] - S->pos[2];
        v->u = 0.5f - S->scale * ((d0 * S->right[0] + d1 * S->right[1] + d2 * S->right[2]) * 0.5f);
        v->v = 0.5f - S->scale * ((d0 * S->up[0] + d1 * S->up[1] + d2 * S->up[2]) * 0.5f);
        dist[k] = (S->at[0] * p[0] + S->at[1] * p[1] + S->at[2] * p[2]) - S->atDot;
        c0 += v->u < 0.0f; c1 += v->u > 1.0f; c2 += v->v < 0.0f; c3 += v->v > 1.0f; c4 += dist[k] < 0.0f;
    }
    if (c4 == 3 || c3 == 3 || c2 == 3 || c1 == 3 || c0 == 3) return;
    int no = 0;
    for (int i = 0; i < 3; i++) { // potong di bidang dekat kamera bayangan
        int j = (i + 1) % 3;
        float cur = dist[i], nxt = dist[j];
        if (cur >= 0.0f) out[no++] = in[i];
        if ((cur >= 0.0f) != (nxt >= 0.0f)) {
            float t = cur / (cur - nxt);
            RtVtx* o = &out[no++];
            *o = in[i];
            for (int q = 0; q < 3; q++) o->pos[q] = in[i].pos[q] + (in[j].pos[q] - in[i].pos[q]) * t;
            o->u = in[i].u + (in[j].u - in[i].u) * t;
            o->v = in[i].v + (in[j].v - in[i].v) * t;
        }
    }
    if (no < 3) return;
    int vs = *g_tbVerts, is = *g_tbIdx;
    if (vs + no > 0x7FD || is + 3 * no - 6 >= 0xFFE) {
        g_RenderStuffInBuffer();
        vs = *g_tbVerts;
        is = *g_tbIdx;
    }
    memcpy(&g_tbVtxBuf[vs], out, (size_t)no * sizeof(RtVtx));
    for (int k = 1; k + 1 < no; k++) {
        g_tbIdxBuf[is++] = (uint16_t)vs;
        g_tbIdxBuf[is++] = (uint16_t)(vs + k);
        g_tbIdxBuf[is++] = (uint16_t)(vs + k + 1);
    }
    *g_tbVerts = vs + no;
    *g_tbIdx = is;
}

typedef void (*CastXYZ_t)(void*, float*, float, float, float, float, int16_t, uint8_t, uint8_t, uint8_t, float, float, void**, void*, uint8_t*);
static CastXYZ_t o_CastXYZ;
static void h_CastXYZ(char* ent, float* pos, float frontX, float frontY, float sideX, float sideY, int16_t intensity, uint8_t r,
                      uint8_t g, uint8_t b, float zDist, float scale, void** ppPoly, char* shadow, uint8_t* pStrength) {
    char* mi = (char*)g_rtModelInfo[*(uint16_t*)(ent + 0x32)];
    char* col = *(char**)(mi + 0x30);
    char* cd = col && shadow ? *(char**)(col + 0x30) : NULL;
    if (!cd) { o_CastXYZ(ent, pos, frontX, frontY, sideX, sideY, intensity, r, g, b, zDist, scale, ppPoly, shadow, pStrength); return; }
    RtProj S;
    char* cam = **(char***)(shadow + 0x10);   // CShadowCamera -> RwCamera
    const float* F = (const float*)(*(char**)(cam + 8)); // RwFrame (matriks modelling di +0x20)
    memcpy(S.right, (const char*)F + 0x20, 12);
    memcpy(S.up, (const char*)F + 0x30, 12);
    memcpy(S.at, (const char*)F + 0x40, 12);
    memcpy(S.pos, (const char*)F + 0x50, 12);
    S.scale = 1.0f / (*(float*)(shadow + 0x3C) * 1.1f);
    memcpy(S.light, shadow + 0x40, 12);
    S.atDot = S.pos[0] * S.at[0] + S.pos[1] * S.at[1] + S.pos[2] * S.at[2];
    uint32_t i8 = (uint8_t)intensity;
    S.color = i8 | i8 << 8 | i8 << 16 | i8 << 24;
    float R[3], U[3], A[3], P[3];
    const float* m = *(const float**)(ent + 0x18);
    if (m) {
        R[0] = m[0]; R[1] = m[1]; R[2] = m[2];
        U[0] = m[4]; U[1] = m[5]; U[2] = m[6];
        A[0] = m[8]; A[1] = m[9]; A[2] = m[10];
        P[0] = m[12]; P[1] = m[13]; P[2] = m[14];
    } else {
        float s = sinf(*(float*)(ent + 0x14)), co = cosf(*(float*)(ent + 0x14));
        R[0] = co; R[1] = s; R[2] = 0.0f;
        U[0] = -s; U[1] = co; U[2] = 0.0f;
        A[0] = 0.0f; A[1] = 0.0f; A[2] = 1.0f;
        P[0] = *(float*)(ent + 0x8); P[1] = *(float*)(ent + 0xC); P[2] = *(float*)(ent + 0x10);
    }
    float rad = *(float*)(shadow + 0x4C);
    float flen = sqrtf(frontX * frontX + frontY * frontY);
    float off = flen + rad * -0.5f, dx = 0.0f, dy = 0.0f;
    if (flen > 0.0f) { dx = -frontX / flen; dy = -frontY / flen; }
    float reach = (flen + rad) * 1.15f;
    float r2 = reach * reach;
    float d[3] = {off * dx + pos[0] - P[0], off * dy + pos[1] - P[1], pos[2] - P[2]};
    float lx = R[0] * d[0] + R[1] * d[1] + R[2] * d[2];
    float ly = U[0] * d[0] + U[1] * d[1] + U[2] * d[2];
    float lz = A[0] * d[0] + A[1] * d[1] + A[2] * d[2];
#define RT_W(o, v) do { (o)[0] = P[0] + R[0] * (v)[0] + U[0] * (v)[1] + A[0] * (v)[2]; \
                        (o)[1] = P[1] + R[1] * (v)[0] + U[1] * (v)[1] + A[1] * (v)[2]; \
                        (o)[2] = P[2] + R[2] * (v)[0] + U[2] * (v)[1] + A[2] * (v)[2]; } while (0)
#define RT_AX(mn, mx, c) fmaxf(fmaxf((mn) - (c), (c) - (mx)), 0.0f)
    int nTri = *(int16_t*)(cd + 0x4);
    char* tris = *(char**)(cd + 0x28);
    for (int t = 0; t < nTri; t++) {
        const uint16_t* tr = (const uint16_t*)(tris + t * 0x10);
        float v[3][3];
        g_GetTriPoint(cd, v[0], tr[0]);
        g_GetTriPoint(cd, v[1], tr[2]);
        g_GetTriPoint(cd, v[2], tr[4]);
        float ex = RT_AX(fminf(v[0][0], fminf(v[1][0], v[2][0])), fmaxf(v[0][0], fmaxf(v[1][0], v[2][0])), lx);
        float ey = RT_AX(fminf(v[0][1], fminf(v[1][1], v[2][1])), fmaxf(v[0][1], fmaxf(v[1][1], v[2][1])), ly);
        float ez = RT_AX(fminf(v[0][2], fminf(v[1][2], v[2][2])), fmaxf(v[0][2], fmaxf(v[1][2], v[2][2])), lz);
        if (ex * ex + ey * ey + ez * ez > r2) continue;
        float w0[3], w1[3], w2[3];
        RT_W(w0, v[0]); RT_W(w1, v[1]); RT_W(w2, v[2]);
        RtCastTri(&S, w0, w1, w2);
    }
    int nBox = *(int16_t*)(cd + 0x2);
    char* boxes = *(char**)(cd + 0x10);
    static const uint8_t kBoxTri[12][3] = {{0, 6, 4}, {0, 2, 6}, {1, 7, 3}, {1, 5, 7}, {0, 5, 1}, {0, 4, 5},
                                          {2, 7, 6}, {2, 3, 7}, {0, 3, 2}, {0, 1, 3}, {4, 7, 5}, {4, 6, 7}};
    for (int bi = 0; bi < nBox; bi++) {
        const float* bx = (const float*)(boxes + bi * 0x1C); // min[3], max[3]
        float ex = RT_AX(bx[0], bx[3], lx), ey = RT_AX(bx[1], bx[4], ly), ez = RT_AX(bx[2], bx[5], lz);
        if (ex * ex + ey * ey + ez * ez > r2) continue;
        float cw[8][3];
        for (int k = 0; k < 8; k++) {
            float lc[3] = {(k & 1) ? bx[3] : bx[0], (k & 2) ? bx[4] : bx[1], (k & 4) ? bx[5] : bx[2]};
            RT_W(cw[k], lc);
        }
        for (int k = 0; k < 12; k++) RtCastTri(&S, cw[kBoxTri[k][0]], cw[kBoxTri[k][1]], cw[kBoxTri[k][2]]);
    }
#undef RT_W
#undef RT_AX
}

typedef void (*CastSector_t)(void*, float, float, float, float, float*, float, float, float, float, int16_t, uint8_t, uint8_t, uint8_t,
                             void**, void*, float, float, uint8_t*);
static CastSector_t o_CastSector;
static char* g_sectors;
static char* g_repeatSectors;
static void h_CastSector(char* list, float lx, float ly, float ux, float uy, float* pos, float fx, float fy, float sx, float sy,
                         int16_t in, uint8_t r, uint8_t g, uint8_t b, void** pp, void* sh, float zd, float sc, uint8_t* st) {
    o_CastSector(list, lx, ly, ux, uy, pos, fx, fy, sx, sy, in, r, g, b, pp, sh, zd, sc, st);
    uintptr_t off = (uintptr_t)(list - g_sectors);
    if ((off >> 10) > 0xE0 || (off & 0xF)) return; // hanya daftar bangunan sektor dunia
    int i = (int16_t)(off >> 4);
    int y = i / 120, x = i % 120;
    int idx = (y % 16) * 16 + (x % 16);
    o_CastSector(g_repeatSectors + idx * 24 + 0x10, lx, ly, ux, uy, pos, fx, fy, sx, sy, in, r, g, b, pp, sh, zd, sc, st);
}

static void InstallJPatchBatch5(void* h) {
    g_tbVerts = (int*)Sym(h, "TempBufferVerticesStored");
    g_tbIdx = (int*)Sym(h, "TempBufferIndicesStored");
    g_tbVtxBuf = (RtVtx*)Sym(h, "TempVertexBuffer");
    g_tbIdxBuf = (uint16_t*)Sym(h, "TempBufferRenderIndexList");
    g_RenderStuffInBuffer = (void (*)(void))Sym(h, "_ZN12RenderBuffer19RenderStuffInBufferEv");
    g_GetTriPoint = (void (*)(void*, float*, int))Sym(h, "_ZNK14CCollisionData16GetTrianglePointER7CVectori");
    g_rtModelInfo = (void**)Sym(h, "_ZN10CModelInfo16ms_modelInfoPtrsE");
    g_sectors = (char*)Sym(h, "_ZN6CWorld11ms_aSectorsE");
    g_repeatSectors = (char*)Sym(h, "_ZN6CWorld17ms_aRepeatSectorsE");
    if (g_tbVerts && g_tbIdx && g_tbVtxBuf && g_tbIdxBuf && g_RenderStuffInBuffer && g_GetTriPoint && g_rtModelInfo &&
        HookSlot("T1 bayangan real-time di kolisi bangunan", 0x843FF8, 0x6E26E4, (void*)h_CastXYZ, (void**)&o_CastXYZ)) {
        static const Word w[] = {{0x6DF748, 0x54FFFBCD, 0xD503201F}}; // cek batas bawah z sektor dibuang
        PatchWords("T1 bayangan real-time: batas z", w, 1);
    } else g_skip++;
    const uint32_t old[4] = {0xD10343FF, 0x6D033BEF, 0x6D0433ED, 0x6D052BEB};
    if (g_sectors && g_repeatSectors)
        HookHead("T2 bayangan real-time di objek", 0x6DF5E8, old, (void*)h_CastSector, (void**)&o_CastSector);
    else g_skip++;
}

// ================================================================ Batch 28: gameplay dari JPatch (RusJJ)
// --- G1 FixEnterVehicleTasks: tombol keluar kendaraan membatalkan task yang sedang berjalan (bila boleh)
static bool (*o_ExitJustDown)(void*, bool, void*, bool, void*);
static void* (*g_FindPlayerPed)(int);
static void* (*g_GetActiveTask)(void*);
static bool h_ExitJustDown(void* pad, bool b, void* veh, bool b2, void* pos) {
    if (!o_ExitJustDown(pad, b, veh, b2, pos)) return false;
    char* ped = (char*)g_FindPlayerPed(-1);
    if (!ped) return false;
    void** task = (void**)g_GetActiveTask(*(char**)(ped + 0x538) + 8);
    if (!task) return true;
    int type = ((int (*)(void*))(*(void***)task)[5])(task); // GetTaskType
    if (type > 0x518) {
        if (type == 0x5E8 || type == 0x5E9 || type == 0x519) return false;
    } else if (type >= 700 && type <= 807) {
        switch (type - 700) {
        case 0: case 1: case 4: case 5: case 6: case 7: case 12: case 13: case 14: case 15: case 16: case 17: case 18:
        case 27: case 30: case 107: return false;
        default: break;
        }
    } else if (type == 0x10C) {
        return true;
    }
    if (type >= 800 && type < 835) return false;
    return ((bool (*)(void*, void*, int, void*))(*(void***)task)[7])(task, ped, 1, NULL); // MakeAbortable(URGENT)
}

// --- G3 FixClimbDying: memanjat diproses dengan langkah waktu tetap (30 fps)
static bool (*o_ClimbProcess)(void*, void*);
static float* g_timeStep;
static bool h_ClimbProcess(void* task, void* ped) {
    float old = *g_timeStep;
    *g_timeStep = 1.6666666f;
    bool r = o_ClimbProcess(task, ped);
    *g_timeStep = old;
    return r;
}

// --- G4 DisableDropJetPackInAir: jetpack hanya bisa dilepas saat berdiri di tanah
static void (*o_DropJetPack)(void*, char*);
static void h_DropJetPack(void* task, char* ped) {
    if (ped[0x584] & 1) o_DropJetPack(task, ped); // bIsStanding
}

// --- G5 JetpackHovering: ketuk dua kali tombol jetpack untuk mengunci melayang
static bool (*g_IsDoubleTapped)(int, bool, int);
static bool (*g_IsTouched)(int, void*, int);
#define g_widgetsJ GAME_WIDGETS
static bool g_hoverLock;
static bool fp_JetpackHover(int widget, int unk) {
    (void)widget; (void)unk;
    if (g_IsDoubleTapped(30, true, 1)) {
        char* w = (char*)g_widgetsJ[30];
        if (w) memset(w + 0x5C, 0, 0x28);
        g_hoverLock = !g_hoverLock;
        return g_hoverLock;
    }
    return g_IsTouched(30, NULL, 1) != g_hoverLock;
}

// --- G8 BringBackBMXControls: di BMX, tombol gas menjadi lompat/sprint (ditekan sekali)
static bool (*o_SprintJustDown)(void*);
static int16_t (*g_GetAccelerate)(void*);
static void* (*g_FindPlayerVehicleB)(int, bool);
static bool g_bmxPrev;
static bool h_SprintJustDown(void* pad) {
    char* v = (char*)g_FindPlayerVehicleB(-1, false);
    if (!v || *(int*)(v + 0x738) != 10) return o_SprintJustDown(pad); // bukan BMX
    bool cur = g_GetAccelerate(pad) > 0;
    bool r = cur && !g_bmxPrev;
    g_bmxPrev = cur;
    return r;
}

static void InstallJPatchBatch6(void* h) {
    g_FindPlayerPed = (void* (*)(int))Sym(h, "_Z13FindPlayerPedi");
    g_GetActiveTask = (void* (*)(void*))Sym(h, "_ZNK12CTaskManager13GetActiveTaskEv");
    {   // G1
        static const Word w[] = {{0x4EF23C, 0xB40005D8, 0xD503201F}, {0x4EF274, 0xF9400308, 0x14000020}};
        if (g_FindPlayerPed && g_GetActiveTask &&
            PatchBL("G1 keluar kendaraan membatalkan task", 0x4EF414, 0x97F4AC0F, (void*)h_ExitJustDown, (void**)&o_ExitJustDown))
            PatchWords("G1 keluar kendaraan: cek lama dilewati", w, 2);
        else g_skip++;
    }
    {   // G2 FixUncrouchedStealthKill: stealth kill tanpa harus jongkok
        static const Word w[] = {{0x65354C, 0xAA1F03F9, 0x14000535}};
        PatchWords("G2 stealth kill tanpa jongkok", w, 1);
    }
    g_timeStep = (float*)Sym(h, "_ZN6CTimer12ms_fTimeStepE");
    if (g_timeStep) HookSlot("G3 memanjat tidak mati", 0x83A6A0, 0x647E84, (void*)h_ClimbProcess, (void**)&o_ClimbProcess);
    else g_skip++;
    HookSlot("G4 jetpack tidak lepas di udara", 0x849738, 0x64BC74, (void*)h_DropJetPack, (void**)&o_DropJetPack);
    {   // G5
        g_IsDoubleTapped = (bool (*)(int, bool, int))Sym(h, "_ZN15CTouchInterface14IsDoubleTappedENS_9WidgetIDsEbi");
        g_IsTouched = (bool (*)(int, void*, int))Sym(h, "_ZN15CTouchInterface9IsTouchedENS_9WidgetIDsEP9CVector2Di");
        void* dummy;
        if (g_IsDoubleTapped && g_IsTouched && g_widgetsJ)
            PatchBL("G5 jetpack melayang (ketuk dua kali)", 0x4DD104, 0x97F5056F, (void*)fp_JetpackHover, &dummy);
        else g_skip++;
    }
    {   // G6 MuzzleFlashForLastBullet
        static const Word w[] = {{0x5DFF28, 0x540000A1, 0xD503201F}};
        PatchWords("G6 kilatan moncong peluru terakhir", w, 1);
    }
    {   // G7 FixCountryRifleAim
        static const Word w[] = {{0x653408, 0x7100879F, 0xD503201F}, {0x65340C, 0x54000060, 0xD503201F}, {0x6539E0, 0x7100879F, 0x7103FF9F}};
        PatchWords("G7 bidikan country rifle", w, 3);
    }
    {   // G8
        g_GetAccelerate = (int16_t (*)(void*))Sym(h, "_ZN4CPad13GetAccelerateEv");
        g_FindPlayerVehicleB = (void* (*)(int, bool))Sym(h, "_Z17FindPlayerVehicleib");
        static const Word w[] = {{0x68B330, 0x34001457, 0x140000A2}};
        if (g_GetAccelerate && g_FindPlayerVehicleB &&
            HookSlot("G8 kontrol BMX: lompat", 0x841170, 0x4DF1DC, (void*)h_SprintJustDown, (void**)&o_SprintJustDown))
            PatchWords("G8 kontrol BMX: AI", w, 1);
        else g_skip++;
    }
}

// ================================================================ Batch 29: gameplay lanjutan dari JPatch (RusJJ)
// --- G9 ManualLandingGear: tombol (widget 43) di pesawat menaikkan/menurunkan roda pendarat
static int (*g_GetInputType)(void);
static bool (*o_IsReleased)(int);
static void (*o_PlaneCtrl)(void*, uint8_t);
static char* g_lgTexA;
static char* g_lgTexB;
static bool g_lgPrev, g_lgPress;
static bool h_IsReleased(int map) {
    if (map == 0x66 && g_lgPress) return true; // tombol roda pendarat
    return o_IsReleased(map);
}
// --- Y4 HydraManualNozzles: tombol (widget 66) membalik arah semburan Hydra. Sebelum tombolnya pernah diketuk,
// nozzle tetap diatur gas & rem seperti bawaan game (di JPatch langsung manual).
static const int16_t* g_nozLimit;
static char* g_nozPlane;
static int g_nozDir; // 0 = otomatis, 1 = ke bawah (melayang), -1 = ke belakang (maju)
static bool g_nozPrev;
static void NozzleCtrl(char* plane, uint16_t before, bool touched) {
    const int lim = *g_nozLimit;
    if (g_nozPlane != plane) { g_nozPlane = plane; g_nozDir = 0; g_nozPrev = touched; }
    if (touched && !g_nozPrev) g_nozDir = g_nozDir ? -g_nozDir : before * 2 >= lim ? -1 : 1;
    g_nozPrev = touched;
    if (!g_nozDir) return;
    float a = (float)before + (float)g_nozDir * 25.0f * *g_timeStep;
    a = a < 0 ? 0 : a > (float)lim ? (float)lim : a;
    *(uint16_t*)(plane + 0xA8A) = before;
    *(uint16_t*)(plane + 0xA88) = (uint16_t)a;
}
static void h_PlaneCtrl(char* plane, uint8_t pad) {
    if (g_GetInputType() == 0) {
        float* fh = *(float**)(plane + 0x4B0);
        if (fh && fh[0x30 / 4] < 1.0f && *(uint16_t*)(plane + 0x32) != 464) { // bukan RC Baron
            char* w43 = (char*)g_widgetsJ[43];
            char* w45 = (char*)g_widgetsJ[45];
            if (w43 && w45) {
                if (!g_lgTexA) {
                    g_lgTexA = *(char**)(w43 + 0x10);
                    g_lgTexB = *(char**)(w45 + 0x10);
                    if (g_lgTexA) ++*(int*)(g_lgTexA + 0x64);
                    if (g_lgTexB) ++*(int*)(g_lgTexB + 0x64);
                }
                *(char**)(w43 + 0x10) = *(float*)(plane + 0xC0C) > 0.0f ? g_lgTexB : g_lgTexA;
            }
            bool t = g_IsTouched(43, NULL, 1);
            g_lgPress = t && !g_lgPrev;
            g_lgPrev = t;
        }
    }
    if (*(uint16_t*)(plane + 0x32) == 520 && g_nozLimit && g_GetInputType() == 0) {
        const uint16_t before = *(uint16_t*)(plane + 0xA88);
        o_PlaneCtrl(plane, pad);
        NozzleCtrl(plane, before, g_IsTouched(66, NULL, 1));
        return;
    }
    o_PlaneCtrl(plane, pad);
    g_lgPress = false;
}

// --- G10 SkimmerPlaneFix: hambatan air kapal (Skimmer bisa lepas landas), cara JPatch
static void (*o_BoatWaterRes)(void*, void*, float);
static void (*g_ApplyTurnForce)(void*, float, float, float, float, float, float);
static void h_BoatWaterRes(char* veh, char* bh, float depth) {
    float magic = *g_timeStep / 1.6666666f;
    const float* M = *(const float**)(veh + 0x18);
    float* v = (float*)(veh + 0x68);
    float mass = *(float*)(veh + 0xB0);
    float k = depth * depth * *(float*)(*(char**)(veh + 0x4A8) + 0xAC) * mass / 1000.0f;
    if (*(uint16_t*)(veh + 0x32) == 460) k *= 30.0f; // Skimmer
    float fwd = v[0] * M[4] + v[1] * M[5] + v[2] * M[6];
    k = magic * k * (fwd * fwd + 0.05f);
    float inv = 1.0f / fabsf(k + 1.0f);
    float ts = *g_timeStep * 0.5f;
    float px = powf(*(float*)(bh + 0x24) * inv, ts);
    float py = powf(*(float*)(bh + 0x28) * inv, ts);
    float pz = powf(*(float*)(bh + 0x2C) * inv, ts);
    float dr = v[0] * M[0] + v[1] * M[1] + v[2] * M[2];
    float da = v[0] * M[8] + v[1] * M[9] + v[2] * M[10];
    float sx = px * dr, sy = py * fwd, sz = pz * da;
    for (int i = 0; i < 3; i++) v[i] = M[i] * sx + M[4 + i] * sy + M[8 + i] * sz;
    float f = mass * ((py - 1.0f) * sy);
    g_ApplyTurnForce(veh, M[4] * f, M[5] * f, M[6] * f, -M[8], -M[9], -M[10]);
    float vz = v[2];
    v[2] = vz * (vz > 0.0f ? pz : pz + (1.0f - pz) * 0.5f);
}

// --- G11 FixParachuteLandingAnim / G12 UnusedDetonatorAnimation: animasi yang hilang
static void* (*g_TaskNew)(size_t);
static void (*g_RunNamedAnim)(void*, const char*, const char*, int, float, int, bool, bool, bool, bool);
static void (*g_SetTask)(void*, void*, int, bool);
static int* g_activeSeq;
static void* (*g_GetAssocName)(void*, const char*);
static void PlayNamedAnim(char* ped, const char* anim, const char* group, int flags, float blend) {
    void* t = g_TaskNew(0x80);
    if (!t) return;
    g_RunNamedAnim(t, anim, group, flags, blend, -1, true, *g_activeSeq >= 0, false, false);
    g_SetTask(*(char**)(ped + 0x538) + 8, t, 3, false);
}
static void (*o_PlayerProcess)(void*, int);
static void h_PlayerProcess(char** pi, int idx) {
    char* ped = *pi;
    if (ped) {
        int8_t slot = *(int8_t*)(ped + 0x8DC);
        if (*(int*)(ped + slot * 32 + 0x730) == 46) { // parasut
            char* a = (char*)g_GetAssocName(*(void**)(ped + 0x20), "FALL_front");
            if (a) {
                *(float*)(a + 0x34) = -1000.0f;
                *(uint16_t*)(a + 0x46) |= 4;
                PlayNamedAnim(ped, "PARA_Land", "PARACHUTE", 0xD8, 10.0f);
            }
        }
    }
    o_PlayerProcess(pi, idx);
}
static bool (*o_UseDetonator)(char*);
static bool h_UseDetonator(char* ent) {
    bool r = o_UseDetonator(ent);
    if ((ent[0x5A] & 7) == 3) PlayNamedAnim(ent, "bomber", "ped", 0x18, 4.0f); // ped
    return r;
}

// --- G13 FixCrosshair: posisi crosshair orang ketiga menyesuaikan rasio layar
static void (*o_DrawCrossHairs)(void);
static float* g_chX;
static float* g_chY;
static float* g_aspect;
static char* g_players;
static void h_DrawCrossHairs(void) {
    float ox = *g_chX, oy = *g_chY;
    char* ped = *(char**)g_players;
    int w = ped ? *(int*)(ped + *(int8_t*)(ped + 0x8DC) * 32 + 0x730) : 0;
    if (w == 33) { // country rifle
        *g_chX = 0.5175120f;
        *g_chY = 0.4425600f;
    } else {
        *g_chX = (*g_aspect - 1.3333334f) * -0.01115f + 0.53f;
        *g_chY = (*g_aspect - 1.3333334f) * 0.038f + 0.4f;
    }
    o_DrawCrossHairs();
    *g_chX = ox;
    *g_chY = oy;
}

// --- G14 WeaponSpreadFix: arah sebaran peluru diacak tiap tembakan
static void (*o_FireInstantHit)(void*, void*, void*, void*, void*, void*, void*, bool, bool);
static float* g_aimRotRate;
static void h_FireInstantHit(void* w, void* a, void* b, void* c, void* d, void* e, void* f, bool g, bool h) {
    *g_aimRotRate = (float)((double)((float)rand() * 2.0f) * 3.141592653589793 * 4.656612873077393e-10);
    o_FireInstantHit(w, a, b, c, d, e, f, g, h);
}

// --- G15 FixAimingWalkRifle: gerak sambil membidik senapan dengan langkah waktu tetap (30 fps)
static void (*o_ControlGunMove)(void*, void*);
static void h_ControlGunMove(void* t, void* v) {
    float old = *g_timeStep;
    const float* cmd = (const float*)((char*)t + 0x1C);
    // di bawah 0,1 SetMoveAnim menghapus perintahnya, jadi langkah pertama harus sebesar langkah 30 fps. Sesudahnya waktu asli.
    if (old < 1.6666666f && fabsf(cmd[0]) < 0.1f && fabsf(cmd[1]) < 0.1f) *g_timeStep = 1.6666666f;
    o_ControlGunMove(t, v);
    *g_timeStep = old;
}

static void InstallJPatchBatch7(void* h) {
    {   // G9
        g_GetInputType = (int (*)(void))Sym(h, "_ZN4CHID12GetInputTypeEv");
        static const Word w[] = {{0x699A54, 0x54000100, 0xD503201F}, {0x699A70, 0x54FFFF41, 0x17FFFFFA}};
        const uint32_t old[4] = {0x6DB83BEF, 0x6D0133ED, 0x6D022BEB, 0x6D0323E9};
        if (g_GetInputType && g_IsTouched && g_widgetsJ &&
            HookSlot("G9 roda pendarat manual: tombol", 0x83FAA8, 0x3468A0, (void*)h_IsReleased, (void**)&o_IsReleased) &&
            HookHead("G9 roda pendarat manual: pesawat", 0x699628, old, (void*)h_PlaneCtrl, (void**)&o_PlaneCtrl))
            PatchWords("G9 roda pendarat manual: kontrol", w, 2);
        else g_skip++;
    }
    {   // G10
        g_ApplyTurnForce = (void (*)(void*, float, float, float, float, float, float))Sym(h, "_ZN9CPhysical14ApplyTurnForceE7CVectorS0_");
        const uint32_t old[4] = {0xFC1A0FEC, 0x6D012BEB, 0x6D0223E9, 0xA90357F6};
        if (g_ApplyTurnForce && g_timeStep)
            HookHead("G10 Skimmer bisa lepas landas", 0x6AD450, old, (void*)h_BoatWaterRes, (void**)&o_BoatWaterRes);
        else g_skip++;
    }
    g_TaskNew = (void* (*)(size_t))Sym(h, "_ZN5CTasknwEm");
    g_RunNamedAnim = (void (*)(void*, const char*, const char*, int, float, int, bool, bool, bool, bool))
        Sym(h, "_ZN23CTaskSimpleRunNamedAnimC2EPKcS1_ifibbbb");
    g_SetTask = (void (*)(void*, void*, int, bool))Sym(h, "_ZN12CTaskManager7SetTaskEP5CTaskib");
    g_activeSeq = (int*)Sym(h, "_ZN14CTaskSequences18ms_iActiveSequenceE");
    g_GetAssocName = (void* (*)(void*, const char*))Sym(h, "_Z30RpAnimBlendClumpGetAssociationP7RpClumpPKc");
    bool anim = g_TaskNew && g_RunNamedAnim && g_SetTask && g_activeSeq;
    if (anim && g_GetAssocName) HookSlot("G11 animasi mendarat parasut", 0x846998, 0x4ED8B0, (void*)h_PlayerProcess, (void**)&o_PlayerProcess);
    else g_skip++;
    if (anim) HookSlot("G12 animasi detonator", 0x840048, 0x510798, (void*)h_UseDetonator, (void**)&o_UseDetonator);
    else g_skip++;
    {   // G13
        g_chX = (float*)Sym(h, "_ZN7CCamera22m_f3rdPersonCHairMultXE");
        g_chY = (float*)Sym(h, "_ZN7CCamera22m_f3rdPersonCHairMultYE");
        g_aspect = (float*)Sym(h, "_ZN5CDraw15ms_fAspectRatioE");
        g_players = (char*)Sym(h, "_ZN6CWorld7PlayersE");
        const uint32_t old[4] = {0xD10283FF, 0x6D023BEF, 0x6D0333ED, 0x6D042BEB};
        if (g_chX && g_chY && g_aspect && g_players)
            HookHead("G13 posisi crosshair", 0x51C694, old, (void*)h_DrawCrossHairs, (void**)&o_DrawCrossHairs);
        else g_skip++;
    }
    {   // G14
        g_aimRotRate = (float*)Sym(h, "fPlayerAimRotRate");
        const uint32_t old[4] = {0xFC160FEE, 0x6D0133ED, 0x6D022BEB, 0x6D0323E9};
        if (g_aimRotRate) HookHead("G14 sebaran peluru acak", 0x701494, old, (void*)h_FireInstantHit, (void**)&o_FireInstantHit);
        else g_skip++;
    }
    if (g_timeStep) HookSlot("G15 jalan sambil membidik senapan", 0x83F9D8, 0x5DFC38, (void*)h_ControlGunMove, (void**)&o_ControlGunMove);
    else g_skip++;
}

// ================================================================ Batch 30: misi & skrip dari JPatch (RusJJ)
static int* g_scriptParams;
// --- M1 FixScriptNullPedLocate: perintah LOCATE_CHAR_* dengan ped yang sudah tidak ada tidak crash
static void (*o_LocateChar)(char*, int);
static void (*g_CollectParams)(char*, int16_t);
static void* (*g_GetPed)(int);
static void (*g_UpdateCompareFlag)(char*, uint8_t);
static void h_LocateChar(char* s, int cmd) {
    void* ip = *(void**)(s + 0x20);
    g_CollectParams(s, (unsigned)(cmd - 0xFE) < 6 ? 8 : 6);
    if (g_GetPed(g_scriptParams[0])) {
        *(void**)(s + 0x20) = ip; // ped ada: jalankan perintah asli dari awal
        o_LocateChar(s, cmd);
        return;
    }
    LOGW("skrip %.8s: LOCATE_CHAR ped %d tidak ada", s + 0x10, g_scriptParams[0]);
    g_UpdateCompareFlag(s, 0);
}

// --- M2 FixIsCharDead0HP: ped dengan HP 0 dianggap mati (kecuali memegang parasut)
static bool (*o_IsPedDead)(void*, char*);
static bool h_IsPedDead(void* s, char* ped) {
    if (*(float*)(ped + 0x6AC) > 0.0f || *(int*)(ped + *(int8_t*)(ped + 0x8DC) * 32 + 0x730) == 46) return o_IsPedDead(s, ped);
    return true;
}

static float FB(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
// --- M3 MaddDoggMansionSaveFix, M5 FixSFStadiumRiflePickup: posisi pickup
typedef int (*GenPickup_t)(float, float, float, uint32_t, uint8_t, uint32_t, uint32_t, bool, char*);
static GenPickup_t o_GenPickup;
static int h_GenPickup(float x, float y, float z, uint32_t mi, uint8_t type, uint32_t ammo, uint32_t money, bool b, char* msg) {
    uint16_t m = (uint16_t)mi;
    if (m == 1277 && z == FB(0x44886C7B) && y == FB(0xC4416AE1) && x == FB(0x449DE19A)) { // disk simpan rumah Madd Dogg
        x = FB(0x44A16666); y = FB(0xC4478000); z = FB(0x44882C7B);
    } else if (m == 357 && y == FB(0xC3F40000) && x == FB(0xC502E000)) { // senapan stadion SF
        y = FB(0xC3F5199A);
    } else if (m == 1247 && (int)x == -2120 && (int)y == 96 && (int)z == 39) { // SX3 bintang suap di dalam gedung Doherty (SF)
        x = -2115.0f; z = 35.25f;
    }
    return o_GenPickup(x, y, z, mi, type, ammo, money, b, msg);
}

// --- M6 FixDrivingSchoolBikesSpawn: motor di sekolah mengemudi tidak tumpang tindih
typedef void* (*CarGen_t)(float, float, float, float, int, int16_t, int16_t, uint8_t, uint8_t, uint8_t, uint16_t, uint16_t, uint8_t, bool);
static CarGen_t o_CarGen;
static void* h_CarGen(float x, float y, float z, float a, int mi, int16_t c1, int16_t c2, uint8_t f, uint8_t al, uint8_t dl,
                      uint16_t mn, uint16_t mx, uint8_t ipl, bool own) {
    if ((int)x == 1174 && z == FB(0x4121ECC0) && (mi == 463 || mi == 521 || mi == 522)) {
        if (y == FB(0x44AA9AA0)) { x = FB(0x4492F852); }
        else if (y == FB(0x44AACF54)) { x = FB(0x4492FFF8); y = FB(0x44AB0CCD); }
        else if (y == FB(0x44AB0B7D)) { x = FB(0x4492FEF2); y = FB(0x44AB8000); }
    }
    return o_CarGen(x, y, z, a, mi, c1, c2, f, al, dl, mn, mx, ipl, own);
}

// --- M7 FixGymWorkoutDate: skrip gym memakai jumlah hari bermain, bukan tanggal (latihan tidak terkunci)
static uint8_t* g_clockDays;
static uint8_t* g_clockMonths;
static int* g_statInt;
uintptr_t fp_gym_ret;
void fp_gym_stub(void);
void fp_gym(char* s);
void fp_gym(char* s) {
    const char* n = s + 0x10;
    if (!strncasecmp(n, "gymbike", 8) || !strncasecmp(n, "gymbenc", 8) || !strncasecmp(n, "gymtrea", 8) || !strncasecmp(n, "gymdumb", 8)) {
        g_scriptParams[0] = g_statInt[14];
        g_scriptParams[1] = -1;
    } else {
        g_scriptParams[0] = *g_clockDays;
        g_scriptParams[1] = *g_clockMonths;
    }
}
__asm__(
    ".text\n"
    ".hidden fp_gym_stub\n"
    ".globl fp_gym_stub\n"
    "fp_gym_stub:\n"
    "  mov x0, x19\n"
    "  bl fp_gym\n"
    "  mov w1, #2\n"
    "  adrp x16, fp_gym_ret\n"
    "  ldr x16, [x16, :lo12:fp_gym_ret]\n"
    "  br x16\n");

// --- M8 SP_FixMissionSoftlocks: perbaikan bytecode misi Sweet (SWEET5) dan Wu Zi (WUZI1) saat dimulai
static void* (*o_StartScriptA)(uint8_t*);
static void* (*o_StartScriptB)(uint8_t*);
static uint8_t* g_scSpace; // CTheScripts::ScriptSpace, batch 57
static void FixMissionCode(uint8_t* ip) {
    // SK3 sekolah mengemudi & motor: daftar 46 kerucut berisi nomor lama dari pelajaran terdahulu. Saat pelajaran selesai semuanya
    // dihapus, dan nomor yang sudah dipakai objek lain membuat objek peta itu ikut hilang. Dikosongkan di awal misi.
    if (g_scSpace && ip[0] == 0xA4 && ip[1] == 3 && ip[2] == 9 && (!memcmp(ip + 3, "DSKOOL", 7) || !memcmp(ip + 3, "BSKOOL", 7)))
        for (int i = 0; i < 46; i++) { const int32_t none = -1; memcpy(g_scSpace + 800 + i * 4, &none, 4); }
    static const uint8_t kSweet[10] = {0xA4, 0x03, 0x09, 'S', 'W', 'E', 'E', 'T', '5', 0};
    uint8_t* p = ip + 0x95F;
    if (!memcmp(ip, kSweet, 10)) {
        uint64_t q0, q1, r0, r1;
        memcpy(&q0, p, 8); memcpy(&q1, p + 6, 8);
        memcpy(&r0, p + 0xAA, 8); memcpy(&r1, p + 0xB0, 8);
        if (q0 == 0x4D03040168030039ull && q1 == 0xFFFFF64901004D03ull && r0 == 0x4D07040168030039ull && r1 == 0xFFFFF58801004D07ull) {
            p[0] = 0x29;
            p[0xAA] = 0x29;
        }
    } else {
        uint64_t h0; memcpy(&h0, ip, 8);
        if (h0 == 0x31495A55570903A4ull && ip[8] == 0) {
            uint8_t* q = p + 0x3C8;
            uint64_t a, b, c;
            memcpy(&a, q, 8); memcpy(&b, q + 8, 8); memcpy(&c, q + 0xE, 8);
            if (a == 0xF7030039000400D6ull && b == 0xF29001004D020400ull && c == 0x010400D6FFFFF290ull) {
                static const uint8_t fix[22] = {0x00, 0x00, 0x00, 0x00, 0xD6, 0x00, 0x04, 0x03, 0x39, 0x00, 0x03, 0x33,
                                                0x00, 0x04, 0x0B, 0x39, 0x00, 0x03, 0xF7, 0x00, 0x04, 0x02};
                memcpy(q, fix, 22);
            }
        }
    }
}
static void* h_StartScriptA(uint8_t* ip) { FixMissionCode(ip); return o_StartScriptA(ip); }
static void* h_StartScriptB(uint8_t* ip) { FixMissionCode(ip); return o_StartScriptB(ip); }

static void InstallJPatchBatch8(void* h) {
    g_scriptParams = (int*)Sym(h, "ScriptParams");
    {   // M1
        g_CollectParams = (void (*)(char*, int16_t))Sym(h, "_ZN14CRunningScript17CollectParametersEs");
        g_GetPed = (void* (*)(int))Sym(h, "_ZN6CPools6GetPedEi");
        g_UpdateCompareFlag = (void (*)(char*, uint8_t))Sym(h, "_ZN14CRunningScript17UpdateCompareFlagEh");
        const uint32_t old[4] = {0xD10283FF, 0x6D023BEF, 0x6D0333ED, 0x6D042BEB};
        if (g_scriptParams && g_CollectParams && g_GetPed && g_UpdateCompareFlag)
            HookHead("M1 LOCATE_CHAR dengan ped kosong", 0x4164DC, old, (void*)h_LocateChar, (void**)&o_LocateChar);
        else g_skip++;
    }
    HookSlot("M2 ped HP 0 dianggap mati", 0x841900, 0x3F418C, (void*)h_IsPedDead, (void**)&o_IsPedDead);
    HookSlot("M3/M5 posisi pickup (disk simpan Madd Dogg, senapan stadion SF)", 0x848278, 0x3E6488, (void*)h_GenPickup, (void**)&o_GenPickup);
    HookSlot("M6 motor sekolah mengemudi", 0x8444E8, 0x6905FC, (void*)h_CarGen, (void**)&o_CarGen);
    {   // M7
        g_clockDays = (uint8_t*)Sym(h, "_ZN6CClock17ms_nGameClockDaysE");
        g_clockMonths = (uint8_t*)Sym(h, "_ZN6CClock19ms_nGameClockMonthsE");
        g_statInt = (int*)Sym(h, "_ZN6CStats12StatTypesIntE");
        fp_gym_ret = g_base + 0x403768;
        const uint32_t old[4] = {0xB0002268, 0xD0002269, 0xF9473508, 0xF945B929};
        if (g_scriptParams && g_clockDays && g_clockMonths && g_statInt)
            PatchJump("M7 tanggal latihan gym", 0x401E84, old, (void*)fp_gym_stub);
        else g_skip++;
    }
    PatchBL("M8 misi macet: LoadMissionScript", 0x41A688, 0x97F8530A, (void*)h_StartScriptA, (void**)&o_StartScriptA);
    PatchBL("M8 misi macet: START_MISSION", 0x41AD88, 0x97F8514A, (void*)h_StartScriptB, (void**)&o_StartScriptB);
}

// ================================================================ Batch 31: fix kecil dari JPatch (RusJJ), patch kata saja
typedef struct { uint32_t off; const char* expect; const char* value; } BytesPatch;
static bool PatchBytes(const char* name, const BytesPatch* p, int n) {
    for (int i = 0; i < n; i++) if (memcmp((void*)(g_base + p[i].off), p[i].expect, strlen(p[i].value))) { LOGW("LEWATI %s: isi 0x%X berbeda", name, p[i].off); g_skip++; return false; }
    // data rodata: cukup RW (tanpa EXEC). RWX pada halaman yang sudah pernah ditulis ditolak SELinux (execmod).
    uintptr_t page = (uintptr_t)getpagesize(), lo = ~(uintptr_t)0, hi = 0;
    for (int i = 0; i < n; i++) { uintptr_t a = g_base + p[i].off, e = a + strlen(p[i].value); if (a < lo) lo = a; if (e > hi) hi = e; }
    lo &= ~(page - 1); hi = (hi + page - 1) & ~(page - 1);
    if (mprotect((void*)lo, hi - lo, PROT_READ | PROT_WRITE) != 0) { LOGW("GAGAL %s: mprotect errno %d", name, errno); g_skip++; return false; }
    for (int i = 0; i < n; i++) memcpy((void*)(g_base + p[i].off), p[i].value, strlen(p[i].value));
    mprotect((void*)lo, hi - lo, PROT_READ);
    LOGI("OK %s", name); g_ok++; return true;
}
static void InstallJPatchBatch9(void) {
    {   static const Word w[] = {{0x25C278, 0x2A1F03FB, 0x5280003B}, {0x25C28C, 0x1E212000, 0xD503201F}, {0x25C290, 0x1A9FB7FB, 0x5280003B}};
        PatchWords("X1 bobot vertex skin (FixVertexWeight)", w, 3); }
    {   static const Word w[] = {{0x6C39F8, 0xB0000268, 0xD503201F}, {0x6C3A04, 0xBD49B903, 0x1E249003}};
        PatchWords("X2 langit berlapis (FixSkyMultitude)", w, 2); }
    {   static const Word w[] = {{0x6B5288, 0x320007E1, 0x52800041}, {0x6B52E0, 0x320007E1, 0x52800041}};
        PatchWords("X3 lampu belakang mengikuti status lampu (FixCarsBacklightLightState)", w, 2); }
    {   static const Word w[] = {{0x4EF9C4, 0x1E205000, 0x1E2E1000}};
        PatchWords("X4 jarak ambil objek (ClampObjectToStealDist)", w, 1); }
    {   static const Word w[] = {{0x51D9D8, 0x340001E1, 0x39403102}, {0x51D9DC, 0x39403102, 0x39403503}, {0x51D9E0, 0x340001A2, 0x35000061}, {0x51D9E4, 0x39403503, 0x35000042}};
        PatchWords("X5 nama zona berwarna geng (ColoredZoneNames)", w, 4); }
    {   static const Word w[] = {{0x64B8D4, 0xB0000768, 0x52A86908}, {0x64B8D8, 0xBD4F6D0E, 0x1E27010E}};
        PatchWords("X6 batas tinggi jetpack (BuffJetpackMaxHeight)", w, 2); }
    {   static const Word w[] = {{0x6C6770, 0x97ED66E4, 0xD503201F}, {0x6C6774, 0x4EA01C02, 0xBD407BE2}};
        PatchWords("X7 pantulan jalan basah (Re3_WetRoadsReflections)", w, 2); }
    {   static const Word w[] = {{0x693AE0, 0xAA1403E0, 0x2A1403E0}, {0x694498, 0xD1000500, 0x51000500}};
        PatchWords("X8 ID tali SWAT heli (FixSwatRopeID)", w, 2); }
    {   static const Word w[] = {{0x485FFC, 0x321513E8, 0x1400003D}, {0x486038, 0xF9400675, 0x52800028}, {0x48603C, 0xAA1503E0, 0x3900DE68}, {0x486040, 0x97F67238, 0x14000019}};
        PatchWords("X9 radio tidak hening tiba-tiba (FixIngameRadioSilence)", w, 4); }
    {   static const Word w[] = {{0x4D7DB4, 0x12800000, 0x1400001E}};
        PatchWords("X10 buffer kamera dibersihkan penuh (CompletelyClearCameraBuffer)", w, 1); }
    {   static const Word w[] = {{0x6586E4, 0xB940F808, 0xF9411C08}, {0x6586EC, 0xF9407808, 0xF9411808}};
        PatchWords("X11 gelembung udara dari mulut (AirBubblesFromJaw)", w, 2); }
    {   static const Word w[] = {{0x6614E4, 0xB9400288, 0xB9401E88}, {0x6614E8, 0x34000128, 0x51007508}, {0x6614EC, 0x7100151F, 0x7100051F}, {0x6614F0, 0x540000E0, 0x540000E8}, {0x6614F4, 0x39A37268, 0x14000027}};
        PatchWords("X12 jongkok dengan senjata apa pun (MIX_DuckAnyWeapon)", w, 5); }
    {   static const Word w[] = {{0x6DF67C, 0x320083F3, 0x52800033}};
        PatchWords("X13 bayangan real-time di semua permukaan (DrawShadowsOnAllSurfaces)", w, 1); }
    {   static const Word w[] = {{0x5283D4, 0xEB1A02DF, 0x14000006}, {0x5282F4, 0xA9BE4FF4, 0x17FFFFD3}};
        PatchWords("X14 streaming radar (FixRadarStreaming)", w, 2); }
    {   static const BytesPatch b[] = {{0x7111A0, "\x2c\x20\x2d\x31\x2e\x35", "\x20\x20\x20\x20\x20\x20"}, {0x711214, "\x2c\x20\x2d\x30\x2e\x35", "\x20\x20\x20\x20\x20\x20"}, {0x711269, "\x2c\x20\x2d\x31\x2e\x30", "\x20\x20\x20\x20\x20\x20"}, {0x711297, "\x2c\x20\x2d\x31\x2e\x30", "\x20\x20\x20\x20\x20\x20"}, {0x71132D, "\x2c\x20\x2d\x30\x2e\x35", "\x20\x20\x20\x20\x20\x20"}};
        PatchBytes("X15 tanpa bias tekstur di shader (NoShaderTextureBias)", b, 5); }
    {   static const Word w[] = {{0x3C6DFC, 0x35006328, 0xD503201F}};
        PatchWords("X16 obrolan ped dengan CJ (FixPedConversation)", w, 1); }
    {   static const Word w[] = {{0x6B503C, 0x321903E5, 0x52801E05}};
        PatchWords("X17 lampu belakang lebih terang (IncreaseTailLightIntensity)", w, 1); }
    {   static const Word w[] = {{0x700F70, 0x14000039, 0x14000041}};
        PatchWords("X18 akurasi lemparan (ThrownProjectilesAccuracy)", w, 1); }
    {   static const Word w[] = {{0x4A02E0, 0x97F60E28, 0xD2800000}, {0x4A0E94, 0x97F60B3B, 0xD2800000}, {0x4A1258, 0x97F60A4A, 0xD2800000}, {0x4DF9F0, 0x97F51064, 0xD2800000}, {0x4DFDB4, 0x97F50F73, 0xD2800000}};
        PatchWords("X19 kamera heli tidak macet (UnstuckHeliCamera)", w, 5); }
    {   static const Word w[] = {{0x6DDFE0, 0xB0000309, 0x900002E9}, {0x6DDFE4, 0xBD4B7522, 0xBD418922}, {0x6DDFE8, 0x1E265001, 0x1E204041}};
        PatchWords("X20 jarak bayangan mobil (BiggerCarShadowsDistance)", w, 3); }
    {   static const Word w[] = {{0x6DDFFC, 0x5400200A, 0x5400220A}};
        PatchWords("X21 bayangan mobil klasik di kejauhan (DrawCarShadowsClassicAtDist)", w, 1); }
    {   static const Word w[] = {{0x6F621C, 0x321F03E8, 0x52800075}, {0x6F6220, 0x1A880515, 0xD503201F}};
        PatchWords("X22 jumlah cahaya di luar ruangan (BiggerLightsCountOutside)", w, 2); }
    {   static const Word w[] = {{0x4DBD90, 0x97F51F7C, 0xD2800000}};
        PatchWords("X23 tanpa popup kemudi (NoSteerPopup)", w, 1); }
    {   static const Word w[] = {{0x4D8664, 0x1F002540, 0x1E204120}};
        PatchWords("X24 bidang dekat kamera (FixNearClippingIssues)", w, 1); }
}

// --- G8 lanjutan (BringBackBMXControls lengkap): sprint, bunny hop lewat tombol misi, wheelie ketuk dua kali
static bool IsPlayerOnBmx(void) {
    char* v = (char*)g_FindPlayerVehicleB(-1, false);
    return v && *(int*)(v + 0x738) == 10;
}
static bool (*o_GetSprint)(void*, int);
static bool h_GetSprint(void* pad, int x) {
    if (IsPlayerOnBmx()) return g_GetAccelerate(pad) > 0;
    return o_GetSprint(pad, x);
}
static bool (*o_GetBunnyHop)(void*);
static bool h_GetBunnyHop(void* pad) { (void)pad; return false; }
static bool (*o_BunnyHopDown)(char*);
static char* g_bhTex70;
static char* g_bhTex44;
static uint32_t g_bhFrame;
static uint32_t* g_frameCounter;
static bool h_BunnyHopDown(char* pad) {
    if (*(uint16_t*)(pad + 0x110) || pad[0x132]) return false;
    if (g_GetInputType()) return o_BunnyHopDown(pad);
    if (!g_bhTex70) {
        char* w70 = (char*)g_widgetsJ[70];
        char* w44 = (char*)g_widgetsJ[44];
        if (w70 && w44 && *(char**)(w70 + 0x10) && *(char**)(w44 + 0x10)) {
            g_bhTex70 = *(char**)(w70 + 0x10);
            g_bhTex44 = *(char**)(w44 + 0x10);
            ++*(int*)(g_bhTex70 + 0x64);
            ++*(int*)(g_bhTex44 + 0x64);
        }
    }
    g_bhFrame = *g_frameCounter;
    return g_IsTouched(70, NULL, 1);
}
static void (*o_MissionBtnUpdate)(char*);
static void h_MissionBtnUpdate(char* w) {
    if (g_bhTex70 && w == (char*)g_widgetsJ[70]) // tombol misi menampilkan ikon lompat saat di BMX
        *(char**)(w + 0x10) = (*g_frameCounter - g_bhFrame < 2) ? g_bhTex44 : g_bhTex70;
    o_MissionBtnUpdate(w);
}
static void (*o_ProcessWheelie)(char*, float);
static uint32_t g_whT0, g_whT1;
static bool g_whPrev, g_whDbl;
static void h_ProcessWheelie(char* pad, float f) {
    if (!IsPlayerOnBmx()) { o_ProcessWheelie(pad, f); return; }
    bool t2 = g_IsTouched(2, NULL, 1);
    bool pressed = t2 || g_IsTouched(158, NULL, 1);
    uint32_t now = *g_timeMs;
    if (pressed && !g_whPrev) {
        g_whDbl = (now - g_whT0 < 300) && (g_whT0 - g_whT1 > 500);
        g_whT1 = g_whT0;
        g_whT0 = now;
    }
    g_whPrev = pressed;
    if (g_whDbl && pressed && now - g_whT0 >= 200 && (f > 15.0f || !t2)) {
        g_whDbl = false;
        pad[0x119] = 1;
        o_ProcessWheelie(pad, f);
        return;
    }
    if (pad[0x119] && pressed) { o_ProcessWheelie(pad, f); return; }
    pad[0x119] = 0;
}
static void InstallJPatchBmx(void* h) {
    g_frameCounter = (uint32_t*)Sym(h, "_ZN6CTimer14m_FrameCounterE");
    if (!g_timeMs) g_timeMs = (uint32_t*)Sym(h, "_ZN6CTimer22m_snTimeInMillisecondsE");
    if (!(g_FindPlayerVehicleB && g_GetAccelerate && g_GetInputType && g_IsTouched && g_widgetsJ && g_frameCounter && g_timeMs)) { g_skip++; return; }
    const uint32_t oldS[4] = {0xA9BE4FF4, 0xA9017BFD, 0x910043FD, 0x79422008};
    HookHead("G8 BMX: gas = sprint", 0x4DF100, oldS, (void*)h_GetSprint, (void**)&o_GetSprint);
    HookSlot("G8 BMX: bunny hop lama dimatikan", 0x847A30, 0x4DEE84, (void*)h_GetBunnyHop, (void**)&o_GetBunnyHop);
    HookSlot("G8 BMX: bunny hop lewat tombol", 0x83EC38, 0x4DEEF0, (void*)h_BunnyHopDown, (void**)&o_BunnyHopDown);
    HookSlot("G8 BMX: ikon tombol lompat", 0x827798, 0x374E74, (void*)h_MissionBtnUpdate, (void**)&o_MissionBtnUpdate);
    const uint32_t oldW[4] = {0xFC1D0FE8, 0xF90007F5, 0xA9014FF4, 0xA9027BFD};
    HookHead("G8 BMX: wheelie ketuk dua kali", 0x4DBFB4, oldW, (void*)h_ProcessWheelie, (void**)&o_ProcessWheelie);
}

// ================================================================ Batch 32: fitur dengan hook dari JPatch (RusJJ)
// --- H1 LimitSandDustBulletParticles: partikel pasir/debu peluru maksimal sekali per 100 ms
static int (*o_GetBulletFx)(void*, uint32_t);
static uint32_t g_dustNext;
static int h_GetBulletFx(void* si, uint32_t surf) {
    int r = o_GetBulletFx(si, surf);
    if (r == 4 || r == 2) {
        uint32_t now = *g_timeMs;
        if (g_dustNext < now) { g_dustNext = now + 100; return r; }
        return 0;
    }
    return r;
}
// --- H2 FixFogWall: kabut jarak tidak membentuk dinding
static void (*o_FogSetup)(float, float, float, float, float);
static void h_FogSetup(float a, float b, float c, float d, float e) { o_FogSetup(a * 0.8f, b * 0.95f, c, d, e); }
// --- H3 FixStuntSmoke: asap pesawat stunt memakai tombolnya sendiri
static bool fp_StuntSmokeKey(int map) { (void)map; return g_IsTouched(7, NULL, 2); }
// --- H4 FallingStarColor: bintang jatuh tanpa tekstur (warna benar)
static int (*o_RsSetStar)(int, void*);
static int fp_StarRsSet(int st, void* v) { int r = o_RsSetStar(st, v); o_RsSetStar(1, NULL); return r; }
// --- H5 BuffPlanesMaxHeight: batas ketinggian pesawat x1.25
static float (*o_HeightAboveCeiling)(void*, float, int);
static float h_HeightAboveCeiling(void* v, float h, int mode) {
    float r = o_HeightAboveCeiling(v, h / 1.25f, mode);
    return r < 0.0f ? r : r * 1.25f;
}
// --- H6 FixTrafficLights: lampu lalu lintas (CBrightLights) digambar lagi
static void (*o_ShinyRender)(void);
static void (*o_GameInit2)(const char*);
static void (*g_BrightRender)(void);
static void (*g_BrightInit)(void);
static void h_ShinyRender(void) { g_BrightRender(); o_ShinyRender(); }
static void h_GameInit2(const char* s) { o_GameInit2(s); g_BrightInit(); }
// --- H7 FxDistanceMult: jarak efek partikel x2.5
uintptr_t fp_fxd_orig;
float fp_fxd_mult = 2.5f;
void fp_fxd_stub(void);
__asm__(
    ".text\n"
    ".hidden fp_fxd_stub\n"
    ".globl fp_fxd_stub\n"
    "fp_fxd_stub:\n"
    "  stp x29, x30, [sp, #-32]!\n"
    "  str x3, [sp, #16]\n"
    "  adrp x16, fp_fxd_orig\n"
    "  ldr x16, [x16, :lo12:fp_fxd_orig]\n"
    "  blr x16\n"
    "  ldr x3, [sp, #16]\n"
    "  adrp x16, fp_fxd_mult\n"
    "  ldr s1, [x16, :lo12:fp_fxd_mult]\n"
    "  ldr s0, [x3]\n"
    "  fmul s0, s0, s1\n"
    "  str s0, [x3]\n"
    "  ldp x29, x30, [sp], #32\n"
    "  ret\n");
// --- H8 WeaponPenaltyIfDied: mati = kehilangan senjata (selain potongan uang)
static char* g_playersW;
static void (*g_ClearWeapons)(void*);
uintptr_t fp_wpd_ret;
void fp_wpd_stub(void);
void fp_weapon_penalty(void);
void fp_weapon_penalty(void) {
    int* money = (int*)(g_playersW + 0xF0);
    if (*money >= 1) *money = *money - 100 < 0 ? 0 : *money - 100;
    void* ped = *(void**)g_playersW;
    if (ped) g_ClearWeapons(ped);
}
__asm__(
    ".text\n"
    ".hidden fp_wpd_stub\n"
    ".globl fp_wpd_stub\n"
    "fp_wpd_stub:\n"
    "  str x1, [sp, #-16]!\n"
    "  bl fp_weapon_penalty\n"
    "  ldr x1, [sp], #16\n"
    "  adrp x16, fp_wpd_ret\n"
    "  ldr x16, [x16, :lo12:fp_wpd_ret]\n"
    "  br x16\n");
// --- H9 VehicleSunGlare: kilau matahari di bodi kendaraan
static void (*o_VehRenderA)(void*);
static void (*o_VehRenderB)(void*);
static void (*g_DoSunGlare)(void*);
static void h_VehRenderA(void* v) { o_VehRenderA(v); g_DoSunGlare(v); }
static void h_VehRenderB(void* v) { o_VehRenderB(v); g_DoSunGlare(v); }
// --- H10 NoInteriorRadar: radar disembunyikan di interior (kecuali saat misi)
static void (*o_DrawRadar)(void*);
static int* g_currArea;
static bool (*g_IsOnMission)(void);
static void h_DrawRadar(void* hud) {
    if (*g_currArea && !g_IsOnMission()) return;
    o_DrawRadar(hud);
}
// --- H11 InteriorCarGenerators: mobil generator di interior (z >= 950) masuk area interior
static void (*o_CarGenProcess)(void*);
static void (*o_WorldAdd)(char*);
static bool g_inCarGen;
static void h_CarGenProcess(void* g) { g_inCarGen = true; o_CarGenProcess(g); g_inCarGen = false; }
static void h_WorldAdd(char* e) {
    if (g_inCarGen) {
        float* m = *(float**)(e + 0x18);
        float z = m ? m[14] : *(float*)(e + 0x10);
        if (z >= 950.0f) e[0x4B] = 13;
    }
    o_WorldAdd(e);
}
// --- H12 Re3_DontRemoveLockedCars: mobil terkunci & masih hidup tidak dihapus dari jalan
static void (*o_PossiblyRemoveVehicle)(char*);
static void h_PossiblyRemoveVehicle(char* v) {
    if ((v[0x568] & 8) && *(float*)(v + 0x634) > 0.0f && ((uint8_t)v[0x5A] & 0xF8) != 0x28) return;
    o_PossiblyRemoveVehicle(v);
}
// --- H13 MIX_HostileGangs: geng tetap bermusuhan walau sedang misi
static void (*o_PedGroupsProcess)(void);
static bool (*o_IsPlayerOnMission)(void);
static uint8_t* g_pgOnMission;
static bool g_hgActive;
static void h_PedGroupsProcess(void) {
    g_hgActive = true;
    uint8_t s = *g_pgOnMission;
    *g_pgOnMission = 0;
    o_PedGroupsProcess();
    *g_pgOnMission = s;
    g_hgActive = false;
}
static bool h_IsPlayerOnMission(void) { return g_hgActive ? true : o_IsPlayerOnMission(); }
// --- H14 FixWheelsRotationSpeed: putaran roda AI mengikuti langkah waktu
static float (*o_WheelRot)(void*, int, void*, void*, float);
static float fp_WheelRot(void* v, int st, void* a, void* b, float r) { return o_WheelRot(v, st, a, b, r) * *g_timeStep; }
// --- H15 FixCollisionDamagePiece: sudah sama dengan G11 (batch lama), tidak dipasang lagi.
// --- H16 BoatRadioAnimationFix: animasi ganti radio di kapal tidak menimpa animasi mengemudi kapal
static void (*o_DrivingAnims)(void*, char*, bool);
static void* (*g_GetAssocId)(void*, uint32_t);
static void h_DrivingAnims(void* v, char* ped, bool b) {
    if (b) b = g_GetAssocId(*(void**)(ped + 0x20), 81) == NULL; // ANIM_STD_BOAT_DRIVE
    o_DrivingAnims(v, ped, b);
}
// --- H17 FixStatUpdatePopup: popup statistik tidak muncul saat cutscene/menu/pesan besar
static void (*o_StatPopup)(bool, uint16_t, float, float);
static char* g_theCamera;
static uint8_t* g_csRunning;
static uint8_t* g_csProcessing;
static uint8_t* g_menusInUse;
static uint8_t* g_garageMsg;
static uint8_t* g_bigMessage;
static void h_StatPopup(bool b, uint16_t s, float x, float y) {
    if (g_theCamera[0x43] || *g_csRunning || *g_csProcessing || *g_menusInUse || *g_garageMsg || *(uint16_t*)(g_bigMessage + 0x400)) return;
    o_StatPopup(b, s, x, y);
}
// --- H18 InverseSwimmingDivingControl: arah naik/turun saat menyelam dibalik (stik atas = naik)
static void (*o_SwimInput)(char*, void*);
static uint16_t g_swimState;
static int16_t (*o_SwimUpDown)(void*);
static void h_SwimInput(char* task, void* ped) { g_swimState = *(uint16_t*)(task + 0x12); o_SwimInput(task, ped); }
static int16_t fp_SwimUpDown(void* pad) {
    int16_t v = o_SwimUpDown(pad);
    return (unsigned)(g_swimState - 3) < 2 ? -v : v;
}
// --- H19 FixSprintButtonSwimDisappear: tombol sprint tidak hilang saat berenang
static bool (*o_IsTargetingPed)(void*, char*);
static bool (*o_IsTargeting)(void*);
static void* (*g_GetTaskSwim)(void*);
static bool h_IsTargetingPed(void* cam, char* ped) {
    if (ped && g_GetTaskSwim(*(char**)(ped + 0x538))) return false;
    return o_IsTargetingPed(cam, ped);
}
static bool h_IsTargeting(void* cam) {
    char* ped = (char*)g_FindPlayerPed(-1);
    if (ped && g_GetTaskSwim(*(char**)(ped + 0x538))) return false;
    return o_IsTargeting(cam);
}
// --- H20 FixCheats: cheat diketik lewat keyboard, hash cheat diperbaiki
static const uint8_t kCheatHashes[444] = {
#include "jp_cheathash.inc"
};
static void (*o_DoCheats)(void);
static void h_DoCheats(void) {}
static void (*o_KeyEvent)(bool, int, int, bool);
static void (*g_AddToCheat)(char);
static void (*g_VehicleCheat)(int);
static void fp_Cheat67(void) { g_VehicleCheat(430); }
static void h_KeyEvent(bool down, int key, int a, bool b) {
    o_KeyEvent(down, key, a, b);
    if (down) return;
    int c;
    if ((unsigned)(key - 0x11) <= 9) c = key + 0x1F;          // angka
    else if ((unsigned)(key - 0x1B) < 26) c = key + 0x46;     // huruf
    else return;
    c &= 0xFF;
    if (!c) return;
    g_AddToCheat((char)(c > 0x60 ? c ^ 0x20 : c));
}
// --- H21 CinematicCameraOnDoubleTap: ketuk dua kali tombol kamera di kendaraan = kamera sinematik
static void (*o_PlayerProcessCine)(char*, int);
static bool g_cineOn;
static uint8_t* g_didCinema;
static void (*g_CamBehind)(void*);
static void (*g_CamRestore)(void*);
static void h_PlayerProcessCine(char* pi, int idx) {
    o_PlayerProcessCine(pi, idx);
    if (pi != g_playersW) return;
    if (!*g_csRunning && !*(void**)(pi + 0xE0)) {
        char* ped = *(char**)pi;
        char* veh = ped ? *(char**)(ped + 0x708) : NULL;
        if (veh && *(int*)(ped + 0x54C) == 0x32) {
            if (*(int*)(veh + 0x734) == 6) return;
            if (g_IsDoubleTapped(18, true, 1)) {
                bool on = !g_theCamera[0xD24];
                g_cineOn = on;
                g_theCamera[0xD24] = on;
                char* w = (char*)g_widgetsJ[18];
                if (w) memset(w + 0x5C, 0, 0x28);
            }
            return;
        }
    }
    if (!g_cineOn) return;
    g_theCamera[0xD24] = 0;
    *g_didCinema = 0;
    if (!*g_csRunning && !*(void**)(g_theCamera + 0x938)) {
        g_CamBehind(g_theCamera);
        g_CamRestore(g_theCamera);
    }
    char* w = (char*)g_widgetsJ[18];
    if (w) w[0x59] = 0;
    g_cineOn = false;
}

static void InstallJPatchBatch10(void* h) {
    if (g_timeMs) HookSlot("H1 batasi partikel debu peluru", 0x846068, 0x501B28, (void*)h_GetBulletFx, (void**)&o_GetBulletFx);
    else g_skip++;
    {   static const BytesPatch b[] = {{0x712095, "0.90", "1.00"}};
        if (HookSlot("H2 kabut tanpa dinding", 0x8465E0, 0x252BF8, (void*)h_FogSetup, (void**)&o_FogSetup))
            PatchBytes("H2 kabut tanpa dinding: shader", b, 1); }
    {   void* d;
        PatchBL("H3 asap pesawat stunt", 0x699418, 0x97EE0FF6, (void*)fp_StuntSmokeKey, &d); }
    PatchBL("H4 warna bintang jatuh", 0x6C34C4, 0x97ED7A9F, (void*)fp_StarRsSet, (void**)&o_RsSetStar);
    HookSlot("H5 batas tinggi pesawat x1.25", 0x840B20, 0x6A9630, (void*)h_HeightAboveCeiling, (void**)&o_HeightAboveCeiling);
    {   g_BrightRender = (void (*)(void))Sym(h, "_ZN13CBrightLights6RenderEv");
        g_BrightInit = (void (*)(void))Sym(h, "_ZN13CBrightLights4InitEv");
        const uint32_t old[4] = {0xD101C3FF, 0xA9016FFC, 0xA90267FA, 0xA9035FF8};
        if (g_BrightRender && g_BrightInit &&
            HookSlot("H6 lampu lalu lintas: init", 0x843A80, 0x55F544, (void*)h_GameInit2, (void**)&o_GameInit2))
            HookHead("H6 lampu lalu lintas: render", 0x6E54E8, old, (void*)h_ShinyRender, (void**)&o_ShinyRender);
        else g_skip++; }
    {   void* o1; void* o2; void* o3;
        if (PatchBL("H7 jarak efek x2.5 (sistem)", 0x559AC8, 0x97F30C42, (void*)fp_fxd_stub, &o1)) fp_fxd_orig = (uintptr_t)o1;
        PatchBL("H7 jarak efek x2.5 (emitter 1)", 0x559F48, 0x97F30B22, (void*)fp_fxd_stub, &o2);
        PatchBL("H7 jarak efek x2.5 (emitter 2)", 0x559F78, 0x97F30B16, (void*)fp_fxd_stub, &o3);
        if (!fp_fxd_orig) fp_fxd_orig = (uintptr_t)o2; }
    {   g_playersW = (char*)Sym(h, "_ZN6CWorld7PlayersE");
        g_ClearWeapons = (void (*)(void*))Sym(h, "_ZN4CPed12ClearWeaponsEv");
        fp_wpd_ret = g_base + 0x3CE2A8;
        const uint32_t old[4] = {0xB940F268, 0x7100051F, 0x5400008B, 0x71019108};
        if (g_playersW && g_ClearWeapons) PatchJump("H8 mati = senjata hilang", 0x3CE290, old, (void*)fp_wpd_stub);
        else g_skip++; }
    {   g_DoSunGlare = (void (*)(void*))Sym(h, "_ZN8CVehicle10DoSunGlareEv");
        if (g_DoSunGlare) {
            HookSlot("H9 kilau matahari kendaraan (1)", 0x83D318, 0x6A5F88, (void*)h_VehRenderA, (void**)&o_VehRenderA);
            HookSlot("H9 kilau matahari kendaraan (2)", 0x83F048, 0x6A5F88, (void*)h_VehRenderB, (void**)&o_VehRenderB);
        } else g_skip += 2; }
    {   g_currArea = (int*)Sym(h, "_ZN5CGame8currAreaE");
        g_IsOnMission = (bool (*)(void))Sym(h, "_ZN11CTheScripts18IsPlayerOnAMissionEv");
        if (g_currArea && g_IsOnMission) PatchBL("H10 radar disembunyikan di interior", 0x51F8E0, 0x97FFF5C4, (void*)h_DrawRadar, (void**)&o_DrawRadar);
        else g_skip++; }
    {   const uint32_t old[4] = {0xD10383FF, 0xFD003BEA, 0x6D0823E9, 0xA90967FA};
        if (HookSlot("H11 mobil generator interior: dunia", 0x8469A0, 0x507518, (void*)h_WorldAdd, (void**)&o_WorldAdd))
            HookHead("H11 mobil generator interior", 0x68F560, old, (void*)h_CarGenProcess, (void**)&o_CarGenProcess); }
    HookSlot("H12 mobil terkunci tidak dihapus", 0x845D48, 0x3B0410, (void*)h_PossiblyRemoveVehicle, (void**)&o_PossiblyRemoveVehicle);
    {   g_pgOnMission = (uint8_t*)Sym(h, "_ZN10CPedGroups22ms_bIsPlayerOnAMissionE");
        if (g_pgOnMission && HookSlot("H13 geng tetap bermusuhan: misi", 0x8418B0, 0x3F4158, (void*)h_IsPlayerOnMission, (void**)&o_IsPlayerOnMission))
            HookSlot("H13 geng tetap bermusuhan", 0x840660, 0x5B26B0, (void*)h_PedGroupsProcess, (void**)&o_PedGroupsProcess);
        else g_skip++; }
    if (g_timeStep) PatchBL("H14 putaran roda AI", 0x67875C, 0x97EEBFF5, (void*)fp_WheelRot, (void**)&o_WheelRot);
    else g_skip++;
    // H15 FixCollisionDamagePiece: sama persis dengan G11 (0x4E0CC4) yang sudah terpasang, tidak dipasang dua kali.
    LOGI("H15 bagian rusak dari sisi tabrakan benar: sudah dicakup G11");
    {   g_GetAssocId = (void* (*)(void*, uint32_t))Sym(h, "_Z30RpAnimBlendClumpGetAssociationP7RpClumpj");
        const uint32_t old[4] = {0xFC1B0FE8, 0xF90007F9, 0xA9015FF8, 0xA90257F6};
        if (g_GetAssocId) HookHead("H16 animasi radio di kapal", 0x6AFACC, old, (void*)h_DrivingAnims, (void**)&o_DrivingAnims);
        else g_skip++; }
    {   g_theCamera = (char*)Sym(h, "TheCamera");
        g_csRunning = (uint8_t*)Sym(h, "_ZN12CCutsceneMgr10ms_runningE");
        g_csProcessing = (uint8_t*)Sym(h, "_ZN12CCutsceneMgr21ms_cutsceneProcessingE");
        g_menusInUse = (uint8_t*)Sym(h, "_ZN11CMenuSystem16num_menus_in_useE");
        g_garageMsg = (uint8_t*)Sym(h, "_ZN8CGarages15MessageIDStringE");
        g_bigMessage = (uint8_t*)Sym(h, "_ZN4CHud12m_BigMessageE");
        if (g_theCamera && g_csRunning && g_csProcessing && g_menusInUse && g_garageMsg && g_bigMessage)
            HookSlot("H17 popup statistik tidak mengganggu", 0x849608, 0x51C488, (void*)h_StatPopup, (void**)&o_StatPopup);
        else g_skip++; }
    {   const uint32_t old[4] = {0xD101C3FF, 0xFD000BEE, 0x6D01B3ED, 0x6D02ABEB};
        static const Word w[] = {{0x6571F4, 0xB000082A, 0xD000072A}, {0x6571F8, 0xBD4B5144, 0xBD4E9D44}};
        if (HookHead("H18 kontrol menyelam dibalik", 0x6569C4, old, (void*)h_SwimInput, (void**)&o_SwimInput) &&
            PatchBL("H18 kontrol menyelam dibalik: stik", 0x656A1C, 0x97EF2481, (void*)fp_SwimUpDown, (void**)&o_SwimUpDown))
            PatchWords("H18 kontrol menyelam dibalik: kecepatan", w, 2); }
    {   g_GetTaskSwim = (void* (*)(void*))Sym(h, "_ZNK16CPedIntelligence11GetTaskSwimEv");
        if (g_GetTaskSwim && g_FindPlayerPed) {
            HookSlot("H19 tombol sprint saat berenang (1)", 0x841220, 0x4BF290, (void*)h_IsTargetingPed, (void**)&o_IsTargetingPed);
            HookSlot("H19 tombol sprint saat berenang (2)", 0x8477E8, 0x4B8154, (void*)h_IsTargeting, (void**)&o_IsTargeting);
        } else g_skip += 2; }
    {   g_AddToCheat = (void (*)(char))Sym(h, "_ZN6CCheat16AddToCheatStringEc");
        g_VehicleCheat = (void (*)(int))Sym(h, "_ZN6CCheat12VehicleCheatEi");
        uint8_t* hashes = (uint8_t*)Sym(h, "_ZN6CCheat16m_aCheatHashKeysE");
        void** funcs = (void**)Sym(h, "_ZN6CCheat17m_aCheatFunctionsE");
        const uint32_t old[4] = {0xF81D0FF5, 0xA9014FF4, 0xA9027BFD, 0x910083FD};
        if (g_AddToCheat && g_VehicleCheat && hashes && funcs &&
            HookSlot("H20 cheat keyboard: matikan input lama", 0x848D18, 0x3C345C, (void*)h_DoCheats, (void**)&o_DoCheats) &&
            HookHead("H20 cheat keyboard", 0x31DCFC, old, (void*)h_KeyEvent, (void**)&o_KeyEvent)) {
            if (MakeWritable((uintptr_t)hashes, 444)) memcpy(hashes, kCheatHashes, 444);
            if (MakeWritable((uintptr_t)&funcs[67], 8)) funcs[67] = (void*)fp_Cheat67;
            LOGI("OK H20 tabel hash cheat");
            g_ok++;
        } else g_skip++; }
    {   g_didCinema = (uint8_t*)Sym(h, "bDidWeProcessAnyCinemaCam");
        g_CamBehind = (void (*)(void*))Sym(h, "_ZN7CCamera48SetCameraDirectlyBehindForFollowPed_CamOnAStringEv");
        g_CamRestore = (void (*)(void*))Sym(h, "_ZN7CCamera7RestoreEv");
        if (g_didCinema && g_CamBehind && g_CamRestore && g_theCamera && g_playersW && g_IsDoubleTapped && g_widgetsJ)
            HookSlot("H21 kamera sinematik ketuk dua kali", 0x846998, 0x4ED8B0, (void*)h_PlayerProcessCine, (void**)&o_PlayerProcessCine);
        else g_skip++; }
}

// ================================================================ Batch 33: fitur lanjutan dari JPatch (RusJJ)
// --- Y1 NoRadioCuts: lagu radio tidak dipotong (semua track dianggap tidak dihapus, seleksi acak lengkap)
static bool fp_IsRemovedTrack(int t) { (void)t; return false; }
// --- Y2 CarColsDat_FixWrongValue: baris carcols.dat dengan angka desimal tetap terbaca
static int (*o_CarColsScanf)(const char*, const char*, ...);
static int fp_CarColsScanf(const char* s, const char* fmt, int* a, int* b, int* c) {
    int r = o_CarColsScanf(s, fmt, a, b, c);
    if (r == 3) return 3;
    return o_CarColsScanf(s, "%d.%d %d", a, b, c);
}
// --- Y3 SmallerGrenadeCollision: granat, gas air mata, molotov, satchel memakai kolisi bola kecil
static uint8_t g_grenadeCol[0x40] __attribute__((aligned(16)));
static void (*o_TempColInit)(void);
static int (*o_LoadWeaponObject)(const char*);
static void (*g_ColAllocate)(void*, int, int, int, int, int, bool);
static void (*g_ColSphereSet)(void*, float, const float*, uint8_t, uint8_t, uint8_t);
static void (*g_SetColModel)(void*, void*, bool);
static void h_TempColInit(void) {
    o_TempColInit();
    float* f = (float*)g_grenadeCol;
    const float v[10] = {-0.18f, -0.18f, -0.18f, 0.18f, 0.18f, 0.18f, 0.0f, 0.0f, 0.0f, 0.18f};
    memcpy(f, v, sizeof v);              // kotak min/max, pusat & jari-jari bola batas
    g_grenadeCol[0x28] = 0;
    g_grenadeCol[0x29] &= 0xF8;
    *(void**)(g_grenadeCol + 0x30) = NULL;
    g_ColAllocate(g_grenadeCol, 1, 0, 0, 0, 0, false);
    char* cd = *(char**)(g_grenadeCol + 0x30);
    if (cd) g_ColSphereSet(*(void**)(cd + 8), f[9] * 0.75f, f + 6, 56, 0, 255);
}
static int h_LoadWeaponObject(const char* line) {
    int id = o_LoadWeaponObject(line);
    if ((id == 342 || id == 343 || id == 344 || id == 363) && *(void**)(g_grenadeCol + 0x30) && g_rtModelInfo[id])
        g_SetColModel(g_rtModelInfo[id], g_grenadeCol, false);
    return id;
}
// --- Y4 FixBlinkingDarkBushes: semak tidak berkedip gelap (warna cahaya & alpha shader diset)
static void (*o_ShaderSelect)(void**, bool);
static float* g_dirLightDay;
static void h_ShaderSelect(void** sh, bool b) {
    o_ShaderSelect(sh, b);
    void** prog = (void**)sh[0];
    if (!prog || (~*(uint32_t*)((char*)sh + 0xC) & 0x202)) return;
    float v[4] = {1.0f, 1.0f, 1.0f, g_GetMatParam(0x1200)[3]};
    void (*setU)(void*, int, const void*, int) = (void (*)(void*, int, const void*, int))(*(void***)prog)[2];
    setU(prog, 0, g_dirLightDay, 3);
    setU(prog, 9, v, 4);
}
// --- Y5 FixPoolBallCollision: bola biliar tidak saling menempel
static int (*o_ObjEntityCollision)(char*, char*, char*);
static uintptr_t g_poolCaller;
static int h_ObjEntityCollision(char* a, char* b, char* cp) {
    uintptr_t ra = (uintptr_t)__builtin_return_address(0) & ~(uintptr_t)1;
    int r = o_ObjEntityCollision(a, b, cp);
    if (r != 1) return r;
    if ((*(uint32_t*)(a + 0x64) & 0x82) != 0x80 || ((uint8_t)b[0x5A] & 7) != 4 || ra != g_poolCaller ||
        (*(uint32_t*)(b + 0x64) & 0x82) != 0x80) return 1;
    const float* va = (const float*)(a + 0x68);
    const float* vb = (const float*)(b + 0x68);
    const float* n = (const float*)(cp + 0x10);
    if (va[0] * n[0] + va[1] * n[1] + va[2] * n[2] < 0.0f) return 1;
    if ((va[0] - vb[0]) * n[0] + (va[1] - vb[1]) * n[1] + (va[2] - vb[2]) * n[2] < 0.0f) return 1;
    return 0;
}
// --- Y6 FourDragonsBravuraCoordFix: Bravura misi Four Dragons muncul di tempat yang benar
static void* (*o_CreateCarForScript)(int, float, float, float, bool);
static int (*g_GetVehicleRef)(void*);
static int g_bravuraRef;
static bool g_bravuraHeading;
static void* h_CreateCarForScript(int mi, float x, float y, float z, bool b) {
    if (mi == 401 && (int)x == 2014 && (int)y == 1035) {
        void* v = o_CreateCarForScript(401, FB(0x44FF0000), FB(0x447D63D7), FB(0x411D1FF3), b);
        if (v) g_bravuraRef = g_GetVehicleRef(v);
        return v;
    }
    return o_CreateCarForScript(mi, x, y, z, b);
}
static int (*o_Cmd300)(void*, int);
static int h_Cmd300(void* s, int cmd) {
    g_bravuraHeading = cmd == 0x175 && g_bravuraRef; // SET_CAR_HEADING
    int r = o_Cmd300(s, cmd);
    g_bravuraHeading = false;
    return r;
}
static void (*o_CollectParamsDr)(void*, int16_t);
static void h_CollectParamsDr(void* s, int16_t n) {
    o_CollectParamsDr(s, n);
    if (g_bravuraHeading && g_scriptParams[0] == g_bravuraRef) {
        ((float*)g_scriptParams)[1] = 180.0f;
        g_bravuraRef = 0;
    }
}
// --- Y7 FixRedMarkerUnplaceable: penanda merah bisa dipasang di peta (tidak tertutup area tombol)
static void (*o_PlaceRedMarker)(bool);
static void (*g_PointerCoords)(int, int*, int*, float*);
static int* g_lastDevice;
static char* g_rsGlobal;
static void h_PlaceRedMarker(bool place) {
    if (place) {
        int x = 0, y = 0;
        g_PointerCoords(*g_lastDevice, &x, &y, NULL);
        float w = (float)*(int*)(g_rsGlobal + 0x8), hgt = (float)*(int*)(g_rsGlobal + 0xC);
        if (hgt * 0.88f < (float)y && w + hgt * -0.87f < (float)x) return; // ketukan di pojok tombol
    }
    o_PlaceRedMarker(place);
}

static void InstallJPatchBatch11(void* h) {
    {   // Y1
        static const Word w[] = {
            {0x47CEF4, 0x511C452A, 0x14000033}, {0x47F688, 0x7100159F, 0x1400002C}, {0x47F850, 0x7100157F, 0x1400003B},
            {0x47FBEC, 0x7100153F, 0x1400002C}, {0x4805F8, 0x7100155F, 0x14000030}, {0x4807A4, 0x511C4510, 0x14000034},
        };
        const uint32_t old[4] = {0x51049808, 0x51080409, 0x71001D1F, 0x51083C0A};
        if (PatchJump("Y1 radio tidak dipotong: track", 0x47B0EC, old, (void*)fp_IsRemovedTrack))
            PatchWords("Y1 radio tidak dipotong", w, 6);
    }
    PatchBL("Y2 carcols.dat angka desimal", 0x557F5C, 0x97F3131D, (void*)fp_CarColsScanf, (void**)&o_CarColsScanf);
    {   // Y3
        g_ColAllocate = (void (*)(void*, int, int, int, int, int, bool))Sym(h, "_ZN9CColModel12AllocateDataEiiiiib");
        g_ColSphereSet = (void (*)(void*, float, const float*, uint8_t, uint8_t, uint8_t))Sym(h, "_ZN10CColSphere3SetEfRK7CVectorhhh");
        g_SetColModel = (void (*)(void*, void*, bool))Sym(h, "_ZN14CBaseModelInfo11SetColModelEP9CColModelb");
        const uint32_t oldA[4] = {0xD10283FF, 0x6D022BEB, 0x6D0323E9, 0xF90023FB};
        const uint32_t oldB[4] = {0xD10203FF, 0xA9064FF4, 0xA9077BFD, 0x9101C3FD};
        if (g_ColAllocate && g_ColSphereSet && g_SetColModel && g_rtModelInfo &&
            HookHead("Y3 kolisi granat kecil: model", 0x55C464, oldA, (void*)h_TempColInit, (void**)&o_TempColInit))
            HookHead("Y3 kolisi granat kecil", 0x554B80, oldB, (void*)h_LoadWeaponObject, (void**)&o_LoadWeaponObject);
        else g_skip++;
    }
    {   // Y4
        g_dirLightDay = (float*)Sym(h, "DirectionalLightColourFromDay");
        const uint32_t old[4] = {0xD10143FF, 0xF9000BF7, 0xA90257F6, 0xA9034FF4};
        if (g_dirLightDay && g_GetMatParam) HookHead("Y4 semak tidak berkedip gelap", 0x253578, old, (void*)h_ShaderSelect, (void**)&o_ShaderSelect);
        else g_skip++;
    }
    g_poolCaller = g_base + 0x4E3360;
    HookSlot("Y5 bola biliar tidak menempel", 0x830468, 0x4E9A48, (void*)h_ObjEntityCollision, (void**)&o_ObjEntityCollision);
    {   // Y6
        g_GetVehicleRef = (int (*)(void*))Sym(h, "_ZN6CPools13GetVehicleRefEP8CVehicle");
        const uint32_t old[4] = {0xD10243FF, 0xFD0023EA, 0x6D0523E9, 0xA90657F6};
        if (g_GetVehicleRef && g_scriptParams &&
            HookSlot("Y6 Bravura Four Dragons: posisi", 0x83ECE8, 0x3AFA70, (void*)h_CreateCarForScript, (void**)&o_CreateCarForScript) &&
            HookSlot("Y6 Bravura Four Dragons: parameter", 0x843250, 0x3F1FCC, (void*)h_CollectParamsDr, (void**)&o_CollectParamsDr))
            HookHead("Y6 Bravura Four Dragons: arah", 0x40D7C0, old, (void*)h_Cmd300, (void**)&o_Cmd300);
        else g_skip++;
    }
    {   // Y7
        g_PointerCoords = (void (*)(int, int*, int*, float*))Sym(h, "_Z25LIB_PointerGetCoordinatesiPiS_Pf");
        g_lastDevice = (int*)Sym(h, "lastDevice");
        g_rsGlobal = (char*)Sym(h, "RsGlobal");
        static const Word w[] = {{0x368D20, 0xB0001E89, 0xF0001E49}, {0x368D24, 0xBD414920, 0xBD48C920}, {0x368D54, 0x1E201863, 0x1E2D1863}};
        if (g_PointerCoords && g_lastDevice && g_rsGlobal &&
            PatchBL("Y7 penanda merah di peta", 0x369814, 0x97FFFC23, (void*)h_PlaceRedMarker, (void**)&o_PlaceRedMarker))
            PatchWords("Y7 penanda merah di peta: batas", w, 3);
        else g_skip++;
    }
}

// ================================================================ Batch 34: sisa fitur JPatch (RusJJ)
// --- Z1 FixStreamingDistScale: jarak streaming mengikuti FOV (70/FOV), tanpa pengali tetap
float fp_sds_scale = 1.0f;
uintptr_t fp_sds_ret;
void fp_sds_stub(void);
__asm__(
    ".text\n"
    ".hidden fp_sds_stub\n"
    ".globl fp_sds_stub\n"
    "fp_sds_stub:\n"
    "  adrp x8, fp_sds_scale\n"
    "  ldr s0, [x8, :lo12:fp_sds_scale]\n"
    "  adrp x16, fp_sds_ret\n"
    "  ldr x16, [x16, :lo12:fp_sds_ret]\n"
    "  br x16\n");
static void (*o_SetFOV)(float, bool);
// --- Y3 Fix1stPersonZoomFOV: di layar lebar SetFOV menambah 24,75 x (rasio - 4/3) derajat. Tambahan itu sekarang
// ikut mengecil saat di-zoom (bidik orang pertama), jadi zoom sniper & kamera sekuat aslinya.
static const float* g_zoomAspect;
static bool (*g_zoomIs1st)(void*);
static void* g_zoomCam;
static float ZoomFov(float fov, float aspect) { return fov - 24.75f * (aspect - 1.3333334f) * (1.0f - fov / 70.0f); }
static void h_SetFOV(float fov, bool b) {
    if (fov < 1.0f) fp_sds_scale = 70.0f;
    else if (fov > 170.0f) fp_sds_scale = FB(0x3ED2D2D3);
    else fp_sds_scale = 70.0f / fov;
    if (g_zoomAspect && g_zoomIs1st(g_zoomCam)) fov = ZoomFov(fov, *g_zoomAspect);
    o_SetFOV(fov, b);
}
// --- Z2 FixColorPicker: pemilih warna (kotak 8x8) membaca posisi sentuh dengan benar
static float (*o_ColorPickerValue)(char*);
static float* g_touchPos;
static float g_cpLast;
static float h_ColorPickerValue(char* w) {
    bool (*touched)(void*, void*) = (bool (*)(void*, void*))(*(void***)w)[20];
    if (!touched(w, NULL)) return 0.0f;
    const float* p = g_touchPos + (int64_t)*(int32_t*)(w + 0x84) * 2;
    float py = p[1], px = p[0];
    float top = *(float*)(w + 0x30) * 0.8f;
    if (py > top) return g_cpLast;
    float left = *(float*)(w + 0x2C) * 0.7f;
    if (px < left) return g_cpLast;
    float right = *(float*)(w + 0x34) * 0.7f;
    if (px > right) return g_cpLast;
    float bottom = *(float*)(w + 0x38) * 0.8f;
    if (py < bottom) return g_cpLast;
    int row = (int)((py - bottom) / (top - bottom) * 8.0f) * 8;
    g_cpLast = (float)(int)((px - left) / (right - left) * 8.0f + (float)row);
    return g_cpLast;
}
// --- Z6 ReturnShootBtnForVehicles: tombol tembak kembali untuk Firetruck, SWAT, Predator
static bool (*o_CarGunFired)(char*, bool, bool);
static bool h_CarGunFired(char* pad, bool a, bool b) {
    bool r = o_CarGunFired(pad, a, b);
    if (r || !a || b || *(uint16_t*)(pad + 0x110) || pad[0x118]) return r;
    char* v = (char*)g_FindPlayerVehicleB(-1, false);
    if (!v) return false;
    uint16_t m = *(uint16_t*)(v + 0x32);
    if (m != 407 && m != 601 && m != 430) return false;
    return g_IsTouched(11, NULL, 1);
}
// --- Z7 EquippedParaAttackAnimFix: animasi kena serang saat memegang parasut normal
static void (*o_DamageAnim)(char*, void*, bool);
static void h_DamageAnim(char* ev, void* ped, bool b) {
    if (*(int*)(ev + 0x24) == 46) { // parasut
        *(int*)(ev + 0x24) = 0;
        o_DamageAnim(ev, ped, b);
        *(int*)(ev + 0x24) = 46;
        return;
    }
    o_DamageAnim(ev, ped, b);
}
// --- Z8 SP_FixRiotHelicopterPanic: heli polisi saat kerusuhan tidak membuat panik anggota geng CJ saat misi
static void* (*o_EventGroupAdd)(char*, void*, bool);
static bool (*g_InPlayersGroup)(void*);
static void* fp_EventGroupAdd(char* g, void* ev, bool b) {
    void* ped = *(void**)(g + 8);
    if (ped && g_IsOnMission() && g_InPlayersGroup(ped)) return NULL;
    return o_EventGroupAdd(g, ev, b);
}

static void InstallJPatchBatch12(void* h) {
    {   // Z1
        fp_sds_ret = g_base + 0x4BBB50;
        const uint32_t old[4] = {0x90001C88, 0xF943A108, 0xD00013E9, 0xBD418121};
        static const Word w[] = {{0x4BBB68, 0x1E220821, 0xD503201F}, {0x4BBB70, 0x1E220802, 0x1E204002}};
        if (HookSlot("Z1 jarak streaming ikut FOV: FOV", 0x846898, 0x6C9C88, (void*)h_SetFOV, (void**)&o_SetFOV) &&
            PatchJump("Z1 jarak streaming ikut FOV", 0x4BBB38, old, (void*)fp_sds_stub))
            PatchWords("Z1 jarak streaming ikut FOV: pengali", w, 2);
    }
    g_touchPos = (float*)Sym(h, "_ZN15CTouchInterface14m_vecCachedPosE");
    if (g_touchPos) HookSlot("Z2 pemilih warna", 0x829BE0, 0x380698, (void*)h_ColorPickerValue, (void**)&o_ColorPickerValue);
    else g_skip++;
    {   // Z3 FixAdjustableSizeLowering: ukuran minimum HUD yang bisa diatur
        static const Word w[] = {{0x33D6E8, 0xBD414500, 0x1E229000}, {0x340B7C, 0xBD414540, 0x1E229000}, {0x33F968, 0xBD414540, 0x1E229000}};
        PatchWords("Z3 HUD bisa diperkecil lagi", w, 3);
    }
    {   // Z4 Re3_ExtOffscreenDespRange: mobil & ped di luar layar tidak cepat dihapus
        static const Word w[] = {{0x3B06E0, 0x97F9D21C, 0x14000012}, {0x5CDAF8, 0x97FFFD23, 0x1400003B}};
        PatchWords("Z4 jarak hapus di luar layar", w, 2);
    }
    {   // Z5 FixVehicleDetachmentAtRot: kendaraan yang ditempelkan tidak lepas saat berputar
        static const Word w[] = {{0x4EA3B8, 0x7100091F, 0x14000086}};
        PatchWords("Z5 kendaraan tempelan tidak lepas", w, 1);
    }
    {   // Z6
        static const Word w[] = {{0x7083EC, 0x2A1F03E1, 0x52800021}};
        if (g_FindPlayerVehicleB && g_IsTouched &&
            HookSlot("Z6 tombol tembak kendaraan", 0x849750, 0x4DC234, (void*)h_CarGunFired, (void**)&o_CarGunFired))
            PatchWords("Z6 tombol tembak kendaraan: senapan tetap", w, 1);
        else g_skip++;
    }
    HookSlot("Z7 animasi kena serang saat memegang parasut", 0x847D30, 0x4459C4, (void*)h_DamageAnim, (void**)&o_DamageAnim);
    g_InPlayersGroup = (bool (*)(void*))Sym(h, "_ZN10CPedGroups16IsInPlayersGroupEPK4CPed");
    if (g_InPlayersGroup && g_IsOnMission)
        PatchBL("Z8 heli kerusuhan tidak membuat panik geng", 0x69D190, 0x97EDF154, (void*)fp_EventGroupAdd, (void**)&o_EventGroupAdd);
    else g_skip++;
}

// ================================================================ Batch 35: fitur visual & gameplay dari JPatch (RusJJ)
// --- B1 HeliRotorBlur: baling-baling heli diam/berputar bergantian mengikuti kecepatan rotor (mobile selalu
// memakai baling-baling diam penuh, yang berputar alpha 0). Empat panggilan SetComponentAtomicAlpha di CHeli::Render
// diganti; alpha dihitung dari kecepatan rotor (heli+0xA68) / 0.2205 seperti JPatch.
static void (*o_AtomicAlpha)(void*, int);
int fp_RotorAlpha(void* atomic, uint8_t* heli, int moving);
int fp_RotorAlpha(void* atomic, uint8_t* heli, int moving) {
    float r = *(float*)(heli + 0xA68) / FB(0x3E61C68F);
    int a = 0;
    if (!(r < FB(0x3E99999A))) { a = (int)(r / FB(0x3F35C28F) * 255.0f); if (a < 0) a = 0; if (a > 255) a = 255; }
    o_AtomicAlpha(atomic, moving ? a : 255 - a);
    return 0;
}
void fp_rb_static(void);
void fp_rb_moving(void);
__asm__(
    ".text\n"
    ".p2align 2\n"
    ".hidden fp_rb_static\n"
    ".globl fp_rb_static\n"
    "fp_rb_static:\n"
    "  mov x1, x19\n"
    "  mov w2, #0\n"
    "  b fp_RotorAlpha\n"
    ".p2align 2\n"
    ".hidden fp_rb_moving\n"
    ".globl fp_rb_moving\n"
    "fp_rb_moving:\n"
    "  mov x1, x19\n"
    "  mov w2, #1\n"
    "  b fp_RotorAlpha\n");

// --- B2 FixBreakableGibsNightColours: serpihan objek pecah memakai warna siang di malam hari (terlihat terang).
// Warna material serpihan dikali sementara dengan rasio malam/siang (vertex prelit) atau rasio cahaya objek,
// diatur m_fDNBalanceParam, lalu dikembalikan setelah BreakObject_c::Init.
static bool (*o_BreakInit)(void*, void*, void*, float, int);
static int32_t* g_breakPlug;
static int32_t* g_extraVertOff;
static float* g_dnBalance;
static float (*g_LightFromCol)(void*, bool);
static float *g_ambObj, *g_dirLight, *g_brightAdd, *g_ambient;
static bool h_BreakInit(void* self, void* obj, void* vel, float f, int n0) {
    uint8_t* atomic = *(uint8_t**)((uint8_t*)obj + 0x20);
    if (!atomic || atomic[0] != 1) return o_BreakInit(self, obj, vel, f, n0);
    uint8_t* geom = *(uint8_t**)(atomic + 0x30);
    if (!geom || !(*g_dnBalance > 0.0f)) return o_BreakInit(self, obj, vel, f, n0);
    uint8_t* bp = *(uint8_t**)(geom + *g_breakPlug);
    if (!bp) return o_BreakInit(self, obj, vel, f, n0);
    float* cols = *(float**)(bp + 0x58);
    uint16_t n = *(uint16_t*)(bp + 0x38);
    if (!cols || n > 0x40) return o_BreakInit(self, obj, vel, f, n0);
    float a[3] = {0, 0, 0}, b[3] = {0, 0, 0}, k[3] = {1, 1, 1};
    if (*(void**)(geom + 0x40)) {
        uint8_t** ext = (uint8_t**)(geom + *g_extraVertOff);
        uint8_t *night = ext[0], *day = ext[1];
        if (!night || !day) return o_BreakInit(self, obj, vel, f, n0);
        int nv = *(int*)(geom + 0x1C);
        if (nv <= 0) goto apply;
        for (int i = 0; i < nv; i++) for (int c = 0; c < 3; c++) { a[c] += night[i * 4 + c]; b[c] += day[i * 4 + c]; }
    } else {
        uint16_t nv = *(uint16_t*)bp;
        uint8_t* vc = *(uint8_t**)(bp + 0x18);
        if (vc) for (int i = 0; i < nv; i++) for (int c = 0; c < 3; c++) b[c] += vc[i * 4 + c];
        float l = g_LightFromCol(obj, true) * FB(0x3F733333) + FB(0x3D4CCCCD);
        for (int c = 0; c < 3; c++) {
            float v = l * g_ambObj[c] + g_brightAdd[c] + l * g_dirLight[c] * 0.5f - g_ambient[c];
            a[c] = (float)nv * 255.0f * fmaxf(v, 0.0f);
        }
    }
    for (int c = 0; c < 3; c++) if (b[c] > 0.0f) k[c] = (a[c] / b[c] - 1.0f) * *g_dnBalance + 1.0f;
apply:;
    float save[64 * 3];
    int cnt = n * 3;
    memcpy(save, cols, cnt * sizeof(float));
    for (int i = 0; i < cnt; i++) cols[i] *= k[i % 3];
    bool r = o_BreakInit(self, obj, vel, f, n0);
    memcpy(cols, save, cnt * sizeof(float));
    return r;
}

// --- B3 FixBurglaryHouseMarkers: penanda rumah misi pencurian yang salah nama ("VGHSS1 ", "LAHSS1") tidak pernah
// tersambung ke interiornya, jadi tidak muncul. Saat rumah diaktifkan / pintu dibuat, pintu yang belum tersambung
// disambung memakai nama yang benar ("VGHSS1", "LAHSS6"), lalu nama asli dikembalikan.
typedef struct { uint8_t* objs; int8_t* flags; int size; } FpPool;
static FpPool** g_eePool;
static void (*g_LinkEE)(void*);
static int (*g_GetEEIndex)(const char*, uint16_t, uint16_t);
static void (*o_EnableBurglary)(bool);
static int (*o_AddEntryExit)(float, float, float, float, float, float, float, float, float, float, float,
                             int, int, int, int, int, int, const char*);
static void BurgLink(uint8_t* e) {
    if (e[0x32]) return;
    const char* rep;
    if (!strncasecmp((char*)e, "VGHSS1 ", 8)) rep = "VGHSS1";
    else if (!strncasecmp((char*)e, "LAHSS1", 8)) rep = "LAHSS6";
    else return;
    if (g_GetEEIndex((char*)e, 0, 4) >= 0) return;
    char save[8];
    memcpy(save, e, 8);
    strncpy((char*)e, rep, 8);
    g_LinkEE(e);
    memcpy(e, save, 8);
}
static void h_EnableBurglary(bool en) {
    o_EnableBurglary(en);
    if (!en) return;
    FpPool* p = *g_eePool;
    if (!p) return;
    for (int i = 0; i < p->size; i++) {
        if (p->flags[i] < 0 || !p->objs) continue;
        uint8_t* e = p->objs + i * 0x40;
        if (*(void**)(e + 0x38) || (*(uint16_t*)(e + 0x30) & 0x5004) != 0x5004) continue;
        g_LinkEE(e);
        if (!*(void**)(e + 0x38)) BurgLink(e);
    }
}
static int h_AddEntryExit(float a, float b, float c, float d, float e2, float f, float g, float h2, float i2, float j, float k,
                          int n0, int flags, int n2, int n3, int n4, int n5, const char* name) {
    int idx = o_AddEntryExit(a, b, c, d, e2, f, g, h2, i2, j, k, n0, flags, n2, n3, n4, n5, name);
    if ((flags & 0x1004) != 0x1004 || !name || idx < 0) return idx;
    FpPool* p = *g_eePool;
    if (!p || idx >= p->size || p->flags[idx] < 0 || !p->objs) return idx;
    uint8_t* e = p->objs + idx * 0x40;
    if (*(void**)(e + 0x38) || (*(uint16_t*)(e + 0x30) & 0x5004) != 0x5004) return idx;
    if (!strncasecmp((char*)e, name, 8)) BurgLink(e);
    return idx;
}

// --- B4 ParticlesJumpOffGround: partikel (percikan, serpihan, selongsong) memantul dari tanah. Di mobile syarat
// pantulnya tidak pernah terpenuhi (z tabrakan dibandingkan dua arah), jadi partikel tembus tanah.
// FxInfoGroundCollide_c::GetValue ditulis ulang seperti JPatch: garis vertikal sepanjang langkah frame ini.
static bool (*g_ProcVertLine)(const float*, float, void*, void**, bool, bool, bool, bool, bool, bool, void*);
static void (*g_FxGetVal)(void*, float*, float);
static float (*g_V3dLen)(const float*);
static float* g_fxTimeStep;
static uint8_t g_gcPoint[0x40];
static void* g_gcEnt;
static void (*o_GroundGetValue)(void*, float, float, float, float, uint8_t, void*);
static void h_GroundGetValue(void* self, float cur, float mult, float dt, float len, uint8_t uc, void* data) {
    (void)uc;
    float* d = (float*)data;   // pos[3], vel[3]
    float p[3] = {d[0], d[1], d[2]};
    float ts = *g_fxTimeStep * FB(0x3FD55555);
    float z = p[2] + ts * d[5] * FB(0x3CA3D70A);
    g_gcEnt = NULL;
    if (!g_ProcVertLine(p, z, g_gcPoint, &g_gcEnt, true, false, false, false, false, false, NULL)) return;
    float cz = *(float*)(g_gcPoint + 8);
    if (p[2] < cz) return;
    float out[8] = {0};
    g_FxGetVal((uint8_t*)self + 0x10, out, ((uint8_t*)self)[0xA] == 0 ? cur / len : mult);
    const float* nr = (const float*)(g_gcPoint + 0x10);
    float vx = d[3], vy = d[4], vz = d[5] * FB(0x3F666666);
    float dd = vx * nr[0] + vy * nr[1] + vz * nr[2];
    dd += dd;
    float v[3] = {vx - nr[0] * dd, vy - nr[1] * dd, vz - nr[2] * dd};
    float r[3];
    for (int c = 0; c < 3; c++) r[c] = (float)(rand() % 10000) / 10000.0f - 0.5f;
    float q = r[0] * r[0] + r[1] * r[1] + r[2] * r[2];
    if (q > 0.0f) { float inv = 1.0f / sqrtf(q); r[0] *= inv; r[1] *= inv; r[2] *= inv; } else r[0] = 1.0f;
    float spread = out[2] * dt * 5.0f;
    int il = (int)g_V3dLen(v);
    float w[3] = {r[0] * spread + v[0], r[1] * spread + v[1], r[2] * spread + v[2]};
    q = w[0] * w[0] + w[1] * w[1] + w[2] * w[2];
    if (q > 0.0f) { float inv = 1.0f / sqrtf(q); w[0] *= inv; w[1] *= inv; w[2] *= inv; } else w[0] = 1.0f;
    float sp = out[1] * (float)il;
    d[3] = w[0] * sp; d[4] = w[1] * sp; d[5] = w[2] * sp;
    d[2] = cz;
    float lim = ts * FB(0x3E99999A);
    if (d[3] < lim && d[3] > -lim) d[3] = 0.0f;
    if (d[4] < lim && d[4] > -lim) d[4] = 0.0f;
}


// --- B5 SaveCameraPhotos: foto dari kamera di game disimpan sebagai JPEG ke galeri (Pictures/GTA San Andreas,
// cadangan Android/media/<paket>/Photos). Sama seperti JPatch: saat CWeapon::ms_bTakePhoto menyala, layar dibaca
// sesudah CPostEffects::MobileRender (tanpa kilatan foto), lalu di thread lain dibalik, dikompres dengan
// JPegCompressScreen milik game (RsGrabScreen di thread itu mengembalikan gambar tadi), lalu ditulis ke file.
static uint8_t* g_takePhoto;
static bool g_photoBusy;
static void (*o_MobileRender)(void);
static void* (*o_GrabScreen)(void*);
static void (*g_FlushAltRT)(void);
static int (*g_ScrW)(void), (*g_ScrH)(void);
static void** g_rtSelected;
static void* (*g_ImgCreate)(int, int, int);
static void* (*g_ImgAlloc)(void*);
static void (*g_ImgDestroy)(void*);
static void (*g_ReadPixels)(int, int, int, int, unsigned, unsigned, void*);
static void (*g_JpegCompress)(void*, void*);
static __thread void* t_grabImg;
static void* h_GrabScreen(void* cam) {
    void* i = t_grabImg;
    if (i) { t_grabImg = NULL; return i; }
    return o_GrabScreen(cam);
}
typedef struct {
    uint8_t* next; size_t free;
    void (*init)(void*); int (*empty)(void*); void (*term)(void*);
    uint8_t* buf; size_t cap, len;
} FpJDest;
static FpJDest* JDest(void* ci) { return *(FpJDest**)((uint8_t*)ci + 0x28); }
static void JInit(void* ci) {
    FpJDest* d = JDest(ci);
    d->cap = 1 << 20; d->buf = (uint8_t*)malloc(d->cap); d->len = 0;
    d->next = d->buf; d->free = d->buf ? d->cap : 0;
}
static int JEmpty(void* ci) {
    FpJDest* d = JDest(ci);
    uint8_t* nb = (uint8_t*)realloc(d->buf, d->cap * 2);
    if (!nb) { d->next = d->buf; d->free = d->cap; d->len = 0; return 1; }  // buang, hasil jadi kosong
    d->len = d->cap; d->buf = nb; d->cap *= 2;
    d->next = nb + d->len; d->free = d->cap - d->len;
    return 1;
}
static void JTerm(void* ci) { FpJDest* d = JDest(ci); d->len = d->cap - d->free; }
static bool SavePhoto(const char* dir, const char* name, const uint8_t* p, size_t n, char* out, size_t on) {
    char tmp[400];
    snprintf(tmp, sizeof tmp, "%s", dir);
    for (char* s = tmp + 1; *s; s++) if (*s == '/') { *s = 0; mkdir(tmp, 0777); *s = '/'; }
    mkdir(tmp, 0777);
    snprintf(out, on, "%s/%s", dir, name);
    FILE* f = fopen(out, "wb");
    if (!f) return false;
    bool ok = fwrite(p, 1, n, f) == n;
    if (fclose(f) != 0) ok = false;
    if (!ok) unlink(out);
    return ok;
}
static void* PhotoThread(void* arg) {
    uint8_t* img = (uint8_t*)arg;
    int h = *(int*)(img + 8), st = *(int*)(img + 0x10);
    uint8_t* px = *(uint8_t**)(img + 0x18);
    uint8_t* row = (uint8_t*)malloc(st);
    if (row) {
        for (int y = 0; y < h / 2; y++) {
            uint8_t *a = px + (size_t)y * st, *b = px + (size_t)(h - 1 - y) * st;
            memcpy(row, a, st); memcpy(a, b, st); memcpy(b, row, st);
        }
        free(row);
    }
    FpJDest d = {0};
    d.init = JInit; d.empty = JEmpty; d.term = JTerm;
    t_grabImg = img;
    g_JpegCompress(NULL, &d);   // gambar dihapus sendiri oleh JPegCompressScreen
    t_grabImg = NULL;
    if (d.buf && d.len) {
        char name[64], path[480], pkg[128] = {0}, alt[300];
        time_t now = time(NULL);
        struct tm tm;
        localtime_r(&now, &tm);
        strftime(name, sizeof name, "GTASA_%Y%m%d_%H%M%S.jpg", &tm);
        int user = (int)(getuid() / 100000);
        char pics[200];
        snprintf(pics, sizeof pics, "/storage/emulated/%d/Pictures/GTA San Andreas", user);
        if (SavePhoto(pics, name, d.buf, d.len, path, sizeof path)) LOGI("B5 foto disimpan: %s", path);
        else {
            FILE* f = fopen("/proc/self/cmdline", "r");
            if (f) { fread(pkg, 1, sizeof pkg - 1, f); fclose(f); }
            char* c = strchr(pkg, ':');
            if (c) *c = 0;
            snprintf(alt, sizeof alt, "/storage/emulated/%d/Android/media/%s/Photos", user, pkg);
            if (SavePhoto(alt, name, d.buf, d.len, path, sizeof path)) LOGI("B5 foto disimpan: %s", path);
            else LOGW("B5 foto gagal disimpan (errno %d)", errno);
        }
    } else LOGW("B5 foto gagal dikompres");
    free(d.buf);
    return NULL;
}
static void h_MobileRender(void) {
    if (!*g_takePhoto || g_photoBusy) { g_photoBusy = *g_takePhoto != 0; o_MobileRender(); return; }
    g_photoBusy = true;
    *g_takePhoto = 0;
    o_MobileRender();
    *g_takePhoto = 1;
    g_FlushAltRT();
    int w = g_ScrW(), h = g_ScrH();
    if (g_rtSelected && *g_rtSelected) {
        uint8_t* rt = *(uint8_t**)*g_rtSelected;
        if (rt) { w = *(int*)(rt + 8); h = *(int*)(rt + 0xC); }
    }
    if ((unsigned)(w - 1) >= 8192u || (unsigned)(h - 1) >= 8192u) return;
    uint8_t* img = (uint8_t*)g_ImgCreate(w, h, 32);
    if (!img) return;
    g_ImgAlloc(img);
    void* px = *(void**)(img + 0x18);
    if (!px || *(int*)(img + 0x10) != w * 4) { g_ImgDestroy(img); return; }
    g_ReadPixels(0, 0, w, h, 0x1908 /*GL_RGBA*/, 0x1401 /*GL_UNSIGNED_BYTE*/, px);
    pthread_t t;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&t, &at, PhotoThread, img) != 0) { g_ImgDestroy(img); LOGW("B5 thread foto gagal dibuat"); }
    pthread_attr_destroy(&at);
}

static void InstallJPatchBatch13(void* h) {
    {   // B1
        bool ok = PatchBL("B1 blur baling-baling heli (diam 1)", 0x6954E8, 0x97EE44AE, (void*)fp_rb_static, (void**)&o_AtomicAlpha);
        void* t;
        ok = ok && PatchBL("B1 blur baling-baling heli (diam 2)", 0x695514, 0x97EE44A3, (void*)fp_rb_static, &t);
        ok = ok && PatchBL("B1 blur baling-baling heli (putar 1)", 0x695540, 0x97EE4498, (void*)fp_rb_moving, &t);
        ok = ok && PatchBL("B1 blur baling-baling heli (putar 2)", 0x69556C, 0x97EE448D, (void*)fp_rb_moving, &t);
        if (!ok) LOGW("B1 tidak lengkap: sebagian baling-baling memakai cara lama");
    }
    {   // B2
        g_breakPlug = (int32_t*)Sym(h, "g_BreakablePlugin");
        g_extraVertOff = (int32_t*)Sym(h, "_ZN25CCustomBuildingDNPipeline30ms_extraVertColourPluginOffsetE");
        g_dnBalance = (float*)Sym(h, "_ZN25CCustomBuildingDNPipeline17m_fDNBalanceParamE");
        g_LightFromCol = (float (*)(void*, bool))Sym(h, "_ZNK9CPhysical18GetLightingFromColEb");
        g_ambObj = (float*)Sym(h, "AmbientLightColourForFrame_PedsCarsAndObjects");
        g_dirLight = (float*)Sym(h, "DirectionalLightColourForFrame");
        g_brightAdd = (float*)Sym(h, "_ZN10CTimeCycle29m_BrightnessAddedToAmbientRedE");
        g_ambient = (float*)Sym(h, "AmbientLightColourForFrame");
        const uint32_t old[4] = {0xD102C3FF, 0xFD0033E8, 0xF90037F9, 0xA9075FF8};
        if (g_breakPlug && g_extraVertOff && g_dnBalance && g_LightFromCol && g_ambObj && g_dirLight && g_brightAdd && g_ambient)
            HookHead("B2 warna serpihan objek pecah di malam hari", 0x53A438, old, (void*)h_BreakInit, (void**)&o_BreakInit);
        else g_skip++;
    }
    {   // B3
        g_eePool = (FpPool**)Sym(h, "_ZN17CEntryExitManager17mp_poolEntryExitsE");
        g_LinkEE = (void (*)(void*))Sym(h, "_ZN17CEntryExitManager13LinkEntryExitEP10CEntryExit");
        g_GetEEIndex = (int (*)(const char*, uint16_t, uint16_t))Sym(h, "_ZN17CEntryExitManager17GetEntryExitIndexEPKctt");
        if (g_eePool && g_LinkEE && g_GetEEIndex &&
            HookSlot("B3 penanda rumah pencurian: aktifkan", 0x8452D0, 0x3CA1B4, (void*)h_EnableBurglary, (void**)&o_EnableBurglary))
            HookSlot("B3 penanda rumah pencurian: pintu baru", 0x841BB0, 0x3CB650, (void*)h_AddEntryExit, (void**)&o_AddEntryExit);
        else g_skip++;
    }
    {   // B4
        g_ProcVertLine = (bool (*)(const float*, float, void*, void**, bool, bool, bool, bool, bool, bool, void*))
            Sym(h, "_ZN6CWorld19ProcessVerticalLineERK7CVectorfR9CColPointRP7CEntitybbbbbbP15CStoredCollPoly");
        g_FxGetVal = (void (*)(void*, float*, float))Sym(h, "_ZN16FxInterpInfo32_c6GetValEPff");
        g_V3dLen = (float (*)(const float*))Sym(h, "_Z11RwV3dLengthPK5RwV3d");
        g_fxTimeStep = (float*)Sym(h, "_ZN6CTimer12ms_fTimeStepE");
        if (g_ProcVertLine && g_FxGetVal && g_V3dLen && g_fxTimeStep)
            HookSlot("B4 partikel memantul dari tanah", 0x82C6C0, 0x43B5AC, (void*)h_GroundGetValue, (void**)&o_GroundGetValue);
        else g_skip++;
    }
    {   // B5
        g_takePhoto = (uint8_t*)Sym(h, "_ZN7CWeapon13ms_bTakePhotoE");
        g_FlushAltRT = (void (*)(void))Sym(h, "_Z24emu_FlushAltRenderTargetv");
        g_ScrW = (int (*)(void))Sym(h, "_Z17OS_ScreenGetWidthv");
        g_ScrH = (int (*)(void))Sym(h, "_Z18OS_ScreenGetHeightv");
        g_rtSelected = (void**)Sym(h, "_ZN14RQRenderTarget8selectedE");
        g_ImgCreate = (void* (*)(int, int, int))Sym(h, "_Z13RwImageCreateiii");
        g_ImgAlloc = (void* (*)(void*))Sym(h, "_Z21RwImageAllocatePixelsP7RwImage");
        g_ImgDestroy = (void (*)(void*))Sym(h, "_Z14RwImageDestroyP7RwImage");
        g_ReadPixels = (void (*)(int, int, int, int, unsigned, unsigned, void*))Sym(h, "_Z16emu_glReadPixelsiiiijjPv");
        g_JpegCompress = (void (*)(void*, void*))Sym(h, "_Z18JPegCompressScreenP8RwCameraR20jpeg_destination_mgr");
        if (g_takePhoto && g_FlushAltRT && g_ScrW && g_ScrH && g_ImgCreate && g_ImgAlloc && g_ImgDestroy && g_ReadPixels && g_JpegCompress &&
            HookSlot("B5 simpan foto kamera: gambar", 0x847968, 0x5D55C8, (void*)h_GrabScreen, (void**)&o_GrabScreen))
            HookSlot("B5 simpan foto kamera", 0x842CF0, 0x6DA2B8, (void*)h_MobileRender, (void**)&o_MobileRender);
        else g_skip++;
    }
}

// ================================================================ Batch 36: audio dari JPatch (RusJJ)
// --- U1 AudioReverb: gema lingkungan (terowongan, interior, dll.) lewat OpenAL EFX EAX reverb, preset diambil
// dari CAEAudioEnvironment::GetReverbEnvironmentAndDepth tiap frame; tiap suara yang diputar disambung ke slot efek.
typedef struct { float dens, diff, gainhf, decay, hfratio, reflg, refld, lateg, lated, echot, echod, modt, modd; int hflimit; } FpReverb;
static const FpReverb g_reverbs[23] = {
    {1, 1, 0.8913f, 1.49f, 0.83f, 0.05f, 0.007f, 1.2589f, 0.011f, 0.25f, 0, 0.25f, 0, 1},
    {0.1715f, 1, 0.001f, 0.17f, 0.1f, 0.25f, 0.001f, 1.2691f, 0.002f, 0.25f, 0, 0.25f, 0, 1},
    {0.4287f, 1, 0.5929f, 0.4f, 0.83f, 0.1503f, 0.002f, 1.0629f, 0.003f, 0.25f, 0, 0.25f, 0, 1},
    {0.1715f, 1, 0.2512f, 1.49f, 0.54f, 0.6531f, 0.007f, 3.2734f, 0.011f, 0.25f, 0, 0.25f, 0, 1},
    {0.9766f, 1, 0.001f, 0.5f, 0.1f, 0.2051f, 0.003f, 0.2805f, 0.004f, 0.25f, 0, 0.25f, 0, 1},
    {1, 1, 0.7079f, 2.31f, 0.64f, 0.4411f, 0.012f, 1.1003f, 0.017f, 0.25f, 0, 0.25f, 0, 1},
    {1, 1, 0.5781f, 4.32f, 0.59f, 0.4032f, 0.02f, 0.717f, 0.03f, 0.25f, 0, 0.25f, 0, 1},
    {1, 1, 0.5623f, 3.92f, 0.7f, 0.2427f, 0.02f, 0.9977f, 0.029f, 0.25f, 0, 0.25f, 0, 1},
    {1, 1, 1, 2.91f, 1.3f, 0.5f, 0.015f, 0.7063f, 0.022f, 0.25f, 0, 0.25f, 0, 0},
    {1, 1, 0.4477f, 7.24f, 0.33f, 0.2612f, 0.02f, 1.0186f, 0.03f, 0.25f, 0, 0.25f, 0, 1},
    {1, 1, 0.3162f, 10.05f, 0.23f, 0.5f, 0.02f, 1.256f, 0.03f, 0.25f, 0, 0.25f, 0, 1},
    {0.4287f, 1, 0.01f, 0.3f, 0.1f, 0.1215f, 0.002f, 0.1531f, 0.03f, 0.25f, 0, 0.25f, 0, 1},
    {0.3645f, 1, 0.7079f, 1.49f, 0.59f, 0.2458f, 0.007f, 1.6615f, 0.011f, 0.25f, 0, 0.25f, 0, 1},
    {1, 1, 0.7612f, 2.7f, 0.79f, 0.2472f, 0.013f, 1.5758f, 0.02f, 0.25f, 0, 0.25f, 0, 1},
    {1, 0.3f, 0.7328f, 1.49f, 0.86f, 0.25f, 0.007f, 0.9954f, 0.011f, 0.125f, 0.95f, 0.25f, 0, 1},
    {1, 0.3f, 0.0224f, 1.49f, 0.54f, 0.0525f, 0.162f, 0.7682f, 0.088f, 0.125f, 1, 0.25f, 0, 1},
    {1, 0.5f, 0.3981f, 1.49f, 0.67f, 0.073f, 0.007f, 0.1427f, 0.011f, 0.25f, 0, 0.25f, 0, 1},
    {1, 0.27f, 0.0562f, 1.49f, 0.21f, 0.0407f, 0.3f, 0.1919f, 0.1f, 0.25f, 1, 0.25f, 0, 0},
    {1, 1, 0.3162f, 1.49f, 0.83f, 0, 0.061f, 1.7783f, 0.025f, 0.125f, 0.7f, 0.25f, 0, 1},
    {1, 0.21f, 0.1f, 1.49f, 0.5f, 0.0585f, 0.179f, 0.1089f, 0.1f, 0.25f, 1, 0.25f, 0, 1},
    {1, 1, 1, 1.65f, 1.5f, 0.2082f, 0.008f, 0.2652f, 0.012f, 0.25f, 0, 0.25f, 0, 0},
    {0.3071f, 0.8f, 0.3162f, 2.81f, 0.14f, 1.6387f, 0.014f, 3.2471f, 0.021f, 0.25f, 0, 0.25f, 0, 1},
    {0.3645f, 1, 0.01f, 1.49f, 0.1f, 0.5963f, 0.007f, 7.0795f, 0.011f, 0.25f, 0, 1.18f, 0.348f, 1},
};
static void (*g_GetReverb)(int8_t*, int*);
static void* (*g_alcCurCtx)(void);
static void* (*g_alcCtxDev)(void*);
static void (*g_alcGetInt)(void*, int, int, int*);
static int (*g_alGetError)(void);
static void (*g_alGenEffects)(int, unsigned*);
static void (*g_alEffecti)(unsigned, int, int);
static void (*g_alEffectf)(unsigned, int, float);
static void (*g_alGenSlots)(int, unsigned*);
static void (*g_alSlotI)(unsigned, int, int);
static void (*g_alSource3i)(unsigned, int, int, int, int);
static void (*o_AudioService)(void*);
static void (*o_PlaySound)(void*, int16_t, uint16_t, uint16_t, uint16_t, int16_t, int16_t, float);
static int g_rvState;            // 0 belum, -1 gagal, 1 siap
static unsigned g_rvSlot, g_rvEffect;
static int8_t g_rvLastEnv = -1;
static int g_rvLastDepth = 1;
static bool ReverbInit(void) {
    if (g_rvState) return g_rvState > 0;
    void* ctx = g_alcCurCtx();
    if (!ctx) return false;
    g_rvState = -1;
    int sends = 0, hz = 0;
    g_alcGetInt(g_alcCtxDev(ctx), 0x1007 /*ALC_FREQUENCY*/, 1, &hz);
    LOGI("AU1 keluaran suara: %d Hz", hz);
    g_alcGetInt(g_alcCtxDev(ctx), 0x20003 /*ALC_MAX_AUXILIARY_SENDS*/, 1, &sends);
    if (sends < 1) { LOGW("U1 gema: OpenAL tanpa auxiliary send, dimatikan"); return false; }
    g_alGetError();
    g_alGenSlots(1, &g_rvSlot);
    g_alGenEffects(1, &g_rvEffect);
    g_alEffecti(g_rvEffect, 0x8001 /*AL_EFFECT_TYPE*/, 0x8000 /*AL_EFFECT_EAXREVERB*/);
    if (g_alGetError() != 0) { LOGW("U1 gema: efek EAX reverb tidak didukung, dimatikan"); return false; }
    g_rvState = 1;
    LOGI("U1 gema: efek siap");
    return true;
}
static void h_AudioService(void* self) {
    o_AudioService(self);
    if (!ReverbInit()) return;
    int8_t env = 0; int depth = 0;
    g_GetReverb(&env, &depth);
    if (env == g_rvLastEnv && depth == g_rvLastDepth) return;
    g_rvLastEnv = env; g_rvLastDepth = depth;
    if (depth <= -100) { g_alSlotI(g_rvSlot, 1 /*AL_EFFECTSLOT_EFFECT*/, 0); return; }
    const FpReverb* r = &g_reverbs[(uint8_t)env < 23 ? (uint8_t)env : 2];
    unsigned e = g_rvEffect;
    float g = 2.0f * powf(10.0f, (float)depth / 20.0f);
    g_alEffectf(e, 1, r->dens);
    g_alEffectf(e, 2, r->diff);
    g_alEffectf(e, 3, g < 1.0f ? g : 1.0f);
    g_alEffectf(e, 4, r->gainhf);
    g_alEffectf(e, 6, r->decay);
    g_alEffectf(e, 7, r->hfratio);
    g_alEffectf(e, 9, r->reflg);
    g_alEffectf(e, 10, r->refld);
    g_alEffectf(e, 12, r->lateg);
    g_alEffectf(e, 13, r->lated);
    g_alEffectf(e, 15, r->echot);
    g_alEffectf(e, 16, r->echod);
    g_alEffectf(e, 17, r->modt);
    g_alEffectf(e, 18, r->modd);
    g_alEffecti(e, 23, r->hflimit);
    g_alSlotI(g_rvSlot, 1, (int)e);
}
static void h_PlaySound(void* self, int16_t ch, uint16_t slot, uint16_t snd, uint16_t bank, int16_t pos, int16_t flags, float speed) {
    o_PlaySound(self, ch, slot, snd, bank, pos, flags, speed);
    if (ch < 0) return;
    uint16_t idx = (uint16_t)(ch + slot);
    if (idx > 30 || !ReverbInit()) return;
    uint8_t* c = *(uint8_t**)((uint8_t*)self + 0xBF8 + idx * 8);
    if (!c) return;
    uint8_t* src = *(uint8_t**)(c + 8);
    if (!src) return;
    unsigned id = *(unsigned*)(src + 0xC);
    if (!id) return;
    g_alSource3i(id, 0x20006 /*AL_AUXILIARY_SEND_FILTER*/, (flags & 0x200) ? 0 : (int)g_rvSlot, 0, 0);
}

// --- U2 RadioBassEQ: bass radio dinyalakan lagi (mobile memaksa mati) dan diolah sendiri karena OpenAL mobile tidak
// punya filternya: dua filter peaking (80 Hz & 180 Hz untuk boost, 80 Hz dua kali untuk cut) pada buffer stream mono.
static void (*o_SetBassEQ)(void*, int8_t, float);
static void (*o_FillBuffer)(void*, void*, unsigned long);
static void (*o_OALBuffer)(void*, void*, unsigned, unsigned, unsigned);
static volatile int8_t g_bqMode;
static volatile float g_bqLevel;
static void* volatile g_bqFillBuf;
static int8_t g_bqCMode;
static float g_bqCLevel;
static unsigned g_bqCFreq;
static float g_bq[18];   // b0 b1 b2 a1 a2 x1 x2 y1 y2 | b0 b1 b2 a1 a2 x1 x2 y1 y2
static void h_SetBassEQ(void* self, int8_t mode, float level) { o_SetBassEQ(self, mode, level); g_bqMode = mode; g_bqLevel = level; }
static void h_FillBuffer(void* self, void* buf, unsigned long n) { g_bqFillBuf = buf; o_FillBuffer(self, buf, n); }
static void BqPeak(float* c, float w0, float gainDb, float bwk) {
    float s = sinf(w0), co = cosf(w0);
    float A = powf(10.0f, gainDb / 40.0f);
    float al = s * sinhf(w0 * bwk / s);
    float a0 = 1.0f + al / A;
    c[0] = (1.0f + al * A) / a0;
    c[1] = -2.0f * co / a0;
    c[2] = (1.0f - al * A) / a0;
    c[3] = -2.0f * co / a0;
    c[4] = (1.0f - al / A) / a0;
    c[5] = c[6] = c[7] = c[8] = 0.0f;
}
static void h_OALBuffer(void* self, void* data, unsigned size, unsigned freq, unsigned chans) {
    int8_t mode = g_bqMode;
    float lvl = g_bqLevel;
    if (!data || !freq || chans != 1 || data != g_bqFillBuf || (uint8_t)(mode - 1) > 1 || !(lvl > 0.0f)) {
        if (data && data == g_bqFillBuf) g_bqCMode = 0;
        o_OALBuffer(self, data, size, freq, chans);
        return;
    }
    if (mode != g_bqCMode || lvl != g_bqCLevel || freq != g_bqCFreq) {
        g_bqCMode = mode; g_bqCLevel = lvl; g_bqCFreq = freq;
        if (mode == 1) {
            BqPeak(g_bq, FB(0x43FB53D2) / (float)freq, lvl * 4.0f, FB(0x3F5DCE9E));
            BqPeak(g_bq + 9, FB(0x448D5F26) / (float)freq, lvl * 1.5f, FB(0x3F5DCE9E));
        } else {
            BqPeak(g_bq, FB(0x43FB53D2) / (float)freq, lvl * -15.0f, FB(0x3F851592));
            memcpy(g_bq + 9, g_bq, 9 * sizeof(float));
        }
    }
    float* f = g_bq;
    float x1 = f[5], x2 = f[6], y1 = f[7], y2 = f[8];
    float u1 = f[14], u2 = f[15], v1 = f[16], v2 = f[17];
    int16_t* p = (int16_t*)data;
    for (unsigned i = 0, n = size / 2; i < n; i++) {
        float x = (float)p[i];
        float y = f[0] * x + f[1] * x1 + f[2] * x2 - f[3] * y1 - f[4] * y2;
        float v = f[9] * y + f[10] * u1 + f[11] * u2 - f[12] * v1 - f[13] * v2;
        x2 = x1; x1 = x; y2 = y1; y1 = y;
        u2 = u1; u1 = y; v2 = v1; v1 = v;
        float o = fminf(fmaxf(v, -32768.0f), 32767.0f);
        p[i] = (int16_t)o;
    }
    f[5] = x1; f[6] = x2; f[7] = y1; f[8] = y2;
    f[14] = u1; f[15] = u2; f[16] = v1; f[17] = v2;
    o_OALBuffer(self, data, size, freq, chans);
}

static void InstallJPatchBatch14(void* h) {
    {   // U0 FuzzySeek
        Word w[2] = {{0x339134, 0x321B03E2, 0x52846C02}, {0x339404, 0x321B03E2, 0x52846C02}};
        PatchWords("U0 MP3 lompat cepat (FuzzySeek)", w, 2);
    }
    {   // U1
        g_GetReverb = (void (*)(int8_t*, int*))Sym(h, "_ZN19CAEAudioEnvironment28GetReverbEnvironmentAndDepthEPaPi");
        g_alcCurCtx = (void* (*)(void))Sym(h, "alcGetCurrentContext");
        g_alcCtxDev = (void* (*)(void*))Sym(h, "alcGetContextsDevice");
        g_alcGetInt = (void (*)(void*, int, int, int*))Sym(h, "alcGetIntegerv");
        g_alGetError = (int (*)(void))Sym(h, "alGetError");
        g_alGenEffects = (void (*)(int, unsigned*))Sym(h, "alGenEffects");
        g_alEffecti = (void (*)(unsigned, int, int))Sym(h, "alEffecti");
        g_alEffectf = (void (*)(unsigned, int, float))Sym(h, "alEffectf");
        g_alGenSlots = (void (*)(int, unsigned*))Sym(h, "alGenAuxiliaryEffectSlots");
        g_alSlotI = (void (*)(unsigned, int, int))Sym(h, "alAuxiliaryEffectSloti");
        g_alSource3i = (void (*)(unsigned, int, int, int, int))Sym(h, "alSource3i");
        if (g_GetReverb && g_alcCurCtx && g_alcCtxDev && g_alcGetInt && g_alGetError && g_alGenEffects && g_alEffecti &&
            g_alEffectf && g_alGenSlots && g_alSlotI && g_alSource3i &&
            HookSlot("U1 gema lingkungan: service", 0x83E088, 0x46CB9C, (void*)h_AudioService, (void**)&o_AudioService))
            HookSlot("U1 gema lingkungan", 0x83E1D0, 0x46D040, (void*)h_PlaySound, (void**)&o_PlaySound);
        else g_skip++;
    }
    {   // U2
        Word w[2] = {{0x367CA8, 0x2A1F03E1, 0x52800021}, {0x367EB0, 0x2A1F03E1, 0x52800021}};
        const uint32_t oldF[4] = {0xF81B0FF9, 0xA9015FF8, 0xA90257F6, 0xA9034FF4};
        const uint32_t oldB[4] = {0xF81C0FF7, 0xA90157F6, 0xA9024FF4, 0xA9037BFD};
        if (HookSlot("U2 bass radio: SetBassEQ", 0x841008, 0x4866B0, (void*)h_SetBassEQ, (void**)&o_SetBassEQ) &&
            HookHead("U2 bass radio: FillBuffer", 0x485E58, oldF, (void*)h_FillBuffer, (void**)&o_FillBuffer) &&
            HookHead("U2 bass radio: OALBuffer", 0x339DE8, oldB, (void*)h_OALBuffer, (void**)&o_OALBuffer))
            PatchWords("U2 bass radio dinyalakan", w, 2);
    }
}

// ================================================================ Batch 37: tweak opsional dari JPatch (RusJJ)
static void InstallJPatchBatch15(void) {
    {   // P1 Re3_PedSpawnDeoptimize: CGame::Process memanggil CPopulation::Update versi penuh tiap frame (seperti PC/re3),
        // bukan hanya di sebagian frame. Ped & kendaraan lebih cepat terisi, sedikit lebih berat di CPU.
        static const Word w[] = {{0x4D6424, 0x54000288, 0xD503201F}};
        PatchWords("P1 spawn ped tiap frame (Re3_PedSpawnDeoptimize)", w, 1);
    }
    {   // P2 NoExtraAirResistanceFlag: CCullZones::DoExtraAirResistanceForPlayer selalu false, zona peta yang
        // memperlambat kendaraan pemain tidak berlaku lagi.
        static const Word w[] = {{0x6F4590, 0xD0000AA8, 0x2A1F03E0}, {0x6F4594, 0xF942F508, 0xD65F03C0}};
        PatchWords("P2 tanpa hambatan udara ekstra (NoExtraAirResistanceFlag)", w, 2);
    }
}

// ================================================================ Batch 38: Mixtape dari JPatch (RusJJ)
// Stasiun 12 (User Track Player, dimatikan di mobile) memutar lagu milik pemain dari folder Mixtape.
// Mekanisme sama dengan JPatch: ID lagu mulai 0x4D580000, dipilih acak oleh pengatur radio, dibaca lewat objek
// decoder pengganti CAEMP3Decoder yang isinya MediaCodec Android di thread sendiri, dan ditahan dulu di
// CAEStreamThread::Service sampai cukup lagu yang didekode supaya tidak ada jeda. Semua hanya dipasang kalau foldernya berisi.
#define MIX_ID 0x4D580000u
#define MIX_RATE 44100
#define MIX_CAP (MIX_RATE * 12)      // sampel mono yang disimpan di depan
#define MIX_BUF_MS 1671              // satu buffer stream game: 0x24000 byte mono 16-bit
static char** mix_files;
static int32_t* mix_pos;             // posisi terakhir tiap lagu (ms)
static int* mix_bag;
static int mix_n, mix_bagPos;
static int mix_resume = -1;          // lagu yang dilanjutkan setelah pindah stasiun / keluar mobil
static int64_t mix_resumeT;
static pthread_mutex_t mix_pickLock = PTHREAD_MUTEX_INITIALIZER;

static int64_t MixNow(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000; }
static int MixIdx(uint32_t id) { return (id >= MIX_ID && id - MIX_ID < (uint32_t)mix_n) ? (int)(id - MIX_ID) : -1; }

typedef struct {
    int idx, fd;
    int64_t startMs, lenMs, created;
    bool wrap, ready, eos, fail, quit;       // dilindungi lock
    int16_t* ring; int rd, cnt;
    pthread_mutex_t lock; pthread_cond_t cv;
    pthread_t th; bool hasTh;
    AMediaExtractor* ex; AMediaCodec* co;
    int srcRate, srcCh, enc;                 // enc: 2 = 16-bit, 3 = 8-bit, 4 = float, 21 = 24-bit, 22 = 32-bit
    float prev; double phase; bool havePrev;
} MixStream;

static void MixPush(MixStream* s, const int16_t* p, int n) {
    pthread_mutex_lock(&s->lock);
    while (n > 0 && !s->quit) {
        int room = MIX_CAP - s->cnt;
        if (room <= 0) { pthread_cond_wait(&s->cv, &s->lock); continue; }
        int wr = (s->rd + s->cnt) % MIX_CAP, k = n < room ? n : room;
        if (k > MIX_CAP - wr) k = MIX_CAP - wr;
        memcpy(s->ring + wr, p, (size_t)k * 2);
        s->cnt += k; p += k; n -= k;
    }
    pthread_mutex_unlock(&s->lock);
}
static float MixSample(const uint8_t* p, int enc) {
    switch (enc) {
        case 3: return ((float)p[0] - 128.0f) * 256.0f;
        case 4: { float f; memcpy(&f, p, 4); return f * 32767.0f; }
        case 21: return (float)((int32_t)((uint32_t)p[0] << 8 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 24) >> 8) / 256.0f;
        case 22: { int32_t v; memcpy(&v, p, 4); return (float)v / 65536.0f; }
        default: { int16_t v; memcpy(&v, p, 2); return (float)v; }
    }
}
// Campur ke mono (stream radio game mono) dan ubah ke 44100 Hz.
static void MixPcm(MixStream* s, const uint8_t* p, size_t bytes) {
    int bps = s->enc == 3 ? 1 : s->enc == 21 ? 3 : (s->enc == 4 || s->enc == 22) ? 4 : 2;
    int ch = s->srcCh > 0 ? s->srcCh : 1, fr = bps * ch;
    double step = (double)s->srcRate / MIX_RATE;
    int16_t out[2048]; int o = 0;
    for (; bytes >= (size_t)fr; bytes -= fr, p += fr) {
        float v = 0;
        for (int c = 0; c < ch; c++) v += MixSample(p + c * bps, s->enc);
        v /= (float)ch;
        if (!s->havePrev) { s->prev = v; s->havePrev = true; s->phase = 1.0; }
        while (s->phase <= 1.0) {
            float y = s->prev + (v - s->prev) * (float)s->phase;
            out[o++] = (int16_t)(y > 32767.0f ? 32767.0f : y < -32768.0f ? -32768.0f : y);
            if (o == 2048) { MixPush(s, out, o); o = 0; }
            s->phase += step;
        }
        s->phase -= 1.0;
        s->prev = v;
    }
    if (o) MixPush(s, out, o);
}
static void MixReadFormat(MixStream* s, AMediaFormat* f) {
    int32_t v;
    if (AMediaFormat_getInt32(f, "sample-rate", &v) && v > 0) s->srcRate = v;
    if (AMediaFormat_getInt32(f, "channel-count", &v) && v > 0) s->srcCh = v;
    if (AMediaFormat_getInt32(f, "pcm-encoding", &v) && v > 0) s->enc = v;
}
static bool MixOpen(MixStream* s) {
    s->fd = open(mix_files[s->idx], O_RDONLY | O_CLOEXEC);
    struct stat st;
    if (s->fd < 0 || fstat(s->fd, &st) != 0) return false;
    s->ex = AMediaExtractor_new();
    if (!s->ex || AMediaExtractor_setDataSourceFd(s->ex, s->fd, 0, st.st_size) != AMEDIA_OK) return false;
    size_t n = AMediaExtractor_getTrackCount(s->ex);
    for (size_t i = 0; i < n; i++) {
        AMediaFormat* f = AMediaExtractor_getTrackFormat(s->ex, i);
        const char* mime = NULL;
        if (f && AMediaFormat_getString(f, "mime", &mime) && mime && !strncmp(mime, "audio/", 6)) {
            int64_t us = 0;
            MixReadFormat(s, f);
            if (AMediaFormat_getInt64(f, "durationUs", &us) && us > 0) s->lenMs = us / 1000 > 700 ? us / 1000 - 500 : 200;
            AMediaExtractor_selectTrack(s->ex, i);
            s->co = AMediaCodec_createDecoderByType(mime);
            bool ok = s->co && AMediaCodec_configure(s->co, f, NULL, NULL, 0) == AMEDIA_OK && AMediaCodec_start(s->co) == AMEDIA_OK;
            AMediaFormat_delete(f);
            return ok;
        }
        if (f) AMediaFormat_delete(f);
    }
    return false;
}
static bool MixQuit(MixStream* s) { pthread_mutex_lock(&s->lock); bool q = s->quit; pthread_mutex_unlock(&s->lock); return q; }
static void* MixWorker(void* arg) {
    MixStream* s = (MixStream*)arg;
    bool ok = MixOpen(s);
    pthread_mutex_lock(&s->lock);
    if (ok && s->wrap && s->lenMs > 0) s->startMs %= s->lenMs;
    if (!ok) s->startMs = 0;
    int64_t start = s->startMs;
    s->ready = ok; s->fail = !ok; s->eos = !ok;
    pthread_cond_broadcast(&s->cv);
    pthread_mutex_unlock(&s->lock);
    if (!ok) { LOGW("T1 Mixtape: tidak bisa memutar %s", mix_files[s->idx]); return NULL; }
    if (start > 0) AMediaExtractor_seekTo(s->ex, start * 1000, AMEDIAEXTRACTOR_SEEK_CLOSEST_SYNC);
    bool inEnd = false;
    int64_t last = MixNow();
    while (!MixQuit(s)) {
        if (!inEnd) {
            ssize_t i = AMediaCodec_dequeueInputBuffer(s->co, 2000);
            if (i >= 0) {
                size_t cap = 0;
                uint8_t* b = AMediaCodec_getInputBuffer(s->co, (size_t)i, &cap);
                ssize_t n = b ? AMediaExtractor_readSampleData(s->ex, b, cap) : -1;
                if (n < 0) { AMediaCodec_queueInputBuffer(s->co, (size_t)i, 0, 0, 0, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM); inEnd = true; }
                else {
                    int64_t ts = AMediaExtractor_getSampleTime(s->ex);
                    AMediaCodec_queueInputBuffer(s->co, (size_t)i, 0, (size_t)n, ts > 0 ? (uint64_t)ts : 0, 0);
                    AMediaExtractor_advance(s->ex);
                }
            }
        }
        AMediaCodecBufferInfo bi;
        ssize_t o = AMediaCodec_dequeueOutputBuffer(s->co, &bi, 5000);
        if (o >= 0) {
            size_t cap = 0;
            uint8_t* b = AMediaCodec_getOutputBuffer(s->co, (size_t)o, &cap);
            if (b && bi.size > 0) MixPcm(s, b + bi.offset, (size_t)bi.size);
            AMediaCodec_releaseOutputBuffer(s->co, (size_t)o, false);
            last = MixNow();
            if (bi.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) break;
        } else if (o == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
            AMediaFormat* f = AMediaCodec_getOutputFormat(s->co);
            if (f) { s->enc = 2; MixReadFormat(s, f); AMediaFormat_delete(f); }   // tanpa pcm-encoding = 16-bit
        } else if (o != AMEDIACODEC_INFO_TRY_AGAIN_LATER && o != AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) break;  // error codec
        else if (MixNow() - last > 4000) break;                                                               // codec macet
    }
    pthread_mutex_lock(&s->lock);
    s->eos = true;
    pthread_cond_broadcast(&s->cv);
    pthread_mutex_unlock(&s->lock);
    return NULL;
}
static MixStream* MixNew(int idx, int64_t start, bool wrap) {
    MixStream* s = (MixStream*)calloc(1, sizeof *s);
    if (!s) return NULL;
    s->idx = idx; s->fd = -1; s->startMs = start > 0 ? start : 0; s->wrap = wrap; s->lenMs = 200; s->created = MixNow();
    s->srcRate = MIX_RATE; s->srcCh = 2; s->enc = 2;
    pthread_mutex_init(&s->lock, NULL);
    pthread_cond_init(&s->cv, NULL);
    s->ring = (int16_t*)malloc((size_t)MIX_CAP * 2);
    s->hasTh = s->ring && pthread_create(&s->th, NULL, MixWorker, s) == 0;
    if (!s->hasTh) s->fail = s->eos = true;
    return s;
}
static void MixFree(MixStream* s) {
    if (!s) return;
    pthread_mutex_lock(&s->lock);
    s->quit = true;
    pthread_cond_broadcast(&s->cv);
    pthread_mutex_unlock(&s->lock);
    if (s->hasTh) pthread_join(s->th, NULL);
    if (s->co) { AMediaCodec_stop(s->co); AMediaCodec_delete(s->co); }
    if (s->ex) AMediaExtractor_delete(s->ex);
    if (s->fd >= 0) close(s->fd);
    pthread_cond_destroy(&s->cv);
    pthread_mutex_destroy(&s->lock);
    free(s->ring);
    free(s);
}

// Objek decoder (menggantikan CAEMP3Decoder, ukuran asli 0x80; dua kolom pertama milik CAEStreamingDecoder).
typedef struct { const void* const* vt; uint8_t* ds; MixStream* s; int64_t used; } MixDec;
static void (*g_StreamDecD2)(void*);
static void* (*g_opNew)(size_t);
static void* (*g_opNewArr)(size_t);
static void (*g_opDel)(void*);
static bool MixD_Init(MixDec* d) {
    if (!d->s) return false;
    pthread_mutex_lock(&d->s->lock);
    bool f = d->s->fail;
    pthread_mutex_unlock(&d->s->lock);
    return !f;
}
static int64_t MixD_PlayTime(MixDec* d) { return d->s ? d->s->startMs + d->used * 1000 / MIX_RATE : -1; }
static size_t MixD_Fill(MixDec* d, void* buf, size_t bytes, int* eof) {
    MixStream* s = d->s;
    int n = (int)(bytes / 2), got = 0;
    *eof = 1;
    if (!s) return 0;
    pthread_mutex_lock(&s->lock);
    while (got < n && s->cnt > 0) {
        int k = MIX_CAP - s->rd;
        if (k > s->cnt) k = s->cnt;
        if (k > n - got) k = n - got;
        memcpy((int16_t*)buf + got, s->ring + s->rd, (size_t)k * 2);
        s->rd = (s->rd + k) % MIX_CAP; s->cnt -= k; got += k;
    }
    bool end = s->eos && s->cnt == 0;
    pthread_cond_broadcast(&s->cv);
    pthread_mutex_unlock(&s->lock);
    d->used += got;
    *eof = end;
    if (!end && got < n) memset((int16_t*)buf + got, 0, (size_t)(n - got) * 2);   // dekode belum sempat: diam sebentar
    int64_t pos = end ? 0 : MixD_PlayTime(d) - MIX_BUF_MS;
    __atomic_store_n(&mix_pos[s->idx], (int32_t)(pos > 0 ? pos : 0), __ATOMIC_RELAXED);
    int me = s->idx;
    __atomic_compare_exchange_n(&mix_resume, &me, -1, false, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED);
    return (size_t)(end ? got : n) * 2;
}
static int64_t MixD_Length(MixDec* d) {
    if (!d->s) return -1;
    pthread_mutex_lock(&d->s->lock);
    int64_t l = d->s->ready ? d->s->lenMs : 200;
    pthread_mutex_unlock(&d->s->lock);
    return l > 0 ? l : 200;
}
static void MixD_Cursor(MixDec* d, unsigned long ms) { (void)ms; d->used = 0; }   // posisi awal sudah diatur saat dibuka
static int64_t MixD_Rate(MixDec* d) { (void)d; return MIX_RATE; }
static void* MixD_D2(MixDec* d) { MixFree(d->s); d->s = NULL; g_StreamDecD2(d); return d; }
static void MixD_D0(MixDec* d) { MixD_D2(d); g_opDel(d); }
static int MixD_Id(MixDec* d) { return d->ds ? *(int*)(d->ds + 0x28) : -1; }
static void* MixD_Header(MixDec* d) { return d->ds ? *(void**)d->ds : NULL; }
static const void* const mix_vt[] = {
    (void*)MixD_Init, (void*)MixD_Fill, (void*)MixD_Length, (void*)MixD_PlayTime, (void*)MixD_Cursor,
    (void*)MixD_Rate, (void*)MixD_D2, (void*)MixD_D0, (void*)MixD_Id, (void*)MixD_Header,
};

// CAEMP3TrackLoader::GetDataStream & konstruktor CAEMP3Decoder
static MixStream* mix_pre;           // hanya disentuh thread stream
static bool mix_nextFirst;           // lagu berikutnya sama dengan yang sekarang: decoder pertama yang dibuat bukan untuk mix_pre
static void (*g_DataStreamC2)(void*, int, char*, int, unsigned, bool);
static void* (*o_GetDataStream)(void*, uint32_t);
static void (*o_Mp3DecC1)(void*, void*, bool);
static void* h_GetDataStream(void* self, uint32_t id) {
    int i = MixIdx(id);
    if (i < 0) return o_GetDataStream(self, id);
    struct stat st;
    unsigned size = stat(mix_files[i], &st) == 0 && st.st_size < 0x7FFFFFF ? (unsigned)st.st_size : 0x7FFFFFF;
    if (size < 0x12000) size = 0x12000;     // di bawah ini game menganggapnya stream pendek
    char* name = (char*)g_opNewArr(strlen(mix_files[i]) + 1);
    strcpy(name, mix_files[i]);
    void* ds = g_opNew(0x40);
    memset(ds, 0, 0x40);
    g_DataStreamC2(ds, (int)id, name, 0, size, false);
    return ds;
}
static void h_Mp3DecC1(void* self, void* ds, bool b) {
    int i = ds ? MixIdx(*(uint32_t*)((uint8_t*)ds + 0x28)) : -1;
    if (i < 0) { o_Mp3DecC1(self, ds, b); return; }
    MixDec* d = (MixDec*)self;
    memset(self, 0, 0x80);
    d->vt = mix_vt;
    d->ds = (uint8_t*)ds;
    if (mix_nextFirst) mix_nextFirst = false;
    else if (mix_pre && mix_pre->idx == i) { d->s = mix_pre; mix_pre = NULL; }
    if (!d->s) d->s = MixNew(i, 0, false);
}
// CAEStreamThread::Service: permintaan lagu Mixtape ditahan sampai 4 detik pertama sudah didekode
static uint32_t (*g_ChPlayingTrack)(void*);
static void (*o_StreamService)(uint8_t*);
static void h_StreamService(uint8_t* t) {
    uint32_t id = *(uint32_t*)(t + 0x38);
    void* ch = *(void**)(t + 0x20);
    int i = MixIdx(id);
    mix_nextFirst = false;
    if (t[0x32] && i < 0 && mix_pre) { MixFree(mix_pre); mix_pre = NULL; }
    if (i >= 0 && t[0x32] && ch && g_ChPlayingTrack(ch) != id) {
        if (mix_pre && mix_pre->idx == i) {
            if (t[0x36]) { t[0x32] = 0; o_StreamService(t); return; }   // dihentikan sebelum sempat main
        } else {
            MixFree(mix_pre);
            int r = __atomic_exchange_n(&mix_resume, -1, __ATOMIC_ACQ_REL);
            if (r == i && MixNow() - mix_resumeT < 5000) mix_pre = MixNew(i, __atomic_load_n(&mix_pos[i], __ATOMIC_RELAXED), false);
            else mix_pre = MixNew(i, *(int32_t*)(t + 0x3C), true);
        }
        MixStream* s = mix_pre;
        if (s) {
            pthread_mutex_lock(&s->lock);
            bool go = s->fail || s->eos || (s->ready && s->cnt >= MIX_RATE * 4) || MixNow() - s->created > 8000;
            pthread_mutex_unlock(&s->lock);
            if (!go) { t[0x32] = 0; o_StreamService(t); t[0x32] = 1; return; }
        }
    }
    mix_nextFirst = i >= 0 && t[0x32] && *(uint32_t*)(t + 0x40) == id;
    o_StreamService(t);
    mix_nextFirst = false;
}

// Pemilihan lagu: diacak seperti mengocok kartu, semua lagu kebagian sebelum ada yang diulang.
static uint32_t (*g_HwActiveTrack)(void*);
static void* g_AudioHw;
static int MixPick(int prevId) {
    int prev = MixIdx((uint32_t)prevId);
    pthread_mutex_lock(&mix_pickLock);
    if (mix_bagPos >= mix_n) {
        for (int i = mix_n - 1; i > 0; i--) { int j = rand() % (i + 1), x = mix_bag[i]; mix_bag[i] = mix_bag[j]; mix_bag[j] = x; }
        mix_bagPos = 0;
    }
    if (mix_n > 1 && mix_bag[mix_bagPos] == prev) {
        int j = mix_bagPos + 1 < mix_n ? mix_bagPos + 1 : 0, x = mix_bag[mix_bagPos];
        mix_bag[mix_bagPos] = mix_bag[j]; mix_bag[j] = x;
    }
    int r = mix_bag[mix_bagPos++];
    pthread_mutex_unlock(&mix_pickLock);
    return (int)(MIX_ID + (uint32_t)r);
}
static uint8_t (*o_QueueUp)(void*, int8_t, int8_t*, int8_t, int32_t*);
static uint8_t h_QueueUp(void* self, int8_t st, int8_t* cnt, int8_t type, int32_t* set) {
    if (st != 12 || type != 4) return o_QueueUp(self, st, cnt, type, set);
    int k = *cnt;
    int id = MixPick(k > 0 ? set[k - 1] : -1);
    set[k] = id;
    ((uint8_t*)set)[0x2C + k] = 7;                    // RADIO_TRACK_TYPE_USER
    ((uint8_t*)set)[0x33 + k] = (uint8_t)(id & 0x7F);
    *cnt = (int8_t)(k + 1);
    return 1;
}
static int (*o_ChooseAdvert)(void*, int8_t);
static int h_ChooseAdvert(void* self, int8_t st) {    // stasiun 12 tidak punya iklan: isi dengan lagu lain
    return st == 12 ? MixPick((int)g_HwActiveTrack(g_AudioHw)) : o_ChooseAdvert(self, st);
}
static uint32_t* g_radioNow;
static uint8_t (*o_TrackStation)(uint8_t*, int8_t, uint8_t);
static uint8_t h_TrackStation(uint8_t* self, int8_t st, uint8_t skip) {
    if (st == 12 && *(int32_t*)(self + 0x320) >= 0) {
        for (int i = 0; i < 3; i++) {                 // daftar lama (dari save / file yang sudah dihapus): mulai baru
            int32_t id = *(int32_t*)(self + 0x328 + i * 4);
            if (id >= 0 && MixIdx((uint32_t)id) < 0) return 0;
        }
        self[0x338] = 0xFF;                           // lanjut dari posisi saat ditinggal, berapa lama pun
        *(uint32_t*)(self + 0x320) = *g_radioNow;
        mix_resumeT = MixNow();
        __atomic_store_n(&mix_resume, MixIdx(*(uint32_t*)(self + 0x328)), __ATOMIC_RELEASE);
    }
    return o_TrackStation(self, st, skip);
}
// Ikon di layar Audio dan nama stasiun
static uint8_t* (*g_TexGet)(const char*);
static void (*o_RadioSelC2)(uint8_t*);
static void h_RadioSelC2(uint8_t* self) {
    o_RadioSelC2(self);
    uint8_t* tex = g_TexGet("radio_TPLAYER");
    if (!tex) tex = *(uint8_t**)(self + 0x28);
    if (tex) { ++*(int32_t*)(tex + 0x64); *(uint8_t**)(self + 0x80) = tex; }
}
static const uint16_t mix_name[] = {'M', 'i', 'x', 't', 'a', 'p', 'e', 0};
static const uint16_t* (*o_TextGet)(void*, const char*);
static const uint16_t* h_TextGet(void* self, const char* key) {
    if (key && key[0] == 'F' && !strcmp(key, "FEA_MP3")) return mix_name;
    return o_TextGet(self, key);
}

static int MixCmp(const void* a, const void* b) { return strcasecmp(*(char* const*)a, *(char* const*)b); }
static void MixScan(const char* dir) {
    static const char* const ext[] = {".mp3", ".ogg", ".m4a", ".wav", ".flac", ".opus", ".aac"};
    for (char tmp[400], *p = (snprintf(tmp, sizeof tmp, "%s", dir), tmp + 1);; p++) {
        if (*p && *p != '/') continue;
        char c = *p; *p = 0; mkdir(tmp, 0777); *p = c;
        if (!c) break;
    }
    DIR* d = opendir(dir);
    if (!d) { LOGI("T1 Mixtape: %s tidak bisa dibuka", dir); return; }
    int before = mix_n;
    for (struct dirent* e; mix_n < 2000 && (e = readdir(d));) {
        const char* dot = strrchr(e->d_name, '.');
        if (!dot || e->d_name[0] == '.') continue;
        for (size_t k = 0; k < sizeof ext / sizeof *ext; k++) if (!strcasecmp(dot, ext[k])) {
            char** nf = (char**)realloc(mix_files, sizeof(char*) * (size_t)(mix_n + 1));
            size_t len = strlen(dir) + strlen(e->d_name) + 2;
            char* path = (char*)malloc(len);
            if (nf) mix_files = nf;
            if (!nf || !path) { free(path); break; }
            snprintf(path, len, "%s/%s", dir, e->d_name);
            mix_files[mix_n++] = path;
            break;
        }
    }
    closedir(d);
    LOGI("T1 Mixtape: %s berisi %d lagu", dir, mix_n - before);
}
static void InstallMixtape(void* h) {
    char pkg[128] = {0}, dir[400];
    FILE* f = fopen("/proc/self/cmdline", "r");
    if (f) { fread(pkg, 1, sizeof pkg - 1, f); fclose(f); }
    char* c = strchr(pkg, ':');
    if (c) *c = 0;
    int user = (int)(getuid() / 100000);
    snprintf(dir, sizeof dir, "/storage/emulated/%d/Android/data/%s/files/Mixtape", user, pkg);
    MixScan(dir);
    snprintf(dir, sizeof dir, "/storage/emulated/%d/Android/media/%s/Mixtape", user, pkg);
    MixScan(dir);
    if (!mix_n) { LOGI("T1 Mixtape: belum ada lagu, stasiun Mixtape tidak dipasang"); return; }
    qsort(mix_files, (size_t)mix_n, sizeof *mix_files, MixCmp);
    mix_pos = (int32_t*)calloc((size_t)mix_n, sizeof *mix_pos);
    mix_bag = (int*)malloc(sizeof(int) * (size_t)mix_n);
    if (!mix_pos || !mix_bag) { g_skip++; return; }
    for (int i = 0; i < mix_n; i++) mix_bag[i] = i;
    mix_bagPos = mix_n;     // dikocok saat pertama dipakai
    srand((unsigned)time(NULL) ^ (unsigned)MixNow());
    g_StreamDecD2 = (void (*)(void*))Sym(h, "_ZN19CAEStreamingDecoderD2Ev");
    g_DataStreamC2 = (void (*)(void*, int, char*, int, unsigned, bool))Sym(h, "_ZN13CAEDataStreamC2EiPciib");
    g_ChPlayingTrack = (uint32_t (*)(void*))Sym(h, "_ZN19CAEStreamingChannel17GetPlayingTrackIDEv");
    g_HwActiveTrack = (uint32_t (*)(void*))Sym(h, "_ZN16CAEAudioHardware16GetActiveTrackIDEv");
    g_AudioHw = Sym(h, "AEAudioHardware");
    g_radioNow = (uint32_t*)Sym(h, "_ZN6CTimer22m_snTimeInMillisecondsE");
    g_TexGet = (uint8_t* (*)(const char*))Sym(h, "_ZN22TextureDatabaseRuntime10GetTextureEPKc");
    // new/delete yang dipakai game sendiri (dari GOT), karena game yang menghapus objeknya
    g_opNew = *(void* (**)(size_t))(g_base + 0x8409C0);
    g_opNewArr = *(void* (**)(size_t))(g_base + 0x847A90);
    g_opDel = *(void (**)(void*))(g_base + 0x841580);
    if (!g_StreamDecD2 || !g_DataStreamC2 || !g_ChPlayingTrack || !g_HwActiveTrack || !g_AudioHw || !g_radioNow || !g_TexGet ||
        !g_opNew || !g_opNewArr || !g_opDel) { g_skip++; return; }
    const uint32_t oldS[4] = {0xA9BB67FA, 0xA9015FF8, 0xA90257F6, 0xA9034FF4};
    const uint32_t oldQ[4] = {0xF81C0FF7, 0xA90157F6, 0xA9024FF4, 0xA9037BFD};
    const uint32_t oldT[4] = {0xD10183FF, 0xFD000BE8, 0xF9000FF9, 0xA9025FF8};
    const uint32_t oldA[4] = {0xD10383FF, 0xA9086FFC, 0xA90967FA, 0xA90A5FF8};
    // Stasiun 12 baru dibuka (patch terakhir) kalau semua hook terpasang.
    if (HookSlot("T1 Mixtape: file lagu", 0x840358, 0x33990C, (void*)h_GetDataStream, (void**)&o_GetDataStream) &&
        HookSlot("T1 Mixtape: decoder", 0x843040, 0x338F98, (void*)h_Mp3DecC1, (void**)&o_Mp3DecC1) &&
        HookHead("T1 Mixtape: thread stream", 0x486CFC, oldS, (void*)h_StreamService, (void**)&o_StreamService) &&
        HookHead("T1 Mixtape: antrean lagu", 0x47CCC4, oldQ, (void*)h_QueueUp, (void**)&o_QueueUp) &&
        HookHead("T1 Mixtape: lanjut lagu", 0x47DEFC, oldT, (void*)h_TrackStation, (void**)&o_TrackStation) &&
        HookHead("T1 Mixtape: tanpa iklan", 0x47F954, oldA, (void*)h_ChooseAdvert, (void**)&o_ChooseAdvert) &&
        HookSlot("T1 Mixtape: nama stasiun", 0x83DC48, 0x66DB9C, (void*)h_TextGet, (void**)&o_TextGet) &&
        HookSlot("T1 Mixtape: ikon", 0x83E6C8, 0x36396C, (void*)h_RadioSelC2, (void**)&o_RadioSelC2)) {
        static const Word w[] = {
            {0x47C9F8, 0x7100313F, 0x7103F93F},   // CheckForStationRetune: 12 tidak dilompati
            {0x47F3AC, 0x7100311F, 0x7103F91F},   // DisplayRadioStationName
            {0x47F0E0, 0x7100315F, 0x7103F95F},   // RetuneRadio: 12 tidak diubah jadi radio mati
            {0x364628, 0xF1002EFF, 0xF10032FF},   // layar Audio: 12 ikon
            {0x3646E0, 0x7100303F, 0x7100343F},   // layar Audio: ikon ke-12 bisa disentuh
        };
        if (PatchWords("T1 Mixtape: stasiun dibuka", w, 5)) {
            *(const char**)(g_base + 0x85E0E8) = "FEA_MP3";   // tabel nama di layar Audio
            LOGI("T1 Mixtape: %d lagu siap", mix_n);
        }
    }
}

// ================================================================ Batch 39: MultiTouch4 (dari JPatch, RusJJ)
// Kontrol sentuh game sudah disiapkan untuk 4 jari (pointers, posisi, delta, widget per sentuhan), tapi event sentuh hanya
// membawa 2 jari dan fungsi pembacanya dibatasi 2. Seperti JPatch: satu event berisi 4 posisi + mask jari, diurai saat
// NVEventGetNextEvent, dan batas pembaca dinaikkan. Bedanya, jari dikenali dari pointer ID di objek MotionEvent (sudah ikut
// dikirim Java ke native), jadi field Java Use2Touches tidak perlu diubah dan jari tidak tertukar saat jari lain diangkat.
#define MT_EVENT 0x4D54          // tipe event sendiri di antrean NVEvent (24 byte)
typedef struct { int32_t type, mask; int16_t xy[8]; } MtEvent;
typedef struct { int id[4]; int mask; int16_t xy[8]; } MtSlots;
static MtSlots mt_ui = {{-1, -1, -1, -1}, 0, {0}};   // thread UI Java
// ids/x/y: semua jari di MotionEvent; lift: indeks jari yang baru diangkat (-1 tidak ada, -2 semua)
static bool MtUpdate(MtSlots* s, const int* ids, const int* x, const int* y, int n, int lift) {
    MtSlots o = *s;
    int16_t cl[2];
    for (int k = 0; k < 4; k++) {
        bool alive = false;
        for (int i = 0; i < n; i++) if (s->id[k] >= 0 && ids[i] == s->id[k]) {
            cl[0] = (int16_t)(x[i] > 32767 ? 32767 : x[i] < -32768 ? -32768 : x[i]);
            cl[1] = (int16_t)(y[i] > 32767 ? 32767 : y[i] < -32768 ? -32768 : y[i]);
            s->xy[k * 2] = cl[0]; s->xy[k * 2 + 1] = cl[1];
            alive = lift != -2 && i != lift;
        }
        if (!alive) { s->id[k] = -1; s->mask &= ~(1 << k); }
    }
    for (int i = 0; i < n && lift != -2; i++) {
        bool known = i == lift;
        for (int k = 0; k < 4; k++) if (s->id[k] == ids[i]) known = true;
        for (int k = 0; k < 4 && !known; k++) if (s->id[k] < 0) {
            s->id[k] = ids[i]; s->mask |= 1 << k; known = true;
            s->xy[k * 2] = (int16_t)x[i]; s->xy[k * 2 + 1] = (int16_t)y[i];
        }
    }
    return memcmp(&o, s, sizeof o) != 0;
}
static void (*g_AndTouch)(int, int, int, int);        // AND_TouchEvent(1 lepas / 2 tekan / 3 geser, jari, x, y)
static void MtApply(const MtEvent* e) {               // thread game
    static int mask;
    static int16_t last[8];
    for (int k = 0; k < 4; k++) {
        bool was = mask >> k & 1, now = e->mask >> k & 1;
        int x = e->xy[k * 2], y = e->xy[k * 2 + 1];
        if (was && !now) g_AndTouch(1, k, x, y);
        else if (now && !was) g_AndTouch(2, k, x, y);
        else if (now && (x != last[k * 2] || y != last[k * 2 + 1])) g_AndTouch(3, k, x, y);
        last[k * 2] = (int16_t)x; last[k * 2 + 1] = (int16_t)y;
    }
    mask = e->mask;
}
static int (*o_NextEvent)(int32_t*, int);
static int h_NextEvent(int32_t* ev, int wait) {
    int r;
    while ((r = o_NextEvent(ev, wait)) != 0 && ev[0] == MT_EVENT) MtApply((const MtEvent*)ev);
    return r;
}
static void (*g_InsertEvent)(void*);
static jboolean (*o_MultiTouch)(JNIEnv*, jobject, jint, jint, jint, jint, jint, jint, jobject);
static bool MtFromJava(JNIEnv* env, jobject me, int action) {
    static jmethodID mCount, mId, mX, mY;
    if (!me) return false;
    if (!mCount) {
        jclass c = (*env)->FindClass(env, "android/view/MotionEvent");
        if (c) {
            mId = (*env)->GetMethodID(env, c, "getPointerId", "(I)I");
            mX = (*env)->GetMethodID(env, c, "getX", "(I)F");
            mY = (*env)->GetMethodID(env, c, "getY", "(I)F");
            jmethodID m = (*env)->GetMethodID(env, c, "getPointerCount", "()I");
            (*env)->DeleteLocalRef(env, c);
            if (mId && mX && mY) mCount = m;
        }
        if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
        if (!mCount) return false;
    }
    int ids[10], x[10], y[10], n = (*env)->CallIntMethod(env, me, mCount);
    if (n > 10) n = 10;
    for (int i = 0; i < n; i++) {
        ids[i] = (*env)->CallIntMethod(env, me, mId, i);
        x[i] = (int)(*env)->CallFloatMethod(env, me, mX, i);
        y[i] = (int)(*env)->CallFloatMethod(env, me, mY, i);
    }
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); return true; }
    int act = action & 0xFF;                          // 1 UP, 3 CANCEL, 6 POINTER_UP
    int lift = act == 1 || act == 3 ? -2 : act == 6 ? (action >> 8 & 0xFF) : -1;
    if (MtUpdate(&mt_ui, ids, x, y, n, lift)) {
        MtEvent e = {MT_EVENT, mt_ui.mask, {0}};
        memcpy(e.xy, mt_ui.xy, sizeof e.xy);
        g_InsertEvent(&e);
    }
    return true;
}
static jboolean h_MultiTouch(JNIEnv* env, jobject self, jint action, jint count, jint x1, jint y1, jint x2, jint y2, jobject me) {
    return MtFromJava(env, me, action) ? JNI_TRUE : o_MultiTouch(env, self, action, count, x1, y1, x2, y2, me);
}
static jboolean h_MultiTouch4(JNIEnv* env, jobject self, jint action, jint count, jint x1, jint y1, jint x2, jint y2,
                              jint x3, jint y3, jint x4, jint y4, jobject me) {   // dipakai Java kalau Use2Touches = false
    (void)self; (void)count; (void)x1; (void)y1; (void)x2; (void)y2; (void)x3; (void)y3; (void)x4; (void)y4;
    MtFromJava(env, me, action);
    return JNI_TRUE;
}
static uint8_t mt_points[4 * 0x1C];                   // AND_TouchPoint Points[2] -> [4]
static void InstallMultiTouch(void* h) {
    g_AndTouch = (void (*)(int, int, int, int))Sym(h, "_Z14AND_TouchEventiiii");
    g_InsertEvent = (void (*)(void*))(g_base + 0x335044);   // NVEventInsertNewest (event di x0)
    if (!g_AndTouch || *(uint32_t*)(g_base + 0x335044) != 0xA9BE4FF4 || *(uint32_t*)(g_base + 0x335058) != 0xAA0003F3) {
        LOGW("LEWATI K1 sentuh 4 jari: antrean event berbeda"); g_skip++; return; }
    memcpy(mt_points, (void*)(g_base + 0x8B4EBC), 2 * 0x1C);
    memcpy(mt_points + 2 * 0x1C, mt_points + 0x1C, 0x1C);
    memcpy(mt_points + 3 * 0x1C, mt_points + 0x1C, 0x1C);
    static const Word w[] = {
        {0x320844, 0x321F03E0, 0x52800080},   // OS_PointerGetNumber: 4
        {0x320850, 0x7100081F, 0x7100101F},   // OS_PointerGetType: < 4
        {0x326FEC, 0x7100041F, 0x71000C1F},   // LIB_PointerGetCoordinates: <= 3
        {0x32706C, 0x7100041F, 0x71000C1F},   // LIB_PointerGetWheel
        {0x3270AC, 0x7100041F, 0x71000C1F},   // LIB_PointerDoubleClicked
        {0x327040, 0x7100051F, 0x71000D1F},   // LIB_PointerGetButton
    };
    const uint32_t oldN[4] = {0xD10103FF, 0xF9000BF5, 0xA9024FF4, 0xA9037BFD};
    const uint32_t oldM[4] = {0xD101C3FF, 0xF90013F9, 0xA9035FF8, 0xA90457F6};
    if (SetGotData("K1 sentuh 4 jari: data jari", 0x851D38, 0x8B4EBC, mt_points) &&
        HookHead("K1 sentuh 4 jari: baca event", 0x31EB04, oldN, (void*)h_NextEvent, (void**)&o_NextEvent) &&
        PatchWords("K1 sentuh 4 jari: batas pembaca", w, 6) &&
        HookHead("K1 sentuh 4 jari", 0x32A6D4, oldM, (void*)h_MultiTouch, (void**)&o_MultiTouch)) {
        uint32_t* t = (uint32_t*)TrampAlloc(16);
        intptr_t d = t ? (intptr_t)(uintptr_t)t - (intptr_t)(g_base + 0x32AB10) : 0;
        if (t && d >= -0x8000000 && d < 0x8000000) {
            TrampJump(t, (uintptr_t)h_MultiTouch4);
            FlushCode((uintptr_t)t, 16);
            Word j[1] = {{0x32AB10, 0x320003E0, 0x14000000u | ((uint32_t)(d >> 2) & 0x03FFFFFFu)}};
            PatchWords("K1 sentuh 4 jari: multiTouchEvent4", j, 1);
        }
    }
}

// ================================================================ Batch 40: lewati perjalanan misi dari JPatch (RusJJ)
// --- L1 BringBackTripSkip: tawaran "trip skip" versi PC. Logikanya masih ada di mobile (SetUpSkip, teleport, waktu
//     berjalan), tapi tombolnya tidak pernah dibaca. Dipakai widget 41 (tombol lewati cutscene, aslinya tak terlihat).
#define SKIP_WIDGET 41
static bool (*g_SkipCan)(void);      // CGameLogic::SkipCanBeActivated asli
static bool (*o_SkipCanHud)(void);   // pemanggil di CHud::Draw
static void (*o_SkipBtnDraw)(char*);
static void (*o_SkipBtnUpdate)(char*);
static void (*g_BtnDraw)(char*);
static bool (*g_IsReleasedS)(int, void*, int);
static void* (*g_FindTaskS)(void*, int);
static char* (*g_GetPadS)(int);
static void (*g_SetFadeColourS)(void*, uint8_t, uint8_t, uint8_t);
static void (*g_FadeS)(void*, float, int16_t);
static uint16_t* (*g_TextGetS)(void*, const char*);
static void (*g_SetHelpS)(const char*, uint16_t*, bool, bool, bool, uint32_t);
static void (*g_AddBigS)(uint16_t*, uint32_t, uint16_t);
#define g_widgetsS GAME_WIDGETS
static void** g_hudSprites;
static void* g_cameraS;
static void* g_textS;
static int* g_skipState;
static uint32_t* g_skipTimer;
static uint32_t g_skipFrame = 0xFFFFFF00u; // frame terakhir tawaran aktif

static bool SkipOffered(const char* w) {
    return *g_frameCounter - g_skipFrame < 2 && w == (char*)g_widgetsS[SKIP_WIDGET];
}
static bool h_SkipUpdate(void) {
    if (!g_SkipCan()) return false;
    char* w = (char*)g_widgetsS[SKIP_WIDGET];
    if (!w) return true;
    g_skipFrame = *g_frameCounter;
    // 0x2000 = tombol Back Android dihitung sebagai sentuhan; dimatikan supaya pause tidak ikut melewati perjalanan
    uint32_t* flags = (uint32_t*)(w + 0x8C);
    uint32_t back = *flags & 0x2000u;
    *flags &= ~0x2000u;
    bool hit = g_IsReleasedS(SKIP_WIDGET, NULL, 3);
    *flags |= back;
    if (!hit) return false;
    char* ped = (char*)g_FindPlayerPed(-1);
    char* intel = ped ? *(char**)(ped + 0x538) : NULL;
    if (!intel || g_FindTaskS(intel + 8, 704)) return true;
    *g_skipState = 2;
    *(uint16_t*)(g_GetPadS(0) + 0x110) |= 0x100; // dilepas lagi oleh UpdateSkip / ClearSkip
    g_SetFadeColourS(g_cameraS, 0, 0, 0);
    g_FadeS(g_cameraS, 2.5f, 0);
    *g_skipTimer = *g_timeMs + 3000;
    uint16_t* t = g_TextGetS(g_textS, "SKIP");
    if (t && *t) g_AddBigS(t, 4500, 1);
    return true;
}
static bool h_SkipCanHud(void) {
    bool r = o_SkipCanHud();
    if (r && !*(uint8_t*)(g_base + 0xC20E90)) { // sekali tiap tawaran
        static uint16_t own[64];
        uint16_t* t = g_TextGetS(g_textS, "SKIP_1"); // tidak ada di GXT mobile, kecuali ditambah mod teks
        if (!t || !*t) {
            static const char msg[] = "Tap the skip icon to skip the journey.";
            for (size_t i = 0; i < sizeof msg; i++) own[i] = (uint8_t)msg[i];
            t = own;
        }
        g_SetHelpS("SKIP_1", t, true, false, false, 0);
    }
    return r;
}
// Posisi bawaan menimpa ikon senjata (WIDGET_POSITION_PLAYER_INFO), jadi selama tawaran digeser ke kirinya.
static void h_SkipBtnUpdate(char* w) {
    if (!SkipOffered(w)) { o_SkipBtnUpdate(w); return; }
    float* pos = (float*)(w + 0x18);
    float x = pos[0], y = pos[1];
    pos[0] = 445.0f;
    pos[1] = 85.0f;
    o_SkipBtnUpdate(w);
    pos[0] = x;
    pos[1] = y;
}
static void h_SkipBtnDraw(char* w) {
    void* icon = g_hudSprites[5]; // "skipicon"
    if (!icon || !SkipOffered(w)) { o_SkipBtnDraw(w); return; }
    void** tex = (void**)(w + 0x10);
    void* old = *tex;
    *tex = icon;
    g_BtnDraw(w);
    *tex = old;
}
static void InstallTripSkip(void* h) {
    g_SkipCan = (bool (*)(void))(g_base + 0x3CF348);
    g_BtnDraw = (void (*)(char*))Sym(h, "_ZN13CWidgetButton4DrawEv");
    g_IsReleasedS = (bool (*)(int, void*, int))Sym(h, "_ZN15CTouchInterface10IsReleasedENS_9WidgetIDsEP9CVector2Di");
    g_FindTaskS = (void* (*)(void*, int))Sym(h, "_ZNK12CTaskManager20FindActiveTaskByTypeEi");
    g_GetPadS = (char* (*)(int))Sym(h, "_ZN4CPad6GetPadEi");
    g_SetFadeColourS = (void (*)(void*, uint8_t, uint8_t, uint8_t))Sym(h, "_ZN7CCamera13SetFadeColourEhhh");
    g_FadeS = (void (*)(void*, float, int16_t))Sym(h, "_ZN7CCamera4FadeEfs");
    g_TextGetS = (uint16_t* (*)(void*, const char*))Sym(h, "_ZN5CText3GetEPKc");
    g_SetHelpS = (void (*)(const char*, uint16_t*, bool, bool, bool, uint32_t))Sym(h, "_ZN4CHud14SetHelpMessageEPKcPtbbbj");
    g_AddBigS = (void (*)(uint16_t*, uint32_t, uint16_t))Sym(h, "_ZN9CMessages13AddBigMessageEPtjt");
    g_hudSprites = (void**)Sym(h, "_ZN4CHud7SpritesE");
    g_cameraS = Sym(h, "TheCamera");
    g_textS = Sym(h, "TheText");
    g_skipState = (int*)Sym(h, "_ZN10CGameLogic9SkipStateE");
    g_skipTimer = (uint32_t*)Sym(h, "_ZN10CGameLogic9SkipTimerE");
    if (!g_FindPlayerPed) g_FindPlayerPed = (void* (*)(int))Sym(h, "_Z13FindPlayerPedi");
    if (!g_frameCounter) g_frameCounter = (uint32_t*)Sym(h, "_ZN6CTimer14m_FrameCounterE");
    if (!g_timeMs) g_timeMs = (uint32_t*)Sym(h, "_ZN6CTimer22m_snTimeInMillisecondsE");
    if (!(g_BtnDraw && g_IsReleasedS && g_FindTaskS && g_GetPadS && g_SetFadeColourS && g_FadeS && g_TextGetS && g_SetHelpS &&
          g_AddBigS && g_widgetsS && g_hudSprites && g_cameraS && g_textS && g_skipState && g_skipTimer && g_FindPlayerPed &&
          g_frameCounter && g_timeMs)) { g_skip++; return; }
    // ikon & posisi dulu; tanpa itu tombolnya tak terlihat dan menimpa ikon senjata
    if (!HookSlot("L1 lewati perjalanan: ikon", 0x827A30, 0x3752CC, (void*)h_SkipBtnDraw, (void**)&o_SkipBtnDraw)) return;
    if (!HookSlot("L1 lewati perjalanan: posisi tombol", 0x827B10, 0x375248, (void*)h_SkipBtnUpdate, (void**)&o_SkipBtnUpdate)) return;
    if (!PatchB("L1 lewati perjalanan: tombol", 0x3CEA24, 0x14000249, (void*)h_SkipUpdate)) return;
    HookSlot("L1 lewati perjalanan: petunjuk", 0x848C48, 0x3CF348, (void*)h_SkipCanHud, (void**)&o_SkipCanHud);
}

// ================================================================ Batch 41: bug kecil dari paruh akhir JPatch (RusJJ)
// --- N1 FixSomeCoronasRendering: sprite corona yang masih di antrean digambar dulu sebelum state render diganti
static void* (*o_CoronaState)(int, void*);
static void (*g_FlushSprites)(void);
static void* h_CoronaState(int st, void* v) { g_FlushSprites(); return o_CoronaState(st, v); }

// --- N14 FixColoredVehicleLights: tekstur lampu kendaraan dari TXD lain (nama sama) juga dikenali sebagai lampu
static char** g_lightsTex;
__attribute__((visibility("hidden"))) uintptr_t fp_cl_yes, fp_cl_no;
__attribute__((visibility("hidden"))) uintptr_t fp_cl(const char* tex) {
    const char* on = *g_lightsTex;
    if (tex == on || (tex && on && !strcmp(tex + 0x20, on + 0x20))) return fp_cl_yes;
    return fp_cl_no;
}
extern char fp_cl_stub[];
__asm__(
    ".text\n"
    ".hidden fp_cl_stub\n"
    ".globl fp_cl_stub\n"
    "fp_cl_stub:\n"
    "  mov x0, x24\n"
    "  bl fp_cl\n"
    "  mov x16, x0\n"
    "  br x16\n");

// --- N15 MTA_FixIceFloor: ped tidak ikut terseret "licin" saat berjalan di atas objek
__attribute__((visibility("hidden"))) uintptr_t fp_ice_skip, fp_ice_go;
extern char fp_ice_stub[];
__asm__(
    ".text\n"
    ".hidden fp_ice_stub\n"
    ".globl fp_ice_stub\n"
    "fp_ice_stub:\n"
    // x19 = ped, x8 = entity pijakan (bukan NULL); s0..s7 dipakai kode setelahnya, jadi hanya register umum di sini
    "  ldr w9, [x19, #0x6AC]\n"
    "  cmp w9, #0\n"
    "  b.le 1f\n"
    "  ldr w9, [x19, #0x54C]\n"
    "  cmp w9, #0x36\n"
    "  b.ne 2f\n"
    "1: ldr w9, [x8, #0x64]\n"
    "  and w9, w9, #0xc\n"
    "  cmp w9, #4\n"
    "  b.eq 2f\n"
    "  adrp x16, fp_ice_go\n"
    "  ldr x16, [x16, :lo12:fp_ice_go]\n"
    "  br x16\n"
    "2: adrp x16, fp_ice_skip\n"
    "  ldr x16, [x16, :lo12:fp_ice_skip]\n"
    "  br x16\n");

// --- N16 SP_FixStoredCarBombs: bom yang dipasang di kendaraan tetap ada (dan tetap milik CJ) setelah disimpan di garasi
static char* (*o_RestoreCar)(char*);
static char* h_RestoreCar(char* sc) {
    char* car = o_RestoreCar(sc);
    if (!car) return car;
    uint8_t* bomb = (uint8_t*)car + 0x61A;
    if (*(int*)(car + 0x734) == 9) *bomb = (uint8_t)((*bomb & ~7u) | ((uint8_t)sc[0x39] & 7u)); // motor: aslinya tidak dipulihkan
    if ((*bomb & 7) && !*(void**)(car + 0x650)) *(void**)(car + 0x650) = g_FindPlayerPed(-1);
    return car;
}

static void InstallJPatchBatch16(void* h) {
    g_FlushSprites = (void (*)(void))Sym(h, "_ZN7CSprite17FlushSpriteBufferEv");
    if (g_FlushSprites) PatchBL("N1 sebagian corona tidak tergambar", 0x6C6300, 0x97ED6F10, (void*)h_CoronaState, (void**)&o_CoronaState);
    else g_skip++;
    {   static const Word w[] = {{0x6E8EB4, 0x321603E0, 0x52810000}, {0x6E8EB8, 0x321703E1, 0x52808001}, {0x6E8ED0, 0x321603E0, 0x52810000}, {0x6E8ED4, 0x321703E1, 0x52808001}};
        PatchWords("N2 pantulan cermin 2x lebih tajam", w, 4); }
    {   static const Word w[] = {{0x5C6F40, 0x54000301, 0xD503201F}, {0x653478, 0x54000061, 0xD503201F}, {0x653668, 0x54000461, 0xD503201F}, {0x654790, 0x54000BC1, 0xD503201F}, {0x41C8D8, 0x54000161, 0xD503201F}, {0x5C83D4, 0x54000041, 0xD503201F}, {0x5C3CAC, 0x54000041, 0xD503201F}};
        PatchWords("N3 target bidikan bebas juga dipakai di layar sentuh", w, 7); }
    {   static const Word w[] = {{0x6BD1C4, 0x1F051000, 0xD503201F}};
        PatchWords("N4 warna air sesuai cahaya", w, 1); }
    {   static const Word w[] = {{0x6D14D4, 0x7100793F, 0x71007D3F}};
        PatchWords("N5 objek di balik kaca (batas +1)", w, 1); }
    {   static const Word w[] = {{0x51D450, 0x2A1F03E1, 0x52801FE1}, {0x51D454, 0x2A1F03E2, 0x52801FE2}, {0x51D468, 0x2A1F03E3, 0x52801FE3}, {0x51D4A0, 0x2A1F03E1, 0x52801FE1}, {0x51D4A4, 0x2A1F03E2, 0x52801FE2}, {0x51D4A8, 0x2A1F03E3, 0x52801FE3}, {0x51D4D4, 0x2A1F03E1, 0x52801FE1}, {0x51D4D8, 0x2A1F03E2, 0x52801FE2}, {0x51D4DC, 0x2A1F03E3, 0x52801FE3}, {0x51D504, 0x2A1F03E1, 0x52801FE1}, {0x51D508, 0x2A1F03E2, 0x52801FE2}, {0x51D50C, 0x2A1F03E3, 0x52801FE3}};
        PatchWords("N6 warna garis tepi radar", w, 12); }
    {   static const Word w[] = {{0x69D698, 0xF942D268, 0x14000036}, {0x69D784, 0xF9001669, 0xD503201F}};
        PatchWords("N7 pesawat tidak hilang saat meledak", w, 2); }
    {   static const Word w[] = {{0x4D8764, 0x54000041, 0x5400004E}};
        PatchWords("N8 objek memudar tidak digambar dobel di pantulan", w, 1); }
    {   static const Word w[] = {{0x451234, 0x320003E2, 0x2A1F03E2}};
        PatchWords("N9 penjahat tidak menjerit saat kabur", w, 1); }
    {   static const Word w[] = {{0x38BF18, 0x12003EE8, 0x17FFFFEF}};
        PatchWords("N10 pantulan bangunan tidak terlewat", w, 1); }
    {   static const Word w[] = {{0x28602C, 0x36F80077, 0x37000073}, {0x286030, 0x37000053, 0x0A977EE9}, {0x286034, 0xB90A8517, 0xB90A8509}};
        PatchWords("N11 utang streaming tekstur", w, 3); }
    {   static const Word w[] = {{0x6C8D2C, 0x320003E8, 0x52800048}};
        PatchWords("N12 plat nomor halus", w, 1); }
    {   static const Word w[] = {{0x59C6FC, 0x340000F6, 0x34FFEC16}};
        PatchWords("N13 bayangan saat naik kendaraan", w, 1); }
    {   // N14
        g_lightsTex = *(char***)(g_base + 0x851A18);
        fp_cl_yes = g_base + 0x4600F8;
        fp_cl_no = g_base + 0x4600B8;
        const uint32_t old[4] = {0xB0001F88, 0xF9450D08, 0xF9400108, 0xEB08031F};
        if (g_lightsTex) PatchJump("N14 lampu kendaraan dari TXD lain", 0x4600A4, old, (void*)fp_cl_stub);
        else g_skip++;
    }
    {   // N15
        fp_ice_skip = g_base + 0x597E34;
        fp_ice_go = g_base + 0x597CFC;
        const uint32_t old[4] = {0xB9406509, 0x121E0529, 0x7100113F, 0x540009E0};
        PatchJump("N15 lantai licin saat berjalan di atas objek", 0x597CEC, old, (void*)fp_ice_stub);
    }
    {   // N16: 7 tempat memanggil CStoredCar::RestoreCar (dalam fungsi yang sama, jadi tidak lewat GOT)
        if (!g_FindPlayerPed) g_FindPlayerPed = (void* (*)(int))Sym(h, "_Z13FindPlayerPedi");
        Word w[] = {{0x3D8730, 0x9400050C, 0x94000000},
                    {0x3D8758, 0x94000502, 0x94000000},
                    {0x3D8780, 0x940004F8, 0x94000000},
                    {0x3D87A8, 0x940004EE, 0x94000000},
                    {0x3D8BB8, 0x940003EA, 0x94000000},
                    {0x3D8C0C, 0x940003D5, 0x94000000},
                    {0x3D8C60, 0x940003C0, 0x94000000}};
        uint32_t* t = g_FindPlayerPed ? (uint32_t*)TrampAlloc(16) : NULL;
        if (t) {
            TrampJump(t, (uintptr_t)h_RestoreCar);
            FlushCode((uintptr_t)t, 16);
            o_RestoreCar = (char* (*)(char*))(g_base + 0x3D9B60);
            for (int i = 0; i < 7; i++)
                w[i].value |= (uint32_t)(((intptr_t)(uintptr_t)t - (intptr_t)(g_base + w[i].off)) >> 2) & 0x03FFFFFFu;
            PatchWords("N16 bom di kendaraan yang disimpan di garasi", w, 7);
        } else g_skip++;
    }
}

// ================================================================ Batch 42: sisa bug dari JPatch (RusJJ)
// --- S1 PedsCatchingInFire: ped yang terlalu dekat dengan api di tanah ikut terbakar
static void (*o_ProcessFire)(char*);
static void* (*g_StartFireS)(void*, void*, void*, float, uint8_t, uint32_t, int8_t);
static void** g_pedPoolS;
static void* g_fireMgrS;
static void h_ProcessFire(char* fire) {
    char** pool = (char**)*g_pedPoolS;
    if (!(rand() & 3) && !*(void**)(fire + 0x10) && pool && pool[0]) { // api yang tidak menempel di entity
        char* player = (char*)g_FindPlayerPed(-1);
        const float* p = (const float*)(fire + 4);
        int n = *(int*)((char*)pool + 0x10);
        for (int i = 0; i < n; i++) {
            if (((int8_t*)pool[1])[i] < 0) continue; // slot kosong
            char* ped = pool[0] + (size_t)i * 0x9C8;
            if (ped == player) continue;
            if ((ped[0x585] & 1) && *(void**)(ped + 0x708)) continue; // di dalam kendaraan
            if (*(float*)(ped + 0x6AC) <= 0.0f) continue;              // sudah mati
            const char* m = *(char**)(ped + 0x18);
            const float* q = (const float*)(m ? m + 0x30 : ped + 8);
            float dx = p[0] - q[0], dy = p[1] - q[1], dz = p[2] - q[2];
            if (dx * dx + dy * dy + dz * dz < 1.2f) g_StartFireS(g_fireMgrS, ped, *(void**)(fire + 0x18), 0.8f, 1, 5000, 100);
        }
    }
    o_ProcessFire(fire);
}

// --- S3 CarExplosionBreaksGlass: kaca depan lepas saat mobil meledak
static void (*o_FuckCar)(char*, bool);
static void (*g_PopPanelS)(char*, int, int, bool);
static void h_FuckCar(char* dmg, bool keepWheels) {
    o_FuckCar(dmg, keepWheels);
    if (!keepWheels) g_PopPanelS(dmg - 0x758, 18, 4, false); // CDamageManager ada di dalam CAutomobile
}

// --- S5 SafeSaving: file simpanan ditulis ke .tmp dulu, baru menggantikan yang lama kalau berhasil
static bool (*o_GenericSave)(int);
static int (*o_FileOpenS)(int, void**, const char*, int);
static const char* g_storageRoot;
static char** g_basePath;
static bool g_saving, g_saveTmp;
static pthread_t g_saveThread;
static char g_savePath[600];
static int h_FileOpenS(int area, void** f, const char* name, int access) {
    if (!g_saving || g_saveTmp || !name || access != 1 || !pthread_equal(g_saveThread, pthread_self()))
        return o_FileOpenS(area, f, name, access);
    char tmp[300];
    if (snprintf(tmp, sizeof tmp, "%s.tmp", name) >= (int)sizeof tmp) return o_FileOpenS(area, f, name, access);
    // susunan path sama dengan OS_FileOpen: root + "/" + BasePath + nama
    const char* n = name;
    if (!strncmp(n, ".\\", 2)) n += 2;
    if (!strncmp(n, "./", 2)) n += 2;
    const char* base = *g_basePath ? *g_basePath : "";
    int len = snprintf(g_savePath, sizeof g_savePath - 8, "%s/%s%s", g_storageRoot, base, n);
    if (len <= 0 || len >= (int)sizeof g_savePath - 8) return o_FileOpenS(area, f, name, access);
    while (len > 0 && g_savePath[len - 1] == ' ') g_savePath[--len] = 0;
    for (char* c = g_savePath; *c; c++) if (*c == '\\') *c = '/';
    int r = o_FileOpenS(area, f, tmp, access);
    if (r == 0) g_saveTmp = true;
    return r;
}
static bool h_GenericSave(int a) {
    g_saveThread = pthread_self();
    g_saveTmp = false;
    g_saving = true;
    bool ok = o_GenericSave(a);
    g_saving = false;
    if (!g_saveTmp) return ok;
    g_saveTmp = false;
    char tmp[608];
    snprintf(tmp, sizeof tmp, "%s.tmp", g_savePath);
    if (!ok) { unlink(tmp); LOGW("S5 simpan gagal, file lama dipertahankan"); return false; }
    int fd = open(tmp, O_RDONLY | O_CLOEXEC);
    if (fd >= 0) { fsync(fd); close(fd); }
    if (rename(tmp, g_savePath) != 0) { LOGW("S5 gagal mengganti %s (errno %d)", g_savePath, errno); return false; }
    return true;
}

// --- S6 SafeSaving: simpan-saat-pause datang dari thread event; dijalankan di thread game (awal Idle)
static void (*o_IdleS)(void*, bool);
static int (*o_SaveForPause)(int, char*);
static int* g_rsQuit;
static pthread_mutex_t g_spLock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_spCv = PTHREAD_COND_INITIALIZER;
static pthread_t g_gameThread;
static atomic_bool g_haveGameThread, g_spWant;
static atomic_uint g_idleCount;
static bool g_spDone;
static int g_spType, g_spRes;
static char* g_spName;
static void GyTick(void);
static void h_IdleS(void* p, bool b) {
    GyTick();
    if (!atomic_load(&g_haveGameThread)) { g_gameThread = pthread_self(); atomic_store(&g_haveGameThread, true); }
    atomic_fetch_add(&g_idleCount, 1);
    if (atomic_load(&g_spWant)) {
        pthread_mutex_lock(&g_spLock);
        if (atomic_load(&g_spWant)) {
            atomic_store(&g_spWant, false);
            g_spRes = *g_rsQuit ? 0 : o_SaveForPause(g_spType, g_spName);
            g_spDone = true;
            pthread_cond_broadcast(&g_spCv);
        }
        pthread_mutex_unlock(&g_spLock);
    }
    o_IdleS(p, b);
}
static int h_SaveForPause(int type, char* name) {
    if (!atomic_load(&g_haveGameThread) || pthread_equal(g_gameThread, pthread_self())) return o_SaveForPause(type, name);
    if (*g_rsQuit) return 0;
    unsigned seen = atomic_load(&g_idleCount);
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_nsec += 500000000; ts.tv_sec += 1;
    if (ts.tv_nsec >= 1000000000) { ts.tv_nsec -= 1000000000; ts.tv_sec++; }
    pthread_mutex_lock(&g_spLock);
    g_spType = type; g_spName = name; g_spDone = false;
    atomic_store(&g_spWant, true);
    while (!g_spDone && pthread_cond_timedwait(&g_spCv, &g_spLock, &ts) == 0) {}
    bool done = g_spDone;
    int r = g_spRes;
    atomic_store(&g_spWant, false);
    pthread_mutex_unlock(&g_spLock);
    if (done) return r;
    // thread game memang sedang berhenti: aman disimpan dari sini. Kalau masih jalan, jangan (datanya sedang berubah).
    if (atomic_load(&g_idleCount) == seen && !*g_rsQuit) return o_SaveForPause(type, name);
    LOGW("S6 simpan saat pause dilewati: thread game sibuk");
    return 0;
}

// --- S7 Fix4GFiles: posisi file di atas 2 GB tidak dianggap negatif
static int (*o_fseek)(FILE*, long, int);
static int h_fseek(FILE* f, long off, int wh) {
    if (off < 0 && wh == SEEK_SET) off = (long)(uint32_t)off;
    return o_fseek(f, off, wh);
}

// --- S8 FixRenderTargetDeleteCulling: target render yang sedang aktif dilepas dulu sebelum dihapus
static void (*o_RTDelete)(void*);
static void (*g_RTSelect)(void*, bool);
static void** g_rtSelected;
static void h_RTDelete(void* t) {
    if (t && *g_rtSelected == t) g_RTSelect(NULL, false);
    o_RTDelete(t);
}

// --- S9 Re3_FreePlaceInObjectPool: pool objek penuh -> satu objek sementara (serpihan) dihapus untuk memberi tempat
static void* (*o_ObjectNew)(size_t);
static void (*g_WorldRemoveS)(void*);
static void** g_objPoolS;
static void* h_ObjectNew(size_t sz) {
    void* r = o_ObjectNew(sz);
    char** pool = (char**)*g_objPoolS;
    if (r || !pool || !pool[0]) return r;
    int n = *(int*)((char*)pool + 0x10);
    for (int i = 0; i < n; i++) {
        if (((int8_t*)pool[1])[i] < 0) continue;
        char* obj = pool[0] + (size_t)i * 0x220;
        if (obj[0x1A0] != 3) continue; // OBJECT_TEMPORARY
        g_WorldRemoveS(obj);
        ((void (***)(void*))obj)[0][1](obj); // destruktor + operator delete
        return o_ObjectNew(sz);
    }
    return NULL;
}

static void InstallJPatchBatch17(void* h) {
    if (!g_FindPlayerPed) g_FindPlayerPed = (void* (*)(int))Sym(h, "_Z13FindPlayerPedi");
    {   // S1
        g_StartFireS = (void* (*)(void*, void*, void*, float, uint8_t, uint32_t, int8_t))Sym(h, "_ZN12CFireManager9StartFireEP7CEntityS1_fhja");
        g_pedPoolS = (void**)Sym(h, "_ZN6CPools11ms_pPedPoolE");
        g_fireMgrS = Sym(h, "gFireManager");
        if (g_StartFireS && g_pedPoolS && g_fireMgrS && g_FindPlayerPed)
            PatchBL("S1 ped ikut terbakar di dekat api", 0x4D366C, 0x9400011A, (void*)h_ProcessFire, (void**)&o_ProcessFire);
        else g_skip++;
    }
    {   // S2 DontGiveCarHealthFromBurningPed
        static const Word w[] = {{0x4D3C40, 0xB9063509, 0xD503201F}};
        PatchWords("S2 ped terbakar tidak merusak mobil yang dinaiki", w, 1);
    }
    g_PopPanelS = (void (*)(char*, int, int, bool))Sym(h, "_ZN11CAutomobile8PopPanelEi7ePanelsb");
    if (g_PopPanelS) HookSlot("S3 kaca mobil pecah saat meledak", 0x845190, 0x690EAC, (void*)h_FuckCar, (void**)&o_FuckCar);
    else g_skip++;
    {   // S4 Skimmer20HandlingLittleFix
        static const Word w[] = {{0x554ED0, 0x32091BEA, 0x52A7E68A}, {0x554EDC, 0x290D27FF, 0x290D27E9}};
        PatchWords("S4 nilai roda bawaan pesawat & kapal (Skimmer)", w, 2);
    }
    {   // S5
        g_storageRoot = (const char*)Sym(h, "StorageRootBuffer");
        g_basePath = (char**)Sym(h, "BasePath");
        if (g_storageRoot && g_basePath) {
            if (HookSlot("S5 simpan aman: buka file", 0x848BC0, 0x31B7CC, (void*)h_FileOpenS, (void**)&o_FileOpenS))
                HookSlot("S5 simpan aman: ganti file lama setelah berhasil", 0x848770, 0x5743A4, (void*)h_GenericSave, (void**)&o_GenericSave);
        } else g_skip++;
    }
    {   // S6
        char* rs = (char*)Sym(h, "RsGlobal");
        g_rsQuit = rs ? (int*)(rs + 0x14) : NULL;
        const uint32_t old[4] = {0xA9BC5FF8, 0xA90157F6, 0xA9024FF4, 0xA9037BFD};
        if (g_rsQuit) {
            if (HookHead("S6 simpan saat pause: thread game", 0x4D8E60, old, (void*)h_IdleS, (void**)&o_IdleS))
                HookSlot("S6 simpan saat pause", 0x841168, 0x70A61C, (void*)h_SaveForPause, (void**)&o_SaveForPause);
        } else g_skip++;
    }
    HookSlot("S7 posisi file di atas 2 GB", 0x843BF8, 0, (void*)h_fseek, (void**)&o_fseek);
    g_RTSelect = (void (*)(void*, bool))Sym(h, "_ZN14RQRenderTarget6SelectEPS_b");
    g_rtSelected = (void**)Sym(h, "_ZN14RQRenderTarget8selectedE");
    if (g_RTSelect && g_rtSelected) HookSlot("S8 hapus target render yang sedang aktif", 0x8467E0, 0x266250, (void*)h_RTDelete, (void**)&o_RTDelete);
    else g_skip++;
    g_WorldRemoveS = (void (*)(void*))Sym(h, "_ZN6CWorld6RemoveEP7CEntity");
    g_objPoolS = (void**)Sym(h, "_ZN6CPools14ms_pObjectPoolE");
    if (g_WorldRemoveS && g_objPoolS) HookSlot("S9 pool objek penuh", 0x83FA78, 0x53C0C0, (void*)h_ObjectNew, (void**)&o_ObjectNew);
    else g_skip++;
    {   // S10 FixWindowsCullingWithHeadlights
        static const Word w[] = {{0x6B4B00, 0x321F03E1, 0x52800021}};
        PatchWords("S10 kaca mobil hilang satu sisi saat lampu menyala", w, 1);
    }
}

// ================================================================ Batch 43: fitur visual & bidik dari JPatch (RusJJ)
// --- Q1 EnableAnimatedTextures: animasi UV (air terjun, neon) dinyalakan. Versi mobile mematikannya dengan
//     Set360UVAnimHack(false), dan pembaca data animasi "param" salah 4 byte di 64-bit.
static void* (*o_UVApply1)(void*, void*);
static void (*o_UVApply2)(void*, void*);
static void h_UVApply(void* m, void* key) { ((void (*)(void*, void*))o_UVApply1)(m, (char*)key + 4); }

// --- Q2 ExtraPlaneAnimations: Stuntplane & Beagle punya sirip kedua yang tidak pernah ikut bergerak
static void (*o_PlanePreRender)(char*);
static void CopyFrameRot(char* car, uint32_t from, uint32_t to) {
    char* a = *(char**)(car + from);
    char* b = *(char**)(car + to);
    if (!a || !b) return;
    memcpy(b + 0x20, a + 0x20, 12); // right
    memcpy(b + 0x30, a + 0x30, 12); // up
    memcpy(b + 0x40, a + 0x40, 12); // at
    *(uint32_t*)(b + 0x2C) &= 0xFFFDFFFCu;
    Dirty(b);
}
static void h_PlanePreRender(char* p) {
    o_PlanePreRender(p);
    int model = *(int16_t*)(p + 0x32);
    if (model == 513) {        // Stuntplane
        CopyFrameRot(p, 0x898, 0x8B8);
        CopyFrameRot(p, 0x8A0, 0x8C0);
    } else if (model == 511) { // Beagle
        CopyFrameRot(p, 0x890, 0x8A8);
    }
}

// --- Q4 ExtendOpenTopVehicles: CJ di quad, gokart, Vortex, dan perahu terbuka ikut kehujanan
static bool (*o_OpenTopAuto)(char*);
static bool (*o_OpenTopBoat)(char*);
static bool h_OpenTopAuto(char* v) {
    int model = *(int16_t*)(v + 0x32);
    return *(int*)(v + 0x738) == 2 || model == 539 || model == 571 || o_OpenTopAuto(v);
}
static bool h_OpenTopBoat(char* v) {
    switch (*(int16_t*)(v + 0x32)) {
        case 446: case 452: case 472: case 484: case 493: return true; // Squalo, Speeder, Coastguard, Marquis, Jetmax
        default: return o_OpenTopBoat(v);
    }
}

// --- Q6 AreaEffectWeaponsCameraAim: penyembur api, semprotan, dan pemadam mengikuti arah kamera naik/turun
typedef struct { float x, y, z; } V3S;
static bool (*o_Using3rd)(char*);
static bool (*o_FireArea)(void*, void*, void*, void*, void*);
static long (*o_AimGunS)(void*, char*);
static void (*g_Find3rdS)(void*, float, V3S, V3S*, V3S*);
static char* g_cameraQ;
static bool g_areaFire, g_areaPitch;
static bool h_Using3rd(char* cam) { return (g_areaFire && *(uint16_t*)(cam + 0xE) == 4) || o_Using3rd(cam); }
static bool h_FireArea(void* w, void* who, void* pos, void* target, void* dir) {
    g_areaFire = who && !target && !dir && who == g_FindPlayerPed(-1);
    bool r = o_FireArea(w, who, pos, target, dir);
    g_areaFire = false;
    return r;
}
static long h_AimGunS(void* task, char* ped) {
    if (ped && ped == (char*)g_FindPlayerPed(-1) && *(char**)(ped + 0x540)) {
        float* pitch = (float*)(*(char**)(ped + 0x540) + 0x68);
        int wt = *(int*)(ped + 0x730 + *(int8_t*)(ped + 0x8DC) * 32);
        bool area = wt == 37 || wt == 41 || wt == 42;
        if (area && *(uint16_t*)(g_cameraQ + 0x186) == 4) {
            const char* m = *(char**)(ped + 0x18);
            V3S p = *(const V3S*)(m ? m + 0x30 : ped + 8), src = {0, 0, 0}, to = {0, 0, 0};
            p.z += 0.7f;
            g_Find3rdS(g_cameraQ, 20.0f, p, &src, &to);
            float dx = to.x - p.x, dy = to.y - p.y, d = sqrtf(dx * dx + dy * dy);
            if (d > 0.01f) { *pitch = -atan2f(to.z - p.z, d); g_areaPitch = true; }
        } else if (!area && g_areaPitch) {
            *pitch = 0.0f;
            g_areaPitch = false;
        }
    }
    return o_AimGunS(task, ped);
}

// --- Q7 MeleeLockOnAnyPed: tangan kosong & senjata pukul bisa mengunci ped mana saja, juga di mode bidik bebas
static bool (*o_FindLockOn)(char*);
#define g_aimMode ((int*)(GAME_SETTINGS + 0x100)) // 1 = bidik bebas
static bool h_FindLockOn(char* ped) {
    unsigned wt = *(unsigned*)(ped + 0x730 + *(int8_t*)(ped + 0x8DC) * 32);
    if (*g_aimMode != 1 || wt >= 16) return o_FindLockOn(ped);
    *g_aimMode = 0;
    bool r = o_FindLockOn(ped);
    *g_aimMode = 1;
    return r;
}

// --- Q8 WidgetHoldingMaxShift: batas geser jari saat menahan tombol mengikuti resolusi layar (aslinya 10 piksel)
static int* g_screenH;
__attribute__((visibility("hidden"))) uintptr_t fp_ws_ret;
__attribute__((visibility("hidden"))) float fp_ws_max(void) {
    float s = (float)*g_screenH / 480.0f;
    return 10.0f * (s > 1.0f ? s : 1.0f);
}
extern char fp_ws_stub[];
__asm__(
    ".text\n"
    ".hidden fp_ws_stub\n"
    ".globl fp_ws_stub\n"
    "fp_ws_stub:\n"
    "  str q0, [sp, #-32]!\n"
    "  str x0, [sp, #16]\n"
    "  bl fp_ws_max\n"
    "  fmov s8, s0\n"
    "  ldr x0, [sp, #16]\n"
    "  ldr q0, [sp], #32\n"
    "  lsl x8, x0, #3\n"
    "  ldr s1, [x20, x8]\n"
    "  fsub s0, s0, s1\n"
    "  adrp x16, fp_ws_ret\n"
    "  ldr x16, [x16, :lo12:fp_ws_ret]\n"
    "  br x16\n");

static void InstallJPatchBatch18(void* h) {
    if (!g_FindPlayerPed) g_FindPlayerPed = (void* (*)(int))Sym(h, "_Z13FindPlayerPedi");
    {   // Q1
        bool* run = (bool*)Sym(h, "RunUVAnim");
        static const Word w[] = {{0x25EE0C, 0x97FEFB4D, 0xD503201F}, {0x25EDC8, 0x97FEFB5E, 0xD503201F}, {0x25F5EC, 0x97FEF955, 0xD503201F}, {0x25F424, 0x540002C0, 0xD503201F}};
        if (run && PatchWords("Q1 tekstur animasi (air terjun, neon)", w, 4)) {
            *run = true;
            HookSlot("Q1 tekstur animasi: data", 0x850798, 0x25E568, (void*)h_UVApply, (void**)&o_UVApply1);
            HookSlot("Q1 tekstur animasi: tabel", 0x8522B8, 0x25E568, (void*)h_UVApply, (void**)&o_UVApply2);
        } else if (!run) g_skip++;
    }
    if (!g_FrameUpdate) g_FrameUpdate = (void* (*)(void*))Sym(h, "_Z20RwFrameUpdateObjectsP7RwFrame");
    HookSlot("Q2 sirip kedua Stuntplane & Beagle", 0x83C9F8, 0x69AA14, (void*)h_PlanePreRender, (void**)&o_PlanePreRender);
    {   // Q4
        static const Word w[] = {{0x59C7B0, 0x35000128, 0xD503201F}};
        if (HookSlot("Q4 kendaraan terbuka: perahu", 0x83C3E0, 0x68A794, (void*)h_OpenTopBoat, (void**)&o_OpenTopBoat) &&
            HookSlot("Q4 kendaraan terbuka: gokart", 0x83BC90, 0x670EC8, (void*)h_OpenTopAuto, (void**)&o_OpenTopAuto) &&
            HookSlot("Q4 kendaraan terbuka: Vortex", 0x83CAA8, 0x670EC8, (void*)h_OpenTopAuto, (void**)&o_OpenTopAuto) &&
            HookSlot("Q4 kendaraan terbuka: quad", 0x83CCF8, 0x670EC8, (void*)h_OpenTopAuto, (void**)&o_OpenTopAuto))
            PatchWords("Q4 kendaraan terbuka: CJ kehujanan", w, 1);
    }
    {   // Q5 PCHudColors
        static const Word w[] = {{0x252CE4, 0xD0002FE8, 0xD65F03C0}};
        PatchWords("Q5 warna HUD seperti PC", w, 1);
    }
    {   // Q6
        g_cameraQ = (char*)Sym(h, "TheCamera");
        g_Find3rdS = (void (*)(void*, float, V3S, V3S*, V3S*))Sym(h, "_ZN7CCamera28Find3rdPersonCamTargetVectorEf7CVectorRS0_S1_");
        if (g_cameraQ && g_Find3rdS && g_FindPlayerPed) {
            if (HookSlot("Q6 penyembur api ikut kamera: arah", 0x8484E0, 0x49FC78, (void*)h_Using3rd, (void**)&o_Using3rd) &&
                PatchBL("Q6 penyembur api ikut kamera: tembak", 0x700F88, 0x94000AA9, (void*)h_FireArea, (void**)&o_FireArea))
                PatchBL("Q6 penyembur api ikut kamera: pose", 0x5DEB48, 0x940000EB, (void*)h_AimGunS, (void**)&o_AimGunS);
        } else g_skip++;
    }
    {   // Q7
        static const Word w[] = {{0x654090, 0x34FFCD68, 0xD503201F}, {0x5C6430, 0x35000169, 0x1400000B}};
        if (HookSlot("Q7 kunci target jarak dekat: bidik bebas", 0x8410F0, 0x5C494C, (void*)h_FindLockOn, (void**)&o_FindLockOn))
            PatchWords("Q7 kunci target jarak dekat: semua ped", w, 2);
    }
    {   // Q8
        char* rs = (char*)Sym(h, "RsGlobal");
        g_screenH = rs ? (int*)(rs + 0xC) : NULL;
        fp_ws_ret = g_base + 0x371F54;
        const uint32_t old[4] = {0x1E249008, 0xD37DF008, 0xBC686A81, 0x1E213800};
        if (g_screenH) PatchJump("Q8 tahan tombol tidak lepas karena jari bergeser", 0x371F44, old, (void*)fp_ws_stub);
        else g_skip++;
    }
}

// ================================================================ Batch 44: kaki ped mengikuti permukaan (PedsIK) dari JPatch (RusJJ)
// Setelah CPed::PreRenderAfterTest, matriks tulang kaki (sudah dalam koordinat dunia) digeser: tanah dicari di bawah
// tiap kaki (tengah, tumit, ujung), lalu paha & betis diputar dengan IK dua tulang supaya telapak pas di tangga/lereng.
static void (*o_PedAfterTest)(char*);
static bool (*g_VertLine)(const float*, float, void*, void**, bool, bool, bool, bool, bool, bool, void*);
static char* g_cameraIK;
static float* g_stepIK;
#define IK_PEDS 48
typedef struct { char* ped; uint32_t time; float off[2]; float pole[2][3]; } IkState;
static IkState g_ik[IK_PEDS];

static float Dot3(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float Norm3(float* v) { // mengembalikan panjang asli
    float l = sqrtf(Dot3(v, v));
    if (l > 1e-4f) for (int i = 0; i < 3; i++) v[i] /= l;
    return l;
}
static void Cross3(const float* a, const float* b, float* o) {
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}
static float Clamp1(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
// Putar 3 sumbu matriks tulang dengan putaran terpendek dari arah 'a' ke arah 'b' (keduanya panjang 1).
static void RotateBone(float* m, const float* a, const float* b) {
    float ax[3];
    Cross3(a, b, ax);
    float s = Norm3(ax), c = Clamp1(Dot3(a, b), -1.0f, 1.0f);
    if (s <= 1e-4f) return;
    if (s > 1.0f) s = 1.0f;
    for (int r = 0; r < 3; r++) {
        float* v = m + r * 4;
        float k = Dot3(ax, v) * (1.0f - c), x[3];
        Cross3(ax, v, x);
        for (int i = 0; i < 3; i++) v[i] = v[i] * c + x[i] * s + ax[i] * k;
    }
}
static void SolveLeg(char* mats, int thigh, int calf, int foot, int toe, float off, const float* hips, float* pole) {
    if ((thigh | calf | foot) < 0) return;
    float* mt = (float*)(mats + thigh * 64);
    float* mc = (float*)(mats + calf * 64);
    float* mf = (float*)(mats + foot * 64);
    float *H = mt + 12, *K = mc + 12, *F = mf + 12, up[3], lo[3], dir[3], bend[3];
    for (int i = 0; i < 3; i++) { up[i] = K[i] - H[i]; lo[i] = F[i] - K[i]; }
    float a = Norm3(up), b = Norm3(lo);
    if (a < 0.05f || b < 0.05f) return;
    // tinggi kaki yang masih terjangkau tanpa meluruskan lutut sepenuhnya
    float dx = F[0] - H[0], dy = F[1] - H[1], reach = (a + b) * 0.99f, r2 = reach * reach - dx * dx - dy * dy;
    if (!(r2 > 0.0f)) return;
    float r = sqrtf(r2), z = F[2] + off, zmax = fmaxf(F[2], z), zmin = fminf(F[2], z);
    if (H[2] - r > zmax || H[2] + r < zmin) return;
    z = Clamp1(z, fmaxf(zmin, H[2] - r), fminf(zmax, H[2] + r));
    if (fabsf(z - F[2]) < 0.001f) return;
    dir[0] = dx; dir[1] = dy; dir[2] = z - H[2];
    float d = Norm3(dir);
    if (d < fabsf(a - b) + 0.02f || d < 0.05f) return;
    // arah tekukan lutut: dari pose animasi; kalau kaki hampir lurus, pakai arah terakhir
    float k = Dot3(up, dir) * a;
    for (int i = 0; i < 3; i++) bend[i] = up[i] * a - dir[i] * k;
    if (Norm3(bend) > a * 0.15f) memcpy(pole, bend, 12);
    else {
        k = Dot3(pole, dir);
        for (int i = 0; i < 3; i++) bend[i] = pole[i] - dir[i] * k;
        if (Norm3(bend) <= 0.001f) {
            Cross3(hips, dir, bend);
            if (Norm3(bend) <= 1e-4f) { bend[0] = bend[1] = 0.0f; bend[2] = 1.0f; }
        }
    }
    float ca = Clamp1((a * a + d * d - b * b) / (2.0f * a * d), -1.0f, 1.0f), sa = sqrtf(1.0f - ca * ca);
    float nk[3], nu[3], nl[3];
    for (int i = 0; i < 3; i++) { nu[i] = dir[i] * ca + bend[i] * sa; nk[i] = H[i] + nu[i] * a; }
    nl[0] = F[0] - nk[0]; nl[1] = F[1] - nk[1]; nl[2] = z - nk[2];
    Norm3(nu);
    Norm3(nl);
    RotateBone(mt, up, nu);
    RotateBone(mc, lo, nl);
    memcpy(K, nk, 12);
    if (toe >= 0) ((float*)(mats + toe * 64))[14] += z - F[2];
    F[2] = z;
}
static bool GroundAt(float x, float y, float top, float bottom, bool cars, float* z, float* normal) {
    float p[3] = {x, y, top}, cp[16] = {0};
    void* ent = NULL;
    if (!g_VertLine(p, bottom, cp, &ent, true, cars, false, true, false, false, NULL) || cp[6] < 0.7f) return false; // terlalu curam
    *z = cp[2];
    if (normal) memcpy(normal, cp + 4, 12);
    return true;
}
static void h_PedAfterTest(char* ped) {
    o_PedAfterTest(ped);
    uint64_t flags = *(uint64_t*)(ped + 0x584);
    if (!(flags & 1)) return;                                    // tidak berpijak
    if ((flags & 0x100) && *(void**)(ped + 0x708)) return;       // di kendaraan
    if (*(int*)(ped + 0x54C) == 55 || !*(void**)(ped + 0x20)) return; // mati / belum dimuat
    const char* cm = *(char**)(g_cameraIK + 0x18);
    const char* pm = *(char**)(ped + 0x18);
    const float* cam = (const float*)(cm ? cm + 0x30 : g_cameraIK + 8);
    const float* pos = (const float*)(pm ? pm + 0x30 : ped + 8);
    float dv[3] = {pos[0] - cam[0], pos[1] - cam[1], pos[2] - cam[2]}, dist2 = Dot3(dv, dv);
    if (dist2 > 625.0f) return;                                  // penuh sampai 15 m, memudar sampai 25 m
    float fade = dist2 > 225.0f ? (25.0f - sqrtf(dist2)) * 0.1f : 1.0f;
    void* hier = g_HierFromClump(*(void**)(ped + 0x20));
    char* mats = hier ? g_HierMatrices(hier) : NULL;
    if (!mats) return;
    static const int kBones[4][2] = {{41, 51}, {42, 52}, {43, 53}, {44, 54}}; // paha, betis, telapak, jari (kiri, kanan)
    int bone[4][2], root = g_HAnimIndex(hier, 0);
    for (int i = 0; i < 8; i++) bone[i >> 1][i & 1] = g_HAnimIndex(hier, kBones[i >> 1][i & 1]);
    if ((root | bone[0][0] | bone[0][1]) < 0) return;
#define BONE_POS(i) ((float*)(mats + (i) * 64 + 0x30))
    const float* rp = BONE_POS(root);
    float start[3] = {rp[0], rp[1], rp[2] + 0.25f}, cp[16] = {0};
    void* ent = NULL;
    if (!g_VertLine(start, rp[2] - 2.0f, cp, &ent, true, true, false, true, false, false, NULL)) return;
    bool cars = ent && (((uint8_t*)ent)[0x5A] & 7) == 2;
    float base = cp[2], hips[3];
    const float *hl = BONE_POS(bone[0][0]), *hr = BONE_POS(bone[0][1]);
    for (int i = 0; i < 3; i++) hips[i] = hl[i] - hr[i];
    if (Norm3(hips) < 1e-4f) { hips[0] = hips[1] = 0.0f; hips[2] = 1.0f; }

    uint32_t now = *g_timeMs;
    IkState* st = &g_ik[0];
    for (int i = 0; i < IK_PEDS; i++) {
        if (g_ik[i].ped == ped) { st = &g_ik[i]; break; }
        if ((int32_t)(g_ik[i].time - st->time) < 0) st = &g_ik[i]; // paling lama tidak dipakai
    }
    if (st->ped != ped || now - st->time > 1000) { memset(st, 0, sizeof *st); st->ped = ped; }
    st->time = now;

    bool duck = flags & 0x4000000;
    float maxUp = duck ? 0.05f : 0.35f, maxDown = duck ? 0.4f : 0.2f, top = base + maxUp, bottom = base - maxDown;
    float gz[2] = {0, 0}, n[2][3] = {{0, 0, 1}, {0, 0, 1}}, w[2] = {0, 0};
    bool ok[2] = {false, false};
    for (int i = 0; i < 2; i++)
        if (bone[2][i] >= 0) { const float* f = BONE_POS(bone[2][i]); ok[i] = GroundAt(f[0], f[1], top, bottom, cars, &gz[i], n[i]); }
    float low = ok[0] && ok[1] ? fmaxf(fminf(gz[0], gz[1]), base) : base;
    for (int i = 0; i < 2; i++) {
        if ((bone[0][i] | bone[1][i] | bone[2][i]) < 0) continue;
        const float* f = BONE_POS(bone[2][i]);
        w[i] = 1.0f - Clamp1((f[2] - low - 0.12f) * 4.0f, 0.0f, 1.0f); // kaki yang sedang diangkat dibiarkan
        if (w[i] <= 0.0f || !ok[i]) continue;
        float tx, ty;
        if (bone[3][i] >= 0) { const float* t = BONE_POS(bone[3][i]); tx = t[0] - f[0]; ty = t[1] - f[1]; }
        else { tx = -hips[1]; ty = hips[0]; }
        float l = sqrtf(tx * tx + ty * ty);
        if (l <= 0.001f) continue;
        tx *= 0.09f / l; ty *= 0.09f / l;
        float slope = (tx * n[i][0] + ty * n[i][1]) / n[i][2], mid = gz[i], z;
        // tumit lalu ujung kaki: kalau di sana ada undakan (bukan sekadar lereng), pakai yang lebih tinggi
        if (GroundAt(f[0] - tx, f[1] - ty, top, bottom, cars, &z, NULL) && z > gz[i] && z > mid + slope + 0.03f) gz[i] = z;
        if (GroundAt(f[0] + tx, f[1] + ty, top, bottom, cars, &z, NULL) && z > gz[i] && z > mid - slope + 0.03f) gz[i] = z;
    }
    if (ok[0] && ok[1]) low = fmaxf(fminf(gz[0], gz[1]), base);
    float t = Clamp1(*g_stepIK * 0.3f, 0.0f, 1.0f);
    for (int i = 0; i < 2; i++) {
        float want = ok[i] ? fade * w[i] * Clamp1(gz[i] - low, -maxDown, maxUp) : 0.0f;
        st->off[i] += t * (want - st->off[i]);
        SolveLeg(mats, bone[0][i], bone[1][i], bone[2][i], bone[3][i], st->off[i], hips, st->pole[i]);
    }
#undef BONE_POS
}

static void InstallPedsIK(void* h) {
    g_VertLine = (bool (*)(const float*, float, void*, void**, bool, bool, bool, bool, bool, bool, void*))
        Sym(h, "_ZN6CWorld19ProcessVerticalLineERK7CVectorfR9CColPointRP7CEntitybbbbbbP15CStoredCollPoly");
    g_cameraIK = (char*)Sym(h, "TheCamera");
    g_stepIK = (float*)Sym(h, "_ZN6CTimer12ms_fTimeStepE");
    if (!g_timeMs) g_timeMs = (uint32_t*)Sym(h, "_ZN6CTimer22m_snTimeInMillisecondsE");
    if (!g_HierFromClump) g_HierFromClump = (void* (*)(void*))Sym(h, "_Z29GetAnimHierarchyFromSkinClumpP7RpClump");
    if (!g_HierMatrices) g_HierMatrices = (char* (*)(void*))Sym(h, "_Z30RpHAnimHierarchyGetMatrixArrayP16RpHAnimHierarchy");
    if (!g_HAnimIndex) g_HAnimIndex = (int (*)(void*, int))Sym(h, "_Z17RpHAnimIDGetIndexP16RpHAnimHierarchyi");
    const uint32_t old[4] = {0xD10403FF, 0x6D063BEF, 0x6D0733ED, 0x6D082BEB};
    if (g_VertLine && g_cameraIK && g_stepIK && g_timeMs && g_HierFromClump && g_HierMatrices && g_HAnimIndex)
        HookHead("J1 kaki ped mengikuti permukaan", 0x59C254, old, (void*)h_PedAfterTest, (void**)&o_PedAfterTest);
    else g_skip++;
}

// ================================================================ Batch 45: jalan sambil membidik orang pertama dari JPatch (RusJJ)
// --- R1 1stPersonAimingWalking: di mobile joystick kiri dipakai membidik saat orang pertama (sniper, roket, kamera), jadi
//     CJ tidak bisa jalan. Joystick kembali untuk jalan; bidikan lewat usap layar seperti biasa.
static void InstallAimWalk(void* h) {
    static const Word w[] = {{0x4DCD6C, 0x37000280, 0xD503201F},
                               {0x4DCE00, 0x37000280, 0xD503201F},
                               {0x655334, 0x36100088, 0x14000004},
                               {0x4A4480, 0x36000C00, 0x14000060},
                               {0x4A433C, 0x36000380, 0x1400001C},
                               {0x4A55D8, 0x36000080, 0x14000004},
                               {0x4A5728, 0x36000120, 0x14000009},
                               {0x4A68C0, 0x360000C0, 0x14000006},
                               {0x4DFB54, 0x360000A0, 0x14000005},
                               {0x4DFF40, 0x360000A0, 0x14000005}};
    int* a = (int*)Sym(h, "ACQUIRED_FREEAIM_STATIC_LIM_A");
    int* b = (int*)Sym(h, "ACQUIRED_FREEAIM_STATIC_LIM_B");
    if (!a || !b) { g_skip++; return; }
    if (PatchWords("R1 jalan sambil membidik orang pertama", w, 10)) *a = *b = 0x7FFFFFFF; // .data, bisa ditulis
}

// ---------------------------------------------------------------- Batch 46 (v1.49): bidik dengan giroskop
// Logika JPatch (GyroscopeAiming_*): sebelum kamera bidik dihitung, sudutnya digeser menurut putaran HP.
// Bedanya: putaran dijumlah dari waktu tiap data sensor (bukan data terakhir x lama frame), jadi sama di fps berapa pun,
// dan sensornya hanya menyala saat membidik. Setelannya memakai slot MS_ReplayKit (sisa iPhone, tidak dipakai di Android),
// jadi ikut tersimpan di file setelan game dan tampil di menu asli maupun ModernUI.
enum { kGySlot = 36, kGyMax = 7 };
static const float kGySens[kGyMax + 1] = {0, 0.5f, 1, 1.5f, 2, 3, 4, 5};
static const char* const kGyKeys[kGyMax + 2] = {"FEM_OFF", "FP_GY1", "FP_GY2", "FP_GY3", "FP_GY4", "FP_GY5", "FP_GY6", "FP_GY7", ""};
static const char16_t* const kGyText[kGyMax + 1] = {u"Gyroscope Aiming", u"50%", u"100%", u"150%", u"200%", u"300%", u"400%", u"500%"};
typedef struct { const char* name; const char* const* values; int value, def, min, max; bool visible; int type; } GySetting; // MobileSettings::Setting
typedef struct { int def, min, max, type; const char* name; const char* const* values; bool force; } GySetup;             // SettingSetup
_Static_assert(sizeof(GySetting) == 40 && sizeof(GySetup) == 40, "ukuran setelan");

#define g_gySet ((GySetting*)GAME_SETTINGS)
static const unsigned* g_gyFrameNo;
static int (*g_gyOrient)(void);
static void* (*g_gyNew)(size_t);
static void (*g_gyAddItem)(void*, void*);
static uintptr_t g_gyRowVt;

static ASensorManager* g_gyMgr;
static const ASensor* g_gySensor;
static ASensorEventQueue* g_gyQueue;
static bool g_gyLooked, g_gyOpened, g_gyOn;
static int64_t g_gyUse, g_gyRotAt, g_gyLast; // ms, ms, waktu data terakhir (ns)
static int g_gyRot;
static unsigned g_gySeen;
static float g_gyYaw, g_gyPitch;

static int64_t GyNow(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000LL + t.tv_nsec / 1000000; }

static bool GyHas(void) {
    if (!g_gyLooked) {
        g_gyLooked = true;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        g_gyMgr = ASensorManager_getInstance(); // versi baru butuh Android 8, yang lama masih jalan di semua versi
#pragma clang diagnostic pop
        g_gySensor = g_gyMgr ? ASensorManager_getDefaultSensor(g_gyMgr, ASENSOR_TYPE_GYROSCOPE) : NULL;
        LOGI("Y1 giroskop: %s", g_gySensor ? ASensor_getName(g_gySensor) : "HP ini tidak punya, baris menunya tidak ditampilkan");
    }
    return g_gySensor != NULL;
}

// Putaran HP (sumbu HP) menjadi putaran kamera menurut arah layar: yaw + = kiri, pitch + = atas.
static void GyMap(int rot, float x, float y, float* yaw, float* pitch) {
    switch (rot) {
    case 0: *yaw = y; *pitch = x; break;
    case 2: *yaw = -y; *pitch = -x; break;
    case 3: *yaw = -x; *pitch = y; break;
    default: *yaw = x; *pitch = -y; break;
    }
}
// Satu data sensor: tambah putaran sejak data sebelumnya. Getaran di bawah 0,02 rad/dtk diperhalus.
static void GyAdd(int64_t ts, float x, float y) {
    float dt = g_gyLast ? (float)(ts - g_gyLast) * 1e-9f : 0;
    g_gyLast = ts;
    if (!(dt > 0) || dt > 0.1f || !isfinite(x) || !isfinite(y)) return;
    float m = sqrtf(x * x + y * y), k = m < 0.02f ? m / 0.02f : 1, yaw, pitch;
    GyMap(g_gyRot, x, y, &yaw, &pitch);
    g_gyYaw += yaw * k * dt;
    g_gyPitch += pitch * k * dt;
}

static void GyOff(void) {
    if (!g_gyOn) return;
    ASensorEventQueue_disableSensor(g_gyQueue, g_gySensor);
    g_gyOn = false;
}
// Tiap frame (juga di menu): matikan sensor kalau sudah 1 detik tidak membidik.
static void GyTick(void) { if (g_gyOn && GyNow() - g_gyUse > 1000) GyOff(); }

// Putaran sejak frame sebelumnya (radian, sudah dikali sensitivitas). false = tidak dipakai.
static bool GyRead(float* yaw, float* pitch) {
    int v = g_gySet[kGySlot].value;
    if (v < 1 || v > kGyMax || !GyHas()) return false;
    int64_t now = GyNow();
    if (!g_gyOpened) {
        g_gyOpened = true;
        ALooper* lp = ALooper_prepare(ALOOPER_PREPARE_ALLOW_NON_CALLBACKS);
        g_gyQueue = lp ? ASensorManager_createEventQueue(g_gyMgr, lp, 1, NULL, NULL) : NULL;
        if (!g_gyQueue) LOGW("Y1 giroskop: antrean sensor gagal dibuat");
    }
    if (!g_gyQueue) return false;
    if (*g_gyFrameNo != g_gySeen || !g_gyOn) {
        bool fresh = !g_gyOn || now - g_gyUse > 250;
        g_gySeen = *g_gyFrameNo;
        if (!g_gyOn) {
            if (ASensorEventQueue_enableSensor(g_gyQueue, g_gySensor) < 0) return false;
            int us = ASensor_getMinDelay(g_gySensor);
            if (us < 8333) us = 8333; // 120 Hz: di bawah batas Android 12 tanpa izin khusus
            if (ASensorEventQueue_setEventRate(g_gyQueue, g_gySensor, us) < 0) ASensorEventQueue_setEventRate(g_gyQueue, g_gySensor, 20000);
            g_gyOn = true;
        }
        if (fresh || now - g_gyRotAt > 500) { g_gyRot = g_gyOrient(); g_gyRotAt = now; }
        g_gyUse = now;
        g_gyYaw = g_gyPitch = 0;
        ASensorEvent e[8];
        ssize_t n;
        while ((n = ASensorEventQueue_getEvents(g_gyQueue, e, 8)) > 0)
            for (ssize_t i = 0; i < n; i++)
                if (e[i].type == ASENSOR_TYPE_GYROSCOPE) GyAdd(e[i].timestamp, e[i].data[0], e[i].data[1]);
        if (fresh) g_gyYaw = g_gyPitch = 0; // sisa dari bidikan sebelumnya tidak dipakai
    }
    *yaw = g_gyYaw * kGySens[v];
    *pitch = g_gyPitch * kGySens[v];
    return true;
}

typedef void (*GyCam_t)(char*, const float*, float, float, float);
static GyCam_t o_GyCam1, o_GyCam3;
static void GyFirst(char* cam) { // orang pertama: makin diperbesar makin halus, sama seperti JPatch
    float yaw, pitch;
    if (!GyRead(&yaw, &pitch)) return;
    float z = *(float*)(cam + 0x8C) / 70.0f;
    if (!(z > 0.2f)) z = 0.2f;
    *(float*)(cam + 0x94) += yaw * z;
    *(float*)(cam + 0x84) += pitch * z;
}
static void h_GyCam1(char* cam, const float* target, float a, float b, float c) { // sniper, kamera, minigun heli
    GyFirst(cam);
    o_GyCam1(cam, target, a, b, c);
}
static void (*o_GyRocket)(char*, const float*, float, float, float, bool);
static void h_GyRocket(char* cam, const float* target, float a, float b, float c, bool heat) { // peluncur roket (tidak ada di JPatch)
    GyFirst(cam);
    o_GyRocket(cam, target, a, b, c, heat);
}
static void (*g_mgPull)(char*, char*); // bidikan menempel (batch 65)
static void h_GyCam3(char* cam, const float* target, float a, float b, float c) { // orang ketiga
    char* ped = (char*)g_FindPlayerPed(-1);
    float yaw, pitch;
    // tangan kosong, atau sedang mengunci target: kamera diatur game
    if (ped && *(int*)(ped + *(signed char*)(ped + 0x8DC) * 32 + 0x730) && !*(void**)(ped + 0x8E0) && GyRead(&yaw, &pitch)) {
        *(float*)(cam + 0x94) += yaw;
        *(float*)(cam + 0x84) += pitch;
    }
    if (ped && g_mgPull) g_mgPull(cam, ped);
    o_GyCam3(cam, target, a, b, c);
}

static const uint16_t* (*o_GyText)(void*, const char*);
static const uint16_t* h_GyText(void* self, const char* key) {
    if (key && key[0] == 'F' && key[1] == 'P' && key[2] == '_' && key[3] == 'G' && key[4] == 'Y') {
        if (key[5] == 'R') return (const uint16_t*)kGyText[0];
        if (key[5] >= '1' && key[5] <= '0' + kGyMax) return (const uint16_t*)kGyText[key[5] - '0'];
    }
    if (key && key[0] == 'F' && key[1] == 'P' && key[2] == '_') { // batch 65
        if (!strcmp(key + 3, "AIM")) return (const uint16_t*)u"Aim Assist";
        if (!strcmp(key + 3, "QKE")) return (const uint16_t*)u"Earthquakes";
    }
    return o_GyText(self, key);
}

static void GySlotSetup(void) {
    GySetting* s = &g_gySet[kGySlot];
    s->name = "FP_GYR"; s->values = kGyKeys;
    s->def = s->min = 0; s->max = kGyMax; s->type = 0; s->visible = true;
    if (s->value < 0 || s->value > kGyMax) s->value = 0;
}
static void (*o_GyControls)(char*);
static void (*g_mgRow)(char*); // batch 65
static void h_GyControls(char* scr) { // ControlsScreen: tambah satu baris, tepat di atas "kembalikan ke bawaan"
    o_GyControls(scr);
    if (g_mgRow) g_mgRow(scr);
    if (!GyHas()) return;
    GySlotSetup();
    char* r = (char*)g_gyNew(0x28);
    if (!r) return;
    memset(r, 0, 0x28);
    *(uintptr_t*)r = g_gyRowVt;
    *(const char**)(r + 8) = g_gySet[kGySlot].name;
    *(int*)(r + 0x10) = kGySlot;
    g_gyAddItem(scr, r);
    int n = *(int*)(scr + 0x24);
    void** list = *(void***)(scr + 0x28);
    if (n >= 2) { void* t = list[n - 1]; list[n - 1] = list[n - 2]; list[n - 2] = t; }
}

static void InstallGyro(void* h) {
    static const uint32_t old[4] = {0xA9BE4FF4, 0xA9017BFD, 0x910043FD, 0xAA0103F4};
    static const Word rec[] = {{0x3872C8, 0xB945B108, 0x2A1F03E8}, {0x3873AC, 0xB945B108, 0x2A1F03E8}}; // rekam layar iOS: selalu mati
    GySetup* setup = (GySetup*)Sym(h, "setupValues");
    g_gyFrameNo = (const unsigned*)Sym(h, "_ZN6CTimer14m_FrameCounterE");
    g_gyOrient = (int (*)(void))Sym(h, "_Z21NVEventGetOrientationv");
    g_gyNew = (void* (*)(size_t))Sym(h, "_Znwm");
    g_gyAddItem = (void (*)(void*, void*))Sym(h, "_ZN12SelectScreen7AddItemEPNS_13MenuSelectionE");
    g_gyRowVt = (uintptr_t)Sym(h, "_ZTVN12SelectScreen16SettingSelectionE");
    if (!g_FindPlayerPed) g_FindPlayerPed = (void* (*)(int))Sym(h, "_Z13FindPlayerPedi");
    if (!g_gySet || !setup || !g_gyFrameNo || !g_gyOrient || !g_gyNew || !g_gyAddItem || !g_gyRowVt || !g_FindPlayerPed) { g_skip++; return; }
    g_gyRowVt += 16;
    if (!PatchWords("Y1 giroskop: slot setelan", rec, 2)) return;
    // nama baris: di awal fungsi supaya ModernUI (memanggil langsung) ikut dapat. Kalau sudah di-hook mod lain, lewat GOT.
    const bool head = !memcmp((void*)(g_base + 0x66DB9C), old, 16);
    if (!(head ? HookHead("Y1 giroskop: teks menu", 0x66DB9C, old, (void*)h_GyText, (void**)&o_GyText)
               : HookSlot("Y1 giroskop: teks menu", 0x83DC48, 0x66DB9C, (void*)h_GyText, (void**)&o_GyText))) return;
    GySetup* s = &setup[kGySlot]; // .data: dibaca MobileSettings::Initialize
    s->def = s->min = 0; s->max = kGyMax; s->type = 0; s->name = "FP_GYR"; s->values = kGyKeys; s->force = false;
    if (g_gySet[kGySlot].name) GySlotSetup(); // sudah telanjur diisi game
    HookSlot("Y1 giroskop: baris di layar Controls", 0x849AD0, 0x35AE0C, (void*)h_GyControls, (void**)&o_GyControls);
    PatchBL("Y1 giroskop: bidik orang pertama", 0x49F7AC, 0x940011BF, (void*)h_GyCam1, (void**)&o_GyCam1);
    PatchBL("Y1 giroskop: roket", 0x49F824, 0x94001718, (void*)h_GyRocket, (void**)&o_GyRocket);
    PatchBL("Y1 giroskop: roket pelacak", 0x49F8EC, 0x940016E6, (void*)h_GyRocket, (void**)&o_GyRocket);
    PatchBL("Y1 giroskop: bidik orang ketiga", 0x49F7D0, 0x940018CD, (void*)h_GyCam3, (void**)&o_GyCam3);
}

// ---------------------------------------------------------------- Batch 47 (v1.50): kamera idle, zoom, nozzle Hydra, rangka ped
// --- Y2 IdleCamera: CIdleCam masih utuh di mobile, tapi IsItTimeForIdleCam selalu false. Dijalankan sendiri setelah
// kamera belakang CJ selesai dihitung. Hitungan diamnya (idleTickerFrames, ms) masih diisi game: CJ berdiri diam, tanpa
// kamera skrip. Sentuhan layar tidak pernah tercatat di sana, jadi dicek langsung (JPatch tidak).
static char* g_idle;      // gIdleCam
static char* g_idleEv;    // g_InterestingEvents
static int* g_idleCiney;  // gbCineyCamProcessedOnFrame: HUD & radar disembunyikan game kalau sama dengan frame ini
static const bool* g_idleTouch; // CTouchInterface::m_bTouchDown[4]
static char* (*g_idlePad)(int);
static void (*g_idleReset)(void*, bool);
static void (*g_idleSetTarget)(void*, void*);
static void (*g_idleRun)(void*);
static const uint32_t* g_idleMs;
static void (*o_IdleFollow)(char*, const float*, float, float, float, bool);
static bool g_idleOn;
static void h_IdleFollow(char* cam, const float* target, float a, float b, float c, bool d) {
    o_IdleFollow(cam, target, a, b, c, d);
    int* ticker = (int*)(g_idle + 0x98);
    const char* pad = g_idlePad(0);
    if (g_idleTouch[0] || g_idleTouch[1] || g_idleTouch[2] || g_idleTouch[3] || (pad && *(const uint16_t*)(pad + 0x110))) *ticker = 0;
    void* ped = g_FindPlayerPed(-1);
    if (*ticker < 90000 || !ped) { g_idleOn = false; return; }
    const int frame = (int)*g_gyFrameNo;
    g_idleEv[0x14C] |= 1; // kejadian menarik di sekitar mulai dicatat
    *(char**)(g_idle + 0xA0) = cam;
    if (!g_idleOn) {
        g_idleOn = true;
        g_idleReset(g_idle, false);
        *(float*)(g_idle + 0x30) = (float)*g_idleMs;
        g_idleSetTarget(g_idle, ped);
        g_idle[0x7C] = 1;
    }
    *(int*)(g_idle + 0x34) = frame;
    g_idleRun(g_idle);
    *g_idleCiney = frame;
}
static void (*o_IdleDrawAll)(bool);
static void h_IdleDrawAll(bool afterFade) { // tombol layar ikut disembunyikan
    if (*g_idleCiney != (int)*g_gyFrameNo) o_IdleDrawAll(afterFade);
}

// --- Y5 SP_StreamingMemoryBug: RunUVAnim (dinyalakan terus oleh Q1) membuat rangka awal ped/objek ber-skin diisi
// alamat data, bukan pose. Dimatikan selama modelnya dibuat.
static bool* g_uvRun;
static void* (*o_ClumpCreate)(void*);
static void* h_ClumpCreate(void* mi) {
    bool old = *g_uvRun;
    *g_uvRun = false;
    void* r = o_ClumpCreate(mi);
    *g_uvRun = old;
    return r;
}

static void InstallIdle(void* h) {
    if (!g_FindPlayerPed) g_FindPlayerPed = (void* (*)(int))Sym(h, "_Z13FindPlayerPedi");
    if (!g_gyFrameNo) g_gyFrameNo = (const unsigned*)Sym(h, "_ZN6CTimer14m_FrameCounterE");
    g_idle = (char*)Sym(h, "gIdleCam");
    g_idleEv = (char*)Sym(h, "g_InterestingEvents");
    g_idleCiney = (int*)Sym(h, "gbCineyCamProcessedOnFrame");
    g_idleTouch = (const bool*)Sym(h, "_ZN15CTouchInterface12m_bTouchDownE");
    g_idlePad = (char* (*)(int))Sym(h, "_ZN4CPad6GetPadEi");
    g_idleReset = (void (*)(void*, bool))Sym(h, "_ZN8CIdleCam5ResetEb");
    g_idleSetTarget = (void (*)(void*, void*))Sym(h, "_ZN8CIdleCam9SetTargetEP7CEntity");
    g_idleRun = (void (*)(void*))Sym(h, "_ZN8CIdleCam3RunEv");
    g_idleMs = (const uint32_t*)Sym(h, "_ZN6CTimer22m_snTimeInMillisecondsE");
    if (g_FindPlayerPed && g_gyFrameNo && g_idle && g_idleEv && g_idleCiney && g_idleTouch && g_idlePad && g_idleReset &&
        g_idleSetTarget && g_idleRun && g_idleMs) {
        if (PatchBL("Y2 kamera idle", 0x49F7F0, 0x94000AB2, (void*)h_IdleFollow, (void**)&o_IdleFollow))
            HookSlot("Y2 kamera idle: tombol layar", 0x83D9A0, 0x36FB00, (void*)h_IdleDrawAll, (void**)&o_IdleDrawAll);
    } else g_skip++;

    const float* asp = (const float*)Sym(h, "_ZN5CDraw15ms_fAspectRatioE");
    g_zoomIs1st = (bool (*)(void*))Sym(h, "_ZN7CCamera24Using1stPersonWeaponModeEv");
    g_zoomCam = Sym(h, "TheCamera");
    if (asp && g_zoomIs1st && g_zoomCam && o_SetFOV) { g_zoomAspect = asp; LOGI("OK Y3 zoom orang pertama di layar lebar"); g_ok++; } // lewat hook Z1
    else { LOGW("LEWATI Y3 zoom orang pertama: hook Z1 tidak terpasang"); g_skip++; }

    const int16_t* lim = (const int16_t*)Sym(h, "_ZN6CPlane27HARRIER_NOZZLE_ROTATE_LIMITE");
    if (!g_timeStep) g_timeStep = (float*)Sym(h, "_ZN6CTimer12ms_fTimeStepE");
    if (lim && g_timeStep && o_PlaneCtrl) { g_nozLimit = lim; LOGI("OK Y4 nozzle Hydra manual"); g_ok++; } // lewat hook G9
    else { LOGW("LEWATI Y4 nozzle Hydra manual: hook G9 tidak terpasang"); g_skip++; }

    static const uint32_t old[4] = {0xF81D0FF5, 0xA9014FF4, 0xA9027BFD, 0x910083FD};
    g_uvRun = (bool*)Sym(h, "RunUVAnim");
    if (g_uvRun) HookHead("Y5 rangka awal ped", 0x45BAF0, old, (void*)h_ClumpCreate, (void**)&o_ClumpCreate);
    else g_skip++;
}

// ================================================================ Batch 48 (v1.51): FPS tinggi (60/90/120)
// Game ini ditulis untuk 30 FPS: banyak hal dihitung sekali per frame, jadi berubah kalau FPS naik. Titiknya dari JPatch
// (RusJJ) dan sa_modern (Almamu, GPLv3). Caranya: konstanta "per frame" di kode game diganti nilai yang dihitung ulang
// tiap frame untuk lama frame saat itu (k = lama frame / frame 30 FPS). Di 30 FPS k = 1, jadi hasilnya sama persis.
enum { V_K, V_N2, V_P5, V_C4K, V_D99, V_D98, V_D97, V_D95, V_D92, V_D90, V_N1090, V_P1090, V_TURN, V_P3E3, V_P1E3, V_N1E3, V_P3E1,
       V_P09, V_N07, V_N25, V_TS, V_N10K, V_TAP, V_DROWN, V_MS, V_MSFULL,
       V_TICK, V_FCT, V_TS30, V_GRAV, V_50K, V_COUNT };
typedef union { float f; uint32_t u; } FpVal;
typedef struct { uint32_t off, expect; int n; uint32_t code[7]; int8_t var[7]; } FpSite;
static const FpSite kFpSites[] = {
    {0x4E21B0, 0xBD44CD01, 1, {0x1C000001}, {V_D99}},
    {0x67D124, 0xBD494520, 1, {0x1C000000}, {V_D90}},
    {0x67D13C, 0xBD494523, 1, {0x1C000003}, {V_D90}},
    {0x67D134, 0xBD438D22, 1, {0x1C000002}, {V_N1090}},
    {0x677338, 0xBD455900, 1, {0x1C000000}, {V_TURN}},
    {0x684344, 0xBD4C6501, 1, {0x1C000001}, {V_D95}},
    {0x684A24, 0xBD4C6501, 1, {0x1C000001}, {V_D95}},
    {0x677B3C, 0xBD4C6521, 1, {0x1C000001}, {V_D95}},
    {0x677BE0, 0xBD4C6541, 1, {0x1C000001}, {V_D95}},
    {0x68AB48, 0xBD4C6501, 1, {0x1C000001}, {V_D95}},
    {0x68BBAC, 0xBD4C6501, 1, {0x1C000001}, {V_D95}},
    {0x68BFB8, 0xBD4C6502, 1, {0x1C000002}, {V_D95}},
    {0x69AAA4, 0xBD4C6508, 1, {0x1C000008}, {V_D95}},
    {0x684354, 0x1E222800, 2, {0x1C000001, 0x1F010800}, {V_K, -1}},
    {0x68DB08, 0xBD451521, 1, {0x1C000001}, {V_P1090}},
    {0x68E168, 0xBD4C6521, 1, {0x1C000001}, {V_D95}},
    {0x694AF8, 0xBD4C1D01, 1, {0x1C000001}, {V_P3E3}},
    {0x694B50, 0xBD41E101, 1, {0x1C000001}, {V_P1E3}},
    {0x6A8F30, 0xBD494503, 1, {0x1C000003}, {V_D90}},
    {0x6A8FC0, 0xBD494503, 1, {0x1C000003}, {V_D90}},
    {0x6A9050, 0xBD494503, 1, {0x1C000003}, {V_D90}},
    {0x6A8FC8, 0x528CCCC8, 1, {0x18000008}, {V_D90}},
    {0x6A8FCC, 0x72A7ECC8, 0, {0}, {0}},
    {0x6A9054, 0x528CCCC8, 1, {0x18000008}, {V_D90}},
    {0x6A9058, 0x72A7ECC8, 0, {0}, {0}},
    {0x6912DC, 0xBD41E102, 1, {0x1C000002}, {V_P1E3}},
    {0x691318, 0xBD48BD00, 1, {0x1C000000}, {V_D98}},
    {0x691380, 0xBD4D5104, 1, {0x1C000004}, {V_D92}},
    {0x691444, 0xBD4C2100, 1, {0x1C000000}, {V_D97}},
    {0x69147C, 0x1E212801, 2, {0x1C000002, 0x1F020401}, {V_K, -1}},
    {0x671260, 0x1E301001, 1, {0x1C000001}, {V_N2}},
    {0x691EAC, 0x1E221002, 1, {0x1C000002}, {V_C4K}},
    {0x6740B8, 0xBD43A923, 1, {0x1C000003}, {V_N1E3}},
    {0x48B39C, 0xBD431522, 1, {0x1C000002}, {V_P09}},
    {0x48B3C4, 0xBD431522, 1, {0x1C000002}, {V_P09}},
    {0x48B3EC, 0xBD431522, 1, {0x1C000002}, {V_P09}},
    {0x48B4E8, 0xBD431522, 1, {0x1C000002}, {V_P09}},
    {0x48B510, 0xBD431522, 1, {0x1C000002}, {V_P09}},
    {0x48B400, 0xBD455522, 1, {0x1C000002}, {V_N07}},
    {0x48B468, 0xBD455522, 1, {0x1C000002}, {V_N07}},
    {0x48B494, 0xBD455522, 1, {0x1C000002}, {V_N07}},
    {0x48B524, 0xBD455522, 1, {0x1C000002}, {V_N07}},
    {0x48B5E0, 0xBD455522, 1, {0x1C000002}, {V_N07}},
    {0x48E140, 0x1E3A1000, 1, {0x1C000000}, {V_N25}},
    {0x48DD38, 0x1E282841, 2, {0x1C000001, 0x1E212841}, {V_K, -1}},
    {0x4BB900, 0x1E229001, 1, {0x1C000001}, {V_P5}},
    {0x49FBFC, 0x1E296910, 1, {0x1C000010}, {V_TS}},
    {0x6C2A8C, 0xBD41E101, 1, {0x1C000001}, {V_P1E3}},
    {0x6C2AB4, 0xBD490124, 1, {0x1C000004}, {V_P3E1}},
    {0x3B1768, 0x1E349000, 1, {0x1C000000}, {V_N10K}},
    {0x5C3070, 0x1E380003, 7, {0x1C000001, 0x1E212800, 0x1E380003, 0x1E220061, 0x1E213801, 0x10000002, 0xBD000041}, {V_DROWN, -1, -1, -1, -1, V_DROWN, -1}},
    {0x5C8760, 0xBD400120, 4, {0xBD400120, 0xBD400523, 0x1C000002, 0x1F020060}, {-1, -1, V_TAP, -1}},
    {0x6580A4, 0xBD4C6501, 1, {0x1C000001}, {V_D95}},
    {0x658110, 0xBD4C6501, 1, {0x1C000001}, {V_D95}},
    {0x658148, 0xBD4C6500, 1, {0x1C000000}, {V_D95}},
    // batas kecepatan CJ mengikuti permukaan air = 0,1 x langkah waktu; langkahnya dibuat tetap 30 FPS (s16 tidak terpakai di situ)
    {0x657FA0, 0x1E240824, 2, {0x1C000010, 0x1E240A04}, {V_TS30, -1}},
    {0x657FBC, 0x1E230823, 2, {0x1C000010, 0x1E230A03}, {V_TS30, -1}},
};
static const struct { const char* name; int from, n; } kFpGroups[] = {
    {"HF2 kendaraan: hambatan putar di udara", 0, 1},
    {"HF3 kendaraan: setir & putaran bantu", 1, 4},
    {"HF4 kendaraan: putaran roda", 5, 9},
    {"HF5 perahu: rem & mesin", 14, 2},
    {"HF6 heli: putaran baling-baling", 16, 2},
    {"HF7 keluar dari kendaraan yang masih jalan", 18, 7},
    {"HF8 pintu, kap, dan bodi berayun", 25, 5},
    {"HF9 mobil terbakar", 30, 1},
    {"HF10 air: daya apung & mobil tenggelam", 31, 2},
    {"HF11 suara mesin", 33, 12},
    {"HF12 kamera mabuk", 45, 1},
    {"HF13 kamera tertinggal di belakang CJ", 46, 1},
    {"HF14 awan", 47, 2},
    {"HF15 roda depan mobil AI saat belok", 49, 1},
    {"HF16 kehabisan napas", 50, 1},
    {"HF17 ketukan lari & renang", 51, 1},
    {"HF19 naik ke permukaan saat berenang", 52, 3},
    {"HF51 CJ mengikuti ombak saat berenang", 55, 2}, // Framerate Vigilante
};
static const uint32_t kMsSites[] = {
    0x3A82F0, 0x3D18E8, 0x3D1A18, 0x3D1B30, 0x3DAD34, 0x3DB0E0, 0x3F0BA4, 0x430784, 0x430950, 0x4A0EF8,
    0x4A11F0, 0x4A12C8, 0x4A3464, 0x4A3790, 0x4A3E80, 0x4A6A30, 0x4B1990, 0x4B1A28, 0x4DB9B4, 0x4DC050,
    0x4DC1A8, 0x4ED7BC, 0x4ED98C, 0x4EDCEC, 0x4EE1D8, 0x4EE24C, 0x4EE4D0, 0x4EE938, 0x4EECF4, 0x4FE8F4,
    0x4FEA6C, 0x4FEE2C, 0x4FF0D4, 0x51D83C, 0x51D908, 0x51DAEC, 0x51DB34, 0x51DCEC, 0x51DD4C, 0x51DDB0,
    0x51DE44, 0x51E88C, 0x51EC44, 0x51F1B8, 0x51F298, 0x51F584, 0x51FD14, 0x51FD60, 0x51FDE8, 0x598A74,
    0x598AC0, 0x5C2ABC, 0x5D9F88, 0x5DD454, 0x5DD6B4, 0x5E07E0, 0x5E232C, 0x5E87AC, 0x5E8A50, 0x5ECF34,
    0x604F28, 0x643A68, 0x644304, 0x64436C, 0x6458C4, 0x6483A4, 0x655134, 0x65653C, 0x660F90, 0x671340,
    0x671494, 0x675300, 0x684E58, 0x68E35C, 0x69951C, 0x699FB0, 0x6A90FC, 0x6AA8E8};
static const uint32_t kMsFullSites[] = {0x3F3DAC, 0x4B2A08, 0x5C3DD4, 0x5C3F24};

static volatile FpVal* g_fp; // di halaman trampolin, supaya kode game bisa membacanya langsung (ldr literal)
static float* g_fpFull;      // CTimer::ms_fTimeStepNonClipped
static float* g_fpWheel;     // mod_HandlingManager.m_fWheelFriction
static float g_fpWheelBase, g_fpWheelSet;
static double g_fpRest, g_fpRestFull;
static float g_fpAcc;
static bool g_fpTick = true; // benar pada frame yang memulai 1/30 detik baru
static uint32_t g_fpTicks;   // hitungan frame versi 30 FPS

static uint32_t FpWhole(double* rest, float step) { // milidetik utuh frame ini, pecahannya dibawa ke frame berikut
    if (!(step > 0) || step > 1000) return 0;
    *rest += (double)step * 20.0;
    uint32_t n = (uint32_t)*rest;
    *rest -= n;
    return n;
}
static void FpUpdate(float ts, float full) {
    volatile FpVal* v = g_fp;
    v[V_MS].u = FpWhole(&g_fpRest, ts);
    v[V_MSFULL].u = FpWhole(&g_fpRestFull, full);
    if (!(ts >= 0.05f) || ts > 10) { g_fpTick = true; return; } // sedang pause: nilai terakhir dipakai
    const float k = ts * 0.6f;
    v[V_K].f = k; v[V_N2].f = -2 * k; v[V_P5].f = 5 * k; v[V_C4K].f = 4 / k;
    v[V_D99].f = powf(0.99f, k); v[V_D98].f = powf(0.98f, k); v[V_D97].f = powf(0.97f, k);
    v[V_D95].f = powf(0.95f, k); v[V_D92].f = powf(0.92f, k);
    const float d90 = powf(0.9f, k);
    v[V_D90].f = d90; v[V_P1090].f = 1 - d90; v[V_N1090].f = d90 - 1;
    v[V_TURN].f = -0.002f * k; v[V_P3E3].f = 0.003f * k; v[V_P1E3].f = 0.001f * k; v[V_N1E3].f = -0.001f * k; v[V_P3E1].f = 0.3f * k;
    v[V_P09].f = 0.09f * k; v[V_N07].f = -0.07f * k; v[V_N25].f = -0.25f * k;
    v[V_TS].f = ts; v[V_N10K].f = -10 / k;
    v[V_TAP].f = ts < 5.0f / 3 ? 5.0f / 3 - ts : 0;
    // 30 kali per detik, dan setiap frame kalau FPS memang sekitar 30 atau kurang
    g_fpAcc += k;
    g_fpTick = k > 0.9f || g_fpAcc >= 0.999f;
    if (g_fpTick) g_fpAcc = k > 0.9f ? 0 : fmodf(g_fpAcc, 1.0f) > 0.998f ? 0 : g_fpAcc - 1;
    if (g_fpTick) g_fpTicks++;
    v[V_TICK].u = g_fpTick;
    v[V_FCT].u = g_fpTick ? g_fpTicks : 1; // 1: bukan kelipatan 2/4/8
    v[V_TS30].f = k > 0.9f ? ts : 5.0f / 3;
    v[V_GRAV].f = k > 0.9f ? 0 : -0.008f * (5.0f / 3 - ts);
    v[V_50K].f = k > 0.9f ? 50 : 50 / k;
    if (g_fpWheel) {
        if (*g_fpWheel != g_fpWheelSet) g_fpWheelBase = *g_fpWheel; // game baru saja memuat handling.cfg
        *g_fpWheel = g_fpWheelSet = g_fpWheelBase * k;
    }
}
static void (*o_FpTimer)(void);
static void (*g_rqFrame)(void); // batch 50
static void (*g_scFrame)(void); // batch 57
static void (*g_vbFrame)(void); // getar HP (batch 62)
static void (*g_qkFrame)(void); // gempa (batch 65)
static void (*g_phFrame)(void); // mode foto (batch 66)
static void (*g_gaFrame)(void);
static void (*g_apFrame)(void); // mobil jalan sendiri (batch 68)
static void (*g_stFrame)(void); // kehidupan jalan (batch 69)
static void h_FpTimer(void) { o_FpTimer(); FpUpdate(*g_timeStep, *g_fpFull); if (g_rqFrame) g_rqFrame(); if (g_scFrame) g_scFrame(); if (g_phFrame) g_phFrame(); if (g_qkFrame) g_qkFrame(); if (g_vbFrame) g_vbFrame(); if (g_gaFrame) g_gaFrame(); if (g_apFrame) g_apFrame(); if (g_stFrame) g_stFrame(); }

// Ganti satu instruksi dengan lompatan ke potongan kode kecil. var >= 0: instruksi ldr literal/adr yang menunjuk g_fp[var].
static bool FpPatchOne(const FpSite* s) {
    uint32_t to;
    if (!s->n) to = 0xD503201Fu;
    else {
        uint32_t* t = (uint32_t*)TrampAlloc((size_t)(s->n + 1) * 4);
        if (!t) return false;
        for (int i = 0; i < s->n; i++) {
            uint32_t c = s->code[i];
            if (s->var[i] >= 0) {
                intptr_t d = (intptr_t)&g_fp[s->var[i]] - (intptr_t)&t[i];
                c |= (c & 0x1F000000u) == 0x10000000u ? ((uint32_t)(d & 3) << 29) | (((uint32_t)(d >> 2) & 0x7FFFF) << 5)
                                                      : ((uint32_t)(d >> 2) & 0x7FFFF) << 5;
            }
            t[i] = c;
        }
        intptr_t at = (intptr_t)(g_base + s->off), back = at + 4 - (intptr_t)&t[s->n], go = (intptr_t)t - at;
        if (go < -0x8000000 || go >= 0x8000000) return false;
        t[s->n] = 0x14000000u | ((uint32_t)(back >> 2) & 0x03FFFFFFu);
        FlushCode((uintptr_t)t, (size_t)(s->n + 1) * 4);
        to = 0x14000000u | ((uint32_t)(go >> 2) & 0x03FFFFFFu);
    }
    SetCodeWord(s->off, to);
    return *(volatile uint32_t*)(g_base + s->off) == to;
}
static bool FpSame(uint32_t off, uint32_t expect) { return *(volatile uint32_t*)(g_base + off) == expect; }
static void FpGroup(const char* name, const FpSite* s, int n) {
    for (int i = 0; i < n; i++)
        if (!FpSame(s[i].off, s[i].expect)) { LOGW("LEWATI %s: 0x%X sudah diubah mod lain", name, s[i].off); g_skip++; return; }
    for (int i = 0; i < n; i++)
        if (!FpPatchOne(&s[i])) { LOGW("GAGAL %s: 0x%X", name, s[i].off); g_skip++; return; }
    LOGI("OK %s", name);
    g_ok++;
}
static int FpMs(const uint32_t* off, int n, int var) { // fcvtzu wN, sM -> ldr wN, milidetik frame ini
    int done = 0;
    for (int i = 0; i < n; i++) {
        uint32_t cur = *(volatile uint32_t*)(g_base + off[i]);
        if ((cur & 0xFFFFFC00u) != 0x1E390000u) continue;
        FpSite s = {off[i], cur, 1, {0x18000000u | (cur & 31)}, {(int8_t)var}};
        done += FpPatchOne(&s);
    }
    return done;
}

// Meriam air: ekornya 32 titik, maju satu titik tiap frame. Sekarang maju 30 kali per detik.
static void (*o_FpWater)(char*, int16_t);
static void h_FpWater(char* w, int16_t id) {
    int* last = (int*)(w + 8), keep = *last;
    if (!g_fpTick) *last = *(int*)g_idleMs;
    o_FpWater(w, id);
    *last = keep;
}
// Pecahan kaca: putarannya per frame.
static void (*o_FpGlass)(char*);
static void h_FpGlass(char* g) {
    float* spin = (float*)(g + 0x5C);
    const float x = spin[0], y = spin[1], z = spin[2], k = g_fp[V_K].f;
    spin[0] = x * k; spin[1] = y * k; spin[2] = z * k;
    o_FpGlass(g);
    spin[0] = x; spin[1] = y; spin[2] = z;
}
// Pintu, gerbang, lift, dan objek putar milik skrip: langkahnya per pemanggilan (JPatch menggeser parameter yang salah).
static void (*o_FpRotate)(char*, int16_t);
static void h_FpRotate(char* scr, int16_t n) { o_FpRotate(scr, n); ((float*)g_scriptParams)[2] *= g_fp[V_K].f; }
static void (*o_FpSlide)(char*, int16_t);
static void h_FpSlide(char* scr, int16_t n) {
    o_FpSlide(scr, n);
    for (int i = 4; i < 7; i++) ((float*)g_scriptParams)[i] *= g_fp[V_K].f;
}
// Lampu sorot misi: kecepatan geraknya per frame.
static char* g_fpLights;
static void (*o_FpLights)(void);
static void h_FpLights(void) {
    float keep[8];
    for (int i = 0; i < 8; i++) {
        float* v = (float*)(g_fpLights + i * 0x98 + 0x40);
        keep[i] = *v;
        *v *= g_fp[V_K].f;
    }
    o_FpLights();
    for (int i = 0; i < 8; i++) *(float*)(g_fpLights + i * 0x98 + 0x40) = keep[i];
}
// CJ mendorong mobil & benda: dorongannya diberikan tiap frame.
static void (*o_FpPush)(char*, float, float, float, float, float, float, bool);
static void h_FpPush(char* e, float x, float y, float z, float px, float py, float pz, bool b) {
    const float k = *(uint32_t*)(e + 0x64) & 0x80 ? 1 : g_fp[V_K].f;
    o_FpPush(e, x * k, y * k, z * k, px, py, pz, b);
}
// Penyembur api, pilox, pemadam: satu peluru & satu tembakan tiap frame. Sekarang 30 per detik, semburannya tetap tiap frame.
static bool g_fpNoShot;
static bool (*o_FpFire)(int*, void*, void*, void*, void*, void*, void*);
static bool h_FpFire(int* w, void* e, void* a, void* b, void* t, void* c, void* d) {
    if (g_fpTick || (w[0] != 37 && w[0] != 41 && w[0] != 42) || w[2] <= 0) return o_FpFire(w, e, a, b, t, c, d);
    const int clip = w[2], total = w[3];
    w[2]++; w[3]++;
    g_fpNoShot = true;
    bool r = o_FpFire(w, e, a, b, t, c, d);
    g_fpNoShot = false;
    w[2] = clip; w[3] = total;
    return r;
}
static void (*o_FpShot)(void*, int, float, float, float, float, float, float);
static void h_FpShot(void* e, int type, float x, float y, float z, float a, float b, float c) {
    if (!g_fpNoShot) o_FpShot(e, type, x, y, z, a, b, c);
}

static void InstallHighFps(void* h) {
    if (!g_timeStep) g_timeStep = (float*)Sym(h, "_ZN6CTimer12ms_fTimeStepE");
    if (!g_idleMs) g_idleMs = (const uint32_t*)Sym(h, "_ZN6CTimer22m_snTimeInMillisecondsE");
    if (!g_scriptParams) g_scriptParams = (int*)Sym(h, "ScriptParams");
    g_fpFull = (float*)Sym(h, "_ZN6CTimer22ms_fTimeStepNonClippedE");
    g_fpLights = (char*)Sym(h, "_ZN11CTheScripts22ScriptSearchLightArrayE");
    float* hm = (float*)Sym(h, "mod_HandlingManager");
    g_fp = (volatile FpVal*)TrampAlloc(V_COUNT * sizeof(FpVal));
    if (!g_timeStep || !g_fpFull || !g_fp || !g_idleMs) { LOGW("LEWATI HF fps tinggi: simbol tidak lengkap"); g_skip++; return; }
    for (int i = 0; i < V_COUNT; i++) g_fp[i].u = 0;
    FpUpdate(5.0f / 3, 5.0f / 3); // 30 FPS sampai frame pertama
    // tanpa hook ini nilainya tidak pernah diperbarui, jadi yang lain tidak dipasang
    if (!HookSlot("HF0 fps tinggi: hitungan tiap frame", 0x842098, 0x5044B4, (void*)h_FpTimer, (void**)&o_FpTimer)) return;
    if (hm) { g_fpWheel = hm + 1; g_fpWheelBase = g_fpWheelSet = *g_fpWheel; LOGI("OK HF1 mobil & motor tidak mengerem sendiri"); g_ok++; }
    else g_skip++;
    for (size_t i = 0; i < sizeof kFpGroups / sizeof *kFpGroups; i++)
        FpGroup(kFpGroups[i].name, kFpSites + kFpGroups[i].from, kFpGroups[i].n);
    const int all = (int)(sizeof kMsSites / 4 + sizeof kMsFullSites / 4);
    const int done = FpMs(kMsSites, sizeof kMsSites / 4, V_MS) + FpMs(kMsFullSites, sizeof kMsFullSites / 4, V_MSFULL);
    LOGI("OK HF18 pengatur waktu tepat: %d dari %d", done, all);
    g_ok++;
    {
        static const uint32_t glass[4] = {0xD10143FF, 0xFD000BEA, 0x6D0223E9, 0xA9034FF4};
        static const uint32_t water[4] = {0x6DBB23E9, 0xF9000BF7, 0xA90257F6, 0xA9034FF4};
        HookHead("HF20 pecahan kaca", 0x6D036C, glass, (void*)h_FpGlass, (void**)&o_FpGlass);
        HookHead("HF21 meriam air", 0x6EF534, water, (void*)h_FpWater, (void**)&o_FpWater);
    }
    if (g_scriptParams) {
        PatchBL("HF22 objek putar milik skrip", 0x412960, 0x97F84678, (void*)h_FpRotate, (void**)&o_FpRotate);
        PatchBL("HF22 pintu & gerbang milik skrip", 0x4129B8, 0x97F84662, (void*)h_FpSlide, (void**)&o_FpSlide);
    } else g_skip++;
    if (g_fpLights) HookSlot("HF23 lampu sorot misi", 0x83E5A0, 0x425B80, (void*)h_FpLights, (void**)&o_FpLights);
    else g_skip++;
    PatchBL("HF24 CJ mendorong mobil", 0x4E6634, 0x97FFEA33, (void*)h_FpPush, (void**)&o_FpPush);
    if (HookSlot("HF25 pilox, pemadam, penyembur api: tembakan", 0x846360, 0x700294, (void*)h_FpShot, (void**)&o_FpShot))
        HookSlot("HF25 pilox, pemadam, penyembur api: peluru", 0x845578, 0x700C64, (void*)h_FpFire, (void**)&o_FpFire);
}

// ================================================================ Batch 49 (v1.52): FPS tinggi bagian 2 (efek, partikel, api, streaming)
// Asap, debu, percikan, hujan, dan sejenisnya dibuat sekali per frame. Tiga cara, sesuai bentuk fungsinya:
// - fungsi yang isinya hanya efek: dijalankan 30 kali per detik (frame g_fpTick);
// - fungsi yang juga mengurus hal lain: tetap tiap frame, tapi partikelnya diam di luar g_fpTick (g_efQuiet);
// - satu partikel di tengah fungsi besar: dilewatkan dengan peluang k, jadi jumlah per detiknya tetap.
// Selama itu CTimer::m_FrameCounter diganti hitungan 30 FPS, karena "1 dari 2/4 frame" di dalamnya ikut dihitung per frame.
typedef struct { float x, y, z; } EfV3;
typedef struct { uint32_t fc; float ts; } EfKeep;
static bool g_efQuiet;
static EfKeep EfIn(float ts) {
    EfKeep e = {*g_frameCounter, *g_timeStep};
    *g_frameCounter = g_fpTicks;
    *g_timeStep = ts;
    return e;
}
static void EfOut(EfKeep e) { *g_frameCounter = e.fc; *g_timeStep = e.ts; }
static bool EfSome(void) { // benar dengan peluang k (selalu benar di sekitar 30 FPS atau kurang)
    static uint32_t r = 0x9E3779B9u;
    const float k = g_fp[V_K].f;
    if (k > 0.9f) return true;
    r ^= r << 13; r ^= r >> 17; r ^= r << 5;
    return (float)(r >> 8) * (1.0f / 16777216.0f) < k;
}
// peluang kejadian per frame ("rand() & 31 == 0", "acak 0-100 < 10"): dibuat gagal di sebagian frame
static int EfRand(void) { return EfSome() ? rand() : 0x7FFFFFFF; }

// Ganti beberapa BL yang tujuannya sama. Semua dicek dulu, baru ditulis.
static bool EfBL(const char* name, const uint32_t* off, int n, uint32_t target, void* to, void** orig) {
    for (int i = 0; i < n; i++) {
        uint32_t w = *(volatile uint32_t*)(g_base + off[i]);
        if ((w & 0xFC000000u) != 0x94000000u || (int64_t)off[i] + (int64_t)((int32_t)(w << 6) >> 6) * 4 != (int64_t)target) {
            LOGW("LEWATI %s: 0x%X sudah diubah mod lain", name, off[i]); g_skip++; return false;
        }
    }
    uint32_t* t = (uint32_t*)TrampAlloc(16);
    if (!t) { LOGW("LEWATI %s: trampolin tidak tersedia", name); g_skip++; return false; }
    TrampJump(t, (uintptr_t)to);
    FlushCode((uintptr_t)t, 16);
    if (orig) *orig = (void*)(g_base + target);
    for (int i = 0; i < n; i++) {
        intptr_t d = (intptr_t)t - (intptr_t)(g_base + off[i]);
        SetCodeWord(off[i], 0x94000000u | ((uint32_t)(d >> 2) & 0x03FFFFFFu));
    }
    LOGI("OK %s", name);
    g_ok++;
    return true;
}

// --- jalur partikel
static void (*o_EfAdd)(void*, void*, void*, float, void*, float, float, float, uint8_t);
static void h_EfAdd(void* s, void* p, void* v, float t, void* m, float rot, float br, float brMul, uint8_t loc) {
    if (!g_efQuiet) o_EfAdd(s, p, v, t, m, rot, br, brMul, loc);
}
static void h_EfAddSome(void* s, void* p, void* v, float t, void* m, float rot, float br, float brMul, uint8_t loc) {
    if (EfSome()) o_EfAdd(s, p, v, t, m, rot, br, brMul, loc);
}
static void h_EfAddTick(void* s, void* p, void* v, float t, void* m, float rot, float br, float brMul, uint8_t loc) {
    if (g_fpTick) o_EfAdd(s, p, v, t, m, rot, br, brMul, loc);
}
static void (*o_EfSparks)(void*, void*, void*, float, int, EfV3, uint8_t, float, float);
static void h_EfSparks(void* fx, void* p, void* d, float f, int n, EfV3 v, uint8_t a, float b, float c) {
    if (!g_efQuiet) o_EfSparks(fx, p, d, f, n, v, a, b, c);
}
static void h_EfSparksSome(void* fx, void* p, void* d, float f, int n, EfV3 v, uint8_t a, float b, float c) {
    if (EfSome()) o_EfSparks(fx, p, d, f, n, v, a, b, c);
}
static void (*o_EfBlood)(void*, void*, void*, int, float);
static void h_EfBlood(void* fx, void* p, void* d, int n, float b) { if (!g_efQuiet) o_EfBlood(fx, p, d, n, b); }

// --- fungsi yang isinya hanya efek
#define EF_ONLY(id, params, args) \
    static void (*o_##id) params; \
    static void h_##id params { \
        if (!g_fpTick) return; \
        EfKeep e_ = EfIn(g_fp[V_TS30].f); \
        o_##id args; \
        EfOut(e_); \
    }
EF_ONLY(EfExhaust, (void* v), (v))
EF_ONLY(EfCarRain, (void* v), (v))
EF_ONLY(EfSplash, (void* b, void* ph, EfV3 p, EfV3 q, EfV3 n, uint8_t ped), (b, ph, p, q, n, ped))
EF_ONLY(EfSwim, (void* t, void* ped), (t, ped))
EF_ONLY(EfRain, (void), ())
EF_ONLY(EfRainSnd, (void* a, void* p), (a, p))
EF_ONLY(EfBurn, (void* o), (o))
EF_ONLY(EfStreamCars, (void), ())
EF_ONLY(EfStreamAlways, (const float* p), (p))
EF_ONLY(EfStreamZone, (const float* p), (p))
// Kapal: gaya dorong air yang dipakai sudah dikali lama frame, jadi di FPS tinggi terlalu kecil dan cipratannya hilang.
static void (*o_EfBoat)(void*, float);
static void h_EfBoat(void* v, float force) {
    if (!g_fpTick) return;
    const float k = g_fp[V_K].f;
    EfKeep e = EfIn(g_fp[V_TS30].f);
    o_EfBoat(v, k > 0.9f ? force : force / k);
    EfOut(e);
}
static uint8_t* g_efHarvest; // CStreaming::m_bStreamHarvesterModelsThisFrame
static void (*o_EfHarvest)(void*);
static void h_EfHarvest(void* v) {
    if (!g_fpTick) { *g_efHarvest = 1; return; }
    EfKeep e = EfIn(g_fp[V_TS30].f);
    o_EfHarvest(v);
    EfOut(e);
}

// --- fungsi yang juga mengurus hal lain (bekas ban, kotoran, pose ped)
static uint32_t (*o_EfWheel)(void*, int, uint32_t, float, float, void*, void*, float, int, uint32_t, void*, uint32_t);
static uint32_t h_EfWheel(void* v, int st, uint32_t dmg, float sus, float spd, void* cp, void* pos, float out, int idx, uint32_t skid,
                          void* blood, uint32_t opt) {
    const bool was = g_efQuiet;
    EfKeep e = EfIn(g_fpTick ? g_fp[V_TS30].f : 0); // 0: kotoran bodi hanya bertambah di frame g_fpTick
    g_efQuiet = !g_fpTick;
    uint32_t r = o_EfWheel(v, st, dmg, sus, spd, cp, pos, out, idx, skid, blood, opt);
    g_efQuiet = was;
    EfOut(e);
    return r;
}
static void (*o_EfPed)(char*); // disambung lewat hook J1 (awal fungsinya sudah dipakai)
static void h_EfPed(char* ped) {
    const bool was = g_efQuiet;
    EfKeep e = EfIn(*g_timeStep);
    g_efQuiet = !g_fpTick;
    o_EfPed(ped);
    g_efQuiet = was;
    EfOut(e);
}

// --- ledakan: semburan bahan bakar
static void* (*o_EfFuel)(void*, char*, void*, void*, uint8_t);
static void* h_EfFuel(void* m, char* name, void* pos, void* mat, uint8_t b) { return EfSome() ? o_EfFuel(m, name, pos, mat, b) : NULL; }

// --- kedipan: angka acak baru 30 kali per detik, di antaranya dipakai angka yang sama
static int EfHold(int* keep, int* have, int i) {
    if (g_fpTick || i >= *have) { keep[i] = rand(); if (i >= *have) *have = i + 1; }
    return keep[i];
}
static int EfFlare(void) {
    static int keep[16], have, n;
    static uint32_t frame;
    if (frame != *g_frameCounter) { frame = *g_frameCounter; n = 0; }
    return EfHold(keep, &have, n++ & 15);
}
static int EfSunGlare(void) { static int keep[1], have; return EfHold(keep, &have, 0); }

// --- bumper & kap longgar: tiap frame ikut terdorong oleh (kecepatan putar x titik berat). Sebanding jumlah frame, jadi dikali k.
static EfV3 (*o_EfSpeed)(char*, EfV3);
static EfV3 h_EfSpeed(char* v, EfV3 off) {
    EfV3 r = o_EfSpeed(v, off);
    const float k = g_fp[V_K].f;
    if (k > 0.9f) return r;
    const EfV3 zero = {0, 0, 0}, m = o_EfSpeed(v, zero);
    const float *a = (const float*)(v + 0x68), *b = (const float*)(v + 0x80); // gerak & gerak akibat gesekan
    r.x -= (1 - k) * (m.x - a[0] - b[0]);
    r.y -= (1 - k) * (m.y - a[1] - b[1]);
    r.z -= (1 - k) * (m.z - a[2] - b[2]);
    return r;
}

#define EF_SUB1 {0x18000011, 0x4B110108}, {V_TICK, -1} // ldr w17, V_TICK ; sub w8, w8, w17
#define EF_CAM(rn) {0x18000011, 0x4B11000A | ((rn) << 5)}, {V_TICK, -1} // sub w10, wRn, w17
static const FpSite kEfSites[] = {
    {0x6715C8, 0x39400108, 1, {0x18000008}, {V_FCT}},
    {0x6FF4B4, 0xBD400100, 1, {0x1C000000}, {V_TS30}},
    {0x598D64, 0x51000508, 2, EF_SUB1},
    {0x598D6C, 0x394002C8, 1, {0x18000008}, {V_FCT}},
    {0x673B9C, 0x51000508, 2, EF_SUB1}, {0x675978, 0x51000508, 2, EF_SUB1}, {0x6787C0, 0x51000508, 2, EF_SUB1},
    {0x682648, 0x51000508, 2, EF_SUB1}, {0x684D58, 0x51000508, 2, EF_SUB1}, {0x685894, 0x51000508, 2, EF_SUB1},
    {0x67E4D4, 0x51000508, 2, EF_SUB1}, {0x688154, 0x51000508, 2, EF_SUB1},
    {0x401564, 0xBD400120, 1, {0x1C000000}, {V_TS30}},
    {0x420BB8, 0xBD400120, 1, {0x1C000000}, {V_TS30}},
    {0x420C94, 0xBD400120, 1, {0x1C000000}, {V_TS30}},
    {0x400074, 0xBD4BB180, 1, {0x1C000000}, {V_50K}},
    {0x4033A0, 0xBD007120, 3, {0x1C000001, 0x1E212800, 0xBD007120}, {V_GRAV, -1, -1}},
    {0x4B1C58, 0x1100050A, 2, {0x18000011, 0x0B11010A}, {V_TICK, -1}},
    {0x4ADCD0, 0x5100052A, 2, EF_CAM(9)}, {0x4AE1B8, 0x5100052A, 2, EF_CAM(9)}, {0x4AE70C, 0x5100052A, 2, EF_CAM(9)},
    {0x4AEBC0, 0x5100052A, 2, EF_CAM(9)}, {0x4AEF44, 0x5100052A, 2, EF_CAM(9)}, {0x4ACAAC, 0x5100050A, 2, EF_CAM(8)},
};
static const struct { const char* name; int from, n; } kEfGroups[] = {
    {"HF35 heli & pesawat terbakar: asap", 0, 1},
    {"HF36 roket: panjang jejak", 1, 1},
    {"HF40 ceceran darah", 2, 2},
    {"HF41 lama klakson AI", 4, 8},
    {"HF42 putaran benda & mobil dari misi, bola biliar", 12, 4},
    {"HF43 parasut turun terlalu pelan", 16, 1},
    {"HF44 kamera idle & sinematik cepat menyerah", 17, 7},
};

static void InstallHighFx(void* h) {
    if (!o_FpTimer) return; // tanpa HF0 nilainya tidak pernah diperbarui
    if (!g_frameCounter) g_frameCounter = (uint32_t*)Sym(h, "_ZN6CTimer14m_FrameCounterE");
    if (!g_frameCounter) { g_skip++; return; }
    enum { ADD = 0x229450, RAND = 0x229460, SPARKS = 0x22AE50, FXSYS = 0x22FDB0, SPEED = 0x224DE0 };
    if (!HookSlot("HF26 partikel per frame: jalur partikel", 0x845AD8, 0x43F3C0, (void*)h_EfAdd, (void**)&o_EfAdd) ||
        !HookSlot("HF26 partikel per frame: jalur percikan", 0x8467D8, 0x434614, (void*)h_EfSparks, (void**)&o_EfSparks) ||
        !HookSlot("HF26 partikel per frame: jalur darah", 0x83DD68, 0x433F8C, (void*)h_EfBlood, (void**)&o_EfBlood)) return;

    HookSlot("HF27 asap knalpot", 0x840B08, 0x6AEA5C, (void*)h_EfExhaust, (void**)&o_EfExhaust);
    HookSlot("HF28 roda: asap ban, debu, pasir, percikan", 0x83F488, 0x6AEF8C, (void*)h_EfWheel, (void**)&o_EfWheel);
    HookSlot("HF29 cipratan kapal", 0x83F9A8, 0x6AD608, (void*)h_EfBoat, (void**)&o_EfBoat);
    {
        static const uint32_t splash[4] = {0xD104C3FF, 0x6D0B3BEF, 0x6D0C33ED, 0x6D0D2BEB};
        static const uint32_t swim[4] = {0xD10303FF, 0xFD0023EA, 0x6D0523E9, 0xA9066FFC};
        static const uint32_t rain[4] = {0xD10603FF, 0x6D0E3BEF, 0x6D0F33ED, 0x6D102BEB};
        static const uint32_t snd[4] = {0xFC1D0FE8, 0xA9014FF4, 0xA9027BFD, 0x910083FD};
        static const uint32_t burn[4] = {0xD10343FF, 0x6D063BEF, 0x6D0733ED, 0x6D082BEB};
        HookHead("HF30 cipratan saat masuk & menyeberang air", 0x6922AC, splash, (void*)h_EfSplash, (void**)&o_EfSplash);
        HookHead("HF30 cipratan renang", 0x65816C, swim, (void*)h_EfSwim, (void**)&o_EfSwim);
        HookHead("HF31 hujan & badai pasir", 0x6F1D1C, rain, (void*)h_EfRain, (void**)&o_EfRain);
        HookHead("HF31 suara hujan di mobil", 0x48BC1C, snd, (void*)h_EfRainSnd, (void**)&o_EfRainSnd);
        HookHead("HF33 asap benda terbakar", 0x53DC2C, burn, (void*)h_EfBurn, (void**)&o_EfBurn);
    }
    HookSlot("HF31 percikan hujan di mobil", 0x8482C0, 0x6AE78C, (void*)h_EfCarRain, (void**)&o_EfCarRain);
    if (o_PedAfterTest) { o_EfPed = o_PedAfterTest; o_PedAfterTest = h_EfPed; LOGI("OK HF32 percikan hujan & tetesan air di CJ"); g_ok++; } // lewat hook J1
    else { LOGW("LEWATI HF32 percikan di CJ: hook J1 tidak terpasang"); g_skip++; }

    {
        // asap api pesawat (2), asap sayap rusak, pesawat semprot & akrobat, roda melayang, ekor partikel, pemadam (2), meriam air (6)
        static const uint32_t some[] = {0x6995BC, 0x6995E8, 0x69A4E4, 0x69BD7C, 0x67A5B8, 0x43794C, 0x4D5130, 0x4D5168,
                                        0x6EFA14, 0x6EFA3C, 0x6F0068, 0x6F0090, 0x6F00D8, 0x6F0104};
        static const uint32_t fric[] = {0x4E1D40}, rocket[] = {0x6FF608}, fuel[] = {0x6FE1D4, 0x6FE260, 0x6FE2EC};
        // api menjalar ke kendaraan, ke tanah, api bergabung; gas air mata; heli terbakar meledak; ledakan susulan heli; api sesudah ledakan
        static const uint32_t chance[] = {0x4D3E3C, 0x4D4040, 0x4D4124, 0x6FF414, 0x671780, 0x6FDE74, 0x6FDF00};
        static const uint32_t flare[] = {0x6C61B0}, glare[] = {0x6F1408}, speed[] = {0x691140, 0x6919AC};
        EfBL("HF34 asap pesawat, meriam air, dan ekor partikel", some, 14, ADD, (void*)h_EfAddSome, NULL);
        EfBL("HF34 percikan gesekan bodi", fric, 1, SPARKS, (void*)h_EfSparksSome, NULL);
        if (FpSame(0x6FF4B4, 0xBD400100)) EfBL("HF36 roket: jumlah asap", rocket, 1, ADD, (void*)h_EfAddTick, NULL);
        EfBL("HF37 ledakan mobil: semburan bahan bakar", fuel, 3, FXSYS, (void*)h_EfFuel, (void**)&o_EfFuel);
        EfBL("HF38 api, gas air mata, dan ledakan susulan menjalar", chance, 7, RAND, (void*)EfRand, NULL);
        EfBL("HF39 kedipan lens flare", flare, 1, RAND, (void*)EfFlare, NULL);
        EfBL("HF39 kedipan silau matahari", glare, 1, RAND, (void*)EfSunGlare, NULL);
        EfBL("HF45 bumper & kap longgar", speed, 2, SPEED, (void*)h_EfSpeed, (void**)&o_EfSpeed);
    }
    for (size_t i = 0; i < sizeof kEfGroups / sizeof *kEfGroups; i++)
        FpGroup(kEfGroups[i].name, kEfSites + kEfGroups[i].from, kEfGroups[i].n);

    g_efHarvest = (uint8_t*)Sym(h, "_ZN10CStreaming33m_bStreamHarvesterModelsThisFrameE");
    if (g_efHarvest) PatchBL("HF46 mesin panen", 0x6762D4, 0x94000661, (void*)h_EfHarvest, (void**)&o_EfHarvest);
    else g_skip++;
    PatchBL("HF47 model kendaraan berganti", 0x392754, 0x940001A8, (void*)h_EfStreamCars, (void**)&o_EfStreamCars);
    PatchBL("HF47 model kendaraan berganti: cek jumlah", 0x39273C, 0x94000170, (void*)h_EfStreamAlways, (void**)&o_EfStreamAlways);
    PatchBL("HF47 model ped & geng berganti", 0x392760, 0x94000461, (void*)h_EfStreamZone, (void**)&o_EfStreamZone);
}

// ================================================================ Batch 50 (v1.53): shader & memori render
// Thread game menulis perintah gambar ke antrean (RenderQueue), thread gambar menjalankannya. RM1-RM3 dari JPatch (RusJJ):
// OptimizeRenderTargetMemory, OptimizeShaderLookup, OptimizeSkinMatrixUploads. RM4 dan RM5 menyangkut antreannya sendiri.
enum { RQ_MULTI = 0x3E8, RQ_MUTEXON = 0x3E9, RQ_MUTEX = 0x3F0, RQ_START = 0x3F8, RQ_END = 0x400, RQ_RENDER = 0x408,
       RQ_FLUSH = 0x410, RQ_FINISH = 0x411, RQ_MAIN = 0x418, RQ_WORK = 0x420 };
#define RQ_PTR(q, o) (*(char**)((q) + (o)))
static char** g_rq;          // renderQueue
static _Atomic bool g_rqFast;  // cara baru dipakai (dimatikan sebentar saat uji)
static _Atomic bool g_rqMine;  // thread gambar menjalankan h_RqThread
static _Atomic uint32_t g_rqCmds;
static uint32_t g_rqFlushes, g_rqBones;
static uint64_t g_rqWait;    // ns thread game menunggu thread gambar
static clockid_t g_rqClock;
static bool g_rqReady;

static uint64_t RqNow(clockid_t c) { struct timespec t; return clock_gettime(c, &t) ? 0 : (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec; }

// --- RM1: tiap target render dibuatkan renderbuffer warna yang langsung diganti tekstur, jadi memorinya tidak pernah terpakai
static void (*o_RqStorage)(uint32_t, uint32_t, int, int);
static void h_RqStorage(uint32_t target, uint32_t fmt, int w, int h) {
    static int n;
    static float total;
    (void)target;
    const float mb = (float)w * (float)h * (fmt == 0x8058 ? 4 : 2) / 1048576.0f;
    total += mb;
    if (n++ < 16) LOGI("RM1 target render %dx%d: hemat %.1f MB (jumlah %.1f MB)", w, h, (double)mb, (double)total);
}

// --- RM3: data tulang yang sama dikirim ulang untuk tiap bahan ped, karena tanda "berubah" tidak pernah dihapus
static bool* g_skinDirty;
static int* g_skinNum;
static const float* g_skinMap;
static void (*o_RqBones)(void*, int, const float*);
static void h_RqBones(void* shader, int n, const float* v) {
    o_RqBones(shader, n, v);
    g_rqBones++;
    if (v == g_skinMap && n == *g_skinNum * 3 && atomic_load_explicit(&g_rqFast, memory_order_relaxed)) *g_skinDirty = false;
}

// --- RM4: mutex dikunci & dibuka 2x untuk tiap perintah (ribuan per frame). Penulis & pembacanya masing-masing cuma satu thread,
//     jadi cukup penunjuk antrean yang dibaca dengan urutan yang benar (acquire/release), dan diambil sekaligus banyak.
static void (*g_RqMake)(void);
static void (*g_RqUnmake)(void);
static void (*g_RqSetValue)(void*);
static void (*g_RqSleep)(int);
static void (*g_RqLock)(void*);
static void (*g_RqUnlock)(void*);
static void (*g_RqSemWait)(void*);
static void (*g_RqSemPost)(void*);
static void (*g_RqSafeV)(void);
static void (*g_RqSafeI)(void);
static volatile int* g_rqPaused;
static volatile bool* g_rqKill;
static void **g_rqSemFlush, **g_rqSemFinish;

static inline char* RqTail(char* q) { return atomic_load_explicit((_Atomic(char*)*)(q + RQ_MAIN), memory_order_acquire); }
static inline bool RqFlag(char* q, int o) { return atomic_load_explicit((_Atomic bool*)(q + o), memory_order_acquire); }
static bool RqDrain(char* q) {
    void (**cmd)(char**) = (void (**)(char**))q;
    uint32_t n = 0;
    char* p = RQ_PTR(q, RQ_RENDER);
    if (atomic_load_explicit(&g_rqFast, memory_order_relaxed)) {
        for (char* end; p < (end = RqTail(q));) {
            do { uint16_t c = *(uint16_t*)p; p += 4; cmd[c](&p); n++; } while (p < end);
            RQ_PTR(q, RQ_RENDER) = p;
        }
    } else for (;;) { // cara asli
        g_RqLock(RQ_PTR(q, RQ_MUTEX));
        const bool more = p < RqTail(q);
        g_RqUnlock(RQ_PTR(q, RQ_MUTEX));
        if (!more) break;
        uint16_t c = *(uint16_t*)p; p += 4; cmd[c](&p); n++;
        RQ_PTR(q, RQ_RENDER) = p;
    }
    if (n) atomic_fetch_add_explicit(&g_rqCmds, n, memory_order_relaxed);
    return n != 0;
}
static uint32_t (*o_RqThread)(void*);
static uint32_t h_RqThread(void* arg) {
    (void)arg;
    g_RqMake();
    g_RqSetValue(*g_rq);
    if (!pthread_getcpuclockid(pthread_self(), &g_rqClock)) atomic_store(&g_rqMine, true);
    while (!*g_rqKill) {
        if (*g_rqPaused) {
            g_RqUnmake();
            while (*g_rqPaused) g_RqSleep(10000);
            g_RqMake();
        }
        char* q = *g_rq;
        const bool did = RqDrain(q);
        if (RqFlag(q, RQ_FLUSH)) {
            RqDrain(q);
            g_RqSafeI();
            g_RqSafeV();
            RQ_PTR(q, RQ_MAIN) = RQ_PTR(q, RQ_WORK) = RQ_PTR(q, RQ_RENDER) = RQ_PTR(q, RQ_START); // thread game sedang menunggu
            atomic_store_explicit((_Atomic bool*)(q + RQ_FLUSH), false, memory_order_release);
            g_RqSemPost(*g_rqSemFlush);
        }
        if (RqFlag(q, RQ_FINISH)) {
            RqDrain(q);
            atomic_store_explicit((_Atomic bool*)(q + RQ_FINISH), false, memory_order_release);
            g_RqSemPost(*g_rqSemFinish);
        }
        if (!did) g_RqSleep(30);
    }
    g_RqUnmake();
    return 0;
}
static void RqAsk(char* q, int flag, void* sem) {
    const uint64_t t = RqNow(CLOCK_MONOTONIC);
    atomic_store_explicit((_Atomic bool*)(q + flag), true, memory_order_seq_cst); // semua perintah sebelumnya sudah terlihat
    g_RqSemWait(sem);
    g_rqWait += RqNow(CLOCK_MONOTONIC) - t;
}
static void (*o_RqFlush)(char*);
static void h_RqFlush(char* q) {
    if (!q[RQ_MULTI]) { o_RqFlush(q); return; }
    g_rqFlushes++;
    RqAsk(q, RQ_FLUSH, *g_rqSemFlush);
}
static void (*o_RqFinish)(char*);
static void h_RqFinish(char* q) { if (q[RQ_MULTI]) RqAsk(q, RQ_FINISH, *g_rqSemFinish); }

// Dipanggil di thread game, di antara dua frame. on = cara baru (tanpa mutex, antrean penuh 4 MB, tulang sekali kirim).
static void RqMode(bool on) {
    char* q = *g_rq;
    static ptrdiff_t full;
    if (!full) full = RQ_PTR(q, RQ_END) - RQ_PTR(q, RQ_START);
    RQ_PTR(q, RQ_END) = RQ_PTR(q, RQ_START) + (on || full < 0x100000 ? full : 0x100000);
    q[RQ_MUTEXON] = !on;
    atomic_store(&g_rqFast, on);
}
// Uji otomatis: cara lama & baru bergantian 24 x 120 frame saat main, hasilnya ditulis ke log. Kalau tidak lebih ringan, kembali ke cara lama.
enum { RQ_WINDOWS = 24, RQ_FRAMES = 120, RQ_SKIP = 10, RQ_WARM = 600 };
static int RqCmp(const void* a, const void* b) { float x = *(const float*)a, y = *(const float*)b; return (x > y) - (x < y); }
static void RqTest(void) {
    enum { M_GAME, M_DRAW, M_WAIT, M_FLUSH, M_CMD, M_BONE, M_N };
    static float res[2][M_N][RQ_WINDOWS / 2];
    static uint64_t last[M_N];
    static double sum[M_N];
    static int warm, win, frame;
    static bool have, done;
    if (done || !g_rqReady) return;
    const float ts = *g_timeStep;
    if (!(ts > 0.05f && ts < 6)) { have = false; return; } // menu, jeda, atau baru memuat
    if (warm < RQ_WARM) { warm++; return; }
    if (!win && !frame && !have) RqMode(false);
    const uint64_t now[M_N] = {RqNow(CLOCK_THREAD_CPUTIME_ID), RqNow(g_rqClock), g_rqWait, g_rqFlushes, atomic_load(&g_rqCmds), g_rqBones};
    if (have && ++frame > RQ_SKIP) for (int i = 0; i < M_N; i++) sum[i] += i == M_CMD || i == M_FLUSH || i == M_BONE ? (double)(uint32_t)(now[i] - last[i]) : (double)(now[i] - last[i]);
    memcpy(last, now, sizeof last);
    have = true;
    if (frame < RQ_SKIP + RQ_FRAMES) return;
    for (int i = 0; i < M_N; i++) { res[win & 1][i][win / 2] = (float)(sum[i] / RQ_FRAMES); sum[i] = 0; }
    frame = 0;
    if (++win < RQ_WINDOWS) { RqMode(win & 1); return; }
    done = true;
    float m[2][M_N];
    for (int k = 0; k < 2; k++) for (int i = 0; i < M_N; i++) {
        if (i == M_FLUSH) { float t = 0; for (int j = 0; j < RQ_WINDOWS / 2; j++) t += res[k][i][j]; m[k][i] = t / (RQ_WINDOWS / 2); continue; }
        qsort(res[k][i], RQ_WINDOWS / 2, sizeof(float), RqCmp);
        m[k][i] = (res[k][i][RQ_WINDOWS / 4 - 1] + res[k][i][RQ_WINDOWS / 4]) / 2;
    }
    const float a = m[0][M_GAME] + m[0][M_DRAW], b = m[1][M_GAME] + m[1][M_DRAW];
    for (int k = 0; k < 2; k++)
        LOGI("UJI render, cara %s: CPU game %.2f ms, CPU gambar %.2f ms, menunggu %.2f ms per frame | perintah %.0f, kirim tulang %.0f per frame, antrean penuh %.2f per frame",
             k ? "baru" : "lama", (double)(m[k][M_GAME] * 1e-6f), (double)(m[k][M_DRAW] * 1e-6f), (double)(m[k][M_WAIT] * 1e-6f),
             (double)m[k][M_CMD], (double)m[k][M_BONE], (double)m[k][M_FLUSH]);
    const bool keep = b <= a * 1.02f;
    RqMode(keep);
    LOGI("UJI render: CPU game + gambar %.2f -> %.2f ms (%+.1f%%), %s", (double)(a * 1e-6f), (double)(b * 1e-6f),
         a > 0 ? (double)((b - a) * 100 / a) : 0.0, keep ? "cara baru dipakai" : "kembali ke cara lama");
}
static void RqFrame(void) {
    if (!g_rqReady) {
        if (!atomic_load(&g_rqMine) || !*g_rq) return;
        g_rqReady = true;
        RqMode(true);
    }
    RqTest();
}

static void InstallRender(void* h) {
    PatchBL("RM1 target render: memori warna yang tidak terpakai", 0x266524, 0x97FF17EF, (void*)h_RqStorage, (void**)&o_RqStorage);
    { static const Word w[] = {{0x266550, 0x97FEDC38, 0xD503201F}}; PatchWords("RM1 target render: pasang", w, 1); }

    // RM2: 256 laci dipilih dari 8 bit bawah saja, jadi shader menumpuk di sedikit laci. Sekarang semua bit ikut menentukan.
    static const FpSite hash[] = {
        {0x2530D4, 0x12001E78, 3, {0x4A534278, 0x4A582318, 0x12001F18}, {-1, -1, -1}},
        {0x254114, 0x92401E9A, 3, {0x4A54429A, 0x4A5A235A, 0x12001F5A}, {-1, -1, -1}},
    };
    FpGroup("RM2 pencarian shader", hash, 2);
    { static const Word w[] = {{0x266FC8, 0x320C03F5, 0x320A03F5}, {0x266FCC, 0x320D03F6, 0x320B03F6}};
      PatchWords("RM5 antrean gambar 4 MB (dari 1 MB)", w, 2); }

    g_rq = (char**)Sym(h, "renderQueue");
    g_skinDirty = (bool*)Sym(h, "skin_dirty");
    g_skinNum = (int*)Sym(h, "skin_num");
    g_skinMap = (const float*)Sym(h, "skin_map");
    static const uint32_t bones[4] = {0xF81C0FF7, 0xA90157F6, 0xA9024FF4, 0xA9037BFD};
    if (g_skinDirty && g_skinNum && g_skinMap) HookHead("RM3 data tulang dikirim sekali", 0x2623F0, bones, (void*)h_RqBones, (void**)&o_RqBones);
    else g_skip++;

    g_RqMake = (void (*)(void))Sym(h, "_Z20OS_ThreadMakeCurrentv");
    g_RqUnmake = (void (*)(void))Sym(h, "_Z22OS_ThreadUnmakeCurrentv");
    g_RqSetValue = (void (*)(void*))Sym(h, "_Z17OS_ThreadSetValuePv");
    g_RqSleep = (void (*)(int))Sym(h, "_Z14OS_ThreadSleepi");
    g_RqLock = (void (*)(void*))Sym(h, "_Z14OS_MutexObtainPv");
    g_RqUnlock = (void (*)(void*))Sym(h, "_Z15OS_MutexReleasePv");
    g_RqSemWait = (void (*)(void*))Sym(h, "_Z16OS_SemaphoreWaitPv");
    g_RqSemPost = (void (*)(void*))Sym(h, "_Z16OS_SemaphorePostPv");
    g_RqSafeV = (void (*)(void))Sym(h, "_ZN14RQVertexBuffer7SetSafeEv");
    g_RqSafeI = (void (*)(void))Sym(h, "_ZN13RQIndexBuffer7SetSafeEv");
    g_rqPaused = (volatile int*)Sym(h, "IsAndroidPaused");
    g_rqKill = (volatile bool*)Sym(h, "KillGraphicsThread");
    g_rqSemFlush = (void**)Sym(h, "GraphicsFlushSemaphore");
    g_rqSemFinish = (void**)Sym(h, "GraphicsFinishSemaphore");
    if (!(o_FpTimer && g_rq && g_RqMake && g_RqUnmake && g_RqSetValue && g_RqSleep && g_RqLock && g_RqUnlock && g_RqSemWait && g_RqSemPost &&
          g_RqSafeV && g_RqSafeI && g_rqPaused && g_rqKill && g_rqSemFlush && g_rqSemFinish)) {
        LOGW("LEWATI RM4 antrean gambar tanpa kunci: simbol tidak lengkap"); g_skip++; return;
    }
    static const uint32_t flush[4] = {0xF81E0FF3, 0xA9017BFD, 0x910043FD, 0xAA0003F3};
    static const uint32_t thr[4] = {0xF81B0FF9, 0xA9015FF8, 0xA90257F6, 0xA9034FF4};
    if (HookHead("RM4 antrean gambar tanpa kunci: antrean penuh", 0x267878, flush, (void*)h_RqFlush, (void**)&o_RqFlush) &&
        HookSlot("RM4 antrean gambar tanpa kunci: akhir frame", 0x8465B8, 0x267944, (void*)h_RqFinish, (void**)&o_RqFinish) &&
        HookHead("RM4 antrean gambar tanpa kunci: thread gambar", 0x267968, thr, (void*)h_RqThread, (void**)&o_RqThread))
        g_rqFrame = RqFrame; // baru dinyalakan kalau thread gambarnya memang h_RqThread
}

// ================================================================ Batch 51 (v1.54, v1.56): ped & mobil lebih banyak dari JPatch (RusJJ)
// BuffMaxPedsCount: batas 25 ped (17 kalau Visuals rendah) -> 35 (28). BuffMaxCarsCount: batas 12 mobil jalan -> 20.
// MorePeds: selama AddToPopulation kepadatan ped dikali 1,25, lalu dikembalikan. Jumlah per zona & jam tetap dari popcycle.dat.
// (v1.54-v1.55 memakai pengali sendiri lewat menu Traffic, sudah dicabut.)
enum { kTrSlot = 4 };
static const float kMorePeds = 1.25f;
static float* g_pedDensity;
static int *g_trPeds, *g_trCars, *g_trParked;
static void TrLog(void) { // tiap menit, 5 kali: rata-rata & terbanyak
    static int n, lines, peak[3];
    static uint32_t frame;
    static double sum[3];
    static float t;
    if (lines >= 5 || !g_frameCounter || *g_frameCounter == frame || !(*g_timeStep > 0.05f)) return;
    frame = *g_frameCounter;
    const int v[3] = {*g_trPeds, *g_trCars, *g_trParked};
    for (int i = 0; i < 3; i++) { sum[i] += v[i]; if (v[i] > peak[i]) peak[i] = v[i]; }
    n++;
    t += *g_timeStep * 0.02f;
    if (t < 60) return;
    LOGI("PM 1 menit: ped rata-rata %.0f (terbanyak %d), mobil jalan %.0f (%d), mobil parkir %.0f (%d)",
         sum[0] / n, peak[0], sum[1] / n, peak[1], sum[2] / n, peak[2]);
    for (int i = 0; i < 3; i++) { sum[i] = 0; peak[i] = 0; }
    n = 0; t = 0; lines++;
}
static bool (*o_AddPop)(float, float, float, float);
static bool h_AddPop(float a, float b, float c, float d) {
    const float old = *g_pedDensity, more = old * kMorePeds;
    *g_pedDensity = more;
    bool r = o_AddPop(a, b, c, d);
    if (*g_pedDensity == more) *g_pedDensity = old; // kalau diubah di dalamnya, biarkan
    if (g_gySet && g_gySet[kTrSlot].value > 2) g_gySet[kTrSlot].value = 2; // sisa Very Heavy dari v1.54 di file setelan
    TrLog();
    return r;
}
static void InstallTraffic(void* h) {
    static const Word peds[] = {{0x4D71E4, 0x52800329, 0x52800469}, {0x5CB4E4, 0x52800329, 0x52800469}, {0x5CC0E8, 0x52800328, 0x52800468}, {0x5CC0EC, 0x5280022A, 0x5280038A}};
    static const Word cars[] = {{0x4D71E8, 0x321E07EB, 0x5280028B}};
    static const uint32_t head[4] = {0xD10703FF, 0x6D123BEF, 0x6D1333ED, 0x6D142BEB};
    int* maxPeds = (int*)Sym(h, "_ZN11CPopulation20MaxNumberOfPedsInUseE");
    int* maxCars = (int*)Sym(h, "_ZN8CCarCtrl20MaxNumberOfCarsInUseE");
    g_trPeds = (int*)Sym(h, "_ZN11CPopulation13ms_nTotalPedsE");
    g_trCars = (int*)Sym(h, "_ZN8CCarCtrl13NumRandomCarsE");
    g_trParked = (int*)Sym(h, "_ZN8CCarCtrl13NumParkedCarsE");
    g_pedDensity = (float*)Sym(h, "_ZN11CPopulation20PedDensityMultiplierE");
    if (!g_timeStep) g_timeStep = (float*)Sym(h, "_ZN6CTimer12ms_fTimeStepE");
    if (!g_frameCounter) g_frameCounter = (uint32_t*)Sym(h, "_ZN6CTimer14m_FrameCounterE");
    if (maxPeds && PatchWords("PM1 batas ped 35 (BuffMaxPedsCount)", peds, 4)) *maxPeds = 35;
    if (maxCars && PatchWords("PM2 batas mobil jalan 20 (BuffMaxCarsCount)", cars, 1)) *maxCars = 20;
    if (g_pedDensity && g_trPeds && g_trCars && g_trParked && g_timeStep)
        HookHead("PM3 ped 1,25x (MorePeds)", 0x5CBE9C, head, (void*)h_AddPop, (void**)&o_AddPop);
    else g_skip++;
}

// ================================================================ Batch 52 (v1.55): kemudi perahu ala PC dari JPatch (RusJJ)
// PC: sudut kemudi = fSteer kuadrat (tandanya tetap), jadi belokan kecil halus dan belokan penuh sama. Di mobile lurus.
// JPatch lewat GetNewSteeringAmt (kembalikan selisihnya), membuang penyimpanan fSteer, lalu membatasinya sesudah fungsi selesai.
// Di sini cukup di titik penyimpanannya: fSteer disimpan apa adanya, sudutnya memakai kuadratnya.
static const FpSite kBoatSteer[] = {{0x68DC08, 0xBD073260, 3, {0xBD073260, 0x1E20C002, 0x1E220800}, {-1, -1, -1}}};
// Perbaikan HF5: pedal rem perahu di bawah 0,05 dilepas lagi oleh game. Langkah pertamanya 0,1 di 30 FPS, tapi di atas sekitar 61 FPS
// lebih kecil dari 0,05, jadi rem & mundur tidak pernah aktif. Selama tombol ditekan lebih dari setengah, pedal tidak dilepas.
static const FpSite kBoatBrake[] = {{0x68DB50, 0xBD4B9501, 7, {0x1C000003, 0x1F030043, 0x1E2C1001, 0x1E212060, 0xBD4B9501, 0x1E2703E3, 0x1E21AC61}, {V_D90, -1, -1, -1, -1, -1, -1}}};
static void InstallBoat(void) {
    FpGroup("PB1 kemudi perahu ala PC", kBoatSteer, 1);
    if (FpSame(0x68DB08, 0xBD451521)) { LOGW("LEWATI PB2 rem perahu: HF5 tidak terpasang"); g_skip++; return; }
    FpGroup("PB2 rem & mundur perahu di atas 61 FPS", kBoatBrake, 1);
}

// ================================================================ Batch 53 (v1.57): bintang saat gang war dari JPatch (AllowGangWarsWantedLvl)
// Khusus mobile, CPad::Update mengunci bintang di 0 selama gang war (juga saat wilayah CJ baru diserang dan CJ masih jauh), menghapus
// bintang yang ada, lalu saat selesai menghapusnya lagi dan memasang batas 6. Di PC kode ini tidak ada. Keempat panggilannya dibuang.
// Kejahatan selama bertempur tetap tidak menambah bintang: itu aturan PC juga (CWanted::ReportCrimeNow).
static void InstallGangWanted(void) {
    static const Word w[] = {{0x4DBB8C, 0x97F4FB51, 0xD503201F}, {0x4DBB9C, 0x97F54241, 0xD503201F},
                             {0x4DBBBC, 0x97F4FB45, 0xD503201F}, {0x4DBBCC, 0x97F54235, 0xD503201F}};
    PatchWords("GB1 bintang tidak dikunci saat gang war (AllowGangWarsWantedLvl)", w, 4);
}

// ================================================================ Batch 54 (v1.58): huruf rambu jalan HQ dari JPatch (RoadsignFontHQ)
// CCustomRoadsignMgr::CreateRoadsignTexture menyalin huruf 8x16 piksel dari tekstur "roadsignfont" (32x512) dengan ukuran yang ditulis
// mati. JPatch menghitung ukuran huruf dari lebar tekstur, jadi tekstur pengganti yang lebih besar bisa dipakai. Di sini sama, ditambah:
// kalau teksturnya masih yang asli, dipakai huruf 32x64 bawaan, dan mipmap yang memang sudah dibuat game dinyalakan supaya tulisan
// jauh tidak berkedip.
#include "roadsign_font.inc"
static void* (*rs_RasterCreate)(int, int, int, int);
static uint8_t* (*rs_RasterLock)(void*, uint8_t, int);
static void* (*rs_RasterUnlock)(void*);
static int (*rs_RasterDestroy)(void*);
static void* (*rs_TextureCreate)(void*);
static void* (*rs_TextureSetName)(void*, const char*);
static void** rs_charset; // CCustomRoadsignMgr::pCharsetTex

static inline int RsW(const void* r) { return *(const int*)((const char*)r + 0x18); }
static inline int RsH(const void* r) { return *(const int*)((const char*)r + 0x1C); }
static inline int RsStride(const void* r) { return *(const int*)((const char*)r + 0x24); }

// Satu huruf bawaan; dst sudah di pojok kiri atas huruf. Warna selalu putih, bentuknya di alpha.
static void RsDrawBuiltin(uint8_t* dst, int stride, unsigned idx) {
    const uint8_t *p = idx < 94 ? kRsRle + kRsOff[idx] : NULL, *e = idx < 94 ? kRsRle + kRsOff[idx + 1] : NULL;
    unsigned run = 0;
    uint32_t px = 0x00FFFFFFu;
    for (int y = 0; y < 64; y++, dst += stride) {
        uint32_t* d = (uint32_t*)dst;
        for (int x = 0; x < 32; x++) {
            if (!run) {
                if (p < e) { run = (*p >> 4) + 1u; px = 0x00FFFFFFu | (uint32_t)(*p & 15) * 17u << 24; p++; }
                else { run = 1; px = 0x00FFFFFFu; }
            }
            d[x] = px;
            run--;
        }
    }
}

static void* fp_CreateRoadsignTexture(char* text, int letters) {
    void* font = *rs_charset ? *(void**)*rs_charset : NULL;
    const uint8_t* src = *(uint8_t* const*)(g_base + 0xCC7EE8); // pLockedCharsetRaster
    // tekstur pengganti: 4 kolom x 32 baris huruf
    bool custom = font && src && RsW(font) > 32 && RsH(font) >= 64 && !(RsW(font) & (RsW(font) - 1)) && !(RsH(font) & (RsH(font) - 1)) &&
                  RsStride(font) >= RsW(font) * 4;
    int cw = custom ? RsW(font) / 4 : 32, ch = custom ? RsH(font) / 32 : 64;
    static bool said;
    if (!said) {
        said = true;
        if (custom) LOGI("RS1 huruf rambu dari tekstur pengganti %dx%d", RsW(font), RsH(font));
        else LOGI("RS1 huruf rambu bawaan FixPatch 32x64");
    }
    if (letters < 1) return NULL;
    void* ras = rs_RasterCreate(letters * cw, ch, 32, 0x9504); // 8888 + mipmap otomatis (asli 0x1504: mipmap dibuat tapi tidak dipakai)
    if (!ras) return NULL;
    uint8_t* dst = rs_RasterLock(ras, 0, 5);
    int ds = dst ? RsStride(ras) : 0;
    if (ds < letters * cw * 4) { rs_RasterDestroy(ras); return NULL; }
    const uint64_t *col = (const uint64_t*)(g_base + 0x763B30), *row = (const uint64_t*)(g_base + 0x763E20); // tabel letak huruf milik game
    for (int i = 0; i < letters; i++) {
        unsigned idx = (uint8_t)text[i] - 33u;
        uint8_t* d = dst + i * cw * 4;
        if (!custom) { RsDrawBuiltin(d, ds, idx); continue; }
        int cx = idx < 94 ? (int)(col[idx] / 32) : 0, cy = idx < 94 ? (int)(row[idx] / 2048) : 26, ss = RsStride(font);
        for (int y = 0; y < ch; y++) memcpy(d + (size_t)y * ds, src + (size_t)(cy * ch + y) * ss + cx * cw * 4, (size_t)cw * 4);
    }
    rs_RasterUnlock(ras);
    *(uint16_t*)((char*)ras + 0x40) |= 0x200; // rwRASTERDECALZ, sama seperti asli
    void* tex = rs_TextureCreate(ras);
    if (!tex) { rs_RasterDestroy(ras); return NULL; }
    char name[11] = {0};
    for (int i = 0; i < 10 && text[i]; i++) name[i] = text[i];
    rs_TextureSetName(tex, name);
    *(uint16_t*)((char*)tex + 0x60) = 0x3306; // trilinear, tepi tidak berulang
    return tex;
}

static void InstallRoadsign(void* h) {
    rs_RasterCreate = Sym(h, "_Z14RwRasterCreateiiii");
    rs_RasterLock = Sym(h, "_Z12RwRasterLockP8RwRasterhi");
    rs_RasterUnlock = Sym(h, "_Z14RwRasterUnlockP8RwRaster");
    rs_RasterDestroy = Sym(h, "_Z15RwRasterDestroyP8RwRaster");
    rs_TextureCreate = Sym(h, "_Z15RwTextureCreateP8RwRaster");
    rs_TextureSetName = Sym(h, "_Z16RwTextureSetNameP9RwTexturePKc");
    rs_charset = Sym(h, "_ZN18CCustomRoadsignMgr11pCharsetTexE");
    if (!rs_RasterCreate || !rs_RasterLock || !rs_RasterUnlock || !rs_RasterDestroy || !rs_TextureCreate || !rs_TextureSetName || !rs_charset) {
        LOGW("LEWATI RS1 huruf rambu jalan HQ: simbol tidak lengkap"); g_skip++; return;
    }
    static const uint32_t old[4] = {0xD10183FF, 0xF90013F7, 0xA90357F6, 0xA9044FF4};
    PatchJump("RS1 huruf rambu jalan HQ (RoadsignFontHQ)", 0x6C9168, old, (void*)fp_CreateRoadsignTexture);
}

// ================================================================ Batch 55 (v1.59): tiga fix kecil terakhir dari JPatch
// --- SX1 BrokenLetterSizeInMenu: Menu_MapRender menulis teks tanpa mengatur mode lebar huruf, jadi ikut setelan terakhir dari HUD.
static void (*o_MapRender)(void);
static void (*g_SetProportional)(uint8_t);
static void h_MapRender(void) { g_SetProportional(1); o_MapRender(); }

// --- SX2 MichelleDatingFix: skrip kencan versi mobile memasang SET_CHAR_CANT_BE_DRAGGED_OUT (039E) ke pacar CJ sejak awal; di PC tidak
// ada. Saat Michelle mau menyetir, dia pindah dari kursi penumpang ke kursi sopir sambil CJ naik sebagai penumpang. Karena tanda itu,
// CJ berhenti di pintu dan tertinggal di luar. Opcode itu diabaikan untuk skrip "gfdate" (sama dengan JPatch).
__attribute__((visibility("hidden"))) uintptr_t fp_gfd_cont, fp_gfd_skip;
void fp_gfd_stub(void);
__asm__(
    ".text\n"
    ".hidden fp_gfd_stub\n"
    ".globl fp_gfd_stub\n"
    "fp_gfd_stub:\n"
    "  add x8, x8, #0x584\n"        // instruksi asli
    "  ldr x10, [x19, #0x10]\n"     // nama skrip (8 byte)
    "  mov x11, #0x2020\n"
    "  movk x11, #0x2020, lsl #16\n"
    "  movk x11, #0x2020, lsl #32\n"
    "  orr x10, x10, x11\n"         // huruf kecil
    "  lsl x10, x10, #8\n"          // byte ke-8 tidak dibandingkan
    "  mov x11, #0x6700\n"          // "gfdate\0"
    "  movk x11, #0x6466, lsl #16\n"
    "  movk x11, #0x7461, lsl #32\n"
    "  movk x11, #0x0065, lsl #48\n"
    "  cmp x10, x11\n"
    "  adrp x16, fp_gfd_cont\n"
    "  ldr x16, [x16, :lo12:fp_gfd_cont]\n"
    "  adrp x17, fp_gfd_skip\n"
    "  ldr x17, [x17, :lo12:fp_gfd_skip]\n"
    "  csel x16, x17, x16, eq\n"
    "  br x16\n");

// --- SX3 FixStarBribeInSFBuilding: bintang suap di (-2120, 96.4, 39) ada di dalam gedung Doherty. Game baru: dipindah di h_GenPickup.
// Simpanan lama: dipindah setelah pickup dimuat. JPatch memindahkannya ke x = +2120 (salah tanda), jadi titiknya dicari sendiri dari
// data kolisi: trotoar di luar dinding timur gedung itu.
static void (*o_PickupsLoad)(void);
static void h_PickupsLoad(void) {
    o_PickupsLoad();
    char* p = *(char**)(g_base + 0x84F818); // CPickups::aPickUps
    for (int i = 0; p && i < 620; i++, p += 0x24) {
        int16_t* c = (int16_t*)(p + 0x14);
        if (*(uint16_t*)(p + 0x1C) == 1247 && c[0] == -2120 * 8 && c[1] == 771 && c[2] == 39 * 8) {
            c[0] = -2115 * 8; c[2] = 282; // 35,25
            LOGI("SX3 bintang suap di simpanan ini dipindah ke luar gedung");
        }
    }
}

static void InstallLastSmall(void* h) {
    g_SetProportional = (void (*)(uint8_t))Sym(h, "_ZN5CFont15SetProportionalEh");
    if (g_SetProportional) HookSlot("SX1 ukuran huruf di peta menu", 0x847A40, 0x3699C0, (void*)h_MapRender, (void**)&o_MapRender);
    else g_skip++;
    fp_gfd_cont = g_base + 0x41479C;
    fp_gfd_skip = g_base + 0x4147B4;
    PatchB("SX2 kencan Michelle: CJ tidak tertinggal", 0x414798, 0x91161108, (void*)fp_gfd_stub);
    HookSlot("SX3 bintang suap di dalam gedung San Fierro", 0x846240, 0x57F408, (void*)h_PickupsLoad, (void**)&o_PickupsLoad);
}

// ================================================================ Batch 56 (v1.60): pilihan dari JPatch
// --- MN1 PCStyledMoney: uang di HUD selalu 8 angka ("$00001234") seperti PC. Beda dari JPatch: utang ditulis "-$0000500" (JPatch
// "-$-000500"), dan huruf memakai ukuran yang memang dipakai game untuk 8 angka (10 juta ke atas), supaya lebarnya selalu sama.
static void* o_MoneyText;
static int h_MoneyText(char* buf, const char* fmt, int v) {
    (void)fmt;
    unsigned a = v < 0 ? 0u - (unsigned)v : (unsigned)v;
    return sprintf(buf, v < 0 ? "-$%07u" : "$%08u", a);
}

// --- AU1 Allow44100HzAudio: game meminta keluaran 22050 Hz ke OpenAL. Backend OpenSL di versi 2.10 selalu memaksa 44100 Hz sendiri,
// jadi permintaan ini baru berpengaruh kalau OpenAL jatuh ke backend AudioTrack. Frekuensi yang terpakai ditulis di log.
static void InstallJPatchChoices(void) {
    static const Word small[] = {{0x37D4E0, 0x5400012B, 0xD503201F}};
    if (PatchBL("MN1 uang di HUD gaya PC (PCStyledMoney)", 0x37D4B8, 0x97FAC69E, (void*)h_MoneyText, &o_MoneyText))
        PatchWords("MN2 ukuran huruf uang untuk 8 angka", small, 1);
    else g_skip++;
    static const Word hz[] = {{0x749AA4, 22050, 44100}};
    PatchWords("AU1 keluaran suara 44100 Hz (Allow44100HzAudio)", hz, 1);
}

// ================================================================ Batch 57 (v1.61): bug di skrip misi (main.scm & script.img)
// Bug-nya dicatat Almamu di sa_scm_sources/sa_modern (sebagian dari SilentPatch) untuk versi PC. Setiap titik dicocokkan dengan
// skrip Android 2.10 yang dibongkar; yang tidak ada di Android tidak dipasang. OBB tidak diubah: skrip dibetulkan di memori.
// Banyak skrip menghitung sekali per frame. Angkanya di skrip diganti tiap frame menurut lama frame (k = lama frame / frame 30 FPS),
// jadi di 30 FPS sama persis dengan aslinya.
enum { SC_FIX, SC_ALT, SC_POW, SC_LIN, SC_EDIV, SC_DIVK, SC_EMUL, SC_FRM };
typedef struct {
    uint32_t off; uint8_t type, imm, len; // imm: letak angka di dalam instruksi
    uint8_t orig[10], alt[10];
    float c;
} ScItem;
#include "script_fix.inc"
enum { SC_GROUPS = sizeof kScGroups / sizeof *kScGroups };
static uint8_t** g_scActive; // CTheScripts::pActiveScripts
static uint8_t g_scSaid[SC_GROUPS];

static bool ScApply(const ScItem* it, uint8_t* base, float k, bool tick) {
    uint8_t* p = base + it->off;
    if (it->type == SC_FIX || it->type == SC_ALT) {
        const bool isOrig = !memcmp(p, it->orig, it->len);
        if (!isOrig && memcmp(p, it->alt, it->len)) return false;
        const bool wantOrig = it->type == SC_ALT && tick; // SC_ALT: langkahnya hanya 30 kali per detik
        if (isOrig != wantOrig) memcpy(p, wantOrig ? it->orig : it->alt, it->len);
        return true;
    }
    if (memcmp(p, it->orig, it->imm)) return false;
    float v = it->c;
    switch (it->type) {
        case SC_POW: v = powf(v, k); break;                       // x *= c
        case SC_LIN: v = v * k; break;                            // x += c
        case SC_EDIV: v = 1 / (1 - powf(1 - 1 / v, k)); break;    // x += selisih / c
        case SC_DIVK: v = v / k; break;                           // x += y / c
        case SC_EMUL: v = 1 - powf(1 - v, k); break;              // sisa dorongan: selisih * c
        case SC_FRM: { float n = v / k; p[it->imm] = (uint8_t)(n > 127 ? 127 : n + 0.5f); return true; } // jumlah frame
    }
    memcpy(p + it->imm, &v, 4);
    return true;
}
static void ScGroup(int g, uint8_t* base, float k, bool tick) {
    int ok = 0;
    for (int i = 0; i < kScGroups[g].n; i++) ok += ScApply(&kScItems[kScGroups[g].from + i], base, k, tick);
    if (!g_scSaid[g]) {
        g_scSaid[g] = 1;
        if (ok == kScGroups[g].n) LOGI("SK1 skrip %s: %d titik dibetulkan", kScGroups[g].name[0] ? kScGroups[g].name : "utama", ok);
        else LOGW("SK1 skrip %s: hanya %d dari %d titik cocok", kScGroups[g].name[0] ? kScGroups[g].name : "utama", ok, kScGroups[g].n);
    }
}
static void ScFrame(void) {
    uint8_t* s = *g_scActive;
    if (!s) return;
    const float k = g_fp[V_K].f;
    const bool tick = g_fpTick;
    if (!(k > 0.01f && k < 10)) return;
    const uint8_t* last = NULL;
    for (int n = 0; s && n < 256; s = *(uint8_t**)s, n++) {
        uint8_t* b = *(uint8_t**)(s + 0x18); // awal skrip: SCRIPT_NAME 'NAMA'
        if (!b || b == last || b[0] != 0xA4 || b[1] != 3 || b[2] != 9) continue;
        last = b;
        for (int g = 0; g < SC_GROUPS - 1; g++)
            if (!strncmp((const char*)b + 3, kScGroups[g].name, 8)) { ScGroup(g, b, k, tick); break; }
    }
    ScGroup(SC_GROUPS - 1, g_scSpace, k, tick); // skrip utama
}

static void InstallScripts(void* h) {
    uint8_t* space = (uint8_t*)Sym(h, "_ZN11CTheScripts11ScriptSpaceE");
    g_scActive = (uint8_t**)Sym(h, "_ZN11CTheScripts14pActiveScriptsE");
    if (space && g_scActive && o_FpTimer) {
        g_scSpace = space;
        g_scFrame = ScFrame;
        LOGI("OK SK1 bug skrip misi: %d titik di %d skrip", (int)(sizeof kScItems / sizeof *kScItems), (int)SC_GROUPS);
        g_ok++;
    } else { LOGW("LEWATI SK1 bug skrip misi"); g_skip++; }
    // SET_CAR_CRUISE_SPEED dengan angka negatif (truk di "Cop Wheels" sedang pelan) menjadi 255 = secepat mungkin. Sekarang 0.
    static const Word speed[] = {{0x3F5E6C, 0x1E38000B, 0x1E39000B}}; // fcvtzs -> fcvtzu
    PatchWords("SK2 mobil di belakang truk tidak mengebut (Cop Wheels)", speed, 1);
}

// ================================================================ Batch 58: sisa bug kode dari sa_modern
// --- QB1 setang Quadbike berputar sendiri. CQuadBike::PreRender memutar setang memakai m_fAnimLeanLeft, dan
// CBike::ProcessRiderAnims terus menggesernya ke arah belokan walau animasi menyetir sedang diganti animasi lain
// (kaki turun, mundur, menembak dari motor), jadi setang berputar sedangkan tangan CJ diam. Selama animasi itu ada, miringnya
// dianggap 0 (SilentPatch, MIT; Wesser). Hanya quad: motor lain memutar setangnya dari sudut setir.
typedef void (*RiderAnims_t)(char*, char*, char*, void*, short);
static RiderAnims_t o_RiderAnims;
static void* (*g_qbAssoc)(void*, unsigned);
static void h_RiderAnims(char* ped, char* veh, char* ride, void* hand, short flags) {
    if (*(int*)(veh + 0x738) != 2) { o_RiderAnims(ped, veh, ride, hand, flags); return; } // VEHICLE_TYPE_QUADBIKE
    const float* v = (const float*)(veh + 0x68);                      // m_vecMoveSpeed
    const float* m = *(const float**)(veh + 0x18);                    // matriks; arah depan di +0x10
    bool still = m && fabsf(v[0] * m[4] + v[1] * m[5] + v[2] * m[6]) < 0.02f; // PED_BIKE_FOOTDOWN_SPEED
    void* clump = *(void**)(ped + 0x20);
    if (!still && clump)
        still = g_qbAssoc(clump, 200) || g_qbAssoc(clump, 202) || g_qbAssoc(clump, 203) || g_qbAssoc(clump, 204); // mundur, menembak
    float* lean = (float*)(ride + 8); // m_fLeanAngle, di fungsi ini hanya dipakai untuk target miring
    const float keep = *lean;
    if (still) *lean = 0;
    o_RiderAnims(ped, veh, ride, hand, flags);
    *lean = keep;
}
static void InstallQuad(void* h) {
    g_qbAssoc = (void* (*)(void*, unsigned))Sym(h, "_Z30RpAnimBlendClumpGetAssociationP7RpClumpj");
    if (g_qbAssoc) HookSlot("QB1 setang Quadbike tidak berputar sendiri", 0x83DEA8, 0x688670, (void*)h_RiderAnims, (void**)&o_RiderAnims);
    else { LOGW("LEWATI QB1 setang Quadbike"); g_skip++; }
}

// ================================================================ Batch 59: enam bug terakhir dari daftar sa_modern
// --- FL1 tangga Firela. UpdateMovingCollision dan PreRender mengenal tangganya, tapi ProcessControl tidak pernah
// memanggilnya, dan tombol hidrolik di layar tidak pernah muncul. Di sini tombolnya dipakai seperti di Packer: sekali ketuk
// naik, ketuk lagi turun. GetCarGunUpDown membaca model dari mobil yang diberikan, jadi modelnya dipinjam sebentar.
typedef void (*AutoPC_t)(char*);
static AutoPC_t o_AutoPC;
static int16_t (*g_carGunUD)(void*, bool, void*, float, bool);
static void* (*g_flPad)(void*);
static bool (*g_flIsPlayer)(const void*);
static float* g_flStep;
static void h_AutoPC(char* car) {
    o_AutoPC(car);
    if (*(int16_t*)(car + 0x32) != 544 || *(uint8_t*)(car + 0x5A) >> 3) return; // Firela, STATUS_PLAYER
    void* drv = *(void**)(car + 0x5A0);
    if (!drv || !g_flIsPlayer(drv)) return;
    void* pad = g_flPad(drv);
    if (!pad) return;
    *(int16_t*)(car + 0x32) = 443; // MODEL_PACKER
    int dir = g_carGunUD(pad, true, car, 2500.0f, false);
    *(int16_t*)(car + 0x32) = 544;
    uint16_t* hyd = (uint16_t*)(car + 0xA88); // m_nSuspensionHydraulics, 0..2500
    car[0xA8A] = car[0xA88]; car[0xA8B] = car[0xA89];
    int step = (int)(20.0f * *g_flStep + 0.5f);
    if (step < 1) step = 1;
    int v = *hyd + (dir > 10 ? step : dir < -10 ? -step : 0);
    *hyd = (uint16_t)(v < 0 ? 0 : v > 2500 ? 2500 : v);
}

// --- GC1 Good Citizen Bonus. Bonus $50 untuk memukul penjahat yang sedang kabur dari polisi memakai tanda
// bBeingChasedByPolice yang tidak pernah dinyalakan siapa pun. Sekarang dinyalakan kalau ped itu sedang kabur dari polisi;
// satu kali per ped, dan polisinya mengucapkan terima kasih (SilentPatch, MIT).
typedef void (*ReportCrime_t)(int, char*, char*);
static ReportCrime_t o_ReportCrime;
static bool (*g_gcValid)(void*);
static void* (*g_gcEvent)(void*);
static int16_t (*g_gcSay)(void*, uint16_t, uint32_t, float, uint8_t, uint8_t, uint8_t);
static void h_ReportCrime(int type, char* vic, char* by) {
    if (type == 2 && vic && by && *(uint32_t*)(by + 0x720) <= 1 && (vic[0x5A] & 7) == 3 && g_gcValid(vic) &&
        *(int*)(**(char***)(by + 0x540) + 0x2C) == 0) { // CRIME_HIT_PED, pemain tanpa bintang
        if (vic[0x586] & 0x80) return; // bonusnya sudah diberikan
        char* intel = *(char**)(vic + 0x538);
        void** ev = intel ? (void**)g_gcEvent(intel + 0x70) : NULL;
        if (ev && ((int (*)(void*))(*(void***)ev)[2])(ev) == 26) { // EVENT_PED_TO_FLEE
            char* cop = (char*)ev[2];
            if (cop && *(int*)(cop + 0x720) == 6) {
                if ((*(int*)(vic + 0x54C) & ~1) == 0x36) return; // sedang/sudah mati
                vic[0x586] |= 0x80;
                g_gcSay(cop, 113, 0, 1.0f, 0, 0, 0); // CONTEXT_GLOBAL_GOOD_CITIZEN
            }
        }
    }
    o_ReportCrime(type, vic, by);
}
static uint16_t* (*o_gcText)(void*, const char*);
static uint16_t* h_gcText(void* text, const char* key) { // GOODBOY tidak ada di berkas teks game
    static uint16_t own[] = u"$50 Good Citizen Bonus!";
    uint16_t* t = o_gcText(text, key);
    return t && *t ? t : own;
}

// --- PJ1 cat (paint job) mobil yang baru diminta belum tercatat sampai mobilnya digambar, jadi garasi menyimpan "tanpa cat".
static int (*o_RemapIndex)(char*);
static char** g_pjModels;
static int (*g_pjNum)(void*);
static int h_RemapIndex(char* veh) {
    int r = o_RemapIndex(veh);
    void* want = *(void**)(veh + 0x748); // m_newRemapTxdName
    char* mi = g_pjModels[*(int16_t*)(veh + 0x32)];
    if (r != -1 || !want || !mi) return r;
    for (int i = 0, n = g_pjNum(mi); i < n; i++)
        if (*(void**)(mi + 0x688 + 8 * i) == want) return i;
    return -1;
}

// --- MF1 fase bulan. Bayangannya digambar ke alpha layar, padahal layar game (RGB565) tidak punya alpha, jadi bulan
// selalu purnama. Bulan sekarang digambar sebagai kisi yang gelap di bagian bayangannya.
#include "moon_phase.inc"
typedef void (*Sprite_t)(float, float, float, float, float, uint8_t, uint8_t, uint8_t, int16_t, float, uint8_t, uint8_t, uint8_t, float, float);
static Sprite_t o_MoonSprite;
static int (*g_im2d)(int, void*, int);
static uint8_t* g_moonDay;
static void h_MoonSprite(float x, float y, float z, float w, float h, uint8_t r, uint8_t g, uint8_t b, int16_t mult, float rz,
                         uint8_t a, uint8_t fu, uint8_t fv, float p1, float p2) {
    static MoonVert verts[MOON_VERTS];
    const uint8_t col[3] = {(uint8_t)(r * mult >> 8), (uint8_t)(g * mult >> 8), (uint8_t)(b * mult >> 8)};
    o_MoonSprite(x, y, z, w, h, 0, 0, 0, mult, rz, a, fu, fv, p1, p2); // hitam (tidak terlihat): mengisi z dan rhw
    const MoonVert* v0 = (const MoonVert*)(g_base + 0xD20714);         // CSprite: verts[0]
    int n = MoonMesh(verts, *g_moonDay, x, y, w, h, v0->z, v0->rhw, col);
    g_im2d(4, verts, n); // rwPRIMTYPETRISTRIP
}

static void InstallSaModernLast(void* h) {
    {   // FL1
        g_carGunUD = (int16_t (*)(void*, bool, void*, float, bool))Sym(h, "_ZN4CPad15GetCarGunUpDownEbP11CAutomobilefb");
        g_flPad = (void* (*)(void*))Sym(h, "_ZN10CPlayerPed16GetPadFromPlayerEv");
        g_flIsPlayer = (bool (*)(const void*))Sym(h, "_ZNK4CPed8IsPlayerEv");
        g_flStep = (float*)Sym(h, "_ZN6CTimer12ms_fTimeStepE");
        if (g_carGunUD && g_flPad && g_flIsPlayer && g_flStep)
            HookSlot("FL1 tangga Firela bisa dinaikkan", 0x83BBA8, 0x67459C, (void*)h_AutoPC, (void**)&o_AutoPC);
        else { LOGW("LEWATI FL1 tangga Firela"); g_skip++; }
    }
    {   // GC1
        g_gcValid = (bool (*)(void*))Sym(h, "_Z17IsPedPointerValidP4CPed");
        g_gcEvent = (void* (*)(void*))Sym(h, "_ZNK20CEventHandlerHistory15GetCurrentEventEv");
        g_gcSay = (int16_t (*)(void*, uint16_t, uint32_t, float, uint8_t, uint8_t, uint8_t))Sym(h, "_ZN4CPed3SayEtjfhhh");
        if (g_gcValid && g_gcEvent && g_gcSay) {
            if (PatchBL("GC1 teks Good Citizen Bonus", 0x4CA028, 0x97F53DC2, (void*)h_gcText, (void**)&o_gcText))
                HookSlot("GC1 Good Citizen Bonus", 0x840738, 0x4C9E00, (void*)h_ReportCrime, (void**)&o_ReportCrime);
        } else { LOGW("LEWATI GC1 Good Citizen Bonus"); g_skip++; }
    }
    {   // CW1 senjata tangan & parasut dari cheat berisi 0 peluru, dianggap kosong oleh CPickup::Update. Sekarang 1.
        static const Word w[] = {{0x3C1594, 0x2A1F03E2, 0x320003E2}, {0x3C1678, 0x2A1F03E2, 0x320003E2},  // pisau
                                 {0x3C180C, 0x2A1F03E2, 0x320003E2}, {0x3C18C0, 0x2A1F03E2, 0x320003E2},  // gergaji mesin
                                 {0x3C1A30, 0x2A1F03E2, 0x320003E2}, {0x3C27E4, 0x2A1F03E2, 0x320003E2},  // dildo, katana
                                 {0x3C2A24, 0x2A1F03E2, 0x320003E2}};                                     // parasut
        PatchWords("CW1 senjata tangan dari cheat tidak tertukar", w, 7);
    }
    {   // PJ1
        g_pjModels = (char**)Sym(h, "_ZN10CModelInfo16ms_modelInfoPtrsE");
        g_pjNum = (int (*)(void*))Sym(h, "_ZN17CVehicleModelInfo12GetNumRemapsEv");
        if (g_pjModels && g_pjNum) HookSlot("PJ1 cat mobil tersimpan di garasi", 0x83E758, 0x6A59F4, (void*)h_RemapIndex, (void**)&o_RemapIndex);
        else { LOGW("LEWATI PJ1 cat mobil"); g_skip++; }
    }
    {   // ST1 meter ke kaki: dibagi 0,3 -> dikali 3,28125 (1 kaki = 0,3048 m, sisa selisih 0,01%)
        static const Word w[] = {{0x4FDE90, 0xD00011A8, 0x52A80A48}, // movz w8, #0x4052, lsl #16
                                 {0x4FDE98, 0xBD490101, 0x1E270101}, // fmov s1, w8
                                 {0x4FDEA8, 0x1E211800, 0x1E210800}}; // fmul s0, s0, s1
        PatchWords("ST1 satuan kaki di Stats", w, 3);
    }
    {   // MF1
        g_im2d = (int (*)(int, void*, int))Sym(h, "_Z28RwIm2DRenderPrimitive_BUGFIX15RwPrimitiveTypeP14RwOpenGLVertexi");
        g_moonDay = (uint8_t*)Sym(h, "_ZN6CClock17ms_nGameClockDaysE");
        if (g_im2d && g_moonDay) PatchBL("MF1 fase bulan", 0x6C2E7C, 0x97ED7E11, (void*)h_MoonSprite, (void**)&o_MoonSprite);
        else { LOGW("LEWATI MF1 fase bulan"); g_skip++; }
    }
}

// ================================================================ Batch 60: MTA:SA (mtasa-blue, GPLv3) dan gtasa_crashfix
// Bug & cara mencegahnya dari catatan MTA, kodenya ditulis ulang untuk 2.10. Penjaga crash hanya mencatat sekali per jenis.
static void CrashSaid(int id, const char* what) {
    static uint32_t said;
    if (said & (1u << id)) return;
    said |= 1u << id;
    LOGW("CG%d crash dicegah: %s", id, what);
}
static void* (*g_cgPlayer)(int);

// --- CG1/CG2 ped ditarik keluar / mati di mobil yang sudah tidak ada: tugasnya selesai saja.
typedef void* (*Task_t)(char*, char*);
static Task_t o_DragOut, o_DieInCar;
static void* h_DragOut(char* task, char* ped) {
    if (*(void**)(ped + 0x708)) return o_DragOut(task, ped);
    CrashSaid(1, "ped ditarik keluar dari mobil yang sudah hilang");
    return NULL;
}
static void* h_DieInCar(char* task, char* ped) {
    if (*(void**)(ped + 0x708)) return o_DieInCar(task, ped);
    CrashSaid(2, "ped mati di mobil yang sudah hilang");
    return NULL;
}
// --- CG3 CJ bertanda "di mobil" tanpa mobil: CPlaceName::Process membaca posisi mobilnya.
static void (*o_PlaceName)(void*);
static void h_PlaceName(void* self) {
    char* ped = (char*)g_cgPlayer(-1);
    if (!ped) return;
    if ((ped[0x585] & 1) && !*(void**)(ped + 0x708)) { ped[0x585] &= ~1; CrashSaid(3, "CJ bertanda di mobil tanpa mobil"); }
    o_PlaceName(self);
}
// --- CG4 pintu garasi yang tidak punya benda asal (dibuat skrip/mod).
static void (*o_GarageDoor)(char*);
static void h_GarageDoor(char* obj) {
    if (*(void**)(obj + 0x1E8)) o_GarageDoor(obj);
    else CrashSaid(4, "pintu garasi tanpa benda asal");
}
// --- CG5 model kendaraan (mod) tanpa simpul roda.
static void (*o_WheelPosn)(char*, int, float*, bool);
static void* (*g_cgFrame)(void*, int);
static void h_WheelPosn(char* mi, int num, float* pos, bool skip) {
    void* clump = *(void**)(mi + 0x40);
    if (clump && g_cgFrame(clump, ((const int*)(g_base + 0x745FDC))[num])) { o_WheelPosn(mi, num, pos, skip); return; }
    pos[0] = pos[1] = pos[2] = 0;
    CrashSaid(5, "model kendaraan tanpa simpul roda (wheel_xx_dummy)");
}
// --- CG6 suara langkah untuk ped yang belum punya animasi.
static void (*o_FootSteps)(char*);
static void* (*g_cgFirstAnim)(void*);
static void h_FootSteps(char* ped) {
    void* clump = *(void**)(ped + 0x20);
    if (clump && g_cgFirstAnim(clump)) o_FootSteps(ped);
    else CrashSaid(6, "langkah kaki ped tanpa animasi");
}
// --- CG7 carcols.dat (mod) berisi nama mobil yang tidak ada: barisnya dibaca ke model kosong.
static void* (*o_ColModelA)(const char*, int*);
static void* (*o_ColModelB)(const char*, int*);
static void* ColModel(void* mi, const char* name) {
    static char empty[0x1000];
    if (mi) return mi;
    LOGW("CG7 carcols.dat: model '%s' tidak ada, dilewati", name);
    return empty;
}
static void* h_ColModelA(const char* name, int* id) { return ColModel(o_ColModelA(name, id), name); }
static void* h_ColModelB(const char* name, int* id) { return ColModel(o_ColModelB(name, id), name); }
// --- CG8 posisi kereta di rel yang rusak (NaN/tak hingga/sangat jauh) membuat putaran "kurangi panjang rel" tidak selesai.
static void (*o_TrainPC)(char*);
static void h_TrainPC(char* t) {
    float* pos = (float*)(t + 0x760); // m_fPositionOnTrack; kecepatannya di 0x75C
    if (!(fabsf(*pos) < 200000.0f)) { *pos = 0; *(float*)(t + 0x75C) = 0; CrashSaid(8, "posisi kereta di rel rusak (game bisa macet)"); }
    o_TrainPC(t);
}

// --- XP1 satu ledakan melukai benda yang sama berkali-kali kalau benda itu ada di perbatasan sektor peta (50 m): tiap
// sektor punya daftarnya sendiri dan tidak ada yang ingat siapa yang sudah kena.
typedef struct PNode { void* item; struct PNode* next; } PNode; // CPtrNode; CPtrList = penunjuk ke node pertama
typedef void (*Explode_t)(const float*, float, float, void*, void*, bool, float);
typedef void (*ExplodeList_t)(PNode**, const float*, float, float, void*, void*, bool, float);
typedef struct { void* hit[512]; int n; } ExSeen;
static ExSeen* g_exSeen;
static Explode_t o_Explode;
static ExplodeList_t o_ExList[3];
static void h_Explode(const float* pos, float r, float imp, void* what, void* who, bool quick, float dmg) {
    ExSeen seen, *up = g_exSeen; // ledakan bisa memicu ledakan lain di dalamnya
    seen.n = 0;
    g_exSeen = &seen;
    o_Explode(pos, r, imp, what, who, quick, dmg);
    g_exSeen = up;
}
static void h_ExList(PNode** list, const float* pos, float r, float imp, void* what, void* who, bool quick, float dmg) {
    ExSeen* s = g_exSeen;
    if (!s) { o_ExList[0](list, pos, r, imp, what, who, quick, dmg); return; }
    for (PNode* n = *list; n;) {
        void* e = n->item;
        n = n->next; // seperti aslinya: node berikut diambil dulu
        bool again = false;
        for (int i = 0; i < s->n && !again; i++) again = s->hit[i] == e;
        if (again) continue;
        if (s->n < 512) s->hit[s->n++] = e;
        PNode one = {e, NULL}, *head = &one;
        o_ExList[0](&head, pos, r, imp, what, who, quick, dmg);
    }
}

// --- HF48 angka uang di HUD mengejar uang sebenarnya satu langkah per frame. Langkah di luar hitungan 1/30 detik dibatalkan.
static void (*o_PlayerScore)(char*, int);
static void h_PlayerScore(char* pl, int id) {
    int* shown = (int*)(pl + 0xF4);
    const int was = *shown;
    o_PlayerScore(pl, id);
    if (g_fpTick) return;
    int d = abs(*shown - was);
    if (d == 1 || d == 42 || d == 123 || d == 1234 || d == 12345) *shown = was;
}
// --- HF49 gumpalan kabut (cuaca berkabut) terbawa angin per frame.
static char* g_fogData; // CClouds::ms_mf: bUsed[50] di 0, fSpeedFactor[50] di 0x4F0
static void h_FogUpdate(void) {
    const float k = g_fp[V_K].f;
    float* speed = (float*)(g_fogData + 0x4F0);
    float keep[50];
    bool used[50];
    for (int i = 0; i < 50; i++) if ((used[i] = g_fogData[i] != 0)) { keep[i] = speed[i]; speed[i] *= k; }
    ((void (*)(void))(g_base + 0x6C5384))();
    for (int i = 0; i < 50; i++) if (used[i]) speed[i] = keep[i];
}
// --- HF50 pecahan benda (kotak, pagar, papan) hilang lebih cepat: umurnya dihitung per frame.
static void (*o_BreakUpdate)(char*, float);
static void h_BreakUpdate(char* b, float ts) {
    if (g_fpTick) { o_BreakUpdate(b, ts); return; }
    char* grp = *(char**)(b + 8);
    int n = *(int*)(b + 4), age = *(int*)(b + 0x10);
    for (int i = 0; grp && i < n; i++) if (*(int*)(grp + i * 0x80 + 0x78) > 0) ++*(int*)(grp + i * 0x80 + 0x78);
    o_BreakUpdate(b, ts);
    *(int*)(b + 0x10) = age;
}

static void InstallMta(void* h) {
    g_cgPlayer = (void* (*)(int))Sym(h, "_Z13FindPlayerPedi");
    g_cgFrame = (void* (*)(void*, int))Sym(h, "_ZN15CClumpModelInfo14GetFrameFromIdEP7RpClumpi");
    g_cgFirstAnim = (void* (*)(void*))Sym(h, "_Z35RpAnimBlendClumpGetFirstAssociationP7RpClump");
    HookSlot("CG1 ditarik keluar tanpa mobil", 0x837588, 0x6146D8, (void*)h_DragOut, (void**)&o_DragOut);
    HookSlot("CG2 mati di mobil tanpa mobil", 0x8346D8, 0x5F0630, (void*)h_DieInCar, (void**)&o_DieInCar);
    if (g_cgPlayer) PatchBL("CG3 nama wilayah tanpa mobil", 0x504CC8, 0x97FFFF5E, (void*)h_PlaceName, (void**)&o_PlaceName);
    else g_skip++;
    HookSlot("CG4 pintu garasi tanpa benda asal", 0x8424C8, 0x3DA994, (void*)h_GarageDoor, (void**)&o_GarageDoor);
    if (g_cgFrame) HookSlot("CG5 kendaraan tanpa simpul roda", 0x840090, 0x45FB68, (void*)h_WheelPosn, (void**)&o_WheelPosn);
    else g_skip++;
    if (g_cgFirstAnim) PatchBL("CG6 langkah kaki tanpa animasi", 0x598CE4, 0x940000E5, (void*)h_FootSteps, (void**)&o_FootSteps);
    else g_skip++;
    PatchBL("CG7 carcols.dat dengan mobil yang tidak ada (1)", 0x558144, 0x97F32533, (void*)h_ColModelA, (void**)&o_ColModelA);
    PatchBL("CG7 carcols.dat dengan mobil yang tidak ada (2)", 0x558238, 0x97F324F6, (void*)h_ColModelB, (void**)&o_ColModelB);
    HookSlot("CG8 posisi kereta rusak", 0x83D0B0, 0x6A0A20, (void*)h_TrainPC, (void**)&o_TrainPC);
    // XP1: tanpa hook TriggerExplosion (g_exSeen kosong) daftar sektor berjalan seperti aslinya
    if (PatchBL("XP1 ledakan: daftar kendaraan", 0x50B05C, 0x94000026, (void*)h_ExList, (void**)&o_ExList[0]) &&
        PatchBL("XP1 ledakan: daftar ped", 0x50B080, 0x9400001D, (void*)h_ExList, (void**)&o_ExList[1]) &&
        PatchBL("XP1 ledakan: daftar benda", 0x50B0A4, 0x94000014, (void*)h_ExList, (void**)&o_ExList[2]))
        HookSlot("XP1 satu ledakan melukai sekali", 0x847A48, 0x50AF60, (void*)h_Explode, (void**)&o_Explode);
    if (o_FpTimer) {
        HookSlot("HF48 angka uang di HUD", 0x846998, 0, (void*)h_PlayerScore, (void**)&o_PlayerScore);
        g_fogData = (char*)Sym(h, "_ZN7CClouds5ms_mfE");
        if (g_fogData) PatchB("HF49 kabut bergerak", 0x6C5994, 0x17FFFE7C, (void*)h_FogUpdate);
        else g_skip++;
        PatchBL("HF50 umur pecahan benda", 0x53B008, 0x97FFFEA3, (void*)h_BreakUpdate, (void**)&o_BreakUpdate);
    } else { LOGW("LEWATI HF48-HF50: pengatur waktu tidak terpasang"); g_skip++; }
}

// ================================================================ Batch 61: gtasa_vita (TheFloW dkk., MIT) & Framerate Vigilante
// --- HD1 tekstur CJ (kulit, baju, tato, rambut) 2x lebih tajam. Datanya ikut di OBB (texdb/playerhi) dan gamenya sudah
// punya jalurnya, tapi UseHiDetailPlayer selalu menjawab "tidak". Dijawab "ya" hanya kalau berkasnya memang ada.
static int (*g_osOpen)(int, void**, const char*, int);
static void (*g_osClose)(void*);
static void* o_HiPlayer;
static bool h_HiPlayer(void) {
    static int have = -1;
    if (have < 0) {
        static const char* const files[] = {"texdb/playerhi/playerhi.txt", "texdb/playerhi/playerhi.pvr.dat", "texdb/playerhi/playerhi.pvr.tmb"};
        have = 1;
        for (int i = 0; i < 3; i++) {
            void* f = NULL;
            if (g_osOpen(0, &f, files[i], 0) == 0 && f) g_osClose(f);
            else { have = 0; break; }
        }
        LOGI(have ? "HD1 tekstur CJ: memakai playerhi" : "HD1 tekstur CJ: playerhi tidak ada di data game, memakai yang biasa");
    }
    return have;
}
// --- RV1 Resume di menu utama hanya melihat simpanan otomatis (8) & checkpoint (9), dan pilihannya tidak pernah dihitung
// ulang. Sekarang simpanan paling baru dari semua slot, dihitung setiap menu dibuka.
static bool (*o_HasResume)(void*);
static void (*g_saveName)(void*, int, char*);
static uint64_t (*g_osDate)(int, const char*);
static void* g_saveHelper;
static int* g_resumeSlot;
static bool h_HasResume(void* self) {
    uint64_t best = 0;
    int slot = -1;
    for (int i = 0; i < 10; i++) {
        char name[260];
        name[0] = 0;
        g_saveName(g_saveHelper, i, name);
        uint64_t d = g_osDate(1, name);
        if (d > best) { best = d; slot = i; }
    }
    if (slot >= 0) *g_resumeSlot = slot;
    return o_HasResume(self);
}
static void InstallVita(void* h) {
    g_osOpen = (int (*)(int, void**, const char*, int))Sym(h, "_Z11OS_FileOpen14OSFileDataAreaPPvPKc16OSFileAccessType");
    g_osClose = (void (*)(void*))Sym(h, "_Z12OS_FileClosePv");
    if (g_osOpen && g_osClose) HookSlot("HD1 tekstur CJ resolusi penuh", 0x845BF8, 0x352A10, (void*)h_HiPlayer, &o_HiPlayer);
    else { LOGW("LEWATI HD1 tekstur CJ"); g_skip++; }
    g_saveName = (void (*)(void*, int, char*))Sym(h, "_ZN8C_PcSave20GenerateGameFilenameEiPc");
    g_osDate = (uint64_t (*)(int, const char*))Sym(h, "_Z14OS_FileGetDate14OSFileDataAreaPKc");
    g_saveHelper = Sym(h, "PcSaveHelper");
    g_resumeSlot = (int*)Sym(h, "lastSaveForResume");
    if (g_saveName && g_osDate && g_saveHelper && g_resumeSlot)
        HookSlot("RV1 Resume memuat simpanan terbaru", 0x8444D0, 0x35A680, (void*)h_HasResume, (void**)&o_HasResume);
    else { LOGW("LEWATI RV1 Resume"); g_skip++; }
}

// ================================================================ Batch 62: fitur yang ada di gamenya tapi tidak pernah dijalankan
// --- PF1-PF3 efek PC yang kodenya utuh di libGTASA tapi tidak dipanggil RenderEffects versi Android: kabut di atas air,
// gumpalan kabut San Fierro, awan tebal di ketinggian. Tempatnya sama dengan PC: sesudah meriam air.
static void (*o_WaterCannons)(void);
static void (*g_pfWaterFog)(void);
static void (*g_pfFog)(void);
static void (*g_pfClouds)(void);
#define g_pfVisuals ((int*)(GAME_SETTINGS + 0x10)) // Visual Effects: 0-3, sama dengan syarat burung (>= 2)
static int* g_pfDensity;      // lapisan kabut air
static uint8_t* g_pfFogCol;   // warna tiap lapisan
static float* g_pfFoggy;      // CWeather::Foggyness_SF
static float* g_pfWind;       // langkah awan per frame
static void** g_pfCloudTex;   // [1] = cloudmasked
static char* g_pfVc;          // CClouds::ms_vc, teksturnya di 0x1518
static bool PfTex(void* const* t) { return *t && **(void***)t; } // tekstur ada dan punya raster
static void h_WaterCannons(void) {
    o_WaterCannons();
    if (*g_pfVisuals < 2) return;
    if (g_pfWaterFog) g_pfWaterFog();
    if (g_pfFog && *g_pfFoggy > 0 && PfTex(&g_pfCloudTex[1])) {
        const float was = *g_pfFoggy;
        *g_pfFoggy = was * 1.5f; // layar 16 bit membulatkan alpha tipisnya jadi hilang
        g_pfFog();
        *g_pfFoggy = was;
    }
    if (g_pfClouds && PfTex((void* const*)(g_pfVc + 0x1518))) {
        *g_pfWind = o_FpTimer ? 0.1f * g_fp[V_K].f : 0.1f;
        g_pfClouds();
    }
}

// --- VB1 getar HP. Setelan "Vibration Feedback" ada di menu dan gamenya mengisi lama & kuat getar (tabrakan, ledakan,
// tembakan, petir, skrip), tapi pustaka getarnya dibuang dari versi 64-bit: tidak ada yang membaca. Di sini dibaca tiap
// frame lalu dikirim ke Vibrator Android dari thread sendiri, supaya game tidak menunggu.
static char* g_vbPad;                 // CPad::Pads[0]: ShakeDur (ms, int16) di 0x10E, ShakeFreq (0-255) di 0x112
static JNIEnv* (*g_vbEnv)(void);
static JavaVM* g_vbVm;
static pthread_mutex_t g_vbLock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_vbCond = PTHREAD_COND_INITIALIZER;
static int g_vbMs = -1, g_vbAmp;      // permintaan terakhir: -1 = tidak ada, 0 = berhenti
static atomic_bool g_vbDead;
static bool VbBad(JNIEnv* e, const void* p) {
    if ((*e)->ExceptionCheck(e)) { (*e)->ExceptionClear(e); return true; }
    return !p;
}
static void* VbThread(void* arg) {
    (void)arg;
    JNIEnv* e = NULL;
    const char* why = "thread";
    jobject vib = NULL, attr = NULL;
    jclass fx = NULL;
    jmethodID mCancel = NULL, mOld = NULL, mNew = NULL, mShot = NULL;
    bool strength = false;
    if ((*g_vbVm)->AttachCurrentThread(g_vbVm, &e, NULL) != JNI_OK) { atomic_store(&g_vbDead, true); return NULL; }
    do {
        why = "aplikasi";
        jclass at = (*e)->FindClass(e, "android/app/ActivityThread");
        if (VbBad(e, at)) break;
        jmethodID cur = (*e)->GetStaticMethodID(e, at, "currentApplication", "()Landroid/app/Application;");
        if (VbBad(e, cur)) break;
        jobject app = (*e)->CallStaticObjectMethod(e, at, cur);
        if (VbBad(e, app)) break;
        why = "layanan getar";
        jclass ctx = (*e)->FindClass(e, "android/content/Context");
        if (VbBad(e, ctx)) break;
        jmethodID get = (*e)->GetMethodID(e, ctx, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;");
        if (VbBad(e, get)) break;
        jstring name = (*e)->NewStringUTF(e, "vibrator");
        if (VbBad(e, name)) break;
        vib = (*e)->CallObjectMethod(e, app, get, name);
        if (VbBad(e, vib)) break;
        jclass vc = (*e)->FindClass(e, "android/os/Vibrator");
        if (VbBad(e, vc)) break;
        jmethodID has = (*e)->GetMethodID(e, vc, "hasVibrator", "()Z");
        if (VbBad(e, has)) break;
        const bool motor = (*e)->CallBooleanMethod(e, vib, has);
        if (VbBad(e, vib)) break;
        if (!motor) { why = "HP tanpa motor getar"; break; }
        mCancel = (*e)->GetMethodID(e, vc, "cancel", "()V");
        if (VbBad(e, mCancel)) break;
        mOld = (*e)->GetMethodID(e, vc, "vibrate", "(J)V");
        if (VbBad(e, mOld)) break;
        why = NULL;
        // Android 8+: kuat getar bisa diatur, dan ditandai sebagai getar game
        fx = (*e)->FindClass(e, "android/os/VibrationEffect");
        if (VbBad(e, fx)) { fx = NULL; break; }
        mShot = (*e)->GetStaticMethodID(e, fx, "createOneShot", "(JI)Landroid/os/VibrationEffect;");
        if (VbBad(e, mShot)) { fx = NULL; break; }
        mNew = (*e)->GetMethodID(e, vc, "vibrate", "(Landroid/os/VibrationEffect;Landroid/media/AudioAttributes;)V");
        if (VbBad(e, mNew)) { fx = NULL; break; }
        jmethodID ctl = (*e)->GetMethodID(e, vc, "hasAmplitudeControl", "()Z");
        if (!VbBad(e, ctl)) strength = (*e)->CallBooleanMethod(e, vib, ctl);
        if (VbBad(e, vib)) strength = false;
        jclass bc = (*e)->FindClass(e, "android/media/AudioAttributes$Builder");
        if (VbBad(e, bc)) break;
        jmethodID init = (*e)->GetMethodID(e, bc, "<init>", "()V");
        if (VbBad(e, init)) break;
        jmethodID usage = (*e)->GetMethodID(e, bc, "setUsage", "(I)Landroid/media/AudioAttributes$Builder;");
        if (VbBad(e, usage)) break;
        jmethodID build = (*e)->GetMethodID(e, bc, "build", "()Landroid/media/AudioAttributes;");
        if (VbBad(e, build)) break;
        jobject b = (*e)->NewObject(e, bc, init);
        if (VbBad(e, b)) break;
        (*e)->CallObjectMethod(e, b, usage, 14); // USAGE_GAME
        if (VbBad(e, b)) break;
        attr = (*e)->CallObjectMethod(e, b, build);
        if (VbBad(e, attr)) attr = NULL;
    } while (0);
    if (why) LOGW("VB1 getar HP tidak bisa dipakai: %s", why);
    else LOGI("VB1 getar HP siap (%s)", fx ? strength ? "kuat getar bisa diatur" : "kuat getar tetap" : "cara lama");
    while (!why) {
        pthread_mutex_lock(&g_vbLock);
        while (g_vbMs < 0) pthread_cond_wait(&g_vbCond, &g_vbLock);
        const int ms = g_vbMs, amp = g_vbAmp;
        g_vbMs = -1;
        pthread_mutex_unlock(&g_vbLock);
        if ((*e)->PushLocalFrame(e, 8)) { (*e)->ExceptionClear(e); why = "memori"; break; }
        if (!ms) (*e)->CallVoidMethod(e, vib, mCancel);
        else if (fx) {
            jobject shot = (*e)->CallStaticObjectMethod(e, fx, mShot, (jlong)ms, (jint)(strength ? amp : -1)); // -1 = bawaan
            if (!(*e)->ExceptionCheck(e) && shot) (*e)->CallVoidMethod(e, vib, mNew, shot, attr);
        } else (*e)->CallVoidMethod(e, vib, mOld, (jlong)ms);
        if ((*e)->ExceptionCheck(e)) { (*e)->ExceptionClear(e); why = "ditolak Android (izin VIBRATE?)"; LOGW("VB1 getar HP berhenti: %s", why); }
        (*e)->PopLocalFrame(e, NULL);
    }
    atomic_store(&g_vbDead, true);
    (*g_vbVm)->DetachCurrentThread(g_vbVm);
    return NULL;
}
static void VbSend(int ms, int amp) {
    pthread_mutex_lock(&g_vbLock);
    g_vbMs = ms; g_vbAmp = amp;
    pthread_cond_signal(&g_vbCond);
    pthread_mutex_unlock(&g_vbLock);
}
static int64_t VbNow(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static void VbFrame(void) {
    static int left;       // sisa getar yang kita tulis sendiri; beda = game meminta yang baru
    static int64_t end;
    static bool started;
    int16_t* dur = (int16_t*)(g_vbPad + 0x10E);
    uint8_t* freq = (uint8_t*)(g_vbPad + 0x112);
    if (atomic_load(&g_vbDead)) return;
    if (*dur == left && !left) return;
    const int64_t now = VbNow();
    if (*dur != left) {
        if (*dur > 0 && *freq) {
            if (!started) {
                started = true;
                JNIEnv* e = g_vbEnv();
                pthread_t t;
                if (!e || (*e)->GetJavaVM(e, &g_vbVm) != JNI_OK || pthread_create(&t, NULL, VbThread, NULL)) {
                    LOGW("VB1 getar HP tidak bisa dimulai");
                    atomic_store(&g_vbDead, true);
                    return;
                }
                pthread_detach(t);
            }
            const int ms = *dur < 20 ? 20 : *dur > 2000 ? 2000 : *dur;
            VbSend(ms, *freq < 40 ? 40 : *freq);
            end = now + ms;
        } else if (now < end) { VbSend(0, 0); end = now; }
    }
    left = end > now ? (int)(end - now) : 0;
    *dur = (int16_t)left;
    if (!left) *freq = 0;
}

static void InstallUnused(void* h) {
    g_pfWaterFog = (void (*)(void))Sym(h, "_ZN11CWaterLevel14RenderWaterFogEv");
    g_pfFog = (void (*)(void))Sym(h, "_ZN7CClouds15MovingFogRenderEv");
    g_pfClouds = (void (*)(void))Sym(h, "_ZN7CClouds22VolumetricCloudsRenderEv");
    g_pfDensity = (int*)Sym(h, "_ZN11CWaterLevel17m_WaterFogDensityE");
    g_pfFogCol = (uint8_t*)Sym(h, "_ZN11CWaterLevel13m_WaterFogColE");
    g_pfFoggy = (float*)Sym(h, "_ZN8CWeather12Foggyness_SFE");
    g_pfWind = (float*)Sym(h, "_ZN7CClouds32m_fVolumetricCloudWindMoveFactorE");
    g_pfCloudTex = (void**)Sym(h, "gpCloudTex");
    g_pfVc = (char*)Sym(h, "_ZN7CClouds5ms_vcE");
    if (g_pfVisuals && g_pfWaterFog && g_pfFog && g_pfClouds && g_pfDensity && g_pfFogCol && g_pfFoggy && g_pfWind && g_pfCloudTex && g_pfVc) {
        if (PatchBL("PF1-PF3 kabut air, kabut San Fierro, awan tebal", 0x4D8924, 0x97F528D7, (void*)h_WaterCannons, (void**)&o_WaterCannons)) {
            // PC: 26 lapis alpha 5. Di sini 7 lapis alpha 18: tebalnya sama (40%), kerja GPU seperempatnya, dan tidak hilang di layar 16 bit
            *g_pfDensity = 7;
            g_pfFogCol[3] = 18;
            *(float*)(g_base + 0xCC69F0) = 255; // pemudar awan: mulai dari "di bawah", supaya tidak berkedip di 2 detik pertama
        }
    } else { LOGW("LEWATI PF1-PF3 efek PC"); g_skip++; }
    char* (*getPad)(int) = (char* (*)(int))Sym(h, "_ZN4CPad6GetPadEi");
    g_vbPad = getPad ? getPad(0) : NULL;
    g_vbEnv = (JNIEnv* (*)(void))Sym(h, "_Z24NVThreadGetCurrentJNIEnvv");
    if (o_FpTimer && g_vbPad && g_vbEnv) { g_vbFrame = VbFrame; g_ok++; LOGI("OK VB1 getar HP"); }
    else { LOGW("LEWATI VB1 getar HP"); g_skip++; }
}

// ================================================================ Batch 63: rumput 3D
// Game Android masih mencari segitiga tanah yang berumput di sekitar kamera dan menghitung anginnya, data/plants.dat dan
// gambarnya (txgrass*) masih ada di OBB, tapi pembaca plants.dat dan CPlantMgr::Render dikosongkan dan modelnya dibuang.
// Di sini datanya dibaca lagi (sama dengan PC) dan rumputnya dibangun sendiri (grass3d.inc), dikirim per tekstur.
#include "grass3d.inc"
typedef struct {
    uint16_t model, tex;
    uint8_t rgba[4], intensity, intensityVar;
    float sxy, sz, vxy, vz, density, bend, bendVar;
} GrPlant; // CPlantSurfPropPlantData
typedef struct { uint16_t slot; GrPlant p[3]; } GrSurf; // CPlantSurfProp
typedef struct GrLoc {
    float v[3][3], centre[3], radius, seed[3];
    uint16_t count[3];
    uint8_t surface, light, flags; // flags bit 0 = menumbuhkan tanaman
    struct GrLoc *next, *prev;
} GrLoc; // CPlantLocTri
_Static_assert(sizeof(GrPlant) == 40 && sizeof(GrSurf) == 124 && sizeof(GrLoc) == 96 && offsetof(GrLoc, count) == 64 && offsetof(GrLoc, next) == 80, "grass");
#define GR_VERTS 4096
#define GR_EXTRA 256
static GrVert g_grV[GR_VERTS];
static uint16_t g_grI[GR_VERTS / 4 * 6];
static GrLoc g_grMore[GR_EXTRA];
static bool g_grOn;
static bool (*o_PlantInit)(void);
static void* o_PlantRender;
static uint8_t (*g_grSurfId)(void*, const char*);
static GrSurf* (*g_grGet)(uint16_t);
static GrSurf* (*g_grAlloc)(uint16_t, uint8_t);
static uint64_t (*g_grOpen)(const char*, const char*);
static char* (*g_grLine)(uint64_t);
static void (*g_grClose)(uint64_t);
static void (*g_grPushTxd)(void);
static void (*g_grPopTxd)(void);
static int (*g_grFindTxd)(const char*);
static void (*g_grSetTxd)(int, const char*);
static void* (*g_grTexRead)(const char*, const char*);
static void (*g_grRsStore)(void);
static void (*g_grRsBegin)(void);
static void (*g_grRsRestore)(void);
static int (*g_grRsSet)(int, void*);
static void (*g_grMatrix)(unsigned);
static void (*g_grReset)(void);
static void (*g_grIndex)(void*, unsigned, unsigned);
static void (*g_grVertex)(void*, unsigned, unsigned, unsigned);
static void (*g_grAttrib)(unsigned, int, unsigned, uint8_t, int);
static void (*g_grDraw)(unsigned);
static bool (*g_grSphere)(void*, const float*, float);
static void* g_grSurfInfo;
static char* g_grCam;
static void** g_grTexTab[2]; // PC_PlantTextureTab0/1: dilepas sendiri oleh CPlantMgr::Shutdown
static GrLoc **g_grLists, **g_grFree;
#define g_grVisuals g_pfVisuals
static int* g_grMirror;
static float *g_grBend, *g_grWind, *g_grBalance;
static uint32_t* g_grMs;

static int GrLoadDat(void) {
    uint64_t f = g_grOpen("data\\plants.dat", "r");
    if (!f) return 0;
    int lines = 0;
    for (char* l; (l = g_grLine(f)) != NULL;) {
        char name[64];
        int who, slot, n = 0;
        float v[15];
        if (*l == ';' || *l == '#' || !*l) continue;
        if (sscanf(l, "%63s %d %d%n", name, &who, &slot, &n) < 3) continue;
        char* p = l + n;
        int k = 0;
        for (; k < 15; k++) { char* e; v[k] = strtof(p, &e); if (e == p) break; p = e; }
        const unsigned id = g_grSurfId(g_grSurfInfo, name);
        if (k < 15 || !id || slot < 0 || slot > 3) { LOGW("RG1 baris plants.dat tidak dikenal: %s", name); continue; }
        GrSurf* s = g_grGet((uint16_t)id);
        if (!s && !(s = g_grAlloc((uint16_t)id, 0))) break; // tabelnya penuh (57 permukaan)
        s->slot = (uint16_t)slot;
        s->p[who >= 0 && who < 3 ? who : 0] = (GrPlant){(uint16_t)v[0] & 3, (uint16_t)v[1] & 3, {GrByte(v[2]), GrByte(v[3]), GrByte(v[4]), GrByte(v[7])},
            GrByte(v[5]), GrByte(v[6]), v[8], v[9], v[10], v[11], v[14], v[12], v[13]};
        lines++;
    }
    g_grClose(f);
    return lines;
}
static bool h_PlantInit(void) {
    const bool ok = o_PlantInit();
    g_grOn = false;
    g_grPushTxd();
    g_grSetTxd(g_grFindTxd("particle"), NULL);
    int tex = 0;
    for (int i = 0; i < 8; i++) {
        char name[16];
        snprintf(name, sizeof name, "txgrass%d_%d", i / 4, i % 4);
        void** t = &g_grTexTab[i / 4][i % 4];
        if (!*t) *t = g_grTexRead(name, NULL);
        if (*t) tex++;
    }
    g_grPopTxd();
    if (tex < 8) { LOGW("RG1 rumput: tekstur txgrass hanya %d dari 8, dimatikan", tex); return ok; }
    const int lines = GrLoadDat();
    if (!lines) { LOGW("RG1 rumput: plants.dat tidak terbaca, dimatikan"); return ok; }
    // jatah segitiga tanah 256 -> 512: batu/semak acak game memakai jatah yang sama
    GrLoc* tail = *g_grFree;
    while (tail && tail->next) tail = tail->next;
    if (tail && tail != &g_grMore[GR_EXTRA - 1]) {
        memset(g_grMore, 0, sizeof g_grMore);
        for (int i = 0; i < GR_EXTRA; i++) {
            g_grMore[i].prev = i ? &g_grMore[i - 1] : tail;
            g_grMore[i].next = i < GR_EXTRA - 1 ? &g_grMore[i + 1] : NULL;
        }
        tail->next = g_grMore;
    }
    for (int q = 0; q < GR_VERTS / 4; q++) {
        static const uint8_t o[6] = {0, 1, 2, 0, 2, 3};
        for (int k = 0; k < 6; k++) g_grI[q * 6 + k] = (uint16_t)(q * 4 + o[k]);
    }
    g_grOn = true;
    LOGI("RG1 rumput 3D siap: %d baris plants.dat", lines);
    return ok;
}
static bool GrVisible(const float* p, float r) { return g_grSphere(g_grCam, p, r); }
static void GrFlush(int n) {
    g_grReset();
    g_grIndex(g_grI, 0x1403, (unsigned)n / 4 * 6);
    g_grVertex(g_grV, (unsigned)n * sizeof(GrVert), (unsigned)n, sizeof(GrVert));
    g_grAttrib(0, 3, 0x1406, 0, 0);
    g_grAttrib(3, 4, 0x1401, 1, 12);
    g_grAttrib(1, 2, 0x1406, 0, 16);
    g_grDraw(4);
}
static void GrSend(bool* begun, void* raster, int n) {
    if (!*begun) {
        *begun = true;
        g_grRsStore(); g_grRsBegin();
        g_grRsSet(6, (void*)1);  // uji kedalaman
        g_grRsSet(14, (void*)1); // kabut
        g_grRsSet(9, (void*)2);  // tekstur halus
        g_grMatrix(0x1700);
    }
    g_grRsSet(1, raster);
    GrFlush(n);
}
typedef struct { const GrLoc* t; float d; } GrNear;
static int GrFar(const void* a, const void* b) {
    const float x = ((const GrNear*)a)->d, y = ((const GrNear*)b)->d;
    return x < y ? 1 : x > y ? -1 : 0;
}
static void h_PlantRender(void) {
    static GrNear list[256 + GR_EXTRA];
    const int visuals = *g_grVisuals;
    if (!g_grOn || visuals < 2 || *g_grMirror) return;
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    char* mat = *(char**)(g_grCam + 0x18);
    const float* cam = (const float*)(mat ? mat + 0x30 : g_grCam + 8);
    const bool max = visuals > 2;
    GrView w = {{cam[0], cam[1], cam[2]}, max ? 60 : 40, max ? 20 : 15, *g_grBend, 0.02f + 0.03f * fminf(fmaxf(*g_grWind, 0), 2),
                (float)(*g_grMs % 3600000) * 0.001f, 1, GrVisible};
    const float end = w.farD + w.fade, night = fminf(fmaxf(*g_grBalance, 0), 1);
    int n = 0, want = 0;
    for (int s = 0; s < 4; s++)
        for (const GrLoc* t = g_grLists[s]; t && n < (int)(sizeof list / sizeof *list); t = t->next) {
            if (!(t->flags & 1)) continue;
            const float x = t->centre[0] - cam[0], y = t->centre[1] - cam[1], z = t->centre[2] - cam[2];
            const float d = sqrtf(x * x + y * y + z * z);
            if (d - t->radius > end || !g_grSphere(g_grCam, t->centre, t->radius + 1.5f)) continue;
            list[n++] = (GrNear){t, d};
            const GrSurf* f = g_grGet(t->surface);
            if (f) for (int k = 0; k < 3; k++)
                if (f->p[k].model != 0xFFFF) want += ((t->count[k] + 8) & 0xFFF8) * kGrModel[f->p[k].model].n;
        }
    if (!n) return;
    // batas kira-kira 9000 (tertinggi) atau 5000 bidang per frame; berubah pelan supaya tidak berkedip
    static float dense = 1;
    const float limit = max ? 14000 : 9000, goal = want > limit ? limit / (float)want : 1;
    dense += (goal - dense) * 0.08f;
    w.dense = dense;
    qsort(list, (size_t)n, sizeof *list, GrFar);
    static int quads, frames;
    static int64_t used;
    int sum = 0;
    bool begun = false;
    for (int set = 0; set < 2; set++) for (int tex = 0; tex < 4; tex++) {
        int fill = 0;
        void* texture = g_grTexTab[set][tex];
        void* raster = texture ? *(void**)texture : NULL;
        if (!raster) continue;
        for (int i = 0; i < n; i++) {
            const GrLoc* t = list[i].t;
            const GrSurf* s = g_grGet(t->surface);
            if (!s || (s->slot & 1) != set) continue;
            for (int k = 0; k < 3; k++) {
                const GrPlant* p = &s->p[k];
                if (p->model == 0xFFFF || p->tex != tex) continue;
                // warna: rona dari plants.dat, terang dari pencahayaan tanahnya (siang/malam)
                const float light = fminf(fmaxf((t->light & 15) / 15.f * (1 - night) + (t->light >> 4) / 15.f * 1.5f * night, 0.06f), 1);
                const float hue = fmaxf(fmaxf(p->rgba[0], p->rgba[1]), fmaxf(p->rgba[2], 1));
                const float c = 255 / hue * light * (0.7f + 0.3f * fminf(p->intensity / 210.f, 1));
                const float more = max && p->sz < 1.5f ? 1.6f : 1; // ladang jagung sudah menutupi layar
                GrTri g = {{{t->v[0][0], t->v[0][1], t->v[0][2]}, {t->v[1][0], t->v[1][1], t->v[1][2]}, {t->v[2][0], t->v[2][1], t->v[2][2]}},
                           0, (int)((float)((t->count[k] + 8) & 0xFFF8) * more), p->model, p->rgba[0] * c, p->rgba[1] * c, p->rgba[2] * c,
                           fminf(p->rgba[3] * 4.f, 240), p->sxy, p->sz, p->vxy, p->vz, p->bend, p->bendVar};
                memcpy(&g.seed, &t->seed[k], 4);
                g.seed = g.seed * 2654435761u + (uint32_t)k;
                for (int at = 0; at < g.count;) {
                    fill += GrBuild(&g, &w, &at, g_grV + fill, GR_VERTS - fill);
                    if (at >= g.count && fill < GR_VERTS - 16) break;
                    GrSend(&begun, raster, fill);
                    sum += fill / 4;
                    fill = 0;
                }
            }
        }
        if (fill) { GrSend(&begun, raster, fill); sum += fill / 4; }
    }
    if (begun) g_grRsRestore();
    if (frames < 900 && sum > 200) {
        clock_gettime(CLOCK_MONOTONIC, &t1);
        used += (t1.tv_sec - t0.tv_sec) * 1000000000LL + (t1.tv_nsec - t0.tv_nsec);
        quads += sum;
        if (++frames == 900) LOGI("RG1 rumput: rata-rata %d bidang per frame, %.2f ms di thread game", quads / 900, (double)used / 900e6);
    }
}

static void InstallGrass(void* h) {
    int bad = 0;
#define GRS(var, name) do { *(void**)&(var) = Sym(h, name); if (!(var)) bad++; } while (0)
    GRS(g_grSurfId, "_ZN14SurfaceInfos_c20GetSurfaceIdFromNameEPc");
    GRS(g_grSurfInfo, "g_surfaceInfos");
    GRS(g_grGet, "_ZN17CPlantSurfPropMgr17GetSurfPropertiesEt");
    GRS(g_grAlloc, "_ZN17CPlantSurfPropMgr19AllocSurfPropertiesEth");
    GRS(g_grOpen, "_ZN8CFileMgr8OpenFileEPKcS1_");
    GRS(g_grLine, "_ZN11CFileLoader8LoadLineEy");
    GRS(g_grClose, "_ZN8CFileMgr9CloseFileEy");
    GRS(g_grPushTxd, "_ZN9CTxdStore14PushCurrentTxdEv");
    GRS(g_grPopTxd, "_ZN9CTxdStore13PopCurrentTxdEv");
    GRS(g_grFindTxd, "_ZN9CTxdStore11FindTxdSlotEPKc");
    GRS(g_grSetTxd, "_ZN9CTxdStore13SetCurrentTxdEiPKc");
    GRS(g_grTexRead, "_Z13RwTextureReadPKcS0_");
    GRS(g_grRsStore, "_ZN12CPostEffects30ImmediateModeRenderStatesStoreEv");
    GRS(g_grRsBegin, "_ZN12CPostEffects28ImmediateModeRenderStatesSetEv");
    GRS(g_grRsRestore, "_ZN12CPostEffects32ImmediateModeRenderStatesReStoreEv");
    GRS(g_grRsSet, "_Z16RwRenderStateSet13RwRenderStatePv");
    GRS(g_grMatrix, "_Z16emu_glMatrixModej");
    GRS(g_grReset, "_Z15emu_ArraysResetv");
    GRS(g_grIndex, "_Z17emu_ArraysIndicesPvjj");
    GRS(g_grVertex, "_Z16emu_ArraysVertexPvjjj");
    GRS(g_grAttrib, "_Z22emu_ArraysVertexAttribjijhi");
    GRS(g_grDraw, "_Z21emu_ArraysDrawCurrentj");
    GRS(g_grSphere, "_ZN7CCamera15IsSphereVisibleERK7CVectorf");
    GRS(g_grCam, "TheCamera");
    GRS(g_grTexTab[0], "_ZN9CPlantMgr19PC_PlantTextureTab0E");
    GRS(g_grTexTab[1], "_ZN9CPlantMgr19PC_PlantTextureTab1E");
    GRS(g_grLists, "_ZN9CPlantMgr21m_CloseLocTriListHeadE");
    GRS(g_grFree, "_ZN9CPlantMgr22m_UnusedLocTriListHeadE");
    GRS(g_grMirror, "_ZN8CMirrors12TypeOfMirrorE");
    GRS(g_grBend, "_ZN14CGrassRenderer13m_windBendingE");
    GRS(g_grWind, "_ZN8CWeather4WindE");
    GRS(g_grBalance, "_ZN25CCustomBuildingDNPipeline17m_fDNBalanceParamE");
    GRS(g_grMs, "_ZN6CTimer22m_snTimeInMillisecondsE");
#undef GRS
    if (bad) { LOGW("LEWATI RG1 rumput 3D: %d simbol tidak ada", bad); g_skip++; return; }
    if (HookSlot("RG1 rumput 3D: data & tekstur", 0x846680, 0x390DC0, (void*)h_PlantInit, (void**)&o_PlantInit))
        HookSlot("RG1 rumput 3D: gambar", 0x844308, 0x38FE80, (void*)h_PlantRender, &o_PlantRender);
}

// ================================================================ Batch 64: blur saat ngebut/nitro & titik laser
// --- SB1 blur saat ngebut. PC menarik gambar layar dari pinggir (CPostEffects::SpeedFX), Android tidak pernah memanggilnya,
// dan nilai blur layarnya selalu 0. Syarat kecepatannya sama dengan PC, gambarnya lewat shader blur yang sudah ada: nilai
// positif = blur saat pause (aslinya), negatif = tarikan ke pinggir dengan bagian tengah tetap tajam.
static const char kSbShader[] =
    "precision mediump float;"
    "uniform sampler2D Diffuse;"
    "varying mediump vec2 Out_Tex0;"
    "varying mediump float Out_Z;"
    "uniform mediump vec4 RedGrade;"
    "uniform mediump vec4 GreenGrade;"
    "uniform mediump vec4 BlueGrade;"
    "void main(){"
    "\tvec4 color;"
    "\tif (Out_Z < 0.0) {"
    "\t\tmediump vec2 dir = vec2(0.5, 0.5) - Out_Tex0;"
    "\t\tmediump float edge = smoothstep(0.02, 0.26, dot(dir, dir));"
    "\t\tmediump vec2 dist = dir * (edge * -Out_Z);"
    "\t\tcolor = texture2D(Diffuse, Out_Tex0) * 0.16;"
    "\t\tcolor += texture2D(Diffuse, Out_Tex0 + dist * 0.125) * 0.14;"
    "\t\tcolor += texture2D(Diffuse, Out_Tex0 + dist * 0.25) * 0.13;"
    "\t\tcolor += texture2D(Diffuse, Out_Tex0 + dist * 0.375) * 0.12;"
    "\t\tcolor += texture2D(Diffuse, Out_Tex0 + dist * 0.5) * 0.11;"
    "\t\tcolor += texture2D(Diffuse, Out_Tex0 + dist * 0.625) * 0.1;"
    "\t\tcolor += texture2D(Diffuse, Out_Tex0 + dist * 0.75) * 0.09;"
    "\t\tcolor += texture2D(Diffuse, Out_Tex0 + dist * 0.875) * 0.08;"
    "\t\tcolor += texture2D(Diffuse, Out_Tex0 + dist) * 0.07;"
    "\t} else {"
    "\t\tmediump vec2 dist = vec2(0.001, 0.001) * Out_Z;"
    "\t\tcolor = texture2D(Diffuse, Out_Tex0) * 0.25;"
    "\t\tcolor += texture2D(Diffuse, Out_Tex0 + dist) * 0.175;"
    "\t\tcolor += texture2D(Diffuse, Out_Tex0 - dist) * 0.175;"
    "\t\tcolor += texture2D(Diffuse, Out_Tex0 + vec2(dist.x, -dist.y)) * 0.2;"
    "\t\tcolor += texture2D(Diffuse, Out_Tex0 + vec2(-dist.x, dist.y)) * 0.2;"
    "\t}"
    "\tcolor.a = 1.0;"
    "\tgl_FragColor.x = dot(color, RedGrade);"
    "\tgl_FragColor.y = dot(color, GreenGrade);"
    "\tgl_FragColor.z = dot(color, BlueGrade);"
    "}";
static void (*o_SetBlur)(float);
static char* (*g_sbVehicle)(int, bool);
static const float* (*g_sbSpeed)(int);
static bool *g_sbOn, *g_sbUser, *g_sbNow, *g_sbCut; // m_bSpeedFX, setelan pemain, larangan kamera frame ini, cutscene
static float* g_sbStep;
// panjang tarikan (bagian layar) dari kecepatan (1 = 180 km/jam) dan nitro (0..1)
static float SbAmount(float speed, float nitro) {
    float a = 0;
    if (speed >= 0.6f) a = 0.012f + 0.045f * fminf((speed - 0.6f) / 0.6f, 1);
    if (nitro > 0) a = fmaxf(a, 0.035f + 0.05f * fminf(nitro, 1));
    return a;
}
static void h_SetBlur(float pause) {
    static float cur;
    float goal = 0;
    char* v = g_sbVehicle(-1, false);
    if (v && *g_sbOn && *g_sbUser && *g_sbNow && !*g_sbCut) {
        const int type = *(int*)(v + 0x738); // 3-6: helikopter, pesawat, perahu, kereta (sama dengan PC: tidak ikut)
        if (type < 3 || type > 6) {
            const float *m = g_sbSpeed(-1), *mat = *(const float**)(v + 0x18);
            float nitro = 0;
            if (type == 0 && (*(uint8_t*)(v + 0x4BA) & 8) && *(float*)(v + 0xAC0) < 0 && mat) { // nitro terpasang dan menyala
                const float* mv = (const float*)(v + 0x68);
                const float ahead = mv[0] * mat[4] + mv[1] * mat[5] + mv[2] * mat[6];
                if (ahead > 0.2f) nitro = ahead * (*(float*)(v + 0x608) + 1) * 2;
            }
            goal = SbAmount(sqrtf(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]), nitro);
        }
    }
    *g_sbNow = true; // di PC dikembalikan tiap frame oleh CPostEffects::Render
    if (!(goal >= 0)) goal = 0;
    cur += (goal - cur) * fminf(*g_sbStep * 0.1f, 1);
    if (cur < 0.004f && goal == 0) cur = 0;
    o_SetBlur(pause > 0 ? pause : cur > 0 ? -cur : 0);
}

// --- LZ1 titik laser merah. CWeapon::LaserScopeDot (sisa Vice City) utuh tapi tidak ada yang memanggilnya, dan memakai
// tengah layar. Di sini titiknya di tempat peluru akan mengenai: sepanjang garis crosshair, atau ke target yang dikunci.
static void (*o_CoronaRender)(void);
static bool (*g_lzLos)(const V3S*, const V3S*, void*, void**, bool, bool, bool, bool, bool, bool, bool, bool);
static void (*g_lzCorona)(uint64_t, void*, uint8_t, uint8_t, uint8_t, uint8_t, const V3S*, float, float, uint8_t, uint8_t, uint8_t,
                          uint8_t, uint8_t, float, bool, float, bool, float, bool, bool);
static void (*g_lzFind3rd)(void*, float, V3S, V3S*, V3S*);
static char* (*g_lzPed)(int);
static char* (*g_lzTask)(void*);
static char* (*g_lzInfo)(int, int8_t);
static char* g_lzCam;
static void** g_lzIgnore;
static float* g_lzFov;
static const float* LzMat(const char* e) { return *(const float* const*)(e + 0x18); }
static bool LzAim(char* ped, bool any, V3S* from, V3S* to) { // any = semua senjata api, bukan hanya yang berlaser
    const int8_t slot = *(int8_t*)(ped + 0x8DC);
    if (slot < 0 || slot > 12) return false;
    const int gun = *(int*)(ped + 0x730 + slot * 32);
    if (any ? gun < 22 || gun > 38 : gun != 29 && gun != 30 && gun != 31 && gun != 34) return false; // laser: MP5, AK-47, M4, sniper
    const int mode = *(uint16_t*)(g_lzCam + *(uint8_t*)(g_lzCam + 0x5F) * 552 + 0x186);
    const float* c = LzMat(g_lzCam);
    if (!c) return false;
    const char* info = g_lzInfo(gun, 1);
    if (any && (!info || *(const int*)info != 1)) return false; // 1 = peluru langsung kena
    const float range = info ? *(const float*)(info + 8) : 100;
    if (mode == 7 || mode == 34 || mode == 39 || mode == 42) { // sniper & senapan orang pertama: tengah layar
        *from = (V3S){c[12] + c[4] * 0.5f, c[13] + c[5] * 0.5f, c[14] + c[6] * 0.5f};
        *to = (V3S){from->x + c[4] * range, from->y + c[5] * range, from->z + c[6] * range};
        return true;
    }
    if (mode != 53 && mode != 55 && mode != 65) return false; // bidik orang ketiga (jalan, dari mobil, menempel)
    if ((*(int*)(ped + 0x54C) | 2) == 0x3B) return false;     // sedang masuk mobil atau membajak
    char* task = g_lzTask(*(void**)(ped + 0x538));
    if (task && task[0x16]) return false;                     // senjatanya sedang tidak terarah
    const float* p = LzMat(ped);
    if (!p) return false;
    const V3S gunAt = {p[12], p[13], p[14] + 0.7f};
    char* lock = *(char**)(ped + 0x8E0);
    if (lock) {
        const float* l = LzMat(lock);
        if (!task || !l) return false;
        *from = gunAt;
        *to = (V3S){gunAt.x + (l[12] - gunAt.x) * 1.1f, gunAt.y + (l[13] - gunAt.y) * 1.1f, gunAt.z + (l[14] + 0.25f - gunAt.z) * 1.1f};
        return true;
    }
    const char* data = *(char**)(ped + 0x540);
    if (!data || !(data[0x48] & 8) || (mode == 53 && g_lzCam[0x5E])) return false; // syarat crosshair
    g_lzFind3rd(g_lzCam, range, gunAt, from, to);
    return true;
}
static void h_CoronaRender(void) {
    char* ped = g_lzPed(-1);
    V3S from, to;
    if (ped && !*g_sbCut && LzAim(ped, false, &from, &to)) {
        float hit[16] = {0}; // CColPoint (44 byte), letaknya di depan
        void* who = NULL;
        void* was = *g_lzIgnore;
        char* car = g_sbVehicle(-1, false);
        *g_lzIgnore = car ? (void*)car : (void*)ped;
        const bool any = g_lzLos(&from, &to, hit, &who, true, true, true, true, true, false, false, true);
        *g_lzIgnore = was;
        const float* c = LzMat(g_lzCam);
        if (any && c) {
            const float x = hit[0] - c[12], y = hit[1] - c[13], z = hit[2] - c[14], d = sqrtf(x * x + y * y + z * z);
            const float zoom = fminf(fmaxf(*g_lzFov / 70, 0.05f), 1); // ukuran di layar tetap walau teropong diperbesar
            const V3S at = {hit[0], hit[1], hit[2]};
            const float size = 0.03f + 0.009f * d * zoom;
            g_lzCorona(0x4C5A3031u, NULL, 255, 24, 16, 255, &at, size, 600, 0, 0, 0, 0, 0, 0, false, 0.05f + size * 0.5f, true, 60, false, false);
        }
    }
    o_CoronaRender();
}

static void InstallBlurLaser(void* h) {
    const char** src = (const char**)Sym(h, "blurPShader");
    g_sbVehicle = (char* (*)(int, bool))Sym(h, "_Z17FindPlayerVehicleib");
    g_sbSpeed = (const float* (*)(int))Sym(h, "_Z15FindPlayerSpeedi");
    g_sbOn = (bool*)Sym(h, "_ZN12CPostEffects10m_bSpeedFXE");
    g_sbUser = (bool*)Sym(h, "_ZN12CPostEffects18m_bSpeedFXUserFlagE");
    g_sbNow = (bool*)Sym(h, "_ZN12CPostEffects30m_bSpeedFXUserFlagCurrentFrameE");
    g_sbCut = (bool*)Sym(h, "_ZN12CCutsceneMgr10ms_runningE");
    g_sbStep = (float*)Sym(h, "_ZN6CTimer12ms_fTimeStepE");
    if (src && g_sbVehicle && g_sbSpeed && g_sbOn && g_sbUser && g_sbNow && g_sbCut && g_sbStep) {
        if (PatchBL("SB1 blur saat ngebut & nitro", 0x6DACB8, 0x97ED0602, (void*)h_SetBlur, (void**)&o_SetBlur)) *src = kSbShader;
    } else { LOGW("LEWATI SB1 blur saat ngebut"); g_skip++; }
    g_lzLos = (bool (*)(const V3S*, const V3S*, void*, void**, bool, bool, bool, bool, bool, bool, bool, bool))Sym(h, "_ZN6CWorld18ProcessLineOfSightERK7CVectorS2_R9CColPointRP7CEntitybbbbbbbb");
    *(void**)&g_lzCorona = Sym(h, "_ZN8CCoronas14RegisterCoronaEyP7CEntityhhhhRK7CVectorffhhhhhfbfbfbb");
    g_lzFind3rd = (void (*)(void*, float, V3S, V3S*, V3S*))Sym(h, "_ZN7CCamera28Find3rdPersonCamTargetVectorEf7CVectorRS0_S1_");
    g_lzPed = (char* (*)(int))Sym(h, "_Z13FindPlayerPedi");
    g_lzTask = (char* (*)(void*))Sym(h, "_ZNK16CPedIntelligence13GetTaskUseGunEv");
    g_lzInfo = (char* (*)(int, int8_t))Sym(h, "_ZN11CWeaponInfo13GetWeaponInfoE11eWeaponTypea");
    g_lzCam = (char*)Sym(h, "TheCamera");
    g_lzIgnore = (void**)Sym(h, "_ZN6CWorld13pIgnoreEntityE");
    g_lzFov = (float*)Sym(h, "_ZN5CDraw7ms_fFOVE");
    if (g_lzLos && g_lzCorona && g_lzFind3rd && g_lzPed && g_lzTask && g_lzInfo && g_lzCam && g_lzIgnore && g_lzFov && g_sbVehicle && g_sbCut)
        PatchBL("LZ1 titik laser", 0x4D8904, 0x97F51B13, (void*)h_CoronaRender, (void**)&o_CoronaRender);
    else { LOGW("LEWATI LZ1 titik laser"); g_skip++; }
}

// ================================================================ Batch 65: bidikan menempel & gempa
// Dua fitur yang ditinggalkan di game: CPed::UseFreeAimMagnetize selalu "tidak", dan CWeather::Earthquake dibaca mobil & ped
// tapi tidak pernah diisi. Setelannya memakai slot yang tidak dibaca siapa pun (MS_CinematicCam 21, MS_XBOXControlScheme 34).
// Nilai 0 = nyala supaya file setelan lama (berisi 0) langsung memakai bawaan.
enum { kMgSlot = 34, kQkSlot = 21 };
static const char* const kOnOffKeys[] = {"FEM_ON", "FEM_OFF", ""};
static void SlotOnOff(int slot, const char* name) {
    GySetting* s = &g_gySet[slot];
    s->name = name; s->values = kOnOffKeys;
    s->def = s->min = 0; s->max = 1; s->type = 0; s->visible = true;
    if (s->value < 0 || s->value > 1) s->value = 0;
}
static void SlotRow(char* scr, int slot, const char* name) { // satu baris tepat di atas "kembalikan ke bawaan"
    SlotOnOff(slot, name);
    char* r = (char*)g_gyNew(0x28);
    if (!r) return;
    memset(r, 0, 0x28);
    *(uintptr_t*)r = g_gyRowVt;
    *(const char**)(r + 8) = name;
    *(int*)(r + 0x10) = slot;
    g_gyAddItem(scr, r);
    const int n = *(int*)(scr + 0x24);
    void** list = *(void***)(scr + 0x28);
    if (n >= 2) { void* t = list[n - 1]; list[n - 1] = list[n - 2]; list[n - 2] = t; }
}
static void MgRow(char* scr) { SlotRow(scr, kMgSlot, "FP_AIM"); }
static void (*o_QkDisplay)(char*);
static void h_QkDisplay(char* scr) { o_QkDisplay(scr); SlotRow(scr, kQkSlot, "FP_QKE"); }

// --- MG1 bidikan bebas ditarik pelan ke orang hidup di dekat crosshair. Hanya menyamping sampai crosshair menyentuh badannya,
// dan naik/turun kalau sudah lewat kepala/kaki, jadi bidikan ke kepala tidak diganggu. Usapan jari jauh lebih kuat dari tarikannya.
static void** g_mgPool;
static bool (*g_mgFriend)(const void*);
static float MgWrap(float a) { return a > 3.14159265f ? a - 6.2831853f : a < -3.14159265f ? a + 6.2831853f : a; }
// selisih sudut yang masih perlu ditutup (0 = sudah di badan), untuk satu calon. false = di luar jendela
static bool MgError(const float* cam, const V3S* dir, const float* ped, float* yaw, float* pitch) {
    const float x = ped[0] - cam[0], y = ped[1] - cam[1], z = ped[2] - cam[2], flat = sqrtf(x * x + y * y);
    if (flat < 2) return false;
    const float half = 0.2f / flat, window = 0.06f; // jendela 3,4 derajat di luar badan
    float e = MgWrap(atan2f(y, x) - atan2f(dir->y, dir->x));
    e = e > half ? e - half : e < -half ? e + half : 0;
    const float aim = atan2f(dir->z, sqrtf(dir->x * dir->x + dir->y * dir->y));
    const float top = atan2f(z + 0.85f, flat), low = atan2f(z - 0.85f, flat);
    const float v = aim > top ? top - aim : aim < low ? low - aim : 0;
    if (fabsf(e) > window || fabsf(v) > window) return false;
    *yaw = e; *pitch = v;
    return true;
}
static void MgPull(char* cam, char* ped) {
    if (g_gySet[kMgSlot].value || *g_sbCut) return;
    const int gun = *(int*)(ped + 0x730 + *(int8_t*)(ped + 0x8DC) * 32);
    if (gun < 22 || gun > 34 || *(void**)(ped + 0x8E0)) return;
    const char* data = *(char**)(ped + 0x540);
    const char* task = g_lzTask(*(void**)(ped + 0x538));
    const float *c = LzMat(g_lzCam), *me = LzMat(ped);
    char** pool = (char**)*g_mgPool;
    if (!data || !(data[0x48] & 8) || (task && task[0x16]) || !c || !me || !pool || !pool[0]) return;
    const char* info = g_lzInfo(gun, 1);
    const float reach = fminf(info ? *(const float*)(info + 8) : 50, 70);
    const V3S gunAt = {me[12], me[13], me[14] + 0.7f};
    V3S from, to;
    g_lzFind3rd(g_lzCam, 50, gunAt, &from, &to);
    const V3S dir = {to.x - from.x, to.y - from.y, to.z - from.z};
    const float* best = NULL;
    float by = 0, bp = 0, bs = 1e9f;
    for (int i = 0, n = *(int*)((char*)pool + 0x10); i < n; i++) {
        if (((int8_t*)pool[1])[i] < 0) continue;
        char* p = pool[0] + (size_t)i * 0x9C8;
        if (p == ped || *(float*)(p + 0x6AC) <= 0 || ((p[0x585] & 1) && *(void**)(p + 0x708))) continue; // mati / di kendaraan
        const float* m = LzMat(p);
        float y, v;
        if (!m || (m[12] - me[12]) * (m[12] - me[12]) + (m[13] - me[13]) * (m[13] - me[13]) > reach * reach) continue;
        if (!MgError(c + 12, &dir, m + 12, &y, &v)) continue;
        const float s = fabsf(y) + fabsf(v);
        if (s >= bs || g_mgFriend(p)) continue;
        best = m + 12; bs = s; by = y; bp = v;
    }
    if (!best || bs == 0) return;
    float hit[16];
    void* who = NULL;
    const V3S chest = {best[0], best[1], best[2] + 0.3f};
    if (g_lzLos(&gunAt, &chest, hit, &who, true, true, false, true, false, false, false, true)) return; // terhalang
    const float dt = fminf(*g_sbStep / 50, 0.1f), most = 0.18f * dt; // paling cepat 10 derajat per detik
    const float ky = fminf(fmaxf(by * 5 * dt, -most), most), kp = fminf(fmaxf(bp * 5 * dt, -most), most);
    if (isfinite(ky) && isfinite(kp)) { *(float*)(cam + 0x94) += ky; *(float*)(cam + 0x84) += kp; }
}

// --- QK1 gempa kecil sesekali: mobil bergoyang (jalur bawaan CWeather::Earthquake), kamera & HP bergetar, suara gemuruh.
static float* g_qkForce;
static uint32_t* g_qkMs;
static int *g_qkArea, *g_qkDur;
static bool (*g_qkMission)(void);
static void (*g_qkShake)(void*, float);
static void (*g_qkPad)(void*, int16_t, uint8_t, uint32_t);
static void (*g_qkSound)(void*, int);
static void* g_qkWeather;
static float QkRnd(float a, float b) { return a + (b - a) * ((float)rand() / (float)RAND_MAX); }
static void QkRumble(void) { // suara guntur jauh, kerasnya dari lama kilat
    const int was = *g_qkDur;
    *g_qkDur = 20;
    g_qkSound(g_qkWeather, 0x8D);
    *g_qkDur = was;
}
static void QkFrame(void) {
    static uint32_t last, beat, noise;
    static int wait = -1, left, total, off = -1;
    static float peak;
    const uint32_t now = *g_qkMs;
    const int dt = now - last < 1000 ? (int)(now - last) : 0;
    last = now;
    if (wait < 0) wait = (int)QkRnd(10, 25) * 60000;
    const int set = g_gySet[kQkSlot].value;
    if (off == 1 && !set) wait = 15000; // baru dinyalakan dari menu: contoh pertama 15 detik kemudian
    off = set;
    const bool calm = set || *g_sbCut || *g_qkArea || !g_lzPed(-1);
    if (left > 0) {
        left = calm ? 0 : left - dt;
        if (left <= 0) { *g_qkForce = 0; wait = (int)QkRnd(30, 70) * 60000; return; }
        const float u = 1 - (float)left / (float)total, env = fminf(u / 0.15f, 1) * fminf((1 - u) / 0.45f, 1);
        *g_qkForce = peak * env * (o_FpTimer ? g_fp[V_K].f : 1);
        if (now - beat > 120) {
            beat = now;
            g_qkShake(g_lzCam, 0.05f + 0.22f * env * QkRnd(0.6f, 1));
            g_qkPad(g_vbPad, (int16_t)400, (uint8_t)(40 + 140 * env), 0);
        }
        if (now - noise > 2600 && env > 0.3f) { noise = now; QkRumble(); }
        return;
    }
    if (calm || !dt) return;
    if ((wait -= dt) > 0) return;
    char* ped = g_lzPed(-1);
    if (g_qkMission() || *(float*)(ped + 0x6AC) <= 0) { wait = 30000; return; }
    left = total = (int)(QkRnd(5, 10) * 1000);
    peak = QkRnd(0.05f, 0.1f);
    noise = now;
    QkRumble();
    LOGI("QK1 gempa %d detik", total / 1000);
}

static void InstallMagnetQuake(void* h) {
    g_mgPool = (void**)Sym(h, "_ZN6CPools11ms_pPedPoolE");
    g_mgFriend = (bool (*)(const void*))Sym(h, "_ZN10CPedGroups16IsInPlayersGroupEPK4CPed");
    GySetup* setup = (GySetup*)Sym(h, "setupValues");
    const bool menu = o_GyText && o_GyControls && setup; // teks & baris menunya menumpang batch 46
    if (menu) {
        const struct { int slot; const char* name; } add[] = {{kMgSlot, "FP_AIM"}, {kQkSlot, "FP_QKE"}};
        for (int i = 0; i < 2; i++) {
            GySetup* s = &setup[add[i].slot];
            s->def = s->min = 0; s->max = 1; s->type = 0; s->name = add[i].name; s->values = kOnOffKeys; s->force = false;
            if (g_gySet[add[i].slot].name) SlotOnOff(add[i].slot, add[i].name);
        }
    }
    const bool aim = g_lzLos && g_lzFind3rd && g_lzTask && g_lzInfo && g_lzCam && g_sbCut && g_sbStep;
    if (menu && aim && o_GyCam3 && g_mgPool && g_mgFriend) { g_mgPull = MgPull; g_mgRow = MgRow; g_ok++; LOGI("OK MG1 bidikan menempel"); }
    else { LOGW("LEWATI MG1 bidikan menempel"); g_skip++; }
    g_qkForce = (float*)Sym(h, "_ZN8CWeather10EarthquakeE");
    g_qkDur = (int*)Sym(h, "_ZN8CWeather17LightningDurationE");
    g_qkWeather = Sym(h, "_ZN8CWeather20m_WeatherAudioEntityE");
    g_qkSound = (void (*)(void*, int))Sym(h, "_ZN21CAEWeatherAudioEntity13AddAudioEventEi");
    g_qkMs = (uint32_t*)Sym(h, "_ZN6CTimer22m_snTimeInMillisecondsE");
    g_qkArea = (int*)Sym(h, "_ZN5CGame8currAreaE");
    g_qkMission = (bool (*)(void))Sym(h, "_ZN11CTheScripts18IsPlayerOnAMissionEv");
    g_qkShake = (void (*)(void*, float))Sym(h, "_Z13CamShakeNoPosP7CCameraf");
    g_qkPad = (void (*)(void*, int16_t, uint8_t, uint32_t))Sym(h, "_ZN4CPad10StartShakeEshj");
    if (menu && o_FpTimer && g_qkForce && g_qkDur && g_qkWeather && g_qkSound && g_qkMs && g_qkArea && g_qkMission && g_qkShake && g_qkPad &&
        g_vbPad && g_lzPed && g_lzCam && g_sbCut) {
        if (HookSlot("QK1 gempa: baris di layar Display", 0x848808, 0x363560, (void*)h_QkDisplay, (void**)&o_QkDisplay)) g_qkFrame = QkFrame;
    } else { LOGW("LEWATI QK1 gempa"); g_skip++; }
}

// ================================================================ Batch 66: mode foto
// PM1. Gamenya sudah disiapkan untuk ini: saat waktu berhenti tanpa menu, dunia tetap digambar dan kamera tetap diproses, dan
// setelan MS_DebugCam menghilangkan warna pause. Yang tidak ada: cara masuknya, kamera bebas, dan HUD yang disembunyikan.
// Masuk & keluar: tahan 4 jari setengah detik. Jari kiri = jalan, kanan = menengok, dua jari di kanan = zoom & miring.
typedef struct { bool down; int x0, y0, x, y, px, py; int64_t at; bool left; } PhTouch;
static PhTouch g_phT[10];             // ditulis thread sentuhan (NVEvent), dibaca thread game
static pthread_mutex_t g_phLock = PTHREAD_MUTEX_INITIALIZER;
static atomic_int g_phHeld;           // jari yang harus dilaporkan terangkat ke game, dikerjakan thread sentuhan
static bool g_phOn, g_phSwallow;    // sedang memotret; sentuhan sisa ditelan sampai semua jari terangkat
static void (*o_AndTouch)(int, int, int, int);
static void (*o_PhCam)(void*);
static void (*o_Draw2d)(void);
static void (*o_BigText)(uint8_t);
static void (*g_phFlush)(void);
static void (*g_phCopy)(void*, bool);
static void (*g_phDerive)(void*, bool, bool);
static void (*g_phPause)(void);
static void (*g_phResume)(void);
static int (*g_phW)(void);
static int (*g_phH)(void);
static bool *g_phUser, *g_phCode;
static uint8_t* g_phFade;
static char* g_phMenu;
static float g_phPos[3], g_phYaw, g_phPitch, g_phRoll, g_phFov, g_phFov0, g_phSide, g_phVel[2];
static float g_phPinch, g_phTwist; // jarak & sudut dua jari frame lalu, -1 = belum ada
static int g_phOldDebug;
static bool PhMenu(void) { return *(int*)(g_phMenu + 0x24) || *(void**)(g_phMenu + 0x30); }

static void PhEnter(void) {
    const float* m = (const float*)(g_lzCam + 0x970); // kanan, depan, atas, posisi (tiap baris 4 float)
    memcpy(g_phPos, m + 12, 12);
    g_phYaw = atan2f(m[5], m[4]);
    g_phPitch = asinf(fminf(fmaxf(m[6], -1), 1));
    g_phRoll = 0;
    g_phSide = m[0] * m[5] - m[1] * m[4] >= 0 ? 1 : -1; // baris pertama game menunjuk kanan atau kiri
    g_phFov = g_phFov0 = *g_lzFov;
    g_phVel[0] = g_phVel[1] = 0;
    g_phPinch = -1;
    g_phOldDebug = g_gySet[22].value;
    g_gySet[22].value = 1;
    g_phOn = g_phSwallow = true;
    g_phPause();
    int held = 0;
    for (int i = 0; i < 10; i++) held |= g_phT[i].down << i;
    atomic_store(&g_phHeld, held);
    LOGI("PM1 mode foto");
}
static void PhLeave(bool resume) {
    g_phOn = false;
    g_gySet[22].value = g_phOldDebug;
    *g_lzFov = g_phFov0;
    if (resume) g_phResume();
}

static void h_AndTouch(int type, int id, int x, int y) { // thread sentuhan
    const int held = atomic_exchange(&g_phHeld, 0);
    for (int i = 0; i < 10; i++) if (held >> i & 1) { // baru masuk mode foto: bagi game semua jari terangkat, jauh dari tombol
        o_AndTouch(3, i, g_phW() / 2, g_phH() / 2);
        o_AndTouch(4, i, g_phW() / 2, g_phH() / 2);
    }
    pthread_mutex_lock(&g_phLock);
    if (id >= 0 && id < 10) {
        PhTouch* t = &g_phT[id];
        if (type == 2) *t = (PhTouch){true, x, y, x, y, x, y, VbNow(), x < g_phW() / 2};
        else if (type == 3) { t->x = x; t->y = y; }
        else if (type == 1 || type == 4) t->down = false;
    }
    const bool mine = g_phOn || g_phSwallow;
    if (mine && !g_phOn) {
        bool any = false;
        for (int i = 0; i < 10; i++) any |= g_phT[i].down;
        if (!any) g_phSwallow = false;
    }
    pthread_mutex_unlock(&g_phLock);
    if (!mine) o_AndTouch(type, id, x, y);
}
static bool PhGesture(void) { // tepat 4 jari, diam, setengah detik; sekali sampai ada jari terangkat
    static bool done;
    const int64_t now = VbNow();
    const int slack = g_phH() / 14;
    int n = 0;
    bool still = true;
    for (int i = 0; i < 10; i++) if (g_phT[i].down) {
        const PhTouch* t = &g_phT[i];
        n++;
        if (abs(t->x - t->x0) > slack || abs(t->y - t->y0) > slack || now - t->at < 500) still = false;
    }
    if (n != 4) { if (n < 4) done = false; return false; }
    if (!still || done) return false;
    return done = true;
}
static void PhBasis(float fwd[3], float right[3], float up[3]) { // sumbu kamera dari sudutnya, sudah termasuk miring
    const float cp = cosf(g_phPitch), sp = sinf(g_phPitch), cy = cosf(g_phYaw), sy = sinf(g_phYaw), cr = cosf(g_phRoll), sr = sinf(g_phRoll);
    fwd[0] = cy * cp; fwd[1] = sy * cp; fwd[2] = sp;
    const float r[3] = {sy, -cy, 0}, u[3] = {-cy * sp, -sy * sp, cp};
    for (int k = 0; k < 3; k++) { right[k] = r[k] * cr + u[k] * sr; up[k] = u[k] * cr - r[k] * sr; }
}
static void PhMove(float dt) {
    const float h = (float)g_phH();
    PhTouch *l = NULL, *a = NULL, *b = NULL;
    int n = 0;
    for (int i = 0; i < 10; i++) if (g_phT[i].down) {
        PhTouch* t = &g_phT[i];
        n++;
        if (t->left) { if (!l) l = t; } else if (!a) a = t; else if (!b) b = t;
    }
    if (n >= 4 || g_phSwallow) { // sedang menahan 4 jari, atau jari dari sebelum masuk belum diangkat
        if (!n) g_phSwallow = false;
        l = a = b = NULL;
    }
    const float zoom = g_phFov / 70;
    if (a && b) {
        const float dx = (float)(b->x - a->x), dy = (float)(b->y - a->y), len = fmaxf(sqrtf(dx * dx + dy * dy), 1), ang = atan2f(dy, dx);
        if (g_phPinch > 0) {
            g_phFov = fminf(fmaxf(g_phFov * powf(g_phPinch / len, 0.8f), 10), 110);
            g_phRoll = fminf(fmaxf(g_phRoll + MgWrap(ang - g_phTwist), -1.57f), 1.57f);
        }
        g_phPinch = len; g_phTwist = ang;
    } else {
        if (g_phPinch > 0 && fabsf(g_phRoll) < 0.06f) g_phRoll = 0; // hampir lurus = lurus
        g_phPinch = -1;
        if (a) {
            const float k = 2.2f / h * zoom;
            g_phYaw = MgWrap(g_phYaw - (float)(a->x - a->px) * k);
            g_phPitch = fminf(fmaxf(g_phPitch - (float)(a->y - a->py) * k, -1.5f), 1.5f);
        }
    }
    for (int i = 0; i < 10; i++) { g_phT[i].px = g_phT[i].x; g_phT[i].py = g_phT[i].y; }

    float want[2] = {0, 0};
    if (l) {
        float x = (float)(l->x - l->x0) / (h * 0.16f), y = (float)(l->y0 - l->y) / (h * 0.16f);
        const float len = sqrtf(x * x + y * y), top = fminf(len, 1);
        if (len > 0.08f) { want[0] = x / len * top * top * 8; want[1] = y / len * top * top * 8; }
    }
    for (int k = 0; k < 2; k++) g_phVel[k] += (want[k] - g_phVel[k]) * fminf(dt * 8, 1);
    float f[3], r[3], u[3], next[3];
    PhBasis(f, r, u);
    const float step = sqrtf(g_phVel[0] * g_phVel[0] + g_phVel[1] * g_phVel[1]) * dt;
    if (step < 0.0005f) return;
    for (int k = 0; k < 3; k++) next[k] = g_phPos[k] + (r[k] * g_phVel[0] + f[k] * g_phVel[1]) * dt;
    const char* ped = g_lzPed(-1);
    const float* p = ped ? LzMat(ped) : NULL;
    if (p) { // dunia yang jauh tidak dimuat selama waktu berhenti
        const float d[3] = {next[0] - p[12], next[1] - p[13], next[2] - p[14]}, len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (len > 60) for (int k = 0; k < 3; k++) next[k] = p[12 + k] + d[k] * 60 / len;
    }
    // berhenti 0,4 m sebelum tembok, tanah, atau kendaraan
    const float d[3] = {next[0] - g_phPos[0], next[1] - g_phPos[1], next[2] - g_phPos[2]}, len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (!(len > 1e-5f)) return;
    const V3S from = {g_phPos[0], g_phPos[1], g_phPos[2]};
    const V3S to = {next[0] + d[0] / len * 0.4f, next[1] + d[1] / len * 0.4f, next[2] + d[2] / len * 0.4f};
    float hit[16];
    void* who = NULL;
    if (g_lzLos(&from, &to, hit, &who, true, true, false, true, false, false, false, false)) return;
    memcpy(g_phPos, next, 12);
}
static void PhFrame(void) { // tiap frame, sebelum dunia diproses
    pthread_mutex_lock(&g_phLock);
    if (g_phOn && (PhMenu() || !*g_phUser)) PhLeave(false); // tombol kembali / aplikasi ditinggal: menu pause mengambil alih
    else if (PhGesture()) {
        if (g_phOn) { g_phSwallow = true; PhLeave(true); }
        else if (!PhMenu() && !*g_phUser && !*g_phCode && !*g_sbCut && !*g_phFade && g_lzPed(-1)) PhEnter();
    }
    pthread_mutex_unlock(&g_phLock);
}
static void h_PhCam(void* cam) {
    static int64_t last;
    if (!g_phOn) { o_PhCam(cam); return; }
    const int64_t now = VbNow();
    pthread_mutex_lock(&g_phLock);
    PhMove(fminf((float)(now - last) * 0.001f, 0.1f));
    pthread_mutex_unlock(&g_phLock);
    last = now;
    float f[3], r[3], u[3], *m = (float*)((char*)cam + 0x970);
    PhBasis(f, r, u);
    for (int k = 0; k < 3; k++) { m[k] = r[k] * g_phSide; m[4 + k] = f[k]; m[8 + k] = u[k]; m[12 + k] = g_phPos[k]; }
    *g_lzFov = g_phFov;
    g_phDerive(cam, false, true);
    g_phCopy(cam, false);
}
static void (*g_gnDraw)(void); // batch 67: bintik film, digambar di bawah HUD
static int (*g_gnAlt)(void);
static void h_Draw2d(void) {
    if (g_gnDraw) g_gnDraw();
    if (g_phOn) { // hanya memindahkan gambar ke layar; HUD, radar, tombol, teks tidak digambar
        if (!g_gnDraw || g_gnAlt()) g_phFlush(); // bintik film bisa sudah memindahkannya
        static const uint8_t state[][2] = {{6, 0}, {8, 0}, {12, 1}, {10, 5}, {11, 6}, {14, 0}, {20, 1}}; // sama dengan aslinya
        for (int i = 0; i < 7; i++) g_grRsSet(state[i][0], (void*)(uintptr_t)state[i][1]);
        return;
    }
    o_Draw2d();
}
static void h_BigText(uint8_t early) { if (!g_phOn) o_BigText(early); }

static void InstallPhoto(void* h) {
    g_phFlush = (void (*)(void))Sym(h, "_Z24emu_FlushAltRenderTargetv");
    g_phCopy = (void (*)(void*, bool))Sym(h, "_ZN7CCamera23CopyCameraMatrixToRWCamEb");
    g_phDerive = (void (*)(void*, bool, bool))Sym(h, "_ZN7CCamera22CalculateDerivedValuesEbb");
    g_phPause = (void (*)(void))Sym(h, "_ZN6CTimer14StartUserPauseEv");
    g_phResume = (void (*)(void))Sym(h, "_ZN6CTimer12EndUserPauseEv");
    g_phW = (int (*)(void))Sym(h, "_Z17OS_ScreenGetWidthv");
    g_phH = (int (*)(void))Sym(h, "_Z18OS_ScreenGetHeightv");
    g_phUser = (bool*)Sym(h, "_ZN6CTimer11m_UserPauseE");
    g_phCode = (bool*)Sym(h, "_ZN6CTimer11m_CodePauseE");
    g_phFade = (uint8_t*)Sym(h, "_ZN5CDraw9FadeValueE");
    g_phMenu = (char*)Sym(h, "gMobileMenu");
    if (!(g_phFlush && g_phCopy && g_phDerive && g_phPause && g_phResume && g_phW && g_phH && g_phUser && g_phCode && g_phFade && g_phMenu &&
          o_FpTimer && g_gySet && g_grRsSet && g_lzLos && g_lzPed && g_lzCam && g_lzFov && g_sbCut)) { LOGW("LEWATI PM1 mode foto"); g_skip++; return; }
    if (PatchBL("PM1 mode foto: tanpa HUD", 0x4D9108, 0x97FFFE23, (void*)h_Draw2d, (void**)&o_Draw2d) &&
        HookSlot("PM1 mode foto: tanpa teks", 0x83DA78, 0x66B678, (void*)h_BigText, (void**)&o_BigText) &&
        HookSlot("PM1 mode foto: kamera", 0x8429D8, 0x4BAB78, (void*)h_PhCam, (void**)&o_PhCam) &&
        // di pemanggilnya, bukan di awal AND_TouchEvent: awal fungsinya dipakai CheatMenu
        PatchBL("PM1 mode foto: sentuhan (1)", 0x31E9E0, 0x9400008B, (void*)h_AndTouch, (void**)&o_AndTouch) &&
        PatchBL("PM1 mode foto: sentuhan (2)", 0x31EA98, 0x9400005D, (void*)h_AndTouch, (void**)&o_AndTouch)) {
        if (g_AndTouch) g_AndTouch = h_AndTouch; // pembaca 4 jari (K1) memanggilnya langsung
        g_phFrame = PhFrame;
    }
}

// ================================================================ Batch 67: jejak ayunan, sopir ditodong, bintik film
// Tiga fitur yang kodenya ada tapi tidak dipakai (lihat plans/FiturTersembunyi-libGTASA.md).
// --- WS1 jejak ayunan tongkat bisbol, tongkat golf, katana: CSpecialFX::AddWeaponStreak utuh, tidak ada yang memanggilnya.
// Dipanggil setelah senjata digambar (matriksnya sudah milik frame ini) dan tepat sebelum jejaknya digambar.
static void (*o_FxRender)(void);
static void (*o_StreakUpdate)(void);
static void (*g_wsAdd)(int);
static char* (*g_wsFight)(void*);
static const char* g_wsCombo; // CTaskSimpleFight::m_aComboData, 0x88 per jurus; +8 = saat pukulan kena, per serangan
static bool WsSwing(const char* fight) { // sekitar saat pukulannya kena; ancang-ancang dan gerak pulangnya tidak ikut
    const char* anim = *(char* const*)(fight + 0x28);
    const int combo = *(const int8_t*)(fight + 0x38), move = *(const int8_t*)(fight + 0x39);
    if (!anim || combo < 4 || combo > 15 || move < 0 || move > 4 || fight[0x3B] == 2) return false; // 2 = menangkis
    const float t = *(const float*)(anim + 0x38) - *(const float*)(g_wsCombo + (combo - 4) * 0x88 + 8 + move * 4);
    return *(const float*)(anim + 0x30) > 0.5f && t > -0.2f && t < 0.12f;
}
static void h_FxRender(void) {
    char* ped = g_lzPed(-1);
    if (ped && !*g_sbCut) {
        const int8_t slot = *(int8_t*)(ped + 0x8DC);
        const int gun = slot >= 0 && slot <= 12 ? *(int*)(ped + 0x730 + slot * 32) : 0;
        if ((gun == 2 || gun == 5 || gun == 8) && *(void**)(ped + 0x650) && !(ped[0x585] & 1)) {
            const char* fight = g_wsFight(*(void**)(ped + 0x538));
            if (fight && WsSwing(fight)) g_wsAdd(gun);
        }
    }
    o_FxRender();
}
// Jejaknya diingat 3 frame, jadi di 60-120 fps panjangnya tinggal seperempat. Digeser 30 kali sedetik; ujungnya tetap tiap frame.
static void h_StreakUpdate(void) {
    static float acc;
    acc += *g_sbStep;
    if (acc < 1.6f) return;
    acc = acc > 3.2f ? 0 : acc - 1.6f;
    o_StreakUpdate();
}

// --- GA1 sopir bereaksi saat mobilnya ditodong. Peristiwanya (CEventGunAimedAt) dan tugas "keluar mobil lalu angkat tangan"
// sudah lengkap, tapi AddGunAimedAtEventToVehicleOccupants tidak pernah dipanggil, dan data keputusan ped mematikan reaksinya
// untuk orang di dalam mobil. Di sini reaksinya dipilih langsung, jadi datanya tidak perlu diubah.
typedef struct { uintptr_t vt; int time; bool acc, first; int16_t task; int16_t face; char* by; char* pad; } GaEvent;
_Static_assert(offsetof(GaEvent, task) == 0xE && offsetof(GaEvent, by) == 0x18, "letak data CEventGunAimedAt");
static void (*g_gaNew)(GaEvent*, char*);
static void (*g_gaEnd)(GaEvent*);
static void* (*g_gaAdd)(void*, GaEvent*, bool);
static bool (*g_gaFriend)(const void*, const void*);
static void (*g_gaSay)(void*, uint16_t, uint32_t, float, uint8_t, uint8_t, uint8_t);
static struct { char* ped; int64_t at; } g_gaSeen[8]; // yang baru bereaksi
static char* GaTarget(char* ped) { // kendaraan di ujung bidikan, paling jauh 25 m
    V3S from, to;
    if (!LzAim(ped, true, &from, &to)) return NULL;
    char* hit = *(char**)(ped + 0x8E0);
    if (!hit) {
        float col[16] = {0};
        void *who = NULL, *was = *g_lzIgnore;
        *g_lzIgnore = ped;
        const bool any = g_lzLos(&from, &to, col, &who, true, true, true, true, true, false, false, true);
        *g_lzIgnore = was;
        if (!any) return NULL;
        hit = (char*)who;
    }
    if (hit && (hit[0x5A] & 7) == 3) hit = (hit[0x585] & 1) ? *(char**)(hit + 0x708) : NULL; // orangnya yang kena
    if (!hit || (hit[0x5A] & 7) != 2) return NULL;
    const float *a = LzMat(ped), *b = LzMat(hit);
    if (!a || !b) return NULL;
    const float x = a[12] - b[12], y = a[13] - b[13], z = a[14] - b[14];
    return x * x + y * y + z * z < 25 * 25 ? hit : NULL;
}
static int GaTask(const char* ped, const char* player, const char* car) { // 0 = tidak bereaksi
    const int type = *(const int*)(ped + 0x720);
    if (type >= 7 && type <= 16) return g_gaFriend(*(void* const*)(ped + 0x538), player) ? 0 : 1000; // geng: turun dan melawan
    if (type != 4 && type != 5 && type < 20) return 0; // polisi, medis, pemadam, pemain
    const float* v = (const float*)(car + 0x68);
    const bool slow = v[0] * v[0] + v[1] * v[1] + v[2] * v[2] < 0.12f * 0.12f;
    return slow && rand() % 100 < 60 ? 601 : 726; // keluar mobil & angkat tangan, atau tancap gas
}
static bool GaPed(char* ped, char* player, char* car, int64_t now) {
    if (!ped || ped == player || (uint8_t)ped[0x548] != 1) return false; // hanya orang acak, bukan milik misi
    int old = 0;
    for (int i = 0; i < 8; i++) {
        if (g_gaSeen[i].ped == ped && now - g_gaSeen[i].at < 10000) return false;
        if (g_gaSeen[i].at < g_gaSeen[old].at) old = i;
    }
    const int task = GaTask(ped, player, car);
    if (!task) return false;
    GaEvent ev;
    memset(&ev, 0, sizeof ev);
    g_gaNew(&ev, player);
    ev.task = (int16_t)task; // sudah terisi = data keputusan tidak ditanya
    const bool ok = g_gaAdd(*(char**)(ped + 0x538) + 0xC8, &ev, false) != NULL; // ditolak kalau tidak melihat pemain
    g_gaEnd(&ev);
    if (ok) { g_gaSeen[old].ped = ped; g_gaSeen[old].at = now; }
    return ok;
}
static void GaFrame(void) {
    static int64_t next;
    static char* last;
    static int held;
    const int64_t now = VbNow();
    if (now < next) return;
    next = now + 100;
    char* player = g_lzPed(-1);
    char* car = player && !*g_sbCut && !*g_phUser && !*g_phCode && !(player[0x585] & 1) ? GaTarget(player) : NULL;
    if (car != last) held = 0;
    last = car;
    if (!car || ++held < 3) return; // sapuan sekilas tidak dihitung
    const int type = *(int*)(car + 0x738);
    if (!(type >= 0 && type <= 2) && type != 9 && type != 10) return; // mobil, truk monster, ATV, motor, sepeda
    if ((uint8_t)car[0x610] == 2) return;                            // kendaraan misi
    bool any = GaPed(*(char**)(car + 0x5A0), player, car, now);
    const int seats = (uint8_t)car[0x5EC] < 8 ? (uint8_t)car[0x5EC] : 8;
    if (!*(char**)(car + 0x5A0)) for (int i = 0; i < seats; i++) any |= GaPed(*(char**)(car + 0x5A8 + i * 8), player, car, now); // sopirnya sudah turun
    const int8_t slot = *(int8_t*)(player + 0x8DC);
    if (any && *(int*)(player + 0x730 + slot * 32) != 23) g_gaSay(player, 176, 0, 1, 0, 0, 0); // "angkat tangan!", kecuali pistol peredam
}

// --- GN1 bintik film. CPostEffects::Grain di Android kosong; PC menggambarnya saat hujan, kacamata malam, dan inframerah.
// Tekstur bintiknya dibuat sekali lalu digeser acak 30 kali sedetik (PC mengisi ulang 256x256 tiap frame).
static void (*g_gnQuad)(float, float, float, float, uint8_t, uint8_t, uint8_t, uint8_t, void*);
static void (*g_gnUv)(float, float, float, float, float, float, float, float);
static void (*g_gnUvBack)(void);
static bool (*g_gnCamDry)(void);
static bool (*g_gnPedDry)(void);
static bool (*g_gnOutside)(void);
static const bool *g_gnNight, *g_gnInfra;
static const int *g_gnNightPow, *g_gnInfraPow;
static const float *g_gnRain, *g_gnUnder;
static int GnAlpha(void) {
    static float wet; // sama dengan PC: naik/turun 1 per frame 30 fps, paling tinggi 128
    const float* c = LzMat(g_lzCam);
    const bool dry = g_gnCamDry() || g_gnPedDry() || *g_gnUnder > 0 || !g_gnOutside() || !c || c[14] > 900;
    const float goal = dry || *g_pfVisuals < 1 ? 0 : fminf(fmaxf(*g_gnRain, 0), 1) * 128, step = *g_sbStep * 0.6f;
    wet = wet < goal ? fminf(wet + step, goal) : fmaxf(wet - step * (dry ? 4 : 1), goal);
    int a = (int)(wet * 0.25f);
    if (!*g_sbCut) a += (*g_gnNight ? *g_gnNightPow : 0) + (*g_gnInfra ? *g_gnInfraPow : 0);
    return a < 0 ? 0 : a > 112 ? 112 : a;
}
static void* GnTexture(void) {
    static void* ras;
    static bool tried;
    if (tried) return ras;
    tried = true;
    void* r = rs_RasterCreate(256, 256, 32, 0x504); // 8888, tekstur biasa
    uint8_t* px = r ? rs_RasterLock(r, 0, 5) : NULL;
    const int stride = px ? RsStride(r) : 0;
    if (stride < 256 * 4) { if (r) rs_RasterDestroy(r); LOGW("GN1 tekstur bintik gagal dibuat"); return NULL; }
    uint32_t s = 0x9E3779B9u;
    for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        memset(px + y * stride + x * 4, (int)(s >> 24), 4);
    }
    rs_RasterUnlock(r);
    return ras = r;
}
static void GnDraw(void) {
    const int a = GnAlpha();
    if (!a) return;
    void* ras = GnTexture();
    if (!ras) return;
    if (g_gnAlt()) g_phFlush(); // gambar 3D-nya dipindah dulu ke layar, supaya bintiknya di atasnya dan di bawah HUD
    const float w = (float)g_phW(), h = (float)g_phH(), v = 432 / 256.0f, u = v * w / fmaxf(h, 1); // satu bintik = 1/432 tinggi layar
    uint32_t s = *g_qkMs / 33 * 2654435761u;
    s ^= s >> 15;
    const float x = (float)(s & 255) / 256, y = (float)(s >> 8 & 255) / 256;
    g_grRsStore();
    g_grRsBegin();
    g_grRsSet(1, ras); // di Android ulangan & penghalusan disimpan per tekstur, jadi teksturnya dipasang dulu
    g_grRsSet(2, (void*)1);
    g_grRsSet(9, (void*)2);
    g_gnUv(x, y, x + u, y, x + u, y + v, x, y + v);
    g_gnQuad(0, 0, w, h, 255, 255, 255, (uint8_t)a, ras);
    g_gnUvBack();
    g_grRsRestore();
}

static void InstallUnused2(void* h) {
    g_wsAdd = (void (*)(int))Sym(h, "_ZN10CSpecialFX15AddWeaponStreakEi");
    g_wsFight = (char* (*)(void*))Sym(h, "_ZNK16CPedIntelligence15GetTaskFightingEv");
    g_wsCombo = (const char*)Sym(h, "_ZN16CTaskSimpleFight12m_aComboDataE");
    if (g_wsAdd && g_wsFight && g_wsCombo && g_lzPed && g_sbCut && g_sbStep) {
        PatchBL("WS1 jejak ayunan senjata", 0x4D8978, 0x97F5111E, (void*)h_FxRender, (void**)&o_FxRender);
        PatchBL("WS1 panjang jejak di fps tinggi", 0x6E4A8C, 0x9400002F, (void*)h_StreakUpdate, (void**)&o_StreakUpdate);
    } else { LOGW("LEWATI WS1 jejak ayunan senjata"); g_skip += 2; }
    g_gaNew = (void (*)(GaEvent*, char*))Sym(h, "_ZN16CEventGunAimedAtC1EP4CPed");
    g_gaEnd = (void (*)(GaEvent*))Sym(h, "_ZN16CEventGunAimedAtD1Ev");
    g_gaAdd = (void* (*)(void*, GaEvent*, bool))Sym(h, "_ZN11CEventGroup3AddER6CEventb");
    g_gaFriend = (bool (*)(const void*, const void*))Sym(h, "_ZNK16CPedIntelligence14IsFriendlyWithERK4CPed");
    g_gaSay = (void (*)(void*, uint16_t, uint32_t, float, uint8_t, uint8_t, uint8_t))Sym(h, "_ZN4CPed3SayEtjfhhh");
    if (g_gaNew && g_gaEnd && g_gaAdd && g_gaFriend && g_gaSay && o_FpTimer && g_lzLos && g_lzPed && g_lzTask && g_lzInfo && g_lzCam &&
        g_lzFind3rd && g_lzIgnore && g_sbCut && g_phUser && g_phCode) { g_gaFrame = GaFrame; g_ok++; LOGI("OK GA1 sopir bereaksi saat ditodong"); }
    else { LOGW("LEWATI GA1 sopir bereaksi saat ditodong"); g_skip++; }
    g_gnAlt = (int (*)(void))Sym(h, "_Z21emu_IsAltRenderTargetv");
    *(void**)&g_gnQuad = Sym(h, "_ZN12CPostEffects8DrawQuadEffffhhhhP8RwRaster");
    *(void**)&g_gnUv = Sym(h, "_ZN12CPostEffects14DrawQuadSetUVsEffffffff");
    g_gnUvBack = (void (*)(void))Sym(h, "_ZN12CPostEffects21DrawQuadSetDefaultUVsEv");
    g_gnCamDry = (bool (*)(void))Sym(h, "_ZN10CCullZones9CamNoRainEv");
    g_gnPedDry = (bool (*)(void))Sym(h, "_ZN10CCullZones12PlayerNoRainEv");
    g_gnOutside = (bool (*)(void))Sym(h, "_ZN5CGame25CanSeeOutSideFromCurrAreaEv");
    g_gnNight = (const bool*)Sym(h, "_ZN12CPostEffects14m_bNightVisionE");
    g_gnInfra = (const bool*)Sym(h, "_ZN12CPostEffects17m_bInfraredVisionE");
    g_gnNightPow = (const int*)Sym(h, "_ZN12CPostEffects26m_NightVisionGrainStrengthE");
    g_gnInfraPow = (const int*)Sym(h, "_ZN12CPostEffects29m_InfraredVisionGrainStrengthE");
    g_gnRain = (const float*)Sym(h, "_ZN8CWeather4RainE");
    g_gnUnder = (const float*)Sym(h, "_ZN8CWeather14UnderWaternessE");
    if (o_Draw2d && g_gnAlt && g_gnQuad && g_gnUv && g_gnUvBack && g_gnCamDry && g_gnPedDry && g_gnOutside && g_gnNight && g_gnInfra &&
        g_gnNightPow && g_gnInfraPow && g_gnRain && g_gnUnder && g_phFlush && g_phW && g_phH && g_qkMs && g_lzCam && g_sbStep && g_sbCut &&
        g_grRsStore && g_grRsBegin && g_grRsRestore && g_grRsSet && rs_RasterCreate && rs_RasterLock && rs_RasterUnlock && rs_RasterDestroy) {
        g_gnDraw = GnDraw; g_ok++; LOGI("OK GN1 bintik film");
    } else { LOGW("LEWATI GN1 bintik film"); g_skip++; }
}

#include "autopilot.inc"
#include "street.inc"

static void* Sym(void* h, const char* s) {
    void* p = dlsym(h, s);
    if (!p) LOGW("simbol tidak ada: %s", s);
    return p;
}

__attribute__((constructor)) static void FixPatchInit(void) {
    if (getenv("FIXPATCH_LOADED")) return; // sudah dimuat (misalnya ada 2 salinan)
    setenv("FIXPATCH_LOADED", "1", 1);
    LogOpen();
    LOGI("FixPatch v%s (mod AML)", FIXPATCH_VERSION);
    void* h = dlopen("libGTASA.so", RTLD_NOW | RTLD_NOLOAD);
    if (!h) { LOGW("libGTASA.so belum dimuat, tidak ada patch"); return; }
    Dl_info info;
    void* anchor = dlsym(h, "_ZN6CWorld18ProcessLineOfSightERK7CVectorS2_R9CColPointRP7CEntitybbbbbbbb");
    if (!anchor || !dladdr(anchor, &info)) { LOGW("alamat libGTASA tidak ditemukan"); return; }
    g_base = (uintptr_t)info.dli_fbase;
    // pastikan ini 2.10 arm64 yang dikenal: fungsi patokan ada di offset yang dicatat
    if ((uintptr_t)anchor - g_base != 0x508C7C) { LOGW("versi libGTASA tidak dikenal, tidak ada patch"); return; }
    LOGI("libGTASA @ %p", (void*)g_base);

    // --- Crash
    HookSlot("C1 ProcessLineOfSight koordinat rusak", 0x843650, 0x508C7C, (void*)h_ProcessLineOfSight, (void**)&o_ProcessLineOfSight);
    HookSlot("C1 GetIsLineOfSightClear koordinat rusak", 0x840D80, 0x5075A4, (void*)h_GetIsLineOfSightClear, (void**)&o_GetIsLineOfSightClear);
    HookSlot("C2 ColModel::AllocateData data sampah", 0x842EB0, 0x3A48AC, (void*)h_AllocateData, (void**)&o_AllocateData);

    g_objPool = (void**)Sym(h, "_ZN6CPools14ms_pObjectPoolE");
    g_WorldRemove = (void (*)(void*))Sym(h, "_ZN6CWorld6RemoveEP7CEntity");
    if (g_objPool && g_WorldRemove) {
        HookSlot("C3 CObject::Create(model) pool penuh", 0x846270, 0x53C19C, (void*)h_CreateI, (void**)&o_CreateI);
        HookSlot("C3 CObject::Create(dummy) pool penuh", 0x8411E8, 0x53C4E4, (void*)h_CreateD, (void**)&o_CreateD);
    } else g_skip += 2;

    // --- Gameplay & AI
    HookSlot("G1 musuh jitu setelah naik mobil", 0x83EAC8, 0x704A34, (void*)h_TWRM, (void**)&o_TWRM);
    {   // G2 masuk dari pintu penumpang membunuh sopir: tbz -> tbnz (CTaskComplexEnterCar::CreateNextSubTask)
        const Word w[] = {{0x5FF4C4, 0x360000D7, 0x370000D7}};
        PatchWords("G2 masuk lewat pintu penumpang", w, 1);
    }
    {   // G3 Securicar: pintu belakang terbuka di kerusakan 7x lebih kecil (fmov s1,#7.0 -> #1.0)
        const Word w[] = {{0x672528, 0x1E239001, 0x1E2E1001}};
        PatchWords("G3 pintu Securicar", w, 1);
    }
    {   // G4 polisi memegang pistol miring ala gangster (CTaskSimpleUseGun::SetMoveAnim)
        // <7 -> biasa, 7..17 -> gangster, >=18 -> gangster hanya bila 20 (CRIMINAL)
        const Word w[] = {
            {0x5DF7B8, 0x71001D1F, 0x7100491F}, // cmp w8,#7      -> cmp w8,#18
            {0x5DF7BC, 0x5400040B, 0x5400040A}, // b.lt 0x5df83c  -> b.ge 0x5df83c
            {0x5DF7C0, 0x7100411F, 0x71001D1F}, // cmp w8,#16     -> cmp w8,#7
            {0x5DF7C4, 0x5400040B, 0x5400040A}, // b.lt 0x5df844  -> b.ge 0x5df844
            {0x5DF83C, 0x7100191F, 0x7100511F}, // cmp w8,#6      -> cmp w8,#20
        };
        PatchWords("G4 pegangan senjata polisi (SetMoveAnim)", w, 5);
    }
    {   // G4 bagian kedua: CTaskSimpleGunControl::ProcessPed
        fp_gun_out = g_base + 0x5E06F0;
        fp_gun_gang = g_base + 0x5E0674;
        fp_gun_crim = g_base + 0x5E06BC;
        const uint32_t old[4] = {0x7100191F, 0x5400028D, 0x7100411F, 0x5400040A};
        PatchJump("G4 pegangan senjata polisi (GunControl)", 0x5E0664, old, (void*)fp_gun_stub);
    }
    {   // G5 nitro terisi 2x lebih cepat saat mundur
        fp_ret_nitro = g_base + 0x6771E0;
        const uint32_t old[4] = {0xBD460A63, 0xBD41E104, 0x1E2A1005, 0x1E233823};
        PatchJump("G5 isi ulang nitro saat mundur", 0x6771D0, old, (void*)fp_nitro_stub);
    }

    // --- Visual
    {   // V1 lampu belakang kiri memakai status lampu belakang kanan (CVehicle::DoVehicleLights)
        const Word w[] = {{0x6B52F8, 0x320007E1, 0x321F03E1}};
        PatchWords("V1 lampu belakang kiri", w, 1);
    }

    // --- Batch 2
    g_rwInstGot = (uint8_t**)(g_base + 0x84CB10);
    g_escGot = (uint8_t**)(g_base + 0x84C6B0);
    if (*g_rwInstGot && *g_escGot)
        HookSlot("C4 eskalator crash (AddEntity)", 0x83EC28, 0x398CE4, (void*)h_AddEntity, (void**)&o_AddEntity);
    else { LOGW("LEWATI C4: alamat daftar tidak ada"); g_skip++; }

    g_RemoveInteresting = (void (*)(void*))Sym(h, "_ZN8CCarCtrl32RemoveFromInterestingVehicleListEP8CVehicle");
    if (g_RemoveInteresting)
        HookSlot("G6 mobil acak masuk impound", 0x843C10, 0x6A5420, (void*)h_VehicleDtor, (void**)&o_VehicleDtor);
    else g_skip++;

    {   // G7 klon CJ di roadblock geng: tanpa model geng, tidak ada ped (b.eq -> b ke "return false")
        const Word w[] = {{0x3EEDC4, 0x540025A0, 0x1400012D}};
        PatchWords("G7 klon CJ di roadblock geng", w, 1);
    }
    {   // G8 pesawat muncul di dalam gedung
        fp_plane_fn = (uintptr_t)Sym(h, "_ZN10CCollision29CheckCameraCollisionBuildingsEiiP7CColBoxP10CColSphereS3_S3_");
        fp_ret_plane = g_base + 0x69C664;
        const uint32_t old[4] = {0x1E380000, 0x1E380021, 0x910023E5, 0x97EE26BC};
        if (fp_plane_fn) PatchJump("G8 pesawat muncul di dalam gedung", 0x69C654, old, (void*)fp_plane_stub);
        else g_skip++;
    }
    {   // V2 bintang jatuh berwarna hitam
        fp_star_state = (uintptr_t)Sym(h, "_Z16RwRenderStateSet13RwRenderStatePv");
        fp_star_xform = (uintptr_t)Sym(h, "_Z15RwIm3DTransformP18RxObjSpace3DVertexjP11RwMatrixTagj");
        fp_ret_star = g_base + 0x6C36B4;
        const uint32_t old[4] = {0xBD000810, 0x2D048C02, 0xBD002C00, 0x97ED5698};
        if (fp_star_state && fp_star_xform) PatchJump("V2 bintang jatuh hitam", 0x6C36A4, old, (void*)fp_star_stub);
        else g_skip++;
    }
    // --- Batch 3
    {   // G9 CJ terbakar di mana saja saat ada BMX dekat api
        fp_bmx_findplayer = (uintptr_t)Sym(h, "_Z13FindPlayerPedi");
        fp_bmx_onfire = (uintptr_t)Sym(h, "_ZN10CPlayerPed17DoStuffToGoOnFireEv");
        fp_bmx_go = g_base + 0x4D3F14;
        fp_bmx_skip = g_base + 0x4D3F30;
        const uint32_t old[4] = {0x12800000, 0x97F5502E, 0x97F56335, 0x12800000};
        if (fp_bmx_findplayer && fp_bmx_onfire) PatchJump("G9 CJ terbakar karena BMX dekat api", 0x4D3F04, old, (void*)fp_bmx_stub);
        else g_skip++;
    }
    {   // G10 blip anggota geng pemain hilang saat gang war selesai
        fp_gw_ingroup = (uintptr_t)Sym(h, "_ZN10CPedGroups16IsInPlayersGroupEPK4CPed");
        fp_gw_go = g_base + 0x3D0CB8;
        fp_gw_skip = g_base + 0x3D0CF4;
        const uint32_t old[4] = {0xF94002E8, 0xD293A12A, 0xF2A7280A, 0xF2C1F14A};
        if (fp_gw_ingroup) PatchJump("G10 blip grup pemain setelah gang war", 0x3D0CA8, old, (void*)fp_gw_stub);
        else g_skip++;
    }
    {   // G11 dua mobil yang bertabrakan rusak di bagian yang sama
        fp_dmg_ret = g_base + 0x4E0CD4;
        const uint32_t old[4] = {0x394086A8, 0xF9409660, 0x9104A276, 0xBD012660};
        PatchJump("G11 kerusakan tabrakan di mobil kedua", 0x4E0CC4, old, (void*)fp_dmg_stub);
    }
    {   // G12 mobil car generator di interior tidak terlihat (dua jalur CWorld::Add di DoInternalProcessing)
        fp_cg_ret1 = g_base + 0x68FA90;
        fp_cg_add = (uintptr_t)Sym(h, "_ZN6CWorld3AddEP7CEntity");
        fp_cg_go = g_base + 0x68FACC;
        fp_cg_skip = g_base + 0x68FBC0;
        const uint32_t old1[4] = {0x39403668, 0xAA1503E0, 0x32000108, 0x39003668};
        const uint32_t old2[4] = {0xAA1503E0, 0x97EE6DC8, 0x7109329F, 0x540007C1};
        if (fp_cg_add) {
            PatchJump("G12 mobil generator di interior (1)", 0x68FA80, old1, (void*)fp_cg_stub1);
            PatchJump("G12 mobil generator di interior (2)", 0x68FABC, old2, (void*)fp_cg_stub2);
        } else g_skip += 2;
    }
    // --- Batch 4
    {   // V3 peluru terakhir di magasin tanpa kilatan moncong: kilatan ikut hasil CWeapon::Fire, bukan status senjata
        const Word w[] = {
            {0x5DFF18, 0x39A37268, 0x12001C08}, // ldrsb x8,[x19,#0x8dc] -> and w8,w0,#0xff (hasil Fire)
            {0x5DFF1C, 0x8B081668, 0xD503201F}, // -> nop
            {0x5DFF20, 0xB9473508, 0xD503201F}, // -> nop   (cmp w8,#1 / b.ne tetap)
        };
        PatchWords("V3 kilatan peluru terakhir", w, 3);
    }
    {   // V4 Rhino tanpa lampu: Rhino tidak lagi dikecualikan di CAutomobile::PreRender & Render
        const Word w1[] = {{0x67B23C, 0x540002C0, 0xD503201F}};
        const Word w2[] = {{0x67C52C, 0x540002E0, 0xD503201F}};
        PatchWords("V4 lampu Rhino (PreRender)", w1, 1);
        PatchWords("V4 lampu Rhino (Render)", w2, 1);
    }
    HookSlot("V5 semburan jet Hydra", 0x83EAD8, 0x43F620, (void*)h_FxSetMatrix, (void**)&o_FxSetMatrix);
    HookSlot("G13 IK lengan NaN (acos)", 0x844B08, 0, (void*)h_acosf, (void**)&o_acosf);
    {
        fp_q2e_ret = g_base + 0x5D1BC4;
        const uint32_t old[4] = {0x1F2E0580, 0x1F0BA961, 0x1E21C028, 0x4EA81D01};
        PatchJump("G13 IK lengan NaN (QuatToEuler)", 0x5D1BB4, old, (void*)fp_q2e_stub);
    }
    // --- Batch 5
    {   // G14 mobil meledak dua kali saat sopir keluar: status "hancur" tidak lagi ditimpa
        fp_rd_ret = g_base + 0x6A8454;
        fp_dr_ret = g_base + 0x6142C8;
        const uint32_t old1[4] = {0x321B03E9, 0x91168293, 0x33000909, 0x39016A89};
        const uint32_t old2[4] = {0x3941690A, 0x1200094A, 0x2A090149, 0x39016909};
        PatchJump("G14 mobil meledak dua kali (RemoveDriver)", 0x6A8444, old1, (void*)fp_rd_stub);
        PatchJump("G14 mobil meledak dua kali (diseret keluar)", 0x6142B8, old2, (void*)fp_dr_stub);
    }
    {   // G15 polisi motor tetap menembak setelah bintang hilang
        g_SeqContains = (bool (*)(void*, int))Sym(h, "_ZN20CTaskComplexSequence8ContainsEi");
        fp_bk_join = (uintptr_t)Sym(h, "_ZN8CCarCtrl21JoinCarWithRoadSystemEP8CVehicle");
        fp_bk_ret = g_base + 0x3A6DA8;
        const uint32_t old[4] = {0xAA1303E0, 0x97FA1C65, 0x9113A668, 0x321803E9};
        if (g_SeqContains && fp_bk_join) PatchJump("G15 polisi motor berhenti menembak", 0x3A6D98, old, (void*)fp_bk_stub);
        else g_skip++;
    }
    // --- Batch 6
    g_FrameGetLTM = (void* (*)(void*))Sym(h, "_Z13RwFrameGetLTMP7RwFrame");
    {   // G16 roda yang lepas saat mobil meledak
        const Word w[] = {{0x690ED8, 0x1E211001, 0x1E221001}}; // fmov s1,#3.0 -> #4.0: roda 0..3
        fp_wh_spawn = g_base + 0x672B74;                       // CAutomobile::SpawnFlyingComponent
        fp_wh_forall = (uintptr_t)Sym(h, "_Z20RwFrameForAllObjectsP7RwFramePFP8RwObjectS2_PvES3_");
        fp_wh_cb = *(uintptr_t*)(g_base + 0x850340);           // GetCurrentAtomicObjectCB (dari GOT game)
        fp_wh_ret = g_base + 0x67D5A8;
        const uint32_t old[4] = {0x528000A1, 0x320003E2, 0xAA1403E0, 0x97FFD57A};
        if (fp_wh_forall && fp_wh_cb) {
            if (PatchJump("G16 roda yang lepas saat meledak (BlowUpCar)", 0x67D580, old, (void*)fp_wh_stub))
                PatchWords("G16 roda yang lepas saat meledak (pilihan roda)", w, 1);
            else g_skip++;
        } else g_skip += 2;
    }
    {   // G17 kait derek Tug (misc_b)
        fp_tb_ltm = (uintptr_t)g_FrameGetLTM;
        fp_tb_none = g_base + 0x67F40C;
        fp_tb_ret = g_base + 0x67F378;
        const uint32_t old[4] = {0xF9445008, 0xB4000508, 0xAA0803E0, 0x97EEB8DB};
        if (fp_tb_ltm) PatchJump("G17 kait derek Tug", 0x67F368, old, (void*)fp_tb_stub);
        else g_skip++;
    }
    {   // G18 trailer artict3 berantai
        fp_tr_ret = g_base + 0x69F640;
        const uint32_t old[4] = {0xF81E0FF3, 0xA9017BFD, 0x910043FD, 0xAA0103F3};
        if (g_FrameGetLTM) PatchJump("G18 trailer artict3 berantai", 0x69F630, old, (void*)fp_tr_stub);
        else g_skip++;
    }
    // --- Batch 7
    {   // G19 New Game mewarisi sisa game sebelumnya
        int found = 0, n = (int)(sizeof kReset / sizeof kReset[0]);
        for (int i = 0; i < n; i++) if ((g_resetAddr[i] = Sym(h, kReset[i].sym))) found++;
        g_madDriver = (float*)Sym(h, "_ZN8CCarCtrl29TimeNextMadDriverChaseCreatedE");
        fp_ng_x19 = g_base + 0x851000; // hasil adrp asli di 0x4D5CFC
        fp_ng_ret = g_base + 0x4D5D00;
        const uint32_t old[4] = {0xF81E0FF3, 0xA9017BFD, 0x910043FD, 0x90001BF3};
        if (found == n && g_madDriver) PatchJump("G19 New Game mewarisi sisa game sebelumnya", 0x4D5CF0, old, (void*)fp_ng_stub);
        else { LOGW("LEWATI G19: %d dari %d variabel ditemukan", found, n); g_skip++; }
    }
    {   // G20 garasi impound
        HookSlot("G20 impound: hanya mobil & motor", 0x83FC20, 0x3DA860, (void*)h_StoreImpound, (void**)&o_StoreImpound);
        // ditangkap: daftar kendaraan pemain tidak dikosongkan sebelum area dibersihkan (dikosongkan setelahnya oleh
        // RestorePlayerStuffDuringResurrection), jadi mobil pemain benar-benar masuk impound
        const Word w1[] = {{0x3CE088, 0x97F982EE, 0xD503201F}};
        PatchWords("G20 impound: mobil pemain saat ditangkap", w1, 1);
        // CCarCtrl::PossiblyRemoveVehicle: mobil di dalam garasi mana pun tidak dihapus (sebelumnya hanya garasi
        // persembunyian), jadi mobil yang dikeluarkan impound tidak langsung hilang
        const Word w2[] = {
            {0x3B05BC, 0x97F9F28D, 0x97F9C489}, // bl IsPointWithinHideOutGarage -> IsPointWithinAnyGarage
            {0x3B0674, 0x97F9F25F, 0x97F9C45B},
            {0x3B07BC, 0x97F9F20D, 0x97F9C409},
        };
        PatchWords("G20 impound: mobil di garasi tidak dihapus", w2, 3);
    }
    // --- Batch 8 (suara)
    {   // A1 NPC tidak pernah membahas cuaca dengan CJ
        fp_wt_ret = g_base + 0x3C7194;
        fp_wt_topic = (uintptr_t)Sym(h, "_ZN25CPedToPlayerConversations7m_TopicE");
        fp_wt_say = g_base + 0x3C7A38;  // Say lalu status WAITINGTOFINISH (jalur kalimat menolak)
        fp_wt_back = g_base + 0x3C7854;
        fp_wt_fem = g_base + 0x3C785C;
        const uint32_t old1[4] = {0x1E220100, 0x1E210800, 0x1E280800, 0x1E380001};
        const uint32_t old2[4] = {0xF94002E8, 0xB9472108, 0x7100591F, 0x54000060};
        if (fp_wt_topic) {
            PatchJump("A1 obrolan cuaca (pilihan topik)", 0x3C7184, old1, (void*)fp_wt_stub1);
            PatchJump("A1 obrolan cuaca (jawaban CJ)", 0x3C7844, old2, (void*)fp_wt_stub2);
        } else g_skip += 2;
    }
    {   // A2 scanner polisi salah menyebut Queens dan Temple (tabel nama area, 8 byte per entri)
        const Word w[] = {
            {0x74AC98, 0x3F3F3F3F, 0x54534557}, {0x74AC9C, 0x00000000, 0x00000050}, // entri 115 "????" -> "WESTP" (Queens)
            {0x74AD40, 0x004E5553, 0x3F3F3F3F}, {0x74AD44, 0x00000000, 0x00000000}, // "SUN" pertama -> "????" (Temple)
        };
        PatchWords("A2 scanner polisi: Queens & Temple", w, 4);
    }
    {   // A3 ped yang disemprot / kena gas air mata memakai suara PAIN_SPRAYED
        fp_sp_say = g_base + 0x4442F4;
        fp_sp_other = g_base + 0x4442C4;
        const uint32_t old[4] = {0x7100D51F, 0x54000081, 0x1E2E1000, 0x52802CA1};
        PatchJump("A3 suara kesakitan disemprot", 0x4442B0, old, (void*)fp_sp_stub);
    }
    // --- Batch 9 (visual kendaraan)
    {   // V6 roda belakang ganda (Yosemite, Tanker, dll.) tidak tampil: matriks roda tambahan tetap ditandai identity
        const Word w[] = {{0x45E8D0, 0x2A090108, 0x120E7908}}; // orr w8,w8,w9 (flag identity) -> and w8,w8,#~0x20000
        PatchWords("V6 roda belakang ganda", w, 1);
    }
    {   // V7 extra6 tidak pernah dipilih: ChooseComponent(COMPRULE_ANY) 0..4 -> 0..5
        const Word w[] = {{0x45FF68, 0x1E229001, 0x1E231001}}; // fmov s1,#5.0 -> #6.0
        PatchWords("V7 extra6 bisa terpilih", w, 1);
    }
    {   // V8 extras yang diminta terbawa ke kendaraan berikutnya (taksi tanpa lampu, motor tanpa mesin)
        fp_ex_used = (uintptr_t)Sym(h, "_ZN17CVehicleModelInfo12ms_compsUsedE");
        fp_ex_touse = (uintptr_t)Sym(h, "_ZN17CVehicleModelInfo13ms_compsToUseE");
        fp_ex_ret = g_base + 0x45EEA0;
        const uint32_t old[4] = {0xD0001F68, 0xF9418D08, 0x32001FF6, 0x39000116};
        if (fp_ex_used && fp_ex_touse) PatchJump("V8 permintaan extras tidak terbawa", 0x45EE90, old, (void*)fp_ex_stub);
        else g_skip++;
    }
    {   // V9 frame model dengan nama typo
        fp_fr_hit = g_base + 0x45BD84;
        fp_fr_miss = g_base + 0x45BD54;
        const uint32_t old[4] = {0xAA0003E1, 0xAA1503E0, 0x97F71619, 0x340001A0};
        PatchJump("V9 frame model bernama typo", 0x45BD44, old, (void*)fp_fr_stub);
    }
    // --- Batch 10
    {   // V10 bagian bergerak: scoop Phoenix, sikat Sweeper, parabola Newsvan
        g_SetCompRot = (void (*)(void*, void*, int, float, bool))Sym(h, "_ZN8CVehicle20SetComponentRotationEP7RwFrameifb");
        g_GetFrameFromId = (void* (*)(void*, int))Sym(h, "_ZN15CClumpModelInfo14GetFrameFromIdEP7RpClumpi");
        g_modelInfo = (void**)Sym(h, "_ZN10CModelInfo16ms_modelInfoPtrsE");
        g_timeStep = (float*)Sym(h, "_ZN6CTimer12ms_fTimeStepE");
        g_timeMs = (uint32_t*)Sym(h, "_ZN6CTimer22m_snTimeInMillisecondsE");
        g_FrameUpdate = (void* (*)(void*))Sym(h, "_Z20RwFrameUpdateObjectsP7RwFrame");
        fp_pr_cont = g_base + 0x67A610;
        const uint32_t old[4] = {0xD10783FF, 0x6D143BEF, 0x6D1533ED, 0x6D162BEB};
        if (g_SetCompRot && g_GetFrameFromId && g_modelInfo && g_timeStep && g_timeMs)
            PatchJump("V10 bagian bergerak (Phoenix, Sweeper, Newsvan)", 0x67A600, old, (void*)fp_pr_stub);
        else g_skip++;
    }
    // --- Batch 11
    {   // C5 kereta di garasi
        if (!g_modelInfo) g_modelInfo = (void**)Sym(h, "_ZN10CModelInfo16ms_modelInfoPtrsE");
        fp_sc_cont = g_base + 0x3D9B70;
        const uint32_t old[4] = {0xF81D0FF5, 0xA9014FF4, 0xA9027BFD, 0x910083FD};
        if (g_modelInfo) PatchJump("C5 kereta di garasi tidak crash", 0x3D9B60, old, (void*)fp_sc_stub);
        else g_skip++;
    }
    {   // V11 LOD dengan kendaraan RC
        g_FindPlayerPed = (void* (*)(int))Sym(h, "_Z13FindPlayerPedi");
        g_FindPlayerVehicle = (void* (*)(int, bool))Sym(h, "_Z17FindPlayerVehicleib");
        fp_lod_none = g_base + 0x4F4BDC;
        fp_lod_ret = g_base + 0x4F4AE8;
        const uint32_t old[4] = {0x97F4CD3A, 0xAA0003F4, 0xB40007F4, 0x39412E88};
        if (g_FindPlayerPed && g_FindPlayerVehicle) PatchJump("V11 LOD dengan kendaraan RC", 0x4F4AD8, old, (void*)fp_lod_stub);
        else g_skip++;
    }
    // --- Batch 12
    {   // V12 kamera WASTED amblas ke tanah
        g_rawLOS = anchor; // CWorld::ProcessLineOfSight asli (dipakai bila hook C1 tidak terpasang)
        g_ignoreEntity = (void**)Sym(h, "_ZN6CWorld13pIgnoreEntityE");
        fp_ds_bone = (uintptr_t)Sym(h, "_ZN4CPed15GetBonePositionER5RwV3djb");
        fp_ds_ret = g_base + 0x4A8744;
        const uint32_t old[4] = {0x320007E2, 0x320003E3, 0xAA0803E0, 0x97F5CE70};
        if (g_ignoreEntity && fp_ds_bone) PatchJump("V12 kamera WASTED tidak amblas", 0x4A8734, old, (void*)fp_ds_stub);
        else g_skip++;
    }
    // --- Batch 13 (gameplay sisa)
    {   // G21 CREATE_BIRDS tidak membuat burung ("Ice Cold Killa"): parameternya float, jangan dikonversi dari int
        const Word w[] = {
            {0x402A18, 0x5E21D800, 0xD503201F}, {0x402A1C, 0x5E21D821, 0xD503201F}, {0x402A20, 0x5E21D842, 0xD503201F},
            {0x402A24, 0x5E21D863, 0xD503201F}, {0x402A28, 0x5E21D884, 0xD503201F}, {0x402A2C, 0x5E21D8A5, 0xD503201F},
        };
        PatchWords("G21 CREATE_BIRDS membuat burung", w, 6);
    }
    {   // G22 polisi motor dari skrip (lapdm1) jadi polisi jalan kaki biasa
        const uint32_t old[4] = {0x7100183F, 0x54000261, 0xB900005F, 0xD65F03C0};
        PatchJump("G22 polisi motor skrip (lapdm1)", 0x3F72DC, old, (void*)fp_cop_stub);
    }
    {   // G23 homie keluar dari grup saat misi di masa kerusuhan
        fp_hm_onmission = (uintptr_t)Sym(h, "_ZN11CTheScripts18IsPlayerOnAMissionEv");
        fp_hm_isplayer = (uintptr_t)Sym(h, "_ZNK4CPed8IsPlayerEv");
        fp_hm_skip = g_base + 0x69D200;
        fp_hm_ret = g_base + 0x69D150;
        const uint32_t old[4] = {0xAA1403E0, 0x97EE2D83, 0x370005C0, 0x39552288};
        if (fp_hm_onmission && fp_hm_isplayer) PatchJump("G23 homie tidak kabur saat kerusuhan", 0x69D140, old, (void*)fp_hm_stub);
        else g_skip++;
    }
    {   // G24 ped melompat ke samping di pintu belakang van: grup animasi dibandingkan dengan 101, bukan VAN - STD (13)
        const Word w[] = {{0x617E78, 0x7101951F, 0x7100351F}};
        PatchWords("G24 pintu belakang van", w, 1);
    }
    // --- Batch 14
    {   // G25 mobil yang diperbaiki kembali seperti semula
        if (!g_FrameUpdate) g_FrameUpdate = (void* (*)(void*))Sym(h, "_Z20RwFrameUpdateObjectsP7RwFrame");
        if (!g_GetFrameFromId) g_GetFrameFromId = (void* (*)(void*, int))Sym(h, "_ZN15CClumpModelInfo14GetFrameFromIdEP7RpClumpi");
        g_GetFirstObject = (void* (*)(void*))Sym(h, "_Z14GetFirstObjectP7RwFrame");
        fp_fx_ret = g_base + 0x67E038;
        const uint32_t old[4] = {0x32003FE8, 0x79119268, 0x7911D268, 0x79121268};
        if (g_modelInfo && g_GetFrameFromId && g_FrameUpdate) PatchJump("G25 mobil yang diperbaiki kembali utuh", 0x67E028, old, (void*)fp_fx_stub);
        else g_skip++;
    }
    {   // G26 New Game: pickup, car generator dan stunt jump IPL
        fp_lp_fn = g_base + 0x556E14; fp_lc_fn = g_base + 0x556EA8; fp_ls_fn = g_base + 0x556F2C;
        fp_lp_ret = g_base + 0x556E24; fp_lp_x1 = g_base + 0x757000;
        fp_lc_ret = g_base + 0x556EB8;
        fp_ls_ret = g_base + 0x556F3C; fp_ls_x1 = g_base + 0x762000;
        const uint32_t oldP[4] = {0xD10083FF, 0xA9017BFD, 0x910043FD, 0xB0001001};
        const uint32_t oldC[4] = {0xD10203FF, 0xF90033F3, 0xA9077BFD, 0x9101C3FD};
        const uint32_t oldS[4] = {0xD10383FF, 0xA90D7BFD, 0x910343FD, 0x90001061};
        // semua harus terpasang; kalau salah satu gagal, pembacaan ulang tidak dipasang
        bool ok = PatchJump("G26 New Game: simpan pickup IPL", 0x556E14, oldP, (void*)fp_lp_stub);
        ok = PatchJump("G26 New Game: simpan car generator IPL", 0x556EA8, oldC, (void*)fp_lc_stub) && ok;
        ok = PatchJump("G26 New Game: simpan stunt jump IPL", 0x556F2C, oldS, (void*)fp_ls_stub) && ok;
        if (ok) HookSlot("G26 New Game: baca ulang IPL", 0x83E938, 0x690878, (void*)h_InitCranes, (void**)&o_InitCranes);
        else { LOGW("LEWATI G26 baca ulang: penyimpan baris tidak lengkap"); g_skip++; }
    }
    // --- Batch 15
    {   // V13 animasi ganti radio
        g_GetAssoc = (void* (*)(void*, unsigned))Sym(h, "_Z30RpAnimBlendClumpGetAssociationP7RpClumpj");
        g_BlendAnim = (void* (*)(void*, int, int, float))Sym(h, "_ZN12CAnimManager14BlendAnimationEP7RpClump12AssocGroupId11AnimationIdf");
        fp_ra_ret = g_base + 0x6AFB30;
        const uint32_t old[4] = {0x1E221000, 0x528017A2, 0x2A1F03E1, 0x97EDDFD9};
        if (g_GetAssoc && g_BlendAnim) PatchJump("V13 animasi ganti radio", 0x6AFB20, old, (void*)fp_ra_stub);
        else g_skip++;
    }
    {   // G27 Pay 'n Spray membersihkan mobil sebelum pintunya menutup (respray di dalam tetap membersihkan)
        const Word w[] = {{0x3D6A24, 0xB906241F, 0xD503201F}};
        PatchWords("G27 Pay 'n Spray tidak membersihkan lebih awal", w, 1);
    }
    // --- Batch 16 (suara)
    {   // A4 homie yang sedang teler menolak: dia yang bicara, bukan CJ (CJ tidak punya kalimat DRUGGED_IGNORE)
        const Word w[] = {{0x5C7E64, 0xAA1403E0, 0xAA1303E0}}; // mov x0,x20 (CJ) -> mov x0,x19 (calon anggota)
        PatchWords("A4 homie teler menolak dengan suaranya sendiri", w, 1);
    }
    {   // A5 ejekan geng untuk Vagos
        fp_ab_say = g_base + 0x629974; fp_ab_none = g_base + 0x6299C4; fp_ab_ret = g_base + 0x6299A4;
        const uint32_t old[4] = {0xB9472288, 0x51002908, 0x7100111F, 0x54000128};
        PatchJump("A5 ejekan geng untuk Vagos", 0x629994, old, (void*)fp_ab_stub);
    }
    {   // A6 anggota geng mengejek CJ saat menyerangnya
        fp_at_isplayer = (uintptr_t)Sym(h, "_ZNK4CPed8IsPlayerEv");
        fp_at_ret7 = g_base + 0x629A70; fp_at_say = g_base + 0x629A94; fp_at_none = g_base + 0x629A74;
        const uint32_t old[4] = {0x71001D1F, 0x54000081, 0x1E2E1000, 0x52800221};
        if (fp_at_isplayer) PatchJump("A6 geng mengejek CJ saat menyerang", 0x629A60, old, (void*)fp_at_stub);
        else g_skip++;
    }
    {   // A7 komentar penumpang saat menabrak ped
        g_PickPassenger = (void* (*)(void*))Sym(h, "_ZN8CVehicle19PickRandomPassengerEv");
        g_Say = (int16_t (*)(void*, uint16_t, uint32_t, float, uint8_t, uint8_t, uint8_t))Sym(h, "_ZN4CPed3SayEtjfhhh");
        fp_kp_getpad = (uintptr_t)Sym(h, "_ZN4CPad6GetPadEi");
        fp_kp_ret = g_base + 0x5A6450;
        const uint32_t old[4] = {0x2A1F03E0, 0x1AD60918, 0x97F22576, 0x2A1803E1};
        const Word w[] = {
            {0x67259C, 0x54000061, 0x54000120}, // ped: b.ne CAR_CRASH -> b.eq lewati (tanpa komentar)
            {0x6725A0, 0x52800481, 0x528003A1}, // selain ped: CAR_HIT_PED -> CAR_CRASH
        };
        if (g_PickPassenger && g_Say && fp_kp_getpad && PatchJump("A7 komentar penumpang (menabrak ped)", 0x5A6440, old, (void*)fp_kp_stub))
            PatchWords("A7 komentar penumpang (VehicleDamage)", w, 2);
        else g_skip++;
    }
    // --- Batch 17 (suara)
    FixSpeechTables(h); // A8
    // --- Batch 18 (suara)
    {   // A9 jawaban cuaca CJ di mood lain
        fp_md_back = g_base + 0x4762B0;
        fp_md_mood = (uintptr_t)Sym(h, "_ZN23CAEPedSpeechAudioEntity16GetCurrentCJMoodEv");
        fp_md_x22 = g_base + 0x850000; // hasil adrp asli di 0x476418
        fp_md_ret = g_base + 0x47641C;
        const uint32_t old[4] = {0x7101BEBF, 0x54FFF50C, 0x94000730, 0xD0001ED6};
        if (fp_md_mood) PatchJump("A9 jawaban cuaca CJ di semua mood", 0x47640C, old, (void*)fp_md_stub);
        else g_skip++;
    }
    {   // A10 CJ membalas polisi di bintang 1
        fp_as_say = (uintptr_t)g_Say;
        fp_as_ret = g_base + 0x659CE4;
        const uint32_t old[4] = {0x2A1F03E3, 0x2A1F03E4, 0x2A1F03E5, 0x97EF300C};
        if (g_Say) PatchJump("A10 CJ membalas polisi di bintang 1", 0x659CD4, old, (void*)fp_as_stub);
        else g_skip++;
    }
    {   // A11 polisi meminta dilindungi & menyuruh menyerah
        g_FindPlayerWanted = (uint8_t* (*)(int))Sym(h, "_Z16FindPlayerWantedi");
        if (g_FindPlayerWanted) HookSlot("A11 kalimat polisi COVER_ME/SURROUNDED", 0x83E288, 0x5AE408, (void*)h_GetPedsGroup, (void**)&o_GetPedsGroup);
        else g_skip++;
    }

    // --- Batch 19 (rendering)
    {   // V14 kabin Hunter
        g_MiAnimFile = (int (*)(void*))(g_base + 0x460B74); // CVehicleModelInfo::GetAnimFileIndex
        g_AnimBlockIndex = (int (*)(const char*))Sym(h, "_ZN12CAnimManager22GetAnimationBlockIndexEPKc");
        g_ClumpForAllAtomics = (void* (*)(void*, void* (*)(void*, void*), void*))Sym(h, "_Z20RpClumpForAllAtomicsP7RpClumpPFP8RpAtomicS2_PvES3_");
        g_FrameNodeName = (const char* (*)(void*))Sym(h, "_Z16GetFrameNodeNameP7RwFrame");
        g_ClearAtomicFlag = (void (*)(void*, uint16_t))Sym(h, "_ZN18CVisibilityPlugins15ClearAtomicFlagEP8RpAtomict");
        fp_hu_reduce = g_base + 0x45E994; // ReduceMaterialsInVehicle
        fp_hu_find = g_base + 0x45EAEC;   // FindEditableMaterialList (instruksi 0x45E230-0x45E234 ikut tertimpa)
        fp_hu_ret = g_base + 0x45E238;    // sesudah jendela 16 byte
        const uint32_t old[4] = {0xAA1303E0, 0x940001DA, 0xAA1303E0, 0x9400022E};
        if (g_AnimBlockIndex && g_ClumpForAllAtomics && g_FrameNodeName && g_ClearAtomicFlag)
            PatchJump("V14 kabin Hunter tidak hilang lewat kaca pintu", 0x45E228, old, (void*)fp_hu_stub);
        else g_skip++;
    }
    {   // V15 sorot lampu mengembalikan render state
        g_RsGet = (int (*)(int, void*))Sym(h, "_Z16RwRenderStateGet13RwRenderStatePv");
        g_RsSet = (int (*)(int, void*))Sym(h, "_Z16RwRenderStateSet13RwRenderStatePv");
        if (g_RsGet && g_RsSet) HookSlot("V15 jendela mobil tidak hilang saat lampu menyala", 0x840C90, 0x6B4744, (void*)h_HeadLightBeam, (void**)&o_HeadLightBeam);
        else g_skip++;
    }
    {   // V16 warna panah checkpoint
        g_userMarkerColor = *(uint32_t**)(g_base + 0x84A710); // GOT: C3dMarkers::m_user3dMarkerColor
        const uint32_t old[4] = {0xF9401808, 0xF0000B29, 0xAA1F03E0, 0xF9401508};
        PatchJump("V16 warna panah checkpoint balapan", 0x6E3A58, old, (void*)fp_marker_cb);
    }

    {   // V17 bayangan di objek miring
        fp_sh_list = g_base + 0xCF7760; // titik poligon bayangan sementara
        fp_sh_ret = g_base + 0x6E150C;
        const uint32_t old[4] = {0xF94037E0, 0xF9402FEA, 0x710006FF, 0x54000C6B};
        PatchJump("V17 bayangan & cahaya di objek miring", 0x6E1374, old, (void*)fp_sh_stub);
    }
    {   // V18 parasut tetap ber-skin
        g_SkinPipe = (void* (*)(int))Sym(h, "RpSkinGetOpenGLPipeline");
        if (g_SkinPipe) HookSlot("V18 animasi parasut tampil", 0x848858, 0x38B550, (void*)h_BuildingAtomicSetup, (void**)&o_BuildingAtomicSetup);
        else g_skip++;
    }
    {   // V19 bagian mobil yang lepas
        if (g_RsGet && g_RsSet) HookSlot("V19 bagian mobil lepas tidak hitam/satu sisi", 0x83F610, 0x4CCF24, (void*)h_EntityRender, (void**)&o_EntityRender);
        else g_skip++;
    }

    {   // V20 plat nomor per kendaraan
        g_CreatePlateTex = (void* (*)(char*, uint8_t))Sym(h, "_ZN18CCustomCarPlateMgr18CreatePlateTextureEPch");
        g_GeneratePlateText = (void (*)(char*, int))Sym(h, "_ZN18CCustomCarPlateMgr17GeneratePlateTextEPci");
        g_GetPlateText = (char* (*)(void*))Sym(h, "_ZN17CVehicleModelInfo21GetCustomCarPlateTextEv");
        g_SetPlateText = (void (*)(void*, char*))Sym(h, "_ZN17CVehicleModelInfo21SetCustomCarPlateTextEPc");
        g_GeomForAllMats = (void* (*)(void*, void* (*)(void*, void*), void*))Sym(h, "_Z25RpGeometryForAllMaterialsP10RpGeometryPFP10RpMaterialS2_PvES3_");
        if (!g_ClumpForAllAtomics) g_ClumpForAllAtomics = (void* (*)(void*, void* (*)(void*, void*), void*))Sym(h, "_Z20RpClumpForAllAtomicsP7RpClumpPFP8RpAtomicS2_PvES3_");
        fp_pl_ret = g_base + 0x6A66AC;
        const uint32_t old[4] = {0xF903967F, 0xF9402AA8, 0xB4000268, 0xAA1503E0};
        if (!g_modelInfo) g_modelInfo = (void**)Sym(h, "_ZN10CModelInfo16ms_modelInfoPtrsE");
        if (g_modelInfo && g_CreatePlateTex && g_GeneratePlateText && g_GetPlateText && g_SetPlateText && g_GeomForAllMats && g_ClumpForAllAtomics &&
            HookSlot("V20 plat: pasang sebelum render (mobil)", 0x844630, 0x67C5A4, (void*)h_PlateBefore, &o_plB) &&
            HookSlot("V20 plat: lepas sesudah render (mobil)", 0x844D90, 0x67C5D4, (void*)h_PlateAfter, &o_plA) &&
            HookSlot("V20 plat: motor & lainnya (SetupRender)", 0x844260, 0x6A5E50, (void*)h_SetupRender, (void**)&o_SetupRender) &&
            HookSlot("V20 plat: motor & lainnya (ResetAfterRender)", 0x842EF0, 0x6A5F30, (void*)h_ResetAfterRender, (void**)&o_ResetAfterRender))
            PatchJump("V20 plat nomor tiap kendaraan berbeda", 0x6A6658, old, (void*)fp_pl_stub);
        else g_skip++;
    }

    {   // V21 senjata terlihat lewat jendela mobil, cahaya senjata tidak bocor
        g_HierFromClump = (void* (*)(void*))Sym(h, "_Z29GetAnimHierarchyFromSkinClumpP7RpClump");
        g_HierMatrices = (char* (*)(void*))Sym(h, "_Z30RpHAnimHierarchyGetMatrixArrayP16RpHAnimHierarchy");
        g_HAnimIndex = (int (*)(void*, int))Sym(h, "_Z17RpHAnimIDGetIndexP16RpHAnimHierarchyi");
        g_MatTranslate = (void* (*)(void*, const void*, int))Sym(h, "_Z17RwMatrixTranslateP11RwMatrixTagPK5RwV3d15RwOpCombineType");
        g_MatRotate = (void* (*)(void*, const void*, float, int))Sym(h, "_Z14RwMatrixRotateP11RwMatrixTagPK5RwV3df15RwOpCombineType");
        g_ClumpRender = (void (*)(void*))Sym(h, "_Z13RpClumpRenderP7RpClump");
        g_WeaponSkill = (int (*)(void*))Sym(h, "_ZN4CPed14GetWeaponSkillEv");
        g_WeaponInfo = (char* (*)(int, int))Sym(h, "_ZN11CWeaponInfo13GetWeaponInfoE11eWeaponTypea");
        g_SetGunFlash = (void (*)(void*, bool))Sym(h, "_ZN4CPed16SetGunFlashAlphaEb");
        g_ResetGunFlash = (void (*)(void*))Sym(h, "_ZN4CPed18ResetGunFlashAlphaEv");
        g_RemoveLighting = (void (*)(void*, bool))Sym(h, "_ZN4CPed14RemoveLightingEb");
        if (!g_FrameUpdate) g_FrameUpdate = (void* (*)(void*))Sym(h, "_Z20RwFrameUpdateObjectsP7RwFrame");
        if (!g_GetFirstObject) g_GetFirstObject = (void* (*)(void*))Sym(h, "_Z14GetFirstObjectP7RwFrame");
        fp_wn_ret = g_base + 0x59D530;   // cmp w8, #1 (blend kedua)
        fp_wn_retgt = g_base + 0x59D538; // kilatan masih aktif
        const uint32_t old[4] = {0x79CCE268, 0x7100011F, 0x5400008C, 0x79CCEA68};
        if (g_HierFromClump && g_HierMatrices && g_HAnimIndex && g_MatTranslate && g_MatRotate && g_ClumpRender &&
            g_WeaponSkill && g_WeaponInfo && g_SetGunFlash && g_ResetGunFlash && g_RemoveLighting && g_FrameUpdate &&
            g_GetFirstObject && g_ClumpForAllAtomics && g_RsSet &&
            HookSlot("V21 lintasan akhir senjata: kilatan saja", 0x849C30, 0x6F99F4, (void*)h_RenderWeaponPedsForPC, &o_wpPC))
            PatchJump("V21 senjata digambar bersama ped (terlihat lewat jendela)", 0x59D520, old, (void*)fp_wn_stub);
        else g_skip++;
    }
    {   // V22 bayangan senjata & jetpack untuk semua ped (bukan hanya pemain)
        static const Word w[] = {{0x6DC768, 0x97ED2FFA, 0x52800020}}; // bl CPed::IsPlayer -> mov w0, #1
        PatchWords("V22 bayangan senjata ped lain", w, 1);
    }

    // --- Batch 23 (v1.22): dari JPatch
    InstallJPatchBatch(h);
    // --- Batch 24 (v1.24): crash & audio dari JPatch
    InstallJPatchBatch2(h);
    // --- Batch 25 (v1.25): rendering dari JPatch
    InstallJPatchBatch3(h);
    // --- Batch 26 (v1.26): rendering lanjutan dari JPatch
    InstallJPatchBatch4(h);
    // --- Batch 27 (v1.27): bayangan real-time dari JPatch
    InstallJPatchBatch5(h);
    // --- Batch 28 (v1.28): gameplay dari JPatch
    InstallJPatchBatch6(h);
    // --- Batch 29 (v1.29): gameplay lanjutan dari JPatch
    InstallJPatchBatch7(h);
    // --- Batch 30 (v1.30): misi & skrip dari JPatch
    InstallJPatchBatch8(h);
    // --- Batch 31 (v1.31): fix kecil dari JPatch + BMX lengkap
    InstallJPatchBatch9();
    InstallJPatchBmx(h);
    // --- Batch 32 (v1.32): fitur dengan hook dari JPatch
    InstallJPatchBatch10(h);
    // --- Batch 33 (v1.33): fitur lanjutan dari JPatch
    InstallJPatchBatch11(h);
    // --- Batch 34 (v1.34): sisa fitur JPatch
    InstallJPatchBatch12(h);
    // --- Batch 35 (v1.37): visual & gameplay dari JPatch
    InstallJPatchBatch13(h);
    // --- Batch 36 (v1.39): audio dari JPatch
    InstallJPatchBatch14(h);
    // --- Batch 37 (v1.40): tweak opsional dari JPatch
    InstallJPatchBatch15();
    // --- Batch 38 (v1.41): Mixtape dari JPatch
    InstallMixtape(h);
    // --- Batch 39 (v1.42): sentuh 4 jari dari JPatch
    InstallMultiTouch(h);
    // --- Batch 40 (v1.43): lewati perjalanan misi dari JPatch
    InstallTripSkip(h);
    // --- Batch 41 (v1.44): bug kecil dari paruh akhir JPatch
    InstallJPatchBatch16(h);
    // --- Batch 42 (v1.45): sisa bug dari JPatch
    InstallJPatchBatch17(h);
    // --- Batch 43 (v1.46): fitur visual & bidik dari JPatch
    InstallJPatchBatch18(h);
    // --- Batch 44 (v1.47): kaki ped mengikuti permukaan dari JPatch
    InstallPedsIK(h);
    // --- Batch 45 (v1.48): jalan sambil membidik orang pertama dari JPatch
    InstallAimWalk(h);
    InstallGyro(h);
    InstallIdle(h);
    InstallHighFps(h);
    InstallHighFx(h);
    InstallRender(h);
    InstallTraffic(h);
    InstallBoat();
    InstallGangWanted();
    InstallRoadsign(h);
    InstallLastSmall(h);
    InstallJPatchChoices();
    InstallScripts(h);
    InstallQuad(h);
    InstallSaModernLast(h);
    InstallMta(h);
    InstallVita(h);
    InstallUnused(h);
    InstallGrass(h);
    InstallBlurLaser(h);
    InstallMagnetQuake(h);
    InstallPhoto(h);
    InstallUnused2(h);
    InstallAutopilot(h);
    InstallStreet(h);

    LOGI("selesai: %d fix terpasang, %d dilewati", g_ok, g_skip);
}

// Supaya AML menerima file ini dari folder mods (tata letak ModInfo AML).
struct AmlModInfo {
    char guid[48], name[48], version[24], author[48];
    unsigned short ver[4];
};
static struct AmlModInfo s_aml = {"sa.fixpatch", "FixPatch", FIXPATCH_VERSION, "SAProject", {1, 78, 0, 0}};
__attribute__((visibility("default"))) struct AmlModInfo* __GetModInfo(void) { return &s_aml; }
