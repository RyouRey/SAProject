// world.vs.glsl - vertex shader semua benda dunia IrisDX. Kategori menentukan DX_KIND sebelum menyertakan berkas ini.
//
// Bagian IRIS_* = semua baris vertex shader asli game (RQShader::BuildVertexSource) dalam GLSL ES 3.20, dijaga makro per
// kombinasi flag. Dipakai utuh untuk efek, interior, dan kalau IrisDX belum siap. Bagian DX_LIT menyiapkan data bahan &
// keterbukaan dari data game (warna verteks, bahan RenderWare, cahaya tabrakan) untuk world.fs.glsl.
precision highp float;
#include "dx.glsl"
#include "world_kind.glsl"
uniform mat4 ProjMatrix;
uniform mat4 ViewMatrix;
uniform mat4 ObjMatrix;
#if IRIS_VD_AmbientLightColor
uniform lowp vec3 AmbientLightColor;
#endif
#if IRIS_VD_MaterialEmissive
uniform lowp vec4 MaterialEmissive;
#endif
#if IRIS_VD_MaterialAmbient
uniform lowp vec4 MaterialAmbient;
#endif
#if IRIS_VD_MaterialDiffuse
uniform lowp vec4 MaterialDiffuse;
#endif
#if IRIS_VD_DirLightDiffuseColor
uniform lowp vec3 DirLightDiffuseColor;
#endif
#if IRIS_VD_DirLightDirection
uniform vec3 DirLightDirection;
#endif
#if IRIS_VD_DirBackLightDirection
uniform vec3 DirBackLightDirection;
#endif
#if IRIS_VD_DirLight2DiffuseColor
uniform lowp vec3 DirLight2DiffuseColor;
#endif
#if IRIS_VD_DirLight2Direction
uniform vec3 DirLight2Direction;
#endif
#if IRIS_VD_DirLight3DiffuseColor
uniform lowp vec3 DirLight3DiffuseColor;
#endif
#if IRIS_VD_DirLight3Direction
uniform vec3 DirLight3Direction;
#endif
in vec3 Position;
#if IRIS_VD_Normal
in vec3 Normal;
#endif
#if IRIS_VD_TexCoord0 == 4
in vec4 TexCoord0;
#elif IRIS_VD_TexCoord0 == 2
in vec2 TexCoord0;
#endif
#if IRIS_VD_GlobalColor
in vec4 GlobalColor;
#endif
#if IRIS_VD_BoneWeight
in vec4 BoneWeight;
#endif
#if IRIS_VD_BoneIndices
in vec4 BoneIndices;
#endif
#if IRIS_VD_Bones
uniform highp vec4 Bones[IRIS_BONES];
#endif
#if IRIS_VD_NormalMatrix
uniform mat3 NormalMatrix;
#endif
#if IRIS_VD_CameraPosition
uniform vec3 CameraPosition;
#endif
#if IRIS_VD_FogDistances
uniform vec3 FogDistances;
#endif
#if IRIS_VD_WaterSpecs
uniform vec3 WaterSpecs;
#endif
#if IRIS_VD_Color2
in vec4 Color2;
#endif
#if IRIS_VD_ColorInterp
uniform lowp float ColorInterp;
#endif
#if IRIS_VD_EnvMapCoefficient
uniform lowp float EnvMapCoefficient;
#endif
#if IRIS_VD_Out_Tex0
out DX_UVP vec2 Out_Tex0;
#endif
#if IRIS_VD_Out_Tex1
out mediump vec2 Out_Tex1;
#endif
#if IRIS_VD_Out_Refl
out mediump vec3 Out_Refl;
#endif
#if IRIS_VD_Out_FogAmt
out mediump float Out_FogAmt;
#endif
#if IRIS_VD_Out_Color
out lowp vec4 Out_Color;
#endif
#if IRIS_VD_Out_Spec
out lowp vec3 Out_Spec;
#endif
#if IRIS_VD_Out_WaterDetail
out mediump vec2 Out_WaterDetail;
#endif
#if IRIS_VD_Out_WaterDetail2
out mediump vec2 Out_WaterDetail2;
#endif
#if IRIS_VD_Out_WaterAlphaBlend
out mediump float Out_WaterAlphaBlend;
#endif
#if DX_LIT
layout(location = 7) in highp vec4 irisMaterialIn;   // kekasaran, F0, daya serap, 2 + jenis (materials.dat), konstan per draw
layout(location = 8) in highp vec4 irisOpenIn;       // x keterbukaan ke langit (cahaya tabrakan entitas), y 1 = diketahui
out highp vec3 dxRel;             // titik - kamera (m)
#if DX_KIND != DX_K_WATER
#if DX_HASN
out mediump vec3 dxNrm;           // normal dunia, nol = tidak ada (dihitung per piksel)
#endif
out mediump vec4 dxTint;          // rgb pengali warna tekstur, a keterbukaan ke langit
out mediump vec3 dxEmit;          // cahaya: bangunan = dari prelight malam (dikali warna dasar), lainnya = bahan menyala
flat out mediump vec4 dxMat;      // x kekasaran, y kode daya pantul, z kode jenis, w timbul (m), 0 daun, -1 kaca, -2 kabel
#endif
#endif
void main() {
#if IRIS_V_SKIN
	ivec4 BlendIndexArray = ivec4(BoneIndices);
	mat4 BoneToLocal;
	BoneToLocal[0] = Bones[BlendIndexArray.x*3] * BoneWeight.x;
	BoneToLocal[1] = Bones[BlendIndexArray.x*3+1] * BoneWeight.x;
	BoneToLocal[2] = Bones[BlendIndexArray.x*3+2] * BoneWeight.x;
	BoneToLocal[3] = vec4(0.0,0.0,0.0,1.0);
#if IRIS_V_BONE_Y
	BoneToLocal[0] += Bones[BlendIndexArray.y*3] * BoneWeight.y;
	BoneToLocal[1] += Bones[BlendIndexArray.y*3+1] * BoneWeight.y;
	BoneToLocal[2] += Bones[BlendIndexArray.y*3+2] * BoneWeight.y;
#endif
#if IRIS_V_BONE_Z
	BoneToLocal[0] += Bones[BlendIndexArray.z*3] * BoneWeight.z;
	BoneToLocal[1] += Bones[BlendIndexArray.z*3+1] * BoneWeight.z;
	BoneToLocal[2] += Bones[BlendIndexArray.z*3+2] * BoneWeight.z;
#endif
#if IRIS_V_BONE_W
	BoneToLocal[0] += Bones[BlendIndexArray.w*3] * BoneWeight.w;
	BoneToLocal[1] += Bones[BlendIndexArray.w*3+1] * BoneWeight.w;
	BoneToLocal[2] += Bones[BlendIndexArray.w*3+2] * BoneWeight.w;
#endif
#endif
#if IRIS_V_WORLDPOS_SKIN
	vec4 WorldPos = ObjMatrix * (vec4(Position,1.0) * BoneToLocal);
#endif
#if IRIS_V_WORLDPOS
	vec4 WorldPos = ObjMatrix * vec4(Position,1.0);
#endif
#if IRIS_V_SPHERE_XFORM
    vec3 ReflVector = WorldPos.xyz - CameraPosition.xyz;
	vec3 ReflPos = normalize(ReflVector);
    ReflPos.xy = normalize(ReflPos.xy) * (ReflPos.z * 0.5 + 0.5);
	gl_Position = vec4(ReflPos.xy, length(ReflVector) * 0.002, 1.0);
#endif
#if IRIS_V_VIEWPOS
	vec4 ViewPos = ViewMatrix * WorldPos;
	gl_Position = ProjMatrix * ViewPos;
#endif
#if IRIS_V_NORMAL == 1
vec3 WorldNormal = normalize(vec3(WorldPos.xy - CameraPosition.xy, 0.0001)) * 0.85;
#elif IRIS_V_NORMAL == 2
vec3 WorldNormal = mat3(ObjMatrix) * (Normal * mat3(BoneToLocal));
#elif IRIS_V_NORMAL == 3
vec3 WorldNormal = (ObjMatrix * vec4(Normal,0.0)).xyz;
#elif IRIS_V_NORMAL == 4
vec3 WorldNormal = vec3(0.0, 0.0, 0.0);
#endif
#if IRIS_V_FOG
Out_FogAmt = clamp((length(WorldPos.xyz - CameraPosition.xyz) - FogDistances.x) * FogDistances.z, 0.0, IRIS_FOG_MAX);
#endif
#if IRIS_V_TEX0 == 2
Out_Tex0 = (NormalMatrix * vec3(IRIS_TEXCOORD_SRC, 1.0)).xy;
#elif IRIS_V_TEX0 == 1
Out_Tex0 = IRIS_TEXCOORD_SRC;
#endif
#if IRIS_V_REFLVEC
vec3 reflVector = normalize(WorldPos.xyz - CameraPosition.xyz);
#endif
#if IRIS_V_REFLECT
reflVector = reflVector - 2.0 * dot(reflVector, WorldNormal) * WorldNormal;
#endif
#if IRIS_V_OUT_REFL
Out_Refl = reflVector;
#endif
#if IRIS_V_OUT_TEX1
Out_Tex1 = vec2(length(reflVector.xy), (reflVector.z * 0.5) + 0.25);
#endif
#if IRIS_V_INTERPCOLOR
lowp vec4 InterpColor = mix(GlobalColor, Color2, ColorInterp);
#endif
#if IRIS_V_LIGHTING
vec3 Out_LightingColor;
#endif
#if IRIS_V_AMBIENT == 1
Out_LightingColor = AmbientLightColor * MaterialAmbient.xyz * 1.5;
#elif IRIS_V_AMBIENT == 2
Out_LightingColor = AmbientLightColor * MaterialAmbient.xyz + IRIS_COLOR_SRC.xyz;
#elif IRIS_V_AMBIENT == 3
Out_LightingColor = AmbientLightColor * MaterialAmbient.xyz + MaterialEmissive.xyz;
#endif
#if IRIS_V_BACKLIGHT
Out_LightingColor += (max(dot(DirLightDirection, WorldNormal), 0.0) + max(dot(DirBackLightDirection, WorldNormal), 0.0)) * DirLightDiffuseColor;
#endif
#if IRIS_V_LIGHT1
Out_LightingColor += max(dot(DirLightDirection, WorldNormal), 0.0) * DirLightDiffuseColor;
#endif
#if IRIS_V_LIGHT2
Out_LightingColor += max(dot(DirLight2Direction, WorldNormal), 0.0) * DirLight2DiffuseColor;
#endif
#if IRIS_V_LIGHT3
Out_LightingColor += max(dot(DirLight3Direction, WorldNormal), 0.0) * DirLight3DiffuseColor;
#endif
#if IRIS_V_OUTCOLOR == 1
Out_Color = vec4((Out_LightingColor.xyz + IRIS_COLOR_SRC.xyz * 1.5) * MaterialDiffuse.xyz, (MaterialAmbient.w) * IRIS_COLOR_SRC.w);
#elif IRIS_V_OUTCOLOR == 2
Out_Color = vec4(Out_LightingColor * MaterialDiffuse.xyz, MaterialAmbient.w * IRIS_COLOR_SRC.w);
#elif IRIS_V_OUTCOLOR == 3
Out_Color = IRIS_COLOR_SRC;
#endif
#if IRIS_V_CLAMP
Out_Color = clamp(Out_Color, 0.0, 1.0);
#endif
#if IRIS_V_SPEC == 1
float specAmt = max(pow(dot(reflVector, DirLightDirection), IRIS_SPEC_POW), 0.0) * EnvMapCoefficient * 2.0;
#elif IRIS_V_SPEC == 2
float specAmt = max(pow(dot(reflVector, DirLightDirection), IRIS_SPEC_POW), 0.0) * 0.125;
#endif
#if IRIS_V_OUT_SPEC
Out_Spec = specAmt * DirLightDiffuseColor;
#endif
#if IRIS_V_WATERDETAIL
Out_WaterDetail = (Out_Tex0 * 4.0) + vec2(WaterSpecs.x * -0.3, WaterSpecs.x * 0.21);
#endif
#if IRIS_V_WATERDETAIL2
Out_WaterDetail2 = (Out_Tex0 * -8.0) + vec2(WaterSpecs.x * 0.12, WaterSpecs.x * -0.05);
#endif
#if IRIS_V_WATERALPHA
Out_WaterAlphaBlend = distance(WorldPos.xy, CameraPosition.xy) * WaterSpecs.y;
#endif
#if DX_LIT
	{
#if IRIS_VD_CameraPosition
		highp vec3 dxCam = CameraPosition;
#else
		highp vec3 dxCam = -(transpose(mat3(ViewMatrix)) * ViewMatrix[3].xyz);
#endif
		dxRel = WorldPos.xyz - dxCam;
#if DX_KIND != DX_K_WATER
#if DX_HASN
#if DX_KIND == DX_K_PED || DX_KIND == DX_K_OBJECT
		highp vec3 dxN = WorldNormal;
#else
		highp vec3 dxN = (ObjMatrix * vec4(Normal, 0.0)).xyz;
#endif
		dxNrm = dot(dxN, dxN) > 1e-6 ? normalize(dxN) : vec3(0.0);
#endif
		int t = int(irisMaterialIn.w + 0.5) - 2, kind = DX_KIND;      // jenis materials.dat, -1 = tidak dikenal
		bool leaf = t == 3 || (t < 0 && bool(IRIS_F_CAMNORMAL));
		// ---- warna & keterbukaan dari data game
#if DX_KIND == DX_K_BUILDING
#if IRIS_VD_GlobalColor
		highp vec3 day = GlobalColor.rgb;                          // prelight siang: cahaya panggang = seberapa terbuka ke langit
#else
		highp vec3 day = vec3(1.0);
#endif
#if IRIS_VD_Color2
		highp vec3 ngt = Color2.rgb;                               // prelight malam: jendela menyala & tanah dekat lampu
#else
		highp vec3 ngt = day * 0.5;
#endif
		highp float ld = dot(day, vec3(0.2126, 0.7152, 0.0722));
		dxTint.a = clamp(ld * 2.2, 0.0, 1.0);
		dxTint.rgb = mix(vec3(1.0), clamp(day / max(ld, 0.04), 0.6, 1.5), 0.5);        // rona tanah & dinding dari warna verteks
#if IRIS_VD_MaterialDiffuse
		dxTint.rgb *= MaterialDiffuse.rgb;
#endif
		// yang lebih terang dari malam biasa (0.55 x siang) = kena lampu
		highp vec3 g = max(ngt - day * 0.55, 0.0);
		dxEmit = fxCity.rgb * (g * g * (leaf ? 0.08 : 1.0));
#else
#if IRIS_VD_MaterialDiffuse
		dxTint.rgb = MaterialDiffuse.rgb;
#else
		dxTint.rgb = vec3(1.0);
#endif
		dxTint.a = irisOpenIn.y > 0.5 ? irisOpenIn.x : 1.0;
#if DX_KIND == DX_K_OBJECT && IRIS_F_EMISSIVE && IRIS_VD_GlobalColor
		dxTint.a *= clamp(dot(GlobalColor.rgb, vec3(0.2126, 0.7152, 0.0722)) * 2.2, 0.0, 1.0);
#endif
#if IRIS_VD_MaterialEmissive && (IRIS_V_AMBIENT == 3 || DX_KIND == DX_K_VEHICLE)
		highp vec3 me = MaterialEmissive.rgb; me *= me;
		dxEmit = min(me * (1000.0 * fxMisc.x), vec3(12.0));        // lampu yang menyala ~1000 cd/m2
#else
		dxEmit = vec3(0.0);
#endif
#endif
		// ---- bahan
		highp float r = irisMaterialIn.x, f0 = irisMaterialIn.y, po = irisMaterialIn.z;
#if DX_KIND == DX_K_VEHICLE
		highp float gloss = 0.0;
#if IRIS_VD_EnvMapCoefficient || IRIS_PD_EnvMapCoefficient
		gloss = 1.0;
#endif
		if(t < 0 || r < 0.0) { r = mix(0.55, 0.16, gloss); f0 = mix(0.04, 0.07, gloss); }        // cat & kaca mobil: lapisan bening
		if(po < 0.0 || t < 0) po = 0.0;
#elif DX_KIND == DX_K_PED
		if(t < 0 || r < 0.0) r = 0.62;
		if(t < 0 || f0 < 0.0) f0 = 0.035;
		if(t < 0 || po < 0.0) po = 0.5;
#elif DX_KIND == DX_K_OBJECT
		if(t < 0 || r < 0.0) r = 0.60;
		if(t < 0 || f0 < 0.0) f0 = 0.04;
		if(t < 0 || po < 0.0) po = 0.4;
#else
		if(t < 0 || r < 0.0) r = 0.82;
		if(t < 0 || f0 < 0.0) f0 = 0.04;
		if(t < 0 || po < 0.0) po = 0.6;
		if(t == 9) po = 0.75;                                       // rumput menyerap air: tanpa genangan
#endif
		if(leaf) kind = DX_K_LEAF;
		dxMat = vec4(r, t == 1 ? DX_METAL : dxPackF0(f0), dxPack(kind, po), 0.0);
#if DX_BUMP
		// tinggi timbul (m) per beda terang tekstur
		dxMat.w = t == 2 ? -1.0 : t == 17 ? -2.0 : leaf ? 0.0 : t == 1 || t >= 13 ? 0.010 : t == 8 || t == 12 ? 0.018 : 0.032;
#else
		dxMat.w = t == 2 ? -1.0 : t == 17 ? -2.0 : leaf ? 0.0 : 0.01;
#endif
#endif
	}
#endif
#if IRIS_CASTER
	// pass bayangan: posisi di peta kedalaman cahaya (skinning & matriks objek sudah di WorldPos)
	if(dxCasting())
	{
#if IRIS_V_WORLDPOS || IRIS_V_WORLDPOS_SKIN
		gl_Position = ccLightVP * vec4(WorldPos.xyz, 1.0);
#else
		gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
#endif
	}
#endif
}
