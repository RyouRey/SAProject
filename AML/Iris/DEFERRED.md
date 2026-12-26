# Deferred — cahaya sekali per piksel layar

Di Iris deferred adalah inti, bukan pilihan (`[Graphics] Deferred` dibuang). Cahaya langsung matahari & bulan,
bayangan cascade, contact shadow, lampu titik & sorot dengan bayangan kubus, sinar SSR, dan AO frame ini dihitung **sekali per
piksel layar**. Sebelumnya semua itu dihitung di tiap lapisan benda yang digambar lalu tertimpa (overdraw). Rumusnya
sama dengan shader forward: keduanya memakai fungsi `physics.glsl` yang sama.

Dunia memakai forward hanya kalau perangkat tidak mampu: kurang dari 5 draw buffer, atau tidak ada `glColorMaski` /
`glBlendFuncSeparatei` (GLES 3.2). Mali-G57 punya 8 draw buffer.

## Kenapa
Di HP, dunia GPU mencapai 150–190 ms per frame dengan ±13 ribu draw per frame (log SA Core Patch 1.44.0). Di forward,
setiap fragmen benda padat menghitung bayangan dan sampai 32 lampu titik, termasuk fragmen yang kemudian ditimpa
benda di depannya. Deferred memindahkan bagian mahal itu ke satu pass layar penuh, jadi biayanya sebanding jumlah
piksel, bukan jumlah lapisan.

## G-buffer
Shader dunia fisika tetap menghitung yang murah, yaitu:
- cahaya langit & tanah;
- pantulan lingkungan & probe (sinar SSR: di `hdr_deferred`, sejak 1.9.1);
- prelight, emisif, kaca & ruangan palsu;
- udara dan kabut.

Hasilnya ditulis ke 4 target tambahan RT dunia:

| target | format | isi |
|---|---|---|
| 0 | RT dunia (RGBA16F) | lapisan forward + kabut tepi |
| 1 | RGBA16F | rgb = radiansi forward lain − cahaya sekitar; a = transmisi lapisan di atasnya |
| 2 | R11G11B10F | cahaya sekitar yang ikut AO (dibulatkan `physRound11`; sisanya masuk target 1, jadi jumlahnya tetap) |
| 3 | RGBA8 | rgb = albedo sRGB (logam/kaca: F0 berwarna); a = visibilitas matahari tanpa peta |
| 4 | RGBA16F | xy = normal oktahedral; zw = kekasaran 10 bit, oklusi data game 10 bit, F0 784 tingkat, penanda daun & logam (`physSurfPack`; z = 0: bukan permukaan deferred) |

Total **256 bit per piksel** (sejak 1.9.3; sebelumnya 288). Di Mali Valhall petak 16×16 hanya dipakai sampai 256 bit warna per
piksel. Normal sengaja tidak dipadatkan: normal 10 bit menggeser pantulan SSR & kilau cat mobil. Kalau driver menolak
R11G11B10F, target 2 kembali ke RGBA16F (288 bit).

`hdr_deferred` berjalan sebagai adegan HDR sebelum tahap post (`HDR.md`). Pass ini membaca G-buffer + kedalaman frame
ini, lalu menyusun posisi dunia dari kedalaman & sumbu kamera dunia (`game/camera`, sama dengan pass langit). Setelah
itu:
```
vis   = visibilitas x bayangan cascade x (1 - contact)
A     = A + keyakinan x (BRDF x SSR x oklusi x transmisi udara - bagian pantulan A)     (hanya piksel yang kena SSR)
D     = E + A + transmisi udara x (difus & GGX matahari/bulan x vis + lampu titik & bayangan kubus)
D     = max(D - A x k_AO, 2% D)                        (AO frame ini, pantulan berulang)
hasil = target0 + T x warna(D)                         (ruang warna sRGB diperluas = sama dengan blending game)
```

`vis` hanya dihitung kalau ada cahaya langsung yang bisa dibayangi (sejak 1.9.2). Kalau cahaya matahari **dan** bulan ke
permukaan itu tepat nol, atau visibilitas data gamenya nol, bayangan awan, cascade & contact shadow dilewati; contact shadow
juga dilewati kalau cascade sudah gelap total. Hasilnya sama bit demi bit. Daun selalu dihitung selama ada matahari/bulan.

## Benda tembus & blending game
Blending game terjadi di ruang warna layar. Selama dunia digambar, Iris memegang blok **`CoreMode`** (UBO binding 13,
tiga buffer kecil yang diganti dengan `glBindBufferBase`):
- **mode 1**: RT dunia, blending mati. Permukaan fisika (bangunan, objek, ped, kendaraan tidak tembus) menulis
  G-buffer.
- **mode 2**: RT dunia, blending nyala, jadi forward penuh.
  - Target 2–4 dikunci (`glColorMaski`).
  - Target 1 hanya menulis alpha, dengan fungsi `(0, 0, 0, faktor tujuan game)`. Hasilnya, alpha target 1 = transmisi
    T semua lapisan tembus di atas permukaan deferred.
