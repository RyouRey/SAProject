// contact.h - kotak kendaraan & orang di sekitar kamera untuk gelap tempelan (light.fragment contact). Data game: daftar entitas
// terlihat (game/renderer), matriks & kotak tabrakan modelnya (game/entity). Jadi mobil & orang menempel ke tanah juga saat mendung,
// di tempat teduh, dan malam, tanpa pass gambar tambahan.
#pragma once
#include "math/light.h"

namespace iris::dx {

enum { BOXES_BINDING = 10 };
constexpr int kMaxBoxes = 16;

struct BoxUBO                         // blok DXBoxes (std140, urutan = shader/lights.glsl)
{
    float    x[kMaxBoxes][4], y[kMaxBoxes][4], z[kMaxBoxes][4], h[kMaxBoxes][4];
    uint32_t mask[light::kTilesX * light::kTilesY];
};

bool ContactInit();
void ContactSync(bool newContext);
void ContactLogSummary();

} // namespace iris::dx
