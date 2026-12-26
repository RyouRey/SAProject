// sky.h - langit IrisDX (thread render): derau buatan sendiri, peta awan yang diperbarui satu lajur per frame, riak hujan, dan gambar latar.
#pragma once
#include "core/pass.h"

namespace iris::dx {

struct Prog;

void SkyInit();                              // thread game: mulai membuat derau di thread latar
void SkyPrepare(const pass::Context& c, bool rain);   // sebelum dunia terpasang: satu lajur awan, riak hujan (mengubah FBO & viewport)
void SkyBind(Prog& p);                       // awan (unit 8) & derau (unit 10) + uCloudMix untuk shader yang memakai sky.glsl
// latar dunia ke FBO yang terikat (viewport vx vy w h). Sumbu kamera r/u/f, tan setengah sudut tx ty
void SkyDraw(const pass::Context& c, const float view[4], const float r[3], const float u[3], const float f[3], float tx, float ty);
unsigned SkyWaves();                         // tekstur ombak (0 = belum siap)
unsigned SkyRipples();                       // riak hujan (tekstur netral kalau tidak hujan)
void SkyLogSummary();

} // namespace iris::dx
