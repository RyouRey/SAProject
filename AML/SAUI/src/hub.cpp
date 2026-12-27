// Layar pause: bar atas berisi Resume, Map, Brief, Stats, Load Game, Options, Exit.
//  - Map: peta game digambar game sendiri (Menu_MapRender), mode peta game dinyalakan supaya geser, zoom, dan
//    penanda tetap milik game. Legenda dan nama daerah digambar ulang tanpa latar.
//  - Options: layar isi game dibuka langsung dari pause (SettingsScreen::OnXxx), sehingga induknya pause;
//    settings.cpp menggambar bar dan daftar kiri yang sama. Kategori milik mod lain menyusul sesudah Language.
//  - Stats dan Brief: datanya dibaca dari game (CStats::ConstructStatLine, CMessages::PreviousBriefs).
//  - Load Game: slot save game. Exit: menu utama dibuka di atas pause.
// Resume dan tombol back HP = lanjut main.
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
static const char* const kHubKey[kHHubN] = {"FEH_MAP", "FEC_RED", "FEH_LOA", "FEH_DIS", "FEH_AUD", "FEH_LAN", "FEH_STA", "FEH_BRI", "FET_LG", nullptr};
static const char* const kHubFallback[kHHubN] = {"Map", "Controls", "Game", "Display", "Audio", "Language", "Stats", "Brief", "Load Game", "Exit"};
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
    if (kHubKey[i]) Label(kHubKey[i], out, n, false);
    if (i == kHCtrl && !strcmp(out, "Redefine Controls")) snprintf(out, n, "Controls");
    if (!out[0] || (kHubKey[i] && !strcmp(out, kHubKey[i]))) snprintf(out, n, "%s", kHubFallback[i]);
}

static int s_lastOpt = kHCtrl; // nomor tetap kategori Options yang terakhir dibuka
bool HubIsOption(int pos) { return pos >= kHCtrl && pos <= kHLang + ModCount(); }
int  HubOptionsPos() { return s_lastOpt >= kHHubN && s_lastOpt - kHHubN >= ModCount() ? (int)kHCtrl : PosOf(s_lastOpt); }
int  HubPosOf(int what) { static const int k[5] = {kHMap, kHBrief, kHStats, kHLoad, kHQuit}; return PosOf(k[what]); }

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
        if (ModOpen(i - kHHubN, s)) { SetMap(false); s_cat = s_lastOpt = i; return true; }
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
        s_cat = s_lastOpt = i;
        s_open[i - kHCtrl]();
        break;
    }
    return true;
}

// ---- Stats: kategori di daftar kiri, gayanya sama dengan Options ----
static const float kStatX = kSideW + 52, kListTop = kBarH + 18, kListEnd = 706;
static float StatStep() { return (kListEnd - kListTop - 4) / 8; }
static int StatHit(float x, float y) {
    const int i = (int)floorf((y - kListTop - 4) / StatStep());
    return x < kSideW + 20 && i >= 0 && i < 8 ? i : -1;
}

// ---- Sentuhan ----
static PressT s_pt = kPNone, s_ht = kPNone;
static int s_pi, s_hi;
static float s_lastY;

