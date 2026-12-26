// water_dive.glsl - air dilihat dari dalam (WATER.md), dipakai water_under & water_shafts
#include "water_common.glsl"
uniform vec4 uDive;         // x kekuatan berkas matahari (1 = fisika), y tinggi dasar di bawah kamera (m, < -1000 tidak diketahui), zw geseran pola berkas besar (petak)

const float N_WATER = 1.333, G_SUN = 0.5, G_SKY = 0.35;
const float BACK_SUN = 0.0219, BACK_SKY = 0.0341;           // fase di arah balik (cos -0,7) = acuan warna tubuh air dari atas

vec3 gK, gS, gEd, gEs, gLw;     // serapan & hamburan per m, cahaya langsung & langit di permukaan, arah ke cahaya di dalam air
float gMss, gB;

// integral 0..S dari e^(-b - a s)
vec3 seg(vec3 a, vec3 b, float S)
{
    vec3 x = a * S, e = exp(-b);
    a += vec3(lessThan(abs(a), vec3(1e-6))) * 1e-6;
    return mix((e - exp(-b - x)) / a, e * S * (1.0 - 0.5 * x), lessThan(abs(x), vec3(1e-3)));
}
// cahaya yang dihamburkan air ke mata sepanjang S meter ke arah v, mulai di kedalaman d0. W = bagian cahaya langsung yang sampai
vec3 glow(float d0, vec3 v, float S, float W)
{
    vec3 a = gEd * (float(physPhaseHG(dot(v, gLw), G_SUN)) / BACK_SUN * W) * seg(gK * (1.0 - v.z / gLw.z), gK * (d0 / gLw.z), S);
    return gS * (a + gEs * (float(physPhaseHG(v.z, G_SKY)) / BACK_SKY) * seg(gK * (1.0 - 1.2 * v.z), gK * (1.2 * d0), S));
}
// air di kamera & cahaya yang masuk ke dalamnya. l = arah ke cahaya utama (matahari / bulan), Sn = kekuatannya
void medium(PhysLights L, out vec3 l, out vec3 Sn)
{
    bool pool = uBody.x > 2.5; float open = pool ? 0.0 : clamp(uBody.x - 1.0, 0.0, 1.0);
    gK = (pool ? WATER_K_POOL : mix(WATER_K_INLAND, WATER_K_SEA, open)) * uOpt.z;
    gS = gK * (pool ? WATER_R_POOL : mix(WATER_R_INLAND, PHYS_WATER_BODY, open)) * (2.0 * PHYS_INV_PI);
    gB = pool ? WATER_B_POOL : mix(WATER_B_INLAND, WATER_B_SEA, open);
    gMss = uOpt.x * (pool ? 0.12 : mix(0.35, 1.0, open));
    bool sunny = L.sun.g * L.sunDir.z >= L.moon.g * L.moonDir.z; l = sunny ? L.sunDir : L.moonDir; Sn = sunny ? L.sun : L.moon;
    gLw = vec3(l.xy / N_WATER, sqrt(1.0 - (1.0 - l.z * l.z) / (N_WATER * N_WATER)));
    gEd = Sn * max(l.z, 0.0); gEs = vec3(L.sky) + 1e-7;
}
// jarak ke permukaan air di atas kepala ke arah v (1e5 = tidak ada), s = permukaannya di sana
float topDist(vec2 uv, vec3 v, out vec4 s)
{
    s = surfaceAt(uv); float t = -1.0;
    if(s.w > 0.0 && v.z > dot(s.yz, v.xy)) t = (s.x - uCam.z) / (abs(v.z) < 2e-4 ? 2e-4 : v.z);
    if(t > 0.0) return t;
    if(v.z <= 0.0) return 1.0e5;
    s = vec4(uLens.x, 0.0, 0.0, uBody.x);                                   // di luar jarak gambar / menempel di lensa
    return max(uLens.x - uCam.z, 0.01) / max(v.z, 1e-3);
}
