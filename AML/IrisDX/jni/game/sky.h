// sky.h - benda langit bawaan game yang digantikan IrisDX (libGTASA 2.10): bulan & bintang di CClouds::Render,
// corona & lens flare matahari di CCoronas::DoSunAndMoon. Tiap tambalan menjadikan cabang bersyarat game sendiri
// tanpa syarat (jalur "tidak digambar" milik game); letaknya dicari dari pola kode di fungsi itu, bukan alamat tetap.
#pragma once
#include <stdint.h>

namespace iris::game::sky {

bool SkipMoon();        // CClouds::Render  "cmp w9, #0xdb ; b.gt"  (bulan terlalu redup)       -> b
bool SkipStars();       // CClouds::Render  "cmp w9, #0x10 ; b.lo"  (jam 6..21: tanpa bintang)  -> b (11 bintang + bintang besar)
bool SkipSunCorona();   // DoSunAndMoon     "fcmp s0, s1 ; b.le"    (matahari > -0.1)           -> b (posisi layar tetap dihitung)

// adegan yang akan digambar punya langit (game melewati CClouds::Render kalau CMirrors::TypeOfMirror bukan 0)
bool SceneHasSky();

// ---- uji
// alamat B.cond (cond) tepat setelah kata cmpWord; 0 kalau tidak ada atau lebih dari satu
uintptr_t FindCmpBranch(const uint32_t* code, int n, uintptr_t pc0, uint32_t cmpWord, int cond);
bool SkipAt(const char* what, uintptr_t lo, uintptr_t hi, uint32_t cmpWord, int cond);
void ForceResultForTest(int r);         // -1 asli, 0 semua gagal, 1 semua berhasil tanpa menulis
enum : uint32_t { CMP_W9_DB = 0x71036D3Fu, CMP_W9_10 = 0x7100413Fu, FCMP_S0_S1 = 0x1E212000u };

} // namespace iris::game::sky
