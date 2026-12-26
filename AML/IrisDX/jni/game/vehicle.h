// vehicle.h - lampu kendaraan dari fungsi game (thread game, PreRender kendaraan):
//   CVehicle::DoVehicleLights(mat, flag)  -> kendaraan yang sedang diproses + arah depan (konteks untuk AddLight
//                                            jenis 1 dari fungsi ini: sorot pusat mobil ke depan / lampu rem merah)
//   DoHeadLightEffect(jenis, mat, sisi, mati) -> lampu depan yang menyala: dummy model (CVehicleModelInfo +0x90,
//                                            dummy 0 utama, 2 kedua; kiri = x dicerminkan). Kereta = jenis kendaraan
//                                            6 (+0x738) kecuali trem (model 449)
//   DoHeadLightReflectionSingle/Twin      -> genangan cahaya tekstur (CShadows) dilewati kalau lampu depannya diterima
//   DoTailLightEffect(id, mat, kanan, mati, flag, lampuMenyala) -> lampu belakang per sisi (dummy 1 & 3, dicatat
//                                            dari id 0). Keadaan CVehicle (DWARF 2.10): flag 0x568 (rem tangan bit 5),
//                                            pengemudi 0x5A0, gas 0x608, rem 0x60C, gigi 0x628; kecepatan 0x68
//   Lampu mundur tidak ada di game: posisinya sisi dalam lampu belakang utama, titik cahayanya didaftarkan di sini.
#pragma once

namespace iris::game::vehicle {

enum Kind { HEAD = 0, TRAIN = 1, REAR = 2, REVERSE = 3 };

struct Lamp
{
    int         kind;
    float       pos[3], dir[3], up[3];     // dunia; dir = arah sorot (depan / belakang kendaraan), up = atas kendaraan
    const void* veh;
    bool        brake;                     // REAR: sedang mengerem (rem > 0, rem tangan lepas, ada pengemudi)
    bool        twin;                      // REAR: dua lampu per sisi (dummy 1 & 3)
};

struct Handlers
{
    bool (*lamp)(const Lamp& l);           // true = diterima (lampu fisika IrisDX): REVERSE -> titik cahaya didaftarkan,
                                           // HEAD/TRAIN -> genangan tekstur game dilewati
};

// head: hook DoHeadLightEffect + refleksi; rear: DoTailLightEffect. DoVehicleLights selalu kalau salah satunya.
bool Install(const Handlers& h, bool head, bool rear);
bool HaveHead();
bool HaveRear();

// konteks DoVehicleLights (thread game): kendaraan, arah depan, lampu yang diterima sejauh ini di panggilan itu
const void* Current(float fwd[3], int* heads, int* rears);
const void* PlayerVehicle();               // FindPlayerVehicle(-1, false)

// ---- uji: badan hook tanpa fungsi asli
void TestDoVehicleLights(void* veh, const float mat[16], void (*body)());
void TestHeadLight(void* veh, int type, const float mat[16], bool right, bool off);
void TestTailLight(void* veh, int id, const float mat[16], bool right, bool off, bool lightsOn);
bool TestReflectionSkipped(void* veh);
void ResetForTest();

} // namespace iris::game::vehicle
