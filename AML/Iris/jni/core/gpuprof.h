// gpuprof.h - profil GPU sampel ([Debug] GpuTimer, GPU.md). TANPA query GPU: di Mali-G57 r32p1
// glGetQueryObjectuiv(GL_QUERY_RESULT_AVAILABLE) membuat driver crash (SA Core Patch 1.43.0-1.43.3).
//   mode 1  tiap 5 detik satu frame sampel: glFinish di awal frame (pipa GPU kosong) & di tiap batas efek; waktu di
//           dalam glFinish = kerja GPU efek yang baru selesai (GPU tile bekerja saat pass di-flush) -> baris "[GPU] per efek"
//   mode 2  sampel tiap 2 detik + rincian dunia: frame sesudah sampel digambar tanpa satu fitur shader (lapisan di UBO
//           modul, bergiliran); biaya fitur = GPU shading frame biasa - frame tanpa fitur (dua frame berurutan hampir
//           sama). Frame tanpa fitur tampil (layar berkedip 1 frame tiap 2 detik) -> baris "[GPU] rincian dunia"
// Frame sampel lebih lambat (pipa dikosongkan).
// Penanda hanya di batas render pass: pass Iris dengan FBO sendiri, pantulan game (RenderScene ke env map), awal
// post-effect game. Langit, air, bayangan & geometri dengan shader fisika ikut segmen "dunia".
#pragma once
#include <stdint.h>

namespace iris::gpuprof {

enum { WORLD = 0, MAX_SEG = 24, MAX_ABLATE = 8 };
enum Flags { PASSES = 1,       // jumlah pass per frame dicatat (bayangan, kubus, pantulan)
             SHADING = 2 };    // ikut "GPU shading" rincian dunia (dunia, cahaya deferred)

int  Segment(const char* name, int flags = 0);   // thread game saat Init modul; nama sama -> id sama; -1 kalau penuh
const char* Name(int seg);

// thread render (bertumpuk). seg tidak terdaftar diabaikan: Begin false -> End jangan dipanggil
bool Begin(int seg);
void Swap(int seg);          // efek teratas diganti (langkah berikutnya di pass yang sama)
void End();
struct Scope { explicit Scope(int s) : on(Begin(s)) {} ~Scope() { if(on) End(); } bool on; };
// thread game: lewat antrean render (pass game)
void EmitBegin(int seg);
void EmitEnd();

// lapisan "tanpa fitur" (mode 2), thread render, sesudah swap sampai sebelum swap berikutnya.
// fn(true): pasang lapisan, false kalau fitur sedang tidak dipakai (lalu fn(false) tetap dipanggil). fn(false): lepas.
typedef bool (*AblateFn)(bool on);
void AddAblation(const char* name, AblateFn fn);

// ---- dikendalikan [Debug] (feature/gpulog)
void Init();                 // segmen & event pass game (pantulan env map, post-effect game & HUD); sesudah frame::Init
void SetMode(int mode);      // 0 mati, 1 per efek, 2 + rincian dunia
int  Mode();
void FrameEnd();             // thread render, sebelum swap: efek terakhir ditutup, lapisan dilepas
bool TakeSampleDone();       // thread render, sesudah swap: frame yang baru tampil adalah frame sampel
void FrameStart(double nowSec);   // thread render, sesudah swap: frame sampel berikutnya?
void ClearWindow();
double WindowGpuMs();        // rata-rata GPU frame sampel di jendela log, -1 kalau belum ada
void LogWindow();            // baris [GPU] (lalu jendela dikosongkan)

// ---- uji
struct TestInfo { int segs, ablations, samples, pairs, ablOn, ablOff; bool sampling; int cur, depth; };
void GetTestInfo(TestInfo* o);
void SetClockForTest(double (*nowMs)(), void (*finish)());
int  AblateForTest(const char* name, bool on);   // 1/0 hasil fn, -1 kalau nama tidak terdaftar
void ResetForTest();

} // namespace iris::gpuprof
