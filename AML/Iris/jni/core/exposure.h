// exposure.h - exposure dari luminans layar ([Exposure], EXPOSURE.md). Mata/kamera menyesuaikan diri dengan apa
// yang terlihat, bukan hanya cahaya yang jatuh di tempat pemain:
//   thread game  : RenderScene utama menandai frame dunia; sebelum CPostEffects::MobileRender (dunia lengkap,
//                  belum HUD) pass ukur direkam ke RenderQueue. Bukan di interior (jalur asli game).
//   thread render: warna RT dunia -> 256x128 RGBA16F -> exposure_meter (luminans mutlak cd/m2, log berbobot tengah)
//                  -> mipmap 1x1 -> PBO + fence, dibaca 1-3 frame kemudian tanpa menunggu GPU.
//   core/world   : EV = EV insiden + offset terbatas menuju EV layar, adaptasi waktu nyata asimetris.
#pragma once
#include "platform/config.h"

namespace iris::exposure {

struct Settings                          // [Exposure]
{
    bool  metering;                      // 0 = light meter insiden saja
    float weight;                        // 0..1 bagian EV layar
    float key;                           // reflektansi rata-rata adegan (0.18 = kartu abu-abu)
    float maxBrighten, maxDarken;        // EV: batas beda dari light meter insiden
    float adaptBright, adaptDark;        // detik nyata
};
extern Settings g_Exposure;
extern const cfg::Section kSection;

// bagian murni (dipakai core/world lewat world::ScreenExposure)
float TargetOffset(float log2L, float evIncident);
float Adapt(float offset, float target, float dt);
bool  Measured(float* log2L, float* ageSec);     // hasil ukur terbaru (thread mana saja)

bool Init();                             // daftar ke core/frame + core/world
void LogSummary();

// ---- uji
void Publish(float log2L);
void ResetResultForTest();               // hasil & tanda frame saja (sumber GL tetap)
void ResetForTest();

} // namespace iris::exposure
