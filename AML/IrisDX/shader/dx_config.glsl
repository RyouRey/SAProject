// dx_config.glsl - angka IrisDX. Yang bertanda [ini] diganti nilai IrisDX.ini lewat makro.
#ifndef DX_CONFIG
#define DX_CONFIG
precision highp int;        // bawaan GLES di fragment shader = mediump (16 bit di Mali): daftar lampu per petak butuh 32 bit
#ifndef DX_FETCH            // 1 = pass cahaya membaca 4 data per piksel langsung di dalam ubin GPU, 0 = lewat tekstur
#define DX_FETCH 0
#endif
#ifndef DX_RELIEF           // [ini] timbul permukaan dari gambar teksturnya sendiri (0 = rata)
#define DX_RELIEF 1.0
#endif
#ifndef DX_SHADOW_SOFT      // [ini] 1 = tepi bayangan dekat 4 sampel, 0 = 1 sampel
#define DX_SHADOW_SOFT 1
#endif
#ifndef DX_SSR              // [ini] pantulan layar di air, jalan basah & mobil
#define DX_SSR 1
#endif
#ifndef DX_SSR_STEPS        // [ini]
#define DX_SSR_STEPS 14
#endif
#ifndef DX_AO               // [ini] kepekatan sudut & celah (0 = mati)
#define DX_AO 1.0
#endif
#ifndef DX_AO_STEPS
#define DX_AO_STEPS 8
#endif
#ifndef DX_CLOUD_STEPS      // [ini]
#define DX_CLOUD_STEPS 40
#endif
#ifndef DX_CLOUD_LOW        // ketinggian alas & puncak awan (m)
#define DX_CLOUD_LOW 420.0
#endif
#ifndef DX_CLOUD_HIGH
#define DX_CLOUD_HIGH 700.0
#endif
#ifndef DX_FXAA             // [ini]
#define DX_FXAA 1
#endif
#ifndef PHYS_DEBUG_VIEW     // [Shader] DebugView: 1 arah, 2 jenis & bahan, 3 warna dasar, 4 celah gelap, 5 cahaya, 6 pantulan
#define PHYS_DEBUG_VIEW 0
#endif

// jenis permukaan (3 bit atas data ke-4 kanal r; 5 bit sisanya daya serap air)
#define DX_K_NONE     0
#define DX_K_BUILDING 1
#define DX_K_OBJECT   2
#define DX_K_PED      3
#define DX_K_VEHICLE  4
#define DX_K_WATER    5
#define DX_K_LEAF     6

#define DX_PI     3.14159265
#define DX_INV_PI 0.31830989
#define DX_EV     1.51571657     // kompensasi eksposur 2^0.6 (= Iris)
#endif
