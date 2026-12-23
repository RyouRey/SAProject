// Pause gabungan: layar pause memakai bingkai pengaturan. Daftar kiri berisi
// Map, kelima kategori pengaturan, Stats, Brief, Start Game, Quit Game.
//  - Map: peta game digambar game sendiri (Menu_MapRender) di panel kanan, mode peta game dinyalakan
//    supaya geser/zoom/penanda tetap milik game. Peta digeser ke tengah panel.
//  - Kategori pengaturan: layar isi game dibuka langsung dari pause (SettingsScreen::OnXxx),
//    sehingga induknya pause; settings.cpp menggambar daftar kiri yang sama.
//  - Stats dan Brief: datanya dibaca dari game (CStats::ConstructStatLine, CMessages::PreviousBriefs)
//    dan digambar di panel.
//  - Start Game, Quit Game: fungsi item pause milik game dijalankan.
// Tombol kembali (layar dan tombol back HP) = lanjut main.
#include "ui.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

using namespace ui;

// dari menu.cpp
bool FlowIsPause(uint8_t* s);
int  FlowCount(uint8_t* s);
const char* FlowKey(uint8_t* s, int i);
void FlowRun(uint8_t* s, int i);

enum { kHMap, kHCtrl, kHGame, kHDisp, kHAudio, kHLang, kHStats, kHBrief, kHLoad, kHQuit, kHHubN };
static const char* const kHubKey[kHHubN] = {"FEH_MAP", "FEC_RED", "FEH_LOA", "FEO_DIS", "FEO_AUD", "FEO_LAN", "FEH_STA", "FEH_BRI", nullptr, nullptr};
static const char* const kHubFallback[kHHubN] = {"MAP", "CONTROLS", "GAME", "DISPLAY SETUP", "AUDIO SETUP", "LANGUAGE SETUP", "STATS", "BRIEF", "LOAD SAVE DATA", "EXIT GAME"};
// fungsi item layar Options: membuka layar isi di atas layar paling atas (di sini: pause)
static const char* const kOpenSym[5] = {"_ZN14SettingsScreen16OnAdjustControlsEv", "_ZN14SettingsScreen13OnGameOptionsEv",
    "_ZN14SettingsScreen16OnDisplayOptionsEv", "_ZN14SettingsScreen14OnSoundOptionsEv", "_ZN14SettingsScreen17OnLanguageOptionsEv"};
static void (*s_open[5])();
static void (*s_mapRender)();
static const uint32_t kMapUpdate = 0x368A58, kMapUpdateGot = 0x843C50; // Menu_MapUpdate dan slot GOT pemanggilnya (MobileMenu::Update)
static const char* const kStatKey[8] = {"FES_PLA", "FES_MON", "FES_WEA", "FES_CRI", "FES_GAN", "FES_ACH", "FES_MIS", "FES_MSC"};

static bool s_on;
static void (*o_mapUpdate)(float);
static int (*s_statLine)(int, unsigned char);
static float (*s_statValue)(unsigned short);
static uint16_t *s_gxt, *s_gxt2, *s_statBar;
static uint8_t* s_briefs;
static void (*s_insNum)(const uint16_t*, int, int, int, int, int, int, uint16_t*);
static void (*s_insStr)(uint16_t*, const uint16_t*);

static uint8_t* s_hub;       // layar pause yang sedang dipakai
static int s_cat = kHMap;     // isi panel
static bool s_mapOn;         // mode peta dinyalakan oleh kita
static float s_hubA;         // muncul pertama kali
static int s_statCat;
static float s_scroll, s_scrollMax;

bool HubIs(uint8_t* s) { return s_on && s && FlowIsPause(s); }
// Kolom kiri: kategori dari mod lain disisipkan sesudah Language. s_cat memakai nomor tetap (0.. = kH*, kHHubN.. = mod),
// sedangkan ui.h, settings.cpp, dan sentuhan memakai urutan di layar.
static int IdAt(int pos) {
    if (pos <= kHLang) return pos;
    const int k = pos - kHLang - 1;
    return k < ModCount() ? kHHubN + k : pos - ModCount();
}
static int PosOf(int id) { return id <= kHLang ? id : id >= kHHubN ? kHLang + 1 + id - kHHubN : id + ModCount(); }
int  HubCount() { return kHHubN + ModCount(); }
int  HubCurrent() { return PosOf(s_cat); }
int  HubIndexOfScreen(uint8_t* s) {
    const int i = SettingsScreenIndex(s);
    return i < 0 ? -1 : i < 5 ? kHCtrl + i : s_cat >= kHHubN ? PosOf(s_cat) : -1;
}
bool HubWantsMap(uint8_t* s) { return HubIs(s) && s_cat == kHMap; }
void HubLabel(int i, char* out, size_t n) {
    out[0] = 0;
    if (i < 0 || i >= HubCount()) return;
    i = IdAt(i);
    if (i >= kHHubN) { ModLabel(i - kHHubN, out, n); return; }
    if (kHubKey[i]) Label(kHubKey[i], out, n, true);
    if (!out[0] || (kHubKey[i] && !strcmp(out, kHubKey[i]))) snprintf(out, n, "%s", kHubFallback[i]);
}

static void SetMap(bool on) { menu[0x8D] = on; s_mapOn = on; }
static void (*s_flowCtor)(void*, bool, bool);
static void (*s_addAll)(void*);
static void (*s_addScreen)(void*, void*, bool);

// ---- Load Save Data: slot save game ----
// ms_Slots[i] == 0 berarti slot i berisi save; slot 8 = autosave; slot biasa 0 .. 8-GameToSKip-1.
static int* s_slots;
static uint16_t* s_slotName;   // 520 byte per slot
static int* s_skip;
static void (*s_populate)(bool);
static bool (*s_deleteSlot)(int);
static void (*s_loadSel)(void*);  // LoadScreen::LoadScreenSelection::Load, hanya membaca nomor slot di +0x10
static int s_confirm = -1;        // baris yang sedang meminta konfirmasi
static int s_listMode;            // 0 = muat (pause, Start Game), 1 = simpan (layar Save safehouse)
static void (*s_saveSel)(void*);  // SaveScreen::SaveScreenSelection::Save, hanya membaca nomor slot di +0x10
static bool s_confirmDelete;
static int SlotRows(int* slots) {
    int n = 0;
    if (s_listMode == 0) slots[n++] = 8; // autosave hanya bisa dimuat
    const int normal = 8 - (s_skip ? *s_skip : 0);
    for (int i = 0; i < normal && i < 8; i++) slots[n++] = i;
    return n;
}
static bool SlotUsed(int slot) { return s_slots && slot >= 0 && slot < 9 && s_slots[slot] == 0; }
enum PressT { kPNone, kPSide, kPTab, kPList, kPRow, kPTrash, kPYes, kPNo, kPBack, kPNew, kPCard };

