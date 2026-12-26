// gpulog.cpp - lihat gpulog.h
#include "feature/gpulog.h"
#include "core/frame.h"
#include "core/gpuprof.h"
#include "platform/iris.h"
#include <time.h>

namespace iris::gpulog {

Settings g_Debug;

static const cfg::Key kKeys[] =
{
    cfg::Int("GpuTimer", &g_Debug.gpuTimer, 0, 0, 2, cfg::RESTART, "Profil GPU di log",
             "0 = mati. 1 = tiap 5 detik satu frame diukur: waktu GPU tiap efek ditulis ke log (baris [GPU]).\n"
             "2 = tiap 2 detik + biaya tiap fitur shader; layar berkedip 1 frame tiap 2 detik"),
    cfg::Int("LogInterval", &g_Debug.logInterval, 30, 5, 3600, cfg::RESTART, "Jeda baris [GPU] (detik)", "hanya kalau GpuTimer menyala"),
};
const cfg::Section kSection = { "Debug", "Alat ukur untuk mencari efek yang berat (GPU.md).", kKeys, IRIS_COUNTOF(kKeys) };

namespace {
double s_Start;

double NowSec()
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}
void BeforeSwap(void*) { gpuprof::FrameEnd(); }
void AfterSwap(void*)
{
    const double now = NowSec();
    gpuprof::TakeSampleDone();
    if(s_Start <= 0.0) { s_Start = now; gpuprof::ClearWindow(); }
    gpuprof::FrameStart(now);
    if(now - s_Start >= g_Debug.logInterval) { s_Start = now; gpuprof::LogWindow(); }
}
} // namespace

void Init()
{
    if(g_Debug.gpuTimer <= 0) return;
    gpuprof::SetMode(g_Debug.gpuTimer);
    frame::OnRender(frame::BEFORE_SWAP, BeforeSwap);
    frame::OnRender(frame::AFTER_SWAP, AfterSwap);
}

} // namespace iris::gpulog
