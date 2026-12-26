// renderer.h - menggambar ulang entitas lewat pipeline game sendiri (pass bayangan matahari & bulan):
//   CRenderer::RenderOneNonRoad (thread game, perintah masuk RenderQueue), state RW yang diubah selama pass,
//   RQ_Command_rqDisableCull (thread render): es2SetCull dipaksa mati - RenderOneNonRoad mengembalikan CULLBACK
//   setelah tiap entitas bersisi dua, jadi state RW saja tidak cukup (atap terowongan, kolong jembatan & interior
//   bersisi satu ikut menghalangi cahaya).
#pragma once

namespace iris::game::renderer {

bool Init();                               // false kalau RenderOneNonRoad / RwRenderStateSet tidak ada
bool HaveNoCull();

void RenderEntity(void* e);                // thread game

// state RW caster: ztest, zwrite, src/dst blend, vertex alpha, fog, cull, alpha ref. Thread game, mengikuti
// urutan RenderQueue: Save sekali, Apply sebelum tiap kelompok caster (RenderOneNonRoad mengubah sebagian), Restore.
struct CasterStates { void* v[8]; };
void CasterStatesSave(CasterStates* saved);
void CasterStatesApply();
void CasterStatesRestore(const CasterStates& saved);
// lapisan tembus pandang di atas dunia: uji kedalaman saja, campur alpha biasa, tanpa culling
void BlendStatesApply();

void ForceNoCull(bool on);                 // thread render

void ResetForTest();

} // namespace iris::game::renderer
