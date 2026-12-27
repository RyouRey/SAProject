// Isi pengaturan: Game, Display, Audio, Controls, Language (turunan SelectScreen di game).
// Tata letak: daftar kategori di kiri (dari layar Options), panel baris pengaturan di kanan.
//
// Logika tetap milik game: SelectScreen::Update memilih baris dari sentuhan, lalu HandleInput
// baris itu mengubah nilai, menyimpan, dan menerapkan efeknya (audio, tata letak tombol, radio).
// Supaya sentuhan game cocok dengan tampilan baru, fungsi ukuran layar (GetMenuLeft, GetStartY,
// GetYSize, ...) diganti agar mengembalikan posisi baris yang kita gambar, dan posisi slider
// serta pita stasiun radio ditulis ke baris tiap frame (biasanya ditulis oleh Render game).
#include "ui.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

using namespace ui;

// dari menu.cpp
bool FlowIsSettings(uint8_t* s);
int  FlowCount(uint8_t* s);
int  FlowSelected(uint8_t* s);
const char* FlowKey(uint8_t* s, int i);
void FlowRun(uint8_t* s, int i);

// ---- Alamat di libGTASA.so 2.10 arm64 ----
static const uint32_t kScreenVt[] = {0x825C00, 0x825FE8, 0x8260A0, 0x826158, 0x826268}; // Controls, Game, Display, Audio, Language
static const uint32_t kSelAction = 0x825F38, kSelSetting = 0x825F90, kSelRadio = 0x826210;

static const int kSettingCount = 37;       // milik game; nomor di atasnya dari mod lain (SAUtils)
static const uint32_t kSettingsGot = 0x851498; // tabel yang sedang dipakai game: SAUtils memindahkannya

static Setting* s_settings;
static const uint16_t* (*s_stationName)(void*, signed char);
static void* s_radio;
static bool s_installed;

// ---- Membaca layar dan baris ----
static uintptr_t Vt(void* p) { return *(uintptr_t*)p - GameBase(); }
static int Rows(uint8_t* s) { int n = *(int*)(s + 0x24); return n < 0 ? 0 : n > 2000 ? 2000 : n; }
static uint8_t* Row(uint8_t* s, int i) { return (*(uint8_t***)(s + 0x28))[i]; }
static int& RowSelected(uint8_t* s) { return *(int*)(s + 0x40); }
static const uint16_t* RowTitle(uint8_t* r) { return (*(const uint16_t* (***)(uint8_t*))r)[5](r); }
static void RowInput(uint8_t* r, uint8_t* s) { (*(void (***)(uint8_t*, uint8_t*, float))r)[6](r, s, 0); }
static Setting* RowSetting(uint8_t* r) {
    const uintptr_t vt = Vt(r);
    if (vt != kSelSetting && vt != kSelRadio) return nullptr;
    const int i = *(int*)(r + 0x10);
    Setting* table = (Setting*)GotFunc(kSettingsGot, s_settings);
    return i >= 0 && i < (table == s_settings ? kSettingCount : 4096) ? &table[i] : nullptr;
}
static bool FromMod(uint8_t* r);
static float SliderEnd(uint8_t* r, float right) { return right - (FromMod(r) ? 150 : 92); } // teks nilai mod lebih panjang
static bool FromMod(uint8_t* r) { return RowSetting(r) && *(int*)(r + 0x10) >= kSettingCount; }

enum RowKind { kRowOther, kRowAction, kRowList, kRowToggle, kRowSlider, kRowRadio };
// 1 = nyala, 0 = mati, -1 = bukan keduanya. Mod lain menulis teksnya sendiri ("Yes", "disabled", "~r~OFF").
static int OnOff(const char* k) {
    static const char* const kOn[] = {"fem_on", "on", "yes", "fem_yes", "enabled", "enable", "true", "ya", "aktif", "nyala"};
    static const char* const kOff[] = {"fem_off", "off", "no", "fem_no", "disabled", "disable", "false", "tidak", "nonaktif", "mati"};
    if (!k) return -1;
    char t[12];
    size_t n = 0;
    for (bool skip = false; *k; k++) {
        if (*k == '~') { skip = !skip; continue; }
        if (skip || (*k == ' ' && !n)) continue;
        if (n + 1 >= sizeof t) return -1;
        t[n++] = *k >= 'A' && *k <= 'Z' ? *k + 32 : *k;
    }
    while (n && t[n - 1] == ' ') n--;
    t[n] = 0;
    for (const char* w : kOn) if (!strcmp(t, w)) return 1;
    for (const char* w : kOff) if (!strcmp(t, w)) return 0;
    return -1;
}
static RowKind KindOfRow(uint8_t* r, Setting** out) {
    *out = nullptr;
    const uintptr_t vt = Vt(r);
    if (vt == kSelAction) return kRowAction;
    Setting* st = RowSetting(r);
    if (!st) return kRowOther;
    *out = st;
    if (vt == kSelRadio) return kRowRadio;
    if (st->type == 1 && st->max > st->min) return kRowSlider;
    if (st->type != 0) return kRowOther;
    if (st->max - st->min == 1 && st->names) {
        const int a = OnOff(st->names[0]), b = OnOff(st->names[1]);
        if (a >= 0 && b >= 0 && a != b) return kRowToggle;
    }
    return kRowList;
}
static void ValueText(uint8_t* r, Setting* st, RowKind k, char* out, size_t n) {
    out[0] = 0;
    if (k == kRowRadio) {
        if (s_stationName && s_radio) LabelW(s_stationName(s_radio, (signed char)st->value), out, n, false);
        if (!out[0]) snprintf(out, n, "%d", st->value);
        return;
    }
    const int i = st->value - st->min;
    if (st->names && i >= 0 && i <= st->max - st->min && st->names[i]) Label(st->names[i], out, n, false);
    else snprintf(out, n, "%d", st->value);
    (void)r;
}

