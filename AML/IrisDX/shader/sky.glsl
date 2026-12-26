// sky.glsl - langit IrisDX menurut arah: peta langit 192 x 48 dari model atmosfer (jam, cuaca, bulan; math/atmo) + peta awan yang
// diperbarui bergiliran, dan udara di antara kamera & benda. Dipakai latar, pantulan, dan kabut jauh, jadi ketiganya selalu cocok.
#ifndef DX_SKY
#define DX_SKY
layout(binding = 8) uniform mediump sampler2DArray dxClouds;   // 3 peta x 32 lajur (lebar 64 + 2 tepi): rgb akar terang relatif, a tutupan
layout(binding = 9) uniform highp sampler2D dxSkyTex;          // terang langit cerah per cahaya langit 1
layout(binding = 10) uniform mediump sampler2D dxNoise2;       // r derau halus (genangan, bulan), g sel, b acak, a derau
uniform highp vec4 uCloudMix;                                  // x campuran A->B, y 1 = peta sudah berisi, zw lajur pertama peta A & B

// arah -> koordinat peta: azimut (sudut semu berlian, melingkar; panjang d.xy bebas) x tinggi d.z (rapat di cakrawala, 1 = zenit)
highp vec2 dxSkyUV(highp vec3 d)
{
    highp float p = d.x / max(abs(d.x) + abs(d.y), 1e-6), z = clamp(d.z, 0.0, 1.0);
    return vec2((d.y >= 0.0 ? 1.0 - p : 3.0 + p) * 0.25, sqrt(z / (1.0 + sqrt(1.0 - z))));
}
highp vec3 dxSkyDir(highp vec2 uv)
{
    highp float a = fract(uv.x) * 4.0, u = uv.y * uv.y, z = u * (2.0 - u);
    highp vec2 q = a < 1.0 ? vec2(1.0 - a, a) : a < 2.0 ? vec2(1.0 - a, 2.0 - a) : a < 3.0 ? vec2(a - 3.0, 2.0 - a) : vec2(a - 3.0, a - 4.0);
    return vec3(normalize(q) * sqrt(max(1.0 - z * z, 0.0)), z);
}

// langit tanpa awan (tanpa piringan matahari, bulan, bintang) + cahaya kota di cakrawala saat malam + kilat. Isi peta sudah dalam
// warna pandangan mata (dx/dome.cpp); a = kedekatan ke cakrawala: hangat di cakrawala, biru gelap di atas
highp vec3 dxSkyAt(highp vec2 uv)
{
    highp vec4 c = textureLod(dxSkyTex, vec2(uv.x, uv.y * (47.0 / 48.0) + 0.5 / 48.0), 0.0);
    return c.rgb * fxSkyE.w + fxGlow.rgb * (vec3(0.13, 0.17, 0.24) + vec3(0.78, 0.64, 0.50) * c.a) + fxCity.w * vec3(0.30, 0.34, 0.42);
}
// awan: rgb sudah dikali tutupan, a tutupan
highp vec4 dxCloudAt(highp vec2 uv, highp float z)
{
    if(uCloudMix.y < 0.5 || z <= 0.0) return vec4(0.0);
    highp float x = fract(uv.x) * 32.0, l = min(floor(x), 31.0), y = clamp(uv.y, 0.002, 0.998);
    x = ((x - l) * 64.0 + 1.0) * (1.0 / 66.0);
    highp vec4 c = mix(textureLod(dxClouds, vec3(x, y, uCloudMix.z + l), 0.0), textureLod(dxClouds, vec3(x, y, uCloudMix.w + l), 0.0), uCloudMix.x);
    return vec4(c.rgb * c.rgb * (2.0 * fxSunL.w), c.a);
}
highp vec3 dxSkyCloud(highp vec3 d)
{
    highp vec2 uv = dxSkyUV(d);
    highp vec4 c = dxCloudAt(uv, d.z);
    return dxSkyAt(uv) * (1.0 - c.a) + c.rgb;
}

// ---- udara di antara kamera & benda: Rayleigh + kabut / debu cuaca. Warnanya = langit di cakrawala arah itu, jadi benda jauh
// menyatu dengan langit di belakangnya; di sisi matahari ikut hangat.
highp vec3 dxAirLight(highp vec2 uv) { return mix(dxSkyAt(uv), fxSkyE.rgb * (0.70 * DX_INV_PI), fxWallQ.w); }
// cov = bagian piksel yang tertutup benda (c sudah dikali cov)
highp vec3 dxAir(highp vec3 c, highp vec3 V, highp float d, highp float cov)
{
    highp float x = V.z * d * (1.0 / 1200.0), z = clamp(V.z, 0.02, 0.5);
    highp float k = exp(-max(fxCam.z, 0.0) * (1.0 / 1200.0)) * (abs(x) < 1e-3 ? 1.0 - 0.5 * x : (1.0 - exp(-x)) / x);
    highp vec3 T = exp(-(fxAirR.rgb + fxAirM.rgb * k) * d);
    highp vec2 uv = dxSkyUV(vec3(V.xy, z));                    // langit di belakang benda, sedikit di atas cakrawala
    highp vec3 s = dxSkyAt(uv);
    c = c * T + mix(s, fxSkyE.rgb * (0.70 * DX_INV_PI), fxWallQ.w) * (1.0 - T) * (cov * (1.0 - 0.8 * fxGlow.w));
    // batas jarak pandang game: larut ke langit di belakangnya
    highp float f = clamp((d - fxAirR.w) * fxAirM.w, 0.0, 1.0);
    if(f > 0.0)
    {
        highp vec4 cl = dxCloudAt(uv, z);
        c = mix(c, (s * (1.0 - cl.a) + cl.rgb) * cov, f * f * (3.0 - 2.0 * f));
    }
    return c;
}
#endif