// i = nomor tetap. false = item milik mod yang tidak membuka layar apa pun
static bool Activate(uint8_t* s, int i) {
    if (i >= kHHubN) {
        if (ModOpen(i - kHHubN, s)) { SetMap(false); s_cat = i; return true; }
        // panel tidak boleh tertinggal di kategori yang layarnya sudah ditutup
        if ((s_cat >= kHCtrl && s_cat <= kHLang) || s_cat >= kHHubN) { s_cat = kHMap; SetMap(true); }
        return false;
    }
    switch (i) {
    case kHMap: case kHStats: case kHBrief: case kHLoad:
        if (i != s_cat) s_scroll = 0;
        s_cat = i;
        SetMap(i == kHMap);
        s_confirm = -1;
        if (i == kHLoad && s_populate) s_populate(false); // baca ulang daftar save seperti layar Load game
        break;
    case kHQuit: {
        // Exit Game: menu awal (Resume, Start Game, Options, Quit Game) dibuka di atas pause, dibuat
        // seperti MobileMenu::InitForTitle. Dunia game tetap dimuat: game ini tidak bisa melepasnya
        // tanpa menutup aplikasi. Resume / tombol kembali = lanjut main.
        if (!s_flowCtor || !s_addAll || !s_addScreen) break;
        SetMap(false);
        uint8_t* t = (uint8_t*)malloc(0x78);
        if (!t) break;
        memset(t, 0, 0x78);
        s_flowCtor(t, false, false);
        *(uintptr_t*)t = GameBase() + 0x825AB0; // vtable MainMenuScreen
        ((void (*)(void*))GotFunc(0x845E50, (void*)s_addAll))(t); // lewat GOT: item tambahan mod lain ikut
        s_addScreen(menu, t, false);
        break;
    }
    default:
        if (i < kHCtrl || i > kHLang) break;
        SetMap(false);
        s_cat = i;
        s_open[i - kHCtrl]();
        break;
    }
    return true;
}

// ---- Stats: tab kategori ----
struct TabBox { float x, y, w, h; };
static int StatTabs(const SLayout& l, TabBox* out, float* bottom) {
    float x = l.rowX + 4, y = 104;
    const float h = 34, x1 = l.rowX + l.rowW;
    char t[64];
    for (int i = 0; i < 8; i++) {
        Label(kStatKey[i], t, sizeof t, true);
        const float w = TextWidth(kFontBold, t, 13, 1.5f) + 32;
        if (x + w > x1 && x > l.rowX + 4) { x = l.rowX + 4; y += h + 8; }
        out[i] = {x, y, w, h};
        x += w + 8;
    }
    *bottom = y + h;
    return 8;
}

// ---- Sentuhan ----
static PressT s_pt = kPNone, s_ht = kPNone;
static int s_pi, s_hi;
static float s_lastY;

static float SlotRowH(int n, float top = 112) { return fminf(60, (640 - top) / (float)n); }
struct LoadArea { float x0, x1, top; };
static void LoadHit(const LoadArea& A, float x, float y, PressT* t, int* i) {
    int slots[10]; const int n = SlotRows(slots);
    const float rowH = SlotRowH(n, A.top);
    const int r = (int)floorf((y - A.top) / rowH);
    if (y < A.top || r < 0 || r >= n || x < A.x0 - 10 || x > A.x1 + 10) return;
    *i = r;
    if (r == s_confirm) { *t = x >= A.x1 - 128 ? kPYes : kPNo; return; }
    *t = s_listMode == 0 && SlotUsed(slots[r]) && x >= A.x1 - 72 ? kPTrash : kPRow;
}
// simpan ke slot seperti memilih baris di layar Save game; game menampilkan popup berhasil/gagal
static bool SaveTo(int slot) {
    if (!s_saveSel) return false;
    Sound(1);
    static uint8_t sel[0x20];
    *(int*)(sel + 0x10) = slot;
    s_saveSel(sel);
    return true;
}
// lepas jari pada daftar save; true = save dimuat (menu ditutup game)
static bool LoadRelease(PressT was, int wi) {
    if (was == kPRow && s_listMode == 1) {
        int slots[10]; SlotRows(slots);
        if (SlotUsed(slots[wi])) { s_confirm = wi; s_confirmDelete = false; Sound(1); return false; } // menimpa: tanya dulu
        return SaveTo(slots[wi]);
    }
    if (was == kPRow || was == kPTrash) {
        int slots[10]; SlotRows(slots);
        if (!SlotUsed(slots[wi])) return false;
        s_confirm = wi; s_confirmDelete = was == kPTrash;
        Sound(1);
        return false;
    }
    if (was == kPNo) { s_confirm = -1; Sound(2); return false; }
    if (was != kPYes) return false;
    int slots[10]; SlotRows(slots);
    const int slot = slots[wi];
    const bool del = s_confirmDelete;
    s_confirm = -1;
    if (s_listMode == 1) return SaveTo(slot);
    if (!SlotUsed(slot)) return false;
    Sound(1);
    if (del) {
        if (s_deleteSlot && s_deleteSlot(slot) && s_populate) s_populate(true);
        return false;
    }
    // sama seperti memilih slot di layar Load game sesudah konfirmasi: menu ditutup dan save dimuat
    static uint8_t sel[0x20];
    *(int*)(sel + 0x10) = slot;
    SetMap(false);
    s_loadSel(sel);
    return true;
}
static void HitAt(const SLayout& l, float x, float y, PressT* t, int* i) {
    *t = kPNone; *i = 0;
    const int h = PanelHit(l, x, y);
    if (h != -2) { *t = kPSide; *i = h; return; }
    if (x < l.panX) { *t = kPSide; *i = -2; return; } // sela di kolom kiri: bisa dipakai menggeser, peta tidak ikut
    if (s_cat == kHStats) {
        TabBox b[8]; float bottom;
        StatTabs(l, b, &bottom);
        for (int k = 0; k < 8; k++)
            if (x >= b[k].x && x <= b[k].x + b[k].w && y >= b[k].y - 4 && y <= b[k].y + b[k].h + 4) { *t = kPTab; *i = k; return; }
        if (y > bottom) *t = kPList;
    } else if (s_cat == kHBrief && y > 100) *t = kPList;
    else if (s_cat == kHLoad) { s_listMode = 0; LoadHit({l.rowX + 4, l.rowX + l.rowW, 112}, x, y, t, i); }
}

