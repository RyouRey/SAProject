# WorldState & timecyc buatan

**WorldState** adalah pusat besaran fisika dunia. Ia dihitung dari **waktu game** setiap frame (thread game, setelah
`CGame::Process`) dan menjadi sumber semua cahaya Iris: shader dunia, langit, lampu, exposure, dan nilai timecyc yang
dipakai sistem game. Shader membaca WorldState dari blok `CoreWorld` (binding 7, triple buffer tanpa kunci).

Timecyc & colorcycle bawaan game tidak dipakai. Nilai asli game hanya dipakai di interior, terowongan, extra
colour misi, dan vision FX (dan di bawah air kalau air Iris dimatikan).

## Model fisika WorldState
- **Waktu**: jam game dianggap waktu matahari lokal (`SolarNoon`). Pecahan menit diambil dari timer game, jadi
  pergerakannya halus. Hari dari kalender game (`DayOfYear=0`). Lintang bawaan 34° (`Latitude`, ±Los Angeles).
- **Matahari**: deklinasi Cooper dan sudut jam. Massa udara Kasten & Young. Transmisi Beer–Lambert per kanal
  680/550/440 nm: Rayleigh, aerosol Ångström (kekeruhan per cuaca × `Aerosol`), dan ozon (pita Chappuis).
- **Iluminansi**: konstanta matahari 128 klx (dikoreksi jarak Bumi–Matahari), langit difus dari cahaya terhambur,
  dan kurva senja sipil/nautika/astronomis yang digabung halus.
- **Awan**: cahaya global Kasten & Czeplak; cahaya langsung berkurang menurut tutupan awan (rata-rata; celah & bayangannya
  di `CLOUDS.md`).
- **Bulan**: fase sinodik 29,53 hari (`MoonPhaseOffset`), kecerahan menurut sudut fase (Allen), purnama ±0,2 lux.
- **Kabut**: Koschmieder, `β = 3,912 / jarak pandang`. Koefisien udara = Rayleigh permukaan laut (Bruneton 2017) +
  aerosol dari jarak pandang. Fase Henyey–Greenstein g 0,70 → 0,85 dan albedo hamburan 0,90 → 1,0 mengikuti jarak
  pandang.
- **Warna cahaya langit**: rata-rata peta langit per arah (atmosfer bola, hamburan multi, ozon, awan, kabut; `SKY.md`).
- **Tanah**: pantulan tanah albedo `GroundAlbedo` menerangi permukaan dari bawah.
- **Kebasahan & genangan**: berjalan menurut waktu game (`WET.md`).
- **Sel foto lampu kota**: menyala penuh di bawah `LampOnLux`, mati di atas `LampOffLux` (lux horizontal total). Sel
  foto ini mengatur lampu yang punya sumber (jendela, lampu 2dfx; `POINTLIGHTS.md`). Lampu kota rata tanpa sumber
  (`UrbanLightLux`, cahaya langit kota) dibuang di Iris: malam hanya diterangi bulan, langit, dan lampu yang punya
  sumber.
- **Exposure**: light meter insiden, `EV100 = log2(E/2,5)`, dibatasi `MinEV`..`MaxEV`, adaptasi `AdaptSeconds` waktu
  nyata. Saat lampu kota menyala, cahaya buatan `LampAdaptLux` ikut diukur. Koreksinya dari luminans layar
  (`EXPOSURE.md`).

Semua besaran cahaya di `CoreWorld` **pre-exposed** (nilai fisika × exposure). Radiansi Lambert
`albedo/π × iradiansi` langsung menjadi nilai layar linear sebelum tone mapping (aman untuk mediump).

## Timecyc buatan
1. `CTimeCycle::Update` memanggil `CalcColoursForPoint(kamera, &m_CurrentColours)`. Fungsi asli tetap jalan dulu,
   jadi kotak timecyc, extra colour, bawah air, terowongan, slider kecerahan, dan night/infrared vision tetap bekerja.
2. Iris menimpa hasilnya dengan nilai dari WorldState. Bobot nilai asli = nilai terbesar dari extra colour
   dan terowongan (bawah air hanya kalau `[Water]` tidak menyusunnya). Di interior dan saat vision FX nilai asli dipakai penuh.
3. `SetLightsWithTimeOfDayColour`: cahaya arah abu-abu game diganti warna fisika.

Nilai timecyc dilewatkan ke kamera yang sama dengan `physics.glsl` (pre-exposure → `ExposureComp` → `Tonemap` →
sRGB), jadi sistem game yang masih membacanya konsisten dengan shader Iris. Sistem itu antara lain awan, air, corona,
sprite matahari, bayangan ped, dan partikel.

