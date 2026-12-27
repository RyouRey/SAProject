// Popup game (YesNoScreen, OkScreen): konfirmasi New Game, Load, Restore Defaults, pesan error, dll.
// Digambar sebagai kartu di tengah layar. Isi dan fungsi tetap milik game:
//  judul = kunci GXT di +0x18, pesan = kunci GXT di +0x60, tombol = baris ActionSelection
//  (kunci teks di +8, fungsi di +0x10 dengan angka di +0x18). Fungsi tombol menutup popup dan
//  menjalankan callback game, sama seperti saat baris itu dipilih di tampilan asli.
#include "ui.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

using namespace ui;

static const uint32_t kVtYesNo = 0x826A58, kVtOk = 0x826B10, kVtAction = 0x825F38;
static void (*o_yesNoUpdate)(uint8_t*, float), (*o_okUpdate)(uint8_t*, float);
static bool s_pOn;

static uintptr_t PVt(void* p) { return *(uintptr_t*)p - GameBase(); }
bool PopupIs(uint8_t* s) { return s_pOn && s && (PVt(s) == kVtYesNo || PVt(s) == kVtOk); }
static int PRows(uint8_t* s) { int n = *(int*)(s + 0x24); return n < 0 ? 0 : n > 4 ? 4 : n; }
static uint8_t* PRow(uint8_t* s, int i) { return (*(uint8_t***)(s + 0x28))[i]; }
static int& PRowSel(uint8_t* s) { return *(int*)(s + 0x40); }
static bool RowIsAction(uint8_t* r) { return r && PVt(r) == kVtAction; }

// ---- Kartu (dipakai popup game dan popup SAUI sendiri) ----
static char s_plines[8][160];

static int PWrap(const char* text, float size, float maxW, int maxLines) {
    int n = 0;
    char cur[160] = "";
    const char* p = text;
    while (*p && n < maxLines) {
        while (*p == ' ') p++;
        const char* e = p;
        while (*e && *e != ' ') e++;
        if (e == p) break;
        char word[160];
        const size_t wl = (size_t)(e - p) < sizeof word - 1 ? (size_t)(e - p) : sizeof word - 1;
        memcpy(word, p, wl); word[wl] = 0;
        char test[330];
        snprintf(test, sizeof test, cur[0] ? "%s %s" : "%s%s", cur, word);
        if (cur[0] && (TextWidth(kFontBody, test, size) > maxW || strlen(test) >= 159)) {
            snprintf(s_plines[n++], 160, "%s", cur);
            snprintf(cur, sizeof cur, "%s", word);
        } else snprintf(cur, sizeof cur, "%s", test);
        p = e;
    }
    if (cur[0] && n < maxLines) snprintf(s_plines[n++], 160, "%s", cur);
    return n;
}

static const float kPopText = 34, kPopLine = 42;
CardLayout CardArrange(const char* msg, int buttons) {
    CardLayout l = {};
    const float W = GfxWidth();
    l.w = fminf(860, W - 120);
    l.x = (W - l.w) / 2;
    l.lines = PWrap(msg, kPopText, l.w - 120, 8);
    const float textH = l.lines * kPopLine;
    l.bh = 78;
    l.h = 112 + textH + 34 + l.bh + 34;
    l.y = (720 - l.h) / 2;
    l.textY = l.y + 108;
    l.buttons = buttons < 0 ? 0 : buttons > 4 ? 4 : buttons;
    l.by = l.y + l.h - 34 - l.bh;
    const float gap = 14, total = l.w - 100;
    const float bw = l.buttons ? fminf(230, (total - gap * (l.buttons - 1)) / l.buttons) : 0;
    const float x0 = l.x + l.w - 50 - (bw * l.buttons + gap * (l.buttons - 1));
    for (int i = 0; i < l.buttons; i++) { l.bx[i] = x0 + i * (bw + gap); l.bw[i] = bw; }
    return l;
}
int CardHit(const CardLayout& l, float x, float y) {
    for (int i = 0; i < l.buttons; i++)
        if (x >= l.bx[i] - 6 && x <= l.bx[i] + l.bw[i] + 6 && y >= l.by - 8 && y <= l.by + l.bh + 8) return i;
    return -1;
}
// pesan harus sama dengan yang dipakai CardArrange (baris pesan disimpan di sana)
void CardDraw(const CardLayout& l, const char* titleText, const char* const* labels, int held, int sel, float a) {
    FillRect(0, 0, GfxWidth(), 720, C(0x000000, 0.5f * a));
    const float k = 24;
    const Pt card[4] = {{l.x + k, l.y}, {l.x + l.w, l.y}, {l.x + l.w - k, l.y + l.h}, {l.x, l.y + l.h}};
    FillPoly(card, 4, C(0x111712, a));
    // pita hijau di sisi kiri, mengikuti kemiringan kartu
    FillSlant(l.x + k, l.x + k + 10, l.y, l.h, k, C(kGreen, a));
    char title[96];
    snprintf(title, sizeof title, "%s", titleText ? titleText : "");
    if (title[0]) {
        const float z = FitSize(kFontPrice, title, 62, l.w - 120, 30);
        Fit(title, kFontPrice, z, l.w - 120);
        DrawText(kFontPrice, title, l.x + 62, l.y + 58, z, C(kGreen, a));
    }
    for (int i = 0; i < l.lines; i++) DrawText(kFontBody, s_plines[i], l.x + 60, l.textY + (i + 0.5f) * kPopLine, kPopText, C(kText, a));
    // tombol terakhir = tombol utama
    for (int i = 0; i < l.buttons; i++) {
        if (sel == i) FillSlant(l.bx[i] + 8, l.bx[i] + l.bw[i] + 5, l.by - 5, l.bh + 10, 13, C(kWhite, a));
        ActButton(l.bx[i], l.by, l.bw[i], l.bh, labels[i] ? labels[i] : "", i == l.buttons - 1, held == i, a);
    }
}

