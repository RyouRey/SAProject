# Perbaikan game di LimitAdjustment

Isi mod uji coba FixPatch v1.79, sejak LimitAdjustment **v0.25** ditanam di `libLimitAdjustment.so` (sumber: `src/fix/`).
Nomor versi di judul batch di bawah adalah versi FixPatch waktu itu.

- Saklar: `game_fixes` di `LimitAdjustment.ini` (1 = nyala, bawaan).
- `LimitAdjustment.log`: `Perbaikan game: 472 titik terpasang, 0 dilewati` (481 kalau folder Mixtape berisi lagu), titik yang dilewati (`LEWATI ...`),
  dan kejadian saat main. Daftar `OK ...` per titik hanya di logcat (tag `LimitAdjustment`).
- Setiap alamat dicocokkan dengan isi aslinya dulu. Kalau sudah diubah mod lain, titik itu dilewati. Versi libGTASA lain: tidak ada yang dipasang.
- `libFixPatch.so` lama tidak dipakai lagi. Kalau tertinggal di folder mods, dia diam sendiri.
- E2 (bayangan 48 -> 256) tidak ikut pindah: sudah diurus `shadow_limit`.
- Uji: `tools/build/test_install.py` menjalankan pemasangan di emulator. Hasil gabungan ini sama dengan LimitAdjustment v0.23 + FixPatch v1.79 terpisah.

## Fix batch 1
| Kode | Masalah | Perbaikan |
|---|---|---|
| C1 | Garis pandang dengan koordinat NaN/tak hingga bisa macet/crash | x/y di luar ±100000 = terhalang |
| C2 | ColModel sementara (ped, pintu/bumper lepas) berisi data sampah: crash saat mobil meledak | flag & data bayangan dikosongkan |
| C3 | Pool objek penuh oleh objek sementara yang terlihat: CObject::Create NULL (crash mesin minuman/skrip) | putaran kedua membuang objek sementara yang terlihat |
| G1 | Musuh jadi sangat jitu setelah pemain pernah naik mobil | jangkauan x3 hanya bila target benar-benar di kendaraan |
| G2 | Masuk dari pintu penumpang depan: sopir hidup keluar lalu mati | hanya sopir yang sudah mati |
| G3 | Pintu belakang Securicar terbuka oleh kerusakan kecil | ambang kerusakan normal |
| G4 | Polisi memegang pistol miring ala gangster | gaya itu untuk 10 geng, dealer, dan kriminal |
| G5 | Nitro terisi sampai 2x lebih cepat saat mundur | gas negatif dihitung 0 |
| V1 | Lampu belakang kiri ikut status lampu belakang kanan | memakai status lampunya sendiri |

## Fix batch 2 (v1.1)
| Kode | Masalah | Perbaikan |
|---|---|---|
| C4 | Crash dekat eskalator (mal Commerce) saat streamer membuang pemilik eskalator | pemilik eskalator aktif tidak dibuang |
| G6 | Mobil acak masuk garasi impound, bukan mobil pemain | kendaraan yang dihapus keluar dari daftar impound |
| G7 | Klon CJ di roadblock geng (zona tanpa geng) | tanpa model geng, roadblock tidak diberi ped |
| G8 | Pesawat muncul di dalam gedung lalu langsung jatuh | cek gedung memakai nomor sektor yang benar |
| V2 | Bintang jatuh di langit malam berwarna hitam | tekstur dilepas sebelum garisnya digambar |

## Fix batch 3 (v1.2)
| Kode | Masalah | Perbaikan |
|---|---|---|
| G9 | CJ terbakar di mana saja saat ada BMX (parkir/milik NPC) dekat api | CJ terbakar hanya kalau dia pengendara BMX itu; ban tetap pecah |
| G10 | Blip anggota geng CJ hilang saat gang war selesai | anggota grup pemain dilewati |
| G11 | Dua mobil yang bertabrakan rusak di bagian yang sama | mobil kedua memakai bagian yang memang kena |
| G12 | Mobil car generator di interior tidak terlihat (rumah Madd Dogg) | kendaraan di ketinggian interior masuk semua area |

## Fix batch 4 (v1.3)
| Kode | Masalah | Perbaikan |
|---|---|---|
| G13 | Lengan ped (IK) jadi NaN: tulang lengan rusak, tembakannya ikut NaN | input acos dan sinus di QuatToEuler dijepit ke [-1, 1] |
| V3 | Peluru terakhir di magasin tanpa kilatan moncong | kilatan mengikuti apakah senjata benar-benar menembak |
| V4 | Rhino tidak punya lampu (lampu, corona, sorot) | Rhino tidak lagi dikecualikan |
| V5 | Semburan jet Hydra kadang hilang (tergambar di titik 0,0 peta) | flag matriks nozzle dikosongkan |

## Fix batch 5 (v1.4)
| Kode | Masalah | Perbaikan |
|---|---|---|
| G14 | Mobil meledak dua kali saat sopirnya keluar / diseret keluar | status "hancur" tidak lagi diubah jadi "ditinggal" |
| G15 | Polisi motor tetap menembak setelah bintang hilang | urutan drive-by sopir dibatalkan saat motor kembali patroli |

## Fix batch 6 (v1.5)
| Kode | Masalah | Perbaikan |
|---|---|---|
| G16 | Mobil meledak selalu kehilangan roda kiri depan (roda kanan belakang tidak pernah lepas) | roda mana pun bisa lepas, dan yang terlempar adalah roda yang memang lepas |
| G17 | Tug tidak bisa menarik kereta bagasi & tangga bandara | kait derek memakai misc_b bila tidak ada misc_a |
| G18 | Trailer artict3 tidak bisa disambung berantai | artict3 memberi kait di belakangnya |

## Fix batch 7 (v1.6)
| Kode | Masalah | Perbaikan |
|---|---|---|
| G19 | New Game / load dari game yang sedang jalan mewarisi sisa game sebelumnya (senjata tetap setelah mati, respray & bom gratis, timer ambulans/pemadam/pengemudi gila, penghitung skill, setelan misi yang terputus: zona militer, detonasi jarak jauh, SAM, latihan gang war) | semua diset ke nilai awal dulu; load tetap membaca nilai tersimpan |
| G20 | Garasi impound tidak berfungsi | mobil pemain masuk impound saat ditangkap, hanya mobil & motor yang disimpan, mobil di dalam garasi mana pun tidak dihapus |

## Fix batch 8 (v1.7, suara)
| Kode | Masalah | Perbaikan |
|---|---|---|
| A1 | NPC tidak pernah mengajak CJ ngobrol soal cuaca | topik cuaca ikut dipilih; CJ yang setuju cuaca jelek menjawab dengan kalimat cuaca, bukan kalimat menolak |
| A2 | Scanner polisi tidak menyebut Queens dan menyebut Temple dengan nama area lain | tabel nama area dibetulkan |
| A3 | Ped yang disemprot pilox/pemadam atau kena gas air mata tidak pernah memakai suara "disemprot" | suara PAIN_SPRAYED dipakai (pukulan memakai kaleng pilox juga ikut, tidak dibedakan) |

## Fix batch 9 (v1.8, visual kendaraan)
| Kode | Masalah | Perbaikan |
|---|---|---|
| V6 | Roda belakang ganda (Yosemite, Tanker, dll.) tidak tampil, tergambar di dalam roda lain | matriks roda tambahan tidak lagi ditandai identity |
| V7 | extra6 kendaraan tidak pernah dipilih | pilihan extras mencakup keenamnya |
| V8 | Extras yang diminta (mobil simpanan/skrip) terbawa ke kendaraan lain: taksi tanpa lampu, motor tanpa mesin | permintaan ikut dihapus oleh model tanpa extras |
| V9 | Bagian model dengan nama frame typo tidak ditemukan: roda DFT-30, suspensi Dumper, lampu belakang Uranus, sikat Sweeper, radar Predator/Tropic, elevator Dodo | nama typo itu ikut diterima |

## Fix batch 10 (v1.9)
| Kode | Masalah | Perbaikan |
|---|---|---|
| V10 | Bagian bergerak tidak pernah bergerak | scoop kap Phoenix membuka saat digas lalu bergetar, sikat Sweeper berputar saat mesin hidup, parabola Newsvan berputar |

## Fix batch 11 (v1.10)
| Kode | Masalah | Perbaikan |
|---|---|---|
| C5 | Kereta yang tersimpan di garasi membuat game crash saat garasi dibuka | kereta itu dibuang dari garasi (tercatat di log) |
| V11 | LOD muncul terlalu dekat saat mengendalikan kendaraan RC (misi Supply Lines, mobil RC) | tes area & ketinggian memakai kendaraan RC, bukan CJ |

## Fix batch 12 (v1.11)
| Kode | Masalah | Perbaikan |
|---|---|---|
| V12 | Kamera WASTED amblas ke tanah: seluruh adegan dilihat dari bawah peta (layar warna kabut) | titik punggung ped diangkat di atas permukaan bila tertanam |

## Fix batch 13 (v1.12)
| Kode | Masalah | Perbaikan |
|---|---|---|
| G21 | CREATE_BIRDS tidak membuat burung (misi "Ice Cold Killa") | parameter posisi dibaca sebagai float |
| G22 | Polisi motor dari skrip (lapdm1) jadi polisi jalan kaki | lapdm1 diberi tipe polisi motor |
| G23 | Homie keluar dari grup saat misi di masa kerusuhan (Maverick polisi) | anggota grup tidak disuruh kabur sendiri selama misi |
| G24 | Ped melompat ke samping saat masuk pintu belakang van | tes grup animasi van dibetulkan |

## Fix batch 14 (v1.13)
| Kode | Masalah | Perbaikan |
|---|---|---|
| G25 | Mobil yang diperbaiki (respray, cheat, skrip) tidak kembali seperti semula: bagian yang di model memang miring jadi bengkok, kait derek Towtruck/Tractor hilang, Rhino dapat 2 roda tambahan | bagian mobil kembali ke frame model, kait derek tetap, roda tengah Rhino disembunyikan lagi |
| G26 | New Game dari game yang sedang jalan tidak punya pemadam api, car generator IPL dan stunt jump | baris IPL-nya disimpan saat pertama dimuat lalu dibaca ulang di New Game (log menulis jumlahnya) |

## Fix batch 15 (v1.14)
| Kode | Masalah | Perbaikan |
|---|---|---|
| V13 | Animasi ganti radio menggerakkan seluruh badan CJ (juga di Kart) | hanya kepala dan lengan kanan; tidak ada di Kart; di perahu berdiri tidak parsial |
| G27 | Pay 'n Spray membersihkan mobil sebelum pintunya menutup | mobil dibersihkan di dalam saat respray, seperti seharusnya |

## Fix batch 16 (v1.15, suara)
| Kode | Masalah | Perbaikan |
|---|---|---|
| A4 | Homie yang sedang teler menolak diajak, tapi tidak ada suara (CJ yang "bicara", dan CJ tidak punya kalimatnya) | homie itu sendiri yang menolak |
| A5 | Geng tidak pernah mengejek Vagos | ejekan untuk Vagos ditambahkan |
| A6 | Anggota geng yang menyerang CJ diam saja | dia mengejek CJ (ATTACK_PLAYER) |
| A7 | Penumpang berkomentar saat ped terdorong ke dinding, jarang saat ped ditabrak | komentar saat kendaraan pemain menjatuhkan ped; tidak lagi saat sekadar mendorong |

## Fix batch 17 (v1.16, suara)
| Kode | Masalah | Perbaikan |
|---|---|---|
| A8 | Kalimat suara yang tersimpan di konteks salah atau tidak terhubung, jadi tidak pernah terdengar: ped VBFYST2 (ngobrol, kabur, diselamatkan, kaget), VWMOTR1 saat dirampok, pemilik toko saat ada tembakan & mobil terbakar, CJ membajak mobil pengemudi wanita, FAM3, LAPDM1 saat menangkap, obrolan pacar & pemilik toko, sorakan CJ saat merebut wilayah, ejekan geng ke Triad/Rifa/Da Nang | tabel suara dibetulkan saat dimuat (log menulis jumlah yang dipindah & dihubungkan) |

## Fix batch 18 (v1.17, suara)
| Kode | Masalah | Perbaikan |
|---|---|---|
| A9 | CJ diam saat menjawab obrolan cuaca di mood selain CD/CF | jawaban cuaca memakai mood CD (kecuali saat mood CF) |
| A10 | CJ tidak pernah membalas polisi saat dikejar di bintang 1 | CJ menjawab kalimat SOLO polisi (jalan kaki, 3,5 detik kemudian, peluang 0,6) |
| A11 | Polisi tidak pernah berteriak minta dilindungi / menyuruh menyerah | polisi dianggap punya teman bila lebih dari satu polisi mengejar |

Catatan: "jendela mobil hilang di sudut tertentu" saat draw distance tinggi diatur oleh `alpha_limit` LimitAdjustment.

## Fix batch 19 (v1.18, rendering)
| Kode | Masalah | Perbaikan |
|---|---|---|
| V14 | Interior kabin Hunter hilang bila dilihat lewat kaca pintunya | atomic `door_lf` kendaraan beranimasi Rustler tidak lagi ditandai bagian kiri |
| V15 | Jendela mobil hilang dilihat dari dalam saat lampu depan menyala | sorot lampu mengembalikan render state (cull, blend, z, alpha test) seperti semula |
| V16 | Panah checkpoint balapan salah warna sebelum marker pintu masuk muncul | geometri panah diberi flag modulate warna material |

