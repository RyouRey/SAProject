# Iris 1.9.6 — `libIris.so`

Mod AML untuk GTA SA Android 2.10 64-bit. Isinya pencahayaan & shader berbasis fisika, HDR, bayangan, lampu titik,
hujan, dan langit. **Hanya shader**: FPS, memori, streaming, populasi, jarak pandang, menu Display, dan folder file game tidak disentuh. Iris membangun ulang SA Core Patch 1.47.0 dari nol dengan struktur berlapis
(`DESIGN.md`): fungsi lama yang sudah diganti dihapus, dan tebakan diganti data game.

## Modul
| modul | isi | dokumen |
|---|---|---|
| Dunia fisika | matahari & bulan dari waktu game, atmosfer RGB, iluminansi (lux), cuaca, kebasahan, exposure | `TIMECYC.md` |
| Timecyc buatan | langit, ambient, cahaya arah, kabut, awan, air, corona dihitung dari dunia fisika | `TIMECYC.md` |
| Shader | semua shader game diganti GLSL ES 3.20 fisika, tertanam di `.so`, program di-cache | `SHADER.md` |
| Deferred | cahaya langsung, bayangan, lampu, AO, SSR dihitung sekali per piksel dari G-buffer | `DEFERRED.md` |
| Material | flag IDE model + database tekstur `materials.dat` | `MATERIALS.md` |
| Bayangan | peta cascade matahari & bulan, PCF, contact shadow, sinar volumetrik | `SHADOW.md` |
| Lampu titik & sorot | lampu game (api, ledakan, 2dfx, lampu kendaraan, sorot) dihitung fisika, bayangan kubus | `POINTLIGHTS.md` |
| AO | GTAO dari kedalaman frame ini | `AO.md` |
| SSR | pantulan layar & probe pantulan | `SSR.md` |
| Hujan | permukaan basah, genangan, alur air, tetesan, zona teduh dari data game | `WET.md` |
| Langit | kubah langit per arah (hamburan multi), kabut jauh yang menyatu dengan langit, piringan matahari & optiknya, bulan berfase, bintang | `SKY.md` |
| Awan | awan volumetrik menurut cuaca game di ketinggian dunia (bisa ditembus pesawat), bayangannya di tanah, pantulannya | `CLOUDS.md` |
| Air | kedalaman & pembiasan: warna laut, sungai & kolam dari kedalaman sebenarnya, dasar terlihat, kaustik di dasar, ombak & busa pantai, riak hujan, menyelam (warna laut, berkas matahari, permukaan dari bawah), bidang air dari `CWaterLevel` | `WATER.md` |
| Exposure | exposure dari luminans layar, adaptasi mata | `EXPOSURE.md` |
| HDR | render target float, bloom, starburst, lensa, penglihatan malam, tone mapping | `HDR.md` |
| Profil GPU | waktu GPU tiap efek di log, bawaannya mati | `GPU.md` |

## Pindah dari SA Core Patch 1.47.0
1. **Hapus** `libSACorePatch.so` dari folder mods AML. SA Core Patch dan Iris tidak boleh terpasang bersamaan
   (keduanya memasang hook yang sama).
2. `configs/SACorePatch.ini` tidak dibaca. Pengaturan ada di `configs/Iris.ini`, yang dibuat otomatis dengan nilai
   bawaan. Atur ulang dari sana: nama bagian & kunci banyak yang sama, tapi beberapa dibuang (di bawah).
3. Hapus folder `files/SACorePatch_shader/` (log, dump, cache lama). Iris memakai `files/Iris_shader/`.
4. Log ada di `files/Iris.log`. `SACorePatch.log` tidak ditulis lagi.
5. API C SA Core Patch (`SACorePatch_GetAPI`) belum ada di Iris 1.0. CheatMenu tetap jalan; kategori Shader-nya
   hanya menulis "SA Core Patch tidak ditemukan".

## Folder di HP
```
Android/data/<nama paket game>/
  mods/libIris.so                folder mods AML
  configs/Iris.ini               dibuat otomatis
  files/Iris.log                 log semua modul (ditimpa tiap game dibuka)
  files/Iris_shader/log/         error compile/link shader
  files/Iris_shader/dump/        DumpShaders=1
  files/Iris_shader/cache/       biner program shader (boleh dihapus, dibuat ulang otomatis)
  files/...                      save, setting & cache buatan game (tidak diubah)
  files/Iris_shader/materials.dat  opsional (MATERIALS.md)
```