// ---- Tata letak (satuan desain, tinggi layar 720): SLayout di ui.h ----
// Geseran daftar baris (layar mod bisa berisi puluhan baris) dan daftar kiri
static float s_rowScroll, s_sideScroll;
static uint8_t* s_rowScreen;
static const float kRowMax = 78, kRowMin = 58, kRowScrolled = 66, kSideMin = 60;

// s = layar isi (untuk tahu kategorinya sendiri) atau nullptr bila parent sendiri yang digambar.
static SLayout Arrange(uint8_t* s, uint8_t* parent, int rows, int current = -1000) {
    SLayout l = {};
    const float W = GfxWidth();
    l.hub = HubIs(parent);
    l.parent = l.hub || FlowIsSettings(parent) ? parent : nullptr;
    l.sideCurrent = l.hub ? (s ? HubIndexOfScreen(s) : HubCurrent()) : l.parent ? FlowSelected(l.parent) : -1;
    if (current == -1000) current = l.sideCurrent;
    ui::Side& d = l.side;
    d.current = current;
    if (l.hub) {
        // di pause daftar kiri hanya untuk halaman Options; layar isi selalu milik Options
        if (s || HubIsOption(current)) { d.first = 0; while (!HubIsOption(d.first)) d.first++; while (HubIsOption(d.first + d.count)) d.count++; }
    } else if (l.parent) d.count = FlowCount(l.parent);
    d.view0 = kBarH + 22; d.view1 = 706;
    if (d.count) {
        d.step = fminf(92, (d.view1 - d.view0) / d.count);
        if (d.step < kSideMin) d.step = kSideMin;
        d.max = d.count * d.step - (d.view1 - d.view0);
        if (d.max < 1) d.max = 0;
        d.h = fminf(80, d.step - 6);
        d.top = d.view0 + 8 * (d.max == 0) - fminf(s_sideScroll, d.max);
    }
    l.rows = rows;
    l.rowX = d.count ? kSideW + 52 : 60;
    l.rowW = W - 40 - l.rowX;
    l.rowView0 = kBarH + 14; l.rowView1 = 708;
    l.valX1 = l.rowX + l.rowW;
    l.valX0 = l.valX1 - fminf(592, l.rowW * 0.5f);
    l.bigRow = -1;
    for (int i = 0; s && i < rows; i++) if (Vt(Row(s, i)) == kSelRadio) { l.bigRow = i; break; }
    const float cell = fminf(128, l.rowW * 0.66f / 6);
    l.bigH = 2 * cell + 14;
    const float avail = l.rowView1 - l.rowView0;
    const int flat = rows - (l.bigRow >= 0 ? 1 : 0);
    const float room = avail - (l.bigRow >= 0 ? l.bigH : 0);
    l.rowH = flat > 0 ? fminf(kRowMax, room / flat) : kRowMax;
    if (l.rowH < kRowMin) l.rowH = kRowScrolled; // tidak muat: digeser, bukan dikecilkan sampai sulit ditekan
    l.rowMax = flat * l.rowH + (l.bigRow >= 0 ? l.bigH : 0) - avail;
    if (l.rowMax < 1) l.rowMax = 0;
    l.rowTop = l.rowView0 - (s && s == s_rowScreen ? fminf(s_rowScroll, l.rowMax) : 0);
    return l;
}
SLayout PanelLayout(uint8_t* parent, int current) { return Arrange(nullptr, parent, 0, current); }
static int RowAt(const SLayout& l, float y) {
    for (int i = 0; i < l.rows; i++) if (y >= RowY(l, i) && y < RowY(l, i) + RowH(l, i)) return i;
    return -1;
}
void SideLabel(const SLayout& l, int i, char* out, size_t n) {
    out[0] = 0;
    if (l.hub) { HubLabel(i, out, n); return; }
    if (!l.parent || i < 0 || i >= FlowCount(l.parent)) return;
    // nama pendek milik game: Display, bukan Display Setup
    const char* k = FlowKey(l.parent, i);
    static const char* const kShort[][2] = {{"FEO_DIS", "FEH_DIS"}, {"FEO_AUD", "FEH_AUD"}, {"FEO_LAN", "FEH_LAN"}};
    for (auto& p : kShort) if (k && !strcmp(k, p[0])) { Label(p[1], out, n, false); if (out[0] && strcmp(out, p[1])) return; }
    Label(k, out, n, false);
    if (!strcmp(out, "Redefine Controls")) snprintf(out, n, "Controls");
}
int SideIcon(const SLayout& l, int i) {
    static const int kIcons[5] = {kImgControls, kImgSettings, kImgDisplay, kImgAudio, kImgLanguage};
    const int k = i - l.side.first;
    return k >= 0 && k < 5 ? kIcons[k] : kImgBriefs; // selebihnya milik mod lain
}
void PanelBar(const SLayout& l, int current, ui::Bar& b) {
    char t[48];
    b = {};
    BarAdd(b, kBarBack, "", l.hub ? kImgResume : kImgArrow, true, false); // di pause = lanjut main
    if (l.hub) {
        b.stretch = true;
        for (int k = 0; k < 4; k++) { const int pos = HubPosOf(k); HubLabel(pos, t, sizeof t); BarAdd(b, pos, t, -1, false, pos == current); }
        Label("FEP_OPT", t, sizeof t, false);
        BarAdd(b, kBarOptions, t[0] ? t : "Options", -1, false, HubIsOption(current));
        BarAdd(b, HubPosOf(4), "", kImgQuit, true, false);
    } else {
        Label("FEP_OPT", t, sizeof t, false);
        BarAdd(b, kBarNone, t[0] ? t : "Options", -1, false, true);
    }
    BarLayout(b);
}
int SettingsScreenIndex(uint8_t* s) {
    if (!s) return -1;
    const uintptr_t vt = Vt(s);
    for (int i = 0; i < 5; i++)
        if (vt == kScreenVt[i]) {
            // SAUtils membuat layarnya sendiri dengan vtable DisplayScreen; judulnya bukan milik game
            const char* title = *(const char**)(s + 0x18);
            return i == 2 && title && strcmp(title, "FEH_DIS") ? 5 : i;
        }
    return -1;
}
static SLayout ArrangeFor(uint8_t* s) { return Arrange(s, Below(), Rows(s)); }

