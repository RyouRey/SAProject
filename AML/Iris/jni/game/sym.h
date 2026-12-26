// sym.h - pintu ke libGTASA: handle, ELF (ukuran fungsi), simbol. Semua alamat game diambil lewat nama simbol
// (tidak ada alamat tetap). Uji host memeriksa tiap nama simbol di game/*.cpp ada di ekspor libGTASA user.
#pragma once
#include <stdint.h>

namespace iris::elf { struct Lib; }

namespace iris::game {

bool Open();                         // sekali: handle + ELF libGTASA; false kalau libGTASA tidak ada
bool IsOpen();
uintptr_t Sym(const char* name);     // 0 kalau tidak ada
const elf::Lib* Elf();               // nullptr kalau ELF tidak terbaca

// tabel simbol satu modul: out menunjuk variabel pointer (T*). Simbol yang tidak ada dicatat per pemilik.
struct Ref
{
    const char* name;
    void*       out;
};
int Resolve(const char* owner, const Ref* refs, int n);   // jumlah yang tidak ada

// rentang fungsi [lo, hi) dari tabel simbol dinamis (alamat + ukuran). false kalau tidak ada / ukuran 0.
bool FuncRange(const char* name, uintptr_t* lo, uintptr_t* hi);

// hook impor libGTASA (slot GOT .rela.plt): isi lama (bisa hook mod lain) jadi *orig
bool HookImport(const char* owner, const char* name, void* fn, void** orig);
uintptr_t ImportSlot(const char* name);   // 0 kalau tidak ada
// stub PLT (adrp x16 ; ldr x17, [x16, #off] ; add ; br x17): slot GOT yang dibacanya, 0 kalau bukan stub
uintptr_t StubSlot(uintptr_t stub);

void Reset();                        // uji

} // namespace iris::game
