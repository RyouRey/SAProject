// Pengaturan milik mod lain (SAUtils, atau mod apa pun yang menambah menu dengan cara yang sama).
//
// SAUtils menambah dua hal ke menu game: baris di layar yang sudah ada (Game, Display, ...) dan item baru di
// layar Options / menu utama ("Mods settings" dan tab buatan mod). Tidak ada nama mod yang ditulis di sini: yang
// dibaca adalah menu game sesudah diubah mod, jadi mod baru muncul sendiri dan hilang sendiri kalau dicopot.
//
//  - Baris: settings.cpp membaca tabel setelan lewat GOT (SAUtils memindahkannya ke tabel yang lebih besar).
//  - Tab: di pause gabungan tidak ada layar Options, jadi satu layar Options "bayangan" dibuat dengan constructor
//    lewat GOT (yang sudah di-hook mod), lalu item yang bukan milik game dijadikan kategori di kolom kiri.
//  - Teks slider buatan mod: SAUtils baru memberikannya saat baris itu digambar. SettingSelection::Render dipasangi
//    hook sebelum SAUtils, jadi teksnya bisa ditanya tanpa menggambar apa pun.
#include "ui.h"
#include <stdlib.h>
#include <string.h>

using namespace ui;

int FlowCount(uint8_t* s);
const char* FlowKey(uint8_t* s, int i);
void FlowRun(uint8_t* s, int i);

static const uint32_t kOptCtorGot = 0x846C40, kOptCtor = 0x35A76C;   // SettingsScreen::SettingsScreen
static const uint32_t kAddAllGot = 0x845E50;                          // MainMenuScreen::AddAllItems
static const uint32_t kAsciiGot = 0x844008, kAscii = 0x6CBEF0;        // AsciiToGxtChar
static const uint32_t kRowRender = 0x825FA0, kRowRenderFn = 0x361C3C; // SettingSelection::Render
static const uint32_t kVtMainMenu = 0x825AB0;

void* GotFunc(uint32_t slot, void* fallback) { void* p = *(void**)(GameBase() + slot); return p ? p : fallback; }

// ---- Daftar tab ----
struct Tab { char key[40]; int index; bool pause; };
static const int kMaxTabs = 32;
static Tab s_tabs[kMaxTabs];
static int s_tabCount;
static uint8_t* s_shadow; // layar bayangan terakhir; mod masih menunjuk ke sana, jadi baru dihapus sesudah ada gantinya
static void (*s_screenCtor)(void*, bool, bool);

static bool Native(const char* k, bool pause) {
    static const char* const kPause[] = {"FEP_RES", "FEP_OPT", "FEH_STA", "FEH_BRI", "FEP_STG", "FEP_QUI"};
    static const char* const kOptions[] = {"FEC_RED", "FEH_LOA", "FEO_DIS", "FEO_AUD", "FEO_LAN"};
    if (!k || !k[0]) return true;
    if (pause) { for (const char* n : kPause) if (!strcmp(k, n)) return true; }
    else for (const char* n : kOptions) if (!strcmp(k, n)) return true;
    return false;
}
static void Collect(uint8_t* s, bool pause) {
    for (int i = 0; i < FlowCount(s) && s_tabCount < kMaxTabs; i++) {
        const char* k = FlowKey(s, i);
        if (Native(k, pause)) continue;
        Tab& t = s_tabs[s_tabCount++];
        strncpy(t.key, k, sizeof t.key - 1);
        t.key[sizeof t.key - 1] = 0;
        t.index = i; t.pause = pause;
    }
}
static uint8_t* Shadow(bool pause) {
    uint8_t* s = (uint8_t*)malloc(0x78); // ukuran asli SettingsScreen dan MainMenuScreen
    if (!s) return nullptr;
    memset(s, 0, 0x78);
    if (pause) {
        void (*add)(void*) = (void (*)(void*))GotFunc(kAddAllGot, GameSym("_ZN14MainMenuScreen11AddAllItemsEv"));
        if (!s_screenCtor || !add) { free(s); return nullptr; }
        s_screenCtor(s, true, true);
        *(uintptr_t*)s = GameBase() + kVtMainMenu;
        add(s);
    } else ((void (*)(void*))GotFunc(kOptCtorGot, nullptr))(s);
    uint8_t* old = s_shadow;
    s_shadow = s;
    if (old) (*(void (***)(uint8_t*))old)[1](old); // destructor + delete: ikon yang dimuat mod ikut dilepas
    return s;
}
static bool OptionsChanged() { void* c = GotFunc(kOptCtorGot, nullptr); return c && (uintptr_t)c != GameBase() + kOptCtor; }