Dicek tapi tidak perlu di Android: pengali cahaya timecyc (sudah benar), simpan specular lampu mobil (Android sudah menyimpan ambient+specular), refleksi lampu di jalan basah (rumus kedalaman sprite Android berbeda, tidak membagi dengan nol).

## Fix batch 20 (v1.19, rendering)
| Kode | Masalah | Perbaikan |
|---|---|---|
| V17 | Bayangan dan cahaya lampu di objek miring (ramp, atap miring) melayang atau meleset | titik bayangan dikembalikan ke dunia lewat matriks penuh objek |
| V18 | Parasut tidak menampilkan animasinya | atomic ber-skin tetap memakai pipeline skin, tidak diganti pipeline bangunan |
| V19 | Bagian mobil yang lepas (pintu, kap) gelap dan hanya terlihat satu sisi | bagian lepas diberi pencahayaan objek dan digambar tanpa culling |

Dicek tapi tidak perlu di Android: crosshair kamera foto geng saat bawa sniper (Android sudah memakai tekstur kamera), ikon senjata hilang di jetpack (khusus driver D3D9 PC).

## Fix batch 21 (v1.20, rendering)
| Kode | Masalah | Perbaikan |
|---|---|---|
| V20 | Semua mobil satu model punya plat nomor sama; motor & kendaraan non-mobil tidak memakai platnya | tiap kendaraan membuat plat sendiri (teks custom skrip atau acak) dan plat itu dipasang di semua material plat model saat dirender, termasuk motor |

## Fix batch 22 (v1.21, rendering)
| Kode | Masalah | Perbaikan |
|---|---|---|
| V21 | Senjata yang dipegang tidak terlihat lewat jendela mobil; cahaya ped pemegang senjata "bocor" ke objek lain | senjata digambar langsung bersama ped (di bawah cahayanya); lintasan akhir hanya menggambar kilatan moncong lalu melepas cahaya ped |
| V22 | Hanya pemain yang bayangannya membawa senjata/jetpack | bayangan real-time semua ped ikut menggambar senjata & jetpack (tetap hanya di setelan bayangan High) |

## Fix batch 23 (v1.22–v1.23, dari JPatch)
Titik patch dan cara patch disamakan dengan JPatch karya RusJJ (dibaca dari log AMLSpy dan disassembly
libJPatch64.so), kodenya ditulis ulang. Nama di kurung = key config JPatch. Jangan dipasang bersama JPatch
untuk fitur yang sama. Kredit dan sumber: `plans/FixKode-libGTASA.md` bagian 7.

| Kode | Masalah / fitur | Perbaikan |
|---|---|---|
| S1 | Crash saat memuat tekstur RLE (`RLEDecompressCrashFix`) | buffer tekstur di `LoadFullTexture` dialokasikan 0x20 byte lebih besar, bukan dikurangi 4 |
| F1 | Tidak bisa sprint di permukaan tertentu (`SprintOnAnySurface`) | `CantSprintOn` dialihkan ke fungsi yang selalu false |
| F2 | Layar "rate the game" (`RemoveAskingToRate`) | pemanggilan `Menu_ShowNag` di opcode skrip dilompati |
| W1 | CJ amblas saat naik motor dari depan (`BikeFrontEnteringFix`) | posisi z anim dikurangi, bukan ditambah |
| W2 | Tidak bisa jongkok / pakai jetpack di HP 1 (`AllowCrouchWith1HP`, `AllowJetpackWith1HP`) | syarat `HP >= 1.0` menjadi `HP > 0` |
| W4 | Bayangan ped hilang di air (`FixShadowInWater`) | cek `bIsInWater` dibuang |
| W5 | Objek hilang di belakang kaca kendaraan (`FixVehicleAlphaDepth`) | mesh kendaraan transparan dari pipeline mobil digambar tanpa menulis z-buffer |
| F3 | Harus menunggu kendaraan berhenti berputar untuk keluar (`ImmediatelyLeaveTheCar`) | `CanPedStepOutCar` tanpa syarat kecepatan putar |
| F4 | Lampu taksi tidak pernah menyala (`TaxiLights`) | setelah render, lampu taksi/cabbie menyala bila mesin hidup, ada sopir, tanpa penumpang |
| F5 | Kereta, kapal, heli, pesawat tidak punya / beda bayangan (`FixVehicleShadows`) | semua tipe lewat jalur bayangan mobil; kereta & kapal menyimpan bayangan di PreRender |
| F6 | Kamera langsung kembali ke belakang CJ / kendaraan (`PCCamera`) | 1 detik setelah kamera digeser, kode auto-follow di FollowPed/FollowCar dimatikan, lalu dipasang lagi; stik tidak menarik kamera saat masuk kendaraan |
| F7 | Lampu jalan/tiang tidak memberi bayangan cahaya di tanah (`BackPolesLightShadow`, `BuffDistForLightShadows`) | AddLight di `ProcessLightsForEntity` menerima flag nyala, lalu bayangan statis dari data 2dEffect disimpan (jarak 120); jarak bayangan lampu lalu lintas & api 40 menjadi 120 |
| F8 | CJ tetap menutup pintu walau pemain sudah ingin jalan (`NotForcedToCloseVehDoor`, v1.23) | saat mulai menutup pintu dari luar, gerakan stik jalan (selain tombol bidik) membatalkan animasi tutup pintu |

## Fix batch 24 (v1.24, crash & audio dari JPatch)
| Kode | Masalah | Perbaikan |
|---|---|---|
| C1 | Crash acak di pipeline RenderWare versi 2.10 (`Fix210Crash`) | selisih alamat super block pipeline dihitung 64-bit, bukan dipotong 32-bit |
| C2 | Crash saat memuat save (`FixSaveLoadingCrash1`) | model yang belum dimuat diminta & dimuat dulu sebelum `SetModelIndexNoCreate` |
| C3 | Kebocoran memori tekstur efek (`FixFXLeak`) | tekstur FX dihancurkan saat `FxInfoManager` dibongkar |
| C4 | Model kolisi sering dibongkar-muat (`CollisionCacheSizeBump`) | cache model kolisi 50 menjadi 128 entri |
| A1 | Radio/suara mulai dari awal setelah pause (`FixAudioPauseRestart`) | saat pause, sumber suara dijeda langsung (`OALSource::Pause`), tidak di-fade lalu dihentikan |

## Fix batch 25 (v1.25, rendering dari JPatch)
| Kode | Masalah / fitur | Perbaikan |
|---|---|---|
| R1 | CJ tanpa bayangan real-time di setelan bayangan rendah (`FixClassicCJShadow`) | cek tingkat bayangan di `DoShadowThisFrame` dilompati |
| R2 | Bayangan statis & bayangan objek melayang (`MoveShadowsToTheGround`) | jarak angkat bayangan diganti nilai kecil tetap |
| R3 | Corona lampu jalan/kendaraan cepat hilang (`BuffDistForLightCoronas`) | jarak corona lampu entitas, lampu lalu lintas, mobil, motor, lampu sorot heli diperbesar |
| R4 | Sirene kedua kendaraan darurat tidak terdengar (`FixSecondSiren`) | dua cek di `ProcessSirenAndHorn` dibuang |
| R5 | Pantulan cermin/kaca bergeser dari tengah (`FixReflectionsCenter`) | ukuran buffer pantulan 1024 dan geseran pusat dibuang |
| R6 | Specular ped salah di shader (`FixPedSpecInShaders`) | indeks sumber shader pixel & vertex diperbaiki |
| R7 | Corona melar mengikuti rasio layar (`FixCoronasStretching`) | lebar corona tidak dikali rasio layar lagi |
| R8 | Corona tidak berputar seperti versi PS2 (`PS2CoronaRotation`) | nilai sudut corona dipakai sebagai rotasi sprite |
| R9 | Warna detail bagian mobil yang lepas salah (`FixWrongCarDetailsColor`) | warna material dikembalikan setelah bagian mobil dirender |
| R10 | Tekstur hijau (`FixGreenTextures`) | tekstur detail bawaan tidak dipasang sebagai tekstur detail |
| R11 | Arah cahaya matahari tidak mengikuti posisi matahari (`DirectionalSunLight`) | setelah `CGame::Process`, arah cahaya disalin dari vektor matahari timecyc |

## Fix batch 26 (v1.26, rendering lanjutan dari JPatch)
| Kode | Masalah / fitur | Perbaikan |
|---|---|---|
| E1 | Objek yang muncul/hilang tidak memudar halus, kadang terlalu transparan (`FixEntityFadeOut`) | alpha modulate disimpan bertingkat (32 level) dan dikembalikan saat selesai; material yang alpha-nya sama dengan nilai pudar tidak dikali dua kali; marker 3D tidak ikut memudar |
| E2 (tidak dipakai, lihat atas) | Bayangan statis & bayangan tersimpan cepat habis (`BuffStaticShadowsCount`) | array bayangan diganti versi 256 entri (dari 48) lewat GOT, batas di kode dinaikkan, PolyBunch ditambah 6144. Dipasang semua atau tidak sama sekali: kalau batas sudah diubah mod lain (LimitAdjustment), E2 dilewati utuh |

## Fix batch 27 (v1.27, bayangan real-time dari JPatch)
| Kode | Masalah / fitur | Perbaikan |
|---|---|---|
| T1 | Bayangan real-time (CJ, ped, kendaraan) tidak jatuh benar di bangunan, tangga, dinding miring (`FixRealTimeShadows`) | `CastShadowEntityXYZ` diganti: segitiga & kotak kolisi entitas di dekat bayangan diproyeksikan lewat kamera bayangan, dipotong di bidang dekat, lalu digambar langsung ke buffer render; cek batas bawah z sektor dibuang |
| T2 | Bayangan real-time tidak jatuh di objek (`RealTimeShadowsOnObjects`) | setelah daftar bangunan sektor, daftar objek di repeat sector yang sama ikut diproses |

## Fix batch 28 (v1.28, gameplay dari JPatch)
| Kode | Masalah / fitur | Perbaikan |
|---|---|---|
| G1 | Tombol keluar kendaraan tidak bekerja saat CJ sedang menjalankan task tertentu (`FixEnterVehicleTasks`) | setelah tombol keluar ditekan, task aktif dibatalkan bila boleh (kecuali task penting seperti jatuh, mati, masuk/keluar mobil) |
| G2 | Stealth kill hanya bisa sambil jongkok (`FixUncrouchedStealthKill`) | syarat jongkok dilewati |
| G3 | CJ bisa mati saat memanjat (`FixClimbDying`) | task memanjat diproses dengan langkah waktu tetap 30 fps |
| G4 | Jetpack bisa dilepas di udara lalu CJ jatuh (`DisableDropJetPackInAir`) | jetpack hanya dilepas saat CJ berdiri di tanah |
| G5 | Melayang dengan jetpack harus menahan tombol (`JetpackHovering`) | ketuk dua kali tombol jetpack untuk mengunci/membuka mode melayang |
| G6 | Peluru terakhir tidak mengeluarkan kilatan moncong (`MuzzleFlashForLastBullet`) | cek sisa amunisi dibuang |
| G7 | Country rifle tidak bisa membidik seperti senapan lain (`FixCountryRifleAim`) | pengecualian country rifle dibuang |
| G8 | Kontrol BMX (lompat dengan gas) hilang (`BringBackBMXControls`) | di BMX, tekan gas = sprint/lompat sekali tekan; AI BMX memakai jalur kontrol yang sama |

## Fix batch 29 (v1.29, gameplay lanjutan dari JPatch)
| Kode | Masalah / fitur | Perbaikan |
|---|---|---|
| G9 | Roda pendarat pesawat tidak bisa diatur sendiri di layar sentuh (`ManualLandingGear`) | tombol widget 43 di pesawat menaikkan/menurunkan roda (ikon ikut berganti); kecuali RC Baron |
| G10 | Skimmer sulit/tidak bisa lepas landas dari air (`SkimmerPlaneFix`) | `ApplyBoatWaterResistance` diganti versi JPatch (gaya putar hambatan air dibalik arah) |
| G11 | Tidak ada animasi mendarat dengan parasut (`FixParachuteLandingAnim`) | saat jatuh mendarat sambil memegang parasut, animasi `PARA_Land` dimainkan |
| G12 | Animasi menekan detonator tidak dipakai (`UnusedDetonatorAnimation`) | ped yang memakai detonator memainkan animasi `bomber` |
| G13 | Crosshair orang ketiga meleset di layar lebar (`FixCrosshair`) | posisi crosshair dihitung dari rasio layar (country rifle punya posisi sendiri) |
| G14 | Sebaran peluru selalu ke arah yang sama (`WeaponSpreadFix`) | sudut sebaran diacak tiap tembakan |
| G15 | Jalan sambil membidik senapan tidak stabil (`FixAimingWalkRifle`) | gerak bidik diproses dengan langkah waktu tetap 30 fps |

`FixShutDoorAtHighSpeed` tidak dipasang: di 30 fps hasilnya sama dengan bawaan game.

