# Lampu — sel foto, lampu titik & sorot fisika

Semua lampu yang didaftarkan game dihitung fisika per piksel: intensitas (cd), hukum kuadrat terbalik, BRDF yang sama
dengan matahari, dan bayangan kubus untuk lampu terpenting. Sumbernya data game. Tidak ada daftar model atau tebakan
dari nama/warna.

## Sel foto (`[Lights] Photocell`)
Lampu game menyala karena **gelap**, bukan karena jam. Nilai siang/malam lampu game diambil dari sel foto WorldState
(`[World] LampOnLux` / `LampOffLux`, lux horizontal total):
- **Jendela bangunan**: `CCustomBuildingDNPipeline::m_fDNBalanceParam`.
- **Lampu 2dfx entitas**: `GetDayNightBalance` yang di-inline di `CEntity::ProcessLightsForEntity`. Kodenya ditambal
  supaya membaca nilai sel foto. Letaknya dicari dari makna instruksi: slot GOT menit/jam/detik, `mov x19, x0`, dan
  instruksi tujuan. Tiap kata dicek dulu.

Jadi mendung tebal atau badai pasir menyalakan lampu lebih awal, dan jendela & lampu 2dfx menyala bersamaan.

## Sumber lampu (data game)
Hook `CPointLights::AddLight` memanggil sink Iris **setelah** AddLight game. Posisi slot di daftar `CPointLights` lalu
terbaca: posisi slot = diterima game, −1 = ditolak. **Kelas** lampu diambil dari fungsi game yang memanggil AddLight,
yaitu alamat kembali dicocokkan ke rentang fungsi di tabel simbol libGTASA. Ada 14 pemanggil di 2.10:

| kelas | pemanggil game | pengali |
|---|---|---|
| lampu 2dfx (teras, pintu, interior, taman, pom bensin, lampu jalan, neon) | `CEntity::ProcessLightsForEntity` | `LampMult` |
| api | `CFire::ProcessFire` | `FireMult` |
| ledakan | `CExplosion::Update` | `ExplosionMult` |
| kilatan senjata | `CWeapon::FireInstantHit…`, `CVehicle::DoPlaneGunFireFX` | `MuzzleFlashMult` |
| suar & efek entitas | `CEntity::PreRender` | `FlareMult` |
| kendaraan, sirene | `CVehicle::DoVehicleLights`, `CAutomobile/CBike::PreRender` | (lampu kendaraan fisika, di bawah) |
| lalu lintas | `CTrafficLights::DisplayActualLight` | (sorot per kepala lampu, di bawah) |
| skrip, lainnya | `CRunningScript`, mod lain | 1 |

- **Jenis 0** (titik) = bola. Jari-jarinya = ukuran corona 2dfx × `SizeFromCorona`.
- **Jenis 1** (arah) = sorot kerucut ke arah game (dalam 30°, luar 60°).
- Anti-cahaya & kabut (jenis 2–4) bukan sumber cahaya.
- **Pemilik 2dfx & corona** diambil dari `ProcessLightsForEntity`. Lampu satu arah (flag 0x800) yang dilihat dari
  belakang tetap menerangi; hanya corona-nya yang padam (seperti game).
- **Batas jarak + jumlah.** Lampu yang ditolak game (≥ jangkauan + 15 m dari kamera, atau ke-33 dst.) tetap dipakai
  sampai `MaxLightDistance`. Pudar jarak game tidak dipakai. Dari semua calon dipilih `MaxLights` yang paling terang di
  posisi kamera. Daftar lampu game tidak diubah, jadi logika game (siluman, dll.) tetap asli.
- **Tidak dobel.** Lampu yang dihitung Iris dilewati verteks game di `GenerateLightsAffectingObject` (lampu arah
  tambahan ped/objek/kendaraan), tapi totalnya tetap ditambahkan untuk logika game. Lampu game diganti hanya kalau
  penggantinya terpilih.

## Fisika
- **Intensitas (cd)**: `I = EdgeLux × R² × kecerahan × pengali`. Jangkauan game R dibaca sebagai jarak tempat
  iluminansi tinggal `EdgeLux`. Contoh: lampu teras R 6 m → 72 cd ≈ 900 lumen.
- **Iluminansi**: `E = I / (d² + r²) × cos θ` (kuadrat terbalik penuh, r = jari-jari sumber). Tidak ada redaman
  buatan.
- **Jangkauan potong**: jarak tempat iluminansi turun ke `MinLux` (maks 4 × R + 10 m), ditutup jendela halus
  `(1 − (d/R)⁴)²` (Karis 2013).
