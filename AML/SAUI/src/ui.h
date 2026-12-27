// Bagian bersama menu.cpp dan settings.cpp: akses ke menu game, teks GXT, latar, tombol kembali, sentuhan.
#pragma once
#include "mu.h"

namespace ui {

extern uint8_t* menu;  // gMobileMenu
extern float animTime;     // detik, untuk animasi

// gMobileMenu
uint8_t* Top();        // layar paling atas
uint8_t* Below();      // layar di bawahnya (induk)
inline bool TouchMode() { return menu[0x8E] != 0; }
inline float Appear(uint8_t* s) { float a = *(float*)(s + 0x10); return a < 0 ? 0 : a > 1 ? 1 : a; }
inline bool CanGoBack(uint8_t* s) { return s[0x14] != 0; }
inline void OnBack(uint8_t* s) { (*(void (***)(uint8_t*))s)[9](s); }

// Status jari dari game: 2 = baru ditekan, 3 = ditahan, 0 = baru dilepas, 1 = tidak ditekan
int  Finger();                       // jari yang dipakai menu (lastDevice)
int  FingerState(int f);
void FingerSetState(int f, int st);
void FingerDesign(int f, float* x, float* y); // posisi jari dalam satuan desain
void ForgetPressTime(int f);         // cegah "ketuk = lihat peta" di pause

// Satuan menu game (lebar 640 di tengah, tinggi 480) <-> satuan desain (tinggi 720)
inline float MenuX(float dx) { return (dx - GfxWidth() / 2) * (2.0f / 3) + 320; }
inline float MenuY(float dy) { return dy * (2.0f / 3); }

// Teks game (GXT) -> teks biasa. Kode format ~x~ dibuang. upper = huruf besar.
void Label(const char* key, char* out, size_t n, bool upper);
void LabelW(const uint16_t* text, char* out, size_t n, bool upper);

void Sound(int event); // 1 pilih, 2 kembali, 3 pindah

// ---- Bar atas: tombol aksi (ikon, latar hijau tua) dan tombol halaman (tulisan, latar hitam) ----
// Jarak kiri-kanan isi dan pemisah sama di semua tombol.
enum { kBarNone = -100, kBarBack = -1, kBarOptions = -3, kBarNew = -4 };
static const float kBarH = 86;
struct BarItem { int id; char text[48]; int icon; bool act, on; float x, w; };
struct Bar { int n; BarItem it[8]; float pad, size; bool stretch; }; // stretch = memenuhi lebar; kalau tidak, tombol terakhir yang act menempel di kanan
void BarAdd(Bar& b, int id, const char* text, int icon, bool act, bool on);
void BarLayout(Bar& b);                      // sesudah semua tombol ditambah
int  BarHit(const Bar& b, float x, float y); // kBarNone bila tidak kena
void BarDraw(const Bar& b, int held, float a);

// ---- Daftar kiri (kategori) ----
struct Side { int first, count, current; float top, step, h, view0, view1, max; }; // top sudah dikurangi geseran
static const float kSideW = 352;
void SideRow(float y, float h, const char* text, int icon, bool on, bool held, float a);

void Backdrop();                             // latar gelap bergaris peta
void Slider(float x, float cy, float w, float f, float a);
void Arrow(float cx, float cy, float h, bool right, float a);
void ActButton(float x, float y, float w, float h, const char* text, bool primary, bool held, float a, bool danger = false);
void ScrollBar(float x, float y0, float y1, float at, float max, float a);

}  // namespace ui

// ---- Tata letak layar bergaya Options (settings.cpp), satuan desain ----
struct SLayout {
    uint8_t* parent;      // layar induk pemilik daftar kategori (Options atau pause)
    bool hub;             // induknya layar pause gabungan
    int sideCurrent;      // urutan yang sedang terbuka
    ui::Side side;        // daftar kiri; side.count 0 = tidak ada
    int rows;
    float rowX, rowW, rowTop, rowH;
    int bigRow; float bigH; // baris stasiun radio lebih tinggi (kotak logo), -1 = tidak ada
    float valX0, valX1;   // daerah nilai di sisi kanan baris
    float rowView0, rowView1, rowMax; // daerah yang terlihat. rowTop sudah dikurangi geseran; geseran maksimum 0 = semua muat
};
inline float RowY(const SLayout& l, int i) { return l.rowTop + i * l.rowH + (l.bigRow >= 0 && i > l.bigRow ? l.bigH - l.rowH : 0); }
inline float RowH(const SLayout& l, int i) { return i == l.bigRow ? l.bigH : l.rowH; }
SLayout PanelLayout(uint8_t* parent, int current = -1000); // layar induk itu sendiri (tanpa baris)
void  PanelBar(const SLayout& l, int current, ui::Bar& b);  // isi bar atas; current = urutan yang disorot
int   PanelHit(const SLayout& l, float x, float y);         // -1 kembali, 0.. urutan, -2 tidak kena
void  PanelFrame(const SLayout& l, int current, int held, bool map, float a); // latar, bar atas, daftar kiri
void  SideLabel(const SLayout& l, int i, char* out, size_t n);
int   SideIcon(const SLayout& l, int i);
void  TitleCase(char* t);
float FitSize(FontId f, const char* text, float size, float maxW, float minSize); // ukuran yang muat
void  Fit(char* text, FontId f, float size, float maxW);    // potong dengan ...
int   SettingsTakeSwitch(uint8_t* parent);  // urutan tujuan dari daftar layar isi (-1 tidak ada)
void  SettingsClearSwitch();
int   SettingsPeekSwitch(uint8_t* parent);  // tujuan yang belum dijalankan, tanpa mengambilnya
bool  SettingsTakeReturn(uint8_t* parent);  // layar isi milik induk ini baru ditutup dengan tombol kembali
int   SettingsScreenIndex(uint8_t* s);      // 0 Controls .. 4 Language, 5 = layar milik mod lain, -1 bukan layar isi
bool  SideDrag(const SLayout& l, int st, float x, float y); // geser daftar kiri; true = jari sedang dipakai menggeser
float EdgeFade(float y, float h, float top, float bottom);  // alpha benda yang keluar dari daerah daftar

