# Awan volumetrik

Awan 3D yang dihitung dari cuaca game dan diterangi cahaya dunia Iris. Menggantikan 12 sprite awan rendah dan gumpalan
awan 160–190 m bawaan game (`CClouds`). Kabut bergerak, pelangi, jejak pesawat & bintang jatuh game tidak diubah.

## Data game
| data | dipakai untuk |
|---|---|
| cuaca lama/baru + interpolasi | jenis awan (tabel 23 cuaca) dan **tutupan awan**, angka yang sama dengan yang meredupkan matahari & langit WorldState |
| jam, tanggal, lintang | arah & warna matahari/bulan di ketinggian awan |
| `CWeather::Wind` | kecepatan awan (`WindSpeed` × 0,6–1,4 dari cuaca tenang ke berangin) |
| waktu game (timer) | gerak & perubahan bentuk; berhenti saat jeda |

- Cerah: cumulus kecil & cirrus. Gurun: dasar awan lebih tinggi (udara kering). Mendung: stratocumulus rapat bercelah.
  Hujan: lapisan tebal menutup langit. Kabut & badai pasir: stratus, praktis tertelan udara.

## Ketinggian: bisa ditembus
Awan berada di ketinggian dunia, bukan gambar di langit. Pesawat & helikopter game kehilangan daya angkat mulai 800 m
(`CVehicle::HeightAboveCeiling`), jadi lapisannya diletakkan di bawah itu:

| cuaca | dasar | puncak |
|---|---|---|
| cerah terik | 520–620 m | 790–920 m |
| cerah berawan | 460–580 m | 880–1080 m |
| mendung | 420–560 m | 840–1060 m |
| kabut & badai pasir | 420–520 m | 670–840 m |
| hujan | 420 m | 1340–1400 m |

Puncak itu batas tertinggi; kebanyakan cumulus berhenti di 650–800 m, jadi bisa dilewati dari atas. Lapisan hujan terlalu
tebal untuk dilewati pesawat biasa. Gunung Chiliad (526 m) kadang masuk awan.

Awan sungguhan ada di 1000–1900 m. Semua ukurannya (lebar, tebal, ekstingsi, kecepatan) diperkecil bersama ke 0,42 kali,
jadi dari tanah bentuknya tetap seperti awan sungguhan.

- **Dari bawah**: awan diambil dari peta langit (murah, tetap).
- **70–130 m di bawah dasar awan ke atas**: beralih halus ke awan **per piksel layar**. Sinar berhenti di benda dunia, jadi
  awan bisa di depan maupun di belakang pesawat, gedung & gunung.
- **Di dalam awan**: jarak pandang asli ~80 m, dengan gumpalan yang lewat. Dunia hilang, kendaraan sendiri tetap terlihat.
- **Di atas awan**: lautan awan di bawah, langit cerah & matahari penuh di atas walau di tanah mendung.
- Baling-baling, rotor yang berputar & kaca kendaraan tidak lagi menulis kedalaman, supaya tidak melubangi awan di baliknya.
- `FlyThrough=0`: awan selalu dari peta langit (di belakang semua benda).

## Bentuk
1. **Tutupan** (peta 2D 10,2 km, berulang): gugus × sel konveksi. Distribusinya diratakan, jadi ambang `1 − C` membuka
   tepat bagian langit yang diminta cuaca.
2. **Badan awan**: dasar rata di ketinggian kondensasi, puncak setinggi kekuatan kolom, dipahat noise Perlin–Worley 128³.
3. **Rincian**: tepi dikikis noise Worley 64³ dalam dua skala (~130 m & ~35 m), ditambah satu skala lebih halus
   di dekat kamera.
4. **Air** bertambah dari dasar ke atas (adiabatik), ekstingsi 0,04–0,05 per meter (skala asli).

Kedua noise dibuat GPU sekali saat mulai (~1 detik), tidak ada file tekstur.

## Cahaya
- **Matahari / bulan** di ketinggian awan: hanya udara di atasnya, dan masih kena sinar sesaat setelah matahari terbenam di
  tanah.
- **Hamburan tunggal** dengan fase tetes air (tepi perak di dekat matahari) + **hamburan multi** dari teori difusi
  (`1 / (1 + 0,11 τ)`), jadi sisi terang putih dan dasar awan tebal gelap.
- **Langit** menerangi dari atas, **pantulan tanah** dari bawah.
- **Volume cahaya** 256 × 256 × 16 (hanya untuk awannya sendiri) menyimpan kedalaman optik ke cahaya utama & ke atas. Bayangan sendiri jarak dekat diambil
  dari dua sampel tambahan.
- **Cirrus** 8,5 km: lapisan es tipis.
- **Udara** di antaranya sama dengan kabut dunia, jadi awan jauh larut ke horizon.

## Dipakai di mana saja
- **Langit**: matahari, bulan & bintang tertutup menurut transmisi awan di arahnya. Silau & aureol ikut padam.
- **Pantulan** air, kaca, mobil & genangan, termasuk awan di luar layar.
- **Bayangan awan** (`Shadows`) di tanah, bangunan, mobil & air. WorldState hanya tahu matahari rata-rata di bawah awan. Di
  celah awan nilainya dikembalikan ke matahari cerah penuh, di bawah awan tinggal yang menembus; rata-ratanya tetap sama.
  - Peta bayangan sendiri 1024 × 1024 (10 m per titik), dihitung dari awan yang sama dengan yang terlihat di langit, termasuk
    rincian tepinya. Tepi di tanah ~20 m, halus.
  - Bergerak bersama angin (`WindSpeed`): sekitar 2,5–6 m/detik di tanah, searah awannya.
  - Matahari miring menggeser & memanjangkan bayangan; dinding gedung ikut terkena dari atas ke bawah. Malam memakai bulan.
  - Pesawat di dalam awan makin terang saat naik; di atas awan matahari penuh.
