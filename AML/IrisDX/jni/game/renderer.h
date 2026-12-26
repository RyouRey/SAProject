// renderer.h - CRenderer game: daftar entitas terlihat, sektor dunia, menggambar ulang entitas, dan bagian gambar game yang
// digantikan IrisDX.
//   daftar terlihat & LOD terlihat frame ini (dibangun game sebelum RenderScene), sektor dunia (CWorld::ms_aSectors 120x120
//   bangunan, ms_aRepeatSectors 16x16 objek)
//   RenderOneNonRoad (thread game, perintah masuk RenderQueue) untuk pass bayangan. RQ_Command_rqDisableCull (thread render):
//   es2SetCull dipaksa mati, karena RenderOneNonRoad mengembalikan CULLBACK setelah tiap entitas bersisi dua
//   dilewati selama dunia IrisDX aktif: CMirrors::RenderReflections (peta pantulan mobil), CCoronas::RenderReflections (corona di
//   jalan basah) & RenderSunReflection (diganti pantulan layar & kilau), CClouds::RenderBottomFromHeight, target bayangan game
//   (emu_BindShadowRenderTarget + emu_ResolveShadowTarget: berganti FBO di tengah dunia = 4 data keluar-masuk memori),
//   CRealTimeShadowManager::DoShadowThisFrame. CWaterLevel::RenderBoatWakes ditunda sampai sesudah pass cahaya
// Akses field cepat untuk pointer entitas dari daftar game sendiri (CEntity arm64, libGTASA 2.10):
//   m_pMat 0x18, m_pRwObject 0x20, flag 0x28 (bit 7 terlihat), area 0x4b, numLodChildren 0x58, tipe 0x5a & 7.
#pragma once
#include <stdint.h>

namespace iris::game::renderer {

bool Init();                                   // false kalau daftar terlihat / RenderOneNonRoad / RwRenderStateSet tidak ada
bool HaveNoCull();

// ---- entitas
int  Visible(void* const** list);              // jumlah (<= 1000) + daftar
int  VisibleLods(void* const** list);
// entitas statis di sektor yang memotong kotak xy dunia (maks maxCells sektor per sumbu): bangunan (sektor 50 m)
// dan/atau objek (sektor ulang). Hanya yang terlihat, punya objek RW, bukan induk LOD, di area sekarang (atau 13 = semua).
typedef void (*EntityFn)(void* e, void* user);
void ScanSectors(float x0, float y0, float x1, float y1, int maxCells, bool buildings, bool objects, EntityFn fn, void* user);

inline int  Type(const void* e)        { return ((const uint8_t*)e)[0x5a] & 7; }
inline bool IsVisible(const void* e)   { return (((const uint8_t*)e)[0x28] & 0x80) != 0; }
inline bool HasRw(const void* e)       { return *(void* const*)((const uint8_t*)e + 0x20) != nullptr; }
inline int  AreaOf(const void* e)      { return ((const uint8_t*)e)[0x4b]; }
inline int  LodChildren(const void* e) { return ((const uint8_t*)e)[0x58]; }
inline void Pos(const void* e, float p[3])
{
    const float* m = *(const float* const*)((const uint8_t*)e + 0x18);                // CMatrix, atau CSimpleTransform
    const float* t = m ? m + 12 : (const float*)((const uint8_t*)e + 0x08);
    p[0] = t[0]; p[1] = t[1]; p[2] = t[2];
}

// himpunan pointer per pengumpulan (tanpa duplikat, thread game): Begin lalu Insert (false = sudah ada / penuh)
void SetBegin();
bool SetInsert(void* p);

// ---- menggambar ulang (thread game)
void RenderEntity(void* e);
// state RW caster: ztest, zwrite, src/dst blend, vertex alpha, fog, cull, alpha ref, mengikuti urutan RenderQueue: Save sekali,
// Apply sebelum tiap kelompok caster (RenderOneNonRoad mengubah sebagian), Restore.
struct CasterStates { void* v[8]; };
void CasterStatesSave(CasterStates* saved);
void CasterStatesApply();
void CasterStatesRestore(const CasterStates& saved);
void ForceNoCull(bool on);                     // thread render

// ---- bagian game yang digantikan (thread game). false = fungsinya tidak ditemukan, tetap jalan seperti biasa
bool InstallReplaced();
void SkipReplaced(bool on);                    // semua di atas kecuali bayangan real-time; hanya di antara frame
void SkipRealtimeShadows(bool on);             // bayangan ped & kendaraan: kembali lebih awal = jalur game saat slot habis
void DeferWakes(bool on);                      // jejak perahu ditunda sampai sesudah pass cahaya (air belum tergambar sebelumnya)
void FlushWakes();                             // gambar jejak yang ditunda

} // namespace iris::game::renderer
