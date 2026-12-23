// ModernUI - menu modern untuk GTA SA Android 2.10 arm64, ditanam di APK.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define MU_VERSION "0.11"

struct Config {
    int enabled    = 1;
    int modernMenu = 1;        // 0 = menu asli game
    int showLogo   = 1;        // 0 = judul teks
    int accent     = 0xF9BE2E; // warna utama, RRGGBB
    int fontStyle  = 1;        // 1 = font GTA (Pricedown, Diploma), 0 = font modern (Michroma)
    int modernSettings = 1;    // 0 = isi pengaturan (Game, Display, Audio, ...) memakai tampilan asli
    int modernPause = 1;
    int modernLoading = 1;     // 1 = layar loading baru (logo, bar progres) menggantikan gambar splash game       // 1 = pause digabung dengan pengaturan: peta, kategori, stats, brief
};
extern Config g_cfg;

// base.cpp
#ifdef MU_EMBED // versi tanam di APK: tanpa log, tanpa .ini, tanpa file mode aman
static inline void Log(const char*, ...) {}
#else
void Log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
#endif
void* GameSym(const char* name);
uintptr_t GameBase();
bool HookSlot(const char* name, uint32_t slot, uint32_t func, void* to, void** orig);
bool PatchWord(const char* name, uint32_t addr, uint32_t expect, uint32_t value); // satu instruksi arm64 di libGTASA
bool WriteCode(uint32_t addr, const uint32_t* w, int n);       // beberapa instruksi, tanpa syarat isi lama
bool SwapSlot(uint32_t slot, void* to, void** orig);           // seperti HookSlot, tanpa syarat isi lama
void BootFrame(); // dipanggil tiap frame menu baru, untuk mode aman

// gfx.cpp - semua ukuran dalam satuan desain: tinggi layar = 720
struct Rgba { uint8_t r, g, b, a; };
inline Rgba C(uint32_t rgb, float a = 1) { return {(uint8_t)(rgb >> 16), (uint8_t)(rgb >> 8), (uint8_t)rgb, (uint8_t)(a < 0 ? 0 : a > 1 ? 255 : a * 255 + 0.5f)}; }
inline Rgba Fade(Rgba c, float a) { c.a = (uint8_t)(c.a * (a < 0 ? 0 : a > 1 ? 1 : a)); return c; }
struct Paint { Rgba a, b; int dir; float from, to; }; // dir 0 = rata, 1 = mendatar, 2 = tegak, 3 = dari tengah ke samping (from/to dalam satuan desain)
inline Paint Solid(Rgba c) { return {c, c, 0, 0, 1}; }
inline Paint HGrad(Rgba a, Rgba b, float x0, float x1) { return {a, b, 1, x0, x1}; }
inline Paint MidGrad(Rgba mid, Rgba edge, float cx, float half) { return {mid, edge, 3, cx, half}; }
inline Paint VGrad(Rgba a, Rgba b, float y0, float y1) { return {a, b, 2, y0, y1}; }
enum FontId { kFontTitle, kFontBody, kFontBold, kFontScript }; // kFontTitle = Pricedown bila font_style=1; kFontScript = Diploma
enum Align { kLeft, kCenter, kRight };

bool  GfxBegin();       // false = belum siap (simbol/texture)
void  GfxEnd();
float GfxWidth();       // lebar layar dalam satuan desain
float GfxScale();       // piksel per satuan desain
void  FillRect(float x, float y, float w, float h, const Paint& p);
void  FillRound(float x, float y, float w, float h, float r, const Paint& p);
void  StrokeRound(float x, float y, float w, float h, float r, float t, Rgba c);
void  FillRadial(float cx, float cy, float r0, float r1, Rgba in, Rgba out);
void  FillTri(float x0, float y0, float x1, float y1, float x2, float y2, Rgba c);
void  DrawLogo(float cx, float y, float h, float alpha);
bool  HasLogo();
float TextWidth(FontId f, const char* s, float size, float track = 0);
float DrawText(FontId f, const char* s, float x, float y, float size, Rgba c, float track = 0, Align a = kLeft);
void  ToDesign(int px, int py, float* x, float* y);
bool  GfxMeasure();     // hitung ulang ukuran layar tanpa menggambar (untuk sentuhan sebelum frame pertama)

// menu.cpp
bool MenuInstall();
// settings.cpp
bool SettingsInstall();
// hub.cpp
bool HubInstall();
// mods.cpp
bool ModsInstall();
// sautils.cpp: daftarkan ModernUI ke AML sebagai SAUtils. path = berkas library ini
void SautilsRegister(const char* path);
// popup.cpp
bool PopupInstall();
// loading.cpp
bool LoadingInstall();
