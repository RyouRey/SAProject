// Uji di PC: semua fungsi game ditiru, segitiga digambar dengan rasterizer perangkat lunak.
#include "../src/mu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include <assert.h>
#include <map>
#include <string>
#include <vector>
#include <algorithm>
Config g_cfg;
static uint8_t* B;
uintptr_t GameBase() { return (uintptr_t)B; }
void Log(const char* f, ...) { va_list a; va_start(a, f); printf("  log: "); vprintf(f, a); puts(""); va_end(a); }
static int bootFrames; void BootFrame() { bootFrames++; }
bool HookSlot(const char*, uint32_t slot, uint32_t func, void* to, void** orig) { void** p = (void**)(B + slot); assert(*p == B + func); *orig = *p; *p = to; return true; }
static int patched; bool PatchWord(const char*, uint32_t a, uint32_t expect, uint32_t v) { uint32_t* p = (uint32_t*)(B + a); assert(*p == expect || *p == v); *p = v; patched++; return true; }
bool WriteCode(uint32_t a, const uint32_t* w, int n) { memcpy(B + a, w, 4 * n); return true; }
bool SwapSlot(uint32_t slot, void* to, void** orig) { void** p = (void**)(B + slot); *orig = *p; *p = to; return true; }
#include "../src/gfx.cpp"
#include "../src/menu.cpp"
#include "../src/settings.cpp"
#include "../src/hub.cpp"
#include "../src/mods.cpp"
#include <dlfcn.h>
static void* testDlopen(const char* n, int) { return n && (!strcmp(n, "libAML.so") || !strcmp(n, "libSAUI.so")) ? dlopen(nullptr, RTLD_NOW) : nullptr; }
#define dlopen testDlopen
#include "../src/sautils.cpp"
#undef dlopen
#include "../src/popup.cpp"
#include "../src/loading.cpp"
static uintptr_t testRet;
#define SAUI_RET testRet
#include "../src/hud.cpp"

// ---- RenderWare tiruan ----
static int SW = 1612, SH = 720;
static std::vector<float> fb; // RGB 0..1
struct Ras { int w, h; std::vector<uint8_t> px; };
static Ras* cur; static int blendS = 5, blendD = 6;
static void state(int s, void* v) { if (s == 1) cur = (Ras*)v; if (s == 10) blendS = (int)(intptr_t)v; if (s == 11) blendD = (int)(intptr_t)v; }
static void prepare(void*) {}
// database tekstur tiruan: gambar asli dari OBB (dibuka lebih dulu oleh alat pembaca tekstur) di TEXDIR
#ifndef TEXDIR
#define TEXDIR "/tmp/ui/raw"
#endif
static std::map<std::string, uint8_t*> texs; static std::vector<std::string> texNames; static int texLive;
static uint8_t* getDb(const char* n) { static std::map<std::string, std::string*> d; auto& p = d[n]; if (!p) p = new std::string(n); return (uint8_t*)p; }
static int getEntry(uint8_t* db, const char* n, bool*) {
    const std::string k = *(std::string*)db + "_" + n; FILE* f = fopen((std::string(TEXDIR "/") + k).c_str(), "rb"); if (!f) return -1; fclose(f);
    for (size_t i = 0; i < texNames.size(); i++) if (texNames[i] == k) return (int)i; texNames.push_back(k); return (int)texNames.size() - 1;
}
static Ras* loadRas(const std::string& k) { FILE* f = fopen((std::string(TEXDIR "/") + k).c_str(), "rb"); assert(f); uint32_t d[2]; assert(fread(d, 4, 2, f) == 2); Ras* r = new Ras; r->w = d[0]; r->h = d[1]; r->px.resize(d[0] * d[1] * 4); assert(fread(r->px.data(), 1, r->px.size(), f) == r->px.size()); fclose(f); return r; }
static uint8_t* getTex(uint8_t*, int e) { auto& t = texs[texNames[e]]; if (!t) { t = (uint8_t*)calloc(1, 0x70); *(Ras**)t = loadRas(texNames[e]); texLive++; } return t; }
static void texDestroy(uint8_t* t) { if (--*(int*)(t + 0x64) > 0) return; for (auto& p : texs) if (p.second == t) p.second = nullptr; delete *(Ras**)t; free(t); texLive--; }
static void sample(Ras* r, float u, float v, float* out) {
    float x = u * r->w - 0.5f, y = v * r->h - 0.5f; int x0 = floorf(x), y0 = floorf(y); float fx = x - x0, fy = y - y0;
    for (int c = 0; c < 4; c++) out[c] = 0;
    for (int k = 0; k < 4; k++) { int xx = x0 + (k & 1), yy = y0 + (k >> 1); xx = xx < 0 ? 0 : xx >= r->w ? r->w - 1 : xx; yy = yy < 0 ? 0 : yy >= r->h ? r->h - 1 : yy;
        float wgt = ((k & 1) ? fx : 1 - fx) * ((k >> 1) ? fy : 1 - fy); for (int c = 0; c < 4; c++) out[c] += r->px[(yy * r->w + xx) * 4 + c] / 255.f * wgt; }
}
static long tris; static bool raster = true; // segitiga hanya digambar untuk frame yang disimpan
static void prim(int type, Vtx* v, int n) {
    assert(type == 3 && n % 3 == 0 && (blendS == 5 || (blendS == 1 && blendD == 4)));
    for (int t = 0; t < n; t += 3) {
        tris++; if (!raster) continue;
        Vtx& a = v[t]; Vtx& b = v[t + 1]; Vtx& c = v[t + 2];
        float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); if (fabsf(area) < 1e-6f) continue;
        int x0 = std::max(0, (int)floorf(std::min({a.x, b.x, c.x}))), x1 = std::min(SW - 1, (int)ceilf(std::max({a.x, b.x, c.x})));
        int y0 = std::max(0, (int)floorf(std::min({a.y, b.y, c.y}))), y1 = std::min(SH - 1, (int)ceilf(std::max({a.y, b.y, c.y})));
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float w0 = ((b.x - px) * (c.y - py) - (b.y - py) * (c.x - px)) / area, w1 = ((c.x - px) * (a.y - py) - (c.y - py) * (a.x - px)) / area, w2 = 1 - w0 - w1;
            if (w0 < -1e-5f || w1 < -1e-5f || w2 < -1e-5f) continue;
            float col[4] = {(a.r * w0 + b.r * w1 + c.r * w2) / 255, (a.g * w0 + b.g * w1 + c.g * w2) / 255, (a.b * w0 + b.b * w1 + c.b * w2) / 255, (a.a * w0 + b.a * w1 + c.a * w2) / 255};
            if (cur) { float t4[4]; sample(cur, a.u * w0 + b.u * w1 + c.u * w2, a.v * w0 + b.v * w1 + c.v * w2, t4); for (int k = 0; k < 4; k++) col[k] *= t4[k]; }
            float* d = &fb[(y * SW + x) * 3]; for (int k = 0; k < 3; k++) d[k] = blendS == 1 ? d[k] * (1 - col[k]) : d[k] * (1 - col[3]) + col[k] * col[3];
        }
    }
}
static void save(const char* name) {
    FILE* f = fopen(name, "wb"); fprintf(f, "P6 %d %d 255\n", SW, SH);
    for (float v : fb) fputc((int)(fminf(fmaxf(v, 0), 1) * 255 + 0.5f), f); fclose(f);
}
