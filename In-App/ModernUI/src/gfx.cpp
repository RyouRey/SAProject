// Penggambar 2D lewat RenderWare milik game (Im2D). Bentuk dihaluskan dengan tepi 1 piksel yang memudar.
#include "mu.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

struct Glyph { int code, x, y, w, h, l, t; float adv; };
struct FontData { int size, ascent, descent, count; const Glyph* glyphs; };
#include "fonts.inc"
#include "logo.inc"

struct Vtx { float x, y, z, w; uint8_t r, g, b, a; float u, v; };
static_assert(sizeof(Vtx) == 28, "RwOpenGLVertex");

static void (*s_state)(int, void*);
static void (*s_prim)(int, Vtx*, int);
static void* (*s_imgCreate)(int, int, int);
static void* (*s_imgAlloc)(void*);
static void (*s_imgDestroy)(void*);
static int (*s_imgFormat)(void*, int, int*, int*, int*, int*);
static void* (*s_rasCreate)(int, int, int, int);
static void* (*s_rasFromImg)(void*, void*);
static void* (*s_texCreate)(void*);
static void (*s_prepare)(void*);
static int* s_rs; // RsGlobal: +8 lebar, +0xC tinggi

static void *s_fontRaster, *s_logoRaster;
static float s_fontU, s_fontV, s_logoU, s_logoV; // skala UV bila texture dibulatkan
static float s_scale = 1, s_ox, s_w = 1280;
static int s_failed;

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
    v->x = s_ox + x * s_scale; v->y = y * s_scale; v->z = 1; v->w = 1;
    v->r = c.r; v->g = c.g; v->b = c.b; v->a = c.a; v->u = u; v->v = t;
}

// ---- Texture ----
static int Pow2(int v) { int p = 1; while (p < v) p <<= 1; return p; }
static void* MakeRaster(const uint8_t* rgba, int w, int h, float* uScale, float* vScale) {
    const int tw = Pow2(w), th = Pow2(h);
    void* img = s_imgCreate(tw, th, 32);
    if (!img || !s_imgAlloc(img)) return nullptr;
    uint8_t* px = *(uint8_t**)((uint8_t*)img + 0x18);
    const int stride = *(int*)((uint8_t*)img + 0x10);
    for (int y = 0; y < th; y++) {
        uint8_t* row = px + (size_t)y * stride;
        memset(row, 0, (size_t)tw * 4);
        if (y < h) memcpy(row, rgba + (size_t)y * w * 4, (size_t)w * 4);
    }
    int rw = 0, rh = 0, depth = 0, format = 0;
    s_imgFormat(img, 4, &rw, &rh, &depth, &format); // 4 = texture
    void* ras = rw && rh ? s_rasCreate(rw, rh, depth, format | 4) : nullptr;
    if (ras && !s_rasFromImg(ras, img)) ras = nullptr;
    s_imgDestroy(img);
    if (ras && (rw != tw || rh != th)) { Log("Texture %dx%d dibuat %dx%d", tw, th, rw, rh); }
    *uScale = (float)w / tw;
    *vScale = (float)h / th;
    return ras;
}
static bool Inflate(const unsigned char* z, size_t zn, uint8_t* out, size_t n) {
    uLongf len = n;
    return uncompress(out, &len, z, zn) == Z_OK && len == n;
}
static bool LoadTextures() {
    const size_t fn = (size_t)kAtlasW * kAtlasH;
    uint8_t* a8 = (uint8_t*)malloc(fn);
    uint8_t* rgba = (uint8_t*)malloc(fn * 4);
    bool ok = a8 && rgba && Inflate(kAtlasZ, sizeof kAtlasZ, a8, fn);
    if (ok) {
        for (size_t i = 0; i < fn; i++) { rgba[i * 4] = rgba[i * 4 + 1] = rgba[i * 4 + 2] = 255; rgba[i * 4 + 3] = a8[i]; }
        s_fontRaster = MakeRaster(rgba, kAtlasW, kAtlasH, &s_fontU, &s_fontV);
    }
    free(a8); free(rgba);
    if (!s_fontRaster) { Log("GAGAL membuat texture font"); return false; }
    if (g_cfg.showLogo) {
        const size_t ln = (size_t)kLogoW * kLogoH * 4;
        uint8_t* logo = (uint8_t*)malloc(ln);
        if (logo && Inflate(kLogoZ, sizeof kLogoZ, logo, ln)) s_logoRaster = MakeRaster(logo, kLogoW, kLogoH, &s_logoU, &s_logoV);
        free(logo);
        if (!s_logoRaster) Log("Logo gagal dibuat, judul teks dipakai");
    }
    Log("Texture font%s siap", s_logoRaster ? " dan logo" : "");
    return true;
}

