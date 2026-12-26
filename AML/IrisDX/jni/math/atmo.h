// atmo.h - langit per arah (murni): atmosfer bola dengan hamburan tunggal + multi (Hillaire 2020, "A Scalable and
// Production Ready Sky and Atmosphere Rendering Technique"), dihitung di CPU dan dicicil per frame.
//   1. transmisi ke matahari T(tinggi, sudut)      : dari kolom kerapatan (sekali), diperbarui kalau kekeruhan berubah
//   2. hamburan multi Psi(tinggi, sudut matahari)  : 8 x 16, 64 arah, pantulan tanah
//   3. tabel langit per sumber (matahari, bulan)   : elevasi x azimut relatif; Rayleigh, Mie & multi terpisah, jadi
//                                                    fase (aureol) dihitung tepat saat dipanggang
//   4. peta langit dunia NA x NE (semua azimut)    : langit cerah + kabut (merata). Awan dicampur pemakai: rata-rata CIE
//      overcast (Average, physSkyMap) atau awan volumetrik (feature/cloud)
// Peta dinormalkan: integral kosinus belahan langit = luminans 1. Pemakai mengalikannya dengan luminans iradiansi langit
// WorldState (cwSkyIrr), jadi terang kubah selalu cocok dengan cahaya langit yang menerangi dunia.
#pragma once

namespace iris::atmo {

constexpr int NA = 192, NE = 48;            // peta: azimut (sudut semu berlian, melingkar) x elevasi (rapat di horizon)

struct In
{
    float sunDir[3], moonDir[3];            // satuan, dunia GTA (+X timur, +Y utara, +Z atas)
    float moonLux;                          // iluminansi bulan (lux): langit bulan hanya kalau cukup terang
    float haze;                             // kekeruhan aerosol (faktor tabel cuaca)
    float visibility;                       // jarak pandang (m)
    float mieG, mieAlbedo;                  // aerosol
    float groundAlbedo;
};

struct Map
{
    float px[NE][NA][4];                    // rgb radiansi (integral kosinus luminans = 1), a = 1
    float fogIso;                           // bagian kabut (langit merata) 0..1
    float color[3];                         // warna iradiansi langit horizontal, luminans 1
    float axis[2];                          // sumbu mendatar sisi terang (azimut matahari, malam: bulan)
    float wallC[3], wallL[3], wallQ[3];     // iradiansi langit dinding tegak, sudut d normalnya dari sumbu:
                                            //   E = color / 2 + wallC + wallL cos d + wallQ cos^2 d (tepat di 0, 90, 180)
    float horizon[3], top[3];               // rata-rata azimut: elevasi 1.5 derajat; 35-75 derajat tanpa 25 derajat
                                            // di sekitar matahari/bulan
    In    in;                               // masukan saat dihitung
    unsigned serial;                        // naik tiap peta baru; 0 = belum ada
};

void  Init();                               // tabel kolom kerapatan (sekali; aman dipanggil ulang)
void  Request(const In& in);                // masukan terbaru (tiap frame)
bool  Step(int units);                      // cicil; true = peta baru terbit. units < 0: sampai selesai
bool  NeedsJump(const In& in);              // masukan melompat jauh dari peta sekarang (tidur, ganti cuaca paksa)
// nilai rata-rata per iluminansi langit WorldState E untuk langit dengan tutupan awan C (CIE overcast), Eclear = iluminansi
// langit cerahnya: warna & dinding = seluruh E (bagian awan netral); horizon & atas = radiansi di celah awan + lapisan awan
struct Mean { float color[3], wallC[3], wallL[3], wallQ[3], horizon[3], top[3]; };
void  Average(const Map& m, float C, float Eclear, float E, Mean& out);
float Overcast(float sinEl, float fogIso);  // radiansi langit mendung penuh / iradiansi horizontal
const Map& Current();                       // serial 0 = belum ada
int   UnitsPerMap();                        // perkiraan satuan kerja satu peta (tanpa / dengan ganti kekeruhan: x2)
void  Reset();
void  Restart();                            // buang pekerjaan yang berjalan (masukan melompat)
float Moved();                              // sudut (derajat) matahari yang diminta terhadap peta sekarang

// arah <-> koordinat peta (sama persis dengan physSkyMap di physics.glsl)
float PseudoAz(float x, float y);           // 0..1 melingkar
void  Sample(const Map& m, const float dir[3], float out[3]);   // bilinear, seperti GPU; elevasi < 0 = horizon

// iluminansi langit horizontal tanpa normalisasi (lux, langit cerah) untuk sumber E0 (lux) di elevasi (rad): uji
float ClearSkyLux(float elev, float E0, float haze, float g, float omega, float albedo, float color[3]);

} // namespace iris::atmo
