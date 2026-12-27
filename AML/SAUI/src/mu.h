// SAUI - UI baru GTA SA Android 2.10 arm64 dari gambar dan huruf di OBB. Mod AML (folder mods).
#pragma once
#include <stddef.h>
#include <stdint.h>

#define SAUI_VERSION "0.5"

struct Config {
    int enabled = 1;
    int loading = 1;       // layar loading baru
    int posterTime = 12;   // detik tiap poster di menu utama, 0 = tidak berganti
    int hud = 1;           // info pemain: jam, uang, darah, armor, bintang, senjata
    int hudRadar = 1;      // cincin radar hitam
    int hudButtons = 1;    // latar tombol sentuh
    int hudText = 1;       // nama daerah, kendaraan, radio, misi, kotak bantuan
    int hudShop = 1;       // daftar toko dan daftar teks
};
extern Config g_cfg;

// base.cpp
void Log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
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
struct Pt { float x, y; };

// Warna: hijau penanda menu Android, hijau tua tombol aksi, hitam kehijauan latar
static const uint32_t kGreen = 0x93CD93, kInk = 0x0A0E0B, kAct = 0x34483A, kActHeld = 0x4A6552, kSep = 0x4D6653, kSelBg = 0x1D2A1E,
                      kWhite = 0xFFFFFF, kText = 0xF2F4EF, kTab = 0xD9DDD6, kSide = 0xC3CAC0, kLine = 0x2A352B, kCream = 0xEFE6C8, kDim = 0xAAB3A8, kRed = 0xC8463C;

// Huruf dari atlas OBB: Futura, Pricedown, Old English, Bank Gothic. Ukuran = tinggi sel huruf.
enum FontId { kFontBody, kFontPrice, kFontOld, kFontBank };
enum Align { kLeft, kCenter, kRight };

// Gambar dari OBB (texdb menu, mobile, txd). Dimuat saat pertama dipakai.
enum Img {
    kImgResume, kImgQuit, kImgPlay, kImgSettings, kImgControls, kImgDisplay, kImgAudio, kImgLanguage, kImgDelete, kImgStats, kImgBriefs, kImgSave,
    kImgSelector, kImgSlEmpty, kImgSlFull, kImgSlNub, kImgMap, kImgArrow,
    kImgRadio1, kImgRadio12 = kImgRadio1 + 11,
    kImgFont1, kImgFont2,
    kImgPoster0, kImgPoster6 = kImgPoster0 + 6,
    kImgCount
};

bool  GfxBegin();       // false = belum siap (simbol/tekstur)
void  GfxEnd();
void  GfxFlush();       // sebelum game menggambar sendiri di tengah gambar kita
bool  HudBegin();       // seperti GfxBegin, tetapi di tengah gambar game: state lama disimpan
void  HudEnd();         // dan dikembalikan
void  GfxState();       // pasang lagi state 2D sesudahnya
float GfxWidth();       // lebar layar dalam satuan desain
float GfxScale();       // piksel per satuan desain
bool  GfxMeasure();     // hitung ulang ukuran layar tanpa menggambar (untuk sentuhan sebelum frame pertama)
void  FillRect(float x, float y, float w, float h, Rgba c);
void  FillPoly(const Pt* p, int n, Rgba c); // cembung, searah jarum jam, tepi dihaluskan
void  FillSlant(float x0, float x1, float y, float h, float k, Rgba c); // jajaran genjang: atas x0..x1, bawah digeser k ke kiri
void  FillCircle(float cx, float cy, float r, Rgba c);
void  FillOval(float cx, float cy, float rx, float ry, Rgba c);
void  FillRing(float cx, float cy, float rx, float ry, float t, Rgba c); // tebal t ke luar dari rx, ry
bool  ImgReady(Img i);
void  DrawImg(Img i, float x, float y, float w, float h, float a = 1, bool flip = false, Rgba tint = {255, 255, 255, 255});
void  DrawImgCut(Img i, float x, float y, float w, float h, float cutTop, float cutBottom, float a); // hanya sisi kanan garis miring (atas, bawah layar)
void  DrawBar3(Img i, float x, float y, float w, float h, float a = 1); // ujung tetap, tengah ditarik (slider)
void  DrawMapLines(float bright); // garis peta samar di atas latar gelap
void  PosterDrop(int keepA, int keepB); // lepas poster selain dua ini
float TextWidth(FontId f, const char* s, float size);
float DrawText(FontId f, const char* s, float x, float cy, float size, Rgba c, Align a = kLeft); // cy = tengah huruf besar
void  DrawTextEdge(FontId f, const char* s, float x, float cy, float size, Rgba c, float edge, Align a = kLeft); // garis tepi hitam

bool MenuInstall();     // menu.cpp
bool SettingsInstall(); // settings.cpp
bool HubInstall();      // hub.cpp
bool ModsInstall();     // mods.cpp
void SautilsRegister(const char* path); // sautils.cpp: daftarkan sebagai SAUtils di AML
bool PopupInstall();    // popup.cpp
bool LoadingInstall();  // loading.cpp
bool HudInstall();      // hud.cpp
