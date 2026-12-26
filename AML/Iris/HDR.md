# HDR — render target float, bloom, optik kamera & mata

Dunia digambar ke render target **float**. Kurva layar dipasang sekali di akhir, sebelum post-effect game & HUD.
Cahaya yang sangat terang (kilau matahari di kaca, lampu malam) tidak terpotong di putih dan bisa berpendar seperti di
lensa/mata. Di Iris HDR adalah inti (`[HDR] Enabled` dibuang). `[HDR]` hanya berisi efek kamera & mata.

## Render target dunia (data game)
Dunia game digambar ke `backTarget` game (`EmuRenderTarget` dari `emu_SetAltRenderTarget`). FBO objek dibaca dari
kode `RQ_Command_rqTargetSelect` (`ldr w1, [xT, #off] ; bl glBindFramebuffer`, di 2.10 offset 0x20), bukan ditebak
dari FBO yang aktif di frame lalu. `NoRenderTarget` berarti dunia langsung ke layar, jadi tanpa HDR.

Isi tekstur warna RT diganti ke format float di nama tekstur yang sama. Dengan begitu FBO, post-effect, dan flush ke
layar game tetap memakai objek yang sama. Urutan formatnya:
1. RGBA16F;
2. cadangan R11F_G11F_B10F;
3. kalau keduanya gagal, tekstur *immutable*, atau FBO tidak lengkap: format semula dikembalikan dan frame itu 8 bit.

Blok `CoreFrame` (binding 10) memberi tahu shader apakah frame ini HDR.

## Alur per frame
| thread | titik | kerja |
|---|---|---|
| game | awal `RenderScene` dunia utama | pass adegan: RT → float, G-buffer dipasang (`DEFERRED.md`) |
| render | dunia digambar | shader fisika menulis nilai sebelum kurva. Shader non-fisika (efek, partikel, corona) membalik warna layarnya ke nilai sebelum kurva |
| game | sebelum `CPostEffects::MobileRender` | kedalaman frame, AO, pengukur exposure, lalu pass post |
| render | pass post | 1. adegan: cahaya deferred (`hdr_deferred`), 2. tahap post berurutan, 3. resolve ke RT: kurva layar `physShoulder` → sRGB → dither, 4. setelah resolve: FXAA (`[AntiAliasing]`) |

Tahap post (urutan tetap):
1. air: dasar terbiaskan, serapan & pantulan, atau pandangan di dalam air (`[Water]`, `WATER.md`). Menyelam: tahap 2–4 dilewati;
2. sinar matahari volumetrik (`[Shadows] GodRays`, `SHADOW.md`);
3. optik matahari & sunclip (`[SkyObjects]`, `SKY.md`);
4. awan per piksel di dekat lapisan awan (`[Clouds] FlyThrough`, `CLOUDS.md`);
5. peta pantulan SSR (`SSR.md`): ditangkap dari adegan yang sudah memuat air & piringan matahari;
6. bloom, starburst, lensa, penglihatan malam, vignetting (`[HDR]`, di bawah).

## Bloom
Hamburan di lensa/mata menyebarkan sebagian kecil `s` cahaya setiap titik ke sekitarnya dengan ekor panjang. Bloom
dihitung sebagai jumlah blur Gauss yang makin lebar: `B₀ = Σ (1−r) rⁱ Gᵢ ⊗ x` (rantai `hdr_down` 4×4 lalu `hdr_up`
tenda 3×3), dengan total bobot 1. Di resolve: `x' = (1−s)·x + s·B`.
- **Energi tetap.** Bidang rata tidak berubah sama sekali; hanya titik yang jauh lebih terang dari sekitarnya yang
  berpendar. Tidak ada ambang buatan.
- **Matahari tidak dihitung dua kali.** Texel > 512 (pre-exposed) dipotong di tingkat pertama. Hamburan lensa matahari
  dihitung analitik (silau, `SKY.md`).
- Rantai disimpan /64, jadi matahari HDR ~10⁵ muat di half float.

## Starburst semua sumber terang (`Starburst` > 0, butuh `Bloom=1`)
Difraksi tepi bilah lurus memindahkan bagian `fS` cahaya setiap titik ke garis yang tegak lurus bilah: N bilah genap
memberi N jari, ganjil memberi 2N. `hdr_streak` (¼ resolusi) memakai tingkat 0–4 rantai bloom. Tingkat L memberi
potongan jari t = k·2^L texel (k = 3..12, bobot 1/k²), jadi di garis tengah ~1/t². Resolve:
`x = (1−fS)·x + fS·S`. Bawaannya 0, karena jari bukaan adalah artefak kamera, bukan yang dilihat mata.

## Penglihatan malam / efek Purkinje (`Purkinje=1`)
Di bawah beberapa cd/m² sel batang ikut melihat (mesopik), dan di bawah ~0,001 cd/m² hanya batang (skotopik).
Akibatnya warna pudar, merah menggelap, biru menerang, dan sisa gambar abu-abu kebiruan. Di resolve, per piksel:
1. **Luminans mutlak** = nilai RT × `1 / (exposure WorldState × 2^EvComp)`.
2. **Luminans skotopik** `Ys = Y·(1,33·(1 + (Y+Z)/X) − 1,68)` (Larson, Rushmeier & Piatko 1997).
3. **Bagian batang** `s = 0,04 / (0,04 + Ys)` (Durand & Dorsey 2000).
4. **Warna batang** = `Ys/2,573 × biru(x = y = 0,25)` (Jensen dkk. 2000). Permukaan putih/abu-abu tetap seterang
   aslinya.
