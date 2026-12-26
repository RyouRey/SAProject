# SSR — pantulan layar & probe pantulan

Tanpa SSR, pantulan di genangan, jalan basah, kaca, cat mobil & air hanya berisi langit fisika. Dengan SSR, gedung,
mobil, pohon & lampu yang **terlihat di layar** ikut terpantul. Probe mengingat sekitar yang pernah terlihat untuk
arah di luar layar. Sisanya tetap langit fisika. SSR hanya mengganti *isi* radiansi lingkungan; energi pantulan tetap
dari BRDF (Fresnel, kekasaran).

## Peta pantulan (tahap post HDR frame N)
Peta diambil setelah cahaya deferred, sinar matahari & sunclip (piringan sudah di adegan), dan sebelum bloom & kurva
layar.
- Adegan + kedalaman frame (`DEFERRED.md`) disimpan ke peta **setengah resolusi RGBA16F** (`ssr_capture`):
  - rgb = radiansi linear pre-exposed (rata-rata 2×2);
  - a = kedalaman pandang (m), yang paling dekat dari 2×2 supaya benda tipis tidak hilang.
- Mip dibuat. Peta dipasang di **unit 7**.
- UBO **CoreSSR** (binding 12) berisi kamera, view window, exposure frame N, jarak, langkah, kekasaran, dan probe.

## Penelusuran sinar (frame N+1)
Untuk permukaan padat (bangunan, objek, ped, kendaraan) sinar ditelusuri **sekali per piksel layar** di pass cahaya deferred
(`hdr_deferred`, `DEFERRED.md`), jadi lapisan yang tertimpa benda lain tidak ikut dihitung. Kaca tembus, benda ber-blending,
dan air tetap menelusuri di shader masing-masing. Fungsinya sama: `physSSRTrace`.

Untuk permukaan dengan kekasaran ≤ `MaxRoughness`:
1. Sinar pantul R dilangkahkan secara kuadratik sampai `MaxDistance` m (rapat di dekat), dengan jitter per piksel.
2. Tiap langkah diproyeksikan ke **kamera frame N** (reproyeksi, jadi kamera boleh bergerak) dan dibandingkan dengan
   kedalaman peta.
3. Begitu sinar menembus permukaan layar, posisinya dicari dengan 5× bagi dua. Sinar diterima kalau masih kurang dari
   "tebal benda" (0,3 m + 5 % jarak) di belakangnya.
4. Warna = peta di titik kena, dengan mip sebanding lebar lobus pantul, × (exposure sekarang / exposure frame N).
5. **Keyakinan** dipudarkan di tepi layar, ujung sinar, kekasaran yang mendekati batas, dan sinar yang menghadap
   kamera. Di situ campuran kembali ke probe/langit.

Urutan lingkungan: langit fisika menurut arah (`SKY.md`) → probe → SSR. Di jalur deferred, shader benda menulis pantulan
langit/probe ke target 2; pass cahaya menggantinya sebesar keyakinan SSR: `A += k × (BRDF × SSR − (A − difus))`.

## Probe pantulan (`Probe=1`)
- Kubus 64 px per sisi, RGBA16F, 7 mip, di **unit 6**. Pusatnya posisi kamera saat probe dibuat.
  - rgb = radiansi mutlak / 1000 (tidak terpengaruh exposure saat diisi);
  - a = jarak dari pusat (0 = belum terisi).
- Tiap frame **satu sisi** diperbarui (`probe_update`, 6 frame = kubus penuh). Tiap texel adalah sinar dari pusat yang
  dilacak di peta SSR frame itu (24 langkah sampai 300 m + 5 bagi dua):
  - kena → warna & jarak;
  - sinar sampai langit → warna langit, jarak 1e4;
  - keluar layar → isi lama dipertahankan.
- Isinya disalin ke kubus dengan `glCopyImageSubData`, lalu mip dibuat ulang.
- Probe dibuat ulang (kosong) kalau kamera pindah > 40 m dari pusat atau masuk/keluar interior.
- Di shader: koreksi paralaks dengan jarak tersimpan, mip = kekasaran × 6, keyakinan memudar 40–80 m dari pusat.
  Dipakai untuk **semua** kekasaran (permukaan kasar memakai mip buram).

UBO CoreSSR, peta dummy (unit 7), dan kubus dummy (unit 6) ada sebelum draw pertama.

## Pengaturan `[SSR]`
<!-- kunci SSR -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Enabled` | 1 | 0/1 | genangan, jalan basah, kaca, cat mobil & air memantulkan gedung, mobil & lampu yang terlihat di layar (dari frame sebelumnya); di luar layar probe pantulan, lalu langit fisika |
| `MaxDistance` | 80 | 10..200 | jarak sinar pantul maks (m) |
| `Steps` | 20 | 4..32 | langkah sinar (4..32) + 5 bagi dua; lebih banyak = lebih tepat, lebih berat |
| `MaxRoughness` | 0.45 | 0.1..0.8 | permukaan lebih kasar: probe/langit saja (aspal kering & dinding tidak kena biaya SSR) |
| `Probe` | 1 | 0/1 | cubemap 64 px di sekitar kamera, diisi dari layar satu sisi per frame & mengingat yang pernah terlihat -> mobil, kaca & air memantulkan gedung di luar layar (belakang kamera). Dibuat ulang kalau kamera pindah > 40 m |
<!-- /kunci -->

- Menyelam: probe tidak diperbarui, jadi permukaan air dari bawah tetap memperlihatkan sekitar di atasnya.

## Batasan
- Hanya yang terlihat di layar frame sebelumnya: pantulan benda di belakang kamera = probe/langit.
- Terlambat satu frame (direproyeksi): benda yang bergerak cepat bisa sedikit tertinggal di pantulan.
- HUD & efek post game tidak ikut terpantul.
- Biaya ±25 sampel tekstur per piksel licin (jalan basah, genangan, kaca, mobil, air); permukaan kasar tidak kena.
  Biaya penelusuran (termasuk di pass cahaya deferred) terlihat di `[Debug] GpuTimer=2` (`SSR (penelusuran sinar)`), peta & probe di
  `GpuTimer=1` (`SSR (peta pantulan & probe)`).

## Log
```
[SSR] UBO CoreSSR (binding 12) & peta dummy (unit 7, probe unit 6) siap untuk konteks #1
[SSR] peta pantulan 806x360 (6 mip) dari adegan 1612x720 + kedalaman frame
[SSR] probe pantulan: kubus 64 px (7 mip) RGBA16F di unit 6, satu sisi per frame
[SSR] probe pantulan lengkap 6 sisi di (2486.3, -1665.2, 13.1)
```
