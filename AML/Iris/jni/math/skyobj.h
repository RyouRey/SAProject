// skyobj.h - bagian murni benda langit (tanpa game/GL): astronomi bintang, energi piringan bulan, peta maria,
// warna & iluminansi bintang, data per frame untuk pass matahari/bulan/bintang (feature/skyobj).
//   Bintang : Yale Bright Star Catalog (J2000, math/stars_data.cpp), diputar dengan waktu sideris lokal dari jam &
//             hari game dan lintang [World] -> kerangka sama dengan matahari & bulan WorldState. Iluminansi dari
//             magnitudo V (E = 2.54e-6 x 10^(-0.4 m) lux), warna dari suhu (benda hitam).
//   Bulan   : arah & fase dari WorldState. Bola Lommel-Seeliger diterangi arah matahari sungguhan, peta maria dari
//             koordinat selenografis. Energi total piringan = iradiansi bulan WorldState (yang juga menerangi dunia).
#pragma once
#include "math/worldstate.h"
#include <stdint.h>

namespace iris::skyobj {

struct StarRec { int16_t x, y, z; int16_t vmag100; uint16_t kelvin; };   // ekuator J2000 x 32767, V x 100, K
extern const int     kStarCount;
extern const StarRec kStars[];                 // terurut terang -> redup

constexpr float kMoonRadius = 0.0045221f;      // jari-jari sudut rata-rata bulan (rad), 0.2591 derajat
constexpr float kSunRadius  = 0.0046531f;      // matahari, 0.2666 derajat

// waktu sideris lokal (rad) & matriks ekuator -> dunia GTA (+X timur, +Y utara, +Z atas), kolom mayor m[c * 3 + r]
float LST(float hours, float dayOfYear, float solarNoon);
void  EqToWorld(float lst, float latDeg, float m[9]);
float MoonAlbedo(const float nL[3]);           // albedo relatif (rata-rata ~1) di titik nL (x kanan, y utara, z ke pengamat)
void  StarColor(float kelvin, float out[3]);   // benda hitam, luminans 1
// buffer verteks: per bintang 7 float (arah ekuator xyz, rgb iluminansi mikro-lux, magnitudo V), sampai batas
// magnitudo. out boleh nullptr (hanya hitung). Hasil = jumlah bintang.
int   BuildStarVB(float limitMag, float gain, float* out);

struct FrameIn
{
    float latitude, solarNoon;                 // [World]
    float moonScale;                           // ukuran piringan bulan relatif nyata
    float moonAdaptLum;                        // luminans pre-exposed bagian terang bulan setelah adaptasi lokal (0 = mati)
    float starSize;                            // sigma titik bintang (piksel)
};

struct Frame
{
    float eqToWorld[9];
    float starSigmaPx;
    float moonDir[3], moonRight[3], moonUp[3];
    float moonTan;                             // tan jari-jari sudut piringan yang digambar
    float moonCosHide;                         // cos jari-jari tutupan bintang oleh bulan
    float moonL[4];                            // rgb radiansi per satuan bentuk (pre-exposed), w adaptasi lokal
    bool  moonVisible;
};
// rata-rata bentuk piringan bulan (Lommel-Seeliger x albedo, 48 x 48 titik) hanya bergantung arah matahari di
// kerangka piringan: dihitung ulang kalau arah itu bergeser > ~0.06 derajat
struct MoonCache { bool valid; float sL[3]; float mean, meanLit; unsigned computed; };
void ComputeFrame(const WorldState& w, const FrameIn& in, Frame& f, MoonCache* cache = nullptr);
// sudut ruang satu piksel di tengah layar (sr) dari view window kamera & ukuran viewport
float PixelSolidAngle(const float vw[2], int vpW, int vpH);

// basis bidang singgung matahari: kanan = arah x atas dunia, atas = kanan x arah. false kalau arah nol
bool SunBasis(const float sunDir[3], float d[3], float right[3], float up[3]);

// aureol aerosol di sekitar matahari (resolve HDR): radiansi per iradiansi matahari yang sampai
//   L / E = omega x min(tau_Mie miring, 0.8) x f x g(theta) / N,   g = exp(-theta^2/thetaM^2) / (theta^2 + theta0^2)
//   N = integral g dOmega = pi e^a E1(a), a = theta0^2/thetaM^2 (sudut kecil). f = 0.05: bagian hamburan aerosol di
//   puncak depan (sisanya sudah di langit & kabut). tau Mie miring = kedalaman optik Mie kolom x massa udara; di atas
//   0.8 hamburan ganda melebarkan puncak (masuk ke langit rata) -> dibatasi.
//   out: x koefisien, y theta0^2, z 1/thetaM^2, w 1/(1200 m x massa udara) (bagian jalur udara sampai benda)
void AureoleParams(const WorldState& w, float gain, float out[4]);
// matahari di bidang singgung kamera (basis kamera sr/up/at): out xy = (x/z, y/z), z 1 = di dalam view window.
// false kalau matahari tidak di depan (> 80 derajat dari arah pandang) atau arah nol
bool SunOnTangentPlane(const float sunDir[3], const float sr[3], const float up[3], const float at[3], const float vw[2],
                       float out[3]);

} // namespace iris::skyobj
