# Langit — kubah langit, matahari, bulan & bintang fisika

Menggantikan gradasi langit, matahari, bulan, dan bintang bawaan game. Semuanya digambar dalam satu pass di awal
`RenderScene` adegan utama: sesudah gradasi langit game, sebelum jejak pesawat & awan (keduanya tetap di depan), lalu
dunia menutupinya sendiri. Energi langit & benda langit sama dengan WorldState: cahaya yang menerangi dunia adalah
cahaya yang terlihat di langit.

## Kubah langit (`Dome`)
Langit game hanya dua warna (atas & bawah) yang sama ke segala arah. Kubah Iris dihitung **per arah pandang**:
- **Atmosfer bola** (`math/atmo`), mengikuti Hillaire 2020 (*A Scalable and Production Ready Sky and Atmosphere
  Rendering Technique*): transmisi ke matahari, hamburan Rayleigh + aerosol + ozon, dan hamburan multi. Bayangan Bumi
  ikut terhitung.
- **Yang terlihat**: siang biru pekat di atas dan pucat di horizon, langit terang di sisi matahari; sore kuning–jingga
  hanya di sisi matahari; senja jingga di barat dengan bayangan Bumi biru-abu & pita merah muda di timur; jam biru
  (ozon); malam bulan dengan langit dari hamburan cahaya bulan. Kabut menggeser ke langit merata. Awannya sendiri
  digambar `CLOUDS.md`; udara di bawah awan dihitung sebagai langit mendung CIE (atas 3× horizon) sebesar tutupannya.
- **Peta langit** 192 × 48 (azimut × elevasi, rapat di horizon) dihitung CPU dan dicicil 2 satuan per frame (satu peta
  ~40 frame). Peta baru dicampur bertahap, jadi senja berubah tanpa loncatan. Waktu/cuaca yang melompat (tidur, ganti
  paksa) dihitung sekaligus. GPU hanya membaca satu tekstur RGBA16F.
- **Energi**: peta dinormalkan (integral kosinus belahan langit = 1), lalu dikali cahaya langit cerah WorldState. Cahaya
  langit saat berawan sebagian lebih besar dari itu karena sisi awan memantulkan matahari; warnanya = campuran keduanya.
- Satu peta dipakai semua:
  - **kabut & tepi jarak pandang**: udara yang jauh memakai langit di arah itu. Gedung, bukit & ujung jarak pandang
    menyatu dengan langit di belakangnya (dulu: satu warna kabut ke segala arah);
  - **pantulan** air, kaca, mobil & genangan: langit di arah pantul (makin kasar makin merata);
  - **cahaya langit di dinding**: sisi yang menghadap langit terang menerima lebih banyak & lebih hangat;
  - **timecyc**: warna langit & kabut game (partikel, sprite, awan) = rata-rata azimut peta.
- Bobotnya = 1 − bobot nilai asli timecyc: di terowongan & extra colour misi kembali ke langit & kabut game. Menyelam: tetap langit
  Iris (`WATER.md`).
  Interior: tidak dihitung.
- Log: `[langit] peta langit: ... CPU rata ... ms/frame`.

## Benda langit game dimatikan (data game)
Iris tidak menimpa kode dengan lompatan ke stub. Cabang bersyarat game sendiri dijadikan tanpa syarat, yaitu jalur
"tidak digambar" milik game. Letak cabangnya dicari dari pola instruksi di fungsi itu (bukan alamat tetap), dan tiap
kata dicek dulu:

| benda | fungsi | pola | jadi |
|---|---|---|---|
| bulan | `CClouds::Render` | `cmp w9, #0xdb ; b.gt` (bulan terlalu redup) | `b` |
| bintang (11 + bintang besar) | `CClouds::Render` | `cmp w9, #0x10 ; b.lo` (jam 6..21) | `b` |
| corona & lens flare matahari | `CCoronas::DoSunAndMoon` | `fcmp s0, s1 ; b.le` | `b` (posisi layar tetap dihitung) |

Kalau pola tidak ditemukan (versi game lain / mod lain), benda game itu tetap dan log menyebutnya. Deteksi
MovingMoon/StarrySkies dibuang: hanya JPatch & CheatMenu yang didukung.

