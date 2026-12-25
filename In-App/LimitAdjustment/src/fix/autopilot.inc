// ================================================================ Batch 68: mobil jalan sendiri
// AP1. Mobil CJ dijadikan mobil warga: status, tugas, dan mode mengemudinya sama, lalu gamenya sendiri yang menjalankan
// (CCarAI::UpdateCarAI, CCarCtrl::UpdateCarOnRails, SteerAICarWithPhysics). Di sini tidak ada setir, gas, atau rem.
// Klakson ditahan 5 detik = jalan. Setir/gas/rem = kendali kembali.
#include "autopilot_rail.inc"
enum { kApPlayer = 0, kApRails = 2, kApPhysics = 3, kApLeft = 4 }; // eStatus
static void (*g_apJoin)(char*);
static void (*g_apReal)(char*);
static void (*g_apLaw)(char*, uint8_t);
static bool (*g_apHorn)(char*, bool);
static int16_t (*g_apGasIn)(char*);
static int16_t (*g_apBrakeIn)(char*);
static int16_t (*g_apHandIn)(char*);
static int16_t (*g_apSteerIn)(char*);
static bool (*g_apExitIn)(char*);
static const float* (*g_apCol)(const char*);
static char* g_apPaths;  // ThePaths
static void** g_apPool;  // CPools::ms_pVehiclePool

static char* g_apCar;    // mobil yang sedang jalan sendiri
static uint32_t g_apSince; // sejak kapan memakai fisika
static int g_apWas;      // status di frame sebelumnya
static int8_t g_apOld[2]; // tugas dan mode mengemudi sebelum dinyalakan
static uint8_t g_apSpeed0;
static bool g_apArmed;   // jari sudah lepas dari gas/rem sejak dinyalakan
static int g_apSteer0;   // setir saat dinyalakan (kemudi miring tidak pernah tepat nol)

