// light.cpp - lihat light.h
#include "math/light.h"
#include <math.h>
#include <string.h>

namespace iris::light {

const char* ClassName(int c)
{
    static const char* const k[CLASS_COUNT] = { "lampu 2dfx", "api", "ledakan", "kilatan senjata", "proyektil/suar",
                                                "lampu lalu lintas", "kendaraan", "skrip", "lain" };
    return c >= 0 && c < CLASS_COUNT ? k[c] : "?";
}

static float Dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

void Kelvin(float k, float o[3])
{
    // pendekatan T. Helland untuk 1000..12000 K
    const float t = fminf(fmaxf(k, 1000.0f), 12000.0f) / 100.0f;
    float r = t <= 66.0f ? 255.0f : 329.698727f * powf(t - 60.0f, -0.1332047592f);
    float g = t <= 66.0f ? 99.4708025861f * logf(t) - 161.1195681661f : 288.1221695283f * powf(t - 60.0f, -0.0755148492f);
    float b = t >= 66.0f ? 255.0f : t <= 19.0f ? 0.0f : 138.5177312231f * logf(t - 10.0f) - 305.0447927307f;
    o[0] = fminf(fmaxf(r, 0.0f), 255.0f) / 255.0f; o[1] = fminf(fmaxf(g, 0.0f), 255.0f) / 255.0f; o[2] = fminf(fmaxf(b, 0.0f), 255.0f) / 255.0f;
}

float LampCandela(float range, float height, const float rgb[3], float* maxCut, float* soft)
{
    const float r2 = range * range;
    float cd, cut;
    if(height <= 0.0f)       { cd = 2.5f * r2; cut = 22.0f; *soft = 1.0f; }                               // tinggi tidak diketahui
    else if(height > 24.0f)  { cd = 2.0f * r2; cut = 36.0f; *soft = 2.0f; }                               // lampu atap gedung & cerobong
    else
    {
        cd = fminf(fmaxf(22.0f * height * height, 0.3f * r2), 2600.0f); cut = fminf(3.5f * height + 6.0f, 45.0f);
        *soft = fminf(0.35f * height, 3.0f);         // dinding & tiang tepat di sebelah lampunya tidak terbakar putih
    }
    // warna pekat (merah, hijau) memancarkan lebih sedikit terang daripada putih
    const float mx = fmaxf(rgb[0], fmaxf(rgb[1], rgb[2])), luma = mx > 1e-4f ? (rgb[0] * 0.299f + rgb[1] * 0.587f + rgb[2] * 0.114f) / mx : 1.0f;
    *maxCut = fmaxf(cut, range);
    return cd * (0.35f + 0.65f * luma);
}

bool Make(const Input& in, const Params& P, const float cam[3], Light& o)
{
    const float mx = fmaxf(in.rgb[0], fmaxf(in.rgb[1], in.rgb[2]));
    if(!(mx > 1e-4f) || !(in.range > 0.05f)) return false;
    const int cls = in.cls >= 0 && in.cls < CLASS_COUNT ? in.cls : OTHER;
    // warna game dinormalkan ke kanal terbesar; kecerahan (pudar / kedip) masuk ke kekuatan
    for(int c = 0; c < 3; ++c) { o.color[c] = fmaxf(in.rgb[c], 0.0f) / mx; o.pos[c] = in.pos[c]; }
    if(in.kelvin > 0.0f) Kelvin(in.kelvin, o.color);
    else if(cls == LAMP) for(int c = 0; c < 3; ++c) o.color[c] += (1.0f - o.color[c]) * 0.22f;      // warna lampu game pekat: mata menyesuaikan sebagian
    const float bright = fminf(mx, 4.0f);
    o.intensity = (in.cd > 0.0f ? in.cd : P.edgeLux * in.range * in.range * P.mult[cls]) * bright;
    // jangkauan: sampai cahayanya hampir tidak terlihat (habis halus di shader)
    const float reach = sqrtf(o.intensity * P.lux / 0.04f);
    o.cut = in.cd > 0.0f ? fminf(reach, in.maxCut > 0.0f ? in.maxCut : 70.0f) : fminf(fmaxf(reach, in.range), 3.0f * in.range + 8.0f);
    if(!(o.cut > 0.3f)) return false;                        // siang: lampu kecil tidak terlihat sama sekali
    o.kind = SPHERE; o.dir[0] = o.dir[1] = o.dir[2] = 0.0f; o.cosIn = 1.0f; o.cosOut = 0.0f;
    static const float kSrc[CLASS_COUNT] = { 0.10f, 0.40f, 1.50f, 0.10f, 0.10f, 0.10f, 0.10f, 0.10f, 0.10f };
    o.size = in.size > 0.0f ? fminf(in.size, 5.0f) : kSrc[cls];
    float gain = 1.0f;
    const float a2 = Dot3(in.dir, in.dir);
    if(in.kind != SPHERE && a2 > 1e-6f)
    {
        const float k = 1.0f / sqrtf(a2);
        for(int c = 0; c < 3; ++c) o.dir[c] = in.dir[c] * k;
        o.kind = in.kind;
        o.cosIn = in.cosIn; o.cosOut = fminf(in.cosOut, in.cosIn - 1e-3f);
        gain = in.kind == HEADLIGHT ? 0.06f : 0.5f * (1.0f - 0.5f * (o.cosIn + o.cosOut));     // bagian ruang yang disinari
    }
    o.cls = cls; o.ignore = in.ignore; o.src = in.src;
    const float d[3] = { in.pos[0] - cam[0], in.pos[1] - cam[1], in.pos[2] - cam[2] };
    const float d2 = Dot3(d, d);
    // kepentingan: terangnya di tempat kamera (lampu terang di dekat pemain didahulukan)
    o.importance = (d2 < o.cut * o.cut ? 1.0f : 0.02f) * o.intensity * gain / (d2 + 1.0f);
    if(in.boost) o.importance *= 100.0f;                     // lampu kendaraan pemain: selalu terpilih
    return true;
}

int Select(Light* l, int n, int maxOut)
{
    if(n <= 0) return 0;
    if(n > kMaxCand) n = kMaxCand;
    static int idx[kMaxCand];
    for(int i = 0; i < n; ++i)
    {
        int j = i - 1; const float v = l[i].importance;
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

bool Tiles(const float c[3], float r, const ViewInfo& v, int t[4])
{
    const float x = Dot3(c, v.right), y = Dot3(c, v.up), z = Dot3(c, v.at);
    if(z + r <= v.nearZ) return false;
    float x0 = -1.0f, x1 = 1.0f, y0 = -1.0f, y1 = 1.0f;
    if(z - r > v.nearZ)
    {
        const float a = z - r, b = z + r;
        x0 = (x - r) / (x - r < 0.0f ? a : b) / v.tanX; x1 = (x + r) / (x + r > 0.0f ? a : b) / v.tanX;
        y0 = (y - r) / (y - r < 0.0f ? a : b) / v.tanY; y1 = (y + r) / (y + r > 0.0f ? a : b) / v.tanY;
    }
    if(x1 < -1.0f || x0 > 1.0f || y1 < -1.0f || y0 > 1.0f) return false;
    const auto tile = [](float q, int m) { int k = (int)floorf((q * 0.5f + 0.5f) * (float)m); return k < 0 ? 0 : k >= m ? m - 1 : k; };
    t[0] = tile(x0, kTilesX); t[1] = tile(y0, kTilesY); t[2] = tile(x1, kTilesX); t[3] = tile(y1, kTilesY);
    return true;
}

void Pack(const Light* l, int n, const ViewInfo& v, float lux, UBO& u)
{
    memset(&u, 0, sizeof(u));
    if(n > kMaxLights) n = kMaxLights;
    for(int i = 0; i < n; ++i)
    {
        float c[3], r = l[i].cut;
        for(int k = 0; k < 3; ++k)
        {
            u.pos[i][k] = l[i].pos[k] - v.pos[k];
            u.col[i][k] = l[i].color[k] * l[i].intensity * lux;
            u.dir[i][k] = l[i].dir[k];
            c[k] = u.pos[i][k];
        }
        u.pos[i][3] = 1.0f / (r * r);
        u.col[i][3] = l[i].size * l[i].size + 0.01f;
        u.dir[i][3] = (float)l[i].kind;
        u.cone[i][0] = l[i].cosOut; u.cone[i][1] = 1.0f / fmaxf(l[i].cosIn - l[i].cosOut, 1e-3f);
        // sorot sempit: bola pembatas hanya di sekitar berkasnya
        if(l[i].kind == HEADLIGHT || (l[i].kind == CONE && l[i].cosOut > 0.80f))
        {
            for(int k = 0; k < 3; ++k) c[k] += l[i].dir[k] * r * 0.55f;
            r *= 0.66f;
        }
        int t[4];
        if(!Tiles(c, r, v, t)) continue;
        for(int ty = t[1]; ty <= t[3]; ++ty) for(int tx = t[0]; tx <= t[2]; ++tx) u.mask[ty * kTilesX + tx] |= 1u << i;
    }
    u.info[0] = (float)n;
}

float RadiusFromCorona(float corona, float k)
{
    const float r = corona * k;
    return r > 0.05f ? fminf(r, 1.5f) : 0.05f;
}

} // namespace iris::light