## Proyeksi
Arah benda langit diproyeksikan dengan kamera RenderWare dunia (`game/camera`: sumbu + view window). Ini sama dengan
rekonstruksi posisi di pass deferred (`shader/sky_view.glsl`). Offset kamera tetap dan `FlipY` dibuang.

## Matahari (`Sun`)
- **Piringan**: jari-jari sudut 0,2666° dengan penggelapan tepi `I(μ) = 1 − 0,6(1 − μ)`. Energinya = iradiansi
  matahari WorldState, yang sudah mengalami ekstingsi atmosfer & awan: `L = E / (π r² · 0,8) · I(μ)`.
- **HDR**: pusat piringan ~10⁵ kali langit, jadi silau & bloom muncul sendiri dari energi, bukan dari sprite.
- **Batas piringan & sunclip.** Di RT, piringan dibatasi 0,001 (pre-exposed), karena benda game beralpha tekstur
  sedikit di bawah 1 akan meneruskan matahari. Tahap post `hdr_sunclip` lalu menambah seluruh energi piringan hanya di
  piksel yang:
  - kedalamannya langit, dan
  - masih tembus menurut **transmisi lapisan** G-buffer (`DEFERRED.md`). Pass langit menulis transmisi 1 di seluruh
    langit. Tiap lapisan yang digambar sesudahnya mengalikannya dengan faktor tujuan blending game: awan & asap
    tipis meredupkan, sprite aditif tidak menutupi, benda tanpa blending menutup penuh. Di bawah 20 % dianggap padat.

  Batas ini hanya dipakai kalau sunclip siap. Tanpa sunclip, piringan digambar utuh. Tanpa G-buffer, piksel langit
  tembus penuh.
- **Kenapa bukan alpha RT.** Sampai SA Core Patch 1.47.0 tanda tembusnya alpha RT (pass langit menulis 0). Di HP,
  alpha RT di matahari selalu 1 saat sunclip (log 1.12.9–1.43.5: `alpha min 1.000 -> tembus 0%`), karena sprite
  aditif game ikut menambah alpha. Akibatnya piringan tidak pernah tampak, hanya silaunya. Alpha RT tidak dipakai
  lagi, juga untuk silau & aureol di resolve. Log `[langit] diagnosa matahari` (4 kali, tiap 600 frame sunclip) mencatat alpha RT dan transmisi lapisan di
  pusat matahari.
- **Aureol aerosol** (`SunAureole`, di resolve, hanya piksel langit): hamburan ke depan oleh debu/kabut,
  `L/E = ω·min(τM·m, 0.8)·f·g(θ)/N`, dengan `g = exp(−θ²/θM²)/(θ² + θ0²)` (θ0 0,5°, θM 12°). τM = kedalaman optik
  aerosol kolom WorldState, m = massa udara matahari. Makin berkabut makin lebar & terang; pagi/sore jingga karena E
  sudah teredam. Ini puncak sempit yang tidak tertangkap peta langit; cahaya aerosol yang lebar ada di kubah.
- **Optik kamera** (`[HDR]`, energi = E × bagian piringan yang terlihat):
  - **Silau** (`SunGlare`): PSF ekor 1/θ² (Spencer 1995), `L(θ) = fG·E / (2π·ln(θmax/θ₀)) / (θ² + θ₀²)`.
  - **Starburst** (`Starburst`, `ApertureBlades`): jari difraksi bilah, total energi `fS·E`.
  - **Hantu lensa** (`LensFlare`, `LensReflect`): pantulan ganda dua permukaan, gambar bukaan segienam, fluks `R²·E`.
    Starburst & hantu bawaan mati (artefak kamera, bukan yang dilihat mata) dan memakai vignetting mekanis 3°–15°.
- Corona & `RenderSunReflection` game dimatikan, jadi hanya ada satu matahari.

## Bulan (`Moon`)
- **Posisi & fase** dari WorldState. Piringan diterangi **arah matahari sungguhan**, jadi sisi terang selalu menghadap
  matahari dan fase muncul sendiri.
- **Pantulan Lommel-Seeliger** (regolit: piringan tampak rata).
- **Wajah bulan**: peta maria dari koordinat selenografis (Procellarum, Imbrium, Serenitatis, Tranquillitatis,
  Crisium, …, Tycho/Copernicus). Utara bulan menghadap kutub utara langit, jadi wajahnya berputar sepanjang malam.
