// CheatMenu 1.3 - fitur tambahan. Lihat extra.h.
// Offset struct arm64 dari DWARF libGTASA 2.10 (potongan gtasa-android-matching):
//   CPed: model 0x32, m_pPlayerData 0x540, m_nHealth 0x6AC, m_nMaxHealth 0x6B0, m_nArmour 0x6B4,
//         m_WeaponSlots 0x730 (13 x CWeapon 0x20), m_nCurrentWeapon 0x8DC
//   CWeapon: tipe 0x00, peluru di magasin 0x08, peluru total 0x0C
//   CPlayerPedData: m_nDrunkenness 0x54;  CWanted: m_WantedLevel 0x2C
//   CVehicle: bendera 0x568 (bit 4 mesin menyala), jenis 0x738 (0 mobil, 2 quad, 3 heli, 4 pesawat, 5 perahu,
//             6 kereta, 9 motor, 10 sepeda, 11 trailer)
//   CWeaponInfo (aWeaponInfo[80], 0x70): jangkauan bidik 0x04, jangkauan 0x08, bendera 0x18, magasin 0x20 (int16),
//             kerusakan 0x22 (int16), akurasi 0x38, sebaran 0x68; fireType 0x00 (0 = jarak dekat)
//   CShopping::ms_prices[300] (ItemPrice 24 byte): key 0, harga 4, extra1/modelKey 8, extra2/type 12, nameTag 16
//   CPool: objek 0x00, bendera 0x08 (bit 7 kosong, bit 0-6 id), ukuran 0x10
#include "extra.h"
#include "scm.h"
#include "ui.h"
#include "gamedata.h"
#include "armdata.h"
#include "teleport.h"
#include "extradata.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <math.h>

void CmLog(const char* fmt, ...);

// ============================================================ opcode yang dipakai (perintah skrip SA)
enum : uint16_t {
    OP_DELETE_CHAR = 0x009B, OP_CREATE_CAR = 0x00A5, OP_DELETE_CAR = 0x00A6, OP_GET_CAR_COORDS = 0x00AA, OP_IS_CHAR_IN_ANY_CAR = 0x00DF,
    OP_CREATE_CHAR_INSIDE_CAR = 0x0129, OP_GET_CHAR_HEADING = 0x0172, OP_GET_CAR_HEADING = 0x0174,
    OP_SET_CAR_HEADING = 0x0175, OP_SET_PLAYER_CONTROL = 0x01B4, OP_MARK_CHAR_NO_LONGER_NEEDED = 0x01C2,
    OP_MARK_CAR_NO_LONGER_NEEDED = 0x01C3, OP_GET_MAX_PASSENGERS = 0x01EA, OP_GET_PLAYER_CHAR = 0x01F5,
    OP_LOCK_CAR_DOORS = 0x020A, OP_SET_CAR_HEALTH = 0x0224, OP_SET_ANIM_GROUP = 0x0245, OP_REQUEST_MODEL = 0x0247,
    OP_HAS_MODEL_LOADED = 0x0248, OP_MARK_MODEL_NO_LONGER_NEEDED = 0x0249, OP_SET_CAR_PROOFS = 0x02AC,
    OP_LOAD_CUTSCENE = 0x02E4, OP_START_CUTSCENE = 0x02E7, OP_HAS_CUTSCENE_FINISHED = 0x02E9,
    OP_CLEAR_CUTSCENE = 0x02EA, OP_RESTORE_CAMERA_JUMPCUT = 0x02EB, OP_EXPLODE_CHAR_HEAD = 0x0321,
    OP_SET_PLAYER_NEVER_TIRED = 0x0330, OP_SET_CHAR_VISIBLE = 0x0337, OP_SET_CAR_VISIBLE = 0x0338,
    OP_ADD_ARMOUR = 0x035F, OP_WARP_INTO_CAR = 0x036A, OP_SET_CAMERA_BEHIND_PLAYER = 0x0373,
    OP_LOAD_ALL_MODELS_NOW = 0x038B, OP_FREEZE_ONSCREEN_TIMER = 0x0396, OP_STORE_CAR_CHAR_IS_IN = 0x03C0,
    OP_ACTIVATE_SAVE_MENU = 0x03D8, OP_LAUNCH_MISSION = 0x0417, OP_WARP_INTO_CAR_AS_PASSENGER = 0x0430,
    OP_IS_PASSENGER_SEAT_FREE = 0x0431, OP_FAIL_CURRENT_MISSION = 0x045C, OP_GET_DRIVER_OF_CAR = 0x046C,
    OP_GET_CURRENT_CHAR_WEAPON = 0x0470, OP_REMOVE_ALL_CHAR_WEAPONS = 0x048F, OP_SET_CAR_FORWARD_SPEED = 0x04BA,
    OP_SET_AREA_VISIBLE = 0x04BB, OP_GET_OFFSET_FROM_CHAR = 0x04C4, OP_REQUEST_ANIMATION = 0x04ED,
    OP_HAS_ANIMATION_LOADED = 0x04EE, OP_REMOVE_ANIMATION = 0x04EF, OP_SET_PLAYER_DRUNKENNESS = 0x052C, OP_SET_CAN_BURST_TYRES = 0x053F,
    OP_REMOVE_WEAPON_FROM_CHAR = 0x0555, OP_DISPLAY_RADAR = 0x0581, OP_TASK_CAR_DRIVE_TO_COORD = 0x05D1,
    OP_TASK_CAR_DRIVE_WANDER = 0x05D2, OP_TASK_PLAY_ANIM = 0x0605, OP_OPEN_CAR_DOOR = 0x0657,
    OP_FORCE_CAR_LIGHTS = 0x067F, OP_POP_CAR_DOOR = 0x0689, OP_FIX_CAR_DOOR = 0x068A, OP_HAS_CUTSCENE_LOADED = 0x06B9,
    OP_GET_AVAILABLE_VEHICLE_MOD = 0x06E5, OP_GET_VEHICLE_MOD_TYPE = 0x06E6, OP_ADD_VEHICLE_MOD = 0x06E7,
    OP_REMOVE_VEHICLE_MOD = 0x06E8, OP_REQUEST_VEHICLE_MOD = 0x06E9, OP_HAS_VEHICLE_MOD_LOADED = 0x06EA,
    OP_MARK_VEHICLE_MOD_NO_LONGER_NEEDED = 0x06EB, OP_GET_NUM_PAINTJOBS = 0x06EC, OP_GIVE_PAINTJOB = 0x06ED,
    OP_BUILD_PLAYER_MODEL = 0x070D, OP_GIVE_PLAYER_CLOTHES = 0x0784, OP_CLEAR_CHAR_TASKS_IMMEDIATELY = 0x0792,
    OP_GIVE_MELEE_ATTACK = 0x07FE, OP_DISPLAY_HUD = 0x0826, OP_SET_VEHICLE_DIRT_LEVEL = 0x0878,
    OP_SET_STAY_ON_BIKE = 0x08C6, OP_SET_CAR_ENGINE_ON = 0x0918, OP_GET_CURRENT_PAINTJOB = 0x0988,
};

// ============================================================ simbol & offset
enum {
    PED_MODEL = 0x32, PED_PLAYERDATA = 0x540, PED_HEALTH = 0x6AC, PED_MAXHEALTH = 0x6B0, PED_ARMOUR = 0x6B4,
    PED_WEAPONS = 0x730, WEAPON_SIZE = 0x20, PED_CURWEAPON = 0x8DC, PD_DRUNK = 0x54,
    VEH_FLAGS = 0x568, VEH_TYPE = 0x738,
    WI_SIZE = 0x70, WI_COUNT = 80, WI_FIRETYPE = 0x00, WI_TARGETRANGE = 0x04, WI_RANGE = 0x08, WI_FLAGS = 0x18,
    WI_CLIP = 0x20, WI_DAMAGE = 0x22, WI_ACCURACY = 0x38, WI_SPREAD = 0x68,
    IP_SIZE = 24, IP_EXTRA1 = 8, IP_EXTRA2 = 12, IP_NAMETAG = 16,
    POOL_OBJS = 0x00, POOL_FLAGS = 0x08, POOL_SIZE = 0x10, WANTED_LEVEL = 0x2C,
};

