// physics.glsl - pustaka pencahayaan berbasis fisika Iris (GLSL ES 3.20)
//
// Alur per piksel (satuan dari Iris, "pre-exposed" = nilai fisika x exposure kamera):
//   1. sumber cahaya  : matahari, langit, pantulan tanah, bulan (iradiansi RGB dari WorldState),
//                       lampu buatan (lux)
//   2. pantulan       : difus Lambert (albedo/pi) + spekular GGX/Smith/Fresnel-Schlick,
//                       kekekalan energi (difus x (1 - F0))
//   3. atmosfer       : L = L_permukaan * T + J * (1 - T), T = exp(-tebal optik),
//                       kepadatan udara menurun eksponensial terhadap ketinggian (Rayleigh 8 km, aerosol 1.2 km),
//                       J = hamburan matahari/bulan (fase Rayleigh & Henyey-Greenstein) + cahaya sekitar
//   4. kamera         : kompensasi exposure -> tone mapping -> sRGB (+ dither)
// Semua hitungan di ruang warna linear. Warna tekstur/verteks (sRGB) diubah ke linear dulu.
//
// Arah dunia GTA: +X timur, +Y utara, +Z atas. 1 unit = 1 meter.
#ifndef IRIS_PHYSICS_GLSL
#define IRIS_PHYSICS_GLSL 1
#include "iris_config.glsl"

#if IRIS_COREWORLD && PHYS_ENABLE
#include "CoreWorld.glsl"
#endif

#if IRIS_COREWORLD && PHYS_ENABLE
#define IRIS_PHYSICS_AVAILABLE 1
#else
#define IRIS_PHYSICS_AVAILABLE 0
#endif

// ---------------------------------------------------------------- deferred (DEFERRED.md)
// IRIS_DEFERRED = 1: RT dunia punya 4 target tambahan. Blok CoreMode (binding IRIS_MODE_BINDING, diganti Iris
// setiap game mengubah blending / FBO): cmMode.x 0 = target lain (forward biasa), 1 = RT dunia tanpa blending (permukaan
// fisika menulis G-buffer, cahaya matahari/bulan + bayangan + lampu titik dihitung sekali per piksel di hdr_deferred),
// 2 = RT dunia dengan blending (forward penuh; target 1 hanya alpha: transmisi lapisan di atas permukaan deferred).
#ifndef IRIS_DEFERRED
#define IRIS_DEFERRED 0
#endif
#if IRIS_DEFERRED
layout(std140, binding = IRIS_MODE_BINDING) uniform CoreMode
{
    highp vec4 cmMode;
};
#endif
#if IRIS_STAGE_FRAGMENT
bool          irisDefer = false;        // piksel ini ditulis ke G-buffer (diputuskan shader kategori lewat physDeferWanted)
mediump vec3  irisDefAlbedo = vec3(0.0);
mediump vec3  irisDefF0 = vec3(0.0);
mediump float irisDefRough = 0.5;
mediump vec3  irisDefN = vec3(0.0, 0.0, 1.0);
bool          irisDefFoliage = false;
mediump float irisDefK = 1.0;           // visibilitas matahari/bulan tanpa sampel peta (prelight / di area peta: pengali sh)
highp vec3    irisDefLo = vec3(0.0);    // radiansi forward (tanpa cahaya langsung & lampu titik), setelah udara
mediump float irisDefFade = 0.0;        // pudar tepi ke warna kabut game (dicampur di ruang warna layar)
#endif
// true = shader dunia fisika boleh menunda cahaya langsung ke pass deferred (RT dunia, tanpa blending, bukan tampilan
// debug; tampilan AO 10/11 justru di pass deferred, AO dihitung dari kedalaman frame ini)
bool physDeferWanted()
{
#if IRIS_DEFERRED && IRIS_STAGE_FRAGMENT && (PHYS_DEBUG_VIEW == 0 || PHYS_DEBUG_VIEW == 10 || PHYS_DEBUG_VIEW == 11)
    return cmMode.x > 0.5 && cmMode.x < 1.5;
#else
    return false;
#endif
}

// ---------------------------------------------------------------- pass caster (Iris core/caster)
// IRIS_CASTER = 1: blok CoreCaster ada. ccParams.x = 1 selama pass caster (peta bayangan matahari, peta kubus
// lampu): semua shader dunia menggambar ke peta kedalaman lewat ccLightVP (fragment hanya alpha test).
#ifndef IRIS_CASTER
#define IRIS_CASTER 0
#endif
#if IRIS_CASTER
layout(std140, binding = IRIS_CASTER_BINDING) uniform CoreCaster
{
    highp mat4 ccLightVP;   // dunia -> clip peta yang sedang digambar
    highp vec4 ccParams;    // x pass caster, yzw cadangan
};
#endif

// true selama pass caster: vertex -> ccLightVP x WorldPos, fragment -> hanya alpha test
bool physShadowCasting()
{
#if IRIS_CASTER
    return ccParams.x > 0.5;
#else
    return false;
#endif
}

// ---------------------------------------------------------------- bayangan dinamis (Iris [Shadows])
// IRIS_SHADOWS = 1 kalau modul bayangan aktif. Blok CoreShadow diisi tiap frame (csParams.y = 1: shader fisika
// mengambil sampel peta cascade, unit tekstur 13-15). Peta digambar lewat pass caster (CoreCaster).
#ifndef IRIS_SHADOWS
#define IRIS_SHADOWS 0
#endif
#if IRIS_SHADOWS
layout(std140, binding = IRIS_SHADOW_BINDING) uniform CoreShadow
{
    highp mat4 csShadowVP;  // dunia -> uv peta & kedalaman [0,1] cascade 0
    highp vec4 csParams;    // x cadangan (0), y terima bayangan, z ukuran texel cascade 0 (m), w kekuatan
    highp vec4 csParams2;   // x awal transisi tepi cascade (0..1), y m per satuan kedalaman cascade 0,
                            // z cadangan (0), w jari-jari PCF (texel)
    highp vec4 csLight;     // xyz arah ke cahaya, w 1 matahari / 2 bulan
    highp vec4 csCScale[3]; // cascade k: uv_k = uv_0 x xyz + csCOff[k].xyz; w geser normal (m)
    highp vec4 csCOff[3];   //            xyz offset, w bias kedalaman (satuan peta cascade k)
    highp vec4 csInfo;      // x jumlah cascade, yzw cadangan (0)
};
#if IRIS_STAGE_FRAGMENT
// satu tekstur kedalaman per cascade (unit 13, 14, 15)
layout(binding = 13) uniform highp sampler2DShadow IRIS_ShadowMap0;
layout(binding = 14) uniform highp sampler2DShadow IRIS_ShadowMap1;
layout(binding = 15) uniform highp sampler2DShadow IRIS_ShadowMap2;
#endif
#endif

// koordinat peta cascade 0 untuk titik dunia (per verteks: proyeksi ortografis linear). Cascade lain = afin
// dari koordinat ini (sumbu cahaya sama), jadi cukup satu varying.
highp vec3 physShadowCoord(highp vec3 worldPos)
{
#if IRIS_SHADOWS
    return (csShadowVP * vec4(worldPos, 1.0)).xyz;
#else
    return vec3(0.0);
#endif
}

#if IRIS_SHADOWS && IRIS_STAGE_FRAGMENT
// PCF 4 sampel grid berputar x bilinear perangkat keras (= 16 perbandingan) di peta cascade k.
// textureLod: dipanggil di cabang per piksel (pemilihan cascade), tanpa turunan layar.
#define IRIS_PCF4(map, uv, t, ref) (0.25 * (textureLod(map, vec3(uv + vec2(-0.7, -0.2) * t, ref), 0.0) + \
                                           textureLod(map, vec3(uv + vec2( 0.2, -0.7) * t, ref), 0.0) + \
                                           textureLod(map, vec3(uv + vec2( 0.7,  0.2) * t, ref), 0.0) + \
                                           textureLod(map, vec3(uv + vec2(-0.2,  0.7) * t, ref), 0.0)))
mediump float physShadowPCF(highp vec3 sc, highp float layer, highp float bias)
{
    highp float ref = sc.z - bias;
    highp vec2 t = csParams2.w / vec2(textureSize(IRIS_ShadowMap0, 0));     // semua cascade sama besar
    if(layer < 0.5) return IRIS_PCF4(IRIS_ShadowMap0, sc.xy, t, ref);
    if(layer < 1.5) return IRIS_PCF4(IRIS_ShadowMap1, sc.xy, t, ref);
    return IRIS_PCF4(IRIS_ShadowMap2, sc.xy, t, ref);
}
mediump float physShadowSample(highp vec3 sc, int k, highp float bias)
{
    return physShadowPCF(sc, float(k), bias);
}
// cascade k: koordinat (dengan geser normal) & jarak ke tepi (0 pusat .. 1 tepi)
highp vec3 physCascadeCoord(highp vec3 sc0, highp vec3 nrm0, int k, out highp float edge)
{
    highp vec3 sc = sc0 * csCScale[k].xyz + csCOff[k].xyz;
    highp vec2 d = abs(sc.xy - 0.5) * 2.0;
    edge = max(max(d.x, d.y), max(abs(sc.z - 0.5) * 2.0, 0.0));
    return sc + nrm0 * csCScale[k].xyz * csCScale[k].w;
}
#endif

// visibilitas cahaya langsung (matahari/bulan) 0..1 dari peta bayangan bertingkat. inside = titik berada di
// area salah satu cascade (di luar semua area pemanggil memakai perkiraan lamanya). N = normal permukaan
// (geser normal sebesar texel cascade mencegah bintik). Cascade terkecil yang memuat titik dipakai; di 20% tepi
// luarnya dicampur ke cascade berikut (cascade terakhir: pudar ke terang).
mediump float physShadowImpl(highp vec3 sc0, mediump vec3 N, out bool inside, bool sampleMap)
{
    inside = false;
#if IRIS_SHADOWS && IRIS_STAGE_FRAGMENT
    if(csParams.y < 0.5) return 1.0;
    int n = int(csInfo.x + 0.5);
    highp vec3 nrm0 = mat3(csShadowVP) * vec3(N);         // satuan peta cascade 0 per meter
    const highp float kEdge = 0.97;                        // sisa tepi: geser normal & jari-jari PCF
    for(int k = 0; k < 3; ++k)
    {
        if(k >= n) break;
        highp float e;
        highp vec3 sc = physCascadeCoord(sc0, nrm0, k, e);
        if(e >= kEdge) continue;
        inside = true;
        if(!sampleMap) return 1.0;                         // deferred: dihitung sekali per piksel di hdr_deferred
        mediump float s = physShadowSample(sc, k, csCOff[k].w);
        highp float b = smoothstep(csParams2.x * kEdge, kEdge, e);
        if(b > 0.0)
        {
            mediump float s2 = 1.0;
            if(k + 1 < n)
            {
                highp float e2;
                highp vec3 sc2 = physCascadeCoord(sc0, nrm0, k + 1, e2);
                if(e2 < kEdge) s2 = physShadowSample(sc2, k + 1, csCOff[k + 1].w);
            }
            s = mix(s, s2, float(b));
        }
        return 1.0 - float(csParams.w) * (1.0 - s);
    }
    return 1.0;
#else
    return 1.0;
#endif
}
mediump float physShadow(highp vec3 sc0, mediump vec3 N, out bool inside)
{
#if IRIS_STAGE_FRAGMENT
    return physShadowImpl(sc0, N, inside, !irisDefer);
#else
    return physShadowImpl(sc0, N, inside, true);
#endif
}
mediump float physShadowAlways(highp vec3 sc0, mediump vec3 N) { bool in_; return physShadowImpl(sc0, N, in_, true); }
// titik di udara / air (tanpa permukaan): satu sampel dari cascade terkecil yang memuatnya, 1 di luar
highp float physShadowTap(highp vec3 worldPos)
{
#if IRIS_SHADOWS && IRIS_STAGE_FRAGMENT
    if(csParams.y < 0.5) return 1.0;
    highp vec3 sc0 = (csShadowVP * vec4(worldPos, 1.0)).xyz;
    int n = int(csInfo.x + 0.5);
    for(int k = 0; k < 3; ++k)
    {
        if(k >= n) break;
        highp vec3 sc = sc0 * csCScale[k].xyz + csCOff[k].xyz;
        highp vec2 d = abs(sc.xy - 0.5) * 2.0;
        if(max(d.x, d.y) >= 0.98 || sc.z <= 0.0 || sc.z >= 1.0) continue;
        highp float ref = sc.z - csCOff[k].w;
        highp float s = k == 0 ? textureLod(IRIS_ShadowMap0, vec3(sc.xy, ref), 0.0)
                      : k == 1 ? textureLod(IRIS_ShadowMap1, vec3(sc.xy, ref), 0.0)
                               : textureLod(IRIS_ShadowMap2, vec3(sc.xy, ref), 0.0);
        return 1.0 - csParams.w * (1.0 - s);
    }
#endif
    return 1.0;
}

#define PHYS_PI     3.14159265
#define PHYS_INV_PI 0.31830989

// ---------------------------------------------------------------- lampu titik (Iris [PointLights], POINTLIGHTS.md)
// IRIS_LIGHTS = 1 kalau modul lampu titik aktif. Blok CoreLights diisi tiap frame dari CPointLights game (api,
// ledakan, kilatan senjata, lampu 2dfx teras/interior/taman, suar): posisi relatif kamera, intensitas (cd) &
// bayangan kubus. Sumber berukuran (pengganti area light & emissive light):
//   bola   E = I cos / (d^2 + r^2)                     (tepat untuk d >> r dan cakram di sumbunya)
//   tabung E = I 2 (c0 + c1)/2 / (l0 l1 + L0.L1 + 2r^2)  (garis titik isotropik, I total; Karis 2013)
//   panel  E = I cos_e cos / (d^2 + r^2)               (cakram Lambert satu sisi, I di arah normal)
//   sorot  E = I0 f(arah) cos / (d^2 + r^2)            (cakram menghadap arah sorot, f = profil intensitas):
//          kerucut, lampu jalan batwing (1/cos^3 = tanah rata di bawah lampu), lampu dekat kendaraan (potongan tajam)
// jendela halus ke nol di jangkauan potong (1 - (d/R)^4)^2 (Karis 2013).
#ifndef IRIS_LIGHTS
#define IRIS_LIGHTS 0
#endif
#if IRIS_LIGHTS
layout(std140, binding = IRIS_LIGHTS_BINDING) uniform CoreLights
{
    highp vec4 clPos[32];   // xyz posisi relatif kamera (m), w jangkauan potong^2
    highp vec4 clCol[32];   // rgb intensitas cahaya (cd, linear), w indeks kubus bayangan (-1 tanpa)
    highp vec4 clShd[32];   // x near, y far peta bayangan (m), z jari-jari sumber (m)
    highp vec4 clAxis[32];  // xyz: tabung = setengah panjang (m), panel/sorot = normal depan; w bentuk 0 bola, 1 tabung, 2 panel, 3 sorot
    highp vec4 clSpotU[32]; // sorot: xyz "atas" berkas, w profil 0 kerucut, 1 lampu jalan, 2 lampu dekat kendaraan, 3 lampu isyarat
    highp vec4 clSpotP[32]; // sorot: x cos sudut dalam, y cos sudut luar, z puncak (lampu jalan) / pendar (lampu isyarat)
    highp vec4 clInfo;      // x jumlah lampu, y sisi muka kubus (texel), z 1/sisi
};
#if IRIS_STAGE_FRAGMENT
layout(binding = 11) uniform highp samplerCubeArrayShadow IRIS_PointShadow;
#endif
#endif
#if IRIS_STAGE_FRAGMENT
highp vec3 irisShadeRel = vec3(0.0);      // titik yang diwarnai relatif kamera: diisi shader kategori sebelum physShade
bool       irisPointLit = false;          // true = titik di atas valid, lampu titik dihitung
#endif


