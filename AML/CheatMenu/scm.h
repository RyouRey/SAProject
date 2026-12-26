// CheatMenu - menjalankan perintah skrip GTA SA (opcode) langsung dari C++.
// Sama seperti skrip CLEO: satu perintah ditulis ke buffer lalu dijalankan mesin skrip game
// (CRunningScript::ProcessOneCommand) dengan objek skrip milik CheatMenu. Harus dipanggil di thread game.
#pragma once
#include <stdint.h>

// fmt per parameter:
//   i = int (ARGLIST_VALUE)        f = float (ARGLIST_FLOAT, argumen double)
//   s = teks (ARGLIST_LONG_TEXT_LABEL, maks 24 huruf)
//   o = keluaran: variabel lokal ke-n (n = urutan 'o' dibaca, mulai 0) -> Scm_Out(n) / Scm_OutF(n)
// Hasil: bendera kondisi perintah (untuk perintah IS_/HAS_), false juga kalau mesin skrip tidak tersedia.
bool Scm_Resolve(void* (*sym)(const char*));
bool Scm_Ready();
bool Scm(uint16_t op, const char* fmt, ...);
int   Scm_Out(int n);
float Scm_OutF(int n);
