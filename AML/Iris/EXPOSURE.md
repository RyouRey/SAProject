# Exposure — dari luminans layar

Dasarnya **light meter insiden** WorldState. Meter ini mengukur iluminansi alami di tempat terbuka (matahari + langit,
plus lampu yang menyala malam hari): `EV100 = log2(E / 2,5)`. Kalau hanya ini yang dipakai, exposure di kolong
jembatan atau di bawah pohon besar tetap exposure siang terbuka. Karena itu Iris juga **mengukur apa yang terlihat**,
seperti light meter pantulan kamera dan seperti mata.

## Alur
| thread | titik | kerja |
|---|---|---|
| game | awal `RenderScene` dunia utama | tandai frame ini punya dunia 3D |
| game | sebelum `CPostEffects::MobileRender` | sisipkan pass ukur (tidak di interior: interior memakai cahaya game asli) |
| render | pass ukur | RT dunia float (sebelum resolve HDR) disalin ke 256×128 (LINEAR), lalu `exposure_meter.fragment`, lalu mipmap sampai 1×1, lalu dibaca ke PBO + fence |
| render | frame berikutnya | hasil diambil kalau GPU sudah selesai (`glClientWaitSync` tanpa menunggu), 1–3 frame kemudian |
| game | pembaruan WorldState | offset EV bergerak menuju EV layar, adaptasi waktu nyata |

## Fisika
- **Luminans mutlak.** Nilai RT pre-exposed dibagi exposure frame itu, jadi hasilnya cd/m² yang tidak bergantung pada
  exposure yang sedang dipakai. Karena itu tidak ada umpan balik yang berayun. RT dunia float, jadi sorotan terukur
  penuh tanpa terpotong.
- **Rata-rata logaritmik** (geometris): satu lampu sangat terang tidak menguasai hasil. Bobot tengah layar memakai
  Gauss σ 0,25 lebar layar (metering *center-weighted*).
- **Kalibrasi sama dengan light meter insiden.** Adegan berreflektansi rata-rata `Key` (0,18) di bawah iluminansi E
  punya `L = Key·E/π`, jadi `EV = log2(π L / (Key · 2,5))`. Jalan biasa di siang hari = offset ±0.
- **Offset dibatasi:** `EV = EV insiden + Weight × clamp(EV layar − EV insiden, −MaxBrighten, +MaxDarken)`.
- **Adaptasi mata asimetris** memakai waktu nyata, bukan waktu game. Ke tempat lebih terang cepat (`AdaptBright`),
  ke tempat lebih gelap lambat (`AdaptDark`). Tanpa hasil ukur baru (menu, interior), offset kembali ke 0 dengan laju
  yang sama.
- **Menyelam**: light meter insiden dikalikan cahaya yang tersisa di kedalaman kamera (`feature/water`), 80% dalam EV: mata
  menyesuaikan diri, tapi yang dalam tetap terasa gelap.
- Exposure akhir masuk ke WorldState (pre-exposure semua besaran cahaya di `CoreWorld`). Penglihatan malam
  (Purkinje, `HDR.md`) dan exposure lampu (`POINTLIGHTS.md`) memakai nilai yang sama.

## Pengaturan `[Exposure]`
<!-- kunci Exposure -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Metering` | 1 | 0/1 | exposure mengikuti luminans rata-rata layar (bobot tengah), bukan hanya cahaya di tempat pemain: kolong/terowongan perlahan terang, keluar ke tempat terang sempat silau |
| `Weight` | 0.75 | 0..1 | 0..1: seberapa jauh EV mengikuti layar (0 = light meter insiden saja) |
| `Key` | 0.18 | 0.05..0.5 | reflektansi rata-rata adegan untuk kalibrasi (0.18 = kartu abu-abu, sama dengan light meter insiden) |
| `MaxBrighten` | 2 | 0..5 | batas beda EV layar terhadap light meter insiden saat layar gelap (EV) |
| `MaxDarken` | 1.5 | 0..5 | batas beda EV layar terhadap light meter insiden saat layar terang (EV) |
| `AdaptBright` | 0.8 | 0.1..10 | waktu adaptasi ke tempat lebih terang (detik nyata, mata cepat) |
| `AdaptDark` | 4 | 0.1..20 | waktu adaptasi ke tempat lebih gelap (detik nyata, mata lambat) |
<!-- /kunci -->

Kalau siang terasa terlalu terang/gelap, turunkan `Weight` (mis. 0,5) atau ubah `Key` (lebih kecil = gambar lebih
gelap). Kompensasi exposure keseluruhan ada di `[Timecyc]` (`TIMECYC.md`).

## Log
```
[exposure] pengukur layar aktif: bobot 0.75, kunci 0.18, batas +2.0 / -1.5 EV, adaptasi terang 0.8 s / gelap 4.0 s
[exposure] warna dunia: FBO 44 1612x720 -> ukur 256x128, rata-rata log berbobot tengah
[exposure] 18000 frame, 17998 ukur (0 dilewati): layar 3120.5 cd/m2 (rata-rata log, EV 13.10), EV dipakai 13.35
```

## Batasan
Interior belum memakai cahaya fisika, jadi tidak diukur.
