// shaderhooks.cpp - lihat shaderhooks.h
#include "game/shaderhooks.h"
#include "game/sym.h"
#include "platform/a64.h"
#include "platform/hook.h"
#include "platform/log.h"
#include "platform/mem.h"

namespace iris::game::shaderhooks {

namespace {

Handlers s_H;
int s_ProgOff = -1;
const char** s_Post[POST_PIXEL_COUNT];
const char** s_PostV;

bool (*o_BuildSource)(uint32_t, const char**, const char**);     // selalu true (libGTASA 2.10)
bool (*o_Build)(void*, const char*, const char*);

bool H_BuildSource(uint32_t flags, const char** pxl, const char** vtx)
{
    bool r = o_BuildSource(flags, pxl, vtx);
    if(s_H.source && pxl && vtx && *pxl && *vtx) s_H.source(flags, pxl, vtx);
    return r;
}

bool H_Build(void* self, const char* pxl, const char* vtx)
{
    return s_H.build ? s_H.build(self, pxl, vtx, o_Build) : o_Build(self, pxl, vtx);
}

uintptr_t s_CreateSlot;
bool IsCreateProgram(uintptr_t t) { return s_CreateSlot && StubSlot(t) == s_CreateSlot; }

} // namespace

int DecodeProgramOffset(const uint32_t* code, int n, uintptr_t pc, bool (*isCreateProgram)(uintptr_t))
{
    int self = -1;
    for(int i = 0; i + 1 < n; ++i)
    {
        uint32_t w = code[i];
        if((w & 0xFFFFFFE0u) == 0xAA0003E0u) self = a64::Rd(w);       // mov xS, x0 (ORR xS, xzr, x0)
        if(!a64::IsBL(w)) continue;
        uintptr_t t = (uintptr_t)a64::BranchTarget(w, pc + (uintptr_t)i * 4);
        if(!isCreateProgram(t)) continue;
        uint32_t s = code[i + 1];
        // STR Wt, [Xn, #imm] (32-bit, offset tak bertanda): 0xB9000000
        if((s & 0xFFC00000u) != 0xB9000000u || a64::Rd(s) != 0 || a64::Rn(s) != self || self < 0) return -1;
        return (int)(((s >> 10) & 0xFFFu) * 4);
    }
    return -1;
}

bool Install(const Handlers& h)
{
    s_H = h;
    static const char* const kPost[POST_PIXEL_COUNT] = { "contrastPShader", "gradingPShader", "blurPShader", "shadowResolvePShader" };
    for(int i = 0; i < POST_PIXEL_COUNT; ++i) s_Post[i] = (const char**)Sym(kPost[i]);
    s_PostV = (const char**)Sym("contrastVShader");

    uintptr_t src = Sym("_ZN8RQShader11BuildSourceEjPPKcS2_");
    uintptr_t bld = Sym("_ZN9ES2Shader5BuildEPKcS1_");
    s_CreateSlot = ImportSlot("glCreateProgram");
    if(bld && !(bld & 3) && mem::IsMapped(bld, 64 * 4))      // kode ARM64 selalu sejajar 4
        s_ProgOff = DecodeProgramOffset((const uint32_t*)mem::Untag(bld), 64, mem::Untag(bld), IsCreateProgram);
    bool ok = src && bld
           && hook::Inline("shader", "RQShader::BuildSource", src, (void*)H_BuildSource, (void**)&o_BuildSource)
           && hook::Inline("shader", "ES2Shader::Build", bld, (void*)H_Build, (void**)&o_Build);
    Log("[game] shader: BuildSource/Build %s; program di ES2Shader+0x%X (%s); post: vertex %s, pixel %d/%d",
        ok ? "terpasang" : "TIDAK terpasang", s_ProgOff > 0 ? s_ProgOff : 0,
        s_ProgOff > 0 ? "dari kode Build" : "pola kode tidak dikenali", s_PostV ? "ada" : "TIDAK ada",
        (s_Post[0] != nullptr) + (s_Post[1] != nullptr) + (s_Post[2] != nullptr) + (s_Post[3] != nullptr), POST_PIXEL_COUNT);
    return ok;
}

int ProgramOffset() { return s_ProgOff; }

unsigned ProgramOf(const void* shader)
{
    if(!shader || s_ProgOff <= 0) return 0;
    uintptr_t a = mem::Untag((uintptr_t)shader) + (uintptr_t)s_ProgOff;
    return mem::IsMapped(a, 4) ? *(const unsigned*)a : 0;
}

const char** PostPixel(int i) { return i >= 0 && i < POST_PIXEL_COUNT ? s_Post[i] : nullptr; }
const char** PostVertex() { return s_PostV; }

void ResetForTest()
{
    s_H = {}; s_ProgOff = -1; s_PostV = nullptr; s_CreateSlot = 0;
    for(auto& p : s_Post) p = nullptr;
}

} // namespace iris::game::shaderhooks
