# LimitAdjustment - padanan limit FLA 7.6 (GTA SA 2.10 arm64)

## Selesai
- v0.2-v0.4: memory, texture, streaming, pool (ped, kendaraan, objek, bangunan, dummy, ColModel, PtrNode, EntryInfo, task, event, route, attractor, matriks, struktur kendaraan), jenis model IDE
- v0.5: entity terlihat/LOD/SuperLOD/tersembunyi, daftar alpha, corona, arsip IMG & stream handle, RwObjectInstances
- v0.6 (tahap A): references, occluder (peta, interior, aktif), cull zone (attribute, tunnel, mirror), object.dat, bayangan (stored, static, permanent, polybunch), collision link, env map pool

- v0.7 (tahap B): air (vertex, quad, segitiga, daftar, blok luar peta), warna kendaraan, kotak timecyc, partikel, ped pemegang senjata

- v0.8 (tahap C): handling.cfg (nama baru, grup animasi), pedgrp/cargrp, zona navigasi/peta/audio, cover point, melee combo, entity index array & inst per file IPL, direktori objek khusus/cutscene/baju

- v0.9 (tahap D, bagian 1): pickup, car generator, ikon radar, entry/exit, stunt jump, set piece, restart rumah sakit/polisi. Kelebihannya disimpan di blok tambahan di ekor berkas save

- v0.10 (tahap D, bagian 2): ukuran MAIN & misi, script berjalan, cleanup misi, objek script, script brain, case switch; log selalu mencatat save ditulis/dimuat

- v0.11 (tahap E, bagian 1): sistem ID. Model, TXD, COL, IFP, rekaman kendaraan, script IMG, dan animasi. Semua nomor sesudah jenis yang ditambah ikut bergeser. Total seluruh ID maksimum 32767 karena nomor antreannya 16 bit. Save streaming tetap ditulis menurut nomor asli. dlsym() untuk array yang dipindah diarahkan ke tempat barunya

- v0.12 (tahap E, bagian 2): ukuran dunia 6000 -> 12000 (sektor dunia 240 x 240, LOD 60 x 60, batas koordinat benda dan peluru)

- v0.13: tracks.dat sampai 1 MB; Performance: batas FPS, frame pacing (jadwal mulai + jadwal tampil), VSync, pengukuran jarak antar gambar

- v0.14: fps_limit juga berlaku tanpa frame pacing, nilai di bawah 20 ditolak; jarak aman GPU hanya naik kalau jarak tampil benar-benar tidak rata; log mencatat kerataan gambar di layar

- v0.15 (tahap E, bagian 3): IPL biner 256 -> 800. Nomor IPL di benda (+0x4A) dan titik parkir (+0x1C) diperluas ke byte yang tidak dipakai (+0x5B dan +0x1E). CINFO.BIN tidak dipakai kalau ada lebih dari 256 IPL

- v0.16 (tahap E, selesai): bayangan real-time 40 -> 80 slot, yang digambar 12 -> 20; jam game tidak lagi membuang pecahan milidetik

- v0.17: assetscrash.log. Saat crash, mencatat berkas yang sedang diolah, benda/model/texture di register dan stack, 32 berkas terakhir, pemeriksaan kepala berkas, dan limit yang penuh

- v0.25: semua isi mod uji coba FixPatch v1.79 (perbaikan bug, fitur PC/JPatch, fitur tersembunyi) pindah ke `src/fix/`, saklarnya `game_fixes`. E2 (bayangan 256) dibuang karena sudah diurus `shadow_limit`. Nomor v0.24 dilewati: dulu dipakai versi dyno yang dibatalkan

- v0.26: `files_first` pindah ke `libAbsolutePath.so` (GTASA Launcher), yang sekarang memegang semua urusan file: folder files/, OBB mod, OBB asli. LimitAdjustment hanya mengurus isi libGTASA

- v0.27: `cache/gtasacrash.log`: saat crash, menyebut limit yang penuh (beserta kunci .ini-nya), mod yang salah, atau hook mod di jalur crash (`src/gtasacrash.cpp`, `src/crashkit.h`). `assetscrash.log` pindah ke `libAbsolutePath.so`, kunci `asset_crashlog` diganti `game_crashlog`

- v0.28: fix C6, crash `sortLODs` -> `emu_ArraysGetID` (alamat 0x30) saat LOD baru muncul. Dulu hanya dicegah di Iris/IrisDX

- v0.29: fix S11, cadangan save. Hasil simpan diperiksa checksum-nya sebelum menggantikan yang lama, save lama jadi `.b.bak`, dan save rusak dipulihkan otomatis

- v0.30: TD1, warga berteduh saat hujan. Sistemnya sudah ada di game, yang kurang cuma titik berteduhnya di kota besar
- v0.31: GN1, garis-garis mirip layar rusak saat hujan diperbaiki
- v0.32: TD1 ditulis ulang, tempat teduhnya dicari dulu lalu diisi warga
- v0.33: bintik film saat hujan (GN1) ditipiskan
- v0.34: MP1 warga menelepon, dan alamat darah warga dibetulkan (TD1 dan PI1 sebelumnya hampir tidak jalan di HP)
- v0.35: BK1 warga duduk di bangku dan menunggu di halte, titik 2dfx dari IDE 100 -> 4096, TD1 malam hari dibetulkan

## Menunggu berkas petanya
- radar, peta air, dan jalur untuk dunia yang lebih lebar: butuh tekstur radar, water.dat, dan NODES baru. Di FLA 7.6 arm64 patch untuk ini kosong

## Tidak berlaku untuk GTA SA 2.10
- CAnimBlender dan pool animasi sejenis: milik GTA IV. Animasi SA (IFP) masuk tahap E
- tekstur pelat nomor: versi Android membuatnya satu per satu, tidak ada batas tetap
- pengaturan khusus GTA III/VC/IV/V/Bully dan versi PC (navmesh, cr*, portal, keyboard, resolusi layar, dll)
