// worldstate.h - WorldState: besaran fisika dunia per frame (data murni). Diisi core/world dari data game
// (game/state) + model fisika (math/physics); dibaca core/, feature/, dan shader (UBO std140 "CoreWorld",
// 16 x vec4 = 256 byte, urutan field = urutan di shader).
#pragma once

namespace iris {

struct WorldState
{
    float time[4];      // x jam game 0..24 (pecahan), y hari ke-n dalam tahun 1..365,
                        // z fase bulan 0..1 (0 baru, 0.5 purnama), w detik nyata sejak mulai (wrap 3600)
    float sunDir[4];    // xyz arah ke matahari (dunia GTA: +X timur, +Y utara, +Z atas), w elevasi (rad)
    float sunColor[4];  // rgb transmisi atmosfer (maks 1), w iluminansi normal langsung (lux)
    float moonDir[4];   // xyz arah ke bulan, w elevasi (rad)
    float moonColor[4]; // rgb transmisi, w iluminansi normal langsung bulan (lux)
    float sky[4];       // x iluminansi difus langit horizontal (lux), y iluminansi total horizontal (lux),
                        // z EV100 (adaptasi halus), w exposure = 1 / (1.2 * 2^EV100)
    float atmos[4];     // x tutupan awan 0..1, y kekeruhan aerosol (faktor), z koefisien kabut (1/m),
                        // w jarak pandang meteorologis (m)
    float scatter[4];   // rgb kedalaman optik zenit total (Rayleigh+Mie+ozon), w kedalaman optik Mie 550nm
    float weather[4];   // x tipe cuaca lama, y tipe baru, z interpolasi 0..1, w intensitas hujan 0..1
    float surface[4];   // x kebasahan permukaan 0..1 (model fisika, waktu game), y WetRoads game,
                        // z di interior (0/1), w di bawah air 0..1
    // ---- besaran cahaya "pre-exposed" (nilai fisika x exposure sky[3]); RGB linear Rec.709,
    //      luminans(rgb) = iluminansi (lux) x exposure
    float sunIrr[4];    // rgb iradiansi matahari tegak lurus sinar, w pre-exposure (= sky[3])
    float skyIrr[4];    // rgb iradiansi difus langit horizontal, w lampu kota menyala 0..1 (sel foto)
    float groundIrr[4]; // rgb iradiansi pantulan tanah = albedo x iradiansi global horizontal, w albedo tanah
    float moonIrr[4];   // rgb iradiansi bulan tegak lurus sinar, w isi genangan 0..1
    float fogRay[4];    // rgb koefisien hamburan Rayleigh dekat tanah (1/m), w g fase Mie (Henyey-Greenstein)
    float fogMie[4];    // rgb koefisien ekstingsi aerosol/kabut dekat tanah (1/m), w albedo hamburan tunggal Mie
};
static_assert(sizeof(WorldState) == 256, "WorldState harus 16 x vec4 (std140)");

} // namespace iris
