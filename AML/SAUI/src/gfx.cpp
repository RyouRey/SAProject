// Penggambar 2D lewat RenderWare milik game (Im2D). Semua gambar dan huruf dibaca dari database tekstur di OBB,
// mod ini tidak membawa gambar sendiri.
#include "mu.h"
#include <math.h>
#include <string.h>
#include "lebar.inc"

struct Vtx { float x, y, z, w; uint8_t r, g, b, a; float u, v; };
static_assert(sizeof(Vtx) == 28, "RwOpenGLVertex");

static void (*s_state)(int, void*);
static void (*s_prim)(int, Vtx*, int);
static void (*s_prepare)(void*);
static int* s_rs; // RsGlobal: +8 lebar, +0xC tinggi
static uint8_t* (*s_getDb)(const char*);
static int (*s_getEntry)(uint8_t*, const char*, bool*);
static uint8_t* (*s_getTex)(uint8_t*, int);
static void (*s_texDestroy)(uint8_t*);

static float s_scale = 1, s_w = 1280;
static bool s_ready, s_failed;

static const int kMax = 6000;
static Vtx s_v[kMax];
static int s_n;
static void* s_bound;

static void Flush() {
    if (!s_n) return;
    s_state(1, s_bound);
    s_prim(3, s_v, s_n); // daftar segitiga
    s_n = 0;
}
static Vtx* Tris(int count, void* raster) {
    if (raster != s_bound || s_n + count * 3 > kMax) { Flush(); s_bound = raster; }
    Vtx* p = s_v + s_n;
    s_n += count * 3;
    return p;
}
static void Put(Vtx* v, float x, float y, Rgba c, float u = 0, float t = 0) {
    v->x = x * s_scale; v->y = y * s_scale; v->z = 1; v->w = 1;
    v->r = c.r; v->g = c.g; v->b = c.b; v->a = c.a; v->u = u; v->v = t;
}
static void Quad(void* ras, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, Rgba c) {
    Vtx* v = Tris(2, ras);
    Put(v++, x0, y0, c, u0, v0); Put(v++, x1, y0, c, u1, v0); Put(v++, x1, y1, c, u1, v1);
    Put(v++, x0, y0, c, u0, v0); Put(v++, x1, y1, c, u1, v1); Put(v++, x0, y1, c, u0, v1);
}

// ---- Tekstur OBB ----
struct Src { const char *db, *name; };
static const Src kSrc[kImgCount] = {
    {"menu", "menu_mainresume"}, {"menu", "menu_mainquit"}, {"menu", "menu_mainplay"}, {"menu", "menu_mainsettings"}, {"menu", "menu_maincontrols"},
    {"menu", "menu_maindisplay"}, {"menu", "menu_mainaudio"}, {"menu", "menu_mainlanguage"}, {"menu", "menu_maindelete"}, {"menu", "menu_mainstats"},
    {"menu", "menu_mainbriefs"}, {"menu", "menu_mainsave"}, {"menu", "menu_selector"}, {"menu", "menu_sliderempty"}, {"menu", "menu_sliderfull"},
    {"menu", "menu_slidernub"}, {"menu", "menu_bgmap"}, {"mobile", "TVArrow_Right"},
    // urutan stasiun game: 1 Playback FM .. 11 WCTR, 12 User Track Player
    {"txd", "radio_playback"}, {"txd", "radio_krose"}, {"txd", "radio_KDST"}, {"txd", "radio_bounce"}, {"txd", "radio_SFUR"}, {"txd", "radio_RLS"},
    {"txd", "radio_RADIOX"}, {"txd", "radio_csr"}, {"txd", "radio_kjah"}, {"txd", "radio_mastersounds"}, {"txd", "radio_WCTR"}, {"txd", "radio_TPLAYER"},
    {"txd", "font1"}, {"txd", "font2"},
    {"menu", "mobilesc0"}, {"menu", "mobilesc1"}, {"menu", "mobilesc2"}, {"menu", "mobilesc3"}, {"menu", "mobilesc4"}, {"menu", "mobilesc5"}, {"menu", "mobilesc6"},
};
static uint8_t* s_tex[kImgCount];
static bool s_missing[kImgCount];