| nilai timecyc | sumber fisika |
|---|---|
| langit atas / bawah (= kabut) | peta langit (`SKY.md`) elevasi 35–75° / horizon 1,5°, rata-rata azimut. Dipakai sprite, partikel & awan; langit dan kabut dunia sendiri dihitung per arah |
| inti, corona & ukuran matahari | iradiansi normal / sudut ruang piringan, aureol, silau piringan |
| ambient, cahaya arah | `(E_langit + E_tanah)/2π`; `(E_amb + E_utama)/π − ambient`, dengan sumber utama matahari atau bulan |
| arah cahaya, `m_VectorToSun` | posisi matahari dari lintang & deklinasi (`SunPosition`) |
| bayangan, bayangan tiang | `1 − tanah teduh / tanah disinari`. Bernilai 0 selama bayangan Iris menggantikan bayangan game (`SHADOW.md`) |
| far clip | `min(jarak pandang, 1,8/β)`. Mengikuti Visual FX & Jarak pandang di menu game |
| fog start | kabut tebal: 0; udara jernih: `EdgeFog × far clip` |
| awan, dasar awan, air, abu-abu bawah horizon | dengan awan volumetrik (`CLOUDS.md`) sprite awan game bernilai 0. Tanpa itu: awan albedo 0,7 di 1500 m, cahaya dari bawah, Fresnel air + tubuh air, tanah 3 km |
| corona lampu, kolam cahaya lampu jalan & lalu lintas | silau ∝ exposure; lampu menyala (sel foto) × lux / (lux + lux alami) |
| grading warna, warna postfx | identitas, abu-abu 128 (colorcycle netral, selalu) |

Tetap dari `timecyc.dat` (bukan besaran cahaya): alpha air & awan, kabut air, pengali LOD, ukuran corona,
HighLightMinIntensity. `sortLODs` game diganti versi aman (`game/fixes`).

## Pengaturan `[World]`
<!-- kunci World -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `Latitude` | 34 | -90..90 | lintang lokasi (derajat). San Andreas ~ Los Angeles |
| `SolarNoon` | 12 | 0..24 | jam game saat matahari tertinggi |
| `DayOfYear` | 0 | 0..365 | 0 = tanggal dari kalender game, 1..365 = paksa hari tertentu (mis. 172 = 21 Juni) |
| `MinEV` | -6 | -12..10 | batas bawah adaptasi exposure (EV100) |
| `MaxEV` | 16 | 0..24 | batas atas adaptasi exposure (EV100) |
| `AdaptSeconds` | 1.5 | 0.05..30 | kecepatan adaptasi mata (detik nyata) |
| `MoonPhaseOffset` | 0 | -30..30 | geser fase bulan (hari) |
| `GroundAlbedo` | 0.2 | 0..1 | albedo rata-rata tanah/kota (cahaya pantulan dari bawah) |
| `LampOnLux` | 20 | 0..10000 | lampu kota (sel foto): menyala penuh di bawah LampOnLux (lux horizontal total) |
| `LampOffLux` | 60 | 0..10000 | lampu kota mati di atas LampOffLux (lux horizontal total) |
| `LampAdaptLux` | 3 | 0..1000 | cahaya buatan kota yang ikut dihitung adaptasi mata saat lampu menyala (lux) |
| `Aerosol` | 1 | 0.1..5 | pengali kekeruhan aerosol semua cuaca. 1 = tabel cuaca (LA berkabut tipis), 0.5 = udara lebih bersih, langit lebih biru, matahari terbenam kurang merah |
<!-- /kunci -->

## Pengaturan `[Timecyc]`
<!-- kunci Timecyc -->
| Kunci | Bawaan | Batas | Keterangan |
|---|---|---|---|
| `SunPosition` | 1 | 0/1 | 1 = posisi matahari & arah cahaya untuk game (sprite matahari, bayangan ped, cahaya arah) dari lintang/deklinasi. Malam: bulan |
| `ExposureComp` | 0.6 | -4..4 | kamera (shader fisika & nilai timecyc untuk shader asli): EV, +1 = 2x lebih terang |
| `Tonemap` | 1 | 0..3 | kamera: 0 potong, 1 netral, 2 ACES, 3 Khronos PBR Neutral |
| `EdgeFog` | 0.5 | 0..1 | udara jernih: kabut tepi mulai di pecahan far clip ini (menyembunyikan ujung jarak pandang). Kabut tebal: 0 |
| `LogHourly` | 1 | 0/1 | satu baris [timecyc] per jam game di Iris.log (maks 48) |
<!-- /kunci -->

`[Timecyc] Enabled`, `NeutralColorcycle`, dan `SkyGlow` dibuang di Iris: timecyc buatan & colorcycle netral selalu
dipakai, dan SkyGlow hanya berefek lewat lampu kota rata yang sudah dibuang.

## Log
```
[world] UBO CoreWorld dibuat (buffer 3, binding 7)
[timecyc] timecyc buatan aktif: EV +0.6, tonemap 1, kabut tepi 0.50
[timecyc] 12:00 langit atas 94,110,131 bawah 111,119,129 (... cd/m2) | ambient ... arah ... (matahari) | kabut 372-800 m | ...
[timecyc] ringkasan: CalcColoursForPoint ...x, fisika ...x, asli ...x (interior/vision/WorldState belum siap)
```
