// Kategori 1 - Memory Management. Model dan texture punya budget sendiri-sendiri:
//   model   = CStreaming::ms_memoryAvailable (byte)
//   texture = batas texel di TextureDatabaseRuntime::UpdateStreaming (lihat patch.cpp)
#include "limitadjustment.h"
#include <stdio.h>

static volatile int* s_avail;
static volatile int* s_used;
static volatile int* s_texels;
static int s_peak, s_texPeak, s_logged;
static bool s_texFull;

static int TexBudget() { return g_patched && g_cfg.textureBudget ? g_cfg.textureBudget : 45; }
static double Mb(int v) { return v / 1048576.0; }

void MemoryInit() {
    s_avail  = (int*)GameSym("_ZN10CStreaming18ms_memoryAvailableE");
    s_used   = (int*)GameSym("_ZN10CStreaming13ms_memoryUsedE");
    s_texels = (int*)GameSym("_ZN22TextureDatabaseRuntime12storedTexelsE");
}
// Game menulis 50 MB lalu membaca stream.ini saat start. Budget hanya pernah dinaikkan, tidak diturunkan.
void MemoryTick() {
    if (!s_avail || !g_patched || !g_cfg.modelMemoryMb) return;
    int want = g_cfg.modelMemoryMb << 20, now = *s_avail;
    if (now >= want) return;
    *s_avail = want;
    if (s_logged < 4) { s_logged++; Log("Memory model: %.1f MB -> %.1f MB", Mb(now), Mb(want)); }
}
void MemorySecond() {
    if (s_used && *s_used > s_peak) s_peak = *s_used;
    if (s_texels) {
        int t = *s_texels;
        if (t > s_texPeak) s_texPeak = t;
        if (!s_texFull && t >= TexBudget() << 20) {
            s_texFull = true;
            Log("!! PENUH: budget texture %d, game mulai membuang texture", TexBudget());
        }
    }
}
void MemoryTable() {
    if (s_avail && s_used)
        Log("[1] MODEL  : dipakai %.1f / %.1f MB | puncak %.1f MB", Mb(*s_used), Mb(*s_avail), Mb(s_peak));
    if (s_texels)
        Log("[1] TEXTURE: dipakai %.1f / %d | puncak %.1f (setara texture 1024x1024)",
            Mb(*s_texels), TexBudget(), Mb(s_texPeak));
}
void MemoryStatus(char* out, size_t n) {
    snprintf(out, n, "model %.1f/%.1f MB | texture %.1f/%d", s_used ? Mb(*s_used) : 0.0,
             s_avail ? Mb(*s_avail) : 0.0, s_texels ? Mb(*s_texels) : 0.0, TexBudget());
}