// Rasternya dibaca tiap kali: game bisa menggantinya (gambar kecil dulu, gambar penuh menyusul)
static void* Raster(Img i) {
    if (!s_tex[i] && !s_missing[i]) {
        uint8_t* db = s_getDb(kSrc[i].db);
        bool detail = false;
        const int e = db ? s_getEntry(db, kSrc[i].name, &detail) : -1;
        uint8_t* t = e != -1 ? s_getTex(db, e) : nullptr;
        if (t) { ++*(int*)(t + 0x64); s_tex[i] = t; } // pegang, supaya tidak dilepas game selama dipakai
        else { s_missing[i] = true; Log("Gambar %s/%s tidak ada di OBB", kSrc[i].db, kSrc[i].name); }
    }
    return s_tex[i] ? *(void**)s_tex[i] : nullptr;
}
bool ImgReady(Img i) { return Raster(i) != nullptr; }
void PosterDrop(int a, int b) {
    for (int k = 0; k < 7; k++) {
        const int i = kImgPoster0 + k;
        if (k == a || k == b || !s_tex[i]) continue;
        s_texDestroy(s_tex[i]);
        s_tex[i] = nullptr;
    }
}

// ---- Lebar huruf ----
// Diukur dari atlas asli. Kalau fonts.dat diganti modpack (berarti atlasnya juga), lebar dari fonts.dat yang dipakai.
static const uint8_t* s_prop; // CFont::Size: 2 x 210 byte
static bool s_custom;
static bool FontsChanged() {
    // beberapa angka fonts.dat asli: font 0 (font2.. Gothic) lalu font 1 (Pricedown)
    static const struct { uint8_t f, i, v; } kOrig[] = {{0, 33, 26}, {0, 40, 25}, {0, 45, 31}, {0, 65, 12}, {0, 97, 26}, {0, 144, 27}, {1, 33, 22}, {1, 40, 19}, {1, 45, 25}, {1, 65, 17}, {1, 80, 16}, {1, 144, 20}, {1, 155, 19}, {1, 177, 32}};
    for (auto& k : kOrig) if (s_prop[k.f * 210 + k.i] != k.v) return true;
    return false;
}

static bool Resolve() {
    #define GET(v, n) if (!(*(void**)&v = GameSym(n))) { Log("GAGAL: simbol %s tidak ada", n); return false; }
    GET(s_state, "_Z16RwRenderStateSet13RwRenderStatePv");
    GET(s_prim, "_Z28RwIm2DRenderPrimitive_BUGFIX15RwPrimitiveTypeP14RwOpenGLVertexi");
    GET(s_prepare, "_ZN10MobileMenu15PrepareToRenderEv");
    GET(s_rs, "RsGlobal");
    GET(s_getDb, "_ZN22TextureDatabaseRuntime11GetDatabaseEPKc");
    GET(s_getEntry, "_ZN22TextureDatabaseRuntime8GetEntryEPKcRb");
    GET(s_getTex, "_ZN22TextureDatabaseRuntime12GetRWTextureEi");
    GET(s_texDestroy, "_Z16RwTextureDestroyP9RwTexture");
    #undef GET
    s_prop = (const uint8_t*)GameSym("_ZN5CFont4SizeE");
    s_custom = s_prop && s_prop[33] && FontsChanged();
    if (!Raster(kImgFont1) || !Raster(kImgFont2)) { Log("GAGAL: huruf font1/font2 tidak terbaca dari OBB"); return false; }
    Log("Gambar dan huruf OBB siap%s", s_custom ? ", fonts.dat dari modpack dipakai" : "");
    return true;
}