## Build (Termux)
```
pkg install clang python
cd ~/Iris
bash build.sh
```
- Ekstrak ke folder baru; jangan menimpa folder SA Core Patch.
- `python` hanya dipakai untuk menanam `shader/` ke `jni/core/shader_embedded.cpp`. Tanpa Python, file tertanam dari
  paket yang dipakai.
- Header AML (`jni/include/mod/`, dari [AndroidModLoader](https://github.com/AndroidModLoader/AndroidModLoader), MIT)
  sudah ikut di paket.
- Hasilnya `libIris.so` (dipasang) dan `libIris.debug.so` (simbol, tidak dipasang). Kalau game crash, kirim
  `libIris.debug.so` bersama `aml_crashlog.txt`: offset `libIris.so + 0x...` bisa dipetakan ke nama fungsi.

## Iris.ini
Ditulis ulang tiap game dibuka dari tabel pengaturan di dalam `libIris.so`:
- nilai kamu tetap;
- kunci yang tidak dikenal dibuang;
- nilai di luar batas dipotong ke batas terdekat;
- komentar & nilai bawaan selalu lengkap.

Masalah yang ditemukan tercatat di log dengan awalan `[config]`. Perubahan berlaku setelah game dibuka ulang. Tabel
kunci di tiap dokumen dibuat dari `Iris.ini` yang sama (`tools/doc_keys.py`).

<!-- kunci Core -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Enabled` | 1 | 0/1 | 1 = Iris aktif. 0 = libIris.so dimuat tapi tidak memasang apa pun (game asli) |
| `LogToFile` | 1 | 0/1 | tulis log ke files/Iris.log (ditimpa tiap game dibuka). Kirim file ini kalau ada bug |
<!-- /kunci -->

## Pindah dari Iris 1.0–1.8
Timpa `libIris.so`. `Iris.ini` lama tetap dipakai: bagian `[Graphics]`, `[Memory]`, `[Streaming]`, `[Simulation]`,
`[Performance]`, dan `[Path]` dibuang sendiri, nilai lain tetap.

| dulu di Iris | sekarang |
|---|---|
| resolusi, Visual FX, jarak pandang, bayangan, pantulan mobil | menu Display game |
| FPS, VSync, frame pacing | game atau LimitAdjustment |
| memori, streaming, jumlah ped & mobil | game atau LimitAdjustment |
| file mod di `assets/` | `files/` seperti bawaan game |
| `[Graphics] AntiAliasing` | `[AntiAliasing] FXAA` |
| `[Performance] GpuTimer` | `[Debug] GpuTimer` |
| `Anisotropy`, `FrontToBack`, `DynamicResolution` | dibuang |

Nama paket launcher bebas: folder data ditanyakan ke AML.

## Bersama LimitAdjustment & ModernUI
- Tidak ada pengaturan yang ditulis dua mod. Iris tidak menulis nilai menu Display.
- Fix LimitAdjustment di shader game (bias tekstur, dinding kabut, specular ped) dibaca dari libGTASA, jadi ikut dihitung.
- Shader blur Iris mengenal blur saat ngebut (SB1).
- Bayangan real-time game tidak dihitung selama bayangan Iris aktif (`[Shadows] ReplaceGameShadows`).
- Langit, bulan, bintang, awan, dan air digambar Iris, jadi versi LimitAdjustment untuk benda itu tidak terlihat.

## Bersama JPatch
Cukup satu versi Iris:
- `NoShaderTextureBias`, `FixFogWall`, `FixPedSpecInShaders` dibaca dari keadaan libGTASA
  saat shader game disusun ulang (`SHADER.md`), jadi berlaku juga untuk mod lain yang menulis hal sama.

Log `[jpatch]` berisi kunci render JPatch yang aktif, jumlah hook Iris yang berantai dengan mod lain, dan tulisan Iris
yang ditimpa mod lain. Log `[hook]` mencatat fungsi yang sudah dibelokkan mod lain sebelum Iris (rantai Iris → mod
itu → game).

## Log
Semua modul menulis ke `files/Iris.log` dengan awalan per modul:
- inti: `[config]`, `[hook]`, `[jpatch]`, `[game]`, `[gl]`, `[frame]`, `[pass]`;
- render: `[shader]`, `[gbuffer]`, `[HDR]`, `[exposure]`, `[timecyc]`, `[world]`;
- fitur: `[bayangan]`, `[lampu]`, `[lampu titik]`, `[AO]`, `[SSR]`, `[langit]`, `[post]`, `[material]`, `[basah]`;
- ukur: `[GPU]`, `[AA]`.

Kalau ada bug, kirim `Iris.log`, screenshot, dan (kalau crash) `aml_crashlog.txt`.

## Dibuang dibanding SA Core Patch 1.47.0
| pengaturan lama | sekarang |
|---|---|
| `[Shadows] PCSS`, `PCSSMinMax` | PCF biasa |
| `[Graphics] Deferred` | deferred selalu; forward hanya untuk benda transparan |
| `[AO] SameFrame` | AO selalu dari frame yang sama |
| vertex asli game per kategori, `[Shader] Enabled`, `OnError`, `DebugTint`, `ReplacePostFX`, `CustomUniforms` | shader & vertex Iris selalu; gagal = magenta + log |
| `[Render] WorldUBO`, `RenderPasses`, `[Shader] CoreWorld` | blok UBO selalu terikat; tidak ada titik pass untuk mod lain |
| `[HDR] Enabled` | HDR selalu |
| `[Timecyc] Enabled`, `NeutralColorcycle`, `SkyGlow` | timecyc & colorcycle buatan selalu |
| `[World] ArtificialLight`, `UrbanLightLux` | cahaya buatan hanya dari lampu nyata |
| `[SkyObjects] GameSunCorona`, `FlipY` | corona matahari game tidak dipakai; orientasi dari matriks kamera |
| `[PointLights] StaticShadowCache` | peta kubus dipakai ulang selama caster tidak berubah |
| `[Compat] Scan`, `FullList` | hanya JPatch yang diperiksa |
| API C `SACorePatch.h` | belum ada di 1.0 |

Alat diagnosa yang tetap ada: `[Shader] DebugView`, `DumpShaders`, `[Debug] GpuTimer`.

## Dokumen
- `DESIGN.md` — lapisan kode, aturan, keputusan pembangunan ulang.
- `GPU.md` — `[Debug]` (profil GPU).
- `TIMECYC.md` — `[World]`, `[Timecyc]`.
- `SHADER.md` — `[Shader]`, kategori, cache, tampilan debug.
- `DEFERRED.md`, `MATERIALS.md`, `SHADOW.md`, `POINTLIGHTS.md` (`[Lights]`, `[PointLights]`), `AO.md`, `SSR.md`,
  `WET.md`, `SKY.md`, `EXPOSURE.md`, `HDR.md`.

## Referensi
- [gtasa-android-matching](https://github.com/RusJJ/gtasa-android-matching): dekompilasi libGTASA 2.10 (flag shader,
  alur `RQShader::BuildSource`, kamera, lampu, streaming).
- [GTASA_MovingMoon](https://github.com/AndroidModLoader/GTASA_MovingMoon),
  [GTA_StarrySkies](https://github.com/AndroidModLoader/GTA_StarrySkies) (MIT): titik hook bulan & bintang.
  [Yale Bright Star Catalog](https://github.com/brettonw/YaleBrightStarCatalog) (BSC5 domain publik, JSON MIT): katalog
  bintang.
- [CloudWorks](https://github.com/keroroxzz/CloudWorks) (CC BY-NC-SA 3.0): acuan gagasan awan berlapis & bayangan awan;
  kodenya tidak disalin.
- [skygfx](https://github.com/aap/skygfx), [Project2DFX_Mobile](https://github.com/AndroidModLoader/Project2DFX_Mobile),
  [GTASA_Timecyc24](https://github.com/AndroidModLoader/GTASA_Timecyc24): acuan pipeline & fungsi yang mereka hook.
