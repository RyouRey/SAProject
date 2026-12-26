# IrisDX 1.0.0 — `libIrisDX.so`

Mod AML untuk GTA SA Android 2.10 64-bit: **Iris versi SA_DOX**. Rupa dan cara kerjanya mengikuti gagasan SA_DOX 2.0
(kontras kuat, matahari & bayangan dihitung langsung, 3 data per piksel, satu pass layar besar), dibangun di atas fondasi
Iris. Kode, palet warna, dan semua teksturnya buatan sendiri; tidak ada berkas SA_DOX di dalamnya.

**Hanya shader.** FPS, memori, streaming, populasi, dan jarak pandang tidak disentuh.

![contoh](contoh.jpg)

## Pasang
1. **Keluarkan `libIris.so`** dan SA_DOX dari folder mods. Semuanya mengganti shader game, jadi hanya satu yang boleh aktif.
   Kalau `libIris.so` masih ada, IrisDX diam saja dan menulis alasannya di log.
2. Taruh `libIrisDX.so` di folder mods AML.
3. Buka game. `configs/IrisDX.ini` dibuat otomatis.

`timecyc.dat` dan `colorcycle.dat` khusus tidak diperlukan. Yang sudah terpasang tidak berpengaruh di luar ruangan.

```
Android/data/<nama paket game>/
  mods/libIrisDX.so
  configs/IrisDX.ini                 pengaturan
  files/IrisDX.log                   log (ditimpa tiap game dibuka)
  files/IrisDX_shader/cache/         biner shader (boleh dihapus, dibuat ulang)
  files/IrisDX_shader/materials.dat  opsional, menggantikan daftar bahan bawaan
```

## Isinya
- **Langit**: warna menurut jam & 23 cuaca game, awan bervolume yang bergerak, matahari, bulan, bintang, kilat
- **Bayangan** matahari & bulan untuk bangunan, pohon, orang, dan kendaraan (tiga tingkat: 12, 34, 94 m)
- **Lampu** yang benar-benar menerangi: lampu jalan, rumah, lampu depan / rem / mundur, lampu lalu lintas, api, ledakan, sorot heli.
  Terangnya dihitung dari tinggi tiangnya
- **Hujan**: jalan basah, genangan dengan riak, pantulan layar, butir air di mobil, garis hujan, tetes di lensa
- **Air**: kedalaman, dasar terlihat, kaustik, pantulan, busa pantai, menyelam
- **Permukaan**: retakan & kerikil jalan timbul (dibaca dari gambar teksturnya), daun bergoyang, kaca & logam memantulkan langit
- **Akhir**: celah gelap (SSAO), berkas matahari, pendar, FXAA; kabur jauh & kabur gerak ada tapi bawaannya mati

Interior, penglihatan malam, dan cermin memakai shader asli game.

## Bedanya
| | SA_DOX 2.0 | IrisDX |
|---|---|---|
| Resolusi dunia | 75% | 100% (bisa 75%) |
| Data per piksel | 3 | 3 (96 bit) |
| Warna dunia | 8 bit | float: bagian terang melandai halus, tidak langsung putih |
| Awan | sampai 80 langkah tiap piksel langit | peta awan 40 langkah, satu lajur per frame |
| Pantulan layar | sampai 32 langkah | 20 langkah, dicari di kedalaman setengah ukuran |
| SSAO | 13 sampel | 10 sampel, dirata-ratakan 2x2 |
| Lampu | semua lampu dihitung di tiap piksel | hanya lampu yang menyentuh petak layarnya (12 x 8 petak), paling banyak 24 |

Dibanding **Iris 1.9.6**: 3 data per piksel, bukan 5 (96 bit, bukan 256 bit); tanpa PBR, tanpa bayangan lampu, tanpa adaptasi mata.
Lebih sederhana, lebih kontras, dan pass layarnya jauh lebih sedikit.

3 data per piksel IrisDX: **warna** yang sudah kena matahari (R11G11B10F), **arah permukaan** (RGB10_A2; untuk air: tinggi
muka air), **jenis permukaan + pantulan + matahari yang sampai + keterbukaan ke hujan** (RGBA8).

## Kalau berat
Ubah di `configs/IrisDX.ini`, mulai dari yang paling terasa:
1. `[Render] Scale=0.75` — sama seperti SA_DOX, HUD tetap tajam
2. `[Shadows] Resolution=1024`, lalu `Cascades=2`
3. `[Scene] Reflections=0` (hanya terasa saat hujan & di dekat air)
4. `[Scene] AO=0`
5. `[Lights] MaxLights=12` (hanya terasa malam)

`[Debug] GpuTimer=1` menulis waktu GPU tiap bagian ke log.

## Pengaturan
### [Core]
<!-- kunci Core -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Enabled` | 1 | 0/1 | 1 = aktif. 0 = libIrisDX.so dimuat tapi tidak memasang apa pun (game asli) |
| `LogToFile` | 1 | 0/1 | tulis log ke files/IrisDX.log (ditimpa tiap game dibuka). Kirim file ini kalau ada bug |
<!-- /kunci -->

### [Render]
<!-- kunci Render -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Scale` | 1 | 0.5..1 | 1.0 = resolusi penuh. 0.75 = seperti SA_DOX (dunia digambar 75%, jauh lebih ringan, sedikit lebih lembut). HUD tetap tajam |
<!-- /kunci -->

