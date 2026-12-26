// reflmap.cpp - lihat reflmap.h
#include "game/reflmap.h"
#include "game/renderer.h"
#include "game/sym.h"
#include "platform/hook.h"
#include "platform/log.h"

namespace iris::game::reflmap {

namespace {
bool s_Skip, s_Defer, s_Pending, s_HaveWakes;
void (*O_Reflections)();
void (*O_Wakes)();
void H_Reflections() { if(!s_Skip) O_Reflections(); }
void H_Wakes()
{
    if(s_Defer) { s_Pending = true; return; }
    O_Wakes();
}
} // namespace

bool Install()
{
    uintptr_t r = Sym("_ZN8CMirrors17RenderReflectionsEv"), w = Sym("_ZN11CWaterLevel15RenderBoatWakesEv");
    const bool a = r && hook::Inline("dunia", "CMirrors::RenderReflections", r, (void*)H_Reflections, (void**)&O_Reflections);
    s_HaveWakes = w && renderer::Init() && hook::Inline("dunia", "CWaterLevel::RenderBoatWakes", w, (void*)H_Wakes, (void**)&O_Wakes);
    if(!a) Log("[game] peta pantulan mobil bawaan game tetap digambar (fungsinya tidak ditemukan)");
    if(!s_HaveWakes) Log("[game] jejak perahu tetap digambar sebelum air (fungsinya tidak ditemukan)");
    return a && s_HaveWakes;
}

void SkipReflections(bool on) { s_Skip = on; }
void DeferWakes(bool on)      { s_Defer = on && s_HaveWakes; if(on) s_Pending = false; }

void FlushWakes()
{
    s_Defer = false;
    if(!s_Pending) return;
    s_Pending = false;
    renderer::CasterStates st;
    renderer::CasterStatesSave(&st);
    renderer::BlendStatesApply();
    O_Wakes();
    renderer::CasterStatesRestore(st);
}

void ResetForTest() { s_Skip = s_Defer = s_Pending = s_HaveWakes = false; O_Reflections = nullptr; O_Wakes = nullptr; }

} // namespace iris::game::reflmap
