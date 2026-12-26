// renderer.cpp - lihat renderer.h
#include "game/renderer.h"
#include "game/sym.h"
#include "platform/log.h"

namespace iris::game::renderer {

namespace {
void   (*s_RenderOne)(void*);
void   (*s_RSSet)(int, void*);
void   (*s_RSGet)(int, void*);
void   (*s_NoCull)(char*&);
uint8_t* s_CullVar;               // cullDisabled
int      s_CullPrev;
bool     s_Done, s_Ok;
// rwRENDERSTATE: 6 ztest, 8 zwrite, 10 src blend, 11 dst blend, 12 vertex alpha, 14 fog, 20 cull mode, 30 alpha ref
const int kStates[8] = { 6, 8, 10, 11, 12, 14, 20, 30 };
} // namespace

bool Init()
{
    if(s_Done) return s_Ok;
    s_Done = true;
    Ref refs[] =
    {
        { "_ZN9CRenderer16RenderOneNonRoadEP7CEntity",  &s_RenderOne },
        { "_Z16RwRenderStateSet13RwRenderStatePv",      &s_RSSet },
        { "_Z16RwRenderStateGet13RwRenderStatePv",      &s_RSGet },
        { "_Z24RQ_Command_rqDisableCullRPc",            &s_NoCull },
        { "cullDisabled",                               &s_CullVar },
    };
    Resolve("renderer", refs, (int)(sizeof(refs) / sizeof(refs[0])));
    s_Ok = s_RenderOne && s_RSSet && s_RSGet;
    Log("[game] renderer: RenderOneNonRoad %s, culling paksa mati %s", s_Ok ? "ada" : "TIDAK ada", s_NoCull ? "ada" : "TIDAK ada");
    return s_Ok;
}

bool HaveNoCull() { return s_NoCull != nullptr; }

void RenderEntity(void* e) { if(s_RenderOne && e) s_RenderOne(e); }

void CasterStatesSave(CasterStates* saved)
{
    for(int i = 0; i < 8; ++i) { saved->v[i] = nullptr; s_RSGet(kStates[i], &saved->v[i]); }
}

void CasterStatesApply()
{
    // ztest & zwrite on, vertex alpha on (alpha test daun/pagar), fog on, cull 1 = tanpa culling (+ ForceNoCull di
    // thread render), alpha ref 140
    s_RSSet(6, (void*)1); s_RSSet(8, (void*)1); s_RSSet(12, (void*)1); s_RSSet(14, (void*)1); s_RSSet(20, (void*)1);
    s_RSSet(30, (void*)140);
}

void BlendStatesApply()
{
    s_RSSet(6, (void*)1); s_RSSet(8, (void*)0); s_RSSet(10, (void*)5); s_RSSet(11, (void*)6); s_RSSet(12, (void*)1);
    s_RSSet(14, (void*)1); s_RSSet(20, (void*)1);
}

void CasterStatesRestore(const CasterStates& saved)
{
    for(int i = 0; i < 8; ++i) s_RSSet(kStates[i], saved.v[i]);
}

void ForceNoCull(bool on)
{
    if(!s_NoCull) return;
    int v;
    if(on) { s_CullPrev = s_CullVar ? (*s_CullVar ? 1 : 0) : 0; v = 1; }
    else v = s_CullPrev;
    char* q = (char*)&v;
    s_NoCull(q);
}

void ResetForTest() { s_RenderOne = nullptr; s_RSSet = nullptr; s_RSGet = nullptr; s_NoCull = nullptr; s_CullVar = nullptr; s_CullPrev = 0; s_Done = s_Ok = false; }

} // namespace iris::game::renderer
