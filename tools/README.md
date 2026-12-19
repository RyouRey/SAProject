# Alat

## build/
Toolchain freestanding: `inc/` berisi header minimal (`b.h` dipaksa di-include), `stub/` berisi stub libc/libm/libz/
liblog/libdl untuk link saja (di HP yang dipakai library asli Android). Hasilnya tidak butuh NDK.

## analysis/
- `an.py`: baca libGTASA.so → `syms` (nama → alamat, ukuran), `rel` (slot GOT → nama). Ubah `F` ke path libGTASA.so.
- `dis.sh`: `dis ALAMAT [baris]` disassembly satu fungsi, `callers NAMA` jumlah pemanggil.
  Butuh `full.txt` = `llvm-objdump -d --demangle libGTASA.so > full.txt`.
- `fn.sh`: `fn "Kelas::Fungsi("` disassembly berdasarkan nama.
