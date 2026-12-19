// Kategori 1 - Memory Management
#include "salimiter.h"
#include <stdio.h>

static volatile int* s_avail; // budget streaming gabungan (tekstur + geometri)
static volatile int* s_used;
static int s_peak, s_lastAvail;

void MemoryInit() {
    s_avail = (int*)GameSym("_ZN10CStreaming18ms_memoryAvailableE");
    s_used  = (int*)GameSym("_ZN10CStreaming13ms_memoryUsedE");
}
void MemorySecond() {
    if (!s_avail || !s_used) return;
    int a = *s_avail, u = *s_used;
    if (u > s_peak) s_peak = u;
    if (a != s_lastAvail) {
        Log("Budget memory streaming: %.1f MB -> %.1f MB", s_lastAvail / 1048576.0, a / 1048576.0);
        s_lastAvail = a;
    }
}
void MemoryTable() {
    if (!s_avail || !s_used) return;
    Log("[1] MEMORY: budget %.1f MB | dipakai %.1f MB | puncak %.1f MB",
        *s_avail / 1048576.0, *s_used / 1048576.0, s_peak / 1048576.0);
}
void MemoryStatus(char* out, size_t n) {
    if (s_avail && s_used)
        snprintf(out, n, "memory %.1f/%.1f MB", *s_used / 1048576.0, *s_avail / 1048576.0);
    else
        snprintf(out, n, "memory ?");
}
