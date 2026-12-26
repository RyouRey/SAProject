// rtshadow.h - bayangan real-time game (ped & kendaraan) tidak diminta selama bayangan IrisDX menggantikannya.
//   CRealTimeShadowManager::DoShadowThisFrame (thread game, dari PreRender) = satu-satunya pintu entitas meminta slot.
//   Kembali lebih awal sama dengan jalur game saat slot habis: slot lama memudar sendiri, entitas memakai bayangan
//   gumpalan, dan kekuatannya 0 dari timecyc. Opsi Bayangan di menu tidak disentuh.
#pragma once

namespace iris::game::rtshadow {

bool Install();
void Skip(bool on);

} // namespace iris::game::rtshadow