// true = ketukan menjalankan sesuatu
static bool Touch(uint8_t* s, bool mapMode) {
    const int f = Finger(), st = FingerState(f);
    float x, y;
    FingerDesign(f, &x, &y);
    const SLayout l = PanelLayout(s);
    if (SideDrag(l, st, x, y)) { s_ht = kPNone; if (st == 0) s_pt = kPNone; return false; }
    PressT t; int i;
    HitAt(l, x, y, &t, &i);
    if (mapMode && t != kPSide) t = kPNone; // di peta hanya kolom kiri dan tombol kembali milik kita
    if (st == 2) { s_pt = s_ht = t; s_pi = s_hi = i; s_lastY = y; if (!mapMode) ForgetPressTime(f); return false; }
    if (st == 3) {
        if (s_pt == kPList) { s_scroll -= y - s_lastY; s_lastY = y; }
        else { s_ht = t; s_hi = i; }
        return false;
    }
    const PressT was = s_pt; const int wi = s_pi;
    s_pt = s_ht = kPNone;
    if (st != 0 || was == kPNone || was == kPList || t != was || i != wi) return false;
    if (was == kPTab) {
        if (wi != s_statCat) { s_statCat = wi; s_scroll = 0; Sound(3); }
        return false;
    }
    if (was == kPRow || was == kPTrash || was == kPYes || was == kPNo) { s_listMode = 0; return LoadRelease(was, wi); }
    if (wi == -1) {
        if (!CanGoBack(s)) return false;
        Sound(2);
        SetMap(false);
        OnBack(s); // lanjut main
        return true;
    }
    if (wi < 0) return false;
    const int id = IdAt(wi);
    if (id == s_cat && id != kHQuit) return false;
    Sound(1);
    Activate(s, id);
    return true;
}

bool HubUpdate(uint8_t* s, float dt) {
    if (!GfxMeasure()) return false;
    if (s != s_hub) { s_hub = s; s_cat = kHMap; s_hubA = 0; s_mapOn = false; s_scroll = 0; s_pt = s_ht = kPNone; s_confirm = -1; ModRefresh(s); }
    uint8_t* pending = *(uint8_t**)(menu + 0x30);
    // kembali dari layar isi pengaturan: lewat daftar kiri (pindah) atau tombol kembali (lanjut main)
    const int to = SettingsTakeSwitch(s);
    if (to >= 0) {
        const int id = IdAt(to);
        SettingsTakeReturn(s);
        const bool ok = Activate(s, id);
        if (!ok || (id < kHHubN && (id < kHCtrl || id > kHLang))) SettingsClearSwitch();
        return true;
    }
    if (SettingsTakeReturn(s)) { SetMap(false); OnBack(s); return true; }
    // mode peta dimatikan game (tombol back saat melihat peta) = lanjut main
    if (s_cat == kHMap && s_mapOn && !menu[0x8D]) {
        s_mapOn = false;
        if (!pending) { OnBack(s); return true; }
    }
    if (s_cat == kHMap && !pending && !menu[0x8D]) SetMap(true);
    if (!TouchMode()) return false;
    return Touch(s, false);
    (void)dt;
}

// ---- Peta di panel ----
// Game membatasi geser/zoom peta supaya peta menutupi "layarnya" [0, lebar RsGlobal]. Selama
// Menu_MapUpdate game diberi layar selebar panel yang dimulai di tepi kiri panel: lebar RsGlobal
// dikurangi lebar kolom kiri, asal peta digeser ke kiri sejauh kolom kiri, posisi jari dikurangi sejauh itu.
// Saat digambar (Menu_MapRender) asal peta yang asli dipakai, jadi batas peta pas dengan panel.
// Satuan asal peta (gMobileMenu+0x7C): 448 = tinggi layar.
// Legenda diletakkan game dari tepi kiri layar: digeser sejauh kolom kiri.
static const uint32_t kPrintGot = 0x845E90, kPrint = 0x6CDEB0, kPrintLegendRet = 0x36A6EC;
static const uint32_t kLegendGot = 0x8430F8, kLegend = 0x526E78, kLegendRet = 0x36A6FC;
static const uint32_t kPointerGot = 0x844338, kPointer = 0x326FEC;
static void (*o_print)(float, float, uint16_t*);
static void (*o_legend)(int, int, int);
static void (*o_pointer)(int, int*, int*, float*);
static void (*s_setRect)(void*, const float*);
static void** s_widgets;
static int* s_rsg;          // RsGlobal: +8 lebar, +0xC tinggi (piksel)
static int s_legendPx;      // geser legenda, hanya selama Menu_MapRender
static int s_touchPx;       // geser jari, hanya selama Menu_MapUpdate
static int s_savedW;
static uint8_t* s_centered; // pause yang petanya sudah dipindah ke tengah panel

static void Print_Hook(float x, float y, uint16_t* t) {
    if (s_legendPx && (uintptr_t)__builtin_return_address(0) == GameBase() + kPrintLegendRet) x += s_legendPx;
    o_print(x, y, t);
}
static void Legend_Hook(int x, int y, int id) {
    if (s_legendPx && (uintptr_t)__builtin_return_address(0) == GameBase() + kLegendRet) x += s_legendPx;
    o_legend(x, y, id);
}
static void Pointer_Hook(int i, int* x, int* y, float* p) {
    o_pointer(i, x, y, p);
    if (s_touchPx && x) *x -= s_touchPx;
}

static int PanPx() {
    if (!s_hub || !s_rsg || !GfxMeasure()) return 0;
    const int pan = (int)(PanelLayout(s_hub).panX * GfxScale() + 0.5f);
    return pan > 0 && pan < s_rsg[2] && s_rsg[3] > 0 ? pan : 0;
}
static bool MapBegin() {
    const int pan = PanPx();
    if (!pan) return false;
    const float u = 448.f * pan / s_rsg[3];
    // peta dibuka game dengan pemain di tengah layar: pindahkan sekali ke tengah panel
    if (s_centered != s_hub) { s_centered = s_hub; *(float*)(menu + 0x7C) += u / 2; }
    s_touchPx = pan; s_savedW = s_rsg[2];
    s_rsg[2] -= pan;
    *(float*)(menu + 0x7C) -= u;
    return true;
}
static void MapEnd() {
    s_rsg[2] = s_savedW;
    *(float*)(menu + 0x7C) += 448.f * s_touchPx / s_rsg[3];
    s_touchPx = 0;
}

