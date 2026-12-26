// iris_config.glsl - pengaturan shader Iris (tertanam di libIris.so: ubah angka lalu build ulang)
// Dipakai lewat #include oleh shader kategori & physics.glsl. Nilai bertanda "disuntikkan" datang dari Iris.ini.
#ifndef IRIS_CONFIG_GLSL
#define IRIS_CONFIG_GLSL 1

// ================================================================ debug
// tampilan debug pencahayaan fisika (kategori yang sudah fisika):
//   0 normal | 1 arah normal | 2 oklusi dari prelight (kendaraan: kilap) | 3 albedo
//   4 cahaya lampu (bangunan: prelight malam; kendaraan/ped/objek: lampu titik game)
//   5 iluminansi (warna palsu: biru 0.1 lux .. merah 100 klx) | 6 transmisi udara (putih = jernih)
//   7 bayangan collision ped/kendaraan/objek (putih = terbuka, hitam = teduh)
//   8 bayangan dinamis (putih = terkena cahaya langsung, hitam = bayangan, biru = di luar area peta)
//   9 hujan (kuning = basah, biru = genangan, hitam = kering)
//  10 oklusi akhir cahaya tidak langsung (GTAO frame ini x oklusi lama, pantulan berulang; putih = terbuka)
//  11 diagnosa GTAO: abu-abu = nilai peta AO frame ini, kekuningan = keyakinan rendah (benda lebih tipis dari 1 texel
//     peta), merah = tanpa peta AO
//     (10/11 di pass deferred: hanya permukaan deferred; benda tembus & target lain tampil biasa)
#ifndef PHYS_DEBUG_VIEW   // nilai dari Iris.ini, disuntikkan saat shader dibuat
#define PHYS_DEBUG_VIEW 0
#endif
#ifndef PHYS_SPECULAR_AA  // [Shader] SpecularAA: kekasaran + variasi normal per piksel
#define PHYS_SPECULAR_AA 1
#endif
#ifndef PHYS_DETAIL_NORMAL    // [Materials] DetailNormals: relief mikro prosedural aspal/beton/batu
#define PHYS_DETAIL_NORMAL 1
#endif
#ifndef PHYS_TEX_RELIEF       // [Materials] TextureRelief: relief & celah dari gambar tekstur (0 = mati)
#define PHYS_TEX_RELIEF 1.0
#endif
#ifndef PHYS_TEX_ROUGH        // [Materials] TextureRoughness: kekasaran per piksel dari gambar tekstur (0 = mati)
#define PHYS_TEX_ROUGH 1.0
#endif
#define PHYS_TEX_MINLOD 0.7     // mip paling halus yang dibaca relief
#define PHYS_TEX_FILL   0.93    // bagian relief yang terisi air di permukaan datar yang basah penuh
#define PHYS_TEX_SLOPE  3.2     // kemiringan per beda terang relatif antar texel
#ifndef PHYS_TEX_PBR          // 0 = seluruh bagian ini tidak dikompilasi
#define PHYS_TEX_PBR 1
#endif
#if PHYS_TEX_PBR               // UV presisi penuh: turunan layar & langkah satu texel (fp16 terlalu kasar di UV besar)
#define IRIS_UVP highp
#else
#define IRIS_UVP mediump
#endif
#ifndef PHYS_GLASS_INTERIOR   // [Materials] GlassInterior: kaca jendela bangunan = Fresnel + ruangan palsu
#define PHYS_GLASS_INTERIOR 1
#endif

// ================================================================ pencahayaan fisika
// 1 = pakai pencahayaan fisika dari WorldState Iris (blok CoreWorld). 0 = rumus asli game (timecyc), untuk
// membandingkan saat mengembangkan shader.
#define PHYS_ENABLE 1

// kompensasi exposure kamera (EV). +1 = 2x lebih terang, -1 = 2x lebih gelap.
// Exposure Iris = kalibrasi sensor ISO (abu-abu 18% -> 0.12). 0.6 menaikkannya ke ~0.18,
// seperti kurva JPEG kamera (abu-abu 18% tampil sebagai abu-abu tengah layar). 0.0 = sensor murni.
#ifndef PHYS_EV_COMP   // nilai dari Iris.ini, disuntikkan saat shader dibuat
#define PHYS_EV_COMP 0.6
#endif
// tone mapping: 0 potong (clamp), 1 netral tanpa toe (warna & bayangan setia, puncak dikompresi),
//               2 ACES (filmik, kontras tinggi), 3 Khronos PBR Neutral asli (toe: bayangan lebih pekat)
#ifndef PHYS_TONEMAP   // nilai dari Iris.ini, disuntikkan saat shader dibuat
#define PHYS_TONEMAP 1
#endif
// 1 = dither halus sebelum kuantisasi 8 bit (mengurangi banding di malam hari)
#define PHYS_DITHER 1

