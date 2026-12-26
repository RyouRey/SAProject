// light.cpp - lihat light.h
#include "feature/light.h"
#include "core/caster.h"
#include "core/frame.h"
#include "core/gpuprof.h"
#include "core/pass.h"
#include "core/shader.h"
#include "core/world.h"
#include "game/camera.h"
#include "game/entity.h"
#include "game/lights.h"
#include "game/scene.h"
#include "game/searchlight.h"
#include "game/state.h"
#include "game/traffic.h"
#include "game/vehicle.h"
#include "math/skyobj.h"
#include "platform/gl.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#ifndef GL_TEXTURE_CUBE_MAP_ARRAY
#define GL_TEXTURE_CUBE_MAP_ARRAY 0x9009
#endif

namespace iris::light {

Settings g_PL;

static const cfg::Key kKeys[] =
{
    cfg::Bool("Enabled", &g_PL.enabled, true, cfg::RESTART, "Lampu titik fisika",
              "api, ledakan, kilatan senjata, suar, lampu 2dfx (teras, pintu, interior, taman, pom bensin), lampu kendaraan &\n"
              "lampu lalu lintas: hukum kuadrat terbalik + BRDF yang sama dengan matahari + bayangan kubus"),
    cfg::Int("MaxLights", &g_PL.maxLights, 32, 16, kMaxLights, cfg::LIVE, "Lampu per frame",
             "jumlah lampu yang menerangi per frame, dipilih yang paling terang di posisi kamera"),
    cfg::Float("MaxLightDistance", &g_PL.maxDistance, 100.0f, 75.0f, 100.0f, 5.0f, cfg::LIVE, "Jarak lampu (m)",
               "lampu sejauh ini dari kamera masih menerangi, termasuk yang ditolak AddLight game (game hanya menerima lampu\n"
               "< jangkauan + 15 m). Lebih jauh = titik cahaya (corona) saja"),
    cfg::Float("EdgeLux", &g_PL.edgeLux, 2.0f, 0.01f, 20.0f, 0.1f, cfg::LIVE, "Cahaya di jangkauan game (lux)",
               "intensitas = EdgeLux x jangkauan^2 x kecerahan game (cd). 2.0: lampu teras jangkauan 6 m = 72 cd (~900 lumen)"),
    cfg::Float("MinLux", &g_PL.minLux, 0.02f, 0.001f, 1.0f, 0.005f, cfg::LIVE, "Cahaya habis (lux)",
               "cahaya di bawah ini dianggap habis (jangkauan potong, maks 4 x jangkauan game + 10 m)"),
    cfg::Float("LampMult", &g_PL.mult[LAMP], 1.0f, 0.0f, 100.0f, 0.1f, cfg::LIVE, "Pengali lampu 2dfx", "pengali intensitas lampu 2dfx"),
    cfg::Float("FireMult", &g_PL.mult[FIRE], 1.0f, 0.0f, 100.0f, 0.1f, cfg::LIVE, "Pengali api", "pengali intensitas api"),
    cfg::Float("ExplosionMult", &g_PL.mult[EXPLOSION], 20.0f, 0.0f, 100.0f, 0.5f, cfg::LIVE, "Pengali ledakan",
               "ledakan sangat terang sesaat"),
    cfg::Float("MuzzleFlashMult", &g_PL.mult[MUZZLE], 30.0f, 0.0f, 100.0f, 0.5f, cfg::LIVE, "Pengali kilatan senjata",
               "kilatan moncong senjata sangat terang sesaat"),
    cfg::Float("FlareMult", &g_PL.mult[PROJECTILE], 3.0f, 0.0f, 100.0f, 0.1f, cfg::LIVE, "Pengali suar/proyektil",
               "pengali intensitas suar & proyektil (CEntity::PreRender)"),
    cfg::Bool("Shadows", &g_PL.shadows, true, cfg::RESTART, "Bayangan lampu", "bayangan kubus (6 muka) untuk lampu terpenting"),
    cfg::Int("ShadowLights", &g_PL.shadowLights, 4, 1, kMaxShadows, cfg::RESTART, "Lampu berbayangan",
             "lampu lain tanpa bayangan (cahayanya bisa tembus dinding)"),
    cfg::Int("ShadowResolution", &g_PL.shadowRes, 512, 64, 2048, cfg::RESTART, "Resolusi peta kubus",
             "sisi tiap muka kubus (texel). Memori: ShadowLights x 6 x sisi^2 x 4 byte (4 x 512 = 25 MB)"),
    cfg::Float("ShadowRange", &g_PL.shadowRange, 30.0f, 2.0f, 100.0f, 1.0f, cfg::LIVE, "Jangkauan bayangan lampu (m)",
               "jangkauan peta bayangan lampu"),
    cfg::Float("SizeFromCorona", &g_PL.sizeFromCorona, 0.12f, 0.0f, 2.0f, 0.01f, cfg::LIVE, "Ukuran sumber 2dfx",
               "jari-jari bola lampu 2dfx = ukuran corona game x nilai ini (m, maks 1.5)"),
    cfg::Bool("Headlights", &g_PL.headlights, true, cfg::RESTART, "Lampu depan kendaraan",
              "sorot low beam fisika di posisi lampu (potongan tajam di bawah horizon, sebar samping), menggantikan genangan\n"
              "cahaya tekstur & lampu arah game. 0 = sorot pusat mobil dari game"),
    cfg::Float("HeadlightCd", &g_PL.headlightCd, 15000.0f, 100.0f, 100000.0f, 500.0f, cfg::LIVE, "Lampu depan (cd)",
               "intensitas puncak per lampu. Halogen ~15000 cd, HID/LED ~30000-40000"),
    cfg::Float("HeadlightKelvin", &g_PL.headlightKelvin, 3200.0f, 0.0f, 10000.0f, 100.0f, cfg::LIVE, "Suhu warna lampu depan (K)",
               "halogen 3200, HID 4300, LED 5500-6000. 0 = warna game (putih)"),
    cfg::Float("HeadlightRadius", &g_PL.headlightRadius, 0.08f, 0.02f, 0.5f, 0.01f, cfg::LIVE, "Lensa lampu depan (m)", "jari-jari lensa"),
    cfg::Bool("RearLights", &g_PL.rearLights, true, cfg::RESTART, "Lampu belakang & rem",
              "lampu isyarat merah berukuran di posisi lampu belakang model: lampu posisi hanya berpendar di sekitar lensa, rem\n"
              "menambah sedikit sorot mendatar ke belakang (bentuk ECE R7). Menggantikan lampu arah merah game"),
    cfg::Float("TailLightCd", &g_PL.tailLightCd, 8.0f, 0.0f, 1000.0f, 1.0f, cfg::LIVE, "Lampu posisi belakang (cd)", "per sisi, ECE R7: 4-17 cd"),
    cfg::Float("BrakeLightCd", &g_PL.brakeLightCd, 120.0f, 1.0f, 2000.0f, 5.0f, cfg::LIVE, "Lampu rem (cd)", "per sisi, ECE R7: 60-185 cd"),
    cfg::Float("RearLightRadius", &g_PL.rearLightRadius, 0.05f, 0.01f, 0.5f, 0.01f, cfg::LIVE, "Lensa lampu belakang (m)",
               "jari-jari lensa lampu belakang & lampu mundur"),
    cfg::Bool("ReverseLights", &g_PL.reverseLights, true, cfg::RESTART, "Lampu mundur",
              "putih ke belakang saat mobil mundur (game tidak punya; titik cahayanya ditambahkan)"),
    cfg::Float("ReverseLightCd", &g_PL.reverseLightCd, 200.0f, 1.0f, 2000.0f, 10.0f, cfg::LIVE, "Lampu mundur (cd)", "per lampu, ECE R23: 80-300 cd"),
    cfg::Float("ReverseLightKelvin", &g_PL.reverseLightKelvin, 2800.0f, 1000.0f, 10000.0f, 100.0f, cfg::LIVE, "Suhu warna lampu mundur (K)",
               "bohlam 2800, LED 6000"),
    cfg::Bool("Searchlights", &g_PL.searchlights, true, cfg::RESTART, "Lampu sorot besar",
              "helikopter polisi & lampu sorot skrip (menara penjara, Area 69, misi) = sorot kerucut fisika dari lampu ke titik\n"
              "sasaran game, menggantikan genangan cahaya tekstur di tanah (berkas di udara & titik cahaya game tetap)"),
    cfg::Float("HeliSearchlightLumen", &g_PL.heliLumen, 40000.0f, 0.0f, 1000000.0f, 1000.0f, cfg::LIVE, "Sorot heli (lm)",
               "fluks dalam berkas; xenon 1600 W (Nightsun) ~40000 lm"),
    cfg::Float("ScriptSearchlightLumen", &g_PL.scriptLumen, 20000.0f, 0.0f, 1000000.0f, 1000.0f, cfg::LIVE, "Sorot skrip (lm)",
               "fluks dalam berkas lampu sorot skrip"),
    cfg::Float("SearchlightKelvin", &g_PL.searchlightKelvin, 6000.0f, 1000.0f, 10000.0f, 100.0f, cfg::LIVE, "Suhu warna sorot (K)",
               "xenon 6000, lampu busur karbon/halogen 3200-4000"),
    cfg::Float("SearchlightRadius", &g_PL.searchlightRadius, 0.15f, 0.02f, 1.0f, 0.01f, cfg::LIVE, "Lensa sorot heli (m)", "jari-jari lensa"),
    cfg::Float("TrainHeadlightCd", &g_PL.trainCd, 200000.0f, 0.0f, 2000000.0f, 10000.0f, cfg::LIVE, "Lampu depan kereta (cd)",
               "per lampu (bukan trem), FRA 229.125: >= 200000 cd"),
    cfg::Float("TrainHeadlightAngle", &g_PL.trainAngle, 7.5f, 2.0f, 45.0f, 0.5f, cfg::LIVE, "Berkas lampu kereta (derajat)",
               "sudut luar berkas; FRA: masih 3000 cd di 7,5 derajat"),
    cfg::Bool("TrafficLights", &g_PL.trafficLights, true, cfg::RESTART, "Lampu lalu lintas",
              "sorot mendatar dari tiap kepala lampu yang menyala ke arah pengemudi (kerucut 8/20 derajat), menggantikan lampu\n"
              "titik 14 m & genangan tekstur game"),
    cfg::Float("TrafficLightCd", &g_PL.trafficCd, 400.0f, 1.0f, 5000.0f, 10.0f, cfg::LIVE, "Lampu lalu lintas (cd)",
               "per kepala lampu, EN 12368 / ITE: 200-900 cd"),
    cfg::Float("ShadowContrast", &g_PL.shadowContrast, 0.02f, 0.0f, 1.0f, 0.005f, cfg::LIVE, "Bayangan lampu hanya kalau terlihat",
               "peta kubus hanya untuk lampu yang cahayanya di 2 m minimal sebesar ini x cahaya teduh langit dan di atas satu\n"
               "langkah tampilan dengan eksposur saat ini (siang: lampu rem tanpa peta kubus). 0 = semua lampu terpilih"),
    cfg::Bool("ShadowReuse", &g_PL.shadowReuse, true, cfg::LIVE, "Pakai ulang peta kubus",
              "selama lampu & semua penghalang di jangkauannya diam (posisi, model, matriks sama, tanpa ped), muka yang sudah\n"
              "digambar tidak digambar ulang (paling lama 2 detik). Ada yang bergerak -> digambar ulang frame itu juga"),
};
const cfg::Section kSection = { "PointLights", "Lampu titik & sorot fisika dari lampu game (POINTLIGHTS.md).", kKeys, IRIS_COUNTOF(kKeys) };

static const cfg::Key kLightKeys[] =
{
    cfg::Bool("Photocell", &g_PL.photocell, true, cfg::RESTART, "Sel foto lampu game",
              "jendela bangunan & lampu 2dfx game (lampu jalan, neon) menyala menurut cahaya (WorldState, LampOnLux/LampOffLux\n"
              "di [World]), bukan jam 20:00-07:00"),
};
const cfg::Section kLightsSection = { "Lights", "Lampu game sendiri: sel foto (POINTLIGHTS.md).", kLightKeys, IRIS_COUNTOF(kLightKeys) };

namespace {

// kerucut (cos dalam, cos luar, puncak)
const float kRevSpot[3]     = { 0.98480775f, 0.5f, 1.0f };   // lampu mundur: dalam 10, luar 60 derajat (memang menerangi jalan)
// lampu belakang & rem: berkas isyarat mendatar + pendar. ECE R7: posisi >= 0.05 cd dari 4 cd di seluruh medan (1.25%)
const float kRearSpot[3]    = { 0.0f, 0.0f, 0.0125f };
const float kGameSpot[3]    = { 0.8660254f, 0.5f, 1.0f };    // sorot jenis 1 game: dalam 30, luar 60
const float kTrafficSpot[3] = { 0.99026807f, 0.93969262f, 1.0f };   // kepala lampu lalu lintas: dalam 8, luar 20
constexpr float kNear = 0.05f;
constexpr float kReuseMaxAge = 2.0f;           // detik nyata: peta dipakai ulang paling lama ini (animasi komponen)

bool s_Active, s_ShadowsOn;
bool s_HeadOn, s_RearOn, s_RevOn, s_SLOn, s_TrafficOn;   // sumber yang benar-benar terpasang (pengaturan & hook game)
volatile float s_Photocell = 0.0f;             // dibaca kode game (sel foto)

// ================================================================== thread render
struct Render
{
    unsigned  baseSerial;
    GLuint    ubo, dummy;
    unsigned  serial;
    bool      failed;
    GLuint    tex, fbo;
    int       res, cubes;
    bool      saved;
    GLint     fbo0, vp[4];
    GLboolean scissor, depthMask, polyFill;
    GLfloat   polyFactor, polyUnits;
    bool      discard;
    UBO       mirror;
};
Render   R;
unsigned s_MapsGen;                            // naik tiap peta kubus dibuat (isi lama tidak berlaku)
int      s_MapsFailed;                         // thread render -> game: peta tidak bisa dibuat

struct UboSlot  { UBO u; };
struct FaceSlot { float vp[16]; int layer; };
UboSlot  s_Ubo[8];  uint32_t s_UboIdx;
FaceSlot s_Face[kMaxShadows * 6 * 4]; uint32_t s_FaceIdx;

void BindUnit(GLuint tex)
{
    GLint act = 0; gl.glGetIntegerv(GL_ACTIVE_TEXTURE, &act);
    gl.glActiveTexture(GL_TEXTURE0 + SHADOW_UNIT);
    gl.glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY, tex);
    gl.glActiveTexture((GLenum)act);
}

void SetupDepthTex()
{
    gl.glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    gl.glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
}

int  s_Prof = -1;               // segmen [GPU] peta kubus
bool s_ProfOpen;
int  s_Abl;                     // [Debug] GpuTimer=2: 1 tanpa lampu titik, 2 tanpa membaca bayangan kubus

void UboRaw(const void* data, int off, int size)
{
    if(data != (const char*)&R.mirror + off) memcpy((char*)&R.mirror + off, data, (size_t)size);
    static UBO lay;
    if(s_Abl)
    {
        lay = R.mirror;
        if(s_Abl == 1) lay.info[0] = 0.0f;
        else for(int i = 0; i < kMaxLights; ++i) lay.col[i][3] = -1.0f;
        data = &lay; off = 0; size = (int)sizeof(UBO);
    }
    GLint prev = 0; gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prev);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, R.ubo);
    gl.glBufferSubData(GL_UNIFORM_BUFFER, off, size, data);
    gl.glBindBufferBase(GL_UNIFORM_BUFFER, UBO_BINDING, R.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prev);
}

