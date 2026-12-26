// modules.cpp - akar komposisi IrisDX (lihat app.h)
#include "app/app.h"
#include "core/frame.h"
#include "core/gpuprof.h"
#include "core/pass.h"
#include "core/shader.h"
#include "dx/contact.h"
#include "dx/lights.h"
#include "dx/post.h"
#include "dx/render.h"
#include "dx/world.h"
#include "feature/gpulog.h"
#include "feature/material.h"
#include "feature/shadow.h"
#include "game/entity.h"
#include "game/fixes.h"
#include "game/renderer.h"
#include "game/sym.h"
#include "platform/config.h"
#include "platform/iris.h"
#include "platform/jpatch.h"
#include "platform/log.h"

namespace iris::app {

CoreSettings g_Core;

namespace {

bool s_Running;

const cfg::Key kCoreKeys[] =
{
    cfg::Bool("Enabled", &g_Core.enabled, true, cfg::RESTART, "IrisDX aktif",
              "1 = aktif. 0 = libIrisDX.so dimuat tapi tidak memasang apa pun (game asli)"),
    cfg::Bool("LogToFile", &g_Core.logToFile, true, cfg::RESTART, "Log ke file",
              "tulis log ke files/IrisDX.log (ditimpa tiap game dibuka). Kirim file ini kalau ada bug"),
};
const cfg::Section kCore = { "Core", "Sakelar utama IrisDX. Jangan dipasang bersama libIris.so: pilih salah satu.", kCoreKeys, IRIS_COUNTOF(kCoreKeys) };

// CGame::Initialise selesai: ringkasan yang sudah bisa dihitung
void OnGameInit(const game::events::Info&, void*) { shader::LogSummary(); }

// ringkasan berkala (setelah 300 frame, lalu tiap 18000)
void OnPostSummary(const game::events::Info&, void*)
{
    static unsigned long long n;
    if(++n != 300 && n % 18000 != 0) return;
    dx::WorldLogSummary();
    dx::RenderLogSummary();
    shadow::LogSummary();
    dx::LightsLogSummary();
    dx::ContactLogSummary();
    material::LogSummary();
    shader::LogSummary();
}

} // namespace

void RegisterConfig()
{
    cfg::Reset();
    cfg::Register(&kCore);
    cfg::Register(&dx::kRenderSection);
    cfg::Register(&dx::kLookSection);
    cfg::Register(&shadow::kSection);
    cfg::Register(&dx::kLightsSection);
    cfg::Register(&dx::kPostSection);
    cfg::Register(&material::kSection);
    cfg::Register(&shader::kSection);
    cfg::Register(&gpulog::kSection);
}

bool Start(const char* iniPath, const char* logPath, bool irisLoaded)
{
    s_Running = false;
    RegisterConfig();

    // baca sekali tanpa log hanya untuk tahu LogToFile, lalu baca lagi dengan log terbuka
    cfg::Load(iniPath, false);
    LogOpen(g_Core.logToFile, logPath);
    cfg::LoadStats st = cfg::Load(iniPath, true);

    char report[2048];
    int bad = cfg::Validate(report, sizeof(report));
    if(bad) Log("[config] TABEL PENGATURAN BERMASALAH (%d), bug IrisDX:\n%s", bad, report);

    int saved = cfg::Save(iniPath);
    Log("[config] IrisDX.ini: %s, %d kunci dibaca, %d baru (bawaan), %d tidak dikenal (+%d bagian), %d tidak terbaca, %d dipotong -> %s",
        st.fileFound ? "ada" : "belum ada", st.read, st.missing, st.unknownKey, st.unknownSection,
        st.invalid, st.clamped, saved > 0 ? "ditulis ulang" : (saved == 0 ? "tidak berubah" : "GAGAL ditulis"));

    if(!g_Core.enabled) { Log("%s dinonaktifkan ([Core] Enabled=0)", IRIS_NAME); return false; }
    if(irisLoaded)
    {
        Log("%s TIDAK aktif: libIris.so juga terpasang. Keduanya mengganti semua shader game, jadi pilih salah satu: keluarkan libIris.so "
            "dari folder mods untuk memakai IrisDX", IRIS_NAME);
        return false;
    }

    // ---- lapisan game: data game (urutan: platform -> game -> core -> dx / feature)
    if(!game::Open()) { Log("%s tidak aktif: libGTASA.so tidak ada", IRIS_NAME); return false; }
    game::entity::Init();
    game::renderer::Init();
    game::renderer::InstallReplaced();   // peta pantulan, bayangan & jejak perahu game yang digantikan

    // ---- inti: thread render (pass) & urutan per frame (frame)
    pass::Init(6);                 // unit tekstur 0..5 milik game disimpan/dipulihkan di sekitar pass IrisDX
    frame::Init();
    gpuprof::Init();               // penanda pass game ([Debug] GpuTimer)
    game::fixes::Install();        // sortLODs aman (pencegah crash game)

    // ---- dunia. Urutan handler awal adegan = urutan daftar: peta bayangan -> lampu -> kotak benda -> target dunia
    dx::WorldInit();               // jam, cuaca, zona, air -> cahaya, eksposur
    shadow::Init();
    dx::LightsInit();
    dx::ContactInit();
    dx::RenderInit();
    material::Init();              // jenis bahan per draw
    gpulog::Init();

    // ---- sistem shader (terakhir: blok uniform & makro sudah didaftarkan pemiliknya)
    shader::Init();
    frame::On(game::events::GAME_INIT_AFTER, OnGameInit);
    frame::On(game::events::HUD_AFTER, OnPostSummary);

    s_Running = true;
    Log("%s %s aktif", IRIS_NAME, IRIS_VERSION);
    return true;
}

void AllModsLoaded(const char* jpatchIni)
{
    if(!s_Running) return;
    jpatch::Init(jpatchIni);
    jpatch::Report();
}

} // namespace iris::app