static void* (*p_FindPlayerPed)(int) = nullptr;
static void* (*p_FindPlayerVehicle)(int, bool) = nullptr;
static void (*p_SetGameClock)(unsigned char, unsigned char, unsigned char) = nullptr;
static unsigned char *p_ClockH = nullptr, *p_ClockM = nullptr, *p_ClockDays = nullptr;
static void* (*p_FindPlayerWanted)(int) = nullptr;
static void (*p_SetWantedLevel)(void*, int) = nullptr;
static void (*p_SetStatValue)(unsigned short, float) = nullptr;
static float (*p_GetStatValue)(unsigned short) = nullptr;
static void (*p_RebuildPlayer)(void*, bool) = nullptr;
static uint8_t* p_WeaponInfo = nullptr;                       // aWeaponInfo
static void* (*p_GetWeaponInfo)(int, signed char) = nullptr;
static void (*p_LoadPrices)(const char*) = nullptr;
static uint8_t* p_Prices = nullptr; static int* p_NumPrices = nullptr;
static void* p_TheText = nullptr;
static const uint16_t* (*p_TextGet)(void*, const char*) = nullptr;
static uint8_t** p_PedPool = nullptr; static uint8_t** p_VehPool = nullptr;
static void* (*p_PoolGetPed)(int) = nullptr; static void* (*p_PoolGetVeh)(int) = nullptr;
static int (*p_GetPedRef)(void*) = nullptr; static int (*p_GetVehRef)(void*) = nullptr;
static bool (*p_IsOnMission)() = nullptr;
static void (*p_NightVision)(bool) = nullptr, (*p_Infrared)(bool) = nullptr, (*p_CCTV)(bool) = nullptr,
            (*p_HeatHaze)(bool) = nullptr;
static void (*p_Darkness)(bool, int) = nullptr;
static void (*p_Credits)() = nullptr;
static bool* p_DisplayHud = nullptr;
static void (*p_VehicleCheat)(int) = nullptr;
static void** p_ModelInfo = nullptr;
static uint8_t* p_AssocDefs = nullptr; static int* p_NumAssocDefs = nullptr;   // CAnimManager

static bool WaypointXY(float* x, float* y)
{
    TpVec v;
    if (!Tp_Waypoint(&v)) return false;
    *x = v.x; *y = v.y; return true;
}

void Extra_Resolve(void* (*sym)(const char*))
{
    Scm_Resolve(sym);
    p_FindPlayerPed = (void* (*)(int))sym("_Z13FindPlayerPedi");
    p_FindPlayerVehicle = (void* (*)(int, bool))sym("_Z17FindPlayerVehicleib");
    p_SetGameClock = (void (*)(unsigned char, unsigned char, unsigned char))sym("_ZN6CClock12SetGameClockEhhh");
    p_ClockH = (unsigned char*)sym("_ZN6CClock18ms_nGameClockHoursE");
    p_ClockM = (unsigned char*)sym("_ZN6CClock20ms_nGameClockMinutesE");
    p_ClockDays = (unsigned char*)sym("_ZN6CClock17ms_nGameClockDaysE");
    p_FindPlayerWanted = (void* (*)(int))sym("_Z16FindPlayerWantedi");
    p_SetWantedLevel = (void (*)(void*, int))sym("_ZN7CWanted14SetWantedLevelEi");
    p_SetStatValue = (void (*)(unsigned short, float))sym("_ZN6CStats12SetStatValueEtf");
    p_GetStatValue = (float (*)(unsigned short))sym("_ZN6CStats12GetStatValueEt");
    p_RebuildPlayer = (void (*)(void*, bool))sym("_ZN8CClothes13RebuildPlayerEP10CPlayerPedb");
    p_WeaponInfo = (uint8_t*)sym("aWeaponInfo");
    p_GetWeaponInfo = (void* (*)(int, signed char))sym("_ZN11CWeaponInfo13GetWeaponInfoE11eWeaponTypea");
    p_LoadPrices = (void (*)(const char*))sym("_ZN9CShopping10LoadPricesEPKc");
    p_Prices = (uint8_t*)sym("_ZN9CShopping9ms_pricesE");
    p_NumPrices = (int*)sym("_ZN9CShopping12ms_numPricesE");
    p_TheText = sym("TheText");
    p_TextGet = (const uint16_t* (*)(void*, const char*))sym("_ZN5CText3GetEPKc");
    p_PedPool = (uint8_t**)sym("_ZN6CPools11ms_pPedPoolE");
    p_VehPool = (uint8_t**)sym("_ZN6CPools15ms_pVehiclePoolE");
    p_PoolGetPed = (void* (*)(int))sym("_ZN6CPools6GetPedEi");
    p_PoolGetVeh = (void* (*)(int))sym("_ZN6CPools10GetVehicleEi");
    p_GetPedRef = (int (*)(void*))sym("_ZN6CPools9GetPedRefEP4CPed");
    p_GetVehRef = (int (*)(void*))sym("_ZN6CPools13GetVehicleRefEP8CVehicle");
    p_IsOnMission = (bool (*)())sym("_ZN11CTheScripts18IsPlayerOnAMissionEv");
    p_NightVision = (void (*)(bool))sym("_ZN12CPostEffects23ScriptNightVisionSwitchEb");
    p_Infrared = (void (*)(bool))sym("_ZN12CPostEffects26ScriptInfraredVisionSwitchEb");
    p_CCTV = (void (*)(bool))sym("_ZN12CPostEffects16ScriptCCTVSwitchEb");
    p_HeatHaze = (void (*)(bool))sym("_ZN12CPostEffects22ScriptHeatHazeFXSwitchEb");
    p_Darkness = (void (*)(bool, int))sym("_ZN12CPostEffects26ScriptDarknessFilterSwitchEbi");
    p_Credits = (void (*)())sym("_ZN8CCredits5StartEv");
    p_DisplayHud = (bool*)sym("_ZN11CTheScripts11bDisplayHudE");
    p_VehicleCheat = (void (*)(int))sym("_ZN6CCheat12VehicleCheatEi");
    if (!p_VehicleCheat) p_VehicleCheat = (void (*)(int))sym("_ZN6CCheat12VehicleCheatE8eModelID");
    p_ModelInfo = (void**)sym("_ZN10CModelInfo16ms_modelInfoPtrsE");
    p_AssocDefs = (uint8_t*)sym("_ZN12CAnimManager24ms_aAnimAssocDefinitionsE");
    p_NumAssocDefs = (int*)sym("_ZN12CAnimManager26ms_numAnimAssocDefinitionsE");
}

// ============================================================ alat bantu
static inline float RdF(const void* p, int off) { float v; memcpy(&v, (const uint8_t*)p + off, 4); return v; }
static inline void WrF(void* p, int off, float v) { memcpy((uint8_t*)p + off, &v, 4); }

static void* Ped() { return p_FindPlayerPed ? p_FindPlayerPed(-1) : nullptr; }
static void* Veh() { return p_FindPlayerVehicle ? p_FindPlayerVehicle(-1, false) : nullptr; }
static int PedH() { if (!Ped()) return -1; Scm(OP_GET_PLAYER_CHAR, "io", 0); return Scm_Out(0); }
static int CarH()
{
    void* v = Veh();
    if (!v) return -1;
    if (p_GetVehRef) return p_GetVehRef(v);
    int p = PedH(); if (p == -1 || !Scm(OP_IS_CHAR_IN_ANY_CAR, "i", p)) return -1;
    Scm(OP_STORE_CAR_CHAR_IS_IN, "io", p); return Scm_Out(0);
}
static int VehType(const void* v) { int t; memcpy(&t, (const uint8_t*)v + VEH_TYPE, 4); return t; }
static bool IsAutomobile(const void* v) { int t = VehType(v); return t == 0 || t == 1 || t == 2 || t == 11; }
static short ModelOf(const void* e) { short m; memcpy(&m, (const uint8_t*)e + PED_MODEL, 2); return m; }
static void Pos(const void* e, float out[3])
{
    // CPlaceable: matriks (pointer) di 0x18, kalau null posisi sederhana di 0x08 (sama seperti teleport.cpp)
    const uint8_t* m = *(const uint8_t* const*)((const uint8_t*)e + 0x18);
    if (m) memcpy(out, m + 0x30, 12); else memcpy(out, (const uint8_t*)e + 0x08, 12);
}

static bool LoadModelNow(int model)
{
    Scm(OP_REQUEST_MODEL, "i", model);
    if (!Scm(OP_HAS_MODEL_LOADED, "i", model)) Scm(OP_LOAD_ALL_MODELS_NOW, "");
    return Scm(OP_HAS_MODEL_LOADED, "i", model);
}

// Teks GXT (16-bit) -> ASCII, tanda format (~x~) dibuang
static void GxtToAscii(const char* key, char* out, int max)
{
    out[0] = 0;
    const uint16_t* w = (p_TextGet && p_TheText && key[0]) ? p_TextGet(p_TheText, key) : nullptr;
    int n = 0;
    for (int i = 0; w && w[i] && n < max - 1 && i < 200; i++) {
        uint16_t c = w[i];
        if (c == '~') {                                  // ~r~ ~n~ ~1~ dst: dibuang
            int j = i + 1; while (w[j] && w[j] != '~' && j < i + 4) j++;
            if (w[j] == '~') { i = j; if (n && out[n - 1] != ' ') out[n++] = ' '; continue; }
        }
        out[n++] = (c >= 32 && c < 127) ? (char)c : '?';
    }
    while (n && out[n - 1] == ' ') n--;
    out[n] = 0;
    if (!n) snprintf(out, max, "%s", key);
}

