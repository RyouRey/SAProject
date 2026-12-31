// Batch 69 (v1.78): kehidupan jalan. Dua kode yang utuh di libGTASA tapi tidak pernah dipanggil siapa pun.
//
// CG1 kelompok mengobrol. CPopulation::PlaceMallPedsAsStationaryGroup hanya mau bekerja di interior nomor 4 (sisa mal Vice
// City), dan pengatur giliran bicaranya (CPedGroupDefaultTaskAllocatorChat) juga tidak pernah terpakai. Di sini penempatnya
// (CPedGroupPlacer::PlaceGroup jenis 3) dipanggil saat game hendak memunculkan pasangan pejalan kaki, jadi tempat, kepadatan,
// dan batas jumlah orangnya tetap diatur game. Penempat aslinya selalu memakai model geng, maka pemilih modelnya diganti.
//
// CR1 korban tertabrak. CPopulation::AddDeadPedInFrontOfCar menaruh orang tergeletak di depan mobil, lengkap dengan
// penjaga supaya tidak dihapus selama mobilnya ada. Yang tidak ada hanya pemanggilnya.
//
// PI1 (batch 70, v1.79) polisi memeriksa warga: penjelasannya di bagiannya.
// TD1 (v0.30) warga berteduh saat hujan: shelter_core.inc.
// MP1 (v0.34) warga menelepon: phone_core.inc.

typedef struct { float x, y, z; } StVec;

// --- CG1
static bool (*g_cgPlace)(void*, int, int, const StVec*, int);
static int (*g_cgModel)(bool, bool, int, int, int, bool, bool, bool, char*);
static void (*g_cgKind)(char*, int);
static void (*g_cgOwnMind)(char*);
static void (*g_cgRemove)(int);
static char* (*g_cgActive)(void*);
static bool (*g_cgRiot)(void);
static void* (*g_cgWanted)(int);
static uint8_t* g_cgUsed;  // CPedGroups::ms_activeGroups
static char* g_cgGroups;   // CPedGroups::ms_groups
static void** g_cgChat;    // CPedGroupDefaultTaskAllocators::ms_chatAllocator
static void** g_cgModels;
static bool g_cgOn;        // penempatnya sedang kita pakai
static void (*o_CgCouple)(int, int, int, int, StVec);
static int (*o_CgGang)(int);
static char* (*o_CgAdd)(int, uint32_t, const StVec*, bool);

static char* CgGroup(int slot) { return g_cgGroups + slot * 0x4A0; }
static bool CgOurs(int slot) { return g_cgUsed[slot] && *(void**)(CgGroup(slot) + 0x478) == (void*)g_cgChat; } // cuma kita yang memakai jenis ini
static char* CgMember(int slot, int i) { return *(char**)(CgGroup(slot) + 0x18 + i * 8); }
static int CgCount(int slot) { int n = 0; for (int i = 0; i < 8; i++) n += CgMember(slot, i) != NULL; return n; }
static void CgMinds(int slot) {
    // anggota kelompok memakai otak geng (menyerbu bersama); warga tetap bereaksi sendiri-sendiri: takut, lari, dan sebagainya
    for (int i = 0; i < 8; i++) { char* ped = CgMember(slot, i); if (ped) g_cgOwnMind(*(char**)(ped + 0x538)); }
}
static int h_CgGang(int gang) {
    if (!g_cgOn) return o_CgGang(gang);
    static int last = -1;
    const int m = g_cgModel(false, false, -1, last, -1, false, false, false, NULL); // yang paling jarang terlihat didahulukan
    const char* info = m > 0 ? (const char*)g_cgModels[m] : NULL;
    const int type = info ? *(const int*)(info + 0x54) : 0;
    return last = type == 4 || type == 5 ? m : 7; // 7 = warga yang selalu dimuat
}
static char* h_CgAdd(int type, uint32_t model, const StVec* at, bool wander) {
    if (g_cgOn) { type = *(const int*)((const char*)g_cgModels[model] + 0x54); if (type != 5) type = 4; }
    return o_CgAdd(type, model, at, wander);
}
static bool CgTry(const StVec* at) {
    int slot = -1, ours = 0;
    for (int i = 7; i >= 0; i--) { if (!g_cgUsed[i]) slot = i; else if (CgOurs(i)) ours++; }
    if (slot < 1 || ours >= 2) return false; // kelompok 0 milik CJ
    static uint8_t placer[16]; // CPedGroupPlacer tidak punya isi
    const int r = rand() % 10, size = r < 3 ? 2 : r < 8 ? 3 : 4;
    g_cgOn = true;
    const bool ok = g_cgPlace(placer, 4, size, at, 3);
    g_cgOn = false;
    if (!g_cgUsed[slot]) return ok;
    if (!ok || CgCount(slot) < 2) { g_cgRemove(slot); return ok; } // yang sendirian jalan-jalan biasa
    g_cgKind(CgGroup(slot) + 0x60, 3); // penempat aslinya selalu memasang "diam", biarpun diminta "mengobrol"
    CgMinds(slot);
    LOGI("CG1 kelompok mengobrol: %d orang di %.0f %.0f %.0f", CgCount(slot), (double)at->x, (double)at->y, (double)at->z);
    return true;
}
static void h_CgCouple(int man, int manModel, int woman, int womanModel, StVec at) {
    if (rand() % 100 < 45 && !*g_qkArea && *g_gnRain < 0.2f && !g_cgRiot() && CgTry(&at)) return;
    o_CgCouple(man, manModel, woman, womanModel, at);
}
static void CgFrame(void) {
    static char* said[8]; // tugas bicara yang suaranya sudah keluar
    for (int s = 1; s < 8; s++) {
        if (!CgOurs(s)) { said[s] = NULL; continue; }
        if (CgCount(s) < 2 || *g_gnRain >= 0.2f) { g_cgRemove(s); said[s] = NULL; continue; } // bubar (juga karena hujan), sisanya jalan-jalan
        CgMinds(s); // ketua pengganti dipasangi otak geng lagi oleh game
        for (int i = 0; i < 8; i++) {
            char* ped = CgMember(s, i);
            char* task = ped ? g_cgActive(*(char**)(ped + 0x538) + 8) : NULL;
            if (!task || task == said[s] || ((int (*)(void*))(*(void***)task)[5])(task) != 416) continue; // TASK_SIMPLE_CHAT
            said[s] = task;
            g_gaSay(ped, 45, 0, 0.7f, 0, 0, 0); // CONTEXT_GLOBAL_CHAT
        }
    }
}

// --- CR1
static char* (*g_crDead)(const StVec*, char*);
static bool (*g_crWar)(void);
static void* (*g_crNew)(size_t);
static void (*g_crSeq)(void*);
static void (*g_crStep)(void*, void*);
static void (*g_crLeave)(void*, char*, int, int, bool, bool);
static void (*g_crGo)(void*, int, const StVec*, float, float, bool, bool);
static void (*g_crFace)(void*, const StVec*, float, float);
static void (*g_crStand)(void*, int, bool, bool, float);
static void (*g_crEnter)(void*, char*);
static void (*g_crDrive)(void*, char*, int, float);
static void (*g_crOrder)(void*, int, void*, bool);
static void (*g_crOrderEnd)(void*);
static int (*o_CrFree)(void*);
static struct { char *ped, *car, *driver; uint32_t from; bool spoke; } g_cr;