// ---- AO frame yang sama (AO.md): shader fisika menyimpan bagian cahaya yang diredam AO (cahaya tidak langsung,
// radiansi pre-shoulder linear) + oklusi lama ke G-buffer; AO layar dari kedalaman frame ini dipasang di pass
// deferred / gabung sebelum resolve.
highp vec3   irisAmbDiff = vec3(0.0);     // difus dari cahaya sekitar (sudah x oklusi lama)
highp vec3   irisAmbSpec = vec3(0.0);     // pantulan lingkungan (sudah x oklusi lama)
highp vec3   irisAmbL    = vec3(0.0);     // bagian Lo yang ikut oklusi (setelah udara)
mediump vec2 irisAux     = vec2(1.0, 0.0);   // oklusi lama, luminans albedo
bool         irisAmbSet  = false;
mediump vec4 irisSSR = vec4(0.0);    // rgb radiansi pantulan layar (pre-exposed), a keyakinan 0..1 (dipakai physShade)
mediump vec4 irisProbe = vec4(0.0);  // rgb radiansi dari probe pantulan (pre-exposed), a keyakinan
#if IRIS_DEFERRED && IRIS_STAGE_FRAGMENT
// G-buffer (dengan target 0 = 256 bit per piksel: petak penuh 16x16 di Mali): 1 = (radiansi forward lain, transmisi lapisan
// di atasnya), 2 = cahaya sekitar yang ikut AO (R11G11B10F), 3 = (albedo / F0 logam sRGB, visibilitas matahari),
// 4 = (normal oktahedral, 2 x data permukaan: physSurfPack)
layout(location = 1) out highp vec4 irisDefOut1;
layout(location = 2) out highp vec4 irisDefOut2;
layout(location = 3) out mediump vec4 irisDefOut3;
layout(location = 4) out highp vec4 irisDefOut4;
#endif

// pantulan berulang di sela yang tertutup (Jimenez dkk. 2016): permukaan terang memantulkan cahaya ke sudut
// sendiri, jadi gelapnya berkurang. Cocokan dari integrasi Monte Carlo, per albedo.
mediump float physAOMultiBounce(mediump float v, mediump vec3 albedo)
{
    mediump float al = dot(albedo, vec3(0.2126, 0.7152, 0.0722));
    mediump float a = 2.0404 * al - 0.3324;
    mediump float b = -4.7951 * al + 0.6417;
    mediump float c = 2.7552 * al + 0.6903;
    return max(v, ((v * a + b) * v + c) * v);
}
// oklusi yang sudah ada (prelight / collision game) disimpan ke G-buffer; AO layar frame ini (GTAO, [AO]) digabung
// di pass deferred: yang lebih rapat dipakai (keduanya memperkirakan langit yang tertutup, tidak dikalikan dua kali)
mediump float physCombineAO(mediump float aoOld, highp vec3 rel, mediump vec3 albedo)
{
    irisAux = vec2(clamp(aoOld, 0.0, 1.0), clamp(dot(albedo, vec3(0.2126, 0.7152, 0.0722)), 0.0, 1.0));
    irisAmbSet = true;
    return aoOld;
}

// ---------------------------------------------------------------- warna
highp vec3 physToLinear(highp vec3 c)
{
    c = clamp(c, 0.0, 1.0);
    return mix(c * (1.0 / 12.92), pow((c + 0.055) * (1.0 / 1.055), vec3(2.4)), step(vec3(0.04045), c));
}
mediump vec3 physToSrgb(mediump vec3 c)
{
    c = clamp(c, 0.0, 1.0);
    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));
}
mediump float physLuma(mediump vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

// ---------------------------------------------------------------- WorldState
// Aktif kalau WorldState sudah terisi (pre-exposure > 0; sebelum frame pertama UBO masih nol) dan
// bukan di interior (cahaya interior belum dimodelkan -> jalur asli).
bool physActive()
{
#if IRIS_PHYSICS_AVAILABLE
    return cwSunIrr.w > 0.0 && cwSurface.z < 0.5;
#else
    return false;
#endif
}

struct PhysLights
{
    mediump vec3 sun;       // iradiansi matahari tegak lurus sinar (pre-exposed)
    mediump vec3 sunDir;    // arah ke matahari
    mediump vec3 moon;
    mediump vec3 moonDir;
    mediump vec3 sky;       // iradiansi langit pada bidang horizontal
    mediump vec3 ground;    // iradiansi pantulan tanah (bidang menghadap bawah)
    mediump float lamps;    // lampu kota menyala 0..1
    highp   float pre;      // exposure (lux -> pre-exposed)
};

PhysLights physLights()
{
    PhysLights L;
#if IRIS_PHYSICS_AVAILABLE
    L.sun = cwSunIrr.rgb;   L.sunDir  = cwSunDir.xyz;
    L.moon = cwMoonIrr.rgb; L.moonDir = cwMoonDir.xyz;
    L.sky = cwSkyIrr.rgb;   L.ground  = cwGroundIrr.rgb;
    L.lamps = cwSkyIrr.w;   L.pre     = cwSunIrr.w;
#else
    L.sun = vec3(0.0);  L.sunDir  = vec3(0.0, 0.0, 1.0);
    L.moon = vec3(0.0); L.moonDir = vec3(0.0, 0.0, 1.0);
    L.sky = vec3(0.0);  L.ground  = vec3(0.0);
    L.lamps = 0.0;      L.pre     = 0.0;
#endif
    return L;
}

// ---- langit menurut arah (core/skydome, SKY.md). IRIS_SKY = 1: blok CoreSky + peta langit (unit 12): radiansi per
// luminans iradiansi langit, azimut (sudut semu berlian, melingkar) x elevasi (rapat di horizon,
// baris 0 horizon, baris terakhir zenit; = MapRow math/atmo).
#ifndef IRIS_SKY
#define IRIS_SKY 0
#endif
#if IRIS_SKY
layout(std140, binding = IRIS_SKY_BINDING) uniform CoreSky
{
    highp vec4 ckP;        // x 1 = peta fisika, y bobot langit Iris (1 - nilai asli game: terowongan, misi, bawah air),
                           // z tutupan awan, w bagian kabut
    highp vec4 ckWallC;    // cahaya langit dinding, suku tetap; w sumbu terang x
    highp vec4 ckWallL;    // suku cos sudut ke sumbu terang; w sumbu terang y
    highp vec4 ckWallQ;    // suku cos^2; w iluminansi langit cerah tanpa awan (pre-exposed)
};
#if IRIS_STAGE_FRAGMENT
layout(binding = 12) uniform highp sampler2D IRIS_SkyMap;
#endif
#endif
// koordinat peta langit & peta awan: azimut u, elevasi 0 (horizon) .. 1 (zenit)
highp vec2 physSkyUV(highp vec3 v)
{
    highp float p = v.x / max(abs(v.x) + abs(v.y), 1e-6), z = clamp(v.z, 0.0, 1.0);
    return vec2((v.y >= 0.0 ? 1.0 - p : 3.0 + p) * 0.25, sqrt(z / (1.0 + sqrt(1.0 - z))));
}
// langit cerah (tanpa awan) per iluminansi langit cerah
highp vec3 physSkyClear(highp vec3 v)
{
#if IRIS_SKY && IRIS_STAGE_FRAGMENT
    highp vec2 uv = physSkyUV(v);
    return textureLod(IRIS_SkyMap, vec2(uv.x, (uv.y * 47.0 + 0.5) / 48.0), 0.0).rgb;
#else
    return vec3(PHYS_INV_PI);
#endif
}
// radiansi udara jauh / langit tanpa awan volumetrik (pre-exposed) ke arah satuan v: langit cerah di celah awan + lapisan
// awan rata (CIE overcast) sebesar tutupannya; di bawah horizon = horizon. Cahaya langit WorldState lebih besar dari ini saat
// berawan sebagian: selisihnya cahaya matahari yang dipantulkan sisi awan, bukan terang langit di celahnya.
highp vec3 physSkyMap(PhysLights L, highp vec3 v)
{
#if IRIS_SKY && IRIS_STAGE_FRAGMENT
    highp float ov = mix(0.136419 * (1.0 + 2.0 * clamp(v.z, 0.0, 1.0)), PHYS_INV_PI, ckP.w);
    return physSkyClear(v) * (ckWallQ.w * (1.0 - ckP.z)) + vec3(ov * ckP.z * dot(vec3(L.sky), vec3(0.2126, 0.7152, 0.0722)));
#else
    return vec3(L.sky) * PHYS_INV_PI;
#endif
}
// ---- awan volumetrik (feature/cloud, CLOUDS.md). IRIS_CLOUDS = 1: dua peta awan menurut arah (rgb radiansi per iluminansi
// acuan, a transmisi) yang dicampur bertahap, masing-masing digeser sesuai gerak kamera & angin sejak dibuat, dan peta
// bayangan awan (cloud_shadow.fragment).
#ifndef IRIS_CLOUDS
#define IRIS_CLOUDS 0
#endif
#if IRIS_CLOUDS
layout(std140, binding = IRIS_CLOUDS_BINDING) uniform CoreClouds
{
    highp vec4 clCam;      // xyz kamera (dunia), w bobot awan volumetrik 0..1
    highp vec4 clMix;      // x campuran peta A -> B, y pengali radiansi peta (exposure x acuan), z bobot awan per piksel (kamera
                           // dekat / di dalam / di atas awan: kubah tidak menggambar awannya), w pengali cahaya langsung di celah awan
    highp vec4 clA;        // xyz geser asal peta A (m), w ketinggian acuan geser (m)
    highp vec4 clB;        // xyz geser asal peta B, w 1 = bayangan awan di tanah
    highp vec4 clLight;    // xyz arah cahaya utama (matahari / bulan), w ketinggian dasar awan (m)
    highp vec4 clWind;     // xy geseran angin (m), z 1 / periode, w tebal lapisan awan (m)
};
#if IRIS_STAGE_FRAGMENT
layout(binding = 8)  uniform highp sampler2D IRIS_CloudA;
layout(binding = 9)  uniform highp sampler2D IRIS_CloudB;
layout(binding = 10) uniform highp sampler2D IRIS_CloudShadow;   // r transmisi, g tinggi relatif tempat cahaya mulai hilang
#endif
#endif
// awan di arah v: rgb radiansi (pre-exposed), a transmisi ke langit di belakangnya
highp vec4 physClouds(highp vec3 v)
{
#if IRIS_CLOUDS && IRIS_STAGE_FRAGMENT
    highp float b = 6.371e6 * max(v.z, 0.0), c = max(clA.w - clCam.z, 120.0) * 1.2742e7;      // jarak ke ketinggian acuan (Bumi bulat)
    highp float inv = (sqrt(b * b + c) + b) / c;
    highp vec4 a = textureLod(IRIS_CloudA, physSkyUV(normalize(v + clA.xyz * inv)), 0.0);
    highp vec4 r = mix(a, textureLod(IRIS_CloudB, physSkyUV(normalize(v + clB.xyz * inv)), 0.0), clMix.x);
    return vec4(r.rgb * clMix.y, r.a);
#else
    return vec4(0.0, 0.0, 0.0, 1.0);
#endif
}
// kubah langit yang terlihat ke arah v (rgb pre-exposed); a = transmisi awan (matahari, bulan & bintang di belakangnya)
highp vec4 physDomeW(PhysLights L, highp vec3 v, highp float w)      // w bobot awan
{
    highp vec4 r = vec4(physSkyMap(L, v), 1.0);
#if IRIS_CLOUDS && IRIS_SKY && IRIS_STAGE_FRAGMENT
    if(clCam.w > 0.0)
    {
        highp vec4 c = physClouds(v);
        r = mix(r, vec4(physSkyClear(v) * (ckWallQ.w * mix(1.0, c.a, w)) + c.rgb * w, c.a), clCam.w);
    }
#endif
    return r;
}
highp vec4 physDome(PhysLights L, highp vec3 v) { return physDomeW(L, v, 1.0); }
// latar jauh tak hingga ke arah v (a = transmisi awan untuk silau matahari; awan per piksel memberi transmisinya sendiri): langit; di bawah horizon tanah/laut jauh yang tenggelam di udara horizon
highp vec4 physBackdrop(PhysLights L, highp vec3 v)
{
#if IRIS_CLOUDS
    highp vec4 s = physDomeW(L, v, 1.0 - clMix.z);
    if(clMix.z > 0.0) return vec4(v.z < 0.0 ? mix(s.rgb, vec3(L.ground) * PHYS_INV_PI, 0.6 * smoothstep(0.03, 0.35, -v.z)) : s.rgb, mix(s.a, 1.0, clMix.z));
#else
    highp vec4 s = physDome(L, v);
#endif
    if(v.z < 0.0) s = mix(s, vec4(vec3(L.ground) * PHYS_INV_PI, 0.0), 0.6 * smoothstep(0.03, 0.35, -v.z));
    return s;
}
#if IRIS_CLOUDS && IRIS_STAGE_FRAGMENT
// peta bayangan awan di q (m, kerangka awan). Diperbesar (lod 0): B-spline kubik 4 sampel, jadi tepinya lengkung halus, bukan
// kotak 10 m; lebarnya ~20 m = penumbra piringan matahari + hamburan di tepi awan
highp vec2 physCloudShadowTex(highp vec2 q, highp float lod)
{
    highp vec2 uv = q * clWind.z;
    if(lod > 0.0) return textureLod(IRIS_CloudShadow, uv, lod).rg;
    const highp float N = 1024.0;
    highp vec2 x = fract(uv) * N - 0.5, i = floor(x), f = x - i, f2 = f * f, f3 = f2 * f;
    highp vec2 w0 = (1.0 - 3.0 * f + 3.0 * f2 - f3) / 6.0, w1 = (4.0 - 6.0 * f2 + 3.0 * f3) / 6.0, w3 = f3 / 6.0, w2 = 1.0 - w0 - w1 - w3;
    highp vec2 g = w2 + w3, a = (i - 0.5 + w1 / (w0 + w1)) / N, b = (i + 1.5 + w3 / g) / N;
    return mix(mix(textureLod(IRIS_CloudShadow, a, 0.0).rg, textureLod(IRIS_CloudShadow, vec2(b.x, a.y), 0.0).rg, g.x),
               mix(textureLod(IRIS_CloudShadow, vec2(a.x, b.y), 0.0).rg, textureLod(IRIS_CloudShadow, b, 0.0).rg, g.x), g.y);
}
#endif
// pengali cahaya langsung (matahari / bulan WorldState = rata-rata di bawah awan) untuk titik rel (relatif kamera): di celah
// awan = matahari cerah penuh, di bawah awan = sisa yang menembus
mediump float physCloudShadow(highp vec3 rel)
{
#if IRIS_CLOUDS && IRIS_STAGE_FRAGMENT
    if(clB.w * clCam.w > 0.0 && clLight.z > 0.02)
    {
        highp vec3 p = clCam.xyz + rel;
        // garis cahaya yang melewati p, dicari di ketinggian acuan peta
        highp vec2 q = p.xy + clLight.xy * ((clA.w - p.z) / max(clLight.z, 0.06)) - clWind.xy;
        // tanah jauh dilihat miring: tapak piksel memanjang -> mip (1 texel = 10 m)
        highp float d = length(rel), foot = d * 0.00016 * sqrt(d / max(abs(rel.z), 0.02 * d + 0.01));
        highp vec2 s = physCloudShadowTex(q, clamp(log2(max(foot, 1e-3)), 0.0, 5.0));
        highp float h = (p.z - clLight.w) / clWind.w;                               // > 0: di dalam / di atas lapisan
        if(h > 0.0) s.r = mix(s.r, 1.0, max(smoothstep(s.g - 0.08, s.g + 0.08, h), smoothstep(0.9, 1.0, h)));
        return mix(1.0, float(clMix.w * s.r), float(clCam.w * smoothstep(0.02, 0.09, clLight.z)));
    }
#endif
    return 1.0;
}
// iradiansi sekitar untuk normal N: langit di atas, tanah di bawah. Dinding yang menghadap sisi langit terang (matahari
// rendah, senja) menerima lebih banyak & lebih hangat daripada sisi seberangnya (nilai tepat di kedua sisi, math/atmo)
mediump vec3 physAmbient(PhysLights L, mediump vec3 N)
{
    mediump vec3 E = L.sky * (0.5 + 0.5 * N.z) + L.ground * (0.5 - 0.5 * N.z);
#if IRIS_SKY
    highp float s = length(vec2(N.xy)), x = dot(vec2(N.xy), vec2(ckWallC.w, ckWallL.w));
    highp vec3 w = ckWallC.rgb * s + ckWallL.rgb * x + ckWallQ.rgb * (x * x / max(s, 1e-3));
    E = max(E + vec3(w * dot(vec3(L.sky), vec3(0.2126, 0.7152, 0.0722))), vec3(0.0));
#endif
    return E;
}
// radiansi lingkungan ke arah pantul R (satuan) untuk kekasaran rough: langit menurut arah, tanah E/pi; makin kasar
// makin merata (rata-rata belahan langit)
mediump vec3 physEnvRadiance(PhysLights L, highp vec3 R, mediump float rough)
{
    mediump vec3 sky = L.sky * PHYS_INV_PI;
    mediump float sharp = 1.0 - smoothstep(0.15, 0.7, rough);
    if(sharp > 0.0 && R.z > -0.4) sky = mix(sky, vec3(physDome(L, R).rgb), sharp);
    mediump float e = 0.03 + 0.25 * rough;                             // lebar horizon di pantulan
    return mix(L.ground * PHYS_INV_PI, sky, smoothstep(-e, e, float(R.z)));
}

// ---------------------------------------------------------------- BRDF
highp float physD_GGX(highp float NoH, highp float a)
{
    highp float a2 = a * a;
    highp float d = (NoH * a2 - NoH) * NoH + 1.0;
    return a2 / (PHYS_PI * d * d + 1e-7);
}
highp float physV_SmithGGX(highp float NoV, highp float NoL, highp float a)   // visibilitas terkorelasi tinggi
{
    highp float a2 = a * a;
    highp float gv = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);
    highp float gl = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
    return 0.5 / (gv + gl + 1e-5);
}
mediump vec3 physF_Schlick(mediump vec3 f0, mediump float VoH)
{
    mediump float f = pow(clamp(1.0 - VoH, 0.0, 1.0), 5.0);      // VoH bisa sedikit > 1 (pembulatan): pow(negatif) = NaN
    return f0 + (1.0 - f0) * f;
}
mediump vec3 physF_SchlickRough(mediump vec3 f0, mediump float NoV, mediump float r)
{
    return f0 + (max(vec3(1.0 - r), f0) - f0) * pow(clamp(1.0 - NoV, 0.0, 1.0), 5.0);
}
// pantulan lingkungan rata-rata seluruh cuping GGX (integral "split-sum" DFG; pendekatan analitik Karis 2014,
// "Physically Based Shading on Mobile"): Fresnel x bayangan-mikro (masking) x distribusi. Schlick-roughness saja
// melebihkan pantulan di sudut menyinggung permukaan kasar (kasar 0.65: 35% vs 7% yang benar) -> garis putih
// di tepi ped/kendaraan.
mediump vec3 physEnvBRDF(mediump vec3 f0, mediump float NoV, mediump float r)
{
    const mediump vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
    const mediump vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
    mediump vec4 q = r * c0 + c1;
    mediump float a004 = min(q.x * q.x, exp2(-9.28 * NoV)) * q.x + q.y;
    mediump vec2 AB = vec2(-1.04, 1.04) * a004 + q.zw;
    return f0 * AB.x + AB.y;
}

