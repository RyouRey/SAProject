// noise.h - tekstur derau buatan sendiri (murni, tanpa GL): dibuat sekali di thread latar saat game dibuka.
#pragma once
#include <stdint.h>

namespace iris::dx {

constexpr int kShapeN = 64;      // derau 3D awan: kShapeN^3 x RG8 (r gumpalan, g rincian), berulang
constexpr int kNoiseN = 256;     // derau 2D RGBA8 (r genangan & noda, g sel busa, b acak, a halus), berulang
constexpr int kWaveN  = 256;     // ombak RGBA8 (rg kemiringan, b tinggi, a kaustik), berulang

void MakeShape(uint8_t* rg);     // kShapeN^3 * 2 byte
void MakeNoise(uint8_t* rgba);   // kNoiseN^2 * 4
void MakeWaves(uint8_t* rgba);   // kWaveN^2 * 4

} // namespace iris::dx