static bool CrPedExists(const char* ped) {
    const char* pool = (const char*)*g_mgPool;
    if (!pool || !ped) return false;
    const char* first = *(char* const*)pool;
    const int8_t* flags = *(int8_t* const*)(pool + 8);
    if (ped < first) return false;
    const size_t at = (size_t)(ped - first) / 0x9C8;
    return at < (size_t)*(const int*)(pool + 16) && first + at * 0x9C8 == ped && flags[at] >= 0;
}
static bool CrLies(void) { // korbannya masih tergeletak
    return g_cr.ped && CrPedExists(g_cr.ped) && (*(uint64_t*)(g_cr.ped + 0x584) & 1ull << 54) && (*(int*)(g_cr.ped + 0x54C) | 1) == 55; // PED_DIE atau PED_DEAD
}
static int h_CrFree(void* mgr) { // ambulans baru dikirim kalau ada dua korban; kecelakaan ini cukup satu
    const int n = o_CrFree(mgr);
    return n == 1 && CrLies() ? 2 : n;
}
static bool CrCarFits(char* car, const char* player, const float* see) {
    const int status = ApStatus(car);
    if ((status != kApRails && status != kApPhysics) || *(int*)(car + 0x738) != 0 || (uint8_t)car[0x610] != 1 || (car[0x568] & 1)) return false;
    char* driver = *(char**)(car + 0x5A0);
    if (!driver || (uint8_t)driver[0x548] != 1) return false;
    const int type = *(int*)(driver + 0x720);
    if (type != 4 && type != 5) return false; // hanya warga, bukan polisi, geng, atau petugas
    for (int i = 0; i < 8; i++) if (*(char**)(car + 0x5A8 + i * 8)) return false; // penumpangnya akan ditinggal
    const float *m = LzMat(car), *p = LzMat(player);
    if (!m || !p || m[10] < 0.97f) return false; // jalannya landai
    const float x = m[12] - p[12], y = m[13] - p[13], d = sqrtf(x * x + y * y);
    if (d < 60 || d > 135 || fabsf(m[14] - p[14]) > 12) return false;
    if ((x * see[0] + y * see[1]) / d < 0.6f) return false; // di arah yang sedang dituju CJ
    const StVec c = {m[12], m[13], m[14]};
    return d > 100 || !((bool (*)(void*, const StVec*, float))g_grSphere)(g_lzCam, &c, 6);
}
static bool CrMake(char* car, uint32_t now) {
    const float *m = LzMat(car), *box = g_apCol(car);
    if (!box) return false;
    const float front = box[4] + 1.6f, side = (float)(rand() % 100 - 50) / 100;
    const StVec at = {m[12] + m[4] * front + m[0] * side, m[13] + m[5] * front + m[1] * side, m[14]};
    char* driver = *(char**)(car + 0x5A0);
    char* ped = g_crDead(&at, car);
    if (!ped) return false;
    if (ApStatus(car) == kApRails) g_apReal(car);
    memset(car + 0x68, 0, 24); // kecepatan dan putaran
    car[0x4EA] = 0; car[0x500] = 0; // sama dengan yang dilakukan game saat sopir akan turun: tanpa tujuan, kecepatan 0
    *(uint32_t*)(car + 0x658) = now + 150000; // jangan dihapus lebih awal hanya karena tidak terlihat
    *(float*)(driver + 0x978) = 0.3f; // jarak hapusnya diperpanjang, seperti penjahat yang dikejar polisi
    // sopirnya turun, berdiri di samping korban, lalu pergi. Semuanya tugas asli game.
    void* seq = g_crNew(0x70);
    void *leave = g_crNew(0x50), *go = g_crNew(0x38), *face = g_crNew(0x38), *stand = g_crNew(0x28), *enter = g_crNew(0x70), *drive = g_crNew(0x38);
    if (seq && leave && go && face && stand && enter && drive) {
        const StVec by = {at.x - m[0] * 1.4f, at.y - m[1] * 1.4f, at.z};
        g_crSeq(seq);
        g_crLeave(leave, car, 0, 600, true, false);
        g_crGo(go, 4, &by, 0.5f, 2, false, false); // 4 = berjalan
        g_crFace(face, &at, 0.5f, 0.2f);
        g_crStand(stand, 70000 + rand() % 30000, false, false, 8);
        g_crEnter(enter, car);
        g_crDrive(drive, car, 0, 10);
        void* steps[6] = {leave, go, face, stand, enter, drive};
        for (int i = 0; i < 6; i++) g_crStep(seq, steps[i]);
        uint64_t order[8] = {0};
        g_crOrder(order, 3, seq, false); // tugas utama, sama dengan perintah skrip
        g_gaAdd(*(char**)(driver + 0x538) + 0xC8, (GaEvent*)order, false);
        g_crOrderEnd(order);
    }
    g_cr.ped = ped; g_cr.car = car; g_cr.driver = driver; g_cr.from = now; g_cr.spoke = false;
    const float* p = LzMat(g_lzPed(-1));
    LOGI("CR1 kecelakaan di %.0f %.0f, %.0f m dari CJ", (double)at.x, (double)at.y, (double)sqrtf((at.x - p[12]) * (at.x - p[12]) + (at.y - p[13]) * (at.y - p[13])));
    return true;
}
static void CrEnd(void) {
    if (CrPedExists(g_cr.driver) && *(float*)(g_cr.driver + 0x978) == 0.3f) *(float*)(g_cr.driver + 0x978) = 1;
    memset(&g_cr, 0, sizeof g_cr);
}
static void CrWatch(uint32_t now) {
    if (now < g_cr.from || !CrPedExists(g_cr.ped) || !(*(uint64_t*)(g_cr.ped + 0x584) & 1ull << 54)) { CrEnd(); return; }
    const bool here = *(char**)(g_cr.ped + 0x710) == g_cr.car && ApExists(g_cr.car); // game mengosongkannya kalau mobilnya dihapus
    if (now - g_cr.from > 5000 && !CrLies()) { // sudah ditolong medis: jadi warga biasa lagi
        *(uint64_t*)(g_cr.ped + 0x584) &= ~(1ull << 54);
        LOGI("CR1 korban sudah ditolong");
        CrEnd();
        return;
    }
    if (!CrLies()) return;
    if (here && now - g_cr.from < 150000) *(uint32_t*)(g_cr.ped + 0x92C) = now; // mayat biasa hilang sesudah 30 detik
    if (!g_cr.spoke && now - g_cr.from > 9000 && CrPedExists(g_cr.driver) && !(g_cr.driver[0x585] & 1)) {
        const float *a = LzMat(g_cr.driver), *b = LzMat(g_lzPed(-1));
        if (a && b && (a[12] - b[12]) * (a[12] - b[12]) + (a[13] - b[13]) * (a[13] - b[13]) < 25 * 25) {
            g_cr.spoke = true;
            g_gaSay(g_cr.driver, 67, 0, 1, 0, 0, 0); // CONTEXT_GLOBAL_CRASH_CAR
        }
    }
}
static void CrFrame(uint32_t now) {
    static uint32_t next;
    if (g_cr.ped) { CrWatch(now); return; }
    if (!next || next > now + 900000) next = now + 90000 + (uint32_t)(rand() % 60000); // baru mulai atau memuat simpanan
    if (now < next) return;
    char* player = g_lzPed(-1);
    if (!player || *g_qkArea || g_IsOnMission() || g_crWar() || g_cgRiot() || *(int*)((char*)g_cgWanted(-1) + 0x2C) > 0) return;
    char* mine = g_sbVehicle(-1, false);
    const float *cam = LzMat(g_lzCam), *body = LzMat(mine ? mine : player);
    if (!cam || !body) return;
    const float* from = mine ? body : cam;
    const float len = sqrtf(from[4] * from[4] + from[5] * from[5]);
    if (len < 0.1f) return;
    const float see[2] = {from[4] / len, from[5] / len};
    const char* pool = (const char*)*g_apPool;
    if (!pool) return;
    char* first = *(char* const*)pool;
    const int8_t* flags = *(int8_t* const*)(pool + 8);
    const int n = *(const int*)(pool + 16), start = n > 0 ? rand() % n : 0;
    for (int k = 0; k < n; k++) {
        const int i = (start + k) % n;
        if (flags[i] < 0 || !CrCarFits(first + (size_t)i * 0xC68, player, see)) continue;
        if (CrMake(first + (size_t)i * 0xC68, now)) next = now + 360000 + (uint32_t)(rand() % 300000); // 6 sampai 11 menit
        return; // tempatnya tidak muat: dicoba lagi setengah detik kemudian
    }
}