bool EnsureMaps(unsigned serial)
{
    if(!R.ubo || R.baseSerial != serial) return false;
    if(R.serial == serial) return !R.failed && R.tex;
    R.serial = serial;
    R.failed = false;
    R.res = g_PL.shadowRes; R.cubes = g_PL.shadowLights;
    GLint maxCube = 0; gl.glGetIntegerv(0x851C /* GL_MAX_CUBE_MAP_TEXTURE_SIZE */, &maxCube);
    if(maxCube > 0) while(R.res > 64 && R.res > maxCube) R.res /= 2;
    GLint prevAct = 0, prevFbo = 0;
    gl.glGetIntegerv(GL_ACTIVE_TEXTURE, &prevAct);
    gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevFbo);
    while(gl.glGetError() != 0) {}
    gl.glActiveTexture(GL_TEXTURE0 + SHADOW_UNIT);
    gl.glGenTextures(1, &R.tex);
    gl.glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY, R.tex);
    gl.glTexStorage3D(GL_TEXTURE_CUBE_MAP_ARRAY, 1, GL_DEPTH_COMPONENT24, R.res, R.res, 6 * R.cubes);
    SetupDepthTex();
    gl.glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY, R.dummy);
    gl.glGenFramebuffers(1, &R.fbo);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, R.fbo);
    gl.glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, R.tex, 0, 0);
    GLenum none = GL_NONE;
    gl.glDrawBuffers(1, &none);
    gl.glReadBuffer(GL_NONE);
    GLenum st = gl.glCheckFramebufferStatus(GL_FRAMEBUFFER);
    GLenum err = gl.glGetError();
    gl.glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);
    gl.glActiveTexture((GLenum)prevAct);
    if(st != GL_FRAMEBUFFER_COMPLETE || err != 0)
    {
        Log("[lampu titik] GAGAL: cube map array kedalaman %d x %dx%d (status 0x%X, error 0x%X) -> lampu tanpa bayangan",
            R.cubes, R.res, R.res, st, err);
        if(R.fbo) gl.glDeleteFramebuffers(1, &R.fbo);
        if(R.tex) gl.glDeleteTextures(1, &R.tex);
        R.fbo = R.tex = 0; R.failed = true;
        __atomic_store_n(&s_MapsFailed, 1, __ATOMIC_RELEASE);
        return false;
    }
    Log("[lampu titik] peta bayangan kubus: %d lampu x 6 muka x %dx%d (cube map array, unit %d)", R.cubes, R.res, R.res, SHADOW_UNIT);
    __atomic_add_fetch(&s_MapsGen, 1u, __ATOMIC_RELEASE);
    return true;
}

