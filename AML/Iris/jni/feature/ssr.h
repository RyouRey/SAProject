// ssr.h - pantulan layar + probe pantulan ([SSR], SSR.md)
//   tahap post core/hdr frame N (thread render, setelah adegan tersusun & sunclip, sebelum bloom & kurva):
//     adegan HDR + kedalaman frame (core/gbuffer) -> peta setengah resolusi RGBA16F (ssr_capture: rgb radiansi
//     pre-exposed rata-rata 2x2, a kedalaman pandang m paling dekat) dengan mip di unit 7; UBO CoreSSR (binding 12) =
//     kamera, view window & exposure frame N.
//     probe: kubus 64 px RGBA16F di unit 6 berpusat di kamera saat dibuat; satu sisi per frame dilacak di peta itu
//     (probe_update), isi lama dipertahankan di luar layar; dibuat ulang kalau kamera pindah > 40 m / interior berubah.
//   frame N+1: shader dunia melacak sinar pantul di peta (reproyeksi ke kamera frame N) dan probe
//     (physSSRPrepare / physProbe), radiansi lingkungan = langit fisika -> probe -> SSR (keyakinan).
#pragma once
#include "platform/config.h"

namespace iris::ssr {

struct Settings                      // [SSR]
{
    bool  enabled;
    float maxDist;                   // jarak sinar maks (m)
    int   steps;                     // langkah sinar (4..32)
    float maxRough;                  // kekasaran maks yang memakai SSR
    bool  probe;
};
extern Settings g_SSR;
extern const cfg::Section kSection;

enum { UBO_BINDING = 12, MAP_UNIT = 7, PROBE_UNIT = 6, PROBE_SIZE = 64, PROBE_LEVELS = 7 };

// isi blok CoreSSR (std140, urutan = physics.glsl)
struct UBO { float cam[4], sr[4], up[4], at[4], vw[4], params[4], size[4], probe[4]; };

bool Init();                         // setelah core/hdr & core/gbuffer, sebelum shader::Init (blok CoreSSR)
void RenderSync(bool newContext);    // pass::AddSync: UBO & peta dummy sebelum draw pertama
void LogSummary();

// ---- uji
struct TestInfo
{
    unsigned ubo, map, dummy, cube, dummyCube;
    int      w, h, levels;
    float    center[3];
    int      faces, face;
    UBO      mirror;
};
void GetTestInfo(TestInfo* out);
void ResetForTest();

} // namespace iris::ssr