// --- PI1 (batch 70, v1.79) polisi jalan kaki memeriksa identitas warga. CTaskComplexPresentIDToCop (warga menghadap polisi, memohon,
// lalu angkat tangan 3 detik) utuh tapi tidak ada yang memberikannya. Di patroli polisi (CTaskComplexWanderCop) masih tertinggal
// jaraknya (ms_fHasslePedRange, 10 m) dan jedanya (ms_iHasslePedFreeTime, 30 detik). Yang ditulis di sini: memilih orangnya dan
// membawa polisinya mendekat, semuanya dengan tugas asli game.
static void (*g_piShow)(void*, char*);
static void (*g_piFace)(void*, char*, float, float);
static void (*g_piAnim)(void*, int, int, float, float, int, int, const char*, bool);
static void (*g_piClear)(char*, bool, bool);
static char* (*g_piTask)(void*);
static void* g_piSee;
static uintptr_t g_piWander, g_piSeq, g_piChat;
static struct { char *cop, *ped; uint32_t from; int step; } g_pi;

static char* PiBrain(const char* ped) { return *(char* const*)(ped + 0x538); }
static bool PiOrder(char* ped, void** steps, int n) { // perintah seperti dari skrip: sesudah selesai, orangnya kembali ke kegiatan semula
    void* seq = g_crNew(0x70);
    bool ok = seq != NULL;
    for (int i = 0; i < n; i++) ok = ok && steps[i];
    if (!ok) { LOGW("tempat tugas penuh, warga ini dilewati"); return false; }
    g_crSeq(seq);
    for (int i = 0; i < n; i++) g_crStep(seq, steps[i]);
    uint64_t order[8] = {0};
    g_crOrder(order, 3, seq, false);
    g_gaAdd(PiBrain(ped) + 0xC8, (GaEvent*)order, false);
    g_crOrderEnd(order);
    return true;
}
static void* PiFaceTo(char* other) { void* t = g_crNew(0x38); if (t) g_piFace(t, other, 0.5f, 0.2f); return t; }
static void* PiStand(int ms) { void* t = g_crNew(0x28); if (t) g_crStand(t, ms, false, false, 8); return t; }
static void* PiTalk(int ms) { // CTaskSimpleChat, susunannya sama dengan yang dibuat game untuk kelompok mengobrol
    void* t = g_crNew(0x40);
    if (t) { g_piAnim(t, 0, 12, 4, -4, ms, 416, "Chat", false); *(uintptr_t*)t = g_piChat; }
    return t;
}
static bool PiFree(const char* ped) { // warga atau polisi biasa yang sedang jalan kaki dan tidak di aspal
    const uint8_t ground = (uint8_t)ped[0xEA];
    return (uint8_t)ped[0x548] == 1 && !(ped[0x585] & 1) && PiBrain(ped) && *(const float*)(ped + 0x6AC) > 0 && !(ground >= 1 && ground <= 3);
}
static bool PiBusy(const char* ped) { // masih menjalankan perintah kita
    char* const* slots = (char* const*)(PiBrain(ped) + 8);
    return slots[3] && *(uintptr_t*)slots[3] == g_piSeq;
}
static bool PiScared(const char* ped) { char* const* slots = (char* const*)(PiBrain(ped) + 8); return slots[1] || slots[2]; } // sedang menanggapi hal lain
static float PiGap(const char* a, const char* b) {
    const float *p = LzMat(a), *q = LzMat(b);
    return p && q ? sqrtf((p[12] - q[12]) * (p[12] - q[12]) + (p[13] - q[13]) * (p[13] - q[13])) : 1e9f;
}
static void PiWatch(uint32_t now, bool hunted) {
    char *cop = g_pi.cop, *ped = g_pi.ped;
    const uint32_t age = now - g_pi.from;
    const bool both = CrPedExists(cop) && CrPedExists(ped);
    if (hunted || !both) { // CJ jadi buronan: polisinya harus bebas mengejar
        if (CrPedExists(cop) && PiBusy(cop) && !PiScared(cop)) g_piClear(PiBrain(cop), true, false);
        if (CrPedExists(ped) && PiBusy(ped) && !PiScared(ped)) g_piClear(PiBrain(ped), true, false);
        memset(&g_pi, 0, sizeof g_pi);
        return;
    }
    if (age > 600 && !PiBusy(cop) && !PiBusy(ped)) { memset(&g_pi, 0, sizeof g_pi); return; } // selesai
    if (age > 20000) { memset(&g_pi, 0, sizeof g_pi); return; }
    if (g_pi.step || age < 600 || PiScared(cop) || PiScared(ped) || !PiBusy(cop) || !PiBusy(ped) || PiGap(cop, ped) > 2.2f) return;
    g_pi.step = 1; // polisinya sudah di depan orangnya
    g_pi.from = now;
    void* show = g_crNew(0x20);
    if (show) g_piShow(show, cop);
    void* a[2] = {show, PiStand(2500)};
    void* b[3] = {PiFaceTo(ped), PiTalk(4500), PiStand(1000)};
    PiOrder(ped, a, 2);
    PiOrder(cop, b, 3);
    g_gaSay(cop, 45, 500, 1, 0, 0, 0); // CONTEXT_GLOBAL_CHAT; suara polisi punya kalimatnya
}
static void PiFrame(uint32_t now) {
    static uint32_t again[256];
    static char* last;
    char* player = g_lzPed(-1);
    const bool hunted = *(int*)((char*)g_cgWanted(-1) + 0x2C) > 0;
    if (g_pi.cop) { PiWatch(now, hunted); return; }
    if (hunted || *g_qkArea || g_cgRiot() || g_crWar()) return;
    const char* pool = (const char*)*g_mgPool;
    if (!pool) return;
    char* first = *(char* const*)pool;
    const int8_t* flags = *(int8_t* const*)(pool + 8);
    int n = *(const int*)(pool + 16);
    if (n > 256) n = 256;
    for (int i = 0; i < n; i++) {
        char* cop = first + (size_t)i * 0x9C8;
        if (flags[i] < 0 || *(int*)(cop + 0x720) != 6 || !PiFree(cop)) continue; // PEDTYPE_COP
        char* does = g_piTask(PiBrain(cop) + 8);
        if (!does || *(uintptr_t*)does != g_piWander || PiGap(cop, player) > 60) continue;
        if (again[i] > now + 120000 || !again[i]) again[i] = now + 4000 + (uint32_t)(rand() % 12000); // polisi baru
        if (now < again[i]) continue;
        const float* c = LzMat(cop);
        if (!c) continue;
        for (int k = 0; k < n; k++) {
            char* ped = first + (size_t)k * 0x9C8;
            if (flags[k] < 0 || k == i || ped == last || !PiFree(ped)) continue;
            const int type = *(int*)(ped + 0x720);
            if (type != 4 && type != 5) continue;
            char* walk = g_piTask(PiBrain(ped) + 8);
            if (!walk || ((int (*)(void*))(*(void***)walk)[5])(walk) != ((int (*)(void*))(*(void***)does)[5])(does)) continue; // sama-sama jalan-jalan
            const float* p = LzMat(ped);
            const float gap = PiGap(cop, ped);
            if (!p || gap > 10 || gap < 2.5f || fabsf(p[14] - c[14]) > 1.5f) continue;
            const float x = p[12] - c[12], y = p[13] - c[13];
            if (x * c[4] + y * c[5] <= 0) continue; // di depan polisinya
            if (!((GLOS_t)g_piSee)(c + 12, p + 12, true, false, false, true, false, false, false)) continue;
            const StVec near = {p[12] - x / gap * 1.3f, p[13] - y / gap * 1.3f, p[14]};
            void* go = g_crNew(0x38);
            if (go) g_crGo(go, 4, &near, 0.5f, 2, false, false); // 4 = berjalan
            void* a[2] = {PiFaceTo(cop), PiStand(14000)};
            void* b[3] = {go, PiFaceTo(ped), PiStand(4000)};
            again[i] = now + 45000 + (uint32_t)(rand() % 45000);
            last = ped;
            if (!PiOrder(ped, a, 2) || !PiOrder(cop, b, 3)) return;
            g_pi.cop = cop; g_pi.ped = ped; g_pi.from = now; g_pi.step = 0;
            LOGI("PI1 polisi memeriksa warga di %.0f %.0f, %.0f m dari CJ", (double)p[12], (double)p[13], (double)PiGap(ped, player));
            return;
        }
    }
}