// Bagian yang bisa diketuk selain baris (baris ditangani game)
enum Target { kTNone, kTBack, kTSide, kTPrev, kTRadio, kTDead };
struct Hit { Target t; int i; bool operator==(const Hit& o) const { return t == o.t && i == o.i; } };
static float RadioCell(const SLayout& l) { return (l.bigH - 14) / 2; }
static int RadioCount(Setting* st);
static Hit HitOwn(const SLayout& l, uint8_t* s, float x, float y) {
    if (y <= kBarH) {
        Bar b;
        PanelBar(l, l.sideCurrent, b);
        const int id = BarHit(b, x, y);
        if (id == kBarBack) return {kTBack, 0};
        if (id == kBarOptions) return HubIsOption(l.sideCurrent) ? Hit{kTDead, 0} : Hit{kTSide, HubOptionsPos()};
        return id >= 0 ? Hit{kTSide, id} : Hit{kTDead, 0};
    }
    const ui::Side& d = l.side;
    if (d.count && x < kSideW + 20) {
        const int i = (int)floorf((y - d.top) / d.step);
        return i >= 0 && i < d.count && y >= d.view0 - 4 && y <= d.view1 + 6 ? Hit{kTSide, d.first + i} : Hit{kTDead, 0};
    }
    if (!s || y < l.rowView0 || y > l.rowView1) return {kTNone, 0};
    const int i = RowAt(l, y);
    Setting* st;
    if (i < 0) return {kTNone, 0};
    const RowKind k = KindOfRow(Row(s, i), &st);
    // panah kiri pada baris pilihan: nilai mundur (game sendiri hanya maju saat diketuk)
    if (k == kRowList && x >= l.valX0 - 30 && x <= l.valX0 + 70) return {kTPrev, i};
    if (k == kRowRadio) {
        const float c = RadioCell(l), gx = x - (l.valX1 - 6 * c), gy = y - (RowY(l, i) + 7);
        const int col = (int)floorf(gx / c), row = (int)floorf(gy / c), n = row * 6 + col + 1;
        if (gx >= 0 && col < 6 && row >= 0 && row < 2 && n <= RadioCount(st)) return {kTRadio, n};
        return {kTDead, 0};
    }
    return {kTNone, 0};
}

// ---- Pindah kategori lewat daftar samping ----
// Layar sekarang ditutup lewat OnBack (game memprosesnya sesudah memudar), lalu saat layar Options
// kembali di atas, fungsi item kategori yang dipilih dijalankan seperti ketukan biasa.
static uint8_t* s_switchParent;
static int s_switchTo = -1;
static float s_switchTime;

