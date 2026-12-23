// ================================================================ Batch 68: mobil jalan sendiri
// AP1. Kemudi AI mobil warga (CCarCtrl::SteerAICarWithPhysics) dipakai untuk kendaraan CJ. Fungsi khusus pemainnya,
// SteerPlayerWhilstCruising, masih ada tapi tidak pernah dipanggil; isinya sama dengan bagian "ikuti jalan" AI, tanpa
// pengecekan jalur yang belum dimuat dan tanpa mundur saat nyangkut, jadi yang dipakai yang lengkap.
// Klakson ditahan 5 detik = jalan. Ada tanda di peta = menuju ke sana, tidak ada = keliling. Setir/gas/rem = kendali kembali.
#include "autopilot_route.inc"
#define AP_F(type, off) (*(type*)(g_apCar + (off)))
typedef uint16_t ApBits __attribute__((aligned(1))); // letaknya ganjil di gamenya
enum { kApOldNode = 0x4C0, kApNewNode = 0x4C4, kApOldLink = 0x4D4, kApFree = 0x4DC, kApMoved = 0x4E0, kApStyle = 0x4E9, kApMission = 0x4EA,
       kApAct = 0x4EB, kApActEnd = 0x4EC, kApSpeed = 0x500, kApRoad = 0x501, kApMult = 0x504, kApBits = 0x50B, kApTarget = 0x51C,
       kApList = 0x528, kApCount = 0x548, kApSteer = 0x600, kApGas = 0x608, kApBrake = 0x60C };
enum { kApCruise = 1, kApGoto = 8, kApStraight = 9, kApArea = 2999 };
static void (*o_ApCar)(char*, uint8_t);
static void (*o_ApQuad)(char*, uint8_t);
static void (*o_ApBike)(char*, uint8_t);
static void (*g_apSteer)(char*);
static void (*g_apJoin)(char*);
static void (*g_apNeed)(char*, float, float, float, float);
static bool (*g_apLoaded)(char*, float, float, float, float);
static bool (*g_apHorn)(char*, bool);
static int16_t (*g_apGasIn)(char*);
static int16_t (*g_apBrakeIn)(char*);
static int16_t (*g_apHandIn)(char*);
static int16_t (*g_apSteerIn)(char*);
static bool (*g_apExitIn)(char*);
static char* g_apPaths; // ThePaths

static char* g_apCar;                    // kendaraan yang sedang jalan sendiri
static ApNode* g_apRoute;                // titik-titik menuju tujuan
static int g_apTotal, g_apNext;          // panjangnya, dan yang berikutnya diserahkan ke AI
static ApNode g_apFed;                   // titik terakhir yang diserahkan
static bool g_apGo, g_apAsk, g_apPark;   // ada tujuan; rutenya perlu dihitung; sudah tiba, tinggal berhenti
static float g_apTo[2];                  // tujuan di peta
static uint32_t g_apAskAt, g_apWaitMap, g_apFreeAt, g_apGoodAt, g_apBefore;
static bool g_apEnd;                     // rutenya habis: lurus ke titik terakhir
static bool g_apWait;                    // AI menunggu mobil atau orang di depan
static int g_apTries;
static int8_t g_apAct;                   // mundur yang kita minta ke AI
static float g_apBack[2];                // mulai mundur dari sini
static bool g_apArmed;                   // jari sudah lepas dari gas/rem sejak dinyalakan
static int g_apSteer0;                   // setir saat dinyalakan (kemudi miring tidak pernah tepat nol)
static float g_apClosest;                // jarak terdekat ke titik yang dituju; menjauh = mobilnya keluar jalur
static uint16_t g_apLink;
static uint8_t g_apWas[20];              // permintaan jalur milik skrip misi sebelum dinyalakan
static bool g_apAll;                     // seluruh jalur di peta sedang diminta
#include "autopilot_smart.inc"

static SmPath g_smPath;
static SmPlan g_smPlan;