- **Energi**: jumlah cahaya piringan = iradiansi bulan WorldState. `MoonScale` memperbesar piringan tanpa mengubah
  kecerahan permukaan. Rata-rata bentuk piringan di-cache dan dihitung ulang kalau arah matahari bergeser > 0,06°.
- **Adaptasi lokal mata** (`MoonAdaptLuminance`): malam hari bagian terang dibawa ke luminans target supaya maria
  terlihat. 0 = kamera murni.

## Bintang (`Stars`)
- **Katalog**: Yale Bright Star Catalog (BSC5, J2000, domain publik), 9096 bintang tertanam di `.so`
  (`tools/gen_stars.py`).
- **Posisi**: waktu sideris lokal dari jam & hari game dan lintang `[World]`. Polaris diam di utara, langit berputar
  15°/jam, dan rasi bergeser ±4 menit per hari.
- **Kecerahan**: `E = 2,54·10⁻⁶ × 10^(−0,4·m)` lux per bintang, dibagi sudut ruang piksel, × exposure. Warnanya dari
  suhu (benda hitam).
- **Ekstingsi**: kedalaman optik WorldState × massa udara, kabut dekat tanah, lalu transmisi awan di arah bintang itu.
- **Titik**: Gaussian bertotal energi = iluminansi bintang, σ = `StarSize` piksel. Sintilasi lebih kuat dekat
  horizon (`Twinkle`). Bintang di balik piringan bulan disembunyikan.

## Pengaturan `[SkyObjects]`
<!-- kunci SkyObjects -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Enabled` | 1 | 0/1 | kubah langit, matahari, bulan & bintang fisika menggantikan milik game. 0 = semuanya asli game |
| `Dome` | 1 | 0/1 | warna langit dihitung per arah pandang (hamburan multi, ozon, bayangan Bumi): sisi matahari lebih terang, senja jingga di barat & pita merah muda di timur; kabut jauh & tepi jarak pandang menyatu dengan langit di arah itu. 0 = gradasi dua warna & warna kabut game |
| `Sun` | 1 | 0/1 | piringan 0.53 derajat dari WorldState (energi = cahaya yang menerangi dunia); silau & bloom muncul dari energinya. Corona & lens flare sprite matahari game tidak didaftarkan |
| `SunAureole` | 1 | 0..3 | debu/kabut di udara menghamburkan cahaya matahari ke depan -> langit di sekitar matahari jauh lebih terang (makin berkabut makin lebar & terang, pagi/sore jingga). Ada apa pun arah kamera (resolve HDR). 1 = fisika |
| `Moon` | 1 | 0/1 | posisi & fase WorldState, diterangi matahari sungguhan, peta maria; energi = cahaya bulan dunia |
| `MoonScale` | 2.5 | 1..6 | ukuran piringan bulan relatif ukuran nyata (0.52 derajat); kecerahan permukaan tetap |
| `MoonAdaptLuminance` | 0.8 | 0..2 | adaptasi lokal mata: luminans bagian terang bulan di malam hari (0 = kamera murni, bulan putih rata) |
| `Stars` | 1 | 0/1 | Yale Bright Star Catalog, berputar menurut jam & hari game dan lintang [World] |
| `StarSize` | 0.55 | 0.3..2 | sigma titik bintang (piksel layar) |
| `StarLimitMag` | 6.5 | 3..8 | magnitudo bintang terlemah yang digambar (6.5 = batas mata di langit gelap) |
| `StarBrightness` | 1 | 0.2..5 | pengali kecerahan bintang (1 = fisika) |
| `Twinkle` | 0.25 | 0..1 | kekuatan kedip (sintilasi) di dekat horizon |
<!-- /kunci -->

## Log
```
[langit] matahari fisika siap (piringan 0.53 derajat, aureol tidak)
[langit] piringan matahari: di RT HDR dibatasi 0.001 (pre-exposed), seluruh energi ditambah hanya di piksel langit ...
[langit] bulan siap (2.50 x ukuran nyata)
[langit] bintang siap: 8404 bintang sampai magnitudo 6.5
[game] langit: bulan game tidak digambar (cabang +0x... dijadikan tanpa syarat)
[langit] optik matahari: aureol aerosol k ... (x1.00), E ... pre-exposed
```