// --- TD1 (v0.30, v0.32)
static void (*g_tdWait)(void*);
static bool (*g_tdStreet)(void*, float, float, float, float, float, float, StVec*, uint32_t*, uint32_t*, float*, bool, void*);
static void* g_tdPaths;
static void (*g_tdPut)(void*, StVec, uint8_t);
static bool (*g_tdClear)(const StVec*, float, int, void*, uint8_t, uint8_t, uint8_t);
static char* (*g_tdAdd)(int, uint32_t, const StVec*, bool);
static bool TdLine(const float* a, const float* b, bool things, float* at, float* normal, int* surface) {
    float hit[16] = {0}; // CColPoint: letak, arah permukaan di 0x10, jenis permukaan di 0x23
    void* who = NULL;
    if (!g_lzLos((const V3S*)a, (const V3S*)b, hit, &who, true, false, false, things, false, false, false, false)) return false;
    memcpy(at, hit, 12);
    if (normal) memcpy(normal, hit + 4, 12);
    if (surface) *surface = ((const uint8_t*)hit)[0x23];
    return true;
}
static bool TdFree(const float* a, const float* b) { return ((GLOS_t)g_piSee)(a, b, true, true, false, true, true, false, false); }
static int TdMax(void) { const char* pool = (const char*)*g_mgPool; return pool ? *(const int*)(pool + 16) : 0; }
static bool TdAt(void* ped, float* feet) {
    const float* m = LzMat(ped);
    if (!m) return false;
    feet[0] = m[12]; feet[1] = m[13]; feet[2] = m[14] - 1;
    return true;
}
static bool TdLives(void* ped) { return CrPedExists(ped) && *(const float*)((char*)ped + 0x6AC) > 0; }
static bool TdBusy(void* ped) { return PiBusy(ped); }
static bool TdScared(void* ped) { return PiScared(ped); }
static void* TdPed(int i) { // warga biasa yang sedang jalan-jalan
    const char* pool = (const char*)*g_mgPool;
    char* ped = *(char* const*)pool + (size_t)i * 0x9C8;
    if ((*(int8_t* const*)(pool + 8))[i] < 0) return NULL;
    const int type = *(int*)(ped + 0x720);
    if ((type != 4 && type != 5) || !PiFree(ped)) return NULL;
    char* does = g_piTask(PiBrain(ped) + 8);
    return does && ((int (*)(void*))(*(void***)does)[5])(does) == 912 ? ped : NULL; // TASK_COMPLEX_WANDER
}
static int TdBorn(int i) { const char* pool = (const char*)*g_mgPool; return (*(const uint8_t* const*)(pool + 8))[i]; } // berganti tiap slot dipakai orang baru
static bool TdWalk(const float* eye, float* feet) { // sembarang titik trotoar, dari pencari tempat muncul warga milik game
    StVec at;
    uint32_t a, b;
    float part;
    if (!g_tdStreet(g_tdPaths, eye[0], eye[1], 0, 60, 0, 60, &at, &a, &b, &part, false, NULL)) return false;
    memcpy(feet, &at, 12);
    return true;
}
static bool TdSeen(const float* at) { const StVec c = {at[0], at[1], at[2] + 1}; return ((bool (*)(void*, const StVec*, float))g_grSphere)(g_lzCam, &c, 2); }
static void TdMove(void* ped, const float* at) { const StVec c = {at[0], at[1], at[2] + 1}; g_tdPut(ped, c, 0); }
static void TdKeep(void* ped, bool on) { if (CrPedExists(ped)) *(float*)((char*)ped + 0x978) = on ? 0.6f : 1; } // tidak cepat dihapus begitu CJ menoleh
static void* TdNew(const float* at) { // warga biasa dari model yang sedang dimuat
    static int last = -1;
    const StVec c = {at[0], at[1], at[2] + 1};
    if (*g_trPeds >= 32 || !g_tdClear(&c, -1, -1, NULL, 1, 1, 1)) return NULL;
    const int m = g_cgModel(false, false, -1, last, -1, false, false, false, NULL);
    const char* info = m > 0 ? (const char*)g_cgModels[m] : NULL;
    const int type = info && *(void* const*)(info + 0x40) ? *(const int*)(info + 0x54) : 0;
    if (type != 4 && type != 5 && type != 20 && type != 22) return NULL; // malam hari di beberapa daerah, pilihan game cuma penjahat (20) atau PSK (22)
    last = m;
    return g_tdAdd(type, (uint32_t)m, &c, true);
}
static bool TdSend(void* ped, const float* at, const float* face, bool there) {
    const StVec to = {at[0], at[1], at[2] + 1}, look = {at[0] + face[0] * 5, at[1] + face[1] * 5, at[2] + 1};
    void *go = there ? NULL : g_crNew(0x38), *turn = g_crNew(0x38), *wait = g_crNew(0x18);
    if (go) g_crGo(go, 6, &to, 0.3f, 1.5f, false, false); // 6 = berlari
    if (turn) g_crFace(turn, &look, 0.5f, 0.2f);
    if (wait) g_tdWait(wait);
    void* steps[3] = {go, turn, wait};
    return PiOrder(ped, steps + there, 3 - there);
}
static void TdStop(void* ped) { g_piClear(PiBrain(ped), true, false); }
static int TdRnd(int n) { return rand() % n; }
static int s_tdSent, s_tdPut;
static int TdSpots(void);
static int TdCount(void);
static void TdSay(const float* at, float n) {
    if (!at && n > 0) LOGI("TD1 hujan sudah 20 detik: %d orang berteduh, %d orang jalan, %d tempat teduh di sekitar CJ, %d warga di peta", TdCount(), (int)n - 1, TdSpots(), *g_trPeds);
    else if (!at) LOGI("TD1 hujan reda: %d warga berteduh, %d di antaranya di luar pandangan, %d tempat di sekitar CJ", s_tdSent, s_tdPut, TdSpots());
    else if (n > 0) LOGI("TD1 warga lari berteduh ke %.0f %.0f, jaraknya %.0f m", (double)at[0], (double)at[1], (double)n);
    else LOGI("TD1 warga berteduh di %.0f %.0f", (double)at[0], (double)at[1]);
}
#include "shelter_core.inc"

