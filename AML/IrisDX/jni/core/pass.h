// pass.h - pekerjaan IrisDX di thread render (konteks GL):
//   - Emit (thread game) merekam panggilan ke RenderQueue di posisi itu; thread render menjalankannya lewat Run
//     dengan penjaga state GL (kecuali KEEP_STATE).
//   - Sync: dipanggil tiap rqSelectShader & sebelum tiap pass; menjalankan handler terdaftar (UBO WorldState,
//     blok uniform dasar fitur). Handler harus murah kalau tidak ada yang berubah.
//   - Konteks EGL baru (aplikasi dilanjutkan) terdeteksi: serial konteks naik, objek GL lama dilupakan.
#pragma once
#include <stdint.h>

namespace iris::pass {

enum { KEEP_STATE = 1, RAW = 2 };

struct Context
{
    unsigned frame;              // naik tiap swap
    unsigned contextSerial;      // naik tiap konteks EGL baru
    int      viewport[4];
    unsigned drawFbo, readFbo;
};
typedef void (*Fn)(const Context& c, void* user);

bool Init(int snapshotUnits);    // muat GL; false kalau GLES 3 / EGL tidak lengkap
bool Ready();

bool Emit(Fn fn, void* user, int flags = 0);      // thread game
void Run(Fn fn, void* user, int flags);           // thread render
// perubahan state kecil yang sangat sering (atribut konstan material per draw): tanpa Sync, cek konteks, isi
// Context, maupun penjaga state. fn hanya boleh memanggil GL yang tidak bergantung objek IrisDX.
typedef void (*RawFn)(uint64_t value);
bool EmitRaw(RawFn fn, uint64_t value);           // thread game

// thread render
void     Sync(bool checkContext);
bool     CheckContext();
unsigned ContextSerial();
unsigned Frame();
void     FrameAdvance();

void AddSync(void (*fn)(bool newContext));        // urutan daftar = urutan panggil
void AddAfterRestore(void (*fn)());

// ---- alat untuk pass
const char* FullscreenVS();
void        DrawFullscreen();
// isi lama FBO yang terikat di target dibuang: GPU tile (Mali) tidak memuatnya dari memori ke petak. HANYA sebelum menimpa
// SELURUH target (viewport = ukuran target, tanpa blending / scissor / discard, semua keluaran ditulis), atau untuk
// kedalaman sementara yang tidak dibaca lagi. colors = jumlah lampiran warna (0..2), depth = kedalaman & stensil
enum { FBO_DRAW = 0x8CA9, FBO_BOTH = 0x8D40 };      // GL_DRAW_FRAMEBUFFER (blit), GL_FRAMEBUFFER
void        Discard(int colors, bool depth = false, unsigned target = FBO_BOTH);

struct ProgramCache
{
    unsigned (*load)(const char* vs, const char* fs);
    void     (*hint)(unsigned program);
    void     (*save)(unsigned program, const char* vs, const char* fs, float compileMs);
};
void     SetProgramCache(const ProgramCache* pc);
unsigned CompileProgram(const char* vs, const char* fs, char* log, int logSize);

enum { RT_RGBA8 = 0, RT_RGBA16F = 1 };
struct RT
{
    unsigned texture, framebuffer;
    int      width, height, format;
    unsigned contextSerial;
};
bool RTEnsure(RT& rt, int w, int h, int format);
bool RTCopy(RT& rt);                // salin viewport framebuffer sekarang ke rt (RGBA8)
void RTBind(const RT& rt);
void RTRelease(RT& rt);

// ---- uji
void SetDirectForTest(bool on);     // Emit langsung menjalankan Run (tanpa RenderQueue)
void ResetForTest();

} // namespace iris::pass
