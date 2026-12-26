// shader_cache.h - cache program shader di disk (lihat shader_cache.cpp)
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace iris::shader {

enum { PCR_NONE = 0, PCR_HIT, PCR_SAVED, PCR_STALE, PCR_COMPILED, PCR_FAIL };
struct ProgCacheResult { int kind; float ms; bool compileFailed, linkFailed; char log[3072]; };

bool     ProgCache_Init();                     // hook impor glCompileShader/glGetShaderiv/glLinkProgram libGTASA
bool     ProgCache_InstallSlots(uintptr_t sCompile, uintptr_t sGetShaderiv, uintptr_t sLink);
bool     ProgCache_GameHooked();               // true = Build dibungkus: uji compile+link terpisah tidak perlu
bool     ProgCache_CallBuild(bool (*build)(void*, const char*, const char*), void* self, const char* pxl, const char* vtx,
                             ProgCacheResult* res);
unsigned ProgCache_LoadInternal(const char* vs, const char* fs);            // 0 = tidak ada di cache
void     ProgCache_HintInternal(unsigned prog);                              // sebelum glLinkProgram
void     ProgCache_SaveInternal(unsigned prog, const char* vs, const char* fs, float ms);
void     ProgCache_LogDelta();                 // thread render: program baru sejak catatan sebelumnya
uint64_t ProgCache_Fnv(const void* data, size_t n, uint64_t h);
void     ProgCache_Key(char kind, const char* vs, const char* fs, uint64_t* k1, uint64_t* k2);
// uji
void     ProgCache_TestReset(bool unhook);
int      ProgCache_TestDeferred();
void     ProgCache_TestStats(int* hit, int* saved, int* stale, int* compiled, int* fail);

} // namespace iris::shader
