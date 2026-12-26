# IrisDX 2.0.2 — `libIrisDX.so`

Mod AML untuk GTA SA Android 2.10 64-bit. Shader yang dibuat ulang: **128 bit data per piksel, cahaya dihitung sekali per piksel di
dalam ubin GPU, dan hampir semua masukannya diambil dari data game sendiri**. Efeknya sedikit, tapi cahayanya memakai satuan fisika
(lux), jadi tetap terlihat nyata. Versi 2 bukan lagi versi SA_DOX.

**Hanya shader.** FPS, memori, streaming, populasi, dan jarak pandang tidak disentuh.

![contoh](contoh.jpg)

## Pasang
1. **Keluarkan `libIris.so`** (dan shader lain) dari folder mods. Semuanya mengganti shader game, jadi hanya satu yang boleh aktif.
   Kalau `libIris.so` masih ada, IrisDX diam saja dan menulis alasannya di log.
2. Taruh `libIrisDX.so` di folder mods AML (menimpa versi 1).
3. Buka game. `configs/IrisDX.ini` dibuat otomatis; kunci versi 1 yang tidak dipakai lagi dibuang sendiri.

```
Android/data/<nama paket game>/
  mods/libIrisDX.so
  configs/IrisDX.ini                 pengaturan
  files/IrisDX.log                   log (ditimpa tiap game dibuka)
  files/IrisDX_shader/cache/         biner shader (boleh dihapus, dibuat ulang)
  files/IrisDX_shader/materials.dat  opsional, menggantikan daftar bahan bawaan
```

Pertama kali dibuka shadernya dikompilasi dulu, jadi pemuatannya lebih lama. Sesudah itu diambil dari cache.

## Isinya
- **Matahari, bulan, langit**: terang & warna menurut jam dan 23 cuaca game. Dinding yang menghadap sisi langit terang lebih terang
- **Bayangan** matahari & bulan (tiga tingkat), ditambah gelap di sudut, celah, dan di bawah mobil, orang & benda
- **Lampu** yang benar-benar menerangi: jalan, rumah, mobil, lampu lalu lintas, api, ledakan, sorot heli
- **Bahan**: aspal, kaca, logam, kayu, rumput, cat mobil ... beda kilau dan pantulannya (4.915 aturan tekstur sudah terisi)
- **Hujan**: permukaan menggelap menurut daya serapnya, genangan di cekungan, riak, pantulan layar
- **Air**: laut, danau & kolam beda warna; dasarnya terlihat; buih tipis di tepi; bisa diselami
- **Awan** bervolume, kabut, badai pasir, bintang, kilat
- **Mata**: terang gambar menyesuaikan seperti mata (keluar terowongan silau sebentar, malam di desa lebih gelap daripada di kota)

Yang sengaja **tidak ada** supaya ringan: kabur gerak, kabur jauh, berkas matahari, tetes di lensa, bayangan lampu.
Interior, penglihatan malam, dan cermin memakai shader asli game.

## Data game yang dipakai
| modul (`jni/game/`) | data | dipakai untuk |
|---|---|---|
| `sym` | semua simbol & alamat, diselesaikan dan diperiksa sekali saat mulai | semua modul di bawah |
| `clock` | jam, menit, tanggal, kecepatan waktu, jeda | arah matahari & bulan, fase bulan, berapa lama jalan mengering |
| `weather` | cuaca lama / baru & campurannya, hujan, jalan basah, kabut, angin, badai pasir, terowongan, dalam air, kilat | kejernihan udara, awan, basah & genangan, rona debu |
| `camera` | posisi, sumbu, sudut pandang, dekat / jauh, layar dunia | posisi tiap piksel, pantulan, data frame lalu |
| `zones` | zona tanpa hujan & terowongan (`cull.ipl`), interior | bagian yang tetap kering, eksposur di terowongan |
| `entity` | jenis, model, flag IDE, kotak tabrakan, cahaya tabrakan, `object.dat` | pohon & kaca, seberapa terbuka ke langit, gelap di bawah mobil, orang & benda lepas |
| `water` | bidang `water.dat`, kedalaman, kekuatan ombak | laut / danau / kolam, tinggi ombak |
| `ground` | tinggi tanah dari tabrakan | tinggi tiang lampu -> terangnya |
| `lights` | setiap `AddLight` + siapa pemanggilnya | lampu yang menerangi dunia |
| `traffic` | keadaan lampu lalu lintas | warna yang jatuh ke jalan |
| `renderer` | daftar entitas terlihat, sektor dunia | peta bayangan; bagian game yang digantikan dilewati |
| `rq` | RenderQueue: urutan gambar, tulis kedalaman, campuran alfa | titik sisip pass; arti tiap gambar (benda, noda, cahaya) |
| `shaderflags` | bit flag shader game | jenis tiap gambar: bangunan, orang, kendaraan, air, efek |

