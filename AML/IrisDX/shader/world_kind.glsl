// world_kind.glsl - kombinasi flag yang memakai pencahayaan IrisDX (dipakai vertex & fragment dunia)
#if DX_KIND == DX_K_VEHICLE
#define DX_LIT (IRIS_COREWORLD && IRIS_P_DIFFUSE && IRIS_VD_Normal && IRIS_VD_MaterialDiffuse)
#elif DX_KIND == DX_K_PED || DX_KIND == DX_K_OBJECT
#define DX_LIT (IRIS_COREWORLD && IRIS_V_LIGHTING && IRIS_VD_Normal && IRIS_VD_MaterialDiffuse && IRIS_PD_Out_Color)
#elif DX_KIND == DX_K_BUILDING
#define DX_LIT (IRIS_COREWORLD && IRIS_P_DIFFUSE)
#elif DX_KIND == DX_K_WATER
#define DX_LIT (IRIS_COREWORLD && IRIS_V_WORLDPOS)
#else
#define DX_LIT 0
#endif
#define DX_SWAYS ((DX_KIND == DX_K_BUILDING || DX_KIND == DX_K_OBJECT) && (IRIS_V_WORLDPOS || IRIS_V_WORLDPOS_SKIN))
#if DX_LIT && DX_KIND == DX_K_BUILDING
#define DX_UVP highp
#else
#define DX_UVP mediump
#endif