// Iterasi pool (ped/kendaraan): handle = (indeks << 8) | id
template <typename F> static void ForPool(uint8_t** pool, void* (*get)(int), F fn)
{
    if (!pool || !*pool || !get) return;
    uint8_t* p = *pool;
    const uint8_t* flags = *(const uint8_t* const*)(p + POOL_FLAGS);
    int size; memcpy(&size, p + POOL_SIZE, 4);
    if (!flags || size <= 0 || size > 100000) return;
    for (int i = 0; i < size; i++) {
        uint8_t f = flags[i];
        if (f & 0x80) continue;
        int h = (i << 8) | (f & 0x7F);
        void* e = get(h);
        if (e) fn(e, h);
    }
}

// ============================================================ daftar dinamis (UI)
struct DynList { unsigned ver; int n; char names[DL_MAX][DL_NAMELEN]; int vals[DL_MAX]; };
static DynList s_dl[DL_COUNT];
static pthread_mutex_t s_dlLock = PTHREAD_MUTEX_INITIALIZER;

unsigned Backend_DynList(int list, unsigned have, char (*names)[DL_NAMELEN], int* vals, int* count)
{
    if (list < 0 || list >= DL_COUNT) return 0;
    pthread_mutex_lock(&s_dlLock);
    DynList& d = s_dl[list];
    unsigned v = d.ver;
    if (v != have) {
        memcpy(names, d.names, sizeof(d.names[0]) * d.n);
        memcpy(vals, d.vals, sizeof(int) * d.n);
        *count = d.n;
    }
    pthread_mutex_unlock(&s_dlLock);
    return v;
}

// Bangun ulang daftar di buffer sementara lalu salin di bawah kunci
static DynList s_tmp;
static void DlBegin() { s_tmp.n = 0; }
static void DlAdd(const char* name, int val)
{
    if (s_tmp.n >= DL_MAX) return;
    snprintf(s_tmp.names[s_tmp.n], DL_NAMELEN, "%s", name);
    s_tmp.vals[s_tmp.n++] = val;
}
static void DlCommit(int list)
{
    pthread_mutex_lock(&s_dlLock);
    DynList& d = s_dl[list];
    d.n = s_tmp.n;
    memcpy(d.names, s_tmp.names, sizeof(d.names[0]) * s_tmp.n);
    memcpy(d.vals, s_tmp.vals, sizeof(int) * s_tmp.n);
    d.ver++;
    pthread_mutex_unlock(&s_dlLock);
}

// ============================================================ status fitur
static bool s_regen, s_invis, s_notired, s_drunk, s_nocontrol, s_lockWanted, s_fastReload, s_hugeDmg, s_longRange,
            s_noSpread, s_moveAim, s_dual, s_spawnDriver, s_lockDoor, s_carInvis, s_noDmg, s_stayBike, s_freezeTimer,
            s_syncTime, s_hud = true, s_radar = true, s_nightVis, s_infrared, s_cctv, s_heatHaze, s_darkness, s_animLoop,
            s_lockSpeed, s_spawnAir;
static int s_wantedLock = 0, s_speedKmh = 100;

// ============================================================ Pemain
static void BodyType(int t)
{
    void* p = Ped();
    if (!p || !p_SetStatValue) return;
    if (ModelOf(p) != 0) { UI_Toast("Hanya untuk skin CJ"); return; }
    static const float fat[] = { 0, 1000, 0, 1000 }, muscle[] = { 0, 0, 1000, 1000 };
    static const char* names[] = { "Kurus", "Gemuk", "Berotot", "Gemuk & berotot" };
    if (t < 0 || t > 3) return;
    p_SetStatValue(21, fat[t]); p_SetStatValue(23, muscle[t]);
    if (p_RebuildPlayer) p_RebuildPlayer(p, false);
    UI_Toast("Tubuh: %s", names[t]);
}

static void SetStat(int val)
{
    int stat = val / 100, lvl = val % 100;
    if (!p_SetStatValue || lvl > 4) return;
    float v = StatLevelValue(stat, lvl);
    p_SetStatValue((unsigned short)stat, v);
    void* p = Ped();
    if (stat == 24 && p) { WrF(p, PED_MAXHEALTH, v * 0.176f); WrF(p, PED_HEALTH, v * 0.176f); }   // 569 -> 100, 1000 -> 176
    if ((stat == 21 || stat == 23) && p && ModelOf(p) == 0 && p_RebuildPlayer) p_RebuildPlayer(p, false);
    UI_Toast("Statistik #%d = %.0f", stat, v);
}

// ============================================================ Pakaian (skrip CLEO apparel: data toko dari shopping.dat)
struct ClothPart { const char* section; int type; };   // type -1 = tato (tipe 4-12); nama: kClothPartNames
static const ClothPart kParts[CLOTH_PART_COUNT] = {
    { "Clothes", 0 }, { "Clothes", 2 }, { "Clothes", 3 }, { "Clothes", 13 }, { "Clothes", 14 }, { "Clothes", 15 },
    { "Clothes", 16 }, { "Clothes", 17 }, { "Haircuts", 1 }, { "Tattoos", -1 },
};
static const int kPartCount = CLOTH_PART_COUNT;
struct ClothItem { uint32_t tex, model; int type; };
static ClothItem s_cloth[DL_MAX]; static int s_nCloth, s_part = -1;

static void BuildClothes(int part)
{
    if (part < 0 || part >= kPartCount || !p_LoadPrices || !p_Prices || !p_NumPrices) return;
    s_part = part;
    const ClothPart& cp = kParts[part];
    p_LoadPrices(cp.section);
    int n = *p_NumPrices; if (n > 300) n = 300;
    DlBegin(); s_nCloth = 0;
    for (int i = 0; i < n && s_nCloth < DL_MAX; i++) {
        const uint8_t* ip = p_Prices + i * IP_SIZE;
        uint32_t key, e1, e2; memcpy(&key, ip, 4); memcpy(&e1, ip + IP_EXTRA1, 4); memcpy(&e2, ip + IP_EXTRA2, 4);
        ClothItem c;
        if (cp.type < 0) { c.tex = e2; c.model = 0; c.type = (int)e1; if (c.type < 4 || c.type > 12) continue; }   // tato: type1, texKey
        else { c.tex = key; c.model = e1; c.type = (int)e2; if (c.type != cp.type) continue; }
        char tag[9]; memcpy(tag, ip + IP_NAMETAG, 8); tag[8] = 0;
        char name[DL_NAMELEN]; GxtToAscii(tag, name, sizeof(name));
        s_cloth[s_nCloth] = c;
        DlAdd(name, s_nCloth++);
    }
    if (!s_nCloth) DlAdd("(kosong)", -1);
    DlCommit(DL_CLOTHES);
    CmLog("[Pakaian] %s: %d item (%s, %d harga)", kClothPartNames[part], s_nCloth, cp.section, n);
}

static bool CjOnly()
{
    void* p = Ped();
    if (!p) return false;
    if (ModelOf(p) != 0) { UI_Toast("Pakaian hanya untuk skin CJ (Pemain > Skin > 0 CJ)"); return false; }
    return true;
}

static void Dress(int idx)
{
    if (!CjOnly() || idx < 0 || idx >= s_nCloth) return;
    const ClothItem& c = s_cloth[idx];
    Scm(OP_GIVE_PLAYER_CLOTHES, "iiii", 0, (int)c.tex, (int)c.model, c.type);
    Scm(OP_BUILD_PLAYER_MODEL, "i", 0);
    UI_Toast("Pakaian dipakai");
}

static void Undress(bool all)
{
    if (!CjOnly()) return;
    if (all) { for (int t = 0; t <= 17; t++) if (t != 1) Scm(OP_GIVE_PLAYER_CLOTHES, "iiii", 0, 0, 0, t); }
    else if (s_part >= 0) {
        if (kParts[s_part].type < 0) for (int t = 4; t <= 12; t++) Scm(OP_GIVE_PLAYER_CLOTHES, "iiii", 0, 0, 0, t);
        else Scm(OP_GIVE_PLAYER_CLOTHES, "iiii", 0, 0, 0, kParts[s_part].type);
    }
    Scm(OP_BUILD_PLAYER_MODEL, "i", 0);
    UI_Toast(all ? "Semua pakaian dilepas" : "%s dilepas", all ? "" : kClothPartNames[s_part < 0 ? 0 : s_part]);
}

