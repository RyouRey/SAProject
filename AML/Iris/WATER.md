# Air: kedalaman, pembiasan, kaustik, ombak pantai, hujan, menyelam

Laut, sungai, danau, dan kolam diwarnai menurut kedalaman sebenarnya, dan dasarnya terlihat terbiaskan. Geometri & ombaknya
tetap milik game: kapal mengapung di permukaan yang sama dengan yang terlihat.

## Data game
| data | dipakai untuk |
|---|---|
| `CWaterLevel::m_aQuads`, `m_aTriangles`, `m_aVertices` | letak, tinggi, dan kekuatan ombak setiap bidang air |
| flag kedalaman terbatas (`water.dat`) | bidang itu **kolam** |
| kekuatan ombak per sudut | laut terbuka (biru kehijauan, jernih) atau perairan darat (lebih hijau & keruh) |
| `CWeather::Wavyness`, waktu air | tinggi ombak: rumus `CalculateWavesOnlyForCoordinate`, sama dengan yang mengapungkan kapal |
| `CWeather::Wind` | besar riak kecil |
| `CWeather::Rain`, zona tanpa hujan (`CCullZones`) | cincin tetesan hujan |
| tabrakan tanah (`CWorld::FindGroundZFor3DCoord`) | bentuk dasar laut di sekitar kamera, untuk ombak pantai |
| kedalaman frame | tinggi dasar, dinding kolam, tiang dermaga, lambung, orang & mobil di bawah permukaan |
| tutup lambung di `CBoat::Render` | bagian dalam perahu bebas air, walau lantainya di bawah permukaan laut |
| `CWeather::UnderWaterness` + bidang & ombak di kamera | kamera menyelam atau lensa setengah terendam. Di bawah permukaan laut tanpa `UnderWaterness` (terowongan, lembah kering) = tidak menyelam |
| tabrakan tanah di bawah kamera | dasar yang tercermin di permukaan kalau tidak ada di layar |
| `CGame::currArea` | di interior, air bawaan game yang dipakai |

Laut di luar peta (> 3000 m) ikut, seperti di game.

## Yang dihitung per piksel
```
L = F x pantulan + (1 - F) x [ dasar x e^(-K (turun + naik)) + warna air x (1 - e^(-K (turun + naik))) ]
```
- **Serapan** `K` per kanal: merah hilang lebih dulu, jadi pasir dangkal tampak pucat, lalu hijau toska, lalu biru tua.

| air | K merah, hijau, biru (per meter) |
|---|---|
| laut pesisir | 0,43 / 0,15 / 0,14 |
| sungai & danau | 0,80 / 0,52 / 0,78 |
| kolam | 0,30 / 0,048 / 0,024 |

- **Jalan cahaya**: turun menurut arah matahari yang terbias, lalu naik ke mata. Keduanya terserap.
- **Pembiasan**: hukum Snell (n = 1,333). Sinar terbias ditelusuri di kedalaman layar sampai mengenai dasar atau dinding,
  jadi kolam tampak lebih dangkal dan kaki tiang tampak patah.
- **Pantulan**: Fresnel dengan langit, awan, SSR, probe, matahari & bulan, seperti sebelumnya.
- **Riak**: empat lapis peta kemiringan yang merambat searah angin. Besarnya dari angin (Cox & Munk 1954). Yang lebih kecil dari
  piksel menjadi kekasaran, jadi kilau matahari melebar di kejauhan.
- **Kaustik**: pola cahaya di dasar dangkal, dinding kolam & lambung (di bawah).
- **Garis air**: 4 cm pertama beralih dari pasir ke permukaan air, tanpa tepi keras.
- **Tanpa dasar** (dasar laut tidak digambar atau > 60 m): warna air saja.

## Kaustik: pola cahaya di dasar
Bukan tekstur animasi. Tiap frame permukaan riak dihitung, lalu cahaya matahari dibiaskan melewatinya:
1. **Riak**: 40 gelombang sinus (18 cm sampai 2 m) dalam petak 4 m. Masing-masing merambat dengan kecepatan aslinya
   (`ω² = g k + σ/ρ k³`), jadi polanya terus berubah bentuk.
2. **Jaring cahaya**: permukaan jadi jaring 124 × 124 sel. Tiap titik digeser ke tempat sinarnya jatuh di dasar. Sel yang
   mengecil jadi lebih terang, yang melebar jadi lebih gelap. Rata-ratanya tetap 1: cahaya hanya terkumpul, tidak bertambah.
3. **Empat kedalaman** sekaligus: dangkal hampir rata, lalu garis fokus yang tajam, lalu jaring yang saling menyilang.
4. **Di dasar**: titik masuk sinarnya dicari menurut arah matahari, jadi pola di dinding kolam & tiang memanjang ke bawah.

