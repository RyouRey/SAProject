# SAUI v0.5

UI baru untuk GTA SA Android 2.10 arm64, mod AML di luar APK. Semua gambar, ikon, dan huruf dibaca dari OBB game
(`texdb/menu`, `texdb/mobile`, `texdb/txd`); mod ini tidak membawa gambar sendiri.

## Pemasangan
1. Hapus `libModernUI.so` dari APK, termasuk baris `loadLibrary("ModernUI")`. Kalau masih ada, SAUI berhenti sendiri dan mencatatnya di log.
2. Taruh `libSAUI.so` di folder mods AML.
3. `libSAUtils64.so` tidak perlu: SAUtils 1.6 sudah ada di dalam SAUI, jadi CheatMenu dan mod lain langsung jalan.

## Isi v0.5
- Kotak status pemain, kotak info kecil, balapan dan hasilnya, pacuan kuda, biliar, taruhan judi, dan angka roulette. Diatur `hud_text`

## Isi v0.4
- Pesan misi sampingan (hadiah, level, hitungan mundur), pesan bengkel, pengatur waktu misi, dan amukan
- Daftar barang di toko: panel gelap bertepi hijau miring, baris terpilih hijau, harga di bawah nama. Daftar teks lain ikut

## Isi v0.3
- Subtitle, Wasted/Busted, dan judul misi segaya dengan HUD. Subtitle dipecah supaya tidak masuk ke daerah tombol; yang berisi ikon tombol tetap digambar game

## Isi v0.2
- HUD: jam, uang (tanpa nol di depan), darah merah dan armor di bawah uang, enam bintang, senjata dan peluru, bar napas saat menyelam
- HUD: cincin radar hitam. Radar 8% lebih kecil dan sedikit menjauh dari tepi layar, supaya cincinnya utuh dan tidak menimpa tombol di bawahnya
- HUD: tombol sentuh berlatar gelap tembus pandang, hijau saat ditekan. Tempat dan ukurannya tetap dari Controls
- HUD: nama daerah, nama kendaraan, radio dengan logonya, pesan misi, dan latar kotak bantuan.

## Isi v0.1
- Menu utama: panel hitam miring di kiri, poster game di kanan (7 poster bergantian)
- Pause: bar atas Resume, Map, Brief, Stats, Load Game, Options, Exit dengan jarak yang sama
- Map: peta game di bawah bar, legenda dan nama daerah tanpa latar
- Options: kategori berikon di kiri; stasiun radio dipilih dari logonya (Mixtape muncul bila LimitAdjustment memasangnya); pengaturan mod lain (SAUtils) menjadi kategori sendiri
- Brief, Stats, Load Game, Start Game, Save Game, popup, dan layar loading

## Berkas di folder files/
- `SAUI.ini`: `enabled`, `loading`, `poster_time` (detik tiap poster, 0 = tidak berganti), `hud`, `hud_radar`, `hud_buttons`, `hud_text`, `hud_shop` (0 = bagian itu kembali ke tampilan asli)
- `SAUI.log`: catatan
- `SAUI.boot`: mode aman. Dua start berturut-turut gagal sebelum menu tampil = menu asli dipakai

## Build
`NDK=/path/android-ndk sh build.sh`

`test/` = uji di PC dengan game tiruan (`g++ -std=gnu++17 -w host.cpp -ldl -rdynamic`). Gambarnya dibaca dari `TEXDIR`: hasil bongkaran OBB milik sendiri, tidak disertakan.

## Kredit
SAUtils oleh RusJJ / AndroidModLoader, lisensi MIT (teksnya di `src/sautils.cpp`).
