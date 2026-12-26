// material.h - database material per tekstur (materials.dat): pola nama tekstur -> jenis, kekasaran, F0,
// porositas; aturan pertama yang cocok dipakai. Murni (tanpa game/GL).
// Kemasan 32 bit = atribut verteks konstan yang dibaca shader kategori (irisMaterialIn, physMaterialType):
//   byte 0 kekasaran x254, byte 1 F0 / 0.25 x254, byte 2 porositas x254 (255 = bawaan shader), byte 3 = 2 + jenis.
//   0 = tidak dikenal (shader tidak berubah).
#pragma once
#include <stdint.h>

namespace iris::material {

enum TypeId { GENERIC = 0, METAL = 1, GLASS = 2, FOLIAGE = 3, ASPHALT = 4, CONCRETE = 5, BRICK = 6, STONE = 7, WOOD = 8,
              GRASS = 9, DIRT = 10, SAND = 11, TILE = 12, PLASTIC = 13, RUBBER = 14, PAINT = 15, FABRIC = 16, WIRE = 17, TYPE_COUNT = 18 };

const char* TypeName(int type);              // nama Indonesia ("logam")
int         FindType(const char* name);      // nama Indonesia / Inggris, -1 kalau tidak dikenal

uint32_t Pack(int type, float rough, float f0, float por);   // < 0 = nilai bawaan shader
uint32_t PackDefault(int type);                              // nilai bawaan jenis
void     Unpack(uint32_t packed, float out[4]);              // rgb = kekasaran, F0, porositas (-1 = bawaan), a = 2 + jenis
inline int TypeOf(uint32_t packed) { return packed ? (int)(packed >> 24) - 2 : -1; }

bool Glob(const char* pattern, const char* s);               // * dan ?, huruf besar/kecil sama

struct Rule { char pat[48]; uint32_t packed; };
struct Db
{
    Rule* rules;
    int   n, cap;
    int   bad;                               // baris yang diabaikan
    int*  index;                             // indeks Lookup: [hashN] nama persis (nomor aturan + 1), lalu [wildN] nomor pola * ?
    int   hashN, wildN;                      // hashN pangkat 2; index null = cari berurutan
};
// teks -> aturan. Baris: pola jenis [kekasaran [F0 [porositas]]], "-" = nilai bawaan jenis, # komentar.
// badLine (opsional) dipanggil untuk tiap baris yang diabaikan
typedef void (*BadLineFn)(int line, const char* why, void* user);
int      Parse(Db& db, const char* text, BadLineFn bad = nullptr, void* user = nullptr);
uint32_t Lookup(const Db& db, const char* name);
void     Free(Db& db);

} // namespace iris::material