static const float kLoadTop = kBarH + 20;
static float SlotRowH(int n) { return fminf(98, (708 - kLoadTop) / (float)n); }
struct LoadArea { float x0, x1; };
static LoadArea LoadRows() { return {40, GfxWidth() - 26}; }
static float ConfW() { return 190; }
static void LoadHit(float x, float y, PressT* t, int* i) {
    int slots[10]; const int n = SlotRows(slots);
    const LoadArea A = LoadRows();
    const float rowH = SlotRowH(n);
    const int r = (int)floorf((y - kLoadTop) / rowH);
    if (y < kLoadTop || r < 0 || r >= n || x < A.x0 - 20 || x > A.x1 + 10) return;
    *i = r;
    if (r == s_confirm) { *t = x >= A.x1 - 18 - ConfW() - 6 ? kPYes : kPNo; return; }
    *t = s_listMode == 0 && SlotUsed(slots[r]) && x >= A.x1 - 150 ? kPTrash : kPRow;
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
    if (y <= kBarH) { *t = kPSide; *i = -2; return; } // sela di bar atas: peta tidak ikut tersentuh
    if (s_cat == kHStats) {
        const int k = StatHit(x, y);
        if (k >= 0) { *t = kPTab; *i = k; return; }
        if (x > kStatX - 20) *t = kPList;
    } else if (s_cat == kHBrief) *t = kPList;
    else if (s_cat == kHLoad) { s_listMode = 0; LoadHit(x, y, t, i); }
    else if (l.side.count) { *t = kPSide; *i = -2; }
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
    if (mapMode && t != kPSide) t = kPNone; // di peta hanya bar atas milik kita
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

// ---- Peta ----
// Peta digambar game sendiri selebar layar; bar atas menutup 86 satuan teratas. Game membatasi geser supaya peta
// menutupi [0, tinggi layar], jadi tepi utara peta akan selalu tertutup bar. Selama Menu_MapUpdate, asal peta dan
// posisi jari digeser ke atas setinggi bar bila yang terlihat bagian utara: batasnya pindah ke bawah bar.
// Satuan asal peta (gMobileMenu+0x7C, +0x80): 448 = tinggi layar. +0x78 = setengah lebar peta.
// Legenda dan nama daerah: gambar game ditahan (termasuk bayangan hitamnya), isinya digambar sendiri tanpa latar.
static const uint32_t kPrintGot = 0x845E90, kPrint = 0x6CDEB0, kPrintLegendRet = 0x36A6EC, kPrintZoneRet = 0x36A194;
static const uint32_t kLegendGot = 0x8430F8, kLegend = 0x526E78, kLegendRet = 0x36A6FC;
static const uint32_t kPointerGot = 0x844338, kPointer = 0x326FEC;
static const uint32_t kShadeGot = 0x8493C0, kShade = 0x6EECC0, kShadeRet = 0x36A094; // CSprite2d::DrawRect empat warna
static void (*o_print)(float, float, uint16_t*);
static void (*o_legend)(int, int, int);
static void (*o_pointer)(int, int*, int*, float*);
static void (*o_shade)(const float*, const void*, const void*, const void*, const void*);
static void (*s_setRect)(void*, const float*);
static void** s_widgets;
static float* s_legendAlpha;  // mapModeOpacity 0..1
static bool s_capture;        // hanya selama Menu_MapRender
static int s_shiftPx, s_shift; // geser jari (piksel) selama Menu_MapUpdate
static uint8_t* s_centered;   // pause yang petanya sudah dipindah ke tengah daerah yang terlihat
static struct { char text[40]; int id; } s_leg[40];
static int s_legN, s_legText;
static const uint16_t* (*s_placeAt)(void*, float, float); // CPlaceName::GetForMap
static void* s_place;
static char s_zone[64];

static bool From(void* ret, uint32_t at) { return s_capture && (uintptr_t)ret == GameBase() + at; }
static void Print_Hook(float x, float y, uint16_t* t) {
    void* ret = __builtin_return_address(0);
    if (!s_capture) {
        const uintptr_t at = (uintptr_t)ret - GameBase();
        if (HudText(at, x, y, t)) return;
        const float dx = HudHelpShift(at);
        float* wrap = HudWrap();
        if (dx > 0 && wrap) { *wrap += dx; o_print(x + dx, y, t); *wrap -= dx; return; }
    }
    if (From(ret, kPrintLegendRet)) { if (s_legText < 40) LabelW(t, s_leg[s_legText++].text, sizeof s_leg[0].text, false); return; }
    if (From(ret, kPrintZoneRet)) { LabelW(t, s_zone, sizeof s_zone, false); return; }
    o_print(x, y, t);
}
static void Legend_Hook(int x, int y, int id) {
    if (From(__builtin_return_address(0), kLegendRet)) { if (s_legN < 40) s_leg[s_legN++].id = id; return; }
    o_legend(x, y, id);
}
static void Shade_Hook(const float* r, const void* a, const void* b, const void* c, const void* d) {
    if (From(__builtin_return_address(0), kShadeRet)) return;
    if (!s_capture && HudShade((uintptr_t)__builtin_return_address(0) - GameBase(), r, a, c)) return;
    o_shade(r, a, b, c, d);
}
static void Pointer_Hook(int i, int* x, int* y, float* p) {
    o_pointer(i, x, y, p);
    if (s_shiftPx && y) *y -= s_shiftPx;
}

static bool MapBegin() {
    if (!s_widgets) return false; // hook peta tidak terpasang
    const float u = 448.f * kBarH / 720, half = *(float*)(menu + 0x78);
    float& oy = *(float*)(menu + 0x80);
    // peta dibuka game dengan pemain di tengah layar: pindahkan sekali ke tengah daerah di bawah bar
    if (s_centered != s_hub) { s_centered = s_hub; oy += u / 2; s_shift = -1; s_zone[0] = 0; }
    const int st = FingerState(Finger());
    if (st != 3 || s_shift < 0) s_shift = oy - half > (448 - 2 * half) / 2 ? 1 : 0; // selama jari menahan, tidak berganti
    if (!s_shift) return false;
    s_shiftPx = (int)(kBarH * GfxScale() + 0.5f);
    oy -= u;
    return true;
}
static void MapEnd() { *(float*)(menu + 0x80) += 448.f * kBarH / 720; s_shiftPx = 0; }

void HubForget() { s_hub = s_centered = nullptr; }

void HubRenderMap() {
    s_capture = s_widgets != nullptr;
    s_legN = s_legText = 0;
    s_mapRender();
    s_capture = false;
    if (s_legText < s_legN) s_legN = s_legText;
    // belum pernah disentuh: nama daerah tempat pemain (tengah peta saat pause dibuka)
    if (s_widgets && !s_zone[0] && s_placeAt && s_place) LabelW(s_placeAt(s_place, *(float*)(menu + 0x84), *(float*)(menu + 0x88)), s_zone, sizeof s_zone, false);
    // daerah sentuh peta (widget game) = layar di bawah bar. Tabel widget lewat GOT: SAUtils memindahkannya
    void** widgets = s_widgets ? (void**)GotFunc(0x850910, s_widgets) : nullptr;
    if (s_setRect && widgets && widgets[150]) {
        const int* rs = (const int*)GameSym("RsGlobal");
        const float r[4] = {0, (float)rs[3], (float)rs[2], kBarH * rs[3] / 720.f}; // kiri, bawah, kanan, atas
        s_setRect(widgets[150], r);
    }
}
static void DrawMapInfo(float a) {
    if (s_zone[0]) DrawTextEdge(kFontOld, s_zone, 44, 664, 76, C(kWhite, a), 3);
    const float la = a * (s_legendAlpha ? fminf(1, fmaxf(0, *s_legendAlpha)) : 1);
    if (!s_legN || la <= 0.02f) return;
    // paling banyak 10 baris per kolom, kolom berikutnya ke kiri
    const int per = s_legN <= 10 ? 10 : 11, cols = (s_legN + per - 1) / per;
    const float W = GfxWidth(), step = per == 10 ? 55 : 50, colW = 292, icon = W / 40;
    const float x0 = W - 14 - cols * colW;
    DrawTextEdge(kFontPrice, "Legend", x0 + 4, 124, 50, C(kGreen, la), 3);
    for (int i = 0; i < s_legN; i++) {
        const float x = x0 + (i / per) * colW, cy = 178 + (i % per) * step;
        const float z = FitSize(kFontBody, s_leg[i].text, 38, colW - icon - 26, 22);
        DrawTextEdge(kFontBody, s_leg[i].text, x + icon + 14, cy, z, C(kWhite, la), 2.5f);
    }
    // ikonnya digambar game (16/640 lebar layar)
    GfxFlush();
    if (la > 0.5f) for (int i = 0; i < s_legN; i++)
        o_legend((int)((x0 + (i / per) * colW) * GfxScale()), (int)((178 + (i % per) * step - icon / 2) * GfxScale()), s_leg[i].id);
    GfxState();
}
static void MapUpdate_Hook(float dt) {
    uint8_t* s = Top();
    if (!HubIs(s) || s != s_hub || s_cat != kHMap || !GfxMeasure()) { o_mapUpdate(dt); return; }
    animTime += dt > 0 && dt < 1 ? dt : 0;
    if (TouchMode()) {
        const bool ours = s_pt == kPSide;
        if (Touch(s, true) || ours || s_pt == kPSide) return; // jari di bar atas: peta tidak ikut bergeser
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
static void ClampScroll() {
    if (s_scroll > s_scrollMax) s_scroll = s_scrollMax;
    if (s_scroll < 0) s_scroll = 0;
}

static void DrawStats(float a) {
    char t[160], v[160];
    for (int i = 0; i < 8; i++) {
        Label(kStatKey[i], t, sizeof t, false);
        const bool held = s_pt == kPTab && s_ht == kPTab && s_hi == i && s_pi == i;
        SideRow(kListTop + 4 + i * StatStep(), StatStep() - 6, t, -1, i == s_statCat, held, 1);
    }
    const float top = kListTop, end = kListEnd, x0 = kStatX, x1 = GfxWidth() - 40;
    int n = s_statLine ? s_statLine(99999, (unsigned char)s_statCat) : 0;
    n = n < 0 ? 0 : n > 400 ? 400 : n;
    ClampScroll();
    float y = top - s_scroll, total = 0;
    const float rowH = 58, barW = fminf(360, (x1 - x0) * 0.36f), z = 34;
    for (int i = 0; i < n; i++) {
        s_gxt[0] = 0; s_gxt2[0] = 0;
        if (s_statBar) *s_statBar = 0;
        s_statLine(i, (unsigned char)s_statCat);
        LabelW(s_gxt, t, sizeof t, false);
        const float h = t[0] ? rowH : 16;
        const float fa = a * EdgeFade(y, h, top, end);
        if (t[0] && fa > 0.01f) {
            TitleCase(t);
            const float cy = y + h / 2;
            FillRect(x0, y + h - 1.5f, x1 - x0, 1.5f, C(kLine, fa));
            const unsigned bar = s_statBar ? *s_statBar : 0;
            float valueLeft;
            if (bar && s_statValue) {
                float f = s_statValue((unsigned short)bar) / 1000.f;
                f = f < 0 ? 0 : f > 1 ? 1 : f;
                const float bx1 = x1 - 86, bx0 = bx1 - barW;
                DrawBar3(kImgSlEmpty, bx0, cy - 13, barW, 26, fa);
                if (f > 0.005f) DrawBar3(kImgSlFull, bx0, cy - 13, fmaxf(26, barW * f), 26, fa);
                snprintf(v, sizeof v, "%d%%", (int)(f * 100 + 0.5f));
                DrawText(kFontBody, v, x1, cy, z, C(kGreen, fa), kRight);
                valueLeft = bx0 - 20;
            } else {
                LabelW(s_gxt2, v, sizeof v, false);
                Fit(v, kFontBody, z, (x1 - x0) * 0.42f);
                DrawText(kFontBody, v, x1, cy, z, C(kGreen, fa), kRight);
                valueLeft = x1 - 24 - TextWidth(kFontBody, v, z);
            }
            const float tz = FitSize(kFontBody, t, z, valueLeft - x0, z * 0.75f);
            Fit(t, kFontBody, tz, valueLeft - x0);
            DrawText(kFontBody, t, x0, cy, tz, C(kText, fa));
        }
        y += h; total += h;
    }
    if (!n) DrawText(kFontBody, "No stats yet", (x0 + x1) / 2, (top + end) / 2, 38, C(kDim, a), kCenter);
    s_scrollMax = fmaxf(0, total - (end - top));
    ScrollBar(x1 + 18, top, end, s_scroll, s_scrollMax, a);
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

static void DrawBrief(float a) {
    const float top = kListTop, end = kListEnd, x0 = 54, x1 = GfxWidth() - 40, lineH = 42, size = 36;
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
        const int n = Wrap(text, kFontBody, size, x1 - x0 - 84, lines, 16);
        if (!n) continue;
        const float h = n * lineH + 38;
        const bool newest = count == 0;
        const float fa = a * EdgeFade(y, h, top, end);
        if (fa > 0.01f) {
            // pesan terbaru di atas, ditandai pita hijau
            FillSlant(x0, x1 + 12, y, h - 10, 12, C(kWhite, (newest ? 0.1f : 0.055f) * fa));
            FillSlant(x0, x0 + 12, y, h - 10, 12, C(newest ? kGreen : kSep, fa));
            for (int k = 0; k < n; k++) {
                const float cy = y + 14 + (k + 0.5f) * lineH, la = a * EdgeFade(cy - lineH / 2, lineH, top, end);
                if (la > 0.01f) DrawText(kFontBody, lines[k], x0 + 42, cy, size, C(newest ? kWhite : kDim, la));
            }
        }
        y += h; total += h; count++;
    }
    if (!count) DrawText(kFontBody, "No briefs yet", GfxWidth() / 2, (top + end) / 2, 38, C(kDim, a), kCenter);
    s_scrollMax = fmaxf(0, total - (end - top));
    ScrollBar(x1 + 20, top, end, s_scroll, s_scrollMax, a);
}

// Nama save dari game kadang memuat tanggal di belakangnya; ditulis apa adanya
static void DrawLoad(float a) {
    int slots[10]; const int n = SlotRows(slots);
    const LoadArea A = LoadRows();
    const float rowH = SlotRowH(n), q = fminf(1, rowH / 98), h = rowH - fminf(10, rowH * 0.12f), k = 14 * q;
    char name[160], label[32];
    for (int r = 0; r < n; r++) {
        const int slot = slots[r];
        const bool used = SlotUsed(slot), conf = r == s_confirm;
        const float y0 = kLoadTop + r * rowH, cy = y0 + h / 2;
        const bool held = s_pt == kPRow && s_ht == kPRow && s_pi == r && s_hi == r;
        const bool lit = held || (conf && !s_confirmDelete);
        FillSlant(A.x0, A.x1, y0, h, k, lit ? C(kGreen, a) : conf ? C(0x4A2522, a) : C(kWhite, 0.055f * a));
        const uint32_t fg = lit ? 0x000000 : used || s_listMode == 1 ? 0xF1F3EE : 0x66705F;
        // nomor slot / autosave
        float tx = A.x0 + 92;
        if (slot == 8) { snprintf(label, sizeof label, "Auto"); tx += 34; } else snprintf(label, sizeof label, "%d", slot + 1);
        DrawText(kFontPrice, label, A.x0 + (slot == 8 ? 62 : 42), cy + 2, (slot == 8 ? 46 : 62) * q, C(lit ? 0x000000 : kGreen, a * (used || s_listMode == 1 ? 1 : 0.55f)), kCenter);
        const float right = conf ? A.x1 - 18 - 2 * ConfW() - 30 : used && s_listMode == 0 ? A.x1 - 150 : A.x1 - 30;
        if (used) {
            LabelW(s_slotName + slot * 260, name, sizeof name, false);
            if (!name[0]) snprintf(name, sizeof name, "Save %d", slot + 1);
        } else snprintf(name, sizeof name, "%s", s_listMode == 1 ? "Empty slot - tap to save here" : "Empty slot");
        const float full = conf ? fmaxf(34, 48 * q) : 54 * q, z = FitSize(kFontPrice, name, full, right - tx, full * 0.55f);
        Fit(name, kFontPrice, z, right - tx);
        DrawText(kFontPrice, name, tx, conf ? cy - h * 0.2f : cy + 2, z, C(fg, a));
        if (conf) {
            const char* ask = s_listMode == 1 ? "Overwrite this save with your current progress?" : s_confirmDelete ? "Delete this save? This cannot be undone" : "Load this save? Unsaved progress will be lost";
            DrawText(kFontBody, ask, tx, cy + h * 0.25f, FitSize(kFontBody, ask, fmaxf(28, 30 * q), right - tx, 16), C(lit ? 0x1A2A1A : kDim, a));
            const bool hy = s_pt == kPYes && s_ht == kPYes, hn = s_pt == kPNo && s_ht == kPNo;
            const float bh = h - 14 * q, by = y0 + 7 * q, bx = A.x1 - 18 - ConfW();
            char yes[32], no[32];
            Label("FEM_NO", no, sizeof no, false);
            snprintf(yes, sizeof yes, "%s", s_confirmDelete ? "Delete" : s_listMode == 1 ? "Save" : "Load");
            // baris hijau: tombol utama hitam supaya tetap menonjol
            if (lit) { FillSlant(bx + 8, bx + ConfW(), by, bh, 8, C(hy ? 0x26332A : 0x000000, a)); DrawText(kFontPrice, yes, bx + ConfW() / 2, cy + 2, 46 * q, C(kGreen, a), kCenter); }
            else ActButton(bx, by, ConfW(), bh, yes, true, hy, a, s_confirmDelete);
            ActButton(bx - ConfW() - 10, by, ConfW(), bh, no[0] ? no : "No", false, hn, a);
        } else if (used && s_listMode == 0) {
            const bool ht = s_pt == kPTrash && s_ht == kPTrash && s_pi == r && s_hi == r;
            if (ht) FillSlant(A.x1 - 128, A.x1, y0, h, k, C(kRed, a));
            DrawImg(kImgDelete, A.x1 - 71 - 27 * q, cy - 27 * q, 54 * q, 54 * q, a);
        }
    }
}

void HubRender(uint8_t* s) {
    if (s != s_hub) { s_hub = s; s_cat = kHMap; s_hubA = 0; s_mapOn = false; s_scroll = 0; ModRefresh(s); }
    s_hubA = fminf(1, s_hubA + 1.f / 10);
    // mode peta dinyalakan game sendiri (tombol peta controller): panel ikut menampilkan peta
    if (menu[0x8D] && s_cat != kHMap && !*(uint8_t**)(menu + 0x30)) { s_cat = kHMap; s_mapOn = true; }
    // layar isi baru ditutup lewat bar atau daftar kiri: tujuannya dijalankan di HubUpdate sesudah frame ini,
    // tetapi sorotan dan isi sudah memakai tujuan supaya tidak sempat kembali ke halaman lama
    const int peek = SettingsPeekSwitch(s);
    const int cat = peek >= 0 ? IdAt(peek) : s_cat;
    const SLayout l = PanelLayout(s, PosOf(cat));
    const bool map = s_cat == kHMap && cat == kHMap;
    const float a = map ? s_hubA : fminf(s_hubA, Appear(s));
    const int held = s_pt == kPSide && s_ht == kPSide && s_hi == s_pi && s_pi >= -1 ? s_pi : -2;
    PanelFrame(l, PosOf(cat), held, map, 1);
    if (map) DrawMapInfo(a);
    else if (cat == kHStats) DrawStats(a);
    else if (cat == kHBrief) DrawBrief(a);
    else if (cat == kHLoad) { s_listMode = 0; DrawLoad(a); }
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
// Bar atas daftar save: kembali, nama halaman, dan (di menu awal) New Game di kanan
static void SlotBar(Bar& b, const char* key, const char* fallback, bool newGame) {
    char t[48];
    b = {};
    BarAdd(b, kBarBack, "", kImgArrow, true, false);
    Label(key, t, sizeof t, false);
    BarAdd(b, kBarNone, t[0] && strcmp(t, key) ? t : fallback, -1, false, true);
    if (newGame) { Label("FES_NGA", t, sizeof t, false); BarAdd(b, kBarNew, t[0] && strcmp(t, "FES_NGA") ? t : "New Game", -1, true, false); }
    BarLayout(b);
}
static void BarTouch(const Bar& b, float x, float y, PressT* t) {
    const int id = BarHit(b, x, y);
    if (id == kBarBack) *t = kPBack;
    else if (id == kBarNew) *t = kPNew;
}
static int BarHeld() { return s_pt != s_ht || s_pi != s_hi ? kBarNone : s_pt == kPBack ? kBarBack : s_pt == kPNew ? kBarNew : kBarNone; }
static void TitleHit(float x, float y, PressT* t, int* i) {
    *t = kPNone; *i = 0;
    s_listMode = 0;
    if (s_card) {
        const CardLayout c = CardArrange(s_card == 1 ? kResumeMsg : kNewMsg, 2);
        const int h = CardHit(c, x, y);
        if (h >= 0) { *t = kPCard; *i = h; }
        return;
    }
    if (y <= kBarH) { Bar b; SlotBar(b, "FEP_STG", "Start Game", true); BarTouch(b, x, y, t); return; }
    LoadHit(x, y, t, i);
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
    Backdrop();
    Bar b;
    SlotBar(b, "FEP_STG", "Start Game", true);
    BarDraw(b, BarHeld(), 1);
    s_listMode = 0;
    DrawLoad(s_card ? a * 0.5f : a);
    if (s_card) {
        const char* msg = s_card == 1 ? kResumeMsg : kNewMsg;
        const CardLayout c = CardArrange(msg, 2);
        const char* labels[2] = {"No", "Yes"};
        CardDraw(c, s_card == 1 ? "Resume" : "New Game", labels, s_pt == kPCard && s_ht == kPCard && s_pi == s_hi ? s_pi : -1, -1, 1);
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
static void SaveUpdate_Hook(uint8_t* s, float dt) {
    if (!SavePanelIs(s) || s != Top() || !GfxMeasure()) { o_saveUpdate(s, dt); return; }
    if (s != s_saveScreen) { s_saveScreen = s; s_confirm = -1; s_pt = s_ht = kPNone; }
    if (TouchMode()) {
        const int f = Finger(), st = FingerState(f);
        float x, y;
        FingerDesign(f, &x, &y);
        PressT t = kPNone; int i = 0;
        s_listMode = 1;
        if (y <= kBarH) { Bar b; SlotBar(b, "FET_SG", "Save Game", false); BarTouch(b, x, y, &t); }
        else LoadHit(x, y, &t, &i);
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
    Backdrop();
    Bar b;
    SlotBar(b, "FET_SG", "Save Game", false);
    BarDraw(b, s == s_saveScreen ? BarHeld() : (int)kBarNone, 1);
    s_listMode = 1;
    DrawLoad(Appear(s));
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
    // peta: semua tempat dicek dulu, sebagian terpasang = legenda atau sentuhan tidak cocok
    *(void**)&s_setRect = GameSym("_ZN7CWidget13SetScreenRectERK5CRect");
    void** widgets = (void**)GameSym("_ZN15CTouchInterface10m_pWidgetsE");
    s_legendAlpha = (float*)GameSym("mapModeOpacity");
    *(void**)&s_placeAt = GameSym("_ZN10CPlaceName9GetForMapEff");
    s_place = GameSym("_ZN12CUserDisplay9PlaceNameE");
    const struct { const char* name; uint32_t slot, func; void* to; void** orig; } kMapSlots[] = {
        {"CFont::PrintString", kPrintGot, kPrint, (void*)Print_Hook, (void**)&o_print},
        {"CRadar::DrawLegend", kLegendGot, kLegend, (void*)Legend_Hook, (void**)&o_legend},
        {"CSprite2d::DrawRect", kShadeGot, kShade, (void*)Shade_Hook, (void**)&o_shade},
        {"LIB_PointerGetCoordinates", kPointerGot, kPointer, (void*)Pointer_Hook, (void**)&o_pointer},
    };
    bool ok = s_setRect && widgets;
    for (auto& k : kMapSlots) if (*(uintptr_t*)(GameBase() + k.slot) != GameBase() + k.func) { ok = false; Log("Peta: %s sudah diubah mod lain", k.name); }
    if (ok) {
        for (auto& k : kMapSlots) { void* o = nullptr; if (!HookSlot(k.name, k.slot, k.func, k.to, &o)) return false; *k.orig = o; }
        s_widgets = widgets;
    } else Log("Legenda dan nama daerah memakai tampilan game");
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
