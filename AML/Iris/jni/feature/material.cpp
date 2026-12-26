// material.cpp - lihat material.h
#include "feature/material.h"
#include "core/frame.h"
#include "core/pass.h"
#include "core/shader.h"
#include "game/entity.h"
#include "game/rwmaterial.h"
#include "platform/fs.h"
#include "platform/gl.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace iris::material {

Settings g_Mat;

static const cfg::Key kKeys[] =
{
    cfg::Bool("Enabled", &g_Mat.enabled, true, cfg::RESTART, "Database material per tekstur",
              "jenis, kekasaran, F0 & porositas per tekstur dari files/Iris_shader/materials.dat (kalau tidak ada: salinan\n"
              "bawaan di .so), plus flag IDE model (kaca, pohon). Tekstur yang tidak cocok: material bawaan shader"),
    cfg::Bool("GlassInterior", &g_Mat.glassInterior, true, cfg::RESTART, "Kaca jendela: Fresnel + ruangan palsu",
              "tekstur berjenis kaca = pantulan Fresnel + ruangan palsu di baliknya (paralaks): siang gelap (2% cahaya\n"
              "luar), malam sebagian ruangan menyala 80-300 lux menurut jam"),
    cfg::Bool("DetailNormals", &g_Mat.detailNormals, true, cfg::RESTART, "Relief mikro aspal/beton/batu",
              "butir agregat & gelombang milimeter-sentimeter dari noise dunia (tanpa tekstur baru): kilau jalan basah\n"
              "pecah jadi bintik & garis seperti nyata"),
    cfg::Bool("WetActors", &g_Mat.wetActors, true, cfg::RESTART, "Ped & kendaraan ikut basah",
              "pakaian menggelap (porositas kain), cat & kaca kendaraan berbutir air; teduh (collision game) = kering"),
    cfg::Bool("WallStreaks", &g_Mat.wallStreaks, true, cfg::RESTART, "Aliran air hujan di dinding & kaca",
              "saat hujan permukaan tegak yang terbuka dialiri alur air: di kaca alur sempit dengan tetesan meluncur,\n"
              "di dinding noda basah memanjang"),
    cfg::Float("TextureRelief", &g_Mat.texRelief, 1.0f, 0.0f, 2.0f, 0.1f, cfg::RESTART, "Relief dari gambar tekstur",
               "nat bata, retak, serat kayu & kerikil jadi timbul dan bercelah (tinggi dibaca dari terang-gelap tekstur,\n"
               "4 sampel per piksel, tanpa tekstur baru). 0 = rata seperti dulu"),
    cfg::Float("TextureRoughness", &g_Mat.texRough, 1.0f, 0.0f, 2.0f, 0.1f, cfg::RESTART, "Kekasaran per piksel dari tekstur",
               "bagian bersih/aus lebih licin, celah & kotoran lebih kasar, di sekitar kekasaran jenis materialnya.\n"
               "0 = satu kekasaran untuk seluruh tekstur"),
};
const cfg::Section kSection = { "Materials", "Material per draw: flag IDE model + database tekstur materials.dat (MATERIALS.md).",
                                kKeys, IRIS_COUNTOF(kKeys) };