bool GfxMeasure() {
    if (!s_rs) s_rs = (int*)GameSym("RsGlobal");
    if (!s_rs || s_rs[2] <= 0 || s_rs[3] <= 0) return false;
    s_scale = s_rs[3] / 720.0f;
    s_w = s_rs[2] / s_scale;
    return true;
}
void GfxState() {
    s_state(6, nullptr);           // tanpa uji kedalaman
    s_state(8, nullptr);
    s_state(12, (void*)1);         // alfa per titik
    s_state(10, (void*)5);         // src alpha
    s_state(11, (void*)6);         // 1 - src alpha
    s_state(9, (void*)2);          // linear
    s_state(2, (void*)3);          // clamp
    s_bound = nullptr; s_n = 0;
}
bool GfxBegin() {
    if (s_failed) return false;
    if (!s_ready) { if (!Resolve()) { s_failed = true; return false; } s_ready = true; }
    if (!GfxMeasure()) return false;
    s_prepare(GameSym("gMobileMenu"));
    GfxState();
    return true;
}
static void (*s_get)(int, void*);
static const int kKeep[] = {1, 2, 6, 8, 9, 10, 11, 12};
static uintptr_t s_keep[8];
bool HudBegin() {
    if (s_failed) return false;
    if (!s_ready) { if (!Resolve()) { s_failed = true; return false; } s_ready = true; }
    if (!s_get && !(*(void**)&s_get = GameSym("_Z16RwRenderStateGet13RwRenderStatePv"))) return false;
    if (!GfxMeasure()) return false;
    for (int i = 0; i < 8; i++) { s_keep[i] = 0; s_get(kKeep[i], &s_keep[i]); }
    GfxState();
    return true;
}
void HudEnd() {
    Flush();
    for (int i = 0; i < 8; i++) s_state(kKeep[i], (void*)s_keep[i]);
}
void GfxFlush() { Flush(); s_state(1, nullptr); }
void GfxEnd() { GfxFlush(); }
float GfxWidth() { return s_w; }
float GfxScale() { return s_scale; }

// ---- Bentuk ----
void FillRect(float x, float y, float w, float h, Rgba c) { if (w > 0 && h > 0) Quad(nullptr, x, y, x + w, y + h, 0, 0, 0, 0, c); }
void FillPoly(const Pt* p, int n, Rgba c) {
    if (n < 3 || n > 32) return;
    // tepi: 1 piksel yang memudar, setengah ke dalam dan setengah ke luar
    const float aa = 0.5f / s_scale;
    Pt in[32], out[32];
    for (int i = 0; i < n; i++) {
        const Pt a = p[(i + n - 1) % n], b = p[i], d = p[(i + 1) % n];
        float e0x = b.x - a.x, e0y = b.y - a.y, e1x = d.x - b.x, e1y = d.y - b.y;
        const float l0 = sqrtf(e0x * e0x + e0y * e0y), l1 = sqrtf(e1x * e1x + e1y * e1y);
        if (l0 < 1e-4f || l1 < 1e-4f) { in[i] = out[i] = b; continue; }
        const float n0x = e0y / l0, n0y = -e0x / l0, n1x = e1y / l1, n1y = -e1x / l1; // arah keluar (searah jarum jam, y ke bawah)
        float m = 1 + n0x * n1x + n0y * n1y;
        if (m < 0.3f) m = 0.3f;
        const float mx = (n0x + n1x) / m * aa, my = (n0y + n1y) / m * aa;
        in[i] = {b.x - mx, b.y - my}; out[i] = {b.x + mx, b.y + my};
    }
    Rgba o = c; o.a = 0;
    Vtx* v = Tris(n - 2 + 2 * n, nullptr);
    for (int i = 1; i + 1 < n; i++) { Put(v++, in[0].x, in[0].y, c); Put(v++, in[i].x, in[i].y, c); Put(v++, in[i + 1].x, in[i + 1].y, c); }
    for (int i = 0; i < n; i++) {
        const int j = (i + 1) % n;
        Put(v++, in[i].x, in[i].y, c); Put(v++, out[i].x, out[i].y, o); Put(v++, out[j].x, out[j].y, o);
        Put(v++, in[i].x, in[i].y, c); Put(v++, out[j].x, out[j].y, o); Put(v++, in[j].x, in[j].y, c);
    }
}
void FillSlant(float x0, float x1, float y, float h, float k, Rgba c) {
    const Pt p[4] = {{x0, y}, {x1, y}, {x1 - k, y + h}, {x0 - k, y + h}};
    FillPoly(p, 4, c);
}
void FillOval(float cx, float cy, float rx, float ry, Rgba c) {
    Pt p[32];
    for (int i = 0; i < 32; i++) { const float a = 6.2831853f * i / 32; p[i] = {cx + cosf(a) * rx, cy + sinf(a) * ry}; }
    FillPoly(p, 32, c);
}
void FillCircle(float cx, float cy, float r, Rgba c) { FillOval(cx, cy, r, r, c); }
void FillRing(float cx, float cy, float rx, float ry, float t, Rgba c) {
    enum { N = 72 };
    const float aa = 0.5f / s_scale, e[4] = {-aa, aa, t - aa, t + aa}; // tepi dalam memudar, isi, tepi luar memudar
    Rgba o = c; o.a = 0;
    const Rgba k[4] = {o, c, c, o};
    for (int i = 0; i < N; i++) {
        const float a0 = 6.2831853f * i / N, a1 = 6.2831853f * (i + 1) / N;
        const float s0 = sinf(a0), c0 = cosf(a0), s1 = sinf(a1), c1 = cosf(a1);
        Vtx* v = Tris(6, nullptr);
        for (int j = 0; j < 3; j++) {
            const float rx0 = rx + e[j], ry0 = ry + e[j], rx1 = rx + e[j + 1], ry1 = ry + e[j + 1];
            Put(v++, cx + c0 * rx0, cy + s0 * ry0, k[j]); Put(v++, cx + c0 * rx1, cy + s0 * ry1, k[j + 1]); Put(v++, cx + c1 * rx1, cy + s1 * ry1, k[j + 1]);
            Put(v++, cx + c0 * rx0, cy + s0 * ry0, k[j]); Put(v++, cx + c1 * rx1, cy + s1 * ry1, k[j + 1]); Put(v++, cx + c1 * rx0, cy + s1 * ry0, k[j]);
        }
    }
}

