# Iris — rancangan kerangka (draf 1, 2026-12-17)

Iris (`libIris.so`) adalah pembangunan ulang SA Core Patch 1.47.0 untuk GTA SA Android 2.10 arm64 (AML).
SA Core Patch 1.47.0 diarsipkan apa adanya; zip rilis 1.47.0 milik user berisi source lengkap.

## 1. Identitas
| hal | SA Core Patch | Iris |
|---|---|---|
| library | `libSACorePatch.so` | `libIris.so` |
| ID AML | `net.sacorepatch.core` | `net.iris.core` |
| pengaturan | `SACorePatch.ini` | `Iris.ini` |
| log | `SACorePatch.log` | `Iris.log` |
| versi | 1.47.0 | mulai 1.0.0 |
| awalan kode | `SACP_`, `g_SACP`, `sacp_*.cpp` | namespace `iris`, folder per lapisan |
| awalan shader | `GLX_`, `glx*`, `PHYS_` | `IRIS_`, `iris*` |

Mod lama dan Iris tidak boleh terpasang bersamaan (hook sama).

## 2. Aturan dasar
1. **Satu jalur per fitur.** Tidak ada "jalur lama", tidak ada cadangan tebakan. Fungsi lama yang diganti dihapus, tidak disimpan.
2. **Fitur tidak menyentuh memori game.** Semua baca/tulis data game lewat lapisan `game/`.
3. **Data game dulu.** Kalau game memang tidak punya data untuk suatu kasus, pakai nilai fisika tetap yang tertulis
   (mis. kelas lampu "umum"), bukan tebakan dari nama, bentuk, atau warna.
4. **Satu tabel pengaturan** = sumber tunggal: bagian, kunci, nilai bawaan, batas, live/restart. INI dibaca & ditulis dari
   tabel ini (dulu: `main.cpp` membaca INI dan `sacp_settings.cpp` punya daftar terpisah).
5. **Tiap fitur = bagian murni + bagian tipis.** Matematika di `math/` (diuji di host), GL/hook di modul fitur.
6. **Thread jelas.** Data game dibaca di thread game → snapshot per frame → thread render hanya membaca snapshot.
7. **Log sekali main cukup.** Tiap lapisan melapor status saat mulai (simbol, patch, kemampuan GL, JPatch), lalu
   ringkasan berkala. Tujuannya satu kali main sudah mengumpulkan semua info bug.
8. **Kecocokan:** JPatch (dan CheatMenu nanti). FLA tetap dipakai sebagai limit adjuster.

## 3. Lapisan
```
feature/  ─┐  hanya memakai core/, game/, math/, platform/
core/     ─┤  hanya memakai game/, math/, platform/
game/     ─┤  hanya memakai platform/
platform/ ─┘
math/        murni, tanpa GL & tanpa game (dipakai semua)
shader/      GLSL (ditanam ke .so)
```

### platform/
| modul | isi |
|---|---|
| `main` | lem AML, urutan init |
| `log` | `Iris.log` |
| `config` | tabel pengaturan tunggal + baca/tulis `Iris.ini` |
| `hook` | hook inline, slot GOT berantai (aman bersama JPatch), patch memori dengan verifikasi kata instruksi |
| `gl` | pemuat fungsi GL, snapshot/restore state GL, cek kemampuan |
| `jpatch` | baca `JPatch.ini` (kunci yang menyentuh render) + cek fungsi yang sudah dibelokkan JPatch |

### game/ (lapisan data game)
| modul | data |
|---|---|
| `sym` | tabel semua simbol/alamat, diselesaikan & diverifikasi sekali saat mulai |
| `clock` | jam & menit game, kecepatan waktu |
| `weather` | `CWeather`: Rain, Foggyness, Wind, WetRoads, Sandstorm, InTunnelness, UnderWaterness, cuaca lama/baru/interpolasi |
| `camera` | posisi, matriks, FOV, near/far, target render kamera |
| `zones` | `CCullZones` (NoRain, Tunnel, InTunnelness, CamNoRain/PlayerNoRain), interior |
| `entity` | tipe, model, flag IDE, model tabrakan, `GetLightingFromCol`, data object.dat |
| `water` | bidang air `CWaterLevel` (quad, segitiga, sudut), waktu ombak, Wavyness |
| `ground` | tinggi tanah dari tabrakan game (`CWorld::FindGroundZFor3DCoord`) |
| `lights` | hook `AddLight` + kelas sumber lampu dari pemanggil |
| `traffic` | status lampu lalu lintas dari `CTrafficLights` |
| `renderer` | daftar entitas terlihat, `RenderScene`, pass pantulan |
| `rq` | RenderQueue: titik sisip pass, perintah, target render |
| `shaderflags` | bit flag shader game → fitur & kategori (dari `BuildPixelSource`/`BuildVertexSource` yang sudah terbongkar) |

### core/ (infrastruktur, dipindah apa adanya)
| modul | isi |
|---|---|
| `frame` | urutan kerja per frame di thread game & render |
| `world` | WorldState fisika (matahari, bulan, langit, cahaya buatan, lux) |
| `sky` | timecyc & colorcycle buatan dari WorldState + waktu game |
| `exposure` | meter luminans layar + adaptasi |
| `hdr` | target HDR RGBA16F + resolve |
| `gbuffer` | G-buffer deferred, mode UBO (binding 13), state per buffer |
| `pass` | urutan pass render, GL state guard |
| `shader` | compose, shader tertanam, cache program, `physics.glsl`, UBO WorldState |

### feature/
`skyobj` (matahari, bulan, bintang) · `cloud` (awan volumetrik) · `water` (kedalaman & refraksi air) · `material` · `wet` (genangan, aliran air, aktor basah) · `shadow` (CSM + PCF) ·
`ao` (GTAO) · `light` (titik/sorot + bayangan kubus) · `ssr` · `post` (bloom, god rays, lensa, Purkinje) ·
`engine` (Graphics, Memory, Streaming, Simulation, Performance) · `order` (depan-ke-belakang) · `path` (OBB/assets)

## 4. Pemetaan file lama → baru
| lama | baru |
|---|---|
| `main.cpp` (bagian INI), `sacp_settings.cpp` | `platform/config` (satu tabel) |
| `main.cpp` (init) | `platform/main` |
| `sacp_log`, `sb.h`, `cxx_shim` | `platform/log`, `platform/util` |
| `sacp_mem` | `platform/hook` |
| `sacp_compat` (GOT berantai, JPatch) | `platform/hook` + `platform/jpatch` |
| `sacp_compat` (pemindai semua mod), `sacp_diag` | dipadatkan ke `platform/jpatch` |
| `sacp_gl.h` | `platform/gl` |
| `sacp_game` | `game/sym` + modul `game/*` |
| `shader_probe` | **diganti** `game/shaderflags` |
| `sacp_world`, `sacp_physics` | `core/world` + `math/physics` |
| `sacp_timecyc` | `core/sky` |
| `sacp_meter` | `core/exposure` |
| `sacp_hdr` | `core/hdr` + `feature/post` |
| `sacp_deferred`, bagian G-buffer `sacp_ao` | `core/gbuffer` |
| `sacp_render`, `sacp_rq` | `core/pass` + `game/rq` |
| `sacp_sim` | `core/frame` |
| `shader_engine`, `shader_compose`, `shader_embedded`, `sacp_progcache` | `core/shader` |
| `shader_loader` | hanya untuk uji host |
| `sacp_sky`, `sacp_skyobj`, `sacp_skymath`, `sacp_stars_data.h` | `feature/skyobj` + `math/sky` |
| `sacp_material`, `sacp_material_dat.h` | `feature/material` |
| `sacp_shadow`, `sacp_shadowmath` | `feature/shadow` + `math/shadow` |
| `sacp_ao`, `sacp_aomath` | `feature/ao` + `math/ao` |
| `sacp_pointlights`, `sacp_plmath`, `sacp_lights` | `feature/light` + `game/lights` + `game/traffic` + `math/light` |
| `sacp_ssr` | `feature/ssr` |
| `sacp_engine`, `sacp_memory`, `sacp_streaming`, `sacp_simulation`, `sacp_perf` | `feature/engine/*` |
| `sacp_order` | `feature/engine/order` (kunci FrontToBack ada di [Graphics]; fitur tidak memanggil fitur lain) |
| `sacp_path` | `feature/path` |
| `sacp_api`, `include/SACorePatch.h` | ditunda (CheatMenu nanti); tabel `config` sudah siap dipakai API |