## Fix batch 30 (v1.30, misi & skrip dari JPatch)
| Kode | Masalah | Perbaikan |
|---|---|---|
| M1 | Game crash saat skrip memeriksa lokasi ped yang sudah tidak ada (`FixScriptNullPedLocate`) | parameter dibaca dulu; bila ped tidak ada, hasil kondisi = salah dan perintah dilewati |
| M2 | Ped dengan HP 0 tidak dianggap mati oleh skrip (`FixIsCharDead0HP`) | HP 0 = mati, kecuali sedang memegang parasut |
| M3 | Disk simpan di rumah Madd Dogg berada di tempat yang salah (`MaddDoggMansionSaveFix`) | pickup dipindah ke posisi yang bisa dijangkau |
| M5 | Senapan di stadion SF tertanam (`FixSFStadiumRiflePickup`) | posisi y pickup digeser |
| M6 | Motor di sekolah mengemudi muncul tumpang tindih (`FixDrivingSchoolBikesSpawn`) | posisi tiga generator motor dirapikan |
| M7 | Latihan gym terkunci "sudah latihan hari ini" karena tanggal (`FixGymWorkoutDate`) | skrip gym memakai jumlah hari bermain, bukan tanggal |
| M8 | Misi Sweet (SWEET5) dan Wu Zi (WUZI1) bisa macet (`SP_FixMissionSoftlocks`) | bytecode misi diperbaiki saat skrip dimulai (hanya bila isinya cocok persis) |

`FixStarBribeInSFBuilding` dan `MichelleDatingFix` menyusul di batch 55. Tidak dipasang: `SCMFixes` (isinya beberapa fitur skrip lain yang belum jelas).

## Fix batch 31 (v1.31, fix kecil dari JPatch + BMX lengkap)
Patch kata saja, sama persis dengan JPatch (nama key JPatch di kurung).

| Kode | Perubahan |
|---|---|
| X1 | bobot vertex skin tidak salah dibaca (`FixVertexWeight`) |
| X2 | langit tidak tergambar berlapis (`FixSkyMultitude`) |
| X3 | lampu belakang mobil mengikuti status lampu (`FixCarsBacklightLightState`) |
| X4 | jarak mengambil objek dibatasi 1.0 (`ClampObjectToStealDist`) |
| X5 | nama zona berwarna sesuai geng pemilik (`ColoredZoneNames`) |
| X6 | batas tinggi jetpack dinaikkan (`BuffJetpackMaxHeight`) |
| X7 | pantulan lampu di jalan basah ala re3 (`Re3_WetRoadsReflections`) |
| X8 | ID tali SWAT dari heli benar (`FixSwatRopeID`) |
| X9 | radio tidak tiba-tiba hening (`FixIngameRadioSilence`) |
| X10 | buffer kamera dibersihkan penuh tiap frame (`CompletelyClearCameraBuffer`) |
| X11 | gelembung udara keluar dari mulut saat menyelam (`AirBubblesFromJaw`) |
| X12 | jongkok dengan senjata apa pun (`MIX_DuckAnyWeapon`) |
| X13 | bayangan real-time di semua jenis permukaan (`DrawShadowsOnAllSurfaces`) |
| X14 | bagian peta radar tidak dibongkar-muat terus (`FixRadarStreaming`) |
| X15 | shader tanpa bias tekstur, tekstur lebih tajam (`NoShaderTextureBias`) |
| X16 | ped bisa mengobrol dengan CJ (`FixPedConversation`) |
| X17 | lampu belakang mobil lebih terang (`IncreaseTailLightIntensity`) |
| X18 | lemparan (granat dll.) lebih akurat (`ThrownProjectilesAccuracy`) |
| X19 | kamera heli/bidikan tidak macet karena kendaraan pemain (`UnstuckHeliCamera`) |
| X20 | bayangan mobil terlihat lebih jauh (`BiggerCarShadowsDistance`) |
| X21 | bayangan mobil klasik di kejauhan (`DrawCarShadowsClassicAtDist`) |
| X22 | jumlah cahaya terarah di luar ruangan ditambah (`BiggerLightsCountOutside`) |
| X23 | tanpa popup petunjuk kemudi (`NoSteerPopup`) |
| X24 | bidang dekat kamera diperbaiki, objek dekat tidak terpotong (`FixNearClippingIssues`) |

G8 dilengkapi (`BringBackBMXControls` ternyata lebih dari satu hook): di BMX gas = sprint, bunny hop lama dimatikan, lompat lewat tombol misi (ikon ikut berganti), wheelie dengan ketuk dua kali tombol.

Tidak dipasang dari kelompok ini: fitur High FPS (tidak berpengaruh di 30 fps), mouse/gamepad, penambah jumlah ped/mobil (berat untuk HP), `FuzzySeek`, `WESTP` & `DoubleReflectionsRenderSize` (sudah ada di FixPatch), `AllowLicensePlatesForAllCars` (bertumpuk dengan V20).

## Fix batch 32 (v1.32, fitur dengan hook dari JPatch)
| Kode | Perubahan |
|---|---|
| H1 | partikel debu/pasir dari peluru dibatasi sekali per 100 ms (`LimitSandDustBulletParticles`) |
| H2 | kabut jarak tidak membentuk dinding (`FixFogWall`) |
| H3 | asap pesawat stunt memakai tombolnya sendiri, tidak bentrok dengan roda pendarat (`FixStuntSmoke`) |
| H4 | bintang jatuh berwarna benar (`FallingStarColor`) |
| H5 | batas ketinggian pesawat x1.25 (`BuffPlanesMaxHeight`) |
| H6 | cahaya lampu lalu lintas (`CBrightLights`) digambar lagi (`FixTrafficLights`) |
| H7 | jarak tampil efek partikel x2.5 (`FxDistanceMult`) |
| H8 | mati = kehilangan semua senjata, seperti PC (`WeaponPenaltyIfDied`) |
| H9 | kilau matahari di bodi kendaraan (`VehicleSunGlare`) |
| H10 | radar disembunyikan di interior, kecuali saat misi (`NoInteriorRadar`) |
| H11 | mobil dari generator di interior masuk area interior (`InteriorCarGenerators`) |
| H12 | mobil terkunci yang masih utuh tidak dihapus dari jalan (`Re3_DontRemoveLockedCars`) |
| H13 | geng tetap bermusuhan saat misi (`MIX_HostileGangs`) |
| H14 | putaran roda mobil AI mengikuti langkah waktu (`FixWheelsRotationSpeed`) |
| H15 | bagian rusak diambil dari sisi tabrakan yang benar (`FixCollisionDamagePiece`) — sejak v1.35 tidak dipasang lagi karena sama dengan G11 yang sudah ada |
| H16 | animasi ganti radio di kapal tidak merusak animasi mengemudi kapal (`BoatRadioAnimationFix`) |
| H17 | popup statistik tidak muncul saat cutscene/menu/pesan besar (`FixStatUpdatePopup`) |
| H18 | arah naik/turun saat menyelam dibalik (`InverseSwimmingDivingControl`) |
| H19 | tombol sprint tidak hilang saat berenang (`FixSprintButtonSwimDisappear`) |
| H20 | cheat bisa diketik lewat keyboard, tabel hash cheat diperbaiki (`FixCheats`) |
| H21 | ketuk dua kali tombol kamera di kendaraan = kamera sinematik (`CinematicCameraOnDoubleTap`) |

Tidak dipasang: `FixWaterPhysics`, `FixPhysicalPushForce`, `FixCruisingVehiclesSpeed` (hanya berpengaruh di atas 30 fps), `DontKillPedsOnCarJacking` (titik patchnya sudah dipakai fix FixPatch lain).

## Fix batch 33 (v1.33, fitur lanjutan dari JPatch)
| Kode | Perubahan |
|---|---|
| Y1 | lagu radio tidak dipotong; pemilihan lagu, ident, iklan, talk show, obrolan DJ memakai semua pilihan (`NoRadioCuts`) |
| Y2 | baris `carcols.dat` yang memakai angka desimal tetap terbaca (`CarColsDat_FixWrongValue`) |
| Y3 | granat, gas air mata, molotov, satchel memakai kolisi bola kecil, tidak tersangkut (`SmallerGrenadeCollision`) |
| Y4 | semak/tumbuhan tidak berkedip gelap (`FixBlinkingDarkBushes`) |
| Y5 | bola biliar tidak saling menempel (`FixPoolBallCollision`) |
| Y6 | Bravura di misi Four Dragons muncul di posisi & arah yang benar (`FourDragonsBravuraCoordFix`) |
| Y7 | penanda merah bisa dipasang di peta, ketukan di area tombol tidak memasang penanda (`FixRedMarkerUnplaceable`) |

Catatan Y6: JPatch menulis arah ke parameter skrip ketiga, padahal `SET_CAR_HEADING` hanya punya dua; di FixPatch arah ditulis ke parameter kedua (arah kendaraan).
Belum dipasang: `FixBurglaryHouseMarkers` (mengubah data pintu interior, perlu analisis lebih lanjut).

## Fix batch 34 (v1.34, sisa fitur JPatch)
| Kode | Perubahan |
|---|---|
| Z1 | jarak streaming dunia mengikuti FOV kamera (70/FOV), tanpa pengali tetap (`FixStreamingDistScale`) |
| Z2 | pemilih warna (kotak 8x8) membaca posisi sentuh dengan benar (`FixColorPicker`) |
| Z3 | HUD yang bisa diatur dapat diperkecil lebih jauh (`FixAdjustableSizeLowering`) |
| Z4 | mobil & ped di luar layar tidak cepat dihapus, seperti re3 (`Re3_ExtOffscreenDespRange`) |
| Z5 | kendaraan yang ditempelkan ke kendaraan lain tidak lepas saat berputar (`FixVehicleDetachmentAtRot`) |
| Z6 | tombol tembak kembali muncul untuk Firetruck, SWAT van, Predator (`ReturnShootBtnForVehicles`) |
| Z7 | animasi kena serang normal saat memegang parasut (`EquippedParaAttackAnimFix`) |
| Z8 | heli polisi saat kerusuhan tidak membuat anggota geng CJ panik saat misi (`SP_FixRiotHelicopterPanic`) |

Tidak dipasang: `RandomLicensePlates` (bertumpuk dengan V20), `FixPlanesGenerationCoords` (hook-nya pada fungsi kolisi kamera, belum jelas hubungannya), `HeliRotorBlur`, `SaveCameraPhotos`, `BringBackSkipButton_Texture`, `ParticlesJumpOffGround`, `FixBreakableGibsNightColours`, `FixBurglaryHouseMarkers` (besar, belum), fitur audio (`RadioBassEQ`, `AudioReverb`, `Mixtape`), `MultiTouch4`, mouse/gamepad, High FPS.

## Build
Termux: `pkg install clang lld && sh build.sh`. PC dengan NDK:
`CC=$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/clang sh build.sh`.

## Perbaikan v1.35

| | Masalah | Perbaikan |
|---|---|---|
| V14 | crash SIGILL saat model kendaraan dimuat (`CVehicleModelInfo::SetClump`, libGTASA+0x45E234): stub kembali ke 0x45E230, di tengah lompatan 16 byte yang ditulis PatchJump | stub sekarang ikut menjalankan `FindEditableMaterialList` lalu kembali ke 0x45E238, sesudah jendela patch |
| X15 | `GAGAL` saat menulis teks shader di rodata (izin RWX pada halaman yang sudah ditulis ditolak) | rodata dibuka RW saja, semua bagian ditulis sekali jalan |
| E2 | kait render/init terpasang walau batas bayangan gagal diubah | batas dicek dulu, kalau beda semua bagian E2 dilewati |
| H15 | dobel dengan G11 di 0x4E0CC4 | H15 dihapus, G11 tetap |

## Perbaikan v1.36

| | Masalah | Perbaikan |
|---|---|---|
| C3 | `simbol tidak ada: _ZN6CPools15ms_pObjectPoolE`, CObject::Create saat pool penuh tidak pernah terpasang (2 dilewati) | nama simbol salah ketik, yang benar `_ZN6CPools14ms_pObjectPoolE` |

## Fix batch 35 (v1.37, visual & gameplay dari JPatch)

| | Fix | Cara |
|---|---|---|
| B1 | baling-baling heli diam/berputar bergantian sesuai kecepatan rotor (`HeliRotorBlur`) | 4 panggilan `SetComponentAtomicAlpha` di `CHeli::Render` diganti, alpha dari kecepatan rotor / 0.2205 |
| B2 | serpihan objek pecah tidak terang sendiri di malam hari (`FixBreakableGibsNightColours`) | hook awal `BreakObject_c::Init`: warna material dikali rasio malam/siang (atau cahaya objek) sesuai `m_fDNBalanceParam`, lalu dikembalikan |
| B3 | penanda rumah misi pencurian muncul (`FixBurglaryHouseMarkers`) | `EnableBurglaryHouses` & `AddOne` di-hook: pintu "VGHSS1 " / "LAHSS1" yang tidak tersambung disambung ke "VGHSS1" / "LAHSS6" |
| B4 | partikel memantul dari tanah (`ParticlesJumpOffGround`) | `FxInfoGroundCollide_c::GetValue` (vtable) ditulis ulang: syarat pantul mobile tidak pernah terpenuhi |
| B5 | foto kamera di game tersimpan (`SaveCameraPhotos`, v1.38) | `MobileRender` & `RsGrabScreen` (GOT) di-hook: layar dibaca tanpa kilatan, dikompres `JPegCompressScreen` milik game di thread lain, disimpan ke `Pictures/GTA San Andreas/GTASA_tanggal_jam.jpg` (cadangan `Android/media/<paket>/Photos`). Lokasi file tercatat di FixPatch.log |

