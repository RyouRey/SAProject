# Material per draw — flag IDE model + `materials.dat`

Shader fisika memakai material per draw, bukan satu set angka per kategori. Contohnya: jalan jadi aspal kasar yang
menyerap air hujan, jendela jadi kaca licin, seng jadi logam, daun tembus cahaya.

## Sumber material (urutan)
1. **Data game dulu: flag IDE model** (`game/entity` lewat vtable atomik).
   - Model berflag kaca (kode/artis) → kaca untuk seluruh model.
   - Pohon & palem → daun untuk tekstur yang tidak punya aturan. Kulit batang yang punya aturan tetap kayu.
   - Daun yang normalnya dari kamera memakai flag texdb `camnorm` game (bit flag shader `CAMNORMAL`), bukan tebakan.
2. **`materials.dat`** untuk sisanya: nama tekstur RenderWare → jenis & angka.
3. Tekstur tanpa aturan memakai atribut "tanpa material", jadi shader memakai angka kategori.

## File `materials.dat`
- Lokasi di HP: `files/Iris_shader/materials.dat`. Contoh lengkapnya ada di paket:
  `data/materials.dat`.
- Kalau file **tidak ada**, salinan bawaan di `libIris.so` dipakai (isinya sama dengan `data/materials.dat`). Kalau
  file **ada**, hanya file itu yang dipakai.
- Format per baris: `pola  jenis  [kekasaran  [F0  [porositas]]]`. `#` = komentar, `-` = nilai bawaan jenis.
  - `pola`: nama tekstur, huruf besar/kecil sama. `*` = apa saja, `?` = satu huruf. **Aturan pertama yang cocok
    dipakai**, jadi tulis nama yang spesifik di atas pola umum.
  - `jenis`: `umum logam kaca daun aspal beton bata batu kayu rumput tanah pasir keramik plastik karet cat kain`
    (nama Inggris juga boleh).
  - kekasaran 0..1 (perseptual), F0 0..0,25 (pantulan tegak lurus: dielektrik ~0,04, air 0,02), porositas 0..1 (air
    hujan yang diserap: lebih gelap, kilap basah).
- Baris yang salah dilewati dan dicatat di log (`[material] ... baris N diabaikan`).

| jenis | kekasaran | F0 | porositas | khusus |
|---|---|---|---|---|
| logam | 0,35 | warna tekstur | 0 | konduktor: F0 = warna, tanpa cahaya difus |
| kaca | 0,05 | 0,04 | 0 | |
| daun | 0,6 | 0,03 | 0 | cahaya tembus dua sisi |
| aspal | 0,85 | 0,04 | 0,6 | |
| beton | 0,8 | 0,04 | 0,5 | |
| bata | 0,85 | 0,04 | 0,6 | |
| batu | 0,7 | 0,04 | 0,3 | |
| kayu | 0,7 | 0,04 | 0,4 | |
| rumput | 0,9 | 0,03 | 0,3 | |
| tanah | 0,95 | 0,04 | 0,8 | |
| pasir | 0,9 | 0,04 | 0,9 | |
| keramik | 0,25 | 0,04 | 0,1 | |
| plastik | 0,4 | 0,04 | 0 | |
| karet | 0,85 | 0,04 | 0 | |
| cat | 0,35 | 0,04 | 0,05 | |
| kain | 0,95 | 0,03 | 0,7 | |
| umum | — | — | — | hanya angka yang ditulis |

## Isi bawaan (sejak 1.9.5)
- **Bagian 1, tekstur game**: 4.541 nama tekstur dari OBB (gta3, gta_int, txd), ditulis persis dan dikelompokkan per jenis.
  Urutan kerjanya: luas tiap tekstur di peta dihitung dari DFF + IPL, lalu ±1.980 tekstur terluas (peta & interior)
  digolongkan dari gambarnya, disusul ±1.000 nama yang cocok pola dan 420 sisa terluas. Kembarannya (afiliasi texdb,
  ukuran lain, gambar nyaris sama) ikut jenis yang sama. Menutup 94,6 % luas peta luar dan 92,2 % interior.
- **288 nama `umum`**: nama yang menipu (papan "NO PARKING", toko `*_lawn`, fasad berjendela) dikembalikan ke material bawaan.
- **Bagian 2, 86 pola umum**: untuk tekstur mod yang namanya tidak ada di game.
- Fasad yang dinding dan jendelanya satu gambar **bukan** `kaca`, supaya dindingnya tidak ikut tembus. Besi bercat = `cat`,
  karat = `umum 0.85 0.04 0.3` (oksida, bukan konduktor). Tekstur LOD gabungan, kendaraan, ped & senjata tidak diatur.
- Spasi di nama tekstur ditulis `?`.
- Pencarian memakai tabel hash untuk nama persis; pola hanya diperiksa kalau ditulis lebih dulu. Hasilnya sama dengan
  membaca berurutan.

## Kaca jendela (`GlassInterior`)
Tekstur bangunan berjenis kaca tidak dicat sebagai dinding.
- **Tanpa difus.** Yang terlihat adalah pantulan Fresnel langit & matahari ditambah cahaya yang tembus dari dalam:
  `(1 − F) × T × L_dalam`.
- **Ruangan palsu** (interior mapping, van Dongen 2008). Sinar pandang masuk ke sel ruangan 4 × 4 × 3,2 m kisi dunia
  dan mengenai lantai, langit-langit, atau dinding. Hasilnya berparalaks tanpa tekstur baru.
