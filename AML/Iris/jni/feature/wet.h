// wet.h - keterbukaan ke langit & hujan dari data game untuk permukaan basah (WET.md). Tanpa pengaturan sendiri:
// kebasahan & genangan dari core/world, material dari [Materials].
//   #4 cahaya tabrakan per entitas: setelah CPed/CVehicle/CObject::SetupLighting (game/lighting), nibble siang
//      CPhysical::m_lightingFromCollision -> atribut verteks konstan 8 (x keterbukaan 0..1, y 1 = diketahui) lewat
//      pass::EmitRaw (urutan RenderQueue = urutan draw entitas); sebelum RemoveLighting kembali "tidak diketahui".
//      Shader ped/kendaraan/objek: teduh = matahari terhalang, langit sebagian tertutup, tidak basah.
//   #6 zona cull.ipl (game/zones): zona tanpa hujan (NoRain) & terowongan dekat kamera -> blok CoreZones (binding
//      14, maks 16 zona). Shader: permukaan di dalam zona kering (physRainOpen, uji titik CZoneDef game).
//      Prelight bangunan tetap keterbukaan per permukaan (data per verteks).
#pragma once

namespace iris::wet {

enum { ATTRIB = 8, UBO_BINDING = 14, kMaxZones = 16 };
constexpr float kZoneRadius = 400.0f;   // m dari kamera

// isi blok CoreZones (std140)
struct ZonesUBO { float info[4]; float a[kMaxZones][4]; float b[kMaxZones][4]; };   // a: sudut xy, vektor 1; b: vektor 2, z bawah, z atas

bool Init();                            // sebelum shader::Init (blok CoreZones)
void RenderSync(bool newContext);
void LogSummary();

// ---- uji
struct TestInfo { unsigned ubo; ZonesUBO mirror; float lastAttrib[2]; unsigned emits; int zones; };
void GetTestInfo(TestInfo* out);
void ResetForTest();

} // namespace iris::wet