| yang mempengaruhi | akibatnya |
|---|---|
| kedalaman & besar riak (angin) | seberapa terkumpul |
| riak kapiler, piringan matahari, jarak kamera | makin kabur |
| kekeruhan (sungai > laut > kolam) | kontras turun menurut jalan cahaya |
| bayangan benda & awan, arah permukaan dasar | hanya cahaya langsung yang berpola |
| mendung, hujan | tidak ada pola |

Terang bulan juga membuat pola, jauh lebih redup.

## Ombak & busa pantai
1. **Dasar laut**: kisi 128 × 128 (2,5 m, jadi 320 m) di sekitar kamera diisi dari tabrakan tanah game, 40 titik per frame,
   yang dekat dulu. Tempat yang tabrakannya belum dimuat ditanya lagi nanti.
2. **Waktu tempuh ke pantai**: ombak panjang merambat `c = √(g·d)`, makin dangkal makin lambat. Dari situ dihitung kapan ombak
   sampai di garis air (persamaan eikonal). Hasilnya garis ombak yang membelok sejajar pantai, mengelilingi tanjung & masuk teluk.
3. **Ombak datang** tiap 6–8,5 detik, tinggi 0,3–0,7 m menurut `Wavyness`. Tiap ombak berbeda, dan berubah di sepanjang pantai.
   Permukaannya meninggi saat mendangkal.
4. **Pecah** saat tingginya melebihi 0,78 × kedalaman. Busanya rapat di depan, lalu dalam ~3 detik tinggal renda dinding gelembung.
   Busa terayun maju mundur bersama airnya.
5. **Sapuan di pasir**: lidah air naik lalu surut seperti benda yang dilempar di lereng, meninggalkan busa & pasir basah mengkilap.
6. **Buih** tipis di sekeliling tiang, karang & lambung yang menembus permukaan.

Tanpa ombak pantai: kolam, sungai & kanal sempit (ombak butuh bentang laut > 25 m), laut dalam. Jembatan di tengah laut tidak
dianggap daratan.

Tinggi air untuk kapal tidak berubah: ombak pantai hanya mengubah cahaya & busa, bukan geometri game.

## Riak hujan
Tiap tetes besar melepas satu paket gelombang di permukaan, seperti di kolam sungguhan:
- Cincinnya melebar 0,18 m/detik, kecepatan grup terkecil gelombang air. Puncaknya bergerak lebih cepat (0,26 m/detik), jadi
  muncul di sisi dalam cincin & hilang di sisi luar. Panjang gelombangnya 4,2 cm, umurnya 1 detik.
- Hujan lebat: sampai ±85 tetes per meter persegi per detik, sebanding dengan intensitas hujan game. Gerimis lebih jarang.
- Titik jatuhnya memercik putih sesaat.
- **Dekat**: cincin terlihat di pantulan dan membengkokkan dasar kolam. **Jauh**: cincin melebur jadi permukaan yang lebih
  kasar & pucat, dengan energi yang sama.
- Hujan meredam riak angin yang pendek (sampai 35%): laut saat hujan lebih licin gelombang kecilnya, tapi berbintik.
- Sapuan ombak di pasir ikut bercincin. Di zona tanpa hujan game (terowongan, kanopi) tidak ada.

Tetesnya digambar sekali ke petak 2 m yang berulang, jadi biayanya sama untuk kolam kecil maupun laut selebar layar.
Partikel hujan game tidak diubah.

## Menyelam
Seluruh layar disusun ulang per piksel:
```
L = benda atau permukaan x e^(-K s) + cahaya yang dihamburkan air di sepanjang s
```
- **Warna laut**: serapan sama dengan tabel di atas, dan hamburannya diturunkan dari warna air yang terlihat dari atas. Jadi
  masuk ke air tidak mengubah warnanya tiba-tiba. Makin dalam makin gelap; ke arah matahari lebih terang.
- **Berkas matahari**: riak yang membuat kaustik di dasar juga mengumpulkan cahaya di air yang dilewatinya. Pola yang sama dan
  bayangan benda (dermaga, kapal) dibaca di 64 titik sepanjang pandangan. Rata-rata terangnya tidak berubah. Mendung & hujan
  tidak ada berkas. Bawaannya ditonjolkan 1,5x; `Shafts=1` = fisika.
- **Permukaan dari bawah**: di dalam kerucut 48,6° dari atas kepala terlihat dunia di atas air yang terbias (jendela Snell):
  langit, awan, gedung & matahari yang pecah oleh riak. Di luarnya permukaan menjadi cermin sempurna yang memantulkan dasar,
  dinding kolam, dan warna laut. Cincin hujan & buih ombak terlihat dari bawah.
