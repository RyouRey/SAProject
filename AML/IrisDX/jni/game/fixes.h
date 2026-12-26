// fixes.h - pencegah crash game saat LOD baru muncul (lebih sering di jarak pandang jauh).
//   sortLODs: CRenderer::RenderEverythingBarRoads mengurutkan LOD terlihat (qsort) menurut ID buffer GPU:
//   entitas->rwObject (+0x20) -> atomic (+0x30 geometry) -> resEntry (+0x98) -> array (+0x5c) -> ID (+0x30).
//   Game tidak memeriksa array: LOD yang baru masuk jarak pandang sudah punya resEntry tapi array-nya belum dibuat
//   thread RenderQueue -> emu_ArraysGetID(NULL) -> SIGSEGV alamat 0x30. Versi ini sama persis, hanya NULL = ID 0.
#pragma once
#include <stdint.h>

namespace iris::game::fixes {

bool     Install();
unsigned LodWithoutBuffer();          // berapa kali LOD tanpa buffer dilewati
uint64_t LodBufferIdForTest(const void* entity);

} // namespace iris::game::fixes
