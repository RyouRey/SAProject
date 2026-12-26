// events.h - titik waktu game (thread game). Hook fungsi game hanya memanggil SATU handler (core/frame), yang
// menjalankan pekerjaan modul-modul IrisDX berurutan. Fungsi game asli selalu tetap dipanggil.
#pragma once

namespace iris::game::events {

enum Event
{
    GAME_INIT_BEFORE, GAME_INIT_AFTER,       // CGame::Initialise(const char*)
    PROCESS_BEFORE, PROCESS_AFTER,           // CGame::Process (satu kali per frame game)
    SCENE_BEFORE, SCENE_AFTER,               // RenderScene(bool): dunia utama, cermin, pantulan lingkungan
    OPAQUE_AFTER,                            // CRenderer::RenderEverythingBarRoads selesai
    WATER_BEFORE, WATER_AFTER,               // CWaterLevel::RenderWater
    POST_BEFORE, POST_AFTER,                 // CPostEffects::MobileRender (post-effect game)
    HUD_BEFORE, HUD_AFTER,                   // Render2dStuff
    COUNT
};
const char* Name(int e);

struct Info
{
    int  event;
    int  sceneDepth;     // RenderScene bersarang: 0 = di luar, 1 = RenderScene teratas
    bool sceneArg;       // argumen RenderScene teratas: true = dunia utama/cermin, false = pantulan lingkungan
};

typedef void (*Handler)(const Info& info, void* user);

bool Install(Handler h, void* user);         // pasang semua hook; false kalau CGame::Process gagal
bool IsGameThread();                         // thread yang menjalankan CGame::Process/RenderScene
void NoteGameThread();

// ---- uji: panggil hook seperti game
void TestCall(int event, bool sceneArg);

} // namespace iris::game::events
