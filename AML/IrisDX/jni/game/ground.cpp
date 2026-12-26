// ground.cpp - lihat ground.h
#include "game/ground.h"
#include "game/sym.h"

namespace iris::game::ground {

namespace { float (*s_Find)(float, float, float, bool*, void**); }

bool Init()
{
    s_Find = (float (*)(float, float, float, bool*, void**))Sym("_ZN6CWorld21FindGroundZFor3DCoordEfffPbPP7CEntity");
    return s_Find != nullptr;
}
bool Below(float x, float y, float zTop, float* z)
{
    if(!s_Find) return false;
    bool hit = false;
    const float h = s_Find(x, y, zTop, &hit, nullptr);
    if(hit) *z = h;
    return hit;
}

} // namespace iris::game::ground