// --- MP1 (v0.34)
enum { kMpModel = 330, kMpSlot = 4 }; // cellphone, TASK_SECONDARY_PARTIAL_ANIM
static void (*g_phoneNew)(void*, int), (*g_phoneStop)(void*, void*), (*g_phoneSet)(char*, void*, int), (*g_phoneLoad)(int, int), (*g_phoneStand)(void*, int, bool, bool, float);
static bool MpMinor(int task);
static int MpMax(void) { return TdMax(); }
static int MpBorn(int i) { return TdBorn(i); }
static bool MpAt(void* ped, float* at) { return TdAt(ped, at); }
static bool MpExists(void* ped) { return CrPedExists(ped); }
static bool MpAlive(void* ped) { return TdLives(ped); }
static bool MpSeen(const float* at) { return TdSeen(at); }
static int MpRnd(int n) { return rand() % n; }
static char* MpMind(void* ped) { return PiBrain(ped) + 8; } // CTaskManager: 5 tugas utama, lalu 6 tugas kedua
static void* MpOwn(void* ped) { return *(void**)(MpMind(ped) + 0x28 + kMpSlot * 8); }
static void* MpPed(int i) { // sedang jalan-jalan atau sudah berteduh, tangannya kosong
    char* ped = TdPed(i);
    const char* pool = (const char*)*g_mgPool;
    for (int k = 0; k < TD_MAX && !ped; k++) // slot yang kosong tidak pernah cocok karena TdLives
        if (s_tdSeat[k].ped == *(char* const*)pool + (size_t)i * 0x9C8 && s_tdSeat[k].come && TdLives(s_tdSeat[k].ped)) ped = s_tdSeat[k].ped;
    // 0x8D0 = senjata yang sedang disimpan tugas lain (55 = tidak ada), 0x650 = benda di tangan
    return ped && !MpOwn(ped) && *(int*)(ped + 0x8D0) == 55 && !*(void**)(ped + 0x650) ? ped : NULL;
}
static bool MpScared(void* ped) {
    for (int i = 0; i < 3; i++) {
        void* does = *(void**)(MpMind(ped) + i * 8);
        if (does && !MpMinor(((int (*)(void*))(*(void***)does)[5])(does))) return true;
    }
    return false;
}
static bool MpReady(void) {
    const char* info = (const char*)g_cgModels[kMpModel];
    if (info && *(void* const*)(info + 0x40)) return true;
    g_phoneLoad(kMpModel, 2); // 2 = tetap di memori, modelnya kecil
    return false;
}
static void* MpStart(void* ped, int stand) {
    if (stand) {
        void* step = g_crNew(0x28);
        if (step) g_phoneStand(step, stand, false, false, 8);
        if (!PiOrder(ped, &step, 1)) return NULL;
    }
    void* task = g_crNew(0x30);
    if (!task) return NULL;
    g_phoneNew(task, -1); // -1 = sampai dihentikan
    g_phoneSet(MpMind(ped), task, kMpSlot);
    return MpOwn(ped);
}
static bool MpOn(void* ped, void* task) { return MpOwn(ped) == task; }
static void MpStop(void* ped, void* task) { g_phoneStop(task, ped); } // HP-nya disimpan dulu
static void MpDrop(void* ped, void* task) { // sekarang juga
    ((bool (*)(void*, void*, int, void*))(*(void***)task)[7])(task, ped, 2, NULL);
    g_phoneSet(MpMind(ped), NULL, kMpSlot);
}
static void MpSay(void* ped, int part) { // 0 buka, 1 obrolan, 2 tutup
    static const uint8_t kSay[] = { // CONTEXT_GLOBAL_PCONV_*, obrolan antar warga
        161, 162, 163, 169, 170, 171};
    g_gaSay(ped, part == 0 ? 165 + rand() % 2 : part == 2 ? 167 + rand() % 2 : kSay[rand() % (int)sizeof kSay], 0, 1, 0, 0, 0);
}
static void MpNote(void* ped, bool stand) {
    float at[3] = {0, 0, 0};
    TdAt(ped, at);
    LOGI("MP1 warga menelepon di %.0f %.0f, %s", (double)at[0], (double)at[1], stand ? "sambil berdiri" : "sambil jalan");
}
#include "phone_core.inc"

