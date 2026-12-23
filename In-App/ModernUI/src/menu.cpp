// Menu utama, pause, daftar pengaturan, dan layar mulai game (semua turunan FlowScreen).
// Logika menu tetap milik game: item, fungsi yang dipanggil, tombol kembali, controller.
// Yang diganti: cara menggambar, dan sentuhan dibaca sendiri sesuai tata letak baru.
#include "ui.h"
#include <math.h>
#include <string.h>

struct Item { void* icon; const char* key; void (*action)(); };

// Alamat di libGTASA.so 2.10 arm64
static const uint32_t kVtMain = 0x825AB0, kVtFlow = 0x825B20, kVtSettings = 0x825B90, kVtStart = 0x826490;
enum Kind { kNone, kMain, kSettings, kStart, kOther };

static void (*s_render)(uint8_t*);
static void (*s_update)(uint8_t*, float);
static const uint16_t* (*s_text)(void*, const char*);
static void* s_theText;
static const uint16_t* s_textMissing; // hasil CText::Get bila kuncinya tidak ada
static int* s_lastDevice;
static void (*s_sound)(void*, int, float, float);
static void* s_audio;
static bool (*s_up)(), (*s_down)();
static int (*s_altTarget)();
static void (*s_altFlush)(), (*s_fontFlush)();
static uint8_t* s_drawn; // layar yang terakhir digambar dengan tampilan baru
static bool (*s_isPlaying)(bool);
static void (*s_onResume)();
static int (*s_keyState)(int);
static void (*s_mainUpdate)(uint8_t*, float);