static bool Resolve() {
    #define GET(v, n) if (!(*(void**)&v = GameSym(n))) { Log("GAGAL: simbol %s tidak ada", n); return false; }
    GET(s_state, "_Z16RwRenderStateSet13RwRenderStatePv");
    GET(s_prim, "_Z28RwIm2DRenderPrimitive_BUGFIX15RwPrimitiveTypeP14RwOpenGLVertexi");
    GET(s_imgCreate, "_Z13RwImageCreateiii");
    GET(s_imgAlloc, "_Z21RwImageAllocatePixelsP7RwImage");
    GET(s_imgDestroy, "_Z14RwImageDestroyP7RwImage");
    GET(s_imgFormat, "_Z23RwImageFindRasterFormatP7RwImageiPiS1_S1_S1_");
    GET(s_rasCreate, "_Z14RwRasterCreateiiii");
    GET(s_rasFromImg, "_Z20RwRasterSetFromImageP8RwRasterP7RwImage");
    GET(s_texCreate, "_Z15RwTextureCreateP8RwRaster");
    GET(s_prepare, "_ZN10MobileMenu15PrepareToRenderEv");
    GET(s_rs, "RsGlobal");
    #undef GET
    return true;
}

bool GfxMeasure() {
    if (!s_rs) s_rs = (int*)GameSym("RsGlobal");
    if (!s_rs || s_rs[2] <= 0 || s_rs[3] <= 0) return false;
    s_scale = s_rs[3] / 720.0f;
    s_w = s_rs[2] / s_scale;
    s_ox = 0;
    return true;
}

bool GfxBegin() {
    if (s_failed) return false;
    if (!s_fontRaster && (!Resolve() || !LoadTextures())) { s_failed = 1; return false; }
    if (!GfxMeasure()) return false;
    s_prepare(GameSym("gMobileMenu"));
    s_state(6, nullptr);           // tanpa uji kedalaman
    s_state(8, nullptr);
    s_state(12, (void*)1);         // alfa per titik
    s_state(10, (void*)5);         // src alpha
    s_state(11, (void*)6);         // 1 - src alpha
    s_state(9, (void*)2);          // linear
    s_state(2, (void*)3);          // clamp
    s_bound = nullptr; s_n = 0;
    return true;
}
void GfxEnd() { Flush(); s_state(1, nullptr); }
float GfxWidth() { return s_w; }
float GfxScale() { return s_scale; }
void ToDesign(int px, int py, float* x, float* y) { *x = (px - s_ox) / s_scale; *y = py / s_scale; }
bool HasLogo() { return s_logoRaster != nullptr; }

// ---- Warna ----
static Rgba Mix(Rgba a, Rgba b, float t) {
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return {(uint8_t)(a.r + (b.r - a.r) * t), (uint8_t)(a.g + (b.g - a.g) * t), (uint8_t)(a.b + (b.b - a.b) * t), (uint8_t)(a.a + (b.a - a.a) * t)};
}
static Rgba At(const Paint& p, float x, float y) {
    if (!p.dir) return p.a;
    if (p.dir == 3) return Mix(p.a, p.b, p.to > 0 ? fabsf(x - p.from) / p.to : 0); // dari tengah ke kiri-kanan
    const float v = p.dir == 1 ? x : y, d = p.to - p.from;
    return Mix(p.a, p.b, d ? (v - p.from) / d : 0);
}
static Rgba Clear(Rgba c) { c.a = 0; return c; }