- **Warna**: warna game sRGB → linear, luminans dinormalkan 1. Lampu fotometri memakai warna benda hitam (kelvin).
- **Pantulan**: difus Lambert × (1 − F0) dan spekular GGX + Smith + Fresnel-Schlick, dengan cuping dilebarkan sebesar
  sudut sumber. Daun: dua sisi tanpa spekular.
- **Exposure**: dikali pre-exposure WorldState seperti semua cahaya. Benda padat diterangi di pass deferred
  (`DEFERRED.md`), sekali per piksel.

## Lampu sorot
Sumbernya cakram berjari-jari r yang menghadap arah sorot: `E = I0 f(θ) cos / (d² + r²)`.

| profil | dipakai untuk | f |
|---|---|---|
| kerucut | jenis 1 game, lampu mundur, kereta, sorot heli & skrip, lalu lintas | `smoothstep(cos luar, cos dalam, cos θ)` |
| low beam | lampu depan kendaraan | ECE R112: potongan tajam 0,57° di bawah horizon, titik terang 2° di bawah horizon, sebar ±19°, silau 2 % di atas potongan |
| isyarat | lampu belakang & rem | berkas sempit mendatar (Gauss, samping 11°, tegak 6°) + pendar 1,25 % ke segala arah di depan lensa |

- **Lampu depan**: posisinya dummy lampu depan model (`CVehicleModelInfo`), hanya lampu yang menyala & tidak rusak.
  Intensitasnya fotometri nyata (`HeadlightCd`, halogen 15000 cd), warna `HeadlightKelvin`. Genangan cahaya tekstur
  game di jalan dilewati kalau sorot fisika diterima. Corona & kerucut kabut game tetap.
- **Lampu belakang & rem**: dari dummy lampu belakang dan keadaan kendaraan (rem, rem tangan, pengemudi).
  `TailLightCd` 8 cd / `BrakeLightCd` 120 cd per sisi (ECE R7). Berkasnya mendatar ke pengemudi di belakang, seperti
  lampu lalu lintas: lampu posisi praktis hanya berpendar di sekitar lensa, rem memberi semburat merah tipis di jalan.
  Sampai Iris 1.0.2 profilnya kerucut 60°, jadi jalan tepat di belakang mobil kena puluhan lux.
- **Lampu mundur** (game tidak punya): menyala saat gas negatif atau meluncur mundur > 0,5 m/s. `ReverseLightCd`
  200 cd, 2800 K, plus corona baru.
- **Sorot heli & skrip**: dari array game (`CHeli::HeliSearchLights`, `CTheScripts::ScriptSearchLightArray`).
  Intensitasnya dari fluks (`…Lumen`) dibagi sudut ruang berkas. Genangan tekstur di tanah dilewati; berkas di udara
  tetap.