struct PhysSurface
{
    mediump vec3  albedo;     // linear
    mediump float roughness;  // kekasaran perseptual 0..1
    mediump vec3  f0;         // reflektansi Fresnel tegak lurus
    mediump float ao;         // oklusi cahaya sekitar 0..1
    mediump float sunVis;     // visibilitas matahari/bulan 0..1
    bool          foliage;    // daun tipis: cahaya tembus dua sisi, tanpa spekular
};

// ---- database material per tekstur (materials.dat, MATERIALS.md)
// Iris mengenali tekstur yang sedang digambar (nama RwTexture dari material RenderWare) dan memasang
// atribut verteks konstan location 7 = (kekasaran, F0, porositas, 2 + jenis) per draw. Nilai < 0 = bawaan shader;
// jenis < 0 (w < 1.5, termasuk atribut bawaan (0,0,0,1)) = tekstur tidak ada di database -> tidak berubah.
//   logam: F0 = warna albedo (konduktor), tanpa difus;  daun: cahaya tembus dua sisi;  lainnya: hanya angka
#define PHYS_MT_GENERIC 0
#define PHYS_MT_METAL   1
#define PHYS_MT_GLASS   2
#define PHYS_MT_FOLIAGE 3
#define PHYS_MT_ASPHALT 4
#define PHYS_MT_CONCRETE 5
#define PHYS_MT_STONE   7
int physMaterialType(highp vec4 m) { return int(m.w + 0.5) - 2; }
void physMaterialDB(inout PhysSurface s, highp vec4 m, inout mediump float porosity)
{
    int t = physMaterialType(m);
    if(t < 0) return;
    if(m.x >= 0.0) s.roughness = m.x;
    if(t == PHYS_MT_METAL) { s.f0 = s.albedo; s.albedo = vec3(0.0); }
    else if(m.y >= 0.0) s.f0 = vec3(m.y);
    if(m.z >= 0.0) porosity = m.z;
    if(t == PHYS_MT_FOLIAGE) s.foliage = true;
}

// ---- kaca jendela & interior palsu
// Kaca bening (n = 1.5) tidak punya pantulan difus: yang terlihat = pantulan Fresnel lingkungan + yang tembus dari
// dalam, (1 - F) T L_dalam. Isi gedung tidak ada di game, jadi ruangan dibuat dari kisi dunia (interior mapping,
// van Dongen 2008): sinar pandang dari titik kaca masuk ke sel ruangan 4 x 4 x 3.2 m, mengenai lantai/langit-
// langit/dinding sel itu (paralaks, tanpa tekstur baru). Penerangan ruangan:
//   siang: faktor cahaya siang 2% dari iluminansi global luar (ruangan jauh lebih gelap dari luar, seperti nyata)
//   malam: lampu ruangan 80-300 lux (rumah..kantor), 3000-4000 K, menyala menurut jam (penghuni) x lampu kota
// Tirai di sebagian jendela (kain, tembus cahaya lampu). Radiansi pre-exposed.
highp float physHash13(highp vec3 p)
{
    p = fract(p * 0.1031);
    p += dot(p, p.zyx + 31.32);
    return fract((p.x + p.y) * p.z);
}
// bagian ruangan dengan lampu menyala menurut jam game (penghuni): sore 65%, tengah malam 35%, dini hari 12%
mediump float physRoomOccupancy(highp float h)
{
    if(h >= 17.0 && h < 22.0) return 0.65;
    if(h >= 22.0) return mix(0.65, 0.45, (h - 22.0) / 2.0);
    if(h < 1.0) return mix(0.45, 0.35, h);
    if(h < 5.0) return mix(0.35, 0.12, (h - 1.0) / 4.0);
    if(h < 7.0) return mix(0.12, 0.35, (h - 5.0) / 2.0);
    return 0.25;
}
mediump vec3 physGlassInterior(highp vec3 wpos, highp vec3 dir, PhysLights L)
{
    const highp vec3 kRoom = vec3(4.0, 4.0, 3.2);
    highp vec3 ro = wpos / kRoom, rd = dir / kRoom;
    highp vec3 cell = floor(ro + rd * 0.002 / max(length(rd), 1e-6));
    highp vec3 sd = step(vec3(0.0), rd);
    highp vec3 rs = vec3(abs(rd.x) < 1e-6 ? 1e-6 : rd.x, abs(rd.y) < 1e-6 ? 1e-6 : rd.y, abs(rd.z) < 1e-6 ? 1e-6 : rd.z);
    highp vec3 t3 = (cell + sd - ro) / rs;                     // jarak ke dinding sel di depan sinar, per sumbu
    highp float t = min(t3.x, min(t3.y, t3.z));
    highp vec3 lp = ro + rd * t - cell;                       // 0..1 di dalam sel
    highp float hr = physHash13(cell + vec3(17.0, 3.0, 5.0));
    highp float hc = physHash13(cell * 1.7 + vec3(2.0, 11.0, 7.0));
    // permukaan yang kena & albedo (linear)
    mediump vec3 alb; mediump float lampK = 1.0;
    if(t == t3.z)
    {
        if(rd.z < 0.0) alb = mix(vec3(0.18, 0.13, 0.09), vec3(0.30, 0.30, 0.28), step(0.5, hr));   // lantai: kayu / ubin
        else { alb = vec3(0.75); lampK = 0.3; }                                                   // langit-langit
    }
    else
    {
        mediump vec3 tint = hr < 0.25 ? vec3(0.80, 0.74, 0.62) : hr < 0.5 ? vec3(0.70, 0.72, 0.74) : hr < 0.75 ? vec3(0.62, 0.68, 0.58) : vec3(0.78, 0.76, 0.72);
        alb = tint * 0.7;
        alb *= mix(0.75, 1.0, smoothstep(0.0, 0.35, lp.z));      // kaki dinding lebih gelap (lantai menghalangi)
    }
    // penerangan
    highp float hour = 12.0;
#if IRIS_PHYSICS_AVAILABLE
    hour = cwTime.x;
#endif
    mediump vec3 Eext = L.sky + L.sun * max(L.sunDir.z, 0.0);
    mediump vec3 Eday = Eext * 0.02;
    mediump float on = step(hr, physRoomOccupancy(hour)) * L.lamps;
    mediump vec3 lampCol = hc < 0.5 ? vec3(1.0, 0.80, 0.58) / 0.836 : vec3(1.0, 0.90, 0.78) / 0.917;   // 3000 / 4000 K, luminans 1
    highp float hl = physHash13(cell * 2.3 + vec3(5.0, 1.0, 13.0));
    mediump vec3 Elamp = lampCol * (mix(80.0, 300.0, hl) * L.pre * on);        // rumah ~80-150 lux, kantor ~300 lux
    mediump vec3 Lin = alb * PHYS_INV_PI * (Eday + Elamp * lampK);
    // tirai (25%): kain tipis 0.25 m di balik kaca, tembus sebagian cahaya ruangan
    if(hc > 0.75)
    {
        mediump vec3 cur = mix(vec3(0.75, 0.70, 0.60), vec3(0.55, 0.20, 0.15), step(0.88, hc));
        Lin = cur * PHYS_INV_PI * (Eday * 1.5 + Elamp * 0.35);
    }
    return Lin;
}

#if IRIS_LIGHTS && IRIS_STAGE_FRAGMENT
// visibilitas lampu dari peta kubus (layer = indeks kubus). v = titik - lampu. Kedalaman peta = kedalaman
// jendela proyeksi perspektif 90 derajat muka kubus (sumbu terbesar |v|). Geser normal 1.5 texel, PCF 4 sampel
// di bidang tegak lurus arah x bilinear perangkat keras.
mediump float physPointShadow(highp float layer, highp vec3 v, highp vec3 N, highp vec4 shd)
{
    highp float n = shd.x, f = shd.y;
    highp vec3 a = abs(v);
    highp float m = max(a.x, max(a.y, a.z));
    if(m >= f) return 1.0;
    highp float texel = 2.0 * clInfo.z;                   // 90 derajat: 2/sisi per satuan jarak sumbu
    highp vec3 p = v + N * (1.5 * texel * m);
    a = abs(p);
    m = max(max(a.x, max(a.y, a.z)), n * 1.01);
    highp float ref = 0.5 * ((f + n) / (f - n) - 2.0 * f * n / ((f - n) * m)) + 0.5;
    highp vec3 d = p / m;
    highp vec3 t1 = normalize(cross(d, abs(d.z) < 0.9 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0)));
    highp vec3 t2 = normalize(cross(d, t1));
    highp float r = 1.5 * texel;
    mediump float s = 0.25 * (texture(IRIS_PointShadow, vec4(d + (t1 * -0.7 + t2 * -0.2) * r, layer), ref) +
                              texture(IRIS_PointShadow, vec4(d + (t1 *  0.2 + t2 * -0.7) * r, layer), ref) +
                              texture(IRIS_PointShadow, vec4(d + (t1 *  0.7 + t2 *  0.2) * r, layer), ref) +
                              texture(IRIS_PointShadow, vec4(d + (t1 * -0.2 + t2 *  0.7) * r, layer), ref));
    return mix(s, 1.0, smoothstep(0.85 * f, f, m));     // tepi jangkauan peta: pudar (cahaya di sana sangat redup)
}