Warna vertex game juga dipakai: prelight siang = seberapa terbuka ke langit, prelight malam = jendela menyala & dinding dekat lampu.

## 128 bit per piksel
| data | format | isi |
|---|---|---|
| 1 | R11G11B10F | cahaya sendiri (jendela, neon, lampu). Sesudah pass cahaya: gambar jadi |
| 2 | RGB10_A2 | arah permukaan + keterbukaan ke langit. Untuk air: tinggi muka air (teliti ~1 mm) |
| 3 | RGBA8 | warna dasar + bagian piksel yang tertutup benda (tepi daun & kaca tercampur halus dengan langit) |
| 4 | RGBA8 | jenis (3 bit) + daya serap air (5 bit), kekasaran, daya pantul |

4 x 32 bit = ukuran ubin penuh GPU Mali. Kalau GPU-nya bisa membaca ubin (`GL_EXT_shader_framebuffer_fetch` +
`GL_ARM_shader_framebuffer_fetch_depth_stencil`), pass cahaya membacanya langsung di situ, jadi 96 dari 128 bit **tidak pernah ditulis
ke RAM**. Kemampuan itu diuji dulu dengan gambar kecil saat game dibuka; kalau tidak lolos, datanya lewat tekstur biasa dan gambarnya
sama. Yang dipakai tertulis di log (`[dx] uji baca ubin GPU ...`).

## Berat shader
Dihitung dengan kompiler Mali-G57 sumber terbuka (Panfrost). Satuannya siklus per piksel, bukan FPS; makin kecil makin ringan.

| | IrisDX 1.0.0 | IrisDX 2.0.0 |
|---|---|---|
| Menggambar dunia (tiap lapis benda) | 4,1 | 2,2 |
| Pass cahaya, siang kering | 18,2 | 10,0 |
| Pass cahaya, hujan | 20,7 | 15,0 |
| Pass akhir | 11,5 | 6,2 |

## Kalau berat
Ubah di `configs/IrisDX.ini`, mulai dari yang paling terasa:
1. `[Render] Scale=0.75` (HUD tetap tajam)
2. `[Shadows] Resolution=1024`, lalu `Cascades=2`
3. `[Render] AO=0`
4. `[Render] Reflections=0` (terasa saat hujan, di dekat air & mobil)
5. `[Lights] MaxLights=12` (terasa malam)

`[Debug] GpuTimer=1` menulis waktu GPU tiap bagian ke log.

## Kalau ada yang aneh
Kirim `files/IrisDX.log`. Baris yang paling berguna: `[dx]` (jalur ubin atau tekstur, ukuran), `[game]` (bagian game yang tidak bisa
dikait), dan `aml_crashlog.txt` kalau crash. Kalau warna atau bentuknya kacau, coba `[Render] TileLighting=0` dulu: kalau jadi benar,
masalahnya di pembacaan ubin.

`[Shader] DebugView` = 1..6 menampilkan isi data per piksel: arah permukaan, jenis & bahan, warna dasar, celah gelap, cahaya, pantulan.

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
| `Scale` | 1 | 0.5..1 | 1.0 = resolusi penuh. 0.75 = dunia digambar 75% (jauh lebih ringan, sedikit lebih lembut). HUD tetap tajam |
| `TileLighting` | 1 | 0/1 | 1 = data per piksel dibaca langsung dari memori ubin GPU kalau perangkatnya lolos uji (paling ringan). 0 = selalu lewat tekstur. Gambarnya sama; yang dipakai tertulis di IrisDX.log |
| `Reflections` | 1 | 0/1 | air, jalan basah & mobil memantulkan benda di layar. 0 = hanya langit (lebih ringan) |
| `ReflectionSteps` | 14 | 6..40 | langkah pencarian pantulan per piksel |
| `AO` | 1 | 0..2 | sudut & celah menggelap. 0 = mati (lebih ringan) |
| `Relief` | 1 | 0..3 | bata, aspal & tanah jadi timbul, dibaca dari gambar teksturnya sendiri. 0 = rata |
| `CloudSteps` | 40 | 12..96 | langkah per piksel peta awan |
<!-- /kunci -->

