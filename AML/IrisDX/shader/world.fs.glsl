// world.fs.glsl - fragment shader semua benda dunia IrisDX. Kategori menentukan DX_KIND sebelum menyertakan berkas ini.
//
// Jalur DX (dxMain): tidak menghitung cahaya sama sekali. Satu sampel gambar tekstur, lalu 4 data per piksel (dx.glsl) ditulis:
// piksel yang nanti tertutup benda lain hampir tidak berbiaya. Cahaya dihitung sekali per piksel layar di light.fragment.
// Jalur asli = semua baris pixel shader asli game (RQShader::BuildPixelSource) dalam GLSL ES 3.20: efek, interior.
precision mediump float;
#include "dx.glsl"
#include "world_kind.glsl"
#if IRIS_PD_Diffuse
uniform sampler2D Diffuse;
#endif
#if IRIS_PD_Out_Tex0
in DX_UVP vec2 Out_Tex0;
#endif
#if IRIS_PD_EnvMap
uniform sampler2D EnvMap;
#endif
#if IRIS_PD_EnvMapCoefficient
uniform lowp float EnvMapCoefficient;
#endif
#if IRIS_PD_Out_Tex1
in mediump vec2 Out_Tex1;
#endif
#if IRIS_PD_Out_Refl
in mediump vec3 Out_Refl;
#endif
#if IRIS_PD_DetailTiling
uniform float DetailTiling;
#endif
#if IRIS_PD_Out_FogAmt
in mediump float Out_FogAmt;
#endif
#if IRIS_PD_FogColor
uniform lowp vec3 FogColor;
#endif
#if IRIS_PD_Out_Color
in lowp vec4 Out_Color;
#endif
#if IRIS_PD_Out_Spec
in lowp vec3 Out_Spec;
#endif
#if IRIS_PD_AlphaModulate
uniform lowp float AlphaModulate;
#endif
#if IRIS_PD_Out_WaterDetail
in mediump vec2 Out_WaterDetail;
#endif
#if IRIS_PD_Out_WaterDetail2
in mediump vec2 Out_WaterDetail2;
#endif
#if IRIS_PD_Out_WaterAlphaBlend
in mediump float Out_WaterAlphaBlend;
#endif
layout(location = 0) out vec4 fragColor;
layout(location = 1) out highp vec4 dxT1;
layout(location = 2) out lowp vec4 dxT2;
layout(location = 3) out mediump vec4 dxT3;
#if DX_LIT
in highp vec3 dxRel;
#if DX_KIND == DX_K_WATER
// permukaan air: warna dasar air dibiarkan, hanya tinggi muka air yang dicatat. Dasar laut buatan game (z -70, shader yang sama)
// = laut dalam setinggi 0.
void dxMain()
{
#if IRIS_CASTER
	if(dxCasting()) discard;
#endif
	highp float z = fxCam.z + dxRel.z;
	bool bed = z < -60.0;
	mediump float a = bed ? 1.0 : 0.0;
	fragColor = vec4(0.0, 0.0, 0.0, a);
	dxT1 = vec4(dxPackHeight(bed ? 0.0 : z), 1.0, 1.0);
	dxT2 = vec4(0.10, 0.16, 0.16, a);
	dxT3 = vec4(dxPack(DX_K_WATER, 0.0), 0.0, 0.0, 1.0);
}
#else
#if DX_HASN
in mediump vec3 dxNrm;
#endif
in mediump vec4 dxTint;
in mediump vec3 dxEmit;
flat in mediump vec4 dxMat;