5. **Hasil** `mix(x, warna batang, s)`.

Lampu & yang diteranginya tetap berwarna; yang hanya kena cahaya bulan/langit malam memudar. Efek ini mati di
interior.

## Vignetting alami cos⁴ (`Vignetting`)
Iradiansi di bidang gambar untuk radiansi L di sudut θ dari sumbu optik = L·cos⁴θ. Di resolve:
`x *= (1/(1+r²))^(2·Vignetting)`, dengan r = posisi di bidang singgung dari view window kamera dunia frame ini.
Pusat gambar tidak berubah. Exposure diukur sebelum resolve, jadi tidak ikut menggelap.

## Lensa (`LensFlare`, `LensReflect`, `SunGlare`, `ApertureBlades`)
Masukan lensa untuk matahari (silau PSF 1/θ², hantu pantulan ganda, bilah bukaan) diisi tahap optik matahari dan
dipasang di resolve. Rumus & energinya ada di `SKY.md`. `SunAureole` (aureol aerosol) ada di `[SkyObjects]`.

## Pengaturan `[HDR]`
<!-- kunci HDR -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Bloom` | 1 | 0/1 | sebagian kecil cahaya tersebar di lensa/mata (lampu malam, kilau matahari di kaca & cat mobil); hemat energi: bidang rata tidak berubah |
| `BloomStrength` | 0.04 | 0..0.5 | bagian cahaya yang tersebar (0.04 = 4%) |
| `BloomRadius` | 0.65 | 0..0.95 | 0..0.95: makin besar, pendar makin lebar |
| `BloomLevels` | 6 | 2..8 | tingkat setengah-resolusi (2..8) |
| `Starburst` | 0 | 0..0.01 | bagian cahaya yang didifraksikan tepi bilah bukaan menjadi jari-jari cahaya, untuk SEMUA sumber terang (lampu jalan, lampu mobil, pantulan matahari). 0 = mati; kamera nyata ~0.001. Lampu selain matahari butuh Bloom=1 |
| `ApertureBlades` | 6 | 3..12 | genap N -> N jari, ganjil N -> 2N jari; juga bentuk hantu lens flare |
| `LensFlare` | 0 | 0..1 | hantu pantulan ganda dua permukaan lensa = gambar bukaan segienam, fluks R^2 E. 0 = mati |
| `LensReflect` | 0.5 | 0..4 | 0.3-0.5 lapisan multi modern, 1-2 kamera HP/lapisan tunggal, 4 tanpa lapisan |
| `SunGlare` | 0.01 | 0..0.1 | veiling glare: bagian cahaya matahari yang dihamburkan lensa ke ekor PSF 1/sudut^2 (0.01 = 1%, lensa bagus), menimpa seluruh gambar selama piringan terlihat |
| `Purkinje` | 1 | 0/1 | efek Purkinje: di bawah ~3 cd/m2 batang retina mengambil alih -> warna memudar, merah menggelap & biru menerang; di bawah ~0.01 cd/m2 hampir abu-abu kebiruan. Dari luminans mutlak tiap piksel (lampu terang tetap berwarna). Interior tidak (cahaya game) |
| `Vignetting` | 1 | 0..1 | cos^4: tepi & sudut gambar lebih gelap karena cahaya masuk bukaan dengan miring. 1 = fisika penuh, 0 = mati. Pusat gambar & exposure tidak berubah |
<!-- /kunci -->

## Log
```
[HDR] aktif: RT dunia float (backTarget game), resolve kurva layar sebelum post-effect game
[HDR] UBO CoreFrame (binding 10) siap untuk konteks #1
[HDR] render target dunia: FBO 44 tekstur 51 1612x720 RGB8 -> RGBA16F
[HDR] salinan adegan 1612x720 RGBA16F
[post] rantai bloom 6 tingkat dari 1612x720 (terkecil 25x11)
[post] bloom 4.0% (radius 0.65, 6 tingkat)
[HDR] 18000 frame dunia: 18000 dengan RT float, 18000 resolve (18000 adegan dari cahaya deferred) | RT RGBA16F
[post] 18000 frame: bloom ..., penglihatan malam ..., vignetting ...
```
Kalau RT tidak bisa diganti: `[HDR] tekstur RT ... tidak bisa diganti -> RT dunia tetap 8 bit`. Kalau dunia digambar
ke FBO lain: `[HDR] dunia digambar ke FBO ..., render target dunia game FBO ... -> frame ini 8 bit`.

## Biaya
RT 8 byte/piksel (sebelumnya 3–4), salinan + resolve resolusi penuh, dan rantai bloom kecil. Biaya per tahap terlihat
di `[Debug] GpuTimer=1`: segmen `resolve HDR & tonemap`, `bloom & lensa`, `optik matahari`, `sinar matahari`.

## Anti-aliasing (`[AntiAliasing]`)
FXAA (`aa_fxaa.fragment`) setelah resolve HDR (nilai layar 0..1), sebelum post-effect game & HUD.
RT disalin ke salinan adegan HDR (yang tidak dipakai lagi frame itu), lalu FXAA menulis kembali ke RT. Urutannya:
1. kontras luma 3×3 di bawah ambang → piksel tidak disentuh;
2. arah tepi dicari;
3. tepi ditelusuri sampai 12 langkah;
4. satu sampel bilinear digeser tegak lurus tepi.

Bidang rata tidak berubah.

<!-- kunci AntiAliasing -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `FXAA` | 1 | 0/1 | 1 = tepi dihaluskan setelah tone mapping. 0 = mati |
<!-- /kunci -->
