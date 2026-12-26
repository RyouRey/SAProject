// CheatMenu - teleport. Lihat teleport.h.
//
// Struktur game (libGTASA 2.10 arm64, dicek dari disassembly):
//  - gMobileMenu+0x68 : handle tanda peta (waypoint) yang dipasang di peta jeda (PlaceRedMarker)
//  - CRadar::ms_RadarTrace : 0x30 byte per jejak, posisi di +0x08 (CVector); indeks dari GetActualBlipArrayIndex
//  - CTheZones::NavigationZoneArray : CZone 32 byte, label char[8] di +0, x1 y1 z1 x2 y2 z2 int16 di +0x10
//  - CEntity::Teleport(CVector, bool) virtual: slot dicari dari vtable pemain (alamat CPed::Teleport), lalu slot
//    yang sama dipakai untuk kendaraan (CAutomobile/CBike/CBoat/CTrain::Teleport)
//  - CGame::currArea : 0 = dunia luar
#include "teleport.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef void* (*FindPedFn)(int);
typedef void* (*FindVehFn)(int, bool);
typedef TpVec (*FindCoorsFn)(int);
typedef void  (*TeleportFn)(void*, TpVec, unsigned char);
typedef void  (*LoadFn)(const TpVec*);
typedef float (*GroundFn)(float, float);
typedef int   (*BlipIdxFn)(int);

static FindPedFn   s_FindPed;
static FindVehFn   s_FindVeh;
static FindCoorsFn s_FindCoors;
static TeleportFn  s_PedTeleport, s_EntTeleport;
static void*       s_VehTeleport[4];
static LoadFn      s_LoadScene, s_LoadCol;
static GroundFn    s_Ground;
static BlipIdxFn   s_BlipIdx;
static uint8_t*    s_MobileMenu;
static uint8_t*    s_RadarTrace;
static uint8_t*    s_Zones;
static uint16_t*   s_NumZones;
static int32_t*    s_CurrArea;
static int         s_Slot = -1;          // slot Teleport di vtable entitas (-1 belum dicari, -2 tidak ketemu)
static char        s_Status[256];

void Tp_Resolve(TpSymFn sym)
{
    s_FindPed     = (FindPedFn)sym("_Z13FindPlayerPedi");
    s_FindVeh     = (FindVehFn)sym("_Z17FindPlayerVehicleib");
    s_FindCoors   = (FindCoorsFn)sym("_Z15FindPlayerCoorsi");
    s_PedTeleport = (TeleportFn)sym("_ZN4CPed8TeleportE7CVectorh");
    s_EntTeleport = (TeleportFn)sym("_ZN7CEntity8TeleportE7CVectorh");
    s_VehTeleport[0] = sym("_ZN11CAutomobile8TeleportE7CVectorh");
    s_VehTeleport[1] = sym("_ZN5CBike8TeleportE7CVectorh");
    s_VehTeleport[2] = sym("_ZN5CBoat8TeleportE7CVectorh");
    s_VehTeleport[3] = sym("_ZN6CTrain8TeleportE7CVectorh");
    s_LoadScene   = (LoadFn)sym("_ZN10CStreaming9LoadSceneERK7CVector");
    s_LoadCol     = (LoadFn)sym("_ZN10CStreaming18LoadSceneCollisionERK7CVector");
    s_Ground      = (GroundFn)sym("_ZN6CWorld19FindGroundZForCoordEff");
    s_BlipIdx     = (BlipIdxFn)sym("_ZN6CRadar23GetActualBlipArrayIndexEi");
    s_MobileMenu  = (uint8_t*)sym("gMobileMenu");
    s_RadarTrace  = (uint8_t*)sym("_ZN6CRadar13ms_RadarTraceE");
    s_Zones       = (uint8_t*)sym("_ZN9CTheZones19NavigationZoneArrayE");
    s_NumZones    = (uint16_t*)sym("_ZN9CTheZones28TotalNumberOfNavigationZonesE");
    s_CurrArea    = (int32_t*)sym("_ZN5CGame8currAreaE");
    s_Slot = -1;
    int veh = 0; for (void* p : s_VehTeleport) if (p) veh++;
    snprintf(s_Status, sizeof(s_Status),
             "pemain %s, teleport pejalan %s, kendaraan %d/4, muat area %s/%s, tanah %s, tanda peta %s, zona %s, interior %s",
             s_FindPed ? "ada" : "-", s_PedTeleport ? "ada" : "-", veh,
             s_LoadCol ? "ada" : "-", s_LoadScene ? "ada" : "-", s_Ground ? "ada" : "-",
             Tp_HasWaypoint() ? "ada" : "-", Tp_HasZones() ? "ada" : "-", s_CurrArea ? "ada" : "-");
}

