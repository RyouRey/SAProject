// traffic.h - status lampu lalu lintas dari CTrafficLights (nilai yang sama dengan yang digambar game).
#pragma once

namespace iris::game::traffic {

enum Light { GREEN = 0, AMBER = 1, RED = 2, OFF = 3 };   // nilai kembali LightForCars*_Visual (kode libGTASA)

bool Init();
// status untuk kepala lampu lalu lintas entitas e (arah dari FindTrafficLightType); -1 kalau tidak diketahui
int  CarLight(const void* e);
int  PedLight();                                         // LightForPeds, -1 kalau tidak ada

// CTrafficLights::DisplayActualLight(entitas): konteks entitas selama fungsi jalan (AddLight lampu titik 14 m di
// tengah kepala lampu berasal dari sini) + genangan tekstur aditif CShadows::StoreStaticShadow bisa dilewati.
bool InstallDisplayHooks(bool (*skipGround)());
const void* CurrentEntity();
// kepala lampu (2dfx lampu model) yang warnanya = state, aturan warna game (merah > 200: hijau > 100 = kuning, lain
// merah; selain itu hijau). Kepala di sisi +y model menghadap depan model, -y ke belakang (aturan corona game).
// Arah mendatar. Hasil = jumlah.
struct Head { float pos[3], dir[3]; };
int  Heads(const void* e, int state, Head* out, int max);

void TestDisplay(const void* e, void (*body)());
bool TestGroundAllowed();
void ResetForTest();

} // namespace iris::game::traffic
