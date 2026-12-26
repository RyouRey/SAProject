// material.h - material per draw untuk shader kategori ([Materials], MATERIALS.md)
//   sumber (data dulu):
//     1. flag IDE model (game/entity lewat atom yang sedang digambar): kaca kode / kaca artis = kaca seluruh model;
//        pohon & palem = daun untuk tekstur yang tidak cocok aturan mana pun (kulit batang tetap kayu)
//     2. materials.dat (files/Iris_shader, kalau tidak ada: salinan bawaan di .so): pola nama tekstur -> jenis & angka
//     daun juga dari flag camnorm texdb game (bit flag shader, tanpa C++)
//   thread game: material RW yang sedang digambar (game/rwmaterial) -> nilai berubah -> panggilan RenderQueue mentah
//   thread render: glVertexAttrib4f(7, ...) = atribut konstan yang dibaca shader (irisMaterialIn). Atribut konstan
//     adalah state konteks (bukan VAO) dan location 7 tidak dipakai game, jadi berlaku untuk draw berikutnya.
#pragma once
#include "math/material.h"
#include "platform/config.h"

namespace iris::material {

struct Settings                      // [Materials]
{
    bool enabled;
    bool glassInterior, detailNormals, wetActors, wallStreaks;   // pilihan shader (makro PHYS_*)
    float texRelief, texRough;           // relief & kekasaran per piksel dari gambar tekstur (0 = mati)
};
extern Settings g_Mat;
extern const cfg::Section kSection;
extern const char kDefaultDat[];     // data/materials.dat (tools/embed_shaders.py)

enum { ATTRIB = 7 };

bool Init();                         // sebelum shader::Init (makro shader)
void LogSummary();

// ---- uji
struct TestInfo { bool active; int rules; const char* source; unsigned emits; uint32_t last; unsigned treeOverrides, glassOverrides; };
void GetTestInfo(TestInfo* out);
int  LoadForTest(const char* text);  // aturan dari teks (tanpa hook)
void ResetForTest();

} // namespace iris::material