static void ApSay(const char* s) {
    static uint16_t text[64];
    int i = 0;
    for (; s[i] && i < 63; i++) text[i] = (uint8_t)s[i];
    text[i] = 0;
    g_SetHelpS("FP_AUTO", text, true, false, false, 0);
}
static bool ApMarker(float to[2]) { // tanda merah yang dipasang pemain di peta
    const int blip = *(int*)(g_phMenu + 0x68);
    if (!blip || blip == -1) return false;
    const char* t = *(char**)(g_base + 0x84C7D0) + (size_t)(blip & 0xFFFF) * 0x30;
    if (*(const uint16_t*)(t + 0x14) != (uint32_t)blip >> 16 || !(t[0x29] & 2)) return false;
    to[0] = *(const float*)(t + 8); to[1] = *(const float*)(t + 12);
    return true;
}
static void ApWholeMap(bool on) { // jalur di luar 350 m dari pemain biasanya tidak dimuat
    char* q = g_apPaths + 0x4C90; // bActiveRequestForRegions + kotaknya
    if (on) {
        if (!g_apAll) memcpy(g_apWas, q, 20);
        if (!g_apAll || !*(bool*)q) g_apNeed(g_apPaths, -kApArea, kApArea, -kApArea, kApArea);
        g_apAll = true;
    } else if (g_apAll) { memcpy(q, g_apWas, 20); g_apAll = false; }
}
static void ApDrop(void) { free(g_apRoute); g_apRoute = NULL; g_apTotal = g_apNext = 0; g_apRoam = false; }
static void ApForget(void) { // kendaraannya mungkin sudah tidak ada, jadi tidak disentuh
    g_apCar = NULL;
    g_apGo = g_apAsk = g_apPark = g_apEnd = false;
    ApDrop();
    ApWholeMap(false);
}
static void ApStop(const char* why) {
    if (!g_apCar) return;
    AP_F(int8_t, kApAct) = 0;
    AP_F(int16_t, kApCount) = 0;
    AP_F(ApBits, kApBits) &= (uint16_t)~0x300; // tunggu jalur, mundur dulu
    ApForget();
    if (why) ApSay(why);
    LOGI("AP1 berhenti: %s", why ? why : "pemain");
}
static bool ApOnRoad(void) { return ApNodeAt(g_apPaths, AP_F(ApNode, kApOldNode)) && ApNodeAt(g_apPaths, AP_F(ApNode, kApNewNode)) && AP_F(uint16_t, kApOldLink) != 0xFFFF; }
static float ApFar(ApNode n) { // jarak mendatar kendaraan ke satu titik
    const char* p = ApNodeAt(g_apPaths, n);
    const float* m = LzMat(g_apCar);
    if (!p || !m) return 1e9f;
    const float x = ApNodeX(p) - m[12], y = ApNodeY(p) - m[13];
    return sqrtf(x * x + y * y);
}
static void ApJoin(void) { // ke ruas jalan terdekat yang searah
    g_apJoin(g_apCar);
    AP_F(int16_t, kApCount) = 0;
    g_smFrom = 0; g_smTailOk = false; g_smHead[2] = g_smHead[3] = 0; g_smGoAt = 0;
    g_apFed = AP_F(ApNode, kApNewNode);
    g_apClosest = 1e9f;
    g_apEnd = false;
    ApDrop();
    g_apAsk = g_apGo;
}
static void ApPlan(uint32_t now) {
    ApWholeMap(true);
    if (now < g_apAskAt) return;
    if (!g_apLoaded(g_apPaths, -kApArea, kApArea, -kApArea, kApArea)) {
        if (!g_apWaitMap) g_apWaitMap = now;
        if (now - g_apWaitMap < 15000) return; // sambil menunggu, mobilnya sudah jalan mengikuti jalan
    }
    g_apWaitMap = 0;
    g_apAskAt = now + 3000;
    ApDrop();
    const ApNode at = AP_F(ApNode, kApNewNode), goal = ApNearest(g_apPaths, g_apTo[0], g_apTo[1]);
    if (!ApNodeAt(g_apPaths, at)) return;
    g_apRoute = ApRoute(g_apPaths, AP_F(ApNode, kApOldNode), at, goal, &g_apTotal);
    g_apAsk = false;
    const char* e = ApNodeAt(g_apPaths, goal);
    if (!g_apRoute && !ApSame(at, goal)) { g_apGo = false; ApSay("Autopilot: no road to the marker, just cruising"); ApWholeMap(false); LOGI("AP1 tidak ada jalan ke tujuan"); return; }
    AP_F(float, kApTarget) = ApNodeX(e); AP_F(float, kApTarget + 4) = ApNodeY(e); AP_F(float, kApTarget + 8) = (float)*(const int16_t*)(e + 0x14) / 8;
    AP_F(int16_t, kApCount) = 0;
    g_apFed = at;
    g_apEnd = false;
    ApWholeMap(false); // AI hanya perlu jalur di sekitar mobil
    LOGI("AP1 rute %d titik", g_apTotal);
}
static bool ApFeed(void) { // AI menyimpan paling banyak 8 titik ke depan
    int16_t* n = &AP_F(int16_t, kApCount);
    ApNode* list = &AP_F(ApNode, kApList);
    if (*n < 0 || *n > 8 || !ApSame(*n ? list[*n - 1] : AP_F(ApNode, kApNewNode), g_apFed)) return false; // AI memilih jalan lain
    while (*n < 6 && g_apNext < g_apTotal) list[(*n)++] = g_apFed = g_apRoute[g_apNext++];
    return true;
}
static bool ApRoam(const float* m) { // keliling: 40 titik acak ke depan, disambung terus
    enum { kRoom = 64 };
    if (!g_apRoam || !ApFeed()) { // baru mulai, atau AI pindah jalan: mulai lagi dari titik di depannya
        ApDrop();
        AP_F(int16_t, kApCount) = 0;
        g_apFed = AP_F(ApNode, kApNewNode);
        g_apRoute = (ApNode*)malloc(kRoom * sizeof(ApNode));
        if (!g_apRoute) return false;
        g_apRoam = true;
    }
    if (g_apTotal - g_apNext < 20) {
        ApNode a = AP_F(ApNode, kApOldNode), b = g_apFed;
        const ApNode* list = &AP_F(ApNode, kApList);
        const int have = AP_F(int16_t, kApCount);
        g_apTotal -= g_apNext;
        memmove(g_apRoute, g_apRoute + g_apNext, (size_t)g_apTotal * sizeof(ApNode));
        g_apNext = 0;
        if (g_apTotal) { b = g_apRoute[g_apTotal - 1]; a = g_apTotal > 1 ? g_apRoute[g_apTotal - 2] : g_apFed; }
        else if (have) a = have > 1 ? list[have - 2] : AP_F(ApNode, kApNewNode);
        float hx = m[4], hy = m[5];
        while (g_apTotal < 40) {
            const char *p = ApNodeAt(g_apPaths, a), *q = ApNodeAt(g_apPaths, b);
            if (p && q && !ApSame(a, b)) { const float x = ApNodeX(q) - ApNodeX(p), y = ApNodeY(q) - ApNodeY(p), l = hypotf(x, y); if (l > 0.1f) { hx = x / l; hy = y / l; } }
            ApNode c;
            if (!SmWalk(g_apPaths, a, b, hx, hy, &c)) break; // sampai di jalur yang belum dimuat
            g_apRoute[g_apTotal++] = c;
            a = b; b = c;
        }
        if (!ApFeed()) return false;
    }
    const char* e = ApNodeAt(g_apPaths, g_apTotal ? g_apRoute[g_apTotal - 1] : g_apFed);
    if (e) { AP_F(float, kApTarget) = ApNodeX(e); AP_F(float, kApTarget + 4) = ApNodeY(e); AP_F(float, kApTarget + 8) = (float)*(const int16_t*)(e + 0x14) / 8; }
    return AP_F(int16_t, kApCount) > 0;
}
static void ApStart(char* car, char* pad) {
    g_apCar = car;
    AP_F(ApBits, kApBits) &= (uint16_t)~0x3F8; // selalu lajur cepat/lambat, tunggu jalur, dan sebagainya
    AP_F(ApBits, kApBits) |= 0x40;            // tidak melawan arah
    AP_F(int8_t, kApAct) = 0;
    AP_F(int8_t, kApRoad) = 1;
    AP_F(float, kApMult) = 1;
    const uint32_t now = *g_qkMs;
    AP_F(uint32_t, kApFree) = AP_F(uint32_t, kApMoved) = g_apFreeAt = g_apGoodAt = g_apBefore = now;
    g_apAskAt = g_apWaitMap = 0; g_apTries = 0; g_apAct = 0;
    g_apArmed = g_apPark = g_apWait = false;
    g_smLaneAt = now + 3000; g_smSlowAt = g_smStopAt = 0; g_smPass = g_smBold = false; g_smV = g_smAcc = g_smWant = g_smBias = 0;
    g_apSteer0 = g_apSteerIn(pad);
    g_apLink = 0xFFFF;
    g_apTo[0] = 1e9f;
    g_apGo = ApMarker(g_apTo);
    const float* m = LzMat(car);
    if (g_apGo && m && hypotf(g_apTo[0] - m[12], g_apTo[1] - m[13]) < 40) g_apGo = false;
    ApJoin();
    if (!ApOnRoad() || fminf(ApFar(AP_F(ApNode, kApOldNode)), ApFar(AP_F(ApNode, kApNewNode))) > 120) { ApForget(); ApSay("Autopilot: no road nearby"); return; }
    ApSay(g_apGo ? "Autopilot: driving to your marker" : "Autopilot on");
    if (g_qkPad) g_qkPad(pad, 200, 90, 0);
    LOGI("AP1 jalan sendiri, %s", g_apGo ? "menuju tanda di peta" : "keliling");
}
static bool ApTaken(char* pad) { // pemain memegang kendali lagi
    const int gas = g_apGasIn(pad), brake = g_apBrakeIn(pad), hand = g_apHandIn(pad), steer = abs(g_apSteerIn(pad) - g_apSteer0);
    if (g_apExitIn(pad)) return true;
    if (!g_apArmed) { if (gas < 20 && brake < 20 && !hand && steer < 30) { g_apArmed = true; } return false; }
    return gas > 40 || brake > 40 || hand || steer > 50;
}
static void ApUnstick(uint32_t now, const float* m) { // nyangkut: mundur, ke arah yang sesudahnya paling leluasa
    const float* v = (const float*)(g_apCar + 0x68);
    if (v[0] * v[0] + v[1] * v[1] > 0.05f * 0.05f) {
        AP_F(uint32_t, kApFree) = now - 1; AP_F(uint32_t, kApMoved) = g_apFreeAt = now;
        if (now - g_apGoodAt > 6000) g_apTries = 0;
    } else g_apGoodAt = now;
    if (AP_F(uint32_t, kApFree) >= g_apBefore || AP_F(int8_t, kApAct) || g_smPlan.red) g_apFreeAt = now; // lampu merah, jembatan, atau sedang mundur
    const bool wait = g_apWait || g_smPlan.hold;
    if (g_apAct && (!SmBack(&g_smPath, m, g_apCar, AP_F(float, kApSteer), false) || hypotf(m[12] - g_apBack[0], m[13] - g_apBack[1]) > 4.5f)) AP_F(int8_t, kApAct) = g_apAct = 0; // di belakang ada sesuatu, atau sudah cukup
    const bool dead = g_smPlan.hold && g_smPlan.by && (g_smPlan.by->dead || g_smPlan.by->ped);
    if (now - g_apFreeAt < (dead ? 4000u : wait ? 12000u : 2500u)) return; // antrean bisa lama
    g_apFreeAt = now;
    const int8_t act = SmBack(&g_smPath, m, g_apCar, 0, true);
    if (!act) return;
    if (++g_apTries > 10) { ApStop("Autopilot off: stuck"); return; }
    AP_F(int8_t, kApAct) = g_apAct = act;
    g_apBack[0] = m[12]; g_apBack[1] = m[13];
    AP_F(uint32_t, kApActEnd) = now + 3000;
}
static void ApDrive(char* car, uint8_t who) {
    char* pad = g_GetPadS(who);
    const float* m = LzMat(car);
    if (*(char**)(car + 0x5A0) != g_lzPed(-1) || !m) { ApStop(NULL); return; }
    if (ApTaken(pad)) { ApStop("Autopilot off"); return; }
    const uint32_t now = *g_qkMs;
    if (*(uint16_t*)(pad + 0x110) || *g_sbCut) { g_apFreeAt = now; return; } // skrip menahan kendali: remnya game dibiarkan
    if (m[10] < 0) { ApStop("Autopilot off"); return; }                       // terbalik

    float to[2];
    const bool mark = ApMarker(to);
    if (!g_apPark && mark && (!g_apGo || to[0] != g_apTo[0] || to[1] != g_apTo[1])) {
        const bool fresh = to[0] != g_apTo[0] || to[1] != g_apTo[1];
        if (fresh) { memcpy(g_apTo, to, sizeof to); g_apGo = g_apAsk = true; ApSay("Autopilot: driving to your marker"); }
    } else if (!mark && g_apGo && !g_apPark) { g_apGo = false; g_apTo[0] = 1e9f; ApDrop(); ApWholeMap(false); AP_F(int16_t, kApCount) = 0; ApSay("Autopilot on"); }

    // keluar jalur: terus menjauh dari titik yang dituju
    const uint16_t link = AP_F(uint16_t, kApOldLink);
    if (link != g_apLink) { g_apLink = link; g_apClosest = 1e9f; }
    if (!(AP_F(ApBits, kApBits) & 0x100)) {
        const float d = ApFar(AP_F(ApNode, kApOldNode));
        g_apClosest = fminf(g_apClosest, d);
        if (d > g_apClosest + 40) ApJoin();
    }
    if (g_apAsk && g_apGo) ApPlan(now);
    const bool route = g_apGo && !g_apAsk;
    bool path = route;
    if (route) {
        if (!g_apEnd && !ApFeed()) g_apAsk = true;
        const float x = AP_F(float, kApTarget) - m[12], y = AP_F(float, kApTarget + 4) - m[13];
        if ((g_apEnd || g_apNext >= g_apTotal) && x * x + y * y < 12 * 12) g_apPark = true;
    } else if (!(AP_F(ApBits, kApBits) & 0x100)) path = ApRoam(m);

    if (g_apPark) {
        const float* v = (const float*)(car + 0x68);
        const bool still = v[0] * v[0] + v[1] * v[1] < 0.02f * 0.02f;
        AP_F(float, kApGas) = 0;
        AP_F(float, kApBrake) = 0.35f;
        AP_F(float, kApSteer) *= 0.9f;
        if (still) { AP_F(uint8_t, 0x568) |= 0x20; ApStop("Autopilot: you have arrived"); }
        return;
    }
    SmThink(&g_smPlan, &g_smPath, m, car, g_apRoute ? g_apRoute + g_apNext : NULL, g_apTotal - g_apNext, g_apEnd && route);
    ApUnstick(now, m);
    if (!g_apCar) return;
    AP_F(int8_t, kApStyle) = g_smPass ? 5 : 0; // 0 = berhenti untuk mobil & orang, 5 = menghindar; dua-duanya patuh lampu
    // tugas AI hanya dipasang selama panggilan ini: bagian lain game mengira kendaraan bertugas itu milik warga (misalnya ikut parkir)
    const int8_t was = AP_F(int8_t, kApMission);
    const float steer = AP_F(float, kApSteer);
    AP_F(int8_t, kApMission) = !path ? kApCruise : g_apEnd ? kApStraight : kApGoto;
    // kalau ada orang di dekat moncong, AI mengunci mobil 4 detik dengan roda lurus (tunggu 1, rem 24): hanya mundur kita yang boleh
    if (AP_F(int8_t, kApAct) != g_apAct) AP_F(int8_t, kApAct) = g_apAct = 0;
    const bool passive = g_apAct || (AP_F(ApBits, kApBits) & 0x100);
    const uint16_t at = AP_F(uint16_t, kApOldLink);
    const int from = AP_F(int8_t, 0x4E7);
    g_apSteer(car);
    if (at != AP_F(uint16_t, kApOldLink)) SmPassed(from);
    if (AP_F(int8_t, kApAct) != g_apAct) AP_F(int8_t, kApAct) = g_apAct = 0;
    const int8_t mission = AP_F(int8_t, kApMission);
    AP_F(int8_t, kApMission) = was;
    if (path && g_apRoam) { if (mission != kApGoto) ApDrop(); }
    else if (route && mission == kApStraight) { if (g_apNext >= g_apTotal && AP_F(int16_t, kApCount) < 1) g_apEnd = true; else g_apAsk = true; } // jalurnya habis
    else if (route && mission != kApGoto) g_apAsk = true;
    g_apWait = AP_F(uint8_t, kApBits) & 3;
    g_apBefore = now;
    SmDrive(&g_smPlan, &g_smPath, m, car, passive, AP_F(uint32_t, kApFree) == now);
    const float turn = AP_F(float, kApSteer) - steer, most = *g_sbStep * 0.06f; // roda tidak melompat antartitik
    AP_F(float, kApSteer) = steer + fminf(fmaxf(turn, -most), most);
    SmNote(m, car, now, &g_smPlan, &g_smPath);
}
static void h_ApCar(char* car, uint8_t who) { o_ApCar(car, who); if (car == g_apCar) ApDrive(car, who); }
static void h_ApQuad(char* car, uint8_t who) { o_ApQuad(car, who); if (car == g_apCar) ApDrive(car, who); }
static void h_ApBike(char* car, uint8_t who) { o_ApBike(car, who); if (car == g_apCar) ApDrive(car, who); }
static void ApFrame(void) { // tiap frame: klakson ditahan 5 detik, dan mobilnya masih dikendarai
    static float held;
    static bool used;
    char* car = g_sbVehicle(-1, false);
    if (g_apCar && car != g_apCar) { ApForget(); LOGI("AP1 berhenti: ganti kendaraan"); }
    if (!car || *g_phUser || *g_phCode) { held = 0; used = false; return; }
    char* pad = g_GetPadS(0);
    if (!g_apHorn(pad, true)) { held = 0; used = false; return; }
    const int type = *(int*)(car + 0x738);
    if (used || g_apCar || *g_sbCut || *g_qkArea || !((type >= 0 && type <= 2) || type == 9)) return; // mobil, truk monster, ATV, motor
    held += *g_sbStep * 20; // milidetik
    if (held < 5000) return;
    used = true;
    ApStart(car, pad);
}

