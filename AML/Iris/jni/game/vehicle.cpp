// vehicle.cpp - lihat vehicle.h
#include "game/vehicle.h"
#include "game/camera.h"
#include "game/entity.h"
#include "game/sym.h"
#include "platform/hook.h"
#include "platform/log.h"
#include "platform/mem.h"
#include <math.h>
#include <string.h>

namespace iris::game::vehicle {

namespace {
struct CVec { float x, y, z; };

Handlers s_H;
bool     s_Head, s_Rear;

void (*O_DoVehLights)(void*, void*, uint32_t);
bool (*O_HeadLight)(void*, int, void*, uint8_t, uint8_t);
void (*O_ReflSingle)(void*, void*, uint8_t);
void (*O_ReflTwin)(void*, void*);
bool (*O_TailLight)(void*, int, void*, uint8_t, uint8_t, uint32_t, uint8_t);
void* (*s_FindPlayerVeh)(int, bool);
void (*s_RegisterCorona)(uint64_t, void*, uint8_t, uint8_t, uint8_t, uint8_t, const CVec&, float, float, uint8_t,
                         uint8_t, uint8_t, uint8_t, uint8_t, float, bool, float, bool, float, bool, bool);

void* s_Cur;
int   s_CurHeads, s_CurRears;
float s_CurF[3];

template<typename T> bool Rd(const void* base, uint32_t off, T* out)
{
    uintptr_t a = (uintptr_t)base + off;
    if(!base || !mem::IsMapped(a, sizeof(T))) return false;
    memcpy(out, (const void*)a, sizeof(T));
    return true;
}

// dummy model kendaraan (CVehicleModelInfo +0x90 -> struktur, dummy idx x 12 byte); false kalau kosong
bool Dummy(const void* veh, int idx, float out[3])
{
    int mi = entity::ModelIndex(veh);
    const void* info = entity::ModelInfo(mi);
    uintptr_t vs = 0;
    if(!info || !Rd(info, 0x90, &vs) || !vs || !Rd((const void*)mem::Untag(vs), (uint32_t)idx * 12, (float(*)[3])out)) return false;
    return out[0] != 0.0f || out[1] != 0.0f || out[2] != 0.0f;
}

void MatPoint(const float* M, const float lp[3], float P[3])
{
    for(int c = 0; c < 3; ++c) P[c] = M[c] * lp[0] + M[4 + c] * lp[1] + M[8 + c] * lp[2] + M[12 + c];
}

void H_DoVehLights(void* veh, void* mat, uint32_t flags)
{
    void* pv = s_Cur; int ph = s_CurHeads, pr = s_CurRears;
    float pf[3] = { s_CurF[0], s_CurF[1], s_CurF[2] };
    s_Cur = veh; s_CurHeads = s_CurRears = 0;
    if(mat) memcpy(s_CurF, (const float*)mat + 4, 12);
    O_DoVehLights(veh, mat, flags);
    s_Cur = pv; s_CurHeads = ph; s_CurRears = pr; memcpy(s_CurF, pf, 12);
}

void HeadBody(void* veh, int type, const float* M, bool right, bool off)
{
    if(!s_Head || !veh || !M || off || (type != 0 && type != 1) || !s_H.lamp) return;
    float lp[3];
    if(!Dummy(veh, type * 2, lp)) return;
    if(!right) lp[0] = -lp[0];
    Lamp l; memset(&l, 0, sizeof(l));
    MatPoint(M, lp, l.pos);
    memcpy(l.dir, M + 4, 12); memcpy(l.up, M + 8, 12);
    int vt = 0; Rd(veh, 0x738, &vt);
    l.kind = (vt == 6 && entity::ModelIndex(veh) != 449) ? TRAIN : HEAD;
    l.veh = veh;
    if(s_H.lamp(l) && veh == s_Cur) ++s_CurHeads;
}

bool H_HeadLight(void* veh, int type, void* mat, uint8_t side, uint8_t off)
{
    HeadBody(veh, type, (const float*)mat, side != 0, off != 0);
    return O_HeadLight(veh, type, mat, side, off);
}

bool ReflectionSkipped(void* veh) { return veh && veh == s_Cur && s_CurHeads > 0; }
void H_ReflSingle(void* veh, void* mat, uint8_t b) { if(!ReflectionSkipped(veh)) O_ReflSingle(veh, mat, b); }
void H_ReflTwin(void* veh, void* mat) { if(!ReflectionSkipped(veh)) O_ReflTwin(veh, mat); }

// titik cahaya lampu mundur (game tidak punya): seperti corona lampu belakang game, terlihat dari belakang
void ReverseCorona(void* veh, const float lp[3], const float P[3], const float back[3], bool right)
{
    game::camera::View v;
    if(!s_RegisterCorona || !game::camera::Read(&v) || !v.valid) return;
    float tc[3] = { (float)v.pos[0] - P[0], (float)v.pos[1] - P[1], (float)v.pos[2] - P[2] };
    float dist = sqrtf(tc[0] * tc[0] + tc[1] * tc[1] + tc[2] * tc[2]);
    float dp = dist > 1e-3f ? (tc[0] * back[0] + tc[1] * back[1] + tc[2] * back[2]) / dist : 0.0f;
    if(!(dp > 0.0f) || dist >= 150.0f) return;
    float I = dp * 0.5f + 0.2f, size = dp * 0.2f * (1.0f - dist / 150.0f) * 0.8f;
    CVec lc = { lp[0], lp[1], lp[2] };
    s_RegisterCorona((uint64_t)(uintptr_t)veh + 40u + (right ? 1u : 0u), veh, (uint8_t)(128.0f * I), (uint8_t)(122.0f * I),
                     (uint8_t)(110.0f * I), 128, lc, size, 150.0f, 1, 0, 1, 0, 0, sqrtf(dp), false, 0.5f, false, 15.0f, false, false);
}

void TailBody(void* veh, int id, const float* M, bool right, bool off, bool lightsOn)
{
    if(!s_Rear || id != 0 || !veh || !M || off || !s_H.lamp) return;
    float brakePedal = 0, gas = 0, mv[3] = { 0, 0, 0 };
    uintptr_t driver = 0; uint8_t flags = 0, gear = 0;
    Rd(veh, 0x60C, &brakePedal); Rd(veh, 0x608, &gas); Rd(veh, 0x68, &mv); Rd(veh, 0x5A0, &driver); Rd(veh, 0x568, &flags); Rd(veh, 0x628, &gear);
    const bool brake = brakePedal > 0.0f && !(flags & 0x20) && driver;
    const float* F = M + 4; const float* U = M + 8;
    const float vf = mv[0] * F[0] + mv[1] * F[1] + mv[2] * F[2];
    const bool reverse = driver && (gas < -0.05f || (gear == 0 && vf < -0.01f));
    const float back[3] = { -F[0], -F[1], -F[2] };
    float d1[3], d3[3];
    if(!Dummy(veh, 1, d1)) return;
    const bool two = Dummy(veh, 3, d3);
    if(brake || lightsOn)
        for(int k = 0; k < (two ? 2 : 1); ++k)
        {
            float lp[3]; memcpy(lp, k ? d3 : d1, 12);
            if(!right) lp[0] = -lp[0];
            Lamp l; memset(&l, 0, sizeof(l));
            l.kind = REAR; MatPoint(M, lp, l.pos); memcpy(l.dir, back, 12); memcpy(l.up, U, 12);
            l.veh = veh; l.brake = brake; l.twin = two;
            if(s_H.lamp(l) && veh == s_Cur) ++s_CurRears;
        }
    // lampu mundur: sisi dalam lampu belakang utama; motor (lampu di tengah) tidak punya
    if(reverse && fabsf(d1[0]) >= 0.15f)
    {
        float lp[3] = { d1[0] * 0.72f, d1[1], d1[2] };
        if(!right) lp[0] = -lp[0];
        Lamp l; memset(&l, 0, sizeof(l));
        l.kind = REVERSE; MatPoint(M, lp, l.pos); memcpy(l.dir, back, 12); memcpy(l.up, U, 12); l.veh = veh;
        if(s_H.lamp(l)) ReverseCorona(veh, lp, l.pos, back, right);
    }
}

bool H_TailLight(void* veh, int id, void* mat, uint8_t right, uint8_t off, uint32_t flags, uint8_t lightsOn)
{
    TailBody(veh, id, (const float*)mat, right != 0, off != 0, lightsOn != 0);
    return O_TailLight(veh, id, mat, right, off, flags, lightsOn);
}
} // namespace

bool Install(const Handlers& h, bool head, bool rear)
{
    s_H = h;
    s_Head = s_Rear = false;
    s_FindPlayerVeh = (void* (*)(int, bool))Sym("_Z17FindPlayerVehicleib");
    s_RegisterCorona = (decltype(s_RegisterCorona))Sym("_ZN8CCoronas14RegisterCoronaEyP7CEntityhhhhRK7CVectorffhhhhhfbfbfbb");
    uintptr_t dvl = Sym("_ZN8CVehicle15DoVehicleLightsER7CMatrixj");
    if(!(head || rear) || !dvl || !hook::Inline("kendaraan", "CVehicle::DoVehicleLights", dvl, (void*)H_DoVehLights, (void**)&O_DoVehLights))
    {
        if(head || rear) Log("[game] kendaraan: DoVehicleLights tidak ada / hook gagal -> lampu kendaraan jalur game");
        return false;
    }
    if(head)
    {
        uintptr_t hle = Sym("_ZN8CVehicle17DoHeadLightEffectEiR7CMatrixhh");
        uintptr_t rs  = Sym("_ZN8CVehicle27DoHeadLightReflectionSingleER7CMatrixh");
        uintptr_t rt  = Sym("_ZN8CVehicle25DoHeadLightReflectionTwinER7CMatrix");
        s_Head = hle && rs && rt && hook::Inline("kendaraan", "CVehicle::DoHeadLightEffect", hle, (void*)H_HeadLight, (void**)&O_HeadLight);
        if(s_Head)
        {
            bool a = hook::Inline("kendaraan", "CVehicle::DoHeadLightReflectionSingle", rs, (void*)H_ReflSingle, (void**)&O_ReflSingle);
            bool b = hook::Inline("kendaraan", "CVehicle::DoHeadLightReflectionTwin", rt, (void*)H_ReflTwin, (void**)&O_ReflTwin);
            Log("[game] kendaraan: lampu depan dari dummy model, genangan tekstur game %s", a && b ? "bisa dilewati" : "TETAP (hook gagal)");
        }
        else Log("[game] kendaraan: DoHeadLightEffect / refleksi tidak ada -> lampu depan jalur game");
    }
    if(rear)
    {
        uintptr_t tle = Sym("_ZN8CVehicle17DoTailLightEffectEiR7CMatrixhhjh");
        s_Rear = tle && hook::Inline("kendaraan", "CVehicle::DoTailLightEffect", tle, (void*)H_TailLight, (void**)&O_TailLight);
        Log("[game] kendaraan: lampu belakang %s, titik cahaya lampu mundur %s", s_Rear ? "dari dummy 1 & 3 + keadaan kendaraan" : "TIDAK (hook gagal)",
            s_RegisterCorona ? "ada" : "TIDAK ada");
    }
    return s_Head || s_Rear;
}

bool HaveHead() { return s_Head; }
bool HaveRear() { return s_Rear; }

const void* Current(float fwd[3], int* heads, int* rears)
{
    if(fwd) memcpy(fwd, s_CurF, 12);
    if(heads) *heads = s_CurHeads;
    if(rears) *rears = s_CurRears;
    return s_Cur;
}

const void* PlayerVehicle() { return s_FindPlayerVeh ? s_FindPlayerVeh(-1, false) : nullptr; }

void TestDoVehicleLights(void* veh, const float mat[16], void (*body)())
{
    void* pv = s_Cur; int ph = s_CurHeads, pr = s_CurRears;
    s_Cur = veh; s_CurHeads = s_CurRears = 0;
    if(mat) memcpy(s_CurF, mat + 4, 12);
    if(body) body();
    s_Cur = pv; s_CurHeads = ph; s_CurRears = pr;
}
void TestHeadLight(void* veh, int type, const float mat[16], bool right, bool off) { HeadBody(veh, type, mat, right, off); }
void TestTailLight(void* veh, int id, const float mat[16], bool right, bool off, bool lightsOn) { TailBody(veh, id, mat, right, off, lightsOn); }
bool TestReflectionSkipped(void* veh) { return ReflectionSkipped(veh); }
void ResetForTest() { memset(&s_H, 0, sizeof(s_H)); s_Head = s_Rear = false; s_Cur = nullptr; s_CurHeads = s_CurRears = 0; }

} // namespace iris::game::vehicle