// ============================================================ Senjata (aWeaponInfo dimodifikasi dari salinan asli)
static uint8_t s_wiBackup[WI_COUNT * WI_SIZE]; static bool s_wiSaved;
static void ApplyWeaponMods()
{
    if (!p_WeaponInfo) return;
    if (!s_wiSaved) { memcpy(s_wiBackup, p_WeaponInfo, sizeof(s_wiBackup)); s_wiSaved = true; }
    memcpy(p_WeaponInfo, s_wiBackup, sizeof(s_wiBackup));
    for (int k = 0; k < WI_COUNT; k++) {
        uint8_t* w = p_WeaponInfo + k * WI_SIZE;
        int fire; memcpy(&fire, w + WI_FIRETYPE, 4);
        bool gun = fire != 0;
        if (s_hugeDmg) { short d; memcpy(&d, w + WI_DAMAGE, 2); int nd = d * 10; if (nd < 200) nd = 200; if (nd > 30000) nd = 30000; d = (short)nd; memcpy(w + WI_DAMAGE, &d, 2); }
        if (s_longRange && gun) { if (RdF(w, WI_RANGE) < 1000) WrF(w, WI_RANGE, 1000); if (RdF(w, WI_TARGETRANGE) < 250) WrF(w, WI_TARGETRANGE, 250); }
        if (s_noSpread && gun) { WrF(w, WI_ACCURACY, 10.0f); WrF(w, WI_SPREAD, 0.0f); }
        uint32_t fl; memcpy(&fl, w + WI_FLAGS, 4);
        if (s_moveAim && gun) fl |= 0x10 | 0x20;                          // bergerak sambil membidik / menembak
        int type = k < 47 ? k : 22 + (k - 47) % 11;                       // salinan skill 22-32
        if (s_dual && (type == 22 || type == 26 || type == 28 || type == 32)) fl |= 0x800;   // dua tangan
        memcpy(w + WI_FLAGS, &fl, 4);
    }
}

static void FastReloadTick()
{
    uint8_t* p = (uint8_t*)Ped();
    if (!p || !p_GetWeaponInfo) return;
    int slot = p[PED_CURWEAPON];
    if (slot < 0 || slot >= 13) return;
    uint8_t* w = p + PED_WEAPONS + slot * WEAPON_SIZE;
    int type, inClip, total; memcpy(&type, w, 4); memcpy(&inClip, w + 8, 4); memcpy(&total, w + 12, 4);
    if (type <= 0) return;
    short clip = 0;
    for (int sk = 0; sk <= 2; sk++) {
        const uint8_t* wi = (const uint8_t*)p_GetWeaponInfo(type, (signed char)sk);
        short c; if (wi) { memcpy(&c, wi + WI_CLIP, 2); if (c > clip) clip = c; }
    }
    if (clip > 1 && inClip < clip && total > inClip) {
        int c = total < clip ? total : clip; memcpy(w + 8, &c, 4);
        int st; memcpy(&st, w + 4, 4); if (st == 2) { st = 0; memcpy(w + 4, &st, 4); }   // batal animasi isi ulang
    }
}

// ============================================================ Kendaraan
static void* NearestVehicle(float maxDist, bool inFront, bool allowOccupiedByPlayer = false)
{
    void* p = Ped(); if (!p) return nullptr;
    float pp[3]; Pos(p, pp);
    const uint8_t* pm = *(const uint8_t* const*)((const uint8_t*)p + 0x18);
    float fwd[3] = { 0, 1, 0 }; if (pm) memcpy(fwd, pm + 0x10, 12);
    void* mine = Veh(); void* best = nullptr; float bd = maxDist * maxDist;
    ForPool(p_VehPool, p_PoolGetVeh, [&](void* v, int) {
        if (v == mine && !allowOccupiedByPlayer) return;
        if (VehType(v) == 6) return;            // kereta
        float vp[3]; Pos(v, vp);
        float d[3] = { vp[0] - pp[0], vp[1] - pp[1], vp[2] - pp[2] };
        float d2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
        if (inFront && d[0] * fwd[0] + d[1] * fwd[1] < -1.0f) return;
        if (d2 < bd) { bd = d2; best = v; }
    });
    return best;
}

static int FreePassengerSeat(int car)
{
    Scm(OP_GET_MAX_PASSENGERS, "io", car);
    int n = Scm_Out(0);
    for (int s = 0; s < n && s < 8; s++) if (Scm(OP_IS_PASSENGER_SEAT_FREE, "ii", car, s)) return s;
    return -1;
}

static void Spawn(int model)
{
    int ped = PedH();
    if (ped == -1) return;
    if (!LoadModelNow(model)) {
        if (p_VehicleCheat) { p_VehicleCheat(model); UI_Toast("Kendaraan dibuat (cheat)"); }
        else UI_Toast("Model %d gagal dimuat", model);
        return;
    }
    int cat = -1;
    for (int i = 0; i < kVehicleCount; i++) if (kVehicles[i].id == model) cat = kVehicles[i].cat;
    bool air = s_spawnAir && (cat == VC_PLANE || cat == VC_HELI);
    Scm(OP_GET_OFFSET_FROM_CHAR, "ifffooo", ped, 0.0, s_spawnDriver || air ? 0.0 : 5.0, air ? 80.0 : 0.5);
    float x = Scm_OutF(0), y = Scm_OutF(1), z = Scm_OutF(2);
    Scm(OP_GET_CHAR_HEADING, "io", ped);
    float h = Scm_OutF(0);
    Scm(OP_CREATE_CAR, "ifffo", model, (double)x, (double)y, (double)z);
    int car = Scm_Out(0);
    if (car == -1 || car == 0) { UI_Toast("Kendaraan gagal dibuat"); return; }
    Scm(OP_SET_CAR_HEADING, "if", car, (double)h);
    if (s_spawnDriver || air) Scm(OP_WARP_INTO_CAR, "ii", ped, car);
    if (air) { Scm(OP_SET_CAR_ENGINE_ON, "ii", car, 1); Scm(OP_SET_CAR_FORWARD_SPEED, "if", car, cat == VC_PLANE ? 60.0 : 0.0); }
    Scm(OP_MARK_CAR_NO_LONGER_NEEDED, "i", car);
    Scm(OP_MARK_MODEL_NO_LONGER_NEEDED, "i", model);
    UI_Toast(air ? "Terbang di udara (80 m)" : s_spawnDriver ? "Kendaraan dibuat, kamu pengemudinya" : "Kendaraan dibuat di depanmu");
}

// Penumpang (skrip CLEO passenger): naik sebagai penumpang ke kendaraan di depan; tanpa sopir -> sopir dibuat,
// lalu mengantar ke tanda peta (kalau ada) atau jalan-jalan.
static void Passenger()
{
    int ped = PedH();
    if (ped == -1) return;
    if (Veh()) { UI_Toast("Sudah di dalam kendaraan"); return; }
    void* v = NearestVehicle(8.0f, true);
    if (!v) { UI_Toast("Berdiri di depan kendaraan yang mau dinaiki"); return; }
    int car = p_GetVehRef ? p_GetVehRef(v) : -1;
    if (car == -1) return;
    int seat = FreePassengerSeat(car);
    if (seat < 0) { UI_Toast("Kursi penumpang penuh / tidak ada"); return; }
    Scm(OP_GET_DRIVER_OF_CAR, "io", car);
    int driver = Scm_Out(0);
    bool created = false;
    if (driver == -1) {
        static const int kDrivers[] = { 7, 19, 20, 21, 29, 30 };   // warga laki-laki biasa
        int model = kDrivers[(unsigned)time(nullptr) % 6];
        if (!LoadModelNow(model)) { UI_Toast("Sopir gagal dimuat"); return; }
        Scm(OP_CREATE_CHAR_INSIDE_CAR, "iiio", car, 4, model);
        driver = Scm_Out(0);
        Scm(OP_MARK_MODEL_NO_LONGER_NEEDED, "i", model);
        created = true;
    }
    Scm(OP_WARP_INTO_CAR_AS_PASSENGER, "iii", ped, car, seat);
    float tx, ty;
    if (driver != -1) {
        if (WaypointXY(&tx, &ty)) Scm(OP_TASK_CAR_DRIVE_TO_COORD, "iiffffiii", driver, car, (double)tx, (double)ty, -100.0, 20.0, 0, 0, 0);
        else Scm(OP_TASK_CAR_DRIVE_WANDER, "iifi", driver, car, 15.0, 0);
        if (created) Scm(OP_MARK_CHAR_NO_LONGER_NEEDED, "i", driver);
    }
    UI_Toast(WaypointXY(&tx, &ty) ? "Naik sebagai penumpang, sopir menuju tanda peta" : "Naik sebagai penumpang, sopir jalan-jalan");
}

static void SwitchSeat()
{
    int ped = PedH(), car = CarH();
    if (car == -1) { UI_Toast("Naik kendaraan dulu"); return; }
    Scm(OP_GET_DRIVER_OF_CAR, "io", car);
    int driver = Scm_Out(0);
    if (driver == ped) {
        int s = FreePassengerSeat(car);
        if (s < 0) { UI_Toast("Tidak ada kursi penumpang kosong"); return; }
        Scm(OP_WARP_INTO_CAR_AS_PASSENGER, "iii", ped, car, s);
    } else if (driver == -1) Scm(OP_WARP_INTO_CAR, "ii", ped, car);
    else {
        int s = FreePassengerSeat(car);
        if (s < 0) { UI_Toast("Tidak ada kursi lain yang kosong"); return; }
        Scm(OP_WARP_INTO_CAR_AS_PASSENGER, "iii", ped, car, s);
    }
    UI_Toast("Pindah kursi");
}