## 5. Tebakan → data game (logika lama dihapus)
| # | logika lama (tebakan) | pengganti (data game) |
|---|---|---|
| 1 | kelas lampu dari nama pemanggil (`dladdr`) | alamat pemanggil dicocokkan dengan rentang fungsi di tabel simbol game (alamat + ukuran) + argumen `AddLight` yang ditulis game per titik panggil. Pemanggil: `ProcessLightsForEntity`, `CEntity::PreRender`, `CFire`, `CExplosion`, `CWeapon` (moncong senjata), `CVehicle`/`CAutomobile`/`CBike::PreRender`, `DoPlaneGunFireFX`, `CTrafficLights`, opcode script. Tidak cocok = kelas "umum" |
| 2 | tiang lampu dari bentuk kotak tabrakan (`OwnerIsFixture`, `FixtureNear`) | respons tabrakan khusus "lamppost" di object.dat, `bIsLampPost`, `CTrafficLights::IsMITrafficLight`, tipe entitas |
| 3 | jam game diubah sementara di `ProcessLightsForEntity` (photocell) | patch instruksi pembaca jam di fungsi itu, tiap kata instruksi diverifikasi |
| 4 | `physColShade` dibalik dari `DirLightDiffuseColor` | `CPhysical::GetLightingFromCol` per entitas |
| 5 | status lampu lalu lintas dari warna | `CTrafficLights::LightForCars1_Visual/2_Visual`, `LightForPeds` + `FindTrafficLightType` |
| 6 | tempat teduh hujan dari prelight saja | `CCullZones` (NoRain, Tunnel, InTunnelness) + `CWeather::InTunnelness`; prelight tetap data per permukaan |
| 7 | render target utama dari FBO frame lalu | target render kamera game |
| 8 | daun dari normal kamera, material dari nama tekstur saja | flag IDE (pohon, palem, kaca, …) untuk daun & kaca; `materials.dat` untuk sisanya |
| 9 | fitur shader asli dari pencocokan teks source game (+ penormal teks JPatch) | bit flag shader game + kunci `JPatch.ini` yang mengubah shader |

## 6. Dibuang (tidak dipindah)
| yang dibuang | alasan |
|---|---|
| PCSS + `PCSSMinMax` | pilihan user: PCF biasa |
| jalur forward untuk benda padat (`Deferred=0`) | deferred selalu; forward hanya untuk benda transparan |
| `[AO] SameFrame=0` | jalur lama (AO dari frame lalu) |
| vertex asli game per kategori (`building.vertex=0` dst.) + konversi vertex ke 320 es | pencahayaan fisika butuh vertex baru |
| `[Render] WorldUBO=0`, `[Shader] CoreWorld`, `CustomUniforms` | selalu aktif (Mali membuang draw tanpa UBO) |
| `[Render] RenderPasses` | titik pass untuk mod lain, tidak dipakai |
| `[Shader] OnError=0` | shader gagal → selalu magenta + log, supaya bug kelihatan |
| `[Shader] DebugTint`, `ReplacePostFX` | alat lama / selalu aktif |
| `[Timecyc] Enabled`, `NeutralColorcycle` | timecyc & colorcycle buatan selalu dipakai |
| `[SkyObjects] GameSunCorona` | membuat matahari dobel |
| `[SkyObjects] FlipY` | tambalan; orientasi diambil dari matriks kamera |
| `[PointLights] StaticShadowCache=1` | bayangan patah-patah; diganti pakai ulang tanda caster |
| `[Compat] Scan`, `FullList` (pemindai semua mod) | cukup cek JPatch |
| `[Path] LogOverrides` panjang | diringkas di log |
| `[World] ArtificialLight`, `UrbanLightLux` | sudah mati sejak 1.13.1 (emissive object bug); cahaya buatan dari lampu nyata |

Tetap ada untuk diagnosa: `DebugView`, `DumpShaders`, `LogInterval`, `GpuTimer` (versi glFinish 1.43.5).

## 7. Pelajaran dari HP yang wajib dibawa
- Mali-G57: query timer GPU membuat driver crash → profil GPU pakai `glFinish` di batas efek.
- Mali: draw tanpa UBO terikat dibuang → UBO selalu terikat.
- Kedalaman game di renderbuffer (DEPTH24, DEPTH16 untuk "LowAcc") → format salinan dari kueri lampiran.
- Blending game terjadi di ruang ter-encode, bukan linear.
- JPatch: hook lewat slot GOT berantai; JPatch juga mem-hook `CGame::Process` dan `ProcessLightsForEntity`;
  `OptimizeFrameOverlap` membuat thread game mendahului render satu frame; `DynamicStreamingMem` terus menulis memori streaming.
- Tiang lampu jalan besar (`lamppost2`, kotak 7,5 × 2,0 × 13,5 m) membayangi lampunya sendiri.
- Daftar lengkap diambil dari dokumen & riwayat 1.47.0 saat tiap fitur dipindah.

## 8. Urutan pemindahan
| tahap | isi | syarat lanjut |
|---|---|---|
| 0 | kerangka kosong yang bisa dibuild: `libIris.so`, log, tabel pengaturan, `Iris.ini`, kerangka uji | build & uji kerangka lulus |
| 1 | `platform/` + `game/` (semua pembaca data, termasuk sumber baru 1–9) | tiap pembaca diuji dengan memori palsu |
| 2 | `core/`: shader (berbasis flag), WorldState, timecyc & colorcycle, exposure, HDR, G-buffer, pass | uji shader & inti lama lulus |
| 3 | langit, material, bayangan matahari, AO | uji lama lulus |
| 4 | lampu (+ pengganti 1, 2, 3, 5) | uji lama + uji pengganti lulus |
| 5 | basah & hujan (+ 4, 6), SSR, post | uji lama lulus |
| 6 | mesin (5 kategori), depan-ke-belakang, Path | uji lama lulus |
| 7 | uji penuh (semua mode, ASan, compile aarch64), dokumen | rilis `Iris.zip` 1.0.0 |

Uji tiap fitur dipindah bersama fiturnya dan diubah ke nama baru. Uji tetap internal (tidak dikirim).
User tetap memakai SA Core Patch 1.47.0 sampai Iris 1.0.0 dirilis.

## 9. Status
- 2026-12-17: rancangan disetujui user. **Tahap 0 selesai**: `platform/` (iris.h, plat.h, log, util, config,
  cxx_shim), `app/` (main.cpp AML, modules.cpp akar komposisi + `[Core]`), `Iris.ini` dari tabel, build.sh &
  Android.mk berbasis folder. Uji host: config, log, app, meta (aturan lapisan dijaga otomatis).
- Keputusan tahap 0: Iris membaca & menulis `Iris.ini` sendiri (bukan Config AML) supaya satu tabel = satu sumber;
  komentar, bawaan, dan batas di INI selalu sesuai kode.
- 2026-12-17: **Tahap 1 selesai** (kecuali yang dipindah ke tahap 2, lihat bawah).
  - `platform/`: `a64` (baca/tulis instruksi ARM64, dicek llvm-mc), `mem` (peta memori, tulis, tambalan
    terverifikasi, catatan tulisan Iris), `elf` (dynsym + ukuran, slot GOT, phdr dari file), `hook` (inline & GOT
    berantai, deteksi hook mod lain), `jpatch` (JPatch.ini 31 kunci render + laporan).
  - `game/`: `sym` (simbol & rentang fungsi), `state` (jam, timer, cuaca, zona cull, kamera, area), `entity` (jenis,
    model, posisi, flag IDE pohon/kaca lewat vtable atomik, object.dat lamppost, bIsLampPost, lampu lalu lintas,
    kotak & bola tabrakan, m_lightingFromCollision dengan offset dibaca dari kode GetLightingFromCol), `traffic`
    (LightForCars1/2_Visual + FindTrafficLightType), `lights` (hook AddLight + sumber dari 14 fungsi pemanggil hasil
    pemetaan semua `bl AddLight` di libGTASA user; sel foto = tambalan GetDayNightBalance inline di
    ProcessLightsForEntity +0x30..+0xF0, diperiksa dari makna instruksi: slot GOT menit/jam/detik, mov x19, x0,
    instruksi tujuan).
  - Semua nama simbol di `game/*.cpp` dicek ada di ekspor libGTASA user (uji meta).
  - Dipindah ke tahap 2 (bersama pemakainya): `platform/gl` (loader & snapshot state GL), `game/rq` (RenderQueue,
    target render kamera), `game/shaderflags` (bit flag shader game, butuh uji pembanding shader).
  - Pengganti tebakan yang sudah punya sumber data: #1 (sumber lampu), #2 (tiang), #3 (sel foto), #4 (cahaya
    tabrakan), #5 (lampu lalu lintas), #6 (zona cull), #8 (flag IDE). #7 & #9 di tahap 2.
