// elf.h - membaca ELF library yang sudah dimuat (libGTASA): simbol dinamis + ukurannya, slot GOT impor.
// Tabel program header dibaca dari file kalau tidak ikut dimuat (libGTASA yang diubah alat lain menaruhnya di akhir
// file; libGTASA user: phoff 0x2F80000).
#pragma once
#include <elf.h>
#include <stddef.h>
#include <stdint.h>

namespace iris::elf {

struct Lib
{
    uintptr_t         bias = 0;              // alamat muat - vaddr
    const Elf64_Sym*  sym = nullptr;
    size_t            nsym = 0;
    const char*       str = nullptr;
    size_t            strsz = 0;
    const Elf64_Rela* jmprel = nullptr;      // .rela.plt
    size_t            njmprel = 0;
    uintptr_t         xlo = 0, xhi = 0;      // segmen LOAD eksekusi pertama
    bool              phdrFromFile = false;
    char              path[256] = "";
};

// base = alamat muat (alamat header ELF). false + *why kalau gagal.
bool Open(uintptr_t base, Lib* out, const char** why);

struct Sym
{
    uintptr_t addr = 0;     // alamat di memori
    size_t    size = 0;     // st_size (byte)
    bool      func = false;
};
// simbol terdefinisi bernama name (FUNC/OBJECT)
bool FindSym(const Lib& lib, const char* name, Sym* out);

// slot GOT (.rela.plt JUMP_SLOT) untuk impor bernama name; 0 kalau tidak ada
uintptr_t GotSlot(const Lib& lib, const char* name);

} // namespace iris::elf
