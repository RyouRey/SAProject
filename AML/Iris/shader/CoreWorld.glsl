// CoreWorld.glsl - WorldState dari libIris.so (uniform block std140)
// Pakai di shader:   #include "CoreWorld.glsl"
// Satuan fisika: lux, meter, radian. Waktu = waktu di dalam game.
//
// Semua anggota highp: presisi sama di vertex & fragment (syarat link) dan nilai kecil (1e-5) tidak hilang.
// Sistem shader Iris mengurus ini otomatis: makro IRIS_COREWORLD = 1 kalau UBO WorldState siap, binding lewat
// IRIS_COREWORLD_BINDING, dan UBO dipastikan terpasang setiap shader game dipilih dan sebelum tiap pass Iris.
#ifndef IRIS_COREWORLD_GLSL
#define IRIS_COREWORLD_GLSL 1
#ifndef IRIS_COREWORLD_BINDING
#define IRIS_COREWORLD_BINDING 7
#endif
layout(std140, binding = IRIS_COREWORLD_BINDING) uniform CoreWorld
{
    highp vec4 cwTime;      // x jam game 0..24, y hari ke-n (1..365), z fase bulan 0..1 (0.5 purnama), w detik nyata
    highp vec4 cwSunDir;    // xyz arah ke matahari (+X timur, +Y utara, +Z atas), w elevasi (rad)
    highp vec4 cwSunColor;  // rgb transmisi atmosfer (maks 1), w iluminansi normal langsung (lux)
    highp vec4 cwMoonDir;   // xyz arah ke bulan, w elevasi (rad)
    highp vec4 cwMoonColor; // rgb, w iluminansi normal langsung bulan (lux)
    highp vec4 cwSky;       // x iluminansi difus langit (lux), y total horizontal (lux), z EV100, w exposure
    highp vec4 cwAtmos;     // x tutupan awan, y kekeruhan aerosol, z koefisien kabut (1/m), w jarak pandang (m)
    highp vec4 cwScatter;   // rgb kedalaman optik zenit (Rayleigh+Mie+ozon), w kedalaman optik Mie
    highp vec4 cwWeather;   // x cuaca lama, y cuaca baru, z interpolasi, w hujan 0..1
    highp vec4 cwSurface;   // x kebasahan permukaan 0..1, y WetRoads game, z interior (0/1), w bawah air 0..1
    // ---- v3: besaran cahaya siap pakai, "pre-exposed" (nilai fisika x exposure)
    highp vec4 cwSunIrr;    // rgb iradiansi matahari tegak lurus sinar, w pre-exposure (= cwSky.w)
    highp vec4 cwSkyIrr;    // rgb iradiansi difus langit pada bidang horizontal, w lampu kota menyala 0..1
    highp vec4 cwGroundIrr; // rgb iradiansi pantulan tanah (albedo tanah x global horizontal), w albedo tanah
    highp vec4 cwMoonIrr;   // rgb iradiansi bulan tegak lurus sinar, w isi genangan 0..1
    highp vec4 cwFogRay;    // rgb koefisien hamburan Rayleigh dekat tanah (1/m), w g fase Mie
    highp vec4 cwFogMie;    // rgb koefisien ekstingsi aerosol/kabut dekat tanah (1/m), w albedo hamburan tunggal
};
#endif
