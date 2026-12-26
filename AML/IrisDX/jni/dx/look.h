// look.h - rupa IrisDX per jam & cuaca (murni, tanpa game/GL): arah & warna matahari/bulan, cahaya sekitar, langit, kabut, awan.
// Palet buatan sendiri: satu tabel hari cerah menurut jam x sifat tiap cuaca (tutupan awan, kelabu, terang, kabut, rona daerah).
#pragma once

namespace iris::dx {

// blok uniform DXFrame (std140, urutan = shader/dx.glsl)
struct FrameUBO
{
    float light[4];      // xyz arah ke cahaya utama, w malam 0..1
    float tint[4];       // rgb warna cahaya, w kekuatan bayangan
    float amb[4];        // rgb cahaya sekitar, w 1 = dunia luar aktif
    float top[4];        // rgb langit atas, w tutupan awan
    float hor[4];        // rgb langit bawah, w kilat
    float sun[4];        // rgb warna matahari (piringan, kilau), w berkas matahari
    float sunDir[4];     // xyz arah matahari, w tampak
    float moonDir[4];    // xyz arah bulan, w bulan & bintang tampak
    float rain[4];       // x hujan, y basah, z genangan, w angin
    float fogCol[4];     // rgb kabut, w kepadatan (1/m)
    float fog[4];        // x awal pudar jauh (m), y 1 / rentang, z penurunan menurut tinggi (1/m), w kamera di dalam air
    float time[4];       // x detik 0..1000, y geser awan (m), z cadangan, w kontras akhir
    float cam[4];        // xyz kamera (m), w terang akhir
    float misc[4];       // x terang air, y kejenuhan
};
static_assert(sizeof(FrameUBO) == 14 * 16, "DXFrame = 14 vec4");

struct LookIn
{
    float  hours;                    // jam game 0..24 (pecahan)
    int    oldWeather, newWeather;   // 0..22
    float  interp;                   // 0..1
    float  rain, wet, puddle, wind;  // 0..1
    float  flash;                    // kilat 0..1
    float  farZ;                     // bidang jauh kamera (m)
    float  cam[3];
    bool   underwater;
    double seconds;                  // waktu nyata berjalan
    double cloudShift;               // m
};
struct LookSet                        // pengaturan pemain, 1 = bawaan
{
    float contrast, gain, saturation;
    float sun, ambient, night, sky, fog, clouds, shadow, rays, water;
};

constexpr double kCloudWrap = 46656.0;     // geser awan berulang tiap jarak ini (kelipatan petak derau shader)
constexpr double kTimeWrap  = 1000.0;

void  SunDirection(float hours, float out[3]);                   // rumus matahari game
void  MoonDirection(float hours, float out[3]);
float NightFactor(float hours);                                  // 0 siang .. 1 malam
float Uncurve(float display, float contrast, float gain);        // warna layar 0..1 -> nilai sebelum kurva akhir
void  Compute(const LookIn& in, const LookSet& set, FrameUBO& out);

} // namespace iris::dx
