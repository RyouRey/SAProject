// SAUtils di dalam ModernUI: mod lain yang memerlukan SAUtils tidak perlu libSAUtils64.so.
//
// Caranya: library ini dimuat sebelum libAML.so. libAML.so dibuka lebih dulu (JNI_OnLoad-nya tetap dijalankan sesudah
// itu oleh System.loadLibrary), lalu ModernUI didaftarkan ke daftar mod AML dengan GUID SAUtils dan antarmukanya
// ("SAUtils") didaftarkan juga. AML lalu memperlakukannya seperti mod biasa: dependensi mod lain terpenuhi dan
// OnModPreLoad di bawah dipanggil. Kalau libSAUtils64.so masih ada di folder mods, AML menolaknya karena GUID-nya
// sudah ada, jadi keduanya tidak pernah aktif bersamaan.
//
// Perilaku dan urutan fungsi mengikuti SAUtils 1.6 (https://github.com/AndroidModLoader/SAUtils), lisensi MIT:
//   Copyright (c) 2021 AndroidModLoader
//   Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
//   documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
//   rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to
//   permit persons to whom the Software is furnished to do so, subject to the following conditions: The above copyright
//   notice and this permission notice shall be included in all copies or substantial portions of the Software.
//   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
//   WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS
//   OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
//   OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
//
// Yang sengaja berbeda dari aslinya:
//  - hook yang jarang dipakai (render ped, kendaraan, objek, radar, pencarian tekstur, pemain) baru dipasang saat ada mod
//    yang memintanya, supaya tidak bentrok tanpa perlu
//  - layar game ditambah lewat constructor-nya, bukan dengan menimpa kode di tengah fungsi
//  - "Mods settings" hanya muncul kalau ada isinya
//  - AddIMG: arsip didaftarkan sebelum game membaca daftar isinya (di 1.6 terlambat, jadi isinya tidak pernah terbaca)
//  - GetSettingValuePointer memakai nomor yang diminta, dan tombol tab membaca daftar yang benar
#include "ui.h"
#include <dlfcn.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

