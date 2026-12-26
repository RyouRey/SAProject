// rwmaterial.cpp - lihat rwmaterial.h
#include "game/rwmaterial.h"
#include "game/sym.h"
#include "platform/hook.h"
#include "platform/log.h"
#include <string.h>

namespace iris::game::rwmaterial {

namespace {
Handlers s_H;
bool     s_On;

int      (*O_SetRS)(int, void*);
int      (*O_SetRSNX)(int, void*);
uint64_t (*O_SetMatProps)(const void*, unsigned);
uint64_t (*O_DrawStored)(void*);
void*    (*O_AtomicCB)(void*);
int      (*O_RasDestroy)(void*);
int      (*O_TexDestroy)(void*);
int16_t  (*s_ModelIndex)(void*);
const char* (*s_FrameName)(void*);
void     (*s_Sheer)(bool);
int      s_Atom = -2;                          // atom yang sedang digambar: indeks model, -1 ped/kendaraan, -2 tidak ada
bool     s_InSheer;

constexpr int RS_TEXTURERASTER = 1;

void FromMaterial(const void* mat)
{
    if(!s_On || !s_H.mesh) return;
    uintptr_t tex = mat ? *(const uintptr_t*)mat : 0;
    if(!tex) { s_H.mesh(0, 0, nullptr); return; }
    char name[33];
    memcpy(name, (const char*)(tex + 0x20), 32); name[32] = 0;
    s_H.mesh(tex, *(const uintptr_t*)tex, name);
}

void FromRaster(const void* ras) { if(s_On && s_H.raster) s_H.raster((uintptr_t)ras); }

int H_SetRS(int st, void* v)   { if(st == RS_TEXTURERASTER) FromRaster(v); return O_SetRS(st, v); }
int H_SetRSNX(int st, void* v) { if(st == RS_TEXTURERASTER) FromRaster(v); return O_SetRSNX(st, v); }
uint64_t H_SetMatProps(const void* m, unsigned f) { FromMaterial(m); return O_SetMatProps(m, f); }
bool IsGlass(const void* mat)              // RpMaterial: tekstur, lalu RwRGBA
{
    const uint8_t a = mat ? *((const uint8_t*)mat + 0x0B) : 255;
    return s_Sheer && s_Atom == -1 && !s_InSheer && a > 0 && a < 255;
}
uint64_t H_DrawStored(void* inst)
{
    const void* mat = inst ? *(void* const*)((const char*)inst + 0x48) : nullptr;
    if(inst) FromMaterial(mat);
    if(!IsGlass(mat)) return O_DrawStored(inst);
    s_Sheer(true);
    const uint64_t r = O_DrawStored(inst);
    s_Sheer(false);
    return r;
}

int AtomicModel(void* a) { return s_ModelIndex && a ? s_ModelIndex(a) : -1; }
bool SpinnerName(const char* n)
{
    if(!n) return false;
    if(n[0] == 'm') return !strncmp(n, "moving_rotor", 12) || !strncmp(n, "moving_prop", 11);
    return !strncmp(n, "toprotor", 8) || !strncmp(n, "rearrotor", 9);
}
bool IsSpinner(void* a, int mi)            // RwObject: jenis, subjenis, flag (4 byte), lalu induk = RwFrame*
{
    if(mi >= 0 || !s_Sheer || !s_FrameName || !a) return false;
    void* frame = *(void* const*)((const char*)a + 8);
    return frame && SpinnerName(s_FrameName(frame));
}
void* H_AtomicCB(void* a)
{
    if(!s_On || !s_H.atomic) return O_AtomicCB(a);
    int mi = AtomicModel(a);
    const bool sp = IsSpinner(a, mi);
    s_H.atomic(mi, true);
    const int was = s_Atom; s_Atom = mi;
    if(sp) { s_Sheer(true); s_InSheer = true; }
    void* r = O_AtomicCB(a);
    if(sp) { s_InSheer = false; s_Sheer(false); }
    s_Atom = was;
    s_H.atomic(mi, false);
    return r;
}
int H_RasDestroy(void* r) { if(r && s_On && s_H.destroyRaster) s_H.destroyRaster((uintptr_t)r); return O_RasDestroy(r); }
int H_TexDestroy(void* t) { if(t && s_On && s_H.destroyTexture) s_H.destroyTexture((uintptr_t)t); return O_TexDestroy(t); }
} // namespace

void OnSheer(void (*fn)(bool)) { s_Sheer = fn; }

bool Install(const Handlers& h)
{
    s_H = h;
    s_FrameName = (const char* (*)(void*))Sym("_Z16GetFrameNodeNameP7RwFrame");
    s_ModelIndex = (int16_t (*)(void*))Sym("_ZN18CVisibilityPlugins17GetModelInfoIndexEP8RpAtomic");
    struct { const char* sym; void* fn; void** orig; } H[] =
    {
        { "_Z16RwTextureDestroyP9RwTexture",                         (void*)H_TexDestroy,  (void**)&O_TexDestroy },
        { "_Z15RwRasterDestroyP8RwRaster",                           (void*)H_RasDestroy,  (void**)&O_RasDestroy },
        { "_Z27AtomicDefaultRenderCallBackP8RpAtomic",               (void*)H_AtomicCB,    (void**)&O_AtomicCB },
        { "_Z23_rwOpenGLSetRenderState13RwRenderStatePv",            (void*)H_SetRS,       (void**)&O_SetRS },
        { "_Z31_rwOpenGLSetRenderStateNoExtras13RwRenderStatePv",    (void*)H_SetRSNX,     (void**)&O_SetRSNX },
        { "_Z36_rwOpenGLLightsSetMaterialPropertiesPK10RpMaterialj", (void*)H_SetMatProps, (void**)&O_SetMatProps },
        { "_ZN24RxOpenGLMeshInstanceData10DrawStoredEv",             (void*)H_DrawStored,  (void**)&O_DrawStored },
    };
    uintptr_t addr[7];
    int missing = 0;
    for(int i = 0; i < 7; ++i) if(!(addr[i] = Sym(H[i].sym))) { ++missing; Log("[game] material RW: simbol tidak ada: %s", H[i].sym); }
    if(missing || !s_ModelIndex) { Log("[game] material RW: %d simbol tidak ada -> nonaktif", missing + !s_ModelIndex); return false; }
    // destroy dulu (cache selalu bersih), atom sebelum titik yang mengirim nilai
    for(int i = 0; i < 7; ++i)
        if(!hook::Inline("material", H[i].sym, addr[i], H[i].fn, H[i].orig))
        {
            Log("[game] material RW: GAGAL hook %s -> nonaktif", H[i].sym);
            return false;                      // hook yang sudah terpasang hanya meneruskan (s_On = false)
        }
    s_On = true;
    Log("[game] material RW: 7 titik terpasang (mesh, raster, atom + model IDE, destroy)");
    return true;
}

void TestMaterial(const void* m) { bool o = s_On; s_On = true; FromMaterial(m); s_On = o; }
void TestInstance(const void* inst) { bool o = s_On; s_On = true; if(inst) FromMaterial(*(void* const*)((const char*)inst + 0x48)); s_On = o; }
void TestRaster(const void* r) { bool o = s_On; s_On = true; FromRaster(r); s_On = o; }
bool TestIsSpinner(const char* n) { return SpinnerName(n); }
void TestSheer(bool begin) { if(s_Sheer) s_Sheer(begin); }
bool TestDrawStored(const void* inst, uint64_t (*draw)(void*))
{
    O_DrawStored = draw; const bool g = IsGlass(*(void* const*)((const char*)inst + 0x48));
    H_DrawStored((void*)inst); return g;
}
void TestAtomic(const void* a, void (*body)())
{
    int mi = AtomicModel((void*)a);
    const int was = s_Atom; s_Atom = mi;
    if(s_H.atomic) s_H.atomic(mi, true);
    if(body) body();
    s_Atom = was;
    if(s_H.atomic) s_H.atomic(mi, false);
}
void TestDestroy(const void* t, const void* r)
{
    if(t && s_H.destroyTexture) s_H.destroyTexture((uintptr_t)t);
    if(r && s_H.destroyRaster) s_H.destroyRaster((uintptr_t)r);
}
void ResetForTest() { memset(&s_H, 0, sizeof(s_H)); s_On = false; s_ModelIndex = nullptr; s_FrameName = nullptr; s_Sheer = nullptr; s_Atom = -2; s_InSheer = false; }

} // namespace iris::game::rwmaterial
