// lights.glsl - blok data lampu & kotak benda per frame (thread game, dari data game)
#ifndef IRIS_LIGHTS
#define IRIS_LIGHTS 0
#endif
#if IRIS_LIGHTS
layout(std140, binding = IRIS_LIGHTS_BINDING) uniform DXLights      // urutan = math/light.h UBO
{
    highp vec4 lpPos[32];           // xyz pusat relatif kamera (m), w 1 / jangkauan^2
    highp vec4 lpCol[32];           // rgb kekuatan (satuan layar x m^2), w jari-jari sumber^2
    highp vec4 lpDir[32];           // xyz arah sorot, w jenis: 0 bola, 1 kerucut, 2 lampu depan mobil
    highp vec4 lpCone[32];          // kerucut: x cos luar, y 1 / (cos dalam - cos luar)
    highp uvec4 lpMask[24];         // lampu yang menyentuh tiap petak layar (12 x 8, satu bit per lampu)
    highp vec4 lpInfo;              // x jumlah
};
#endif
#ifndef IRIS_BOXES
#define IRIS_BOXES 0
#endif
#if IRIS_BOXES
layout(std140, binding = IRIS_BOXES_BINDING) uniform DXBoxes        // urutan = dx/contact.h UBO
{
    highp vec4 bxX[16];             // sumbu kanan kotak tabrakan, w pusat x (relatif kamera)
    highp vec4 bxY[16];             // sumbu depan, w pusat y
    highp vec4 bxZ[16];             // sumbu atas, w pusat z
    highp vec4 bxH[16];             // setengah ukuran (m), w jangkauan gelapnya (m)
    highp uvec4 bxMask[24];         // kotak yang menyentuh tiap petak layar
};
#endif
