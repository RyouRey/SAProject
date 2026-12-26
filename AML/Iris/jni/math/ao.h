// ao.h - bagian murni GTAO (tanpa game/GL): matriks titik -> peta AO kamera mana pun (reproyeksi riwayat), kedalaman
// buffer -> jarak linear, potong adegan.
// Proyeksi game (RWMBR/SDK/driver/mbr/baintogl.cpp, _rwOpenGLCameraBeginUpdate):
//   view: x = -right.(p - pos), y = up.(p - pos), z = -at.(p - pos)
//   proj: glFrustum(-vw.x n, vw.x n, -vw.y n, vw.y n, n, f)  -> ndc.x = x / (vw.x d), d = at.(p - pos)
//   depth buffer z = 0.5 + 0.5 ((f + n) / (f - n) - 2 f n / ((f - n) d))  ->  d = n f / (f - z (f - n))
#pragma once

namespace iris::ao {

struct Camera
{
    bool   valid;
    double pos[3];
    double sr[3];          // kanan layar di dunia (= -RwFrame.right)
    double up[3];
    double at[3];          // arah pandang
    float  vw[2];          // view window
};

void  ViewBasis(const Camera& c, double B[9]);           // baris: sr, up, at
// matriks kolom (GL) dari (titik dunia - base) dikali basis B (nullptr = identitas) ke q = (uv.x d, uv.y d, d, d)
// di peta kamera m
void  MapMatrix(const Camera& m, const double base[3], const double* B, float out[16]);
float LinearDepth(float zw, float n, float f);
bool  CameraCut(const Camera& a, const Camera& b);       // > 8 m, > ~45 derajat, atau zoom mendadak dalam satu frame

} // namespace iris::ao