namespace sa {

template <class T> struct Vec {
    T* p; int n, cap;
    void add(T v) {
        if (n == cap) {
            const int c = cap ? cap * 2 : 8;
            T* q = (T*)malloc(sizeof(T) * c);
            if (!q) return;
            if (p) { memcpy((void*)q, (void*)p, sizeof(T) * n); free(p); }
            p = q; cap = c;
        }
        p[n++] = v;
    }
};
template <class T> static T* New() { T* t = (T*)malloc(sizeof(T)); if (t) memset((void*)t, 0, sizeof(T)); return t; }
static void Copy(char* d, const char* s, size_t n) { size_t i = 0; for (; s && s[i] && i + 1 < n; i++) d[i] = s[i]; d[i] = 0; }

typedef void (*Fn)();
typedef void (*FnData)(void*);
typedef void (*FnPlayer)(uintptr_t);
typedef void* (*FnTexture)(const char*);
typedef void (*FnChanged)(int, int, void*);
typedef const char* (*FnDrawn)(int, void*);
typedef void (*FnButton)(uintptr_t);
struct Command { uint16_t op; char args[16]; };

enum { kController, kGame, kDisplay, kAudio, kLanguage, kMods, kTabs };       // eTypeOfSettings; tab buatan mod mulai dari kTabs
enum { kChoice, kSlider, kButton };                                              // eTypeOfItem
enum { kLocMain, kLocPause, kLocStart, kLocSettings, kLocs };                    // eSettingsTabButtonLoc
enum { kOnEffects, kOnMenu, kOnHud, kOnPed, kOnVehicle, kOnObject, kOnRadar, kOnMap, kRenders };

struct Added { int id, tab, kind, saved; char name[64]; FnChanged changed; FnDrawn drawn; FnButton pressed; void* data; };
struct Tab { char name[64], icon[64]; bool page; FnData fn; void* data; };
struct TexDb { char name[64]; uintptr_t db; int type; bool registered; };

static const int kMaxSettings = 1200, kFirst = 37, kMaxWidgets = 255, kGameWidgets = 190, kMaxImg = 32;
static Setting s_table[kMaxSettings];
static int s_lastId = kFirst - 1;
static void* s_newWidgets[kMaxWidgets];
static void** s_oldWidgets;
static Vec<Added*> s_added;
static Vec<Tab*> s_tabs, s_buttons[kLocs];
static Vec<TexDb*> s_dbs;
static Vec<char*> s_imgs;
static Vec<Fn> s_onWidgets, s_onRw;
static Vec<FnPlayer> s_onPlayer, s_onPlayerPost;
static Vec<FnTexture> s_onTexture;
static Vec<FnData> s_onRender[kRenders];
static bool s_started, s_active;
static void* s_aml;

template <class F> static F Sym(const char* n) { return (F)GameSym(n); }
// simbol yang dipakai satu tempat saja: dicari sekali
#define SYM(type, name) ([]() { static __typeof__(type) f = Sym<__typeof__(type)>(name); return f; }())
static uint8_t* Base() { return (uint8_t*)GameBase(); }
template <class F> static bool Swap(uint32_t slot, F to, F* orig) { void* o = nullptr; if (!SwapSlot(slot, (void*)to, &o)) return false; *orig = (F)o; return true; }

static Added* Find(int id) { for (int i = 0; i < s_added.n; i++) if (s_added.p[i]->id == id) return s_added.p[i]; return nullptr; }
static int Add(int tab, int kind, const char* name, int v, int lo, int hi, const char** names, FnChanged changed, FnDrawn drawn, FnButton pressed, void* data) {
    if (kind != kButton && s_lastId + 1 >= kMaxSettings) return -1;
    Added* a = New<Added>();
    if (!a) return -1;
    a->id = kind == kButton ? -1 : ++s_lastId;
    a->tab = tab; a->kind = kind; a->saved = v; a->changed = changed; a->drawn = drawn; a->pressed = pressed; a->data = data;
    Copy(a->name, name, sizeof a->name);
    if (a->id >= 0) {
        Setting& s = s_table[a->id];
        s = {};
        s.names = names; s.value = s.pad14 = v; s.min = lo; s.max = hi; s.type = kind == kSlider ? 1 : 0;
    }
    s_added.add(a);
    return a->id;
}

// ================= Baris di layar pengaturan =================
static const uint32_t kVtAction = 0x825F38, kVtSetting = 0x825F90, kVtDisplay = 0x8260A0;
static void Nothing(uint8_t*, int) {}
static void AddRows(uint8_t* s, int tab) {
    void (*add)(uint8_t*, void*) = SYM(void (*)(uint8_t*, void*), "_ZN12SelectScreen7AddItemEPNS_13MenuSelectionE");
    int& n = *(int*)(s + 0x24);
    uint8_t**& rows = *(uint8_t***)(s + 0x28);
    // "kembalikan ke bawaan" tetap paling bawah
    const int before = n;
    uint8_t* last = n > 0 ? rows[n - 1] : nullptr;
    if (last && !(*(uintptr_t*)last == GameBase() + kVtAction && *(const char**)(last + 8) && !strcmp(*(const char**)(last + 8), "MOB_RTD"))) last = nullptr;
    for (int i = 0; add && i < s_added.n; i++) {
        const Added* a = s_added.p[i];
        if (a->tab != tab) continue;
        uint8_t* r = (uint8_t*)malloc(0x28); // ukuran SettingSelection; dihapus game bersama layarnya
        if (!r) return;
        memset(r, 0, 0x28);
        *(uintptr_t*)r = GameBase() + (a->kind == kButton ? kVtAction : kVtSetting);
        *(const char**)(r + 8) = a->name;
        if (a->kind == kButton) *(void**)(r + 0x10) = a->pressed ? (void*)a->pressed : (void*)Nothing;
        else *(int*)(r + 0x10) = a->id;
        add(s, r);
    }
    if (last && n > before) {
        for (int i = before - 1; i < n - 1; i++) rows[i] = rows[i + 1];
        rows[n - 1] = last;
    }
}
static void* (*o_ctor[5])(uint8_t*);
template <int T> static void* Screen_Hook(uint8_t* s) { o_ctor[T](s); AddRows(s, T); return s; }

// Layar ditutup: nilai yang berubah dilaporkan ke modnya
static void (*o_destroy)(uint8_t*);
static void Destroy_Hook(uint8_t* s) {
    const int n = *(int*)(s + 0x24);
    uint8_t** rows = *(uint8_t***)(s + 0x28);
    for (int i = 0; rows && i < n; i++) {
        if (!rows[i] || *(uintptr_t*)rows[i] != GameBase() + kVtSetting || *(int*)(rows[i] + 0x10) < kFirst) continue;
        Added* a = Find(*(int*)(rows[i] + 0x10));
        if (!a) continue;
        const int was = a->saved, now = s_table[a->id].value;
        if (was == now) continue;
        a->saved = now;
        if (a->changed) a->changed(was, now, a->data);
    }
    o_destroy(s);
}

// Teks slider buatan mod, dan teks yang bukan kunci GXT. mods.cpp menanyakannya lewat jalur yang sama dengan SAUtils asli.
static int s_slider;
static void (*o_ascii)(const char*, uint16_t*);
static void Ascii_Hook(const char* t, uint16_t* out) {
    if (s_slider) {
        const Added* a = Find(s_slider);
        s_slider = 0;
        if (a && a->drawn) if (const char* x = a->drawn(s_table[a->id].value, a->data)) t = x;
    }
    o_ascii(t, out);
}
struct P2 { float x, y; };
static void (*o_row)(uint8_t*, uint8_t*, P2, P2, float);
static void Row_Hook(uint8_t* r, uint8_t* s, P2 at, P2 size, float sel) {
    const int id = *(int*)(r + 0x10);
    s_slider = id >= kFirst && id < kMaxSettings && s_table[id].type == 1 ? id : 0;
    o_row(r, s, at, size, sel);
    s_slider = 0;
}
static const uint16_t* (*o_text)(void*, const char*);
static const uint16_t* Text_Hook(void* self, const char* key) {
    const uint16_t* t = o_text(self, key);
    if (!key || t != SYM(const uint16_t*, "GxtErrorString")) return t;
    static uint16_t raw[128];
    int i = 0;
    for (; key[i] && i < 127; i++) raw[i] = (uint8_t)key[i];
    raw[i] = 0;
    return raw;
}

// ================= Item di layar Options dan menu utama =================
static const int kMaxExtra = 40;
struct Extra { uint8_t* screen; int first, n; Tab* tab[kMaxExtra]; int type[kMaxExtra]; };
static Extra s_opt, s_menu;
static void OpenPage(const char* title, int tab) {
    void (*ctor)(uint8_t*, const char*, bool) = SYM(void (*)(uint8_t*, const char*, bool), "_ZN16CharSelectScreenC2EPKcb");
    void (*push)(uint8_t*, bool) = SYM(void (*)(uint8_t*, bool), "_ZN10MenuScreen10PushScreenEPS_b");
    uint8_t* s = ctor && push ? (uint8_t*)malloc(0x60) : nullptr; // ukuran DisplayScreen
    if (!s) return;
    memset(s, 0, 0x60);
    ctor(s, title, true);
    *(uintptr_t*)s = GameBase() + kVtDisplay;
    AddRows(s, tab);
    push(s, false);
}
static void Press(const Extra& e) {
    const int i = e.screen ? *(int*)(e.screen + 0x48) - e.first : -1;
    if (i < 0 || i >= e.n) return;
    const Tab* t = e.tab[i];
    if (!t) OpenPage("Mods Settings", kMods);
    else if (t->page) OpenPage(t->name, e.type[i]);
    else if (t->fn) t->fn(t->data);
}
static void PressOption() { Press(s_opt); }
static void PressMenu() { Press(s_menu); }

struct MenuItem { void* icon; const char* text; void (*run)(); };
static bool Reserve(uint8_t* s, unsigned want) {
    unsigned& cap = *(unsigned*)(s + 0x58);
    MenuItem*& items = *(MenuItem**)(s + 0x60);
    if (want <= cap) return true;
    const unsigned c = want * 4 / 3 + 3; // sama seperti OSArray di game
    MenuItem* q = (MenuItem*)malloc(c * sizeof(MenuItem));
    if (!q) return false;
    if (items) { memcpy(q, items, *(unsigned*)(s + 0x5C) * sizeof(MenuItem)); free(items); }
    items = q; cap = c;
    return true;
}
static void AddItem(uint8_t* s, Extra& e, Tab* t, int type, void (*run)()) {
    unsigned& n = *(unsigned*)(s + 0x5C);
    if (e.n >= kMaxExtra || !Reserve(s, n + 1)) return;
    MenuItem* items = *(MenuItem**)(s + 0x60);
    void* (*tex)(const char*) = SYM(void* (*)(const char*), "_ZN22TextureDatabaseRuntime10GetTextureEPKc");
    void* icon = tex && t && t->icon[0] ? tex(t->icon) : nullptr;
    if (!icon && tex) icon = tex("menu_mainsettings");
    if (icon) ++*(int*)((uint8_t*)icon + 0x64); // refCount; dilepas game bersama layarnya
    items[n++] = {icon, t ? t->name : "Mods settings", run};
    e.tab[e.n] = t; e.type[e.n] = type; e.n++;
}
static void* (*o_options)(uint8_t*);
static void* Options_Hook(uint8_t* s) {
    o_options(s);
    s_opt.screen = s; s_opt.n = 0; s_opt.first = *(int*)(s + 0x5C);
    for (int i = 0; i < s_added.n; i++) if (s_added.p[i]->tab == kMods) { AddItem(s, s_opt, nullptr, kMods, PressOption); break; }
    for (int i = 0; i < s_tabs.n; i++) AddItem(s, s_opt, s_tabs.p[i], kTabs + i, PressOption);
    return s;
}
static void (*o_menu)(uint8_t*);
static void Menu_Hook(uint8_t* s) {
    o_menu(s);
    unsigned& n = *(unsigned*)(s + 0x5C);
    const Vec<Tab*>& own = s_buttons[s[0x15] ? kLocPause : kLocMain];
    if (!n || !Reserve(s, n + own.n + s_buttons[kLocStart].n)) return; // tempat untuk semuanya sekaligus
    const MenuItem quit = (*(MenuItem**)(s + 0x60))[--n]; // Quit tetap paling bawah
    s_menu.screen = s; s_menu.n = 0; s_menu.first = (int)n;
    for (int i = 0; i < own.n; i++) AddItem(s, s_menu, own.p[i], 0, PressMenu);
    // layar Start Game diganti panel ModernUI, jadi tombol mod untuk layar itu ditaruh di menu awal
    if (!s[0x15]) for (int i = 0; i < s_buttons[kLocStart].n; i++) AddItem(s, s_menu, s_buttons[kLocStart].p[i], 0, PressMenu);
    (*(MenuItem**)(s + 0x60))[n++] = quit;
}

// ================= Kejadian game =================
static void Run(const Vec<FnData>& v, void* arg) { for (int i = 0; i < v.n; i++) v.p[i](arg); }
static void (*o_widgets)();
static void Widgets_Hook() {
    o_widgets();
    memcpy(s_oldWidgets, s_newWidgets, sizeof(void*) * kGameWidgets); // untuk mod dan CLEO lama yang membaca tabel asli
    for (int i = 0; i < s_onWidgets.n; i++) s_onWidgets.p[i]();
}
static void LoadDb(TexDb* d) {
    uintptr_t (*load)(const char*, bool, int) = SYM(uintptr_t (*)(const char*, bool, int), "_ZN22TextureDatabaseRuntime4LoadEPKcb21TextureDatabaseFormat");
    void (*reg)(uintptr_t) = SYM(void (*)(uintptr_t), "_ZN22TextureDatabaseRuntime8RegisterEPS_");
    d->db = load ? load(d->name, false, d->type) : 0;
    if (d->db && d->registered && reg) reg(d->db);
}
static bool s_rwReady;
static uintptr_t (*o_rw)(void*);
static uintptr_t Rw_Hook(void* p) {
    const uintptr_t r = o_rw(p);
    s_rwReady = true;
    for (int i = 0; i < s_onRw.n; i++) s_onRw.p[i]();
    for (int i = 0; i < s_dbs.n; i++) if (!s_dbs.p[i]->db) LoadDb(s_dbs.p[i]);
    return r;
}
static uintptr_t (*o_init2)(const char*);
static uintptr_t Init2_Hook(const char* dat) { const uintptr_t r = o_init2(dat); s_started = true; return r; }
static void (*o_player)(uint8_t*, int);
static void Player_Hook(uint8_t* self, int i) {
    if (!i) for (int k = 0; k < s_onPlayer.n; k++) s_onPlayer.p[k]((uintptr_t)self);
    o_player(self, i);
    if (!i) for (int k = 0; k < s_onPlayerPost.n; k++) s_onPlayerPost.p[k]((uintptr_t)self);
}
static void* (*o_texture)(const char*);
static void* Texture_Hook(const char* n) {
    for (int i = 0; i < s_onTexture.n; i++) if (void* t = s_onTexture.p[i](n)) return t;
    return o_texture(n);
}
static void (*o_effects)();
static void Effects_Hook() { o_effects(); Run(s_onRender[kOnEffects], nullptr); }
static void (*o_menuDraw)(void*);
static void MenuDraw_Hook(void* s) { o_menuDraw(s); Run(s_onRender[kOnMenu], s); }
static void (*o_entity[3])(void*);
template <int K> static void Entity_Hook(void* e) { o_entity[K](e); Run(s_onRender[kOnPed + K], e); }
static void (*o_blips)(float);
static void Blips_Hook(float size) {
    o_blips(size);
    const Vec<FnData>& v = s_onRender[ui::menu && ui::menu[0x8C] ? kOnMap : kOnRadar]; // MobileMenu::DisplayingMap
    for (int i = 0; i < v.n; i++) { float f = size; v.p[i](&f); }
}

// Hook yang baru dipasang saat diminta. Permintaan sebelum OnModPreLoad ditunda sampai di sana.
static bool AmlHook(const char* sym, void* to, void** orig) {
    void* f = GameSym(sym);
    return s_aml && f && (*(bool (***)(void*, void*, void*, void**))s_aml)[6](s_aml, f, to, orig); // IAML::Hook
}
static void InstallWanted() {
    static bool player, texture, render[kRenders];
    if (!s_active) return;
    if (!player && (s_onPlayer.n || s_onPlayerPost.n)) player = Swap(0x846998, Player_Hook, &o_player);
    if (!texture && s_onTexture.n) texture = Swap(0x8477C8, Texture_Hook, &o_texture);
    #define WANT(k, expr) if (!render[k] && s_onRender[k].n) { render[k] = true; if (!(expr)) Log("SAUtils: hook gambar %d gagal", k); }
    WANT(kOnEffects, AmlHook("_Z13RenderEffectsv", (void*)Effects_Hook, (void**)&o_effects))
    WANT(kOnMenu, Swap(0x846FE8, MenuDraw_Hook, &o_menuDraw))
    WANT(kOnPed, AmlHook("_ZN4CPed6RenderEv", (void*)Entity_Hook<0>, (void**)&o_entity[0]))
    WANT(kOnVehicle, AmlHook("_ZN8CVehicle6RenderEv", (void*)Entity_Hook<1>, (void**)&o_entity[1]))
    WANT(kOnObject, AmlHook("_ZN7CObject6RenderEv", (void*)Entity_Hook<2>, (void**)&o_entity[2]))
    #undef WANT
    if ((s_onRender[kOnRadar].n || s_onRender[kOnMap].n) && !render[kOnRadar]) render[kOnRadar] = render[kOnMap] = Swap(0x83DED0, Blips_Hook, &o_blips);
}

// ================= Arsip IMG =================
// LimitAdjustment sudah menambah tempatnya. Tanpa LimitAdjustment, tabelnya ditambah di sini dengan cara yang sama.
struct ImgFile { char name[40]; uint8_t registered, pad[3]; int handle; };
static_assert(sizeof(ImgFile) == 48, "ImgFile");
static ImgFile s_files[kMaxImg + 1]; // +1: game mengintip satu entri setelah batas
static bool s_ownImg;
static int (*o_cdOpen)(const char*, bool);
static int CdOpen_Hook(const char* name, bool b) { // game membuka ulang semua IMG tiap new game: pakai pegangan yang lama
    const char* names = SYM(const char*, "gCdImageNames");
    void** handles = (void**)(Base() + 0x8EAA40);
    for (int i = 0; names && i < 32; i++) if (handles[i] && !strcmp(names + i * 64, name)) return (int)((uint32_t)i << 24);
    return o_cdOpen(name, b);
}
static int AddImg_Hook(const char* name, bool registered) {
    for (int i = 0; i < kMaxImg; i++) {
        if (s_files[i].name[0]) continue;
        if (strlen(name) >= sizeof s_files[i].name) return 0;
        Copy(s_files[i].name, name, sizeof s_files[i].name);
        s_files[i].handle = CdOpen_Hook(name, false);
        s_files[i].registered = registered;
        return i;
    }
    return 0;
}
static int AddImg(const char* name) { return ((int (*)(const char*, bool))GotFunc(0x8453A8, nullptr))(name, true); }
static void (*o_imgInit2)();
static void ImgInit2_Hook() {
    if (s_ownImg) memset(s_files, 0, sizeof s_files);
    o_imgInit2();
    for (int i = 0; i < s_imgs.n; i++) AddImg(s_imgs.p[i]);
}
static void InstallImg() {
    const uint32_t a = 0x5578BC, b = 0x55768C, old = 0xF1001A7F, now = 0xF100027F | (uint32_t)(kMaxImg - 2) << 10; // cmp x19, #(jumlah - 2)
    if (*(uintptr_t*)(Base() + 0x8453A8) == GameBase() + 0x39155C && *(uint32_t*)(Base() + a) == old && *(uint32_t*)(Base() + b) == old) {
        void* unused;
        int (*orig)(const char*, bool);
        if (Swap(0x840FE8, CdOpen_Hook, &o_cdOpen) && WriteCode(a, &now, 1) && WriteCode(b, &now, 1) && SwapSlot(0x84B5D0, s_files, &unused))
            s_ownImg = Swap(0x8453A8, AddImg_Hook, &orig);
    }
    Swap(0x848000, ImgInit2_Hook, &o_imgInit2);
}

// ================= Widget =================
struct Loop { uint32_t at; bool bytes; };
static bool InstallWidgets() {
    // batas jumlah widget di semua perulangan CTouchInterface: 190 -> 255
    static const Loop kLoops[] = {{0x36D12C, true}, {0x36ED78, true}, {0x36FABC, true}, {0x36FAE8, true}, {0x36F79C, true}, {0x36F86C, true}, {0x36FBC8, true},
                                  {0x36F56C, false}, {0x36F5F8, false}, {0x36F6F0, false}, {0x36F990, false}, {0x371BB8, false}};
    const uint32_t vis = 0x36FC20; // mov w20, #189
    for (const Loop& l : kLoops) {
        const uint32_t w = *(uint32_t*)(Base() + l.at);
        if ((w & 0xFFC0001F) != 0xF100001F || (w >> 10 & 0xFFF) != (l.bytes ? kGameWidgets * 8u : kGameWidgets - 1u)) return false; // cmp xN, #batas
    }
    if (*(uint32_t*)(Base() + vis) != (0x52800014u | (kGameWidgets - 1) << 5)) return false;
    for (const Loop& l : kLoops) {
        const uint32_t w = (*(uint32_t*)(Base() + l.at) & ~(0xFFFu << 10)) | (l.bytes ? kMaxWidgets * 8u : kMaxWidgets - 1u) << 10;
        if (!WriteCode(l.at, &w, 1)) return false;
    }
    const uint32_t w = 0x52800014u | (kMaxWidgets - 1) << 5;
    if (!WriteCode(vis, &w, 1)) return false;
    void* o = nullptr;
    if (!SwapSlot(0x850910, s_newWidgets, &o)) return false;
    s_oldWidgets = (void**)o;
    return Swap(0x8459D8, Widgets_Hook, &o_widgets);
}
static uint8_t* W(int id) { void** t = (void**)GotFunc(0x850910, nullptr); return t && id >= 0 && id < (t == s_newWidgets ? kMaxWidgets : kGameWidgets) ? (uint8_t*)t[id] : nullptr; }
static void SetIcon(void** sprite, void* tex) {
    void (*destroy)(void*) = SYM(void (*)(void*), "_Z16RwTextureDestroyP9RwTexture");
    void* (*copy)(void*) = SYM(void* (*)(void*), "_ZN15CClothesBuilder11CopyTextureEP9RwTexture");
    if (*sprite && destroy) destroy(*sprite);
    *sprite = tex && copy ? copy(tex) : nullptr;
    if (*sprite) *(uint32_t*)((uint8_t*)*sprite + 0x60) = *(uint32_t*)((uint8_t*)tex + 0x60); // filterAddressing
}
static void SetIcon(void* sprite, const char* name) { if (auto f = SYM(void (*)(void*, const char*), "_ZN9CSprite2d10SetTextureEPc")) f(sprite, name); }

// ================= Gambar dan model =================
static void* LoadImage(void* (*read)(const char*), const char* file, int extra) {
    auto format = SYM(void (*)(void*, int, int*, int*, int*, int*), "_Z23RwImageFindRasterFormatP7RwImageiPiS1_S1_S1_");
    auto create = SYM(void* (*)(int, int, int, int), "_Z14RwRasterCreateiiii");
    auto fill = SYM(void* (*)(void*, void*), "_Z20RwRasterSetFromImageP8RwRasterP7RwImage");
    auto texture = SYM(void* (*)(void*), "_Z15RwTextureCreateP8RwRaster");
    auto destroy = SYM(void (*)(void*), "_Z14RwImageDestroyP7RwImage");
    void* img = read ? read(file) : nullptr;
    if (!img) return nullptr;
    int w, h, d, f;
    format(img, 4, &w, &h, &d, &f); // rwRASTERTYPETEXTURE
    void* tex = nullptr;
    if (void* r = create(w, h, d, f | extra)) { fill(r, img); tex = texture(r); }
    destroy(img);
    return tex;
}

// ================= Pool =================
struct Pool { uint8_t* items; int8_t* flags; int size; };
struct PoolInfo { const char *sym, *get; int bytes; };
static const PoolInfo kPools[] = {{"_ZN6CPools11ms_pPedPoolE", "_ZN6CPools6GetPedEi", 0x9C8}, {"_ZN6CPools15ms_pVehiclePoolE", "_ZN6CPools10GetVehicleEi", 0xC68}, {"_ZN6CPools14ms_pObjectPoolE", "_ZN6CPools9GetObjectEi", 0x220}};
static Pool* GetPool(int t) { if (t < 0 || t > 2) return nullptr; Pool** p = Sym<Pool**>(kPools[t].sym); return p ? *p : nullptr; }
static void* PoolAt(int t, int i) { Pool* p = GetPool(t); return p && i >= 0 && i < p->size && p->flags[i] >= 0 ? p->items + (size_t)i * kPools[t].bytes : nullptr; }
static int PoolIndex(int t, void* e) {
    Pool* p = GetPool(t);
    if (!p || !e || (uint8_t*)e < p->items || (uint8_t*)e >= p->items + (size_t)p->size * kPools[t].bytes) return -1;
    const int i = (int)(((uint8_t*)e - p->items) / kPools[t].bytes);
    return p->flags[i] >= 0 ? i : -1;
}
static int PoolRef(int t, void* e) { const int i = PoolIndex(t, e); return i < 0 ? -1 : i << 8 | (uint8_t)GetPool(t)->flags[i]; }
static void* FromRef(int t, int ref) { return ref > 0 || ref == 0 ? PoolAt(t, ref >> 8) : nullptr; }

// ================= Perintah skrip =================
static int RunCommand(const Command* c, va_list ap) {
    static uint8_t thread[0x200], code[2048]; // CRunningScript 0x130
    static void (*process)(void*) = Sym<void (*)(void*)>("_ZN14CRunningScript17ProcessOneCommandEv");
    if (!process || !c) return 0;
    uint32_t* locals = (uint32_t*)(thread + 0x6C);
    uint32_t* out[16];
    uint16_t vars = 0;
    size_t n = 2;
    memcpy(code, &c->op, 2);
    memset(locals, 0, 4 * 32);
    for (int i = 0; i < 16 && c->args[i]; i++) {
        switch (c->args[i]) {
        case 'i': case 'd': case 'b': {
            int v = va_arg(ap, int);
            if (c->args[i] == 'b') v = v != 0;
            code[n++] = 1; memcpy(code + n, &v, 4); n += 4;
            break;
        }
        case 'f': { const float v = (float)va_arg(ap, double); code[n++] = 6; memcpy(code + n, &v, 4); n += 4; break; }
        case 'v': case 'p': {
            uint32_t* v = va_arg(ap, uint32_t*);
            code[n++] = 3; memcpy(code + n, &vars, 2); n += 2;
            locals[vars] = v ? *v : 0;
            out[vars++] = v;
            break;
        }
        case 's': {
            const char* s = va_arg(ap, const char*);
            const size_t len = strlen(s) < 100 ? strlen(s) : 100;
            code[n++] = 0x0E; code[n++] = (uint8_t)len; memcpy(code + n, s, len); n += len;
            break;
        }
        case 'z': code[n++] = 0; break;
        default: Log("SAUtils: opcode %04X, jenis argumen tidak dikenal (%.16s)", c->op, c->args); return 0;
        }
    }
    *(uint8_t**)(thread + 0x20) = code;
    process(thread);
    for (int i = 0; i < vars; i++) if (out[i]) *out[i] = locals[i];
    return thread[0x115];
}
static int Script(const Command* c, ...) { va_list ap; va_start(ap, c); const int r = RunCommand(c, ap); va_end(ap); return r; }

// ================= Antarmuka =================
// Urutan fungsi virtual = ISAUtils di isautils.h. Mod memanggilnya menurut nomor urut, jadi tidak boleh ada yang disisipkan.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-parameter"
class SAUtils {
public:
    // 1.0
    virtual uintptr_t IsFLALoaded() { return 0; }
    virtual int AddSettingsItem(uint8_t tab, const char* name, int v, int lo, int hi, FnChanged changed, bool slider, void* names) {
        return Add(tab, slider ? kSlider : kChoice, name, v, lo, hi, (const char**)names, changed, nullptr, nullptr, nullptr);
    }
    virtual int ValueOfSettingsItem(int id) { return id < 0 || id > s_lastId ? 0 : ((Setting*)GotFunc(0x851498, s_table))[id].value; }
    // 1.1
    virtual int AddClickableItem(uint8_t tab, const char* name, int v, int lo, int hi, const char** names, FnChanged changed) {
        return Add(tab, kChoice, name, v, lo, hi, names, changed, nullptr, nullptr, nullptr);
    }
    virtual int AddSliderItem(uint8_t tab, const char* name, int v, int lo, int hi, FnChanged changed, FnDrawn drawn) {
        return Add(tab, kSlider, name, v, lo, hi, nullptr, changed, drawn, nullptr, nullptr);
    }
    // 1.2
    virtual void AddButton(uint8_t tab, const char* name, FnButton pressed) { Add(tab, kButton, name, 0, 0, 0, nullptr, nullptr, nullptr, pressed, nullptr); }
    virtual uintptr_t* AddTextureDB(const char* name, bool reg) { return AddDb(name, 6, reg); }
    virtual int* GetSettingValuePointer(int id) { return id < 0 || id >= kMaxSettings ? nullptr : &((Setting*)GotFunc(0x851498, s_table))[id].value; }
    virtual void AddIMG(const char* name) {
        if (!name || !name[0]) return;
        const size_t n = strlen(name) + 1;
        char* c = (char*)malloc(n);
        if (!c) return;
        memcpy(c, name, n);
        s_imgs.add(c);
        if (!s_started) return; // ditambahkan saat game menyusun daftar IMG-nya
        const int i = AddImg(c);
        if (auto read = SYM(void (*)(const char*, int), "_ZN10CStreaming15LoadCdDirectoryEPKci")) if (i) read(c, i);
    }
    // 1.3
    virtual uint8_t AddSettingsTab(const char* name, const char* icon) {
        Tab* t = NewTab(name, icon);
        if (!t) return kMods;
        t->page = true;
        s_tabs.add(t);
        return (uint8_t)(kTabs + s_tabs.n - 1);
    }
    virtual unsigned GetCurrentMs() { const unsigned* p = SYM(const unsigned*, "_ZN6CTimer22m_snTimeInMillisecondsE"); return p ? *p : 0; }
    virtual float GetCurrentFPS() { const float* p = SYM(const float*, "_ZN6CTimer8game_FPSE"); return p ? *p : 0; }
    virtual uintptr_t GetTextureDB(const char* n) { auto f = SYM(uintptr_t (*)(const char*), "_ZN22TextureDatabaseRuntime11GetDatabaseEPKc"); return f ? f(n) : 0; }
    virtual void RegisterTextureDB(uintptr_t db) { if (auto f = SYM(void (*)(uintptr_t), "_ZN22TextureDatabaseRuntime8RegisterEPS_")) f(db); }
    virtual void UnregisterTextureDB(uintptr_t db) { if (auto f = SYM(void (*)(uintptr_t), "_ZN22TextureDatabaseRuntime10UnregisterEPS_")) f(db); }
    virtual uintptr_t GetTexture(const char* n) { auto f = SYM(uintptr_t (*)(const char*), "_ZN22TextureDatabaseRuntime10GetTextureEPKc"); return f ? f(n) : 0; }
    virtual void AddOnWidgetsCreateListener(Fn f) { if (f) s_onWidgets.add(f); }
    virtual void AddPlayerUpdateListener(FnPlayer f, bool post) { if (f) { (post ? s_onPlayerPost : s_onPlayer).add(f); InstallWanted(); } }
    virtual int FindFreeWidgetId() { for (int i = kGameWidgets; s_oldWidgets && i < kMaxWidgets; i++) if (!s_newWidgets[i]) return i; return -1; }
    virtual void* CreateWidget(int id, int x, int y, float scale, const char* tex) {
        auto ctor = SYM(void (*)(void*, const char*, const float*, unsigned, unsigned, int), "_ZN13CWidgetButtonC2EPKcRK14WidgetPositionjj10HIDMapping");
        if (!ctor || !s_oldWidgets || id < kGameWidgets || id >= kMaxWidgets || s_newWidgets[id]) return nullptr;
        void* w = malloc(0x100); // CWidgetButton 0xC8; dihapus game bersama widget lain
        if (!w) return nullptr;
        memset(w, 0, 0x100);
        const float at[4] = {(float)x, (float)y, scale, scale};
        ctor(w, tex, at, 1, 0, 0);
        return s_newWidgets[id] = w;
    }
    virtual int GetWidgetIndex(void* w) { for (int i = kGameWidgets; w && i < kMaxWidgets; i++) if (s_newWidgets[i] == w) return i; return -1; }
    virtual void SetWidgetIcon(uint8_t* w, uintptr_t tex) { if (w) SetIcon((void**)(w + 0x10), (void*)tex); }
    virtual void SetWidgetIcon(uint8_t* w, const char* tex) { if (w) SetIcon(w + 0x10, tex); }
    virtual void SetWidgetIcon2(uint8_t* w, uintptr_t tex) { if (w) SetIcon((void**)(w + 0xB0), (void*)tex); }
    virtual void SetWidgetIcon2(uint8_t* w, const char* tex) { if (w) SetIcon(w + 0xB0, tex); }
    virtual void ToggleWidget(uint8_t* w, bool on) { if (w) w[0x59] = on; }
    virtual bool IsWidgetEnabled(int id) { const uint8_t* w = W(id); return w && w[0x59]; }
    virtual void ClearWidgetTapHistory(int id) { ClearWidgetTapHistory(W(id)); }
    virtual void ClearWidgetTapHistory(uint8_t* w) { if (w) memset(w + 0x5C, 0, 40); }
    virtual int GetWidgetState(uint8_t* w, uint8_t state) {
        if (!w || !w[0x59]) return 0;
        switch (state) {
        case 0: { auto f = SYM(bool (*)(void*, void*), "_ZN7CWidget9IsTouchedEP9CVector2D"); return f && f(w, nullptr); }
        case 1: { auto f = SYM(bool (*)(void*), "_ZN7CWidget14IsDoubleTappedEv"); return f && f(w); }
        case 2: { auto f = SYM(bool (*)(void*, void*), "_ZN7CWidget10IsReleasedEP9CVector2D"); return f && f(w, nullptr); }
        case 4: { auto f = SYM(bool (*)(void*), "_ZN7CWidget12IsSwipedLeftEv"); return f && f(w); }
        case 5: { auto f = SYM(bool (*)(void*), "_ZN7CWidget13IsSwipedRightEv"); return f && f(w); }
        case 6: { auto f = SYM(bool (*)(void*), "_ZN7CWidget10IsSwipedUpEv"); return f && f(w); }
        case 7: { auto f = SYM(bool (*)(void*), "_ZN7CWidget12IsSwipedDownEv"); return f && f(w); }
        default: return 0;
        }
    }
    virtual int GetWidgetState(int id, uint8_t state, bool tapEffect, int frames) {
        const uint8_t* w = W(id);
        if (!w || !w[0x59]) return 0;
        switch (state) {
        case 0: { auto f = SYM(bool (*)(int, void*, int), "_ZN15CTouchInterface9IsTouchedENS_9WidgetIDsEP9CVector2Di"); return f && f(id, nullptr, frames); }
        case 1: { auto f = SYM(bool (*)(int, bool, int), "_ZN15CTouchInterface14IsDoubleTappedENS_9WidgetIDsEbi"); return f && f(id, tapEffect, frames); }
        case 2: { auto f = SYM(bool (*)(int, void*, int), "_ZN15CTouchInterface10IsReleasedENS_9WidgetIDsEP9CVector2Di"); return f && f(id, nullptr, frames); }
        case 4: { auto f = SYM(bool (*)(int, int), "_ZN15CTouchInterface12IsSwipedLeftENS_9WidgetIDsEi"); return f && f(id, frames); }
        case 5: { auto f = SYM(bool (*)(int, int), "_ZN15CTouchInterface13IsSwipedRightENS_9WidgetIDsEi"); return f && f(id, frames); }
        case 6: { auto f = SYM(bool (*)(int, int), "_ZN15CTouchInterface10IsSwipedUpENS_9WidgetIDsEi"); return f && f(id, frames); }
        case 7: { auto f = SYM(bool (*)(int, int), "_ZN15CTouchInterface12IsSwipedDownENS_9WidgetIDsEi"); return f && f(id, frames); }
        default: return 0;
        }
    }
    virtual void GetWidgetPos(int id, float* x, float* y, float* sx, float* sy) {
        const uint8_t* w = W(id);
        if (!w) return;
        const float* p = (const float*)(w + 0x18);
        if (x) *x = p[0];
        if (y) *y = p[1];
        if (sx) *sx = p[2];
        if (sy) *sy = p[3];
    }
    virtual void SetWidgetPos(int id, float x, float y, float sx, float sy) {
        uint8_t* w = id >= kGameWidgets ? W(id) : nullptr;
        if (!w) return;
        float* p = (float*)(w + 0x18);
        p[0] = x; p[1] = y; p[2] = sx; p[3] = sy;
    }
    // 1.4
    virtual void* LoadRwTextureFromPNG(const char* f) { return LoadImage(SYM(void* (*)(const char*), "_Z14RtPNGImageReadPKc"), f, 0); }
    virtual void* LoadRwTextureFromBMP(const char* f) { return LoadImage(SYM(void* (*)(const char*), "_Z14RtBMPImageReadPKc"), f, 4); }
    virtual void AddOnRWInitListener(Fn f) { if (f) s_onRw.add(f); }
    virtual void AddTextureLookupListener(FnTexture f) { if (f) { s_onTexture.add(f); InstallWanted(); } }
    virtual int AddClickableItem(uint8_t tab, const char* name, int v, int lo, int hi, const char** names, FnChanged changed, void* data) {
        return Add(tab, kChoice, name, v, lo, hi, names, changed, nullptr, nullptr, data);
    }
    virtual int AddSliderItem(uint8_t tab, const char* name, int v, int lo, int hi, FnChanged changed, FnDrawn drawn, void* data) {
        return Add(tab, kSlider, name, v, lo, hi, nullptr, changed, drawn, nullptr, data);
    }
    virtual int ScriptCommand(const Command* c, ...) { va_list ap; va_start(ap, c); const int r = RunCommand(c, ap); va_end(ap); return r; }
    virtual void AddOnRenderListener(uint8_t type, FnData f) { if (type < kRenders && f) { s_onRender[type].add(f); InstallWanted(); } }
    // 1.4.1
    virtual void AddSettingsTabButton(const char* name, FnData f, uint8_t loc, const char* icon, void* data) {
        Tab* t = loc < kLocs ? NewTab(name, icon) : nullptr;
        if (!t) return;
        t->fn = f; t->data = data;
        (loc == kLocSettings ? s_tabs : s_buttons[loc]).add(t);
    }
    virtual bool LoadDFF(const char* name, bool prelit, void** atomic, void** frame) {
        auto open = SYM(void* (*)(int, int, const char*), "_Z12RwStreamOpen12RwStreamType18RwStreamAccessTypePKv");
        auto find = SYM(bool (*)(void*, int, void*, void*), "_Z17RwStreamFindChunkP8RwStreamjPjS1_");
        auto read = SYM(void* (*)(void*), "_Z17RpClumpStreamReadP8RwStream");
        auto close = SYM(int (*)(void*, void*), "_Z13RwStreamCloseP8RwStreamPv");
        auto first = SYM(uint8_t* (*)(void*), "_Z14GetFirstAtomicP7RpClump");
        auto clone = SYM(uint8_t* (*)(void*), "_Z13RpAtomicCloneP8RpAtomic");
        auto newFrame = SYM(void* (*)(), "_Z13RwFrameCreatev");
        auto setFrame = SYM(void* (*)(void*, void*), "_Z16RpAtomicSetFrameP8RpAtomicP7RwFrame");
        auto destroy = SYM(int (*)(void*), "_Z14RpClumpDestroyP7RpClump");
        if (!open || !find || !read || !close || !first || !clone || !newFrame || !setFrame || !destroy) return false;
        void* st = open(2, 1, name);
        if (!st) return false;
        void* clump = find(st, 16, nullptr, nullptr) ? read(st) : nullptr;
        close(st, nullptr);
        if (!clump) return false;
        uint8_t* a = first(clump);
        if (!a) { destroy(clump); return false; }
        uint8_t* g = *(uint8_t**)(a + 0x30);
        if (prelit && g && (*(uint32_t*)(g + 0x10) & 8) && *(void**)(g + 0x40)) { // rpGEOMETRYPRELIT, preLitLum
            auto lock = SYM(void* (*)(void*, int), "_Z14RpGeometryLockP10RpGeometryi");
            auto unlock = SYM(void* (*)(void*), "_Z16RpGeometryUnlockP10RpGeometry");
            if (lock && unlock) { lock(g, 4095); memset(*(void**)(g + 0x40), 0xFF, (size_t)*(int*)(g + 0x1C) * 4); unlock(g); }
        }
        uint8_t* c = clone(a);
        void* f = newFrame();
        destroy(clump);
        setFrame(c, f);
        *(void**)(c + 0x70) = GameSym("_Z27AtomicDefaultRenderCallBackP8RpAtomic");
        if (atomic) *atomic = c;
        if (frame) *frame = f;
        return true;
    }
    virtual int GetLoadedGame() { return 5; } // GTASA_2_10
    virtual uintptr_t GetLoadedGameLibAddress() { return GameBase(); }
    // 1.5.1
    virtual uintptr_t* AddTextureDBOfType(const char* name, uint8_t type, bool reg) { return type > 2 ? nullptr : AddDb(name, type == 1 ? 5 : type == 2 ? 4 : 1, reg); } // DXT, ETC, PVR
    virtual int GetPoolSize(uint8_t t) { const Pool* p = GetPool(t); return p ? p->size : 0; }
    virtual int GetPoolMemSize(uint8_t t) { const Pool* p = GetPool(t); return p ? p->size * kPools[t].bytes : 0; }
    virtual int GetPoolIndex(void* e) { for (int t = 0; t < 3; t++) { const int i = PoolIndex(t, e); if (i >= 0) return i; } return -1; }
    virtual void* GetPoolMember(uint8_t t, int i) { return PoolAt(t, i); }
    // 1.5.2
    virtual bool IsGameInitialised() { return s_started; }
    virtual void SetPosition(uint8_t* e, float x, float y, float z, bool reset) {
        struct V3 { float x, y, z; };
        if (e) (*(void (***)(void*, V3, bool))e)[15](e, {x, y, z}, reset); // CEntity::Teleport
    }
    virtual void SetAngle(uint8_t* e, uint8_t axis, float deg) {
        void* m = e ? *(void**)(e + 0x18) : nullptr;
        if (!m) return;
        auto f = axis == 0 ? SYM(void (*)(void*, float), "_ZN7CMatrix14SetRotateXOnlyEf") : axis == 1 ? SYM(void (*)(void*, float), "_ZN7CMatrix14SetRotateYOnlyEf") : SYM(void (*)(void*, float), "_ZN7CMatrix14SetRotateZOnlyEf");
        if (f) f(m, deg * 0.01745329251f);
    }
    virtual void SetAngle(uint8_t* e, float x, float y, float z) {
        void* m = e ? *(void**)(e + 0x18) : nullptr;
        if (!m) return;
        const bool bx = x > -360 && x < 360, by = y > -360 && y < 360, bz = z > -360 && z < 360;
        if (bx && by && bz) {
            float pos[3];
            memcpy(pos, (uint8_t*)m + 0x30, 12); // SetRotate menghapus posisi
            if (auto f = SYM(void (*)(void*, float, float, float), "_ZN7CMatrix9SetRotateEfff")) { f(m, x * 0.01745329251f, y * 0.01745329251f, z * 0.01745329251f); memcpy((uint8_t*)m + 0x30, pos, 12); }
            return;
        }
        if (bx) SetAngle(e, (uint8_t)0, x);
        if (by) SetAngle(e, (uint8_t)1, y);
        if (bz) SetAngle(e, (uint8_t)2, z);
    }
    virtual void LoadModelId(int id) {
        static const Command request = {0x0247, "i"}, load = {0x038B, ""};
        Script(&request, id); Script(&load);
    }
    virtual void LoadArea(float x, float y) { static const Command c = {0x04E4, "ff"}; Script(&c, x, y); }
    virtual void* CreatePed(int type, int model, float x, float y, float z, int* ref) {
        static const Command c = {0x009A, "iifffv"};
        int h = -1; Script(&c, type, model, x, y, z, &h);
        return Made(0, h, ref);
    }
    virtual void* CreatePed(int type, int model, void* car, int seat, int* ref) {
        static const Command driver = {0x0129, "iiiv"}, passenger = {0x01C8, "iiiiv"};
        const int v = PoolRef(1, car);
        if (v < 0) return nullptr;
        int h = -1;
        if (seat < 0) Script(&driver, v, type, model, &h); else Script(&passenger, v, type, model, seat, &h);
        return Made(0, h, ref);
    }
    virtual void* CreateVehicle(int model, float x, float y, float z, int* ref) { static const Command c = {0x00A5, "ifffv"}; int h = -1; Script(&c, model, x, y, z, &h); return Made(1, h, ref); }
    virtual void* CreateObject(int model, float x, float y, float z, int* ref) { static const Command c = {0x0107, "ifffv"}; int h = -1; Script(&c, model, x, y, z, &h); return Made(2, h, ref); }
    virtual void MarkEntityAsNotNeeded(void* e) {
        static const Command c[3] = {{0x01C2, "i"}, {0x01C3, "i"}, {0x01C4, "i"}};
        for (int t = 0; t < 3; t++) { const int r = PoolRef(t, e); if (r >= 0) { Script(&c[t], r); return; } }
    }
    virtual void MarkModelAsNotNeeded(int id) { static const Command c = {0x0249, "i"}; Script(&c, id); }
    virtual void PutPedInVehicle(void* ped, void* car, int seat) {
        static const Command driver = {0x072A, "ii"}, passenger = {0x0430, "iii"};
        const int p = PoolRef(0, ped), v = PoolRef(1, car);
        if (p < 0 || v < 0) return;
        if (seat < 0) Script(&driver, p, v); else Script(&passenger, p, v, seat);
    }

private:
    static void* Made(int pool, int h, int* ref) { if (ref) *ref = h; return h < 0 ? nullptr : FromRef(pool, h); }
    static Tab* NewTab(const char* name, const char* icon) { Tab* t = New<Tab>(); if (t) { Copy(t->name, name, sizeof t->name); Copy(t->icon, icon, sizeof t->icon); } return t; }
    static uintptr_t* AddDb(const char* name, int type, bool reg) {
        TexDb* d = name && name[0] ? New<TexDb>() : nullptr;
        if (!d) return nullptr;
        Copy(d->name, name, sizeof d->name);
        d->type = type; d->registered = reg;
        s_dbs.add(d);
        if (s_rwReady) LoadDb(d);
        return &d->db;
    }
};
#pragma clang diagnostic pop
static SAUtils s_self;

// ================= Pendaftaran di AML =================
struct ModInfo { char guid[48], name[48], version[24], author[48]; uint16_t v[4]; }; // amlmod.h
static ModInfo s_info = {"net.rusjj.gtasa.utils", "SAUtils (ModernUI " MU_VERSION ")", "1.6.0", "RusJJ, ModernUI", {1, 6, 0, 0}};
static void* s_libAml;

// Dipanggil AML bersama OnModPreLoad mod lain: semua mod sudah dimuat, jadi hook yang memeriksa isi asli (FixPatch) sudah selesai.
static void Preload() {
    if (s_active || !s_libAml) return;
    s_active = true;
    if (auto get = (void* (*)(const char*))dlsym(s_libAml, "GetInterface")) s_aml = get("AMLInterface");
    void* o = nullptr;
    memcpy(s_table, *(void**)(Base() + 0x851498), sizeof(Setting) * kFirst);
    if (!SwapSlot(0x851498, s_table, &o)) return;
    if (!InstallWidgets()) { s_oldWidgets = nullptr; Log("SAUtils: widget tambahan dilewati, kodenya sudah diubah mod lain"); }
    Swap(0x849AD0, Screen_Hook<kController>, &o_ctor[kController]);
    Swap(0x847120, Screen_Hook<kGame>, &o_ctor[kGame]);
    Swap(0x848808, Screen_Hook<kDisplay>, &o_ctor[kDisplay]);
    Swap(0x83FD08, Screen_Hook<kAudio>, &o_ctor[kAudio]);
    Swap(0x849C00, Screen_Hook<kLanguage>, &o_ctor[kLanguage]);
    Swap(0x846BC8, Destroy_Hook, &o_destroy);
    Swap(0x844008, Ascii_Hook, &o_ascii);
    Swap(0x825FA0, Row_Hook, &o_row);
    Swap(0x83DC48, Text_Hook, &o_text);
    Swap(0x846C40, Options_Hook, &o_options);
    Swap(0x845E50, Menu_Hook, &o_menu);
    Swap(0x8432F0, Rw_Hook, &o_rw);
    Swap(0x843A80, Init2_Hook, &o_init2);
    InstallImg();
    InstallWanted();
    // mod yang menunggu antarmuka baru (OnInterfaceAdded) diberi tahu di sini, saat callback mereka sudah dicatat AML
    void** list = (void**)dlsym(s_libAml, "modlist");
    if (auto added = (void (*)(void*, const char*, const void*))dlsym(s_libAml, "_ZN8ModsList16OnInterfaceAddedEPKcPKv")) if (list && *list) added(*list, "SAUtils", &s_self);
}
}  // namespace sa

