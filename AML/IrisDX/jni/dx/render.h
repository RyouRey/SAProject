// render.h - alur gambar IrisDX per frame ([Render], [Scene])
//   Tiap piksel dunia hanya menyimpan 3 data 32 bit (warna, arah permukaan, jenis + matahari) + kedalaman. Keempatnya tekstur IrisDX sendiri
//   yang dipasang ke FBO dunia game (backTarget) selama dunia digambar; tekstur & kedalaman game dipasang lagi di akhir, jadi formatnya
//   tidak pernah diubah.
//     awal RenderScene   : satu lajur awan, riak hujan -> 3 target + kedalaman dipasang & dikosongkan -> latar langit -> game menggambar dunia
//     akhir RenderScene  : target 1 & 2 dilepas, kedalaman -> meter (setengah ukuran), pass adegan (scene.fragment) ke layar baru, lalu
//                          game menggambar efeknya (partikel, asap, titik lampu) di atas layar baru itu
//     sebelum post game  : berkas matahari, pendar, pass akhir -> tekstur game asli -> efek akhir & HUD game seperti biasa
//   Interior, cermin, & night vision: tidak ada yang dipasang, semua shader memakai jalur asli game.
#pragma once
#include "platform/config.h"

namespace iris::dx {

struct RenderSettings { float scale; };                                         // [Render]
struct SceneSettings { float relief, sway, ao, spec, puddle, foam; bool ssr, carDrops; int ssrSteps, aoSteps, cloudSteps; };   // [Scene]
extern RenderSettings g_Render;
extern SceneSettings g_Scene;
extern const cfg::Section kRenderSection, kSceneSection;

enum { FRAME_BINDING = 7 };

bool RenderInit();                // sesudah EnvInit, shadow::Init, LightsInit (urutan handler), sebelum shader::Init
void RenderLogSummary();

} // namespace iris::dx
