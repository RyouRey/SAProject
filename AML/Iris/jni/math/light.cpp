// light.cpp - lihat light.h
#include "math/light.h"
#include "math/skyobj.h"
#include <math.h>
#include <string.h>

namespace iris::light {

const char* ClassName(int c)
{
    static const char* const k[CLASS_COUNT] = { "lampu 2dfx", "api", "ledakan", "kilatan senjata", "proyektil/suar",
                                                "lampu lalu lintas", "kendaraan", "skrip", "lain" };
    return c >= 0 && c < CLASS_COUNT ? k[c] : "?";
}

static float ToLin(float c) { c = c < 0.0f ? 0.0f : c; return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }

// ================================================================== lampu sorot (profil sama persis dengan physics.glsl)
static float Smooth(float e0, float e1, float x) { float t = (x - e0) / (e1 - e0); t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t; return t * t * (3.0f - 2.0f * t); }
static float Dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// lampu dekat (low beam): sudut dalam tangen terhadap sumbu. Potongan (cutoff) 0.57 derajat di bawah horizon,
// titik terang 2 derajat di bawah horizon, sebar samping +-19 derajat (tangen 0.35, 1/e), cahaya silau di atas potongan 2%.
// 15000 cd puncak -> ~1050 lumen dalam berkas (halogen/LED low beam 700-1500 lm).
static const float kLB_SigX = 0.35f, kLB_Y0 = -0.035f, kLB_Yc = -0.01f, kLB_SigV = 0.10f, kLB_SigC = 0.008f, kLB_Glare = 0.02f;

// lampu isyarat: 1 / (2 sin^2 sigma), sigma samping 11 & tegak 6 derajat. Di 15 derajat ke bawah (tepi medan ECE R7)
// tinggal ~4%, jadi jalan di belakang mobil hampir tidak kena berkas.
static const float kSG_H = 13.733f, kSG_V = 45.761f;

float SpotProfile(int prof, const float sp[3], const float D[3], const float U[3], const float l[3])
{
    float c = Dot3(l, D);
    if(prof == SPOT_SIGNAL)
    {
        if(c <= 0.0f) return 0.0f;
        float R[3] = { D[1] * U[2] - D[2] * U[1], D[2] * U[0] - D[0] * U[2], D[0] * U[1] - D[1] * U[0] };
        float x = Dot3(l, R), y = Dot3(l, U);
        float b = expf(-(x * x * kSG_H + y * y * kSG_V));
        return b + (1.0f - b) * sp[2] * c;
    }
    if(prof == SPOT_LOWBEAM)
    {
        if(c <= 0.05f) return 0.0f;
        float R[3] = { D[1] * U[2] - D[2] * U[1], D[2] * U[0] - D[0] * U[2], D[0] * U[1] - D[1] * U[0] };
        float x = Dot3(l, R) / c, y = Dot3(l, U) / c;
        float h = expf(-(x / kLB_SigX) * (x / kLB_SigX));
        float v;
        if(y < kLB_Y0) { float t = (y - kLB_Y0) / kLB_SigV; v = expf(-t * t); }
        else if(y <= kLB_Yc) v = 1.0f;
        else { float t = (y - kLB_Yc) / kLB_SigC; v = fmaxf(expf(-t * t), kLB_Glare * (1.0f - Smooth(0.05f, 0.25f, y))); }
        return h * v;
    }
    float m = Smooth(sp[1], sp[0], c);
    if(prof == SPOT_STREET && m > 0.0f) m *= fminf(1.0f / fmaxf(c * c * c, 1e-6f), sp[2]);
    return m;
}

float SpotBoundAngle(int prof, const float sp[3])
{
    if(prof == SPOT_SIGNAL) return 1.5707964f;               // pendar sampai bidang lensa
    if(prof == SPOT_LOWBEAM) return 50.0f * 0.0174532925f;   // f < 1e-4 di luar (samping 47, bawah 19 derajat)
    float c = sp[1] < -1.0f ? -1.0f : sp[1] > 1.0f ? 1.0f : sp[1];
    return acosf(c);
}

// muka kubus = piramida 90 derajat (sudut ke pojok 54.74 derajat dari sumbu muka)
bool FaceInCone(int face, const float D[3], float half)
{
    static const float kF[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    float a = acosf(fmaxf(-1.0f, fminf(1.0f, Dot3(kF[face], D))));
    return a < half + 0.9553166f + 1e-3f;
}

bool SphereInCone(const float lp[3], const float D[3], float half, const float c[3], float r)
{
    float v[3] = { c[0] - lp[0], c[1] - lp[1], c[2] - lp[2] };
    float d2 = Dot3(v, v);
    if(d2 <= r * r) return true;
    float d = sqrtf(d2);
    float ang = acosf(fmaxf(-1.0f, fminf(1.0f, Dot3(v, D) / d)));
    float spread = asinf(fminf(1.0f, r / d));                // sudut yang ditempati bola dilihat dari lampu
    return ang - spread < half;
}

float SpotOmega(int prof, const float sp[3])
{
    struct Memo { int prof; float sp[3]; float om; };
    static Memo memo[16]; static int nMemo = 0;
    for(int i = 0; i < nMemo; ++i)
        if(memo[i].prof == prof && memo[i].sp[0] == sp[0] && memo[i].sp[1] == sp[1] && memo[i].sp[2] == sp[2]) return memo[i].om;
    const float D[3] = { 0, 0, 1 }, U[3] = { 0, 1, 0 };
    double om = 0.0;
    const int NT = 720, NP = prof == SPOT_LOWBEAM || prof == SPOT_SIGNAL ? 360 : 1;
    const double dt = (3.14159265358979 * 0.5) / NT;
    for(int i = 0; i < NT; ++i)
    {
        double th = (i + 0.5) * dt, st = sin(th), ct = cos(th);
        double ring = 0.0;
        for(int j = 0; j < NP; ++j)
        {
            double ph = (j + 0.5) * (2.0 * 3.14159265358979 / NP);
            float l[3] = { (float)(st * cos(ph)), (float)(st * sin(ph)), (float)ct };
            ring += SpotProfile(prof, sp, D, U, l);
        }
        om += ring / NP * 2.0 * 3.14159265358979 * st * dt;
    }
    if(nMemo < 16) { Memo& m = memo[nMemo++]; m.prof = prof; memcpy(m.sp, sp, sizeof(m.sp)); m.om = (float)om; }
    return (float)om;
}

void SpotFromAngles(int prof, float outerDeg, float sp[3])
{
    const float k = 0.0174532925f;
    if(prof == SPOT_STREET)
    {
        float o = outerDeg > 0.0f ? outerDeg : 75.0f;
        o = fminf(fmaxf(o, 20.0f), 89.0f);
        sp[0] = cosf((o - 10.0f) * k); sp[1] = cosf(o * k); sp[2] = 3.0f;
        return;
    }
    float o = outerDeg > 0.0f ? outerDeg : 40.0f;
    o = fminf(fmaxf(o, 2.0f), 89.0f);
    sp[0] = cosf(0.7f * o * k); sp[1] = cosf(o * k); sp[2] = 1.0f;
}

bool Make(const Input& in, const Params& P, const float cam[3], Light& o)
{
    float mx = fmaxf(in.rgb[0], fmaxf(in.rgb[1], in.rgb[2]));
    if(!(mx > 1e-4f) || !(in.range > 0.05f)) return false;
    int cls = in.cls >= 0 && in.cls < CLASS_COUNT ? in.cls : OTHER;
    // warna: kroma linear (warna game sRGB), luminans 1; kecerahan game (fade/kedip) = kanal terbesar
    float lin[3] = { ToLin(in.rgb[0] / mx), ToLin(in.rgb[1] / mx), ToLin(in.rgb[2] / mx) };
    float Y = 0.2126f * lin[0] + 0.7152f * lin[1] + 0.0722f * lin[2];
    if(!(Y > 1e-5f)) return false;
    for(int c = 0; c < 3; ++c) { o.color[c] = lin[c] / Y; o.pos[c] = in.pos[c]; }
    if(in.kelvin > 0.0f) skyobj::StarColor(in.kelvin, o.color);      // benda hitam (mis. halogen 3200 K), luminans 1
    float bright = fminf(mx, 4.0f);
    o.range = in.range;
    float cut;
    if(in.cd > 0.0f)
    {
        // fotometri nyata (lampu depan): intensitas acuan langsung, jangkauan potong dari MinLux (maks 150 m)
        o.intensity = in.cd * bright * P.mult[cls];
        cut = fminf(sqrtf(o.intensity / fmaxf(P.minLux, 1e-4f)), 150.0f);
        o.cut = fmaxf(in.range, cut);
    }
    else
    {
        o.intensity = P.edgeLux * in.range * in.range * bright * P.mult[cls];
        // jangkauan potong: di luar ini iluminansi < MinLux (jendela halus ke nol di shader), paling jauh 4 x jangkauan game
        cut = sqrtf(o.intensity / fmaxf(P.minLux, 1e-4f));
        if(in.shape == SHAPE_SPOT && in.prof == SPOT_STREET) cut *= sqrtf(fmaxf(in.spot[2], 1.0f));   // puncak batwing
        o.cut = fmaxf(in.range, fminf(cut, 4.0f * in.range + 10.0f));
    }
    static const float kSrc[CLASS_COUNT] = { 0.05f, 0.40f, 1.50f, 0.05f, 0.10f, 0.10f, 0.10f, 0.10f, 0.10f };
    o.srcRadius = in.size > 0.0f ? fminf(in.size, 3.0f) : kSrc[cls];
    o.shape = SHAPE_SPHERE; o.axis[0] = o.axis[1] = o.axis[2] = 0.0f;
    o.up[0] = o.up[1] = o.up[2] = 0.0f; o.prof = 0; o.spot[0] = o.spot[1] = o.spot[2] = 0.0f;
    float spotGain = 1.0f;                       // kepentingan: intensitas setara bola = I0 x sudut ruang efektif / 4 pi
    if(in.size > 0.0f && in.shape == SHAPE_SPOT)
    {
        float a2 = Dot3(in.axis, in.axis);
        if(a2 > 1e-6f)
        {
            o.shape = SHAPE_SPOT;
            float k = 1.0f / sqrtf(a2);
            for(int c = 0; c < 3; ++c) o.axis[c] = in.axis[c] * k;
            // "atas" berkas tegak lurus arah sorot (Gram-Schmidt); arah sejajar -> sembarang tegak lurus
            float u[3] = { in.up[0], in.up[1], in.up[2] };
            float t = Dot3(u, o.axis);
            for(int c = 0; c < 3; ++c) u[c] -= o.axis[c] * t;
            float ul = sqrtf(Dot3(u, u));
            if(ul < 1e-3f)
            {
                float h[3] = { fabsf(o.axis[2]) < 0.9f ? 0.0f : 1.0f, 0.0f, fabsf(o.axis[2]) < 0.9f ? 1.0f : 0.0f };
                t = Dot3(h, o.axis);
                for(int c = 0; c < 3; ++c) u[c] = h[c] - o.axis[c] * t;
                ul = sqrtf(Dot3(u, u));
            }
            for(int c = 0; c < 3; ++c) o.up[c] = u[c] / ul;
            o.prof = in.prof >= SPOT_CONE && in.prof <= SPOT_SIGNAL ? in.prof : SPOT_CONE;
            memcpy(o.spot, in.spot, sizeof(o.spot));
            if(o.prof != SPOT_LOWBEAM && o.prof != SPOT_SIGNAL && !(o.spot[1] < o.spot[0])) SpotFromAngles(o.prof, 0.0f, o.spot);
            spotGain = SpotOmega(o.prof, o.spot) / (4.0f * 3.14159265f);
        }
    }
    else if(in.size > 0.0f && (in.shape == SHAPE_TUBE || in.shape == SHAPE_PANEL))
    {
        float a2 = in.axis[0] * in.axis[0] + in.axis[1] * in.axis[1] + in.axis[2] * in.axis[2];
        if(in.shape == SHAPE_TUBE && a2 > 1e-6f && a2 < 400.0f)
        {
            o.shape = SHAPE_TUBE;
            for(int c = 0; c < 3; ++c) o.axis[c] = in.axis[c];
        }
        else if(in.shape == SHAPE_PANEL && a2 > 1e-6f)
        {
            o.shape = SHAPE_PANEL;
            float k = 1.0f / sqrtf(a2);
            for(int c = 0; c < 3; ++c) o.axis[c] = in.axis[c] * k;
        }
    }
    o.cls = cls;
    o.ignore = in.ignore;
    o.src = in.src;
    float d[3] = { in.pos[0] - cam[0], in.pos[1] - cam[1], in.pos[2] - cam[2] };
    float d2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    // kepentingan: iluminansi lampu di posisi kamera (lampu terang di dekat pemain lebih penting)
    o.importance = (d2 < o.cut * o.cut ? 1.0f : 0.01f) * o.intensity * spotGain / (d2 + 1.0f);
    if(in.boost) o.importance *= 100.0f;          // lampu kendaraan pemain: selalu terpilih (dan berbayangan)
    return true;
}

// Bayangan kubus terlihat? Bayangan = daerah tanpa cahaya lampu ini; terlihat kalau cahaya lampu di jarak
// penerima yang wajar (2 m: penghalang ada di antara lampu & penerima) cukup besar dibanding cahaya lain di daerah
// itu dan di atas satu langkah tampilan. Cahaya lain paling kecil di luar ruangan = teduh langit (setengah iluminansi
// difus langit horizontal). Batas tampilan: radiansi Lambert albedo 0,5 setelah eksposur 0,0005 (sekitar satu
// langkah 8 bit dekat hitam). Siang: lampu rem 120 cd -> 30 lux di 2 m << teduh ~5000 lux -> tanpa bayangan kubus
// (lampunya tetap menerangi); malam: semua lampu lolos.
bool ShadowVisible(const Light& l, float skyLux, float exposure, float minContrast)
{
    if(!(minContrast > 0.0f)) return true;
    float d = fmaxf(2.0f, l.srcRadius);
    float E = l.intensity / (d * d);
    float Eabs = 0.0005f * 3.14159265f / (0.5f * fmaxf(exposure, 1e-12f));
    float Ebg = minContrast * 0.5f * fmaxf(skyLux, 0.0f);
    return E >= fmaxf(Ebg, Eabs);
}

int Select(Light* l, int n, int maxOut)
{
    // urut turun menurut kepentingan lewat indeks (calon bisa ratusan; yang dipindah hanya yang terpilih)
    if(n <= 0) return 0;
    if(n > kMaxCand) n = kMaxCand;
    static int idx[kMaxCand];
    for(int i = 0; i < n; ++i)
    {
        int j = i - 1; float v = l[i].importance;
        while(j >= 0 && l[idx[j]].importance < v) { idx[j + 1] = idx[j]; --j; }
        idx[j + 1] = i;
    }
    int k = n < maxOut ? n : maxOut;
    if(k > kMaxLights) k = kMaxLights;
    static Light tmp[kMaxLights];
    for(int j = 0; j < k; ++j) tmp[j] = l[idx[j]];
    for(int j = 0; j < k; ++j) l[j] = tmp[j];
    return k;
}

// muka kubus mengikuti konvensi GL (arah & vektor atas sama dengan pengambilan sampel samplerCube)
static const float kFaceF[6][3]  = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
static const float kFaceUp[6][3] = { { 0, -1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }, { 0, -1, 0 }, { 0, -1, 0 } };

void FaceMatrix(const float e[3], int face, float n, float f, float vp[16])
{
    const float* F = kFaceF[face]; const float* U = kFaceUp[face];
    float s[3] = { F[1] * U[2] - F[2] * U[1], F[2] * U[0] - F[0] * U[2], F[0] * U[1] - F[1] * U[0] };
    float u[3] = { s[1] * F[2] - s[2] * F[1], s[2] * F[0] - s[0] * F[2], s[0] * F[1] - s[1] * F[0] };
    float V[16] = { s[0], u[0], -F[0], 0, s[1], u[1], -F[1], 0, s[2], u[2], -F[2], 0, 0, 0, 0, 1 };
    V[12] = -(s[0] * e[0] + s[1] * e[1] + s[2] * e[2]);
    V[13] = -(u[0] * e[0] + u[1] * e[1] + u[2] * e[2]);
    V[14] =  (F[0] * e[0] + F[1] * e[1] + F[2] * e[2]);
    float P[16]; memset(P, 0, sizeof(P));
    P[0] = 1.0f; P[5] = 1.0f; P[10] = (f + n) / (n - f); P[11] = -1.0f; P[14] = 2.0f * f * n / (n - f);
    for(int c = 0; c < 4; ++c)
        for(int r = 0; r < 4; ++r)
        {
            float acc = 0.0f;
            for(int k = 0; k < 4; ++k) acc += P[k * 4 + r] * V[c * 4 + k];
            vp[c * 4 + r] = acc;
        }
}

bool SphereInFace(const float lp[3], int face, const float c[3], float r)
{
    float p[3] = { c[0] - lp[0], c[1] - lp[1], c[2] - lp[2] };
    if(p[0] * p[0] + p[1] * p[1] + p[2] * p[2] <= r * r) return true;        // lampu di dalam bola: semua muka
    int ax = face >> 1; float sg = (face & 1) ? -1.0f : 1.0f;
    float m = p[ax] * sg;                                                     // jarak sepanjang sumbu muka
    if(m < -r) return false;
    const float k = r * 1.41421356f;                                          // bidang sisi piramida 90 derajat
    for(int a = 0; a < 3; ++a)
        if(a != ax && fabsf(p[a]) - m > k) return false;
    return true;
}

bool FaceBehindCamera(const float lp[3], int face, float far, const float cam[3], const float fw[3])
{
    const float* F = kFaceF[face]; const float* U = kFaceUp[face];
    float S[3] = { F[1] * U[2] - F[2] * U[1], F[2] * U[0] - F[0] * U[2], F[0] * U[1] - F[1] * U[0] };
    float base = (lp[0] - cam[0]) * fw[0] + (lp[1] - cam[1]) * fw[1] + (lp[2] - cam[2]) * fw[2];
    if(base >= 0.0f) return false;                                   // puncak piramida (posisi lampu) di depan kamera
    for(int a = -1; a <= 1; a += 2)
        for(int b = -1; b <= 1; b += 2)
        {
            float t = 0.0f;
            for(int c = 0; c < 3; ++c) t += far * (F[c] + a * U[c] + b * S[c]) * fw[c];
            if(base + t >= 0.0f) return false;
        }
    return true;
}

void Pack(const Light* l, int n, const int* layer, const float cam[3], int res, float nearZ, float shadowRange, UBO& u)
{
    memset(&u, 0, sizeof(u));
    if(n > kMaxLights) n = kMaxLights;
    for(int i = 0; i < n; ++i)
    {
        for(int c = 0; c < 3; ++c)
        {
            u.pos[i][c] = l[i].pos[c] - cam[c];
            u.col[i][c] = l[i].color[c] * l[i].intensity;
        }
        u.pos[i][3] = l[i].cut * l[i].cut;
        u.col[i][3] = layer && layer[i] >= 0 ? (float)layer[i] : -1.0f;
        u.shd[i][0] = nearZ;
        u.shd[i][1] = fminf(l[i].cut, shadowRange);
        u.shd[i][2] = l[i].srcRadius;
        for(int c = 0; c < 3; ++c) u.axis[i][c] = l[i].axis[c];
        u.axis[i][3] = (float)l[i].shape;
        for(int c = 0; c < 3; ++c) { u.spotU[i][c] = l[i].up[c]; u.spotP[i][c] = l[i].spot[c]; }
        u.spotU[i][3] = (float)l[i].prof;
    }
    u.info[0] = (float)n;
    u.info[1] = (float)res;
    u.info[2] = res > 0 ? 1.0f / (float)res : 0.0f;
}

// ================================================================== jari-jari sumber lampu 2dfx
float RadiusFromCorona(float corona, float k)
{
    float r = corona * k;
    if(!(r > 0.02f)) r = 0.02f;
    return r > 1.5f ? 1.5f : r;
}

} // namespace iris::light
