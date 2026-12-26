// light.h - matematika lampu titik (murni, tanpa GL & game; diuji di host). Lihat POINTLIGHTS.md.
// Intensitas: game memberi jangkauan R (m) & warna 0..1 tiap lampu (CPointLights::AddLight). Jangkauan game dibaca
// sebagai jarak tempat cahaya lampu tinggal EdgeLux: I = EdgeLux x R^2 x kecerahan (cd), lalu hukum kuadrat terbalik
// E = I / d^2 berlaku penuh. Ledakan & kilatan senjata diberi pengali (sangat terang sesaat). Fotometri nyata
// (lampu kendaraan, sorot) memberi intensitas acuan langsung (cd).
#pragma once

namespace iris::light {

constexpr int kMaxLights  = 32;     // per frame (UBO CoreLights)
constexpr int kMaxCand    = 320;    // calon per frame sebelum dipilih
constexpr int kMaxShadows = 8;      // lampu berbayangan kubus

// kelas lampu dari SUMBER di game (game/lights: fungsi pemanggil AddLight), bukan dari nama
enum Class { LAMP, FIRE, EXPLOSION, MUZZLE, PROJECTILE, TRAFFIC, VEHICLE, SCRIPT, OTHER, CLASS_COUNT };
const char* ClassName(int cls);

// bentuk sumber berukuran: bola, tabung (neon/TL), panel satu sisi (papan, jendela), sorot
enum Shape { SHAPE_SPHERE = 0, SHAPE_TUBE = 1, SHAPE_PANEL = 2, SHAPE_SPOT = 3 };
// profil intensitas sorot (relatif I0), sumber = cakram menghadap arah sorot:
//  CONE    smoothstep(cos luar, cos dalam, cos theta), spot = (cos dalam, cos luar, -)
//  STREET  lampu jalan "batwing" menghadap bawah: min(1/cos^3, puncak) x kerucut; I0 = intensitas ke bawah (nadir)
//  LOWBEAM lampu dekat kendaraan (bentuk ECE R112): potongan 0.57 derajat di bawah horizon, sebar +-19 derajat
//  SIGNAL  lampu isyarat kendaraan (posisi belakang & rem, ECE R7): berkas sempit mendatar (samping sigma 11, tegak
//          sigma 6 derajat) + pendar lemah ke segala arah di depan lensa; spot = (-, -, pendar relatif I0)
enum SpotProf { SPOT_CONE = 0, SPOT_STREET = 1, SPOT_LOWBEAM = 2, SPOT_SIGNAL = 3 };

// UBO "CoreLights" (std140, urutan = physics.glsl)
struct UBO
{
    float pos[kMaxLights][4];     // xyz posisi relatif kamera (m), w = R^2 jangkauan potong
    float col[kMaxLights][4];     // rgb intensitas (cd, linear; shader mengalikan pre-exposure), w = indeks kubus (-1 tanpa)
    float shd[kMaxLights][4];     // x near, y far peta bayangan, z jari-jari sumber (m), w cadangan
    float axis[kMaxLights][4];    // xyz: tabung = setengah panjang (vektor dunia, m), panel/sorot = normal depan; w = Shape
    float spotU[kMaxLights][4];   // sorot: xyz arah "atas" berkas, w = SpotProf
    float spotP[kMaxLights][4];   // sorot: x cos dalam, y cos luar, z puncak (STREET) / pendar (SIGNAL), w cadangan
    float info[4];                // x jumlah lampu, y sisi muka kubus, z 1/sisi, w cadangan
};

// masukan satu lampu. size <= 0: jari-jari bawaan per kelas, bola. axis: tabung = setengah panjang (m), panel =
// normal depan. Sorot: axis = arah, up = "atas" berkas, prof & spot. cd > 0: intensitas acuan langsung; kelvin > 0:
// warna benda hitam. boost: lampu kendaraan pemain (selalu terpilih).
struct Input { float pos[3]; float rgb[3]; float range; int cls; const void* ignore; int src; int shape; float size; float axis[3];
               float up[3]; int prof; float spot[3]; float cd; float kelvin; bool boost; };
struct Light { float pos[3]; float color[3]; float intensity; float range, cut, srcRadius; float importance; int cls; const void* ignore; int src;
               int shape; float axis[3]; float up[3]; int prof; float spot[3]; };
struct Params { float edgeLux, minLux; float mult[CLASS_COUNT]; };

bool  Make(const Input& in, const Params& p, const float camPos[3], Light& out);   // intensitas, warna, jangkauan potong
int   Select(Light* l, int n, int maxOut);                                         // urut kepentingan, potong
void  FaceMatrix(const float lp[3], int face, float n, float f, float vp[16]);     // muka kubus GL (+X,-X,+Y,-Y,+Z,-Z)
bool  SphereInFace(const float lp[3], int face, const float c[3], float r);
// muka kubus (piramida sampai far) seluruhnya di belakang bidang kamera: tidak ada titik terlihat yang membacanya
bool  FaceBehindCamera(const float lp[3], int face, float far, const float camPos[3], const float camFwd[3]);
// sorot: intensitas relatif ke arah l (satuan, dari lampu), sudut setengah kerucut pembatas (rad), muka / bola di
// berkas, sudut ruang efektif (integral profil, sr), sudut luar (derajat) -> spot
float SpotProfile(int prof, const float spot[3], const float D[3], const float U[3], const float l[3]);
float SpotBoundAngle(int prof, const float spot[3]);
bool  FaceInCone(int face, const float D[3], float halfAngle);
bool  SphereInCone(const float lp[3], const float D[3], float halfAngle, const float c[3], float r);
float SpotOmega(int prof, const float spot[3]);
void  SpotFromAngles(int prof, float outerDeg, float spot[3]);
void  Pack(const Light* l, int n, const int* shadowLayer, const float camPos[3], int res, float nearZ, float shadowRange, UBO& u);
// bayangan kubus terlihat dengan eksposur saat ini? (skyLux = iluminansi difus langit horizontal di luar ruangan,
// 0 di interior; exposure = pre-exposure WorldState; minContrast <= 0 -> selalu)
bool  ShadowVisible(const Light& l, float skyLux, float exposure, float minContrast);
// jari-jari sumber lampu 2dfx dari ukuran corona (m): corona x k, dibatasi 0.02..1.5
float RadiusFromCorona(float corona, float k);

} // namespace iris::light
