// world.fs.glsl - fragment shader semua benda dunia IrisDX. Kategori menentukan DX_KIND sebelum menyertakan berkas ini.
//
// Jalur DX (dxMain): satu sampel gambar tekstur, matahari + bayangan + cahaya sekitar langsung di sini, arah & jenis permukaan ke
// target 1 & 2. Sisanya (pantulan, celah gelap, lampu, air, kabut) dikerjakan sekali per piksel layar di scene.fragment.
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
layout(location = 2) out mediump vec4 dxT2;
#if DX_LIT
in highp vec3 dxRel;
in highp vec3 dxSh;
in mediump vec3 dxNrm;
in mediump vec4 dxLamp;
in lowp vec4 dxMat;
flat in highp int dxType;
#if DX_KIND == DX_K_VEHICLE && DX_CARDROPS
in highp vec3 dxObjP;
in mediump vec3 dxObjN;
#endif

// alpha akhir seperti shader asli game (tanpa tekstur pantulan)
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
#if IRIS_P_REFLALPHA
	a += 0.06;                                     // kaca: aslinya biru tekstur pantulan x 0.125
#endif
#if IRIS_P_ALPHA_FROM_COLOR
	a = Out_Color.a;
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
lowp vec4 dxTexel() { return vec4(1.0); }          // benda tanpa tekstur: warna materialnya saja
#endif