// ================= Bagian bersama (ui.h) =================
namespace ui {
uint8_t* menu;
float animTime;

uint8_t* Top() {
    const int n = *(int*)(menu + 0x24);
    uint8_t** list = *(uint8_t***)(menu + 0x28);
    return n > 0 && list ? list[n - 1] : nullptr;
}
uint8_t* Below() {
    const int n = *(int*)(menu + 0x24);
    uint8_t** list = *(uint8_t***)(menu + 0x28);
    return n > 1 && list ? list[n - 2] : nullptr;
}
int Finger() { const int f = s_lastDevice ? *s_lastDevice : 0; return f >= 0 && f < 4 ? f : 0; }
int FingerState(int f) { return *(int*)(menu + 0xB0 + 4 * f); }
void FingerSetState(int f, int st) { *(int*)(menu + 0xB0 + 4 * f) = st; }
void FingerDesign(int f, float* x, float* y) {
    const float* p = (const float*)(menu + 0x90 + 8 * f); // satuan menu
    *x = (p[0] - 320) * 1.5f + GfxWidth() / 2;
    *y = p[1] * 1.5f;
}
// Di pause, game menganggap ketukan singkat sebagai "lihat peta" bila waktunya < 200 ms sejak ditekan.
// Ketukan pada tombol kita bukan ketukan ke peta: waktu tekannya dihapus.
void ForgetPressTime(int f) { *(int*)(menu + 0xC0 + 4 * f) = 0; }

void LabelW(const uint16_t* t, char* out, size_t n, bool upper) {
    size_t k = 0;
    if (t)
        for (bool skip = false; *t && k + 1 < n; t++) {
            const uint16_t c = *t;
            // ~n~ = baris baru di teks GXT: dijadikan spasi supaya kata tidak menempel
            if (c == '~' && !skip && (t[1] == 'n' || t[1] == 'N') && t[2] == '~') { if (k && out[k - 1] != ' ') out[k++] = ' '; t += 2; continue; }
            if (c == '~') { skip = !skip; continue; }
            if (skip || c >= 0x80) continue;
            out[k++] = (char)(upper && c >= 'a' && c <= 'z' ? c - 32 : c);
        }
    out[k] = 0;
}
void Label(const char* key, char* out, size_t n, bool upper) {
    out[0] = 0;
    const uint16_t* t = key && s_text ? s_text(s_theText, key) : nullptr;
    if (t && t != s_textMissing) { LabelW(t, out, n, upper); return; }
    if (!key) return;
    // bukan kunci teks game: teks biasa dari mod lain
    uint16_t raw[160];
    size_t k = 0;
    for (; key[k] && k < 159; k++) raw[k] = (uint8_t)key[k];
    raw[k] = 0;
    LabelW(raw, out, n, upper);
}
void Sound(int event) { if (s_sound && s_audio) s_sound(s_audio, event, 0, 1); }
float SafeX() { return 0; }

void Background(float dim) {
    const float W = GfxWidth();
    FillRect(0, 0, W, 300, VGrad(C(0x3A2550), C(0xC45E45), 0, 300));
    FillRect(0, 300, W, 150, VGrad(C(0xC45E45), C(0xE89A4A), 300, 450));
    FillRect(0, 450, W, 270, VGrad(C(0xE89A4A), C(0x1A1013), 450, 560));
    FillRadial(W * 0.62f, 445, 0, 420, C(0xFFD27A, 0.55f), C(0xFF8A3D, 0));
    // kota di kejauhan (bentuk tetap, bukan acak tiap frame)
    static const uint8_t kTower[] = {40, 70, 55, 110, 90, 60, 150, 200, 120, 85, 230, 180, 95, 140, 70, 160, 210, 100, 65, 120, 90, 50, 130, 75, 45, 60, 30, 80, 55, 35};
    float x = W * 0.08f;
    for (unsigned i = 0; x < W * 0.96f; i++) {
        const float w = 28 + (kTower[(i * 7) % sizeof kTower] % 40), h = kTower[i % sizeof kTower] * (x > W * 0.45f && x < W * 0.8f ? 1.15f : 0.6f);
        FillRect(x, 470 - h, w, h + 10, VGrad(C(0x6A3F5A, 0.28f), C(0x2A1828, 0.55f), 470 - h, 480));
        x += w + 4 + (kTower[(i * 3) % sizeof kTower] % 18);
    }
    FillRect(0, 478, W, 242, VGrad(C(0x24161C), C(0x0D0A0C), 478, 720));
    for (int i = 0; i < 26; i++) { // lampu kota
        const float lx = fmodf(i * 211.7f + 37, W), ly = 500 + fmodf(i * 53.3f, 160);
        FillRadial(lx, ly, 0, 6 + (i % 4), C(0xFFB45A, 0.55f), C(0xFFB45A, 0));
    }
    FillRect(0, 0, W, 720, VGrad(C(0x000000, 0.10f), C(0x000000, 0.82f), 160, 720));
    FillRadial(W / 2, 360, W * 0.35f, W * 0.85f, C(0x000000, 0), C(0x000000, 0.6f));
    FillRadial(W / 2, 430, 0, 420, C(0x000000, 0.45f), C(0x000000, 0));
    if (dim > 0) FillRect(0, 0, W, 720, Solid(C(0x0A0A0D, dim)));
}

void BackButton(float x, float y, bool pressed, float a) {
    const float r = 26;
    FillRound(x - r, y - r, r * 2, r * 2, r, Solid(C(0xFFFFFF, (pressed ? 0.22f : 0.09f) * a)));
    const Rgba w = Fade(C(0xFFFFFF), a);
    FillTri(x - 7, y, x + 4, y - 10, x + 4, y - 5.5f, w);
    FillTri(x - 7, y, x + 4, y - 5.5f, x - 1.5f, y, w);
    FillTri(x - 7, y, x - 1.5f, y, x + 4, y + 5.5f, w);
    FillTri(x - 7, y, x + 4, y + 5.5f, x + 4, y + 10, w);
}

// panah kecil < atau > dari dua segitiga tipis
void Chevron(float cx, float cy, float s, bool right, Rgba c) {
    const float d = right ? 1 : -1, t = s * 0.55f;
    const float tipX = cx + d * s * 0.5f, backX = cx - d * s * 0.5f;
    FillTri(backX, cy - s, backX + d * t, cy - s, tipX, cy, c);
    FillTri(backX, cy - s, tipX, cy, tipX - d * t, cy, c);
    FillTri(tipX - d * t, cy, tipX, cy, backX + d * t, cy + s, c);
    FillTri(tipX - d * t, cy, backX + d * t, cy + s, backX, cy + s, c);
}
}  // namespace ui

using namespace ui;

// ================= FlowScreen =================
static Kind KindOf(uint8_t* s) {
    const uintptr_t vt = *(uintptr_t*)s - GameBase();
    return vt == kVtMain ? kMain : vt == kVtSettings ? kSettings : vt == kVtStart ? kStart : vt == kVtFlow ? kOther : kNone;
}
static int&  Selected(uint8_t* s) { return *(int*)(s + 0x48); }
static const int kMaxItems = 40; // game sendiri paling banyak 6, sisanya dari mod lain
static int   Count(uint8_t* s) { int n = *(int*)(s + 0x5C); return n < 0 ? 0 : n > kMaxItems ? kMaxItems : n; }
static Item* Items(uint8_t* s) { return *(Item**)(s + 0x60); }

