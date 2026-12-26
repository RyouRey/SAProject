// reflmap.h - dua gambar bawaan game yang urutannya diatur IrisDX:
//   CMirrors::RenderReflections     peta pantulan bola untuk mobil (dunia digambar ulang tiap frame). Selama IrisDX aktif mobil memantulkan
//                                   layar & langit, jadi peta ini dilewati (lebih ringan, tanpa beda gambar).
//   CWaterLevel::RenderBoatWakes    jejak perahu, digambar game di tengah dunia: ditunda sampai air IrisDX jadi, supaya tidak tertutup.
#pragma once

namespace iris::game::reflmap {

bool Install();
void SkipReflections(bool on);     // thread game
void DeferWakes(bool on);          // thread game, sebelum dunia digambar
void FlushWakes();                 // gambar jejak perahu yang ditunda (kalau ada)
void ResetForTest();

} // namespace iris::game::reflmap