void HubRenderMap() {
    const int pan = PanPx();
    s_legendPx = pan;
    s_mapRender();
    s_legendPx = 0;
    // daerah sentuh peta (widget game) = panel
    // tabel widget lewat GOT: SAUtils memindahkannya
    void** widgets = (void**)GotFunc(0x850910, s_widgets);
    if (pan && s_setRect && widgets && widgets[150]) {
        const float r[4] = {(float)pan, (float)s_rsg[3], (float)s_rsg[2], 0}; // kiri, bawah, kanan, atas
        s_setRect(widgets[150], r);
    }
}
static void MapUpdate_Hook(float dt) {
    uint8_t* s = Top();
    if (!HubIs(s) || s != s_hub || s_cat != kHMap || !GfxMeasure()) { o_mapUpdate(dt); return; }
    animTime += dt > 0 && dt < 1 ? dt : 0;
    if (TouchMode()) {
        const bool ours = s_pt == kPSide;
        if (Touch(s, true) || ours || s_pt == kPSide) return; // jari di kolom kiri: peta tidak ikut bergeser
    }
    const bool on = MapBegin();
    o_mapUpdate(dt);
    if (on) MapEnd();
}

// ---- Gambar ----
float EdgeFade(float y, float h, float top, float bottom) {
    // baris yang keluar dari daerah daftar memudar, hilang saat separuhnya lewat batas
    float a = 1 + (y - top) / (h * 0.5f), b = 1 + (bottom - (y + h)) / (h * 0.5f);
    a = a < 0 ? 0 : a > 1 ? 1 : a;
    b = b < 0 ? 0 : b > 1 ? 1 : b;
    return a < b ? a : b;
}
static void ScrollBar(const SLayout& l, float top, float bottom, float a) {
    if (s_scrollMax <= 0) return;
    const float track = bottom - top, view = track / (track + s_scrollMax);
    const float h = fmaxf(36, track * view), y = top + (track - h) * (s_scroll / s_scrollMax);
    FillRound(l.rowX + l.rowW + 10, y, 4, h, 2, Solid(C(0xFFFFFF, 0.25f * a)));
}
static void ClampScroll() {
    if (s_scroll > s_scrollMax) s_scroll = s_scrollMax;
    if (s_scroll < 0) s_scroll = 0;
}

static void DrawStats(const SLayout& l, float a) {
    TabBox b[8]; float bottom;
    StatTabs(l, b, &bottom);
    char t[160], v[160];
    for (int i = 0; i < 8; i++) {
        Label(kStatKey[i], t, sizeof t, true);
        const bool cur = i == s_statCat, held = s_pt == kPTab && s_ht == kPTab && s_hi == i && s_pi == i;
        if (cur) FillRound(b[i].x, b[i].y, b[i].w, b[i].h, b[i].h / 2, Solid(Accent(a)));
        else FillRound(b[i].x, b[i].y, b[i].w, b[i].h, b[i].h / 2, Solid(C(0xFFFFFF, (held ? 0.2f : 0.08f) * a)));
        DrawText(kFontBold, t, b[i].x + b[i].w / 2, b[i].y + b[i].h / 2 + 5, 13, cur ? C(0x1A1208, a) : Fade(C(0xFFFFFF), 0.85f * a), 1.5f, kCenter);
    }
    const float top = bottom + 18, end = 638;
    int n = s_statLine ? s_statLine(99999, (unsigned char)s_statCat) : 0;
    n = n < 0 ? 0 : n > 400 ? 400 : n;
    ClampScroll();
    float y = top - s_scroll, total = 0;
    const float rowH = 42, x0 = l.rowX + 4, x1 = l.rowX + l.rowW, barW = fminf(240, l.rowW * 0.32f);
    int shown = 0;
    for (int i = 0; i < n; i++) {
        s_gxt[0] = 0; s_gxt2[0] = 0;
        if (s_statBar) *s_statBar = 0;
        s_statLine(i, (unsigned char)s_statCat);
        LabelW(s_gxt, t, sizeof t, false);
        const float h = t[0] ? rowH : 14;
        const float fa = a * EdgeFade(y, h, top, end);
        if (t[0] && fa > 0.01f) {
            TitleCase(t);
            const float cy = y + h / 2;
            if (shown % 2 == 0) FillRound(x0, y + 2, x1 - x0, h - 4, 8, Solid(C(0xFFFFFF, 0.035f * fa)));
            const unsigned bar = s_statBar ? *s_statBar : 0;
            float valueLeft = x1 - 20;
            if (bar && s_statValue) {
                float f = s_statValue((unsigned short)bar) / 1000.f;
                f = f < 0 ? 0 : f > 1 ? 1 : f;
                const float bx1 = x1 - 70, bx0 = bx1 - barW;
                FillRound(bx0, cy - 3, barW, 6, 3, Solid(C(0xFFFFFF, 0.14f * fa)));
                if (f > 0.005f) FillRound(bx0, cy - 3, barW * f, 6, 3, HGrad(Fade(Accent(), 0.7f * fa), Accent(fa), bx0, bx0 + barW * f));
                snprintf(v, sizeof v, "%d%%", (int)(f * 100 + 0.5f));
                DrawText(kFontBold, v, x1 - 20, cy + 5, 15, Fade(C(0xFFFFFF), fa), 1, kRight);
                valueLeft = bx0 - 16;
            } else {
                LabelW(s_gxt2, v, sizeof v, false);
                Fit(v, kFontBold, 16, 1, (x1 - x0) * 0.4f);
                DrawText(kFontBold, v, x1 - 20, cy + 5.5f, 16, Fade(Accent(), fa), 1, kRight);
                valueLeft = x1 - 36 - TextWidth(kFontBold, v, 16, 1);
            }
            Fit(t, kFontBody, 17, 0.3f, valueLeft - (x0 + 20));
            DrawText(kFontBody, t, x0 + 20, cy + 6, 17, Fade(C(0xFFFFFF), 0.9f * fa), 0.3f);
        }
        if (t[0]) shown++;
        y += h; total += h;
    }
    if (!n) DrawText(kFontBody, "NO STATS YET", l.rowX + l.rowW / 2, (top + end) / 2, 15, Fade(C(0xFFFFFF), 0.5f * a), 2, kCenter);
    s_scrollMax = fmaxf(0, total - (end - top));
    ScrollBar(l, top, end, a);
}

// teks panjang dipecah per baris sesuai lebar
static int Wrap(const char* text, FontId f, float size, float maxW, char lines[][160], int maxLines) {
    int n = 0;
    char cur[160] = "";
    const char* p = text;
    while (*p && n < maxLines) {
        while (*p == ' ') p++;
        const char* e = p;
        while (*e && *e != ' ') e++;
        if (e == p) break;
        char word[160];
        size_t wl = (size_t)(e - p) < sizeof word - 1 ? (size_t)(e - p) : sizeof word - 1;
        memcpy(word, p, wl); word[wl] = 0;
        char test[320];
        snprintf(test, sizeof test, cur[0] ? "%s %s" : "%s%s", cur, word);
        if (cur[0] && (TextWidth(f, test, size) > maxW || strlen(test) >= 159)) {
            snprintf(lines[n++], 160, "%s", cur);
            snprintf(cur, sizeof cur, "%s", word);
        } else snprintf(cur, sizeof cur, "%s", test);
        p = e;
    }
    if (cur[0] && n < maxLines) snprintf(lines[n++], 160, "%s", cur);
    return n;
}

