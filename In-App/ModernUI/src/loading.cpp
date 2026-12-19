// Layar loading (CLoadingScreen::DisplayPCScreen): saat masuk game, load save, New Game.
// DoPCScreenChange menyalakan layar loading lalu memanggil DisplayPCScreen; NewChunkLoaded memanggilnya
// lagi di setiap tahap dengan m_PercentLoaded baru. Gambar splash game dan bar bawaan diganti:
// latar kota, logo, bar progres, persen.
//
// DisplayPCScreen dipanggil langsung dari dalam libGTASA, jadi bukan slot GOT yang diganti: 16 byte
// awal fungsinya diganti lompatan ke Display() di sini. Fungsi asli tidak dipanggil lagi; isinya
// (kamera, state 2D, gambar, tampilkan) ditiru di Display(). Setiap cabang dicatat di log supaya
// kelihatan bila layar loading tidak tergambar (kamera tidak bisa dipakai, gambar belum siap).
#include "ui.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static const uint32_t kDisplay = 0x520370;
static const uint32_t kDisplayWords[4] = {0xF81E0FF3, 0xA9017BFD, 0x910043FD, 0xF0001973};

static uint8_t* s_scene;
static bool (*s_camBegin)(void*);
static void (*s_camEnd)(void*);
static void (*s_show)(void*);
static void (*s_state2d)();
static void (*s_rwState)(int, void*);
static void (*s_dropAlt)();
static void (*s_gamma)(unsigned char);
static void (*s_splash)(), (*s_bar)();
static float* s_percent;
static uint8_t* s_legal;
static bool s_ldInstalled;
static float s_overlayAlpha = 1; // alfa seluruh layar loading saat digambar di atas fade game
static bool s_overlay;            // digambar di atas fade game: latar gradasi yang bisa transparan
static float s_shown; // bar yang tampil, mengejar persen sebenarnya supaya tidak melompat

static void Draw() {
    using namespace ui;
    const float W = GfxWidth();
    const float a = s_overlayAlpha;
    // latar gradasi gelap (bukan latar kota menu): bisa transparan saat memudar ke game,
    // jadi frame pertama dan frame di atas fade terlihat sama
    FillRect(0, 0, W, 720, VGrad(C(0x241621, a), C(0x07060A, a), 0, 720));
    FillRadial(W / 2, 250, 0, W * 0.5f, C(0x5A2E3C, 0.35f * a), C(0x5A2E3C, 0));
    if (HasLogo() && g_cfg.showLogo) DrawLogo(W / 2, 150, 200, a);
    else {
        DrawText(kFontTitle, "GRAND THEFT AUTO", W / 2, 230, 26, Fade(C(0xFFFFFF), 0.85f * a), 8, kCenter);
        DrawText(kFontTitle, "SAN ANDREAS", W / 2, 300, 62, Fade(C(0xFFFFFF), a), 10, kCenter);
    }
    float p = *s_percent;
    p = p < 0 ? 0 : p > 100 ? 100 : p;
    if (p < s_shown) s_shown = p;                    // loading baru dimulai
    s_shown += (p - s_shown) * (s_overlay ? 0.12f : 0.5f); // di atas fade: bar terlihat terisi pelan
    const float bw = fminf(560, W - 200), bx = (W - bw) / 2, by = 612;
    DrawText(kFontTitle, "LOADING", bx, by - 16, 18, Fade(C(0xFFFFFF), 0.9f * a), 5);
    char t[16];
    snprintf(t, sizeof t, "%d%%", (int)(s_shown + 0.5f));
    DrawText(kFontBold, t, bx + bw, by - 16, 16, Fade(Accent(), a), 1.5f, kRight);
    FillRound(bx, by, bw, 6, 3, Solid(C(0xFFFFFF, 0.14f * a)));
    const float fw = bw * s_shown / 100;
    if (fw > 1) {
        FillRound(bx, by, fw, 6, 3, HGrad(Fade(Accent(), 0.75f * a), Accent(a), bx, bx + fw));
        FillRadial(bx + fw, by + 3, 0, 18, Fade(Accent(), 0.45f * a), Fade(Accent(), 0));
    }
    DrawText(kFontBody, "MODERNUI v" MU_VERSION, ui::SafeX() + 40, 694, 12, Fade(C(0xFFFFFF), 0.4f * a), 2);
}

static void Display() {
    static int s_calls;
    s_calls++;
    const uintptr_t from = (uintptr_t)__builtin_return_address(0) - GameBase();
    void* cam = *(void**)(s_scene + 8);
    const bool ok = cam && s_camBegin(cam);
    // Di Android kamera selalu gagal dipakai di sini (pemuatan berjalan di luar frame), sama seperti
    // fungsi asli: layar loading digambar dari MobileMenu::Render (LoadingWanted / LoadingFrame).
    if (!ok) { if (s_calls == 1) Log("Layar loading: kamera tidak bisa dipakai saat memuat (0x%llX), memakai frame menu", (unsigned long long)from); return; }
    s_state2d();
    s_rwState(12, (void*)1);
    s_dropAlt();
    if (GfxBegin()) {
        s_gamma(0);
        Draw();
        GfxEnd();
    } else {
        if (s_calls == 1) Log("Layar loading: gambar ModernUI belum siap, memakai gambar game");
        s_splash();
        s_bar();
    }
    s_camEnd(cam);
    s_show(cam);
}