void UploadPass(const pass::Context& c, void* user)
{
    if(!R.ubo || R.baseSerial != c.contextSerial || !user) return;
    UboRaw(&((UboSlot*)user)->u, 0, (int)sizeof(UBO));
}

void FaceBegin(const pass::Context& c, void* user)
{
    FaceSlot* f = (FaceSlot*)user;
    if(!f || !EnsureMaps(c.contextSerial) || f->layer < 0 || f->layer >= 6 * R.cubes)
    {
        static const float kZero[16] = {};
        R.discard = caster::Begin(kZero);                       // caster frame ini tetap dikirim game: dibuang
        return;
    }
    if(!R.saved)
    {
        gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &R.fbo0);
        gl.glGetIntegerv(GL_VIEWPORT, R.vp);
        R.scissor = gl.glIsEnabled(GL_SCISSOR_TEST);
        R.polyFill = gl.glIsEnabled(GL_POLYGON_OFFSET_FILL);
        gl.glGetBooleanv(GL_DEPTH_WRITEMASK, &R.depthMask);
        gl.glGetFloatv(GL_POLYGON_OFFSET_FACTOR, &R.polyFactor);
        gl.glGetFloatv(GL_POLYGON_OFFSET_UNITS, &R.polyUnits);
        BindUnit(R.dummy);                                      // tidak membaca peta yang sedang ditulis
        R.saved = true;
    }
    s_ProfOpen = gpuprof::Begin(s_Prof);                // [GPU] sampai FaceEnd
    gl.glBindFramebuffer(GL_FRAMEBUFFER, R.fbo);
    gl.glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, R.tex, 0, f->layer);
    gl.glViewport(0, 0, R.res, R.res);
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glDepthMask(GL_TRUE);
    gl.glClearDepthf(1.0f);
    gl.glClear(GL_DEPTH_BUFFER_BIT);
    gl.glEnable(GL_POLYGON_OFFSET_FILL);
    gl.glPolygonOffset(1.5f, 2.0f);
    caster::Begin(f->vp);
}

void FaceEnd(const pass::Context&, void*)
{
    if(s_ProfOpen) { gpuprof::End(); s_ProfOpen = false; }
    R.discard = false; caster::End();
}

// [Debug] GpuTimer=2 (thread render, satu frame). false kalau fitur tidak dipakai saat ini
bool AblateMode(int mode, bool on)
{
    if(on)
    {
        const int n = (int)(R.mirror.info[0] + 0.5f);
        if(!R.ubo || n <= 0) return false;
        if(mode == 2)
        {
            bool cube = false;
            for(int i = 0; i < n && i < kMaxLights; ++i) cube |= R.mirror.col[i][3] >= 0.0f;
            if(!cube) return false;
        }
    }
    const int want = on ? mode : 0;
    if(s_Abl == want) return true;
    s_Abl = want;
    if(R.ubo) UboRaw(&R.mirror, 0, (int)sizeof(UBO));
    return true;
}
bool AblateLights(bool on) { return AblateMode(1, on); }
bool AblateCubes(bool on)  { return AblateMode(2, on); }

void ShadowsDone(const pass::Context& c, void*)
{
    if(!R.saved || R.serial != c.contextSerial) return;
    gl.glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)R.fbo0);
    gl.glViewport(R.vp[0], R.vp[1], R.vp[2], R.vp[3]);
    if(R.scissor) gl.glEnable(GL_SCISSOR_TEST); else gl.glDisable(GL_SCISSOR_TEST);
    gl.glDepthMask(R.depthMask);
    if(R.polyFill) gl.glEnable(GL_POLYGON_OFFSET_FILL); else gl.glDisable(GL_POLYGON_OFFSET_FILL);
    gl.glPolygonOffset(R.polyFactor, R.polyUnits);
    BindUnit(R.tex ? R.tex : R.dummy);
    R.saved = false;
}

// ================================================================== thread game: sumber
int ClassOf(int src, const void* owner)
{
    namespace S = game::lights;
    switch(src)
    {
    case S::SRC_ENTITY_2DFX:      return LAMP;
    case S::SRC_ENTITY_PRERENDER: return PROJECTILE;
    case S::SRC_FIRE:             return FIRE;
    case S::SRC_EXPLOSION:        return EXPLOSION;
    case S::SRC_WEAPON:
    case S::SRC_PLANE_GUN:        return MUZZLE;
    case S::SRC_VEHICLE_LIGHTS:
    case S::SRC_AUTOMOBILE:
    case S::SRC_BIKE:             return VEHICLE;
    case S::SRC_TRAFFIC:          return TRAFFIC;
    case S::SRC_SCRIPT:           return SCRIPT;
    default:                      return owner ? LAMP : OTHER;   // mod lain membelokkan ProcessLightsForEntity: pemilik 2dfx
    }
}

struct Shape { int shape; float size; float axis[3]; };
// slot daftar game -> keterangan dari panggilan AddLight (posisi sama = isi slot belum diganti)
struct Tag { float pos[3]; int cls; const void* owner; Shape sh; uint8_t vehRep; float rgb[3]; };   // vehRep: 1 depan, 2 rem, 3 lalu lintas
Tag s_Tag[32];
// lampu yang ditolak AddLight game tapi masih dalam MaxLightDistance (frame ini)
struct Extra { float pos[3], dir[3], range, rgb[3]; uint8_t type; int cls; const void* owner; const void* casting; Shape sh; };
Extra    s_Extra[256]; int s_NExtra; uint32_t s_ExtraFrame = 0xFFFFFFFFu;
// lampu kendaraan & kepala lampu lalu lintas frame ini
enum { VL_HEAD = 0, VL_TRAIN = 1, VL_REAR = 2, VL_REVERSE = 3, VL_TRAFFIC = 4 };
struct Lamp { float pos[3], dir[3], up[3]; const void* veh; int kind; float cd, kelvin, radius, rgb[3]; };
Lamp     s_Lamp[96]; int s_NLamp; uint32_t s_LampFrame = 0xFFFFFFFFu;
float    s_CamPos[3];                     // kamera adegan terakhir (batas jarak lampu yang ditolak)
uint64_t s_ClassCount[CLASS_COUNT], s_ExtraStored, s_ExtraFar, s_SumExtraUsed, s_SizedN, s_GameSpots;
uint64_t s_HeadLamps, s_TrainLamps, s_RearLamps, s_BrakeLamps, s_RevLamps, s_TrafficHeads, s_LampFrames;