- Tahap 2 (berjalan), urutan kerja:
  - 2a `platform/gl` + `glstate` (snapshot unit 0..n, termasuk 2D array) — SELESAI (uji `gl`, konteks EGL surfaceless).
  - 2b SELESAI: `game/events` (8 hook -> satu handler), `game/rq` (RenderQueue::Initialize statis, dicek dari kode),
    `core/pass` (Emit/Run + snapshot, Sync, konteks, program + cache, RT, layar penuh), `core/frame` (urutan
    handler). Dibuang: tahap marker & daftar pass untuk mod lain (MK_STAGE), marker material terpisah (pakai Emit
    biasa), API callback v1. Uji `render` + `gl`.
  - (rencana 2b) `game/rq` (struct RenderQueue 0x430, tabel perintah 17/19/23/46/47, Emit marker protokol game, hook
    RenderQueue::Initialize) + `game/render` (hook RenderScene/CClouds::Render/RenderEverythingBarRoads/RenderWater/
    CPostEffects::MobileRender/Render2dStuff -> satu handler event; fitur tidak dipanggil langsung dari hook) +
    `core/pass` (tahap, daftar pass, dispatch dengan snapshot GL, panggilan marker, UBO, RT, layar penuh) +
    `core/frame` (urutan handler per event, diatur app). Sumber lama: sacp_rq.cpp, sacp_render.cpp, sacp_sim.cpp.
  - 2c SELESAI: `math/worldstate.h`, `math/physics`, `math/sky` (identik 1.47.0, uji 20000/5000 masukan acak vs
    sumber asli di Iris_tests/ref147), `core/world` ([World] 12 kunci, UBO "CoreWorld" binding 7, triple buffer),
    `game/timecyc` (CColourSet + hook), `core/timecyc` ([Timecyc] 5 kunci), `game/fixes` (sortLODs aman).
    Dibuang (mati sejak 1.13.1): suku lampu kota rata (UrbanLightLux, LampTint, cahaya langit kota) + [Timecyc]
    SkyGlow (hanya berefek lewat lampu kota rata). Timecyc_ColShade dibuang (diganti #4).
  - 2d `core/exposure` + `core/hdr` + `core/gbuffer` (sacp_meter/hdr/deferred + G-buffer sacp_ao); #7 target render
    kamera game.
  - URUTAN DIUBAH: 2e dikerjakan SEBELUM 2d (meter & HDR mengompilasi program dari sistem shader).
    Nama di shader: GLX_ -> IRIS_, glx -> iris, glx_config/glx_debug.glsl -> iris_*.glsl; PHYS_, phys*, Core* blok
    & anggota cw*/cs*/... TETAP (deskriptif, mengurangi risiko). UBO WorldState tetap "CoreWorld"/cw*.
    Loader folder shader dibuang (uji memakai tabel tertanam yang dibuat ulang run.sh).
  - 2e langkah: (1) SELESAI shader_src -> Iris/shader (53 file, ganti nama otomatis); (2) game/shaderflags:
    makro IRIS_* per kombinasi flag dihitung LANGSUNG dari kondisi BuildPixelSource/BuildVertexSource (decomp
    RWMBR/SDK/rq/es2/RQES2ShaderBuilder.cpp) + kunci JPatch.ini (NoShaderTextureBias, FixFogWall,
    FixPedSpecInShaders, FixEntityFadeOut); uji setara: probe lama (ref147/shader_probe.cpp) atas teks peniru
    game (/tmp/tz/test4/vanilla_builder.h + vanilla_strings.h) untuk semua flag di kategori_flag.txt x opsi JPatch;
    (3) game/shaderhooks: hook RQShader::BuildSource, ES2Shader::Build, pointer post shader, shader aktif;
    (4) core/shader: registry makro fitur (binding blok diisi modul pemilik, bukan dipanggil), compose, tabel
    program, error.fragment (+ vertex kategori), cache program (sacp_progcache), log/dump, GLX_Time->IRIS_Time;
    IRIS_ColShade tetap 0 sampai fitur basah dipindah (#4); (5) tools/embed_shaders.py -> core/shader_embedded.cpp.
  - 2e (2) SELESAI dengan cara: `game/vanilla` membangun ulang teks shader asli game dari flag + RQCaps
    (+0x8 noFog, +0xd specAlt, +0xe noBias) + OS_SystemChip + GetMobileEffectSetting + RQMaxBones + 3 kunci JPatch
    (tabel string rodata libGTASA + alur cabang dari disassembly; identik peniru 1.47.0 untuk 152 flag perangkat x
    128 kombinasi), lalu `core/shader_marks` (port probe, makro identik 1.47.0 GLX_->IRIS_, kategori 152 flag cocok
    kategori_flag.txt). Di HP: teks game asli dari hook BuildSource dibandingkan dengan teks Iris (log selisih).
  - 2e SELESAI (3)-(5), 2026-12-17:
    - `game/shaderhooks`: hook RQShader::BuildSource (bool, dicek dari kode) + ES2Shader::Build; offset program
      ES2Shader dibaca dari kode Build ("mov xS, x0 ... bl glCreateProgram@plt ; str w0, [xS, #off]", stub PLT
      dicocokkan ke slot GOT glCreateProgram; libGTASA 2.10: 0x3EC); pointer teks post (contrastVShader + 4 pixel).
      Hook rqSelectShader TIDAK dipakai: perintah 17 RenderQueue sudah lewat `core/frame` (Sync tiap pilih shader).
    - `core/shader`: [Shader] DumpShaders, DebugView, SpecularAA, ProgramCache ([Shader] Enabled dibuang: sistem
      shader = inti Iris). Registri blok (SetBinding; selain CoreWorld hanya aktif kalau CoreWorld aktif) + makro
      (Define; pemilik: world -> CoreWorld 7, timecyc -> PHYS_EV_COMP/PHYS_TONEMAP). Compose main/post/pass/error;
      pass menyebut blok yang dibaca (NEED_SHADOWS/LIGHTS/GBUFFER), bukan daftar nama pass di sistem shader.
      Deferred = G-buffer (MODE, dicek perangkat saat program disusun) + RT float (FRAME); AO tidak wajib.
    - `core/shader_programs`: tabel per flag (makro dari teks yang DIBANGUN ULANG dari data game; teks game hanya
      dibandingkan -> PERINGATAN + dump .rebuilt.*), placeholder //IRIS:M:/P:, gagal -> error.fragment (vertex
      kategori, G-buffer ditulis nol) -> shader asli; pasangan campuran; log error + dump; GLSL ES 3.20 dicek.
    - `core/shader_cache` (port sacp_progcache): slot GOT lewat `hook::Got` (tercatat), juga untuk pass Iris
      (pass::SetProgramCache). Ringkasan program baru tiap 300 frame (AFTER_SWAP).
    - `tools/embed_shaders.py` -> `jni/core/shader_embedded.cpp` (build.sh memanggil kalau python3 ada).
    - Dibuang dari shader: IRIS_MRT/IRIS_MRT_SUN (AO frame yang sama tanpa deferred = jalur forward benda padat),
      hdr_compose.fragment (pass gabung MRT), contact shadow MRT (irisSunL/Diff/Spec), IRIS_DEBUG_TINT +
      iris_debug.glsl, IRIS_VERTEX_ORIGINAL (vertex asli game dibuang). GLX_Time tidak dipindah: tidak ada shader
      yang memakainya. IRIS_ColShade tetap 0 (= tanpa teduh) sampai fitur basah/#4 dipindah (tahap 5).
    - Sisa untuk tahap 3 (AO): physScreenAO jalur peta frame lalu (SameFrame=0) masih ada di physics.glsl, mati
      (caoParams.x = 0); dibersihkan bersama blok CoreAO.
    - Uji: `shader` (registri, sumber, dekoder offset, 543 program = 152 flag x 3 susunan blok + error per
      kategori + 4 post + 16 pass compile+link GLSL ES 3.20 di Mesa, alur hook palsu: placeholder, Build, teks
      beda, campuran, post, program rusak -> error.fragment, dump & log), `cache` (port uji progcache 1.47.0).
  - 2d SELESAI, 2026-12-17:
    - `core/exposure` ([Exposure] 7 kunci sama dengan 1.47.0): pass ukur di post (setelah salin kedalaman, sebelum
      resolve HDR), PBO + fence, sambung ke core/world lewat ScreenExposure.
    - #7 `game/rendertarget`: render target dunia = `backTarget` game (EmuRenderTarget), FBO objek di +off yang dibaca
      dari kode RQ_Command_rqTargetSelect ("ldr w1, [xT, #off] ; bl glBindFramebuffer@plt", 2.10: 0x20);
      `NoRenderTarget` = dunia ke layar. Tekstur & ukuran dari lampiran GL. Pengganti "FBO di titik post frame lalu".
    - `core/hdr` (inti, selalu aktif kalau backTarget ada; [HDR] Enabled dibuang): UBO CoreFrame 10, RT game ->
      RGBA16F di tempat, salinan adegan, resolve hdr_resolve (kurva + dither). Antarmuka untuk modul lain:
      OnWorldBegin/End (gbuffer), SetCompose (gbuffer: cahaya deferred), AddStage + ResolveInputs (feature/post
      tahap 5: bloom, sinar, starburst, optik matahari, vignetting, Purkinje), AddAfterResolve (AA tahap 6).
      Kunci [HDR] lain (Bloom, GodRays, LensFlare, ...) ikut feature/post di tahap 5.
    - `game/camera`: kamera RenderWare dunia (Scene + RwFrameGetLTM), offset RwCamera dicek dari kode
      RwCameraSetNearClipPlane/SetViewWindow.
    - `core/gbuffer` (inti; [Graphics] Deferred dibuang): kedalaman frame (milik gbuffer, bukan AO lagi) + kamera
      yang dipakai dunia, G-buffer 4 target di awal dunia HDR, hook GOT state blending -> CoreMode 13 (0/1/2),
      cahaya deferred hdr_deferred sebagai adegan HDR. Antarmuka fitur: OnDepth (AO tahap 3 menghitung peta di
      sini), AddInput (peta AO, contact shadow, sumber bayangan). Perangkat tanpa 5 draw buffer / glColorMaski:
      blok CoreMode mati -> dunia forward (keterbatasan perangkat, bukan pilihan pengguna).
    - core/frame & core/pass: pendaftaran handler tanpa duplikat (Init boleh dipanggil ulang).
    - Uji: `exposure` 18, `hdr` 23, `gbuffer` 25 (port uji deferred 1.47.0: mode 0/1/2, penjaga state, glClear,
      cahaya deferred, lapisan tembus), `shader` + susunan "deferred tanpa fitur" (724 program).

- **Tahap 3 SELESAI**, 2026-12-21 (langit, material, bayangan matahari, AO):
  - `feature/ao` + `math/ao`: GTAO dari kedalaman frame yang sama (gbuffer::OnDepth), riwayat temporal lewat
    pemetaan kamera (dibuang saat potong kamera), dipakai pass cahaya deferred (gbuffer::AddInput). Dibuang: blok
    CoreAO di shader dunia, physScreenAO (jalur frame lalu), [AO] SameFrame. DebugView 10/11 di pass deferred.
  - `feature/shadow` + `math/shadow`: cascade 1..3 + PCF (PCSS, peta min/max, sampler mentah unit 8-10, tabel Vogel,
    Ablate dibuang; csParams2.z & csInfo.zw cadangan = 0). Caster dari `game/scene` (daftar terlihat & LOD game +
    sektor bangunan/objek di luar layar, filter terlihat/area/induk LOD dari data entitas) digambar ulang lewat
    `game/renderer` (RenderOneNonRoad, state RW disimpan/dikembalikan, culling paksa mati RQ_Command_rqDisableCull).
    Handler awal adegan didaftarkan PERTAMA (sebelum gbuffer & hdr). UBO CoreShadow 8 + peta dummy berisi kedalaman
    1 ada sebelum draw pertama (pass::AddSync). Contact shadow lewat gbuffer::AddInput (arah cahaya frame ini; jalan
    juga tanpa peta). ReplaceGameShadows -> timecyc::SetGameShadowsReplaced per frame.
  - `feature/skyobj` + `math/skyobj` (+ math/stars_data.cpp dari tools/gen_stars.py): matahari, bulan, bintang
    fisika dalam satu pass di awal CClouds::Render adegan utama. Proyeksi dari kamera dunia `game/camera` (sumbu +
    view window, shader/sky_view.glsl) = sama dengan rekonstruksi deferred; offset TheCamera+0xA10 & FlipY dibuang.
    `game/sky`: bulan, bintang (11 + bintang besar) & corona/lens flare matahari game dimatikan dengan menjadikan
    cabang bersyarat game sendiri tanpa syarat; letaknya dicari dari pola instruksi di fungsi itu (bukan alamat
    tetap), tiap kata dicek. Rata-rata bentuk piringan bulan di-cache (dihitung ulang kalau arah matahari bergeser
    > 0.06 derajat). Batas piringan HDR (SetSunDiscCap) diisi feature/post tahap 5 bersama sunclip. Dibuang:
    GameSunCorona, FlipY, deteksi MovingMoon/StarrySkies (hanya JPatch & CheatMenu yang didukung).
  - `feature/material` + `math/material` (+ data/materials.dat -> feature/material_dat.cpp): #8 data game dulu:
    flag IDE model (kaca kode/artis = kaca seluruh model; pohon & palem = daun untuk tekstur tanpa aturan, kulit
    batang tetap kayu) lewat `game/rwmaterial` (AtomicDefaultRenderCallBack + CVisibilityPlugins::GetModelInfoIndex),
    materials.dat untuk sisanya. Catatan: "daun dari normal kamera" ternyata data game (flag camnorm texdb ->
    bit flag shader CAMNORMAL), tetap dipakai di shader. Atribut 7 dikirim lewat pass::EmitRaw (tanpa Sync/penjaga
    state: perubahan per draw). [Materials] GlassInterior/DetailNormals/WetActors/WallStreaks -> makro shader.
  - `platform/a64`: B.cond (baca/tulis, dicek llvm-mc). `core/pass`: EmitRaw.
  - Uji: `ao` 8, `shadow` 60 (peta berisi bayangan atap yang benar di 3 cascade lewat sampel ulang), `skyobj` 41
    (matahari HDR di arah yang benar, bulan & 8404 bintang), `material` 39; semua 26 mode lulus, ASan+UBSan bersih,
    cek sintaks aarch64 54 file.

- **Tahap 4 SELESAI**, 2026-12-22 (lampu + pengganti #1, #2, #3, #5):
  - `core/caster` (baru): pass peta kedalaman cahaya bersama. UBO CoreCaster 9 (ccLightVP, ccParams.x = sedang
    menggambar caster) dipakai semua shader verteks (`IRIS_CASTER`); CoreShadow hanya untuk menerima bayangan.
    Bayangan matahari & peta kubus lampu sama-sama lewat GroupBegin/Draw/GroupEnd (state RW + culling paksa mati).
    `core/pass`: flag RAW (EmitRaw). `game/state`: FrameCounter.
  - `math/light` (port sacp_plmath 1.47.0, identik): Make (EdgeLux x jangkauan^2 x kecerahan, cd langsung untuk
    lampu fotometri, warna benda hitam dari kelvin), Select, muka kubus GL + uji bola/kerucut, profil low beam &
    kerucut, sudut ruang, Pack, ShadowVisible, RadiusFromCorona. Total cahaya game (PL_GameTotal) pindah ke
    `game/lights` (rumus game).
  - `game/lights`: sink AddLight dipanggil SETELAH AddLight game (slot daftar CPointLights terbaca: posisi slot =
    terima, -1 = ditolak); pemilik 2dfx + corona dari ProcessLightsForEntity (lampu satu arah 0x800 dari belakang
    tetap menerangi, corona "mati" game didaftarkan); GenerateLightsAffectingObject: lampu yang dihitung Iris
    dilewati verteks game, totalnya tetap ditambahkan; sel foto jendela bangunan (m_fDNBalanceParam) + lampu 2dfx.
  - `game/vehicle` (baru): lampu depan/belakang/rem/mundur dari dummy model + keadaan kendaraan (rem, gas, gigi,
    pengemudi); genangan tekstur lampu depan dilewati kalau sorot fisika diterima; lampu mundur + corona baru.
  - `game/searchlight` (baru): sorot heli & skrip dari array game; genangan tekstur di tanah dilewati untuk sorot
    yang terpilih (berkas di udara tetap). `game/traffic`: kepala lampu yang menyala dari 2dfx model + warna 2dfx
    (#5), genangan tekstur lalu lintas dilewati. `game/entity`: Transform, Effect2d.
  - `feature/light`: [PointLights] 37 kunci (StaticShadowCache dibuang -> pakai ulang tanda tangan caster maks 2 s:
    posisi/model/matriks sama, ada ped = gambar ulang) + [Lights] Photocell. Kelas dari sumber pemanggil (#1).
    Lampu yang ditolak game tetap dipakai sampai MaxLightDistance. Lampu game diganti (lampu arah pusat mobil, lampu
    lalu lintas 14 m) hanya kalau penggantinya terpilih. #2 tiang lampu dari data: pemilik 2dfx bukan penghalang
    kalau objek / bIsLampPost / object.dat / bola < 4 m; caster bIsLampPost yang menempel di lampu dilewati.
    Peta kubus: cube map array DEPTH24 unit 11 (dummy 1x1 sebelum draw pertama), slot tetap per lampu, muka di luar
    berkas sorot / di belakang kamera tidak digambar, ShadowContrast (bayangan tak terlihat dengan eksposur ini =
    tanpa peta). Urutan: handler adegan sesudah bayangan matahari, sebelum gbuffer.
  - Uji: `lightmath` 23 (setara 1.47.0 untuk 20000 masukan acak: Make, Select, Pack byte per byte, muka kubus,
    profil, sudut ruang, corona, total game + kewajaran fisika), `light` 62 (game palsu lengkap + GL: peta kubus
    berisi bayangan yang benar, pakai ulang/gerak/ped, kendaraan, kereta, mundur, sorot heli & skrip, lalu lintas,
    sel foto, GenerateLights), `lights` 30, `game` 51; semua 28 mode lulus, ASan+UBSan bersih, aarch64 59 file.
  - Temuan saat uji: data per frame lampu bergantung CTimer::m_FrameCounter (StateInit wajib sebelum light::Init,
    sudah begitu di app/modules.cpp).

- **Tahap 5 SELESAI**, 2026-12-22 (basah & hujan + #4, #6, SSR, post):
  - `core/hdr` tetap inti; tahap post berurutan (urutan Init): sinar matahari (`feature/shadow`) -> optik matahari &
    sunclip (`feature/skyobj`) -> peta pantulan (`feature/ssr`, adegan sudah dengan piringan) -> bloom & lensa
    (`feature/post`). `core/world`: Render() = WorldState thread render (isi UBO CoreWorld).
  - `feature/post` ([HDR], tanpa Enabled: HDR inti): rantai bloom hdr_down/up, starburst hdr_streak semua sumber
    terang, masukan lensa (silau, hantu R^2, bilah), Purkinje dari exposure WorldState, vignetting cos^4 dari view
    window kamera dunia.
  - Pindah bagian (aturan lapisan: fitur tidak memanggil fitur lain): [HDR] GodRays/GodRayStrength -> [Shadows]
    (butuh peta cascade), [HDR] SunAureole -> [SkyObjects] (optik matahari). `skyobj::SetSunDiscCap` dihapus: batas
    piringan 0.001 internal, dipakai hanya kalau HDR menyala dan hdr_sunclip siap (tanpa itu piringan utuh).
    `math/skyobj`: AureoleParams (dari HDR_AureoleParams 1.47.0), SunOnTangentPlane.
  - `feature/ssr` ([SSR] 5 kunci; MaxDistance/Steps/MaxRoughness sekarang LIVE, isi UBO): peta setengah resolusi +
    mip di unit 7, UBO CoreSSR 12, probe kubus 64 px di unit 6 (dibuat ulang 40 m / interior), dummy sebelum draw.
  - #4 `game/lighting` + `feature/wet`: hook CPed/CVehicle/CObject::SetupLighting/RemoveLighting, nibble siang
    m_lightingFromCollision (2 x nilai, hanya kalau DN <= 0.5) -> atribut konstan 8 lewat EmitRaw. Dibuang:
    uniform IRIS_ColShade (pembalikan DirLightDiffuseColor) & Timecyc_ColShade.
  - #6 `game/zones` + `feature/wet`: CCullZones aAttributeZones (NoRain) + aTunnelAttributeZones (Tunnel; peralihan saja
    tidak) -> blok CoreZones 14 (maks 16 zona dalam 400 m, dikumpulkan ulang tiap 20 m kamera, diunggah hanya saat
    berubah). Shader physRainOpen = uji CZoneDef::IsPointWithin game; bangunan per piksel (prelight x zona), ped/
    kendaraan/objek per verteks (irisRainOpen x cahaya tabrakan). CWeather::InTunnelness tidak dipakai: zona
    terowongan sendiri lebih tepat (InTunnelness hanya penggelap kamera di 2 terowongan LA).
  - Uji: `wet` 27 (zona palsu seperti AddCullZone, uji titik = decomp untuk 20000 titik, GLSL physRainOpen asli =
    CPU untuk 2048 titik, atribut 8), `gbuffer` 52 (+ post: bloom menyebar ke langit tanpa menambah energi lantai,
    vignetting = cos^4, Purkinje, starburst; optik matahari & sunclip; SSR peta + kedalaman pandang + probe),
    `shadow` 64 (+ godrays: udara di bawah atap gelap, tidak pernah menambah cahaya), `skyobj` 48 (+ aureol =
    integral numerik), `shader` 54 (blok ZONES); semua 29 mode lulus, ASan+UBSan bersih, aarch64 64 file.
- **Tahap 6 SELESAI**, 2026-12-22 (mesin 5 kategori, depan-ke-belakang, Path):
  - Satu modul fitur `feature/engine/` (graphics, order, memory, streaming, simulation, perf + engine.cpp, internal.h)
    dengan 5 bagian Iris.ini sesudah [Core]: [Graphics] 11 kunci (Deferred dibuang: deferred selalu), [Memory] 7,
    [Streaming] 5, [Simulation] 7, [Performance] 7 (GpuTimer ikut tahap 7). FrontToBack di `feature/engine/order`
    (bukan `feature/order`): kuncinya di [Graphics] dan fitur tidak boleh memanggil fitur lain.
  - Akses game hanya lewat `game/`: `settings` (MobileSettings: toggle dikunci, slider setara, struktur dicek sekali),
    `rendertarget` (+ InstallSizeFilter emu_SetAltRenderTarget, ScreenSize), `renderlist` (ConstructRenderList:
    ms_lodDistScale & pengali LOD timecyc sementara, daftar terlihat baca/tulis, posisi kamera daftar), `memory`
    (streaming, batas texel di 4 fungsi dengan ukuran dari tabel simbol (FuncRange, bukan ukuran tetap), arena RW,
    es2TexPool), `rq` (+ SetCreateBytes: konstruktor RenderQueue, Cursor untuk statistik antrean), `streaming`
    (tabel radius/laju dari ADRP+ADD/LDR, Init2 buffer IMG, kanal tambahan saat tidak jeda), `population` (8 hook,
    pengali sementara, kamera tidak wajar -> tidak dikali), `fps` (csel -> movz w8 di DoGameState, dari FuncRange),
    `nvfile` (NvFOpen: resolver fitur memberi FILE*, root palsu = APK -> OBB, cache game lewat files/, probe & pasang
    ulang sekali di NvUtilInit/NvAPKInit + CGame::Initialise).
  - Pengganti di inti: far clip lewat `timecyc::SetFarClipFilter` (tanpa hook CalcColoursForPoint sendiri; timecyc
    selalu aktif), bayangan game dikunci 0 di awal adegan sesudah `feature/shadow` memutuskan
    (`timecyc::GameShadowsReplaced`), anisotropi lewat `frame::Init(engine::WantTextureParams())` + TEXTURE_PARAMS,
    FXAA lewat `hdr::AddAfterResolve` (salinan ke sceneTex yang sudah tidak dipakai frame itu), batas RT & anisotropi
    GPU di `pass::AddSync` (sekali per konteks), VSync & frame pacing lewat fungsi EGL opsional di `platform/gl`.
  - [Memory] tidak lagi menulis balik nilai pengaturan: anggaran = faktor skala sekali saat dimuat, nilai efektif
    dihitung saat dipakai (StreamingMemory/GeometryMemory/CacheSize tetap LIVE). `/proc` dibaca dengan
    `fs::ReadSmall` (ukuran file /proc = 0).
  - `feature/path` ([Path] Enabled; LogOverrides dibuang): 20 file pertama dari assets/ di log, ringkasan saat
    CGame::Initialise & frame 300, isi folder kalau 0 file. Ringkasan mesin ikut ringkasan berkala app (300/18000).
  - Uji: `engine` 76, `path` 19 (fungsi berkode palsu = label asm .text dengan kata ARM64 asli); semua 31 mode lulus,
    ASan+UBSan bersih, aarch64 79 file.
- **Tahap 7 SELESAI**, 2026-12-22 (profil GPU, dokumen, uji penuh) → **Iris 1.0.0**:
  - `core/gpuprof` ([Performance] GpuTimer 0..2, tanpa query GPU): segmen bernama dari pemiliknya (dunia, pantulan
    game, post game di gpuprof; tahap HDR lewat `hdr::AddStage/AddAfterResolve(fn, nama)`; cascade, kubus, AO,
    exposure dari fiturnya). GpuTimer=2: pasangan frame biasa / tanpa satu fitur, lapisan di UBO modul
    (CoreShadow csParams.y, CoreSSR ssCam.w, CoreLights jumlah / indeks kubus) dipasang sesudah swap dan dilepas
    sebelum swap; isi CPU tetap utuh. Frame sampel tidak masuk statistik frame time & resolusi dinamis.
  - Dokumen: README (pasang, pindah dari 1.47.0, Path + FLA, JPatch, log, yang dibuang) + ENGINE, TIMECYC, SHADER,
    DEFERRED, MATERIALS, SHADOW, POINTLIGHTS, AO, SSR, WET, SKY, EXPOSURE, HDR. Tabel kunci tiap dokumen diisi
    `tools/doc_keys.py` dari Iris.ini; uji meta memeriksa tiap bagian menyebut dokumennya dan tabelnya lengkap.
  - Komentar riwayat versi SA Core Patch di source & shader dibuang (alasan teknisnya tetap).
  - Uji: `gpuprof` 18, lapisan ablation di `shadow` 66, `light` 63, `gbuffer` 53, `meta` 17; semua 32 mode lulus,
    ASan+UBSan bersih, aarch64 80 file (sintaks) + objek arm64 -O2: simbol luar hanya libc/libm/libdl, AML
    `Logger`/`logger`, dan `__clear_cache` (tanpa runtime C++).
- **Iris 1.0.1**, 2026-12-22: matahari tidak pernah tampak (bug sejak SA Core Patch 1.12.9). Bukti dari log HP
  1.12.9–1.43.5: `[HDR] diagnosa matahari ... alpha min 1.000 -> tembus 0%` (alpha RT di pusat matahari selalu 1 saat
  sunclip; game memakai glBlendFunc tanpa Separate, jadi sprite aditif ikut menambah alpha). Silau tetap ada karena
  dihitung di resolve dari WorldState. Perbaikan: tanda tembus pindah ke alpha target 1 G-buffer (transmisi lapisan
  yang ditulis Iris, game tidak bisa menimpanya): pass langit menulis 1 di kotak matahari, blending game
  mengalikannya dengan faktor tujuan (aditif tetap tembus, awan tipis meredupkan, tanpa blending menutup). Tanpa
  G-buffer: piksel langit tembus penuh. Alpha RT tidak dipakai lagi. Diagnosa `[langit] diagnosa matahari` (4 kali)
  mencatat alpha RT & transmisi di pusat matahari. Uji baru di `gbuffer`: urutan game lengkap (langit -> pass langit
  -> lapisan game -> post), piringan tampak di layar; sprite aditif beralpha 1 (alpha RT 1 seperti di HP) tetap
  tampak (logika lama: hilang, 0.001); awan alpha 0.3 tampak; lapisan 0.95 & benda tanpa blending menutupi.
- **Iris 1.0.2**, 2026-12-22: log HP 1.0.1: `[gbuffer] slot GOT glColorMask di libGTASA tidak ditemukan -> deferred
  tidak dipakai`, `[AO] 0 peta`, `[SSR] 299 tanpa kedalaman frame`, `[langit] optik matahari 0 frame, sunclip 0`.
  libGTASA 2.10 tidak mengimpor glColorMask sama sekali (tidak ada di 09_disasm.txt), padahal ketujuh slot hook
  dianggap wajib (juga di SA Core Patch 1.45-1.47: deferred tidak pernah aktif di HP). Karena kedalaman frame milik
  core/gbuffer, gagal hook mematikan juga AO, SSR, sinar matahari, dan sunclip (piringan dibatasi 0.001 di RT tanpa
  sisa energi -> matahari tidak tampak). Perbaikan: slot wajib hanya glEnable/glDisable/glBlendFunc/glBindFramebuffer
  (yang tidak diimpor = tidak pernah dipanggil game, dicatat di log); kedalaman frame didaftarkan sebelum hook dan
  tetap jalan walau hook gagal. Uji: `gbuffer` (slot wajib hilang -> tidak ada yang diubah; glColorMask tidak ada -> 6
  hook terpasang), `meta` (impor GL yang dipasang Iris ada sebagai "GOT -> nama" di disassembly libGTASA user; yang
  wajib harus ada; uji mutasi: wajib 7 -> gagal di glColorMask).
- **Iris 1.0.3**, 2026-12-22: lampu belakang & rem terlalu terang di jalan (permintaan user: seperti lampu lalu lintas,
  bukan sorot; sedikit sorot saat mengerem). Intensitasnya wajar (ECE R7), tapi profilnya kerucut 10/60 derajat:
  ~51 lux di jalan tepat di belakang mobil. Profil baru `SPOT_SIGNAL` (3): berkas mendatar sigma 11 x 6 derajat +
  pendar 1.25% -> rem 1.35 lux, lampu posisi 0.09 lux per lampu. Lampu mundur tetap kerucut. Uji: `lightmath` (bentuk,
  medan minimum, lux di jalan), `light` (physSpotProfile GLSL asli = C++ untuk 4 profil). Belum dinilai di HP.
- **Iris 1.1.0**, 2026-12-22: roadmap #25 (kubah langit fisika) & #26 (udara jauh menurut arah).
  - `math/atmo` (murni, CPU, dicicil): transmisi 2D, Psi hamburan multi, tabel langit matahari & bulan, panggang peta
    192x48 (diamond pseudo-azimut x elevasi, baris 0 tepat horizon & baris terakhir tepat zenit: tanpa jepitan di atas
    kepala) + suku iradiansi dinding (tetap, cos, cos^2; tepat di 0/90/180
    derajat) + rata-rata untuk timecyc. Dipilih CPU, bukan pass GPU: satu sumber untuk thread game (WorldState,
    timecyc) & render, tanpa risiko driver, tanpa menunggu GPU. Satu peta ~80 satuan, ~2 ms di host.
  - `core/skydome`: 2 satuan per frame, campuran peta tiap 4 frame, half float lewat satu kotak surat atomik, tekstur di
    unit 12 + blok CoreSky binding 15 ada sebelum draw pertama. Warna cahaya langit WorldState dari peta.
  - `physics.glsl`: physSkyMap / physBackdrop / physAmbient(N) / physEnvRadiance(R, rough) / physAtmosphere (udara tebal
    -> langit di arah itu) / irisEdgeFade (rel). Hamburan udara dihitung highp + batas 3e4: mediump 16 bit menjadi inf
    lalu hitam kalau exposure masih malam saat matahari siang (terlihat di Mesa, sama dengan Mali).
  - `sky_dome.fragment` digambar di awal RenderScene (dulu awal CClouds::Render): CPlaneTrails digambar tepat sebelum
    awan dan akan tertimpa. Hook CClouds::Render dihapus (tidak ada pemakai lagi); cermin dilewati lewat
    CMirrors::TypeOfMirror seperti syarat game. Bobot penuh = tanpa blending, jadi GPU tile bisa membuang piksel yang
    nanti tertutup dunia.
  - Silau, starburst & aureol matahari di resolve masih memakai alpha RT (sisa bug 1.0.1: di HP selalu 1, jadi silau 0
    dan aureol berlubang di dekat matahari). Sekarang transmisi lapisan G-buffer, sama dengan sunclip.
  - Dihapus: SunHalo + aureol di kotak matahari, hamburan tunggal bidang datar di `math/sky`, PHYS_WATER_HORIZON
    (tebakan horizon air), dan pudar tepi ke satu warna kabut.
  - Uji: mode `atmo` baru (normalisasi, dinding vs integral, bentuk siang/senja/mendung, cicilan = sekaligus, senja
    berjalan 10 menit game langkah maks 0.95 %, GLSL = C++, kubah = tepi jarak pandang = udara sangat jauh, konteks baru,
    exposure ekstrem), `skyobj` (kubah per piksel, bobot, cermin), `gbuffer` (aureol dengan alpha RT 1), `physics`
    (SkyOut selain radiansi langit tetap identik 1.47.0). Belum dinilai di HP.
- **Iris 1.2.0**, 2026-12-22: awan volumetrik (acuan user: CloudWorks; CC BY-NC-SA, jadi hanya gagasannya, kode ditulis
  sendiri).
  - Kenapa peta menurut arah, bukan raymarch per piksel layar seperti CloudWorks (butuh GTX 1660): biaya tetap, tahan
    putaran kamera cepat, dan pantulan ikut. Syaratnya kamera di bawah awan: game membatasi 950 m (altimeter HUD, cek zona
    interior), dasar awan >= 1000 m. Peta 2048 x 512 RGBA16F x 3 (A & B tampil, C dibuat); semua petak satu peta memakai asal
    kamera & angin yang sama, jadi tanpa sambungan; tampil digeser analitik lewat jarak ke ketinggian acuan (Bumi bulat).
  - `math/cloud` (tabel 23 cuaca, peta tutupan berdistribusi rata, matahari di ketinggian awan), `feature/cloud` (jadwal di
    thread game, satu pass per frame di awal adegan sebelum G-buffer), shader cloud_noise / cloud_light / cloud_map, blok
    CoreClouds 16, unit 8-10. Petak digambar ke target kecil lalu glCopyTexSubImage2D (GPU tile tidak memuat ulang peta).
  - Konsistensi WorldState: PhysOut + nilai tanpa awan (sunLux0, skyLux0, moonLux0); bayangan awan = transmisi x
    1/(1-C)^1.5. `atmo` tidak lagi berisi awan: rata-ratanya analitik (`atmo::Average`). Langit di celah = langit cerah;
    sebelumnya kubah 1.1.0 di cuaca berawan sebagian ~2x terlalu terang (memakai cahaya langit + pantulan sisi awan).
  - Sprite awan game dimatikan lewat nilai timecyc (warna awan rendah & cloudAlpha = 0), tanpa tambalan kode.
  - Ditemukan saat uji: `int` di fragment shader = mediump 16 bit, hash noise menjadi pola kotak -> `precision highp int`;
    teleport > 600 m mengulang peta terus-menerus -> dibandingkan dengan peta yang sedang dibuat; uji shader 1.1.0 tidak
    menyalakan blok SKY di program dunia -> sekarang SKY & CLOUDS ikut di 800 program.
  - Uji: mode `cloud` baru (tutupan yang terlihat & cahaya langsung rata-rata = WorldState di 8 cuaca/jam, matahari tertutup
    di langit = bayangan di tanah, horizon, gerak 40 m/s tanpa loncatan, lompatan cuaca, interior, Dome=0). Belum dinilai
    di HP; biaya GPU di Mali-G57 belum diukur (perkiraan 1-2 ms per frame).
- **Iris 1.2.1**, 2026-12-22: 1.2.0 gagal di-link di Termux (`undefined symbol: __cxa_guard_acquire`): tabel arah gradien
  di `math/cloud` memakai `static` lokal berkonstruktor, yang butuh runtime C++ (build.sh: `-nostdlib++`). Tabel diisi
  biasa di `CoverageMap`. Aturan: jangan `static` lokal berkonstruktor. `aarch64.sh` (uji) sekarang compile -O2 dan menolak
  simbol runtime C++ yang tidak terdefinisi; sebelumnya hanya cek sintaks.
- **Iris 1.3.0**, 2026-12-22: awan bisa ditembus (permintaan user: awan di ketinggian dunia).
  - Langit-langit terbang game 800 m (`CVehicle::HeightAboveCeiling`; heli & pesawat, +50 m daya angkat 0), jadi tabel cuaca
    turun ke dasar 420-620 m. Periode noise, tebal, ekstingsi & angin dikali SCALE 0.4167: sudut & kedalaman optiknya sama,
    dari tanah tampak seperti 1.2.x. Jarak udara awan jauh dibagi SCALE supaya larut di horizon seperti sebelumnya.
  - `cloud.glsl` IRIS_CLOUD_MARCH: satu raymarch untuk peta & per piksel (cloudSpan untuk kamera di bawah / dalam / atas,
    langkah besar di ruang kosong lalu mundur & langkah halus di dalam awan). Ekstingsi di dekat kamera memakai nilai asli
    (tidak diskalakan), jadi kendaraan sendiri tetap terlihat.
  - `cloud_near*`: 1/4 x 1/4 layar, 4 offset bergantian, riwayat setengah resolusi diproyeksi ulang lewat jarak awan; tahap
    HDR sesudah optik matahari, sebelum SSR & bloom. Bobot clMix.z dari ketinggian kamera; kubah melepas awannya sebesar itu.
    Alpha adegan = transmisi awan -> silau matahari di resolve (ResolveInputs::sceneAlpha).
  - Lapisan tembus pandang tanpa kedalaman di depan langit (asap, rotor): awan hanya di baliknya (alpha target 1 G-buffer).
    Atom moving_rotor / moving_prop / toprotor / rearrotor digambar tanpa menulis kedalaman (hook AtomicDefaultRenderCallBack
    yang sudah ada), kalau tidak piringannya menjadi lubang di awan. Efek yang tersisa: di depan awan pada latar tanah,
    piringan rotor ikut tertutup.
  - Stratus tertutup (hujan, kabut) diisi supaya tidak ada rongga ratusan meter di dalamnya.
  - Uji `cloud`: peta vs per piksel dari titik yang sama (korelasi blok 0.998, terang x1.00), pesawat di depan awan utuh,
    menutup tanah dari atas, langit terbuka di atas, transmisi di dalam awan, bintik jitter, lapisan rotor, naik 350 -> 926 m
    tanpa loncatan, matahari penuh di atas; `hdr` silau menurut alpha adegan; `gbuffer` kedalaman rotor. Belum dinilai di HP;
    biaya GPU per piksel belum diukur.
- **Iris 1.3.1**, 2026-12-23: roadmap #27, bayangan awan bergerak di tanah. Sudah ada sejak 1.2.0, tapi dibaca dari lapisan
  terbawah volume cahaya: 40 m per titik (100 m sebelum skala 1.3.0), kedalaman optiknya diinterpolasi lalu exp -> tepinya
  persegi di jalan. Sekarang peta sendiri `cloud_shadow.fragment` 1024^2 RG16F (r transmisi, g tinggi relatif tempat cahaya
  mulai hilang) dengan kerapatan yang sama dengan awan yang terlihat (cloudDetail / cloudEdge dipakai bersama raymarch).
  - Koordinat = titik garis cahaya di ketinggian acuan (30% tebal), kerangka awan: angin & arah cahaya tidak butuh hitung
    ulang, teleport juga tidak. Satu petak 128^2 per frame: bergantian 4 petak di sekitar kamera (8 frame sekali) dan sisanya; semua
    petak berurutan membuat tepi berdenyut ~6% tiap detik (loncatan = perubahan selama satu putaran, tidak tergantung riwayat).
  - physCloudShadow: B-spline 4 sampel saat diperbesar, mip menurut tapak piksel untuk tanah jauh; menggantikan volume 3D di
    unit 10, jadi semua shader dunia tidak lagi membaca tekstur 3D. Volume cahaya tinggal untuk awannya sendiri.
  - Uji `cloud`: gambar 5 detik kemudian = gambar awal digeser angin (korelasi 0.9997), beda piksel antar frame maks 1.5-2.3% di sekitar kamera (semula 6.6%),
    makin terang saat naik menembus lapisan. Uji shader sekarang juga menyusun cloud_near* (terlewat di 1.3.0; sudah lulus
    lewat mode cloud). Belum dinilai di HP.
- **Iris 1.4.0**, 2026-12-23: roadmap #31, kedalaman & refraksi air.
  - Air game digambar tanpa menulis kedalaman dan sebelum mobil, jadi kedalaman frame = dasar + semua yang terendam. Warna air
    dihitung di tahap HDR pertama (sesudah cahaya deferred), bukan di shader air: butuh dasar yang sudah diterangi.
  - `math/water` memotong bidang `CWaterLevel` jadi potongan berombak (kisi 2 m = kisi game, 96 m) dan datar; `water_surface` menulis
    tinggi, kemiringan & jenis ke buffer setengah resolusi. Ombaknya rumus game di titik genap yang sama (selisih < 3 cm).
  - Pembiasan: tebakan kedalaman berulang memberi artefak sisir di dinding kolam -> sinar terbias ditelusuri di kedalaman layar
    (12 langkah + bagi dua). Kedalaman diinterpolasi textureGather (linear di layar untuk bidang datar), geseran tepat sampai
    setengah ruang ke tepi layar / penghalang lalu melengkung.
  - Lapisan sebelum / sesudah air dipisah lewat alpha target 0 (`gbuffer::MarkLayers`), tanpa menyalin kedalaman di tengah adegan
    (di GPU ubin itu memaksa 5 target disimpan & dimuat ulang).
  - Kaca kendaraan (alpha RpMaterial < 255 di atom kendaraan) digambar tanpa tulis kedalaman, seperti rotor. Mobil yang memudar
    tidak ikut: alphanya uniform (`emu_EnableAlphaModulate`). Perahu aman karena `CBoat::Render` menutup lambungnya.
  - Bendera air mati sebelum `RenderBoatWakes`, jadi jejak kapal lewat shader efek & tetap tampil di atas air.
  - Bidang air di dekat kamera dikirim ke CoreZones sebagai daerah tertutup di bawah permukaannya: tidak ada genangan di dasar.
    (Bukan z < 0: tambang Hunter Quarry di bawah 0 tapi kering.)
  - Ketemu lewat uji angka: dasar terkena kompensasi EV dua kali (1,5 x terlalu terang) dan kabut udara dua kali.
  - Uji `water` (baru, 40): serapan e^(-K D m) enam kedalaman, garis dasar menurut Snell, permukaan = rumus ombak game, lapisan
    sebelum & sesudah air, tanpa dasar, horizon, malam, interior / menyelam; `gbuffer` tanda lapisan & rangkaian event lengkap; `material` kaca kendaraan.
    Belum dinilai di HP; biaya GPU belum diukur.
- **Iris 1.5.0**, 2026-12-23: roadmap #32, kaustik.
  - `feature/water/caustic` (submodul air, folder sendiri seperti `feature/engine`): kemiringan 96^2 (`water_ripple`) -> jaring terbias
    4 kedalaman lewat instancing, satu per kanal (`water_caustic`) -> peta 256^2 RGBA16F + mip. Terang = luas asal / luas jatuh dari
    dFdx/dFdy, dijumlahkan. Segitiga di lipatan lebih tipis dari texel -> 4 sampel (korelasi garis fokus 0.945 -> 0.981).
  - Satu peta untuk semua air: pola hanya tergantung kedalaman x kemiringan rata-rata, jadi kanal dipilih dari hasil kali itu.
  - Pengaburan = tingkat mip dari riak kapiler (20% ragam yang tidak terurai), piringan matahari & tapak piksel; hamburan ke depan
    menurunkan kontras e^(-b jalan).
  - `water_compose`: cahaya di dasar dipisah langsung / langit menurut normal dasar (dari kedalaman 2 x 2) & bayangan di titik
    dasar, jadi pola tidak muncul di tempat teduh. Peta di unit 11: `water_compose` memakai 16 sampler, batas minimum GLES.
  - Pengulangan 4 m disamarkan dua potongan petak yang bergantian tempat.
  - Uji `water`: rata-rata peta = 1, peta = 0,4 juta foton yang dibiaskan CPU per kedalaman, kontras naik menuju fokus, bentuk berubah
    dalam 0,5 detik (bukan peta yang digeser), terang rata-rata dasar tetap, hujan & garis air tanpa pola. Belum dinilai di HP.
- **Iris 1.6.0**, 2026-12-23: roadmap #33, busa pantai.
  - `game/ground` + `math/shore` + `feature/water/surf`: dasar laut dari tabrakan game -> eikonal |grad T| = 1 / sqrt(g d) dengan sapuan
    cepat (kelambatan rata-rata dua sel: pantai landai < 9% dari rumus eksak), arah & keterbukaan (bentang laut di depan pantai).
    21 langkah kecil, satu per frame, supaya tidak ada sentakan; kamera diam = hanya 6 tanya ulang per frame.
  - Sel tanpa dasar 1 m di atas air ditanya lagi dari atas: tanah tinggi (tersambung ke daratan) atau jembatan (diabaikan).
  - `water_shore.glsl`: fase = waktu + T / periode. Tinggi tiap ombak dari nomornya, hukum Green, pecah di 0,78 d, renda = ambang di
    tekstur sel yang diratakan (`LaceMap`: ambang 1 - c = luas c). Sapuan di pasir digambar di piksel daratan, di belakangnya masih
    ada bidang air game.
  - Tekstur riak, renda & peta pantai jadi satu larik 2D: `water_compose` tetap 16 sampler.
  - Kolam = kedalaman terbatas DAN tanpa ombak di `water.dat`; laut dangkal bertanda terbatas tetap laut.
  - Uji `water`: waktu tempuh vs rumus, pantai miring, sungai, jembatan, jendela bergeser, luas renda, jumlah tanya per frame, tepi
    depan busa maju ~0,8 akar(g d), halus antar frame, kolam & laut dalam tidak berubah. Belum dinilai di HP; kekuatan ombak di
    `water.dat` pantai asli belum diketahui (hanya mempengaruhi muka air, bukan busa).
- **Iris 1.7.0**, 2026-12-23: roadmap #34, riak hujan di permukaan air.
  - `physRipples` (genangan) menghitung 9 sel hash per piksel: terlalu mahal untuk laut selebar layar. `feature/water/rain` menggambar tiap
    tetes sekali (persegi ber-instance, blending tambah) ke petak 2 m 256^2: xy kemiringan, z kuadratnya, w percikan. Mip-nya
    memberi ragam yang tidak terurai -> kekasaran, sama seperti riak angin.
  - Paket gelombang kapiler-gravitasi (grup 0,18 m/s, fase 0,26 m/s). Amplitudo dihitung dari integral energinya supaya rata-rata
    kuadrat kemiringan = 0,03 x hujan. Dua petak berbeda ukuran & arah dijumlahkan.
  - Peta kaustik & hujan jadi satu larik 2D (unit 11), mip dibuat sekali. Pembiasan dasar oleh cincin memudar di jarak piksel
    0,6-2 cm: lebih jauh hanya jadi bintik.
  - Riak hujan tidak lagi memperbesar riak angin (dulu ragamnya ditambahkan ke sana); riak angin diredam sampai 35%.
  - Uji `water`: energi petak, sebanding hujan, tepi petak, kecepatan cincin satu tetes, dekat / tanpa hujan / Rain 0. Uji kaustik lama
    dibandingkan di waktu yang sama (kilau matahari ikut terukur). Belum dinilai di HP.
- **Iris 1.8.0**, 2026-12-23: roadmap #35, bawah air fisika. Bagian E (air, 31-35) selesai.
  - `water_common.glsl` (masukan & alat bersama), `water_dive.glsl` (medium & integral hamburan), `water_under` (penuh), `water_shafts` (1/4
    resolusi, 64 langkah). Hamburan balik 2 K B / pi supaya tubuh air dari atas = dari dalam; ke depan Henyey-Greenstein g 0,5
    (matahari) & 0,35 (langit). Jumlah hamburannya jatuh di ~0,14 / 0,4 / 0,02 per m = `WATER_B_*` yang sudah dipakai kaustik.
  - Integral menurut kedalaman punya bentuk tertutup; berkas hanya faktor rata-rata berbobot (pola x bayangan), jadi energinya tetap.
    Percobaan awal 14 langkah di resolusi penuh dengan petak diperbesar 4x: berkas nyaris hilang (terata-ratakan). Acuan 200 langkah di
    skala asli menunjukkan garisnya memang ada, maka dipindah ke 1/4 resolusi dengan langkah rapat. Di air dalam petaknya 3x lebih besar,
    geserannya dikurangi 42% (gelombang panjang hanya akar(3) lebih cepat).
  - Lensa: `LevelAt` = segitiga kisi yang digambar; bidang dekat kamera dibandingkan dengan bidang air itu (0 / 1 / 2). Dalam keadaan 2
    dua program dijalankan & saling membuang piksel.
  - Game menganggap kamera "di bawah air" sejak 60 cm di atas permukaan dan menggambar air paling akhir: rentang itu sekarang ikut
    disusun, dan bobot timecyc asli tidak lagi memakai `UnderWaterness`.
  - `hdr::ResolveInputs::underwater`, `timecyc::SetUnderwaterReplaced`, `world::SetLightReach`; `Rain` ditahan di core/world.
  - `physShadowTap` dipakai bersama godrays & berkas air. 16 sampler aktif (unit 17 untuk berkas, unit 7 tidak dipakai).
  - Uji `water`: muka air = segitiga ombak, serapan 2 arah, hamburan vs integral 40.000 langkah di 4 arah (< 4%), tepi jendela Snell
    48,6 +- 1,2 derajat, radiansi n^2, cermin, garis air, sambungan masuk air, lapisan, berkas (energi, kontras, gerak, mendung), NaN di 64
    gambar, keputusan terowongan, exposure. Belum dinilai di HP (tampilan & biaya GPU).
- **Iris 1.9.0**, 2026-12-26: hanya shader. Dibuang: `feature/engine` ([Graphics] [Memory] [Streaming] [Simulation]
  [Performance]), `feature/path`, dan `game/{nvfile,fps,streaming,population,memory,renderlist,settings}`. Penggantinya
  yang memang shader: `feature/aa` (FXAA), `feature/gpulog` ([Debug]). Baru: `game/rtshadow`, `platform/dirs` (folder data
  dari AML, nama paket bebas). Perubahan mod lain di teks shader dibaca dari libGTASA, bukan dari JPatch.ini.
  Bagian dokumen ini di atas yang menyebut modul itu adalah catatan sejarah.
- **Iris 1.9.1**, 2026-12-26: sinar SSR permukaan padat pindah dari shader benda ke `hdr_deferred` (sekali per piksel; `physSSRTrace`,
    blok CoreSSR & peta dipasang `ssr::Input`). Jumlah langkah, jarak, resolusi & kekasaran maks tidak berubah. AO & kedalaman pass
    ini di unit 16 & 18 karena unit 6 & 7 milik SSR. Uji host (adegan 3 frame: siang kering, siang basah, aspal licin, malam basah):
    piksel tanpa SSR identik bit demi bit; siang rata-rata selisih < 0,05/255, > 1/255 di ~0,13% piksel (siluet benda lengkung);
    malam basah rata-rata 0,08/255, > 1/255 di ~1% piksel. Belum dinilai di HP.
- **Iris 1.9.2**, 2026-12-26: `hdr_deferred` melewati bayangan awan, cascade & contact shadow di piksel tanpa cahaya matahari dan
    bulan (batas tepat nol), dan contact shadow di piksel yang sudah gelap total. Uji host (siang, malam bulan, senja dengan matahari
    & bulan, siang tanpa contact, malam tanpa bulan; dengan daun, peta bayangan & awan): 0 piksel berbeda bit dari 1.9.1. Kesalahan
    sengaja (bulan tak dicek, batas bukan nol, contact dibuang) terdeteksi uji ini. Belum dinilai di HP.
- **Iris 1.9.3**, 2026-12-26: G-buffer 288 -> 256 bit per piksel. Target 2 R11G11B10F (cadangan RGBA16F kalau ditolak); oklusi data
    game pindah ke target 4 bersama kekasaran, F0 & penanda (`physSurfPack`). Rencana awal (normal 10 bit di target 4) dibatalkan:
    uji host selisih sampai ~110/255 di pantulan & kilau. Hasil akhir vs 1.9.2 (6 adegan, AO & SSR menyala): rata-rata 0,06-0,12/255;
    siang & senja maks 6/255, > 2/255 di < 0,1% piksel; malam basah maks 8/255, > 2/255 di 0,5% piksel (sekitar kilau terang).
    Belum dinilai di HP.
- **Iris 1.9.4**, 2026-12-26: `pass::Discard` (glInvalidateFramebuffer) sebelum pass yang menimpa seluruh target, dan kedalaman
    permukaan air sesudah dipakai. Paling banyak ~54 MB pemuatan ulang per frame di 1612x720 (siang, tanpa kompresi AFBC, kalau
    driver memang memuat semuanya). Uji host: pass asli (kedalaman, AO, deferred, SSR & probe, bloom, starburst, resolve, FXAA) 8
    frame x 5 adegan x viewport penuh & sebagian; isi yang dibuang diganti sampah (`IRIS_DISCARD_TEST`) -> 0 piksel beda bit.
    19 shader pass dengan masukan acak menulis setiap piksel. Kode CPU tahap air & awan hanya diperiksa lewat bacaan. Belum
    dinilai di HP.
- **Iris 1.9.5**, 2026-12-26: `data/materials.dat` diisi dari tekstur OBB (4.541 nama persis + 288 nama netral + 86 pola; sebelumnya
    54 pola). Luas peta yang punya jenis 58,7 % -> 94,6 %; 5,9 % luas yang dulu salah jenis dibetulkan (fasad jadi kaca, besi bercat &
    karat jadi logam, toko `*_lawn` jadi rumput). `math/material`: indeks hash untuk nama persis. Uji host: 15.652 nama game sesuai
    rencana, 200.000 nama acak sama dengan pencarian berurutan (ASan/UBSan bersih). Shader tidak berubah. Belum dinilai di HP.
- **Iris 1.9.6**, 2026-12-26: relief, celah & kekasaran per piksel dari gambar tekstur (`physTexRelief*`, [Materials] TextureRelief &
    TextureRoughness), UV bangunan & objek highp. `materials.dat`: cat 0.5 -> 0.42, logam 0.5/0.45 -> 0.42/0.4, keramik 0.45 -> 0.35,
    fasad kantor 0.35 -> 0.3 (batas SSR 0.45, dulu tidak pernah memantulkan sekitar). Uji host dengan tekstur OBB asli: dimatikan =
    0 piksel beda dari 1.9.5 (4 adegan); kedip saat kamera bergerak setara 1.9.5; semua kombinasi shader terkompilasi. Belum
    dinilai di HP.