// gambar berlubang bertanda camnorm di texdb game (daun, rumput, pagar, kabel): game menguji alfa TEKSTUR dulu, sesudah itu alfanya
// ditimpa alfa warna (padat). Jadi alfa tekstur = bentuknya, dan tidak boleh hilang
#define DX_CUTOUT (IRIS_P_ALPHATEST && IRIS_P_ALPHA_FROM_COLOR && IRIS_PD_Diffuse && IRIS_PD_Out_Tex0)
#define DX_HOLES (IRIS_P_ALPHATEST && IRIS_PD_Diffuse && IRIS_PD_Out_Tex0 && (DX_CUTOUT || DX_KIND == DX_K_BUILDING || DX_KIND == DX_K_OBJECT))
// alfa seperti shader asli game (tanpa tekstur pantulan), sebelum ditimpa alfa warna
mediump float dxAlpha(mediump float texA)
{
	mediump float a = 1.0;
#if IRIS_P_FCOLOR_DIFFUSE
	a = texA;
#endif
#if IRIS_P_WATERMUL || IRIS_P_DETAILMUL || IRIS_P_MULCOLOR
	a *= Out_Color.w;
#endif
#if IRIS_P_COLORONLY
	a = Out_Color.w;
#endif
	return a;
}
#if IRIS_PD_Diffuse && IRIS_PD_Out_Tex0
lowp vec4 dxTexel()
{
#if IRIS_P_DIFFUSE == 1
	return texture(Diffuse, Out_Tex0, -1.5);
#elif IRIS_P_DIFFUSE == 3
	return texture(Diffuse, Out_Tex0, -0.5);
#else
	return texture(Diffuse, Out_Tex0);
#endif
}
#else
lowp vec4 dxTexel() { return vec4(1.0); }          // benda tanpa tekstur: warna bahannya saja
#endif

