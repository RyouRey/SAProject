// lighting.h - pencahayaan per entitas game (#4): CPed/CVehicle/CObject::SetupLighting (sebelum entitas digambar,
// thread game) & RemoveLighting (sesudahnya). Sink dipanggil setelah fungsi game (SetupLighting) / sebelum
// (RemoveLighting); isi CPhysical::m_lightingFromCollision dibaca lewat game/entity.
//   Nilai itu = CColTriangle::CalculateLighting(cahaya permukaan di bawah, 0.5): 0.5 x (nibble siang/15 x (1 - DN) +
//   nibble malam/15 x DN), DN = CCustomBuildingDNPipeline::m_fDNBalanceParam (diisi sel foto game/lights).
#pragma once

namespace iris::game::lighting {

struct Sink
{
    void (*setup)(const void* entity);   // setelah SetupLighting game
    void (*remove)(const void* entity);  // sebelum RemoveLighting game
};
bool Install(const Sink& s);             // true kalau minimal satu pasang hook terpasang
float DayNightBalance();                 // m_fDNBalanceParam, -1 kalau tidak ada
// nibble siang/15 (0 teduh .. 1 terbuka) dari cahaya tabrakan entitas; -1 kalau tidak diketahui (bukan CPhysical,
// DN > 0.5: nibble malam yang dominan tidak memberi tahu langit)
float SkyOpenness(const void* entity);

// ---- uji
void* HookFnForTest(int kind, bool setup);  // kind 0 ped, 1 kendaraan, 2 objek
void  ResetForTest();

} // namespace iris::game::lighting
