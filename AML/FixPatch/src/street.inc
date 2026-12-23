// Batch 69 (v1.78): kehidupan jalan. Dua kode yang utuh di libGTASA tapi tidak pernah dipanggil siapa pun.
//
// CG1 kelompok mengobrol. CPopulation::PlaceMallPedsAsStationaryGroup hanya mau bekerja di interior nomor 4 (sisa mal Vice
// City), dan pengatur giliran bicaranya (CPedGroupDefaultTaskAllocatorChat) juga tidak pernah terpakai. Di sini penempatnya
// (CPedGroupPlacer::PlaceGroup jenis 3) dipanggil saat game hendak memunculkan pasangan pejalan kaki, jadi tempat, kepadatan,
// dan batas jumlah orangnya tetap diatur game. Penempat aslinya selalu memakai model geng, maka pemilih modelnya diganti.
//
// CR1 korban tertabrak. CPopulation::AddDeadPedInFrontOfCar menaruh orang tergeletak di depan mobil, lengkap dengan
// penjaga supaya tidak dihapus selama mobilnya ada. Yang tidak ada hanya pemanggilnya.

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
        if (CgCount(s) < 2) { g_cgRemove(s); said[s] = NULL; continue; } // bubar, sisanya jalan-jalan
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

static bool g_stChat, g_stCrash;
static void StFrame(void) {
    static uint32_t next;
    const uint32_t now = *g_qkMs;
    if (now < next && next - now < 1000) return;
    next = now + 500;
    if (*g_sbCut || *g_phUser || *g_phCode || !g_lzPed(-1)) return;
    if (g_stChat) CgFrame();
    if (g_stCrash) CrFrame(now);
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
    if (g_stChat || g_stCrash) g_stFrame = StFrame;
}