struct Setting { void* pad0; const char** names; int value, pad14, min, max, pad20, type; }; // MobileSettings::settings, 40 byte; pad14 = bawaan
static_assert(sizeof(Setting) == 40, "Setting");

// mods.cpp: menu yang ditambahkan mod lain (SAUtils)
void* GotFunc(uint32_t slot, void* fallback); // fungsi yang dipakai game sekarang (sudah termasuk hook mod lain)
int   ModCount();
void  ModLabel(int k, char* out, size_t n);
void  ModRefresh(uint8_t* pause);             // baca ulang daftar tab mod
bool  ModOpen(int k, uint8_t* pause);         // true = layar baru dibuka
bool  ModSliderText(uint8_t* row, uint8_t* screen, char* out, size_t n);

// popup.cpp: kartu popup (dipakai juga oleh layar SAUI sendiri)
struct CardLayout { float x, y, w, h; int buttons; float bx[4], by, bw[4], bh; int lines; float textY; };
CardLayout CardArrange(const char* msg, int buttons);
int  CardHit(const CardLayout& l, float x, float y);
void CardDraw(const CardLayout& l, const char* title, const char* const* labels, int held, int sel, float a); // sesudah CardArrange dengan pesan yang sama
// popup.cpp: YesNoScreen dan OkScreen
bool PopupIs(uint8_t* s);
void PopupDraw(uint8_t* s);

// hud.cpp: teks HUD yang dicetak game dari alamat ret; true = sudah digambar SAUI
bool HudText(uintptr_t ret, float x, float y, const uint16_t* t);
bool HudShade(uintptr_t ret, const float* rect, const void* c0, const void* c2); // kotak bergradasi milik HUD
float HudHelpShift(uintptr_t ret); // geseran tulisan kotak bantuan, piksel
float* HudWrap();                  // batas kanan teks game (CFont::SetWrapx)

// hub.cpp: layar pause gabungan (peta, pengaturan, stats, brief, mulai, keluar)
bool HubIs(uint8_t* s);
int  HubCount();
void HubLabel(int i, char* out, size_t n);
int  HubCurrent();
int  HubIndexOfScreen(uint8_t* s);
bool HubUpdate(uint8_t* s, float dt);   // true = sentuhan menjalankan sesuatu, Update game dilewati
void HubRender(uint8_t* s);             // sesudah GfxBegin
void HubRenderMap();                    // sebelum GfxBegin, bila panel berisi peta
bool HubWantsMap(uint8_t* s);
bool HubInstall();
void HubForget();                       // pause baru dibuka di alamat yang sama dengan yang lama: mulai lagi dari Map
int  HubOptionsPos();                   // urutan kategori Options yang terakhir dibuka
bool HubIsOption(int pos);              // urutan ini kategori di dalam Options
int  HubPosOf(int what);                // 0 Map, 1 Brief, 2 Stats, 3 Load, 4 Exit
// menu.cpp: poster penuh dengan panel miring di kiri (menu utama dan loading)
void PosterScreen(float panelTop, bool cycle, float a);
// hub.cpp: panel Start Game menu awal
bool TitleLoadAvailable();
bool TitleLoadActive(uint8_t* s);
void TitleLoadOpen(uint8_t* s, void (*resume)());
void TitleLoadBack();
bool TitleLoadUpdate(uint8_t* s);
void TitleLoadDraw(uint8_t* s, float a);
// loading.cpp
bool LoadingWanted();
void LoadingFrame();
// hub.cpp: layar Save safehouse
bool SavePanelIs(uint8_t* s);
void SavePanelDraw(uint8_t* s);

// settings.cpp untuk menu.cpp
bool SettingsActive(uint8_t* s);       // layar ini digambar oleh settings.cpp
bool SettingsMorph(uint8_t* s);        // layar Options sedang berpindah kategori: tampilkan bingkai pengaturan
bool SettingsAuto(uint8_t* s);
void SettingsAutoReset();
bool SettingsSwitch(uint8_t* s);       // jalankan perpindahan kategori yang tertunda (true = sudah)
void SettingsDraw(uint8_t* s, bool options);
int  SettingsOptionsHit(uint8_t* s, float x, float y);
bool SettingsOwnsOptions(uint8_t* s);
extern int g_optionsHeld;
extern unsigned g_frame; // bertambah tiap MobileMenu::Render
