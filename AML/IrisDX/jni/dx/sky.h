// sky.h - langit IrisDX (thread render): derau buatan sendiri, peta awan yang diperbarui satu lajur per frame, riak hujan.
// Latarnya sendiri digambar pass cahaya (light.fragment) hanya di piksel yang tidak tertutup dunia.
#pragma once
#include "core/pass.h"

namespace iris::dx {

struct Prog;

void SkyInit();                              // thread game: mulai membuat derau di thread latar
void SkyPrepare(const pass::Context& c, bool rain, float shift, float cover);   // sebelum dunia terpasang: satu lajur awan, riak hujan (mengubah FBO & viewport)
void SkyBind(Prog& p);                       // awan (unit 8) & derau (unit 10) + uCloudMix untuk shader yang memakai sky.glsl
unsigned SkyWaves();                         // tekstur ombak (0 = belum siap)
unsigned SkyRipples();                       // riak hujan (tekstur netral kalau tidak hujan)
void SkyLogSummary();

} // namespace iris::dx