- **Lensa setengah terendam**: layar dibagi di garis air, mengikuti ombak game, dengan garis gelap tipis selaput air.
- **Mata menyesuaikan diri** dengan cahaya di kedalaman itu (80%, `EXPOSURE.md`): dasar 15 m tetap terbaca, tapi terasa gelap.
- Langit & cahaya game untuk cuaca "bawah air" tidak dipakai lagi. Hujan di atas air diingat selama menyelam (game menolkannya).
- Sinar matahari di udara, silau matahari, dan awan dekat dimatikan di dalam air. Probe pantulan berhenti diperbarui supaya tetap
  berisi dunia di atas air.
- Gelembung & partikel yang digambar sesudah air tetap di atasnya, sedikit terserap.

Gerak renang, napas, dan arus tetap milik game.

## Urutan dengan benda tembus pandang
- Digambar **sebelum** air (tanaman di air): ikut di bawah air.
- Digambar **sesudah** air (jejak kapal, percikan, asap, kaca mobil): tetap di atasnya. G-buffer mencatat transmisinya
  terpisah sejak tanda `MarkLayers` (`DEFERRED.md`).
- Kaca kendaraan tidak lagi menulis kedalaman, jadi laut di balik jendela mobil tetap benar. Tepi daun yang setengah tembus
  memakai kedalaman piksel di sekitarnya.
- Genangan & tetes hujan tidak dibuat di dasar laut.

## Batas
- Yang tidak terlihat di layar tidak bisa dibiaskan. Di dekat tepi layar & di samping benda yang menutupi dasar, geserannya
  dimampatkan. Di sekeliling benda besar yang mengapung bisa tampak garis tipis yang terulang.
- Beberapa detik pertama setelah masuk game atau teleport, ombak pantai belum ada: dasar lautnya masih dikumpulkan.
- Pantai lebih jauh dari ~150 m hanya mendapat garis buih tipis di garis airnya.
- Cermin dan peta pantulan bola masih memakai air satu lapis.
- Menyelam: dunia di atas air yang dibiaskan hanya yang ada di layar; sisanya dari probe & langit. Malam tanpa bulan memang
  hampir gelap total di dalam air.

## Biaya
Permukaan digambar ke buffer setengah resolusi (kisi 2 m sampai 96 m, sisanya bidang datar). Penyusunannya sekali per piksel
air, dan bagian layar di atas horizon dilewati. Tanpa air di layar, tahap ini tidak jalan. `[Debug] GpuTimer=1` mencatat
`permukaan air`, `kaustik & riak hujan`, `berkas di dalam air` (1/4 resolusi, hanya saat menyelam), dan `air (kedalaman & refraksi)`. Petak kaustik & hujan (256 × 256) hanya dibuat kalau
ada air di layar, dan matahari/bulan cukup terang atau sedang hujan.

## Pengaturan `[Water]`
<!-- kunci Water -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Enabled` | 1 | 0/1 | warna air dari kedalaman sebenarnya, dasar terlihat (terbiaskan) di air dangkal & kolam, bagian benda di bawah permukaan ikut terserap. 0 = air satu lapis tanpa kedalaman |
| `Clarity` | 1 | 0.2..4 | pengali jarak pandang di dalam air (1 = laut pesisir ~8 m, kolam ~30 m) |
| `Refraction` | 1 | 0..1 | 1 = hukum Snell (dasar tampak lebih dangkal & bergoyang oleh riak), 0 = lurus |
| `Ripples` | 1 | 0..2 | pengali kemiringan riak; 1 = menurut angin cuaca game |
| `Caustics` | 1 | 0..2 | pola cahaya matahari yang dikumpulkan riak di dasar air dangkal & kolam; 1 = fisika, 0 = mati |
| `Rain` | 1 | 0..2 | cincin tetesan hujan di laut, sungai & kolam; pengali kemiringannya, 0 = hanya lebih kasar |
| `Surf` | 1 | 0..2 | ombak yang melambat, pecah & berbusa di air dangkal lalu menyapu pasir; pengali tinggi ombaknya, 0 = mati |
| `Shafts` | 1.5 | 0..3 | saat menyelam: berkas cahaya yang dikumpulkan riak; 1 = fisika, lebih dari 1 = ditonjolkan, 0 = merata |
<!-- /kunci -->

## Log
```
[air] aktif: bidang air & ombak dari CWaterLevel, riak dari angin cuaca, kedalaman dari dunia
[air] kaustik: peta 256 x 256, 40 gelombang per 4 m, 4 kedalaman, 4 sampel
[air] kedalaman & refraksi aktif: permukaan 806 x 360 dari 4 bidang datar + 1 bidang berombak, disusun 1612 x 720
[air] menyelam: kedalaman 1.6 m, air laut, berkas matahari 1.5
[air] 9000 frame permukaan, 8120 disusun (640 menyelam)
```
Kalau ada yang gagal, air kembali satu lapis dengan alasannya di log (`-> air satu lapis`). Kalau hanya bagian menyelam yang
gagal, air game dipakai saat menyelam saja (`-> air game saat menyelam`).
