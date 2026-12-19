// SALimiter v0.1 - tahap 1: hanya MEMBACA limit & pemakaian, tidak mengubah game.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define SAL_VERSION "0.1"

struct Config {
    int enabled        = 1;   // 0 = library diam total
    int statusInterval = 10;  // detik, baris ringkas (FPS + memory)
    int tableInterval  = 60;  // detik, tabel lengkap semua limit
    int warnPercent    = 90;  // beri peringatan saat pemakaian >= persen ini
};
extern Config g_cfg;

// config.cpp
bool ConfigLoad(const char* dir);

// log.cpp
bool LogOpen(const char* dir);
void Log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

// game.cpp
bool      GameInit();                                // cari libGTASA.so
void*     GameSym(const char* name);                 // simbol ekspor (mangled)
uintptr_t GameBase();
bool      GameLayoutOk();                            // susunan alamat = build 2.10 yang dianalisis
bool      SafeRead(void* dst, const void* src, size_t n); // gagal dgn aman bila memori sudah dilepas

// Satu limit yang dipantau
struct Usage { int used; int limit; };
struct Peak  { int used = 0; bool warned = false; bool full = false; };
void ReportUsage(const char* name, Usage u, Peak& p); // simpan puncak + peringatan

// memory.cpp (1) / streaming.cpp (2) / limits.cpp (4) / performance.cpp (5)
void MemoryInit();      void MemorySecond();     void MemoryTable();   void MemoryStatus(char* out, size_t n);
void StreamingInit();   void StreamingSecond();  void StreamingTable();
void LimitsInit();      void LimitsTick();       void LimitsSecond();  void LimitsTable();
void PerfInit();        void PerfTick(uint64_t nowMs); void PerfStatus(uint64_t nowMs, char* out, size_t n);