static void DrawBrief(const SLayout& l, float a) {
    const float top = 112, end = 638, x0 = l.rowX + 4, x1 = l.rowX + l.rowW, lineH = 27, size = 18;
    ClampScroll();
    float y = top - s_scroll, total = 0;
    int count = 0;
    static char text[1024];
    static char lines[16][160];
    for (int i = 19; i >= 0 && s_briefs; i--) {
        uint8_t* e = s_briefs + i * 48;
        const uint16_t* src = *(const uint16_t**)(e + 8);
        if (!src) continue;
        const int* num = (const int*)(e + 0x10);
        s_gxt[0] = 0;
        if (s_insNum) s_insNum(src, num[0], num[1], num[2], num[3], num[4], num[5], s_gxt);
        const uint16_t* ins = *(const uint16_t**)(e + 0x28);
        if (ins && s_insStr) s_insStr(s_gxt, ins);
        LabelW(s_insNum ? s_gxt : src, text, sizeof text, false);
        const int n = Wrap(text, kFontBody, size, x1 - x0 - 56, lines, 16);
        if (!n) continue;
        const float h = n * lineH + 26;
        const bool newest = count == 0;
        const float fa = a * EdgeFade(y, h, top, end);
        if (fa > 0.01f) {
            FillRound(x0, y, x1 - x0, h - 10, 10, Solid(C(0xFFFFFF, (newest ? 0.07f : 0.035f) * fa)));
            FillRound(x0 + 8, y + 12, 4, h - 34, 2, Solid(newest ? Accent(fa) : C(0xFFFFFF, 0.25f * fa)));
            for (int k = 0; k < n; k++) {
                const float ly = y + 8 + (k + 1) * lineH - 7;
                const float la = a * EdgeFade(ly - lineH, lineH, top, end);
                if (la > 0.01f) DrawText(kFontBody, lines[k], x0 + 28, ly, size, Fade(C(0xFFFFFF), (newest ? 0.95f : 0.75f) * la), 0.2f);
            }
        }
        y += h; total += h; count++;
    }
    if (!count) DrawText(kFontBody, "NO BRIEFS YET", l.rowX + l.rowW / 2, (top + end) / 2, 15, Fade(C(0xFFFFFF), 0.5f * a), 2, kCenter);
    s_scrollMax = fmaxf(0, total - (end - top));
    ScrollBar(l, top, end, a);
}

// ikon tempat sampah dari bentuk sederhana
static void Trash(float cx, float cy, Rgba c) {
    FillRound(cx - 9, cy - 9, 18, 3, 1.5f, Solid(c));          // tutup
    FillRound(cx - 3.5f, cy - 12, 7, 3, 1.5f, Solid(c));       // pegangan
    FillTri(cx - 7.5f, cy - 5, cx + 7.5f, cy - 5, cx + 6, cy + 11, c);
    FillTri(cx - 7.5f, cy - 5, cx + 6, cy + 11, cx - 6, cy + 11, c);
    const Rgba hole = {14, 11, 16, c.a};
    for (int k = -1; k <= 1; k++) FillRound(cx + k * 4 - 1, cy - 2, 2, 10, 1, Solid(hole));
}

static void DrawLoad(const LoadArea& A, float a) {
    int slots[10]; const int n = SlotRows(slots);
    const float rowH = SlotRowH(n, A.top), x0 = A.x0, x1 = A.x1;
    char name[160], label[32];
    for (int r = 0; r < n; r++) {
        const int slot = slots[r];
        const bool used = SlotUsed(slot), conf = r == s_confirm;
        const float y0 = A.top + r * rowH, cy = y0 + rowH / 2;
        const bool held = s_pt == kPRow && s_ht == kPRow && s_pi == r && s_hi == r;
        if (conf) FillRound(x0, y0 + 3, x1 - x0, rowH - 6, 10, Solid(s_confirmDelete ? C(0xE0483E, 0.16f * a) : Fade(Accent(), 0.16f * a)));
        else if (held) FillRound(x0, y0 + 3, x1 - x0, rowH - 6, 10, Solid(C(0xFFFFFF, 0.1f * a)));
        else if (r % 2 == 0) FillRound(x0, y0 + 3, x1 - x0, rowH - 6, 10, Solid(C(0xFFFFFF, 0.035f * a)));
        // nomor slot / autosave
        if (slot == 8) snprintf(label, sizeof label, "AUTO");
        else snprintf(label, sizeof label, "%d", slot + 1);
        const float bw = 58;
        FillRound(x0 + 14, cy - 14, bw, 28, 14, Solid(slot == 8 ? Fade(Accent(), (used ? 1 : 0.4f) * a) : C(0xFFFFFF, (used ? 0.14f : 0.06f) * a)));
        DrawText(kFontBold, label, x0 + 14 + bw / 2, cy + 5, 13, slot == 8 ? C(0x1A1208, a) : Fade(C(0xFFFFFF), (used ? 0.9f : 0.4f) * a), 1.5f, kCenter);
        const float tx = x0 + 14 + bw + 18;
        float right = x1 - 84;
        if (conf) right = x1 - 270;
        if (used) {
            LabelW(s_slotName + slot * 260, name, sizeof name, false);
            if (!name[0]) snprintf(name, sizeof name, "Save %d", slot + 1);
            Fit(name, kFontBold, 18, 0.3f, right - tx);
            DrawText(kFontBold, name, tx, conf ? cy - 2 : cy + 6, 18, Fade(C(0xFFFFFF), a), 0.3f);
            if (conf) DrawText(kFontBody, s_listMode == 1 ? "OVERWRITE THIS SAVE WITH YOUR CURRENT PROGRESS?" : s_confirmDelete ? "DELETE THIS SAVE? THIS CANNOT BE UNDONE" : "LOAD THIS SAVE? UNSAVED PROGRESS WILL BE LOST",
                               tx, cy + 17, 11, Fade(C(0xFFFFFF), 0.6f * a), 1.5f);
        } else DrawText(kFontBody, s_listMode == 1 ? "EMPTY  \xE2\x80\xA2  TAP TO SAVE HERE" : "EMPTY", tx, cy + 5, 14, Fade(C(0xFFFFFF), (s_listMode == 1 ? 0.55f : 0.35f) * a), 2);
        if (conf) {
            const bool hy = s_pt == kPYes && s_ht == kPYes, hn = s_pt == kPNo && s_ht == kPNo;
            const Rgba yes = s_confirmDelete ? C(0xE0483E, a) : Accent(a);
            FillRound(x1 - 124, cy - 18, 112, 36, 18, Solid(hy ? Fade(yes, 0.8f) : yes));
            DrawText(kFontBold, s_confirmDelete ? "DELETE" : s_listMode == 1 ? "SAVE" : "LOAD", x1 - 68, cy + 5, 14, s_confirmDelete ? C(0xFFFFFF, a) : C(0x1A1208, a), 1.5f, kCenter);
            FillRound(x1 - 252, cy - 18, 116, 36, 18, Solid(C(0xFFFFFF, (hn ? 0.24f : 0.12f) * a)));
            DrawText(kFontBold, "CANCEL", x1 - 194, cy + 5, 14, Fade(C(0xFFFFFF), a), 1.5f, kCenter);
        } else if (used && s_listMode == 0) {
            const bool ht = s_pt == kPTrash && s_ht == kPTrash && s_pi == r && s_hi == r;
            if (ht) FillRound(x1 - 58, cy - 20, 40, 40, 20, Solid(C(0xE0483E, 0.25f * a)));
            Trash(x1 - 38, cy, Fade(C(0xFFFFFF), (ht ? 1 : 0.6f) * a));
        }
    }
}