int ModCount() { return s_tabCount; }
void ModLabel(int k, char* out, size_t n) { out[0] = 0; if (k >= 0 && k < s_tabCount) Label(s_tabs[k].key, out, n, false); }
void ModRefresh(uint8_t* pause) {
    s_tabCount = 0;
    if (OptionsChanged()) if (uint8_t* s = Shadow(false)) Collect(s, false);
    Collect(pause, true);
}
// Jalankan item tab. true = layar baru dibuka di atas pause.
bool ModOpen(int k, uint8_t* pause) {
    if (k < 0 || k >= s_tabCount) return false;
    const Tab t = s_tabs[k];
    // dibuat ulang tepat sebelum dijalankan: SAUtils membaca nomor item dari layar yang terakhir dibuat
    uint8_t* s = Shadow(t.pause);
    if (!s) return false;
    const int n = FlowCount(s);
    int at = t.index < n && !strcmp(FlowKey(s, t.index), t.key) ? t.index : -1;
    for (int i = 0; at < 0 && i < n; i++) if (!strncmp(FlowKey(s, i), t.key, sizeof t.key - 1)) at = i;
    if (at < 0) return false;
    FlowRun(s, at);
    return *(uint8_t**)(menu + 0x30) || Top() != pause;
}

// ---- Teks nilai slider ----
struct V2 { float x, y; };
static void (*o_rowRender)(uint8_t*, uint8_t*, V2, V2, float);
static uint16_t* s_ask;
static void RowRender_Hook(uint8_t* r, uint8_t* s, V2 at, V2 size, float sel) {
    if (!s_ask) { o_rowRender(r, s, at, size, sel); return; }
    ((void (*)(const char*, uint16_t*))GotFunc(kAsciiGot, nullptr))("", s_ask);
}
bool ModSliderText(uint8_t* row, uint8_t* screen, char* out, size_t n) {
    out[0] = 0;
    void* ascii = GotFunc(kAsciiGot, nullptr);
    if (!o_rowRender || !ascii || (uintptr_t)ascii == GameBase() + kAscii) return false;
    static uint16_t buf[1024];
    buf[0] = 0;
    s_ask = buf;
    (*(void (***)(uint8_t*, uint8_t*, V2, V2, float))row)[2](row, screen, {0, 0}, {0, 0}, 0);
    s_ask = nullptr;
    LabelW(buf, out, n, false);
    return out[0] != 0;
}

// ---- LimitAdjustment + SAUtils: dua daftar arsip IMG ----
// Keduanya memindahkan CStreaming::ms_files ke tabel sendiri. SAUtils dipasang belakangan, jadi game membaca tabel
// SAUtils sedangkan LimitAdjustment masih mengisi tabelnya sendiri: PLAYER.IMG dan SCRIPT.IMG tidak pernah terdaftar.
// Tabel dikembalikan ke yang pertama, dan AddImageToList yang dipanggil SAUtils diarahkan ke pengisi tabel itu.
static const uint32_t kFilesGot = 0x84B5D0, kFilesCmp = 0x55768C, kAddImgGot = 0x8453A8, kAddImg = 0x39155C, kImgInitGot = 0x848000;
static void (*o_imgInit)();
static uintptr_t s_files, s_addImg;
static uint32_t s_filesCmp;
static void ImgInit_Hook() {
    const uintptr_t base = GameBase();
    if (*(uintptr_t*)(base + kFilesGot) != s_files && *(uintptr_t*)(base + kAddImgGot) == s_addImg) {
        const uint64_t a = s_addImg;
        const uint32_t jump[4] = {
            0xD2800010 | (uint32_t)(a & 0xFFFF) << 5,          // movz x16, #a
            0xF2A00010 | (uint32_t)(a >> 16 & 0xFFFF) << 5,    // movk x16, lsl 16
            0xF2C00010 | (uint32_t)(a >> 32 & 0xFFFF) << 5,    // movk x16, lsl 32
            0xD61F0200};                                        // br x16
        void* unused;
        if (WriteCode(kAddImg, jump, 4) && WriteCode(kFilesCmp, &s_filesCmp, 1) && SwapSlot(kFilesGot, (void*)s_files, &unused))
            Log("Daftar IMG: SAUtils digabung ke daftar LimitAdjustment");
    }
    o_imgInit();
}

bool ModsInstall() {
    *(void**)&s_screenCtor = GameSym("_ZN10FlowScreenC2Ebb");
    void* o = nullptr;
    if (*(uintptr_t*)(GameBase() + kRowRender) == GameBase() + kRowRenderFn && HookSlot("SettingSelection::Render", kRowRender, kRowRenderFn, (void*)RowRender_Hook, &o))
        *(void**)&o_rowRender = o;
    else Log("Teks slider buatan mod tidak tersedia: SettingSelection::Render sudah diubah mod lain");
    s_addImg = *(uintptr_t*)(GameBase() + kAddImgGot);
    if (s_addImg != GameBase() + kAddImg) {
        s_files = *(uintptr_t*)(GameBase() + kFilesGot);
        s_filesCmp = *(uint32_t*)(GameBase() + kFilesCmp);
        if (SwapSlot(kImgInitGot, (void*)ImgInit_Hook, &o)) *(void**)&o_imgInit = o;
    }
    return true;
}