- **Kereta**: sorot sempit `TrainHeadlightCd` 200000 cd, `TrainHeadlightAngle` 7,5° (FRA 229.125).
- **Lalu lintas** (#5): kepala lampu yang menyala diambil dari 2dfx model + warna 2dfx + status `CTrafficLights`
  (`LightForCars1/2_Visual`, `FindTrafficLightType`). Tiap kepala jadi sorot mendatar `TrafficLightCd` 400 cd (8°/20°).
  Lampu titik 14 m & genangan tekstur game dilewati.

## Bayangan kubus
Untuk `ShadowLights` lampu terpenting, 6 muka peta kedalaman (cube map array DEPTH24, unit 11) digambar dari posisi
lampu lewat `core/caster` (sama dengan bayangan matahari, `SHADOW.md`).
- **Caster**: entitas yang bola batasnya memotong bola `ShadowRange`. Sumbernya daftar terlihat & LOD, plus sektor
  bangunan & objek di sekitar lampu. Tiap caster hanya digambar ke muka yang dilihatnya. Muka di luar berkas sorot
  atau di belakang kamera tidak digambar.
- **Tiang & rumah lampu dari data** (#2). Pemilik 2dfx **bukan penghalang** kalau ia objek, `bIsLampPost`, punya data
  object.dat lamppost, atau bola batasnya < 4 m. Caster `bIsLampPost` yang menempel di lampu juga dilewati.
- **`ShadowContrast`**: peta kubus hanya dibuat kalau bayangannya terlihat dengan eksposur saat ini (cahaya lampu di
  2 m ≥ nilai × teduh langit, dan di atas satu langkah tampilan). Siang hari lampu rem & api tanpa peta; lampu depan
  & ledakan tetap. Lampu tanpa peta tetap menerangi.
- **`ShadowReuse`**: caster tiap lampu diberi tanda tangan (entitas, model/LOD, flag terlihat, matriks) + posisi,
  arah, jangkauan & bentuk lampu. Kalau sama dengan saat peta terakhir digambar, peta dipakai utuh (maks 2 detik
  nyata). Kalau ada ped di jangkauan, peta selalu digambar ulang. (`StaticShadowCache` 1.47.0 dibuang, diganti ini.)
- **Shader**: geser normal 1,5 texel + polygon offset, 4 sampel PCF × bilinear, `samplerCubeArrayShadow`.
- Memori: `ShadowLights × 6 × ShadowResolution² × 4 byte` (bawaan 4 × 512² → 25 MB).

UBO `CoreLights` (binding 11, jumlah 0) dan cube array dummy 1×1 ada sebelum draw pertama. Pantulan lingkungan
(`RenderScene(false)`) memakai 0 lampu, jadi jalur game penuh.

## Pengaturan `[Lights]`
<!-- kunci Lights -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Photocell` | 1 | 0/1 | jendela bangunan & lampu 2dfx game (lampu jalan, neon) menyala menurut cahaya (WorldState, LampOnLux/LampOffLux di [World]), bukan jam 20:00-07:00 |
<!-- /kunci -->

## Pengaturan `[PointLights]`
<!-- kunci PointLights -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Enabled` | 1 | 0/1 | api, ledakan, kilatan senjata, suar, lampu 2dfx (teras, pintu, interior, taman, pom bensin), lampu kendaraan & lampu lalu lintas: hukum kuadrat terbalik + BRDF yang sama dengan matahari + bayangan kubus |
| `MaxLights` | 32 | 16..32 | jumlah lampu yang menerangi per frame, dipilih yang paling terang di posisi kamera |
| `MaxLightDistance` | 100 | 75..100 | lampu sejauh ini dari kamera masih menerangi, termasuk yang ditolak AddLight game (game hanya menerima lampu < jangkauan + 15 m). Lebih jauh = titik cahaya (corona) saja |
| `EdgeLux` | 2 | 0.01..20 | intensitas = EdgeLux x jangkauan^2 x kecerahan game (cd). 2.0: lampu teras jangkauan 6 m = 72 cd (~900 lumen) |
| `MinLux` | 0.02 | 0.001..1 | cahaya di bawah ini dianggap habis (jangkauan potong, maks 4 x jangkauan game + 10 m) |
| `LampMult` | 1 | 0..100 | pengali intensitas lampu 2dfx |
| `FireMult` | 1 | 0..100 | pengali intensitas api |
| `ExplosionMult` | 20 | 0..100 | ledakan sangat terang sesaat |
| `MuzzleFlashMult` | 30 | 0..100 | kilatan moncong senjata sangat terang sesaat |
| `FlareMult` | 3 | 0..100 | pengali intensitas suar & proyektil (CEntity::PreRender) |
| `Shadows` | 1 | 0/1 | bayangan kubus (6 muka) untuk lampu terpenting |
| `ShadowLights` | 4 | 1..8 | lampu lain tanpa bayangan (cahayanya bisa tembus dinding) |
| `ShadowResolution` | 512 | 64..2048 | sisi tiap muka kubus (texel). Memori: ShadowLights x 6 x sisi^2 x 4 byte (4 x 512 = 25 MB) |
| `ShadowRange` | 30 | 2..100 | jangkauan peta bayangan lampu |
| `SizeFromCorona` | 0.12 | 0..2 | jari-jari bola lampu 2dfx = ukuran corona game x nilai ini (m, maks 1.5) |
| `Headlights` | 1 | 0/1 | sorot low beam fisika di posisi lampu (potongan tajam di bawah horizon, sebar samping), menggantikan genangan cahaya tekstur & lampu arah game. 0 = sorot pusat mobil dari game |
| `HeadlightCd` | 15000 | 100..100000 | intensitas puncak per lampu. Halogen ~15000 cd, HID/LED ~30000-40000 |
| `HeadlightKelvin` | 3200 | 0..10000 | halogen 3200, HID 4300, LED 5500-6000. 0 = warna game (putih) |
| `HeadlightRadius` | 0.08 | 0.02..0.5 | jari-jari lensa |
| `RearLights` | 1 | 0/1 | lampu isyarat merah berukuran di posisi lampu belakang model: lampu posisi hanya berpendar di sekitar lensa, rem menambah sedikit sorot mendatar ke belakang (bentuk ECE R7). Menggantikan lampu arah merah game |
| `TailLightCd` | 8 | 0..1000 | per sisi, ECE R7: 4-17 cd |
| `BrakeLightCd` | 120 | 1..2000 | per sisi, ECE R7: 60-185 cd |
| `RearLightRadius` | 0.05 | 0.01..0.5 | jari-jari lensa lampu belakang & lampu mundur |
| `ReverseLights` | 1 | 0/1 | putih ke belakang saat mobil mundur (game tidak punya; titik cahayanya ditambahkan) |
| `ReverseLightCd` | 200 | 1..2000 | per lampu, ECE R23: 80-300 cd |
| `ReverseLightKelvin` | 2800 | 1000..10000 | bohlam 2800, LED 6000 |
| `Searchlights` | 1 | 0/1 | helikopter polisi & lampu sorot skrip (menara penjara, Area 69, misi) = sorot kerucut fisika dari lampu ke titik sasaran game, menggantikan genangan cahaya tekstur di tanah (berkas di udara & titik cahaya game tetap) |
| `HeliSearchlightLumen` | 40000 | 0..1000000 | fluks dalam berkas; xenon 1600 W (Nightsun) ~40000 lm |
| `ScriptSearchlightLumen` | 20000 | 0..1000000 | fluks dalam berkas lampu sorot skrip |
| `SearchlightKelvin` | 6000 | 1000..10000 | xenon 6000, lampu busur karbon/halogen 3200-4000 |
| `SearchlightRadius` | 0.15 | 0.02..1 | jari-jari lensa |
| `TrainHeadlightCd` | 200000 | 0..2000000 | per lampu (bukan trem), FRA 229.125: >= 200000 cd |
| `TrainHeadlightAngle` | 7.5 | 2..45 | sudut luar berkas; FRA: masih 3000 cd di 7,5 derajat |
| `TrafficLights` | 1 | 0/1 | sorot mendatar dari tiap kepala lampu yang menyala ke arah pengemudi (kerucut 8/20 derajat), menggantikan lampu titik 14 m & genangan tekstur game |
| `TrafficLightCd` | 400 | 1..5000 | per kepala lampu, EN 12368 / ITE: 200-900 cd |
| `ShadowContrast` | 0.02 | 0..1 | peta kubus hanya untuk lampu yang cahayanya di 2 m minimal sebesar ini x cahaya teduh langit dan di atas satu langkah tampilan dengan eksposur saat ini (siang: lampu rem tanpa peta kubus). 0 = semua lampu terpilih |
| `ShadowReuse` | 1 | 0/1 | selama lampu & semua penghalang di jangkauannya diam (posisi, model, matriks sama, tanpa ped), muka yang sudah digambar tidak digambar ulang (paling lama 2 detik). Ada yang bergerak -> digambar ulang frame itu juga |
<!-- /kunci -->

## Log
```
[game] sel foto: lampu 2dfx terpasang, jendela bangunan terpasang
[lampu titik] UBO CoreLights (binding 11) & cube array dummy (unit 11) siap untuk konteks #1
[lampu titik] aktif: maks 32 lampu sampai 100 m (juga yang ditolak AddLight game), 2.0 lux di jangkauan game, bayangan ya
[lampu titik] bayangan kubus: 4 lampu x 6 muka 512x512, jangkauan 30 m, pakai ulang ya
[lampu titik] lampu depan ya (15000 cd, ... lumen), belakang ya, mundur ya, sorot besar ya, lalu lintas ya
[lampu titik] peta bayangan kubus: 4 lampu x 6 muka x 512x512 (cube map array, unit 11)
[lampu titik] 18000 frame dengan lampu: rata-rata ... lampu (maks ...), ... berbayangan, ...
[lampu titik] ditolak AddLight game: rata-rata .../frame dipakai (dalam 100 m), ... lebih jauh | 2dfx: ... bola dari corona, ...
[lampu titik] lampu kendaraan: depan ..., kereta ..., belakang ... (... rem), mundur ..., kepala lalu lintas ...; ...
```
Biaya muka kubus terlihat di `[Debug] GpuTimer=1` (`bayangan lampu (kubus)`, dengan pass per frame). Biaya
lampu & kubus di shader ada di `GpuTimer=2` (`lampu titik (semua)`, `bayangan kubus lampu di shader`).
