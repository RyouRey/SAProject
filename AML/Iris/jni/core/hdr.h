// hdr.h - render target dunia float (HDR.md). Infrastruktur inti: selalu aktif kalau render target game ada.
//   Render target dunia game (game/rendertarget, #7: backTarget, tekstur RGB8 + renderbuffer kedalaman) diganti
//   format float di tempat (glTexImage2D pada nama tekstur yang sama, FBO tetap).
//   thread game:
//     RenderScene utama     : pass "scene" -> FBO gambar = FBO backTarget & sudah float: CoreFrame.cfHDR.x = 1
//                             (shader menulis nilai sebelum kurva, sRGB diperluas), lalu handler awal dunia
//                             (core/gbuffer memasang G-buffer)
//     sebelum MobileRender  : pass "post" -> handler akhir dunia, susun salinan adegan (blit, atau core/gbuffer:
//                             cahaya deferred), tahap post (feature/post: bloom, sinar, ...), resolve ke RT
//                             (kurva layar + dither) -> post-effect game & HUD tidak berubah, lalu handler setelah
//                             resolve (anti-aliasing)
//   RT tidak bisa diganti (layar langsung / immutable / FBO tidak lengkap) -> CoreFrame.cfHDR.x = 0, tampilan 8 bit.
#pragma once
#include "core/pass.h"

namespace iris::hdr {

enum { UBO_BINDING = 10 };

// adegan frame ini di pass post (thread render)
struct Scene
{
    const pass::Context* ctx;
    unsigned fb;                 // FBO RT dunia (terikat DRAW saat resolve)
    unsigned rtTex;              // tekstur warna RT dunia (float)
    int      vx, vy, w, h;       // viewport dunia di RT
    unsigned sceneTex, sceneFbo; // salinan adegan RGBA16F w x h (pre-exposed, linear sRGB diperluas)
    bool     whole;              // viewport dunia = seluruh RT (isi lama RT boleh dibuang sebelum ditimpa)
};

// masukan resolve (hdr_resolve.fragment) yang diisi tahap post; nilai awal = tanpa efek
struct ResolveInputs
{
    unsigned bloomTex;  float bloom;               // uBloom (disimpan /64), kekuatan (0 = tanpa)
    unsigned raysTex;   bool rays;                 // sinar matahari volumetrik (koreksi <= 0)
    unsigned streakTex; float starburst;           // starburst sumber terang (disimpan /64)
    unsigned depthTex;                             // kedalaman frame ini (optik matahari)
    unsigned layerTex;                             // transmisi lapisan G-buffer (gbuffer::LayerTex), 0 = langit tembus penuh
    bool     underwater;                           // kamera di dalam air (feature/water, tahap pertama): tanpa efek udara (sinar, silau matahari)
    bool     sceneAlpha;                           // alpha adegan = transmisi awan per piksel (feature/cloud): ikut menutup silau matahari
    float sunT[4], sunE[4], vw[4], opt[4], aur[4], nf[4];
    float vig[4], purk[4];
};
void ResolveDefaults(const Scene& s, ResolveInputs& in);

typedef void (*WorldFn)(const pass::Context& c, int w, int h);    // RT dunia terikat DRAW, KEEP_STATE
typedef void (*WorldEndFn)(const pass::Context& c);
typedef bool (*ComposeFn)(const Scene& s);                        // tulis adegan ke sceneFbo; false = blit biasa
typedef void (*StageFn)(const Scene& s, ResolveInputs& in);       // sebelum resolve
typedef void (*AfterFn)(const Scene& s);                          // setelah resolve (RT dunia terikat)
void OnWorldBegin(WorldFn fn);
void OnWorldEnd(WorldEndFn fn);              // selalu di pass post / off (juga saat HDR tidak menyala frame itu)
void SetCompose(ComposeFn fn);
// prof = nama efek di baris [GPU] ([Debug] GpuTimer)
void AddStage(StageFn fn, const char* prof);
void AddAfterResolve(AfterFn fn, const char* prof);

void SetWaterStage(bool on);                 // thread render, sebelum pass adegan: frame ini air disusun di tahap HDR (cfHDR.z)

bool Init();                                 // game/rendertarget ada -> handler frame, blok CoreFrame
void RenderSync(bool newContext);            // pass::AddSync: UBO CoreFrame (Mali membuang draw tanpa UBO)
bool On();                                   // thread render: frame ini menulis HDR
void LogSummary();

// ---- uji
void LastFrameParams(float out[4]);
bool RTInfo(unsigned* tex, unsigned* format, int* w, int* h);
void ResetForTest();

} // namespace iris::hdr
