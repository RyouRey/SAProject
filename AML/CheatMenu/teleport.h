// CheatMenu - teleport (GTA SA Android 2.10 64-bit). Tanpa AML: simbol game diminta lewat fungsi pencari,
// jadi bisa diuji di host dengan simbol palsu.
#pragma once

struct TpVec { float x, y, z; };
typedef void* (*TpSymFn)(const char* name);

enum { TP_EXACT = 0, TP_GROUND = 1 };   // posisi persis (slot tersimpan) / cari tanah dari atas (peta, lokasi)
enum { TP_OK = 0, TP_ERR_NOPED = -1, TP_ERR_INTERIOR = -2, TP_ERR_NOFUNC = -3, TP_ERR_VEHICLE = -4 };

void        Tp_Resolve(TpSymFn sym);
bool        Tp_CanTeleport();                       // pemain & fungsi teleport ada
bool        Tp_HasWaypoint();                       // simbol tanda peta ada
bool        Tp_HasZones();                          // simbol zona ada
bool        Tp_Waypoint(TpVec* out);                // posisi tanda peta (z = 0), false = tidak ada tanda
bool        Tp_ZoneCenter(const char* label, TpVec* out);   // pusat zona navigasi (label info.zon, mis. "STRIP2")
bool        Tp_PlayerPos(TpVec* out);
int         Tp_Go(TpVec target, int mode, TpVec* landed);   // dijalankan di thread game (CGame::Process)
const char* Tp_Error(int code);
const char* Tp_LogStatus();                         // ringkasan simbol untuk log
