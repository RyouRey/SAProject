// rtshadow.cpp - lihat rtshadow.h
#include "game/rtshadow.h"
#include "game/sym.h"
#include "platform/hook.h"

namespace iris::game::rtshadow {

namespace {
bool s_Skip;
void (*O_DoShadow)(void*, void*);
void H_DoShadow(void* self, void* physical) { if(!s_Skip) O_DoShadow(self, physical); }
} // namespace

bool Install()
{
    uintptr_t a = Sym("_ZN22CRealTimeShadowManager17DoShadowThisFrameEP9CPhysical");
    return a && hook::Inline("bayangan", "CRealTimeShadowManager::DoShadowThisFrame", a, (void*)H_DoShadow, (void**)&O_DoShadow);
}

void Skip(bool on) { s_Skip = on; }

} // namespace iris::game::rtshadow
