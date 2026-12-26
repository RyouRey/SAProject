# Sistem shader

Semua shader game (vertex & fragment) diganti shader fisika Iris (GLSL ES 3.20, `#version 320 es`). Shader tertanam
di `libIris.so`: tidak ada folder shader di HP dan tidak ada loader file.
- Source ada di paket, folder `shader/`. `build.sh` menjalankan `tools/embed_shaders.py`, yang mengubah `shader/`
  menjadi `jni/core/shader_embedded.cpp` (tabel nama → teks; `#include` dicari di tabel yang sama). Untuk mengubah
  shader: edit `shader/`, lalu build ulang. Tanpa Python di Termux, file tertanam dari paket dipakai apa adanya.
- Log menyebut jumlah file & hash shader tertanam, jadi bisa dicek versi mana yang terpasang.
- Nilai dari `Iris.ini` disuntikkan sebagai `#define` saat shader disusun: `[Timecyc] ExposureComp` → `PHYS_EV_COMP`,
  `Tonemap` → `PHYS_TONEMAP`, `[Shader] DebugView` → `PHYS_DEBUG_VIEW`, `SpecularAA` → `PHYS_SPECULAR_AA`. Angka
  `PHYS_*` lain ada di `shader/iris_config.glsl` (ubah = build ulang).
- Makro shader berawalan `IRIS_`, anggota blok `cw*` (CoreWorld), `cs*` (CoreShadow), dll.

## Dari flag game ke program Iris (data game)
1. Hook `RQShader::BuildSource` & `ES2Shader::Build`. Offset program di `ES2Shader` dibaca dari kode `Build`
   (`mov xS, x0 … bl glCreateProgram ; str w0, [xS, #off]`; 2.10: 0x3EC).
2. Makro & **kategori** dihitung langsung dari kondisi `BuildPixelSource`/`BuildVertexSource` game (`game/vanilla`).
   Masukannya flag shader, RQCaps, chip, Visual FX, RQMaxBones, dan 4 kunci JPatch yang mengubah shader
   (`NoShaderTextureBias`, `FixFogWall`, `FixPedSpecInShaders`, `FixEntityFadeOut`). Teks asli game dari hook hanya
   **dibandingkan**: kalau beda, log menulis `PERINGATAN` dan teks hasil susun dibuang ke `dump/` sebagai
   `.rebuilt.*`.
3. Program Iris disusun dari kategori + blok yang aktif:
   - CoreWorld 7, CoreShadow 8, CoreCaster 9, CoreFrame 10, CoreLights 11, CoreSSR 12, CoreMode 13, CoreZones 14,
     CoreSky 15 (+ peta langit di unit tekstur 12),
     CoreClouds 16 (+ peta awan di unit 8 & 9, peta bayangan awan di unit 10);
     17 hanya di pass permukaan air (potongan bidang air);
     di `water_compose` unit 11 berisi larik 2D kaustik & riak hujan (unit lampu tidak dipakai di sana),
     unit 5 larik 2D riak, renda busa, peta pantai; `water_under` menambah berkas matahari di unit 17;
   - atribut konstan 7 (material) & 8 (cahaya tabrakan).
4. **Gagal compile/link** → `error.fragment`: objek tampil magenta (vertex kategori yang sama), supaya bug
   kelihatan. Kalau itu pun gagal, atau GPU tidak mendukung GLSL ES 3.20, shader asli game dipakai. Log error ada di
   `files/Iris_shader/log/`.
5. **Pasangan campuran** (mod lain memegang salah satu sisi): sisi Iris memakai shader asli game.
6. **Post-effect game** (contrast + 4 pixel shader) diganti versi Iris.

| kategori | aturan (bit flag game) |
|---|---|
| `reflection` | render ke peta pantulan bola (`0x800000`) |
| `water` | air (`0x80000`); kosong kalau tahap air HDR aktif (`WATER.md`) |
| `ped` | skinning (`0x80`/`0x100`) |
| `building` | pipeline bangunan dunia: tanpa lampu arah game + prelight siang/malam / tekstur detail / verteks terkompresi |
| `vehicle` | lighting + env map / sphere env / spekular |
| `object` | geometri lain yang di-lighting game |
| `effect` | bertekstur + kabut tanpa lighting (partikel, bayangan, efek) |
| `generic` | bertekstur tanpa kabut (2D, langit, dll.) |
| `untextured` | sisanya |

