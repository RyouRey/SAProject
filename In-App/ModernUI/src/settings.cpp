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

struct Setting { void* pad0; const char** names; int value, pad14, min, max, pad20, type; }; // MobileSettings::settings, 40 byte
static_assert(sizeof(Setting) == 40, "Setting");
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
static float SliderEnd(uint8_t* r, float right) { return right - (FromMod(r) ? 112 : 74); } // teks nilai mod lebih panjang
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
static bool ToggleOn(Setting* st) { const int i = st->value - st->min; return i >= 0 && i <= 1 && OnOff(st->names[i]) == 1; }
static void ValueText(uint8_t* r, Setting* st, RowKind k, char* out, size_t n) {
    out[0] = 0;
    if (k == kRowRadio) {
        if (s_stationName && s_radio) LabelW(s_stationName(s_radio, (signed char)st->value), out, n, true);
        if (!out[0]) snprintf(out, n, "%d", st->value);
        return;
    }
    const int i = st->value - st->min;
    if (st->names && i >= 0 && i <= st->max - st->min && st->names[i]) Label(st->names[i], out, n, true);
    else snprintf(out, n, "%d", st->value);
    (void)r;
}

// ---- Tata letak (satuan desain, tinggi layar 720): SLayout di ui.h ----
static const float kSBackY = 46, kSBackR = 26;
static float SBackX() { return SafeX() + 52; }

// Geseran daftar baris (layar mod bisa berisi puluhan baris) dan kolom kategori
static float s_rowScroll, s_sideScroll;
static uint8_t* s_rowScreen;
static const float kRowMin = 44, kRowScrolled = 48, kSideMin = 40;

