// light.h - matematika lampu (murni, tanpa GL & game). Intensitas: game memberi jangkauan R (m) & warna tiap lampu
// (CPointLights::AddLight); jangkauan itu dibaca sebagai jarak tempat cahayanya tinggal EdgeLux: I = EdgeLux x R^2 x kecerahan (cd),
// lalu E = I / d^2. Lampu kendaraan & sorot memakai angka cd langsung. Hasilnya dikali eksposur mata (dx/world).
#pragma once
#include <stdint.h>

namespace iris::light {

constexpr int kMaxLights = 32;      // per frame (blok DXLights)
constexpr int kMaxCand   = 320;     // calon per frame sebelum dipilih
constexpr int kTilesX = 12, kTilesY = 8;

// kelas lampu dari SUMBER di game (game/lights: fungsi pemanggil AddLight)
enum Class { LAMP, FIRE, EXPLOSION, MUZZLE, PROJECTILE, TRAFFIC, VEHICLE, SCRIPT, OTHER, CLASS_COUNT };
const char* ClassName(int cls);

enum Kind { SPHERE = 0, CONE = 1, HEADLIGHT = 2 };     // bola, sorot kerucut, lampu depan (lebar, dipotong di garis mendatar)

// blok "DXLights" (std140, urutan = shader/lights.glsl)
struct UBO
{
    float    pos[kMaxLights][4];    // xyz relatif kamera (m), w 1 / jangkauan^2
    float    col[kMaxLights][4];    // rgb kekuatan (satuan layar x m^2), w jari-jari sumber^2
    float    dir[kMaxLights][4];    // xyz arah sorot, w Kind
    float    cone[kMaxLights][4];   // x cos luar, y 1 / (cos dalam - cos luar)
    uint32_t mask[kTilesX * kTilesY];   // lampu yang menyentuh tiap petak layar
    float    info[4];               // x jumlah
};
static_assert(sizeof(UBO) == (4 * kMaxLights + kTilesX * kTilesY / 4 + 1) * 16, "DXLights std140");

struct Input { float pos[3], rgb[3], range; int cls; const void* ignore; int src; int kind; float size; float dir[3];
               float cosIn, cosOut; float cd; float kelvin; bool boost; float maxCut; };   // cd > 0: langsung (tanpa pengali kelas); maxCut 0 = 70 m
struct Light { float pos[3], color[3], intensity, cut, size, importance; int cls; const void* ignore; int src; int kind; float dir[3];
               float cosIn, cosOut; };
struct Params { float edgeLux; float mult[CLASS_COUNT]; float lux; };          // lux -> satuan layar

// lampu 2dfx (tiang lampu, teras, lampu taman). Game hanya memberi jangkauan 12 m untuk hampir semuanya, jadi kekuatannya dihitung
// dari tingginya di atas tanah: ~20 lux tepat di bawahnya seperti lampu jalan sungguhan, tiang tinggi = lampu lebih kuat (cd)
// maxCut = batas jangkauan, soft = jari-jari pelunak di dekat lampu (m)
float LampCandela(float range, float height, const float rgb[3], float* maxCut, float* soft);
bool  Make(const Input& in, const Params& p, const float camPos[3], Light& out);
int   Select(Light* l, int n, int maxOut);                                     // urut kepentingan, potong
struct ViewInfo { float pos[3], right[3], up[3], at[3], tanX, tanY, nearZ; };
// petak layar yang disentuh bola (c relatif kamera, r m): t = x0 y0 x1 y1; false = di luar layar
bool  Tiles(const float c[3], float r, const ViewInfo& v, int t[4]);
void  Pack(const Light* l, int n, const ViewInfo& v, float lux, UBO& u);       // + daftar lampu per petak layar
void  Kelvin(float k, float rgb[3]);                                           // warna benda hitam, kanal terbesar 1 (sRGB)
float RadiusFromCorona(float corona, float k);                                 // jari-jari sumber dari ukuran corona (m)

} // namespace iris::light