// --- BK1 (v0.35)
// C2dEffect 0x40 byte: letak, jenis di 0x0C (3 = titik pakai warga), arah antrean 0x10, arah menghadap 0x1C, arah datang 0x28,
// jenis titik 0x34, minat 0x35, tanda 0x37, nama skrip 0x38
static void (*g_bkNear)(const StVec*, float, bool, short*, short, char**, bool, bool, bool, bool, bool);
static char* (*g_bkGet)(void*, int);
static void (*g_bkAdd)(void*, char*);
static void* (*g_bkMind)(void);
static void* (*g_bkUser)(void*, const char*, const char*);
static bool (*g_bkPlace)(int, char*, StVec, char*, int);
static void* (*g_bkTask)(void*, int);
static const uint8_t* g_bkHour;
static bool (*o_BkNear)(char*, const void*, int, void*);
static void *(*o_BkStoreA)(void), *(*o_BkStoreB)(void), *(*o_BkStoreC)(void);
static bool g_stSpot;
enum { BK_STORE = 4096 };
// Tempat asli game cuma 100 dan 97 sudah terpakai. Yang baru dipakai sejak sebelum data petanya dibaca.
static struct { int used, pad; char item[BK_STORE][0x40]; } s_bkStore __attribute__((aligned(16)));
static void* h_BkStore(void) { return &s_bkStore; }
static bool BkTasked(void* ped) { return CrPedExists(ped) && PiBrain(ped) && g_bkTask(PiBrain(ped), 233); } // TASK_COMPLEX_USE_EFFECT
static void* BkSlot(int i) { const char* pool = (const char*)*g_mgPool; return (*(int8_t* const*)(pool + 8))[i] < 0 ? NULL : *(char* const*)pool + (size_t)i * 0x9C8; }
static int BkUsing(void) { int n = 0; for (int i = TdMax() - 1; i >= 0; i--) { void* ped = BkSlot(i); n += ped && BkTasked(ped); } return n; }
static int BkCrowd(void) { return *g_trPeds; }
static void BkPutOne(const float* eye, bool seats);
static void BkLeave(void);
static void BkSay(int type, const float* at) {
    static int n;
    if (n++ < 3) LOGI("BK1 warga %s di %.0f %.0f", type == 1 ? "duduk di bangku" : "menunggu di halte", (double)at[0], (double)at[1]);
}
#include "spots_core.inc"
static void BkSpot(const char* it, const char* fx, float* at) {
    const float *m = LzMat(it), *p = (const float*)fx;
    if (m) for (int i = 0; i < 3; i++) at[i] = m[i] * p[0] + m[4 + i] * p[1] + m[8 + i] * p[2] + m[12 + i];
    else { // benda yang tidak miring cuma menyimpan letak dan arahnya
        const float *o = (const float*)(it + 8), c = cosf(o[3]), s = sinf(o[3]);
        at[0] = o[0] + c * p[0] - s * p[1]; at[1] = o[1] + s * p[0] + c * p[1]; at[2] = o[2] + p[2];
    }
}
static void BkPoints(void) { // data model dibaca ulang kalau game dimulai dari awal lagi, jadi diperiksa terus
    static bool said;
    for (int i = 0; i < BK_POINTS; i++) {
        char* info = (char*)g_cgModels[kBkPoint[i].model];
        if (!info || *(int16_t*)(info + 0x28) >= 0 || info[0x27]) continue; // sudah punya titik
        for (int k = i; k < BK_POINTS && kBkPoint[k].model == kBkPoint[i].model; k++) {
            if (s_bkStore.used >= BK_STORE) return;
            const BkPoint* b = &kBkPoint[k];
            char* e = s_bkStore.item[s_bkStore.used++];
            float* f = (float*)e;
            const float way = b->type == BK_LOOK ? -1 : 1; // bangku dan halte didatangi dari depannya
            memset(e, 0, 0x40);
            memcpy(e, b->at, 12);
            e[0x0C] = 3; e[0x34] = (char)b->type; e[0x35] = (char)b->wish;
            f[4] = b->line[0]; f[5] = b->line[1]; f[7] = b->face[0]; f[8] = b->face[1]; f[10] = way * b->face[0]; f[11] = way * b->face[1];
            memcpy(e + 0x38, "none", 5);
            g_bkAdd(info, e);
        }
        if (!said) { said = true; LOGI("BK1 titik halte dan bangku ditambahkan (tempatnya 100 -> %d, bawaan game %d)", BK_STORE, s_bkStore.used - 4); }
    }
}
static void BkPutOne(const float* eye, bool seats) {
    static char* things[512];
    short n = 0;
    const StVec c = {eye[0], eye[1], eye[2]};
    g_bkNear(&c, 62, true, &n, 512, things, true, false, false, true, false);
    char *best = NULL, *who = NULL;
    float at[3];
    int pick = 0;
    for (int i = 0; i < n; i++) {
        char* it = things[i];
        char* info = (char*)g_cgModels[*(int16_t*)(it + 0x32)];
        if (!info || !*(void**)(it + 0x20) || (it[0x4B] != 0 && it[0x4B] != 13)) continue;
        for (int k = 0; k < (uint8_t)info[0x27]; k++) {
            char* e = g_bkGet(info, k);
            if (!e || e[0x0C] != 3 || (e[0x37] & 1) || (e[0x34] != BK_STOP && !(seats && e[0x34] == BK_SEAT))) continue;
            float f[3];
            BkSpot(it, e, f);
            const float foot[3] = {f[0], f[1], f[2] - 1};
            if (fabsf(f[2] - eye[2]) > 25 || !BkFar(sqrtf(TdGap2(f, eye)), TdSeen(foot)) || g_bkUser(g_bkMind(), e, it) || (e[0x34] == BK_STOP && !BkGround(f))) continue;
            if (TdRnd(++pick) == 0) { best = e; who = it; memcpy(at, f, sizeof at); }
        }
    }
    if (!best) return;
    const int m = g_cgModel(false, false, -1, -1, -1, true, true, true, best + 0x38);
    const char* info = m > 7 ? (const char*)g_cgModels[m] : NULL; // 7 = MALE01, tanda tidak ada pilihan
    if (!info || !*(void* const*)(info + 0x40)) return;
    const StVec p = {at[0], at[1], at[2]};
    if (!g_bkPlace(m, best, p, who, -1)) return;
    void* ped = g_bkUser(g_bkMind(), best, who);
    if (ped) TdKeep(ped, true);
    BkSay(best[0x34], at);
}
static void BkLeave(void) {
    const int max = TdMax(), first = max > 0 ? TdRnd(max) : 0; // diacak: yang duduk perlu beberapa detik untuk berdiri
    for (int k = 0; k < max; k++) {
        void* ped = BkSlot((first + k) % max);
        float f[3];
        // memakai titik ada di urutan "menanggapi kejadian" [2], jadi PiScared tidak berlaku. [1] = sedang diganggu hal lain
        if (!ped || !BkTasked(ped) || *(void**)(PiBrain(ped) + 16) || !TdAt(ped, f) || TdDry(f[0], f[1], f[2])) continue;
        TdStop(ped);
        TdKeep(ped, false);
        return;
    }
}
static bool h_BkNear(char* e, const void* m, int slot, void* ped) { // CPedAttractorManager::IsApproachable, hanya untuk yang sedang jalan
    const int type = e[0x34];
    char c[0x40] __attribute__((aligned(8)));
    if (type == BK_SEAT) { // di bangku bawaan, arah datangnya menunjuk ke balik sandaran
        const float* f = (const float*)e;
        if (f[7] * f[10] + f[8] * f[11] < 0) { memcpy(c, e, 0x40); memcpy(c + 0x28, e + 0x1C, 12); e = c; }
    }
    if (!o_BkNear(e, m, slot, ped)) return false;
    if (type == BK_STOP) {
        const float *k = (const float*)m, *p = (const float*)e;
        float at[3];
        for (int i = 0; i < 3; i++) at[i] = k[i] * p[0] + k[4 + i] * p[1] + k[8 + i] * p[2] + k[12 + i];
        if (!BkGround(at)) return false;
    }
    return type == 4 || BkAllow(*g_qkMs, type); // 4 = tempat berteduh bawaan
}