// Tata letak penuh layar: kolom kategori di kiri (judul + daftar), panel isi sampai tepi kanan dan bawah.
// s = layar isi (untuk tahu kategorinya sendiri) atau nullptr bila parent sendiri yang digambar.
static SLayout Arrange(uint8_t* s, uint8_t* parent, int rows) {
    SLayout l = {};
    const float W = GfxWidth(), safe = SafeX();
    l.hub = HubIs(parent);
    l.parent = l.hub || FlowIsSettings(parent) ? parent : nullptr;
    l.sideCount = l.hub ? HubCount() : l.parent ? FlowCount(l.parent) : 0;
    l.sideCurrent = l.hub ? (s ? HubIndexOfScreen(s) : HubCurrent()) : l.parent ? FlowSelected(l.parent) : -1;
    l.sideX = safe + 28;
    l.sideW = l.sideCount ? fminf(fmaxf(W * 0.2f, 250), 320) : 0;
    l.sideView0 = 112; l.sideView1 = 650;
    l.sideStep = l.sideCount ? fminf(60, (l.sideView1 - l.sideView0) / l.sideCount) : 60;
    if (l.sideStep < kSideMin) l.sideStep = kSideMin;
    l.sideMax = fmaxf(0, l.sideCount * l.sideStep - (l.sideView1 - l.sideView0));
    if (l.sideMax < 1) l.sideMax = 0;
    l.sideTop = l.sideView0 - fminf(s_sideScroll, l.sideMax);
    l.sideH = fminf(48, l.sideStep - 8);
    l.panX = l.sideCount ? l.sideX + l.sideW + 28 : 0;
    l.panY = 0;
    l.panW = W - l.panX;
    l.panH = 720;
    l.rows = rows;
    l.rowX = l.panX + (l.sideCount ? 28 : safe + 120);
    l.rowW = W - safe - 36 - l.rowX;
    l.rowView0 = 112; l.rowView1 = 652;
    const float avail = l.rowView1 - l.rowView0;
    l.rowH = rows ? fminf(60, avail / rows) : 60;
    if (l.rowH < kRowMin) l.rowH = kRowScrolled; // tidak muat: digeser, bukan dikecilkan sampai sulit ditekan
    l.rowMax = fmaxf(0, rows * l.rowH - avail);
    if (l.rowMax < 1) l.rowMax = 0;
    l.rowTop = l.rowView0 - (s && s == s_rowScreen ? fminf(s_rowScroll, l.rowMax) : 0);
    l.valX1 = l.rowX + l.rowW - 22;
    l.valX0 = l.valX1 - fminf(330, l.rowW * 0.46f);
    return l;
}
SLayout PanelLayout(uint8_t* parent) { return Arrange(nullptr, parent, 0); }
void SideLabel(const SLayout& l, int i, char* out, size_t n) {
    out[0] = 0;
    if (i < 0 || i >= l.sideCount) return;
    if (l.hub) HubLabel(i, out, n);
    else if (l.parent) Label(FlowKey(l.parent, i), out, n, true);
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
enum Target { kTNone, kTBack, kTSide, kTPrev };
struct Hit { Target t; int i; bool operator==(const Hit& o) const { return t == o.t && i == o.i; } };
static Hit HitOwn(const SLayout& l, uint8_t* s, float x, float y) {
    { const float dx = x - SBackX(), dy = y - kSBackY; if (dx * dx + dy * dy < (kSBackR + 14) * (kSBackR + 14)) return {kTBack, 0}; }
    if (l.sideCount && x >= l.sideX - 10 && x <= l.sideX + l.sideW + 10 && y >= l.sideView0 - 6 && y <= l.sideView1 + 6)
        for (int i = 0; i < l.sideCount; i++) {
            const float y0 = l.sideTop + i * l.sideStep;
            if (y >= y0 - 4 && y <= y0 + l.sideH + 4) return {kTSide, i};
        }
    // panah kiri pada baris pilihan: nilai mundur (game sendiri hanya maju saat diketuk)
    if (s && x >= l.valX0 - 16 && x <= l.valX0 + 40 && y >= l.rowView0 && y <= l.rowView1) {
        const int i = (int)floorf((y - l.rowTop) / l.rowH);
        Setting* st;
        if (i >= 0 && i < l.rows && KindOfRow(Row(s, i), &st) == kRowList) return {kTPrev, i};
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
static float G_YSize(uint8_t* s, int i) { if (!Own(s)) return o_ySize(s, i); SLayout l = ArrangeFor(s); return MenuY(l.rowH); }
// baris terakhir kadang ditaruh game di EndY - 1.5 baris: dibuat sama dengan urutan biasa
static float G_EndY(uint8_t* s) { if (!Own(s)) return o_endY(s); SLayout l = ArrangeFor(s); return MenuY(l.rowTop + (l.rows + 0.5f) * l.rowH); }
static Rect4 G_Scissor(uint8_t* s) { if (!Own(s)) return o_scissor(s); return {0, 0, 0, 0}; }
static bool s_noPick; // daftar sedang/baru digeser, atau jari di luar daftar: tidak ada baris yang disorot
static bool G_Scrolling(uint8_t* s) { return Own(s) ? s_noPick : o_scrolling(s); }

// Posisi slider dan pita radio pada tiap baris (satuan menu), dipakai HandleInput game
static void WriteRowRects(uint8_t* s, const SLayout& l) {
    for (int i = 0; i < l.rows; i++) {
        uint8_t* r = Row(s, i);
        Setting* st;
        const RowKind k = KindOfRow(r, &st);
        const float y0 = l.rowTop + i * l.rowH;
        if (k == kRowSlider) {
            float* p = (float*)(r + 0x18);
            p[0] = MenuX(l.valX0 + 12);
            p[1] = MenuX(SliderEnd(r, l.valX1));
        } else if (k == kRowRadio) {
            // game membagi pita menjadi 12 bagian: bagian ke-k = stasiun k+1, bagian ke-12 diabaikan
            const float seg = (l.valX1 - l.valX0 - 20) / 11;
            float* p = (float*)(r + 0x88);
            p[0] = MenuX(l.valX0 + 10);
            p[1] = MenuY(y0);
            p[2] = MenuX(l.valX0 + 10 + seg * 12);
            p[3] = MenuY(y0 + l.rowH);
        }
    }
}

// ---- Geser ----
bool SideDrag(const SLayout& l, int st, float x, float y) {
    static bool s_down, s_drag;
    static float s_y0, s_at;
    if (st == 2) {
        s_drag = false;
        s_down = l.sideMax > 0 && x < l.panX && y > 90;
        s_sideScroll = fminf(s_sideScroll, l.sideMax);
        s_y0 = y; s_at = s_sideScroll;
        return false;
    }
    if (st == 3 && s_down) {
        if (fabsf(y - s_y0) > 12) s_drag = true;
        if (s_drag) s_sideScroll = fmaxf(0, fminf(l.sideMax, s_at - (y - s_y0)));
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
        if (i >= 0) s_rowScroll = fmaxf((i + 1) * l.rowH - (l.rowView1 - l.rowView0), fminf(i * l.rowH, s_rowScroll));
        return false;
    }
    const int f = Finger(), st = FingerState(f);
    float x, y;
    FingerDesign(f, &x, &y);
    const bool inside = x > l.panX && y >= l.rowView0 && y <= l.rowView1;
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
static float s_side = 0, s_lastA = 0;
static uint8_t* s_lastDrawn;
static unsigned s_lastFrame = ~0u - 5;

static void DrawSidebar(const SLayout& l, float a, int highlight, int held) {
    char text[64];
    // kategori yang baru dibuka digeser sampai terlihat
    static int s_seen = -1;
    if (l.sideMax > 0 && highlight != s_seen && highlight >= 0) {
        const float view = l.sideView1 - l.sideView0;
        s_sideScroll = fmaxf((highlight + 1) * l.sideStep - view, fminf(highlight * l.sideStep, s_sideScroll));
        s_sideScroll = fmaxf(0, fminf(l.sideMax, s_sideScroll));
    }
    s_seen = highlight;
    const float full = a, top = l.sideMax > 0 ? l.sideView0 - fminf(s_sideScroll, l.sideMax) : l.sideTop;
    if (l.sideMax > 0) {
        const float view = l.sideView1 - l.sideView0, h = fmaxf(36, view * view / (view + l.sideMax));
        FillRound(l.panX - 10, l.sideView0 + (view - h) * (l.sideView0 - top) / l.sideMax, 3, h, 1.5f, Solid(C(0xFFFFFF, 0.22f * full)));
    }
    for (int i = 0; i < l.sideCount; i++) {
        const float y0 = top + i * l.sideStep, cy = y0 + l.sideH / 2;
        a = full * EdgeFade(y0, l.sideH, l.sideView0 - 1, l.sideView1 + 1);
        if (a <= 0.01f) continue;
        const bool cur = i == highlight;
        SideLabel(l, i, text, sizeof text);
        // teks panjang (misalnya REDEFINE CONTROLS) dikecilkan supaya tetap di dalam pil
        float fsz = 16, track = 3;
        const float room = l.sideW - 44, w = TextWidth(kFontTitle, text, fsz, track);
        if (w > room) { fsz = fmaxf(11, fsz * room / w); track = 2; }
        if (cur) {
            FillRound(l.sideX, y0, l.sideW, l.sideH, l.sideH / 2, HGrad(Accent(a), Fade(Accent(), 0.85f * a), l.sideX, l.sideX + l.sideW));
            DrawText(kFontTitle, text, l.sideX + 22, cy + fsz * 0.42f, fsz, Fade(C(0x1A1208), a), track);
        } else {
            if (held == i) FillRound(l.sideX, y0, l.sideW, l.sideH, l.sideH / 2, Solid(C(0xFFFFFF, 0.14f * a)));
            DrawText(kFontTitle, text, l.sideX + 22, cy + fsz * 0.42f, fsz, Fade(C(0xFFF0DC), 0.72f * a), track);
        }
    }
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

void Fit(char* text, FontId f, float size, float track, float maxW) {
    size_t n = strlen(text);
    if (TextWidth(f, text, size, track) <= maxW) return;
    while (n > 1) {
        text[--n] = 0;
        char tmp[160];
        snprintf(tmp, sizeof tmp, "%s...", text);
        if (TextWidth(f, tmp, size, track) <= maxW) { memcpy(text, tmp, strlen(tmp) + 1); return; }
    }
}

static void DrawRow(uint8_t* s, const SLayout& l, int i, float a) {
    uint8_t* r = Row(s, i);
    Setting* st;
    const RowKind k = KindOfRow(r, &st);
    const float y0 = l.rowTop + i * l.rowH, cy = y0 + l.rowH / 2;
    const bool sel = RowSelected(s) == i;
    const float fs = fminf(19, l.rowH * 0.4f);
    const Rgba white = Fade(C(0xFFFFFF), a), dim = Fade(C(0xFFFFFF), 0.55f * a);
    if (i + 1 < l.rows) FillRect(l.rowX + 16, y0 + l.rowH - 1, l.rowW - 32, 1, Solid(C(0xFFFFFF, 0.06f * a)));
    if (sel) {
        FillRound(l.rowX + 2, y0 + 3, l.rowW - 4, l.rowH - 6, 10, HGrad(Fade(Accent(), 0.24f * a), Fade(Accent(), 0.03f * a), l.rowX, l.rowX + l.rowW));
        FillRound(l.rowX + 2, y0 + 9, 4, l.rowH - 18, 2, Solid(Accent(a)));
    }
    char title[96], value[96];
    LabelW(RowTitle(r), title, sizeof title, false);
    TitleCase(title);
    const float labelMax = (k == kRowAction || k == kRowOther ? l.valX1 - 40 : l.valX0 - 24) - (l.rowX + 26);
    Fit(title, kFontBold, fs, 0.5f, labelMax);
    DrawText(kFontBold, title, l.rowX + 26, cy + fs * 0.36f, fs, sel ? white : Fade(C(0xFFFFFF), 0.88f * a), 0.5f);

    const float vx0 = l.valX0, vx1 = l.valX1, vcx = (vx0 + vx1) / 2;
    const Rgba valueCol = sel ? Accent(a) : white;
    switch (k) {
    case kRowList: {
        const bool held = s_sPress.t == kTPrev && s_sPress.i == i && s_sHover == s_sPress;
        if (held) FillRound(vx0 - 6, cy - 16, 32, 32, 16, Solid(C(0xFFFFFF, 0.16f * a)));
        Chevron(vx0 + 10, cy, 8, false, sel ? white : dim);
        Chevron(vx1 - 10, cy, 8, true, sel ? white : dim);
        ValueText(r, st, k, value, sizeof value);
        Fit(value, kFontBold, fs - 1, 1.5f, vx1 - vx0 - 64);
        DrawText(kFontBold, value, vcx, cy + (fs - 1) * 0.36f, fs - 1, valueCol, 1.5f, kCenter);
        // titik posisi nilai
        const int n = st->max - st->min + 1, cur = st->value - st->min;
        if (n > 1 && n <= 12 && l.rowH >= 42) {
            const float gap = 10, dx0 = vcx - (n - 1) * gap / 2;
            for (int d = 0; d < n; d++)
                FillRound(dx0 + d * gap - 2.5f, cy + 13, 5, 3, 1.5f, Solid(d == cur ? Fade(Accent(), a) : C(0xFFFFFF, 0.22f * a)));
        }
        break;
    }
    case kRowToggle: {
        const bool on = ToggleOn(st);
        const float w = 58, h = 30, x = vx1 - w, y = cy - h / 2;
        FillRound(x, y, w, h, h / 2, Solid(on ? Accent(a) : C(0xFFFFFF, 0.16f * a)));
        const float kx = on ? x + w - h / 2 : x + h / 2;
        FillRound(kx - 11, cy - 11, 22, 22, 11, Solid(on ? C(0x1A1208, a) : C(0xFFFFFF, 0.85f * a)));
        ValueText(r, st, k, value, sizeof value);
        DrawText(kFontBold, value, x - 14, cy + 5, 14, on ? valueCol : dim, 1.5f, kRight);
        break;
    }
    case kRowSlider: {
        float f = (float)(st->value - st->min) / (float)(st->max - st->min);
        f = f < 0 ? 0 : f > 1 ? 1 : f;
        const float t0 = vx0 + 12, t1 = SliderEnd(r, vx1), tx = t0 + (t1 - t0) * f;
        FillRound(t0, cy - 3, t1 - t0, 6, 3, Solid(C(0xFFFFFF, 0.16f * a)));
        if (tx > t0 + 1) FillRound(t0, cy - 3, tx - t0, 6, 3, HGrad(Fade(Accent(), 0.7f * a), Accent(a), t0, tx));
        const bool drag = r[0x20] != 0;
        if (sel) FillRadial(tx, cy, 0, drag ? 26 : 20, Fade(Accent(), 0.35f * a), Fade(Accent(), 0));
        const float kr = drag ? 12 : sel ? 11 : 9;
        FillRound(tx - kr, cy - kr, kr * 2, kr * 2, kr, Solid(sel ? C(0xFFFFFF, a) : C(0xF0E6D8, a)));
        const bool mod = FromMod(r);
        if (!mod) snprintf(value, sizeof value, "%d", (int)(f * 100 + 0.5f));
        else if (!ModSliderText(r, s, value, sizeof value)) snprintf(value, sizeof value, "%d", st->value);
        // teks dari mod bisa lebih panjang dari angka ("1.50x", "Disabled"): dikecilkan supaya tidak menimpa slider
        const float room = mod ? 96 : 60, w = TextWidth(kFontBold, value, 16, 1), vs = w > room ? fmaxf(10, 16 * room / w) : 16;
        Fit(value, kFontBold, vs, w > room ? 0.5f : 1, room + 4);
        DrawText(kFontBold, value, vx1, cy + vs * 0.375f, vs, valueCol, w > room ? 0.5f : 1, kRight);
        break;
    }
    case kRowRadio: {
        ValueText(r, st, k, value, sizeof value);
        const bool tall = l.rowH >= 46;
        Fit(value, kFontBold, fs - 2, 1.5f, vx1 - vx0 - 20);
        DrawText(kFontBold, value, vcx, cy + (tall ? -1 : 5), fs - 2, valueCol, 1.5f, kCenter);
        if (tall) {
            const float seg = (vx1 - vx0 - 20) / 11;
            for (int d = 0; d < 11; d++) {
                const bool lit = st->value == d + 1;
                FillRound(vx0 + 10 + d * seg + 1.5f, cy + 10, seg - 3, lit ? 5 : 3, 1.5f, Solid(lit ? Accent(a) : C(0xFFFFFF, 0.2f * a)));
            }
        }
        break;
    }
    case kRowAction:
        Chevron(vx1 - 6, cy, 8, true, sel ? Accent(a) : dim);
        break;
    default: break;
    }
}

// Layar yang memakai bingkai ini: layar Options dan isi kategorinya
static bool PanelStyle(uint8_t* s) { return s && (SettingsActive(s) || (s_installed && FlowIsSettings(s)) || HubIs(s)); }
int g_optionsHeld = -2; // item layar Options yang sedang ditahan (dari menu.cpp)

float PanelFrame(uint8_t* s, const SLayout& l, const PanelArgs& p) {
    const float a = p.a;
    // Bingkai (kolom kategori dan panel) tetap utuh saat berpindah antar layar bingkai ini;
    // hanya isi panel yang memudar. Memudar penuh saat masuk dari / keluar ke layar lain.
    uint8_t* pending = *(uint8_t**)(menu + 0x30);
    float frame = a;
    const bool prevPanel = g_frame - s_lastFrame == 1; // frame sebelumnya juga bingkai ini (layar lama tidak dibaca: bisa sudah dihapus)
    if (s_switchParent || (pending && PanelStyle(pending)) || (prevPanel && s_lastDrawn != s)) frame = 1;
    else if (prevPanel && s_side >= 1 && a >= s_lastA) frame = 1; // masuk dari layar bingkai lain: tetap utuh
    s_side = frame; s_lastA = a; s_lastDrawn = s; s_lastFrame = g_frame;
    const float side = frame;

    if (!p.map) {
        Background(0.3f);
        if (l.sideCount) FillRect(0, 0, l.panX, 720, HGrad(C(0x07060A, 0.72f * side), C(0x0B090D, 0.55f * side), 0, l.panX));
        FillRect(l.panX, 0, l.panW, 720, VGrad(C(0x140F12, 0.86f * side), C(0x09070A, 0.94f * side), 0, 720));
    } else {
        // peta di panel: kolom kiri dibuat pekat, bagian atas dan bawah panel diberi bayangan untuk teks
        FillRect(0, 0, l.panX, 720, HGrad(C(0x0A080C, 0.97f * side), C(0x0E0B10, 0.93f * side), 0, l.panX));
        FillRect(l.panX, 0, l.panW, 120, VGrad(C(0x07060A, 0.82f * side), C(0x07060A, 0), 0, 120));
        FillRect(l.panX, 620, l.panW, 100, VGrad(C(0x07060A, 0), C(0x07060A, 0.8f * side), 620, 720));
        FillRect(l.panX, 0, 24, 720, HGrad(C(0x000000, 0.45f * side), C(0x000000, 0), l.panX, l.panX + 24));
    }
    if (l.sideCount) FillRect(l.panX, 0, 1, 720, Solid(C(0xFFFFFF, 0.07f * side)));

    BackButton(SBackX(), kSBackY, p.backHeld, side);
    char text[96];
    if (l.hub) snprintf(text, sizeof text, "PAUSE");
    else Label("FEP_OPT", text, sizeof text, true);
    DrawText(kFontTitle, text[0] ? text : "OPTIONS", SBackX() + 44, kSBackY + 8, 22, Fade(C(0xFFFFFF), side), 5);

    if (l.sideCount) DrawSidebar(l, side, p.highlight, p.held);

    if (p.headText) Label(p.headText, text, sizeof text, false); // tulisan asli dari modnya
    else SideLabel(l, p.head == -2 ? p.highlight : p.head, text, sizeof text);
    Fit(text, g_cfg.fontStyle ? kFontScript : kFontTitle, g_cfg.fontStyle ? 40 : 22, g_cfg.fontStyle ? 0.5f : 4, l.rowW - 8);
    const float hx = l.rowX + 4, ta = p.headA;
    if (text[0] && g_cfg.fontStyle) {
        if (!p.headText) TitleCase(text); // gaya nama daerah di GTA SA: Diploma, huruf awal kapital
        DrawText(kFontScript, text, hx, 70, 40, Fade(C(0xFFFFFF), ta), 0.5f);
        FillRound(hx, 84, 56, 3, 1.5f, Solid(Accent(ta)));
    } else if (text[0]) {
        DrawText(kFontTitle, text, hx, 66, 22, Fade(C(0xFFFFFF), ta), 4);
        FillRound(hx, 82, 56, 3, 1.5f, Solid(Accent(ta)));
    }

    const float fx = l.panX + l.panW / 2, fw = fminf(300, l.panW / 2 - 40);
    if (!p.map) FillRound(fx - fw, 668, fw * 2, 1, 0, MidGrad(C(0xFFFFFF, 0.2f * side), C(0xFFFFFF, 0), fx, fw));
    if (p.hint) DrawText(kFontBody, p.hint, fx, 694, 14, Fade(C(0xFFFFFF), 0.55f * side), 2, kCenter);
    DrawText(kFontBody, "MODERNUI v" MU_VERSION, SafeX() + 40, 694, 12, Fade(C(0xFFFFFF), 0.45f * side), 2);
    return side;
}

int PanelHit(const SLayout& l, float x, float y) {
    const Hit h = HitOwn(l, nullptr, x, y);
    return h.t == kTBack ? -1 : h.t == kTSide ? h.i : -2;
}

void SettingsDraw(uint8_t* s, bool options) {
    const SLayout l = options ? Arrange(nullptr, s, 0) : ArrangeFor(s);
    const float a = Appear(s);
    PanelArgs p;
    p.a = a;
    p.backHeld = options ? g_optionsHeld == -1 : s_sPress.t == kTBack && s_sHover == s_sPress;
    int current = l.sideCurrent;
    if (l.sideCount && s_switchParent == l.parent && s_switchTo >= 0) current = s_switchTo;
    p.highlight = current;
    p.held = options ? g_optionsHeld : (s_sPress.t == kTSide && s_sHover == s_sPress ? s_sPress.i : -2);
    p.hint = options ? (TouchMode() ? "TAP TO SELECT" : "SELECT WITH  \xE2\x80\xB9  \xE2\x80\xBA")
                     : (TouchMode() ? "TAP TO CHANGE" : "CHANGE WITH  \xE2\x80\xB9  \xE2\x80\xBA");
    // judul panel: kategori milik layar ini (saat kategori lama memudar, judulnya tetap yang lama);
    // di layar Options: kategori yang disorot atau yang sedang dituju
    const bool switching = s_switchParent != nullptr || (options && s_exiting == s); // di antara dua kategori: panel dibiarkan kosong
    p.head = options ? current : l.sideCurrent;
    p.headA = options ? (switching ? 0 : 1) : a;
    if (!options && SettingsScreenIndex(s) == 5) p.headText = *(const char**)(s + 0x18);
    if (!options && l.rowMax > 0 && TouchMode()) p.hint = "DRAG TO SCROLL  \xE2\x80\xA2  TAP TO CHANGE";
    const float side = PanelFrame(s, l, p);
    if (options && !switching) {
        // keterangan singkat menurut nama kategori (teks game, jadi dicocokkan dari isinya)
        static const struct { const char* word; const char* desc; } kDesc[] = {
            {"CONTROL", "Touch layout, steering, camera and sensitivity"},
            {"GAME", "Traffic, targeting, camera height and frame limiter"},
            {"DISPLAY", "Brightness, resolution, draw distance, shadows and effects"},
            {"AUDIO", "Sound effects, radio volume and stations"},
            {"LANGUAGE", "Language of the game text"},
        };
        char up[96];
        SideLabel(l, current, up, sizeof up);
        const float hx = l.rowX + 4;
        float y = 134;
        for (auto& d : kDesc)
            if (up[0] && strstr(up, d.word)) { DrawText(kFontBody, d.desc, hx, y, 18, Fade(C(0xFFFFFF), 0.8f * side), 0.3f); y += 34; break; }
        DrawText(kFontBody, "TAP A CATEGORY TO OPEN IT", hx, y, 13, Fade(C(0xFFFFFF), 0.45f * side), 2);
    } else if (!options) {
        for (int i = 0; i < l.rows; i++) {
            const float fa = l.rowMax > 0 ? a * EdgeFade(l.rowTop + i * l.rowH, l.rowH, l.rowView0 - 1, l.rowView1 + 1) : a;
            if (fa > 0.01f || l.rowMax <= 0) DrawRow(s, l, i, fa);
        }
        if (l.rowMax > 0) {
            const float view = l.rowView1 - l.rowView0, h = fmaxf(36, view * view / (view + l.rowMax));
            FillRound(l.rowX + l.rowW + 10, l.rowView0 + (view - h) * (l.rowView0 - l.rowTop) / l.rowMax, 4, h, 2, Solid(C(0xFFFFFF, 0.25f * a)));
        }
    }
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