- **Tepi jarak pandang** memudar ke langit yang berawan.

## Cara kerja per frame
- Di bawah awan: digambar ke **peta menurut arah** (seluruh langit), bukan ke layar. Memutar kamera cepat tidak membuat awan kabur atau
  berbayang, dan biayanya tetap berapa pun resolusi layar.
- Peta dibagi 64 petak yang dicicil selama `UpdateFrames` frame. Yang tampil adalah campuran dua peta terakhir, masing-masing
  digeser mengikuti kamera & angin, jadi geraknya halus tiap frame.
- Di dekat, di dalam & di atas awan: tiap frame menghitung 1 dari 4 piksel setengah resolusi (1/16 piksel layar) dan
  menggabungkannya dengan frame sebelumnya yang digeser mengikuti kamera & angin. Langkah sinar 20 m + 5% jarak di ruang
  kosong, seperlimanya di dalam awan. Peta tetap diperbarui (setengah kecepatan) untuk pantulan.
- Teleport, tidur & ganti cuaca paksa: peta dihitung ulang dalam ~10 frame, gambar lama tetap tampil sampai siap.
- Peta bayangan: satu petak (1/64) per frame, bergantian antara 4 petak di sekitar kamera (tiap petak 8 frame sekali) dan
  sisanya. Dibuat ulang dalam 8 frame kalau cahaya atau cuaca melompat. Teleport tidak perlu mengulangnya.
- Interior: tidak ada pekerjaan. Butuh `[SkyObjects] Dome=1`.
- Kalau GPU tidak mendukung (log `[awan] ... tidak dipakai`), awan game kembali.

## Kalau berat
Naikkan `UpdateFrames` (48–64) dulu, lalu turunkan `Quality` ke 1. `[Debug] GpuTimer=1` mencatat biayanya di baris
`awan volumetrik`; saat terbang di awan ada baris kedua, `awan per piksel`. Kalau hanya terasa berat saat terbang:
`FlyThrough=0`.

## Pengaturan `[Clouds]`
<!-- kunci Clouds -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Enabled` | 1 | 0/1 | awan 3D yang diterangi matahari/bulan, langit & tanah, mengikuti cuaca game; menggantikan sprite awan game. Terlihat di langit, pantulan, menutupi matahari/bulan/bintang & membayangi tanah. 0 = awan game |
| `Quality` | 2 | 1..3 | ukuran peta awan: 1 = 1024 x 256, 2 = 2048 x 512, 3 = 3072 x 768 (GPU & memori lebih berat) |
| `UpdateFrames` | 32 | 8..64 | peta awan dicicil selama sekian frame: lebih besar = lebih ringan, perubahan cahaya awan lebih lambat |
| `Density` | 1 | 0.2..3 | pengali air dalam awan (1 = fisika) |
| `Detail` | 0.8 | 0..1 | kikisan tepi awan oleh turbulensi (0 = halus) |
| `WindSpeed` | 10 | 0..60 | kecepatan awan (m/s) saat angin game sedang; badai lebih cepat |
| `Cirrus` | 1 | 0..3 | pengali awan serat tipis di 8,5 km (0 = tanpa) |
| `FlyThrough` | 1 | 0/1 | awan dihitung per piksel layar saat kamera mendekati, di dalam, atau di atas lapisan awan: bisa ditembus & menutupi benda di belakangnya (GPU lebih berat hanya saat itu). 0 = awan selalu di belakang dunia |
| `Shadows` | 1 | 0/1 | awan membayangi tanah & bangunan; di celahnya matahari cerah penuh. 0 = matahari redup rata menurut cuaca |
<!-- /kunci -->

## Log
```
[awan] aktif: tutupan & jenis awan dari cuaca game, dasar 420-620 m, pembaruan tiap 32 frame, bayangan awan ya
[awan] awan volumetrik: peta 2048 x 512 (24 MB, 3 buah), volume cahaya 256x256x16, bayangan 1024 x 1024 (10 m per titik), noise 128^3 + 64^3 dibuat di GPU
[awan] tembus awan: per piksel aktif di dekat lapisan awan (hitung 400 x 180 per frame, riwayat 800 x 360)
[awan] 540 peta selesai, 34560 petak, 8656 lapisan volume cahaya, 17280 petak bayangan, 1210 frame per piksel (terbang di awan); tutupan 0.20, dasar 500 m, tebal 440 m
```

## Acuan
Ditulis sendiri dari teknik yang sudah diterbitkan; tidak ada kode CloudWorks yang disalin (lisensinya CC BY-NC-SA 3.0).
- [CloudWorks](https://github.com/keroroxzz/CloudWorks) (Brian Tu): awan berlapis menurut cuaca di GTA SA PC, bayangan awan
  di tanah.
- Schneider 2015, *The Real-time Volumetric Cloudscapes of Horizon Zero Dawn*: Perlin–Worley, tutupan, kikisan rincian.
- Hillaire 2016, *Physically Based Sky, Atmosphere and Cloud Rendering in Frostbite*: integrasi hemat energi, hamburan multi.