bool SettingsActive(uint8_t* s) {
    if (!s_installed || !s) return false;
    const uintptr_t vt = Vt(s);
    for (uint32_t v : kScreenVt) if (vt == v) return *(void**)(s + 0x28) != nullptr || Rows(s) == 0;
    return false;
}
bool SettingsMorph(uint8_t* s) {
    if (!s_switchParent) return false;
    if (s != s_switchParent || animTime - s_switchTime > 1.5f) { s_switchParent = nullptr; s_switchTo = -1; return false; }
    return true;
}
// Layar Options tidak pernah diam sendiri: datang dari menu -> langsung buka kategori yang disorot;
// kembali dari kategori (tombol kembali layar atau tombol back HP) -> langsung keluar ke menu.
static uint8_t* s_fromCategory; // layar Options milik kategori yang terakhir tampil
static uint8_t* s_optSeen;      // layar Options yang sudah diurus selama berada di atas
static uint8_t* s_exiting;      // layar Options yang sedang ditutup
bool SettingsAuto(uint8_t* s) {
    if (!s_installed || s_optSeen == s) return false;
    s_optSeen = s;
    if (s_switchParent == s) return false; // pindah kategori lewat daftar samping
    if (s_fromCategory == s) {
        s_fromCategory = nullptr;
        if (!CanGoBack(s)) return false;
        s_exiting = s;
        OnBack(s);
        return true;
    }
    const int n = FlowCount(s);
    if (n <= 0) return false;
    int to = FlowSelected(s);
    if (to < 0 || to >= n) to = 0;
    s_switchParent = s; s_switchTo = to; s_switchTime = animTime;
    return false; // SettingsSwitch menjalankannya di frame yang sama
}
void SettingsAutoReset() { s_optSeen = s_fromCategory = s_exiting = nullptr; }
bool SettingsSwitch(uint8_t* s) {
    if (!s_switchParent || s != s_switchParent || s_switchTo < 0) return false;
    const int to = s_switchTo;
    s_switchTo = -1; // bingkai tetap tampil sampai layar baru muncul
    if (to >= FlowCount(s)) { s_switchParent = nullptr; return false; }
    FlowRun(s, to);
    return true;
}

int SettingsTakeSwitch(uint8_t* parent) {
    if (!s_switchParent || s_switchParent != parent || s_switchTo < 0) return -1;
    const int to = s_switchTo;
    s_switchTo = -1; // s_switchParent tetap: bingkai utuh sampai layar baru muncul
    return to;
}
int SettingsPeekSwitch(uint8_t* parent) { return s_switchParent && s_switchParent == parent ? s_switchTo : -1; }
void SettingsClearSwitch() { s_switchParent = nullptr; s_switchTo = -1; }
bool SettingsTakeReturn(uint8_t* parent) {
    if (!parent || s_fromCategory != parent) return false;
    s_fromCategory = nullptr;
    return true;
}

// ---- Fungsi ukuran pengganti (dipanggil SelectScreen::Update), satuan menu ----
static float (*o_left)(uint8_t*), (*o_right)(uint8_t*), (*o_scroll)(uint8_t*), (*o_startY)(uint8_t*), (*o_endY)(uint8_t*);
static float (*o_ySize)(uint8_t*, int);
struct Rect4 { float a, b, c, d; };
static Rect4 (*o_scissor)(uint8_t*);
static bool (*o_scrolling)(uint8_t*);
static void (*o_update)(uint8_t*, float), (*o_updateAudio)(uint8_t*, float);

static bool Own(uint8_t* s) { return SettingsActive(s) && GfxMeasure(); }
static float G_Left(uint8_t* s) { if (!Own(s)) return o_left(s); SLayout l = ArrangeFor(s); return MenuX(l.rowX); }
static float G_Right(uint8_t* s) { if (!Own(s)) return o_right(s); SLayout l = ArrangeFor(s); return MenuX(l.rowX + l.rowW); }
static float G_Scroll(uint8_t* s) { return Own(s) ? 0 : o_scroll(s); }
static float G_StartY(uint8_t* s) { if (!Own(s)) return o_startY(s); SLayout l = ArrangeFor(s); return MenuY(l.rowTop); }
static float G_YSize(uint8_t* s, int i) { if (!Own(s)) return o_ySize(s, i); SLayout l = ArrangeFor(s); return MenuY(RowH(l, i)); }
// baris terakhir kadang ditaruh game di EndY - 1.5 baris: dibuat sama dengan urutan biasa
static float G_EndY(uint8_t* s) { if (!Own(s)) return o_endY(s); SLayout l = ArrangeFor(s); return MenuY(RowY(l, l.rows) + 0.5f * l.rowH); }
static Rect4 G_Scissor(uint8_t* s) { if (!Own(s)) return o_scissor(s); return {0, 0, 0, 0}; }
static bool s_noPick; // daftar sedang/baru digeser, atau jari di luar daftar: tidak ada baris yang disorot
static bool G_Scrolling(uint8_t* s) { return Own(s) ? s_noPick : o_scrolling(s); }