static void InstallAutopilot(void* h) {
    g_apSteer = (void (*)(char*))Sym(h, "_ZN8CCarCtrl21SteerAICarWithPhysicsEP8CVehicle");
    g_apJoin = (void (*)(char*))Sym(h, "_ZN8CCarCtrl21JoinCarWithRoadSystemEP8CVehicle");
    *(void**)&g_apNeed = Sym(h, "_ZN9CPathFind29MakeRequestForNodesToBeLoadedEffff");
    *(void**)&g_apLoaded = Sym(h, "_ZN9CPathFind21AreNodesLoadedForAreaEffff");
    g_apHorn = (bool (*)(char*, bool))Sym(h, "_ZN4CPad7GetHornEb");
    g_apGasIn = (int16_t (*)(char*))Sym(h, "_ZN4CPad13GetAccelerateEv");
    g_apBrakeIn = (int16_t (*)(char*))Sym(h, "_ZN4CPad8GetBrakeEv");
    g_apHandIn = (int16_t (*)(char*))Sym(h, "_ZN4CPad12GetHandBrakeEv");
    g_apSteerIn = (int16_t (*)(char*))Sym(h, "_ZN4CPad20GetSteeringLeftRightEv");
    g_apExitIn = (bool (*)(char*))Sym(h, "_ZN4CPad14GetExitVehicleEv");
    g_apPaths = (char*)Sym(h, "ThePaths");
    g_smCars = (void**)Sym(h, "_ZN6CPools15ms_pVehiclePoolE");
    g_smCol = (const float* (*)(const char*))Sym(h, "_ZN7CEntity11GetColModelEv");
    g_smLight1 = (uint8_t (*)(void))Sym(h, "_ZN14CTrafficLights13LightForCars1Ev");
    g_smLight2 = (uint8_t (*)(void))Sym(h, "_ZN14CTrafficLights13LightForCars2Ev");
    g_smWet = (const float*)Sym(h, "_ZN8CWeather8WetRoadsE");
    if (!(g_apSteer && g_apJoin && g_apNeed && g_apLoaded && g_apHorn && g_apGasIn && g_apBrakeIn && g_apHandIn && g_apSteerIn && g_apExitIn &&
          g_apPaths && g_GetPadS && g_SetHelpS && g_sbVehicle && g_sbCut && g_sbStep && g_lzPed && g_qkMs && g_qkArea && g_phMenu && g_phUser &&
          g_phCode && o_FpTimer && g_smCars && g_smCol && g_smLight1 && g_smLight2 && g_smWet && g_mgPool)) { LOGW("LEWATI AP1 mobil jalan sendiri"); g_skip += 4; return; }
    int ok = HookSlot("AP1 mobil jalan sendiri: mobil", 0x83BC18, 0x67CCFC, (void*)h_ApCar, (void**)&o_ApCar);
    ok += HookSlot("AP1 mobil jalan sendiri: truk monster", 0x83C7E0, 0x67CCFC, (void*)h_ApCar, (void**)&o_ApCar);
    ok += HookSlot("AP1 mobil jalan sendiri: ATV", 0x83CC80, 0x69E2C0, (void*)h_ApQuad, (void**)&o_ApQuad);
    ok += HookSlot("AP1 mobil jalan sendiri: motor", 0x83BF08, 0x687214, (void*)h_ApBike, (void**)&o_ApBike);
    if (ok == 4) g_apFrame = ApFrame;
}
