# Basah & hujan — permukaan basah, genangan, keterbukaan dari data game

Partikel hujan dan kabut volumetrik game **tidak diubah**. Yang berubah adalah material dunia saat dan setelah hujan.
Tidak ada bagian Iris.ini sendiri: kebasahan & genangan dihitung WorldState (`[World]`, `TIMECYC.md`), material dari
`[Materials]` (`MATERIALS.md`).

## Kebasahan & genangan (WorldState, waktu game)
| besaran | persamaan | kecepatan |
|---|---|---|
| kebasahan permukaan | dW/dt = 0,15·hujan·(1−W) − b·W, b = 0,004 (malam) … 0,016 (terik) | basah penuh ~7 menit game hujan lebat, kering 1–4 jam game |
| isi genangan | dP/dt = 0,04·hujan·(1−P) − d·P, d = 0,0012 … 0,005 | penuh ~1 jam game, surut 3–14 jam game |

- `hujan` = `CWeather::Rain`. Pengeringan mengikuti iluminansi matahari langsung pada bidang horizontal.
- Lompatan waktu (tidur, memuat save) memakai nilai setimbang.
- Di interior nilainya dibekukan.

## Keterbukaan ke hujan (data game)
Tempat yang tidak kena hujan tetap kering. Sumbernya data game, bukan tebakan:
- **Bangunan**: oklusi prelight siang per verteks (kolong jembatan, teras).
- **Ped, kendaraan, objek** (#4): setelah `CPed/CVehicle/CObject::SetupLighting`, nibble siang
  `CPhysical::m_lightingFromCollision` (cahaya dari material collision di bawah entitas) dikirim ke shader sebagai
  atribut verteks konstan 8, lewat antrean render dalam urutan draw. Teduh berarti matahari terhalang, langit sebagian
  tertutup, dan tidak basah. Malam hari nilainya "tidak diketahui", jadi dianggap terbuka.
- **Zona `cull.ipl`** (#6): zona tanpa hujan (`NoRain`) dan terowongan (`Tunnel`) dalam 400 m dari kamera, maks 16,
  dikirim ke blok `CoreZones` (binding 14). Blok ini dikumpulkan ulang tiap kamera bergeser 20 m dan diunggah hanya
  kalau berubah. Shader `physRainOpen` memakai uji titik yang sama dengan `CZoneDef::IsPointWithin` game:
  - bangunan per piksel;
  - ped / kendaraan / objek per verteks.

  Bidang air game di dekat kamera (`CWaterLevel`) ikut sebagai daerah tertutup di bawah permukaannya, jadi tidak ada genangan
  di dasar laut, sungai & kolam.

  `CWeather::InTunnelness` tidak dipakai: zona terowongan lebih tepat.

## Model material (`physics.glsl`)
- **Kebasahan setempat** = global × keterbukaan × arah permukaan. Atap/jalan penuh, dinding tegak 0,35 (hujan miring),
  langit-langit kering.
- **Albedo basah** (Lekner & Dorf 1988): air mengisi pori, dan cahaya yang terpantul balik di batas air–udara diserap
  lagi: `a' = a·(1−re)(1−ri)/(1−a·ri)`, re 0,066, ri 0,474 (air n = 1,333). Dicampur menurut porositas
  (`materials.dat`).
- **Lapisan air**: kekasaran turun ke 0,12. Bahan berpori lebih lambat mengkilap. Fresnel menuju air (0,02).
- **Genangan** (bangunan: jalan, trotoar, atap datar, tanah): permukaan dengan normal.z > 0,96. Lokasinya dari medan
  noise posisi dunia (4 m & 1,3 m), jadi selalu di tempat yang sama dan meluas dari titik terdalam (±45 % permukaan
  datar saat penuh). Di genangan: kekasaran 0,03 dan normal air rata.
- **Riak tetes** (saat hujan, sampai 35 m): cincin melebar dari titik acak per sel 0,3 m. Lebar cincin mengikuti
  ukuran piksel di permukaan supaya tidak berkedip.
- **Kilau cakram matahari/bulan**: genangan hampir cermin, jadi pantulan cakram 0,53° ditambahkan terpisah.
- **Pantulan sekitar** di genangan & jalan basah: SSR + probe (`SSR.md`).
- **Ped & kendaraan basah, aliran air di dinding & kaca**: lihat `MATERIALS.md`.

## Presisi (Mali)
`mediump` di GPU HP = fp16. Arah setengah (H) dari vektor pandang fp16 membuat kilau permukaan licin berbintik.
Karena itu vektor pandang & H dihitung `highp` di bangunan, objek, ped, kendaraan, dan air.

## Diagnosa
`[Shader] DebugView=9`: kuning = basah, biru = genangan, hitam = kering.

## Log
```
[basah] keterbukaan ke hujan: ped/kendaraan/objek dari cahaya tabrakan game (atribut 8), zona tanpa hujan & terowongan ya (maks 16 dalam 400 m)
[basah] UBO CoreZones (binding 14) siap untuk konteks #1
[basah] 52000 entitas digambar dengan cahaya tabrakan (31000 diketahui), ... perubahan atribut | zona: 3 dekat kamera, 12 kali diunggah
```

## Batasan
Ped di dalam mobil ikut basah kalau mobilnya di tempat terbuka, karena atap kendaraan tidak tercatat di cahaya
tabrakan.
