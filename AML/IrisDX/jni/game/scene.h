// scene.h - daftar entitas dunia game untuk pass bayangan matahari & bulan, yang menggambar ulang entitas dari arah cahaya:
//   daftar terlihat & LOD terlihat frame ini (CRenderer, dibangun game sebelum RenderScene), sektor dunia
//   (CWorld::ms_aSectors 120x120 bangunan, ms_aRepeatSectors 16x16 objek), area interior sekarang.
// Akses field cepat untuk pointer entitas dari daftar game sendiri (CEntity arm64, libGTASA 2.10):
//   m_pMat 0x18, m_pRwObject 0x20, flag 0x28 (bit 7 terlihat), area 0x4b, numLodChildren 0x58, tipe 0x5a & 7.
#pragma once
#include <stdint.h>

namespace iris::game::scene {

bool Init();                                   // false kalau daftar terlihat tidak ada
bool HaveSectors();

int  VisibleEntities(void* const** list);      // jumlah (<= 1000) + daftar
int  VisibleLods(void* const** list);
int  CurrArea();                               // CGame::currArea (0 = luar)

// entitas statis di sektor yang memotong kotak xy dunia (maks maxCells sektor per sumbu): bangunan (sektor 50 m)
// dan/atau objek (sektor ulang). Hanya yang terlihat, punya objek RW, bukan induk LOD, di area sekarang (atau 13 = semua).
typedef void (*EntityFn)(void* e, void* user);
void ScanSectors(float x0, float y0, float x1, float y1, int maxCells, bool buildings, bool objects, EntityFn fn, void* user);

// field cepat (pointer dari daftar game)
inline int  Type(const void* e)        { return ((const uint8_t*)e)[0x5a] & 7; }
inline bool IsVisible(const void* e)   { return (((const uint8_t*)e)[0x28] & 0x80) != 0; }
inline bool HasRw(const void* e)       { return *(void* const*)((const uint8_t*)e + 0x20) != nullptr; }
inline int  Area(const void* e)        { return ((const uint8_t*)e)[0x4b]; }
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

void ResetForTest();

} // namespace iris::game::scene
