// jpatch.h - JPatch (libJPatch64.so): dimuat atau tidak, dan nilai kunci JPatch.ini yang menyentuh render.
// Kunci yang tidak ada di JPatch.ini memakai nilai bawaan JPatch (semua kunci di tabel: 1).
#pragma once

namespace iris::jpatch {

void Init(const char* iniPath);          // deteksi library + baca JPatch.ini (sekali, saat OnModLoad)
void InitFromText(bool loaded, const char* iniText);   // uji
bool Loaded();
bool IniFound();
int  Value(const char* key);             // 1/0; -1 kalau kunci tidak ada di tabel IrisDX

// tabel kunci render yang dibaca IrisDX
int         KeyCount();
const char* KeyName(int i);

// ringkasan ke log: library, file, kunci render yang mati, hook/patch IrisDX yang ditimpa mod lain
void Report();

} // namespace iris::jpatch
