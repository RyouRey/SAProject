// weather.h - cuaca game (CWeather): jenis lama & baru, hujan, kabut, angin, badai pasir, terowongan, kamera di dalam air, kilat.
#pragma once

namespace iris::game::weather {

struct Now
{
    bool  valid;
    int   oldType, newType;      // eWeatherType 0..22
    float interp;                // 0 = lama, 1 = baru
    float rain;                  // Rain 0..1 (game mengecilkannya saat kamera menyelam)
    float wetRoads;              // WetRoads 0..1
    float foggyness;             // Foggyness 0..1
    float sandstorm;             // Sandstorm 0..1
    float underWater;            // UnderWaterness 0..1
    float tunnel;                // InTunnelness 0..1
    float wind;                  // Wind 0..1.5
    bool  lightning;             // LightningFlash frame ini
};

bool Init();                     // false kalau simbol inti tidak lengkap
void Read(Now* out);             // thread game

} // namespace iris::game::weather