static bool g_stChat, g_stCrash, g_stId, g_stDry, g_stPhone;
static void StFrame(void) {
    static uint32_t next;
    const uint32_t now = *g_qkMs;
    if (g_stDry && !*g_sbCut && !*g_phUser && !*g_phCode) { // sedikit tiap frame, supaya tidak pernah terasa
        const float* me = g_lzPed(-1) ? LzMat(g_lzPed(-1)) : NULL;
        if (me) TdFrame(now, *g_gnRain >= 0.2f && !*g_qkArea && !g_cgRiot(), me + 12);
        if (me && g_stPhone && !*g_qkArea) MpFrame(now, me + 12);
        if (me && g_stSpot && !*g_qkArea && !g_cgRiot()) { BkPoints(); BkFrame(now, *g_gnRain >= 0.2f, *g_bkHour, me + 12); }
    }
    if (now < next && next - now < 1000) return;
    next = now + 500;
    if (*g_sbCut || *g_phUser || *g_phCode || !g_lzPed(-1)) return;
    if (g_stChat) CgFrame();
    if (g_stCrash) CrFrame(now);
    if (g_stId) PiFrame(now);
}

static void InstallStreet(void* h) {
    g_cgPlace = (bool (*)(void*, int, int, const StVec*, int))Sym(h, "_ZNK15CPedGroupPlacer10PlaceGroupE8ePedTypeiRK7CVectori");
    g_cgModel = (int (*)(bool, bool, int, int, int, bool, bool, bool, char*))Sym(h, "_ZN11CPopulation24ChooseCivilianOccupationEbbiiibbbPc");
    g_cgKind = (void (*)(char*, int))Sym(h, "_ZN21CPedGroupIntelligence27SetDefaultTaskAllocatorTypeEi");
    g_cgOwnMind = (void (*)(char*))Sym(h, "_ZN16CPedIntelligence27RestorePedDecisionMakerTypeEv");
    g_cgRemove = (void (*)(int))Sym(h, "_ZN10CPedGroups11RemoveGroupEi");
    g_cgActive = (char* (*)(void*))Sym(h, "_ZNK12CTaskManager21GetSimplestActiveTaskEv");
    g_cgRiot = (bool (*)(void))Sym(h, "_ZN10CGameLogic17LaRiotsActiveHereEv");
    g_cgWanted = (void* (*)(int))Sym(h, "_Z16FindPlayerWantedi");
    g_cgUsed = (uint8_t*)Sym(h, "_ZN10CPedGroups15ms_activeGroupsE");
    g_cgGroups = (char*)Sym(h, "_ZN10CPedGroups9ms_groupsE");
    g_cgChat = (void**)Sym(h, "_ZN30CPedGroupDefaultTaskAllocators16ms_chatAllocatorE");
    g_cgModels = (void**)Sym(h, "_ZN10CModelInfo16ms_modelInfoPtrsE");
    const bool base = o_FpTimer && g_qkMs && g_qkArea && g_sbCut && g_phUser && g_phCode && g_lzPed && g_gaSay && g_cgRiot;
    if (base && g_cgPlace && g_cgModel && g_cgKind && g_cgOwnMind && g_cgRemove && g_cgActive && g_cgUsed && g_cgGroups && g_cgChat && g_cgModels && g_gnRain) {
        // pemanggil utamanya dipasang terakhir: kalau salah satu gagal, tidak ada yang berubah
        g_stChat = PatchBL("CG1 model kelompok mengobrol", 0x5B3584, 0x97F1AE43, (void*)h_CgGang, (void**)&o_CgGang) &&
                   PatchBL("CG1 jenis orangnya", 0x5B37C4, 0x97F1D75F, (void*)h_CgAdd, (void**)&o_CgAdd) &&
                   PatchBL("CG1 kelompok mengobrol di trotoar", 0x5CC3E8, 0x94000862, (void*)h_CgCouple, (void**)&o_CgCouple);
    } else { LOGW("LEWATI CG1 kelompok mengobrol"); g_skip += 3; }
    g_crDead = (char* (*)(const StVec*, char*))Sym(h, "_ZN11CPopulation22AddDeadPedInFrontOfCarERK7CVectorP8CVehicle");
    g_crWar = (bool (*)(void))Sym(h, "_ZN9CGangWars22GangWarFightingGoingOnEv");
    g_crNew = (void* (*)(size_t))Sym(h, "_ZN5CTasknwEm");
    g_crSeq = (void (*)(void*))Sym(h, "_ZN20CTaskComplexSequenceC1Ev");
    g_crStep = (void (*)(void*, void*))Sym(h, "_ZN20CTaskComplexSequence7AddTaskEP5CTask");
    g_crLeave = (void (*)(void*, char*, int, int, bool, bool))Sym(h, "_ZN20CTaskComplexLeaveCarC1EP8CVehicleiibb");
    *(void**)&g_crGo = Sym(h, "_ZN34CTaskComplexGoToPointAndStandStillC1EiRK7CVectorffbb");
    *(void**)&g_crFace = Sym(h, "_ZN35CTaskComplexTurnToFaceEntityOrCoordC1ERK7CVectorff");
    *(void**)&g_crStand = Sym(h, "_ZN21CTaskSimpleStandStillC1Eibbf");
    g_crEnter = (void (*)(void*, char*))Sym(h, "_ZN28CTaskComplexEnterCarAsDriverC1EP8CVehicle");
    *(void**)&g_crDrive = Sym(h, "_ZN26CTaskComplexCarDriveWanderC1EP8CVehicleif");
    g_crOrder = (void (*)(void*, int, void*, bool))Sym(h, "_ZN19CEventScriptCommandC1EiP5CTaskb");
    g_crOrderEnd = (void (*)(void*))Sym(h, "_ZN19CEventScriptCommandD1Ev");
    if (base && g_crDead && g_crWar && g_crNew && g_crSeq && g_crStep && g_crLeave && g_crGo && g_crFace && g_crStand && g_crEnter && g_crDrive &&
        g_crOrder && g_crOrderEnd && g_cgWanted && g_IsOnMission && g_sbVehicle && g_grSphere && g_lzCam && g_gaAdd && g_mgPool && g_apPool && g_apCol && g_apReal) {
        g_stCrash = PatchBL("CR1 ambulans untuk satu korban", 0x3ADB70, 0x97F9AE54, (void*)h_CrFree, (void**)&o_CrFree);
        if (g_stCrash) { g_ok++; LOGI("OK CR1 kecelakaan di jalan"); } else { LOGW("LEWATI CR1 kecelakaan di jalan"); g_skip++; }
    } else { LOGW("LEWATI CR1 kecelakaan di jalan"); g_skip += 2; }
    g_piShow = (void (*)(void*, char*))Sym(h, "_ZN26CTaskComplexPresentIDToCopC1EP4CPed");
    *(void**)&g_piFace = Sym(h, "_ZN35CTaskComplexTurnToFaceEntityOrCoordC1EP7CEntityff");
    *(void**)&g_piAnim = Sym(h, "_ZN23CTaskSimpleRunTimedAnimC1E12AssocGroupId11AnimationIdffiiPKcb");
    g_piClear = (void (*)(char*, bool, bool))Sym(h, "_ZN16CPedIntelligence10ClearTasksEbb");
    g_piTask = (char* (*)(void*))Sym(h, "_ZNK12CTaskManager13GetActiveTaskEv");
    g_piSee = Sym(h, "_ZN6CWorld21GetIsLineOfSightClearERK7CVectorS2_bbbbbbb");
    g_piWander = (uintptr_t)Sym(h, "_ZTV21CTaskComplexWanderCop");
    g_piSeq = (uintptr_t)Sym(h, "_ZTV20CTaskComplexSequence");
    g_piChat = (uintptr_t)Sym(h, "_ZTV15CTaskSimpleChat");
    g_stId = base && g_piShow && g_piFace && g_piAnim && g_piClear && g_piTask && g_piSee && g_piWander && g_piSeq && g_piChat && g_cgWanted && g_crWar &&
             g_crNew && g_crSeq && g_crStep && g_crGo && g_crStand && g_crOrder && g_crOrderEnd && g_gaAdd && g_mgPool;
    if (g_stId) {
        g_piWander += 16; g_piSeq += 16; g_piChat += 16; // isi tabelnya mulai sesudah dua kata pertama
        g_ok++; LOGI("OK PI1 polisi memeriksa warga");
    } else { LOGW("LEWATI PI1 polisi memeriksa warga"); g_skip++; }
    g_tdWait = (void (*)(void*))Sym(h, "_ZN29CTaskComplexWaitForDryWeatherC1Ev");
    *(void**)&g_tdStreet = Sym(h, "_ZN9CPathFind24GeneratePedCreationCoorsEffffffP7CVectorP12CNodeAddressS3_PfbP7CMatrix");
    g_tdPaths = Sym(h, "ThePaths");
    *(void**)&g_tdPut = Sym(h, "_ZN4CPed8TeleportE7CVectorh");
    *(void**)&g_tdClear = Sym(h, "_ZN13CPedPlacement21IsPositionClearForPedERK7CVectorfiPP7CEntityhhh");
    *(void**)&g_tdAdd = Sym(h, "_ZN11CPopulation6AddPedE8ePedTypejRK7CVectorb");
    g_stDry = g_stId && g_tdWait && g_lzLos && g_gnRain && g_crFace && g_tdStreet && g_tdPaths && g_tdPut && g_tdClear && g_tdAdd && g_cgModel &&
              g_cgModels && g_trPeds && g_grSphere && g_lzCam;
    if (g_stDry) { g_ok++; LOGI("OK TD1 warga berteduh saat hujan"); } else { LOGW("LEWATI TD1 warga berteduh saat hujan"); g_skip++; }
    *(void**)&g_phoneNew = Sym(h, "_ZN26CTaskComplexUseMobilePhoneC1Ei");
    *(void**)&g_phoneStop = Sym(h, "_ZN26CTaskComplexUseMobilePhone4StopEP4CPed");
    *(void**)&g_phoneSet = Sym(h, "_ZN12CTaskManager16SetTaskSecondaryEP5CTaski");
    *(void**)&g_phoneLoad = Sym(h, "_ZN10CStreaming12RequestModelEii");
    *(void**)&g_phoneStand = Sym(h, "_ZN21CTaskSimpleStandStillC1Eibbf");
    g_stPhone = g_stDry && g_phoneNew && g_phoneStop && g_phoneSet && g_phoneLoad && g_phoneStand && g_gaSay;
    if (g_stPhone) { g_ok++; LOGI("OK MP1 warga menelepon"); } else { LOGW("LEWATI MP1 warga menelepon"); g_skip++; }
    *(void**)&g_bkNear = Sym(h, "_ZN6CWorld18FindObjectsInRangeERK7CVectorfbPssPP7CEntitybbbbb");
    *(void**)&g_bkGet = Sym(h, "_ZN14CBaseModelInfo11Get2dEffectEi");
    *(void**)&g_bkAdd = Sym(h, "_ZN14CBaseModelInfo11Add2dEffectEP9C2dEffect");
    *(void**)&g_bkMind = Sym(h, "_Z22GetPedAttractorManagerv");
    *(void**)&g_bkUser = Sym(h, "_ZN20CPedAttractorManager17GetPedUsingEffectEPK9C2dEffectPK7CEntity");
    *(void**)&g_bkPlace = Sym(h, "_ZN11CPopulation17AddPedAtAttractorEiP9C2dEffect7CVectorP7CEntityi");
    *(void**)&g_bkTask = Sym(h, "_ZNK16CPedIntelligence14FindTaskByTypeEi");
    g_bkHour = (const uint8_t*)Sym(h, "_ZN6CClock18ms_nGameClockHoursE");
    if (g_stDry && g_bkNear && g_bkGet && g_bkAdd && g_bkMind && g_bkUser && g_bkPlace && g_bkTask && g_bkHour) {
        // tempat datanya harus pindah di ketiga pemakainya sekaligus: pembaca petanya dipasang terakhir
        if (PatchBL("BK1 tempat titik (ambil)", 0x45B698, 0x97F73C1A, (void*)h_BkStore, (void**)&o_BkStoreA) &&
            PatchBL("BK1 tempat titik (nomor)", 0x45B6E8, 0x97F73C06, (void*)h_BkStore, (void**)&o_BkStoreB) &&
            PatchBL("BK1 tempat titik (isi)", 0x555A08, 0x97F3533E, (void*)h_BkStore, (void**)&o_BkStoreC))
            g_stSpot = PatchBL("BK1 datang ke bangku dari depan", 0x5B6E74, 0x97F190F3, (void*)h_BkNear, (void**)&o_BkNear);
        if (g_stSpot) { g_ok++; LOGI("OK BK1 warga di bangku dan halte"); } else { LOGW("LEWATI BK1 warga di bangku dan halte"); g_skip++; }
    } else { LOGW("LEWATI BK1 warga di bangku dan halte"); g_skip += 5; }
    if (g_stChat || g_stCrash || g_stId || g_stDry) g_stFrame = StFrame;
}