- **mode 0**: FBO lain (pantulan, peta, pass Iris), forward biasa.

**Tanda lapisan** (`MarkLayers`): tepat sebelum air game, alpha target 0 dikosongkan ke 1. Sesudahnya setiap lapisan tembus juga
mengalikan alpha itu, dan benda padat menulis 1. Jadi alpha target 0 = transmisi lapisan **sesudah** air, dan alpha target 1 =
transmisi semua lapisan. Tahap air (`WATER.md`) memakai keduanya untuk menaruh air di urutan yang benar. Alpha adegan HDR
= 1 di permukaan deferred, 0 di langit atau tanpa dasar.

Keadaan blending game dibaca dari hook slot GOT libGTASA: `glEnable`/`glDisable` (GL_BLEND), `glBlendFunc`,
`glBlendFuncSeparate`, `glColorMask`, `glBindFramebuffer`, dan `glClear`. Yang wajib hanya `glEnable`, `glDisable`,
`glBlendFunc`, dan `glBindFramebuffer`. Fungsi yang tidak diimpor libGTASA tidak pernah dipanggil game, jadi tidak perlu
di-hook: libGTASA 2.10 tidak mengimpor `glColorMask`, jadi mask warna game selalu terbuka. Sampai Iris 1.0.1 ketujuhnya
wajib, sehingga di HP deferred (dan kedalaman frame) tidak pernah aktif. Kedalaman frame sekarang disalin walau hook
deferred gagal. Clear warna game di RT dunia ikut
mengosongkan target 1–4. Panggilan per target hanya dikirim kalau berubah.

Yang tetap forward:
- air cadangan (cermin; air dunia disusun di tahap HDR, `WATER.md`), efek, generik, tanpa tekstur, pantulan, langit;
- bangunan dengan peta pantulan bawaan (`IRIS_P_ENVTEX1`);
- kendaraan dengan alpha < 0,995;
- semua yang digambar dengan blending.

## Kedalaman & kamera frame
Kedalaman dunia (renderbuffer game, DEPTH24 di Mali) disalin ke tekstur berformat sama tiap frame, sebelum post-effect
game. Bidang dekat yang dipakai dunia dibaca ulang setelah dunia digambar, karena `RenderScene` menaikkannya dulu
(`n += (far − near) / 16384`). Baling-baling, rotor & kaca kendaraan tidak menulis kedalaman, supaya yang di baliknya tetap
benar. Fitur lain memakai kedalaman & kamera ini: AO, contact shadow, SSR, sinar matahari,
dan sunclip. Sunclip, silau & aureol matahari juga memakai alpha target 1 (transmisi lapisan) di piksel langit: pass langit menulis 1 di seluruh
langit, lalu blending game menguranginya seperti di atas permukaan deferred (`SKY.md`).

## Selisih kecil yang diterima
- Geser bayangan memakai normal akhir (basah / relief mikro).
- Pantulan berulang AO memakai albedo akhir.
- Blending kali warna (`DST_COLOR`) tidak terwakili transmisi (dihitung di log).
- Penyimpanan RGBA16F & albedo 8 bit membuat beda maks ±0,001 dibanding forward (uji host, sebelum 1.9.3).
- Cahaya sekitar R11G11B10F: beda hanya di bagian yang diredam AO atau diganti SSR (lihat DESIGN.md 1.9.3).

## Log
```
[gbuffer] hook GOT glEnable/glDisable/glBlendFunc(Separate)/glColorMask/glBindFramebuffer/glClear terpasang; ...
[gbuffer] GL: 8 draw buffer, glColorMaski & glBlendFuncSeparatei ada -> deferred dipakai
[gbuffer] UBO CoreMode (binding 13) siap untuk konteks #1
[gbuffer] kedalaman dunia: FBO 44 1612x720 DEPTH24 (24 bit, stensil 8) -> salinan per frame
[gbuffer] RT dunia FBO 44 + G-buffer (radiansi forward RGBA16F, cahaya sekitar R11G11B10F, albedo RGBA8, normal & permukaan RGBA16F) 1612x720, 256 bit per piksel
[gbuffer] cahaya deferred: matahari/bulan + bayangan + lampu titik + AO + SSR sekali per piksel (1612x720) ...
[gbuffer] 18000 frame dunia deferred, 18000 adegan dari cahaya deferred, 18000 salinan kedalaman, ... ganti mode, ...
```
Kalau ada yang gagal, dunia kembali forward dengan alasannya di log, misalnya:
- `[gbuffer] GL tidak mendukung ...`
- `[gbuffer] hdr_deferred gagal compile/link ...`
- `[gbuffer] GAGAL: G-buffer ... ditolak driver`

Di `[Debug] GpuTimer=1` pass ini muncul sebagai segmen `cahaya deferred & adegan`. Di `GpuTimer=2`, biaya
bayangan, lampu, kubus, dan SSR di dalamnya diukur lewat lapisan UBO (`GPU.md`).
