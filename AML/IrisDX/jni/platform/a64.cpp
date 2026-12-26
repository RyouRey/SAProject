// a64.cpp - bagian a64.h yang tidak inline
#include "platform/a64.h"
#include <math.h>

namespace iris::a64 {

bool FmovS(int sd, float v, uint32_t* out)
{
    // imm8 = a:b:c:d:e:f:g:h -> sign a, eksponen (NOT b, c, d) - 3 di -3..4, mantisa 1.efgh
    for(uint32_t imm8 = 0; imm8 < 256; ++imm8)
    {
        int sign = (imm8 >> 7) & 1;
        int b = (imm8 >> 6) & 1;
        int cd = (imm8 >> 4) & 3;
        int exp = ((b ? 0 : 4) | cd) - 3;           // b=0 -> 1..4, b=1 -> -3..0
        float mant = 1.0f + (float)(imm8 & 15) / 16.0f;
        float val = ldexpf(mant, exp) * (sign ? -1.0f : 1.0f);
        if(val == v)
        {
            *out = 0x1E201000u | (imm8 << 13) | (uint32_t)sd;
            return true;
        }
    }
    return false;
}

uint64_t AdrpLdrAddress(uint32_t adrp, uint64_t adrpPc, uint32_t ldr)
{
    if(!IsAdrp(adrp) || !IsLdrUImm(ldr) || Rn(ldr) != Rd(adrp)) return 0;
    return AdrpTarget(adrp, adrpPc) + LdrUImmOffset(ldr);
}

} // namespace iris::a64
