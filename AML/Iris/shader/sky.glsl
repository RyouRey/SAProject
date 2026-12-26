// sky.glsl - fungsi bersama bulan & bintang fisika (sky_stars.*, sky_moon.*)
//
// Kontribusi objek langit ditambahkan ke langit yang sudah tergambar (blend ONE, ONE) sebagai selisih tampilan:
//   tampil(L_langit + L_objek) - tampil(L_langit)
// dengan L_langit = radiansi kubah langit di arah itu. Bintang hilang sendiri saat senja/siang/polusi cahaya
// dan bulan siang tampak pucat, sesuai mata/kamera.
#ifndef IRIS_SKY_GLSL
#define IRIS_SKY_GLSL 1
#include "physics.glsl"

// massa udara relatif (Kasten & Young 1989) dari sin elevasi
highp float skyAirmass(highp float sinEl)
{
    highp float h = degrees(asin(clamp(sinEl, -0.0349, 1.0)));
    return 1.0 / (sin(radians(h)) + 0.50572 * pow(h + 6.07995, -1.6364));
}

// transmisi cahaya objek di luar atmosfer ke pengamat: Rayleigh + aerosol + ozon (WorldState), kabut dekat
// tanah, awan (sama dengan cahaya langsung bulan/matahari di WorldState)
mediump vec3 skyTransmit(highp float sinEl)
{
#if IRIS_PHYSICS_AVAILABLE
    highp float m = skyAirmass(sinEl);
    highp vec3 t = exp(-cwScatter.rgb * m) * exp(-cwAtmos.z * PHYS_SKY_FOG_HEIGHT * m);
    t *= pow(1.0 - clamp(cwAtmos.x, 0.0, 1.0), 1.5);
    return vec3(t);
#else
    return vec3(1.0);
#endif
}

// radiansi kubah langit (pre-exposed) di arah d sebagai latar
highp vec3 skyBackground(highp vec3 d)
{
    return physDome(physLights(), normalize(d)).rgb;
}
// bagian cahaya benda langit yang sampai: WorldState sudah meredupkannya rata-rata (1 - C)^1.5; dengan awan volumetrik
// diganti transmisi awan yang benar-benar ada di arah d (awan per piksel menutupinya sendiri di atas adegan: clMix.z)
highp float skyCloud(highp vec3 d)
{
#if IRIS_CLOUDS && IRIS_STAGE_FRAGMENT
    if(clCam.w > 0.0) return mix(1.0, clMix.w * mix(physClouds(normalize(d)).a, 1.0, clMix.z), clCam.w);
#endif
    return 1.0;
}

// warna layar yang ditambahkan objek dengan radiansi L di atas langit Lb
mediump vec3 skyDisplayAdd(mediump vec3 Lb, mediump vec3 L)
{
    return max(physToSrgb(physTonemap(Lb + L)) - physToSrgb(physTonemap(Lb)), 0.0);
}

// albedo relatif bulan (rata-rata piringan ~1). nL: x kanan, y utara langit, z ke pengamat (satuan).
// Sama persis dengan albedo bulan di sisi C++ (fitur benda langit): lintang, bujur selenografis, jari-jari (derajat), kegelapan
const int SKY_MARIA = 21;
const vec4 kSkyMaria[SKY_MARIA] = vec4[SKY_MARIA](
    vec4( 18.0, -57.0, 22.0, 0.40), vec4(  5.0, -60.0, 15.0, 0.40),
    vec4( 33.0, -16.0, 16.0, 0.45), vec4( 28.0,  17.5, 10.0, 0.45),
    vec4(  8.5,  31.0, 12.0, 0.48), vec4( 17.0,  59.0,  7.5, 0.45),
    vec4( -8.0,  51.0, 10.0, 0.40), vec4(-15.0,  35.0,  5.5, 0.40),
    vec4(-21.0, -17.0, 10.0, 0.38), vec4(-24.0, -39.0,  6.0, 0.40),
    vec4( 56.0,   1.0,  6.0, 0.35), vec4( 57.0, -20.0,  6.0, 0.35), vec4( 55.0, 25.0, 5.0, 0.35),
    vec4( 13.0,   4.0,  4.5, 0.38), vec4(  7.0, -31.0,  8.0, 0.35), vec4(-10.0, -23.0,  5.0, 0.35),
    vec4(-43.0, -11.0,  2.5, -0.35), vec4(-43.0, -11.0, 12.0, -0.08),
    vec4(  9.6, -20.0,  2.0, -0.25), vec4(  8.0, -38.0,  1.5, -0.20), vec4( 24.0, -47.5,  1.2, -0.30));
mediump float skyMoonAlbedo(highp vec3 nL)
{
    highp float a = 1.0;
    for(int i = 0; i < SKY_MARIA; ++i)
    {
        vec4 m = kSkyMaria[i];
        highp float la = radians(m.x), lo = radians(m.y);
        highp vec3 c = vec3(cos(la) * sin(lo), sin(la), cos(la) * cos(lo));
        highp float ang = degrees(acos(clamp(dot(nL, c), -1.0, 1.0)));
        a *= 1.0 - m.w * (1.0 - smoothstep(m.z * 0.7, m.z * 1.1, ang));
    }
    return float(a / 0.86);
}
#endif