Lamp* AddLamp(const void* veh, const float P[3], int kind)
{
    uint32_t fc = game::FrameCounter();
    if(fc != s_LampFrame) { s_LampFrame = fc; s_NLamp = 0; ++s_LampFrames; }
    for(int i = 0; i < s_NLamp; ++i)
        if(s_Lamp[i].veh == veh && s_Lamp[i].kind == kind &&
           fabsf(s_Lamp[i].pos[0] - P[0]) + fabsf(s_Lamp[i].pos[1] - P[1]) + fabsf(s_Lamp[i].pos[2] - P[2]) < 0.05f) return nullptr;
    if(s_NLamp >= (int)IRIS_COUNTOF(s_Lamp)) return nullptr;
    Lamp& l = s_Lamp[s_NLamp++];
    memset(&l, 0, sizeof(l));
    memcpy(l.pos, P, 12); l.veh = veh; l.kind = kind;
    return &l;
}

bool OnVehicleLamp(const game::vehicle::Lamp& v)
{
    namespace V = game::vehicle;
    bool want = (v.kind == V::HEAD || v.kind == V::TRAIN) ? s_HeadOn : v.kind == V::REAR ? s_RearOn : s_RevOn;
    if(!want) return false;
    int kind = v.kind == V::HEAD ? VL_HEAD : v.kind == V::TRAIN ? VL_TRAIN : v.kind == V::REAR ? VL_REAR : VL_REVERSE;
    Lamp* l = AddLamp(v.veh, v.pos, kind);
    if(!l) return true;                                       // lampu kembar di titik sama: sudah tercatat
    memcpy(l->dir, v.dir, 12); memcpy(l->up, v.up, 12);
    l->rgb[0] = l->rgb[1] = l->rgb[2] = 1.0f;
    switch(kind)
    {
    case VL_HEAD:  l->cd = g_PL.headlightCd; l->kelvin = g_PL.headlightKelvin; l->radius = g_PL.headlightRadius; ++s_HeadLamps; break;
    case VL_TRAIN: l->cd = g_PL.trainCd; l->kelvin = g_PL.headlightKelvin; l->radius = g_PL.headlightRadius; ++s_TrainLamps; break;
    case VL_REAR:
        l->cd = (v.brake ? g_PL.brakeLightCd : g_PL.tailLightCd) / (v.twin ? 2.0f : 1.0f);
        l->radius = g_PL.rearLightRadius;
        l->rgb[0] = 1.0f; l->rgb[1] = 0.06f; l->rgb[2] = 0.02f;                     // merah lampu belakang (~620 nm)
        ++s_RearLamps; if(v.brake) ++s_BrakeLamps;
        break;
    default: l->cd = g_PL.reverseLightCd; l->kelvin = g_PL.reverseLightKelvin; l->radius = g_PL.rearLightRadius; ++s_RevLamps; break;
    }
    return true;
}

// kepala lampu lalu lintas yang menyala (status dari game, #5) -> sorot mendatar
int RecordTrafficHeads(const void* ent)
{
    int state = game::traffic::CarLight(ent);
    if(state < game::traffic::GREEN || state > game::traffic::RED) return 0;
    static const float kCol[3][3] = { { 0.1f, 1.0f, 0.55f }, { 1.0f, 0.55f, 0.0f }, { 1.0f, 0.05f, 0.0f } };   // hijau kebiruan, amber, merah
    game::traffic::Head h[16];
    int n = game::traffic::Heads(ent, state, h, 16), k = 0;
    for(int i = 0; i < n; ++i)
    {
        Lamp* l = AddLamp(ent, h[i].pos, VL_TRAFFIC);
        if(!l) continue;
        memcpy(l->dir, h[i].dir, 12);
        l->up[2] = 1.0f;
        l->cd = g_PL.trafficCd; l->radius = 0.1f;
        memcpy(l->rgb, kCol[state], 12);
        ++k; ++s_TrafficHeads;
    }
    return k;
}

void OnAddLight(const game::lights::Light& g, void*)
{
    if(!s_Active) return;
    if(g.traffic && g.type == 0 && s_TrafficOn)
    {
        // lampu lalu lintas: daftar game tetap diisi (logika game), cahayanya dari kepala lampu
        int heads = RecordTrafficHeads(g.traffic);
        if(g.slot >= 0)
        {
            Tag& t = s_Tag[g.slot];
            memset(&t, 0, sizeof(t));
            memcpy(t.pos, g.pos, 12); memcpy(t.rgb, g.rgb, 12);
            t.cls = TRAFFIC; t.owner = g.traffic; t.vehRep = heads > 0 ? 3 : 0;
        }
        return;
    }
    Shape sh; memset(&sh, 0, sizeof(sh));
    if(g.corona > 0.0f) { sh.shape = SHAPE_SPHERE; sh.size = RadiusFromCorona(g.corona, g_PL.sizeFromCorona); ++s_SizedN; }
    const int cls = ClassOf(g.source, g.owner);
    int heads = 0, rears = 0;
    if(g.vehicle) game::vehicle::Current(nullptr, &heads, &rears);
    if(g.slot >= 0)
    {
        Tag& t = s_Tag[g.slot];
        memcpy(t.pos, g.pos, 12); memcpy(t.rgb, g.rgb, 12);
        t.cls = cls; t.owner = g.owner; t.sh = sh;
        t.vehRep = 0;
        // lampu arah dari DoVehicleLights: sorot pusat mobil diganti lampu depannya, lampu rem merah diganti lampu belakangnya
        if(g.vehicle) { t.vehRep = g.vehicleFront ? (heads > 0 ? 1 : 0) : (rears > 0 ? 2 : 0); t.owner = g.vehicle; }
        return;
    }
    // ditolak game: simpan kalau sumber cahaya sungguhan dalam MaxLightDistance
    if((g.type != 0 && g.type != 1) || !(g.range > 0.0f) || !(g.rgb[0] > 0.0f || g.rgb[1] > 0.0f || g.rgb[2] > 0.0f)) return;
    if(g.vehicle && (g.vehicleFront ? heads > 0 : rears > 0)) return;     // sudah ada lampu kendaraan fisika
    float d[3] = { g.pos[0] - s_CamPos[0], g.pos[1] - s_CamPos[1], g.pos[2] - s_CamPos[2] };
    if(d[0] * d[0] + d[1] * d[1] + d[2] * d[2] >= g_PL.maxDistance * g_PL.maxDistance) { ++s_ExtraFar; return; }
    uint32_t fc = game::FrameCounter();
    if(fc != s_ExtraFrame) { s_ExtraFrame = fc; s_NExtra = 0; }
    if(s_NExtra >= (int)IRIS_COUNTOF(s_Extra)) return;
    Extra& e = s_Extra[s_NExtra++];
    memcpy(e.pos, g.pos, 12); memcpy(e.dir, g.dir, 12); memcpy(e.rgb, g.rgb, 12);
    e.range = g.range; e.type = (uint8_t)g.type; e.cls = cls;
    e.owner = g.vehicle ? g.vehicle : g.owner;
    e.casting = g.ignore;
    e.sh = sh;
    ++s_ExtraStored;
}

// sel foto: nilai siang/malam lampu game dari cahaya WorldState; sebelum WorldState ada: GetDayNightBalance game
void OnProcess(const game::events::Info&, void*)
{
    const WorldState& w = world::Get();
    float f;
    if(w.sky[3] > 0.0f) f = fminf(fmaxf(w.skyIrr[3], 0.0f), 1.0f);
    else
    {
        game::State s; game::Capture(&s);
        int m = s.clock.hours * 60 + s.clock.minutes;
        f = m < 360 ? 1.0f : m < 420 ? (420 - m) / 60.0f : m < 1200 ? 0.0f : m < 1260 ? (m - 1200) / 60.0f : 1.0f;
    }
    s_Photocell = f;
}

// ================================================================== thread game: per adegan
Params MakeParams()
{
    Params p;
    p.edgeLux = g_PL.edgeLux; p.minLux = g_PL.minLux;
    for(int i = 0; i < CLASS_COUNT; ++i) p.mult[i] = (i <= PROJECTILE) ? g_PL.mult[i] : 1.0f;
    return p;
}

