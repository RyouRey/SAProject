// rendertarget.cpp - lihat rendertarget.h
#include "game/rendertarget.h"
#include "game/sym.h"
#include "platform/a64.h"
#include "platform/log.h"
#include "platform/mem.h"

namespace iris::game::rendertarget {

namespace {
uintptr_t* s_Back;          // &backTarget
uint8_t*   s_NoRT;          // &NoRenderTarget
int        s_FboOff = -1;
uintptr_t  s_BindSlot;
int        s_TestOff = -1;
bool IsBind(uintptr_t t) { return s_BindSlot && StubSlot(t) == s_BindSlot; }

} // namespace

int DecodeFramebufferOffset(const uint32_t* code, int n, uintptr_t pc, bool (*isBind)(uintptr_t))
{
    for(int i = 0; i < n; ++i)
    {
        if(!a64::IsBL(code[i]) || !isBind((uintptr_t)a64::BranchTarget(code[i], pc + (uintptr_t)i * 4))) continue;
        // argumen kedua (w1) dimuat dari objek target tepat sebelum panggilan
        for(int j = i - 1; j >= 0 && j >= i - 3; --j)
        {
            uint32_t w = code[j];
            if((w & 0xFFC00000u) == 0xB9400000u && a64::Rd(w) == 1 && a64::Rn(w) != 31)   // LDR W1, [Xn, #imm]
                return (int)(((w >> 10) & 0xFFFu) * 4);
        }
        return -1;
    }
    return -1;
}

bool Init()
{
    s_Back = (uintptr_t*)Sym("backTarget");
    s_NoRT = (uint8_t*)Sym("NoRenderTarget");
    s_BindSlot = ImportSlot("glBindFramebuffer");
    uintptr_t sel = Sym("_Z25RQ_Command_rqTargetSelectRPc");
    s_FboOff = -1;
    if(sel && !(sel & 3) && mem::IsMapped(sel, 16 * 4))      // kode ARM64 selalu sejajar 4
        s_FboOff = DecodeFramebufferOffset((const uint32_t*)mem::Untag(sel), 16, mem::Untag(sel), IsBind);
    if(s_TestOff > 0) s_FboOff = s_TestOff;
    bool ok = s_Back && s_FboOff > 0;
    Log("[game] render target dunia: backTarget %s, FBO di objek +0x%X (%s)", s_Back ? "ada" : "TIDAK ada",
        s_FboOff > 0 ? s_FboOff : 0, s_FboOff > 0 ? "dari kode rqTargetSelect" : "pola kode tidak dikenali");
    return ok;
}

uintptr_t Back()
{
    if(!s_Back || (s_NoRT && *s_NoRT)) return 0;
    return *s_Back;
}

unsigned Framebuffer(uintptr_t rt)
{
    if(!rt || s_FboOff <= 0) return 0;
    uintptr_t a = mem::Untag(rt) + (uintptr_t)s_FboOff;
    return mem::IsMapped(a, 4) ? *(const unsigned*)a : 0;
}

int FramebufferOffset() { return s_FboOff; }

void SetOffsetForTest(int off) { s_TestOff = off; }
void ResetForTest()
{
    s_Back = nullptr; s_NoRT = nullptr; s_FboOff = -1; s_BindSlot = 0; s_TestOff = -1;
}

} // namespace iris::game::rendertarget