// profil intensitas lampu sorot ke arah l (satuan, dari lampu), relatif terhadap I0. Sama persis dengan
// profil lampu sorot di sisi C++ (fitur lampu titik).
highp float physSpotProfile(highp vec3 l, highp vec3 D, highp vec4 U, highp vec4 P)
{
    highp float c = dot(l, D);
    int prof = int(U.w + 0.5);
    if(prof == 2)
    {
        // lampu dekat (ECE R112): potongan 0.57 derajat di bawah horizon, titik terang 2 derajat di bawahnya,
        // sebar samping +-19 derajat, silau 2% di atas potongan
        if(c <= 0.05) return 0.0;
        highp vec3 Rt = cross(D, U.xyz);
        highp float x = dot(l, Rt) / c, y = dot(l, U.xyz) / c;
        highp float h = exp(-(x / 0.35) * (x / 0.35));
        highp float v;
        if(y < -0.035) { highp float t = (y + 0.035) / 0.10; v = exp(-t * t); }
        else if(y <= -0.01) v = 1.0;
        else { highp float t = (y + 0.01) / 0.008; v = max(exp(-t * t), 0.02 * (1.0 - smoothstep(0.05, 0.25, y))); }
        return h * v;
    }
    if(prof == 3)
    {
        // lampu isyarat kendaraan (ECE R7): berkas sempit mendatar (sigma 11 x 6 derajat) + pendar lemah P.z
        if(c <= 0.0) return 0.0;
        highp float x = dot(l, cross(D, U.xyz)), y = dot(l, U.xyz);
        highp float b = exp(-(x * x * 13.733 + y * y * 45.761));
        return b + (1.0 - b) * P.z * c;
    }
    highp float m = smoothstep(P.y, P.x, c);
    if(prof == 1 && m > 0.0) m *= min(1.0 / max(c * c * c, 1e-6), P.z);
    return m;
}

// jumlah semua lampu titik di titik irisShadeRel: Ed = iradiansi difus (sudah dikali cosinus), Ls = radiansi
// spekular GGX. Hasil pre-exposed (x pre). Daun: cahaya tembus dua sisi seperti matahari, tanpa spekular.
// Spekular sumber berukuran: titik representatif (tabung: titik terdekat dengan sinar pantul) + cuping GGX dilebarkan
// sebesar sudut sumber (Karis 2013, ternormalisasi = energi tetap).
void physPointLights(PhysSurface s, highp vec3 Nh, mediump vec3 N, highp vec3 V, mediump float NoV, highp float pre,
                     out highp vec3 Ed, out highp vec3 Ls)
{
    Ed = vec3(0.0);
    Ls = vec3(0.0);
    int cnt = int(clInfo.x + 0.5);
    highp float a = max(s.roughness * s.roughness, 0.002);
    highp vec3 Rr = reflect(-V, Nh);
    for(int i = 0; i < 32; ++i)
    {
        if(i >= cnt) break;
        highp vec3 v = clPos[i].xyz - irisShadeRel;       // titik -> pusat lampu
        highp float d2 = dot(v, v);
        highp float R2 = clPos[i].w;
        if(d2 >= R2) continue;
        highp float q = d2 / R2;
        highp float win = (1.0 - q * q);
        win *= win;
        highp float src = clShd[i].z;
        highp vec4 ax = clAxis[i];
        int shape = int(ax.w + 0.5);
        highp float irr;                                  // iluminansi per cd, sudah termasuk cosinus permukaan
        highp float emit = 1.0;                           // panel: kosinus pancaran (Lambert satu sisi)
        highp vec3 Lrep = v;                              // titik -> titik representatif (spekular)
        if(shape == 1)
        {
            highp vec3 L0 = v - ax.xyz, L1 = v + ax.xyz;
            highp float l0 = length(L0), l1 = length(L1);
            highp float c0 = dot(vec3(N), L0) / max(l0, 1e-4), c1 = dot(vec3(N), L1) / max(l1, 1e-4);
            if(s.foliage) { c0 = 0.35 + 0.65 * abs(c0); c1 = 0.35 + 0.65 * abs(c1); }
            highp float cs = 0.5 * (c0 + c1);
            if(cs <= 0.0) continue;
            irr = 2.0 * cs / max(l0 * l1 + dot(L0, L1) + 2.0 * src * src, 1e-6);
            highp vec3 Ld = L1 - L0;
            highp float RoLd = dot(Rr, Ld);
            highp float t = clamp((dot(Rr, L0) * RoLd - dot(L0, Ld)) / max(dot(Ld, Ld) - RoLd * RoLd, 1e-6), 0.0, 1.0);
            Lrep = L0 + Ld * t;
        }
        else
        {
            highp vec3 Ldir = v * inversesqrt(max(d2, 1e-8));
            highp float ndl = dot(vec3(N), Ldir);
            if(s.foliage) ndl = 0.35 + 0.65 * abs(ndl);
            if(ndl <= 0.0) continue;
            irr = ndl / (d2 + src * src);
            if(shape == 2)
            {
                // cakram menghadap normal: titik di belakang bidang gelap, tepat di bidang masih melihat tepi cakram
                emit = clamp((dot(ax.xyz, -v) + 0.5 * src) * inversesqrt(d2 + src * src), 0.0, 1.0);
                if(emit <= 0.0) continue;
                irr *= emit;
            }
            else if(shape == 3)
            {
                // sorot: profil intensitas ke arah titik (cakram sumber menghadap arah sorot)
                emit = physSpotProfile(-Ldir, ax.xyz, clSpotU[i], clSpotP[i]);
                if(emit <= 1e-4) continue;
                irr *= emit;
            }
        }
        highp float vis = 1.0;
        highp float layer = clCol[i].w;
        if(layer > -0.5)
        {
            vis = physPointShadow(layer, -v, vec3(N), clShd[i]);
            if(vis <= 0.0) continue;
        }
        Ed += clCol[i].rgb * (win * vis * irr);
#if PHYS_SPECULAR
        if(!s.foliage)
        {
            highp float dl2 = dot(Lrep, Lrep);
            highp float dl = sqrt(dl2);
            highp vec3 Ls_ = Lrep / max(dl, 1e-4);
            highp float nls = dot(vec3(N), Ls_);
            if(nls > 0.0)
            {
                highp float as = min(a + src / (2.0 * dl + 1e-4), 1.0);
                highp float norm = 1.0;
                if(shape == 1) norm = as / min(as + 0.5 * length(ax.xyz) / (dl + 1e-4), 1.0);   // cahaya tersebar sepanjang tabung
                highp vec3 H = normalize(Ls_ + V);
                highp float NoH = max(dot(Nh, H), 0.0);
                mediump float VoH = max(dot(V, H), 0.0);
                highp float sp = physD_GGX(NoH, as) * physV_SmithGGX(NoV, nls, as);
                Ls += min(sp, 64.0) * vec3(physF_Schlick(s.f0, VoH)) * clCol[i].rgb * (win * vis * emit * norm * nls / (dl2 + src * src));
            }
        }
#endif
    }
    Ed = min(Ed * pre, vec3(30000.0));                    // batas fp16 (mediump) setelah dijumlah
    Ls = min(Ls * pre, vec3(30000.0));
}
#endif

// radiansi keluar (pre-exposed) dari satu titik, dipisah: difus (ikut tertutup alpha kaca) & pantulan
// (spekular matahari + lingkungan, Fresnel). extraIrr = iradiansi tambahan (lampu), sudah pre-exposed.
// envRad = radiansi lingkungan ke arah pantulan (pre-exposed): physEnvRadiance (langit menurut arah, tanah) atau
// peta pantulan game.
// V highp: di GPU mediump = fp16, arah setengah (H) terkuantisasi ~5e-4 -> kilau permukaan licin berbintik.
void physShadeParts(PhysSurface s, PhysLights L, mediump vec3 N, highp vec3 V, mediump vec3 extraIrr,
                    mediump vec3 envRad, out mediump vec3 diff, out mediump vec3 spec)
{
    highp vec3 Nh = N;
    // normal hasil interpolasi verteks di siluet sering menghadap menjauh dari kamera (dot < 0): permukaan itu
    // sebenarnya tidak terlihat. Normal dibengkokkan sedikit ke arah kamera (sudut pandang maks ~89 derajat).
    highp float nv0 = dot(Nh, V);
    if(nv0 < 0.02) Nh = normalize(Nh + V * (0.02 - nv0));
    mediump float NoV  = clamp(dot(Nh, V), 1e-4, 1.0);
    mediump vec3  Na   = N;                              // normal untuk cahaya sekitar
    mediump float ndlS = dot(N, L.sunDir);
    mediump float ndlM = dot(N, L.moonDir);
    if(s.foliage)
    {
        ndlS = 0.35 + 0.65 * abs(ndlS);      // daun: sisi belakang ikut diterangi (transmisi)
        ndlM = 0.35 + 0.65 * abs(ndlM);
        Na   = vec3(0.5 * N.xy, 0.5 * N.z + 0.15);
    }
    ndlS = max(ndlS, 0.0);
    ndlM = max(ndlM, 0.0);

    // bayangan awan (di jalur deferred: hdr_deferred)
#if IRIS_CLOUDS && IRIS_STAGE_FRAGMENT
    if(!irisDefer && irisPointLit) { mediump float ck = physCloudShadow(irisShadeRel); L.sun *= ck; L.moon *= ck; }
#endif
    mediump vec3 Edir = (L.sun * ndlS + L.moon * ndlM) * s.sunVis;
#if IRIS_DEFERRED && IRIS_STAGE_FRAGMENT
    if(irisDefer)
    {
        // cahaya langsung matahari/bulan (dengan bayangan) & lampu titik: hdr_deferred, dari G-buffer
        irisDefAlbedo = s.albedo; irisDefF0 = s.f0; irisDefRough = s.roughness; irisDefN = N;
        irisDefFoliage = s.foliage; irisDefK = s.sunVis;
        Edir = vec3(0.0);
    }
#endif
    mediump vec3 Eamb = physAmbient(L, Na) * s.ao;
    diff = s.albedo * PHYS_INV_PI * (Edir + Eamb + extraIrr) * (1.0 - s.f0);
    spec = vec3(0.0);
    irisAmbDiff = s.albedo * PHYS_INV_PI * Eamb * (1.0 - s.f0);
    irisAmbSpec = vec3(0.0);

#if PHYS_SPECULAR
    if(!s.foliage)
    {
        highp float a = max(s.roughness * s.roughness, 0.002);
        highp vec3 Ls = L.sunDir;
#if IRIS_DEFERRED && IRIS_STAGE_FRAGMENT
        if(!irisDefer)
#endif
        {
        highp vec3 H = normalize(Ls + V);
        highp float NoH = max(dot(Nh, H), 0.0);
        mediump float VoH = max(dot(V, H), 0.0);
        highp float sp = physD_GGX(NoH, a) * physV_SmithGGX(NoV, ndlS, a);
        spec += min(sp, 64.0) * physF_Schlick(s.f0, VoH) * L.sun * ndlS * s.sunVis;
        }
        mediump vec3 envS = physEnvBRDF(s.f0, NoV, s.roughness) * envRad * s.ao;
        spec += envS;
        irisAmbSpec = envS;
    }
#endif
#if IRIS_LIGHTS && IRIS_STAGE_FRAGMENT
    if(irisPointLit && !irisDefer)
    {
        highp vec3 pEd, pLs;
        physPointLights(s, Nh, N, V, NoV, L.pre, pEd, pLs);
        diff += s.albedo * PHYS_INV_PI * pEd * (1.0 - s.f0);
        spec += pLs;
    }
#endif
    irisAmbL = irisAmbDiff + irisAmbSpec;
}

mediump vec3 physShade(PhysSurface s, PhysLights L, mediump vec3 N, highp vec3 V, mediump vec3 extraIrr)
{
    mediump vec3 d, sp;
    mediump vec3 env = physEnvRadiance(L, reflect(-V, vec3(N)), s.roughness);
    env = mix(env, irisProbe.rgb, irisProbe.a);       // sekitar yang pernah terlihat (probe), di luar layar
    env = mix(env, irisSSR.rgb, irisSSR.a);           // gedung & lampu dari pantulan layar, langit fisika di luarnya
    physShadeParts(s, L, N, V, extraIrr, env, d, sp);
    return d + sp;
}

// ---------------------------------------------------------------- permukaan basah
// Kebasahan global cwSurface.x & isi genangan cwMoonIrr.w dihitung Iris (hujan, matahari, waktu game).
// Albedo basah (Lekner & Dorf 1988): air mengisi pori, cahaya yang terpantul balik di batas air-udara
// (pantulan internal total) mendapat kesempatan lagi diserap permukaan:
//   a' = a (1 - re)(1 - ri) / (1 - a ri),  re = 0.066 (pantulan difus luar air n = 1.333),
//   ri = 1 - (1 - re) / n^2 = 0.474 (pantulan difus dari dalam lapisan air)
mediump vec3 physWetAlbedo(mediump vec3 a)
{
    return a * (0.934 * 0.526) / (1.0 - 0.474 * a);
}
// kebasahan setempat: global x keterbukaan ke hujan (0 teduh .. 1 terbuka) x arah permukaan
// (atap/jalan penuh, dinding sebagian karena hujan miring, langit-langit kering)
mediump float physWetLocal(mediump float exposure, mediump float nz)
{
#if PHYS_WET && IRIS_PHYSICS_AVAILABLE
    mediump float orient = mix(PHYS_WET_WALL, 1.0, clamp(nz, 0.0, 1.0)) * smoothstep(-0.6, -0.2, nz);
    return clamp(cwSurface.x * exposure * orient, 0.0, 1.0);
#else
    return 0.0;
#endif
}
mediump float physPuddleLevel()
{
#if PHYS_WET && PHYS_PUDDLE && IRIS_PHYSICS_AVAILABLE
    return clamp(cwMoonIrr.w, 0.0, 1.0);
#else
    return 0.0;
#endif
}
// material basah: porosity 0 (kaca, logam, cat) .. 1 (beton, aspal, tanah)
void physApplyWet(inout PhysSurface s, mediump float w, mediump float porosity)
{
    if(w <= 0.0) return;
    s.albedo    = mix(s.albedo, physWetAlbedo(s.albedo), w * porosity);
    // lapisan air menutup kekasaran mikro; bahan berpori menyerap dulu (kilap muncul belakangan)
    s.roughness = mix(s.roughness, min(s.roughness, PHYS_WET_ROUGHNESS), w * mix(1.0, 0.6, porosity) * w);
    s.f0        = mix(s.f0, vec3(0.02), w * 0.5);
}