static void EnterNear()
{
    int ped = PedH();
    if (ped == -1) return;
    if (Veh()) { UI_Toast("Sudah di dalam kendaraan"); return; }
    void* v = NearestVehicle(15.0f, false);
    if (!v || !p_GetVehRef) { UI_Toast("Tidak ada kendaraan dekat"); return; }
    Scm(OP_WARP_INTO_CAR, "ii", ped, p_GetVehRef(v));
    UI_Toast("Masuk kendaraan terdekat");
}

static void CarDoors(int mode)
{
    void* v = Veh(); int car = CarH();
    if (car == -1) { UI_Toast("Naik kendaraan dulu"); return; }
    if (!IsAutomobile(v)) { UI_Toast("Hanya untuk mobil"); return; }
    for (int d = 0; d < 6; d++) {
        if (mode == 0) Scm(OP_OPEN_CAR_DOOR, "ii", car, d);
        else if (mode == 1) Scm(OP_FIX_CAR_DOOR, "ii", car, d);
        else Scm(OP_POP_CAR_DOOR, "iii", car, d, 1);
    }
    static const char* n[] = { "Pintu dibuka", "Pintu ditutup & diperbaiki", "Pintu dicopot" };
    UI_Toast("%s", n[mode < 0 || mode > 2 ? 0 : mode]);
}

static void DeleteVehicles(int radius)
{
    void* p = Ped(); if (!p) return;
    float pp[3]; Pos(p, pp);
    void* mine = Veh(); int n = 0;
    ForPool(p_VehPool, p_PoolGetVeh, [&](void* v, int h) {
        if (v == mine || VehType(v) == 6) return;
        float vp[3]; Pos(v, vp);
        float d[3] = { vp[0] - pp[0], vp[1] - pp[1], vp[2] - pp[2] };
        if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] > (float)radius * radius) return;
        const uint8_t* drv = *(const uint8_t* const*)((const uint8_t*)v + 0x5A0);
        if (drv && drv == p) return;
        Scm(OP_DELETE_CAR, "i", h); n++;
    });
    UI_Toast("%d kendaraan dihapus (%d m)", n, radius);
}

// ============================================================ Tuning (skrip CLEO TransFender)
static short s_mods[64]; static signed char s_modType[64]; static int s_nMods;
static const void* s_modVeh = nullptr; static short s_modModel = -1; static int s_modCat = -1;
static char s_modNames[64][DL_NAMELEN];
static bool s_modNamesLoaded; static short s_modNameKey[300]; static char s_modNameTag[300][9]; static int s_nModNames;

static void LoadModNames()
{
    if (s_modNamesLoaded || !p_LoadPrices || !p_Prices || !p_NumPrices) return;
    p_LoadPrices("CarMods");
    int n = *p_NumPrices; if (n > 300) n = 300;
    for (int i = 0; i < n; i++) {
        const uint8_t* ip = p_Prices + i * IP_SIZE;
        uint32_t key; memcpy(&key, ip, 4);
        s_modNameKey[i] = (short)key;
        memcpy(s_modNameTag[i], ip + IP_NAMETAG, 8); s_modNameTag[i][8] = 0;
    }
    s_nModNames = n; s_modNamesLoaded = true;
}

static void ModName(int model, char* out)
{
    for (int i = 0; i < s_nModNames; i++)
        if (s_modNameKey[i] == model) { GxtToAscii(s_modNameTag[i], out, DL_NAMELEN); if (strcmp(out, s_modNameTag[i])) return; }
    const char* mn = (p_ModelInfo && model > 0 && model < 20000 && p_ModelInfo[model]) ? (const char*)p_ModelInfo[model] + 0x0C : nullptr;
    snprintf(out, DL_NAMELEN, "%s (%d)", mn && mn[0] ? mn : "mod", model);
}

static void BuildModCats(bool keepCat);
static void BuildMods(const void* v)
{
    s_nMods = 0; s_modVeh = v; s_modModel = v ? ModelOf(v) : -1;
    if (v && IsAutomobile(v)) {
        LoadModNames();
        int car = p_GetVehRef ? p_GetVehRef((void*)v) : -1;
        auto add = [&](int m) {
            if (m <= 0 || s_nMods >= 64) return;
            for (int i = 0; i < s_nMods; i++) if (s_mods[i] == m) return;
            Scm(OP_GET_VEHICLE_MOD_TYPE, "io", m);
            int t = Scm_Out(0); if (t < 0 || t > 16) t = 16;
            s_mods[s_nMods] = (short)m; s_modType[s_nMods] = (signed char)t; ModName(m, s_modNames[s_nMods]); s_nMods++;
        };
        for (int i = 0; i < 18 && car != -1; i++) { Scm(OP_GET_AVAILABLE_VEHICLE_MOD, "iio", car, i); add(Scm_Out(0)); }
        if (VehType(v) == 0) {   // umum untuk mobil (seperti TransFender): nitro, stereo, hidrolik, velg
            static const short kAll[] = { 1008, 1009, 1010, 1086, 1087, 1025, 1073, 1074, 1075, 1076, 1077, 1078, 1079,
                                          1080, 1081, 1082, 1083, 1084, 1085, 1096, 1097, 1098 };
            for (short m : kAll) add(m);
        }
    }
    BuildModCats(true);
}

static void BuildModItems()
{
    DlBegin();
    for (int i = 0; i < s_nMods; i++) if (s_modType[i] == s_modCat) DlAdd(s_modNames[i], s_mods[i]);
    if (!s_tmp.n) DlAdd(s_modVeh ? "(tidak ada)" : "(naik mobil dulu)", -1);
    DlCommit(DL_MODITEMS);
}

static void BuildModCats(bool keepCat)
{
    DlBegin();
    bool seen[17] = {};
    for (int i = 0; i < s_nMods; i++) seen[(int)s_modType[i]] = true;
    int firstCat = -1;
    for (int t = 0; t < 17; t++) if (seen[t]) { DlAdd(kModTypeNames[t], t); if (firstCat < 0) firstCat = t; }
    if (!s_tmp.n) DlAdd(s_modVeh ? "(mobil ini tidak bisa dimodifikasi)" : "(naik mobil dulu)", -1);
    DlCommit(DL_MODCATS);
    if (!keepCat || s_modCat < 0 || !seen[s_modCat]) s_modCat = firstCat;
    BuildModItems();
}

static void AddMod(int model)
{
    int car = CarH();
    if (car == -1 || model <= 0) { UI_Toast("Naik mobil dulu"); return; }
    Scm(OP_REQUEST_VEHICLE_MOD, "i", model);
    if (!Scm(OP_HAS_VEHICLE_MOD_LOADED, "i", model)) Scm(OP_LOAD_ALL_MODELS_NOW, "");
    if (!Scm(OP_HAS_VEHICLE_MOD_LOADED, "i", model)) { UI_Toast("Mod %d gagal dimuat", model); return; }
    Scm(OP_ADD_VEHICLE_MOD, "iio", car, model);
    Scm(OP_MARK_VEHICLE_MOD_NO_LONGER_NEEDED, "i", model);
    UI_Toast("Dipasang");
}

static void RemoveMods(int cat)
{
    int car = CarH();
    if (car == -1) { UI_Toast("Naik mobil dulu"); return; }
    for (int i = 0; i < s_nMods; i++) if (cat < 0 || s_modType[i] == cat) Scm(OP_REMOVE_VEHICLE_MOD, "ii", car, s_mods[i]);
    if (cat < 0) Scm(OP_GIVE_PAINTJOB, "ii", car, -1);
    UI_Toast(cat < 0 ? "Semua modifikasi dilepas" : "%s dilepas", cat < 0 ? "" : kModTypeNames[cat]);
}

static void Paintjob(int idx)
{
    int car = CarH();
    if (car == -1) { UI_Toast("Naik mobil dulu"); return; }
    Scm(OP_GET_NUM_PAINTJOBS, "io", car);
    int n = Scm_Out(0);
    if (idx >= n) { UI_Toast(n ? "Mobil ini hanya punya %d paintjob" : "Mobil ini tidak punya paintjob", n); return; }
    Scm(OP_GIVE_PAINTJOB, "ii", car, idx);
    UI_Toast(idx < 0 ? "Paintjob dilepas" : "Paintjob %d dipasang", idx + 1);
}

// ============================================================ Misi & cutscene (skrip CLEO mission selector)
static int s_cutState = 0, s_cutArea = 0; static double s_cutT;
static double NowS() { timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec + ts.tv_nsec * 1e-9; }