// ---- Gambar ----
void DrawImg(Img i, float x, float y, float w, float h, float a, bool flip, Rgba tint) {
    void* r = Raster(i);
    if (!r || a <= 0) return;
    Quad(r, x, y, x + w, y + h, flip ? 1 : 0, 0, flip ? 0 : 1, 1, Fade(tint, a));
}
void DrawImgCut(Img i, float x, float y, float w, float h, float cutTop, float cutBottom, float a) {
    void* r = Raster(i);
    if (!r || a <= 0) return;
    const Rgba c = Fade(C(kWhite), a);
    const float x1 = fminf(x + w, s_w), u1 = (x1 - x) / w, v0 = -y / h, v1 = (720 - y) / h, ut = (cutTop - x) / w, ub = (cutBottom - x) / w;
    Vtx* v = Tris(2, r);
    Put(v++, cutTop, 0, c, ut, v0); Put(v++, x1, 0, c, u1, v0); Put(v++, x1, 720, c, u1, v1);
    Put(v++, cutTop, 0, c, ut, v0); Put(v++, x1, 720, c, u1, v1); Put(v++, cutBottom, 720, c, ub, v1);
}
void DrawBar3(Img i, float x, float y, float w, float h, float a) {
    void* r = Raster(i);
    if (!r || a <= 0) return;
    // gambar slider 128x32: ujung bulat 16 piksel di tiap sisi
    float cap = h / 2;
    if (w < cap * 2) cap = w / 2;
    const Rgba c = Fade(C(kWhite), a);
    Quad(r, x, y, x + cap, y + h, 0, 0, 0.125f, 1, c);
    Quad(r, x + cap, y, x + w - cap, y + h, 0.125f, 0, 0.875f, 1, c);
    Quad(r, x + w - cap, y, x + w, y + h, 0.875f, 0, 1, 1, c);
}
void DrawMapLines(float bright) {
    void* r = Raster(kImgMap);
    if (!r) return;
    // Peta garis hitam di kertas putih. Dasarnya diisi warna garis dulu, lalu bagian putih menggelapkannya:
    // hasil = dasar * (1 - peta * warna)
    FillRect(0, 0, s_w, 720, C(0x1B231D));
    Flush();
    s_state(10, (void*)1); // nol
    s_state(11, (void*)4); // 1 - warna sumber
    const uint8_t k = (uint8_t)(255 * (1 - bright));
    const float side = fmaxf(s_w * 1.06f, 1400);
    Quad(r, -s_w * 0.035f, -420, -s_w * 0.035f + side, side - 420, 0, 0, 1, 1, {k, k, k, 255});
    Flush();
    s_state(10, (void*)5);
    s_state(11, (void*)6);
}

