// lights.h - lampu dari game:
//   1. CPointLights::AddLight: tiap lampu yang diminta game diteruskan ke sink (thread game) beserta SUMBERNYA, yaitu
//      fungsi game pemanggil, dicocokkan dengan rentang fungsi di tabel simbol libGTASA (alamat + ukuran).
//      14 fungsi pemanggil di libGTASA 2.10 (semua panggilan bl AddLight di kode game).
//   2. Sel foto: nilai siang/malam lampu game (GetDayNightBalance yang di-inline ke ProcessLightsForEntity dan
//      m_fDNBalanceParam jendela bangunan) diambil dari *value, bukan dari jam game.
#pragma once
#include <stdint.h>

namespace iris::game::lights {

enum Source
{
    SRC_OTHER = 0,          // pemanggil tidak dikenal (mod lain)
    SRC_ENTITY_2DFX,        // CEntity::ProcessLightsForEntity: lampu 2dfx bangunan/objek (lampu jalan, neon, jendela)
    SRC_ENTITY_PRERENDER,   // CEntity::PreRender: efek entitas (mis. lampu objek khusus)
    SRC_FIRE,               // CFire::ProcessFire
    SRC_EXPLOSION,          // CExplosion::Update
    SRC_WEAPON,             // CWeapon::FireInstantHit, FireInstantHitFromCar2, FireOneInstantHitRound (moncong)
    SRC_PLANE_GUN,          // CVehicle::DoPlaneGunFireFX
    SRC_VEHICLE_LIGHTS,     // CVehicle::DoVehicleLights (lampu depan/belakang)
    SRC_AUTOMOBILE,         // CAutomobile::PreRender (sirene, lampu khusus)
    SRC_BIKE,               // CBike::PreRender
    SRC_TRAFFIC,            // CTrafficLights::DisplayActualLight
    SRC_SCRIPT,             // CRunningScript (opcode lampu skrip)
    SRC_COUNT
};
const char* SourceName(int s);

struct Light
{
    int         type;           // jenis CPointLights (0 titik, 1 arah, 2 anti, 3/4 kabut)
    float       pos[3];
    float       dir[3];
    float       range;
    float       rgb[3];         // warna yang diminta (sebelum pudar jarak game)
    int         fogType;
    bool        extraShadows;
    const void* ignore;         // entitas yang diabaikan (argumen AddLight / pCastingEntity)
    int         source;         // Source
    // ---- konteks panggilan (sink AddLight; Registered: hanya slot)
    int         slot;           // indeks di CPointLights::aLights kalau diterima game, -1 = ditolak (jauh / penuh)
    const void* owner;          // entitas ProcessLightsForEntity (pemilik lampu 2dfx), nullptr
    float       corona;         // ukuran corona 2dfx yang cocok (posisi & jangkauan sama), 0 = tidak ada
    const void* vehicle;        // jenis 1 dari DoVehicleLights: kendaraannya (game/vehicle), nullptr
    bool        vehicleFront;   //   searah depan kendaraan (sorot pusat mobil) / ke belakang (lampu rem merah)
    const void* traffic;        // entitas DisplayActualLight (lampu titik 14 m lampu lalu lintas), nullptr
};

typedef void (*Sink)(const Light& l, void* user);

// pasang hook AddLight (lampu tetap diteruskan ke game; sink dipanggil SESUDAH fungsi game). false kalau AddLight
// tidak ada/hook gagal.
bool Install(Sink sink, void* user);

// CPointLights::aLights[NumLights] (CRegisteredPointLight 0x38: posisi 0, arah 0x0C, jangkauan 0x18, rgb 0x1C,
// pCastingEntity 0x28, jenis 0x30, kabut 0x31): lampu yang diterima game frame ini
int  RegisteredCount();
bool Registered(int i, Light* out);

// GenerateLightsAffectingObject (lampu arah tambahan verteks ped/objek/kendaraan & total cahaya untuk logika game):
// lampu bertanda (bit = slot) dilewati agar tidak terhitung dua kali dengan shader; totalnya tetap dihitung.
bool InstallShading();
void SetHandled(uint32_t mask);
uint32_t Handled();
// total cahaya game untuk satu lampu di titik p (rumus GenerateLightsAffectingObject)
float GameTotal(const float lightPos[3], float range, const float rgb[3], const float p[3]);

// CEntity::ProcessLightsForEntity: pemilik lampu 2dfx + bentuk (ukuran corona). Lampu 2dfx satu arah (flag 0x800)
// yang dilihat dari belakang dimatikan game (bukan hanya corona-nya): arahnya dibalik selama fungsi game jalan, lalu
// corona "mati" game didaftarkan sendiri (cahaya tetap ada, titik cahayanya memudar seperti asli).
bool InstallEntityLights();
int  Classify(uintptr_t returnAddr);      // Source dari alamat kembali
int  KnownCallers();                      // jumlah rentang fungsi pemanggil yang terbaca (harap 14)

// sel foto: false kalau tidak terpasang (alasan di log). value dibaca game tiap frame (0 siang .. 1 malam).
bool InstallPhotocell(const volatile float* value);

// ---- untuk uji
void* HookFnForTest();
void  TestEntityLights(void* ent, void (*body)());       // badan hook ProcessLightsForEntity
uint32_t TestGenLights(const float p[3], float* total);   // badan hook GenerateLightsAffectingObject (bit lampu dilewati)
void  ResetForTest();
enum class Patch { Ok, NotFound, Mismatch, WriteFailed };
// fn = awal ProcessLightsForEntity; clock = alamat {menit, jam, detik} yang harus dibaca kode di fn+0x30..0x44
Patch PatchDayNightBalance(uintptr_t fn, const uintptr_t clock[3], const volatile float* value);

} // namespace iris::game::lights