static CardLayout PArrange(uint8_t* s) {
    char msg[1024];
    Label(*(const char**)(s + 0x60), msg, sizeof msg, false);
    return CardArrange(msg, PRows(s));
}

// ---- Sentuhan ----
static uint8_t* s_pTouch;
static int s_pPress = -1, s_pHover = -1;

static void PUpdate_Hook(uint8_t* s, float dt) {
    void (*orig)(uint8_t*, float) = PVt(s) == kVtOk ? o_okUpdate : o_yesNoUpdate;
    if (!PopupIs(s) || s != Top() || !GfxMeasure() || !TouchMode()) { orig(s, dt); return; }
    if (s != s_pTouch) { s_pTouch = s; s_pPress = s_pHover = -1; }
    const int f = Finger(), st = FingerState(f);
    float x, y;
    FingerDesign(f, &x, &y);
    const CardLayout l = PArrange(s);
    const int hit = CardHit(l, x, y);
    if (st == 2) { s_pPress = s_pHover = hit; ForgetPressTime(f); }
    else if (st == 3) s_pHover = hit;
    else if (st == 0) {
        const int was = s_pPress;
        s_pPress = s_pHover = -1;
        if (was >= 0 && was == hit && was < PRows(s)) {
            uint8_t* r = PRow(s, was);
            if (RowIsAction(r)) {
                void (*fn)(uint8_t*, int) = *(void (**)(uint8_t*, int))(r + 0x10);
                const int arg = *(int*)(r + 0x18);
                Sound(1);
                PRowSel(s) = was;
                if (fn) fn(s, arg); // menutup popup dan menjalankan callback game
                return;
            }
        }
    }
    // tombol back HP, controller, dan muncul/memudar tetap diurus game; sentuhan sudah ditangani di atas
    const uint8_t touch = menu[0x8E];
    menu[0x8E] = 0;
    orig(s, dt);
    menu[0x8E] = touch;
}

// ---- Gambar ----
void PopupDraw(uint8_t* s) {
    const float a = Appear(s);
    Backdrop();
    const CardLayout l = PArrange(s);
    char title[96];
    Label(*(const char**)(s + 0x18), title, sizeof title, false);
    char text[4][48] = {};
    const char* labels[4] = {};
    for (int i = 0; i < l.buttons; i++) {
        uint8_t* r = PRow(s, i);
        if (r) Label(*(const char**)(r + 8), text[i], sizeof text[i], false);
        labels[i] = text[i];
    }
    const bool touchHeld = s_pPress >= 0 && s_pPress == s_pHover && s == s_pTouch;
    CardDraw(l, title, labels, touchHeld ? s_pPress : -1, TouchMode() ? -1 : PRowSel(s), a);
}

bool PopupInstall() {
    const struct { const char* name; uint32_t slot; void** orig; } kSlots[] = {
        {"YesNoScreen::Update vtable", kVtYesNo + 16, (void**)&o_yesNoUpdate},
        {"OkScreen::Update vtable", kVtOk + 16, (void**)&o_okUpdate},
    };
    for (auto& k : kSlots)
        if (*(uintptr_t*)(GameBase() + k.slot) != GameBase() + 0x35B510) { Log("LEWATI popup baru: %s sudah diubah mod lain", k.name); return false; }
    for (auto& k : kSlots) { void* o = nullptr; if (!HookSlot(k.name, k.slot, 0x35B510, (void*)PUpdate_Hook, &o)) return false; *k.orig = o; }
    s_pOn = true;
    return true;
}
