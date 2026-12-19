// Kategori 5 - Performance (FPS, frame time, bebas memakai semua core)
#include "limitadjustment.h"
#include <stdio.h>
#include <dirent.h>
#include <stdlib.h>
#include <sys/syscall.h>
#include <unistd.h>

static volatile uint32_t* s_frame;
static volatile int*      s_maxFps; // RsGlobal.maxFPS (+0x10)
static uint32_t s_last, s_frames, s_total;
static uint64_t s_windowStart, s_lastChange, s_longest;

void PerfInit() {
    s_frame = (uint32_t*)GameSym("_ZN6CTimer14m_FrameCounterE");
    char* rs = (char*)GameSym("RsGlobal");
    s_maxFps = rs ? (int*)(rs + 0x10) : nullptr;
    if (s_frame) s_last = *s_frame;
}
void PerfTick(uint64_t now) {
    if (!s_frame) return;
    if (!s_windowStart) s_windowStart = s_lastChange = now;
    uint32_t f = *s_frame, d = f - s_last;
    if (!d) return;
    if (d < 1000) { // lonjakan besar = penghitung di-reset
        s_frames += d;
        if (now - s_lastChange > s_longest) s_longest = now - s_lastChange;
    }
    s_total += d < 1000 ? d : 0;
    s_last = f;
    s_lastChange = now;
}
void PerfStatus(uint64_t now, char* out, size_t n) {
    int frames, late; double avg, longest;
    if (FrameStats(&frames, &avg, &longest, &late)) { // diukur di setiap tukar gambar
        uint64_t w = now - s_windowStart;
        snprintf(out, n, "FPS %.1f (limit %d) | frame rata2 %.2f ms, terlama %.0f ms, tersendat %d",
                 w ? frames * 1000.0 / (double)w : 0.0, s_maxFps ? *s_maxFps : -1, avg, longest, late);
        s_frames = 0; s_longest = 0; s_windowStart = now;
        return;
    }
    uint64_t span = now - s_windowStart;
    double fps = span ? s_frames * 1000.0 / (double)span : 0;
    snprintf(out, n, "FPS %.1f (limit game %d) | frame rata2 %.1f ms, terlama ~%d ms",
             fps, s_maxFps ? *s_maxFps : -1, fps > 0 ? 1000.0 / fps : 0.0, (int)s_longest);
    s_frames = 0; s_longest = 0; s_windowStart = now;
}
uint32_t PerfFrames() { return s_total; }

// Game mengunci thread-nya ke core tertentu (AND_CurrentThreadAffinityMask).
// Kernel menyaring sendiri bit core yang tidak ada di perangkat.
void PerfFreeCores() {
    DIR* d = opendir("/proc/self/task");
    if (!d) return;
    while (struct dirent* e = readdir(d)) {
        int tid = atoi(e->d_name);
        unsigned long mask = ~0ul;
        if (tid > 0) syscall(__NR_sched_setaffinity, tid, sizeof mask, &mask);
    }
    closedir(d);
}