static void StartMission(int id)
{
    if (p_IsOnMission && p_IsOnMission()) { UI_Toast("Sedang dalam misi. Gagalkan misi dulu (Misi > Gagalkan)"); return; }
    if (Veh()) { UI_Toast("Turun dari kendaraan dulu"); return; }
    Scm(OP_LAUNCH_MISSION, "i", id);
    const char* nm = "misi";
    for (int i = 0; i < kMissionCount; i++) if (kMissions[i].id == id) nm = kMissions[i].name;
    UI_Toast("Memulai: %s", nm);
    CmLog("[Misi] mulai #%d %s", id, nm);
}

static void PlayCutscene(int idx)
{
    if (idx < 0 || idx >= kCutsceneCount) return;
    if (s_cutState) { UI_Toast("Cutscene lain masih berjalan"); return; }
    if (p_IsOnMission && p_IsOnMission()) { UI_Toast("Tidak bisa saat misi"); return; }
    Scm(OP_LOAD_CUTSCENE, "s", kCutscenes[idx].name);
    s_cutArea = kCutscenes[idx].area; s_cutState = 1; s_cutT = NowS();
    UI_Toast("Memuat cutscene %s...", kCutscenes[idx].name);
    CmLog("[Cutscene] %s (area %d)", kCutscenes[idx].name, s_cutArea);
}

static void EndCutscene()
{
    Scm(OP_CLEAR_CUTSCENE, "");
    if (s_cutArea) Scm(OP_SET_AREA_VISIBLE, "i", 0);
    Scm(OP_SET_CAMERA_BEHIND_PLAYER, "");
    Scm(OP_RESTORE_CAMERA_JUMPCUT, "");
    Scm(OP_SET_PLAYER_CONTROL, "ii", 0, 1);
    s_cutState = 0;
}

static void CutsceneTick()
{
    if (s_cutState == 1) {
        if (Scm(OP_HAS_CUTSCENE_LOADED, "")) {
            Scm(OP_SET_PLAYER_CONTROL, "ii", 0, 0);
            if (s_cutArea) Scm(OP_SET_AREA_VISIBLE, "i", s_cutArea);
            Scm(OP_START_CUTSCENE, "");
            s_cutState = 2;
        } else if (NowS() - s_cutT > 20) { UI_Toast("Cutscene gagal dimuat"); EndCutscene(); }
    } else if (s_cutState == 2) {
        if (Scm(OP_HAS_CUTSCENE_FINISHED, "")) EndCutscene();
    }
}

// ============================================================ Gaya: animasi & gaya jalan
// Blok animasi yang diminta CheatMenu: hanya satu yang dipegang, yang lama dilepas saat ganti (REMOVE_ANIMATION)
static char s_heldBlock[16];
static bool RequestBlock(const char* block)
{
    if (!strcasecmp(block, "ped")) return true;
    if (strcasecmp(s_heldBlock, block)) {
        if (s_heldBlock[0]) Scm(OP_REMOVE_ANIMATION, "s", s_heldBlock);
        snprintf(s_heldBlock, sizeof(s_heldBlock), "%s", block);
        Scm(OP_REQUEST_ANIMATION, "s", block);
    }
    return Scm(OP_HAS_ANIMATION_LOADED, "s", block);
}

static int s_animPending = -1, s_walkPending = -1; static double s_animT, s_walkT;
static int AnimGroupOf(int idx)
{
    int g = 0; while (g < kAnimGroupCount && idx >= kAnimGroups[g].first + kAnimGroups[g].count) g++;
    return g < kAnimGroupCount ? g : -1;
}
static void PlayAnim(int idx)
{
    if (idx < 0 || AnimGroupOf(idx) < 0) return;
    s_animPending = idx; s_animT = NowS();
}
static void AnimTick()
{
    if (s_animPending < 0) return;
    int idx = s_animPending, g = AnimGroupOf(idx);
    const char* ifp = kAnimGroups[g].ifp;
    if (!RequestBlock(ifp)) {
        if (NowS() - s_animT > 5) { UI_Toast("Animasi %s gagal dimuat", ifp); s_animPending = -1; }
        return;
    }
    int p = PedH();
    if (p != -1) Scm(OP_TASK_PLAY_ANIM, "issfiiiii", p, kAnimNames[idx], ifp, 4.0, s_animLoop ? 1 : 0, 0, 0, 0, -1);
    s_animPending = -1;
}

// Gaya jalan: grup harus ada di animgrp.dat (kalau tidak, game memakai indeks rusak) dan bloknya dimuat dulu
enum { AAD_SIZE = 56, AAD_BLOCK = 16 };
static int FindAnimGroup(const char* name)
{
    if (!p_AssocDefs || !p_NumAssocDefs) return -1;
    int n = *p_NumAssocDefs; if (n > 145) n = 145;
    for (int i = 0; i < n; i++) if (!strcasecmp((const char*)p_AssocDefs + i * AAD_SIZE, name)) return i;
    return -1;
}
static void WalkTick()
{
    if (s_walkPending < 0) return;
    int g = FindAnimGroup(kWalkGroups[s_walkPending]);
    if (g < 0) { UI_Toast("Gaya jalan %s tidak ada di game ini", kWalkNames[s_walkPending]); s_walkPending = -1; return; }
    if (!RequestBlock((const char*)p_AssocDefs + g * AAD_SIZE + AAD_BLOCK)) {
        if (NowS() - s_walkT > 5) { UI_Toast("Animasi gaya jalan gagal dimuat"); s_walkPending = -1; }
        return;
    }
    int ped = PedH();
    if (ped != -1) { Scm(OP_SET_ANIM_GROUP, "is", ped, kWalkGroups[s_walkPending]); UI_Toast("Gaya jalan: %s", kWalkNames[s_walkPending]); }
    s_walkPending = -1;
}

// ============================================================ Dunia
static void KillPeds()
{
    void* me = Ped(); int n = 0;
    ForPool(p_PedPool, p_PoolGetPed, [&](void* p, int h) {
        if (p == me || RdF(p, PED_HEALTH) <= 0) return;
        Scm(OP_EXPLODE_CHAR_HEAD, "i", h); n++;
    });
    UI_Toast("%d warga dibunuh", n);
}

static void DeletePeds(int radius)
{
    void* me = Ped(); if (!me) return;
    float pp[3]; Pos(me, pp);
    int list[512]; int n = 0;
    ForPool(p_PedPool, p_PoolGetPed, [&](void* p, int h) {
        if (p == me || n >= 512) return;
        float q[3]; Pos(p, q);
        float d[3] = { q[0] - pp[0], q[1] - pp[1], q[2] - pp[2] };
        if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] <= (float)radius * radius) list[n++] = h;
    });
    // DELETE_CHAR: keluarkan dari kendaraan dulu lalu hapus (CTheScripts::RemoveThisPed)
    for (int i = 0; i < n; i++) Scm(OP_DELETE_CHAR, "i", list[i]);
    UI_Toast("%d warga dihapus (%d m)", n, radius);
}

// ============================================================ antarmuka extra.h
bool Extra_Handles(int id)
{
    if (id == C_MINUTE || id == C_DAY || id == C_PEDDENS || id == C_SUICIDE) return false;   // jam & kepadatan: main.cpp
    return (id >= C_HEALTHFULL && id < C_LAST_EXTRA) || id == C_SPAWN;
}

bool Extra_Available(int id)
{
    bool scm = Scm_Ready();
    switch (id) {
    case C_SPAWN: return scm || p_VehicleCheat;
    case C_HEALTHFULL: case C_ARMOURFULL: case C_REGEN: return p_FindPlayerPed != nullptr;
    case C_LOCKWANTED: return p_FindPlayerWanted && p_SetWantedLevel;
    case C_BODY: case C_STATVAL: return p_SetStatValue != nullptr;
    case C_CLOTHPART: case C_CLOTHITEM: return scm && p_LoadPrices && p_Prices && p_NumPrices;
    case C_FASTRELOAD: return p_GetWeaponInfo != nullptr;
    case C_FILLAMMO: return p_FindPlayerPed != nullptr;
    case C_HUGEDMG: case C_LONGRANGE: case C_NOSPREAD: case C_MOVEAIM: case C_DUAL: return p_WeaponInfo != nullptr;
    case C_ENTERNEAR: case C_PASSENGER: return scm && p_VehPool && p_PoolGetVeh && p_GetVehRef;
    case C_DELVEH: return scm && p_VehPool && p_PoolGetVeh;
    case C_MODCAT: case C_MODITEM: case C_MODREMOVE: case C_MODCLEAR: case C_PAINTJOB: return scm && p_GetVehRef;
    case C_KILLPEDS: return scm && p_PedPool && p_PoolGetPed;
    case C_DELPEDS: return scm && p_PedPool && p_PoolGetPed;
    case C_SYNCTIME: return p_SetGameClock || (p_ClockH && p_ClockM);
    case C_NIGHTVIS: return p_NightVision != nullptr;
    case C_INFRARED: return p_Infrared != nullptr;
    case C_CCTV: return p_CCTV != nullptr;
    case C_HEATHAZE: return p_HeatHaze != nullptr;
    case C_DARKNESS: return p_Darkness != nullptr;
    case C_CREDITS: return p_Credits != nullptr;
    case C_MISSION: case C_CUTSCENE: return scm;
    case C_WALKSTYLE: return scm && p_AssocDefs && p_NumAssocDefs;
    }
    return id >= C_HEALTHFULL && id < C_LAST_EXTRA && scm;
}

