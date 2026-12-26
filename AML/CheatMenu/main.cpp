// CheatMenu 1.4.1 - mod AML terpisah untuk GTA SA Android 2.10 (64-bit)
// Tombol melayang (buatan sendiri, atau widget SAUtils kalau diminta di INI) membuka menu cheat overlay.
// Cheat memakai fungsi bawaan game (CCheat, CClock, CWeather, CWanted) lewat simbol,
// jadi tidak bergantung pada offset struct 64-bit.
#include <amlmod.h>
#include "ui.h"
#include "teleport.h"
#include "extra.h"

bool ShaderLink_Available(int id);
bool ShaderLink_Toggle(int id);
void ShaderLink_Exec(int id, int val);
#include "gamedata.h"
#include <android/log.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>

#if !defined(CM_NO_SAUTILS) && __has_include("isautils.h")
  #include "isautils.h"
  #define HAVE_SAUTILS 1
#else
  #define HAVE_SAUTILS 0
#endif

MYMOD(net.cheatmenu.overlay, CheatMenu, 1.4.1, User)

// Folder data game ditanyakan ke AML (ResolvePaths), jadi nama paket launcher bebas
static char g_logPath[320];

void CmLog(const char* fmt, ...)
{
    char buf[512];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    __android_log_print(ANDROID_LOG_INFO, "CheatMenu", "%s", buf);
    FILE* f = g_logPath[0] ? fopen(g_logPath, "a") : nullptr;
    if (f) { fprintf(f, "%s\n", buf); fclose(f); }
}

