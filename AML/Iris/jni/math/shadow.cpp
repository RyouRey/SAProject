// shadow.cpp - lihat shadow.h
#include "math/shadow.h"
#include <math.h>
#include <string.h>

namespace iris::shadow {

static float Dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void Cross(const float a[3], const float b[3], float o[3]) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }
static bool Norm(float v[3]) { float l = sqrtf(Dot(v, v)); if(!(l > 1e-9f)) return false; v[0] /= l; v[1] /= l; v[2] /= l; return true; }

int PickLight(const WorldState& w, bool allowMoon, float toLight[3])
{
    // matahari di atas horizon -> matahari; malam: bulan di atas horizon dan bercahaya -> bulan
    float s[3] = { w.sunDir[0], w.sunDir[1], w.sunDir[2] };
    float m[3] = { w.moonDir[0], w.moonDir[1], w.moonDir[2] };
    if(Norm(s) && s[2] > 0.0f && (w.sunIrr[0] + w.sunIrr[1] + w.sunIrr[2]) > 0.0f) { memcpy(toLight, s, sizeof(s)); return 1; }
    if(allowMoon && Norm(m) && m[2] > 0.05f && (w.moonIrr[0] + w.moonIrr[1] + w.moonIrr[2]) > 0.0f) { memcpy(toLight, m, sizeof(m)); return 2; }
    return 0;
}

void Matrices(const float centerIn[3], const float toLight[3], float halfSize, float depthHalf, int res, Mats& o)
{
    memset(&o, 0, sizeof(o));
    float lz[3] = { -toLight[0], -toLight[1], -toLight[2] };          // arah pandang cahaya (dari cahaya ke dunia)
    Norm(lz);
    float ref[3] = { 0.0f, 0.0f, 1.0f };
    if(fabsf(lz[2]) > 0.99f) { ref[0] = 0.0f; ref[1] = 1.0f; ref[2] = 0.0f; }
    float lx[3], ly[3];
    Cross(ref, lz, lx); Norm(lx);
    Cross(lz, lx, ly);  Norm(ly);

    // snap pusat ke kisi texel di bidang cahaya
    float texel = 2.0f * halfSize / (float)(res > 0 ? res : 1);
    float c[3] = { centerIn[0], centerIn[1], centerIn[2] };
    float cx = Dot(lx, c), cy = Dot(ly, c);
    float dx = floorf(cx / texel + 0.5f) * texel - cx, dy = floorf(cy / texel + 0.5f) * texel - cy;
    for(int i = 0; i < 3; ++i) c[i] += lx[i] * dx + ly[i] * dy;

    // clip = (lx.(p-c)/h, ly.(p-c)/h, lz.(p-c)/d, 1); kolom mayor m[col*4+row]
    const float ih = 1.0f / halfSize, id = 1.0f / depthHalf;
    float* M = o.lightVP;
    for(int k = 0; k < 3; ++k) { M[k * 4 + 0] = lx[k] * ih; M[k * 4 + 1] = ly[k] * ih; M[k * 4 + 2] = lz[k] * id; M[k * 4 + 3] = 0.0f; }
    M[12] = -Dot(lx, c) * ih; M[13] = -Dot(ly, c) * ih; M[14] = -Dot(lz, c) * id; M[15] = 1.0f;
    // sampling: uvz = clip * 0.5 + 0.5
    float* S = o.shadowVP;
    for(int col = 0; col < 4; ++col)
    {
        for(int r = 0; r < 3; ++r) S[col * 4 + r] = M[col * 4 + r] * 0.5f + (col == 3 ? 0.5f : 0.0f);
        S[col * 4 + 3] = M[col * 4 + 3];
    }
    memcpy(o.center, c, sizeof(c));
    memcpy(o.lx, lx, sizeof(lx)); memcpy(o.ly, ly, sizeof(ly)); memcpy(o.lz, lz, sizeof(lz));
    o.texelWorld = texel;
}

void Transform(const float m[16], const float p[3], float out[3])
{
    for(int r = 0; r < 3; ++r) out[r] = m[0 * 4 + r] * p[0] + m[1 * 4 + r] * p[1] + m[2 * 4 + r] * p[2] + m[3 * 4 + r];
}

// uv = A p + b untuk kedua cascade; A_k = D A_0 (sumbu cahaya sama, hanya skala per sumbu) ->
// D_i = (baris_i A_k . baris_i A_0) / |baris_i A_0|^2 (proyeksi: tahan perubahan arah cahaya yang sangat kecil
// di antara frame saat cascade jauh diperbarui bergiliran).
// Offset DIJANGKAR di pusat cascade k: relasi tepat di pusat itu, sehingga galat akibat arah cahaya yang sudah
// bergeser (matahari bergerak tiap frame, cascade k digambar 1-3 frame lalu) = sudut x jarak ke pusat cascade
// (<= ~100 m), bukan sudut x jarak ke titik nol dunia (~3000 m di kota). Offset = b_k - D b_0 (dijangkar di nol)
// -> bayangan cascade tengah/jauh bergeser ~0.4 m bolak-balik tiap frame dengan Stagger=1 (= "kedip").
void CascadeRelation(const Mats& m0, const Mats& mk, float scale[3], float off[3])
{
    const float* A0 = m0.shadowVP; const float* Ak = mk.shadowVP;
    const float* q = mk.center;
    for(int r = 0; r < 3; ++r)
    {
        float d00 = 0.0f, dk0 = 0.0f;
        for(int c = 0; c < 3; ++c) { d00 += A0[c * 4 + r] * A0[c * 4 + r]; dk0 += Ak[c * 4 + r] * A0[c * 4 + r]; }
        scale[r] = d00 > 0.0f ? dk0 / d00 : 1.0f;
        // uv_k(q) - D uv_0(q), dihitung relatif terhadap q (presisi float tetap baik di koordinat dunia besar)
        float uk = Ak[12 + r], u0 = A0[12 + r];
        for(int c = 0; c < 3; ++c) { uk += Ak[c * 4 + r] * q[c]; u0 += A0[c * 4 + r] * q[c]; }
        off[r] = uk - scale[r] * u0;
    }
}

float CascadeRadius(const Layout& l, int k)
{
    if(l.cascades <= 1) return l.radius;
    float r = l.nearRadius;
    for(int i = 0; i < k; ++i) r *= l.ratio;
    return r;
}

float CascadeDepth(const Layout& l, int k)
{
    float r = CascadeRadius(l, k) * 1.5f;
    return l.depthRange > r ? l.depthRange : r;
}

unsigned CascadeSchedule(uint64_t tick, int n, bool stagger, unsigned validMask)
{
    unsigned m = 1u;
    for(int k = 1; k < n; ++k)
    {
        bool due = !stagger;
        if(stagger)
        {
            if(k == 1) due = (tick & 1) == 0;            // frame 0, 2, 4, ...
            else       due = (tick & 3) == 1;            // frame 1, 5, 9, ... (tidak bersamaan dengan cascade tengah)
        }
        if(due || !(validMask & (1u << k))) m |= 1u << k;
    }
    return m;
}

} // namespace iris::shadow
