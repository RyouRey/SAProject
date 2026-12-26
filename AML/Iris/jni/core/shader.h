// shader.h - sistem shader Iris: semua shader game diganti GLSL ES 3.20 yang tertanam di libIris.so
// (shader/ -> core/shader_embedded.cpp oleh tools/embed_shaders.py).
//   [thread game]   RQShader::BuildSource(flags) -> makro baris shader asli dari teks yang dibangun ulang dari data
//                   game (game/vanilla + shader_marks), kategori; game menerima placeholder "//IRIS:M:<flags>"
//   [thread render] ES2Shader::Build -> program Iris (kategori.vertex + kategori.fragment + makro), lewat cache
//                   program; gagal -> error.fragment (magenta, vertex kategori) + log; itu juga gagal -> shader asli
// Blok uniform & makro fitur diisi modul pemiliknya lewat SetBinding/Define (sistem shader tidak memanggil fitur).
#pragma once
#include "platform/config.h"
#include "platform/util.h"
#include <stdint.h>

namespace iris::shader {

struct Settings                          // [Shader]
{
    bool dump;                           // simpan shader final ke files/Iris_shader/dump
    int  debugView;                      // PHYS_DEBUG_VIEW
    bool specularAA;                     // PHYS_SPECULAR_AA
    bool programCache;                   // biner program di files/Iris_shader/cache
};
extern Settings g_Shader;
extern char g_ShaderDir[256];            // files/Iris_shader
extern const cfg::Section kSection;

// ---- blok uniform std140. Binding -1 = fitur mati (blok tidak dideklarasikan shader). Selain WORLD, blok hanya
//      dipakai kalau WORLD aktif. ready (boleh nullptr): dicek saat program disusun (thread render, konteks GL ada),
//      false = blok dianggap mati (mis. MODE: perangkat tidak mampu G-buffer).
enum Block { BLOCK_WORLD, BLOCK_SHADOW, BLOCK_FRAME, BLOCK_LIGHTS, BLOCK_SSR, BLOCK_MODE, BLOCK_CASTER, BLOCK_ZONES, BLOCK_SKY, BLOCK_CLOUDS, BLOCK_COUNT };
void SetBinding(int block, int binding, bool (*ready)() = nullptr);
int  Binding(int block);
// makro untuk semua program ("#define name value"); nama yang sama diganti. Dipanggil saat init (thread game),
// sebelum program pertama dibuat.
bool Define(const char* name, const char* value);
void ResetRegistryForTest();

// ---- sumber tertanam
struct EmbeddedShader { const char* name; const char* text; unsigned size; };
int                   EmbeddedCount();
const EmbeddedShader* EmbeddedAt(int i);
const EmbeddedShader* EmbeddedFind(const char* name);
const char*           EmbeddedHash();
char* LoadSource(const char* name, SB& err);       // #include diselesaikan; malloc, nullptr + err kalau gagal

// ---- program
struct Program
{
    char* vs;
    char* fs;
    char  name[64];
    char  vsFile[48], fsFile[48];
};
void ProgramFree(Program& p);
// 1 siap, 0 file tidak ada, -1 error (err)
int ComposeMain(uint32_t flags, int cat, const char* markDefines, Program& out, SB& err);
int ComposeError(uint32_t flags, int cat, const char* markDefines, Program& out, SB& err);   // error.fragment
int ComposePost(int postId, Program& out, SB& err);
enum { NEED_SHADOWS = 1, NEED_LIGHTS = 2, NEED_GBUFFER = 4, NEED_SKY = 8, NEED_CLOUDS = 16, NEED_SSR = 32, NEED_ZONES = 64 };   // blok yang dibaca pass Iris
int ComposePass(const char* base, unsigned needs, Program& out, SB& err);   // <base>.vertex atau fullscreen.vertex

// ---- program game (shader_programs.cpp)
bool Init();                             // hook BuildSource/Build + cache program
void LogSummary();
struct Stats { int buildSource, build, mixed, file, error, original, mismatch; };
Stats GetStats();
void  ResetForTest();                    // tabel program, hook, cache (bukan registri)

} // namespace iris::shader
