// plat.h - antarmuka ke AML. Hanya platform/ dan app/ yang boleh memanggil langsung.
// Di HP diisi app/main.cpp (AML); di uji host diisi stub uji.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace iris::plat {

void      LogcatLine(const char* line);                       // satu baris ke logcat (tag "IrisDX")
void*     LibHandle(const char* lib);                          // handle dlopen library yang sudah dimuat
uintptr_t LibBase(const char* lib);                            // alamat dasar library
uintptr_t Sym(void* handle, const char* name);                 // alamat simbol, 0 kalau tidak ada
bool      Hook(void* target, void* fn, void** orig);           // hook inline
void      Unprotect(uintptr_t addr, size_t len);               // halaman jadi bisa ditulis
void      Write(uintptr_t dst, const void* src, size_t len);   // tulis ke memori kode/data

} // namespace iris::plat