## Fix batch 36 (v1.39, audio dari JPatch)

| | Fix | Cara |
|---|---|---|
| U0 | MP3 lompat/seek lebih toleran (`FuzzySeek`) | flag mpg123 di `CAEMP3Decoder` 0x20 -> 0x2360 (2 titik) |
| U1 | gema lingkungan: terowongan, interior, garasi, dll. (`AudioReverb`) | `CAEAudioHardware::Service` & `PlaySound` (GOT): OpenAL EFX EAX reverb, 23 preset diatur dari `GetReverbEnvironmentAndDepth`, tiap suara disambung ke slot efek (kecuali flag 0x200). Kalau OpenAL tidak mendukung, log menulis `U1 gema: ... dimatikan` |
| U2 | bass radio (`RadioBassEQ`) | `SetBassEnhanceOnOff` dipaksa nyala lagi (2 titik), `SetBassEQ` dicatat, buffer stream mono diolah dua filter peaking (boost 80 Hz & 180 Hz, atau cut 80 Hz) sebelum `OALBuffer` |

## Batch 37 (v1.40, tweak opsional dari JPatch)

| | Tweak | Cara |
|---|---|---|
| P1 | ped & kendaraan terisi seperti PC (`Re3_PedSpawnDeoptimize`) | `CPopulation::Update` versi penuh dipanggil tiap frame (NOP 0x4D6424). Sedikit lebih berat di CPU |
| P2 | tanpa hambatan udara ekstra (`NoExtraAirResistanceFlag`) | `CCullZones::DoExtraAirResistanceForPlayer` selalu false |

Sudah ada sebelumnya, tidak dipasang dua kali: `DoubleReflectionsRenderSize` (bagian dari R5), `FixPlanesGenerationCoords` (G8), `WESTP` (A2).

## Batch 38 (v1.41, Mixtape dari JPatch)

Stasiun radio berisi lagu sendiri. Taruh file `.mp3 .ogg .m4a .wav .flac .opus .aac` di salah satu folder ini (dibuat otomatis saat game dijalankan), lalu buka ulang game:

- `Android/media/<paket game>/Mixtape` (paling gampang dibuka file manager)
- `Android/data/<paket game>/files/Mixtape`

Stasiun "Mixtape" muncul di antara Master Sounds/WCTR dan radio mati, juga di layar Audio. Kalau folder kosong, tidak ada yang dipasang.

| | Bagian | Cara |
|---|---|---|
| T1 | file & decoder | `GetDataStream` & konstruktor `CAEMP3Decoder` (GOT): ID lagu 0x4D580000+n memakai decoder pengganti dari MediaCodec di thread sendiri, dicampur ke mono 44100 Hz seperti stream radio game |
| T1 | tanpa tersendat | awal `CAEStreamThread::Service`: lagu ditahan sampai 4 detik pertama selesai didekode |
| T1 | urutan & lanjut | awal `QueueUpTracksForStation`, `ChooseAdvertIndex`, `TrackRadioStation`: acak tanpa mengulang sebelum semua lagu kebagian, tanpa iklan, dan lanjut dari posisi terakhir |
| T1 | stasiun dibuka | `CheckForStationRetune`, `RetuneRadio`, `DisplayRadioStationName`, layar Audio (5 kata) tidak lagi melompati stasiun 12; nama & ikon lewat `CText::Get` dan `RadioSelection` |

## Batch 39 (v1.42, sentuh 4 jari dari JPatch)

| | Fitur | Cara |
|---|---|---|
| K1 | 4 jari sekaligus, dari 2 (`MultiTouch4`) | `multiTouchEvent` & `multiTouchEvent4` (native) membaca pointer ID semua jari dari `MotionEvent`, dikirim sebagai satu event ke antrean game, lalu diurai di `NVEventGetNextEvent` menjadi `AND_TouchEvent`. `Points[2]` diganti versi 4 entri lewat GOT, batas `OS_Pointer*` & `LIB_Pointer*` dinaikkan ke 4. Beda dengan JPatch: field Java `Use2Touches` tidak diubah |

## Batch 40 (v1.43, lewati perjalanan misi dari JPatch)

| | Fitur | Cara |
|---|---|---|
| L1 | Tombol lewati perjalanan misi seperti PC (`BringBackTripSkip`, `BringBackSkipButton_Texture`) | Cabang akhir `UpdateSkip` (0x3CEA24) membaca widget 41. Kalau disentuh: layar gelap, lalu kode asli game memindahkan kendaraan ke tujuan dan memajukan jam. Tawaran berlaku 35 detik, hanya di dalam kendaraan |

Beda dengan JPatch: ikon `skipicon` benar-benar digambar (`Draw` widget ini aslinya kosong), tombol digeser ke kiri ikon senjata selama tawaran aktif, tombol Back Android tidak ikut melewati perjalanan, dan ada teks petunjuk karena `SKIP_1` tidak ada di GXT mobile. Tombol lewati cutscene tidak berubah.

## Batch 41 (v1.44, bug kecil dari paruh akhir JPatch)

Log AMLSpy yang jadi acuan batch 23-40 berhenti di `FixCollisionAllocatingData`, jadi opsi JPatch sesudahnya tidak tercatat. Mulai batch ini, titik patch dibaca langsung dari disassembly `OnModLoad`.

| | Masalah | Perbaikan |
|---|---|---|
| N1 | Sebagian corona hilang (`FixSomeCoronasRendering`) | antrean sprite digambar sebelum state render diganti |
| N2 | Pantulan cermin di interior buram (`BiggerMirrorsQuality`) | buffer cermin 1024x512 menjadi 2048x1024 |
| N3 | Bidikan bebas di layar sentuh tidak dianggap target (`FixPlayerAimingTasks`) | 7 pengecekan "hanya gamepad/mouse" dibuang |
| N4 | Warna air (`WaterColorFix`) | kecerahan ombak tidak lagi diskala ulang |
| N5 | Objek di balik kaca kurang satu slot (`Re3_InGlassRenderedPlus1`) | batas 31 menjadi 32 |
| N6 | Garis tepi radar selalu hitam (`FixRadarOutlineColor`) | memakai warna asli teksturnya |
| N7 | Pesawat hilang saat meledak (`PlaneExplodeDisappearFix`) | bangkai tetap terlihat dan bisa ditabrak |
| N8 | Objek yang sedang memudar digambar lagi di pass pantulan (`FixFadingInEntsRender`) | dilewati di pass itu |
| N9 | Penjahat menjerit saat kabur (`CriminalsDontScreamWhenFlee`) | parameter jeritan dimatikan |
| N10 | Sisa state pantulan di sebagian bangunan (`FixSkippedBuildingReflection`) | jalur alpha ikut mengembalikan env map |
| N11 | Utang streaming tekstur tidak pernah kembali ke 0 (`FixTextureStreamingDebt`) | nilai positif disimpan sebagai 0 |
| N12 | Plat nomor bergerigi (`SP_BilinearFilterForPlate`) | filter bilinear |
| N13 | Bayangan ped hilang saat naik/turun kendaraan (`FixShadowEnteringVehicle`) | kembali ke bayangan biasa kalau bayangan real-time tidak dipakai |
| N14 | Lampu mobil tidak dikenali kalau teksturnya dari TXD lain (`FixColoredVehicleLights`) | dibandingkan lewat nama juga |
| N15 | Ped seperti di lantai licin saat berjalan di atas objek (`MTA_FixIceFloor`) | koreksi pijakan hanya saat diam |
| N16 | Bom di motor hilang / tanpa pemilik setelah disimpan di garasi (`SP_FixStoredCarBombs`) | dipulihkan setelah `CStoredCar::RestoreCar` |

Sudah tertutup fix lain (tidak dipasang dua kali): `SP_AIAccuracyAfterVehicle` (G1), `SP_FixFragileSecuricars` (G3), `SP_FixGangWarFriendlyBlips` (G10), `SP_FixVehicleDoubleExplosion` (G14), `SP_FixBikerCopDriveBy` (G15), `SP_FixExplodedCarWheels` (G16), `SP_AllowCopBikerPedFromScript` (G22), `SP_PassengersCommentRunOver` (A7), `FixVehicleHierarchyTypos` (V9), `SP_VehicleAnimations` (V10), `SP_FixWeaponsRendering` (V21). `BuffStreamingMem` & `IncreasedRenderBuffer` bagian LimitAdjustment. `SP_TwoPlayerModeFixes` tidak dipakai di mobile.

## Batch 42 (v1.45, sisa bug dari JPatch)

Nama fungsi yang disandikan di JPatch dibaca dengan menjalankan `OnModLoad`-nya di emulator (Unicorn).

| | Masalah | Perbaikan |
|---|---|---|
| S1 | Ped berdiri di api tapi tidak terbakar (`PedsCatchingInFire`) | ped dalam jarak ~1,1 m dari api di tanah ikut terbakar (bukan CJ, bukan yang di kendaraan) |
| S2 | Ped terbakar yang naik mobil membuat mobilnya langsung terbakar (`DontGiveCarHealthFromBurningPed`) | nyawa mobil tidak dipaksa jadi 75 |
| S3 | Kaca depan utuh setelah mobil meledak (`CarExplosionBreaksGlass`) | kaca depan lepas |
| S4 | Skimmer & kendaraan tanpa data roda (`Skimmer20HandlingLittleFix`) | nilai bawaan roda dibetulkan |
| S5 | Simpanan rusak kalau game mati saat menyimpan (`SafeSaving`) | ditulis ke `.tmp`, `fsync`, baru menggantikan file lama. Gagal = file lama tetap ada |
| S6 | Simpan saat pause berjalan di thread lain sementara game masih jalan (`SafeSaving`) | dijalankan di thread game (awal `Idle`), menunggu maks. 1,5 detik |
| S7 | File di atas 2 GB (`Fix4GFiles`) | posisi `fseek` tidak dianggap negatif |
| S8 | Target render dihapus saat masih aktif (`FixRenderTargetDeleteCulling`) | dilepas dulu |
| S9 | Pool objek penuh, objek baru gagal dibuat (`Re3_FreePlaceInObjectPool`) | satu serpihan sementara dihapus |
| S10 | Kaca mobil hilang satu sisi saat lampu menyala (`FixWindowsCullingWithHeadlights`) | culling dimatikan setelah sorot lampu |
| S11 | Save yang sudah terlanjur rusak tidak bisa dimuat | save sebelumnya di slot yang sama disimpan sebagai `<nama>.b.bak`. Sebelum save pertama dibaca (`GenerateGameFilename`), slot yang rusak diganti cadangannya; yang rusak jadi `<nama>.b.rusak`. Slot yang tidak ada tidak dihidupkan lagi. Berkasnya `src/fix/save_guard.inc`, ujinya `test/save_guard.c` (game dimatikan paksa di setiap langkah) |

`FixCollisionAllocatingData` sudah ada (C2). `GetCompositeMatrixFixPossibleCrash` tidak dipasang: isinya membuang pembaruan posisi suara api, jadi suara api kendaraan yang berjalan tertinggal.

## Batch 43 (v1.46, fitur visual & bidik dari JPatch)

| | Fitur | Cara |
|---|---|---|
| Q1 | Tekstur animasi (`EnableAnimatedTextures`) | animasi UV yang dimatikan di mobile dinyalakan, pembaca datanya dibetulkan untuk 64-bit |
| Q2 | Sirip kedua Stuntplane & Beagle ikut bergerak (`ExtraPlaneAnimations`) | putaran sirip pertama disalin setelah `CPlane::PreRender` |
| Q3 | Beberapa roda lepas saat mobil meledak (`AllowMultipleWheelsBeExploded`) | digabung ke G16: 1 sampai 4 roda |
| Q4 | CJ di quad, gokart, Vortex, perahu terbuka ikut kehujanan (`ExtendOpenTopVehicles`) | `IsOpenTopCar` diperluas |
| Q5 | Warna HUD seperti PC (`PCHudColors`) | `emu_GammaSet` dimatikan |
| Q6 | Penyembur api, semprotan, pemadam mengikuti kamera (`AreaEffectWeaponsCameraAim`) | arah tembak dari `Find3rdPersonCamTargetVector`, badan CJ ikut menunduk/mendongak |
| Q7 | Kunci target jarak dekat ke ped mana saja (`MeleeLockOnAnyPed`) | ketuk ped untuk mengunci, juga di mode bidik bebas |
| Q8 | Tombol yang ditahan tidak lepas karena jari bergeser sedikit (`WidgetHoldingMaxShift`) | batas 10 piksel mengikuti resolusi layar |

`HookSlot` tidak lagi mengunci halaman yang memuat `.data` (penting juga untuk HP dengan halaman 16 KB).

Tidak dipasang: `RoadsignFontHQ` (menyusul di batch 54), `PCBoatsSteering` (menyusul di batch 52), `AllowGangWarsWantedLvl` (menyusul di batch 53).