// Frame menu tanpa layar menu saat pemuatan diminta (tombol Load / New Game / Resume sudah ditekan,
// menu sudah ditutup game): frame terakhir sebelum pemuatan panjang dimulai. Gambar ini yang tetap
// terlihat di layar selama game memuat, menggantikan layar hitam.
static uint8_t* s_activeFlag;
bool LoadingWanted() { return s_ldInstalled && ((s_activeFlag && *s_activeFlag) || ui::menu[0x6D]); }
static double (*s_now)();
static uint8_t* s_fadeValue;      // CDraw::FadeValue: 255 = layar hitam penuh oleh fade game
static void (*o_afterFade)();
static double s_phaseStart;       // > 0: layar loading sedang ditampilkan (sejak frame menu terakhir)
static float s_phaseAlpha;
static bool s_phaseBlack;         // fade game sudah sampai hitam penuh sejak layar loading tampil
void LoadingFrame() {
    static int s_logged;
    if (!s_logged++) Log("Layar loading baru digambar dari frame menu");
    s_phaseStart = s_now ? s_now() : 1;
    s_phaseAlpha = 1;
    s_phaseBlack = false;
    Draw();
}
// Sesudah pemuatan, game masih menggambar beberapa detik layar hitam (fade penuh) sambil memuat
// sekitar pemain, lalu fade masuk. Selama layar hitam itu, layar loading digambar di atas fade
// (CHud::DrawAfterFade), lalu memudar bersama fade game. Begitu fade mulai turun, selesai.
static void AfterFade_Hook() {
    o_afterFade();
    if (s_phaseStart <= 0 || !s_fadeValue) return;
    const double t = s_now ? s_now() - s_phaseStart : 0;
    if (t > 30) { s_phaseStart = 0; return; }
    if (!s_phaseBlack) {                                   // tunggu game masuk ke layar hitam
        if (*s_fadeValue < 250) return;
        s_phaseBlack = true;
    }
    const float target = *s_fadeValue / 255.f;
    if (target < s_phaseAlpha) s_phaseAlpha = target;     // hanya turun, tidak naik lagi
    if (s_phaseAlpha <= 0.01f) { s_phaseStart = 0; return; }
    if (!GfxBegin()) return;
    s_overlayAlpha = s_phaseAlpha; s_overlay = true;
    Draw();
    s_overlayAlpha = 1; s_overlay = false;
    GfxEnd();
}

bool LoadingInstall() {
    #define GET(v, n) if (!(*(void**)&v = GameSym(n))) { Log("Layar loading baru dilewati: simbol %s tidak ada", n); return false; }
    GET(s_scene, "Scene");
    GET(s_camBegin, "_Z19RwCameraBeginUpdateP8RwCamera");
    GET(s_camEnd, "_Z17RwCameraEndUpdateP8RwCamera");
    GET(s_show, "_Z18RsCameraShowRasterP8RwCamera");
    GET(s_state2d, "_Z14DefinedState2dv");
    GET(s_rwState, "_Z16RwRenderStateSet13RwRenderStatePv");
    GET(s_dropAlt, "_Z23emu_DropAltRenderTargetv");
    GET(s_gamma, "_Z12emu_GammaSeth");
    GET(s_splash, "_ZN14CLoadingScreen12RenderSplashEv");
    GET(s_bar, "_ZN14CLoadingScreen16RenderLoadingBarEv");
    GET(s_percent, "_ZN14CLoadingScreen15m_PercentLoadedE");
    GET(s_legal, "_ZN14CLoadingScreen14m_bLegalScreenE");
    GET(s_activeFlag, "_ZN14CLoadingScreen9m_bActiveE");
    *(void**)&s_now = GameSym("_Z15OS_TimeAccuratev");
    s_fadeValue = (uint8_t*)GameSym("_ZN5CDraw9FadeValueE");
    #undef GET
    const uint32_t* code = (const uint32_t*)(GameBase() + kDisplay);
    for (int i = 0; i < 4; i++)
        if (code[i] != kDisplayWords[i]) { Log("Layar loading baru dilewati: DisplayPCScreen sudah diubah mod lain"); return false; }
    // ldr x16, #8 ; br x16 ; alamat 64-bit. Ditulis saat library dimuat, sebelum layar loading pertama.
    const uint64_t to = (uint64_t)(uintptr_t)&Display;
    const uint32_t words[4] = {0x58000050, 0xD61F0200, (uint32_t)to, (uint32_t)(to >> 32)};
    static const int kOrder[4] = {2, 3, 1, 0};
    for (int i : kOrder)
        if (!PatchWord("CLoadingScreen::DisplayPCScreen", kDisplay + 4 * i, kDisplayWords[i], words[i])) return false;
    s_ldInstalled = true;
    // tidak wajib: tanpa ini layar loading hanya terlihat sampai game mulai menggambar lagi
    if (s_fadeValue && *(uintptr_t*)(GameBase() + 0x846618) == GameBase() + 0x51F9B0) {
        void* o = nullptr;
        if (HookSlot("CHud::DrawAfterFade", 0x846618, 0x51F9B0, (void*)AfterFade_Hook, &o)) *(void**)&o_afterFade = o;
    }
    return true;
}