// ---- material (aset GTA bukan PBR: nilai bawaan per kategori)
#define PHYS_ALBEDO_SCALE        1.0    // pengali albedo tekstur
#define PHYS_BUILDING_ROUGHNESS  0.80   // kekasaran beton/plester/aspal
#define PHYS_BUILDING_F0         0.04   // reflektansi Fresnel tegak lurus (dielektrik)
#define PHYS_SPECULAR            1      // 1 = pantulan spekular matahari & langit (GGX)
#define PHYS_ENVFX_GAIN          2.0    // kecerahan peta pantulan bawaan bangunan (kaca) relatif ke langit

// ---- bayangan dinamis (peta bayangan; pengaturan utama di Iris.ini [Shadows])
// di dalam area peta, oklusi prelight hanya sedikit ikut meredam matahari (bayangan nyata sudah dari peta)
#define PHYS_SHADOW_PRELIGHT_OCCL  0.25

// ---- bayangan dari collision game (ped, kendaraan, objek)
// Game meredupkan lampu arah ped/kendaraan/objek menurut "lighting" collision di bawahnya (data Rockstar
// 0..15 per segitiga: kolong jembatan, terowongan, gang gelap). Iris membalik rumus game -> nilai
// collision 0..1 -> matahari terhalang & langit sebagian tertutup. Siang saja.
// Cek dengan PHYS_DEBUG_VIEW 7.
#define PHYS_COL_SHADE             1      // 1 = aktif
#define PHYS_COL_SHADE_LO          0.30   // collision <= ini (x15 = nilai Rockstar) = teduh penuh
#define PHYS_COL_SHADE_HI          0.80   // collision >= ini = matahari penuh
#define PHYS_COL_SHADE_SKY         0.55   // sisa cahaya langit & tanah saat teduh penuh (0..1)

// ---- ped & objek (ped.* / object.*)
// Kulit, kain, plastik, kayu, logam cat: dielektrik kasar. Objek prelit memakai prelight sebagai oklusi
// (ambang sama dengan bangunan). Objek & ped tanpa tekstur memakai warna material saja.
#define PHYS_PED                   1      // 1 = ped memakai pencahayaan fisika
#define PHYS_OBJECT                1      // 1 = objek dinamis memakai pencahayaan fisika
#define PHYS_PED_ROUGHNESS         0.65
#define PHYS_OBJECT_ROUGHNESS      0.60
#define PHYS_LIT_F0                0.04
// luminans warna emisif material (hanya terisi kalau game menyalakan, mis. lampu) untuk warna 1.0, cd/m2
#define PHYS_EMISSIVE_NITS         1000.0

// ---- air (water.vertex/.fragment)
// Fresnel air sesungguhnya (F0 0.02) + kilau matahari/bulan GGX + tubuh air. Gelombang dari tekstur detail
// gelombang game. Partikel hujan & kabut volumetrik tidak disentuh.
#define PHYS_WATER                 1      // 1 = air memakai pencahayaan fisika
#define PHYS_WATER_WAVE            0.35   // kekuatan kemiringan gelombang (0 = air datar seperti kaca)
#define PHYS_WATER_WAVE_FADE       150.0  // jarak (m) gelombang memudar setengah (mencegah kedip di kejauhan)
#define PHYS_WATER_ROUGHNESS       0.07   // kekasaran riak kecil dekat
#define PHYS_WATER_FAR_ROUGHNESS   0.15   // tambahan kekasaran di kejauhan (riak tak terurai: kilau melebar)
#define PHYS_WATER_RAIN_ROUGHNESS  0.20   // tambahan kekasaran saat hujan penuh (riak tetes hujan)
// reflektansi tubuh air (linear, sama dengan modul timecyc): pesisir hijau-biru
#define PHYS_WATER_BODY            vec3(0.010, 0.030, 0.035)
// kedalaman & refraksi (water_compose, WATER.md): K = peredaman per meter (serapan + hamburan balik) r g b, R = reflektansi
// tubuh air tak berdasar. Laut pesisir ~ Jerlov pesisir 1-3, perairan darat keruh (lumut & lumpur), kolam jernih.
#define WATER_K_SEA                vec3(0.430, 0.150, 0.140)
#define WATER_K_INLAND             vec3(0.800, 0.520, 0.780)
#define WATER_K_POOL               vec3(0.300, 0.048, 0.024)
#define WATER_R_INLAND             vec3(0.018, 0.026, 0.014)
#define WATER_R_POOL               vec3(0.002, 0.014, 0.022)
// hamburan ke depan (1/m): memburamkan pola cahaya di dasar (kaustik) tanpa menggelapkannya
#define WATER_B_SEA                0.12
#define WATER_B_INLAND             0.45
#define WATER_B_POOL               0.04
#define WATER_MAX_DEPTH            60.0   // m: lebih dalam dari ini (atau tanpa dasar) = tubuh air saja
#define PHYS_WATER_TEX_MEAN        0.25   // luminans linear rata-rata tekstur air game
#define PHYS_WATER_TEX_DETAIL      0.5    // seberapa jauh pola tekstur air game ikut mewarnai tubuh air (0..1)