static double Now()
{
    timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

// ============================ INI ============================
static char g_iniPath[320], g_iconPath[320];
static bool  g_widgetButton = false;      // true = widget SAUtils, false = tombol sendiri
static int   g_wX = 40, g_wY = 200;       // posisi widget SAUtils
static float g_wScale = 24.0f;             // setengah lebar, satuan layar 640x448
// slot posisi teleport (tersimpan di INI)
static TpVec g_slot[5];
static bool  g_slotSet[5];

static void ResolvePaths()
{
    // keduanya sudah berakhiran '/': .../Android/data/<paket>/configs/ dan .../files/
    snprintf(g_iniPath, sizeof(g_iniPath), "%sCheatMenu.ini", aml->GetConfigPath());
    snprintf(g_iconPath, sizeof(g_iconPath), "%scheatmenu_icon.png", aml->GetConfigPath());
    snprintf(g_logPath, sizeof(g_logPath), "%scheatmenu_log.txt", aml->GetAndroidDataPath());
}

static bool WriteIni()
{
    FILE* f = fopen(g_iniPath, "w");
    if (!f) { CmLog("Gagal menulis %s", g_iniPath); return false; }
    fprintf(f,
        "; CheatMenu - pengaturan\n"
        "[Menu]\n"
        "; 0 = tombol melayang buatan CheatMenu (bisa digeser), 1 = widget SAUtils (butuh cheatmenu_icon.png di folder ini)\n"
        "WidgetButton=%d\n"
        "; Posisi tombol melayang buatan CheatMenu (0..1 dari lebar/tinggi layar), tersimpan otomatis saat digeser\n"
        "ButtonX=%.3f\nButtonY=%.3f\n"
        "; Ukuran menu (1.0 = normal) dan keburaman panel (0..1)\n"
        "Scale=%.2f\nOpacity=%.2f\n"
        "; Jendela menu (0..1 layar, -1 = bawaan), layar penuh, diciutkan, kategori terakhir. Tersimpan otomatis\n"
        "WindowX=%.3f\nWindowY=%.3f\nWindowW=%.3f\nWindowH=%.3f\nFullscreen=%d\nCollapsed=%d\nCategory=%d\n\n"
        "[SAUtilsWidget]\n"
        "; Posisi dan ukuran widget SAUtils, layar = 640x448. Hanya dipakai kalau WidgetButton=1\n"
        "X=%d\nY=%d\nSize=%.2f\n\n"
        "[Teleport]\n"
        "; Posisi tersimpan (x y z), diisi tombol \"Simpan ke\" di tab Teleport. Kosong = belum ada\n",
        g_widgetButton ? 1 : 0, g_ui.btnX, g_ui.btnY, g_ui.scale, g_ui.opacity, g_ui.winX, g_ui.winY, g_ui.winW, g_ui.winH,
        g_ui.fullscreen ? 1 : 0, g_ui.collapsed ? 1 : 0, g_ui.tab, g_wX, g_wY, g_wScale);
    for (int i = 0; i < 5; i++) {
        if (g_slotSet[i]) fprintf(f, "Slot%d=%.3f %.3f %.3f\n", i + 1, g_slot[i].x, g_slot[i].y, g_slot[i].z);
        else fprintf(f, "Slot%d=\n", i + 1);
    }
    fclose(f);
    return true;
}

static void LoadIni()
{
    FILE* f = fopen(g_iniPath, "r");
    if (!f) { if (WriteIni()) CmLog("INI dibuat: %s", g_iniPath); return; }
    char line[256], sec[32] = "";
    while (fgets(line, sizeof(line), f)) {
        char* s = line; while (*s == ' ' || *s == '\t') s++;
        if (*s == ';' || *s == '#' || *s == '\n' || !*s) continue;
        if (*s == '[') { char* e = strchr(s, ']'); if (e) { *e = 0; snprintf(sec, sizeof(sec), "%s", s + 1); } continue; }
        char* eq = strchr(s, '='); if (!eq) continue;
        *eq = 0; const char* k = s; const char* v = eq + 1;
        char* ke = eq - 1; while (ke > s && (*ke == ' ' || *ke == '\t')) *ke-- = 0;
        if (!strcmp(sec, "Menu")) {
            // ButtonMode (1.4 ke bawah) sengaja diabaikan: bawaannya 1, dan itu yang membuat tombolnya hilang
            if (!strcmp(k, "WidgetButton")) g_widgetButton = atoi(v) == 1;
            else if (!strcmp(k, "ButtonX")) g_ui.btnX = (float)atof(v);
            else if (!strcmp(k, "ButtonY")) g_ui.btnY = (float)atof(v);
            else if (!strcmp(k, "Scale")) g_ui.scale = (float)atof(v);
            else if (!strcmp(k, "Opacity")) g_ui.opacity = (float)atof(v);
            else if (!strcmp(k, "WindowX")) g_ui.winX = (float)atof(v);
            else if (!strcmp(k, "WindowY")) g_ui.winY = (float)atof(v);
            else if (!strcmp(k, "WindowW")) g_ui.winW = (float)atof(v);
            else if (!strcmp(k, "WindowH")) g_ui.winH = (float)atof(v);
            else if (!strcmp(k, "Fullscreen")) g_ui.fullscreen = atoi(v) != 0;
            else if (!strcmp(k, "Collapsed")) g_ui.collapsed = atoi(v) != 0;
            else if (!strcmp(k, "Category")) g_ui.tab = atoi(v);
        } else if (!strcmp(sec, "Teleport")) {
            if (!strncmp(k, "Slot", 4) && k[4] >= '1' && k[4] <= '5' && !k[5]) {
                int i = k[4] - '1';
                TpVec p;
                g_slotSet[i] = sscanf(v, "%f %f %f", &p.x, &p.y, &p.z) == 3 && p.x == p.x && p.y == p.y && p.z == p.z;
                if (g_slotSet[i]) g_slot[i] = p;
            }
        } else if (!strcmp(sec, "SAUtilsWidget")) {
            if (!strcmp(k, "X")) g_wX = atoi(v);
            else if (!strcmp(k, "Y")) g_wY = atoi(v);
            else if (!strcmp(k, "Size")) g_wScale = (float)atof(v);
        }
    }
    fclose(f);
    if (g_wScale < 8 || g_wScale > 120) g_wScale = 24;   // 1.4 menulis 1.0 = titik kecil
    if (g_ui.scale < 0.5f) g_ui.scale = 0.5f; if (g_ui.scale > 2.0f) g_ui.scale = 2.0f;
    if (g_ui.opacity < 0.3f) g_ui.opacity = 0.3f; if (g_ui.opacity > 1.0f) g_ui.opacity = 1.0f;
    if (g_ui.btnX < 0 || g_ui.btnX > 1) g_ui.btnX = 0.06f;
    if (g_ui.btnY < 0 || g_ui.btnY > 1) g_ui.btnY = 0.45f;
    if (g_ui.winW > 1 || g_ui.winH > 1 || g_ui.winX > 1 || g_ui.winY > 1) g_ui.winX = g_ui.winY = g_ui.winW = g_ui.winH = -1;
    WriteIni(); // tambahkan kunci baru bila ada, nilai user tetap
}

void Backend_SaveUI() { WriteIni(); }

// ============================ Simbol game ============================
static void* g_hGame = nullptr;

void* CmLibHandle(const char* lib) { return aml->GetLibHandle(lib); }
static void* Sym(const char* s) { return g_hGame ? (void*)aml->GetSym(g_hGame, s) : nullptr; }

// Bangun nama C++ ter-mangle: _ZN<len>Kelas<len>NamaE<sig>
static void* SymM(const char* cls, const char* name, const char* sig)
{
    char b[192];
    snprintf(b, sizeof(b), "_ZN%d%s%d%sE%s", (int)strlen(cls), cls, (int)strlen(name), name, sig);
    return Sym(b);
}

static void* FirstSym(const char* const* list, int n, const char** used = nullptr)
{
    for (int i = 0; i < n; i++) { void* p = Sym(list[i]); if (p) { if (used) *used = list[i]; return p; } }
    return nullptr;
}

typedef void (*VoidFn)();
static bool*   g_cheatActive = nullptr;    // CCheat::m_aCheatsActive[100]
static VoidFn* g_cheatFuncs = nullptr;     // CCheat::m_aCheatFunctions[100]
static VoidFn  g_named[100];               // cadangan: fungsi cheat lewat nama (kalau tabel tidak ada)
static void (*g_healthCheat)() = nullptr;  // perbaiki kendaraan + isi darah (tanpa uang)
static void (*g_vehicleCheat)(int) = nullptr;
static void* (*g_findPlayerWanted)(int) = nullptr;
static void (*g_setWantedLevel)(void*, int) = nullptr;
static void (*g_setGameClock)(unsigned char, unsigned char, unsigned char) = nullptr;
static unsigned char* g_clockH = nullptr, *g_clockM = nullptr, *g_clockDays = nullptr;
static void (*g_forceWeatherNow)(short) = nullptr;
static void (*g_releaseWeather)() = nullptr;
static float* g_timeScale = nullptr;
static float* g_carDensity = nullptr, *g_pedDensity = nullptr;
// pemain, senjata, skin, warna
static void* (*g_findPlayerPed)(int) = nullptr;
static void* (*g_findPlayerVehicle)(int, bool) = nullptr;
static unsigned char* g_players = nullptr;   // CWorld::Players (CPlayerInfo 0x1d8 byte)
static unsigned char* g_playerInFocus = nullptr;
static void (*g_requestModel)(int, int) = nullptr;
static void (*g_requestSpecial)(int, const char*, int) = nullptr;
static void (*g_loadAllRequested)(bool) = nullptr;
static void (*g_setModelDeletable)(int) = nullptr;
static unsigned char* g_streamInfo = nullptr; // CStreaming::ms_aInfoForModel (20 byte/model, status muat di +0x10)
static int  (*g_giveWeapon)(void*, int, unsigned, bool) = nullptr;
static void (*g_setCurrentWeapon)(void*, int) = nullptr;
static void (*g_rebuildPlayer)(void*, bool) = nullptr;
static unsigned char* g_colourTable = nullptr; // CVehicleModelInfo::ms_vehicleColourTable (RGBA x 128)

// Offset struct 64-bit (dicek dari disassembly libGTASA 2.10)
enum {
    PI_SIZE = 0x1d8, PI_MONEY = 0xf0,              // CPlayerInfo, dipakai MoneyArmourHealthCheat
    PED_MODEL = 0x32, PED_ANIMGROUP = 0x630,       // perintah skrip 09C7 (ganti model pemain)
    VT_SETMODEL = 6, VT_DELETERW = 9,              // slot vtable CEntity::SetModelIndex / DeleteRwObject
    VEH_COLOR1 = 0x574, VEH_COLOR2 = 0x575,        // CVehicle warna utama/kedua
    SI_STRIDE = 20, SI_LOADSTATE = 0x10,           // CStreamingInfo
    MODEL_SPECIAL_A = 299, MODEL_SPECIAL_B = 298,  // slot karakter khusus 10 & 9 (dipakai bergantian)
};

static const char* const kCheatFnNames[100] = {
    "WeaponCheat1", "WeaponCheat2", "WeaponCheat3", "WeaponCheat4", "TimeTravelCheat", "ScriptBypassCheat",
    "ShowMappingsCheat", "TogglePlayerInvincibility", "ToggleShowTapToTarget", "ToggleShowTargeting",
    "MoneyArmourHealthCheat", "WantedLevelUpCheat", "WantedLevelDownCheat", "SunnyWeatherCheat",
    "ExtraSunnyWeatherCheat", "CloudyWeatherCheat", "RainyWeatherCheat", "FoggyWeatherCheat", nullptr,
    "FastTimeCheat", "SlowTimeCheat", "MayhemCheat", "EverybodyAttacksPlayerCheat", nullptr, "TankCheat",
    "StockCarCheat", "StockCar2Cheat", "StockCar3Cheat", "StockCar4Cheat", "HearseCheat", "LovefistCheat",
    "TrashmasterCheat", "GolfcartCheat", "BlowUpCarsCheat", nullptr, nullptr, "SuicideCheat", nullptr, nullptr,
    "PinkCarsCheat", "BlackCarsCheat", nullptr, nullptr, "FatCheat", "MuscleCheat", "TheGamblerCheat", "SkinnyCheat",
    "ElvisLivesCheat", "VillagePeopleCheat", "BeachPartyCheat", "GangsCheat", "GangLandCheat", "NinjaCheat",
    "LoveConquersAllCheat", "AllCarsAreShitCheat", "AllCarsAreGreatCheat", nullptr, nullptr, "FlyboyCheat",
    "VortexCheat", nullptr, nullptr, nullptr, "MidnightCheat", "DuskCheat", "StormCheat", "SandstormCheat",
    "PredatorCheat", nullptr, nullptr, nullptr, "ParachuteCheat", "JetpackCheat", "NotWantedCheat", "WantedCheat",
    nullptr, nullptr, "RiotCheat", "FunhouseCheat", "AdrenalineCheat", nullptr, "DrivebyCheat", nullptr,
    "CountrysideInvasionCheat", nullptr, nullptr, nullptr, nullptr, nullptr, "StaminaCheat", "WeaponSkillsCheat",
    "VehicleSkillsCheat", "ApacheCheat", "QuadCheat", "TankerCheat", "DozerCheat", "StuntPlaneCheat",
    "MonsterTruckCheat", nullptr, nullptr,
};

static void ResolveGame()
{
    g_cheatActive = (bool*)SymM("CCheat", "m_aCheatsActive", "");
    g_cheatFuncs  = (VoidFn*)SymM("CCheat", "m_aCheatFunctions", "");
    int named = 0;
    for (int i = 0; i < 100; i++)
        if (kCheatFnNames[i] && (g_named[i] = (VoidFn)SymM("CCheat", kCheatFnNames[i], "v"))) named++;
    g_healthCheat = (VoidFn)SymM("CCheat", "HealthCheat", "v");

    const char* veh[] = { "_ZN6CCheat12VehicleCheatEi", "_ZN6CCheat12VehicleCheatE8eModelID", "_ZN6CCheat12VehicleCheatEj" };
    g_vehicleCheat = (void(*)(int))FirstSym(veh, 3);

    const char* fpw[] = { "_Z16FindPlayerWantedi", "_Z16FindPlayerWantedv" };
    g_findPlayerWanted = (void*(*)(int))FirstSym(fpw, 2);
    g_setWantedLevel = (void(*)(void*, int))SymM("CWanted", "SetWantedLevel", "i");
    g_setGameClock = (void(*)(unsigned char, unsigned char, unsigned char))SymM("CClock", "SetGameClock", "hhh");
    g_clockH    = (unsigned char*)SymM("CClock", "ms_nGameClockHours", "");
    g_clockM    = (unsigned char*)SymM("CClock", "ms_nGameClockMinutes", "");
    g_clockDays = (unsigned char*)SymM("CClock", "ms_nGameClockDays", "");

    const char* fw[] = { "_ZN8CWeather15ForceWeatherNowEs", "_ZN8CWeather15ForceWeatherNowE12eWeatherType", "_ZN8CWeather15ForceWeatherNowEt" };
    g_forceWeatherNow = (void(*)(short))FirstSym(fw, 3);
    g_releaseWeather = (void(*)())SymM("CWeather", "ReleaseWeather", "v");

    g_timeScale  = (float*)SymM("CTimer", "ms_fTimeScale", "");
    g_carDensity = (float*)SymM("CCarCtrl", "CarDensityMultiplier", "");
    g_pedDensity = (float*)SymM("CPopulation", "PedDensityMultiplier", "");

    g_findPlayerPed     = (void*(*)(int))Sym("_Z13FindPlayerPedi");
    g_findPlayerVehicle = (void*(*)(int, bool))Sym("_Z17FindPlayerVehicleib");
    g_players       = (unsigned char*)SymM("CWorld", "Players", "");
    g_playerInFocus = (unsigned char*)SymM("CWorld", "PlayerInFocus", "");
    g_requestModel     = (void(*)(int, int))SymM("CStreaming", "RequestModel", "ii");
    g_requestSpecial   = (void(*)(int, const char*, int))SymM("CStreaming", "RequestSpecialModel", "iPKci");
    g_loadAllRequested = (void(*)(bool))SymM("CStreaming", "LoadAllRequestedModels", "b");
    g_setModelDeletable = (void(*)(int))SymM("CStreaming", "SetModelIsDeletable", "i");
    g_streamInfo       = (unsigned char*)SymM("CStreaming", "ms_aInfoForModel", "");
    g_giveWeapon       = (int(*)(void*, int, unsigned, bool))Sym("_ZN4CPed10GiveWeaponE11eWeaponTypejb");
    g_setCurrentWeapon = (void(*)(void*, int))Sym("_ZN4CPed16SetCurrentWeaponE11eWeaponType");
    g_rebuildPlayer    = (void(*)(void*, bool))Sym("_ZN8CClothes13RebuildPlayerEP10CPlayerPedb");
    g_colourTable      = (unsigned char*)SymM("CVehicleModelInfo", "ms_vehicleColourTable", "");

    Tp_Resolve(Sym);
    CmLog("[Simbol] teleport: %s", Tp_LogStatus());
    Extra_Resolve(Sym);
    Extra_LogStatus();

    int fromTable = 0;
    if (g_cheatFuncs) for (int i = 0; i < 100; i++) if (g_cheatFuncs[i]) fromTable++;
    CmLog("[Simbol] cheatAktif %s, tabelFungsi %s (%d fungsi), fungsiBernama %d, perbaiki %s, spawn %s, wanted %s/%s",
          g_cheatActive ? "ada" : "-", g_cheatFuncs ? "ada" : "-", fromTable, named, g_healthCheat ? "ada" : "-",
          g_vehicleCheat ? "ada" : "-", g_findPlayerWanted ? "ada" : "-", g_setWantedLevel ? "ada" : "-");
    CmLog("[Simbol] jam %s (%s), cuaca %s/%s, waktu %s, lalu lintas %s/%s",
          g_setGameClock ? "ada" : "-", g_clockH ? "variabel ada" : "variabel -",
          g_forceWeatherNow ? "ada" : "-", g_releaseWeather ? "ada" : "-", g_timeScale ? "ada" : "-",
          g_carDensity ? "ada" : "-", g_pedDensity ? "ada" : "-");
    CmLog("[Simbol] pemain %s/%s, uang %s, model %s/%s/%s/%s, senjata %s/%s, skin CJ %s, warna %s",
          g_findPlayerPed ? "ada" : "-", g_findPlayerVehicle ? "ada" : "-", g_players && g_playerInFocus ? "ada" : "-",
          g_requestModel ? "ada" : "-", g_requestSpecial ? "ada" : "-", g_loadAllRequested ? "ada" : "-",
          g_streamInfo ? "ada" : "-", g_giveWeapon ? "ada" : "-", g_setCurrentWeapon ? "ada" : "-",
          g_rebuildPlayer ? "ada" : "-", g_colourTable ? "ada" : "-");
}

// Fungsi cheat ke-i: tabel game dulu (sama persis dengan saat kode cheat diketik), nama sebagai cadangan
static VoidFn CheatFn(int i)
{
    if (i < 0 || i >= 100) return nullptr;
    if (g_cheatFuncs && g_cheatFuncs[i]) return g_cheatFuncs[i];
    return g_named[i];
}

// State fitur Dunia (dijaga tiap frame di thread game)
static volatile bool g_freeze = false;
static unsigned char g_freezeH = 12, g_freezeM = 0;
static volatile int g_speedPct = 100, g_trafficPct = 100, g_pedPct = 100;
static volatile bool g_speedDirty = false, g_trafficDirty = false, g_pedDirty = false;

static bool CanLoadModels() { return g_requestModel && g_loadAllRequested && g_streamInfo; }

bool Backend_Available(int id)
{
    if (IsGameCheat(id)) {
        int i = id - C_GC;
        if (CheatFn(i)) return true;
        return kCheats[i].toggle && g_cheatActive;     // cheat yang cuma berupa flag
    }
    switch (id) {
    case C_MINUTE:  return g_setGameClock || (g_clockH && g_clockM);
    case C_PEDDENS: return g_pedDensity != nullptr;
    }
    if (IsShaderSetting(id) || (id >= C_SH_GROUP && id <= C_SH_RETRY)) return ShaderLink_Available(id);
    if (Extra_Handles(id)) return Extra_Available(id);
    switch (id) {
    case C_WANTED:  return g_findPlayerWanted && g_setWantedLevel;
    case C_MONEY:   return g_players && g_playerInFocus;
    case C_SKIN:    return g_findPlayerPed && g_findPlayerVehicle && CanLoadModels() && g_requestSpecial;
    case C_GIVEWEAP: return g_findPlayerPed && g_giveWeapon && CanLoadModels();
    case C_COLOR1: case C_COLOR2: return g_findPlayerVehicle != nullptr;
    case C_REPAIR:  return g_healthCheat != nullptr;
    case C_HOUR:    return g_setGameClock || (g_clockH && g_clockM);
    case C_FREEZE:  return g_clockH && g_clockM;
    case C_WEATHER: return g_forceWeatherNow != nullptr;
    case C_SPEED:   return g_timeScale != nullptr;
    case C_TRAFFIC: return g_carDensity != nullptr;
    case C_TP_WAYPOINT: return Tp_CanTeleport() && Tp_HasWaypoint();
    case C_TP_PLACE: case C_TP_SAVE: case C_TP_LOAD: return Tp_CanTeleport();
    }
    return false;
}

bool Backend_GetToggle(int id)
{
    if (id == C_FREEZE) return g_freeze;
    if (IsShaderSetting(id)) return ShaderLink_Toggle(id);
    if (Extra_Handles(id)) return Extra_GetToggle(id);
    return IsGameCheat(id) && g_cheatActive && g_cheatActive[id - C_GC];
}

int Backend_LiveChoice(int id, int sel)
{
    if (id == C_HOUR && g_clockH && *g_clockH < 24) return *g_clockH;
    if (id == C_MINUTE && g_clockM && *g_clockM < 60) return *g_clockM / 5;
    if (Extra_Handles(id)) return Extra_LiveChoice(id, sel);
    return sel;
}

bool Backend_Swatch(int id, int value, float rgb[3])
{
    if ((id != C_COLOR1 && id != C_COLOR2) || !g_colourTable || value < 0 || value > 127) return false;
    const unsigned char* c = g_colourTable + value * 4;
    rgb[0] = c[0] / 255.0f; rgb[1] = c[1] / 255.0f; rgb[2] = c[2] / 255.0f;
    return true;
}

// Antrean aksi: sentuhan (thread input) -> dijalankan di thread game
struct Act { int id, val; };
static Act g_queue[64];
static int g_qHead = 0, g_qTail = 0;
static pthread_mutex_t g_qLock = PTHREAD_MUTEX_INITIALIZER;

void Backend_Post(int id, int value)
{
    pthread_mutex_lock(&g_qLock);
    if (IsShaderSetting(id))   // penggeser: nilai yang belum dijalankan cukup diganti
        for (int i = g_qHead; i != g_qTail; i = (i + 1) % 64)
            if (g_queue[i].id == id) { g_queue[i].val = value; pthread_mutex_unlock(&g_qLock); return; }
    int next = (g_qTail + 1) % 64;
    if (next != g_qHead) { g_queue[g_qTail] = { id, value }; g_qTail = next; }
    pthread_mutex_unlock(&g_qLock);
}

static void SetWanted(int lvl)
{
    if (!g_findPlayerWanted || !g_setWantedLevel) return;
    void* w = g_findPlayerWanted(-1);
    if (w) g_setWantedLevel(w, lvl);
}

static bool ModelLoaded(int model) { return g_streamInfo && g_streamInfo[model * SI_STRIDE + SI_LOADSTATE] == 1; }

// Muat model seperti kode cheat game: RequestModel(model, GAME_REQUIRED) + LoadAllRequestedModels(false)
static bool LoadModel(int model)
{
    if (!CanLoadModels()) return false;
    if (!ModelLoaded(model)) { g_requestModel(model, 2); g_loadAllRequested(false); }
    return ModelLoaded(model);
}


static void GiveWeapon(int type)
{
    const WeapDef* w = nullptr;
    for (int i = 0; i < kWeaponCount; i++) if (kWeapons[i].type == type) w = &kWeapons[i];
    void* ped = g_findPlayerPed ? g_findPlayerPed(-1) : nullptr;
    if (!w || !ped) return;
    if (!LoadModel(w->model)) { UI_Toast("Model %s gagal dimuat", w->name); CmLog("[Senjata] model %d gagal dimuat", w->model); return; }
    g_giveWeapon(ped, w->type, (unsigned)w->ammo, true);
    if (w->type == 39 && LoadModel(kDetonatorModel)) {          // satchel butuh detonator
        g_giveWeapon(ped, kDetonatorType, 1, true);
        g_setModelDeletable(kDetonatorModel);
    }
    if (g_setCurrentWeapon) g_setCurrentWeapon(ped, w->type);
    g_setModelDeletable(w->model);   // tetap dipakai selama dipegang (refcount), boleh dibuang setelahnya
    UI_Toast("%s diberikan", w->name);
}

// Ganti skin persis seperti perintah skrip 09C7 game: DeleteRwObject, model = -1, SetModelIndex, grup animasi dikembalikan
static void SetSkin(int id)
{
    void* ped = g_findPlayerPed ? g_findPlayerPed(-1) : nullptr;
    if (!ped) return;
    if (g_findPlayerVehicle && g_findPlayerVehicle(-1, false)) { UI_Toast("Turun dari kendaraan dulu"); return; }
    const SpecialSkin* sp = FindSpecialSkin(id);
    int model = id;
    if (sp) {
        // karakter cerita: muat ke slot khusus yang sedang TIDAK dipakai pemain
        short cur = *(short*)((unsigned char*)ped + PED_MODEL);
        model = cur == MODEL_SPECIAL_A ? MODEL_SPECIAL_B : MODEL_SPECIAL_A;
        g_requestSpecial(model, sp->dff, 2);
        g_loadAllRequested(false);
        if (!ModelLoaded(model)) { UI_Toast("Skin %s gagal dimuat", sp->name); CmLog("[Skin] %s gagal dimuat ke slot %d", sp->dff, model); return; }
    } else if (id != 0 && !LoadModel(id)) {
        UI_Toast("Skin %d gagal dimuat", id); CmLog("[Skin] model %d gagal dimuat", id); return;
    }
    unsigned char* p = (unsigned char*)ped;
    void** vt = *(void***)ped;
    int animGroup = *(int*)(p + PED_ANIMGROUP);
    ((void(*)(void*))vt[VT_DELETERW])(ped);
    *(short*)(p + PED_MODEL) = -1;
    ((void(*)(void*, unsigned))vt[VT_SETMODEL])(ped, (unsigned)model);
    *(int*)(p + PED_ANIMGROUP) = animGroup;
    if (id == 0 && g_rebuildPlayer) g_rebuildPlayer(ped, false);   // CJ: pakaian dibangun ulang
    if (id != 0) g_setModelDeletable(model);
    UI_Toast("Skin: %s", sp ? sp->name : (id == 0 ? "CJ" : kSkinModels[id]));
    CmLog("[Skin] %d -> model %d", id, model);
}

static void PaintVehicle(int which, int colour)
{
    unsigned char* v = g_findPlayerVehicle ? (unsigned char*)g_findPlayerVehicle(-1, false) : nullptr;
    if (!v) { UI_Toast("Naik kendaraan dulu"); return; }
    if (colour < 0 || colour > 127) return;
    v[which == 0 ? VEH_COLOR1 : VEH_COLOR2] = (unsigned char)colour;
    UI_Toast("Warna %s: %d", which == 0 ? "utama" : "kedua", colour);
}

static void AddMoney(int amount)
{
    if (!g_players || !g_playerInFocus) return;
    int* money = (int*)(g_players + *g_playerInFocus * PI_SIZE + PI_MONEY);
    long long m = (long long)*money + amount;
    if (m > 999999999) m = 999999999;
    *money = (int)m;
    UI_Toast("Uang: $%d", *money);
}

// Cheat bawaan game ke-i, diterapkan sama seperti game saat kodenya diketik:
// ada fungsinya -> panggil; tidak ada -> balik flag m_aCheatsActive[i]
static void RunGameCheat(int i)
{
    VoidFn fn = CheatFn(i);
    if (fn) fn();
    else if (g_cheatActive && kCheats[i].toggle) g_cheatActive[i] = !g_cheatActive[i];
    else return;
    if (i == GC_NEVERWANTED && g_cheatActive && g_cheatActive[i]) SetWanted(0);
    if (kCheats[i].toggle && g_cheatActive) UI_Toast("%s - %s", g_cheatActive[i] ? "AKTIF" : "MATI", kCheats[i].label);
    else UI_Toast("%s", kCheats[i].label);
    CmLog("[Cheat] #%d %s%s", i, kCheats[i].label, fn ? "" : " (flag)");
}

// ============================ Teleport ============================
// Lokasi: label zona navigasi game (info.zon) -> pusat zona, tanah dicari dari atas. Grove Street: koordinat tetap.
struct TpPlace { const char* name; const char* zone; float x, y; };
static const TpPlace kTpPlaces[] = {
    { "Grove Street", nullptr, 2495.0f, -1687.0f },
    { "Pershing Square", "PER1", 0, 0 },
    { "Downtown Los Santos", "LDT1a", 0, 0 },
    { "Vinewood", "VIN1a", 0, 0 },
    { "Chinatown", "CHINA", 0, 0 },
    { "Downtown San Fierro", "SFDWT1", 0, 0 },
    { "The Strip", "STRIP2", 0, 0 },
    { "Caligula's Palace", "CALI1", 0, 0 },
    { "Four Dragons", "DRAG", 0, 0 },
    { "Old Venturas Strip", "OVS", 0, 0 },
};
static const int kTpPlaceCount = (int)(sizeof(kTpPlaces) / sizeof(kTpPlaces[0]));

static void (*Process_orig)() = nullptr;

static void TpReport(int r, const char* where, const TpVec& p)
{
    if (r == TP_OK) { UI_Toast("Tiba di %s", where); CmLog("[Teleport] %s -> %.1f %.1f %.1f", where, p.x, p.y, p.z); }
    else { UI_Toast("%s", Tp_Error(r)); CmLog("[Teleport] %s gagal: %s", where, Tp_Error(r)); }
}

static void RunTeleport(int id, int val)
{
    TpVec p, landed;
    switch (id) {
    case C_TP_WAYPOINT:
        if (!Tp_Waypoint(&p)) { UI_Toast("Belum ada tanda di peta (pasang di peta jeda)"); return; }
        TpReport(Tp_Go(p, TP_GROUND, &landed), "tanda peta", landed);
        break;
    case C_TP_PLACE: {
        if (val < 0 || val >= kTpPlaceCount) return;
        const TpPlace& pl = kTpPlaces[val];
        if (pl.zone) {
            if (!Tp_ZoneCenter(pl.zone, &p)) { UI_Toast("Zona %s tidak ditemukan", pl.zone); CmLog("[Teleport] zona %s tidak ada", pl.zone); return; }
        } else { p.x = pl.x; p.y = pl.y; p.z = 0; }
        TpReport(Tp_Go(p, TP_GROUND, &landed), pl.name, landed);
        break;
    }
    case C_TP_SAVE:
        if (val < 0 || val >= 5) return;
        if (!Tp_PlayerPos(&p)) { UI_Toast("Posisi pemain tidak terbaca"); return; }
        g_slot[val] = p; g_slotSet[val] = true;
        WriteIni();
        UI_Toast("Posisi disimpan ke slot %d", val + 1);
        CmLog("[Teleport] slot %d = %.1f %.1f %.1f", val + 1, p.x, p.y, p.z);
        break;
    case C_TP_LOAD: {
        if (val < 0 || val >= 5) return;
        if (!g_slotSet[val]) { UI_Toast("Slot %d masih kosong", val + 1); return; }
        char where[16]; snprintf(where, sizeof(where), "slot %d", val + 1);
        TpReport(Tp_Go(g_slot[val], TP_EXACT, &landed), where, landed);
        break;
    }
    }
}

static void RunQueue();
// Awal frame game (CGame::Process): aksi menu dijalankan di sini (muat model/area aman, sebelum dunia diproses)
static void Process_hook()
{
    RunQueue();
    Extra_Tick();
    Process_orig();
}

static void Exec(int id, int val)
{
    if (id == C_TP_WAYPOINT || id == C_TP_PLACE || id == C_TP_SAVE || id == C_TP_LOAD) { RunTeleport(id, val); return; }
    if (IsGameCheat(id)) { RunGameCheat(id - C_GC); return; }
    if (IsShaderSetting(id) || (id >= C_SH_GROUP && id <= C_SH_RETRY)) { ShaderLink_Exec(id, val); return; }
    if (Extra_Handles(id)) { Extra_Exec(id, val); return; }
    switch (id) {
    case C_WANTED:
        SetWanted(val);
        UI_Toast("Tingkat dicari: %d bintang", val);
        break;
    case C_MONEY:    AddMoney(val); break;
    case C_SKIN:     SetSkin(val); break;
    case C_GIVEWEAP: GiveWeapon(val); break;
    case C_COLOR1:   PaintVehicle(0, val); break;
    case C_COLOR2:   PaintVehicle(1, val); break;
    case C_MINUTE: {
        unsigned char h = g_clockH ? *g_clockH : 12, m = (unsigned char)(val * 5);
        if (g_setGameClock) g_setGameClock(h, m, g_clockDays ? *g_clockDays : 1);
        else if (g_clockH && g_clockM) *g_clockM = m;
        g_freezeH = h; g_freezeM = m;
        UI_Toast("Jam %02d:%02d", h, m);
        break;
    }
    case C_PEDDENS:
        g_pedPct = val; g_pedDirty = true;
        UI_Toast("Pejalan kaki: %d%%", val);
        break;
    case C_REPAIR:
        if (g_healthCheat) { g_healthCheat(); UI_Toast("Kendaraan diperbaiki, darah penuh"); }
        break;
    case C_HOUR:
        if (g_setGameClock) g_setGameClock((unsigned char)val, 0, g_clockDays ? *g_clockDays : 1);
        else if (g_clockH && g_clockM) { *g_clockH = (unsigned char)val; *g_clockM = 0; }
        g_freezeH = (unsigned char)val; g_freezeM = 0;
        UI_Toast("Jam %02d:00", val);
        break;
    case C_FREEZE:
        g_freeze = !g_freeze;
        if (g_freeze && g_clockH && g_clockM) { g_freezeH = *g_clockH; g_freezeM = *g_clockM; }
        UI_Toast("Bekukan waktu: %s", g_freeze ? "AKTIF" : "MATI");
        break;
    case C_WEATHER:
        if (val < 0) { if (g_releaseWeather) g_releaseWeather(); }
        else if (g_forceWeatherNow) g_forceWeatherNow((short)val);
        UI_Toast("Cuaca: %s", val < 0 ? "normal" : (val < 23 ? kWeatherNames[val] : "?"));
        break;
    case C_SPEED:
        g_speedPct = val; g_speedDirty = true;
        UI_Toast(val == 100 ? "Kecepatan game normal" : "Kecepatan game %.2gx", val / 100.0f);
        break;
    case C_TRAFFIC:
        g_trafficPct = val; g_trafficDirty = true;
        UI_Toast("Lalu lintas: %d%%", val);
        break;
    }
}

// Jalankan antrean aksi menu (di thread game)
static void RunQueue()
{
    for (;;) {
        pthread_mutex_lock(&g_qLock);
        if (g_qHead == g_qTail) { pthread_mutex_unlock(&g_qLock); break; }
        Act a = g_queue[g_qHead]; g_qHead = (g_qHead + 1) % 64;
        pthread_mutex_unlock(&g_qLock);
        Exec(a.id, a.val);
    }
}

// ============================ SAUtils ============================
#if HAVE_SAUTILS
static ISAUtils* sautils = nullptr;
static CWidgetButton* g_widget = nullptr;
static bool g_widgetPrev = false;

static void OnWidgetsCreate()
{
    // widget tanpa gambar tidak terlihat sama sekali: ikonnya dimuat dulu, kalau gagal tombol sendiri yang dipakai
    g_widget = nullptr;
    g_ui.ownButton = true;
    void* tex = access(g_iconPath, F_OK) == 0 ? sautils->LoadRwTextureFromPNG(g_iconPath) : nullptr;
    if (!tex) { CmLog("[SAUtils] Ikon tidak bisa dimuat (%s), pakai tombol sendiri", g_iconPath); return; }
    int id = sautils->FindFreeWidgetId();
    g_widget = id >= 0 ? sautils->CreateWidget(id, g_wX, g_wY, g_wScale, nullptr) : nullptr;
    if (!g_widget) { CmLog("[SAUtils] Widget gagal dibuat, pakai tombol sendiri"); return; }
    sautils->SetWidgetIcon(g_widget, (uintptr_t)tex);
    g_ui.ownButton = false;
    CmLog("[SAUtils] Widget #%d dibuat", id);
}

static void PollWidget()
{
    if (!g_widget) return;
    bool t = sautils->GetWidgetState(g_widget, (eWidgetState)0 /* Touched */);
    if (t && !g_widgetPrev) UI_ToggleOpen();
    g_widgetPrev = t;
}
#endif

// ============================ Hook ============================
static volatile double g_lastTick = -10;

// Tiap frame di thread game (Render2dStuff): jalankan antrean + jaga fitur Dunia
static void (*Render2dStuff_orig)() = nullptr;
static void Render2dStuff_hook()
{
    g_lastTick = Now();
    if (!Process_orig) { RunQueue(); Extra_Tick(); }   // cadangan kalau hook CGame::Process gagal
    if (g_freeze && g_clockH && g_clockM) { *g_clockH = g_freezeH; *g_clockM = g_freezeM; }
    if (g_timeScale && (g_speedPct != 100 || g_speedDirty)) { *g_timeScale = g_speedPct / 100.0f; g_speedDirty = false; }
    if (g_trafficPct != 100 || g_trafficDirty) {
        if (g_carDensity) *g_carDensity = g_trafficPct / 100.0f;
        g_trafficDirty = false;
    }
    if (g_pedPct != 100 || g_pedDirty) {
        if (g_pedDensity) *g_pedDensity = g_pedPct / 100.0f;
        g_pedDirty = false;
    }
#if HAVE_SAUTILS
    if (sautils) PollWidget();
#endif
    Render2dStuff_orig();
}

// Sentuhan layar: type 2 = turun, 3 = geser, 1 = angkat
static void (*Touch_orig)(int, int, int, int) = nullptr;
static void Touch_hook(int type, int finger, int x, int y)
{
    if (UI_Touch(type, finger, (float)x, (float)y)) return; // dipakai menu, tidak diteruskan ke game
    Touch_orig(type, finger, x, y);
}

// eglSwapBuffers: gambar overlay tepat sebelum frame ditampilkan (thread render, konteks GL aktif)
static unsigned (*Swap_orig)(void*, void*) = nullptr;
static void* (*p_eglGetCurrentContext)() = nullptr;
static unsigned (*p_eglQuerySurface)(void*, void*, int, int*) = nullptr;
static void* g_lastCtx = nullptr;

static unsigned Swap_hook(void* dpy, void* surf)
{
    void* ctx = p_eglGetCurrentContext ? p_eglGetCurrentContext() : nullptr;
    if (ctx && ctx != g_lastCtx) { if (g_lastCtx) CmLog("Konteks GL baru, resource dibuat ulang"); g_lastCtx = ctx; UI_ResetGL(); }
    int w = 0, h = 0;
    if (ctx && p_eglQuerySurface) {
        p_eglQuerySurface(dpy, surf, 0x3057 /*EGL_WIDTH*/, &w);
        p_eglQuerySurface(dpy, surf, 0x3056 /*EGL_HEIGHT*/, &h);
        bool active = Now() - g_lastTick < 0.5;   // hanya saat sedang main (bukan di menu utama/pause)
        UI_Render(w, h, active);
    }
    return Swap_orig(dpy, surf);
}

extern "C" void OnModLoad()
{
    ResolvePaths();
    remove(g_logPath);
    LoadIni();
    UI_ConfigLoaded();
    CmLog("CheatMenu 1.4.1 | INI: %s", g_iniPath);

    g_hGame = aml->GetLibHandle("libGTASA.so");
    if (!g_hGame) { CmLog("libGTASA.so tidak ditemukan"); return; }
    ResolveGame();

    // Tombol pembuka
    g_ui.ownButton = true;
#if HAVE_SAUTILS
    sautils = (ISAUtils*)GetInterface("SAUtils");
    if (sautils && g_widgetButton) {
        sautils->AddOnWidgetsCreateListener(OnWidgetsCreate);
        CmLog("[Tombol] WidgetButton=1, widget SAUtils dibuat saat HUD siap");
    } else CmLog("[Tombol] tombol melayang sendiri di %.2f, %.2f (SAUtils %s)", g_ui.btnX, g_ui.btnY, sautils ? "ada" : "tidak ada");
#else
    CmLog("[SAUtils] Dibangun tanpa isautils.h, pakai tombol melayang sendiri");
#endif

    void* r2d = Sym("_Z13Render2dStuffv");
    if (r2d) aml->Hook(r2d, (void*)Render2dStuff_hook, (void**)&Render2dStuff_orig);
    CmLog("Hook frame game (Render2dStuff): %s", Render2dStuff_orig ? "OK" : "GAGAL - cheat tidak akan jalan");

    void* proc = Sym("_ZN5CGame7ProcessEv");
    if (proc) aml->Hook(proc, (void*)Process_hook, (void**)&Process_orig);
    CmLog("Hook proses game (CGame::Process): %s", Process_orig ? "OK" : "GAGAL - aksi dijalankan saat menggambar");

    void* touch = Sym("_Z14AND_TouchEventiiii");
    if (touch) aml->Hook(touch, (void*)Touch_hook, (void**)&Touch_orig);
    CmLog("Hook sentuhan (AND_TouchEvent): %s", Touch_orig ? "OK" : "GAGAL - menu tidak bisa disentuh");

    void* egl = dlopen("libEGL.so", RTLD_NOW);
    void* swap = egl ? dlsym(egl, "eglSwapBuffers") : nullptr;
    p_eglGetCurrentContext = egl ? (void*(*)())dlsym(egl, "eglGetCurrentContext") : nullptr;
    p_eglQuerySurface = egl ? (unsigned(*)(void*, void*, int, int*))dlsym(egl, "eglQuerySurface") : nullptr;
    if (swap) aml->Hook(swap, (void*)Swap_hook, (void**)&Swap_orig);
    CmLog("Hook gambar (eglSwapBuffers): %s", Swap_orig ? "OK" : "GAGAL - menu tidak tampil");

    for (int id = 0; id < C_GC; id++)
        if (id <= C_TP_LOAD && !IsLocalItem(id) && !Backend_Available(id)) CmLog("Item #%d tidak tersedia (simbol tidak ditemukan)", id);
    int gcOk = 0;
    for (int i = 0; i < 100; i++) {
        if (Backend_Available(C_GAMECHEAT(i))) gcOk++;
        else CmLog("Cheat #%d (%s) tidak tersedia", i, kCheats[i].label);
    }
    CmLog("Cheat bawaan game tersedia: %d/100", gcOk);
}
