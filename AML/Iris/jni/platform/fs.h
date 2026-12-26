// fs.h - berkas kecil: buat folder bertingkat, baca/tulis teks
#pragma once

namespace iris::fs {

void  MakeDirs(const char* path);                  // seperti mkdir -p
bool  WriteText(const char* path, const char* text);
char* ReadText(const char* path);                  // malloc, nullptr kalau tidak ada
bool  Exists(const char* path);
// file tanpa ukuran (/proc, /sys): baca sampai cap-1 byte ke buf (diakhiri 0). Jumlah byte, -1 kalau tidak terbuka
int   ReadSmall(const char* path, char* buf, int cap);

} // namespace iris::fs