### [Look]
<!-- kunci Look -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Contrast` | 1.55 | 1..2.5 | kontras akhir. 1.55 = khas SA_DOX, 1.0 = datar seperti game asli |
| `Brightness` | 1.9 | 0.5..5 | terang gambar jadi (bagian terang tidak terbakar putih) |
| `Saturation` | 1.05 | 0..2 | 0 = hitam putih, 1 = apa adanya |
| `Sun` | 1 | 0..3 | terang cahaya matahari |
| `Ambient` | 1 | 0.2..3 | terang bagian yang teduh |
| `Night` | 1 | 0.2..3 | cahaya bulan & sekitar saat malam |
| `Sky` | 1 | 0.3..1.5 | terang langit |
| `Clouds` | 1 | 0..2 | banyaknya awan. 0 = tanpa awan (lebih ringan) |
| `Fog` | 1 | 0..4 | tebalnya kabut udara |
| `SunRays` | 1 | 0..2 | sinar yang menembus pohon & gedung saat melihat ke matahari. 0 = mati |
| `Water` | 1 | 0.2..3 | terang warna air laut |
| `TimecycDat` | 0 | 0/1 | 0 = palet warna IrisDX sendiri. 1 = warna jam & cuaca dibaca dari timecyc.dat yang terpasang di game, dengan cara baca SA_DOX. Hanya cocok kalau timecyc.dat-nya memang dibuat untuk SA_DOX (timecyc asli game jadi gelap) |
<!-- /kunci -->

### [Scene]
<!-- kunci Scene -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Reflections` | 1 | 0/1 | mobil, jalan basah, genangan & air memantulkan benda di layar. 0 = hanya langit (lebih ringan) |
| `ReflectionSteps` | 20 | 6..48 | langkah pencarian pantulan per piksel (SA_DOX: 32) |
| `AO` | 1 | 0..2 | sudut & celah menggelap (SSAO). 0 = mati (lebih ringan) |
| `AOSteps` | 10 | 4..24 | sampel per piksel (SA_DOX: 13) |
| `CloudSteps` | 40 | 12..96 | langkah per piksel peta awan (SA_DOX: 80) |
| `Relief` | 1 | 0..3 | kerikil & retakan jalan jadi timbul, dibaca dari gambar teksturnya sendiri. 0 = rata |
| `Specular` | 1 | 0..3 | kilau matahari di jalan, mobil, dan air |
| `Puddles` | 1 | 0..1.8 | luas genangan saat hujan |
| `Foam` | 1 | 0..2 | busa di tepi pantai & sekitar benda di air |
| `TreeSway` | 1 | 0..3 | goyangan daun & palem menurut angin game. 0 = diam |
| `CarDrops` | 1 | 0/1 | butir air di badan & kaca mobil saat hujan |
<!-- /kunci -->

### [Shadows]
<!-- kunci Shadows -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Enabled` | 1 | 0/1 | bayangan matahari & bulan untuk bangunan, pohon, orang, kendaraan. 0 = tanpa bayangan (bayangan asli game kembali) |
| `Resolution` | 2048 | 512..4096 | ketajaman bayangan (1024 lebih ringan, 4096 lebih tajam) |
| `Near` | 12 | 5..60 | setengah sisi daerah bayangan paling tajam di sekitar kamera (m) |
| `Ratio` | 2.8 | 1.5..8 | dua daerah berikutnya = sebelumnya x nilai ini (12 -> 34 -> 94 m). SA_DOX: 10, 25, 60 m |
| `Cascades` | 3 | 1..3 | 1 = dekat saja (paling ringan), 3 = sampai jauh |
| `Stagger` | 1 | 0/1 | 1 = daerah jauh digambar bergiliran (tengah tiap 2 frame, jauh tiap 4), jauh lebih ringan |
| `Moon` | 1 | 0/1 | bayangan bulan di malam hari. 0 = malam lebih ringan |
| `Offscreen` | 1 | 0/1 | bangunan & objek di samping / belakang kamera ikut memberi bayangan |
| `MaxCasters` | 600 | 100..2000 | batas entitas yang digambar ulang per cascade (turunkan kalau FPS turun) |
| `Soft` | 1 | 0/1 | tepi bayangan dekat dihaluskan (4 sampel, 0 = 1 sampel seperti SA_DOX) |
| `Strength` | 1 | 0..1.5 | 0 = tak terlihat, 1 = penuh |
<!-- /kunci -->

### [Lights]
<!-- kunci Lights -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Enabled` | 1 | 0/1 | lampu jalan, rumah, api, ledakan, dan kendaraan menerangi dunia. 0 = lampu hanya titik cahaya seperti game asli |
| `MaxLights` | 24 | 4..32 | yang paling terang di sekitar kamera didahulukan |
| `MaxDistance` | 90 | 30..150 | lampu lebih jauh dari ini tidak menerangi |
| `Strength` | 1 | 0..4 | pengali semua lampu |
| `Headlights` | 1 | 0/1 | menyorot jalan & dinding, menggantikan gambar cahaya di aspal |
| `HeadlightCd` | 11000 | 1000..60000 | candela per lampu |
| `RearLights` | 1 | 0/1 | pendar merah di belakang kendaraan |
| `ReverseLights` | 1 | 0/1 | lampu putih saat mobil mundur (tidak ada di game asli) |
| `TrafficLights` | 1 | 0/1 | warna lampu merah / kuning / hijau jatuh ke jalan |
| `Searchlights` | 1 | 0/1 | sorot helikopter polisi dan lampu sorot misi |
| `Photocell` | 1 | 0/1 | lampu jalan & jendela menyala saat langit mulai gelap, bukan tepat jam 20:00 |
<!-- /kunci -->