// Untuk settings.cpp: daftar kategori di layar Options
bool FlowIsSettings(uint8_t* s) { return s && KindOf(s) == kSettings && Items(s); }
bool FlowIsPause(uint8_t* s) { return s && KindOf(s) == kMain && s[0x15] && Items(s); }
// Menu awal yang dibuka dari pause (Exit Game) saat game masih berjalan: tombol kembali = lanjut main
static bool InGameTitle(uint8_t* s) { return s && KindOf(s) == kMain && !s[0x15] && s_isPlaying && s_onResume && s_isPlaying(true); }
int  FlowCount(uint8_t* s) { return Count(s); }
int  FlowSelected(uint8_t* s) { return Selected(s); }
const char* FlowKey(uint8_t* s, int i) { return Items(s)[i].key; }
void FlowRun(uint8_t* s, int i) { Selected(s) = i; if (Items(s)[i].action) Items(s)[i].action(); }

// Menu awal dengan panel Start Game: Resume tidak ditampilkan di daftar (ditanyakan lewat kartu
// saat Start Game dibuka). Indeks yang dilihat pemain -> indeks item game.
static bool TitlePanel(uint8_t* s) { return s && KindOf(s) == kMain && !s[0x15] && TitleLoadAvailable(); }
static bool KeyIs(const char* k, const char* want) { return k && !strcmp(k, want); }
static int Visible(uint8_t* s, int* map) {
    const int n = Count(s);
    const bool hide = TitlePanel(s);
    int k = 0;
    for (int i = 0; i < n; i++) if (!(hide && KeyIs(Items(s)[i].key, "FEP_RES"))) map[k++] = i;
    return k;
}
static int VisibleOf(const int* map, int n, int item) { for (int v = 0; v < n; v++) if (map[v] == item) return v; return -1; }

// ---- Tata letak (dihitung saat menggambar, dipakai juga untuk sentuhan) ----
struct Layout { int count; float cx, top, step, half; bool back; };
static Layout s_layout;
static float BackX() { return SafeX() + 52; }
static const float kBackY = 46, kBackR = 26;

static Layout Arrange(Kind k, int count) {
    Layout l;
    l.count = count;
    l.cx = GfxWidth() / 2;
    l.half = 240;
    const float areaTop = k == kMain ? 232 : 140, areaBottom = k == kMain ? 600 : 640;
    l.step = count ? fminf(52, (areaBottom - areaTop) / count) : 52;
    l.top = areaTop + (areaBottom - areaTop - count * l.step) / 2;
    if (l.top < areaTop) l.top = areaTop;
    l.back = k != kMain;
    return l;
}
static int HitTest(uint8_t* s, float x, float y) {
    if (SettingsOwnsOptions(s)) return SettingsOptionsHit(s, x, y); // layar Options: kolom kategori
    const Layout& l = s_layout;
    if (l.back) { const float dx = x - BackX(), dy = y - kBackY; if (dx * dx + dy * dy < (kBackR + 14) * (kBackR + 14)) return -1; }
    if (fabsf(x - l.cx) > l.half) return -2;
    const int i = (int)floorf((y - l.top) / l.step);
    return y >= l.top && i < l.count ? i : -2;
}

// ---- Sentuhan: tekan, lalu lepas di tombol yang sama ----
static int s_pressed = -2, s_hover = -2;

// true = sebuah pilihan dijalankan (layarnya mungkin sudah dihapus)
static bool HandleTouch(uint8_t* s) {
    const int f = Finger(), st = FingerState(f);
    float x, y;
    FingerDesign(f, &x, &y);
    if (SettingsOwnsOptions(s) && SideDrag(PanelLayout(s), st, x, y)) { s_hover = -2; if (st == 0) s_pressed = -2; return false; }
    const int hit = HitTest(s, x, y);
    if (st == 2) { s_pressed = s_hover = hit; if (hit != -2) ForgetPressTime(f); return false; }
    if (st == 3) { s_hover = hit; return false; }
    const int was = s_pressed;
    s_pressed = s_hover = -2;
    if (st != 0 || was == -2 || hit != was) return false;
    if (was == -1 && InGameTitle(s)) { Sound(2); s_onResume(); return true; }
    if (was == -1) {
        if (!CanGoBack(s)) return false;
        Sound(2);
        OnBack(s);
        return true;
    }
    int map[kMaxItems];
    const int vn = Visible(s, map);
    if (was < 0 || was >= vn) return false;
    const int item = map[was];
    if (TitlePanel(s) && KeyIs(Items(s)[item].key, "FEP_STG")) {
        // Start Game: panel save penuh layar milik ModernUI, Resume ditanyakan lewat kartu
        void (*resume)() = nullptr;
        for (int i = 0; i < Count(s); i++) if (KeyIs(Items(s)[i].key, "FEP_RES")) resume = Items(s)[i].action;
        Selected(s) = item;
        Sound(1);
        TitleLoadOpen(s, resume);
        return true;
    }
    if (!Items(s)[item].action) return false;
    Selected(s) = item;
    Sound(1);
    Items(s)[item].action();
    return true;
}