## Batch 44 (v1.47, kaki ped mengikuti permukaan dari JPatch)

| | Fitur | Cara |
|---|---|---|
| J1 | Telapak kaki CJ & ped pas di tangga, trotoar, dan lereng (`PedsIK`) | setelah `CPed::PreRenderAfterTest`: tanah dicari di bawah tengah, tumit, dan ujung tiap kaki, lalu paha & betis diputar dengan IK dua tulang |

Berlaku untuk ped yang berpijak, tidak di kendaraan, dan masih hidup. Penuh sampai 15 m dari kamera, memudar sampai 25 m. Kaki yang sedang diangkat saat melangkah dibiarkan. Paling banyak 7 pengecekan tanah per ped per frame.

## Batch 45 (v1.48, jalan sambil membidik dari JPatch)

| | Fitur | Cara |
|---|---|---|
| R1 | CJ bisa jalan saat membidik orang pertama: sniper, roket, kamera (`1stPersonAimingWalking`) | joystick kiri tidak lagi dipakai kamera untuk membidik (7 cabang), `GetPedWalk*` & `PlayerControlZeldaWeapon` tidak lagi menolak mode ini |

Bidikan tetap lewat usap layar. Joystick kiri tidak lagi bisa dipakai untuk mengarahkan bidikan di mode ini.

Sisa JPatch yang tidak dikerjakan:
- `LowerThreadsSleeping`: jeda 30 us menjadi 8 us, CPU lebih sibuk tanpa hasil yang terasa.
- `OptimiseTextureSearching`: hanya mempercepat hitungan nama tekstur saat loading.
- `OptimizeShaderLookup`, `OptimizeSkinMatrixUploads`, `OptimizeRenderTargetMemory`: ada di batch 50. Versi NEON belum, hasilnya belum pernah diukur.
- Khusus perangkat/APK: `FixHuaweiCrash`, `FixXclipseCrash`, `RemoveSocialClub`.

## Batch 46 (v1.49, bidik dengan giroskop dari JPatch)

| | Fitur | Cara |
|---|---|---|
| Y1 | Membidik dengan memutar HP (`GyroscopeAiming_FirstPerson`, `GyroscopeAiming_ThirdPerson`) | sudut kamera bidik digeser menurut putaran HP sebelum kamera dihitung |

- Setelan: Options > Controls > **Gyroscope Aiming**: Off, 50%, 100%, 150%, 200%, 300%, 400%, 500%. Bawaan Off. 100% = kamera berputar sebanyak HP diputar.
- Barisnya tampil di menu asli dan ModernUI, dan nilainya ikut tersimpan di file setelan game. Slot yang dipakai adalah `MS_ReplayKit` (rekam layar iPhone), yang di Android tidak berguna.
- Berlaku untuk bidik orang ketiga, sniper, kamera, dan minigun helikopter. Peluncur roket ditambahkan sendiri (di JPatch tidak ikut).
- Tidak ikut campur saat tangan kosong atau sedang mengunci target. Bidikan lewat usap layar tetap jalan bersamaan.
- Sensor hanya menyala saat membidik dan mati 1 detik sesudahnya.
- HP tanpa giroskop: barisnya tidak ditampilkan.

## Batch 47 (v1.50, fitur JPatch yang terlewat)

| | Fitur / masalah | Cara |
|---|---|---|
| Y2 | Kamera idle (`IdleCamera`): 90 detik CJ berdiri diam tanpa sentuhan, kamera menyorot CJ, ped, dan kejadian di sekitar | `CIdleCam::Run` dijalankan setelah kamera belakang CJ dihitung. HUD & tombol layar disembunyikan selama itu |
| Y3 | Zoom orang pertama lemah di layar lebar (`Fix1stPersonZoomFOV`) | tambahan FOV layar lebar ikut mengecil saat di-zoom. Contoh rasio 20:9: zoom sniper penuh dari 37 derajat menjadi 20 |
| Y4 | Nozzle Hydra manual (`HydraManualNozzles`) | tombol tangan (widget 66) membalik arah semburan, penuh dalam 4 detik |
| Y5 | Rangka awal ped/objek ber-skin terisi data salah (`SP_StreamingMemoryBug`) | `RunUVAnim` dimatikan selama `CClumpModelInfo::CreateInstance`. Efek samping Q1 sejak v1.46 |

- Y2 beda dari JPatch: sentuhan layar menghentikannya. Di mobile waktu sentuhan terakhir tidak pernah dicatat, jadi versi JPatch hanya berhenti kalau CJ bergerak. Hitungannya juga tidak jalan saat kontrol pemain dimatikan skrip.
- Y4 beda dari JPatch: nozzle tetap otomatis (gas & rem) sampai tombolnya diketuk pertama kali.

Opsi JPatch lain yang tidak dipasang: `PlaneRotorBlur` & `NoVehicleFOVEffect` & `AlwaysDrawWantedStars` (bawaan JPatch juga mati), `MorePeds` (lebih berat, bertumpuk dengan P1), `PCStyledMoney` & `Allow44100HzAudio` (menyusul di batch 56), `BrokenLetterSizeInMenu` (menyusul di batch 55), `DynamicStreamingMem` & `IS_UnloadUnusedModels` (bagian LimitAdjustment).

## Batch 48 (v1.51, FPS tinggi 60/90/120: fisika, bidikan, dan pengatur waktu)

Banyak hal di game dihitung sekali per frame, jadi berubah kalau FPS naik. Konstantanya diganti nilai yang dihitung ulang tiap frame menurut lama frame. **Di 30 FPS hasilnya sama persis dengan sebelumnya.** FPS-nya dinaikkan lewat `fps_limit` di `LimitAdjustment.ini` (biarkan `exact_clock=1`).

Sumber titik: JPatch (RusJJ) dan sa_modern (Almamu, GPLv3). Setiap titik dicek lagi ke kode mesin versi Android.

| | Masalah di atas 30 FPS | Asal |
|---|---|---|
| HF1 | Mobil & motor mengerem sendiri saat gas dilepas | sa_modern |
| HF2 | Mobil sulit berputar di udara | JPatch |
| HF3 | Setir belakang & putaran burnout berlebihan | JPatch |
| HF4 | Roda yang bebas berhenti terlalu cepat | JPatch |
| HF5 | Rem & mesin perahu terlalu responsif | JPatch |
| HF6 | Baling-baling heli siap terbang terlalu cepat | JPatch |
| HF7 | Kendaraan mengerem berlebihan saat CJ mau keluar | JPatch |
| HF8 | Pintu mobil tidak menutup sendiri, bodi berayun berlebihan | sa_modern |
| HF9 | Mobil terbakar meledak lebih cepat | JPatch |
| HF10 | Benda sulit mengapung, mobil langsung tenggelam | sa_modern |
| HF11 | Suara mesin naik-turun terlalu cepat | JPatch |
| HF12 | Kamera mabuk berputar terlalu cepat | JPatch |
| HF13 | Kamera tertinggal di belakang CJ yang bergerak cepat | sa_modern |
| HF14 | Awan bergerak terlalu cepat | JPatch |
| HF15 | Roda depan mobil AI hampir lurus saat belok | sa_modern |
| HF16 | Luka karena kehabisan napas tidak sesuai | JPatch |
| HF17 | Ketukan tombol lari/renang/kayuh kurang berpengaruh | sa_modern |
| HF18 | 82 pengatur waktu lambat 4% di 60 & 120 FPS (hitung mundur misi, gang war, rekor stunt, pesan layar, dll.) | sa_modern, JPatch |
| HF19 | Naik ke permukaan saat berenang | JPatch |
| HF20 | Pecahan kaca berputar terlalu cepat | JPatch |
| HF21 | Semburan meriam air memendek | sendiri |
| HF22 | Pintu, gerbang, lift, dan objek putar milik misi bergerak terlalu cepat | sa_modern |
| HF23 | Lampu sorot misi bergerak terlalu cepat | JPatch |
| HF24 | CJ mendorong mobil terlalu kuat | JPatch |
| HF25 | Pilox, pemadam, penyembur api boros peluru & terlalu kuat | sa_modern |

G15 (jalan sambil membidik) disesuaikan: langkah 30 FPS hanya dipakai untuk awal gerak, sesudahnya waktu asli.

Tidak diikuti dari JPatch:
- `FixWaterPhysics` (kecepatan renang): versi Android sudah membagi gerak dengan lama frame, jadi renang sudah benar.
- `FixCruisingVehiclesSpeed`, `FixVehiclesSpeedHighFPS` (heli AI): kecepatannya sudah berbasis waktu.
- `FixPhysicalPushForce` untuk tabrakan antar kendaraan: membuat tabrakan berat sebelah, jadi hanya bagian CJ/ped yang dipakai.
- `FixHighFPSOpcode034D/E` & `FixHighFPSWaterCannons`: diganti cara lain (parameter yang digeser JPatch bukan langkahnya).
- `FixHighFPSTimer`: hanya berlaku di atas 5.000 FPS.

Efek, partikel, dan klakson AI ada di batch 49.

## Batch 49 (v1.52, FPS tinggi bagian 2: efek, partikel, api, streaming)

Asap, debu, percikan, dan hujan dibuat sekali per frame, jadi di 120 FPS jumlahnya 4x lipat. Selain kelihatan terlalu tebal, tempat partikel cepat penuh dan FPS turun. Sekarang jumlah per detiknya tetap seperti di 30 FPS. **Di 30 FPS jumlahnya tidak berubah.**

| | Masalah di atas 30 FPS | Asal |
|---|---|---|
| HF27 | Asap knalpot makin tebal | sa_modern |
| HF28 | Asap ban, debu, pasir, lumpur, rumput, percikan pelek makin tebal | sa_modern |
| HF29 | Cipratan kapal & Skimmer menipis lalu hilang | sa_modern |
| HF30 | Cipratan saat berenang & menyeberang air makin tebal | sa_modern |
| HF31 | Hujan & badai pasir makin tebal, suara hujan di mobil memenuhi saluran suara | sa_modern |
| HF32 | Percikan hujan, tetesan air, dan semburan darah di ped makin tebal | sa_modern |
| HF33 | Asap benda terbakar makin tebal | sa_modern |
| HF34 | Asap pesawat (rusak, terbakar, semprot, akrobat), roda melayang, meriam air, ekor partikel, percikan gesekan bodi | sa_modern, meriam air sendiri |
| HF35 | Asap heli & pesawat yang terbakar | sa_modern |
| HF36 | Jejak asap roket | sa_modern |
| HF37 | Semburan bahan bakar saat mobil meledak | sa_modern |
| HF38 | Api menjalar, gas air mata, dan ledakan susulan terjadi lebih sering | sendiri |
| HF39 | Lens flare & silau matahari berkedip terlalu cepat | sa_modern |
| HF40 | Ceceran darah ped terluka terlalu rapat & berhenti lebih cepat | sendiri |
| HF41 | Klakson AI lebih pendek | sendiri |
| HF42 | Putaran bola biliar, benda, dan mobil yang diatur misi | sa_modern |
| HF43 | Parasut turun terlalu pelan | sa_modern |
| HF44 | Kamera idle & kamera sinematik cepat berpindah karena terhalang sebentar | sa_modern |
| HF45 | Bumper & kap longgar berayun berlebihan | sa_modern |
| HF46 | Mesin panen: hitungan potongan & darah | sendiri |
| HF47 | Model ped & mobil di jalan berganti terlalu sering (banyak baca penyimpanan) | sa_modern |

Belum/tidak diambil: bagian bergerak kendaraan (forklift, Dumper) hanya lebih lambat 4% di 60-120 FPS, motor diam bergoyang baru muncul di atas 200 FPS, rak bola biliar sudah berbeda sejak 30 FPS.

## Batch 50 (v1.53, shader & memori render)

Tidak mengubah gambar. Yang dikurangi hanya memori dan kerja CPU di jalur gambar.

| | Masalah | Cara | Asal |
|---|---|---|---|
| RM1 | Tiap target render (layar, bayangan, pantulan) punya buffer warna yang tidak pernah dipakai | buffer itu tidak dibuat; ukuran yang dihemat ditulis di log | JPatch (`OptimizeRenderTargetMemory`) |
| RM2 | Shader menumpuk di sedikit laci, jadi pencariannya panjang | laci dipilih dari semua bit | JPatch (`OptimizeShaderLookup`) |
| RM3 | Data tulang ped dikirim ulang untuk tiap bahan | dikirim sekali selama tidak berubah | JPatch (`OptimizeSkinMatrixUploads`) |
| RM4 | Antrean perintah gambar mengunci & membuka mutex 2x untuk tiap perintah | antrean satu penulis satu pembaca tanpa kunci, diambil sekaligus banyak | sendiri |
| RM5 | Antrean 1 MB cepat penuh, thread game berhenti menunggu | 4 MB | JPatch (`IncreasedRenderBuffer`), ukuran sendiri |

Uji otomatis: setelah sekitar 600 frame main, cara lama dan baru (RM3-RM5) bergantian 24 x 130 frame, lalu log berisi baris `UJI render` (waktu CPU thread game & thread gambar, waktu tunggu, jumlah perintah). Kalau cara baru lebih berat dari 2%, FixPatch kembali ke cara lama sendiri.