// Posisi slider dan pita radio pada tiap baris (satuan menu), dipakai HandleInput game
static void WriteRowRects(uint8_t* s, const SLayout& l) {
    for (int i = 0; i < l.rows; i++) {
        uint8_t* r = Row(s, i);
        Setting* st;
        const RowKind k = KindOfRow(r, &st);
        const float y0 = RowY(l, i);
        if (k == kRowSlider) {
            float* p = (float*)(r + 0x18);
            p[0] = MenuX(l.valX0);
            p[1] = MenuX(SliderEnd(r, l.valX1));
        } else if (k == kRowRadio) {
            // Game membagi pita menjadi 12 bagian mendatar: bagian ke-k = stasiun k. Logo kita dua baris, jadi pita
            // ditaruh di luar layar dan baru dipindah tepat ke bawah jari saat sebuah logo dilepas (RadioTap).
            float* p = (float*)(r + 0x88);
            p[0] = -9000; p[1] = MenuY(y0); p[2] = -8000; p[3] = MenuY(y0 + l.bigH);
        }
    }
}
static void (*s_retune)(void*, signed char);
static void* s_audioEngine;
// 12 = User Track Player: dimatikan game di Android, hidup bila LimitAdjustment memasang Mixtape (namanya jadi "Mixtape")
static int RadioCount(Setting* st) {
    if (!st || st->max < 12 || !s_stationName || !s_radio || !s_retune) return 11;
    char t[32];
    LabelW(s_stationName(s_radio, 12), t, sizeof t, false);
    return !strcmp(t, "Mixtape") ? 12 : 11;
}
static void RadioTap(uint8_t* r, Setting* st, int station, float menuX) {
    if (station == st->value) return;
    if (station >= 12) { st->value = 12; s_retune(s_audioEngine, 12); return; } // game mengabaikan bagian ke-12
    float* p = (float*)(r + 0x88);
    p[0] = menuX - (station - 0.5f) * 10; // jari jatuh di tengah bagian stasiun itu
    p[2] = p[0] + 120;
}

// ---- Geser ----
bool SideDrag(const SLayout& l, int st, float x, float y) {
    static bool s_down, s_drag;
    static float s_y0, s_at;
    if (st == 2) {
        s_drag = false;
        s_down = l.side.max > 0 && x < kSideW + 20 && y > kBarH;
        s_sideScroll = fminf(s_sideScroll, l.side.max);
        s_y0 = y; s_at = s_sideScroll;
        return false;
    }
    if (st == 3 && s_down) {
        if (fabsf(y - s_y0) > 12) s_drag = true;
        if (s_drag) s_sideScroll = fmaxf(0, fminf(l.side.max, s_at - (y - s_y0)));
        return s_drag;
    }
    const bool was = s_drag;
    if (st != 3) s_down = s_drag = false;
    return was;
}

static bool s_rowDown, s_rowDrag;
static float s_rowY0, s_rowAt, s_rowLastY, s_rowVel;
static bool Sliding(uint8_t* s) {
    const int i = RowSelected(s);
    Setting* st;
    return i >= 0 && i < Rows(s) && KindOfRow(Row(s, i), &st) == kRowSlider && Row(s, i)[0x20];
}
// true = jari menggeser daftar, bukan memilih baris
static bool RowDrag(uint8_t* s, const SLayout& l, float dt) {
    if (s != s_rowScreen || *(float*)(s + 0x10) <= 0) { // layar baru (alamatnya bisa sama dengan yang lama)
        s_rowScreen = s; s_rowScroll = s_rowVel = 0; s_rowDown = s_rowDrag = s_noPick = false;
    }
    if (l.rowMax <= 0) { s_rowScroll = 0; s_noPick = false; return false; }
    dt = dt > 0 && dt < 0.1f ? dt : 0.033f;
    if (!TouchMode()) { // controller: baris terpilih selalu terlihat
        const int i = RowSelected(s);
        s_noPick = false; s_rowVel = 0;
        if (i >= 0) { const float at = RowY(l, i) - l.rowTop; s_rowScroll = fmaxf(at + RowH(l, i) - (l.rowView1 - l.rowView0), fminf(at, s_rowScroll)); }
        return false;
    }
    const int f = Finger(), st = FingerState(f);
    float x, y;
    FingerDesign(f, &x, &y);
    const bool inside = x > l.rowX - 30 && y >= l.rowView0 && y <= l.rowView1;
    if (st == 2) {
        s_rowDown = inside; s_rowDrag = false; s_noPick = !inside;
        s_rowY0 = s_rowLastY = y; s_rowAt = s_rowScroll = fminf(s_rowScroll, l.rowMax); s_rowVel = 0;
    } else if (st == 3) {
        if (s_rowDown && !s_rowDrag && fabsf(y - s_rowY0) > 12) {
            if (Sliding(s)) s_rowDown = false; // slider sedang ditarik
            else { s_rowDrag = s_noPick = true; RowSelected(s) = -1; }
        }
        if (s_rowDrag) {
            s_rowScroll = fmaxf(0, fminf(l.rowMax, s_rowAt - (y - s_rowY0)));
            s_rowVel += ((s_rowLastY - y) / dt - s_rowVel) * 0.5f;
        }
        s_rowLastY = y;
    } else {
        const bool was = s_rowDrag;
        s_rowDown = s_rowDrag = false;
        if (was && st == 0) FingerSetState(f, 1); // lepas jari ini bukan ketukan
        if (!was && st == 0 && !inside && !Sliding(s)) s_noPick = true;
        s_rowScroll = fmaxf(0, fminf(l.rowMax, s_rowScroll + s_rowVel * dt)); // meluncur lalu berhenti
        s_rowVel *= fmaxf(0, 1 - 5 * dt);
        if (fabsf(s_rowVel) < 8) s_rowVel = 0;
        return was;
    }
    return s_rowDrag;
}

// ---- Sentuhan milik kita: tombol kembali, kategori, panah mundur ----
static Hit s_sPress, s_sHover;
static uint8_t* s_sTouchScreen;

