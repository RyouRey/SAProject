// sky.glsl - langit IrisDX: warna langit bersih dihitung langsung (tanpa pita warna), awan dari peta yang diperbarui bergiliran.
// Dipakai latar dunia (sky.fragment), pantulan & kabut jauh (scene.fragment).
#ifndef DX_SKY
#define DX_SKY
layout(binding = 8) uniform mediump sampler2DArray dxClouds;   // peta awan: 3 peta x 32 lajur (lebar 64 + 2 tepi), rgb akar warna, a tutupan
layout(binding = 10) uniform mediump sampler2D dxNoise2;   // r awan tipis / genangan, g sel busa, b acak, a derau halus
uniform highp vec4 uCloudMix;                              // x campuran A->B, y 1 = peta sudah berisi, zw lajur pertama peta A & B

// langit bersih ke arah d (tanpa piringan matahari, bulan, bintang)
highp vec3 dxSky(highp vec3 d)
{
    highp float z = max(d.z, 0.0);
    highp float k = exp(-z * 4.2);
    highp vec2 a = d.xy * inversesqrt(max(dot(d.xy, d.xy), 1e-8)), b = fxSunDir.xy * inversesqrt(max(dot(fxSunDir.xy, fxSunDir.xy), 1e-8));
    // matahari rendah: warna hangat hanya di sisi matahari, sisi seberangnya lebih dingin
    highp float low = (1.0 - smoothstep(0.10, 0.55, fxSunDir.z)) * (1.0 - fxTop.w);
    highp float side = clamp(dot(a, b) * 0.5 + 0.5, 0.0, 1.0);
    highp vec3 cool = mix(fxHor.rgb, fxTop.rgb * 1.20 + vec3(0.16, 0.10, 0.06) * (1.0 - fxLight.w), 0.50);
    highp vec3 hor = mix(fxHor.rgb, mix(cool, fxHor.rgb, side * side), low);
    highp vec3 c = mix(fxTop.rgb, hor, k * (0.55 + 0.45 * k));
    highp float cs = clamp(dot(d, fxSunDir.xyz), 0.0, 1.0), cs8 = cs * cs; cs8 *= cs8; cs8 *= cs8;
    highp float cs64 = cs8 * cs8; cs64 *= cs64; cs64 *= cs64;
    c += fxSun.rgb * (fxSunDir.w * (cs8 * 0.08 * (1.0 + low) + cs64 * 0.26));
    highp float cm = clamp(dot(d, fxMoonDir.xyz), 0.0, 1.0); cm *= cm; cm *= cm; cm *= cm; cm *= cm; cm *= cm;
    c += vec3(0.10, 0.14, 0.18) * (cm * fxMoonDir.w);
    return c + fxHor.w * vec3(0.30, 0.34, 0.42) * (0.4 + 0.6 * k);        // kilat
}
// awan: rgb premultiplied, a tutupan
highp vec4 dxCloud(highp vec3 d)
{
    if(uCloudMix.y < 0.5 || d.z <= 0.0) return vec4(0.0);
    highp vec2 uv = dxSkyUV(d);
    highp float x = fract(uv.x) * 32.0, l = min(floor(x), 31.0);
    x = ((x - l) * 64.0 + 1.0) / 66.0;
    highp vec4 c = mix(textureLod(dxClouds, vec3(x, uv.y, uCloudMix.z + l), 0.0), textureLod(dxClouds, vec3(x, uv.y, uCloudMix.w + l), 0.0), uCloudMix.x);
    return vec4(c.rgb * c.rgb * 2.0, c.a);
}
highp vec3 dxSkyCloud(highp vec3 d)
{
    highp vec4 c = dxCloud(d);
    return dxSky(d) * (1.0 - c.a) + c.rgb;
}
#endif
