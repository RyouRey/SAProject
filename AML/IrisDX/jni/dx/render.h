// render.h - alur gambar IrisDX per frame ([Render])
//   128 bit per piksel: 4 data x 32 bit (shader/dx.glsl) + kedalaman 24 bit, dipasang ke FBO dunia game (backTarget) selama dunia
//   digambar; tekstur & kedalaman game dipasang lagi di akhir, jadi formatnya tidak pernah diubah.
//     awal RenderScene   : satu lajur awan, riak hujan -> target dipasang & dikosongkan -> game menggambar dunia (shader hanya
//                          menulis 4 data, tanpa menghitung cahaya)
//     akhir RenderScene  : pass cahaya (light.fragment), sekali per piksel layar -> game menggambar efeknya di atas hasilnya
//     sebelum post game  : jarak & celah gelap setengah ukuran (untuk frame berikutnya), pendar, pass akhir -> tekstur game asli
//   Jalur ubin (bawaan): pass cahaya membaca 4 data langsung dari memori ubin GPU (GL_EXT_shader_framebuffer_fetch), jadi 96 dari
//   128 bit tidak pernah ditulis ke RAM. Diuji sendiri saat konteks GL dibuat; kalau tidak lolos: lewat tekstur, gambarnya sama.
//   Interior, cermin, & night vision: tidak ada yang dipasang, semua shader memakai jalur asli game.
#pragma once
#include "platform/config.h"

namespace iris::dx {

struct RenderSettings { float scale; bool tile; bool ssr; int ssrSteps; float ao, relief; int cloudSteps; };       // [Render]
extern RenderSettings g_Render;
extern const cfg::Section kRenderSection;

enum { FRAME_BINDING = 7 };

struct CamInfo { float pos[3], r[3], u[3], f[3], tx, ty, n, fz; };

bool RenderInit();                // sesudah WorldInit, shadow::Init, LightsInit, ContactInit (urutan handler), sebelum shader::Init
void RenderLogSummary();

} // namespace iris::dx