static int ApStatus(const char* car) { return *(const uint8_t*)(car + 0x5A) >> 3; }
static void ApSet(char* car, int status) { *(uint8_t*)(car + 0x5A) = (uint8_t)((*(uint8_t*)(car + 0x5A) & 7) | status << 3); }
static void ApSay(const char* s) {
    static uint16_t text[64];
    int i = 0;
    for (; s[i] && i < 63; i++) text[i] = (uint8_t)s[i];
    text[i] = 0;
    g_SetHelpS("FP_AUTO", text, true, false, false, 0);
}
static bool ApExists(const char* car) { // kendaraannya mungkin sudah dihapus
    const char* pool = (const char*)*g_apPool;
    const char* first = pool ? *(const char* const*)pool : NULL;
    const int8_t* flags = pool ? *(const int8_t* const*)(pool + 8) : NULL;
    if (!first || !flags || car < first) return false;
    const size_t at = (size_t)(car - first) / 0xC68;
    return at < (size_t)*(const int*)(pool + 16) && first + at * 0xC68 == car && flags[at] >= 0;
}
static void ApReset(char* car) { // buang tugas warganya
    car[0x4EA] = g_apOld[0]; car[0x4E9] = g_apOld[1];
    *(uint8_t*)(car + 0x500) = g_apSpeed0;
    car[0x4EB] = 0;
    car[0x50C] &= ~1; // bWaitForValidNodes
}
static void ApStop(const char* why) {
    char* car = g_apCar;
    g_apCar = NULL;
    ApReset(car);
    if (ApStatus(car) == kApRails || ApStatus(car) == kApPhysics) ApSet(car, kApPlayer);
    if (why) ApSay(why);
    LOGI("AP1 berhenti: %s", why ? why : "skrip atau adegan");
}
static void ApStart(char* car, char* pad) {
    const uint32_t now = *g_qkMs;
    g_apOld[0] = car[0x4EA]; g_apOld[1] = car[0x4E9];
    g_apSpeed0 = *(uint8_t*)(car + 0x500);
    if (car[0x568] & 1) g_apLaw(car, 0); // mobil polisi yang dipakai CJ bukan polisi lagi (AI-nya akan menurunkan CJ)
    g_apJoin(car);
    const float* m = LzMat(car);
    const uint16_t at = *(uint16_t*)(car + 0x4C4), id = *(uint16_t*)(car + 0x4C6);
    float far = 1e9f;
    if (m && at < 72 && *(uint16_t*)(car + 0x4D6) != 0xFFFF && ((char**)(g_apPaths + 0x1008))[at]) {
        const int16_t* n = (const int16_t*)(((char**)(g_apPaths + 0x1008))[at] + id * 0x28 + 0x10);
        const float x = (float)n[0] / 8 - m[12], y = (float)n[1] / 8 - m[13];
        far = sqrtf(x * x + y * y);
    }
    if (far > 120) { ApReset(car); ApSay("Autopilot: no road nearby"); return; }
    // sama dengan mobil warga yang baru dibuat (CCarCtrl::GenerateOneRandomCar) atau diambil alih (CTaskComplexCarDriveWander)
    const float* box = g_apCol(car);
    int speed = 13 + rand() % 9;
    if (box[4] - box[1] > 10) speed = speed * 3 / 4;
    car[0x4EA] = 1;                                   // MISSION_CRUISE
    car[0x4E9] = 0;                                   // DRIVINGMODE_STOPFORCARS
    *(uint8_t*)(car + 0x500) = (uint8_t)speed;
    *(float*)(car + 0x4F8) = (float)speed;
    car[0x50B] = 0; car[0x50C] &= ~3;
    g_apReal(car);                                    // SwitchVehicleToRealPhysics: jalan dulu sampai pas di garisnya
    g_apCar = car;
    g_apSince = now;
    g_apWas = kApPhysics;
    g_apArmed = false;
    g_apSteer0 = g_apSteerIn(pad);
    ApSay("Autopilot on");
    if (g_qkPad) g_qkPad(pad, 200, 90, 0);
    LOGI("AP1 jalan sendiri, kecepatan jelajah %d", speed);
}
static bool ApTaken(char* pad) { // pemain memegang kendali lagi
    const int gas = g_apGasIn(pad), brake = g_apBrakeIn(pad), hand = g_apHandIn(pad), steer = abs(g_apSteerIn(pad) - g_apSteer0);
    if (g_apExitIn(pad)) return true;
    if (!g_apArmed) { if (gas < 20 && brake < 20 && !hand && steer < 30) g_apArmed = true; return false; }
    return gas > 40 || brake > 40 || hand || steer > 50;
}
static void ApWatch(char* car, char* pad) {
    static int notes;
    const float* m = LzMat(car);
    const uint32_t now = *g_qkMs;
    if (!m || *(char**)(car + 0x5A0) != g_lzPed(-1) || *(uint16_t*)(pad + 0x110) || *g_sbCut) { ApStop(NULL); return; }
    if (ApTaken(pad) || m[10] < 0) { ApStop("Autopilot off"); return; }
    const int status = ApStatus(car);
    if ((status != kApRails && status != kApPhysics) || car[0x4EA] != 1) { // skrip atau gamenya memberi tugas lain
        LOGI("AP1 status %d tugas %d", status, car[0x4EA]);
        ApStop("Autopilot off");
        return;
    }
    if (status != g_apWas) {
        if (notes++ < 200) LOGI("AP1 %.0f %.0f %s", m[12], m[13], status == kApRails ? "di rel" : "lepas dari rel (tersenggol atau macet)");
        g_apWas = status;
        g_apSince = now;
    }
    if (status != kApPhysics || now - g_apSince < 1000 || car[0x4EB] || (car[0x50C] & 1)) return;
    const float* box = g_apCol(car);
    float missed;
    const float near = fminf(0.15f + (float)(now - g_apSince - 1000) * 0.0001f, 0.8f); // makin lama makin longgar
    if (!ApBoard(g_apPaths, car, m, (box[4] - box[1]) * 0.475f, near, (int)now, &missed)) return;
    car[0x4E9] = 0; // yang tadi macet diberi mode menerobos oleh gamenya; di rel semua warga berhenti untuk mobil
    *(float*)(car + 0x60C) = 0; // lampu rem
    g_apWas = kApRails;
    if (notes++ < 200) LOGI("AP1 %.0f %.0f naik ke rel, selisih %.2f m", m[12], m[13], missed);
}
static void ApFrame(void) { // tiap frame: klakson ditahan 5 detik, dan mobilnya masih dikendarai
    static float held;
    static bool used;
    char* car = g_sbVehicle(-1, false);
    if (g_apCar && car != g_apCar) { // CJ sudah turun
        char* left = g_apCar;
        g_apCar = NULL;
        if (ApExists(left)) {
            ApReset(left);
            if (!*(char**)(left + 0x5A0) && (ApStatus(left) == kApRails || ApStatus(left) == kApPhysics)) ApSet(left, kApLeft);
        }
        LOGI("AP1 berhenti: ganti kendaraan");
    }
    if (!car || *g_phUser || *g_phCode) { held = 0; used = false; return; }
    char* pad = g_GetPadS(0);
    if (g_apCar) ApWatch(car, pad);
    if (!g_apHorn(pad, true)) { held = 0; used = false; return; }
    const int type = *(int*)(car + 0x738);
    if (used || g_apCar || *g_sbCut || *g_qkArea || *(uint16_t*)(pad + 0x110) || ApStatus(car) != kApPlayer ||
        !((type >= 0 && type <= 2) || type == 9)) return; // mobil, truk monster, ATV, motor
    held += *g_sbStep * 20; // milidetik
    if (held < 5000) return;
    used = true;
    ApStart(car, pad);
}

