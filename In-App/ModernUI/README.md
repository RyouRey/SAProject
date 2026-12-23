# ModernUI v0.11

Menu modern untuk GTA SA Android 2.10 arm64, ditanam di APK.

## Versi tanam (embed)
- Build: `MU_FLAGS=-DMU_EMBED MU_OUT=../mu/out/embed/libModernUI.so ./build_mu.sh`
- Tanpa log (file maupun logcat), tanpa ModernUI.ini (semua pengaturan memakai nilai bawaan), tanpa ModernUI.boot (mode aman)
- Taruh di `lib/arm64-v8a/`, panggil `System.loadLibrary("ModernUI")` SESUDAH `loadLibrary("GTASA")`

## Isi v0.11 (SAUtils di dalam ModernUI)
- ModernUI terdaftar di AML sebagai SAUtils 1.6 (GUID `net.rusjj.gtasa.utils`, antarmuka `SAUtils`), tanpa mengubah nama `libModernUI.so`. Mod yang memerlukan SAUtils langsung jalan, `libSAUtils64.so` tidak perlu dipasang
- Syarat: `libModernUI.so` dimuat sebelum `libAML.so`, dan AML yang mengekspor `ModsList::AddMod` (AML 1.x milik RusJJ). Kalau tidak ada, ModernUI jalan seperti biasa tanpa SAUtils
- Kalau `libSAUtils64.so` masih ada di folder mods, AML menolaknya ("already loaded"), jadi tidak bentrok
- Semua 63 fungsi SAUtils 1.6 tersedia (`sautils.cpp`): pengaturan, widget, tekstur, IMG, opcode, render, pool, ped, kendaraan. Urutan fungsinya dicek terhadap `isautils.h` asli
- "Mods settings" hanya muncul kalau ada isinya
- Beda dari SAUtils asli: `AddIMG` didaftarkan sebelum game membaca isi arsip, tombol tab dan `GetSettingValuePointer` memakai nomor yang benar, tombol mod untuk layar Start Game pindah ke menu awal
- Kredit: SAUtils oleh RusJJ / AndroidModLoader, lisensi MIT (teksnya di `sautils.cpp`)

