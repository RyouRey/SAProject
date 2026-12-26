// modules.cpp - akar komposisi Iris (lihat app.h)
#include "app/app.h"
#include "core/exposure.h"
#include "core/frame.h"
#include "core/gbuffer.h"
#include "core/gpuprof.h"
#include "core/hdr.h"
#include "core/pass.h"
#include "core/shader.h"
#include "core/skydome.h"
#include "core/timecyc.h"
#include "core/world.h"
#include "feature/aa.h"
#include "feature/ao.h"
#include "feature/cloud.h"
#include "feature/gpulog.h"
#include "feature/light.h"
#include "feature/material.h"
#include "feature/post.h"
#include "feature/shadow.h"
#include "feature/skyobj.h"
#include "feature/ssr.h"
#include "feature/water.h"
#include "feature/wet.h"
#include "game/entity.h"
#include "game/fixes.h"
#include "game/state.h"
#include "game/sym.h"
#include "game/traffic.h"
#include "platform/config.h"
#include "platform/iris.h"
#include "platform/jpatch.h"
#include "platform/log.h"

namespace iris::app {

CoreSettings g_Core;

namespace {

const cfg::Key kCoreKeys[] =
{
    cfg::Bool("Enabled", &g_Core.enabled, true, cfg::RESTART, "Iris aktif",
              "1 = Iris aktif. 0 = libIris.so dimuat tapi tidak memasang apa pun (game asli)"),
    cfg::Bool("LogToFile", &g_Core.logToFile, true, cfg::RESTART, "Log ke file",
              "tulis log ke files/Iris.log (ditimpa tiap game dibuka).\n"
              "Kirim file ini kalau ada bug"),
};
const cfg::Section kCore = { "Core", "Sakelar utama Iris (README.md).", kCoreKeys, IRIS_COUNTOF(kCoreKeys) };

} // namespace

namespace {
// thread game, sekali per frame setelah CGame::Process: potret data game -> WorldState
void OnProcess(const game::events::Info&, void*)
{
    game::State s;
    game::Capture(&s);
    world::Update(s);
    skydome::Update();                                       // langit menurut arah dari WorldState ini
}

// CGame::Initialise selesai: ringkasan yang sudah bisa dihitung
void OnGameInit(const game::events::Info&, void*)
{
    timecyc::LogSummary();
    shader::LogSummary();
}

// ringkasan berkala modul frame dunia (setelah 300 frame, lalu tiap 18000)
void OnPostSummary(const game::events::Info&, void*)
{
    static unsigned long long n;
    if(++n != 300 && n % 18000 != 0) return;
    gbuffer::LogSummary();
    exposure::LogSummary();
    hdr::LogSummary();
    ao::LogSummary();
    shadow::LogSummary();
    skyobj::LogSummary();
    skydome::LogSummary();
    cloud::LogSummary();
    water::LogSummary();
    material::LogSummary();
    light::LogSummary();
    ssr::LogSummary();
    post::LogSummary();
    wet::LogSummary();
    aa::LogSummary();
}
} // namespace

void RegisterConfig()
{
    cfg::Reset();
    cfg::Register(&kCore);
    cfg::Register(&world::kSection);
    cfg::Register(&timecyc::kSection);
    cfg::Register(&exposure::kSection);
    cfg::Register(&shader::kSection);
    cfg::Register(&ao::kSection);
    cfg::Register(&skyobj::kSection);
    cfg::Register(&cloud::kSection);
    cfg::Register(&water::kSection);
    cfg::Register(&material::kSection);
    cfg::Register(&shadow::kSection);
    cfg::Register(&light::kLightsSection);
    cfg::Register(&light::kSection);
    cfg::Register(&ssr::kSection);
    cfg::Register(&post::kSection);
    cfg::Register(&aa::kSection);
    cfg::Register(&gpulog::kSection);
}

bool Start(const char* iniPath, const char* logPath)
{
    RegisterConfig();

    // baca sekali tanpa log hanya untuk tahu LogToFile, lalu baca lagi dengan log terbuka
    cfg::Load(iniPath, false);
    LogOpen(g_Core.logToFile, logPath);
    cfg::LoadStats st = cfg::Load(iniPath, true);

    char report[2048];
    int bad = cfg::Validate(report, sizeof(report));
    if(bad) Log("[config] TABEL PENGATURAN BERMASALAH (%d), bug Iris:\n%s", bad, report);

    int saved = cfg::Save(iniPath);
    Log("[config] Iris.ini: %s, %d kunci dibaca, %d baru (bawaan), %d tidak dikenal (+%d bagian), "
        "%d tidak terbaca, %d dipotong -> %s",
        st.fileFound ? "ada" : "belum ada", st.read, st.missing, st.unknownKey, st.unknownSection,
        st.invalid, st.clamped, saved > 0 ? "ditulis ulang" : (saved == 0 ? "tidak berubah" : "GAGAL ditulis"));

    if(!g_Core.enabled)
    {
        Log("%s dinonaktifkan ([Core] Enabled=0)", IRIS_NAME);
        return false;
    }

    // ---- lapisan game: data game (urutan: platform -> game -> core -> feature)
    if(!game::Open()) { Log("%s tidak aktif: libGTASA.so tidak ada", IRIS_NAME); return false; }
    game::StateInit();
    game::entity::Init();
    game::traffic::Init();

    // ---- inti: thread render (pass) & urutan per frame (frame)
    pass::Init(6);                 // unit tekstur 0..5 milik game disimpan/dipulihkan di sekitar pass Iris
    frame::Init();
    gpuprof::Init();               // penanda pass game ([Debug] GpuTimer); handler adegan pertama
    game::fixes::Install();        // sortLODs aman

    // ---- WorldState & timecyc buatan (urutan handler = urutan daftar)
    world::Init();
    frame::On(game::events::PROCESS_AFTER, OnProcess);
    pass::AddSync(world::RenderSync);
    skydome::Init();               // peta langit (blok CoreSky) untuk kubah, kabut jauh, pantulan & timecyc
    timecyc::Init();

    // ---- frame dunia. Urutan handler = urutan daftar:
    //      awal adegan: peta bayangan (sebelum dunia digambar) -> gbuffer (kamera) -> hdr (G-buffer dipasang di awal
    //      dunia HDR); di post: salin kedalaman -> ukur layar -> resolve HDR
    water::AddStages();            // air: tahap HDR pertama, tepat sesudah cahaya deferred (tahap lain di atasnya)
    shadow::Init();                // peta bayangan cascade (fitur, tapi handler awal adegannya harus pertama)
    light::Init();                 // lampu titik + peta kubus (sesudah bayangan matahari, sebelum dunia) + sel foto
    cloud::Init();                 // awan volumetrik: peta & volume cahaya sebelum RT dunia terpasang
    water::Init();                 // permukaan air dari data game (buffer sendiri, sebelum RT dunia terpasang)
    gbuffer::Init();               // G-buffer deferred + kedalaman frame
    exposure::Init();
    hdr::Init();                   // RT dunia float (backTarget game), resolve sebelum post-effect game

    // ---- fitur
    ao::Init();                    // GTAO dari kedalaman frame (core/gbuffer)
    // tahap post core/hdr berurutan: sinar matahari (shadow) -> optik matahari & sunclip (skyobj) -> peta pantulan
    // (ssr, adegan dengan piringan) -> bloom & lensa (post)
    skyobj::Init();                // kubah langit, matahari, bulan & bintang fisika (awal RenderScene, sesudah G-buffer aktif)
    cloud::AddStages();            // awan per piksel di atas adegan (sesudah optik matahari)
    ssr::Init();                   // pantulan layar + probe (blok CoreSSR sebelum shader::Init)
    post::Init();                  // bloom, starburst, lensa, penglihatan malam, vignetting
    material::Init();              // material per draw (flag IDE + materials.dat) + makro shader [Materials]
    wet::Init();                   // keterbukaan ke hujan: cahaya tabrakan per entitas (#4) + zona cull (#6)

    aa::Init();                    // FXAA sesudah resolve HDR
    gpulog::Init();                // profil GPU di log ([Debug] GpuTimer), bawaannya mati

    // ---- sistem shader (terakhir: blok uniform & makro sudah didaftarkan pemiliknya)
    shader::Init();
    frame::On(game::events::GAME_INIT_AFTER, OnGameInit);
    frame::On(game::events::POST_AFTER, OnPostSummary);

    Log("%s %s aktif", IRIS_NAME, IRIS_VERSION);
    return true;
}

void AllModsLoaded(const char* jpatchIni)
{
    if(!g_Core.enabled) return;
    jpatch::Init(jpatchIni);
    jpatch::Report();
}

} // namespace iris::app
