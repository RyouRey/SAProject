// rq.h - RenderQueue game (libGTASA 2.10, RWMBR/SDK/rq + DWARF):
//   thread game merekam perintah (u32 id + data) ke antrean; thread render ("GraphicsThread") memutarnya lewat
//   tabel fungsi rq->commands[id] (di heap, bisa ditulis).
// IrisDX memasang 6 perintah di tabel (fungsi asli diambil DARI TABEL, jadi bungkusan mod lain tetap berantai):
//   17 rqSelectShader  -> handler selectShader, lalu asli
//   33 rqEnableDepthWrite, 34 rqEnableBlend, 35 rqBlendFunc -> asli, lalu StateSink (nomornya dicari lewat nama perintah di objek
//      RenderQueue)
//   46 rqSwapBuffers   -> beforeSwap, asli, afterSwap
//   47 rqDebugMarker   -> panggilan IrisDX (magic + fn + user + flag) ke handler call; marker lain -> asli.
//      Perintah 47 tidak pernah direkam game (glHint kosong).
#pragma once
#include <stdint.h>

namespace iris::game::rq {

struct Handlers
{
    void (*selectShader)();
    void (*beforeSwap)();
    void (*afterSwap)();
    void (*call)(uint64_t fn, uint64_t user, uint32_t flags);
};

// keadaan gambar game yang menentukan arti sebuah gambar (thread render): tulis kedalaman, campuran alfa nyala / mati, rumusnya diganti
struct StateSink { void (*depthWrite)(bool on); void (*blend)(bool on); void (*blendFunc)(); };
void OnState(const StateSink& s);
bool StateTracked();                   // ketiga perintah terpasang

bool Init(const Handlers& h);          // simbol + hook RenderQueue::Initialize + pasang tabel kalau sudah ada
void EnsurePatched();                  // thread game: pasang ulang kalau objek RenderQueue berganti
bool Active();                         // tabel terpasang & marker bisa direkam

// rekam panggilan (thread game). false kalau tidak bisa (bukan thread game, tabel diganti mod lain, ...)
bool EmitCall(uint64_t fn, uint64_t user, uint32_t flags);

struct Stats { bool multiThread; long queueBytes; long usedBytes; };
bool GetStats(Stats* s);

// ---- uji
void* QueueForTest();
void  ResetForTest();
enum { CMD_SELECT_SHADER = 17, CMD_SWAP = 46, CMD_MARKER = 47, CMD_COUNT = 50 };
constexpr uint32_t kMagic = 0xCA5EC0DEu;   // > CMD_COUNT: tidak pernah sama dengan kata pertama perintah game
constexpr int kPayload = 24;               // u32 magic, u32 flag, u64 fn, u64 user

} // namespace iris::game::rq
