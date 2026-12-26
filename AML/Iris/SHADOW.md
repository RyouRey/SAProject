# Bayangan dinamis matahari & bulan

Bayangan matahari (dan bulan di malam hari) untuk dunia, ped, kendaraan, objek, dan air. Iris menggambar peta
kedalaman bertingkat (cascade) dari arah cahaya setiap frame, lalu menyaringnya dengan PCF. Bayangan bawaan game
dimatikan selama bayangan Iris aktif.

## Peta bertingkat
Bawaannya tiga peta kedalaman 2048² (DEPTH24). Tiap peta adalah tekstur sendiri di unit 13, 14, 15. Semua berpusat
sedikit di depan kamera:

| cascade | setengah sisi | ketajaman | diperbarui (`Stagger=1`) | caster |
|---|---|---|---|---|
| 0 dekat | 20 m (`NearRadius`) | ~2 cm/texel | tiap frame | semua, termasuk di luar layar |
| 1 tengah | 70 m (× `CascadeRatio`) | ~7 cm/texel | tiap 2 frame | semua, termasuk di luar layar |
| 2 jauh | 245 m | ~24 cm/texel | tiap 4 frame, tidak bersamaan dengan cascade 1 | bangunan & LOD terlihat saja |

- **Pemilihan cascade.** Shader memakai cascade terkecil yang memuat titik. Di 20 % tepi luar, hasilnya dicampur ke
  cascade berikutnya (tanpa garis sambungan). Di tepi cascade terakhir, bayangan memudar ke terang.
- **Relasi antar cascade.** Semua cascade memakai sumbu cahaya yang sama, jadi koordinat cascade k = koordinat
  cascade 0 × skala + offset. Relasi ini dijangkar di pusat tiap cascade dan memakai matriks saat cascade itu terakhir
  digambar. Cascade yang tidak digambar ulang frame ini tetap terbaca benar (tanpa kedip bergiliran).
- **Snap texel.** Pusat area di-snap ke kisi texel, jadi tepi bayangan tidak berkilau saat kamera bergerak. Geser
  normal & bias sebanding dengan ukuran texel tiap cascade.
- **Gambar ulang penuh** terjadi saat peta dibuat (konteks GL baru), sumber cahaya berganti, arah cahaya meloncat
  (> 0,5°), atau setelah interior / malam tanpa cahaya.
- **Hanya dunia utama.** Pantulan lingkungan & cermin (`RenderScene(false)`) tidak menggambar peta.

## Caster dari data game
Caster diambil dari `game/scene`:
- daftar entitas terlihat & LOD game;
- sektor bangunan & objek di luar layar yang bayangannya jatuh ke area (`Offscreen=1`).

Penyaringnya memakai data entitas, bukan tebakan:
- **bola batas col model**: `GetBoundCentre` + jari-jari col model;
- **status terlihat**, **area interior**, dan **induk LOD**.

Semua caster digambar ulang lewat pipeline game sendiri (`CRenderer::RenderOneNonRoad`), jadi skinning ped,
pengemudi, kendaraan, dan daun berlubang otomatis benar. Pass memakai `core/caster` (blok CoreCaster, sama dengan
peta kubus lampu): state RenderWare disimpan lalu dikembalikan, dan culling dipaksa mati (`RQ_Command_rqDisableCull`)
supaya atap terowongan & kolong jembatan yang bersisi satu tetap menghalangi cahaya.

## Fisika
- Bayangan hanya meredam **cahaya langsung** matahari/bulan. Cahaya langit dan tanah tetap, jadi bayangan siang
  berwarna kebiruan seperti nyata.
- **PCF** 4 sampel bilinear (16 perbandingan perangkat keras) berjari-jari `Softness` texel. PCSS dibuang di Iris
  (keputusan: PCF biasa cukup), begitu juga peta min/max-nya.
- **Pemakaian di shader.** Benda padat menerima bayangan di pass cahaya deferred, sekali per piksel (`DEFERRED.md`).
  Benda tembus & air menerimanya di shader forward.
- **Contact shadow** (`ContactShadows=1`): sinar pendek ke arah matahari/bulan di kedalaman layar frame ini, 16
  langkah sepanjang 0,3 m + 1 % jarak, sampai 60 m. Yang dikurangi hanya cahaya langsung. Gunanya untuk bayangan kecil
  yang tidak terurai peta: kaki ped, roda, celah benda yang menempel. Contact shadow tetap jalan tanpa peta
  (`Enabled=0`).
- **Sinar matahari volumetrik** (`GodRays=1`): tahap post HDR, ½ resolusi, 32 langkah dari kamera ke kedalaman frame
  sampai jangkauan cascade terakhir. Hamburan udara memakai koefisien WorldState (sama dengan kabut). Udara di bawah
  atap/pohon yang terbayangi lebih gelap. Efek ini tidak pernah menambah cahaya di atas hamburan udara fisika.
