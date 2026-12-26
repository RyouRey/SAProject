// rwmaterial.h - material RenderWare yang sedang digambar (thread game, pipeline RW sebelum draw masuk RenderQueue):
//   RxOpenGLMeshInstanceData::DrawStored(this)              -> RpMaterial di this+0x48 (bangunan, mobil, matfx)
//   _rwOpenGLLightsSetMaterialProperties(RpMaterial*, flag) -> pipeline bawaan dengan lighting (ped, objek)
//   _rwOpenGLSetRenderState(NoExtras)(TEXTURERASTER, raster) -> raster saja (sprite, efek, HUD, pipeline lain)
//   AtomicDefaultRenderCallBack(RpAtomic*)                   -> awal/akhir render atom: indeks model IDE
//                                                               (CVisibilityPlugins::GetModelInfoIndex, -1 = bukan
//                                                               model atomik: ped & kendaraan)
//   RwTextureDestroy / RwRasterDestroy                       -> pointer tidak berlaku lagi (cache)
//   RpMaterial+0 = RwTexture*, RwTexture+0 = RwRaster*, RwTexture+0x20 = nama[32] (RwTextureSetName 2.10)
#pragma once
#include <stdint.h>

namespace iris::game::rwmaterial {

struct Handlers
{
    void (*mesh)(uintptr_t tex, uintptr_t raster, const char* name);   // tex 0 = mesh tanpa tekstur (name nullptr)
    void (*raster)(uintptr_t raster);
    void (*atomic)(int modelIndex, bool begin);
    void (*destroyTexture)(uintptr_t tex);                             // bisa dari thread lain (streaming)
    void (*destroyRaster)(uintptr_t raster);
};

// lapisan tembus pandang kendaraan yang di game ikut menulis kedalaman, sehingga menutupi apa pun di belakangnya:
//   baling-baling & rotor berputar (nama frame "moving_rotor*", "moving_prop*", "toprotor", "rearrotor"), satu atom
//   kaca (mesh DrawStored dengan alpha RpMaterial < 255). Mobil yang memudar tidak ikut: alphanya dari emu_EnableAlphaModulate
// dipanggil sebelum & sesudah digambar, tidak pernah bersarang. Butuh Install; sebelum atau sesudahnya sama saja.
void OnSheer(void (*fn)(bool begin));

bool Install(const Handlers& h);       // false kalau simbol / hook tidak ada (handler yang terpasang tetap aman)

// ---- uji: jalur hook tanpa fungsi asli
void TestMaterial(const void* rpMaterial);
void TestInstance(const void* instanceData);
void TestRaster(const void* raster);
bool TestIsSpinner(const char* frameName);
void TestSheer(bool begin);
void TestAtomic(const void* atomic, void (*body)());
bool TestDrawStored(const void* instanceData, uint64_t (*draw)(void*));    // seperti hook DrawStored; true kalau dianggap kaca kendaraan
void TestDestroy(const void* tex, const void* raster);
void ResetForTest();

} // namespace iris::game::rwmaterial