Hasil di HP pemilik (v1.53, 60 FPS): CPU game 4,33 -> 3,82 ms, CPU gambar 5,83 -> 5,95 ms, menunggu 0,56 -> 0,22 ms per frame. Total CPU -3,7%.

## Batch 51 (v1.54, v1.56, ped & mobil lebih banyak dari JPatch)

| | Bagian | Asli | Sekarang | JPatch |
|---|---|---|---|---|
| PM1 | batas ped (Visuals rendah) | 25 (17) | 35 (28) | `BuffMaxPedsCount` |
| PM2 | batas mobil jalan | 12 | 20 | `BuffMaxCarsCount` |
| PM3 | kepadatan ped saat memunculkan ped | 1x | 1,25x | `MorePeds` (skala bawaan) |

Jumlah per zona & jam tetap dari `popcycle.dat` (paling banyak 20 ped & 18 mobil), jadi di pusat kota siang hari targetnya sekitar 25 ped & 18 mobil. Mobil parkir dan menu Traffic seperti aslinya.

v1.54-v1.55 memakai pengali sendiri lewat menu Traffic (Heavy 2x, Very Heavy 3x, parkir ikut dikali). Sudah dicabut di v1.56 supaya sama dengan JPatch. Lima menit pertama main, log berisi `PM 1 menit` (jumlah nyata di jalan).

## Batch 52 (v1.55, kemudi perahu ala PC)

| | Bagian | Cara | Asal |
|---|---|---|---|
| PB1 | belok sedikit terasa halus, belok penuh tetap sama | sudut kemudi = posisi kemudi dikuadratkan (50% jadi 25%, 100% tetap 100%), seperti PC | JPatch (`PCBoatsSteering`) |
| PB2 | rem & mundur perahu tidak pernah aktif di atas sekitar 61 FPS (kesalahan HF5 di v1.51-v1.54) | pedal tidak dilepas selama tombol ditekan lebih dari setengah | sa_modern |

Berlaku untuk semua perahu yang dikemudikan pemain. Skimmer memakai kemudi pesawat, jadi tidak berubah.

## Batch 53 (v1.57, bintang saat gang war dari JPatch)

| | Mobile asli | Sekarang (seperti PC) |
|---|---|---|
| Gang war dimulai, atau wilayah CJ mulai diserang | bintang dihapus & dikunci di 0 | bintang tetap |
| Wilayah diserang, CJ masih jauh | tidak bisa dapat bintang | bintang naik seperti biasa |
| Sedang bertempur | bintang 0 | bintang lama tetap ada; kejahatan baru tidak menambah bintang |
| Gang war selesai | bintang dihapus, batasnya dipaksa 6 | bintang tetap, batas dari misi tidak diubah |

GB1 (`AllowGangWarsWantedLvl`): empat panggilan di `CPad::Update` dibuang.

## Batch 54 (v1.58, huruf rambu jalan HQ dari JPatch)

| | Asli | JPatch (`RoadsignFontHQ`) | Sekarang |
|---|---|---|---|
| Ukuran huruf | selalu 8x16 piksel | mengikuti lebar tekstur `roadsignfont` | mengikuti lebar tekstur; tekstur asli diganti huruf bawaan 32x64 |
| Tanpa tekstur pengganti | kabur | tetap kabur | tajam |
| Dilihat dari jauh | mipmap dibuat tapi tidak dipakai | sama | mipmap dipakai |

RS1: `CCustomRoadsignMgr::CreateRoadsignTexture` ditulis ulang. Tekstur pengganti `roadsignfont` (lebar pangkat dua di atas 32, 4 kolom x 32 baris huruf) otomatis didahulukan. Memori sekitar 170 KB per baris tulisan 16 huruf (asli 11 KB).

