// shaderhooks.h - sistem shader game (libGTASA 2.10, RWMBR/SDK/rq/es2):
//   RQShader::BuildSource(flags, &pxl, &vtx) [thread game] menyusun teks GLSL ES 1.00 dari bit flag;
//   ES2Shader::Build(this, pxl, vtx) [thread render] compile + link, program di ES2Shader+off (off dibaca dari
//   kode Build: "bl glCreateProgram; str w0, [this, #off]"; libGTASA 2.10: 0x3EC).
//   Post effect memakai pointer teks global: contrastVShader (vertex bersama) + 4 pixel shader.
#pragma once
#include <stdint.h>

namespace iris::game::shaderhooks {

typedef bool (*BuildFn)(void* self, const char* pxl, const char* vtx);
struct Handlers
{
    // setelah BuildSource asli: *pxl/*vtx = teks game; handler boleh mengganti pointernya
    void (*source)(uint32_t flags, const char** pxl, const char** vtx);
    // menggantikan Build; orig = Build berikutnya di rantai (mod lain / game)
    bool (*build)(void* self, const char* pxl, const char* vtx, BuildFn orig);
};
bool Install(const Handlers& h);       // false: simbol / hook tidak ada

int      ProgramOffset();              // -1 = pola kode Build tidak dikenali
unsigned ProgramOf(const void* shader);   // 0 kalau offset tidak terbaca

enum { POST_PIXEL_COUNT = 4 };         // contrast, grading, blur, shadowResolve
const char** PostPixel(int i);         // alamat pointer teks (nullptr kalau simbol tidak ada)
const char** PostVertex();

// kode Build: "mov xS, x0 ... bl F ; str w0, [xS, #off]" dengan F = glCreateProgram -> off. -1 kalau tidak cocok.
int DecodeProgramOffset(const uint32_t* code, int n, uintptr_t pc, bool (*isCreateProgram)(uintptr_t target));

void ResetForTest();

} // namespace iris::game::shaderhooks
