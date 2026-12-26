// physics.h - model fisika dunia (murni): posisi & cahaya matahari/bulan, langit, atmosfer, kabut.
// Satuan: lux, meter, radian. Waktu = waktu game (jam game dianggap waktu matahari lokal).
#pragma once

namespace iris::phys {

struct PhysIn
{
    float hours;           // 0..24
    int   dayOfYear;       // 1..365
    float latitudeDeg, solarNoon, moonPhaseOffset;
    int   oldWeather, newWeather;
    float weatherInterp;
    float sandstorm;       // 0..1
    float fog;             // Foggyness game 0..1 (misi bisa menaikkannya tanpa mengganti cuaca)
    float aerosolScale;    // pengali kekeruhan aerosol (1 = tabel cuaca)
};

struct PhysOut
{
    float sunDir[3], sunElev, sunAzim, sunColor[3], sunLux;      // sunLux = normal langsung
    float moonDir[3], moonElev, moonColor[3], moonLux, moonPhase;
    float skyLux, totalLux, ev100Raw;
    float cloud, haze, fogBeta, visibility;
    float tau[3], tauMie;
    float skyColor[3];                 // warna cahaya difus langit, luminans = 1
    float fogRay[3], fogMie[3];        // koefisien hamburan Rayleigh & ekstingsi Mie dekat tanah (1/m)
    float mieG, mieAlbedo;             // fase Henyey-Greenstein & albedo hamburan tunggal aerosol/kabut
    float sunLux0, skyLux0, moonLux0;  // tanpa awan: matahari & bulan (normal langsung), langit cerah (feature/cloud)
};

void  Compute(const PhysIn& in, PhysOut& out);
int   DayOfYear(int day, int month);
float AirMass(float elevRad);                                   // Kasten & Young
void  Tau(float haze, float tauR[3], float tauM[3], float tauO[3]); // kedalaman optik zenit per kanal

} // namespace iris::phys
