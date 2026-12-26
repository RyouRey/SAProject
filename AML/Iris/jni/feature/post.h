// post.h - efek kamera & mata di render target HDR ([HDR], HDR.md). Tahap post core/hdr (thread render, setelah
// adegan tersusun & optik matahari/sunclip feature/skyobj & peta pantulan feature/ssr, sebelum resolve):
//   bloom hemat energi   : rantai turun 4x4 (hdr_down, setengah resolusi per tingkat) + naik tenda 3x3 (hdr_up);
//                          resolve x' = (1 - s) x + s B  (bidang rata tidak berubah)
//   starburst            : jari difraksi bilah bukaan dari rantai turun tingkat 0..4 (hdr_streak), semua sumber
//                          terang; jari matahari analitik di resolve dari bagian yang sama
//   lensa                : silau (ekor PSF 1/theta^2), hantu lens flare R^2, jumlah bilah -> masukan optik matahari
//   penglihatan malam    : Purkinje dari luminans mutlak (nilai RT / exposure WorldState)
//   vignetting alami     : cos^4 dari view window kamera dunia
#pragma once
#include "platform/config.h"

namespace iris::post {

struct Settings                      // [HDR]
{
    bool  bloom;
    float strength;                  // bagian cahaya tersebar (0.04 = 4%)
    float radius;                    // 0..0.95 bobot tingkat berikut
    int   levels;                    // tingkat rantai (2..8)
    float starburst;                 // bagian cahaya ke jari difraksi (0 = mati)
    int   blades;                    // bilah bukaan
    float lensFlare;                 // pengali hantu (0 = mati)
    float lensReflect;               // pantulan sisa tiap permukaan lensa (%)
    float sunGlare;                  // bagian cahaya matahari ke ekor PSF
    bool  purkinje;
    float vignetting;                // 0..1 (1 = cos^4 penuh)
};
extern Settings g_Post;
extern const cfg::Section kSection;

enum { kMaxLevels = 8 };

bool Init();                         // setelah core/hdr::Init (tahap post terdaftar sesudah skyobj & ssr)
void LogSummary();

// ---- uji
struct TestInfo
{
    int      levels;                 // tingkat nyata rantai
    unsigned down[kMaxLevels], up[kMaxLevels];
    int      lw[kMaxLevels], lh[kMaxLevels];
    unsigned streak;
    bool     bloomOn, streakOn, vigOn, purkOn;
    float    purk[4], vig[4], opt[4];
};
void GetTestInfo(TestInfo* out);
void ResetForTest();

} // namespace iris::post