// ---- Bentuk ----
// Garis tepi persegi membulat (searah jarum jam) + arah keluar tiap titik.
static int Outline(float x, float y, float w, float h, float r, float* px, float* py, float* nx, float* ny) {
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    const int seg = r * s_scale < 2 ? 0 : r * s_scale < 8 ? 4 : 8;
    const float cx[4] = {x + w - r, x + w - r, x + r, x + r}, cy[4] = {y + r, y + h - r, y + h - r, y + r};
    const float start[4] = {-1.5707963f, 0, 1.5707963f, 3.1415927f};
    int n = 0;
    for (int k = 0; k < 4; k++)
        for (int i = 0; i <= seg; i++) {
            const float a = seg ? start[k] + 1.5707963f * i / seg : start[k] + 0.7853982f;
            const float c = cosf(a), s = sinf(a);
            px[n] = cx[k] + c * r; py[n] = cy[k] + s * r;
            nx[n] = seg ? c : c * 1.4142f; ny[n] = seg ? s : s * 1.4142f;
            n++;
        }
    // tepi lurus dipecah supaya gradasi tetap benar di segitiga besar
    const float step = 48;
    float qx[128], qy[128], mx[128], my[128];
    int m = 0;
    for (int i = 0; i < n && m < 120; i++) {
        const int j = (i + 1) % n;
        qx[m] = px[i]; qy[m] = py[i]; mx[m] = nx[i]; my[m] = ny[i]; m++;
        const float dx = px[j] - px[i], dy = py[j] - py[i], len = sqrtf(dx * dx + dy * dy);
        const int parts = (int)(len / step);
        for (int k = 1; k <= parts && m < 120; k++) {
            const float t = (float)k / (parts + 1);
            qx[m] = px[i] + dx * t; qy[m] = py[i] + dy * t; mx[m] = dy / len; my[m] = -dx / len; m++;
        }
    }
    memcpy(px, qx, m * sizeof(float)); memcpy(py, qy, m * sizeof(float)); memcpy(nx, mx, m * sizeof(float)); memcpy(ny, my, m * sizeof(float));
    return m;
}
void FillRound(float x, float y, float w, float h, float r, const Paint& p) {
    if (w <= 0 || h <= 0) return;
    float px[128], py[128], nx[128], ny[128];
    const int n = Outline(x, y, w, h, r, px, py, nx, ny);
    const float aa = 1.0f / s_scale, mx = x + w / 2, my = y + h / 2;
    Vtx* v = Tris(n * 3, nullptr);
    for (int i = 0; i < n; i++) {
        const int j = (i + 1) % n;
        // isi: kipas dari tengah, sedikit ke dalam supaya tepinya bisa dihaluskan
        const float ax = px[i] - nx[i] * aa * 0.5f, ay = py[i] - ny[i] * aa * 0.5f;
        const float bx = px[j] - nx[j] * aa * 0.5f, by = py[j] - ny[j] * aa * 0.5f;
        Put(v++, mx, my, At(p, mx, my)); Put(v++, ax, ay, At(p, ax, ay)); Put(v++, bx, by, At(p, bx, by));
        const float ox = px[i] + nx[i] * aa * 0.5f, oy = py[i] + ny[i] * aa * 0.5f;
        const float qx = px[j] + nx[j] * aa * 0.5f, qy = py[j] + ny[j] * aa * 0.5f;
        Put(v++, ax, ay, At(p, ax, ay)); Put(v++, ox, oy, Clear(At(p, ox, oy))); Put(v++, qx, qy, Clear(At(p, qx, qy)));
        Put(v++, ax, ay, At(p, ax, ay)); Put(v++, qx, qy, Clear(At(p, qx, qy))); Put(v++, bx, by, At(p, bx, by));
    }
}
void FillRect(float x, float y, float w, float h, const Paint& p) {
    if (w <= 0 || h <= 0) return;
    Vtx* v = Tris(2, nullptr);
    Put(v++, x, y, At(p, x, y)); Put(v++, x + w, y, At(p, x + w, y)); Put(v++, x + w, y + h, At(p, x + w, y + h));
    Put(v++, x, y, At(p, x, y)); Put(v++, x + w, y + h, At(p, x + w, y + h)); Put(v++, x, y + h, At(p, x, y + h));
}
void StrokeRound(float x, float y, float w, float h, float r, float t, Rgba c) {
    float px[128], py[128], nx[128], ny[128];
    const int n = Outline(x, y, w, h, r, px, py, nx, ny);
    const float aa = 1.0f / s_scale, half = t / 2;
    Vtx* v = Tris(n * 6, nullptr);
    for (int i = 0; i < n; i++) {
        const int j = (i + 1) % n;
        float d[4] = {-half - aa / 2, -half + aa / 2, half - aa / 2, half + aa / 2};
        if (half < aa / 2) { d[1] = d[2] = 0; }
        for (int b = 0; b < 3; b++) {
            const Rgba c0 = b == 0 ? Clear(c) : c, c1 = b == 2 ? Clear(c) : c;
            const float a0 = d[b], a1 = d[b + 1];
            Put(v++, px[i] + nx[i] * a0, py[i] + ny[i] * a0, c0); Put(v++, px[i] + nx[i] * a1, py[i] + ny[i] * a1, c1); Put(v++, px[j] + nx[j] * a1, py[j] + ny[j] * a1, c1);
            Put(v++, px[i] + nx[i] * a0, py[i] + ny[i] * a0, c0); Put(v++, px[j] + nx[j] * a1, py[j] + ny[j] * a1, c1); Put(v++, px[j] + nx[j] * a0, py[j] + ny[j] * a0, c0);
        }
    }
}
void FillRadial(float cx, float cy, float r0, float r1, Rgba in, Rgba out) {
    const int seg = 48;
    Vtx* v = Tris(seg * (r0 > 0 ? 3 : 2), nullptr);
    for (int i = 0; i < seg; i++) {
        const float a = 6.2831853f * i / seg, b = 6.2831853f * (i + 1) / seg;
        const float ca = cosf(a), sa = sinf(a), cb = cosf(b), sb = sinf(b);
        if (r0 > 0) { Put(v++, cx, cy, in); Put(v++, cx + ca * r0, cy + sa * r0, in); Put(v++, cx + cb * r0, cy + sb * r0, in); }
        Put(v++, cx + ca * r0, cy + sa * r0, in); Put(v++, cx + ca * r1, cy + sa * r1, out); Put(v++, cx + cb * r1, cy + sb * r1, out);
        Put(v++, cx + ca * r0, cy + sa * r0, in); Put(v++, cx + cb * r1, cy + sb * r1, out); Put(v++, cx + cb * r0, cy + sb * r0, in);
    }
}
void FillTri(float x0, float y0, float x1, float y1, float x2, float y2, Rgba c) {
    Vtx* v = Tris(1, nullptr);
    Put(v++, x0, y0, c); Put(v++, x1, y1, c); Put(v++, x2, y2, c);
}
void DrawLogo(float cx, float y, float h, float alpha) {
    if (!s_logoRaster) return;
    const float w = h * kLogoW / kLogoH, x = cx - w / 2;
    const Rgba c = Fade(C(0xFFFFFF), alpha);
    Vtx* v = Tris(2, s_logoRaster);
    Put(v++, x, y, c, 0, 0); Put(v++, x + w, y, c, s_logoU, 0); Put(v++, x + w, y + h, c, s_logoU, s_logoV);
    Put(v++, x, y, c, 0, 0); Put(v++, x + w, y + h, c, s_logoU, s_logoV); Put(v++, x, y + h, c, 0, s_logoV);
}

