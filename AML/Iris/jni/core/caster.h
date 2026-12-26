// caster.h - pass caster: entitas dunia digambar ulang ke peta kedalaman dari sudut pandang cahaya (bayangan
// matahari feature/shadow, peta kubus lampu feature/light). Satu blok uniform CoreCaster (binding 9): semua shader
// dunia mendeklarasikannya; selama pass (ccParams.x = 1) vertex memakai ccLightVP x WorldPos dan fragment hanya
// menjalankan alpha test. Peta & FBO milik fitur; modul ini hanya mode shader + culling paksa mati.
//   thread render: Begin(vp) sebelum caster, End() sesudahnya (di dalam panggilan pass KEEP_STATE fitur)
//   thread game  : state RenderWare caster (game/renderer) disimpan/dipasang/dikembalikan di sekitar daftar caster
#pragma once

namespace iris::caster {

enum { UBO_BINDING = 9 };

bool Init();                         // sekali; mendaftarkan blok shader + pass::AddSync. false = game tanpa culling paksa
bool Available();                    // blok terdaftar (shader dunia punya mode caster)
void RenderSync(bool newContext);    // UBO (nol = bukan pass) sebelum draw pertama

// thread render
bool Begin(const float lightVP[16]);
void End();

// thread game: gambar daftar entitas lewat pipeline game (RenderOneNonRoad) dengan state caster
struct Group { void* saved[8]; bool open; };
void GroupBegin(Group& g);           // simpan state RW sekali per frame
void Draw(void* const* list, int n); // pasang state caster lalu gambar (panggil setelah Emit pass mulai)
void GroupEnd(Group& g);

// ---- uji
struct TestInfo { unsigned ubo; float params[4]; float vp[16]; unsigned begins; };
void GetTestInfo(TestInfo* out);
void ResetForTest();

} // namespace iris::caster