static bool OwnTouch(uint8_t* s, const SLayout& l) {
    if (s != s_sTouchScreen) { s_sTouchScreen = s; s_sPress = s_sHover = {kTNone, 0}; }
    const int f = Finger(), st = FingerState(f);
    float x, y;
    FingerDesign(f, &x, &y);
    if (SideDrag(l, st, x, y)) { s_sPress = s_sHover = {kTNone, 0}; return false; }
    const Hit h = HitOwn(l, s, x, y);
    if (st == 2) { s_sPress = s_sHover = h; ForgetPressTime(f); return false; }
    if (st == 3) { if (s_sPress.t != kTNone) ForgetPressTime(f); s_sHover = h; return false; }
    const Hit was = s_sPress;
    s_sPress = s_sHover = {kTNone, 0};
    if (st != 0 || was.t == kTNone || !(h == was)) return false;
    switch (was.t) {
    case kTBack:
        if (!CanGoBack(s)) return false;
        Sound(2);
        OnBack(s);
        return true;
    case kTRadio: {
        Setting* sett;
        const int i = l.bigRow;
        if (i < 0 || i != RowSelected(s) || KindOfRow(Row(s, i), &sett) != kRowRadio) return false;
        Sound(1);
        RadioTap(Row(s, i), sett, was.i, *(float*)(menu + 0x90 + 8 * f));
        return false; // game membaca lepasnya jari dan memindah stasiun
    }
    case kTSide:
        if (was.i == l.sideCurrent || !CanGoBack(s)) return false;
        Sound(1);
        s_switchParent = l.parent; s_switchTo = was.i; s_switchTime = animTime;
        OnBack(s);
        return true;
    case kTPrev: {
        // HandleInput game memajukan nilai satu langkah (memutar ke awal); n-1 langkah = mundur satu.
        // Efek pengaturan (audio, tombol, dll) diterapkan oleh game sendiri.
        Setting* sett;
        if (was.i != RowSelected(s) || KindOfRow(Row(s, was.i), &sett) != kRowList) return false;
        if (FromMod(Row(s, was.i))) { // milik mod lain: game tidak punya efek tambahan, nilainya cukup ditulis
            sett->value = sett->value <= sett->min || sett->value > sett->max ? sett->max : sett->value - 1;
            Sound(1);
            FingerSetState(f, 1);
            return false;
        }
        const int steps = sett->max - sett->min;
        for (int k = 0; k < steps; k++) RowInput(Row(s, was.i), s);
        FingerSetState(f, 1); // lepasnya sudah dipakai: game tidak memajukan lagi
        return false;
    }
    default: return false;
    }
}

static void SUpdate_Hook(uint8_t* s, float dt) {
    void (*orig)(uint8_t*, float) = Vt(s) == 0x826158 ? o_updateAudio : o_update;
    if (!SettingsActive(s) || s != Top() || !GfxMeasure()) { orig(s, dt); return; }
    animTime += dt > 0 && dt < 1 ? dt : 0;
    if (s_switchParent && s_switchTo < 0) s_switchParent = nullptr; // perpindahan kategori selesai
    if (RowDrag(s, ArrangeFor(s), dt)) s_sPress = s_sHover = {kTNone, 0};
    const SLayout l = ArrangeFor(s);
    s_fromCategory = l.parent; s_optSeen = s_exiting = nullptr;
    WriteRowRects(s, l);
    if (TouchMode() && OwnTouch(s, l)) return;
    orig(s, dt);
    WriteRowRects(s, l);
}

// ---- Gambar ----
static void DrawSide(const SLayout& l, float a, int held) {
    const ui::Side& d = l.side;
    char text[64];
    // kategori yang baru dibuka digeser sampai terlihat
    static int s_seen = -1;
    if (d.max > 0 && d.current != s_seen && d.current >= d.first) {
        const float view = d.view1 - d.view0, at = (d.current - d.first) * d.step;
        s_sideScroll = fmaxf(0, fminf(d.max, fmaxf(at + d.step - view, fminf(at, s_sideScroll))));
    }
    s_seen = d.current;
    const float top = d.max > 0 ? d.view0 - fminf(s_sideScroll, d.max) : d.top;
    for (int i = 0; i < d.count; i++) {
        const float y = top + i * d.step, fa = d.max > 0 ? a * EdgeFade(y, d.h, d.view0 - 1, d.view1 + 1) : a;
        if (fa <= 0.01f) continue;
        SideLabel(l, d.first + i, text, sizeof text);
        SideRow(y, d.h, text, SideIcon(l, d.first + i), d.first + i == d.current, held == d.first + i, fa);
    }
    ScrollBar(kSideW + 14, d.view0, d.view1, d.view0 - top, d.max, a);
}

// Sebagian teks game semuanya huruf besar (FRAME LIMITER, JAPANESE): disamakan dengan baris lain
void TitleCase(char* t) {
    int letters = 0;
    for (const char* p = t; *p; p++) {
        if (*p >= 'a' && *p <= 'z') return;
        if (*p >= 'A' && *p <= 'Z') letters++;
    }
    if (letters < 4) return; // singkatan pendek (SFX, HUD) dibiarkan
    bool start = true;
    for (char* p = t; *p; p++) {
        if (*p >= 'A' && *p <= 'Z' && !start) *p += 32;
        start = *p == ' ' || *p == '-' || *p == '/' || *p == '(';
    }
}