void SautilsRegister(const char* path) {
    using namespace sa;
    void* lib = dlopen("libAML.so", RTLD_NOW);
    if (!lib) return; // APK tanpa AML
    void** list = (void**)dlsym(lib, "modlist");
    auto add = (bool (*)(void*, ModInfo*, void*, const char*))dlsym(lib, "_ZN8ModsList6AddModEP7ModInfoPvPKc");
    auto create = (void (*)(const char*, void*))dlsym(lib, "CreateInterface");
    void* self = dlopen("libModernUI.so", RTLD_NOW | RTLD_NOLOAD);
    if (!self && path) self = dlopen(path, RTLD_NOW | RTLD_NOLOAD);
    if (!list || !*list || !add || !create || !self) { Log("SAUtils tidak didaftarkan: AML ini tidak menyediakan jalannya. libSAUtils64.so tetap bisa dipasang"); return; }
    if (!add(*list, &s_info, self, path ? path : "libModernUI.so")) { Log("SAUtils asli sudah terpasang, yang di dalam ModernUI tidak dipakai"); return; }
    s_libAml = lib;
    create("SAUtils", &s_self); // sudah ada sejak awal, jadi urutan pemuatan mod tidak berpengaruh
    Log("Terdaftar di AML sebagai SAUtils 1.6");
}

extern "C" __attribute__((visibility("default"))) void OnModPreLoad() { sa::Preload(); }