highp float physHash12(highp vec2 p)           // tanpa sin: stabil untuk koordinat dunia besar
{
    highp vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
highp float physValueNoise(highp vec2 p)
{
    highp vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    highp float a = physHash12(i), b = physHash12(i + vec2(1.0, 0.0));
    highp float c = physHash12(i + vec2(0.0, 1.0)), d = physHash12(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}
// medan cekungan (rata-rata 0.5, simpangan 0.158): genangan terisi dari nilai tertinggi
highp float physPuddleField(highp vec2 wxy)
{
    return 0.65 * physValueNoise(wxy * 0.25) + 0.35 * physValueNoise(wxy * 0.7692 + 17.0);
}
// ambang medan untuk luas genangan = cover (0..1), dari sebaran medan (logistik ~ normal)
highp float physPuddleThreshold(mediump float cover)
{
    highp float q = clamp(1.0 - cover, 0.001, 0.999);
    return 0.5 + 0.0929 * log(q / (1.0 - q));
}
// riak tetes hujan: cincin melebar (~0.25 m/s, radius maks 15 cm, umur 0.6 s) dari titik acak per sel 0.3 m
// (sel tanpa tetes saat gerimis).
// fw = lebar piksel di permukaan (m): cincin dilebarkan & diredam sesuai, supaya tidak berkedip di kejauhan.
// Hasil = kemiringan permukaan air (xy) untuk normal (-g, 1).
mediump vec2 physRipples(highp vec2 wxy, highp float t, mediump float rain, mediump float fw)
{
    highp float wr = max(0.012, fw);                                       // lebar cincin (m)
    mediump float amp = 0.012 / wr;
    highp vec2 q = wxy / 0.3;
    highp vec2 c0 = floor(q);
    mediump vec2 g = vec2(0.0);
    for(int y = -1; y <= 1; ++y)
    for(int x = -1; x <= 1; ++x)
    {
        highp vec2 c = c0 + vec2(float(x), float(y));
        highp float h1 = physHash12(c), h2 = physHash12(c + 71.3), h3 = physHash12(c + 13.7);
        if(h3 > rain) continue;
        highp vec2 d = (q - (c + 0.2 + 0.6 * vec2(h1, h2))) * 0.3;        // meter
        highp float r = length(d);
        highp float tt = fract(t * 1.6 + h1 * 7.0 + h2 * 3.0);             // umur cincin 0..1 (0.6 s)
        highp float x0 = (r - tt * 0.15) / wr;                             // jarak ke puncak cincin
        mediump float env = exp(-x0 * x0) * (1.0 - tt) * (1.0 - tt);
        g += (d / max(r, 1e-4)) * (cos(x0 * 2.2) * env);
    }
    return g * (PHYS_RIPPLE_STRENGTH * amp);
}
// ---- specular anti-aliasing (Tokuyoshi & Kaplanyan 2019 "Improved Geometric Specular AA")
// Satu piksel melihat sepetak permukaan yang normalnya berubah (lengkung mobil, gelombang, tepi genangan di
// kejauhan). Lobus GGX sempit dievaluasi di satu normal -> kilau muncul/hilang antar piksel & frame (berkedip).
// Rata-rata NDF di petak piksel ~ GGX dengan alpha^2 ditambah variansi normal di filter piksel:
//   sigma^2 = (|dN/dx|^2 + |dN/dy|^2) / (2 pi) (filter piksel),  alpha'^2 = alpha^2 + min(2 sigma^2, 0.18)
// Permukaan rata (dN = 0) tidak berubah; kekasaran perseptual = sqrt(alpha).
// Turunan layar dihitung di awal main (sebelum discard: turunan sesudah discard tidak terdefinisi di GLES) dari
// normal verteks (air: dari kemiringan gelombang), hasilnya alpha^2 tambahan di irisSpecAAK.
highp float irisSpecAAK = 0.0;
void physSpecularAAPrep(highp vec3 n)
{
#if PHYS_SPECULAR_AA && IRIS_STAGE_FRAGMENT
    highp vec3 N = n * inversesqrt(max(dot(n, n), 1e-8));
    highp vec3 dx = dFdx(N), dy = dFdy(N);
    irisSpecAAK = min(0.3183099 * (dot(dx, dx) + dot(dy, dy)), 0.18);
#endif
}
mediump float physSpecularAA(mediump float rough)
{
#if PHYS_SPECULAR_AA
    highp float a = rough * rough;
    return sqrt(sqrt(min(a * a + irisSpecAAK, 1.0)));
#else
    return rough;
#endif
}

// kilau matahari/bulan di air tenang. Lobus spekular umum dibatasi 64 (cegah titik terlalu terang di bahan
// mengkilap); air genangan hampir cermin, jadi pantulan cakram matahari/bulan (diameter 0.53 derajat)
// hilang. Di sini cakram dimodelkan sebagai kekasaran minimum a = 0.004 (sebaran pantulan ~ ukuran cakram),
// dan hanya bagian DI ATAS batas 64 yang ditambahkan (sisanya sudah dihitung physShadeParts).
mediump vec3 physDiscGlint(highp vec3 N, highp vec3 V, highp vec3 Ldir, mediump vec3 E, mediump float rough, mediump vec3 f0)
{
    highp float ndl = dot(N, Ldir);
    if(ndl <= 0.0) return vec3(0.0);
    highp float a = max(rough * rough, 0.004);
    highp vec3 H = normalize(Ldir + V);
    highp float sp = physD_GGX(max(dot(N, H), 0.0), a) * physV_SmithGGX(clamp(dot(N, V), 1e-4, 1.0), ndl, a);
    return min(max(sp - 64.0, 0.0), 30000.0) * physF_Schlick(f0, max(dot(V, H), 0.0)) * E * ndl;
}

// ---- normal detail prosedural
// Aspal, beton & batu punya relief milimeter-sentimeter (butir agregat, sambungan, gelombang perataan) yang
// tidak ada di tekstur/geometri game. Saat basah kekasaran turun dan relief itu yang memecah kilau menjadi bintik
// & garis memanjang. Medan tinggi = 3 oktaf value noise dunia (turunan analitik), kemiringan = tinggi x frekuensi:
//   aspal  : butir 12 mm / 1.2 mm, agregat 75 mm / 1.5 mm, gelombang 0.5 m / 4 mm
//   beton  : 10 mm / 0.4 mm, 80 mm / 1 mm, 0.6 m / 3 mm;   batu: 30 mm / 2 mm, 0.15 m / 4 mm, 0.8 m / 6 mm
// Oktaf yang lebih kecil dari ~4 piksel dipudarkan (tidak berkedip) dan variansi kemiringannya dipindah ke
// kekasaran (irisSpecAAK, seperti specular AA): energi kilau tetap, hanya sebarannya. Kisi diulang tiap 48 m (presisi
// highp di koordinat dunia besar; 48 m kelipatan semua panjang gelombang -> tanpa sambungan).
highp vec3 physNoiseD(highp vec2 x, highp float per)          // (nilai, d/dx, d/dy), periode per (sel)
{
    highp vec2 i = floor(x), f = x - i;
    highp vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    highp vec2 du = 30.0 * f * f * (f * (f - 2.0) + 1.0);
    highp float a = physHash12(mod(i, per)), b = physHash12(mod(i + vec2(1.0, 0.0), per));
    highp float c = physHash12(mod(i + vec2(0.0, 1.0), per)), d = physHash12(mod(i + vec2(1.0, 1.0), per));
    highp float k1 = b - a, k2 = c - a, k4 = a - b - c + d;
    return vec3(a + k1 * u.x + k2 * u.y + k4 * u.x * u.y, du * (vec2(k1, k2) + k4 * u.yx));
}
void physDetailOctave(highp vec2 p, highp float lambda, highp float height, mediump float fw, inout highp vec2 g, inout highp float var)
{
    highp float f = 1.0 / lambda, s = height * f;
    highp float vis = 1.0 - smoothstep(0.125 * lambda, 0.25 * lambda, fw);       // >= 4 piksel per panjang gelombang
    if(vis > 0.0) g += vis * s * physNoiseD(p * f + vec2(float(lambda * 977.0)), floor(48.0 * f + 0.5)).yz;
    var += (1.0 - vis * vis) * s * s * 0.48;                                        // E[(dn/dx)^2] ~ 0.24 per sumbu, x2
}
void physDetailNormal(inout mediump vec3 N, highp vec2 wxy, mediump float fw, int type)
{
#if PHYS_DETAIL_NORMAL && IRIS_STAGE_FRAGMENT
    if(N.z < 0.7) return;                                                           // jalan, trotoar, lantai
    highp vec2 p = mod(wxy, 48.0), g = vec2(0.0);
    highp float var = 0.0;
    if(type == 4)      { physDetailOctave(p, 0.012, 0.0012, fw, g, var); physDetailOctave(p, 0.075, 0.0015, fw, g, var); physDetailOctave(p, 0.5, 0.004, fw, g, var); }
    else if(type == 5) { physDetailOctave(p, 0.01, 0.0004, fw, g, var); physDetailOctave(p, 0.08, 0.001, fw, g, var); physDetailOctave(p, 0.6, 0.003, fw, g, var); }
    else if(type == 7) { physDetailOctave(p, 0.03, 0.002, fw, g, var); physDetailOctave(p, 0.15, 0.004, fw, g, var); physDetailOctave(p, 0.8, 0.006, fw, g, var); }
    else return;
    N = normalize(vec3(N.xy - g * N.z, N.z));
    irisSpecAAK = min(irisSpecAAK + var, 0.18);
#endif
}

// ---- relief, celah & kekasaran per piksel dari gambar tekstur
// Tekstur game hanya punya warna. Tanpa peta normal & kekasaran, satu dinding bata memantul seperti papan rata. Di sini
// terang-gelap tekstur dibaca sebagai tinggi permukaan (nat bata, retak & serat = lebih gelap = lebih rendah):
//   normal    : beda tinggi ke texel sebelah (u & v), dibawa ke ruang dunia lewat turunan layar posisi & UV (gradien
//               permukaan, Mikkelsen 2010; tanpa data tangen). Kemiringan per texel, jadi sama di tekstur besar & kecil
//   celah     : lebih gelap dari sekitarnya (mip +3) -> cahaya sekitar berkurang
//   kekasaran : bagian aus/bersih lebih licin, celah & kotoran lebih kasar; aspal terbalik (ter gelap lebih licin)
// Mip paling halus dilewati (noise blok kompresi). Di kejauhan relief dipudarkan ke kekasaran (tidak berkedip).
// 4 sampel tekstur, tanpa tekstur baru. Kaca, daun & kendaraan tidak ikut.
highp vec3  irisRelU = vec3(0.0), irisRelV = vec3(0.0);     // arah u & v naik di dunia (satuan)
highp float irisRelLod = 16.0;
void physTexReliefPrep(highp vec3 rel, highp vec2 uv, highp vec2 size)      // sebelum discard (turunan layar)
{
#if PHYS_TEX_PBR && IRIS_STAGE_FRAGMENT
    highp vec3 px = dFdx(rel), py = dFdy(rel);
    highp vec2 ux = dFdx(uv), uy = dFdy(uv);
    highp vec3 n = cross(px, py), r1 = cross(py, n), r2 = cross(n, px);
    highp vec2 tx = ux * size, ty = uy * size;
    highp vec3 gu = tx.x * r1 + ty.x * r2, gv = tx.y * r1 + ty.y * r2;     // det = |n|^2 > 0: tandanya sudah benar
    highp float lu = dot(gu, gu), lv = dot(gv, gv);
    if(lu > 0.0) irisRelU = gu * inversesqrt(lu);
    if(lv > 0.0) irisRelV = gv * inversesqrt(lv);
    irisRelLod = max(0.5 * log2(max(max(dot(tx, tx), dot(ty, ty)), 1e-12)), PHYS_TEX_MINLOD);
#endif
}
// x relief, y kekasaran (+ = gelap lebih kasar), z celah, w kekasaran dari beda dua arah (nat keramik)
mediump vec4 physTexReliefK(int t)
{
    if(t == 6)  return vec4(1.6, 0.35, 0.8, 0.0);      // bata
    if(t == 7)  return vec4(1.8, 0.35, 0.8, 0.0);      // batu
    if(t == 8)  return vec4(1.2, 0.45, 0.6, 0.0);      // kayu
    if(t == 5)  return vec4(1.0, 0.45, 0.5, 0.0);      // beton
    if(t == 4)  return vec4(0.8, -0.45, 0.5, 0.0);     // aspal
    if(t == 9)  return vec4(1.5, 0.10, 0.8, 0.0);      // rumput
    if(t == 10) return vec4(1.5, 0.20, 0.7, 0.0);      // tanah
    if(t == 11) return vec4(0.9, 0.20, 0.4, 0.0);      // pasir
    if(t == 12) return vec4(0.8, 0.0, 0.4, 0.6);       // keramik
    if(t == 1)  return vec4(0.7, 0.60, 0.4, 0.0);      // logam
    if(t == 15) return vec4(0.7, 0.55, 0.5, 0.0);      // cat
    if(t == 16) return vec4(0.8, 0.10, 0.5, 0.0);      // kain
    if(t == 13 || t == 14) return vec4(0.5, 0.30, 0.3, 0.0);   // plastik, karet
    if(t == PHYS_MT_GLASS || t == PHYS_MT_FOLIAGE) return vec4(0.0);
    return vec4(0.6, 0.30, 0.4, 0.0);                  // umum / tidak dikenal
}
#if PHYS_TEX_PBR && IRIS_STAGE_FRAGMENT
// hasil = geseran normal; ditambahkan lewat physTexReliefApply SETELAH hujan (genangan memakai normal rata)
mediump vec3 physTexRelief(sampler2D t, highp vec2 uv, int type, inout PhysSurface s)
{
    mediump float vis = 1.0 - smoothstep(3.0, 5.0, irisRelLod);
    if(vis <= 0.0 || s.foliage) return vec3(0.0);
    mediump vec4 k = physTexReliefK(type);
    if(k.x <= 0.0) return vec3(0.0);
    const mediump vec3 lw = vec3(0.299, 0.587, 0.114);
    highp vec2 d = exp2(irisRelLod) / vec2(textureSize(t, 0));
    mediump vec4 c4 = textureLod(t, uv, irisRelLod);
    mediump vec4 u4 = textureLod(t, uv + vec2(d.x, 0.0), irisRelLod), v4 = textureLod(t, uv + vec2(0.0, d.y), irisRelLod);
    mediump vec4 l4 = textureLod(t, uv, irisRelLod + 3.0);
    mediump float c = dot(c4.rgb, lw), low = dot(l4.rgb, lw), inv = 1.0 / (low + 0.12);
    // texel tembus (pagar, daun) tidak punya warna yang berarti: dianggap setinggi titik ini
    mediump vec2 g = vec2((dot(u4.rgb, lw) - c) * step(0.5, u4.a), (dot(v4.rgb, lw) - c) * step(0.5, v4.a)) * (inv * k.x * float(PHYS_TEX_RELIEF) * PHYS_TEX_SLOPE);
    g *= vis / (1.0 + 0.8 * length(g));                                 // paling miring ~50 derajat
    mediump float e = l4.a < 0.9 ? 0.0 : clamp((c - low) * inv, -0.6, 0.6) * vis;
    s.ao *= 1.0 + min(e, 0.0) * min(k.z * float(PHYS_TEX_RELIEF) * 1.5, 1.6);
    s.roughness = clamp(s.roughness + (abs(e) * k.w - e * k.y) * float(PHYS_TEX_ROUGH), 0.05, 1.0);
    irisSpecAAK = min(irisSpecAAK + (1.0 - vis) * 0.02 * k.x, 0.18);
    return -vec3(g.x * irisRelU + g.y * irisRelV);
}
// air mengisi celah: permukaan datar yang basah hampir rata (pantulan lampu tetap memanjang), dinding hanya berlapis
// tipis, genangan rata sepenuhnya. wet = (kebasahan, genangan)
void physTexReliefApply(inout mediump vec3 N, mediump vec3 dn, mediump vec2 wet)
{
    mediump float film = wet.x * mix(0.35, PHYS_TEX_FILL, smoothstep(0.3, 0.8, N.z));
    N = normalize(N + dn * ((1.0 - film) * (1.0 - wet.y)));
}
#endif

// ---- tetesan air di kendaraan
// Cat berlapis lilin & kaca menolak air (sudut kontak ~60-90 derajat): hujan membentuk butir, bukan lapisan. Butir =
// tutup bola berjari-jari dasar r (1.2-3.6 mm), sudut kontak 60 derajat -> bola R = r / sin60, normal di dalam butir
// = normal bola (tepi miring 60 derajat) -> kilau matahari/lampu jadi titik-titik terang. Pola di ruang objek
// (ikut bergerak dengan kendaraan), proyeksi ke bidang sumbu objek yang paling tegak lurus permukaan. Kerapatan =
// kebasahan x arah (atap & kap penuh, samping sedikit, bawah kering). Butir lebih kecil dari piksel dipudarkan dan
// kemiringannya pindah ke kekasaran (dari jauh cat basah tampak berkilau buram, tidak berkedip).
void physVehicleDroplets(inout PhysSurface s, inout mediump vec3 N, highp vec3 op, mediump vec3 on,
                         mediump vec3 ax, mediump vec3 ay, mediump vec3 az, mediump float w, mediump float fw)
{
#if PHYS_WET && IRIS_STAGE_FRAGMENT
    mediump float dens = w * PHYS_DROP_DENSITY * smoothstep(-0.2, 0.6, N.z);
    if(dens <= 0.01) return;
    // bidang proyeksi: sumbu objek dengan |normal| terbesar
    highp vec2 uv; mediump vec3 U, Vv;
    mediump vec3 an = abs(on);
    if(an.z >= an.x && an.z >= an.y)      { uv = op.xy; U = ax; Vv = ay; }
    else if(an.x >= an.y)                 { uv = op.yz; U = ay; Vv = az; }
    else                                  { uv = op.xz; U = ax; Vv = az; }
    U = normalize(U - N * dot(U, N)); Vv = normalize(Vv - N * dot(Vv, N) - U * dot(Vv, U));
    const highp float S = 0.008;                              // sel 8 mm
    mediump float vis = 1.0 - smoothstep(0.5 * S, 1.0 * S, fw);
    irisSpecAAK = min(irisSpecAAK + (1.0 - vis) * dens * 0.06, 0.18);
    if(vis <= 0.0) return;
    highp vec2 q = uv / S, ci = floor(q);
    highp vec2 best = vec2(0.0); highp float bz = -1.0, bR = 1.0;
    for(int j = -1; j <= 1; ++j)
    for(int i = -1; i <= 1; ++i)
    {
        highp vec2 c = ci + vec2(float(i), float(j));
        highp float h1 = physHash12(c), h2 = physHash12(c + 19.19), h3 = physHash12(c + 47.7);
        if(h3 > dens) continue;
        highp vec2 ctr = c + 0.5 + (vec2(h1, h2) - 0.5) * 0.5;
        highp float r = 0.15 + 0.3 * h1;                     // jari-jari dasar (sel), 1.2..3.6 mm
        highp float R = r * 1.1547;                          // sudut kontak 60 derajat
        highp vec2 d = q - ctr;
        highp float d2 = dot(d, d);
        if(d2 < r * r)
        {
            highp float z = sqrt(R * R - d2);
            if(z > bz) { bz = z; best = d; bR = R; }
        }
    }
    if(bz < 0.0) return;
    mediump vec3 Nd = normalize(best.x * U + best.y * Vv + bz * N);
    N = normalize(mix(N, Nd, vis));
    s.roughness = mix(s.roughness, 0.02, vis);
    s.f0 = mix(s.f0, vec3(0.02), vis);
#endif
}

// ---- aliran air di dinding & kaca
// Hujan yang mengenai permukaan tegak mengalir turun sebagai alur (rivulet): di kaca alur sempit 1.5-3.5 mm berpenampang
// setengah silinder (air licin, normal miring ke samping sampai ~45 derajat -> garis kilau), dengan kepala tetesan yang
// meluncur turun 0.1-0.35 m/s; di dinding berpori alur melebar jadi noda basah 6-16 mm (albedo basah penuh) dengan
// lapisan air mengkilap di tengah. Alur putus-sambung & berkelok pelan, kerapatan = hujan x keterbukaan x ketegakan.
// Arah alur: sepanjang dinding (garis singgung horizontal), turun mengikuti gravitasi. Alur lebih sempit dari ~3 piksel
// dipudarkan: dinding -> rata-rata noda; kaca -> kemiringan pindah ke kekasaran.
void physWallStreaks(inout PhysSurface s, inout mediump vec3 N, highp vec3 wpos, mediump float exposure,
                     mediump float fw, bool glass)
{
#if PHYS_WET && PHYS_STREAKS && IRIS_PHYSICS_AVAILABLE && IRIS_STAGE_FRAGMENT
    mediump float wallF = 1.0 - smoothstep(0.3, 0.6, abs(N.z));
    mediump float amount = cwWeather.w * exposure * wallF;
    if(amount < 0.02) return;
    mediump vec3 T = vec3(-N.y, N.x, 0.0);
    highp float tl = length(T.xy);
    if(tl < 1e-3) return;
    T /= tl;
    highp float u = dot(wpos.xy, T.xy), v = wpos.z, t = cwTime.w;     // highp: ~0.5 mm di 4 km, cukup untuk alur
    highp float colW = glass ? 0.05 : 0.12;
    highp float ci = floor(u / colW);
    highp float best = 2.0, bx = 0.0, bw = 0.0;                 // |x| terdekat (penampang -1..1)
    mediump float cover = 0.0;                                     // bagian lebar yang tertutup air (rata-rata, untuk jauh)
    for(int k = -1; k <= 1; ++k)
    {
        highp float c = ci + float(k);
        highp float h1 = physHash12(vec2(c, 7.31)), h2 = physHash12(vec2(c, 19.7)), h3 = physHash12(vec2(c, 41.3));
        if(h3 > amount * 0.85) continue;
        // alur putus-sambung: ruas 0.4-1.2 m, 70% berisi air
        highp float segL = 0.4 + 0.8 * h2;
        if(fract(v / segL + h1 * 7.0) > 0.7) continue;
        highp float w = glass ? 0.0015 + 0.002 * h1 : 0.006 + 0.01 * h1;
        // kepala tetesan yang meluncur (kaca): melebar 1.8x
        if(glass && fract(v * 0.8 + t * (0.1 + 0.25 * h2) + h3 * 5.0) < 0.06) w *= 1.8;
        highp float ctr = (c + 0.5 + (h1 - 0.5) * 0.6) * colW + 0.004 * sin(v * (3.0 + 4.0 * h2) + h1 * 6.283) + 0.002 * sin(v * 17.0 + h3 * 6.283);
        highp float x = (u - ctr) / w;
        cover += 2.0 * w / colW;
        if(abs(x) < abs(best)) { best = x; bw = w; }
    }
    highp float wNom = glass ? 0.0025 : 0.011;                    // lebar alur rata-rata
    mediump float vis = 1.0 - smoothstep(1.5 * wNom, 3.0 * wNom, fw);
    if(abs(best) < 1.0 && vis > 0.0)
    {
        mediump float x = float(best);
        mediump float h = sqrt(max(1.0 - x * x, 0.0));
        if(glass)
        {
            mediump vec3 Nr = normalize(N + T * x);               // penampang lengkung, tepi miring 45 derajat
            N = normalize(mix(N, Nr, vis));
            s.roughness = mix(s.roughness, 0.02, vis);
            s.f0 = mix(s.f0, vec3(0.02), vis);
        }
        else
        {
            s.albedo = mix(s.albedo, physWetAlbedo(s.albedo), vis);                 // noda basah selebar alur
            s.roughness = mix(s.roughness, min(s.roughness, 0.08), vis * h);       // lapisan air di tengah
            s.f0 = mix(s.f0, vec3(0.02), vis * h * 0.5);
        }
    }
    // bagian yang terlalu kecil untuk piksel: rata-rata
    mediump float far = (1.0 - vis) * min(cover, 1.0);
    if(glass) irisSpecAAK = min(irisSpecAAK + far * 0.08, 0.18);
    else s.albedo = mix(s.albedo, physWetAlbedo(s.albedo), far);
#endif
}

// genangan + basah untuk permukaan di wxy (posisi dunia). exposure 0..1, dist = jarak kamera (m),
// fw = lebar piksel di permukaan (m, dari fwidth sebelum discard). Mengubah s & N; hasil (kebasahan, genangan).
mediump vec2 physWetSurface(inout PhysSurface s, inout mediump vec3 N, highp vec2 wxy, mediump float exposure,
                            mediump float porosity, highp float dist, mediump float fw)
{
    mediump float w = physWetLocal(exposure, N.z);
    mediump float pud = 0.0;
#if PHYS_WET && IRIS_PHYSICS_AVAILABLE
    mediump vec3 dryAlb = s.albedo;
#if PHYS_PUDDLE
    mediump float P = physPuddleLevel() * exposure;
    if(P > 0.01 && N.z > PHYS_PUDDLE_FLAT)
    {
        highp float n = physPuddleField(wxy);
        highp float t = physPuddleThreshold(P * PHYS_PUDDLE_COVER);
        mediump float flatF = smoothstep(PHYS_PUDDLE_FLAT, PHYS_PUDDLE_FLAT + 0.02, N.z);
        pud = smoothstep(t - 0.015, t + 0.015, n) * flatF;
        w = max(w, smoothstep(t - 0.10, t, n) * flatF * P);              // tepi genangan lembap
    }
#endif
    physApplyWet(s, w, porosity);
    if(pud > 0.0)
    {
        mediump vec3 up = vec3(0.0, 0.0, 1.0);
#if PHYS_RIPPLE
        mediump float rain = cwWeather.w;
        if(rain > 0.02 && dist < PHYS_RIPPLE_DIST)
        {
            mediump vec2 g = physRipples(wxy, cwTime.w, rain, fw) * (1.0 - smoothstep(0.6 * PHYS_RIPPLE_DIST, PHYS_RIPPLE_DIST, float(dist)));
            up = normalize(vec3(-g, 1.0));
        }
#endif
        s.albedo    = mix(s.albedo, physWetAlbedo(dryAlb), pud);
        s.roughness = mix(s.roughness, PHYS_PUDDLE_ROUGHNESS, pud);
        s.f0        = mix(s.f0, vec3(0.02), pud);
        N           = normalize(mix(N, up, pud));
    }
#endif
    return vec2(w, pud);
}

// keterbukaan langit dari cahaya tabrakan game (ped/kendaraan/objek, #4), 0 teduh .. 1 terbuka.
// c = atribut konstan 8 dari Iris (feature/wet) per entitas: x nibble siang CPhysical::m_lightingFromCollision / 15
// (kolong jembatan, terowongan, gang), y 1 = diketahui (0: bukan entitas fisik / malam -> terbuka).
mediump float physColShade(highp vec4 c)
{
#if PHYS_COL_SHADE && IRIS_PHYSICS_AVAILABLE
    if(c.y < 0.5) return 1.0;
    return clamp((float(c.x) - PHYS_COL_SHADE_LO) / (PHYS_COL_SHADE_HI - PHYS_COL_SHADE_LO), 0.0, 1.0);
#else
    return 1.0;
#endif
}

// zona cull.ipl tanpa hujan (NoRain) & terowongan dekat kamera (#6, feature/wet): uji titik CZoneDef game
// (proyeksi ke kedua vektor sisi, z di antara batas). 0 di dalam zona (kering), 1 di luar.
#ifndef IRIS_ZONES
#define IRIS_ZONES 0
#endif
#if IRIS_ZONES
layout(std140, binding = IRIS_ZONES_BINDING) uniform CoreZones
{
    highp vec4 czInfo;      // x jumlah zona
    highp vec4 czA[16];     // xy sudut, zw vektor sisi 1
    highp vec4 czB[16];     // xy vektor sisi 2, z batas bawah, w batas atas
};
#endif
mediump float physRainOpen(highp vec3 p)
{
#if IRIS_ZONES && IRIS_PHYSICS_AVAILABLE
    int n = int(czInfo.x + 0.5);
    for(int i = 0; i < 16; ++i)
    {
        if(i >= n) break;
        highp vec4 a = czA[i], b = czB[i];
        if(p.z <= b.z || p.z >= b.w) continue;
        highp vec2 t = p.xy - a.xy;
        highp float d1 = dot(t, a.zw), d2 = dot(t, b.xy);
        if(d1 >= 0.0 && d1 <= dot(a.zw, a.zw) && d2 >= 0.0 && d2 <= dot(b.xy, b.xy)) return 0.0;
    }
#endif
    return 1.0;
}

// ---------------------------------------------------------------- atmosfer
// rata-rata kepadatan relatif sepanjang sinar dari ketinggian h0 naik/turun dz dalam jarak tempuh,
// untuk kepadatan exp(-h/H) (h di atas permukaan laut, z GTA = 0)
highp float physDensityAlong(highp float h0, highp float dz, highp float H)
{
    highp float x = dz / H;
    highp float f = abs(x) < 1e-3 ? 1.0 - 0.5 * x : (1.0 - exp(-x)) / x;
    return exp(-max(h0, 0.0) / H) * f;
}
mediump float physPhaseHG(mediump float mu, mediump float g)
{
    mediump float g2 = g * g;
    mediump float d = max(1.0 + g2 - 2.0 * g * mu, 1e-3);
    return (1.0 - g2) / (4.0 * PHYS_PI * d * sqrt(d));
}

// transmisi udara antara kamera dan titik (rel = titik - kamera, meter; camZ = ketinggian kamera)
mediump vec3 physTransmittance(highp vec3 rel, highp float camZ)
{
#if PHYS_FOG && IRIS_PHYSICS_AVAILABLE
    highp float d = length(rel);
    highp float fR = physDensityAlong(camZ, rel.z, 8000.0);
    highp float fM = physDensityAlong(camZ, rel.z, 1200.0);
    highp vec3 od = (cwFogRay.rgb * fR + cwFogMie.rgb * fM) * (d * PHYS_FOG_SCALE);
    return exp(-od);
#else
    return vec3(1.0);
#endif
}

mediump vec3 physAtmosphere(mediump vec3 Lsurf, highp vec3 rel, highp float camZ, PhysLights L)
{
#if PHYS_FOG && IRIS_PHYSICS_AVAILABLE
    highp float d = length(rel);
    if(d < 0.5) return Lsurf;
    highp vec3 v = rel / d;
    highp float fR = physDensityAlong(camZ, rel.z, 8000.0);
    highp float fM = physDensityAlong(camZ, rel.z, 1200.0);
    highp vec3 bR  = cwFogRay.rgb * fR;                     // hamburan Rayleigh (tanpa serapan)
    highp vec3 bM  = cwFogMie.rgb * fM;                     // ekstingsi aerosol/kabut
    highp vec3 ext = bR + bM;
    mediump vec3 T = exp(-ext * (d * PHYS_FOG_SCALE));

    mediump float muS = dot(vec3(v), L.sunDir);
    mediump float muM = dot(vec3(v), L.moonDir);
    mediump float g   = cwFogRay.w;
    // highp + batas: tepat setelah waktu melompat (exposure masih malam, matahari siang) nilainya > 65504 (inf mediump)
    highp vec3 Jamb = vec3(L.sky + L.ground) * (0.5 * PHYS_INV_PI);     // cahaya sekitar, rata-rata atas/bawah
    highp vec3 JR = vec3(L.sun) * (0.0596831 * (1.0 + muS * muS)) + vec3(L.moon) * (0.0596831 * (1.0 + muM * muM)) + Jamb;
    highp vec3 JM = vec3(L.sun) * float(physPhaseHG(muS, g)) + vec3(L.moon) * float(physPhaseHG(muM, g)) + Jamb;
    highp vec3 w = 1.0 / max(ext, vec3(1e-12));
    highp vec3 J = bR * w * JR + bM * cwFogMie.w * w * JM;
#if IRIS_SKY && IRIS_STAGE_FRAGMENT
    // udara tebal/jauh: cahayanya = langit di arah itu (batas jalur tak hingga), jadi gedung & bukit jauh menyatu dengan
    // langit di belakangnya. Udara tipis: hamburan setempat di atas.
    if(T.b < 0.98) J = mix(J, physSkyMap(L, v), vec3(1.0 - T) * ckP.y);
#endif
    irisAmbL *= vec3(T);                   // bagian yang ikut oklusi juga diredam udara
    return Lsurf * T + vec3(min(J, vec3(3.0e4))) * (1.0 - T);
#else
    return Lsurf;
#endif
}

// ---------------------------------------------------------------- kamera
// tone mapping = kompensasi EV (physPreShoulder) lalu kurva layar (physShoulder). Dipisah untuk HDR: dunia
// menyimpan nilai sebelum kurva, kurvanya dipasang sekali di pass resolve (hdr_resolve.fragment).
mediump vec3 physPreShoulder(mediump vec3 L) { return max(L, 0.0) * exp2(float(PHYS_EV_COMP)); }
mediump vec3 physShoulder(mediump vec3 x)
{
#if PHYS_TONEMAP == 1 || PHYS_TONEMAP == 3
#if PHYS_TONEMAP == 3
    // Khronos PBR Neutral asli: toe (offset gelap) + kompresi puncak
    const mediump float startC = 0.76;
    mediump float m = min(x.r, min(x.g, x.b));
    mediump float off = m < 0.08 ? m - 6.25 * m * m : 0.04;
    x -= off;
#else
    // netral tanpa toe: linear (warna & bayangan tidak digeser) sampai 0.80, lalu puncak dikompresi
    const mediump float startC = 0.80;
#endif
    const mediump float desat = 0.15;
    mediump float peak = max(x.r, max(x.g, x.b));
    if(peak < startC) return x;
    const mediump float d = 1.0 - startC;
    mediump float newPeak = 1.0 - d * d / (peak + d - startC);
    x *= newPeak / peak;
    // desaturasi baru mulai di atas puncak terbesar yang bisa ditulis shader non-fisika (layar <= PHYS_HDR_INV_LIMIT):
    // warna mereka bisa dibalik tepat untuk RT HDR (bukan mulai di peak - newPeak)
    const mediump float pd = d * d / (1.0 - PHYS_HDR_INV_LIMIT) - d + startC;
    mediump float gg = 1.0 - 1.0 / (desat * max(peak - pd, 0.0) + 1.0);
    return mix(x, vec3(newPeak), gg);
#elif PHYS_TONEMAP == 2
    // ACES (fit RRT+ODT, Stephen Hill)
    const mat3 aIn  = mat3(0.59719, 0.07600, 0.02840, 0.35458, 0.90834, 0.13383, 0.04823, 0.01566, 0.83777);
    const mat3 aOut = mat3(1.60475, -0.10208, -0.00327, -0.53108, 1.10813, -0.07276, -0.07367, -0.00605, 1.07602);
    highp vec3 c = aIn * x;
    highp vec3 a = c * (c + 0.0245786) - 0.000090537;
    highp vec3 b = c * (0.983729 * c + 0.4329510) + 0.238081;
    return clamp(aOut * (a / b), 0.0, 1.0);
#else
    return clamp(x, 0.0, 1.0);
#endif
}
mediump vec3 physTonemap(mediump vec3 L) { return physShoulder(physPreShoulder(L)); }

// ---------------------------------------------------------------- HDR (Iris [HDR], HDR.md)
// IRIS_FRAME = 1: blok CoreFrame ada. cfHDR.x = 1 selama dunia utama digambar ke render target float game:
// semua shader menulis nilai SEBELUM kurva layar, dikodekan sRGB diperluas (sama persis dengan sRGB sampai 1,
// lanjut di atas 1). Pass resolve sebelum post-effect game: dekode -> bloom -> kurva -> sRGB 0..1 kembali.
#ifndef IRIS_FRAME
#define IRIS_FRAME 0
#endif
#if IRIS_FRAME
layout(std140, binding = IRIS_FRAME_BINDING) uniform CoreFrame
{
    highp vec4 cfHDR;       // x tulis HDR, y informasi, z 1 = air disusun di tahap HDR (feature/water)
    highp vec4 cfBloom;     // cadangan
};
#endif
// ---- pantulan layar (SSR). IRIS_SSR = 1: blok CoreSSR & peta frame sebelumnya (unit 7):
// rgb = radiansi linear pre-exposed frame sebelumnya (setelah AO & contact shadow, sebelum kurva), a = kedalaman
// pandang (m), setengah resolusi dengan mip (pantulan kasar = mip lebih tinggi).
#ifndef IRIS_SSR
#define IRIS_SSR 0
#endif
#if IRIS_SSR
layout(std140, binding = IRIS_SSR_BINDING) uniform CoreSSR
{
    highp vec4 ssCam;      // xyz posisi kamera frame sebelumnya, w 1 = data ada
    highp vec4 ssSR;       // xyz sumbu kanan kamera sebelumnya
    highp vec4 ssUp;       // xyz sumbu atas
    highp vec4 ssAt;       // xyz arah pandang
    highp vec4 ssVW;       // xy view window (tan setengah sudut), z near, w far
    highp vec4 ssParams;   // x exposure frame sebelumnya, y jarak sinar maks (m), z jumlah langkah, w kekasaran maks
    highp vec4 ssSize;     // xy ukuran peta, zw 1 / ukuran
    highp vec4 ssProbe;    // xyz pusat probe pantulan, w 1 = probe ada
};
#if IRIS_STAGE_FRAGMENT
layout(binding = 7) uniform highp sampler2D IRIS_SSRTex;
layout(binding = 6) uniform highp samplerCube IRIS_ProbeTex;   // rgb radiansi mutlak / 1000, a jarak dari pusat (m, 0 = kosong)
#endif
#endif

bool physHDR()
{
#if IRIS_FRAME
    return cfHDR.x > 0.5;
#else
    return false;
#endif
}
// NaN / negatif -> 0, tak hingga -> batas half float. Satu piksel NaN/Inf di render target HDR
// (normal rusak, 0/0 di tepi siluet) tidak boleh jadi titik putih atau menyebar lewat bloom.
highp vec3 physSanitize(highp vec3 v)
{
    bvec3 ok = greaterThanEqual(v, vec3(0.0));   // NaN: perbandingan selalu salah
    v = min(v, vec3(60000.0));
    return vec3(ok.x ? v.x : 0.0, ok.y ? v.y : 0.0, ok.z ? v.z : 0.0);
}
highp vec3 physSrgbExt(highp vec3 x)     // linear >= 0 -> sRGB tanpa batas atas
{
    x = physSanitize(x);
    return mix(x * 12.92, 1.055 * pow(x, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), x));
}
highp vec3 physLinearExt(highp vec3 v)   // kebalikan physSrgbExt
{
    v = physSanitize(v);
    return mix(v * (1.0 / 12.92), pow((v + 0.055) * (1.0 / 1.055), vec3(2.4)), step(vec3(0.04045), v));
}
// kebalikan physShoulder (untuk warna layar shader non-fisika: langit timecyc, efek, partikel). t linear 0..1.
// Tepat untuk semua warna dengan kanal terbesar <= PHYS_HDR_INV_LIMIT (desaturasi kurva mulai di atasnya).
highp vec3 physInvShoulder(highp vec3 t)
{
    t = clamp(t, 0.0, 1.0);
    highp float mx = max(t.r, max(t.g, t.b));
    if(mx > PHYS_HDR_INV_LIMIT) t *= PHYS_HDR_INV_LIMIT / mx;     // putih/jenuh: puncak dijepit, warna (hue) tetap
#if PHYS_TONEMAP == 1 || PHYS_TONEMAP == 3
#if PHYS_TONEMAP == 3
    const highp float startC = 0.76;
#else
    const highp float startC = 0.80;
#endif
    const highp float d = 1.0 - startC;
    highp float np = max(t.r, max(t.g, t.b));
    if(np < startC) return t;
    highp float peak = d * d / (1.0 - np) - d + startC;
    return t * (peak / np);
#elif PHYS_TONEMAP == 2
    highp vec3 y = t;
    highp vec3 A = 0.983729 * y - 1.0, B = 0.4329510 * y - 0.0245786, C = 0.238081 * y + 0.000090537;
    return max((-B - sqrt(max(B * B - 4.0 * A * C, 0.0))) / (2.0 * A), 0.0);
#else
    return t;
#endif
}
#if IRIS_STAGE_FRAGMENT
bool irisHdrEncoded = false;              // physOutput sudah menulis nilai HDR (jangan dibalik lagi)
#endif

#if IRIS_STAGE_FRAGMENT
mediump vec3 physDither(mediump vec3 c)
{
    // interleaved gradient noise, +-0.5 LSB 8 bit
    highp float n = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    return c + (n - 0.5) * (1.0 / 255.0);
}

// radiansi pre-exposed -> warna layar sRGB (HDR: nilai sebelum kurva, sRGB diperluas; dither di resolve)
mediump vec3 physOutput(mediump vec3 L)
{
    L = vec3(physSanitize(L));       // juga tanpa HDR: NaN ke RT 8 bit = warna tak tentu (Mali: bisa putih)
#if IRIS_DEFERRED
    // deferred: radiansi dibawa G-buffer (target 1), target 0 hanya bagian kabut tepi (irisEdgeFade)
    if(irisDefer) { irisDefLo = L; irisHdrEncoded = true; return vec3(0.0); }
#endif
#if IRIS_FRAME && PHYS_DEBUG_VIEW == 0
    if(physHDR())
    {
        irisHdrEncoded = true;
        return vec3(physSrgbExt(vec3(physPreShoulder(L))));
    }
#endif
    mediump vec3 c = physToSrgb(physTonemap(L));
#if PHYS_DITHER
    c = physDither(c);
#endif
    return c;
}

// normal geometri per piksel dari posisi relatif kamera (menghadap kamera)
mediump vec3 physGeometricNormal(highp vec3 rel)
{
    highp vec3 n = cross(dFdx(rel), dFdy(rel));
    highp float l = length(n);
    n = l > 1e-12 ? n / l : vec3(0.0, 0.0, 1.0);
    return dot(n, rel) > 0.0 ? -n : n;
}

// warna palsu iluminansi (lux): biru 0.1 lux .. hijau .. merah 100 klx
mediump vec3 physFalseColorLux(highp float lux)
{
    mediump float t = clamp((log2(max(lux, 1e-4)) + 3.32) / 19.93, 0.0, 1.0);
    return clamp(vec3(1.5 - abs(4.0 * t - 3.0), 1.5 - abs(4.0 * t - 2.0), 1.5 - abs(4.0 * t - 1.0)), 0.0, 1.0);
}
#endif

#if IRIS_STAGE_FRAGMENT
// radiansi pre-exposed -> nilai render target dunia (HDR: sebelum kurva, sRGB diperluas; tanpa HDR: warna layar)
highp vec3 physEncode(highp vec3 L)
{
#if IRIS_FRAME && PHYS_DEBUG_VIEW == 0
    if(physHDR()) return physSrgbExt(vec3(physPreShoulder(vec3(L))));
#endif
    return vec3(physToSrgb(physTonemap(vec3(L))));
}
// pudar tepi jarak pandang ke langit di arah titik itu (rel = titik - kamera), jadi ujung jarak pandang tidak terlihat;
// fog = warna kabut game (dipakai sebesar bobot nilai asli game). Deferred: bagian kabut ditulis ke target 0, sisanya
// (1 - f) jadi transmisi permukaan di hdr_deferred -> hasil sama dengan mix() forward.
mediump vec3 irisEdgeFade(mediump vec3 c, mediump vec3 fog, highp vec3 rel, mediump float f)
{
#if IRIS_SKY
    if(f > 0.0) fog = mix(fog, vec3(physEncode(physBackdrop(physLights(), normalize(rel)).rgb)), float(ckP.y));
#endif
#if IRIS_DEFERRED
    if(irisDefer) { irisDefFade = f; return fog * f; }
#endif
    return mix(c, fog, f);
}
#endif
// normal satuan <-> oktahedral (Cigolle dkk. 2014)
highp vec2 physOctEncode(highp vec3 n)
{
    n /= max(abs(n.x) + abs(n.y) + abs(n.z), 1e-20);
    highp vec2 sg = vec2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
    return n.z >= 0.0 ? n.xy : (1.0 - abs(n.yx)) * sg;
}
highp vec3 physOctDecode(highp vec2 e)
{
    highp vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
    if(n.z < 0.0)
    {
        highp vec2 sg = vec2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
        n.xy = (1.0 - abs(n.yx)) * sg;
    }
    return normalize(n);
}
highp vec3 physSrgbEnc(highp vec3 x)     // linear 0..1 -> sRGB (simpan albedo 8 bit)
{
    x = clamp(x, 0.0, 1.0);
    return mix(x * 12.92, 1.055 * pow(x, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), x));
}
highp vec3 physSrgbDec(highp vec3 v)
{
    return mix(v * (1.0 / 12.92), pow((v + 0.055) * (1.0 / 1.055), vec3(2.4)), step(vec3(0.04045), v));
}