## Isi v0.10 (pengaturan mod lain, SAUtils)
- Pengaturan yang ditambahkan mod lain lewat [SAUtils](https://github.com/AndroidModLoader/SAUtils) tampil dengan gaya ModernUI. Tidak ada nama mod di kode: yang dibaca menu game sesudah diubah mod, jadi muncul dan hilang sendiri. Di v0.10 `libSAUtils64.so` masih harus dipasang sendiri; sejak v0.11 tidak
  - "Mods settings" dan tab buatan mod menjadi kategori di kolom kiri, di pause (sesudah Language) dan di Options menu awal
  - baris mod di Controls, Game, Display, Audio, Language ikut tampil di layar itu
  - daftar pilihan, sakelar (teks bebas: Yes/No, Enabled/Disabled, ...), slider dengan teks buatan mod, dan tombol
  - tombol yang ditambahkan mod ke menu pause juga menjadi kategori
- Layar dengan banyak baris dan kolom kiri dengan banyak kategori bisa digeser
- Efek pengaturan mod dijalankan saat pindah kategori atau keluar, sama seperti di menu asli (aturan SAUtils)
- LimitAdjustment dan SAUtils sama-sama memindahkan daftar arsip IMG: keduanya digabung ke daftar LimitAdjustment (`mods.cpp`)

## Isi v0.9.7
- Layar loading memakai latar gradasi gelap yang sama dari awal sampai memudar (tidak berganti dari latar kota); bar terisi pelan di atas fade

## Isi v0.9.6
- Sesudah pemuatan, selama game masih hitam penuh oleh fade, layar loading tetap digambar di atas fade (CHud::DrawAfterFade) lalu memudar bersama fade masuk game

## Isi v0.9.5
- Di Android kamera tidak bisa dipakai selama pemuatan (DisplayPCScreen selalu gagal, sama dengan aslinya). Layar loading digambar di frame menu terakhir sebelum pemuatan dimulai, lalu tetap terlihat selama game memuat (tanpa bar bergerak)

## Isi v0.9.3
- Layar loading kembali lewat DisplayPCScreen (dipanggil DoPCScreenChange dan setiap tahap pemuatan), tanpa syarat layar legal; setiap cabang dicatat di log

## Isi v0.9.2
- Layar loading digambar di setiap tahap pemuatan (CLoadingScreen::NewChunkLoaded), karena layar loading game tidak pernah aktif di Android (sebelumnya hanya hitam). Penggantian awal DisplayPCScreen dihapus

## Isi v0.9.1
- Layar loading tidak lagi ikut menggelap mengikuti alfa fade game (v0.9 tampil hitam)
- Log saat layar loading baru pertama kali digambar

## Isi v0.9
- Layar loading baru: latar kota, logo, bar progres dan persen (gambar splash game tidak dipakai). Layar legal saat start tetap dari game
- Kunci baru di ModernUI.ini: modern_loading

## Isi v0.8
- Layar Save safehouse: panel penuh layar, slot 1-8 (tanpa autosave, tanpa hapus, tanpa New Game). Slot kosong langsung disimpan, slot berisi ditanya dulu. Popup berhasil/gagal dari game

## Isi v0.7
- Menu awal: hanya Start Game, Options, Quit Game. Start Game membuka panel save penuh layar (muat, hapus), tombol kembali di kiri atas, New Game di kanan atas (dengan konfirmasi), dan kartu Resume saat panel dibuka
- Back HP di panel itu: tutup kartu / konfirmasi / panel, tidak menutup aplikasi

## Isi v0.6
- Popup Yes/No dan OK game (konfirmasi New Game, Load, Restore Defaults, pesan error) digambar sebagai kartu di tengah layar; fungsi tombol tetap milik game
- Kode ~n~ di teks game menjadi spasi

## Isi v0.5.1
- Pause: Quit Game diganti Exit Game, membuka menu awal (Resume, Start Game, Options, Quit Game). Tombol kembali dan back HP di menu awal itu = lanjut main

## Isi v0.5
- Pause: Start Game diganti Load Save Data. Daftar slot (autosave + slot biasa) di panel kanan, ketuk untuk memuat (dengan konfirmasi), ikon tempat sampah untuk menghapus (dengan konfirmasi). New Game dan Delete Game tidak ada di pause

## Isi v0.4.5
- Pindah kategori di pause: sorotan tidak lagi sempat kembali ke kategori lama sesaat

## Isi v0.4.4
- Ikon peta di sisi kiri panel tidak lagi tertahan dan ikut bergeser lebih cepat dari peta

## Isi v0.4.3
- Perbaikan peta selebar panel: batas peta sekarang benar-benar di tepi panel (v0.4.2 masih selebar layar dan terpotong di kanan)

## Isi v0.4.2
- Peta selebar panel: batas geser dan zoom mengikuti panel, tidak ada bagian peta di balik daftar kiri
- Nama daerah di pojok kanan bawah tetap di tepi kanan layar

## Isi v0.4.1
- Legenda peta digeser ke kanan supaya tidak tertutup daftar kiri

## Isi v0.4
- Menu pause digabung dengan pengaturan. Daftar kiri: Map, Redefine Controls, Game, Display, Audio, Language, Stats, Brief, Start Game, Quit Game
- Map: peta game di panel kanan (geser, zoom, penanda tetap dari game), digeser ke tengah panel
- Stats: tab kategori + daftar yang bisa digeser; Brief: pesan misi terbaru di atas
- Tombol kembali (layar dan back HP) = lanjut main, juga dari dalam kategori pengaturan
- Kunci baru di ModernUI.ini: modern_pause (1 = pause gabungan)

## Isi v0.3.3
- Options langsung membuka kategori yang disorot; kembali dari kategori langsung ke menu (tidak berhenti di halaman Options kosong)

## Isi v0.3.2
- Saat pindah kategori: judul kategori lama tidak lagi berganti sebelum isinya hilang, dan keterangan layar Options tidak berkedip di antaranya

## Isi v0.3.1
- Layar pengaturan penuh layar: kolom kategori di kiri, panel isi sampai tepi kanan dan bawah
- Layar Options memakai tata letak yang sama (kategori di kiri, keterangan di panel); ketuk kategori untuk membuka
- Bingkai tetap utuh saat berpindah antara Options dan kategorinya; hanya isi panel yang memudar

## Isi v0.3
- Font GTA SA: Pricedown untuk judul, menu, dan daftar kategori; Diploma untuk nama kategori di panel
- Pengaturan baru font_style (1 = font GTA, 0 = font modern Michroma)

## Isi v0.2.2
- Nama kategori panjang di daftar kiri dikecilkan supaya muat di dalam pil
- Label yang semuanya huruf besar (FRAME LIMITER, JAPANESE) disamakan jadi huruf awal kapital

## Isi v0.2.1
- Perbaikan crash saat menu tampil: library ditandai NODELETE supaya tidak pernah dilepas dari memori
- Opsi safe_area dihapus (tidak diperlukan)

## Isi v0.2
- Isi pengaturan (Controls, Game, Display, Audio, Language) memakai tampilan baru:
  daftar kategori di kiri, panel baris di kanan
- Jenis baris: pilihan dengan panah kiri-kanan, sakelar ON/OFF, slider, pita stasiun radio, tombol aksi
- Ketuk kategori di kiri untuk pindah langsung tanpa kembali ke Options
- Nilai, penyimpanan, dan efek pengaturan tetap dikerjakan game
- Sorotan menu utama dan pause mengikuti panjang teks
- Ketukan sekarang dijalankan saat jari diangkat, dan batal bila jari digeser keluar

## Isi v0.1.1
- Perbaikan: di menu pause, ketukan pada tombol tidak lagi membuka mode peta
- Menu utama, menu pause, daftar Settings, dan layar Start Game memakai tampilan baru
- Logo dari pengguna, font Michroma dan Inter (SIL Open Font License)
- Latar senja Los Santos digambar dengan kode, tanpa texture game
- Sentuhan dibaca sendiri sesuai tata letak baru. Tombol kembali Android dan controller tetap lewat game
- Layar lain (save/load, statistik, brief, peta, popup konfirmasi) masih tampilan asli

## Pemasangan
`lib/arm64-v8a/libModernUI.so`, dimuat sesudah LimitAdjustment dan sebelum AML.

## Berkas di folder files/
- ModernUI.ini: enabled, modern_menu, modern_settings, show_logo, accent, font_style
- ModernUI.log: catatan
- ModernUI.boot: penanda mode aman. Dua start gagal berturut-turut = menu asli dipakai

## Membangun aset
`python3 tools/assets.py logo.png` membuat src/fonts.inc dan src/logo.inc
