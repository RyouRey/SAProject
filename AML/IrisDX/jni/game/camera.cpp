// camera.cpp - lihat camera.h
#include "game/camera.h"
#include "game/sym.h"
#include "platform/log.h"
#include "platform/mem.h"
#include <math.h>
#include <string.h>

namespace iris::game::camera {

namespace {
uintptr_t s_Scene;                            // GlobalScene { RpWorld* world; RwCamera* camera; }
void*   (*s_FrameGetLTM)(void*);

const uint8_t* Cam()
{
    if(!s_Scene) return nullptr;
    const uint8_t* cam = *(const uint8_t* const*)(s_Scene + 8);
    return cam && mem::IsMapped((uintptr_t)cam, 0xB4) ? cam : nullptr;
}
} // namespace

bool Init()
{
    s_Scene = Sym("Scene");
    *(uintptr_t*)&s_FrameGetLTM = Sym("_Z13RwFrameGetLTMP7RwFrame");
    bool ok = s_Scene && s_FrameGetLTM;
    if(!ok) Log("[game] kamera: simbol Scene / RwFrameGetLTM tidak ada");
    return ok;
}

bool Read(View* c)
{
    memset(c, 0, sizeof(*c));
    const uint8_t* cam = Cam();
    if(!cam || !s_FrameGetLTM) return false;
    if(*(const int32_t*)(cam + 0x28) != 1) return false;           // rwPERSPECTIVE
    void* frame = *(void* const*)(cam + 0x08);                       // RwObject.parent = RwFrame
    if(!frame) return false;
    const float* m = (const float*)s_FrameGetLTM(frame);             // RwMatrix: right 0, up 4, at 8, pos 12
    if(!m) return false;
    const float* vw = (const float*)(cam + 0x90);
    float n = *(const float*)(cam + 0xA8), f = *(const float*)(cam + 0xAC);
    if(!(vw[0] > 1e-4f && vw[1] > 1e-4f && n > 0.0f && f > n * 1.01f)) return false;
    for(int i = 0; i < 3; ++i)
    {
        if(!isfinite(m[i]) || !isfinite(m[4 + i]) || !isfinite(m[8 + i]) || !isfinite(m[12 + i])) return false;
        c->sr[i] = -(double)m[i]; c->up[i] = m[4 + i]; c->at[i] = m[8 + i]; c->pos[i] = m[12 + i];
    }
    c->vw[0] = vw[0]; c->vw[1] = vw[1]; c->nearZ = n; c->farZ = f; c->fogZ = *(const float*)(cam + 0xB0);
    c->valid = true;
    return true;
}

bool Planes(float* nearZ, float* farZ)
{
    const uint8_t* cam = Cam();
    if(!cam) return false;
    float n = *(const float*)(cam + 0xA8), f = *(const float*)(cam + 0xAC);
    if(!(n > 0.0f && f > n * 1.01f && isfinite(n) && isfinite(f))) return false;
    *nearZ = n; *farZ = f;
    return true;
}

} // namespace iris::game::camera