#if IRIS_STAGE_FRAGMENT
// ---- data permukaan di dua kanal fp16 (target 4 zw), bit demi bit: mantissa 10 bit = kekasaran (z) & oklusi lama (w), tanda =
// daun (z) & logam (w), eksponen 1..28 = F0 (28 x 28 tingkat akar kuadrat di 0..0.25, batas materials.dat). Eksponen tak pernah 0
// (denormal) atau 31 (inf/NaN), jadi nilainya disimpan tepat. z = 0: bukan permukaan deferred
highp vec2 physSurfPack(highp float rough, highp float occ, highp float f0, bool foliage, bool metal)
{
    highp uint f = uint(sqrt(clamp(f0, 0.0, 0.25)) * (2.0 * 783.0) + 0.5);
    highp uint a = uint(clamp(rough, 0.0, 1.0) * 1023.0 + 0.5) | ((f / 28u + 1u) << 10) | (foliage ? 0x8000u : 0u);
    highp uint b = uint(clamp(occ, 0.0, 1.0) * 1023.0 + 0.5) | ((f % 28u + 1u) << 10) | (metal ? 0x8000u : 0u);
    return unpackHalf2x16(a | (b << 16));
}
void physSurfUnpack(highp vec2 v, out highp float rough, out highp float occ, out highp float f0, out bool foliage, out bool metal)
{
    highp uint h = packHalf2x16(v), a = h & 0xFFFFu, b = h >> 16;
    rough = float(a & 1023u) * (1.0 / 1023.0);
    occ = float(b & 1023u) * (1.0 / 1023.0);
    highp float s = float((((a >> 10) & 31u) - 1u) * 28u + ((b >> 10) & 31u) - 1u) * (0.5 / 783.0);
    f0 = s * s;
    foliage = (a & 0x8000u) != 0u; metal = (b & 0x8000u) != 0u;
}
// bulatkan ke angka terdekat yang tepat ada di R11G11B10F (mantissa 6, 6, 5 bit), jadi hasilnya tidak bergantung cara GPU
// membulatkan. Sisanya masuk target 1 (radiansi lain = total - nilai ini): jumlah keduanya tetap, galat hanya tersisa di bagian
// yang diredam AO atau diganti SSR
highp vec3 physRound11(highp vec3 v)
{
    highp uvec3 b = floatBitsToUint(max(v, vec3(0.0))) + uvec3(0x10000u, 0x10000u, 0x20000u);
    return min(uintBitsToFloat(b & uvec3(0xFFFE0000u, 0xFFFE0000u, 0xFFFC0000u)), vec3(64512.0));
}
// tulisan terakhir semua shader kategori: saat HDR, warna layar shader non-fisika dibalik ke nilai sebelum kurva
// (pass resolve memasang kurva yang sama -> tampilan identik), warna fisika sudah HDR (irisHdrEncoded)
vec4 irisFinalOut(vec4 c)
{
#if IRIS_FRAME
    if(physHDR() && !irisHdrEncoded) c.rgb = vec3(physSrgbExt(physInvShoulder(vec3(physToLinear(c.rgb)))));
#endif
#if IRIS_DEFERRED
    // alpha RT dunia = transmisi lapisan yang digambar sesudah air (core/gbuffer MarkLayers): benda padat = belum ada lapisan
    if(cmMode.x > 0.5 && cmMode.x < 1.5) c.a = 1.0;
    if(irisDefer)
    {
        highp vec3 A = physRound11(physSanitize(irisAmbL));
        irisDefOut1 = vec4(physSanitize(irisDefLo) - A, 1.0 - irisDefFade);          // boleh sedikit negatif (sisa pembulatan A)
        irisDefOut2 = vec4(A, 0.0);
        bool metal = max(irisDefAlbedo.r, max(irisDefAlbedo.g, irisDefAlbedo.b)) <= 0.0;   // logam / kaca: F0 berwarna, tanpa difus
        irisDefOut3 = vec4(physSrgbEnc(metal ? irisDefF0 : irisDefAlbedo), clamp(irisDefK, 0.0, 1.0));
        irisDefOut4 = vec4(physOctEncode(irisDefN), physSurfPack(irisDefRough, irisAux.x, irisDefF0.x, irisDefFoliage, metal));
    }
    else
    {
        // forward: tanpa blending menimpa permukaan deferred di belakangnya (transmisi 0); dengan blending hanya alpha
        // target 1 yang ditulis (faktor tujuan game -> transmisi lapisan, Iris memasang fungsinya)
        irisDefOut1 = vec4(0.0, 0.0, 0.0, cmMode.x > 1.5 ? c.a : 0.0);
        irisDefOut2 = vec4(0.0);
        irisDefOut3 = vec4(0.0);
        irisDefOut4 = vec4(0.0);
    }
#endif
    return c;
}
#endif
#endif

