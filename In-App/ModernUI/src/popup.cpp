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

// ---- Kartu (dipakai popup game dan popup ModernUI sendiri) ----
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

CardLayout CardArrange(const char* msg, int buttons) {
    CardLayout l = {};
    const float W = GfxWidth();
    l.w = fminf(660, W - 120);
    l.x = (W - l.w) / 2;
    l.lines = PWrap(msg, 19, l.w - 96, 8);
    const float textH = l.lines * 28;
    l.h = 96 + textH + 40 + 52 + 36;
    l.y = (720 - l.h) / 2;
    l.textY = l.y + 104;
    l.buttons = buttons < 0 ? 0 : buttons > 4 ? 4 : buttons;
    l.bh = 52;
    l.by = l.y + l.h - 36 - l.bh;
    const float gap = 16, total = l.w - 96;
    const float bw = l.buttons ? fminf(220, (total - gap * (l.buttons - 1)) / l.buttons) : 0;
    const float x0 = l.x + l.w - 48 - (bw * l.buttons + gap * (l.buttons - 1));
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
    FillRect(0, 0, GfxWidth(), 720, Solid(C(0x050406, 0.45f * a)));
    FillRound(l.x - 2, l.y + 6, l.w + 4, l.h + 4, 20, Solid(C(0x000000, 0.35f * a)));
    FillRound(l.x, l.y, l.w, l.h, 18, VGrad(C(0x1C161B, 0.97f * a), C(0x110D11, 0.97f * a), l.y, l.y + l.h));
    StrokeRound(l.x, l.y, l.w, l.h, 18, 1, C(0xFFFFFF, 0.08f * a));
    FillRound(l.x + 48, l.y, 80, 3, 1.5f, Solid(Accent(a)));
    char title[96];
    snprintf(title, sizeof title, "%s", titleText ? titleText : "");
    if (title[0]) {
        TitleCase(title);
        Fit(title, g_cfg.fontStyle ? kFontScript : kFontTitle, 34, 0.5f, l.w - 96);
        if (g_cfg.fontStyle) DrawText(kFontScript, title, l.x + 48, l.y + 66, 34, Fade(C(0xFFFFFF), a), 0.5f);
        else DrawText(kFontTitle, title, l.x + 48, l.y + 62, 22, Fade(C(0xFFFFFF), a), 4);
    }
    for (int i = 0; i < l.lines; i++)
        DrawText(kFontBody, s_plines[i], l.x + 48, l.textY + i * 28 + 18, 19, Fade(C(0xFFFFFF), 0.82f * a), 0.2f);
    // tombol terakhir = tombol utama
    for (int i = 0; i < l.buttons; i++) {
        const bool primary = i == l.buttons - 1, h = held == i;
        const float x = l.bx[i], w = l.bw[i];
        if (primary) FillRound(x, l.by, w, l.bh, l.bh / 2, Solid(h ? Fade(Accent(), 0.8f * a) : Accent(a)));
        else FillRound(x, l.by, w, l.bh, l.bh / 2, Solid(C(0xFFFFFF, (h ? 0.24f : 0.1f) * a)));
        if (sel == i) StrokeRound(x - 3, l.by - 3, w + 6, l.bh + 6, l.bh / 2 + 3, 2, primary ? C(0xFFFFFF, a) : Accent(a));
        DrawText(kFontBold, labels[i] ? labels[i] : "", x + w / 2, l.by + l.bh / 2 + 6, 16, primary ? C(0x1A1208, a) : Fade(C(0xFFFFFF), a), 2, kCenter);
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
    Background(0.55f);
    const CardLayout l = PArrange(s);
    char title[96];
    Label(*(const char**)(s + 0x18), title, sizeof title, false);
    char text[4][48] = {};
    const char* labels[4] = {};
    for (int i = 0; i < l.buttons; i++) {
        uint8_t* r = PRow(s, i);
        if (r) Label(*(const char**)(r + 8), text[i], sizeof text[i], true);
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
