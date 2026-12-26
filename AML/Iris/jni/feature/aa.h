// aa.h - [AntiAliasing]: FXAA (aa_fxaa.fragment) sesudah resolve HDR, sebelum post-effect game & HUD. Hanya shader:
// ukuran RT, jarak pandang, dan menu Display tetap milik game.
#pragma once
#include "platform/config.h"

namespace iris::aa {

struct Settings { bool fxaa; };
extern Settings g_AA;
extern const cfg::Section kSection;

void Init();                         // sesudah core/hdr::Init
void LogSummary();

} // namespace iris::aa