void HubRender(uint8_t* s) {
    if (s != s_hub) { s_hub = s; s_cat = kHMap; s_hubA = 0; s_mapOn = false; s_scroll = 0; ModRefresh(s); }
    s_hubA = fminf(1, s_hubA + 1.f / 10);
    // mode peta dinyalakan game sendiri (tombol peta controller): panel ikut menampilkan peta
    if (menu[0x8D] && s_cat != kHMap && !*(uint8_t**)(menu + 0x30)) { s_cat = kHMap; s_mapOn = true; }
    const SLayout l = PanelLayout(s);
    // layar isi baru ditutup lewat daftar kiri: tujuannya dijalankan di HubUpdate sesudah frame ini,
    // tetapi sorotan dan isi panel sudah memakai tujuan supaya tidak sempat kembali ke kategori lama
    const int peek = SettingsPeekSwitch(s);
    const int cat = peek >= 0 ? IdAt(peek) : s_cat;
    const bool map = s_cat == kHMap && cat == kHMap;
    const float a = map ? s_hubA : fminf(s_hubA, Appear(s));
    PanelArgs p;
    p.a = a;
    p.map = map;
    p.highlight = PosOf(cat);
    p.held = s_pt == kPSide && s_ht == kPSide && s_hi == s_pi && s_pi >= 0 ? s_pi : -2;
    p.backHeld = s_pt == kPSide && s_ht == kPSide && s_pi == -1 && s_hi == -1;
    p.headA = a;
    p.hint = map ? "DRAG TO MOVE  \xE2\x80\xA2  PINCH TO ZOOM" : cat == kHStats || cat == kHBrief ? "DRAG TO SCROLL" : cat == kHLoad ? "TAP A SAVE TO LOAD IT" : nullptr;
    PanelFrame(s, l, p);
    if (cat == kHStats) DrawStats(l, a);
    else if (cat == kHBrief) DrawBrief(l, a);
    else if (cat == kHLoad) { s_listMode = 0; DrawLoad({l.rowX + 4, l.rowX + l.rowW, 112}, a); }
}

// ---- Start Game di menu awal: panel save penuh layar ----
// Tanpa daftar kiri. Kiri atas tombol kembali (ke daftar menu awal), kanan atas New Game.
// Saat dibuka muncul kartu "Resume" (bila menu awal punya Resume): YES = fungsi Resume game, NO = tutup kartu.
static uint8_t* s_title;
static void (*s_titleResume)();
static void (*s_newGame)();
static int s_card;           // 0 tidak ada, 1 Resume, 2 New Game
static const char* const kResumeMsg = "Do you want to continue your previous progress?";
static const char* const kNewMsg = "Start a new game? Progress that has not been saved will be lost.";

