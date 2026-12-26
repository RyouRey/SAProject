// cxx_shim.cpp - pengganti minimal runtime C++ (operator new/delete) supaya libIrisDX.so tidak butuh
// libc++_shared.so yang tidak ada di proses game (build.sh memakai -nostdlib++).
#include <stdlib.h>
#include <stddef.h>

void* operator new(size_t n)                      { return malloc(n ? n : 1); }
void* operator new[](size_t n)                    { return malloc(n ? n : 1); }
void  operator delete(void* p) noexcept           { free(p); }
void  operator delete[](void* p) noexcept         { free(p); }
void  operator delete(void* p, size_t) noexcept   { free(p); }
void  operator delete[](void* p, size_t) noexcept { free(p); }
extern "C" void __cxa_pure_virtual() { abort(); }
