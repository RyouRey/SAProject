// material.h - material per draw untuk shader kategori ([Materials])
//   sumber (data dulu):
//     1. flag IDE model (game/entity lewat atom yang sedang digambar): kaca kode / kaca artis = kaca seluruh model;
//        pohon & palem = daun untuk tekstur yang tidak cocok aturan mana pun (kulit batang tetap kayu)
//     2. materials.dat (files/IrisDX_shader, kalau tidak ada: salinan bawaan di .so): pola nama tekstur -> jenis & angka
//     daun juga dari flag camnorm texdb game (bit flag shader, tanpa C++)
//   thread game: material RW yang sedang digambar (game/rwmaterial) -> nilai berubah -> panggilan RenderQueue mentah
//   thread render: glVertexAttrib4f(7, ...) = atribut konstan yang dibaca shader (irisMaterialIn). Atribut konstan
//     adalah state konteks (bukan VAO) dan location 7 tidak dipakai game, jadi berlaku untuk draw berikutnya.
//   keterbukaan ke langit ped / kendaraan / objek: cahaya tabrakan game di bawah entitas itu (game/entity, dihitung game sendiri di
//     SetupLighting: kolong, terowongan, gang gelap) -> glVertexAttrib4f(8, ...), berlaku sampai RemoveLighting
#pragma once
#include "math/material.h"
#include "platform/config.h"

namespace iris::material {

struct Settings                      // [Materials]
{
    bool enabled;
};
extern Settings g_Mat;
extern const cfg::Section kSection;
extern const char kDefaultDat[];     // data/materials.dat (tools/embed_shaders.py)

enum { ATTRIB = 7, ATTRIB_OPEN = 8 };

bool Init();                         // sebelum shader::Init (makro shader)
void LogSummary();

// ---- uji
struct TestInfo { bool active; int rules; const char* source; unsigned emits; uint32_t last; unsigned treeOverrides, glassOverrides; };
void GetTestInfo(TestInfo* out);
int  LoadForTest(const char* text);  // aturan dari teks (tanpa hook)
void ResetForTest();

} // namespace iris::material