bool TitleLoadActive(uint8_t* s) { return s && s == s_title; }
bool TitleLoadAvailable() { return s_on && s_slots && s_loadSel; }
void TitleLoadOpen(uint8_t* s, void (*resume)()) {
    s_title = s; s_titleResume = resume;
    s_card = resume ? 1 : 0;
    s_confirm = -1; s_pt = s_ht = kPNone;
    if (s_populate) s_populate(false);
}
void TitleLoadBack() {
    Sound(2);
    if (s_card) s_card = 0;
    else if (s_confirm >= 0) s_confirm = -1;
    else s_title = nullptr;
}
static LoadArea TitleArea() {
    const float W = GfxWidth(), x0 = fmaxf(60, (W - 1100) / 2);
    return {x0, W - x0, 136};
}
static void NewGameRect(float* x, float* y, float* w, float* h) {
    *w = TextWidth(kFontBold, "NEW GAME", 15, 2) + 56; *h = 44;
    *x = GfxWidth() - SafeX() - 32 - *w; *y = 46 - *h / 2;
}
static void TitleHit(float x, float y, PressT* t, int* i) {
    *t = kPNone; *i = 0;
    s_listMode = 0;
    if (s_card) {
        const CardLayout c = CardArrange(s_card == 1 ? kResumeMsg : kNewMsg, 2);
        const int h = CardHit(c, x, y);
        if (h >= 0) { *t = kPCard; *i = h; }
        return;
    }
    { const float dx = x - (SafeX() + 52), dy = y - 46; if (dx * dx + dy * dy < 40 * 40) { *t = kPBack; return; } }
    float nx, ny, nw, nh; NewGameRect(&nx, &ny, &nw, &nh);
    if (x >= nx - 6 && x <= nx + nw + 6 && y >= ny - 8 && y <= ny + nh + 8) { *t = kPNew; return; }
    LoadHit(TitleArea(), x, y, t, i);
}
bool TitleLoadUpdate(uint8_t* s) {
    if (!TitleLoadActive(s) || !GfxMeasure() || !TouchMode()) return false;
    const int f = Finger(), st = FingerState(f);
    float x, y;
    FingerDesign(f, &x, &y);
    PressT t; int i;
    TitleHit(x, y, &t, &i);
    if (st == 2) { s_pt = s_ht = t; s_pi = s_hi = i; ForgetPressTime(f); return false; }
    if (st == 3) { s_ht = t; s_hi = i; return false; }
    const PressT was = s_pt; const int wi = s_pi;
    s_pt = s_ht = kPNone;
    if (st != 0 || was == kPNone || t != was || i != wi) return false;
    switch (was) {
    case kPBack: TitleLoadBack(); return false;
    case kPNew: Sound(1); s_card = 2; s_confirm = -1; return false;
    case kPCard: {
        const int card = s_card;
        s_card = 0;
        if (wi == 0) { Sound(2); return false; } // NO
        Sound(1);
        if (card == 1 && s_titleResume) { s_title = nullptr; s_titleResume(); return true; }
        if (card == 2 && s_newGame) { s_title = nullptr; s_newGame(); return true; }
        return false;
    }
    default: s_listMode = 0; return LoadRelease(was, wi);
    }
}
void TitleLoadDraw(uint8_t* s, float a) {
    const float W = GfxWidth();
    Background(0.3f);
    FillRect(0, 0, W, 720, VGrad(C(0x140F12, 0.86f), C(0x09070A, 0.94f), 0, 720));
    const bool held = s_pt == s_ht && s_pi == s_hi;
    BackButton(SafeX() + 52, 46, held && s_pt == kPBack, 1);
    DrawText(kFontTitle, "START GAME", SafeX() + 96, 54, 22, C(0xFFFFFF), 5);
    float nx, ny, nw, nh; NewGameRect(&nx, &ny, &nw, &nh);
    FillRound(nx, ny, nw, nh, nh / 2, Solid(held && s_pt == kPNew ? Fade(Accent(), 0.8f) : Accent()));
    FillRound(nx + 18, ny + nh / 2 - 1.5f, 12, 3, 1.5f, Solid(C(0x1A1208)));   // tanda +
    FillRound(nx + 22.5f, ny + nh / 2 - 6, 3, 12, 1.5f, Solid(C(0x1A1208)));
    DrawText(kFontBold, "NEW GAME", nx + 38, ny + nh / 2 + 5.5f, 15, C(0x1A1208), 2);
    const LoadArea A = TitleArea();
    if (g_cfg.fontStyle) {
        DrawText(kFontScript, "Load Game", A.x0 + 4, 116, 34, Fade(C(0xFFFFFF), a), 0.5f);
        FillRound(A.x0 + 4, 126, 56, 3, 1.5f, Solid(Accent(a)));
    }
    s_listMode = 0;
    DrawLoad(A, s_card ? a * 0.5f : a);
    const float fx = W / 2, fw = fminf(300, W / 2 - 40);
    FillRound(fx - fw, 668, fw * 2, 1, 0, MidGrad(C(0xFFFFFF, 0.2f), C(0xFFFFFF, 0), fx, fw));
    DrawText(kFontBody, "TAP A SAVE TO LOAD IT", fx, 694, 14, Fade(C(0xFFFFFF), 0.55f), 2, kCenter);
    DrawText(kFontBody, "MODERNUI v" MU_VERSION, SafeX() + 40, 694, 12, Fade(C(0xFFFFFF), 0.45f), 2);
    if (s_card) {
        const char* msg = s_card == 1 ? kResumeMsg : kNewMsg;
        const CardLayout c = CardArrange(msg, 2);
        const char* labels[2] = {"NO", "YES"};
        CardDraw(c, s_card == 1 ? "Resume" : "New Game", labels, held && s_pt == kPCard ? s_pi : -1, -1, 1);
    }
    (void)s;
}

// ---- Layar Save safehouse: panel penuh layar ----
// Daftar slot biasa (tanpa autosave, tanpa hapus). Slot kosong langsung disimpan, slot berisi ditanya dulu.
// Fungsi simpan, popup berhasil/gagal, dan keluar ke game tetap milik game.
static const uint32_t kVtSave = 0x826890;
static void (*o_saveUpdate)(uint8_t*, float);
static uint8_t* s_saveScreen;
bool SavePanelIs(uint8_t* s) { return s_on && s_saveSel && s && *(uintptr_t*)s - GameBase() == kVtSave; }
static LoadArea SaveArea() { const float W = GfxWidth(), x0 = fmaxf(60, (W - 1100) / 2); return {x0, W - x0, 136}; }
static void SaveUpdate_Hook(uint8_t* s, float dt) {
    if (!SavePanelIs(s) || s != Top() || !GfxMeasure()) { o_saveUpdate(s, dt); return; }
    if (s != s_saveScreen) { s_saveScreen = s; s_confirm = -1; s_pt = s_ht = kPNone; }
    if (TouchMode()) {
        const int f = Finger(), st = FingerState(f);
        float x, y;
        FingerDesign(f, &x, &y);
        PressT t = kPNone; int i = 0;
        s_listMode = 1;
        { const float dx = x - (SafeX() + 52), dy = y - 46; if (dx * dx + dy * dy < 40 * 40) t = kPBack; }
        if (t == kPNone) LoadHit(SaveArea(), x, y, &t, &i);
        if (st == 2) { s_pt = s_ht = t; s_pi = s_hi = i; ForgetPressTime(f); }
        else if (st == 3) { s_ht = t; s_hi = i; }
        else if (st == 0) {
            const PressT was = s_pt; const int wi = s_pi;
            s_pt = s_ht = kPNone;
            if (was != kPNone && t == was && i == wi) {
                if (was == kPBack) {
                    if (s_confirm >= 0) { s_confirm = -1; Sound(2); }
                    else if (CanGoBack(s)) { Sound(2); OnBack(s); return; }
                } else if (LoadRelease(was, wi)) return;
            }
        }
    }
    // tombol back HP, controller, muncul/memudar tetap diurus game
    const uint8_t touch = menu[0x8E];
    menu[0x8E] = 0;
    o_saveUpdate(s, dt);
    menu[0x8E] = touch;
}
void SavePanelDraw(uint8_t* s) {
    const float W = GfxWidth(), a = Appear(s);
    Background(0.3f);
    FillRect(0, 0, W, 720, VGrad(C(0x140F12, 0.86f), C(0x09070A, 0.94f), 0, 720));
    const bool held = s_pt == s_ht && s_pi == s_hi && s == s_saveScreen;
    BackButton(SafeX() + 52, 46, held && s_pt == kPBack, 1);
    char title[64];
    Label("FET_SG", title, sizeof title, true);
    if (!title[0] || !strcmp(title, "FET_SG")) snprintf(title, sizeof title, "SAVE GAME");
    DrawText(kFontTitle, title, SafeX() + 96, 54, 22, C(0xFFFFFF), 5);
    const LoadArea A = SaveArea();
    if (g_cfg.fontStyle) {
        DrawText(kFontScript, "Save Game", A.x0 + 4, 116, 34, Fade(C(0xFFFFFF), a), 0.5f);
        FillRound(A.x0 + 4, 126, 56, 3, 1.5f, Solid(Accent(a)));
    }
    s_listMode = 1;
    DrawLoad(A, a);
    const float fx = W / 2, fw = fminf(300, W / 2 - 40);
    FillRound(fx - fw, 668, fw * 2, 1, 0, MidGrad(C(0xFFFFFF, 0.2f), C(0xFFFFFF, 0), fx, fw));
    DrawText(kFontBody, "TAP A SLOT TO SAVE YOUR GAME", fx, 694, 14, Fade(C(0xFFFFFF), 0.55f), 2, kCenter);
    DrawText(kFontBody, "MODERNUI v" MU_VERSION, SafeX() + 40, 694, 12, Fade(C(0xFFFFFF), 0.45f), 2);
}