### [Post]
<!-- kunci Post -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Bloom` | 0.13 | 0..1 | cahaya terang berpendar ke sekitarnya. 0 = mati (lebih ringan) |
| `FXAA` | 1 | 0/1 | tepi benda tidak bergerigi |
| `LensDrops` | 1 | 0/1 | tetesan air di kamera saat hujan |
| `RainStreaks` | 1 | 0/1 | garis hujan di depan kamera (di atas hujan bawaan game) |
| `Vignette` | 0.12 | 0..1 | pinggir layar sedikit lebih gelap. 0 = mati |
| `DepthOfField` | 0 | 0/1 | benda jauh sedikit kabur seperti foto |
| `MotionBlur` | 0 | 0/1 | layar kabur saat kamera bergerak cepat |
<!-- /kunci -->

### [Materials]
<!-- kunci Materials -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Enabled` | 1 | 0/1 | kaca, logam & keramik memantulkan langit, daun bergoyang & tembus cahaya. Dari files/IrisDX_shader/materials.dat (kalau tidak ada: salinan bawaan di .so) + tanda kaca & pohon di data game |
<!-- /kunci -->

### [Shader]
<!-- kunci Shader -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `ProgramCache` | 1 | 0/1 | simpan biner program shader (files/IrisDX_shader/cache): pemuatan berikutnya tanpa compile ulang |
| `DebugView` | 0 | 0..6 | 0 biasa, 1 arah permukaan, 2 jenis permukaan, 3 matahari & keterbukaan, 4 celah gelap, 5 cahaya lampu, 6 lingkungan pantulan |
| `DumpShaders` | 0 | 0/1 | simpan program shader final (vertex + fragment, juga teks asli game) ke files/IrisDX_shader/dump |
<!-- /kunci -->

### [Debug]
<!-- kunci Debug -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `GpuTimer` | 0 | 0..2 | 0 = mati. 1 = tiap 5 detik satu frame diukur: waktu GPU tiap efek ditulis ke log (baris [GPU]). 2 = tiap 2 detik + biaya tiap fitur shader; layar berkedip 1 frame tiap 2 detik |
| `LogInterval` | 30 | 5..3600 | hanya kalau GpuTimer menyala |
<!-- /kunci -->

## Alur satu frame
1. Peta bayangan digambar dari arah matahari / bulan (tingkat jauh bergiliran).
2. Tiga target IrisDX dipasang ke layar dunia game, langit digambar, lalu game menggambar dunianya seperti biasa. Matahari dan
   bayangan sudah masuk di sini.
3. Satu pass layar penuh (`scene.fragment`): celah gelap, lampu, basah, pantulan, air, kabut.
4. Efek game (asap, api, cahaya lampu) digambar di atasnya.
5. Pass akhir (`final.fragment`) menulis ke layar game: FXAA, pendar, berkas matahari, kontras. Layar game dikembalikan seperti
   semula, lalu game melanjutkan HUD-nya.

Perangkat yang tidak mampu (atau shader yang gagal) otomatis kembali ke shader asli game; alasannya ada di log.

## Susunan kode
| folder | isi |
|---|---|
| `shader/` | semua GLSL, ditanam ke `.so` oleh `tools/embed_shaders.py` |
| `jni/dx/` | bagian khas IrisDX: palet (`look`), jam & cuaca (`env`), langit & awan (`sky`), alur gambar (`render`), lampu (`lights`), pass akhir (`post`) |
| `jni/feature/` | bayangan, bahan tekstur, pencatat waktu GPU |
| `jni/core/` | sistem shader, penjaga state GL, urutan per frame (dari Iris) |
| `jni/game/` | hook & data game (dari Iris) |
| `jni/platform/` | GL, log, `.ini`, hook (dari Iris) |
| `data/materials.dat` | jenis bahan tiap tekstur game |

## Build (Termux)
```
pkg install clang python
bash build.sh
```

## Kredit
- **SA_DOX 2.0**: inspirasi rupa & cara kerja. Shader-nya dipelajari, kodenya ditulis ulang dari nol. Terima kasih untuk pembuatnya.
- **Android Mod Loader** (RusJJ, MIT): header di `jni/include/mod/`
- FXAA: gagasan Timothy Lottes. Normal dari tinggi: Morten Mikkelsen