bool MakeGameLight(int type, const float pos[3], const float dir[3], float range, const float rgb[3], int cls, const Shape* sh,
                   const void* casting, const void* owner, int src, const Params& P, const float cam[3], Light& out)
{
    Input in; memset(&in, 0, sizeof(in));
    memcpy(in.pos, pos, 12); in.range = range; memcpy(in.rgb, rgb, 12);
    in.cls = cls;
    if(sh) { in.shape = sh->shape; in.size = sh->size; memcpy(in.axis, sh->axis, 12); }
    if(type == 1)
    {
        // jenis 1 (seperti gtaRenderHook_SA): sorot ke arah yang diberikan game, kerucut dalam 30 / luar 60 derajat
        if(!(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2] > 1e-6f)) return false;
        in.shape = SHAPE_SPOT; in.prof = SPOT_CONE; memcpy(in.axis, dir, 12);
        memcpy(in.spot, kGameSpot, 12);
        if(!(in.size > 0.0f)) in.size = 0.1f;
    }
    in.ignore = casting ? casting : owner;
    in.src = src;
    if(!Make(in, P, cam, out)) return false;
    ++s_ClassCount[out.cls];
    if(type == 1) ++s_GameSpots;
    return true;
}

// sorot dari sumber ke sasaran; jari-jari = jari-jari berkas game di 100 m
bool SearchlightInput(const game::searchlight::Light& s, float lumen, float lens, int cls, const float cam[3], Input& in)
{
    float d[3] = { s.tgt[0] - s.src[0], s.tgt[1] - s.src[1], s.tgt[2] - s.src[2] };
    float dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if(!(dist > 0.1f) || !(lumen > 0.0f) || !(s.radius100 > 0.0f)) return false;
    memset(&in, 0, sizeof(in));
    memcpy(in.pos, s.src, 12);
    for(int c = 0; c < 3; ++c) in.axis[c] = d[c] / dist;
    in.up[2] = 1.0f;
    in.rgb[0] = in.rgb[1] = in.rgb[2] = 1.0f;
    in.shape = SHAPE_SPOT; in.prof = SPOT_CONE;
    SpotFromAngles(SPOT_CONE, atanf(s.radius100 / 100.0f) * 57.2957795f, in.spot);
    float om = 6.2831853f * (1.0f - 0.5f * (in.spot[0] + in.spot[1]));     // smoothstep simetris di cos
    in.cd = lumen / fmaxf(om, 1e-5f);
    in.kelvin = g_PL.searchlightKelvin; in.size = lens; in.cls = cls; in.ignore = s.ignore;
    in.range = fminf(dist * 1.25f + 10.0f, 400.0f);
    float tc[3] = { s.tgt[0] - cam[0], s.tgt[1] - cam[1], s.tgt[2] - cam[2] };
    float t2 = tc[0] * tc[0] + tc[1] * tc[1] + tc[2] * tc[2];
    if(t2 >= g_PL.maxDistance * g_PL.maxDistance) return false;              // sasaran terlalu jauh
    in.boost = t2 < 80.0f * 80.0f;                                            // menerangi yang dilihat pemain
    return true;
}

int32_t  s_SLId[12]; int s_NSL;
uint64_t s_SLHeli, s_SLScript;

void GatherSearchlights(Light* L, int& m, const Params& P, const float cam[3])
{
    s_NSL = 0;
    if(!s_SLOn || !game::searchlight::Any()) return;
    game::searchlight::Light sl[12];
    int n = game::searchlight::Gather(sl, 12);
    for(int i = 0; i < n && m < kMaxCand && s_NSL < 12; ++i)
    {
        Input in;
        bool ok = sl[i].heli ? SearchlightInput(sl[i], g_PL.heliLumen * fminf(sl[i].bright, 1.0f), g_PL.searchlightRadius, VEHICLE, cam, in)
                             : SearchlightInput(sl[i], g_PL.scriptLumen, fminf(fmaxf(sl[i].srcRadius, 0.05f), 1.0f), SCRIPT, cam, in);
        if(!ok) continue;
        in.src = -2 - s_NSL;
        if(Make(in, P, cam, L[m])) { s_SLId[s_NSL++] = sl[i].id; ++s_ClassCount[L[m].cls]; ++m; (sl[i].heli ? s_SLHeli : s_SLScript)++; }
    }
}

// ---- tiang lampu (#2): data game, bukan bentuk
uint8_t s_PostCls[20000];                     // 0 belum dicek, 1 bukan tiang, 2 tiang (object.dat / bIsLampPost / lampu lalu lintas)
bool IsLampPost(const void* e)
{
    int mi = game::entity::ModelIndex(e);
    if(mi < 0 || mi >= 20000) return false;
    if(!s_PostCls[mi]) s_PostCls[mi] = game::entity::IsLampPost(mi) ? 2 : 1;
    return s_PostCls[mi] == 2;
}

// pemilik lampu 2dfx yang tidak membayangi lampunya: objek (lampu/rumah lampu), tiang lampu, atau bangunan kecil
// (bola batas < 4 m, titik lampu di dalam modelnya). Bangunan lain pemilik lampu tetap caster (dinding menghalangi).
bool OwnerIgnored(const void* owner)
{
    if(game::entity::TypeOf(owner) != game::entity::BUILDING || IsLampPost(owner)) return true;
    float c[3], r = 0.0f;
    return game::entity::BoundSphere(owner, c, &r) && r < 4.0f;
}
uint64_t s_FixtureSkipped;

struct CubeSlot { bool used; int cls; float pos[3]; float far; uint8_t valid; uint32_t lastUse; uint64_t sig; float sigTime; };
CubeSlot s_Cube[kMaxShadows];
uint32_t s_CubeTick;
unsigned s_SeenGen;
bool     s_WasOn;
void*    s_Cast[2048];
float    s_CastC[2048][4];
Light    s_Last[kMaxLights]; int s_LastLayer[kMaxLights]; int s_LastN, s_LastShadowed;
uint64_t s_Frames, s_SumLights, s_SumShadowed, s_SumCasters, s_MaxLights, s_SumLamps, s_SumFaces, s_CubeReused, s_SumBehind;
uint64_t s_SumDim, s_SigReused, s_SigPartial;

void EmitOff()
{
    game::lights::SetHandled(0);
    s_LastN = 0;
    if(!s_WasOn) return;
    UboSlot& u = s_Ubo[s_UboIdx++ & 7];
    memset(&u.u, 0, sizeof(u.u));
    pass::Emit(UploadPass, &u, pass::KEEP_STATE);
    s_WasOn = false;
}