- **Bayangan bawaan game** dimatikan selama bayangan Iris aktif (`ReplaceGameShadows=1`): nilai bayangan timecyc
  diset 0, dan ped & kendaraan tidak meminta slot bayangan real-time (`game/rtshadow`), jadi petanya tidak dirender.
  Opsi Bayangan di menu game tidak disentuh.

UBO `CoreShadow` (binding 8) dan peta dummy berisi kedalaman 1 dibuat **sebelum draw pertama**, termasuk di menu
(Mali membuang draw yang blok uniform-nya tanpa buffer). Peta besar baru dibuat saat pass pertama di dunia.

## Pengaturan `[Shadows]`
<!-- kunci Shadows -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Enabled` | 1 | 0/1 | bayangan dinamis matahari & bulan (peta kedalaman) untuk dunia, ped, kendaraan, objek, air |
| `Resolution` | 2048 | 512..4096 | sisi peta kedalaman tiap cascade (1024 lebih ringan, 4096 lebih tajam) |
| `Cascades` | 3 | 1..3 | peta bertingkat 1..3: cascade dekat tajam, berikutnya makin luas (bayangan gedung & bukit jauh) |
| `NearRadius` | 20 | 5..60 | setengah sisi cascade terdekat (m); cascade berikut = sebelumnya x CascadeRatio (20 -> 70 -> 245 m) |
| `CascadeRatio` | 3.5 | 1.5..8 | kelipatan setengah sisi tiap cascade berikutnya |
| `Stagger` | 1 | 0/1 | 1 = cascade jauh digambar bergiliran (tengah tiap 2 frame, jauh tiap 4) -> jauh lebih ringan |
| `Radius` | 60 | 10..200 | Cascades=1: setengah sisi satu-satunya peta (m) |
| `DepthRange` | 400 | 50..1000 | setengah rentang kedalaman minimal sepanjang cahaya (m): penghalang setinggi ini masih tercatat |
| `Moon` | 1 | 0/1 | bayangan bulan di malam hari |
| `Offscreen` | 1 | 0/1 | bangunan & objek di luar layar ikut memberi bayangan (gedung di samping/belakang kamera) |
| `MaxCasters` | 600 | 100..2000 | batas entitas yang digambar ulang per cascade (turunkan kalau FPS turun) |
| `Softness` | 1.5 | 0..4 | jari-jari PCF (texel) |
| `Strength` | 1 | 0..1.5 | 1 = fisika (cahaya langsung matahari/bulan terhalang penuh) |
| `ContactShadows` | 1 | 0/1 | bayangan kecil yang tidak terurai peta (kaki ped di lantai, celah, tepi benda menempel) dari kedalaman layar frame ini: sinar pendek ke arah matahari/bulan, hanya mengurangi cahaya langsung |
| `ReplaceGameShadows` | 1 | 0/1 | matikan bayangan statis & tiang bawaan game selama bayangan dinamis aktif (tidak dobel) |
| `GodRays` | 1 | 0/1 | god rays / crepuscular rays: udara yang berada di bayangan gedung & pohon tidak menghamburkan cahaya matahari -> berkas terang/gelap. Dari peta bayangan cascade + kedalaman frame ini (butuh Enabled=1) |
| `GodRayStrength` | 1 | 0..3 | 1 = hamburan udara fisika WorldState (sama dengan kabut) |
<!-- /kunci -->

Kalau FPS turun, turunkan berurutan: `Cascades=2`, `MaxCasters` (300–400), `Resolution` (1024), `Offscreen=0`.
Biaya pastinya terlihat di `[Debug] GpuTimer=1` (segmen `bayangan matahari (peta cascade)`, dengan jumlah pass
per frame). `GpuTimer=2` menampilkan biaya bayangan di shader (`bayangan matahari/bulan di shader`).

## Diagnosa
`[Shader] DebugView=8`: putih = terkena cahaya langsung, hitam = bayangan, biru = di luar area peta.

## Log
```
[bayangan] UBO CoreShadow (binding 8) & peta dummy siap untuk konteks #1
[bayangan] aktif: 3 cascade x 2048 texel, cascade jauh bergiliran, bulan ya, luar layar ya, maks 600 caster, PCF 1.5 texel, kekuatan 1.00, contact shadow ya, bayangan game dimatikan, sinar matahari ya
[bayangan] setengah sisi cascade: 20 -> 70 -> 245 m, kedalaman 400 m
[bayangan] peta kedalaman 3 cascade x 2048x2048 DEPTH24 (unit 13-15, UBO CoreShadow binding 8)
[bayangan] sinar matahari volumetrik: 806x360, 32 langkah sampai 245 m di peta cascade, kekuatan 1.00
[bayangan] 18000 frame dengan peta, 31500 pass cascade, rata-rata ... caster/frame (... dari luar layar), maks ...
```
Kalau driver menolak FBO kedalaman: `[bayangan] GAGAL: FBO kedalaman ... tidak lengkap -> bayangan nonaktif`.