Huruf bawaan: [Barlow Condensed](https://github.com/jpt/barlow) SemiBold (Copyright 2017 The Barlow Project Authors, SIL OFL 1.1, lihat `src/Barlow-OFL.txt`), lebarnya disesuaikan dengan huruf asli game. Panah dan pesawat digambar sendiri.

## Batch 55 (v1.59, tiga fix kecil terakhir dari JPatch)

| | Masalah | Perbaikan |
|---|---|---|
| SX1 | Lebar huruf di peta menu kadang salah (`BrokenLetterSizeInMenu`) | mode lebar huruf diatur sebelum `Menu_MapRender` |
| SX2 | Kencan Michelle: saat dia mau menyetir, CJ tertinggal di luar mobil (`MichelleDatingFix`) | opcode 039E (tidak bisa ditarik keluar mobil) diabaikan untuk skrip `gfdate`. Di skrip PC, tanda untuk pacar CJ memang tidak ada |
| SX3 | Bintang suap San Fierro (Doherty) ada di dalam gedung (`FixStarBribeInSFBuilding`) | dipindah ke trotoar di luar dinding timur, (-2115, 96,4, 35,25). Berlaku untuk game baru dan simpanan lama |

SX3 beda dari JPatch: JPatch memindahkannya ke x = +2120 (salah tanda, jadi di tempat yang sama sekali lain). Titik di sini dihitung dari data kolisi peta.

## Batch 56 (v1.60, pilihan dari JPatch)

| | Fitur | Cara |
|---|---|---|
| MN1, MN2 | Uang di HUD selalu 8 angka seperti PC, `$00001234` (`PCStyledMoney`) | `sprintf` di `CWidgetPlayerInfo::Draw` diganti; ukuran huruf memakai ukuran 8 angka milik game |
| AU1 | Keluaran suara diminta 44100 Hz (`Allow44100HzAudio`) | angka 22050 pada atribut konteks OpenAL diganti 44100 |

- MN1 beda dari JPatch: utang ditulis `-$0000500`. Di JPatch tanda minusnya muncul dua kali (`-$-000500`).
- AU1: backend OpenSL di versi 2.10 selalu memaksa 44100 Hz (`opensl_reset_playback`), jadi biasanya tidak ada bedanya. Hanya berpengaruh kalau OpenAL jatuh ke backend AudioTrack. Log menulis `AU1 keluaran suara: ... Hz`.
- `RandomLicensePlates` dan `AllowLicensePlatesForAllCars` sudah tercakup V20 (batch 21).

## Batch 57 (v1.61, bug di skrip misi)

Sumber: [sa_scm_sources](https://github.com/Almamu/sa_scm_sources) & sa_modern (Almamu), sebagian dari SilentPatch. Bug-nya dicatat untuk PC; tiap titik dicocokkan dengan skrip Android 2.10 yang dibongkar (`tools/scm`). OBB tidak diubah, skrip dibetulkan di memori. Titik yang byte-nya tidak cocok (skrip lain/mod) dilewati.

SK1, terlalu cepat di atas 30 FPS (di 30 FPS tidak berubah):

| Skrip | Bug | Asli di 120 FPS | Sekarang |
|---|---|---|---|
| GUNS1 (Home Invasion), BURGJB (bongkar rumah) | meter suara turun terlalu cepat | 100 jadi 30 dalam 1 detik | 74, sama dengan 30 FPS |
| RYDER3 (Catalyst) | tenaga lempar peti langsung penuh | 0,17 detik | 0,67 detik |
| BLACKJ, WOF, POOL2, LOWR, SWEET6 | tombol taruhan ditahan: angka naik/turun terlalu cepat | 120 langkah per detik | 30 |
| POOL2 (biliar) | putaran bola putih & bola pelan cepat hilang, gerak tongkat dan animasi pukulan terlalu cepat | putaran tersisa 9% setelah 1 detik | 55% |
| PLCHUTE (parasut) | belok, miring, dan perubahan kecepatan turun terlalu cepat | berputar 202 derajat dalam 1 detik | 30 |
| GYMBENC, GYMDUMB | gerak beban mengejar terlalu cepat | 0,03 detik | 0,13 detik |
| GYMBENC, GYMDUMB, GYMBIKE, GYMTREA | menu gym bisa langsung tertutup (batas 20 frame) | 0,17 detik | 0,67 detik |
| DSKOOL, BSKOOL, BOAT | layar pelajaran memudar terlalu cepat | 0,42 detik | 1,69 detik |
| ROULETE | chip ditahan sedikit lebih cepat | 12 per detik | 10 per detik |

SK1, tidak tergantung FPS:

| Skrip | Bug | Perbaikan |
|---|---|---|
| utama | "Quadruple Insane Stunt Bonus" tidak pernah bisa didapat | syarat tinggi 4 meter membaca tinggi lompatan, bukan angka di belakang komanya |
| CASINO6, HEIST3, MANSIO2, BURGLAR, GFDATE | senjata tangan yang diberi misi (0 peluru) tertukar otomatis dengan senjata di jalan | diberi 1 peluru (6 tempat) |
| DSKOOL, BSKOOL (SK3) | sekolah bisa menghapus objek peta | nomor kerucut lama dikosongkan di awal misi |

SK2 (Cop Wheels): kecepatan negatif untuk mobil di belakang truk menjadi 255. Sekarang 0.

Tidak perlu di Android: Air Raid mengambil senjata berat (skrip Android sudah mengembalikannya), bidikan biliar terlalu cepat (Android memakai geseran jari), menu gym tertinggal (menu Android berbeda). Belum diambil: satu urutan tugas penjaga klub striptis tidak dihapus (baru terasa setelah puluhan kunjungan, perlu menambah instruksi).

Sudah ada sebelumnya: SWEET5 & WUZI1 (M8), tanggal gym (M7), titik simpan Madd Dogg (M3), burung Ice Cold Killa (G21).

## Batch 58 (v1.62, sisa bug kode dari sa_modern)

| | Masalah | Perbaikan |
|---|---|---|
| QB1 | Setang Quadbike berputar sendiri saat pelan, mundur, atau menembak, padahal tangan CJ diam | target miring dianggap 0 selama animasi itu berjalan (dari SilentPatch, MIT; Wesser). Motor lain tidak disentuh |

Dicek di kode 2.10 dan tidak perlu difix di Android:

| Bug di PC | Di Android |
|---|---|
| Wilayah geng rusak kalau jauh di luar peta | posisi sudah dibatasi sampai 2999 (`GetCurrentZoneLockedOrUnlocked`) |
| Macet di layar hitam saat masuk/keluar interior | `CdStreamSync` memakai mutex per saluran, sinyalnya tidak bisa terlewat |
| Panah awal minigame lowrider & dansa terlalu cepat | waktu lagu dibaca dari posisi putar OpenAL yang sebenarnya |
| Baju CJ tidak tertiup angin di Quadbike | sudah dicakup Q4 (batch 43) |

## Batch 59 (v1.63, enam bug terakhir dari sa_modern)

| | Masalah | Perbaikan |
|---|---|---|
| FL1 | Tangga mobil pemadam Firela tidak bisa dinaikkan | tombol hidrolik muncul seperti di Packer: ketuk = naik, ketuk lagi = turun. Firela tidak pernah muncul sendiri di jalan (`ignore` di `vehicles.ide`), jadi perlu dimunculkan lewat mod |
| GC1 | "Good Citizen Bonus" tidak pernah didapat | memukul penjahat yang sedang kabur dari polisi, tanpa bintang: $50, pesan besar, dan ucapan polisi. Sekali per ped |
| CW1 | Senjata tangan & parasut dari cheat tertukar otomatis dengan senjata di jalan | diberi 1 peluru, bukan 0 (pisau, gergaji mesin, dildo, katana, parasut) |
| PJ1 | Cat (paint job) hilang kalau mobil disimpan sebelum sempat digambar | cat yang baru diminta ikut dihitung |
| ST1 | Jarak dalam kaki di Stats 1,6% terlalu panjang | 1 kaki = 0,3048 m, bukan 0,3 m |
| MF1 | Bulan selalu purnama | fase mengikuti tanggal di game: purnama sekitar tanggal 1 dan 31, paling tipis sekitar tanggal 15 |

GC1, CW1, PJ1, ST1 mengikuti SilentPatch (MIT, Silent). MF1 beda cara: PC menggambar bayangan bulan ke alpha layar (aap), tapi layar game di Android (RGB565) tidak punya alpha, jadi bulannya digambar sebagai kisi 24 baris yang gelap di bagian bayangan (`src/moon_phase.inc`). FL1 dibuat sendiri karena kontrolnya layar sentuh.

## Batch 60 (v1.64, dari MTA:SA dan gtasa_crashfix)

Sumber: [mtasa-blue](https://github.com/multitheftauto/mtasa-blue) (GPLv3). [gtasa_crashfix](https://github.com/Whitetigerswt/gtasa_crashfix) adalah salinan lama dari berkas crash MTA, tidak ada isi tambahannya. Kode ditulis ulang.

| | Masalah | Perbaikan |
|---|---|---|
| XP1 | Satu ledakan melukai mobil/ped/benda yang sama 2-4 kali kalau ia ada di perbatasan sektor peta (tiap 50 m) | setiap benda kena sekali per ledakan |
| HF48 | FPS tinggi: angka uang di HUD berputar terlalu cepat | kecepatan 30 FPS |
| HF49 | FPS tinggi: gumpalan kabut terbang terlalu cepat | kecepatan 30 FPS |
| HF50 | FPS tinggi: pecahan kotak/pagar hilang terlalu cepat | umur 30 FPS |
| CG1, CG2 | Crash: ped ditarik keluar / mati di mobil yang sudah hilang | tugasnya diakhiri |
| CG3 | Crash: CJ bertanda "di mobil" tanpa mobil | tandanya dibuang |
| CG4 | Crash: pintu garasi tanpa benda asal | dilewati |
| CG5 | Crash: model kendaraan (mod) tanpa `wheel_xx_dummy` | posisi roda 0 |
| CG6 | Crash: langkah kaki ped tanpa animasi | dilewati |
| CG7 | Crash: `carcols.dat` (mod) berisi mobil yang tidak ada | barisnya dilewati, namanya ditulis di log |
| CG8 | Macet: posisi kereta di rel rusak (NaN/tak hingga) | kereta kembali ke awal rel |

CG1-CG8 hanya penjaga: tidak terasa apa-apa sampai kejadian itu muncul, lalu log menulis `CGn crash dicegah: ...` (sekali per jenis).

Dicek dan tidak perlu di Android: `FinishAnimFallOutCB`, `CTaskComplexCarSlowBeDraggedOut`, `ProcessVerticalLine` (sudah menjaga penunjuk kosong), nama tekstur panjang di `FindTextureCB` dan ukuran roda Skimmer/perahu di `vehicles.ide` (kodenya sudah berbeda/diberi nilai awal), kedalaman menyelam dan kecepatan renang (sudah dibagi langkah waktu), batas "mobil diam 10 frame". Tidak berlaku: semua yang memakai Direct3D 9, dan crash karena server MTA menghapus elemen atau mengganti model saat bermain.

## Batch 61 (v1.65, dari gtasa_vita dan Framerate Vigilante)

| | Masalah | Perbaikan |
|---|---|---|
| HD1 | Tekstur CJ (kulit, baju, tato, rambut) memakai versi setengah ukuran, padahal versi penuhnya ada di OBB | `texdb/playerhi` dipakai (2x lebih tajam, mis. 256 -> 512). Kalau berkasnya tidak ada, tetap yang biasa. Mod baju yang mengganti `texdb/player` tidak akan terlihat, harus diganti di `playerhi` |
| RV1 | Tombol Resume hanya melihat simpanan otomatis & checkpoint | memuat simpanan paling baru dari semua slot |
| HF51 | FPS tinggi: CJ yang berenang lambat mengikuti naik turunnya ombak | batas kecepatan 30 FPS |

Sumber: [gtasa_vita](https://github.com/XirXes/gtasa_vita) (MIT, Andy "TheFloW" Nguyen dkk.) untuk HD1 & RV1, [Framerate Vigilante](https://github.com/GTAmodding/FramerateVigilante) (MIT, Junior_Djjr dkk.) untuk HF51. Kode ditulis ulang.

Isi lain Framerate Vigilante sudah tercakup (HF3, HF4, HF6, HF7, HF8, HF10, HF19, HF24, HF30, G10, G15, H14) atau sudah benar di Android (kecepatan renang & menyelam, sirene memakai ketukan layar). Isi lain gtasa_vita sudah tercakup (X1 bobot vertex, G9 roda pendarat, N3 bidik bebas, H20 cheat, F2, X23, U0, AU1, RM3) atau khusus Vita/gamepad. [opensa-plugin](https://github.com/shadergz/opensa-plugin) hanya kerangka hook, tidak berisi fix.

## Batch 62 (v1.66, fitur yang ada di gamenya tapi tidak pernah dijalankan)

| | Keadaan di Android | Sekarang |
|---|---|---|
| PF1 | Kabut di atas air: kodenya utuh, tidak pernah digambar | muncul sekitar jam 5-7 pagi di San Fierro dan saat hujan di pedesaan |
| PF2 | Gumpalan kabut melayang saat San Fierro berkabut: sama | muncul saat cuaca berkabut di San Fierro |
| PF3 | Awan tebal yang bisa ditembus pesawat: sama | muncul mulai ketinggian 220 m |
| VB1 | Setelan "Vibration Feedback" tidak berfungsi (pustaka getarnya dibuang dari versi 64-bit) | HP bergetar saat tabrakan, ledakan, tembakan, petir, dan perintah skrip; lama & kuatnya dari gamenya |

- PF1-PF3 hanya jalan kalau Visual Effects di menu Display ada di dua tingkat teratas (syarat yang sama dengan burung).
- PF1: PC memakai 26 lapis tipis, di sini 7 lapis yang lebih tebal; hasil akhirnya sama (40%) tapi kerja GPU seperempatnya. PF2: 1,5x lebih tebal dari PC karena layar game di Android 16 bit.
- HF49 (v1.64) baru berguna sekarang: sebelumnya kabut yang diperbaikinya tidak pernah digambar.
- VB1 dimatikan lewat setelan "Vibration Feedback". Log menulis `VB1 getar HP siap` saat getaran pertama. Butuh izin VIBRATE di APK (aslinya sudah ada).

Daftar temuan lain: `plans/FiturTersembunyi-libGTASA.md`.

## Batch 63 (v1.67, rumput 3D)

| | Keadaan di Android | Sekarang |
|---|---|---|
| RG1 | Tanah berumput dicari dan angin dihitung tiap frame, tapi pembaca `plants.dat` dan `CPlantMgr::Render` dikosongkan, modelnya dibuang | rumput, semak kering, dan ladang jagung 3D tumbuh di 42 jenis permukaan, bergoyang mengikuti angin |

- Jenis, ukuran, warna, dan kerapatan dari `data/plants.dat` di OBB (bisa diedit seperti di PC). Gambarnya `txgrass0_0`..`txgrass1_3` di texdb `txd`.
- Modelnya buatan sendiri (`src/grass3d.inc`): 2-4 bidang bersilang per tanaman. Terangnya mengikuti pencahayaan tanah siang/malam.
- Visual Effects tingkat 3 (dari 4): sampai 55 m, kerapatan PC. Tingkat tertinggi: sampai 80 m, 1,6x lebih rapat. Di bawah itu: tanpa rumput.
- Paling banyak kira-kira 9000 bidang per frame; kalau lebih, sebagian memudar. Jatah segitiga tanah 256 -> 512 supaya batu & semak acak game tidak kehabisan tempat.
- Beda dari PC: arah tiap tanaman acak, alpha 4x (di PC sangat tipis), pangkalnya memudar ke tanah.
- Log: `RG1 rumput 3D siap: 68 baris plants.dat`, lalu setelah 900 frame berumput `RG1 rumput: rata-rata N bidang per frame, X ms di thread game`.

## Batch 64 (v1.68, blur saat ngebut & titik laser)

| | Keadaan di Android | Sekarang |
|---|---|---|
| SB1 | Shader blur layar ada, tapi hanya dipakai saat pause; efek kecepatan PC (`SpeedFX`) tidak pernah dipanggil | pinggir layar tertarik mulai sekitar 108 km/jam, paling kuat saat nitro; bagian tengah (kendaraan) tetap tajam |
| LZ1 | `CWeapon::LaserScopeDot` utuh, tidak ada yang memanggil | titik merah di tempat peluru akan mengenai |

- SB1 hanya jalan di Visual Effects tingkat tertinggi (di bawah itu gamenya memakai shader lain). Untuk mobil dan motor/sepeda; pesawat, helikopter, perahu, dan kereta tidak ikut, sama dengan PC. Mati saat cutscene dan di kamera yang melarangnya.
- LZ1 untuk sniper, M4, AK-47, dan MP5. Orang ketiga: mengikuti crosshair, bukan tengah layar seperti fungsi aslinya. Saat target terkunci: di badan target. Tidak muncul kalau tidak ada yang kena dalam jangkauan senjata. Ukuran di layar tetap walau teropong diperbesar.

## Batch 65 (v1.69, bidikan menempel & gempa)

| | Keadaan di Android | Sekarang |
|---|---|---|
| MG1 | `CPed::UseFreeAimMagnetize` selalu "tidak", tarikan bidikannya hanya untuk joypad dan tidak pernah punya target | bidik bebas orang ketiga ditarik pelan ke orang hidup di dekat crosshair |
| QK1 | Mobil & ped membaca `CWeather::Earthquake`, tidak ada yang mengisinya | gempa kecil 5-10 detik sesekali: mobil bergoyang, kamera & HP bergetar, suara gemuruh |

- Keduanya punya baris menu: **Aim Assist** di Controls, **Earthquakes** di Display. Bawaannya nyala, tersimpan bersama setelan game (slot `MS_XBOXControlScheme` dan `MS_CinematicCam`, tidak dibaca siapa pun).
- MG1: pistol sampai sniper. Jendela 3,4 derajat di luar badan, paling cepat 10 derajat per detik, hanya kalau tidak terhalang. Menyamping saja selama crosshair setinggi badan, jadi bidikan ke kepala tidak ditarik turun. Tidak berlaku untuk anggota geng CJ, orang mati, dan orang di kendaraan.
- QK1: pertama setelah 10-25 menit main, berikutnya tiap 30-70 menit. Tidak pernah dimulai saat misi, dan tidak ada di dalam gedung atau saat cutscene. Untuk mencoba: Earthquakes Off, kembali main sebentar, lalu On; gempa datang 15 detik kemudian.

## Batch 66 (v1.70, mode foto)

| | Keadaan di Android | Sekarang |
|---|---|---|
| PM1 | Saat waktu berhenti tanpa menu dunia tetap digambar, dan `MS_DebugCam` menghilangkan warna pause, tapi tidak ada cara masuknya | waktu berhenti, HUD & tombol hilang, kamera bebas |

- **Masuk dan keluar**: tahan 4 jari di layar setengah detik tanpa digeser. Tombol kembali membuka menu pause dan mengakhiri mode foto.
- **Setengah kiri layar**: geser dari titik sentuh untuk jalan (makin jauh makin cepat, paling cepat 8 m/detik), searah pandangan kamera.
- **Setengah kanan**: usap untuk menengok. Dua jari: cubit untuk zoom (FOV 10-110), putar untuk memiringkan. Hampir lurus = diluruskan.
- Kamera berhenti 0,4 m sebelum tembok, tanah, dan kendaraan, dan paling jauh 60 m dari CJ (dunia yang lebih jauh tidak dimuat selama waktu berhenti).
- Tidak bisa saat cutscene, layar memudar, atau menu terbuka. Simpan fotonya dengan tangkapan layar HP.

## v1.71 (bentrok dengan CheatMenu)

- **Crash saat layar pertama kali disentuh** kalau CheatMenu terpasang: v1.70 dan CheatMenu sama-sama meng-hook awal `AND_TouchEvent`. Hook sentuhan mode foto dipindah ke dua pemanggilnya, jadi awal fungsinya bebas untuk mod lain.
- Semua hook di awal fungsi sekarang melompat tanpa data di dalam kode (`movz/movk/br`, dulu `ldr x16, #8`), supaya mod yang meng-hook fungsi yang sama sesudah FixPatch bisa memindahkannya dengan benar.
- Mode foto: sentuhan datang dari thread lain (`NVEvent`), datanya sekarang dikunci dan jari yang tertahan dilepas dari thread itu.

## v1.72 (bersama SAUtils)

- SAUtils memindahkan tabel setelan dan tabel widget game sesudah FixPatch dimuat. Giroskop, Aim Assist, Earthquakes, kabut & rumput (membaca Visual Effects), kunci target, mode foto, dan widget kamera sekarang membaca tabel yang sedang dipakai game. Tanpa SAUtils tidak ada bedanya.

## Batch 67 (v1.73, kode yang tidak pernah dipanggil)

| | Keadaan di Android | Sekarang |
|---|---|---|
| WS1 | `CSpecialFX::AddWeaponStreak` utuh, tidak ada yang memanggil (di PC juga) | jejak tipis abu-abu di belakang ayunan tongkat bisbol, tongkat golf, dan katana |
| GA1 | `CEventGunAimedAt::AddGunAimedAtEventToVehicleOccupants` tidak pernah dipanggil, dan data keputusan ped mematikan reaksinya di dalam mobil | sopir bereaksi saat mobilnya ditodong |
| GN1 | `CPostEffects::Grain` kosong; di PC dipakai saat hujan, kacamata malam, dan inframerah | bintik film digambar lagi. Kacamata malam dan inframerah sama dengan PC, hujan lebih tipis (20, di PC 32) |

- WS1: hanya CJ, dari 0,2 detik sebelum sampai 0,12 detik sesudah pukulannya kena. Semua jejak di game (termasuk ujung sayap pesawat) sekarang sama panjang di fps berapa pun; aslinya dihitung per frame.
- GA1: CJ berjalan kaki, senjata peluru langsung, mobil/motor/sepeda dalam 25 m dibidik 0,3 detik. Warga di mobil pelan atau berhenti: 60% turun dan angkat tangan, sisanya tancap gas; yang sedang melaju selalu tancap gas. Geng yang tidak berteman turun dan melawan. Penumpang bereaksi setelah sopirnya turun.
- GA1 tidak berlaku untuk orang dan kendaraan milik misi, polisi, medis, dan pemadam. Sopir yang tidak melihat CJ (misalnya dibidik dari belakang) tidak bereaksi.
- GN1 (v0.31): garis mendatar dan tegak saat hujan sudah hilang. Mode ulang teksturnya disetel sesudah tekstur dipasang, padahal game hanya membacanya saat dipasang. Dicocokkan dengan port Linux.
- GN1: bintik hujan muncul dan hilang perlahan, tidak ada di dalam gedung, terowongan, dan Visual Effects terendah. HUD tidak ikut berbintik.

## Batch 68 (v1.74, ditulis ulang di v1.77: mobil jalan sendiri)

| | Keadaan di Android | Sekarang |
|---|---|---|
| AP1 | - | tahan klakson 5 detik: kendaraan CJ menjadi mobil warga, dan gamenya sendiri yang menjalankannya |

Tidak ada kemudi buatan sendiri. Status, tugas, dan mode mengemudinya diisi sama dengan mobil warga yang baru dibuat, lalu
`CAutomobile::ProcessControl` memilih jalur kode warga:

- **Di rel** (`STATUS_SIMPLE`): cara hampir semua mobil warga berjalan. Posisinya langsung diletakkan di garis lengkung lajur (`CCarCtrl::UpdateCarOnRails`), tanpa setir, ban, atau fisika.
- **Fisika** (`STATUS_PHYSICS`): sesudah tersenggol atau macet, dikemudikan `CCarCtrl::SteerAICarWithPhysics`.

Yang ditambahkan hanya jembatannya: mobil CJ bisa mulai dari mana saja, jadi ia jalan dengan fisika dulu, dan begitu moncongnya pas di garis lajur (0,15 m, makin lama makin longgar sampai 0,8 m) ia naik ke rel. Sesudah tersenggol juga begitu; mobil warga aslinya tetap memakai fisika terus.

- Kecepatan jelajah acak seperti warga (13-21 satuan game), dikali jenis jalannya. Berhenti untuk lampu merah, mobil, dan orang seperti warga, termasuk diam sekitar 4 detik kalau ada orang tepat di depan.
- Jalannya acak seperti warga. **Tanda di peta tidak dipakai lagi** (warga tidak punya tujuan).
- **Ambil alih**: setir, gas, rem, rem tangan, atau tombol turun. Berhenti juga saat adegan, saat skrip menahan kendali, dan kalau mobilnya terbalik.
- CJ tidak bisa menembak dari mobil selama jalan sendiri.
- Untuk mobil, truk, ATV, truk monster, dan motor. Harus ada jalan dalam 120 m.

v1.75 dan v1.76 memakai lapisan kemudi tambahan (AP2). Dibuang: di dalam game hasilnya lebih buruk daripada warga.

Diuji dengan `tools/build/test_rail.py`: fungsi asli libGTASA.so 2.10 dijalankan di emulator dengan data jalan asli, 24 tempat acak, 30/60/120 fps, 2 menit, disenggol tiap 25 detik. Semua naik ke rel (rata-rata sekitar 2 detik) dan naik lagi sesudah disenggol. Lalu lintas, tabrakan, dan lampu di situ tiruan. **Belum diuji di dalam game.**

## Batch 69 (v1.78, kode yang tidak pernah dipanggil: kehidupan jalan)

| | Keadaan di Android | Sekarang |
|---|---|---|
| CG1 | `CPopulation::PlaceMallPedsAsStationaryGroup` tidak pernah dipanggil dan hanya mau di interior nomor 4 (sisa mal Vice City); pengatur giliran bicara `CPedGroupDefaultTaskAllocatorChat` juga tidak pernah terpakai | 2-4 warga berdiri melingkar di trotoar dan bicara bergantian |
| CR1 | `CPopulation::AddDeadPedInFrontOfCar` tidak pernah dipanggil (di PC juga) | sesekali ada orang tertabrak di jalan yang sedang dituju CJ |

- CG1: muncul saat game hendak memunculkan pasangan pejalan kaki (45% di antaranya), jadi tempat, kepadatan, dan batas jumlah orangnya tetap diatur game. Paling banyak 2 kelompok sekaligus. Tidak saat hujan atau kerusuhan. Kadang ada yang memegang rokok atau botol (bawaan kode kelompok game).
- CG1: orangnya bereaksi sendiri-sendiri seperti warga biasa. Tanpa itu mereka memakai otak geng dan menyerbu CJ bersama-sama.
- CR1: yang pertama 1,5-2,5 menit sesudah main, berikutnya tiap 6-11 menit. Dipilih mobil warga tanpa penumpang, 60-135 m di depan CJ, tidak saat misi, berbintang, perang geng, atau di dalam gedung. Kalau tidak ada yang cocok, dicoba terus tiap setengah detik.
- CR1: sopirnya turun, mendekati korban, berdiri sekitar 1-1,5 menit, lalu pergi dengan mobilnya. Korbannya bertahan sampai 2,5 menit (mayat biasa 30 detik) dan ambulans boleh datang untuk satu korban ini; mayat lain tetap perlu dua seperti aslinya.
- Log: `CG1 kelompok mengobrol: 3 orang di X Y Z` dan `CR1 kecelakaan di X Y, N m dari CJ`.

Diuji dengan `tools/build/test_street.py`: kodenya dijalankan bersama fungsi asli libGTASA.so 2.10 di emulator (penempatan, giliran bicara, korban, tugas sopir). Tanah, tabrakan, dan tampilan di situ tiruan. **Belum diuji di dalam game.**

## Batch 70 (v1.79, kode yang tidak pernah dipanggil: polisi)

| | Keadaan di Android | Sekarang |
|---|---|---|
| PI1 | `CTaskComplexPresentIDToCop` utuh tapi tidak pernah diberikan ke siapa pun; di patroli polisi masih tertinggal jarak (10 m) dan jedanya (30 detik) | polisi jalan kaki sesekali menghentikan warga dan memeriksa identitasnya |

- Urutannya: warga berhenti dan menghadap polisi, polisinya mendekat, warga memohon lalu angkat tangan 3 detik, polisinya bicara, lalu keduanya lanjut jalan. Semuanya tugas asli game.
- Hanya polisi patroli jalan kaki yang ada dalam 60 m dari CJ. Polisi yang baru muncul menunggu 4-16 detik, sesudah itu tiap 45-90 detik. Yang dipilih warga biasa di depannya, 2,5-10 m, tidak terhalang, dan tidak di aspal.
- Tidak saat CJ berbintang, kerusuhan, perang geng, atau di dalam gedung. Kalau CJ jadi buronan di tengah pemeriksaan, keduanya langsung dilepas supaya polisinya bisa mengejar.
- Log: `PI1 polisi memeriksa warga di X Y, N m dari CJ`.

Diuji dengan `tools/build/test_street.py` (pemilihan orang, urutan tugas, pelepasan). **Belum diuji di dalam game.**

## TD1 warga berteduh saat hujan (v0.30)

Sistemnya sudah ada di game: `CPedShelterAttractor` dan `CTaskComplexWaitForDryWeather`, lengkap dan tersambung. Tapi titik berteduhnya cuma ditaruh di 15 model bangunan kota kecil (`sw_*`, `cos_liquorshop`), jadi di Los Santos, San Fierro, dan Las Venturas warga tidak pernah berteduh.

- Tempat teduh di sepanjang trotoar sekitar CJ dicatat dulu (paling banyak 48), dari bentuk bangunan, jadi berlaku juga untuk peta mod: ada atap 2 sampai 9 m di atas lantai, menempel dinding, jalannya dari trotoar kosong dan bukan aspal.
- Yang mengisinya: warga yang sedang jalan-jalan lari ke sana (paling jauh 40 m), warga yang tidak sedang terlihat dipindah ke sana, dan beberapa warga baru dimunculkan langsung di sana. Tidak ada yang muncul di depan mata: di layar minimal 38 m dari CJ.
- Tugasnya asli game: lari, membelakangi dinding, lalu menunggu hujan reda. Sesudah itu mereka jalan-jalan lagi.
- Paling banyak 24 orang, dan 10 untuk yang dimunculkan. Warga baru berhenti dimunculkan kalau total warga sudah 32.
- Yang terhalang di jalan atau sempat pergi karena kaget dilepas lagi. Kelompok mengobrol (CG1) bubar saat hujan.
- Tempat yang memang tidak beratap (Strip Las Venturas, Grove Street, plaza) tetap kosong.
- Game asli hanya punya hujan di San Fierro dan pedesaan. Di Los Santos dan Las Venturas hujan hanya muncul lewat cheat atau mod.
- Log: `TD1 hujan sudah 20 detik: ...` dan `TD1 hujan reda: ...` selalu ditulis, supaya kelihatan kalau tidak ada tempat atau tidak ada warganya.
- v0.35: malam hari di beberapa daerah (misalnya Chinatown), game hanya memilih penjahat atau PSK, dan TD1 menolak keduanya. Itu sebabnya log v0.34 menulis `0 orang berteduh` 20 detik sesudah hujan. Sekarang diterima.
- v0.34: darah warga dibaca dari alamat yang salah (0x544, paruh atas penunjuk data pemain; yang benar 0x6AC), jadi di HP semua warga dianggap sudah mati. Akibatnya tidak ada yang lari berteduh dan jumlahnya tidak terhitung (yang kelihatan hanya yang dimunculkan langsung), dan polisi tidak pernah memeriksa warga (PI1). Port Linux tidak kena karena memakai kelas C++-nya langsung. Alat ujinya sekarang mencocokkan dengan `CCarEnterExit::IsPedHealthy`.
- v0.30 dan v0.31 menunggu warga kebetulan lewat dalam 16 m dari kanopi, jadi pada jumlah warga normal hampir tidak ada yang berteduh. Diganti di v0.32.

Kodenya `src/fix/shelter_core.inc` (tanpa alamat game) dan bagian TD1 di `src/fix/street.inc`. Diuji dengan `tools/build/test_street.py`, dan `shelter_core.inc` yang sama dijalankan di port Linux proyek Almamu di 13 tempat dengan kepadatan warga normal: 8 tempat berisi 2 sampai 11 orang, sisanya 0 atau 1. **Belum diuji di HP.**

## MP1 warga menelepon (v0.34)

`CTaskComplexUseMobilePhone` lengkap di game (mengeluarkan HP, bicara, menyimpannya lagi) tapi hanya dipakai skrip misi.

- Dipasang sebagai tugas kedua (partial anim), jadi tugas utamanya tidak terganggu: menelepon sambil jalan, sambil berdiri, atau sambil berteduh.
- 14 sampai 36 detik per panggilan, dengan suara obrolan warga (`PCONV_*`). Satu orang tidak menelepon lagi selama 45 detik atau lebih.
- Yang dipilih hanya warga biasa dalam 45 m dari CJ, sedang terlihat, dan tangannya kosong. Paling banyak sekitar seperempatnya dan tidak lebih dari 6.
- Langsung putus kalau kabur, jatuh, atau diganggu. Menghindari orang, mobil, atau bangunan di trotoar tidak memutus.
- Model `cellphone` (330) dibiarkan di memori sesudah dipakai pertama kali.
- Log: `MP1 warga menelepon di X Y, ...` (tiga pertama).

Kodenya `src/fix/phone_core.inc` dan bagian MP1 di `src/fix/street.inc`. Diuji dengan `tools/build/test_street.py`, port Linux, dan HP (v0.34, log 31 Des).

## BK1 warga di bangku dan halte (v0.35)

Sistem titik pakai (`CPedAttractor`) utuh di game: duduk lalu berdiri lagi, menunggu bus dan naik kalau ada yang berhenti di dekatnya, melihat-lihat. Tapi hampir tidak pernah terlihat, karena:

- **Tidak ada titik halte sama sekali**, padahal tugas menunggu busnya lengkap. Sekarang halte (1257), tiang bus (1229), dan tiang halte trem SF (1375) punya titik. Ditambah bangku besi (1368) dan kotak koran (1287, 1289).
- **Arah datang ke bangku taman (1280) dan bangku batu (1256) terbalik** di data modelnya: menunjuk ke balik sandaran, jadi jalurnya selalu terhalang bangkunya sendiri dan yang sedang jalan tidak pernah bisa duduk. Dibetulkan saat dibaca, data aslinya tidak diubah.
- **Orangnya jarang dimunculkan di sana.** Sekarang kira-kira seperempat warga (paling banyak 6, ditambah 2 yang datang sendiri) ada di bangku atau halte. Jam 21-07 hanya yang menunggu bus, jam 22-06 paling banyak 2.

Yang lain:

- Tempat penyimpanan titik di game cuma 100 dan 97 sudah terpakai. Dipindah ke tempat baru (4096) di ketiga pemakainya: 0x45B698, 0x45B6E8, 0x555A08.
- Titik halte yang jatuh di aspal tidak dipakai.
- Kotak koran: satu orang tiap 9 detik, supaya tidak berkerumun.
- Saat hujan, yang duduk atau menunggu di tempat terbuka pergi (lalu berteduh lewat TD1). Yang di dalam halte beratap tetap menunggu.
- Log: `BK1 titik halte dan bangku ditambahkan ...` dan `BK1 warga duduk di bangku / menunggu di halte di X Y` (tiga pertama).

Kodenya `src/fix/spots_core.inc` dan bagian BK1 di `src/fix/street.inc`. Diuji dengan `tools/build/test_street.py` dan port Linux. **Belum diuji di HP.**