// ---- Huruf ----
// Teks memakai kode huruf game: ASCII, lalu 0x80-0xAF huruf beraksen. Atlas 16 kolom, sel 64x80 dari 1024x1024.
static int Cell(FontId f, uint8_t c, int* atlas) {
    if (f == kFontBody || f == kFontOld) {
        *atlas = f == kFontBody ? 0 : 1;
        const int i = c - 32;
        return i > 0 && i < 144 ? i : -1;
    }
    *atlas = f == kFontPrice ? 0 : 1;
    if (c >= '0' && c <= '9') return 144 + c - '0';
    if (c >= 'a' && c <= 'z') return 155 + c - 'a';
    if (c >= 'A' && c <= 'Z') return 155 + c - 'A';
    if (c >= 0x80 && c <= 0x95) return 181 + c - 0x80;
    if (c >= 0x97 && c <= 0xAC) return 181 + c - 0x97;
    if (c == 0x96) return 203;
    if (c == 0xAD || c == 0xAE) return 204;
    if (c == 0xAF) return 205;
    if (f == kFontPrice) switch (c) {
        case ':': return 154; case '!': return 0; case '?': return 91; case '$': return 93; case '[': case '(': return 94; case ']': case ')': return 95;
        case '&': return 10; case '\'': return 206; case '.': return 207;
    }
    return c > 32 && c < 0x7F ? c - 32 : -1;
}
static const float kCellW = 64, kCellH = 80, kSpace = 20;
static float Gap(FontId f) { return s_custom ? 1 : f == kFontPrice ? 3 : 4.5f; }
static void Ink(int atlas, int cell, float* l, float* r) {
    if (s_custom) { // fonts.dat: lebar dalam 1/32 sel, huruf menempel di kiri. font1 = nomor 1, font2 = nomor 0
        *l = 0; *r = s_prop[(atlas ? 0 : 1) * 210 + cell] * 2.f;
        if (*r > kCellW) *r = kCellW;
        return;
    }
    const uint8_t* k = (atlas ? kInk2 : kInk1)[cell];
    *l = k[0]; *r = k[1];
}
float TextWidth(FontId f, const char* s, float size) {
    const float k = size / kCellH, gap = Gap(f);
    float w = 0;
    bool any = false;
    for (; *s; s++) {
        if (*s == ' ') { w += kSpace; continue; }
        int at; const int c = Cell(f, (uint8_t)*s, &at);
        if (c < 0) continue;
        float l, r; Ink(at, c, &l, &r);
        w += r - l + gap; any = true;
    }
    return any ? (w - gap) * k : w * k;
}
float DrawText(FontId f, const char* s, float x, float cy, float size, Rgba col, Align a) {
    const float w = TextWidth(f, s, size), k = size / kCellH, gap = Gap(f);
    if (a == kCenter) x -= w / 2;
    if (a == kRight) x -= w;
    const float y = cy - 0.488f * size;
    for (; *s; s++) {
        if (*s == ' ') { x += kSpace * k; continue; }
        int at; const int c = Cell(f, (uint8_t)*s, &at);
        if (c < 0) continue;
        float l, r; Ink(at, c, &l, &r);
        const int cx = c % 16, row = c / 16;
        // satu piksel lebih di kiri-kanan supaya tepi halusnya tidak terpotong, tetap di dalam sel
        const float pl = l > 0.5f ? 1 : 0, pr = r < kCellW - 1 ? 1 : 0;
        const float u0 = (cx * kCellW + l - pl) / 1024, u1 = (cx * kCellW + r + pr) / 1024;
        const float v0 = (row * kCellH + 0.5f) / 1024, v1 = fminf((row + 1) * kCellH - 0.5f, 1023.5f) / 1024;
        Quad(Raster(at ? kImgFont2 : kImgFont1), x - pl * k, y + 0.5f * k, x + (r - l + pr) * k, y + (v1 * 1024 - row * kCellH) * k, u0, v0, u1, v1, col);
        x += (r - l + gap) * k;
    }
    return w;
}
void DrawTextEdge(FontId f, const char* s, float x, float cy, float size, Rgba c, float e, Align a) {
    const Rgba k = C(0x000000, c.a / 255.f);
    if (a != kLeft) { const float w = TextWidth(f, s, size); x -= a == kCenter ? w / 2 : w; }
    static const float d[8][2] = {{1, 0}, {0.707f, 0.707f}, {0, 1}, {-0.707f, 0.707f}, {-1, 0}, {-0.707f, -0.707f}, {0, -1}, {0.707f, -0.707f}};
    for (auto& o : d) DrawText(f, s, x + o[0] * e, cy + o[1] * e, size, k);
    DrawText(f, s, x, cy, size, c);
}
