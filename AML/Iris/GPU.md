# Profil GPU — `[Debug]` (`core/gpuprof`, `feature/gpulog`)

Alat ukur untuk mencari efek yang berat. Bawaannya mati dan tidak memasang apa pun.

**Tanpa query GPU.** Di Mali-G57 r32p1, `glGetQueryObjectuiv(GL_QUERY_RESULT_AVAILABLE)` membuat driver crash (SA Core
Patch 1.43.0–1.43.3).

- **`GpuTimer=1` (per efek).** Tiap 5 detik ada satu frame sampel:
  - `glFinish` di awal frame mengosongkan pipa GPU;
  - `glFinish` di tiap batas efek: waktu di dalamnya = kerja GPU efek yang baru selesai.
  
  Penanda hanya di batas render pass (efek tanpa batas pass ikut "dunia"):
  - pass Iris dengan FBO sendiri: peta cascade, kubus lampu, AO, exposure, cahaya deferred, tiap tahap post HDR,
    resolve, FXAA;
  - pantulan game (env map);
  - awal post-effect game.
  
  Baris `[GPU] per efek`: urut terberat, % dari total, dan pass/frame untuk bayangan, kubus & pantulan.
- **`GpuTimer=2` (+ rincian dunia).** Sampel tiap 2 detik, dan frame berikutnya digambar **tanpa satu fitur shader**,
  bergiliran. Biaya fitur = GPU shading (dunia + cahaya deferred) frame biasa − frame tanpa fitur. Fiturnya dimatikan
  lewat lapisan di UBO modul, dari sesudah swap sampai sebelum swap berikutnya (isi CPU tetap utuh):

  | fitur | lapisan |
  |---|---|
  | bayangan matahari/bulan di shader | CoreShadow `csParams.y` = 0 |
  | SSR (penelusuran sinar) | CoreSSR `ssCam.w` = 0 (probe tetap) |
  | lampu titik (semua) | CoreLights jumlah 0 |
  | bayangan kubus lampu di shader | CoreLights indeks kubus −1 |

  Frame tanpa fitur tampil, jadi layar berkedip 1 frame tiap 2 detik. Fitur yang sedang tidak dipakai (malam tanpa
  bayangan, tanpa lampu) dilewati dan ditulis "tidak dipakai saat ini".
- Frame sampel lebih lambat (pipa dikosongkan).

## Isi lama buffer (`pass::Discard`)
GPU tile (Mali) memuat isi lama target dari memori ke petak setiap target dipasang lagi, kecuali dikosongkan atau dibuang.
Pass Iris yang menimpa SELURUH targetnya membuang isi lama dulu dengan `glInvalidateFramebuffer` (sejak 1.9.4): adegan
deferred, salinan adegan & kedalaman, AO, pengukur exposure, peta SSR & probe, sinar matahari, rantai bloom & starburst,
petak & riwayat awan, berkas air, resolve, dan FXAA. Resolve & FXAA hanya kalau viewport = seluruh RT dunia.
**Tidak** dibuang: kedalaman RT game (mungkin masih dipakai game), pass ber-scissor (air, piringan matahari), dan target 1
G-buffer (transmisi lapisan dibaca tahap berikutnya). Aturan untuk pass baru ada di `core/pass.h`.

<!-- kunci Debug -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `GpuTimer` | 0 | 0..2 | 0 = mati. 1 = tiap 5 detik satu frame diukur: waktu GPU tiap efek ditulis ke log (baris [GPU]). 2 = tiap 2 detik + biaya tiap fitur shader; layar berkedip 1 frame tiap 2 detik |
| `LogInterval` | 30 | 5..3600 | hanya kalau GpuTimer menyala |
<!-- /kunci -->
