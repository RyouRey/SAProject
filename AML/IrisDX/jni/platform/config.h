// config.h - tabel pengaturan tunggal IrisDX (configs/IrisDX.ini)
//
// Tiap modul menulis bagian INI-nya SEKALI sebagai tabel Key (nama, jenis, bawaan, batas, live/restart, label,
// komentar) yang menunjuk variabel pengaturannya sendiri. app/modules.cpp mendaftarkan semua bagian berurutan.
// Dari tabel ini saja: nilai bawaan dipasang, IrisDX.ini dibaca, nilai dipotong ke batas, dan IrisDX.ini ditulis ulang
// lengkap dengan komentar. Tidak ada daftar kedua.
#pragma once
#include <stdint.h>

namespace iris::cfg {

enum class Type : uint8_t { Bool, Int, Float };
enum When : uint8_t { LIVE = 0, RESTART = 1 };   // LIVE = dibaca tiap frame, RESTART = dipakai saat init

struct Key
{
    const char* name;
    Type        type;
    uint8_t     when;
    float       def, lo, hi, step;
    void*       ptr;     // bool* / int* / float* sesuai jenis
    const char* label;   // label pendek (menu)
    const char* help;    // komentar INI, baris dipisah '\n'
};

constexpr Key Bool(const char* name, bool* p, bool def, uint8_t when, const char* label, const char* help)
{
    return Key{ name, Type::Bool, when, def ? 1.0f : 0.0f, 0.0f, 1.0f, 1.0f, p, label, help };
}
constexpr Key Int(const char* name, int* p, int def, int lo, int hi, uint8_t when, const char* label, const char* help)
{
    return Key{ name, Type::Int, when, (float)def, (float)lo, (float)hi, 1.0f, p, label, help };
}
constexpr Key Float(const char* name, float* p, float def, float lo, float hi, float step, uint8_t when,
                    const char* label, const char* help)
{
    return Key{ name, Type::Float, when, def, lo, hi, step, p, label, help };
}

struct Section
{
    const char* name;
    const char* help;    // komentar di bawah [nama], boleh nullptr
    const Key*  keys;
    int         count;
};

// ---- daftar bagian (urutan daftar = urutan di IrisDX.ini)
void           Reset();                            // kosongkan daftar (uji)
bool           Register(const Section* s);         // false: penuh atau nama bagian sudah ada
int            SectionCount();
const Section* SectionAt(int i);
const Key*     Find(const char* section, const char* key, const Section** outSection = nullptr);

// masalah tabel (kunci ganda, bawaan di luar batas, label/komentar kosong, ...). 0 = bersih.
// Kalau report != nullptr, tiap masalah ditulis satu baris ke report (maks cap byte).
int Validate(char* report, int cap);

// ---- nilai
void  ApplyDefaults();
float Get(const Key* k);
void  Set(const Key* k, float v);                  // dipotong ke batas, int dibulatkan, bool >= 0.5

// ---- berkas
struct LoadStats
{
    bool fileFound;
    int  read;              // kunci dikenal yang dibaca
    int  missing;           // kunci tidak ada di file (pakai bawaan)
    int  unknownSection;
    int  unknownKey;
    int  invalid;           // nilai tidak bisa dibaca -> bawaan
    int  clamped;           // nilai di luar batas -> dipotong
};
LoadStats LoadText(const char* text, bool logIssues = true);   // bawaan dulu, lalu isi teks
LoadStats Load(const char* path, bool logIssues = true);
char*     Render();                                // teks IrisDX.ini (malloc; pemanggil free)
int       Save(const char* path);                  // 1 ditulis, 0 isi sama (tidak ditulis), -1 gagal

// angka -> teks terpendek yang dibaca balik ke nilai float yang sama (tanpa notasi e)
void FormatValue(Type t, float v, char* out, int cap);

} // namespace iris::cfg