float FitSize(FontId f, const char* text, float size, float maxW, float minSize) {
    const float w = TextWidth(f, text, size);
    return w > maxW ? fmaxf(minSize, size * maxW / w) : size;
}
void Fit(char* text, FontId f, float size, float maxW) {
    size_t n = strlen(text);
    if (TextWidth(f, text, size) <= maxW + 0.5f) return;
    for (n = n > 3 ? n - 3 : 0; n > 0; n--) { // hasilnya tidak pernah lebih panjang dari teks asal
        memcpy(text + n, "...", 4);
        if (TextWidth(f, text, size) <= maxW + 0.5f) return;
    }
}

static void DrawRow(uint8_t* s, const SLayout& l, int i, float a) {
    uint8_t* r = Row(s, i);
    Setting* st;
    const RowKind k = KindOfRow(r, &st);
    const float y0 = RowY(l, i), h = RowH(l, i), cy = y0 + l.rowH / 2;
    const bool sel = RowSelected(s) == i;
    const float z = fminf(42, l.rowH * 0.56f);
    if (sel) FillRect(l.rowX - 20, y0 + 1, l.rowW + 34, h - 3, C(kSelBg, 0.75f * a));
    if (i + 1 < l.rows || l.rowMax <= 0) FillRect(l.rowX, y0 + h - 1.5f, l.rowW, 1.5f, C(kLine, a));
    char title[96], value[96];
    LabelW(RowTitle(r), title, sizeof title, false);
    TitleCase(title);
    const float labelMax = (k == kRowAction || k == kRowOther ? l.valX1 - 40 : k == kRowRadio ? l.valX1 - 6 * RadioCell(l) - 20 : l.valX0 - 40) - l.rowX;
    const float tz = FitSize(kFontBody, title, z, labelMax, z * 0.72f);
    Fit(title, kFontBody, tz, labelMax);
    DrawText(kFontBody, title, l.rowX, cy, tz, C(sel ? kWhite : kText, a));

    const float vx0 = l.valX0, vx1 = l.valX1, vcx = (vx0 + vx1) / 2;
    switch (k) {
    case kRowList: case kRowToggle: {
        const bool held = s_sPress.t == kTPrev && s_sPress.i == i && s_sHover == s_sPress;
        Arrow(vx0 + 13, cy, z * (held ? 0.92f : 0.72f), false, a);
        Arrow(vx1 - 13, cy, z * 0.72f, true, a);
        ValueText(r, st, k, value, sizeof value);
        TitleCase(value);
        const float vz = FitSize(kFontBody, value, z, vx1 - vx0 - 80, z * 0.7f);
        Fit(value, kFontBody, vz, vx1 - vx0 - 80);
        DrawText(kFontBody, value, vcx, cy, vz, C(kGreen, a), kCenter);
        break;
    }
    case kRowSlider: {
        const float f = (float)(st->value - st->min) / (float)(st->max - st->min);
        const float t1 = SliderEnd(r, vx1);
        Slider(vx0, cy, t1 - vx0, f, a);
        const bool mod = FromMod(r);
        if (!mod) snprintf(value, sizeof value, "%d", (int)((f < 0 ? 0 : f > 1 ? 1 : f) * 100 + 0.5f));
        else if (!ModSliderText(r, s, value, sizeof value)) snprintf(value, sizeof value, "%d", st->value);
        // teks dari mod bisa lebih panjang dari angka ("1.50x", "Disabled"): dikecilkan supaya tidak menimpa slider
        const float room = vx1 - t1 - 30, vz = FitSize(kFontBody, value, z, room, z * 0.6f);
        Fit(value, kFontBody, vz, room + 4);
        DrawText(kFontBody, value, vx1, cy, vz, C(kGreen, a), kRight);
        break;
    }
    case kRowRadio: {
        ValueText(r, st, k, value, sizeof value);
        const float vz = FitSize(kFontPrice, value, 50, labelMax, 24);
        Fit(value, kFontPrice, vz, labelMax);
        DrawText(kFontPrice, value, l.rowX, cy + 54, vz, C(kGreen, a));
        const float c = RadioCell(l), gx = vx1 - 6 * c, gy = y0 + 7;
        const int n = RadioCount(st);
        for (int d = 0; d < n; d++) {
            const float x = gx + (d % 6) * c, y = gy + (d / 6) * c;
            const bool on = st->value == d + 1, held = s_sPress.t == kTRadio && s_sPress.i == d + 1 && s_sHover == s_sPress;
            if (on) FillRect(x - 1, y - 1, c + 2 - 4, c + 2 - 4, C(kGreen, a));
            DrawImg((Img)(kImgRadio1 + d), x + 3, y + 3, c - 10, c - 10, a, false, on || held ? C(kWhite) : C(0x9A9A9A));
        }
        break;
    }
    case kRowAction: Arrow(vx1 - 13, cy, z * 0.72f, true, a); break;
    default: break;
    }
}

int g_optionsHeld = -2; // item layar Options yang sedang ditahan (dari menu.cpp): -1 kembali, 0.. kategori

