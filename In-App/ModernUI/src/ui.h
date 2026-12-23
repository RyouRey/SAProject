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
inline Rgba Accent(float a = 1) { return C((uint32_t)g_cfg.accent, a); }
float SafeX();         // jarak aman dari tepi kiri/kanan

void Background(float dim);
void BackButton(float cx, float cy, bool pressed, float a);
void Chevron(float cx, float cy, float size, bool right, Rgba c);

}  // namespace ui

// ---- Bingkai panel (settings.cpp): kolom kategori di kiri, panel isi di kanan, satuan desain ----
struct SLayout {
    uint8_t* parent;      // layar induk pemilik daftar kategori (Options atau pause)
    bool hub;             // induknya layar pause gabungan
    int sideCount, sideCurrent;
    float sideX, sideW, sideTop, sideStep, sideH;
    float panX, panY, panW, panH;
    int rows;
    float rowX, rowW, rowTop, rowH;
    float valX0, valX1;   // daerah nilai di sisi kanan baris
    // daerah yang terlihat. rowTop dan sideTop sudah dikurangi geseran; geseran maksimum 0 = semua muat
    float rowView0, rowView1, rowMax, sideView0, sideView1, sideMax;
};
SLayout PanelLayout(uint8_t* parent);          // tata letak layar induk itu sendiri (tanpa baris)
struct PanelArgs {
    float a = 1;              // alpha isi layar ini
    bool map = false;         // panel berisi peta game: tidak ditutup latar
    int highlight = -1, held = -2;
    bool backHeld = false;
    int head = -2;            // kategori yang namanya ditulis di atas panel (-2 = sama dengan highlight, -1 = tidak ada)
    float headA = 1;
    const char* headText = nullptr; // judul panel selain nama kategori (layar milik mod lain)
    const char* hint = nullptr;
};
float PanelFrame(uint8_t* s, const SLayout& l, const PanelArgs& p); // gambar bingkai, hasil = alpha bingkai
int   PanelHit(const SLayout& l, float x, float y);                   // -1 kembali, 0.. kategori, -2 tidak kena
void  SideLabel(const SLayout& l, int i, char* out, size_t n);
void  TitleCase(char* t);
void  Fit(char* text, FontId f, float size, float track, float maxW);
int   SettingsTakeSwitch(uint8_t* parent);  // kategori tujuan dari daftar samping layar isi (-1 tidak ada)
void  SettingsClearSwitch();
int   SettingsPeekSwitch(uint8_t* parent);  // tujuan yang belum dijalankan, tanpa mengambilnya
bool  SettingsTakeReturn(uint8_t* parent);  // layar isi milik induk ini baru ditutup dengan tombol kembali
int   SettingsScreenIndex(uint8_t* s);      // 0 Controls .. 4 Language, 5 = layar milik mod lain, -1 bukan layar isi
bool  SideDrag(const SLayout& l, int st, float x, float y); // geser kolom kiri; true = jari sedang dipakai menggeser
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

// popup.cpp: kartu popup (dipakai juga oleh layar ModernUI sendiri)
struct CardLayout { float x, y, w, h; int buttons; float bx[4], by, bw[4], bh; int lines; float textY; };
CardLayout CardArrange(const char* msg, int buttons);
int  CardHit(const CardLayout& l, float x, float y);
void CardDraw(const CardLayout& l, const char* title, const char* const* labels, int held, int sel, float a); // sesudah CardArrange dengan pesan yang sama
// popup.cpp: YesNoScreen dan OkScreen
bool PopupIs(uint8_t* s);
void PopupDraw(uint8_t* s);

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