// ---- Teks (UTF-8, huruf yang tidak ada dilewati) ----
static const FontData& Font(FontId f) {
    if (f == kFontScript) return kScript;
    if (f == kFontTitle) return g_cfg.fontStyle ? kGta : kTitle;
    return f == kFontBold ? kBodyBold : kBody;
}
// Pricedown jauh lebih sempit dari Michroma: ukuran dibesarkan, jarak antarhuruf dirapatkan
static void Adjust(FontId id, float& size, float& track) {
    if (id == kFontTitle && g_cfg.fontStyle) { size *= 1.7f; track *= 0.25f; }
}
static const Glyph* Find(const FontData& f, int c) {
    for (int i = 0; i < f.count; i++) if (f.glyphs[i].code == c) return &f.glyphs[i];
    return nullptr;
}
static int Next(const char*& s) {
    const uint8_t c = (uint8_t)*s++;
    if (c < 0x80) return c;
    int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1, v = c & (0x3F >> n);
    while (n-- && (*s & 0xC0) == 0x80) v = v << 6 | (*s++ & 0x3F);
    return v;
}
float TextWidth(FontId id, const char* s, float size, float track) {
    Adjust(id, size, track);
    const FontData& f = Font(id);
    const float k = size / f.size;
    float w = 0; int count = 0;
    while (*s) { const Glyph* g = Find(f, Next(s)); if (g) { w += g->adv * k; count++; } }
    return count ? w + track * (count - 1) : 0;
}
float DrawText(FontId id, const char* s, float x, float y, float size, Rgba c, float track, Align a) {
    const float w = TextWidth(id, s, size, track);
    Adjust(id, size, track);
    const FontData& f = Font(id);
    const float k = size / f.size;
    if (a == kCenter) x -= w / 2;
    if (a == kRight) x -= w;
    const float top = y - f.ascent * k;
    while (*s) {
        const Glyph* g = Find(f, Next(s));
        if (!g) continue;
        if (g->w && g->h) {
            const float x0 = x + g->l * k, y0 = top + g->t * k, x1 = x0 + g->w * k, y1 = y0 + g->h * k;
            const float u0 = (float)g->x / kAtlasW * s_fontU, v0 = (float)g->y / kAtlasH * s_fontV;
            const float u1 = (float)(g->x + g->w) / kAtlasW * s_fontU, v1 = (float)(g->y + g->h) / kAtlasH * s_fontV;
            Vtx* v = Tris(2, s_fontRaster);
            Put(v++, x0, y0, c, u0, v0); Put(v++, x1, y0, c, u1, v0); Put(v++, x1, y1, c, u1, v1);
            Put(v++, x0, y0, c, u0, v0); Put(v++, x1, y1, c, u1, v1); Put(v++, x0, y1, c, u0, v1);
        }
        x += g->adv * k + track;
    }
    return w;
}
