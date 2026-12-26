# AO — oklusi cahaya tidak langsung (GTAO)

Cahaya langit dan pantulan tanah datang dari seluruh setengah bola di atas permukaan. Di sudut dinding, kolong mobil,
sela gedung, dan kaki ped sebagian setengah bola itu tertutup, jadi cahaya sekitar yang sampai lebih sedikit. Iris
mengukurnya dari kedalaman layar **frame ini** dengan *ground-truth ambient occlusion* (Jimenez, Wu, Pesce, Jarabo
2016; implementasi mengikuti XeGTAO).

**Yang diredam hanya cahaya tidak langsung**: iradiansi langit & tanah dan pantulan lingkungan. Matahari, bulan, dan
lampu tidak diredam, karena cahaya langsung sudah ditangani bayangan (`SHADOW.md`, `POINTLIGHTS.md`).

## Alur per frame (thread render)
1. Dunia digambar ke RT float + G-buffer (`DEFERRED.md`).
2. Kedalaman frame disalin (`core/gbuffer`). Di titik itu AO dihitung:
   - `gtao.fragment` dijalankan di ½ resolusi (`Resolution=2`).
   - `gtao_filter.fragment` menghaluskan 3×3 dengan peka kedalaman, lalu mencampur riwayat frame lalu.
   - Riwayat dipetakan ulang memakai kamera kedua frame. Saat potong kamera, riwayat dibuang.
3. Pass cahaya deferred memasang AO ke cahaya tidak langsung tiap piksel layar, sekali per piksel.

Tidak ada lagi jalur "peta frame lalu" (`SameFrame=0` di SA Core Patch). AO selalu dari frame yang sama, jadi tidak
ada daerah tanpa data di samping benda yang bergerak.

## Fisika
- **Integral per irisan.** Tiap irisan adalah bidang yang lewat arah pandang dan satu arah layar. Sudut horizon
  `h₁, h₂` dicari di kedua sisinya sejauh `Radius`. Visibilitas berbobot kosinus diintegralkan secara analitik:
  `a = ¼(−cos(2h₁−n) + cos n + 2h₁ sin n) + ¼(−cos(2h₂−n) + cos n + 2h₂ sin n)`.
  Permukaan datar tanpa penghalang bernilai tepat 1 dari sudut pandang mana pun.
- **Pantulan berulang** (Jimenez 2016): permukaan terang memantulkan cahaya ke sudutnya sendiri, jadi gelapnya
  berkurang menurut albedo.
- **Gabungan dengan oklusi data game** (prelight bangunan, cahaya tabrakan ped/kendaraan/objek) memakai `min`, karena
  keduanya memperkirakan bagian langit yang tertutup.
- **Batas jarak.** AO memudar ke nol di antara `FadeStart` dan `FadeEnd`, dan berhenti sendiri saat jari-jarinya di
  layar < 1 texel.

## Pengaturan `[AO]`
<!-- kunci AO -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Enabled` | 1 | 0/1 | GTAO: oklusi cahaya langit/tanah & pantulan lingkungan dari kedalaman layar frame ini (sudut, kolong mobil, sela gedung, kaki ped). Cahaya matahari/bulan & lampu tidak diredam. Hanya di luar ruangan |
| `Radius` | 1.5 | 0.2..5 | jari-jari pencarian penghalang di dunia (m) |
| `Directions` | 2 | 1..4 | irisan per piksel (1..4): lebih banyak = halus tapi berat |
| `Steps` | 4 | 1..8 | langkah per sisi irisan (1..8) |
| `Resolution` | 2 | 1..2 | 2 = setengah resolusi layar (disarankan di HP), 1 = penuh |
| `Strength` | 1 | 0.1..3 | pangkat hasil (1 = fisika, 2 = lebih pekat) |
| `Temporal` | 0.85 | 0..0.95 | bobot riwayat frame lalu (0 = mati, noise lebih terlihat) |
| `MaxPixels` | 48 | 4..128 | batas jari-jari di layar (texel peta AO) untuk benda sangat dekat kamera |
| `FadeStart` | 120 | 20..400 | AO mulai memudar ke nol (m) |
| `FadeEnd` | 200 | 25..500 | AO habis di jarak ini (m) |
<!-- /kunci -->

## Diagnosa
`[Shader] DebugView` (`SHADER.md`):
- **10** menampilkan nilai AO yang dipasang: putih = terbuka, hitam = tertutup.
- **11** menampilkan diagnosa: kekuningan = benda lebih tipis dari 1 texel peta, merah = tanpa data.

## Log
```
[AO] aktif: GTAO frame ini, jari-jari 1.50 m, 2 arah x 4 langkah, resolusi 1/2, temporal 0.85, kekuatan 1.00, pudar 120-200 m
[AO] kedalaman 1612x720 -> peta AO 806x360 RG16F
[AO] 18000 peta dihitung (17990 dengan riwayat temporal), 18000 dipakai pass cahaya deferred
```
Kalau driver menolak peta: `[AO] GAGAL: peta AO RG16F ... tidak lengkap` atau `[AO] shader GTAO tidak siap`. AO lalu
mati sendiri tanpa memengaruhi fitur lain.

## Batasan
- Interior memakai jalur cahaya game (timecyc asli), jadi AO layar tidak dipakai di dalam ruangan.
- Air, efek, dan langit tidak memakai AO.
- Hanya benda yang ada di layar yang bisa menutupi (sifat semua AO layar).
- Biaya di Mali-G57 MC2 (½ resolusi, 2×4): ±1,5–3 ms. Angka pastinya terlihat di `[Debug] GpuTimer=1`, baris
  `[GPU]` segmen `AO (GTAO)`.
