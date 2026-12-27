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
            if (skip || c < 32 || c > 0xAF || c == 0x7F) continue;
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
    for (; *key && k < 159; key++) if ((uint8_t)*key < 0x80) raw[k++] = (uint8_t)*key; // UTF-8 di luar ASCII tidak ada di huruf game
    raw[k] = 0;
    LabelW(raw, out, n, upper);
}
void Sound(int event) { if (s_sound && s_audio) s_sound(s_audio, event, 0, 1); }

// ---- Latar gelap bergaris peta ----
void Backdrop() { DrawMapLines(0.42f); }

// ---- Bar atas ----
static const float kSlant = 14, kGapW = 4;
void BarAdd(Bar& b, int id, const char* text, int icon, bool act, bool on) {
    if (b.n >= 8) return;
    BarItem& it = b.it[b.n++];
    it.id = id; it.icon = icon; it.act = act; it.on = on;
    strncpy(it.text, text ? text : "", sizeof it.text - 1);
    it.text[sizeof it.text - 1] = 0;
}
void BarLayout(Bar& b) {
    const float W = GfxWidth(), icon = 54;
    float sum = 0;
    for (b.size = 58; ; b.size -= 2) { // bahasa dengan kata panjang: huruf dikecilkan sampai jaraknya cukup
        sum = 0;
        for (int i = 0; i < b.n; i++) sum += b.it[i].w = b.it[i].icon >= 0 ? icon : TextWidth(kFontPrice, b.it[i].text, b.size);
        b.pad = b.stretch ? (W - kGapW * (b.n - 1) - sum) / (2 * b.n) : 48;
        if (b.size <= 30 || (b.stretch ? b.pad >= 20 : sum + 2 * b.pad * b.n < W)) break;
    }
    if (b.pad < 4) b.pad = 4;
    float x = 0;
    for (int i = 0; i < b.n; i++) { b.it[i].x = x; b.it[i].w += 2 * b.pad; x += b.it[i].w + kGapW; }
    if (!b.stretch && b.n > 1 && b.it[b.n - 1].act) b.it[b.n - 1].x = W - b.it[b.n - 1].w;
}
int BarHit(const Bar& b, float x, float y) {
    if (y > kBarH + 6) return kBarNone;
    for (int i = 0; i < b.n; i++) if (x >= b.it[i].x - kGapW / 2 && x <= b.it[i].x + b.it[i].w + kGapW / 2) return b.it[i].id;
    return kBarNone;
}
void BarDraw(const Bar& b, int held, float a) {
    const float W = GfxWidth(), h = kSlant / 2;
    FillRect(0, 0, W, kBarH, C(0x000000, a));
    for (int i = 0; i < b.n; i++) {
        const BarItem& it = b.it[i];
        const float l = it.x <= 0 ? 0 : h, r = it.x + it.w >= W - 1 ? 0 : h, x1 = it.x + it.w;
        const bool pressed = held == it.id && held != kBarNone;
        const uint32_t bg = it.act ? (pressed ? kActHeld : kAct) : it.on ? kGreen : pressed ? 0x1C241D : 0x000000;
        // pemisah miring di kedua sisi, lalu tombolnya
        if (l) FillSlant(it.x + l - kGapW, it.x + l + 1, 0, kBarH, kSlant, C(kSep, a));
        if (r) FillSlant(x1 + r - 1, x1 + r + kGapW, 0, kBarH, kSlant, C(kSep, a));
        const Pt p[4] = {{it.x + l, 0}, {x1 + r, 0}, {x1 - r, kBarH}, {it.x - l, kBarH}};
        FillPoly(p, 4, C(bg, a));
        if (it.icon == kImgArrow) Arrow(it.x + it.w / 2 - 3, kBarH / 2, 42, false, a); // kembali
        else if (it.icon >= 0) DrawImg((Img)it.icon, it.x + b.pad, (kBarH - 54) / 2, 54, 54, a);
        else DrawText(kFontPrice, it.text, it.x + it.w / 2, kBarH / 2 + 4, b.size, C(it.on ? 0x000000 : kTab, a), kCenter);
    }
}

// ---- Baris daftar kiri: penanda, ikon, tulisan ----
void SideRow(float y, float h, const char* text, int icon, bool on, bool held, float a) {
    const float cy = y + h / 2, k = fminf(1, h / 80);
    if (on || held) {
        const Pt p[4] = {{0, y}, {kSideW, y}, {kSideW - 14 * k, y + h}, {0, y + h}};
        FillPoly(p, 4, C(on ? kSelBg : 0x151C16, a));
    }
    if (on) DrawImg(kImgSelector, 40 - 18 * k, cy - 36 * k, 36 * k, 72 * k, a);
    float x = 72;
    if (icon >= 0) { DrawImg((Img)icon, 72, cy - 25 * k, 50 * k, 50 * k, a * (on ? 1 : 0.62f)); x = 72 + 70 * k; }
    const float z = FitSize(kFontPrice, text, 54 * k, kSideW - 8 - x, 22);
    char t[64];
    strncpy(t, text, sizeof t - 1); t[sizeof t - 1] = 0;
    Fit(t, kFontPrice, z, kSideW - 8 - x);
    DrawText(kFontPrice, t, x, cy + 2, z, C(on ? kGreen : kSide, a));
}