bool HubInstall() {
    *(void**)&s_statLine = GameSym("_ZN6CStats17ConstructStatLineEih");
    *(void**)&s_statValue = GameSym("_ZN6CStats12GetStatValueEt");
    s_gxt = (uint16_t*)GameSym("gGxtString");
    s_gxt2 = (uint16_t*)GameSym("gGxtString2");
    s_statBar = (uint16_t*)GameSym("_ZN6CStats21m_ThisStatIsABarChartE");
    s_briefs = (uint8_t*)GameSym("_ZN9CMessages14PreviousBriefsE");
    *(void**)&s_insNum = GameSym("_ZN9CMessages20InsertNumberInStringEPtiiiiiiS0_");
    *(void**)&s_insStr = GameSym("_ZN9CMessages20InsertStringInStringEPtS0_");
    *(void**)&s_mapRender = GameSym("_Z14Menu_MapRenderv");
    *(void**)&s_flowCtor = GameSym("_ZN10FlowScreenC2Ebb");
    *(void**)&s_addAll = GameSym("_ZN14MainMenuScreen11AddAllItemsEv");
    *(void**)&s_addScreen = GameSym("_ZN10MobileMenu9AddScreenEP10MenuScreenb");
    if (!s_flowCtor || !s_addAll || !s_addScreen) Log("Exit Game tidak tersedia: simbol menu awal tidak ada");
    s_slots = (int*)GameSym("_ZN19CGenericGameStorage8ms_SlotsE");
    s_slotName = (uint16_t*)GameSym("_ZN19CGenericGameStorage15ms_SlotFileNameE");
    s_skip = (int*)GameSym("GameToSKip");
    *(void**)&s_populate = GameSym("_Z18Menu_PopulateSavesb");
    *(void**)&s_deleteSlot = GameSym("_Z15Menu_DeleteSloti");
    *(void**)&s_loadSel = GameSym("_ZN10LoadScreen19LoadScreenSelection4LoadEv");
    *(void**)&s_newGame = GameSym("_ZN15StartGameScreen14OnNewGameCheckEv");
    *(void**)&s_saveSel = GameSym("_ZN10SaveScreen19SaveScreenSelection4SaveEv");
    if (s_saveSel) {
        void* o = nullptr;
        if (*(uintptr_t*)(GameBase() + kVtSave + 16) == GameBase() + 0x35B510 &&
            HookSlot("SaveScreen::Update vtable", kVtSave + 16, 0x35B510, (void*)SaveUpdate_Hook, &o)) *(void**)&o_saveUpdate = o;
        else { s_saveSel = nullptr; Log("Layar Save baru dilewati: SaveScreen::Update sudah diubah mod lain"); }
    }
    if (!s_slots || !s_slotName || !s_populate || !s_deleteSlot || !s_loadSel) { Log("GAGAL: simbol save game tidak ada"); return false; }
    for (int i = 0; i < 5; i++) if (!(*(void**)&s_open[i] = GameSym(kOpenSym[i]))) { Log("GAGAL: simbol %s tidak ada", kOpenSym[i]); return false; }
    if (!s_statLine || !s_gxt || !s_gxt2 || !s_briefs || !s_mapRender) { Log("GAGAL: simbol peta/Stats/Brief tidak ada"); return false; }
    if (*(uintptr_t*)(GameBase() + kMapUpdateGot) != GameBase() + kMapUpdate) { Log("LEWATI pause gabungan: Menu_MapUpdate sudah diubah mod lain"); return false; }
    void* orig = nullptr;
    if (!HookSlot("Menu_MapUpdate", kMapUpdateGot, kMapUpdate, (void*)MapUpdate_Hook, &orig)) return false;
    *(void**)&o_mapUpdate = orig;
    // peta selebar panel: semua tempat dicek dulu, sebagian terpasang = peta dan sentuhan tidak cocok
    s_rsg = (int*)GameSym("RsGlobal");
    *(void**)&s_setRect = GameSym("_ZN7CWidget13SetScreenRectERK5CRect");
    s_widgets = (void**)GameSym("_ZN15CTouchInterface10m_pWidgetsE");
    const struct { const char* name; uint32_t slot, func; void* to; void** orig; } kMapSlots[] = {
        {"CFont::PrintString", kPrintGot, kPrint, (void*)Print_Hook, (void**)&o_print},
        {"CRadar::DrawLegend", kLegendGot, kLegend, (void*)Legend_Hook, (void**)&o_legend},
        {"LIB_PointerGetCoordinates", kPointerGot, kPointer, (void*)Pointer_Hook, (void**)&o_pointer},
    };
    bool ok = s_rsg && s_setRect && s_widgets;
    for (auto& k : kMapSlots) if (*(uintptr_t*)(GameBase() + k.slot) != GameBase() + k.func) ok = false;
    if (ok) {
        for (auto& k : kMapSlots) { void* o = nullptr; if (!HookSlot(k.name, k.slot, k.func, k.to, &o)) return false; *k.orig = o; }
    } else {
        s_rsg = nullptr; // peta tetap penuh layar, digambar di bawah kolom kiri
        Log("Peta selebar panel dilewati: simbol tidak ada atau tempatnya sudah diubah mod lain");
    }
    // Ikon peta (DrawRadarSprite, DrawRotatingRadarSprite, ShowRadarTrace, ShowRadarTraceWithHeight) di peta
    // pause dibatasi game ke kotak peta yang dihitung dengan skala lebar/640, sedangkan petanya sendiri
    // digambar dengan skala tinggi/448. Di layar lebar batas kirinya meleset; selama peta penuh layar tidak
    // terlihat, tetapi saat tepi peta di tepi panel ikon di kiri tertahan di garis yang ikut bergerak.
    // Batas itu dilewati (sama seperti saat memakai controller): semua titik peta memang di dalam peta.
    static const uint32_t kClamp[4] = {0x524BD4, 0x526430, 0x526940, 0x528068};
    for (uint32_t a : kClamp) PatchWord("batas ikon peta", a, 0x54000420 /* b.eq +0x84 */, 0x14000021 /* b +0x84 */);
    s_on = true;
    return true;
}
