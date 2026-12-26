// dome.h - peta langit menurut arah (math/atmo: atmosfer bola dengan hamburan ganda), dihitung di CPU sedikit demi sedikit.
//   thread game  : beberapa satuan kerja per frame; waktu / cuaca melompat -> dihitung sekaligus, selain itu peta baru dicampur
//                  bertahap (senja berubah tanpa loncatan)
//   thread render: tekstur RGBA16F 192 x 48 di unit 9, selalu berisi sebelum pass pertama
#pragma once
#include "math/atmo.h"

namespace iris::dx {

enum { DOME_UNIT = 9 };

void DomeInit();
// keadaan langit sekarang (tiap frame dunia luar). cover = tutupan awan, clearLux / skyLux = iluminansi langit cerah / dengan awan,
// tint = rona debu
void DomeUpdate(const atmo::In& in, float cover, float clearLux, float skyLux, const float tint[3]);
const atmo::Mean* DomeMean();        // rata-rata langit yang tampil; nullptr = belum ada
const float* DomeAxis();             // sumbu mendatar sisi terang (xy)
float DomeGlare(const float dir[3]); // terang langit di arah pandang / langit merata (1 = rata-rata)
void DomeSync(bool newContext);      // pass::AddSync
void DomeLogSummary();

} // namespace iris::dx