void dxMain()
{
	// turunan layar: sebelum discard
	highp vec3 px = dFdx(dxRel), py = dFdy(dxRel), G = cross(px, py);
	highp float gl = length(G);
	G = gl > 1e-12 ? G / gl : vec3(0.0, 0.0, 1.0);
	if(dot(G, dxRel) > 0.0) G = -G;                 // muka segitiga menghadap kamera
	lowp vec4 tex = dxTexel();
	mediump float alpha = dxAlpha(tex.a);
#if DX_BUMP
	mediump float h = dxLuma(tex.rgb);
	mediump vec2 dh = vec2(dFdx(h), dFdy(h));
#endif
#if DX_HOLES
	highp vec2 ts = vec2(textureSize(Diffuse, 0)), tx = dFdx(Out_Tex0) * ts, ty = dFdy(Out_Tex0) * ts;
	mediump float small = clamp(0.5 * log2(max(max(dot(tx, tx), dot(ty, ty)), 1e-6)), 0.0, 1.0);       // 0 gambar diperbesar (dekat), 1 diperkecil (jauh)
#endif
#if DX_CUTOUT
	alpha = tex.a;
#elif IRIS_P_ALPHATEST == 1
	if(tex.a < IRIS_ALPHA_REF) { discard; }
#elif IRIS_P_ALPHATEST == 2
	if(alpha < IRIS_ALPHA_REF) { discard; }
#endif
#if IRIS_CASTER
	if(dxCasting())                                  // pass bayangan: hanya alpha test, kaca tipis tidak menghalangi cahaya
	{
		if(alpha < 0.4) { discard; }
		fragColor = vec4(0.0); dxT1 = vec4(0.0); dxT2 = vec4(0.0); dxT3 = vec4(0.0);
		return;
	}
#endif
#if DX_HOLES
	// padat atau berlubang saja, seperti game: piksel yang tertulis selalu menutup penuh. Piksel setengah tembus ikut mencatat kedalaman,
	// jadi daun di belakangnya yang digambar belakangan ditolak dan yang tampak malah langit (garis putih di dalam pohon). Jauh: ambang
	// lebih rendah, karena gambar yang diperkecil alfanya merata dan daunnya menipis. Kabel satu-satunya yang boleh setengah tembus
	bool wire = dxMat.w < -1.5 && !dxSolid();
#if !DX_CUTOUT
	if(wire || dxMat.w == 0.0)
#endif
	{
		if(alpha < (wire ? mix(0.4, 0.06, small) : mix(0.5, 0.42, small))) { discard; }
		alpha = wire ? mix(1.0, min(alpha * 1.4, 1.0), small) : 1.0;
	}
#if DX_CUTOUT && IRIS_PD_Out_Color
	alpha *= Out_Color.a;
#endif
#endif
#if IRIS_P_ALPHAMOD
	alpha *= AlphaModulate;
#endif
	if(dxSolid()) alpha = 1.0;
	mediump vec3 base = tex.rgb * dxTint.rgb;
#if IRIS_P_DETAILMUL && IRIS_PD_DetailTiling && IRIS_PD_EnvMap
	base *= texture(EnvMap, Out_Tex0.xy * DetailTiling IRIS_BIAS(-0.5)).xyz * 2.0;
#endif
	base = min(base, vec3(1.0));

	// arah permukaan: dari model kalau ada, kalau tidak dari bentuk segitiganya (lantai sedikit diratakan: lipatan tanah halus)
	highp vec3 N = normalize(vec3(G.xy, G.z + 0.35 * step(0.5, G.z)));
#if DX_HASN
	if(dot(dxNrm, dxNrm) > 0.25) { N = normalize(vec3(dxNrm)); if(dot(N, G) < 0.0) N = -N; }
#endif
#if DX_BUMP
	// timbul: gambar terang = tinggi. Turunan layar gambar yang sudah dibaca, jadi tanpa sampel tekstur tambahan & tanpa peta normal
	highp float k = dxMat.w * float(DX_RELIEF) * smoothstep(26.0, 6.0, length(dxRel));
	if(k > 0.0)
	{
		highp vec3 r1 = cross(py, N), r2 = cross(N, px);
		highp float det = dot(px, r1), ad = abs(det);
		highp vec3 g = (float(dh.x) * r1 + float(dh.y) * r2) * (sign(det) * k);
		g *= min(1.0, 0.65 * ad / max(length(g), 1e-12));
		N = normalize(ad * N - g);
	}
#endif
	// kaca (juga kaca & cat kendaraan) memantul walau tembus pandang; selain itu lapisan (tipis, atau tanpa menulis kedalaman) hanya
	// mewarnai: arah & bahan di bawahnya tetap
#if DX_KIND == DX_K_VEHICLE
	mediump float on = alpha >= 0.08 ? 1.0 : 0.0;
#else
	mediump float on = alpha >= (dxMat.w == -1.0 ? 0.08 : dxDecal() ? 2.0 : 0.5) ? 1.0 : 0.0;
#endif
	fragColor = vec4(dxLinear(base) * dxEmit, alpha);
	dxT1 = vec4(dxOct(N), dxTint.a, on);
	dxT2 = vec4(base, alpha);
	dxT3 = vec4(dxMat.z, dxMat.x, dxMat.y, on);
}
#endif
#endif
void main()
{
#if DX_LIT
if(dxSurface()) { dxMain(); return; }          // cahaya tambahan & yang digambar sesudah pass cahaya: jalur asli, seperti efek
#endif
lowp vec4 fcolor;
#if IRIS_P_DIFFUSE == 1
lowp vec4 diffuseColor = texture(Diffuse, Out_Tex0, -1.5);
#elif IRIS_P_DIFFUSE == 2
lowp vec4 diffuseColor = texture(Diffuse, Out_Tex0);
#elif IRIS_P_DIFFUSE == 3
lowp vec4 diffuseColor = texture(Diffuse, Out_Tex0, -0.5);
#endif
#if IRIS_P_FCOLOR_DIFFUSE
fcolor = diffuseColor;
#endif
#if IRIS_P_WATERDETAIL
float waterDetail = texture(EnvMap, Out_WaterDetail IRIS_BIAS(-1.0)).x + texture(EnvMap, Out_WaterDetail2 IRIS_BIAS(-1.0)).x;
#endif
#if IRIS_P_WATERMUL
fcolor *= vec4(Out_Color.xyz * waterDetail * 1.1, Out_Color.w);
#endif
#if IRIS_P_DETAILMUL
fcolor *= vec4(Out_Color.xyz * texture(EnvMap, Out_Tex0.xy * DetailTiling IRIS_BIAS(-0.5)).xyz * 2.0, Out_Color.w);
#endif
#if IRIS_P_MULCOLOR
fcolor *= Out_Color;
#endif
#if IRIS_P_WATERALPHA
fcolor.a += Out_WaterAlphaBlend;
#endif
#if IRIS_P_ENVTEX1
fcolor.xyz = mix(fcolor.xyz, texture(EnvMap, Out_Tex1).xyz, EnvMapCoefficient);
#endif
#if IRIS_P_COLORONLY
fcolor = Out_Color;
#endif
#if IRIS_P_ZERO
fcolor = vec4(0.0);
#endif
#if IRIS_P_SPHERE
vec2 ReflPos = normalize(Out_Refl.xy) * (Out_Refl.z * 0.5 + 0.5);
#endif
#if IRIS_P_SPHERE_REMAP
ReflPos = (ReflPos * vec2(0.5,0.5)) + vec2(0.5,0.5);
#endif
#if IRIS_P_REFLTEX
lowp vec4 ReflTexture =  texture(EnvMap, ReflPos);
#endif
#if IRIS_P_REFLMIX
fcolor.xyz = mix(fcolor.xyz,ReflTexture.xyz, EnvMapCoefficient);
#endif
#if IRIS_P_REFLALPHA
fcolor.w += ReflTexture.b * 0.125;
#endif
#if IRIS_P_SPEC
fcolor.xyz += Out_Spec;
#endif
#if IRIS_P_FOG
fcolor.xyz = mix(fcolor.xyz, FogColor, Out_FogAmt);
#endif
#if IRIS_P_BRIGHTEN
fcolor.xyz += fcolor.xyz * 0.5;
#endif
fragColor = fcolor;
#if IRIS_P_ALPHA_FROM_COLOR && IRIS_P_ALPHA_FROM_COLOR_FIRST
fragColor.a = Out_Color.a;
#endif
#if IRIS_P_ALPHATEST == 1
if (diffuseColor.a < IRIS_ALPHA_REF) { discard; }
#elif IRIS_P_ALPHATEST == 2
if (fragColor.a < IRIS_ALPHA_REF) { discard; }
#endif
#if IRIS_CASTER
if(dxCasting())                      // pass bayangan: hanya alpha test, kaca tipis tidak menghalangi cahaya
{
    if(fragColor.a < 0.4) { discard; }
    fragColor = vec4(0.0); dxT1 = vec4(0.0); dxT2 = vec4(0.0); dxT3 = vec4(0.0);
    return;
}
#endif
#if IRIS_P_ALPHA_FROM_COLOR && !IRIS_P_ALPHA_FROM_COLOR_FIRST
fragColor.a = Out_Color.a;
#endif
#if IRIS_P_ALPHAMOD
fragColor.a *= AlphaModulate;
#endif
dxT1 = vec4(0.0); dxT2 = vec4(0.0); dxT3 = vec4(0.0);
#if IRIS_COREWORLD
if(dxActive())
{
	if(dxSurface())                  // rumput kecil, coretan & noda yang digambar bersama dunia: ikut diterangi seperti permukaan
	{
		if(dxSolid()) fragColor.a = 1.0;
		mediump float on = fragColor.a >= 0.5 && !dxDecal() ? 1.0 : 0.0;
		dxT2 = vec4(clamp(fragColor.rgb, 0.0, 1.0), fragColor.a);
		dxT1 = vec4(0.5, 0.5, 1.0, on);
		dxT3 = vec4(dxPack(DX_K_LEAF, 0.3), 0.9, dxPackF0(0.03), on);
		fragColor.rgb = vec3(0.0);
	}
	else if(dxDarken()) { dxT2 = vec4(clamp(fragColor.rgb, 0.0, 1.0), fragColor.a); fragColor.rgb = vec3(0.0); }        // hanya warna dasar
	else fragColor.rgb = dxFromDisplay(fragColor.rgb);       // asap, api, corona, papan neon: warna layar yang dimaksud game -> cahaya
}
#endif
}