### [Look]
<!-- kunci Look -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Exposure` | 1 | 0.4..2.5 | terang akhir seluruh gambar |
| `Saturation` | 1.05 | 0..2 | 0 = hitam putih, 1 = apa adanya |
| `Night` | 1 | 0.2..4 | cahaya sekitar saat malam (cahaya kota & bulan) |
| `Clouds` | 1 | 0..2 | banyaknya awan. 0 = tanpa awan (sedikit lebih ringan) |
| `Fog` | 1 | 0..4 | tebalnya udara di kejauhan. Cuaca game tetap menentukan dasarnya |
<!-- /kunci -->

### [Shadows]
<!-- kunci Shadows -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Enabled` | 1 | 0/1 | bayangan matahari & bulan untuk bangunan, pohon, orang, kendaraan. 0 = tanpa bayangan (bayangan asli game kembali) |
| `Resolution` | 2048 | 512..4096 | ketajaman bayangan (1024 lebih ringan, 4096 lebih tajam) |
| `Near` | 12 | 5..60 | setengah sisi daerah bayangan paling tajam di sekitar kamera (m) |
| `Ratio` | 2.8 | 1.5..8 | dua daerah berikutnya = sebelumnya x nilai ini (12 -> 34 -> 94 m) |
| `Cascades` | 3 | 1..3 | 1 = dekat saja (paling ringan), 3 = sampai jauh |
| `Stagger` | 1 | 0/1 | 1 = daerah jauh digambar bergiliran (tengah tiap 2 frame, jauh tiap 4), jauh lebih ringan |
| `Moon` | 1 | 0/1 | bayangan bulan di malam hari. 0 = malam lebih ringan |
| `Offscreen` | 1 | 0/1 | bangunan & objek di samping / belakang kamera ikut memberi bayangan |
| `MaxCasters` | 600 | 100..2000 | batas entitas yang digambar ulang per cascade (turunkan kalau FPS turun) |
| `Soft` | 1 | 0/1 | tepi bayangan dekat dihaluskan (4 sampel, 0 = 1 sampel) |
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
| `Glow` | 0.05 | 0..0.5 | cahaya sangat terang berpendar ke sekitarnya. 0 = mati (lebih ringan) |
| `FXAA` | 1 | 0/1 | tepi benda tidak bergerigi |
<!-- /kunci -->

### [Materials]
<!-- kunci Materials -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Enabled` | 1 | 0/1 | kekasaran, daya pantul & daya serap air tiap tekstur (kaca, logam, aspal, bata, daun ...). Dari files/IrisDX_shader/materials.dat (kalau tidak ada: salinan bawaan di .so) + tanda kaca & pohon di data game |
<!-- /kunci -->

### [Shader]
<!-- kunci Shader -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `ProgramCache` | 1 | 0/1 | simpan biner program shader (files/IrisDX_shader/cache): pemuatan berikutnya tanpa compile ulang |
| `DebugView` | 0 | 0..6 | 0 biasa, 1 arah permukaan, 2 jenis & bahan, 3 warna dasar, 4 celah gelap, 5 semua cahaya, 6 pantulan |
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
1. Thread game membaca jam, cuaca, zona, air, dan cahaya di sekitar pemain, lalu menghitung matahari, langit, eksposur, dan lampu.
2. Peta bayangan digambar dari arah matahari / bulan (tingkat jauh bergiliran), satu lajur awan diperbarui.
3. 4 data IrisDX dipasang ke layar dunia game, lalu game menggambar dunianya seperti biasa. Shadernya hanya mencatat data, tidak
   menghitung cahaya, jadi piksel yang nanti tertutup hampir tidak berbiaya.
4. **Pass cahaya** (`light.fragment`), sekali per piksel layar: matahari, langit, lampu, basah, pantulan, air, udara, langit di belakang.
5. Game menggambar efeknya (asap, api, corona) di atasnya.
6. Jarak & celah gelap setengah ukuran disimpan untuk frame berikutnya, lalu pendar dan pass akhir (FXAA, kurva layar) menulis ke
   layar game. Lampiran game dikembalikan seperti semula dan game melanjutkan HUD-nya.

Perangkat yang tidak mampu (atau shader yang gagal) otomatis kembali ke shader asli game; alasannya ada di log.

## Susunan kode
| folder | isi |
|---|---|
| `shader/` | semua GLSL, ditanam ke `.so` oleh `tools/embed_shaders.py` |
| `jni/game/` | lapisan data game (tabel di atas) |
| `jni/math/` | rumus murni: matahari & bulan, atmosfer, lampu, bahan, bayangan |
| `jni/dx/` | keadaan dunia (`world`), langit (`dome`, `sky`), lampu, gelap tempelan, alur gambar (`render`), pass akhir (`post`) |
| `jni/feature/` | peta bayangan, bahan tekstur |
| `jni/core/` | sistem shader, penjaga state GL, urutan per frame, pencatat waktu GPU |
| `jni/platform/` | GL, log, `.ini`, hook |
| `data/materials.dat` | bahan tiap tekstur game |

## Build (Termux)
```
pkg install clang python
bash build.sh
```

## Kredit
- **Android Mod Loader** (RusJJ, MIT): header di `jni/include/mod/`
- Langit: Sébastien Hillaire (2020). Bagian pantul lingkungan: Brian Karis (2014). FXAA: gagasan Timothy Lottes.
  Normal dari tinggi: Morten Mikkelsen. Permukaan basah: Lekner & Dorf (1988)