#if DX_KIND == DX_K_WATER
// permukaan air: warna yang sudah ada (dasar air) dibiarkan, hanya tinggi muka air & bayangan yang dicatat. Dasar laut buatan game
// (z -70, shader yang sama): biru gelap polos.
void dxMain()
{
#if IRIS_CASTER
	if(dxCasting()) discard;
#endif
	highp float z = fxCam.z + dxRel.z;
	if(z < -60.0)
	{
		fragColor = vec4((fxTop.rgb * 0.25 + fxAmb.rgb * 0.05) * vec3(0.55, 0.9, 1.0), 1.0);
		dxT1 = vec4(0.5, 0.5, 1.0, 1.0); dxT2 = vec4(0.0, 0.0, 0.0, 1.0);
		return;
	}
	fragColor = vec4(0.0);
	dxT1 = vec4(dxPackHeight(z), 0.0, 1.0);
	dxT2 = vec4(dxPack(DX_K_WATER, 0.0), dxShadow(dxSh, vec3(0.0, 0.0, 1.0)), 1.0, 1.0);
}
#else
// normal permukaan dari bentuk segitiganya, menghadap kamera
highp vec3 dxGeometric(highp vec3 rel)
{
	highp vec3 n = cross(dFdx(rel), dFdy(rel));
	highp float l = length(n);
	n = l > 1e-12 ? n / l : vec3(0.0, 0.0, 1.0);
	return dot(n, rel) > 0.0 ? -n : n;
}
#if DX_KIND == DX_K_VEHICLE && DX_CARDROPS
// butir air di badan & kaca mobil: sel acak di ruang objek (ikut bergerak bersama mobil), di sisi tegak meluncur turun
mediump vec3 dxDrops(mediump vec3 N)
{
	mediump vec3 a = abs(dxObjN);
	bool top = a.z > max(a.x, a.y) * 0.8;
	highp vec2 p = (top ? dxObjP.xy : a.x > a.y ? dxObjP.yz : dxObjP.xz) * 26.0;
	highp vec3 dx = dFdx(dxRel), dy = dFdy(dxRel);
	highp vec2 ux = dFdx(p), uy = dFdy(p);
	mediump float w = fxRain.y * smoothstep(12.0, 4.0, length(dxRel));
	highp float det = ux.x * uy.y - ux.y * uy.x;
	if(w < 0.03 || abs(det) < 1e-9 || max(length(ux), length(uy)) > 0.6) return N;
	if(!top) p.y += fxTime.x * floor(1.0 + 5.0 * dxHash12(vec2(floor(p.x), 5.0)));
	highp vec2 c = floor(p), h = dxHash22(c), v = p - c - 0.5 - (h - 0.5) * 0.55;
	mediump float r = 0.14 + 0.20 * h.x;
	v /= r;
	mediump float d2 = dot(v, v);
	if(d2 > 1.0 || fract(h.y * 7.3) > w * 0.75) return N;
	highp vec3 T = normalize((dx * uy.y - dy * ux.y) / det), B = normalize((dy * ux.x - dx * uy.x) / det);
	return normalize(N + vec3(T * v.x + B * v.y) * (0.75 * d2));
}
#endif
void dxMain()
{
	// turunan layar & tekstur: sebelum discard
	highp vec3 G = dxGeometric(dxRel);
	lowp vec4 tex = dxTexel();
	mediump float alpha = dxAlpha(tex.a);
#if DX_KIND == DX_K_BUILDING && IRIS_PD_Diffuse && IRIS_PD_Out_Tex0
	// kerikil & celah: tinggi dari terang gambar teksturnya sendiri (2 sampel tambahan), lantai saja
	mediump vec2 rl = vec2(0.0);
	highp vec3 dpx = dFdx(dxRel), dpy = dFdy(dxRel);
	highp vec2 dux = dFdx(Out_Tex0), duy = dFdy(Out_Tex0);
	mediump float rk = float(DX_RELIEF) * smoothstep(0.6, 0.8, G.z) * smoothstep(45.0, 12.0, length(dxRel));
	if(rk > 0.0)
	{
		// tingkat mip sama dengan sampel utama (bias tekstur game), supaya selisihnya hanya dari gambar
		const mediump float kB = IRIS_P_DIFFUSE == 1 ? 0.35355 : IRIS_P_DIFFUSE == 3 ? 0.70711 : 1.0;
		mediump float h0 = dxLuma(tex.rgb);
		rl = vec2(dxLuma(textureGrad(Diffuse, Out_Tex0 + dux, dux * kB, duy * kB).rgb), dxLuma(textureGrad(Diffuse, Out_Tex0 + duy, dux * kB, duy * kB).rgb)) - h0;
	}
#endif
#if IRIS_P_ALPHATEST == 1
	if(tex.a < IRIS_ALPHA_REF) { discard; }
#elif IRIS_P_ALPHATEST == 2
	if(alpha < IRIS_ALPHA_REF) { discard; }
#endif
#if IRIS_CASTER
	if(dxCasting())                                  // pass bayangan: hanya alpha test, kaca tipis tidak menghalangi cahaya
	{
		if(alpha < 0.4) { discard; }
		fragColor = vec4(0.0); dxT1 = vec4(0.0); dxT2 = vec4(0.0);
		return;
	}
#endif
#if IRIS_P_ALPHAMOD
	alpha *= AlphaModulate;
#endif
	mediump vec3 base = tex.rgb * dxMat.rgb;
#if IRIS_P_DETAILMUL && IRIS_PD_DetailTiling && IRIS_PD_EnvMap
	base *= texture(EnvMap, Out_Tex0.xy * DetailTiling IRIS_BIAS(-0.5)).xyz * 2.0;
#endif

	// arah permukaan: dari model kalau ada, kalau tidak dari bentuk segitiganya (lantai dibuat sedikit lebih rata: lipatan tanah halus)
	mediump vec3 N = dxNrm;
	if(dot(N, N) < 0.25) N = normalize(vec3(G.xy, G.z + 0.35 * step(0.5, G.z)));
	else { N = normalize(N); if(dot(N, vec3(G)) < 0.0) N = -N; }

#if DX_KIND == DX_K_VEHICLE && DX_CARDROPS
	mediump vec3 Nd = dxDrops(N);
#endif

	int kind = DX_KIND;
	mediump float wrap = 0.0;
#if DX_KIND == DX_K_BUILDING || DX_KIND == DX_K_OBJECT
	if(dxType == 3) { kind = DX_K_LEAF; wrap = 0.35; }          // daun: cahaya tembus
#endif

	// matahari / bulan + bayangan
	mediump float nl = dot(N, vec3(fxLight.xyz));
	mediump float dif = wrap > 0.0 ? mix(clamp(nl, 0.0, 1.0), 0.75, wrap) : clamp(nl, 0.0, 1.0);
	mediump float vis = dif > 0.0 ? dxShadow(dxSh, N) : 0.0;
	mediump float open = dxLamp.a;
	mediump vec3 amb = vec3(fxAmb.rgb) * (0.90 + 0.10 * N.z);
#if DX_KIND == DX_K_BUILDING
	amb *= 0.76 + 0.24 * open;
#else
	amb *= 1.2;
#endif
	mediump vec3 sun = vec3(fxTint.rgb) * (dif * vis);
	mediump vec3 c = base * (amb + sun);
#if DX_KIND == DX_K_BUILDING
	c = mix(c, max(c, base * 2.0), min(dxLamp.rgb * (wrap > 0.0 ? 0.25 : 1.0), vec3(1.0)));   // jendela menyala & area terang dari prelight malam
#else
	c += base * dxLamp.rgb * 1.8;                                  // lampu kendaraan & benda menyala
#endif

#if DX_KIND == DX_K_BUILDING && IRIS_PD_Diffuse && IRIS_PD_Out_Tex0
	if(rk > 0.0)
	{
		// normal dari turunan tinggi (Mikkelsen): tanpa peta normal & tanpa tangen
		highp vec3 Nh = vec3(N);
		highp vec3 r1 = cross(dpy, Nh), r2 = cross(Nh, dpx);
		highp float det = dot(dpx, r1);
		highp vec3 g = sign(det) * (float(rl.x) * r1 + float(rl.y) * r2) * (0.035 * float(rk));
		mediump vec3 Nr = vec3(normalize(abs(det) * Nh - g));
		mediump float d2 = clamp(dot(Nr, vec3(fxLight.xyz)), 0.0, 1.0);
		c += base * vec3(fxTint.rgb) * ((d2 - dif) * vis * 0.6);
		N = Nr;
	}
#endif
	mediump float coef = dxMat.a;
#if DX_KIND == DX_K_VEHICLE && DX_CARDROPS
	N = Nd;
#endif
#if DX_KIND == DX_K_BUILDING
	if(dxType >= 9 && dxType <= 11) open *= 0.4;       // rumput, tanah, pasir menyerap air: hampir tanpa genangan
#endif
	fragColor = vec4(max(c, vec3(0.0)), alpha);
	dxT1 = vec4(N * 0.5 + 0.5, 1.0);
	dxT2 = vec4(dxPack(kind, coef), dif > 0.0 ? vis : 0.0, open, 1.0);
}
#endif
#endif
void main()
{
#if DX_LIT
if(dxActive()) { dxMain(); return; }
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
    fragColor = vec4(0.0); dxT1 = vec4(0.0); dxT2 = vec4(0.0);
    return;
}
#endif
#if IRIS_P_ALPHA_FROM_COLOR && !IRIS_P_ALPHA_FROM_COLOR_FIRST
fragColor.a = Out_Color.a;
#endif
#if IRIS_P_ALPHAMOD
fragColor.a *= AlphaModulate;
#endif
dxT1 = vec4(0.0); dxT2 = vec4(0.0);          // efek tidak menyentuh arah & jenis permukaan di belakangnya
}
