// lights.cpp - lihat lights.h
#include "game/lights.h"
#include "game/camera.h"
#include "game/entity.h"
#include "game/sym.h"
#include "game/traffic.h"
#include "game/vehicle.h"
#include "platform/a64.h"
#include "platform/hook.h"
#include "platform/iris.h"
#include "platform/log.h"
#include "platform/mem.h"
#include <math.h>
#include <string.h>

namespace iris::game::lights {

namespace {

struct GVec { float x, y, z; };
typedef void (*AddLightFn)(uint8_t, GVec, GVec, float, float, float, float, uint8_t, bool, void*);

struct Caller { const char* sym; int source; uintptr_t lo, hi; };
Caller s_Callers[] =
{
    { "_ZN7CEntity22ProcessLightsForEntityEv",                            SRC_ENTITY_2DFX, 0, 0 },
    { "_ZN7CEntity9PreRenderEv",                                          SRC_ENTITY_PRERENDER, 0, 0 },
    { "_ZN5CFire11ProcessFireEv",                                         SRC_FIRE, 0, 0 },
    { "_ZN10CExplosion6UpdateEv",                                         SRC_EXPLOSION, 0, 0 },
    { "_ZN7CWeapon14FireInstantHitEP7CEntityP7CVectorS3_S1_S3_S3_bb",     SRC_WEAPON, 0, 0 },
    { "_ZN7CWeapon22FireInstantHitFromCar2E7CVectorS0_P8CVehicleP7CEntity", SRC_WEAPON, 0, 0 },
    { "_Z22FireOneInstantHitRoundP7CVectorS0_i",                          SRC_WEAPON, 0, 0 },
    { "_ZN8CVehicle16DoPlaneGunFireFXEP7CWeaponR7CVectorS3_i",            SRC_PLANE_GUN, 0, 0 },
    { "_ZN8CVehicle15DoVehicleLightsER7CMatrixj",                         SRC_VEHICLE_LIGHTS, 0, 0 },
    { "_ZN11CAutomobile9PreRenderEv",                                     SRC_AUTOMOBILE, 0, 0 },
    { "_ZN5CBike9PreRenderEv",                                            SRC_BIKE, 0, 0 },
    { "_ZN14CTrafficLights18DisplayActualLightEP7CEntity",                SRC_TRAFFIC, 0, 0 },
    { "_ZN14CRunningScript25ProcessCommands1400To1499Ei",                 SRC_SCRIPT, 0, 0 },
    { "_ZN14CRunningScript25ProcessCommands2500To2599Ei",                 SRC_SCRIPT, 0, 0 },
};

AddLightFn s_Orig = nullptr;
Sink       s_Sink = nullptr;
void*      s_User = nullptr;

// ---- CPointLights
uint8_t*  s_aLights = nullptr;               // CRegisteredPointLight[32]
int32_t*  s_NumLights = nullptr;
uint32_t  s_Handled = 0;
float   (*O_GenLights)(const GVec*, float*, void*) = nullptr;

int Count() { int n = s_NumLights ? *s_NumLights : 0; return n < 0 ? 0 : n > 32 ? 32 : n; }

// ---- lampu 2dfx entitas (ProcessLightsForEntity)
struct Fx { float pos[3], dir[3]; bool flipped, lit; int8_t saved[3]; int idx; uint8_t* fx; };
Fx          s_Fx[64];
int         s_NFx = 0;
const void* s_Owner = nullptr;
void      (*O_ProcLights)(void*) = nullptr;
void      (*s_RegisterCorona)(uint64_t, void*, uint8_t, uint8_t, uint8_t, uint8_t, const GVec&, float, float, void*,
                              uint8_t, uint8_t, uint8_t, uint8_t, float, bool, float, bool, float, bool, bool) = nullptr;

void ScanFx(const void* e)
{
    s_NFx = 0;
    int mi = entity::ModelIndex(e);
    int num = mi >= 0 ? entity::Num2dEffects(mi) : 0;
    float R[9], P[3];
    if(num <= 0 || !entity::Transform(e, R, P)) return;
    game::camera::View v;
    bool cam = game::camera::Read(&v) && v.valid;
    for(int i = 0; i < num && s_NFx < 64; ++i)
    {
        uint8_t* fx = entity::Effect2d(mi, i);
        if(!fx || fx[0x0C] != 0) continue;
        Fx& f = s_Fx[s_NFx++];
        memset(&f, 0, sizeof(f));
        f.fx = fx; f.idx = i;
        float lp[3]; memcpy(lp, fx, 12);
        for(int c = 0; c < 3; ++c) f.pos[c] = R[c] * lp[0] + R[3 + c] * lp[1] + R[6 + c] * lp[2] + P[c];
        uint16_t flags; memcpy(&flags, fx + 0x24, 2);
        if(!(flags & 0x800) || !cam || !s_RegisterCorona) continue;
        float d[3] = { (float)(int8_t)fx[0x2B], (float)(int8_t)fx[0x2C], (float)(int8_t)fx[0x2D] };
        for(int c = 0; c < 3; ++c) f.dir[c] = R[c] * d[0] + R[3 + c] * d[1] + R[6 + c] * d[2];
        float l = sqrtf(f.dir[0] * f.dir[0] + f.dir[1] * f.dir[1] + f.dir[2] * f.dir[2]);
        float range; memcpy(&range, fx + 0x18, 4);
        bool col = fx[0x10] || fx[0x11] || fx[0x12];
        float tc[3] = { (float)v.pos[0] - f.pos[0], (float)v.pos[1] - f.pos[1], (float)v.pos[2] - f.pos[2] };
        if(l > 1e-3f && range != 0.0f && col && tc[0] * f.dir[0] + tc[1] * f.dir[1] + tc[2] * f.dir[2] < 0.0f)
        {
            for(int c = 0; c < 3; ++c) { f.saved[c] = (int8_t)fx[0x2B + c]; int w = -(int)f.saved[c]; fx[0x2B + c] = (uint8_t)(int8_t)(w > 127 ? 127 : w); }
            f.flipped = true;
        }
    }
}

void FinishFx(void* ent)
{
    for(int i = 0; i < s_NFx; ++i)
    {
        Fx& f = s_Fx[i];
        if(!f.flipped) continue;
        for(int c = 0; c < 3; ++c) f.fx[0x2B + c] = (uint8_t)f.saved[c];
        if(!f.lit || !s_RegisterCorona) continue;
        // corona seperti versi "mati" game (warna nol -> memudar); lampunya tetap menerangi
        uint8_t* fx = f.fx;
        uint16_t flags; memcpy(&flags, fx + 0x24, 2);
        float corona, lod; memcpy(&corona, fx + 0x1C, 4); memcpy(&lod, fx + 0x14, 4);
        GVec p = { f.pos[0], f.pos[1], f.pos[2] };
        s_RegisterCorona((uint64_t)(uintptr_t)ent + (uint32_t)f.idx, nullptr, 0, 0, 0, 255, p, corona, lod, *(void**)(fx + 0x30),
                         fx[0x28], fx[0x27], (uint8_t)(flags & 1), 0, 0.0f, (flags & 0x10) != 0, 1.5f, false, 15.0f, false, false);
    }
    s_NFx = 0;
}

// 2dfx di titik p dengan jangkauan range: satu model bisa punya beberapa 2dfx di titik sama (corona/kabut saja dengan
// jangkauan 0 + lampu titik) -> dipilih yang jangkauannya sama dengan panggilan AddLight. Hasil = ukuran corona.
float FxMatch(const float p[3], float range)
{
    int best = -1; float bd = 1e-4f; bool bestSame = false;
    for(int i = 0; i < s_NFx; ++i)
    {
        float d[3] = { s_Fx[i].pos[0] - p[0], s_Fx[i].pos[1] - p[1], s_Fx[i].pos[2] - p[2] };
        float d2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
        if(d2 >= 1e-4f) continue;
        float fr; memcpy(&fr, s_Fx[i].fx + 0x18, 4);
        bool same = fabsf(fr - range) < 1e-3f;
        if((same && !bestSame) || (same == bestSame && d2 < bd)) { bd = d2; best = i; bestSame = same; }
    }
    if(best < 0) return 0.0f;
    s_Fx[best].lit = true;
    float corona; memcpy(&corona, s_Fx[best].fx + 0x1C, 4);
    return corona > 0.0f ? corona : 0.0f;
}

void H_ProcLights(void* ent)
{
    const void* prev = s_Owner;
    s_Owner = ent;
    ScanFx(ent);
    O_ProcLights(ent);
    FinishFx(ent);
    s_Owner = prev;
}

void Fill(Light& l, uint8_t type, const GVec& pos, const GVec& dir, float range, float r, float g, float b, uint8_t fog, bool shadows,
          const void* ignore)
{
    memset(&l, 0, sizeof(l));
    l.type = type;
    l.pos[0] = pos.x; l.pos[1] = pos.y; l.pos[2] = pos.z;
    l.dir[0] = dir.x; l.dir[1] = dir.y; l.dir[2] = dir.z;
    l.range = range;
    l.rgb[0] = r; l.rgb[1] = g; l.rgb[2] = b;
    l.fogType = fog;
    l.extraShadows = shadows;
    l.ignore = ignore;
    l.slot = -1;
}

void H_AddLight(uint8_t type, GVec pos, GVec dir, float range, float r, float g, float b, uint8_t fog, bool shadows,
                void* ignore)
{
    const uintptr_t ra = mem::Untag((uintptr_t)__builtin_return_address(0));
    float corona = 0.0f;
    // hanya lampu titik sungguhan (jenis 0, jangkauan > 0); panggilan kabut/corona saja tidak punya sumber cahaya
    if(s_Owner && s_NFx > 0 && type == 0 && range > 0.0f) corona = FxMatch(&pos.x, range);
    const int before = s_NumLights ? *s_NumLights : 0;
    if(s_Orig) s_Orig(type, pos, dir, range, r, g, b, fog, shadows, ignore);
    if(!s_Sink) return;
    const int after = s_NumLights ? *s_NumLights : 0;
    Light l;
    Fill(l, type, pos, dir, range, r, g, b, fog, shadows, ignore);
    l.source = Classify(ra);
    if(after > before && before >= 0 && before < 32)
    {
        l.slot = before;
        s_Handled &= ~(1u << before);                          // slot diisi ulang: belum dihitung IrisDX
    }
    l.owner = s_Owner;
    l.corona = corona;
    float fwd[3];
    const void* veh = vehicle::Current(fwd, nullptr, nullptr);
    if(type == 1 && veh)
    {
        l.vehicle = veh;
        l.vehicleFront = dir.x * fwd[0] + dir.y * fwd[1] + dir.z * fwd[2] >= 0.0f;
    }
    l.traffic = traffic::CurrentEntity();
    s_Sink(l, s_User);
}

float H_GenLights(const GVec* p, float* total, void* ent)
{
    uint32_t h = s_Handled;
    int n = Count();
    if(!h || !p || n <= 0 || !s_aLights) return O_GenLights(p, total, ent);
    uint8_t saved[32];
    float extra = 0.0f;
    const float pp[3] = { p->x, p->y, p->z };
    for(int i = 0; i < n; ++i)
    {
        uint8_t* a = s_aLights + (size_t)i * 0x38;
        saved[i] = a[0x30];
        if(!(h & (1u << i)) || (a[0x30] != 0 && a[0x30] != 1)) continue;   // titik & sorot
        float lp[3], rgb[3], range;
        memcpy(lp, a, 12); memcpy(&range, a + 0x18, 4); memcpy(rgb, a + 0x1C, 12);
        extra += GameTotal(lp, range, rgb, pp);              // total tetap untuk logika game (siluman, dll.)
        a[0x30] = 3;                                         // PLTYPE_ONLYFOGEFFECT_ALWAYS: dilewati fungsi ini
    }
    float r = O_GenLights(p, total, ent);
    for(int i = 0; i < n; ++i) s_aLights[(size_t)i * 0x38 + 0x30] = saved[i];
    if(total) *total += extra;
    return r;
}

// ---- sel foto
float* s_DNBalance = nullptr;                  // CCustomBuildingDNPipeline::m_fDNBalanceParam
const volatile float* s_Value = nullptr;
void (*s_OrigBldUpdate)() = nullptr;

void H_BldUpdate()
{
    s_OrigBldUpdate();
    if(s_DNBalance && s_Value) *s_DNBalance = *s_Value;
}

// isi slot GOT yang dibaca pasangan ADRP (di pcAdrp) + LDR
uintptr_t GotValue(uintptr_t pcAdrp, uint32_t ldr)
{
    uintptr_t slot = (uintptr_t)a64::AdrpLdrAddress(*(const uint32_t*)pcAdrp, pcAdrp, ldr);
    return (slot && mem::IsMapped(slot, 8)) ? mem::Untag(*(const uintptr_t*)slot) : 0;
}

} // namespace

const char* SourceName(int s)
{
    static const char* const k[SRC_COUNT] =
    {
        "lain", "2dfx entitas", "prerender entitas", "api", "ledakan", "senjata", "senapan pesawat",
        "lampu kendaraan", "mobil", "motor", "lampu lalu lintas", "skrip",
    };
    return (s >= 0 && s < SRC_COUNT) ? k[s] : "?";
}

int Classify(uintptr_t ret)
{
    for(const Caller& c : s_Callers)
        if(c.lo && ret > c.lo && ret <= c.hi) return c.source;    // alamat kembali = setelah bl (bisa = akhir fungsi)
    return SRC_OTHER;
}

int KnownCallers()
{
    int n = 0;
    for(const Caller& c : s_Callers) n += c.lo != 0;
    return n;
}

bool Install(Sink sink, void* user)
{
    s_Sink = sink;
    s_User = user;
    s_aLights = (uint8_t*)game::Sym("_ZN12CPointLights7aLightsE");
    s_NumLights = (int32_t*)game::Sym("_ZN12CPointLights9NumLightsE");
    int known = 0;
    for(Caller& c : s_Callers)
    {
        c.lo = c.hi = 0;
        if(game::FuncRange(c.sym, &c.lo, &c.hi)) ++known;
        else Log("[game] lampu: rentang fungsi pemanggil tidak ada: %s", c.sym);
    }
    uintptr_t fn = game::Sym("_ZN12CPointLights8AddLightEh7CVectorS0_ffffhbP7CEntity");
    bool ok = fn && hook::Inline("lampu", "CPointLights::AddLight", fn, (void*)H_AddLight, (void**)&s_Orig);
    Log("[game] lampu: hook AddLight %s, %d dari %d fungsi pemanggil dikenali", ok ? "terpasang" : "GAGAL", known,
        IRIS_COUNTOF(s_Callers));
    return ok;
}

void* HookFnForTest() { return (void*)H_AddLight; }

int RegisteredCount() { return s_aLights ? Count() : 0; }

bool Registered(int i, Light* out)
{
    if(!s_aLights || i < 0 || i >= Count()) return false;
    const uint8_t* a = s_aLights + (size_t)i * 0x38;
    GVec p, d; float range, rgb[3];
    memcpy(&p, a, 12); memcpy(&d, a + 0x0C, 12); memcpy(&range, a + 0x18, 4); memcpy(rgb, a + 0x1C, 12);
    Fill(*out, a[0x30], p, d, range, rgb[0], rgb[1], rgb[2], a[0x31], a[0x32] != 0, *(void* const*)(a + 0x28));
    out->slot = i;
    return true;
}

bool InstallShading()
{
    uintptr_t fn = game::Sym("_ZN12CPointLights29GenerateLightsAffectingObjectEPK7CVectorPfP7CEntity");
    bool ok = s_aLights && fn && hook::Inline("lampu", "CPointLights::GenerateLightsAffectingObject", fn, (void*)H_GenLights,
                                              (void**)&O_GenLights);
    Log("[game] lampu: GenerateLightsAffectingObject %s", ok ? "terpasang (lampu IrisDX tidak dihitung dua kali)" : "GAGAL");
    return ok;
}

void SetHandled(uint32_t mask) { s_Handled = mask; }
uint32_t Handled() { return s_Handled; }

float GameTotal(const float lp[3], float range, const float rgb[3], const float p[3])
{
    float d[3] = { lp[0] - p[0], lp[1] - p[1], lp[2] - p[2] };
    if(!(range > 0.0f) || fabsf(d[0]) >= range || fabsf(d[1]) >= range || fabsf(d[2]) >= range) return 0.0f;
    float dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if(dist >= range) return 0.0f;
    float m = 1.0f - dist / range;
    return m * rgb[0] / 3.0f + m * rgb[1] / 3.0f + m * rgb[2] / 3.0f;
}

bool InstallEntityLights()
{
    uintptr_t fn = game::Sym("_ZN7CEntity22ProcessLightsForEntityEv");
    s_RegisterCorona = (decltype(s_RegisterCorona))game::Sym("_ZN8CCoronas14RegisterCoronaEyP7CEntityhhhhRK7CVectorffP9RwTexturehhhhfbfbfbb");
    bool ok = fn && hook::Inline("lampu", "CEntity::ProcessLightsForEntity", fn, (void*)H_ProcLights, (void**)&O_ProcLights);
    Log("[game] lampu 2dfx: pemilik & ukuran corona %s, lampu satu arah dari belakang %s", ok ? "terbaca" : "TIDAK (hook gagal)",
        ok && s_RegisterCorona ? "tetap menerangi" : "padam seperti game");
    return ok;
}

void TestEntityLights(void* ent, void (*body)())
{
    const void* prev = s_Owner;
    s_Owner = ent;
    ScanFx(ent);
    if(body) body();
    FinishFx(ent);
    s_Owner = prev;
}

uint32_t TestGenLights(const float p[3], float* total)
{
    // seperti hook, tanpa fungsi asli: bit lampu yang dilewati (jenis diganti 3 selama panggilan)
    uint32_t skipped = 0;
    int n = Count();
    for(int i = 0; s_aLights && i < n; ++i)
    {
        const uint8_t* a = s_aLights + (size_t)i * 0x38;
        if(!(s_Handled & (1u << i)) || (a[0x30] != 0 && a[0x30] != 1)) continue;
        float lp[3], rgb[3], range;
        memcpy(lp, a, 12); memcpy(&range, a + 0x18, 4); memcpy(rgb, a + 0x1C, 12);
        if(total) *total += GameTotal(lp, range, rgb, p);
        skipped |= 1u << i;
    }
    return skipped;
}

void ResetForTest() { s_Sink = nullptr; s_User = nullptr; s_aLights = nullptr; s_NumLights = nullptr; s_Handled = 0; s_Owner = nullptr; s_NFx = 0; }

// ProcessLightsForEntity libGTASA 2.10 (09_disasm, fn = 0x6c7904):
//   +0x30 adrp x8 / +0x34 adrp x9 / +0x38 adrp x10
//   +0x3c ldr x8, [x8, GOT menit] / +0x40 ldr x9, [x9, GOT jam] / +0x44 ldr x10, [x10, GOT detik]
//   +0x48 mov x19, x0
//   ... GetDayNightBalance inline -> s12, s1 = 1.0 di semua jalur ...
//   +0xf0 ldr x8, [x19, #0x28]                (kode setelahnya)
// diganti: mov x19, x0 ; fmov s1, #1.0 ; ldr x8, =value ; ldr s12, [x8] ; b +0xf0 ; (literal value)
Patch PatchDayNightBalance(uintptr_t fn, const uintptr_t clock[3], const volatile float* value)
{
    fn = mem::Untag(fn);
    if(!fn || (fn & 3) || !mem::IsMapped(fn + 0x30, 0xC4)) return Patch::NotFound;
    const uint32_t* w = (const uint32_t*)(fn + 0x30);
    bool ok = GotValue(fn + 0x30, w[3]) == clock[0] && GotValue(fn + 0x34, w[4]) == clock[1] &&
              GotValue(fn + 0x38, w[5]) == clock[2] && w[6] == a64::MovX(19, 0) &&
              *(const uint32_t*)(fn + 0xF0) == a64::LdrX(8, 19, 0x28);
    if(!ok) return Patch::Mismatch;

    uint32_t fmov = 0;
    a64::FmovS(1, 1.0f, &fmov);
    uintptr_t at = fn + 0x30;
    uint32_t code[8];
    int n = 0;
    code[n++] = a64::MovX(19, 0);
    code[n++] = fmov;
    int ldrAt = n++;
    code[n++] = a64::LdrS(12, 8, 0);
    code[n] = a64::B(at + (uintptr_t)n * 4, fn + 0xF0); ++n;
    if((at + (uintptr_t)n * 4) & 7) code[n++] = a64::Nop();          // literal 8-byte sejajar
    uintptr_t lit = at + (uintptr_t)n * 4;
    code[ldrAt] = a64::LdrLit64(8, (int64_t)(lit - (at + (uintptr_t)ldrAt * 4)));
    uint64_t v = (uint64_t)(uintptr_t)value;
    memcpy(&code[n], &v, 8);
    n += 2;
    // tulis langsung (isi sudah diperiksa di atas secara makna, bukan per kata)
    return mem::Write("lampu: sel foto", at, code, (size_t)n * 4) ? Patch::Ok : Patch::WriteFailed;
}

bool InstallPhotocell(const volatile float* value)
{
    s_Value = value;
    uintptr_t fn = game::Sym("_ZN7CEntity22ProcessLightsForEntityEv");
    uintptr_t clock[3] = { game::Sym("_ZN6CClock20ms_nGameClockMinutesE"), game::Sym("_ZN6CClock18ms_nGameClockHoursE"),
                           game::Sym("_ZN6CClock20ms_nGameClockSecondsE") };
    Patch p = (fn && clock[0] && clock[1] && clock[2]) ? PatchDayNightBalance(fn, clock, value) : Patch::NotFound;
    static const char* const kRes[] = { "terpasang", "fungsi/simbol tidak ada", "kode game tidak sesuai harapan", "gagal menulis" };

    s_DNBalance = (float*)game::Sym("_ZN25CCustomBuildingDNPipeline17m_fDNBalanceParamE");
    uintptr_t upd = game::Sym("_ZN23CCustomBuildingRenderer6UpdateEv");
    bool bld = s_DNBalance && upd && hook::Inline("lampu", "CCustomBuildingRenderer::Update", upd, (void*)H_BldUpdate,
                                                  (void**)&s_OrigBldUpdate);
    Log("[game] sel foto: lampu 2dfx %s, jendela bangunan %s", kRes[(int)p], bld ? "terpasang" : "GAGAL");
    return p == Patch::Ok && bld;
}

} // namespace iris::game::lights