int RenderShadows(Light* L, int m, int* layer, const float camPos[3], const float fwd[3], bool haveFwd, const WorldState& w)
{
    int ns = 0, casters = 0, faces = 0;
    caster::Group grp; grp.open = false;
    ++s_CubeTick;
    unsigned gen = __atomic_load_n(&s_MapsGen, __ATOMIC_ACQUIRE);
    if(s_SeenGen != gen) { s_SeenGen = gen; for(CubeSlot& c : s_Cube) c.valid = 0; }
    int pick[kMaxShadows], npick = 0;
    // lampu yang bayangannya tidak terlihat dengan eksposur saat ini (mis. lampu rem di siang hari) tidak dapat peta
    // kubus; slotnya untuk lampu berikutnya. Lampunya tetap menerangi (tanpa bayangan).
    const float skyLux = w.surface[2] > 0.5f ? 0.0f : w.sky[0];
    for(int i = 0; i < m && npick < g_PL.shadowLights; ++i)
    {
        float d[3] = { L[i].pos[0] - camPos[0], L[i].pos[1] - camPos[1], L[i].pos[2] - camPos[2] };
        float far = fminf(L[i].cut, g_PL.shadowRange);
        if(d[0] * d[0] + d[1] * d[1] + d[2] * d[2] > (far + 60.0f) * (far + 60.0f)) continue;
        if(!ShadowVisible(L[i], skyLux, w.sky[3], g_PL.shadowContrast)) { ++s_SumDim; continue; }
        pick[npick++] = i;
    }
    // slot: lampu yang sama dengan frame lalu (posisi & kelas) tetap di slotnya; lainnya slot paling lama tidak dipakai
    int slotOf[kMaxShadows]; bool taken[kMaxShadows] = {};
    for(int k = 0; k < npick; ++k)
    {
        slotOf[k] = -1;
        const Light& l = L[pick[k]];
        for(int s2 = 0; s2 < g_PL.shadowLights; ++s2)
        {
            CubeSlot& c = s_Cube[s2];
            if(taken[s2] || !c.used || c.cls != l.cls) continue;
            if(fabsf(c.pos[0] - l.pos[0]) + fabsf(c.pos[1] - l.pos[1]) + fabsf(c.pos[2] - l.pos[2]) > 0.01f) continue;
            slotOf[k] = s2; taken[s2] = true; break;
        }
    }
    for(int k = 0; k < npick; ++k)
    {
        if(slotOf[k] >= 0) continue;
        int best = -1;
        for(int s2 = 0; s2 < g_PL.shadowLights; ++s2)
            if(!taken[s2] && (best < 0 || s_Cube[s2].lastUse < s_Cube[best].lastUse)) best = s2;
        if(best < 0) break;
        slotOf[k] = best; taken[best] = true;
        CubeSlot& c = s_Cube[best];
        c.used = true; c.valid = 0; c.cls = L[pick[k]].cls; memcpy(c.pos, L[pick[k]].pos, sizeof(c.pos)); c.sig = 0;
    }
    for(int k = 0; k < npick; ++k)
    {
        int i = pick[k], slot = slotOf[k];
        if(slot < 0) continue;
        CubeSlot& c = s_Cube[slot];
        c.lastUse = s_CubeTick;
        float far = fminf(L[i].cut, g_PL.shadowRange);
        if(fabsf(c.far - far) > 0.005f * far) { c.valid = 0; c.sig = 0; }      // proyeksi berubah: isi lama tidak cocok
        c.far = far;
        const bool spot = L[i].shape == SHAPE_SPOT;
        const float half = spot ? SpotBoundAngle(L[i].prof, L[i].spot) : 0.0f;
        // caster dikumpulkan dulu: tanda tangannya menentukan apakah isi peta lama masih sama dengan yang akan digambar
        void* ign[1]; int nIgn = 0;
        if(L[i].ignore && (L[i].cls != LAMP || OwnerIgnored(L[i].ignore))) ign[nIgn++] = (void*)L[i].ignore;
        int nc = game::scene::CollectSphere(L[i].pos, far, ign, nIgn, s_Cast, s_CastC, 2048);
        const bool fixtureLight = L[i].cls == LAMP || L[i].cls == TRAFFIC;
        int kept = 0;
        for(int q = 0; q < nc; ++q)
        {
            const float* cs = s_CastC[q];
            if(spot && !SphereInCone(L[i].pos, L[i].axis, half, cs, cs[3])) continue;   // di luar kerucut pembatas berkas
            if(fixtureLight)
            {
                // tiang/kepala lampu yang menempel di lampu ini (model terpisah dari pemilik 2dfx): bukan penghalang
                float d[3] = { cs[0] - L[i].pos[0], cs[1] - L[i].pos[1], cs[2] - L[i].pos[2] };
                float rr = cs[3] + 1.0f;
                if(d[0] * d[0] + d[1] * d[1] + d[2] * d[2] <= rr * rr && IsLampPost(s_Cast[q])) { ++s_FixtureSkipped; continue; }
            }
            s_Cast[kept] = s_Cast[q]; memcpy(s_CastC[kept], s_CastC[q], sizeof(s_CastC[0])); ++kept;
        }
        nc = kept;
        // lampu & semua caster diam -> muka yang sudah digambar dengan keadaan itu dipakai lagi (maks kReuseMaxAge)
        uint64_t sig = 0;
        const float now = w.time[3];
        if(g_PL.shadowReuse)
        {
            uint32_t q[12]; memcpy(q, L[i].pos, 12); memcpy(q + 3, &far, 4); memcpy(q + 4, L[i].axis, 12);
            q[7] = (uint32_t)L[i].shape; q[8] = (uint32_t)L[i].prof; memcpy(q + 9, &half, 4); q[10] = (uint32_t)slot; q[11] = (uint32_t)g_PL.shadowRes;
            uint64_t seed = 1469598103934665603ull;
            for(int t = 0; t < 12; ++t) { seed ^= q[t]; seed *= 1099511628211ull; }
            sig = game::scene::CasterSignature(s_Cast, nc, seed);
        }
        float age = now - c.sigTime; if(age < 0.0f) age += 3600.0f;        // detik nyata berputar tiap 3600
        const bool same = sig != 0 && sig == c.sig && age < kReuseMaxAge;
        uint8_t want = 0;
        for(int face = 0; face < 6; ++face)
        {
            // sorot: muka kubus di luar berkas tidak pernah dibaca shader; muka di belakang kamera tidak terlihat
            if(spot && !FaceInCone(face, L[i].axis, half)) continue;
            if(haveFwd && FaceBehindCamera(L[i].pos, face, far, camPos, fwd)) continue;
            if(!same || !(c.valid & (1u << face))) want |= (uint8_t)(1u << face);
        }
        layer[i] = slot;
        ++ns;
        if(!want) { ++s_CubeReused; if(same) ++s_SigReused; continue; }
        if(same) ++s_SigPartial;
        if(!grp.open) caster::GroupBegin(grp);
        for(int face = 0; face < 6; ++face)
        {
            if(!(want & (1u << face))) continue;
            FaceSlot& f = s_Face[s_FaceIdx++ % IRIS_COUNTOF(s_Face)];
            FaceMatrix(L[i].pos, face, kNear, far, f.vp);
            f.layer = slot * 6 + face;
            pass::Emit(FaceBegin, &f, pass::KEEP_STATE);
            static void* list[2048];
            int nl = 0;
            for(int q = 0; q < nc; ++q) if(SphereInFace(L[i].pos, face, s_CastC[q], s_CastC[q][3])) list[nl++] = s_Cast[q];
            caster::Draw(list, nl);
            casters += nl;
            pass::Emit(FaceEnd, &f, pass::KEEP_STATE);
            ++faces;
        }
        if(!same) { c.valid = want; c.sig = sig; c.sigTime = now; }   // hanya muka yang baru digambar sesuai keadaan sekarang
        else c.valid |= want;
    }
    if(grp.open) { caster::GroupEnd(grp); pass::Emit(ShadowsDone, nullptr, pass::KEEP_STATE); }
    s_SumFaces += (uint64_t)faces; s_SumCasters += (uint64_t)casters;
    return ns;
}