bool Extra_GetToggle(int id)
{
    switch (id) {
    case C_REGEN: return s_regen;          case C_INVIS: return s_invis;          case C_NOTIRED: return s_notired;
    case C_DRUNK: return s_drunk;          case C_NOCONTROL: return s_nocontrol;  case C_LOCKWANTED: return s_lockWanted;
    case C_FASTRELOAD: return s_fastReload; case C_HUGEDMG: return s_hugeDmg;     case C_LONGRANGE: return s_longRange;
    case C_NOSPREAD: return s_noSpread;    case C_MOVEAIM: return s_moveAim;      case C_DUAL: return s_dual;
    case C_SPAWNDRIVER: return s_spawnDriver; case C_LOCKDOOR: return s_lockDoor; case C_CARINVIS: return s_carInvis;
    case C_NODMG: return s_noDmg;          case C_STAYBIKE: return s_stayBike;    case C_FREEZETIMER: return s_freezeTimer;
    case C_SYNCTIME: return s_syncTime;    case C_HUD: return s_hud;              case C_RADAR: return s_radar;
    case C_NIGHTVIS: return s_nightVis;    case C_INFRARED: return s_infrared;    case C_CCTV: return s_cctv;
    case C_HEATHAZE: return s_heatHaze;    case C_DARKNESS: return s_darkness;    case C_ANIMLOOP: return s_animLoop;
    case C_LOCKSPEED: return s_lockSpeed;  case C_SPAWNAIR: return s_spawnAir;
    case C_ENGINE: { const uint8_t* v = (const uint8_t*)Veh(); return v && (v[VEH_FLAGS] & 0x10); }
    }
    return false;
}

int Extra_LiveChoice(int id, int sel)
{
    (void)id;
    return sel;
}

static bool Toggle(bool& b, const char* name) { b = !b; UI_Toast("%s: %s", name, b ? "AKTIF" : "MATI"); return b; }

void Extra_Exec(int id, int val)
{
    void* p = Ped();
    int ped = -1, car = -1;
    switch (id) {
    // ---------------- Pemain
    case C_HEALTHFULL: if (p) { WrF(p, PED_HEALTH, RdF(p, PED_MAXHEALTH)); UI_Toast("Darah penuh"); } break;
    case C_ARMOURFULL: if ((ped = PedH()) != -1) { Scm(OP_ADD_ARMOUR, "ii", ped, 200); UI_Toast("Armor penuh"); } break;
    case C_REGEN: Toggle(s_regen, "Isi darah otomatis"); break;
    case C_INVIS: Toggle(s_invis, "Tak terlihat"); if ((ped = PedH()) != -1) Scm(OP_SET_CHAR_VISIBLE, "ii", ped, s_invis ? 0 : 1); break;
    case C_NOTIRED: Toggle(s_notired, "Lari tanpa lelah"); Scm(OP_SET_PLAYER_NEVER_TIRED, "ii", 0, s_notired ? 1 : 0); break;
    case C_DRUNK: Toggle(s_drunk, "Mabuk"); Scm(OP_SET_PLAYER_DRUNKENNESS, "ii", 0, s_drunk ? 200 : 0); break;
    case C_NOCONTROL: Toggle(s_nocontrol, "Kendali dimatikan"); Scm(OP_SET_PLAYER_CONTROL, "ii", 0, s_nocontrol ? 0 : 1); break;
    case C_LOCKWANTED:
        if (Toggle(s_lockWanted, "Kunci tingkat dicari") && p_FindPlayerWanted) {
            const uint8_t* w = (const uint8_t*)p_FindPlayerWanted(-1);
            s_wantedLock = 0; if (w) memcpy(&s_wantedLock, w + WANTED_LEVEL, 4);   // dijaga tiap frame
        }
        break;
    case C_BODY: BodyType(val); break;
    case C_STATVAL: SetStat(val); break;
    // ---------------- Pakaian
    case C_CLOTHPART: BuildClothes(val); break;
    case C_CLOTHITEM: Dress(val); break;
    case C_CLOTHREMOVE: Undress(false); break;
    case C_CLOTHREMALL: Undress(true); break;
    // ---------------- Senjata
    case C_FASTRELOAD: Toggle(s_fastReload, "Tanpa isi ulang"); break;
    case C_HUGEDMG: Toggle(s_hugeDmg, "Kerusakan besar"); ApplyWeaponMods(); break;
    case C_LONGRANGE: Toggle(s_longRange, "Jangkauan jauh"); ApplyWeaponMods(); break;
    case C_NOSPREAD: Toggle(s_noSpread, "Tanpa sebaran"); ApplyWeaponMods(); break;
    case C_MOVEAIM: Toggle(s_moveAim, "Jalan sambil bidik"); ApplyWeaponMods(); break;
    case C_DUAL: Toggle(s_dual, "Dua tangan"); ApplyWeaponMods(); break;
    case C_REMOVEWEAP:
        if ((ped = PedH()) != -1) { Scm(OP_GET_CURRENT_CHAR_WEAPON, "io", ped); int w = Scm_Out(0); if (w > 0) Scm(OP_REMOVE_WEAPON_FROM_CHAR, "ii", ped, w); UI_Toast("Senjata di tangan dibuang"); }
        break;
    case C_REMOVEALLWEAP: if ((ped = PedH()) != -1) { Scm(OP_REMOVE_ALL_CHAR_WEAPONS, "i", ped); UI_Toast("Semua senjata dihapus"); } break;
    // ---------------- Kendaraan
    case C_SPAWN: if (Scm_Ready()) Spawn(val); else if (p_VehicleCheat) p_VehicleCheat(val); break;
    case C_SPAWNDRIVER: Toggle(s_spawnDriver, "Spawn jadi pengemudi"); break;
    case C_ENTERNEAR: EnterNear(); break;
    case C_PASSENGER: Passenger(); break;
    case C_SWITCHSEAT: SwitchSeat(); break;
    case C_FLIP:
        if ((car = CarH()) == -1) { UI_Toast("Naik kendaraan dulu"); break; }
        Scm(OP_GET_CAR_HEADING, "io", car); Scm(OP_SET_CAR_HEADING, "if", car, (double)Scm_OutF(0)); UI_Toast("Kendaraan dibalikkan");
        break;
    case C_LOCKDOOR:
        if ((car = CarH()) == -1) { UI_Toast("Naik kendaraan dulu"); break; }
        Toggle(s_lockDoor, "Kunci pintu"); Scm(OP_LOCK_CAR_DOORS, "ii", car, s_lockDoor ? 2 : 1);
        break;
    case C_ENGINE:
        if ((car = CarH()) == -1) { UI_Toast("Naik kendaraan dulu"); break; }
        { bool on = !Extra_GetToggle(C_ENGINE); Scm(OP_SET_CAR_ENGINE_ON, "ii", car, on ? 1 : 0); UI_Toast("Mesin: %s", on ? "NYALA" : "MATI"); }
        break;
    case C_LIGHTS:
        if ((car = CarH()) == -1) { UI_Toast("Naik kendaraan dulu"); break; }
        Scm(OP_FORCE_CAR_LIGHTS, "ii", car, val); UI_Toast(val == 0 ? "Lampu: normal" : val == 1 ? "Lampu: mati" : "Lampu: nyala");
        break;
    case C_CARINVIS:
        Toggle(s_carInvis, "Kendaraan tak terlihat");
        if ((car = CarH()) != -1) Scm(OP_SET_CAR_VISIBLE, "ii", car, s_carInvis ? 0 : 1);
        break;
    case C_NODMG:
        Toggle(s_noDmg, "Kendaraan tanpa kerusakan");
        if (!s_noDmg && (car = CarH()) != -1) { Scm(OP_SET_CAR_PROOFS, "iiiiii", car, 0, 0, 0, 0, 0); Scm(OP_SET_CAN_BURST_TYRES, "ii", car, 1); }
        break;
    case C_STAYBIKE: Toggle(s_stayBike, "Tidak jatuh dari motor"); if ((ped = PedH()) != -1) Scm(OP_SET_STAY_ON_BIKE, "ii", ped, s_stayBike ? 1 : 0); break;
    case C_DOORS: CarDoors(val); break;
    case C_CARSPEED:
        if ((car = CarH()) == -1) { UI_Toast("Naik kendaraan dulu"); break; }
        Scm(OP_SET_CAR_FORWARD_SPEED, "if", car, val / 3.0);   // 1 = 3 km/j (kecepatan / 60 per frame 1/50 s)
        s_speedKmh = val;
        UI_Toast(val ? "Kecepatan %d km/j" : "Berhenti seketika", val);
        break;
    case C_CARHEALTH:
        if ((car = CarH()) == -1) { UI_Toast("Naik kendaraan dulu"); break; }
        Scm(OP_SET_CAR_HEALTH, "ii", car, val); UI_Toast("Kondisi kendaraan %d", val);
        break;
    case C_DIRT:
        if ((car = CarH()) == -1) { UI_Toast("Naik kendaraan dulu"); break; }
        Scm(OP_SET_VEHICLE_DIRT_LEVEL, "if", car, (double)val); UI_Toast("Kotoran %d/15", val);
        break;
    case C_DELVEH: DeleteVehicles(val); break;
    case C_LOCKSPEED: Toggle(s_lockSpeed, "Kunci laju"); if (s_lockSpeed) UI_Toast("Laju dikunci %d km/j (atur di Laju)", s_speedKmh); break;
    case C_SPAWNAIR: Toggle(s_spawnAir, "Pesawat & heli muncul di udara"); break;
    case C_FILLAMMO: {
        uint8_t* pp = (uint8_t*)p;
        if (!pp) break;
        int slot = pp[PED_CURWEAPON];
        uint8_t* w = pp + PED_WEAPONS + (slot < 13 ? slot : 0) * WEAPON_SIZE;
        int type; memcpy(&type, w, 4);
        if (type <= 0) { UI_Toast("Pegang senjata dulu"); break; }
        int total = 9999; memcpy(w + 12, &total, 4);
        UI_Toast("Peluru diisi 9999");
        break;
    }
    // ---------------- Tuning
    case C_MODCAT: s_modCat = val; BuildModItems(); break;
    case C_MODITEM: AddMod(val); break;
    case C_MODREMOVE: RemoveMods(s_modCat); break;
    case C_MODCLEAR: RemoveMods(-1); break;
    case C_PAINTJOB: Paintjob(val); break;
    // ---------------- Misi
    case C_MISSION: StartMission(val); break;
    case C_FAILMISSION:
        if (p_IsOnMission && !p_IsOnMission()) { UI_Toast("Tidak sedang dalam misi"); break; }
        Scm(OP_FAIL_CURRENT_MISSION, ""); UI_Toast("Misi digagalkan");
        break;
    case C_FREEZETIMER: Toggle(s_freezeTimer, "Bekukan timer misi"); Scm(OP_FREEZE_ONSCREEN_TIMER, "i", s_freezeTimer ? 1 : 0); break;
    case C_SAVEGAME: Scm(OP_ACTIVATE_SAVE_MENU, ""); UI_SetOpen(false); break;
    case C_CUTSCENE: PlayCutscene(val); break;
    case C_STOPCUT: if (s_cutState) { EndCutscene(); UI_Toast("Cutscene dihentikan"); } break;
    // ---------------- Dunia
    case C_KILLPEDS: KillPeds(); break;
    case C_DELPEDS: DeletePeds(val); break;
    case C_SYNCTIME: Toggle(s_syncTime, "Ikuti jam HP"); break;
    // ---------------- Visual
    case C_HUD: Toggle(s_hud, "HUD"); Scm(OP_DISPLAY_HUD, "i", s_hud ? 1 : 0); break;
    case C_RADAR: Toggle(s_radar, "Radar"); Scm(OP_DISPLAY_RADAR, "i", s_radar ? 1 : 0); break;
    case C_NIGHTVIS: if (p_NightVision) p_NightVision(Toggle(s_nightVis, "Penglihatan malam")); break;
    case C_INFRARED: if (p_Infrared) p_Infrared(Toggle(s_infrared, "Penglihatan panas")); break;
    case C_CCTV: if (p_CCTV) p_CCTV(Toggle(s_cctv, "Efek kamera CCTV")); break;
    case C_HEATHAZE: if (p_HeatHaze) p_HeatHaze(Toggle(s_heatHaze, "Efek udara panas")); break;
    case C_DARKNESS: if (p_Darkness) p_Darkness(Toggle(s_darkness, "Filter gelap"), 180); break;
    case C_CREDITS: if (p_Credits) { p_Credits(); UI_SetOpen(false); } break;
    // ---------------- Gaya
    case C_WALKSTYLE: if (val >= 0 && val < WALK_COUNT) { s_walkPending = val; s_walkT = NowS(); } break;
    case C_FIGHTSTYLE: if ((ped = PedH()) != -1) { Scm(OP_GIVE_MELEE_ATTACK, "iii", ped, val, 6); UI_Toast("Gaya bertarung diganti"); } break;
    case C_ANIM: PlayAnim(val); break;
    case C_ANIMLOOP: Toggle(s_animLoop, "Animasi berulang"); break;
    case C_ANIMSTOP: if ((ped = PedH()) != -1) { Scm(OP_CLEAR_CHAR_TASKS_IMMEDIATELY, "i", ped); UI_Toast("Animasi dihentikan"); } break;
    }
}