const char* Tp_LogStatus() { return s_Status; }

bool Tp_CanTeleport() { return s_FindPed && s_PedTeleport && s_Ground; }
bool Tp_HasWaypoint() { return s_MobileMenu && s_RadarTrace && s_BlipIdx; }
bool Tp_HasZones()    { return s_Zones && s_NumZones; }

bool Tp_Waypoint(TpVec* out)
{
    if (!Tp_HasWaypoint()) return false;
    int32_t h; memcpy(&h, s_MobileMenu + 0x68, 4);
    if (h == 0) return false;
    int idx = s_BlipIdx(h);
    if (idx < 0 || idx >= 250) return false;
    memcpy(out, s_RadarTrace + (size_t)idx * 0x30 + 0x08, sizeof(TpVec));
    return out->x == out->x && out->y == out->y;
}

bool Tp_ZoneCenter(const char* label, TpVec* out)
{
    if (!Tp_HasZones() || !label) return false;
    char want[8] = { 0 };
    strncpy(want, label, 7);
    int n = *s_NumZones; if (n > 380) n = 380;
    for (int i = 0; i < n; i++) {
        const uint8_t* z = s_Zones + (size_t)i * 32;
        if (memcmp(z, want, 8) != 0) continue;
        int16_t c[6]; memcpy(c, z + 0x10, 12);
        out->x = 0.5f * (c[0] + c[3]); out->y = 0.5f * (c[1] + c[4]); out->z = 0.5f * (c[2] + c[5]);
        return true;
    }
    return false;
}

bool Tp_PlayerPos(TpVec* out)
{
    if (s_FindCoors) { *out = s_FindCoors(-1); return true; }
    void* ped = s_FindPed ? s_FindPed(-1) : nullptr;
    if (!ped) return false;
    const uint8_t* e = (const uint8_t*)ped;
    const float* m = *(const float* const*)(e + 0x18);               // CMatrix* (posisi +0x30) atau CSimpleTransform
    const float* p = m ? m + 12 : (const float*)(e + 0x08);
    out->x = p[0]; out->y = p[1]; out->z = p[2];
    return true;
}

// slot CEntity::Teleport di vtable: cari alamat CPed::Teleport di vtable pemain
static int TeleportSlot(void* ped)
{
    if (s_Slot != -1) return s_Slot;
    s_Slot = -2;
    void* const* vt = *(void* const* const*)ped;
    if (!vt || !s_PedTeleport) return s_Slot;
    for (int i = 0; i < 64; i++) if (vt[i] == (void*)s_PedTeleport) { s_Slot = i; break; }
    return s_Slot;
}

int Tp_Go(TpVec t, int mode, TpVec* landed)
{
    if (!Tp_CanTeleport()) return TP_ERR_NOFUNC;
    if (s_CurrArea && *s_CurrArea != 0) return TP_ERR_INTERIOR;
    void* ped = s_FindPed(-1);
    if (!ped) return TP_ERR_NOPED;
    void* veh = s_FindVeh ? s_FindVeh(-1, false) : nullptr;
    TeleportFn vehFn = nullptr;
    if (veh) {
        int slot = TeleportSlot(ped);
        if (slot < 0) return TP_ERR_VEHICLE;
        void* const* vt = *(void* const* const*)veh;
        vehFn = vt ? (TeleportFn)vt[slot] : nullptr;
        if (!vehFn || vehFn == s_EntTeleport) return TP_ERR_VEHICLE;
    }
    if (s_LoadCol) s_LoadCol(&t);                       // tabrakan area tujuan dulu: tanah bisa dicari
    if (mode == TP_GROUND) {
        float z = s_Ground(t.x, t.y);                   // permukaan teratas (jalan/tanah/atap)
        t.z = z + (veh ? 1.5f : 1.0f);
    }
    if (s_LoadScene) s_LoadScene(&t);                   // model sekitar tujuan (tidak jatuh menembus dunia)
    if (veh) vehFn(veh, t, 0);
    else s_PedTeleport(ped, t, 0);
    if (landed) *landed = t;
    return TP_OK;
}

const char* Tp_Error(int code)
{
    switch (code) {
    case TP_ERR_NOPED:    return "Pemain tidak ditemukan";
    case TP_ERR_INTERIOR: return "Keluar dari interior dulu";
    case TP_ERR_NOFUNC:   return "Teleport tidak tersedia di versi game ini";
    case TP_ERR_VEHICLE:  return "Kendaraan ini tidak bisa diteleport, turun dulu";
    }
    return "Gagal";
}
