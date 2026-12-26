// a64.h - baca & tulis instruksi ARM64 yang dipakai IrisDX untuk memeriksa dan menambal kode libGTASA.
// Hanya instruksi yang memang dipakai; tiap encoder dicek terhadap llvm-mc di uji host (mode a64).
#pragma once
#include <stdint.h>

namespace iris::a64 {

static inline int64_t SignExtend(uint64_t v, int bits)
{
    uint64_t m = 1ull << (bits - 1);
    v &= (1ull << bits) - 1;
    return (int64_t)((v ^ m) - m);
}

static inline int Rd(uint32_t w) { return (int)(w & 31); }        // juga Rt
static inline int Rn(uint32_t w) { return (int)((w >> 5) & 31); }

// ---- ADRP Xd, halaman
static inline bool IsAdrp(uint32_t w) { return (w & 0x9F000000u) == 0x90000000u; }
static inline uint64_t AdrpTarget(uint32_t w, uint64_t pc)
{
    uint64_t imm = ((uint64_t)((w >> 5) & 0x7FFFFu) << 2) | ((w >> 29) & 3u);
    return (pc & ~0xFFFull) + (uint64_t)(SignExtend(imm, 21) * 4096);
}

// ---- ADD Xd, Xn, #imm (64-bit, shift 0 atau 12)
static inline bool IsAddImm64(uint32_t w) { return (w & 0xFF800000u) == 0x91000000u; }
static inline uint32_t AddImm(uint32_t w) { uint32_t i = (w >> 10) & 0xFFFu; return (w & (1u << 22)) ? i << 12 : i; }

// ---- LDR (immediate, unsigned offset): GPR & SIMD. size = 0..3 (1,2,4,8 byte), simd = register B/H/S/D
static inline bool IsLdrUImm(uint32_t w, int* size = nullptr, bool* simd = nullptr)
{
    if((w & 0x3B000000u) != 0x39000000u || ((w >> 22) & 3u) != 1u) return false;
    if(size) *size = (int)(w >> 30);
    if(simd) *simd = (w >> 26) & 1u;
    return true;
}
static inline uint32_t LdrUImmOffset(uint32_t w) { return ((w >> 10) & 0xFFFu) << (w >> 30); }

// ---- cabang
static inline bool IsB(uint32_t w)  { return (w & 0xFC000000u) == 0x14000000u; }
static inline bool IsBL(uint32_t w) { return (w & 0xFC000000u) == 0x94000000u; }
static inline uint64_t BranchTarget(uint32_t w, uint64_t pc) { return pc + (uint64_t)(SignExtend(w & 0x03FFFFFFu, 26) * 4); }
static inline bool InBranchRange(uint64_t pc, uint64_t target)
{
    int64_t d = (int64_t)(target - pc);
    return !(d & 3) && d >= -(1ll << 27) && d < (1ll << 27);
}
// B.cond (cond: 0 EQ, 1 NE, 2 HS, 3 LO, ..., 0xC GT, 0xD LE)
enum Cond { EQ = 0, NE = 1, HS = 2, LO = 3, MI = 4, PL = 5, VS = 6, VC = 7, HI = 8, LS = 9, GE = 10, LT = 11, GT = 12, LE = 13 };
static inline bool IsBCond(uint32_t w, int* cond = nullptr)
{
    if((w & 0xFF000010u) != 0x54000000u) return false;
    if(cond) *cond = (int)(w & 15u);
    return true;
}
static inline uint64_t BCondTarget(uint32_t w, uint64_t pc) { return pc + (uint64_t)(SignExtend((w >> 5) & 0x7FFFFu, 19) * 4); }
static inline uint32_t BCond(uint64_t pc, uint64_t target, int cond)
{
    return 0x54000000u | (((uint32_t)((int64_t)(target - pc) >> 2) & 0x7FFFFu) << 5) | ((uint32_t)cond & 15u);
}
static inline uint32_t B(uint64_t pc, uint64_t target)  { return 0x14000000u | ((uint32_t)((int64_t)(target - pc) >> 2) & 0x03FFFFFFu); }
static inline uint32_t BL(uint64_t pc, uint64_t target) { return 0x94000000u | ((uint32_t)((int64_t)(target - pc) >> 2) & 0x03FFFFFFu); }

// ---- MOVZ (32/64-bit): nilai = imm16 << (16 * hw)
static inline bool IsMovz(uint32_t w, bool* x64 = nullptr)
{
    if((w & 0x7F800000u) != 0x52800000u) return false;
    if(x64) *x64 = (w >> 31) != 0;
    return true;
}
static inline uint64_t MovzValue(uint32_t w) { return (uint64_t)((w >> 5) & 0xFFFFu) << (16 * ((w >> 21) & 3u)); }
static inline uint32_t Movz(bool x64, int rd, uint16_t imm, int hw = 0)
{
    return (x64 ? 0xD2800000u : 0x52800000u) | ((uint32_t)hw << 21) | ((uint32_t)imm << 5) | (uint32_t)rd;
}

// ---- lain-lain
static inline uint32_t Nop() { return 0xD503201Fu; }
static inline uint32_t MovX(int rd, int rm) { return 0xAA0003E0u | ((uint32_t)rm << 16) | (uint32_t)rd; }   // ORR Xd, XZR, Xm
static inline uint32_t LdrLit64(int rt, int64_t byteOffset)                                                   // LDR Xt, label
{
    return 0x58000000u | (((uint32_t)(byteOffset >> 2) & 0x7FFFFu) << 5) | (uint32_t)rt;
}
static inline uint32_t LdrS(int st, int rn, uint32_t byteOffset)                                              // LDR St, [Xn, #off]
{
    return 0xBD400000u | ((byteOffset / 4) << 10) | ((uint32_t)rn << 5) | (uint32_t)st;
}
static inline uint32_t LdrX(int rt, int rn, uint32_t byteOffset)                                              // LDR Xt, [Xn, #off]
{
    return 0xF9400000u | ((byteOffset / 8) << 10) | ((uint32_t)rn << 5) | (uint32_t)rt;
}

// FMOV Sd, #imm untuk nilai yang bisa diwakili 8 bit (±n/16 x 2^e, n 16..31, e -3..4). false kalau tidak bisa.
bool FmovS(int sd, float v, uint32_t* out);

// ADRP + LDR Xt (offset tak bertanda) berurutan atau terpisah: alamat yang dibaca LDR. 0 kalau bukan pasangan
// yang cocok (register ADRP harus sama dengan basis LDR).
uint64_t AdrpLdrAddress(uint32_t adrp, uint64_t adrpPc, uint32_t ldr);

} // namespace iris::a64