// ---- bulan & bintang (sky_moon.*, sky_stars.*; pengaturan utama di Iris.ini [SkyObjects])
#define PHYS_SKY_FOG_HEIGHT        200.0  // tebal lapisan kabut dekat tanah (m) yang meredam bulan & bintang

// ---- kendaraan (vehicle.vertex/.fragment)
// Cat = lapisan dasar difus + clear coat dielektrik (Fresnel). Kilap material diambil dari EnvMapCoefficient
// game (cat mengkilap, krom, kaca tinggi; ban, plastik, interior rendah).
#define PHYS_VEHICLE               1      // 1 = kendaraan memakai pencahayaan fisika
#define PHYS_VEHICLE_ROUGH_MATTE   0.55   // kekasaran material tanpa kilap (ban, plastik kusam, interior)
#define PHYS_VEHICLE_ROUGH_GLOSS   0.06   // kekasaran cat clear coat / kaca paling mengkilap
#define PHYS_VEHICLE_GLOSS_REF     0.35   // EnvMapCoefficient yang dianggap kilap penuh
#define PHYS_VEHICLE_F0            0.04   // reflektansi Fresnel tegak lurus clear coat & kaca (dielektrik)
// luminans lampu kendaraan yang menyala (cd/m2) untuk warna emisif material 1.0: siang tampak redup,
// malam menyilaukan (seperti lampu sungguhan)
#define PHYS_VEHICLE_EMISSIVE_NITS 1000.0
// iluminansi lampu titik game di dekat kendaraan (lampu jalan, lampu mobil lain; lampu arah ke-2 & ke-3
// game) untuk warna 1.0, lux
#define PHYS_GAME_LIGHT_LUX        40.0
// pantulan: 1 = peta pantulan lingkungan game (bola, dirender game tiap frame), 0 = langit/tanah seragam
#define PHYS_REFL_MAP              1

// ---- permukaan basah (hujan) - kebasahan & isi genangan dihitung Iris dari hujan game,
// matahari (pengeringan) dan waktu game; partikel hujan & kabut tidak diubah.
//   basah   : albedo menggelap (air mengisi pori: pantulan internal total, Lekner & Dorf 1988),
//             permukaan lebih licin (lapisan air), Fresnel air
//   genangan: di permukaan datar & terbuka, lokasi dari noise dunia (tetap di tempat), air rata + riak tetes
// Bangunan (termasuk jalan & tanah) dan objek dinamis. Cek dengan PHYS_DEBUG_VIEW 9.
#define PHYS_WET                   1      // 1 = aktif
#define PHYS_WET_ROUGHNESS         0.12   // kekasaran lapisan air tipis (permukaan basah penuh)
#define PHYS_BUILDING_POROSITY     0.85   // beton/aspal/plester: menyerap air, menggelap kuat
#define PHYS_OBJECT_POROSITY       0.45   // objek campuran (kayu, cat, logam, plastik)
#define PHYS_WET_WALL              0.35   // dinding tegak kena hujan miring: sebagian basah
#ifndef PHYS_STREAKS                      // [Materials] WallStreaks: alur air hujan di dinding & kaca
#define PHYS_STREAKS               1
#endif
#ifndef PHYS_WET_ACTORS                   // [Materials] WetActors: ped (pakaian menggelap) & kendaraan (tetesan air)
#define PHYS_WET_ACTORS            1
#endif
#define PHYS_PED_POROSITY          0.6    // pakaian menyerap air (kain ~0.7, kulit ~0.2)
#define PHYS_DROP_DENSITY          0.75   // bagian sel 8 mm yang berisi butir air saat basah penuh (atap & kap)
#define PHYS_WET_AO_LO             0.35   // oklusi prelight <= ini (kolong, terowongan) = kering
#define PHYS_WET_AO_HI             0.75   // oklusi prelight >= ini = terbuka penuh ke hujan
#define PHYS_PUDDLE                1      // 1 = genangan di permukaan datar
#define PHYS_PUDDLE_COVER          0.45   // luas genangan saat penuh (bagian permukaan datar, kira-kira)
#define PHYS_PUDDLE_ROUGHNESS      0.03   // air tenang
#define PHYS_PUDDLE_FLAT           0.96   // normal.z minimal (permukaan datar)
#define PHYS_RIPPLE                1      // 1 = riak tetes hujan di genangan
#define PHYS_RIPPLE_DIST           35.0   // m, riak hanya dihitung sampai jarak ini
#define PHYS_RIPPLE_STRENGTH       0.35   // kemiringan riak