namespace {

Db   s_Db;
char s_Source[64];
bool s_Active;

// ---- cache (thread game; destroy bisa dari thread lain -> kunci). Tekstur: pointer + hash nama (pointer bisa dipakai
// ulang setelah dihapus). Raster: material terakhir tekstur yang memakainya.
struct TexEntry { uintptr_t tex; uint32_t nameHash; uint32_t packed; };
struct RasEntry { uintptr_t ras; uint32_t packed; };
constexpr int kCache = 8192;
TexEntry s_Tex[kCache];
RasEntry s_Ras[kCache];
int      s_TexN, s_RasN;
int      s_Lock;
inline void Lock()   { while(__atomic_exchange_n(&s_Lock, 1, __ATOMIC_ACQUIRE)) {} }
inline void Unlock() { __atomic_store_n(&s_Lock, 0, __ATOMIC_RELEASE); }
inline uint32_t Slot(uintptr_t p) { return (uint32_t)((p >> 4) * 2654435761u) & (kCache - 1); }

uint32_t NameHash(const char* n)
{
    uint32_t h = 2166136261u;
    for(int i = 0; i < 32 && n[i]; ++i) h = (h ^ (uint8_t)tolower((unsigned char)n[i])) * 16777619u;
    return h | 1u;
}

uint64_t s_Meshes, s_Known, s_TexSeen;
unsigned s_Emits, s_TreeOv, s_GlassOv;
uint32_t s_TypeHits[TYPE_COUNT];
uint32_t s_Last = 0xFFFFFFFFu;      // belum pernah dikirim

uint32_t TexParams(uintptr_t tex, const char* name)
{
    uint32_t h = NameHash(name);
    uint32_t i = Slot(tex);
    for(int k = 0; k < 16; ++k, i = (i + 1) & (kCache - 1))
    {
        if(s_Tex[i].tex == tex && s_Tex[i].nameHash == h) return s_Tex[i].packed;
        if(!s_Tex[i].tex) break;
    }
    uint32_t p = Lookup(s_Db, name);
    ++s_TexSeen;
    if(p) { int t = TypeOf(p); if(t >= 0 && t < TYPE_COUNT) ++s_TypeHits[t]; }
    if(s_TexN > kCache * 3 / 4) { memset(s_Tex, 0, sizeof(s_Tex)); s_TexN = 0; }
    i = Slot(tex);
    for(int k = 0; k < 16; ++k, i = (i + 1) & (kCache - 1))
        if(!s_Tex[i].tex || s_Tex[i].tex == tex) { if(!s_Tex[i].tex) ++s_TexN; s_Tex[i] = { tex, h, p }; break; }
    return p;
}

void RasterPut(uintptr_t ras, uint32_t p)
{
    if(!ras) return;
    if(s_RasN > kCache * 3 / 4) { memset(s_Ras, 0, sizeof(s_Ras)); s_RasN = 0; }
    uint32_t i = Slot(ras);
    for(int k = 0; k < 16; ++k, i = (i + 1) & (kCache - 1))
        if(!s_Ras[i].ras || s_Ras[i].ras == ras) { if(!s_Ras[i].ras) ++s_RasN; s_Ras[i] = { ras, p }; return; }
}

bool RasterGet(uintptr_t ras, uint32_t* p)
{
    uint32_t i = Slot(ras);
    for(int k = 0; k < 16; ++k, i = (i + 1) & (kCache - 1))
    {
        if(s_Ras[i].ras == ras) { *p = s_Ras[i].packed; return true; }
        if(!s_Ras[i].ras) return false;
    }
    return false;
}

// hapus kunci & seluruh rantai sesudahnya (tanpa celah di probing linear)
template<class E> void Erase(E* tab, int& count, uintptr_t key)
{
    uint32_t i = Slot(key);
    for(int k = 0; k < 16; ++k, i = (i + 1) & (kCache - 1))
    {
        if(!*(uintptr_t*)&tab[i]) return;
        if(*(uintptr_t*)&tab[i] == key)
        {
            for(int j = k; j < 16 && *(uintptr_t*)&tab[i]; ++j, i = (i + 1) & (kCache - 1)) { memset(&tab[i], 0, sizeof(E)); --count; }
            return;
        }
    }
}

// ---- kelas model dari flag IDE (statis setelah model dimuat): 0 belum dicek, 1 biasa, 2 pohon, 3 kaca
enum { CLS_UNKNOWN = 0, CLS_NONE = 1, CLS_TREE = 2, CLS_GLASS = 3 };
constexpr int kModels = 20000;
uint8_t s_Class[kModels];
int     s_Cur = CLS_NONE;           // atom yang sedang digambar

int ModelClass(int mi)
{
    if(mi < 0 || mi >= kModels) return CLS_NONE;
    if(!s_Class[mi]) s_Class[mi] = game::entity::IsGlass(mi) ? CLS_GLASS : game::entity::IsAnyTree(mi) ? CLS_TREE : CLS_NONE;
    return s_Class[mi];
}

// data game didahulukan
uint32_t Final(uint32_t p)
{
    if(s_Cur == CLS_GLASS && TypeOf(p) != GLASS) { ++s_GlassOv; return PackDefault(GLASS); }
    if(s_Cur == CLS_TREE && !p) { ++s_TreeOv; return PackDefault(FOLIAGE); }
    return p;
}

// ---- thread render
void Apply(uint64_t packed)
{
    float v[4];
    Unpack((uint32_t)packed, v);
    gl.glVertexAttrib4f(ATTRIB, v[0], v[1], v[2], v[3]);
}

void Emit(uint32_t p)
{
    if(p == s_Last) return;
    if(pass::EmitRaw(Apply, p)) { s_Last = p; ++s_Emits; }
}

// ---- hook (thread game)
void OnMesh(uintptr_t tex, uintptr_t ras, const char* name)
{
    if(!s_Active) return;
    ++s_Meshes;
    uint32_t p = 0;
    if(tex)
    {
        Lock();
        p = TexParams(tex, name);
        RasterPut(ras, p);
        Unlock();
    }
    if(p) ++s_Known;
    Emit(Final(p));
}

void OnRaster(uintptr_t ras)
{
    if(!s_Active) return;
    uint32_t p = 0;
    if(ras) { Lock(); RasterGet(ras, &p); Unlock(); }
    Emit(Final(p));
}

void OnAtomic(int mi, bool begin) { s_Cur = begin ? ModelClass(mi) : CLS_NONE; }
void OnTexDestroy(uintptr_t t) { Lock(); Erase(s_Tex, s_TexN, t); Unlock(); }
void OnRasDestroy(uintptr_t r) { Lock(); Erase(s_Ras, s_RasN, r); Unlock(); }

// awal dunia: kirim ulang (konteks GL bisa baru, atribut konstan kembali ke bawaan)
void OnScene(const game::events::Info& i, void*) { if(i.sceneDepth == 1) s_Last = 0xFFFFFFFFu; }

void BadLine(int line, const char* why, void*)
{
    static int shown;
    if(shown++ < 5) Log("[material] %s baris %d diabaikan: %s", s_Source, line, why);
}

int Load(const char* text, const char* source)
{
    snprintf(s_Source, sizeof(s_Source), "%s", source);
    return Parse(s_Db, text, BadLine, nullptr);
}

void DefineShader()
{
    shader::Define("PHYS_GLASS_INTERIOR", g_Mat.glassInterior ? "1" : "0");
    shader::Define("PHYS_DETAIL_NORMAL", g_Mat.detailNormals ? "1" : "0");
    char v[16];
    snprintf(v, sizeof(v), "%.2f", g_Mat.texRelief); shader::Define("PHYS_TEX_RELIEF", v);
    snprintf(v, sizeof(v), "%.2f", g_Mat.texRough);  shader::Define("PHYS_TEX_ROUGH", v);
    shader::Define("PHYS_TEX_PBR", g_Mat.texRelief > 0.0f || g_Mat.texRough > 0.0f ? "1" : "0");
    shader::Define("PHYS_WET_ACTORS", g_Mat.wetActors ? "1" : "0");
    shader::Define("PHYS_STREAKS", g_Mat.wallStreaks ? "1" : "0");
}

} // namespace

