// CheatMenu - pemanggil opcode skrip (lihat scm.h).
// CRunningScript arm64 (DWARF libGTASA 2.10, ukuran 0x130): BaseAddressOfThisScript 0x18, PCPointer 0x20,
// Locals 0x6C (int[40]), CmpFlag 0x115, IsThisAMissionScript 0x116, AndOrState 0x120 (int16),
// NotForLatestExpression 0x122.
#include "scm.h"
#include <stdarg.h>
#include <string.h>

enum {
    RS_SIZE = 0x130, RS_BASE = 0x18, RS_PC = 0x20, RS_LOCALS = 0x6C, RS_CMP = 0x115, RS_MISSION = 0x116,
    RS_ANDOR = 0x120, RS_NOT = 0x122,
    ARG_VALUE = 1, ARG_LOCAL = 3, ARG_FLOAT = 6, ARG_LONG_LABEL = 0x0E,
};

static void (*p_Init)(void*) = nullptr;
static int8_t (*p_ProcessOne)(void*) = nullptr;
alignas(16) static uint8_t s_script[RS_SIZE + 64];
alignas(16) static uint8_t s_code[512];
static bool s_inited = false;

bool Scm_Resolve(void* (*sym)(const char*))
{
    p_Init = (void (*)(void*))sym("_ZN14CRunningScript4InitEv");
    p_ProcessOne = (int8_t (*)(void*))sym("_ZN14CRunningScript17ProcessOneCommandEv");
    return Scm_Ready();
}

bool Scm_Ready() { return p_Init && p_ProcessOne; }

static void Put16(int& n, uint16_t v) { s_code[n++] = (uint8_t)v; s_code[n++] = (uint8_t)(v >> 8); }
static void Put32(int& n, uint32_t v) { for (int k = 0; k < 4; k++) s_code[n++] = (uint8_t)(v >> (8 * k)); }

bool Scm(uint16_t op, const char* fmt, ...)
{
    if (!Scm_Ready()) return false;
    if (!s_inited) {
        memset(s_script, 0, sizeof(s_script));
        p_Init(s_script);
        memcpy(s_script + 0x10, "cmenu", 6);
        s_inited = true;
    }
    int n = 0, outs = 0;
    Put16(n, op);
    va_list ap; va_start(ap, fmt);
    for (const char* f = fmt; *f && n < (int)sizeof(s_code) - 32; f++) {
        switch (*f) {
        case 'i': s_code[n++] = ARG_VALUE; Put32(n, (uint32_t)va_arg(ap, int)); break;
        case 'f': { float v = (float)va_arg(ap, double); uint32_t u; memcpy(&u, &v, 4); s_code[n++] = ARG_FLOAT; Put32(n, u); break; }
        case 's': {
            const char* s = va_arg(ap, const char*);
            int len = (int)strlen(s); if (len > 24) len = 24;
            s_code[n++] = ARG_LONG_LABEL; s_code[n++] = (uint8_t)len;
            memcpy(s_code + n, s, len); n += len;
            break;
        }
        case 'o': s_code[n++] = ARG_LOCAL; Put16(n, (uint16_t)outs++); break;
        }
    }
    va_end(ap);
    s_code[n++] = 0; s_code[n++] = 0;   // NOP penutup (tidak dijalankan, penjaga)
    uint8_t* const code = s_code;
    memcpy(s_script + RS_BASE, &code, sizeof(code));
    memcpy(s_script + RS_PC, &code, sizeof(code));
    s_script[RS_CMP] = 0; s_script[RS_MISSION] = 0; s_script[RS_NOT] = 0;
    memset(s_script + RS_ANDOR, 0, 2);
    memset(s_script + RS_LOCALS, 0, 4 * 8);
    p_ProcessOne(s_script);
    return s_script[RS_CMP] != 0;
}

int Scm_Out(int n)
{
    int v; memcpy(&v, s_script + RS_LOCALS + 4 * n, 4); return v;
}

float Scm_OutF(int n)
{
    float v; memcpy(&v, s_script + RS_LOCALS + 4 * n, 4); return v;
}