static void Update_Hook(uint8_t* s, float dt) {
    animTime += dt > 0 && dt < 1 ? dt : 0;
    if (s == Top() && HubIs(s)) { // pause gabungan
        s_drawn = s;
        if (HubUpdate(s, dt)) return;
        const uint8_t touch = menu[0x8E];
        menu[0x8E] = 0; // sentuhan milik kita; game tetap mengurus muncul, tombol back, controller
        s_update(s, dt);
        menu[0x8E] = touch;
        return;
    }
    if (s == Top() && TitleLoadActive(s)) { s_drawn = s; TitleLoadUpdate(s); return; } // panel Start Game menu awal
    if (KindOf(s) != kNone && s == Top()) {
        if (!FlowIsSettings(s)) SettingsAutoReset();
        else if (SettingsOwnsOptions(s) && SettingsAuto(s)) return; // Options: langsung buka kategori / keluar
    }
    if (KindOf(s) != kNone && s == Top() && SettingsSwitch(s)) return; // pindah kategori dari daftar samping layar pengaturan
    if (KindOf(s) == kNone || s != Top() || s != s_drawn) { s_update(s, dt); return; }
    static uint8_t* s_touchScreen;
    if (s != s_touchScreen) { s_touchScreen = s; s_pressed = s_hover = -2; }
    if (HandleTouch(s)) return;
    int map[kMaxItems];
    const int n = Visible(s, map);
    int cur = VisibleOf(map, n, Selected(s));
    if (cur < 0 && n > 0) { cur = 0; Selected(s) = map[0]; } // item tersembunyi (Resume) tidak bisa terpilih
    const int before = cur;
    if (s_up && s_up() && cur > 0) cur--;
    if (s_down && s_down() && cur < n - 1) cur++;
    if (cur != before && cur >= 0) { Selected(s) = map[cur]; Sound(3); }
    const uint8_t touch = menu[0x8E];
    menu[0x8E] = 0; // sentuhan sudah ditangani di atas; game hanya memakai tombol dan controller
    s_update(s, dt);
    menu[0x8E] = touch;
}

// ---- Gambar ----
static void Header(const char* title, float a) {
    BackButton(BackX(), kBackY, s_pressed == -1 && s_hover == -1, a);
    DrawText(kFontTitle, title, BackX() + 44, kBackY + 8, 22, Fade(C(0xFFFFFF), a), 5);
}

static void DrawList(uint8_t* s, float a) {
    const Layout& l = s_layout;
    int map[kMaxItems];
    const int vn = Visible(s, map);
    const int sel = VisibleOf(map, vn, Selected(s));
    const bool touchHeld = s_hover >= 0 && s_hover == s_pressed;
    char text[96];
    for (int i = 0; i < l.count && i < vn; i++) {
        const float cy = l.top + l.step * (i + 0.5f);
        const bool lit = touchHeld ? i == s_hover : i == sel;
        Label(Items(s)[map[i]].key, text, sizeof text, true);
        if (lit) {
            // lebar sorotan mengikuti panjang teks
            const float tw = TextWidth(kFontTitle, text, 22, 4);
            float w = tw + 150;
            w = w < 300 ? 300 : w > GfxWidth() - 2 * SafeX() - 80 ? GfxWidth() - 2 * SafeX() - 80 : w;
            const float x0 = l.cx - w / 2, h = fminf(46, l.step - 4), glow = touchHeld ? 0.34f : 0.24f;
            FillRound(x0, cy - h / 2, w, h, 10, MidGrad(C(0xFFFFFF, glow * a), C(0xFFFFFF, 0.02f * a), l.cx, w / 2));
            FillRound(x0, cy + h / 2 - 2, w, 2, 0, MidGrad(Accent(a), Accent(0), l.cx, w / 2));
            const float dx = l.cx - tw / 2 - 34, bob = sinf(animTime * 4) * 1.5f;
            FillTri(dx + bob, cy - 11, dx + 8 + bob, cy, dx - 8 + bob, cy, Accent(a));
            FillTri(dx - 8 + bob, cy, dx + 8 + bob, cy, dx + bob, cy + 11, Accent(a));
            DrawText(kFontTitle, text, l.cx, cy + 8, 22, Fade(C(0xFFFFFF), a), 4, kCenter);
        } else {
            DrawText(kFontTitle, text, l.cx, cy + 7, 20, Fade(C(0xFFF0DC), 0.85f * a), 4, kCenter);
        }
    }
}