void OnScene(const game::events::Info& info, void*)
{
    if(info.sceneDepth != 1) return;
    if(!info.sceneArg) { EmitOff(); return; }                   // pantulan lingkungan: kamera lain -> tanpa lampu titik
    const WorldState& w = world::Get();
    game::camera::View v;
    if(!(w.sky[3] > 0.0f) || !game::camera::Read(&v) || !v.valid) { EmitOff(); return; }
    const float camPos[3] = { (float)v.pos[0], (float)v.pos[1], (float)v.pos[2] };
    const float fwd[3] = { (float)v.at[0], (float)v.at[1], (float)v.at[2] };
    memcpy(s_CamPos, camPos, 12);
    const uint32_t fc = game::FrameCounter();
    const bool lamps = s_LampFrame == fc && s_NLamp > 0;
    const bool extras = s_ExtraFrame == fc && s_NExtra > 0;
    const int n = game::lights::RegisteredCount();
    if(n <= 0 && !lamps && !extras && !(s_SLOn && game::searchlight::Any())) { EmitOff(); return; }
    const Params P = MakeParams();

    static Light L[kMaxCand]; int m = 0;
    uint32_t replaced = 0;                                    // lampu game yang diganti lampu fisika (kalau terpilih)
    for(int i = 0; i < n; ++i)
    {
        game::lights::Light g;
        if(!game::lights::Registered(i, &g)) continue;
        const Tag& t = s_Tag[i];
        bool tagged = !memcmp(t.pos, g.pos, 12);
        if((g.type == 1 || t.vehRep == 3) && lamps && tagged && t.vehRep) { replaced |= 1u << i; continue; }
        if(g.type != 0 && g.type != 1) continue;                 // anti-cahaya & kabut saja: bukan sumber cahaya
        // warna sebelum pudar jarak game: lampu tidak meredup di batas jarak game
        if(MakeGameLight(g.type, g.pos, g.dir, g.range, tagged ? t.rgb : g.rgb, tagged ? t.cls : OTHER, tagged ? &t.sh : nullptr,
                         g.ignore, tagged ? t.owner : nullptr, i, P, camPos, L[m])) ++m;
    }
    int nExtra = 0;
    if(extras)
        for(int k = 0; k < s_NExtra && m < kMaxCand; ++k)
        {
            const Extra& e = s_Extra[k];
            if(MakeGameLight(e.type, e.pos, e.dir, e.range, e.rgb, e.cls, &e.sh, e.casting, e.owner, -1, P, camPos, L[m])) { ++m; ++nExtra; }
        }
    s_SumExtraUsed += (uint64_t)nExtra;
    int nLamp = 0;
    if(lamps)
    {
        const void* player = game::vehicle::PlayerVehicle();
        for(int i = 0; i < s_NLamp && m < kMaxCand; ++i)
        {
            const Lamp& h = s_Lamp[i];
            Input in; memset(&in, 0, sizeof(in));
            memcpy(in.pos, h.pos, 12); memcpy(in.rgb, h.rgb, 12);
            in.range = (h.kind == VL_HEAD || h.kind == VL_TRAIN) ? 20.0f : 2.0f;
            in.cls = h.kind == VL_TRAFFIC ? TRAFFIC : VEHICLE; in.ignore = h.veh; in.src = -1;
            in.shape = SHAPE_SPOT; in.size = h.radius; memcpy(in.axis, h.dir, 12); memcpy(in.up, h.up, 12);
            in.cd = h.cd; in.kelvin = h.kelvin;
            if(h.kind == VL_HEAD) in.prof = SPOT_LOWBEAM;
            else if(h.kind == VL_TRAIN) { in.prof = SPOT_CONE; SpotFromAngles(SPOT_CONE, g_PL.trainAngle, in.spot); }
            else if(h.kind == VL_TRAFFIC) { in.prof = SPOT_CONE; memcpy(in.spot, kTrafficSpot, 12); }
            else if(h.kind == VL_REAR) { in.prof = SPOT_SIGNAL; memcpy(in.spot, kRearSpot, 12); }
            else { in.prof = SPOT_CONE; memcpy(in.spot, kRevSpot, 12); }
            in.boost = player && h.veh == player;
            if(Make(in, P, camPos, L[m])) { ++s_ClassCount[L[m].cls]; ++m; ++nLamp; }
        }
    }
    s_SumLamps += (uint64_t)nLamp;
    GatherSearchlights(L, m, P, camPos);
    {   // batas jarak (lebih jauh = corona saja; sorot besar: jarak sasarannya) & bola jangkauan di belakang kamera
        const bool haveFwd = fwd[0] * fwd[0] + fwd[1] * fwd[1] + fwd[2] * fwd[2] > 0.25f;
        int k = 0, behind = 0;
        for(int i = 0; i < m; ++i)
        {
            float dd[3] = { L[i].pos[0] - camPos[0], L[i].pos[1] - camPos[1], L[i].pos[2] - camPos[2] };
            if(L[i].src > -2 && dd[0] * dd[0] + dd[1] * dd[1] + dd[2] * dd[2] >= g_PL.maxDistance * g_PL.maxDistance) continue;
            if(haveFwd && dd[0] * fwd[0] + dd[1] * fwd[1] + dd[2] * fwd[2] < -L[i].cut) { ++behind; continue; }
            if(k != i) L[k] = L[i];
            ++k;
        }
        m = k; s_SumBehind += (uint64_t)behind;
    }
    m = Select(L, m, g_PL.maxLights);
    {   // lampu sorot besar terpilih: genangan tekstur game-nya dilewati
        int32_t kept[12]; int nk = 0;
        for(int j = 0; j < m; ++j) { int k = -2 - L[j].src; if(L[j].src <= -2 && k < s_NSL && nk < 12) kept[nk++] = s_SLId[k]; }
        game::searchlight::KeepGroundOff(kept, nk);
    }
    // lampu game hanya dilepas dari jalur game kalau pengganti fisikanya terpilih
    for(int i = 0; i < n; ++i)
    {
        if(!(replaced & (1u << i))) continue;
        game::lights::Light g;
        game::lights::Registered(i, &g);
        bool kept = false;
        for(int j = 0; j < m && !kept; ++j)
            kept = s_Tag[i].vehRep == 3
                   ? (L[j].shape == SHAPE_SPOT && L[j].cls == TRAFFIC && L[j].ignore == s_Tag[i].owner)
                   : (L[j].shape == SHAPE_SPOT && L[j].cls == VEHICLE && L[j].ignore == s_Tag[i].owner &&
                      L[j].axis[0] * g.dir[0] + L[j].axis[1] * g.dir[1] + L[j].axis[2] * g.dir[2] > 0.5f);
        if(!kept) replaced &= ~(1u << i);
    }
    if(m <= 0) { EmitOff(); game::lights::SetHandled(replaced); return; }

    int layer[kMaxLights];
    for(int i = 0; i < m; ++i) layer[i] = -1;
    int ns = 0;
    if(s_ShadowsOn && !__atomic_load_n(&s_MapsFailed, __ATOMIC_ACQUIRE))
        ns = RenderShadows(L, m, layer, camPos, fwd, fwd[0] * fwd[0] + fwd[1] * fwd[1] + fwd[2] * fwd[2] > 0.25f, w);

    UboSlot& u = s_Ubo[s_UboIdx++ & 7];
    Pack(L, m, layer, camPos, g_PL.shadowRes, kNear, g_PL.shadowRange, u.u);
    uint32_t handled = replaced;
    for(int i = 0; i < m; ++i) if(L[i].src >= 0) handled |= 1u << L[i].src;
    game::lights::SetHandled(handled);
    pass::Emit(UploadPass, &u, pass::KEEP_STATE);
    s_WasOn = true;

    memcpy(s_Last, L, sizeof(Light) * (size_t)m); memcpy(s_LastLayer, layer, sizeof(int) * (size_t)m);
    s_LastN = m; s_LastShadowed = ns;
    ++s_Frames; s_SumLights += (uint64_t)m; s_SumShadowed += (uint64_t)ns;
    if((uint64_t)m > s_MaxLights) s_MaxLights = (uint64_t)m;
}

} // namespace

void RenderSync(bool newContext)
{
    if(!s_Active) return;
    unsigned serial = pass::ContextSerial();
    if(R.ubo && R.baseSerial == serial && !newContext) return;
    memset(&R, 0, sizeof(R));                                  // konteks baru: nama GL lama tidak berlaku
    R.baseSerial = serial;
    // UBO (jumlah lampu 0) & cube array dummy wajib ada sebelum draw pertama: semua shader kategori mendeklarasikan
    // blok CoreLights & sampler unit 11 (tanpa buffer/tekstur = hasil tak terdefinisi, Mali membuang draw)
    GLint prevUbo = 0, prevAct = 0;
    gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &prevUbo);
    gl.glGenBuffers(1, &R.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, R.ubo);
    gl.glBufferData(GL_UNIFORM_BUFFER, sizeof(UBO), &R.mirror, GL_DYNAMIC_DRAW);
    gl.glBindBufferBase(GL_UNIFORM_BUFFER, UBO_BINDING, R.ubo);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)prevUbo);
    gl.glGetIntegerv(GL_ACTIVE_TEXTURE, &prevAct);
    gl.glActiveTexture(GL_TEXTURE0 + SHADOW_UNIT);
    gl.glGenTextures(1, &R.dummy);
    gl.glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY, R.dummy);
    gl.glTexStorage3D(GL_TEXTURE_CUBE_MAP_ARRAY, 1, GL_DEPTH_COMPONENT24, 1, 1, 6);
    SetupDepthTex();
    gl.glActiveTexture((GLenum)prevAct);
    __atomic_add_fetch(&s_MapsGen, 1u, __ATOMIC_RELEASE);
    Log("[lampu titik] UBO CoreLights (binding %d) & cube array dummy (unit %d) siap untuk konteks #%u", UBO_BINDING, SHADOW_UNIT, serial);
}

