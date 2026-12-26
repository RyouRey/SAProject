// entity.cpp - lihat entity.h. Offset dari DWARF libGTASA 2.10 arm64 (decomp gtasa-android-matching):
//   CEntity    : +0x08 CSimpleTransform (pos), +0x18 CMatrix* (pos +0x30, depan +0x10), +0x32 model (int16),
//                +0x5A jenis (3 bit bawah)
//   CBaseModelInfo : +0x00 vtable, +0x0C nama[21], +0x27 jumlah 2dfx, +0x2A indeks dinamis (object.dat, int16),
//                +0x2C m_flags (uint16), +0x30 CColModel*
//   CColModel  : +0x00 kotak min, +0x0C kotak maks, +0x18 pusat bola, +0x24 jari-jari
//   CObjectInfo: 88 byte per entri, +0x1D m_nCollisionSpecial
#include "game/entity.h"
#include "game/sym.h"
#include "platform/a64.h"
#include "platform/hook.h"
#include "platform/iris.h"
#include "platform/log.h"
#include "platform/mem.h"
#include <math.h>
#include <string.h>

namespace iris::game::entity {

namespace {

const int kMaxModels = 20000;               // ms_modelInfoPtrs: 160000 byte / 8
const int kObjInfoSize = 88, kObjInfoCount = 160;

void**        s_ModelPtrs = nullptr;        // CModelInfo::ms_modelInfoPtrs
uint8_t*      s_ObjInfo = nullptr;          // CObjectData::ms_aObjectInfo
uintptr_t     s_AtomicVt[5];                // vtable kelas turunan CAtomicModelInfo (+16 = isi vptr)
bool        (*s_IsLampPost)(int) = nullptr;                 // bIsLampPost(int)
bool        (*s_IsTrafficLight)(int) = nullptr;             // CTrafficLights::IsMITrafficLight(int)
void        (*s_BoundCentre)(const void*, float*) = nullptr; // CEntity::GetBoundCentre(CVector&) const
uint8_t*    (*s_Get2dEffect)(const void*, int) = nullptr;     // CBaseModelInfo::Get2dEffect(int)
void*       (*s_ColModel)(const void*) = nullptr;           // CEntity::GetColModel()
uintptr_t     s_GetLightCol = 0;            // CPhysical::GetLightingFromCol(bool) const
int           s_LightOff = -1;

template<typename T> bool Rd(const void* base, uint32_t off, T* out)
{
    if(!base) return false;
    uintptr_t a = (uintptr_t)base + off;
    if(!mem::IsMapped(a, sizeof(T))) return false;
    memcpy(out, (const void*)a, sizeof(T));
    return true;
}

const uint8_t* Info(int mi)
{
    if(!s_ModelPtrs || mi < 0 || mi >= kMaxModels) return nullptr;
    return (const uint8_t*)s_ModelPtrs[mi];
}

int DecodeLightingOffset(const uint32_t* code, int n)
{
    // instruksi awal GetLightingFromCol: "ldr sN, [x0, #off]" (libGTASA 2.10: ldr s9, [x0, #0x188])
    for(int i = 0; i < n; ++i)
    {
        int size = 0; bool simd = false;
        if(a64::IsLdrUImm(code[i], &size, &simd) && simd && size == 2 && a64::Rn(code[i]) == 0)
            return (int)a64::LdrUImmOffset(code[i]);
    }
    return -1;
}

} // namespace

bool Init()
{
    uintptr_t vt[5] = { 0 };
    const Ref refs[] =
    {
        { "_ZN10CModelInfo16ms_modelInfoPtrsE",            &s_ModelPtrs },
        { "_ZN11CObjectData14ms_aObjectInfoE",             &s_ObjInfo },
        { "_ZTV16CAtomicModelInfo",                        &vt[0] },
        { "_ZTV22CDamageAtomicModelInfo",                  &vt[1] },
        { "_ZTV19CLodAtomicModelInfo",                     &vt[2] },
        { "_ZTV14CTimeModelInfo",                          &vt[3] },
        { "_ZTV17CLodTimeModelInfo",                       &vt[4] },
        { "_Z11bIsLampPosti",                              &s_IsLampPost },
        { "_ZN14CTrafficLights16IsMITrafficLightEi",       &s_IsTrafficLight },
        { "_ZNK7CEntity14GetBoundCentreER7CVector",        &s_BoundCentre },
        { "_ZN7CEntity11GetColModelEv",                    &s_ColModel },
        { "_ZNK9CPhysical18GetLightingFromColEb",          &s_GetLightCol },
        { "_ZN14CBaseModelInfo11Get2dEffectEi",            &s_Get2dEffect },
    };
    int miss = Resolve("entity", refs, IRIS_COUNTOF(refs));
    for(int i = 0; i < 5; ++i) s_AtomicVt[i] = vt[i] ? vt[i] + 16 : 0;
    s_LightOff = -1;
    if(s_GetLightCol && !(s_GetLightCol & 3) && mem::IsMapped(mem::Untag(s_GetLightCol), 32))
        s_LightOff = DecodeLightingOffset((const uint32_t*)mem::Untag(s_GetLightCol), 8);
    Log("[game] entity: %d simbol tidak ada; cahaya tabrakan %s", miss,
        s_LightOff >= 0 ? "terbaca (offset dari kode game)" : "TIDAK tersedia (pola kode GetLightingFromCol beda)");
    return s_ModelPtrs != nullptr;
}

int TypeOf(const void* e)
{
    uint8_t t;
    return Rd(e, 0x5A, &t) ? (t & 7) : -1;
}

int ModelIndex(const void* e)
{
    int16_t mi;
    return Rd(e, 0x32, &mi) ? mi : -1;
}

bool Position(const void* e, float out[3])
{
    uintptr_t m = 0;
    if(!Rd(e, 0x18, &m)) return false;
    if(m) return Rd((const void*)mem::Untag(m), 0x30, (float(*)[3])out);
    return Rd(e, 0x08, (float(*)[3])out);
}

bool ForwardXY(const void* e, float out[2])
{
    uintptr_t m = 0;
    return Rd(e, 0x18, &m) && m && Rd((const void*)mem::Untag(m), 0x10, (float(*)[2])out);
}

bool Transform(const void* e, float R[9], float P[3])
{
    uintptr_t m = 0;
    if(!Rd(e, 0x18, &m)) return false;
    if(m)
    {
        float M[16];
        if(!Rd((const void*)mem::Untag(m), 0, &M)) return false;
        for(int c = 0; c < 3; ++c) { R[c] = M[c]; R[3 + c] = M[4 + c]; R[6 + c] = M[8 + c]; P[c] = M[12 + c]; }
        return true;
    }
    float t[4];
    if(!Rd(e, 0x08, &t)) return false;
    float c = cosf(t[3]), sn = sinf(t[3]);
    R[0] = c;   R[1] = sn; R[2] = 0;
    R[3] = -sn; R[4] = c;  R[5] = 0;
    R[6] = 0;   R[7] = 0;  R[8] = 1;
    P[0] = t[0]; P[1] = t[1]; P[2] = t[2];
    return true;
}

uint8_t* Effect2d(int mi, int i)
{
    const void* p = ModelInfo(mi);
    if(!p || !s_Get2dEffect || i < 0 || i >= Num2dEffects(mi)) return nullptr;
    uint8_t* fx = s_Get2dEffect(p, i);
    return fx && mem::IsMapped((uintptr_t)fx, 0x38) ? fx : nullptr;
}

const void* ModelInfo(int mi)
{
    const uint8_t* p = Info(mi);
    return (p && mem::IsMapped((uintptr_t)p, 0x48)) ? p : nullptr;
}

bool ModelName(int mi, char out[24])
{
    const void* p = ModelInfo(mi);
    out[0] = 0;
    if(!p) return false;
    memcpy(out, (const uint8_t*)p + 0x0C, 21);
    out[21] = 0;
    return true;
}

uint16_t ModelFlags(int mi)
{
    uint16_t f = 0;
    Rd(ModelInfo(mi), 0x2C, &f);
    return f;
}

int Num2dEffects(int mi)
{
    uint8_t n = 0;
    return Rd(ModelInfo(mi), 0x27, &n) ? n : 0;
}

int AtomicSpecial(int mi)
{
    const void* p = ModelInfo(mi);
    uintptr_t vp = 0;
    if(!p || !Rd(p, 0, &vp)) return -1;
    bool atomic = false;
    for(uintptr_t v : s_AtomicVt) atomic |= v && v == vp;
    if(!atomic) return -1;
    return (ModelFlags(mi) & 0x7800) >> 11;        // MI_ATOMIC_SPECIAL_MASK / SHIFT
}

bool IsAnyTree(int mi) { int s = AtomicSpecial(mi); return s == SP_TREE || s == SP_PALMTREE; }
bool IsGlass(int mi)   { int s = AtomicSpecial(mi); return s == SP_CODEGLASS || s == SP_ARTISTGLASS; }

int CollisionSpecial(int mi)
{
    int16_t dyn = -1;
    if(!s_ObjInfo || !Rd(ModelInfo(mi), 0x2A, &dyn) || dyn < 0 || dyn >= kObjInfoCount) return -1;
    uint8_t sp = 0;
    return Rd(s_ObjInfo, (uint32_t)(dyn * kObjInfoSize + 0x1D), &sp) ? sp : -1;
}

bool IsLampPost(int mi)
{
    if(mi < 0) return false;
    if(CollisionSpecial(mi) == COL_LAMPPOST) return true;
    if(s_IsLampPost && s_IsLampPost(mi)) return true;
    return s_IsTrafficLight && s_IsTrafficLight(mi);
}

bool BoundBox(int mi, float mn[3], float mx[3])
{
    uintptr_t col = 0;
    if(!Rd(ModelInfo(mi), 0x30, &col) || !col) return false;
    const void* c = (const void*)mem::Untag(col);
    return Rd(c, 0x00, (float(*)[3])mn) && Rd(c, 0x0C, (float(*)[3])mx);
}

bool BoundSphere(const void* e, float centre[3], float* radius)
{
    if(!s_BoundCentre || !s_ColModel || TypeOf(e) < 0) return false;
    void* col = s_ColModel(e);
    if(!col || !Rd((const void*)mem::Untag((uintptr_t)col), 0x24, radius)) return false;
    s_BoundCentre(e, centre);
    return true;
}

bool BoundSphereFast(const void* e, float centre[3], float* radius)
{
    if(!s_BoundCentre || !s_ColModel || !e) return false;
    const uint8_t* col = (const uint8_t*)s_ColModel(e);
    if(!col) return false;
    float r;
    memcpy(&r, (const void*)mem::Untag((uintptr_t)(col + 0x24)), 4);      // CColModel: CBox 24 byte, CSphere pusat 12 + r
    if(!(r > 0.0f && r < 3000.0f)) return false;
    float o[3] = { 0, 0, 0 };
    s_BoundCentre(e, o);
    if(!isfinite(o[0]) || !isfinite(o[1]) || !isfinite(o[2])) return false;
    centre[0] = o[0]; centre[1] = o[1]; centre[2] = o[2]; *radius = r;
    return true;
}

float LightingFromCollision(const void* e)
{
    int t = TypeOf(e);
    if(s_LightOff < 0 || (t != VEHICLE && t != PED && t != OBJECT)) return -1.0f;    // CPhysical saja
    float f;
    return Rd(e, (uint32_t)s_LightOff, &f) ? f : -1.0f;
}

namespace {

typedef bool (*SetupFn)(void*);
typedef void (*RemoveFn)(void*, bool);

LightingSink s_Sink;
const float* s_DN;
SetupFn      O_Setup[3];
RemoveFn     O_Remove[3];

template<int K> bool H_Setup(void* e)
{
    bool r = O_Setup[K](e);
    if(s_Sink.setup) s_Sink.setup(e);
    return r;
}
template<int K> void H_Remove(void* e, bool b)
{
    if(s_Sink.remove) s_Sink.remove(e);
    O_Remove[K](e, b);
}

struct Pair { const char* setup; const char* remove; const char* hs; const char* hr; void* fs; void* fr; };
const Pair kPairs[3] =
{
    { "_ZN4CPed13SetupLightingEv",     "_ZN4CPed14RemoveLightingEb",     "CPed::SetupLighting",     "CPed::RemoveLighting",
      (void*)&H_Setup<0>, (void*)&H_Remove<0> },
    { "_ZN8CVehicle13SetupLightingEv", "_ZN8CVehicle14RemoveLightingEb", "CVehicle::SetupLighting", "CVehicle::RemoveLighting",
      (void*)&H_Setup<1>, (void*)&H_Remove<1> },
    { "_ZN7CObject13SetupLightingEv",  "_ZN7CObject14RemoveLightingEb",  "CObject::SetupLighting",  "CObject::RemoveLighting",
      (void*)&H_Setup<2>, (void*)&H_Remove<2> },
};
bool s_Ok[3];

} // namespace

bool InstallLighting(const LightingSink& s)
{
    s_Sink = s;
    const Ref refs[] = { { "_ZN25CCustomBuildingDNPipeline17m_fDNBalanceParamE", &s_DN } };
    Resolve("cahaya entitas", refs, 1);
    int ok = 0;
    for(int k = 0; k < 3; ++k)
    {
        const uintptr_t a = Sym(kPairs[k].setup), b = Sym(kPairs[k].remove);
        s_Ok[k] = a && b && hook::Inline("cahaya entitas", kPairs[k].hs, a, kPairs[k].fs, (void**)&O_Setup[k]) &&
                  hook::Inline("cahaya entitas", kPairs[k].hr, b, kPairs[k].fr, (void**)&O_Remove[k]);
        ok += s_Ok[k];
    }
    Log("[game] cahaya entitas: SetupLighting ped %s, kendaraan %s, objek %s; offset cahaya tabrakan %d, keseimbangan siang/malam %s",
        s_Ok[0] ? "ya" : "TIDAK", s_Ok[1] ? "ya" : "TIDAK", s_Ok[2] ? "ya" : "TIDAK", s_LightOff, s_DN ? "ada" : "TIDAK ada");
    return ok > 0;
}

float SkyOpenness(const void* e)
{
    const float L = LightingFromCollision(e);
    const float dn = s_DN ? *s_DN : -1.0f;
    if(!(L >= 0.0f) || !(dn >= 0.0f) || dn > 0.5f) return -1.0f;
    const float v = 2.0f * L;                       // 0.5 x nibble/15 (siang dominan)
    return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

} // namespace iris::game::entity