void Slider(float x, float cy, float w, float f, float a) {
    f = f < 0 ? 0 : f > 1 ? 1 : f;
    DrawBar3(kImgSlEmpty, x, cy - 14, w, 28, a);
    DrawBar3(kImgSlFull, x, cy - 14, fmaxf(28, w * f), 28, a);
    DrawImg(kImgSlNub, x + w * f - 22, cy - 22, 44, 44, a);
}
void Arrow(float cx, float cy, float h, bool right, float a) { DrawImg(kImgArrow, cx - h * 0.46f, cy - h / 2, h * 0.92f, h, a, !right); }
void ActButton(float x, float y, float w, float h, const char* text, bool primary, bool held, float a, bool danger) {
    const uint32_t bg = danger ? (held ? 0xE0605A : kRed) : primary ? (held ? 0xB4E2B4 : kGreen) : held ? kActHeld : kAct;
    const float k = h * 0.16f;
    FillSlant(x + k, x + w, y, h, k, C(bg, a));
    const float z = FitSize(kFontPrice, text, h * 0.78f, w - 28, 18);
    DrawText(kFontPrice, text, x + w / 2, y + h / 2 + 2, z, C(primary && !danger ? 0x000000 : kWhite, a), kCenter);
}
void ScrollBar(float x, float y0, float y1, float at, float max, float a) {
    if (max <= 0) return;
    const float track = y1 - y0, h = fmaxf(36, track * track / (track + max));
    FillRect(x, y0, 4, track, C(kLine, a));
    FillRect(x, y0 + (track - h) * (at / max), 4, h, C(kGreen, a));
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

// ---- Tata letak ----
// Menu utama: panel hitam miring di kiri, poster di kanan. Daftar lain (Start Game asli, layar mod): bar atas + daftar.
struct Layout { int count; float top, step, h; bool back, poster; };
static Layout s_layout;
static const float kPanelTop = 466; // tepi kanan panel di atas; di bawah 46 lebih ke kiri

static Layout Arrange(Kind k, int count) {
    Layout l;
    l.count = count;
    l.poster = k == kMain;
    l.back = false;
    const float y0 = l.poster ? 130 : 118, y1 = l.poster ? 690 : 706;
    l.step = count ? fminf(l.poster ? 100 : 86, (y1 - y0) / count) : 86;
    l.h = fminf(80, l.step - 6);
    l.top = l.poster ? fmaxf(y0, 372 - count * l.step / 2) : y0;
    return l;
}
static void ListBar(Kind k, Bar& b) {
    char t[64];
    b = {};
    Label(k == kSettings ? "FEP_OPT" : k == kStart ? "FEP_STG" : nullptr, t, sizeof t, true);
    BarAdd(b, kBarBack, "", kImgArrow, true, false);
    BarAdd(b, 0, t[0] ? t : "Menu", -1, false, true);
    BarLayout(b);
}
static int HitTest(uint8_t* s, float x, float y) {
    if (SettingsOwnsOptions(s)) return SettingsOptionsHit(s, x, y); // layar Options: daftar kategori
    const Layout& l = s_layout;
    if (l.poster) { if (l.back && x < 130 && y < kBarH + 10) return -1; }
    else if (y < kBarH) { Bar b; ListBar(KindOf(s), b); return BarHit(b, x, y) == kBarBack ? -1 : -2; }
    if (x > (l.poster ? kPanelTop : 900)) return -2;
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
        // Start Game: panel save penuh layar milik SAUI, Resume ditanyakan lewat kartu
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
// Poster: gambar loading Android 1280x960, logo di kiri dan tokoh di kanan. Diletakkan supaya logonya tepat di luar panel.
static void Poster(int i, float panelTop, float a) {
    const float W = GfxWidth(), logo = 500;           // tepi kiri logo (8,5% dari lebar gambar)
    float w = (W + 10 - logo) / 0.915f;
    if (w < 970) w = 970;                             // tingginya harus menutup layar
    const float h = w * 0.75f, x = logo - 0.085f * w;
    DrawImgCut((Img)(kImgPoster0 + i), x, -fminf(30, (h - 720) / 2), w, h, panelTop, panelTop - 46, a);
}
void PosterScreen(float panelTop, bool cycle, float a) {
    static int s_cur = -1, s_next = -1;
    static float s_since, s_mix;
    static unsigned s_last = ~0u - 5;
    if (s_cur < 0 || g_frame - s_last > 30) { // baru dibuka: mulai dari poster lain daripada terakhir
        double (*now)() = (double (*)())GameSym("_Z15OS_TimeAccuratev");
        const int seed = now ? (int)fmod(now() * 977, 7) : 2;
        s_cur = s_cur < 0 ? seed : (s_cur + 1 + seed % 6) % 7;
        s_next = -1; s_since = animTime; s_mix = 0;
        PosterDrop(s_cur, -1);
    }
    s_last = g_frame;
    if (cycle && g_cfg.posterTime > 0) {
        if (s_next < 0 && animTime - s_since > g_cfg.posterTime) { s_next = (s_cur + 1) % 7; s_since = animTime; ImgReady((Img)(kImgPoster0 + s_next)); }
        else if (s_next >= 0) {
            s_mix = (animTime - s_since) / 0.8f;
            if (s_mix >= 1) { s_cur = s_next; s_next = -1; s_mix = 0; s_since = animTime; PosterDrop(s_cur, -1); }
        }
    } else if (s_next >= 0) { s_cur = s_next; s_next = -1; s_mix = 0; }
    FillRect(0, 0, GfxWidth(), 720, C(kInk, a));
    Poster(s_cur, panelTop, a);
    if (s_next >= 0) Poster(s_next, panelTop, a * fminf(1, fmaxf(0, s_mix)));
    FillSlant(panelTop, panelTop + 10, 0, 720, 46, C(kGreen, a));
}

static int ItemIcon(const char* k) {
    static const struct { const char* key; int icon; } kIcons[] = {{"FEP_STG", kImgPlay}, {"FEP_OPT", kImgSettings}, {"FEP_QUI", kImgQuit}, {"FEP_RES", kImgResume},
        {"FEH_STA", kImgStats}, {"FEH_BRI", kImgBriefs}, {"FET_LG", kImgSave}, {"FES_DEL", kImgDelete}, {"FEC_RED", kImgControls}, {"FEH_LOA", kImgSettings},
        {"FEO_DIS", kImgDisplay}, {"FEO_AUD", kImgAudio}, {"FEO_LAN", kImgLanguage}};
    for (auto& i : kIcons) if (KeyIs(k, i.key)) return i.icon;
    return -1;
}
static void DrawScreen(uint8_t* s, Kind k) {
    const float a = Appear(s);
    int map[kMaxItems];
    const int vn = Visible(s, map);
    s_layout = Arrange(k, vn);
    Layout& l = s_layout;
    l.back = l.poster && InGameTitle(s);
    if (l.poster) PosterScreen(kPanelTop, true, 1);
    else { Backdrop(); Bar b; ListBar(k, b); BarDraw(b, s_pressed == -1 && s_hover == -1 ? (int)kBarBack : (int)kBarNone, 1); }
    if (l.back) {
        const bool held = s_pressed == -1 && s_hover == -1;
        const Pt p[4] = {{0, 0}, {126, 0}, {112, kBarH}, {0, kBarH}};
        FillPoly(p, 4, C(held ? kActHeld : kAct));
        DrawImg(kImgResume, 32, 16, 54, 54);
    }
    const int sel = VisibleOf(map, vn, Selected(s));
    const bool touchHeld = s_hover >= 0 && s_hover == s_pressed;
    char text[96];
    for (int i = 0; i < l.count && i < vn; i++) {
        const float cy = l.top + l.step * (i + 0.5f), q = l.h / 80;
        const bool lit = touchHeld ? i == s_hover : i == sel;
        const char* key = Items(s)[map[i]].key;
        Label(key, text, sizeof text, true);
        const int icon = ItemIcon(key);
        const float bob = lit ? sinf(animTime * 4) * 2 : 0;
        if (lit) DrawImg(kImgSelector, 14 + bob, cy - 40 * q, 40 * q, 80 * q, a);
        if (icon >= 0) DrawImg((Img)icon, 62, cy - 25 * q, 50 * q, 50 * q, a * (lit ? 1 : 0.7f));
        const float x = icon >= 0 ? 130 : 66, room = (l.poster ? kPanelTop - 46 * cy / 720 : 900) - 12 - x;
        const float z = FitSize(kFontPrice, text, 60 * q, room, 24);
        Fit(text, kFontPrice, z, room);
        DrawText(kFontPrice, text, x, cy + 2, z, C(lit ? kGreen : 0xDFE3DA, a));
    }
}

unsigned g_frame;

static void Render_Hook(uint8_t* m) {
    g_frame++;
    uint8_t* s = Top();
    static double (*s_clock)() = (double (*)())GameSym("_Z15OS_TimeAccuratev");
    static double s_lastMenu;
    if (s && s_clock) {
        const double now = s_clock();
        if (now - s_lastMenu > 0.3 && HubIs(s) && Appear(s) < 0.4f) HubForget();
        s_lastMenu = now;
    }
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
