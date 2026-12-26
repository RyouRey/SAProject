// water.glsl - permukaan air (WATER.md), dipakai water_compose (kedalaman & refraksi) dan water (forward cadangan)
#ifndef IRIS_WATER_GLSL
#define IRIS_WATER_GLSL 1
// pantulan: langit menurut arah, layar & probe, matahari & bulan. N normal gelombang, rough = riak yang tidak terurai,
// sh = visibilitas cahaya langsung. F = Fresnel
mediump vec3 waterReflection(PhysLights L, highp vec3 rel, highp vec3 V, mediump vec3 N, mediump float rough, mediump float sh, highp vec3 camW, out mediump float F)
{
    mediump float NoV = clamp(dot(N, V), 1e-3, 1.0);
    // riak di bawah piksel memiringkan permukaan ke arah mata: Fresnel di sudut rendah tidak pernah penuh
    highp float a = rough * rough;
    const mediump vec3 f0 = vec3(0.02);
    F = physF_Schlick(f0, sqrt(min(NoV * NoV + 0.5 * a * a, 1.0))).g;
    mediump vec3 R = reflect(-V, N);
    R.z = abs(R.z);                                        // pantulan ke bawah = memantul lagi di gelombang berikutnya
    mediump vec3 env = physEnvRadiance(L, R, rough);
#if IRIS_SSR
    physSSRPrepare(camW, rel, N, V, rough);                // gedung, bukit & lampu di permukaan air
    env = mix(env, irisProbe.rgb, irisProbe.a);
    env = mix(env, irisSSR.rgb, irisSSR.a);
#endif
    mediump vec3 refl = env * F;
#if PHYS_SPECULAR
    highp vec3 Nh = N;
    for(int i = 0; i < 2; ++i)
    {
        highp vec3 D = i == 0 ? L.sunDir : L.moonDir, H = normalize(D + V);
        mediump float NoL = max(dot(N, D), 0.0);
        highp float sp = physD_GGX(max(dot(Nh, H), 0.0), a) * physV_SmithGGX(NoV, NoL, a);
        refl += min(sp, 256.0) * physF_Schlick(f0, max(dot(V, H), 0.0)) * (i == 0 ? L.sun : L.moon) * NoL * sh;
    }
#endif
    return refl;
}
#endif
