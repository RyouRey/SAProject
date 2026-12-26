// camera.h - kamera RenderWare dunia utama (Scene.m_pRwCamera, libGTASA 2.10). Offset RwCamera dicek dari kode
// RwCameraSetNearClipPlane / RwCameraSetViewWindow: +0x08 RwFrame induk, +0x28 jenis proyeksi (1 = perspektif),
// +0x90 view window (tan setengah sudut), +0xA8 near, +0xAC far, +0xB0 awal kabut. Matriks dunia lewat RwFrameGetLTM.
#pragma once

namespace iris::game::camera {

struct View
{
    bool   valid;
    double sr[3], up[3], at[3], pos[3];  // sumbu kanan layar, atas, depan, posisi (dunia GTA)
    float  vw[2];
    float  nearZ, farZ;
    float  fogZ;                         // awal kabut (RwCamera +0xB0)
};

bool Init();
bool Read(View* out);                // thread game
bool Planes(float* nearZ, float* farZ);   // near/far kamera sekarang (setelah RenderScene menaikkan near)

} // namespace iris::game::camera
