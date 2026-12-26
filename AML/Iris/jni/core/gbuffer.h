// gbuffer.h - G-buffer deferred + kedalaman frame (DEFERRED.md). Infrastruktur inti (deferred selalu dipakai
// kalau perangkat mampu: 5 draw buffer, glColorMaski, glBlendFuncSeparatei).
//   thread game : RenderScene utama -> kamera dunia (game/camera); sebelum CPostEffects::MobileRender -> pass
//                 kedalaman (salinan kedalaman dunia frame ini + kamera yang dipakai dunia).
//   thread render:
//     awal dunia (core/hdr, RT float): 4 target G-buffer dipasang di RT dunia (radiansi forward lain + transmisi,
//       cahaya sekitar + oklusi lama, albedo/F0 + visibilitas matahari, normal + kekasaran + F0)
//     hook GOT libGTASA glEnable/glDisable/glBlendFunc(Separate)/glColorMask/glBindFramebuffer/glClear: blok
//       CoreMode (binding 13) memberi tahu shader keadaan: 0 = target lain (forward), 1 = RT dunia tanpa blending
//       (tulis G-buffer), 2 = RT dunia dengan blending (forward; transmisi di alpha target 1, target 2-4 dikunci)
//     akhir dunia: target dilepas; pass kedalaman; cahaya langsung matahari/bulan + bayangan + lampu titik + AO
//       sekali per piksel (hdr_deferred) -> adegan HDR (core/hdr SetCompose)
#pragma once
#include "core/pass.h"

namespace iris::gbuffer {

enum { MODE_BINDING = 13 };

// kedalaman & kamera dunia frame ini (setelah dunia digambar)
struct FrameDepth
{
    unsigned depth;              // tekstur kedalaman (format sama dengan kedalaman game), ukuran viewport
    int      w, h;
    float    nearZ, farZ;        // yang dipakai dunia
    float    vw[2];              // view window
    float    sr[3], up[3], at[3], pos[3];
    unsigned seq;                // naik tiap frame dunia
};
bool Depth(const pass::Context& c, FrameDepth* out);       // thread render, setelah pass kedalaman frame ini

typedef void (*DepthFn)(const pass::Context& c, const FrameDepth& fd);
void OnDepth(DepthFn fn);        // thread render, tepat setelah kedalaman disalin (feature/ao: peta AO frame ini)

// masukan pass cahaya deferred dari fitur (pemanggil boleh memasang sumber GL miliknya di unit/binding miliknya)
struct DeferredInputs
{
    unsigned aoMap;  int aoW, aoH;   // peta AO frame ini (r visibilitas, g kedalaman linear); 0 = tanpa AO layar
    bool     contact;                // contact shadow ke arah cahaya bayangan
    float    lightDir[3];            // arah ke cahaya bayangan (dunia)
    bool     ssr;                    // peta pantulan frame lalu terpasang (unit & blok feature/ssr)
};
typedef void (*InputFn)(const pass::Context& c, const FrameDepth& fd, DeferredInputs& in);
void AddInput(InputFn fn);

bool Init();                     // sebelum core/hdr::Init (urutan handler frame)
void RenderSync(bool newContext);
bool Available();                // thread render: perangkat mampu & hook terpasang
bool WorldActive();              // thread render: G-buffer terpasang di RT dunia
// transmisi lapisan di atas tiap piksel frame ini = alpha target 1 (hasil kali faktor tujuan blending game; Iris
// yang menulisnya, game tidak bisa menimpanya seperti alpha RT). Koordinat RT dunia, ukuran viewport. Berlaku sesudah
// dunia (tahap post core/hdr) sampai adegan berikutnya; 0 = G-buffer tidak dipakai frame ini / ukuran lain.
unsigned LayerTex(int w, int h);
// mulai titik ini (thread render, di tengah dunia: sebelum air digambar) transmisi lapisan juga dicatat terpisah di alpha RT
// dunia, mulai dari 1; alpha target 1 tetap hasil kali seluruh frame. false = G-buffer tidak terpasang
bool MarkLayers();
bool LayersMarked();                                       // sampai adegan berikutnya
bool     LayerAt(int x, int y, float out[4]);   // diagnosa: 1 piksel target 1 (glReadPixels, menunggu GPU)
void LogSummary();

// ---- uji
int  ModeForTest();              // UBO CoreMode terpasang (-1 = belum)
bool InstallSlotsForTest(uintptr_t* slots7);
int  HookTableForTest(const char* const** names, unsigned* requiredMask);   // 7 nama impor GL, bit = wajib
void ResetForTest();

} // namespace iris::gbuffer