// Bingkai (latar, bar atas, daftar kiri) selalu utuh; hanya isi halaman yang memudar saat berpindah.
void PanelFrame(const SLayout& l, int current, int held, bool map, float a) {
    if (!map) Backdrop();
    Bar b;
    PanelBar(l, current, b);
    BarDraw(b, held == HubOptionsPos() && l.hub && !HubIsOption(current) ? (int)kBarOptions : held == -2 ? (int)kBarNone : held, a);
    if (l.side.count) DrawSide(l, a, held);
}

int PanelHit(const SLayout& l, float x, float y) {
    const Hit h = HitOwn(l, nullptr, x, y);
    return h.t == kTBack ? -1 : h.t == kTSide ? h.i : -2;
}

void SettingsDraw(uint8_t* s, bool options) {
    const uint8_t* parent = options ? s : Below();
    int current = -1000;
    if (s_switchParent && s_switchParent == parent && s_switchTo >= 0) current = s_switchTo; // sudah dituju: disorot sekarang juga
    const SLayout l = options ? Arrange(nullptr, s, 0, current) : Arrange(s, Below(), Rows(s), current);
    const float a = Appear(s);
    const int held = options ? g_optionsHeld : s_sPress.t == kTNone || !(s_sHover == s_sPress) ? -2 : s_sPress.t == kTBack ? -1 : s_sPress.t == kTSide ? s_sPress.i : -2;
    PanelFrame(l, l.side.current, held, false, 1);
    if (options) return; // hanya terlihat sekejap di antara dua kategori
    for (int i = 0; i < l.rows; i++) {
        const float fa = l.rowMax > 0 ? a * EdgeFade(RowY(l, i), RowH(l, i), l.rowView0 - 1, l.rowView1 + 1) : a;
        if (fa > 0.01f) DrawRow(s, l, i, fa);
    }
    ScrollBar(l.rowX + l.rowW + 18, l.rowView0, l.rowView1, l.rowView0 - l.rowTop, l.rowMax, a);
}

// Sentuhan di layar Options (dipanggil menu.cpp): -1 tombol kembali, 0.. kategori, -2 tidak kena
int SettingsOptionsHit(uint8_t* s, float x, float y) {
    const SLayout l = Arrange(nullptr, s, 0);
    const Hit h = HitOwn(l, nullptr, x, y);
    return h.t == kTBack ? -1 : h.t == kTSide ? h.i : -2;
}
bool SettingsOwnsOptions(uint8_t* s) { return s_installed && FlowIsSettings(s); }

bool SettingsInstall() {
    s_settings = (Setting*)GameSym("_ZN14MobileSettings8settingsE"); // tabel asli; dibaca lewat RowSetting
    if (!s_settings) { Log("GAGAL: simbol MobileSettings::settings tidak ada"); return false; }
    *(void**)&s_stationName = GameSym("_ZN20CAERadioTrackManager19GetRadioStationNameEa");
    s_radio = GameSym("AERadioTrackManager");
    *(void**)&s_retune = GameSym("_ZN12CAudioEngine11RetuneRadioEa");
    s_audioEngine = GameSym("AudioEngine");
    if (!s_audioEngine) s_retune = nullptr;

    // nomor slot vtable dan fungsi aslinya (sama untuk kelima layar, kecuali Update milik Audio)
    struct Slot { int index; uint32_t func; void* to; void** orig; };
    const Slot kSlots[] = {
        {2, 0x35B510, (void*)SUpdate_Hook, (void**)&o_update},
        {12, 0x35B8E8, (void*)G_Left, (void**)&o_left},
        {13, 0x35B8F4, (void*)G_Right, (void**)&o_right},
        {15, 0x35B954, (void*)G_Scroll, (void**)&o_scroll},
        {16, 0x35B95C, (void*)G_StartY, (void**)&o_startY},
        {17, 0x35B968, (void*)G_YSize, (void**)&o_ySize},
        {18, 0x35B9C8, (void*)G_EndY, (void**)&o_endY},
        {19, 0x35B9D4, (void*)G_Scissor, (void**)&o_scissor},
        {20, 0x35B9E8, (void*)G_Scrolling, (void**)&o_scrolling},
    };
    // cek semua dulu, baru pasang: separuh terpasang = sentuhan dan tampilan tidak cocok
    for (uint32_t vt : kScreenVt)
        for (const Slot& k : kSlots) {
            const uint32_t want = k.index == 2 && vt == 0x826158 ? 0x363B48 : k.func;
            if (*(uintptr_t*)(GameBase() + vt + 8 * k.index) != GameBase() + want) {
                Log("LEWATI isi pengaturan baru: vtable %X slot %d sudah diubah mod lain", vt, k.index);
                return false;
            }
        }
    for (uint32_t vt : kScreenVt)
        for (const Slot& k : kSlots) {
            const bool audioUpdate = k.index == 2 && vt == 0x826158;
            void* orig = nullptr;
            char name[64];
            snprintf(name, sizeof name, "vtable %X slot %d", vt, k.index);
            if (!HookSlot(name, vt + 8 * k.index, audioUpdate ? 0x363B48 : k.func, k.to, &orig)) return false;
            *(audioUpdate ? (void**)&o_updateAudio : k.orig) = orig;
        }
    s_installed = true;
    return true;
}