// ---- pantulan layar (SSR): sinar pantul dari titik (posisi dunia = kamera + rel) dilacak di frame sebelumnya.
// Langkah kuadratik sampai ssParams.y m (rapat di dekat, jarang di jauh) diproyeksikan ke kamera frame sebelumnya;
// kena = titik sinar di belakang permukaan layar (lebih dari presisi, kurang dari tebal benda), dipersempit 4x bagi
// dua. Keyakinan dipudarkan: tepi layar, ujung sinar, kekasaran, sinar yang menghadap kamera (permukaannya tak
// terlihat di layar), titik kena yang hampir sejajar. Radiansi x (exposure sekarang / sebelumnya).
// Kekasaran: mip sebanding lebar kerucut pantul di titik kena (tan(a) x jarak / ukuran piksel).
// ---- probe pantulan: kubus di pusat C yang diisi dari peta SSR tiap frame (satu sisi per frame), mengingat
// sekitar yang pernah terlihat. Koreksi paralaks dengan jarak tersimpan: titik kena X ~ (P - C) + R s dengan
// |X| = jarak probe di arah R (bola setempat), lalu baca lagi di arah X. Mip sesuai kekasaran.
void physProbePrepare(highp vec3 P, highp vec3 R, mediump float rough)
{
    irisProbe = vec4(0.0);
#if IRIS_SSR && IRIS_STAGE_FRAGMENT && IRIS_PHYSICS_AVAILABLE
    if(ssProbe.w < 0.5) return;
    highp vec3 Pc = P - ssProbe.xyz;
    highp float pl = length(Pc);
    if(pl > 80.0) return;
    mediump float lod = clamp(rough * 6.0, 0.0, 6.0);
    highp float d0 = textureLod(IRIS_ProbeTex, R, 0.0).a;
    if(d0 <= 0.0) return;
    highp float b = dot(Pc, R), c = dot(Pc, Pc) - d0 * d0, disc = b * b - c;
    highp float s = disc > 0.0 ? -b + sqrt(disc) : d0;
    highp vec3 X = Pc + R * max(s, 0.05);
    mediump vec4 pr = textureLod(IRIS_ProbeTex, X, lod);
    if(textureLod(IRIS_ProbeTex, X, 0.0).a <= 0.0) return;
    mediump float conf = 1.0 - smoothstep(40.0, 80.0, float(pl));                   // jauh dari pusat: paralaks tak bisa dipercaya
    irisProbe = vec4(min(pr.rgb * (1000.0 * cwSky.w), vec3(6e4)), conf);
#endif
}