- **Siang**: ruangan diterangi 2 % cahaya luar, jadi jendela terlihat gelap dengan pantulan langit.
- **Malam**: sebagian ruangan menyala 80–300 lux (3000/4000 K) menurut jam penghuni × sel foto lampu kota. Tiap
  ruangan acak tapi tetap. 25 % jendela bertirai.

## Relief mikro (`DetailNormals`)
Aspal, beton & batu punya relief milimeter–sentimeter yang tidak ada di tekstur game: butir, agregat, dan gelombang
perataan. Relief dibuat dari 3 oktaf value noise dunia dengan turunan analitik, hanya di permukaan datar. Saat basah,
relief ini memecah kilau jalan jadi bintik & garis memanjang. Oktaf yang lebih kecil dari ~4 piksel dipudarkan, dan
variansinya dipindah ke kekasaran (tidak berkedip). Genangan tetap rata.

## Relief & kekasaran dari gambar tekstur (`TextureRelief`, `TextureRoughness`, sejak 1.9.6)
Tekstur game hanya berisi warna, jadi dulu satu tekstur punya satu normal dan satu kekasaran: dinding bata memantul seperti
papan rata. Sekarang terang-gelap tekstur dibaca sebagai tinggi permukaan, untuk bangunan & objek:
- **normal** dari beda tinggi ke texel sebelah (gradien permukaan, Mikkelsen 2010; tanpa data tangen);
- **celah**: bagian yang lebih gelap dari sekitarnya (mip +3) menerima lebih sedikit cahaya sekitar;
- **kekasaran** naik di celah & kotoran, turun di bagian bersih (aspal terbalik: ter gelap lebih licin).

Kuatnya menurut jenis di `materials.dat` (batu & bata paling timbul, cat & logam tipis; kaca & daun tidak ikut). Tanpa
aturan: tipis. Permukaan datar yang basah diratakan air, genangan rata sepenuhnya. Di kejauhan relief dipudarkan. Biaya: 4 sampel
tekstur per piksel. Dua-duanya 0 = kodenya tidak dikompilasi (shader sama dengan 1.9.5). Ini perkiraan: gambar yang gelap bukan
karena celah (tulisan, noda) ikut dianggap rendah. Tidak berlaku di interior (Iris tidak mengubah pencahayaan interior).

## Ped & kendaraan basah (`WetActors`)
- **Ped**: pakaian & kulit basah menurut kebasahan × keterbukaan (cahaya tabrakan entitas, `WET.md`) × arah
  permukaan. Albedo basah memakai Lekner & Dorf dengan porositas kain 0,6.
- **Kendaraan**: cat berlilin & kaca menolak air, jadi hujan membentuk **butir** (tutup bola 1,2–3,6 mm, sudut kontak
  60°, ruang objek). Kilau matahari & lampu pecah jadi titik. Mobil yang terlindung (cahaya tabrakan teduh) kering.

## Aliran air di dinding & kaca (`WallStreaks`)
Selama hujan, permukaan tegak bangunan dialiri **alur** air:
- **kaca**: alur 1,5–3,5 mm, kepala tetesan meluncur turun;
- **dinding**: noda basah 6–16 mm.

Kerapatannya = intensitas hujan × keterbukaan × ketegakan permukaan.

## Cara kerja
Shader tidak tahu nama tekstur, jadi Iris mengenalinya di pipeline RenderWare (`game/rwmaterial`, thread game),
sebelum draw masuk RenderQueue:
- titik material: `AtomicDefaultRenderCallBack` + `CVisibilityPlugins::GetModelInfoIndex` (model → flag IDE), lalu
  `RpMaterial` → `RwTexture` → nama → aturan. Hasilnya disimpan per tekstur/raster.
- Kalau nilai berubah, `pass::EmitRaw` di thread render memanggil
  `glVertexAttrib4f(7, kekasaran, F0, porositas, 2 + jenis)`. Atribut konstan adalah state konteks (bukan VAO), dan
  location 7 tidak dipakai game.
- `RwTextureDestroy` / `RwRasterDestroy` menghapus cache, karena pointernya bisa dipakai ulang.

## Pengaturan `[Materials]`
<!-- kunci Materials -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Enabled` | 1 | 0/1 | jenis, kekasaran, F0 & porositas per tekstur dari files/Iris_shader/materials.dat (kalau tidak ada: salinan bawaan di .so), plus flag IDE model (kaca, pohon). Tekstur yang tidak cocok: material bawaan shader |
| `GlassInterior` | 1 | 0/1 | tekstur berjenis kaca = pantulan Fresnel + ruangan palsu di baliknya (paralaks): siang gelap (2% cahaya luar), malam sebagian ruangan menyala 80-300 lux menurut jam |
| `DetailNormals` | 1 | 0/1 | butir agregat & gelombang milimeter-sentimeter dari noise dunia (tanpa tekstur baru): kilau jalan basah pecah jadi bintik & garis seperti nyata |
| `WetActors` | 1 | 0/1 | pakaian menggelap (porositas kain), cat & kaca kendaraan berbutir air; teduh (collision game) = kering |
| `WallStreaks` | 1 | 0/1 | saat hujan permukaan tegak yang terbuka dialiri alur air: di kaca alur sempit dengan tetesan meluncur, di dinding noda basah memanjang |
<!-- /kunci -->

## Log
```
[material] aktif: 4915 aturan dari bawaan (.so), flag IDE kaca & pohon, atribut verteks 7
[material] 812 tekstur dikenali dari 2140 tekstur yang digambar (...) | ... mesh, ... dengan aturan, flag IDE: ...
```