static void InstallAutopilot(void* h) {
    g_apJoin = (void (*)(char*))Sym(h, "_ZN8CCarCtrl21JoinCarWithRoadSystemEP8CVehicle");
    g_apReal = (void (*)(char*))Sym(h, "_ZN8CCarCtrl26SwitchVehicleToRealPhysicsEP8CVehicle");
    g_apLaw = (void (*)(char*, uint8_t))Sym(h, "_ZN8CVehicle22ChangeLawEnforcerStateEh");
    *(void**)&g_apCurve = Sym(h, "_ZN7CCurves14CalcCurvePointERK7CVectorS2_S2_S2_fiRS0_S3_");
    g_apModify = (void (*)(char*, float))Sym(h, "_ZN10CAutoPilot11ModifySpeedEf");
    g_apHorn = (bool (*)(char*, bool))Sym(h, "_ZN4CPad7GetHornEb");
    g_apGasIn = (int16_t (*)(char*))Sym(h, "_ZN4CPad13GetAccelerateEv");
    g_apBrakeIn = (int16_t (*)(char*))Sym(h, "_ZN4CPad8GetBrakeEv");
    g_apHandIn = (int16_t (*)(char*))Sym(h, "_ZN4CPad12GetHandBrakeEv");
    g_apSteerIn = (int16_t (*)(char*))Sym(h, "_ZN4CPad20GetSteeringLeftRightEv");
    g_apExitIn = (bool (*)(char*))Sym(h, "_ZN4CPad14GetExitVehicleEv");
    g_apCol = (const float* (*)(const char*))Sym(h, "_ZN7CEntity11GetColModelEv");
    g_apPaths = (char*)Sym(h, "ThePaths");
    g_apPool = (void**)Sym(h, "_ZN6CPools15ms_pVehiclePoolE");
    if (!(g_apJoin && g_apReal && g_apLaw && g_apCurve && g_apModify && g_apHorn && g_apGasIn && g_apBrakeIn && g_apHandIn && g_apSteerIn &&
          g_apExitIn && g_apCol && g_apPaths && g_apPool && g_GetPadS && g_SetHelpS && g_sbVehicle && g_sbCut && g_sbStep && g_lzPed && g_qkMs &&
          g_qkArea && g_phUser && g_phCode && o_FpTimer)) { LOGW("LEWATI AP1 mobil jalan sendiri"); g_skip++; return; }
    g_apFrame = ApFrame;
    g_ok++;
    LOGI("OK AP1 mobil jalan sendiri");
}