// penelusuran sinar -> irisSSR. px = piksel RT dunia (jitter sama di shader benda & hdr_deferred)
void physSSRTrace(highp vec3 camW, highp vec3 rel, mediump vec3 N, highp vec3 V, mediump float rough, highp vec2 px)
{
    irisSSR = vec4(0.0);
#if IRIS_SSR && IRIS_STAGE_FRAGMENT && IRIS_PHYSICS_AVAILABLE
    if(ssCam.w < 0.5 || rough > ssParams.w) return;
    highp vec3 R = reflect(-V, N);
    if(dot(R, N) <= 0.0) return;
    highp vec3 P = camW + rel;
    highp float maxD = ssParams.y;
    int steps = int(ssParams.z);
    highp float j = fract(52.9829189 * fract(dot(px, vec2(0.06711056, 0.00583715))));
    highp float tPrev = 0.0, t = 0.0;
    highp vec2 uvHit = vec2(0.0);
    bool hit = false;
    for(int i = 1; i <= 32; ++i)
    {
        if(i > steps) break;
        highp float f = (float(i) - 1.0 + j) / float(steps);
        t = 0.05 + maxD * f * f;
        highp vec3 q = P + R * t - ssCam.xyz;
        highp float qz = dot(q, ssAt.xyz);
        if(qz < ssVW.z) break;
        highp vec2 uv = vec2(dot(q, ssSR.xyz), dot(q, ssUp.xyz)) / (qz * ssVW.xy) * 0.5 + 0.5;
        if(uv.x <= 0.0 || uv.y <= 0.0 || uv.x >= 1.0 || uv.y >= 1.0) break;
        highp float d = textureLod(IRIS_SSRTex, uv, 0.0).a;
        if(qz - d > 0.002 * qz + 0.02)
        {
            // menembus: persempit di antara langkah sebelumnya & ini, lalu cek tebal di titik tembus
            highp float a = tPrev, b = t;
            for(int k = 0; k < 5; ++k)
            {
                highp float m = 0.5 * (a + b);
                highp vec3 qm = P + R * m - ssCam.xyz;
                highp float mz = dot(qm, ssAt.xyz);
                highp vec2 um = vec2(dot(qm, ssSR.xyz), dot(qm, ssUp.xyz)) / (mz * ssVW.xy) * 0.5 + 0.5;
                if(mz - textureLod(IRIS_SSRTex, um, 0.0).a > 0.002 * mz + 0.02) b = m; else a = m;
            }
            highp vec3 qh = P + R * b - ssCam.xyz;
            highp float hz = dot(qh, ssAt.xyz);
            highp vec2 uh = vec2(dot(qh, ssSR.xyz), dot(qh, ssUp.xyz)) / (hz * ssVW.xy) * 0.5 + 0.5;
            highp float thick = 0.3 + 0.05 * b + (b - a);
            if(hz - textureLod(IRIS_SSRTex, uh, 0.0).a < thick)
            {
                t = b; uvHit = uh; hit = true;
                break;
            }
        }
        tPrev = t;
    }
    if(!hit) return;
    highp vec2 e = min(uvHit, 1.0 - uvHit);
    mediump float conf = smoothstep(0.0, 0.08, min(e.x, e.y));                     // tepi layar
    conf *= 1.0 - smoothstep(0.7 * maxD, maxD, t);                                    // ujung sinar
    conf *= 1.0 - smoothstep(0.6 * ssParams.w, ssParams.w, rough);                    // kasar -> langit/peta
    conf *= smoothstep(-0.5, 0.0, dot(R, ssAt.xyz));                                  // sinar ke arah kamera: sisi belakang benda tak ada di layar
    mediump float cone = rough * rough * t;                                            // lebar lobus ~ alpha x jarak (m)
    mediump float lod = clamp(log2(max(cone * ssSize.y / (2.0 * ssVW.y * max(dot(P + R * t - ssCam.xyz, ssAt.xyz), 0.1)), 1.0)), 0.0, 5.0);
    mediump vec3 c = textureLod(IRIS_SSRTex, uvHit, lod).rgb * (cwSky.w / max(ssParams.x, 1e-12));
    irisSSR = vec4(min(c, vec3(6e4)), conf);
#endif
}
// shader benda: probe + sinar. Permukaan deferred hanya probe; sinarnya sekali per piksel layar di hdr_deferred
// (dulu di tiap lapisan benda, termasuk yang lalu tertimpa)
void physSSRPrepare(highp vec3 camW, highp vec3 rel, mediump vec3 N, highp vec3 V, mediump float rough)
{
    irisSSR = vec4(0.0);
#if IRIS_SSR && IRIS_STAGE_FRAGMENT && IRIS_PHYSICS_AVAILABLE
    physProbePrepare(camW + rel, reflect(-V, N), rough);
    if(irisDefer) return;
    physSSRTrace(camW, rel, N, V, rough, gl_FragCoord.xy);
#endif
}
