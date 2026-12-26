// dx_config.glsl - angka IrisDX. Yang bertanda [ini] diganti nilai IrisDX.ini lewat makro.
#ifndef DX_CONFIG
#define DX_CONFIG
#ifndef DX_RELIEF           // [ini] kerikil & celah lantai dari gambar teksturnya (0 = mati)
#define DX_RELIEF 1.0
#endif
#ifndef DX_SWAY             // [ini] daun bergoyang
#define DX_SWAY 1.0
#endif
#ifndef DX_SHADOW_SOFT      // [ini] 1 = tepi bayangan dekat 4 sampel, 0 = 1 sampel
#define DX_SHADOW_SOFT 1
#endif
#ifndef DX_SSR              // [ini] pantulan layar
#define DX_SSR 1
#endif
#ifndef DX_SSR_STEPS        // [ini]
#define DX_SSR_STEPS 20
#endif
#ifndef DX_AO               // [ini] kepekatan sudut & celah (0 = mati)
#define DX_AO 1.0
#endif
#ifndef DX_AO_STEPS
#define DX_AO_STEPS 11
#endif
#ifndef DX_LIGHT            // [ini] cahaya lampu (0 = mati)
#define DX_LIGHT 1.0
#endif
#ifndef DX_SPEC             // [ini] kilau matahari di jalan & mobil
#define DX_SPEC 1.0
#endif
#ifndef DX_PUDDLE           // [ini] luas genangan
#define DX_PUDDLE 1.0
#endif
#ifndef DX_WATER            // [ini] terang air
#define DX_WATER 1.0
#endif
#ifndef DX_FOAM             // [ini] busa tepi air
#define DX_FOAM 1.0
#endif
#ifndef DX_CARDROPS         // [ini] tetesan air di mobil
#define DX_CARDROPS 1
#endif
#ifndef DX_CLOUD_STEPS      // [ini]
#define DX_CLOUD_STEPS 40
#endif
#ifndef DX_CLOUD_LOW        // [ini] ketinggian alas & puncak awan (m)
#define DX_CLOUD_LOW 420.0
#endif
#ifndef DX_CLOUD_HIGH
#define DX_CLOUD_HIGH 700.0
#endif
#ifndef DX_FXAA             // [ini]
#define DX_FXAA 1
#endif
#ifndef DX_LENSDROPS        // [ini] tetesan di layar saat hujan
#define DX_LENSDROPS 1
#endif
#ifndef DX_STREAKS          // [ini] garis hujan di layar
#define DX_STREAKS 1
#endif
#ifndef DX_DOF              // [ini] kabur jauh
#define DX_DOF 0
#endif
#ifndef DX_MOTION           // [ini] kabur gerak
#define DX_MOTION 0
#endif
#ifndef DX_VEHICLE_BRIGHT
#define DX_VEHICLE_BRIGHT 1.15
#endif
#ifndef PHYS_DEBUG_VIEW     // [Shader] DebugView: 1 normal, 2 jenis, 3 matahari & bayangan, 4 AO, 5 cahaya lampu, 6 pantulan
#define PHYS_DEBUG_VIEW 0
#endif

// jenis permukaan di target 2 (3 bit atas), sisanya koefisien pantul 0..31
#define DX_K_NONE     0
#define DX_K_BUILDING 1
#define DX_K_OBJECT   2
#define DX_K_PED      3
#define DX_K_VEHICLE  4
#define DX_K_WATER    5
#define DX_K_LEAF     6
#endif
