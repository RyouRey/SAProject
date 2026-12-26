// gpulog.h - [Debug] GpuTimer: waktu GPU tiap efek IrisDX ditulis ke log (core/gpuprof). Bawaannya mati dan tidak memasang apa pun.
#pragma once
#include "platform/config.h"

namespace iris::gpulog {

struct Settings { int gpuTimer, logInterval; };
extern Settings g_Debug;
extern const cfg::Section kSection;

void Init();                         // sesudah gpuprof::Init

} // namespace iris::gpulog