void Extra_Tick()
{
    void* p = Ped();
    static int frame = 0; frame++;
    if (p) {
        if (s_regen) { float h = RdF(p, PED_HEALTH), m = RdF(p, PED_MAXHEALTH); if (h > 0 && h < m) WrF(p, PED_HEALTH, h + 0.25f > m ? m : h + 0.25f); }
        if (s_drunk) { uint8_t* pd = *(uint8_t**)((uint8_t*)p + PED_PLAYERDATA); if (pd && pd[PD_DRUNK] < 150) pd[PD_DRUNK] = 200; }
        if (s_fastReload) FastReloadTick();
        if (s_lockWanted && p_FindPlayerWanted && p_SetWantedLevel) {
            void* w = p_FindPlayerWanted(-1);
            int cur = -1; if (w) memcpy(&cur, (uint8_t*)w + WANTED_LEVEL, 4);
            if (w && cur != s_wantedLock) p_SetWantedLevel(w, s_wantedLock);
        }
    }
    if (s_lockSpeed) { int car = CarH(); if (car != -1) Scm(OP_SET_CAR_FORWARD_SPEED, "if", car, s_speedKmh / 3.0); }
    if (s_noDmg && (frame % 15) == 0) {
        int car = CarH();
        if (car != -1) { Scm(OP_SET_CAR_PROOFS, "iiiiii", car, 1, 1, 1, 1, 1); Scm(OP_SET_CAN_BURST_TYRES, "ii", car, 0); }
    }
    if (s_syncTime && (frame % 60) == 0) {
        time_t t = time(nullptr); struct tm lt; localtime_r(&t, &lt);
        if (p_SetGameClock) p_SetGameClock((unsigned char)lt.tm_hour, (unsigned char)lt.tm_min, p_ClockDays ? *p_ClockDays : 1);
        else if (p_ClockH && p_ClockM) { *p_ClockH = (unsigned char)lt.tm_hour; *p_ClockM = (unsigned char)lt.tm_min; }
    }
    // daftar pakaian awal (bagian pertama) setelah game & teks GXT siap
    static bool s_clothInit = false;
    if (!s_clothInit && p && Scm_Ready() && p_LoadPrices && p_Prices && p_NumPrices) { s_clothInit = true; BuildClothes(0); }
    // daftar tuning mengikuti kendaraan yang dinaiki
    const void* v = Veh();
    if (Scm_Ready() && (v != s_modVeh || (v && ModelOf(v) != s_modModel))) BuildMods(v);
    CutsceneTick();
    AnimTick();
    WalkTick();
}

void Extra_LogStatus()
{
    CmLog("[Simbol 1.3] skrip %s, toko %s/%s/%s, teks %s, pool %s/%s, senjata %s, misi %s, efek %s/%s/%s/%s/%s, kredit %s",
          Scm_Ready() ? "ada" : "-", p_LoadPrices ? "ada" : "-", p_Prices ? "ada" : "-", p_NumPrices ? "ada" : "-",
          p_TextGet && p_TheText ? "ada" : "-", p_PedPool ? "ada" : "-", p_VehPool ? "ada" : "-", p_WeaponInfo ? "ada" : "-",
          p_IsOnMission ? "ada" : "-", p_NightVision ? "ada" : "-", p_Infrared ? "ada" : "-", p_CCTV ? "ada" : "-",
          p_HeatHaze ? "ada" : "-", p_Darkness ? "ada" : "-", p_Credits ? "ada" : "-");
    int miss = 0;
    for (int id = C_HEALTHFULL; id < C_LAST_EXTRA; id++)
        if (Extra_Handles(id) && !Extra_Available(id)) { CmLog("Item 1.3 #%d tidak tersedia", id); miss++; }
    CmLog("Item 1.3 tidak tersedia: %d", miss);
}