bool Init()
{
    s_Active = false;
    DefineShader();
    if(!g_Mat.enabled) { Log("[material] nonaktif ([Materials] Enabled=0): material bawaan shader"); return false; }
    char* t = fs::ReadText(FilesPath("Iris_shader/materials.dat"));
    int n = t ? Load(t, "files/Iris_shader/materials.dat") : Load(kDefaultDat, "bawaan (.so)");
    free(t);
    if(n <= 0) { Log("[material] tidak ada aturan di %s -> nonaktif", s_Source); return false; }
    game::rwmaterial::Handlers h = { OnMesh, OnRaster, OnAtomic, OnTexDestroy, OnRasDestroy };
    if(!game::rwmaterial::Install(h)) { Log("[material] titik material RenderWare tidak terpasang -> nonaktif"); return false; }
    frame::On(game::events::SCENE_BEFORE, OnScene);
    s_Active = true;
    Log("[material] aktif: %d aturan dari %s%s, flag IDE kaca & pohon, atribut verteks %d", n, s_Source,
        s_Db.bad ? " (ada baris diabaikan)" : "", ATTRIB);
    return true;
}

void LogSummary()
{
    if(!s_Active) return;
    char b[512]; int o = 0;
    unsigned known = 0;
    for(int i = 0; i < TYPE_COUNT; ++i)
    {
        known += s_TypeHits[i];
        if(s_TypeHits[i] && o < (int)sizeof(b) - 32) o += snprintf(b + o, sizeof(b) - (size_t)o, "%s%s %u", o ? ", " : "", TypeName(i), s_TypeHits[i]);
    }
    Log("[material] %u tekstur dikenali dari %llu tekstur yang digambar (%s) | %llu mesh, %llu dengan aturan, flag IDE: "
        "%u kaca, %u daun pohon | %u kirim atribut", known, (unsigned long long)s_TexSeen, o ? b : "belum ada",
        (unsigned long long)s_Meshes, (unsigned long long)s_Known, s_GlassOv, s_TreeOv, s_Emits);
}

void GetTestInfo(TestInfo* out)
{
    out->active = s_Active; out->rules = s_Db.n; out->source = s_Source; out->emits = s_Emits;
    out->last = s_Last; out->treeOverrides = s_TreeOv; out->glassOverrides = s_GlassOv;
}

int LoadForTest(const char* text)
{
    int n = Load(text, "uji");
    game::rwmaterial::Handlers h = { OnMesh, OnRaster, OnAtomic, OnTexDestroy, OnRasDestroy };
    game::rwmaterial::Install(h);           // simbol palsu tidak lengkap: handler tetap tersimpan untuk jalur uji
    s_Active = n > 0;
    return n;
}

void ResetForTest()
{
    Free(s_Db); s_Source[0] = 0; s_Active = false;
    memset(s_Tex, 0, sizeof(s_Tex)); memset(s_Ras, 0, sizeof(s_Ras)); s_TexN = s_RasN = 0;
    memset(s_Class, 0, sizeof(s_Class)); s_Cur = CLS_NONE;
    s_Meshes = s_Known = s_TexSeen = 0; s_Emits = s_TreeOv = s_GlassOv = 0; memset(s_TypeHits, 0, sizeof(s_TypeHits));
    s_Last = 0xFFFFFFFFu;
    game::rwmaterial::ResetForTest();
}

} // namespace iris::material
