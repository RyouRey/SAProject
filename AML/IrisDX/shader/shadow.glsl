// shadow.glsl - bayangan matahari & bulan: tiga peta kedalaman di sekitar kamera (feature/shadow), dibaca sekali per piksel layar.
#ifndef IRIS_SHADOWS
#define IRIS_SHADOWS 0
#endif
#if IRIS_SHADOWS
layout(std140, binding = IRIS_SHADOW_BINDING) uniform CoreShadow     // urutan = feature/shadow.h UBO
{
    highp mat4 csShadowVP;  // dunia -> uv & kedalaman [0,1] tingkat 0
    highp vec4 csParams;    // y terima bayangan, z ukuran texel tingkat 0 (m), w kekuatan
    highp vec4 csParams2;   // w jari-jari sampel (texel)
    highp vec4 csLight;
    highp vec4 csCScale[3]; // uv_k = uv_0 x xyz + csCOff[k].xyz; w geser normal (m)
    highp vec4 csCOff[3];   // xyz offset, w bias kedalaman
    highp vec4 csInfo;      // x jumlah tingkat
};
layout(binding = 13) uniform highp sampler2DShadow dxMap0;
layout(binding = 14) uniform highp sampler2DShadow dxMap1;
layout(binding = 15) uniform highp sampler2DShadow dxMap2;
#endif

// cahaya utama yang sampai ke titik dunia w (normal N) 0..1; di luar peta = far. Satu fetch = 2x2 perbandingan perangkat keras.
mediump float dxShadow(highp vec3 w, highp vec3 N, mediump float far)
{
#if IRIS_SHADOWS
    if(csParams.y < 0.5) return far;
    highp vec3 sc = (csShadowVP * vec4(w, 1.0)).xyz, n0 = mat3(csShadowVP) * N;
    highp vec3 a = sc * csCScale[0].xyz + csCOff[0].xyz;
    highp vec2 e = abs(a.xy - 0.5);
    mediump float s = far;
    if(max(e.x, e.y) < 0.485)
    {
        a += n0 * csCScale[0].xyz * csCScale[0].w; a.z -= csCOff[0].w;
#if DX_SHADOW_SOFT
        highp vec2 t = csParams2.w / vec2(textureSize(dxMap0, 0));
        s = 0.25 * (textureLod(dxMap0, vec3(a.xy + vec2(-0.7, -0.2) * t, a.z), 0.0) + textureLod(dxMap0, vec3(a.xy + vec2(0.2, -0.7) * t, a.z), 0.0) +
                    textureLod(dxMap0, vec3(a.xy + vec2(0.7, 0.2) * t, a.z), 0.0) + textureLod(dxMap0, vec3(a.xy + vec2(-0.2, 0.7) * t, a.z), 0.0));
#else
        s = textureLod(dxMap0, a, 0.0);
#endif
    }
    else
    {
        highp vec3 b = sc * csCScale[1].xyz + csCOff[1].xyz;
        e = abs(b.xy - 0.5);
        if(csInfo.x > 1.5 && max(e.x, e.y) < 0.485)
        {
            b += n0 * csCScale[1].xyz * csCScale[1].w; b.z -= csCOff[1].w;
            s = textureLod(dxMap1, b, 0.0);
        }
        else if(csInfo.x > 2.5)
        {
            highp vec3 c = sc * csCScale[2].xyz + csCOff[2].xyz;
            e = abs(c.xy - 0.5);
            highp float m = max(e.x, e.y);
            if(m < 0.485)
            {
                c += n0 * csCScale[2].xyz * csCScale[2].w; c.z -= csCOff[2].w;
                s = mix(textureLod(dxMap2, c, 0.0), far, smoothstep(0.40, 0.485, m));
            }
        }
    }
    return mix(1.0, s, clamp(fxKeyE.w * csParams.w, 0.0, 1.0));
#else
    return far;
#endif
}