static void DrawScreen(uint8_t* s, Kind k) {
    const float a = Appear(s), W = GfxWidth();
    { int map[kMaxItems]; s_layout = Arrange(k, Visible(s, map)); }
    const bool inGame = InGameTitle(s);
    if (inGame) s_layout.back = true;
    Background(k == kMain ? 0 : 0.45f);
    char title[64];
    if (k == kMain) {
        if (inGame) BackButton(BackX(), kBackY, s_pressed == -1 && s_hover == -1, a);
        if (HasLogo() && g_cfg.showLogo) DrawLogo(W / 2, 34, 170, a);
        else {
            DrawText(kFontTitle, "GRAND THEFT AUTO", W / 2, 92, 24, Fade(C(0xFFFFFF), 0.85f * a), 8, kCenter);
            DrawText(kFontTitle, "SAN ANDREAS", W / 2, 160, 58, Fade(C(0xFFFFFF), a), 10, kCenter);
            FillRound(W / 2 - 260, 180, 520, 3, 0, MidGrad(Accent(a), Accent(0), W / 2, 260));
        }
    } else {
        Label(k == kSettings ? "FEP_OPT" : k == kStart ? "FEP_STG" : nullptr, title, sizeof title, true);
        Header(title[0] ? title : "MENU", a);
    }
    DrawList(s, a);
    // garis bawah dan versi
    FillRound(W / 2 - 300, 660, 600, 1, 0, MidGrad(C(0xFFFFFF, 0.25f * a), C(0xFFFFFF, 0), W / 2, 300));
    DrawText(kFontBody, TouchMode() ? "TAP TO SELECT" : "SELECT WITH  \xE2\x80\xB9  \xE2\x80\xBA", W / 2, 690, 14, Fade(C(0xFFFFFF), 0.55f * a), 2, kCenter);
    DrawText(kFontBody, "MODERNUI v" MU_VERSION, SafeX() + 40, 690, 12, Fade(C(0xFFFFFF), 0.45f * a), 2);
}

unsigned g_frame;

static void Render_Hook(uint8_t* m) {
    g_frame++;
    uint8_t* s = Top();
    // m[0x8D] = mode peta di pause (menu disembunyikan): peta digambar game sendiri
    int mode = 0; // 1 = FlowScreen, 2 = isi pengaturan, 3 = Options sedang pindah kategori, 4 = pause gabungan, 6 = popup
    if (s && HubIs(s)) mode = 4;
    else if (s && PopupIs(s)) mode = 6;
    else if (s && SavePanelIs(s)) mode = 7;
    else if (!s && LoadingWanted()) mode = 8; // menu sudah ditutup, pemuatan akan dimulai
    else if (s && !m[0x8D]) {
        if (SettingsActive(s)) mode = 2;
        else if (KindOf(s) != kNone && Items(s)) mode = SettingsOwnsOptions(s) || SettingsMorph(s) ? 3 : 1;
    }
    if (!mode) { s_drawn = nullptr; s_render(m); return; }
    if (s_altTarget && s_altFlush && s_altTarget()) s_altFlush(); // sama seperti awal MobileMenu::Render
    if (mode == 4 && HubWantsMap(s)) HubRenderMap(); // peta digambar game, bingkai di atasnya
    if (!GfxBegin()) { s_drawn = nullptr; s_render(m); return; }
    if (mode == 4) HubRender(s);
    else if (mode == 6) PopupDraw(s);
    else if (mode == 7) SavePanelDraw(s);
    else if (mode == 8) LoadingFrame();
    else if (mode == 1 && TitleLoadActive(s)) TitleLoadDraw(s, Appear(s));
    else if (mode == 1) DrawScreen(s, KindOf(s));
    else {
        g_optionsHeld = s_pressed >= -1 && s_pressed == s_hover ? s_pressed : -2;
        SettingsDraw(s, mode == 3);
    }
    GfxEnd();
    if (s_fontFlush) s_fontFlush(); // teks CFont dari bagian lain game tetap digambar
    s_drawn = s;
    if (s) BootFrame();
}