bool Init()
{
    s_Active = s_ShadowsOn = false;
    if(g_PL.photocell) game::lights::InstallPhotocell(&s_Photocell);
    else Log("[lampu] sel foto nonaktif ([Lights] Photocell=0): lampu game menyala menurut jam");
    if(g_PL.photocell) frame::On(game::events::PROCESS_AFTER, OnProcess);
    if(!g_PL.enabled) { Log("[lampu titik] nonaktif ([PointLights] Enabled=0): lampu game hanya lewat lampu arah tambahan"); return false; }
    if(!game::camera::Init() || !game::scene::Init()) { Log("[lampu titik] kamera / daftar entitas game tidak ada -> nonaktif"); return false; }
    if(!game::lights::Install(OnAddLight, nullptr)) { Log("[lampu titik] hook CPointLights::AddLight gagal -> nonaktif"); return false; }
    if(!game::lights::InstallShading()) { Log("[lampu titik] GenerateLightsAffectingObject tidak di-hook -> nonaktif (lampu terhitung dua kali)"); return false; }
    game::lights::InstallEntityLights();
    game::traffic::Init();
    const bool vehOk = game::vehicle::Install(game::vehicle::Handlers{ OnVehicleLamp }, g_PL.headlights,
                                              g_PL.rearLights || g_PL.reverseLights);
    s_HeadOn = vehOk && g_PL.headlights && game::vehicle::HaveHead();
    s_RearOn = vehOk && g_PL.rearLights && game::vehicle::HaveRear();
    s_RevOn  = vehOk && g_PL.reverseLights && game::vehicle::HaveRear();
    s_SLOn = g_PL.searchlights && game::searchlight::Install();
    s_TrafficOn = g_PL.trafficLights && game::traffic::InstallDisplayHooks([] { return s_TrafficOn; });

    s_Active = true;
    pass::AddSync(RenderSync);
    s_Prof = gpuprof::Segment("bayangan lampu (kubus)", gpuprof::PASSES);
    gpuprof::AddAblation("lampu titik (semua)", AblateLights);
    gpuprof::AddAblation("bayangan kubus lampu di shader", AblateCubes);
    shader::SetBinding(shader::BLOCK_LIGHTS, UBO_BINDING);
    s_ShadowsOn = g_PL.shadows && caster::Init();
    frame::On(game::events::SCENE_BEFORE, OnScene);
    float sp[3] = { 0, 0, 0 };
    Log("[lampu titik] aktif: maks %d lampu sampai %.0f m (juga yang ditolak AddLight game), %.1f lux di jangkauan game, bayangan %s",
        g_PL.maxLights, g_PL.maxDistance, g_PL.edgeLux, s_ShadowsOn ? "ya" : (g_PL.shadows ? "tidak (pass caster tidak ada)" : "tidak ([PointLights] Shadows=0)"));
    if(s_ShadowsOn) Log("[lampu titik] bayangan kubus: %d lampu x 6 muka %dx%d, jangkauan %.0f m, pakai ulang %s", g_PL.shadowLights,
                        g_PL.shadowRes, g_PL.shadowRes, g_PL.shadowRange, g_PL.shadowReuse ? "ya" : "tidak");
    Log("[lampu titik] lampu depan %s (%.0f cd, %.0f lumen), belakang %s, mundur %s, sorot besar %s, lalu lintas %s",
        s_HeadOn ? "sorot low beam" : "jalur game", g_PL.headlightCd, g_PL.headlightCd * SpotOmega(SPOT_LOWBEAM, sp),
        s_RearOn ? "isyarat merah (pendar, sedikit sorot saat rem)" : "jalur game", s_RevOn ? "ya" : "tidak", s_SLOn ? "ya" : "jalur game",
        s_TrafficOn ? "sorot per kepala lampu" : "jalur game");
    return true;
}

void LogSummary()
{
    if(!s_Active || !s_Frames) return;
    char c[400]; int o = 0; c[0] = 0;
    for(int k = 0; k < CLASS_COUNT; ++k)
        if(s_ClassCount[k] && o < (int)sizeof(c) - 40) o += snprintf(c + o, sizeof(c) - (size_t)o, "%s%s %llu", o ? ", " : "", ClassName(k), (unsigned long long)s_ClassCount[k]);
    double f = (double)s_Frames;
    Log("[lampu titik] %llu frame dengan lampu: rata-rata %.1f lampu (maks %llu, %.1f di belakang kamera dilewati), %.2f berbayangan, "
        "%.1f muka kubus & %.0f caster/frame digambar | jenis: %s", (unsigned long long)s_Frames, s_SumLights / f,
        (unsigned long long)s_MaxLights, s_SumBehind / f, s_SumShadowed / f, s_SumFaces / f, s_SumCasters / f, o ? c : "-");
    Log("[lampu titik] %.2f lampu/frame tanpa peta kubus (bayangan tak terlihat dengan eksposur ini), %llu kali peta dipakai utuh "
        "(lampu & caster diam), %llu kali hanya muka baru, %llu tiang lampu tidak membayangi lampunya", s_SumDim / f,
        (unsigned long long)s_SigReused, (unsigned long long)s_SigPartial, (unsigned long long)s_FixtureSkipped);
    Log("[lampu titik] ditolak AddLight game: rata-rata %.1f/frame dipakai (dalam %.0f m), %llu lebih jauh | 2dfx: %llu bola dari corona, "
        "sorot jenis 1 game %llu", s_SumExtraUsed / f, g_PL.maxDistance, (unsigned long long)s_ExtraFar, (unsigned long long)s_SizedN,
        (unsigned long long)s_GameSpots);
    if(s_LampFrames)
        Log("[lampu titik] lampu kendaraan: depan %llu, kereta %llu, belakang %llu (%llu rem), mundur %llu, kepala lalu lintas %llu; "
            "rata-rata %.1f terpilih/frame | sorot besar: heli %llu, skrip %llu", (unsigned long long)s_HeadLamps,
            (unsigned long long)s_TrainLamps, (unsigned long long)s_RearLamps, (unsigned long long)s_BrakeLamps,
            (unsigned long long)s_RevLamps, (unsigned long long)s_TrafficHeads, s_SumLamps / f, (unsigned long long)s_SLHeli,
            (unsigned long long)s_SLScript);
}

void GetTestInfo(TestInfo* out)
{
    memset(out, 0, sizeof(*out));
    out->n = s_LastN; out->shadowed = s_LastShadowed;
    memcpy(out->last, s_Last, sizeof(Light) * (size_t)s_LastN);
    memcpy(out->layer, s_LastLayer, sizeof(int) * (size_t)s_LastN);
    out->handled = game::lights::Handled();
    out->ubo = R.ubo; out->cube = R.tex; out->faces = (unsigned)s_SumFaces; out->reused = (unsigned)s_CubeReused;
    out->sigReused = (unsigned)s_SigReused; out->dim = (unsigned)s_SumDim;
    out->mirror = R.mirror; out->photocell = s_Photocell;
}

void ResetForTest()
{
    memset(&R, 0, sizeof(R));
    s_Active = s_ShadowsOn = s_WasOn = false; s_MapsFailed = 0;
    s_HeadOn = s_RearOn = s_RevOn = s_SLOn = s_TrafficOn = false; s_MapsGen = 0; s_SeenGen = 0;
    memset(s_Tag, 0, sizeof(s_Tag)); s_NExtra = 0; s_ExtraFrame = 0xFFFFFFFFu; s_NLamp = 0; s_LampFrame = 0xFFFFFFFFu;
    memset(s_Cube, 0, sizeof(s_Cube)); s_CubeTick = 0; s_LastN = s_LastShadowed = 0; memset(s_PostCls, 0, sizeof(s_PostCls));
    memset(s_CamPos, 0, sizeof(s_CamPos)); memset(s_ClassCount, 0, sizeof(s_ClassCount));
    s_Frames = s_SumLights = s_SumShadowed = s_SumCasters = s_MaxLights = s_SumLamps = s_SumFaces = s_CubeReused = s_SumBehind = 0;
    s_SumDim = s_SigReused = s_SigPartial = s_FixtureSkipped = 0;
    s_ExtraStored = s_ExtraFar = s_SumExtraUsed = s_SizedN = s_GameSpots = 0;
    s_HeadLamps = s_TrainLamps = s_RearLamps = s_BrakeLamps = s_RevLamps = s_TrafficHeads = s_LampFrames = 0; s_SLHeli = s_SLScript = 0;
    s_Photocell = 0.0f;
}

} // namespace iris::light