## Cache program (`ProgramCache`)
Program yang sudah dikompilasi disimpan sebagai biner driver (`glGetProgramBinary`) di `files/Iris_shader/cache` dan
dimuat dalam milidetik di pemuatan berikutnya. Kuncinya teks shader + driver. Biner yang ditolak driver dikompilasi
ulang. Slot GOT `glCompileShader`/`glLinkProgram` game dipasang lewat `hook::Got` (aman bersama JPatch). Folder cache
boleh dihapus; isinya dibuat ulang otomatis.

## Pencahayaan fisika (ringkas)
- **Sumber**: matahari, langit (atas), pantulan tanah (bawah), bulan (WorldState, pre-exposed), lampu titik & sorot
  (`POINTLIGHTS.md`), emisif material.
- **Pantulan**: difus Lambert (albedo/π), spekular GGX + Smith + Fresnel-Schlick dengan kekekalan energi, material
  per draw (`MATERIALS.md`), pantulan lingkungan (langit → probe → SSR, `SSR.md`).
- **Bayangan**: peta cascade (`SHADOW.md`), oklusi prelight bangunan, cahaya tabrakan ped/kendaraan/objek (atribut 8,
  `WET.md`), GTAO (`AO.md`).
- **Udara**: Rayleigh + aerosol dengan kepadatan menurun menurut ketinggian; kabut tebal dari cuaca.
- **Kamera**: kompensasi EV, tone mapping, sRGB, dither. Dengan HDR, kurva dipasang sekali di resolve (`HDR.md`).
- Benda padat diterangi di pass deferred (`DEFERRED.md`).
- Interior & saat WorldState belum terisi (loading) memakai cahaya game asli di shader Iris.
- **Specular AA** (`SpecularAA`, Tokuyoshi & Kaplanyan 2019): `α'² = α² + min(2σ², 0,18)`, dengan σ² dari turunan
  layar normal. Kilau di kejauhan tidak berkedip; permukaan rata identik.

## Pengaturan `[Shader]`
<!-- kunci Shader -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `DumpShaders` | 0 | 0/1 | simpan program shader final (vertex + fragment, juga teks asli game) ke files/Iris_shader/dump |
| `DebugView` | 0 | 0..11 | tampilan debug: 0 normal, 1 arah normal, 2 oklusi prelight, 3 albedo, 4 cahaya lampu, 5 iluminansi (biru 0.1 lux .. merah 100 klx), 6 transmisi udara, 7 bayangan collision, 8 bayangan dinamis, 9 hujan, 10 GTAO, 11 diagnosa GTAO |
| `SpecularAA` | 1 | 0/1 | kekasaran dinaikkan sesuai variasi normal di layar: kilau tidak berkedip |
| `ProgramCache` | 1 | 0/1 | simpan biner program shader (files/Iris_shader/cache): pemuatan berikutnya tanpa compile ulang |
<!-- /kunci -->

`[Shader] Enabled`, `DebugTint`, `OnError`, pilihan vertex asli per kategori, `CustomUniforms`, dan `WorldUBO`
dibuang di Iris: sistem shader adalah inti, dan semua shader memakai vertex Iris.

## Tampilan debug (`DebugView`)
| nilai | isi |
|---|---|
| 1 | arah normal |
| 2 | oklusi prelight |
| 3 | albedo |
| 4 | cahaya lampu |
| 5 | iluminansi warna palsu (biru 0,1 lux … merah 100 klx) |
| 6 | transmisi udara |
| 7 | bayangan collision (putih terbuka, hitam teduh) |
| 8 | bayangan dinamis (putih terang, hitam bayangan, biru di luar peta) |
| 9 | hujan (kuning basah, biru genangan, hitam kering) |
| 10 | GTAO |
| 11 | diagnosa GTAO |

## Folder di HP
```
files/Iris_shader/log/     error compile/link per program
files/Iris_shader/dump/    DumpShaders=1: program final + teks asli game (+ .rebuilt.* kalau beda)
files/Iris_shader/cache/   biner program (boleh dihapus)
```

## Log
```
[shader] GL: OpenGL ES 3.2 v1.r32p1... | Mali-G57 MC2 | OpenGL ES GLSL ES 3.20
[shader] shader tertanam lengkap: 57 file, hash ...
[shader] makro: PHYS_DEBUG_VIEW=0 PHYS_SPECULAR_AA=1 | blok: CoreWorld 7, bayangan 8, caster 9, frame 10, lampu 11, SSR 12, ...
[shader] post effect: 5/5 diganti shader Iris
[shader] ringkasan: BuildSource ...x, ES2Shader::Build ...x | program Iris ..., gagal 0, asli 0 | ...
```
Kalau ada `PERINGATAN: teks shader game ... beda dengan yang dibangun dari data game`, kirim `Iris.log` dan isi
`files/Iris_shader/dump/`.