// Menu awal asli: tombol back HP langsung menutup aplikasi (MainMenuScreen::Update). Saat menu awal
// dibuka dari pause, back HP = lanjut main.
static void MainUpdate_Hook(uint8_t* s, float dt) {
    static bool s_backHeld; // back HP yang sudah dipakai: selama masih "3", game tidak boleh menutup aplikasi
    const bool back = s_keyState && s_keyState(0) == 3;
    if (!back) s_backHeld = false;
    if (s == Top() && back && s_backHeld && KindOf(s) == kMain && !s[0x15]) return;
    if (s == Top() && back && TitleLoadActive(s)) { s_backHeld = true; TitleLoadBack(); return; }
    if (s == Top() && back && InGameTitle(s)) { s_backHeld = true; Sound(2); s_onResume(); return; }
    s_mainUpdate(s, dt);
}

bool MenuInstall() {
    #define GET(v, n) if (!(*(void**)&v = GameSym(n))) { Log("GAGAL: simbol %s tidak ada", n); return false; }
    GET(s_text, "_ZN5CText3GetEPKc");
    GET(s_theText, "TheText");
    GET(menu, "gMobileMenu");
    s_textMissing = (const uint16_t*)GameSym("GxtErrorString");
    GET(s_lastDevice, "lastDevice");
    #undef GET
    *(void**)&s_sound = GameSym("_ZN12CAudioEngine24ReportFrontendAudioEventEiff");
    s_audio = GameSym("AudioEngine");
    *(void**)&s_up = GameSym("_Z9UpPressedv");
    *(void**)&s_down = GameSym("_Z11DownPressedv");
    *(void**)&s_altTarget = GameSym("_Z21emu_IsAltRenderTargetv");
    *(void**)&s_altFlush = GameSym("_Z24emu_FlushAltRenderTargetv");
    *(void**)&s_fontFlush = GameSym("_ZN5CFont16RenderFontBufferEv");
    *(void**)&s_isPlaying = GameSym("_Z18Menu_IsPlayingGameb");
    *(void**)&s_onResume = GameSym("_ZN14MainMenuScreen8OnResumeEv");
    *(void**)&s_keyState = GameSym("_Z17LIB_KeyboardState13OSKeyboardKey");

    // Semua tempat dicek dulu: tampilan baru tanpa sentuhan baru (atau sebaliknya) membuat menu tidak bisa dipakai
    static const struct { const char* name; uint32_t slot, func; } kSlots[] = {
        {"FlowScreen::Update", 0x83E6A8, 0x359B0C},            // dipanggil MainMenuScreen::Update
        {"FlowScreen::Update vtable", 0x825B30, 0x359B0C},
        {"SettingsScreen::Update vtable", 0x825BA0, 0x359B0C},
        {"StartGameScreen::Update vtable", 0x8264A0, 0x359B0C},
        {"MobileMenu::Render", 0x846FE8, 0x355DFC},
    };
    for (auto& k : kSlots)
        if (*(uintptr_t*)(GameBase() + k.slot) != GameBase() + k.func) { Log("LEWATI menu baru: %s sudah diubah mod lain", k.name); return false; }
    void* orig = nullptr;
    for (auto& k : kSlots) {
        const bool render = k.func == 0x355DFC;
        if (!HookSlot(k.name, k.slot, k.func, render ? (void*)Render_Hook : (void*)Update_Hook, &orig)) return false;
        *(void**)(render ? (void*)&s_render : (void*)&s_update) = orig;
    }
    // tidak wajib: tanpa ini back HP di menu awal yang dibuka dari pause menutup aplikasi seperti biasa
    if (*(uintptr_t*)(GameBase() + 0x825AC0) == GameBase() + 0x35872C) {
        void* o = nullptr;
        if (HookSlot("MainMenuScreen::Update vtable", 0x825AC0, 0x35872C, (void*)MainUpdate_Hook, &o)) *(void**)&s_mainUpdate = o;
    }
    return true;
}