// ---- prelight (warna verteks bawaan model) -> oklusi
// Prelight siang = cahaya yang dipanggang artis, dipakai sebagai perkiraan oklusi (sudut, kolong, gang)
// sampai ada shadow map. Luminans prelight >= REF dianggap terbuka penuh.
#define PHYS_PRELIGHT_REF        0.60
#define PHYS_PRELIGHT_AO_POW     1.0    // >1 = oklusi lebih tegas
#define PHYS_PRELIGHT_SUN_OCCL   0.5    // seberapa jauh oklusi prelight ikut meredam matahari (0..1)

// ---- lampu kota dari prelight malam (bangunan dengan prelight siang/malam)
// cahaya lampu = prelight malam - prelight siang x NIGHT_AMBIENT, dalam lux saat bernilai 1.0.
// Menyala/mati mengikuti Iris (LampOnLux / LampOffLux di Iris.ini).
#define PHYS_NIGHT_AMBIENT       0.35
#define PHYS_LAMP_LUX            40.0
// cahaya lampu yang dipanggang di prelight malam bangunan (Color2 - siang). 0 = mati: prelight malam game bukan
// cahaya lampu murni (diwarnai seniman, ambient malam merah/oranye), jadi tanah/dinding/tanaman tampak menyala tanpa
// sumber ("emissive object bug"). Mati sampai fitur lampu dengan sumber cahaya nyata ada.
#define PHYS_BAKED_LAMPS         0

// ---- normal permukaan
// Banyak model bangunan GTA tanpa normal verteks. Normal geometri dihitung per piksel dari posisi;
// normal verteks dipakai kalau ada dan searah (cos sudut > nilai ini).
#define PHYS_NORMAL_TRUST        0.35

// ---- atmosfer
#define PHYS_FOG                 1      // 1 = hamburan & peredaman udara (Rayleigh + aerosol/kabut)
#define PHYS_FOG_SCALE           1.0    // pengali kepekatan udara
// pudar di batas jarak pandang game (menutupi ujung draw distance) memakai warna kabut game,
// sampai langit fisika tersedia. Mulai saat kabut asli game mencapai nilai ini (0..0.9).
#define PHYS_EDGE_FADE           1
#define PHYS_EDGE_START          0.55

// ================================================================ HDR ([HDR] di Iris.ini, HDR.md)
// warna layar (linear) terbesar dari shader non-fisika (langit timecyc, efek, partikel, corona) yang dibalik ke
// nilai HDR. Desaturasi kurva layar dimulai di atas puncak yang sesuai, jadi warna mereka kembali tepat setelah
// resolve. Lebih dekat ke 1 = sorotan efek lebih kuat untuk bloom, tapi noise 8 bit ikut membesar.
#define PHYS_HDR_INV_LIMIT 0.98

// ================================================================ teks shader game (diisi probe, SHADER.md)
// IRIS_BIAS(b): bias texture air/detail seperti source game (", b"), kosong kalau mod lain menghapusnya
// (JPatch NoShaderTextureBias). IRIS_FOG_MAX: batas kabut asli game 0.90 (JPatch FixFogWall 1.00).
// Nilai di bawah hanya cadangan untuk shader yang dibangun tanpa probe.
#ifndef IRIS_BIAS
#define IRIS_BIAS(b) , b
#endif
#ifndef IRIS_FOG_MAX
#define IRIS_FOG_MAX 0.90
#endif

#endif
