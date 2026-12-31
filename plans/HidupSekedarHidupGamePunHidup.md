# Hidup Sekedar Hidup, Game Pun Hidup

Rencana dan kumpulan referensi untuk membuat dunia GTA SA Android 2.10 (arm64) terasa **sangat hidup** lewat
perilaku, bukan shader: aktivitas NPC yang masuk akal, peran nyata, rutinitas harian, dan kejadian spontan.
Hasil akhirnya berupa `.so` sendiri (nama belum ditentukan), dibantu data (`popcycle.dat` dll.) dan OBB mod.

Status: sebagian sudah jadi di LimitAdjustment (lihat bagian 7). Sisanya disimpan dulu.

---

## 1. Prinsip

- **Bukan grafis.** Semua lewat AI, populasi, dan data dunia.
- **Pakai yang sudah ada di mesin dulu.** GTA SA sudah punya sistem *task* AI, *ped attractor*, obrolan antar-NPC,
  dan `popcycle.dat`. Di Android sebagian besar hanya dipakai seadanya. Membuat AI dari nol adalah pilihan terakhir.
- **Ramah HP.** Setiap NPC ekstra = CPU + memori. Semua fitur harus bisa diatur jumlah/frekuensinya.
- **Tidak bentrok** dengan LimitAdjustment, ModernUI, AML. Hook berantai (memanggil isi lama), seperti pola
  `libLauncherHook` dulu.
- **Hormati karya orang lain.** Mod CLEO di bawah dipakai sebagai sumber ide dan alur logika, bukan untuk disalin.

## 2. Batasan mesin yang perlu diingat

- **NPC tidak permanen.** NPC jauh dari pemain dihapus dan diganti yang baru. "NPC dengan rumah & pekerjaan tetap"
  hanya realistis untuk sedikit NPC yang dilacak khusus, bukan seisi kota.
- **Pool terbatas** (angka dari dokumentasi gta-reversed, versi PC): task 500 slot, PedIntelligence 140 slot
  (satu per NPC). Perlu dicek ulang angkanya di libGTASA 2.10 dan disesuaikan lewat LimitAdjustment.
- **Kepadatan pejalan kaki dibatasi 3 lapis** (dari penjelasan mod Simple Denser Peds): batas per wilayah di
  `popcycle.dat`, `CPopulation::MaxNumberOfPedsInUse` (bawaan 25), dan kecepatan spawn itu sendiri. Menaikkan
  satu lapis saja tidak cukup.

## 3. Referensi

### A. Fondasi kode (cara kerja AI & dunia)
| Sumber | Kegunaan |
|---|---|
| Decomp Almamu, gtasa-android-matching — https://github.com/Almamu/gtasa-android-matching | **Rujukan utama**: identik dengan libGTASA 2.10 arm64, nama fungsi & simbol tepat |
| sa_modern (Almamu) — https://github.com/Almamu/sa_modern/wiki | SA 1.0 PC dari source decompile, pembanding |
| gta-reversed-modern — https://github.com/gta-reversed/gta-reversed-modern | Reimplementasi SA PC yang terdokumentasi: `CPed`, `CPopulation`, task, attractor |
| Wiki sistem Task (MTA) — https://wiki.multitheftauto.com/wiki/Tasks | Prioritas task, task sekunder |
| Daftar task (MTA) — https://wiki.multitheftauto.com/wiki/List_of_player_tasks | "Kosakata" perilaku: CHAT, COP_HASSLE_PED, ATTRACTOR_PARTNER_WAIT, INVESTIGATE_DEAD_PED, INVESTIGATE_DISTURBANCE, WALK_ALONGSIDE_PED, dll. |
| plugin-sdk (DK22Pac) — https://github.com/DK22Pac/plugin-sdk | Deklarasi kelas & pola hook (PC) |
| plugin-sdk-sa (fork khusus SA) — https://github.com/Dryxio/plugin-sdk-sa | Deklarasi SA yang sudah dikoreksi |

### B. Ekosistem Android (contoh `.so` yang jalan di HP)
| Sumber | Kegunaan |
|---|---|
| AndroidModLoader (RusJJ) — https://github.com/RusJJ/AndroidModLoader | Contoh hook ARM64, `template_of_mod` |
| Semua mod resmi AML — https://github.com/AndroidModLoader?tab=repositories | Contoh mod nyata |
| GTA_CLEOMod — https://github.com/AndroidModLoader/GTA_CLEOMod | Jembatan mod AML ↔ CLEO (kalau sebagian perilaku dibuat skrip) |
| opensa-plugin — https://github.com/shadergz/opensa-plugin | Reverse engineering GTA SA Android ARMv8-A |
| gta.android.asiloader — https://github.com/spmn/gta.android.asiloader | PoC pemuat `.so` |
| gtasa_vita — https://github.com/XirXes/gtasa_vita | Wrapper libGTASA Android untuk PS Vita |
| CLEO+ (Junior_Djjr, port Android oleh RusJJ) | Ada di paket Essentials Android; banyak mod "dunia hidup" bergantung padanya |

### C. Mod "dunia hidup" (sumber ide fitur)
| Mod | Ide yang diambil |
|---|---|
| Busy Pedestrians: Peds Events Project (daftar CLEO teratas: https://libertycity.net/files/gta-san-andreas/mods/cleo-scripts/top-files/) | Paket besar kejadian & aktivitas NPC; daftar fitur terlengkap |
| Random Events With Drivers (kini bagian Busy Pedestrians) — https://libertycity.net/files/gta-san-andreas/203322-random-events-with-drivers.html | Penumpang mobil mengobrol, membaca koran, minum |
| Street Cleaners (kini bagian Busy Pedestrians; disebut di https://libertycity.net/files/gta-san-andreas/112555-ped-lean-v2.html) | Petugas kebersihan di seluruh state |
| Trash Like in GTA 4 — https://libertycity.net/files/gta-san-andreas/202872-trash-like-in-gta-4.html | Sampah acak di area pejalan kaki, diatur lewat .ini |
| Project Urbanize (Junior_Djjr) — https://www.sportskeeda.com/gta/new-gta-san-andreas-mod-makes-game-world-feel-lived-in | Prop & NPC unik di seluruh peta |
| Doorway Life — https://libertycity.net/files/gta-san-andreas/221665-doorway-life.html | NPC keluar-masuk lewat pintu, bukan muncul dari udara |
| Pedestrians Interact with Objects — https://libertycity.net/files/gta-san-andreas/138901-pedestrians-interact-with-objects.html | NPC memakai teleskop, memancing (= attractor) |
| More Vagrants in the Alleys, Police searching, Thief Peds, Wounded Pedestrians, Live Tram, TaiChi mod, Lil' Probe Inn Improvement | Ide kecil: gelandangan di tong api malam hari, polisi menggeledah acak, pencopet, korban luka, trem hidup, kelompok senam |
| Random Events Project (disebut di https://libertycity.net/files/gta-san-andreas/233437-verbesserte-ped-spawn.html) | Kejadian acak bercabang ala GTA V/RDR2 |
| Simple Denser Peds (ada source) — https://libertycity.net/files/248552-simple-denser-peds.html | Penjelasan 3 lapis batas kepadatan |
| Improved Ped Spawn — https://libertycity.net/files/gta-san-andreas/233437-improved-ped-spawn.html | Perbaikan sistem spawn |
| Things To Do In San Andreas (DeeZire) — https://www.gtagarage.com/mods/show.php?id=1194 | Variasi perilaku & suara NPC |

### D. Data tanpa kode
| Sumber | Kegunaan |
|---|---|
| Updated popcycle.dat (Android) — https://libertycity.net/files/gta-san-andreas-ios-android/189579-updated-popcycle.dat.html | Spawn berdasarkan kelas, wilayah, waktu; mengurangi NPC kembar |
| Realistic population / More People in San Andreas (PC) | Siang ramai, malam sepi; akhir pekan lebih ramai |
| Format data (`peds.ide`, `pedstats.dat`, `pedgrp.dat`, `cargrp.dat`) — https://www.grandtheftwiki.com/PEDS dan https://www.grandtheftwiki.com/DAT | Kolom & arti tiap file |

Catatan: file data bisa dipasang lewat **OBB mod** (`mod.*.obb`, libAbsolutePath) tanpa mengubah OBB asli.

### E. Inspirasi desain dari GTA V (konsep saja)
| Mod | Konsep |
|---|---|
| Immersive Santos — https://www.gta5-mods.com/scripts/immersive-santos | Jam sibuk pagi & sore, kelompok 2–4 orang, orang mengajak anjing, bangku/ATM/mesin minuman dipakai, toko yang dirampok tutup sementara dengan polisi berjaga |
| Ambient Emergency Response, Better EMS | Ambulans & pemadam datang ke kejadian di sekitar pemain |
| PEV: Dispatch, Tactics, Ambience | Saksi melapor kejahatan, persaingan geng, penjahat menodong |

---

## 4. Rencana bertahap

### Tahap 0 — Data (tanpa kode)
- `popcycle.dat`: populasi per zona & jam (pagi pekerja/bus, malam geng/pemabuk, kawasan bisnis sepi malam).
- `pedgrp.dat` / `cargrp.dat`: ciri khas tiap daerah.
- Batas kepadatan: atur 3 lapis sekaligus (popcycle + `MaxNumberOfPedsInUse` lewat LimitAdjustment + laju spawn).
- Dikemas sebagai `mod.*.obb`.

### Tahap 1 — Attractor & interaksi (mesin sudah punya)
- Tambah titik attractor: bangku, ATM, halte, gerobak makanan, teleskop, tempat memancing, tempat berteduh. **Bangku, halte, dan kotak koran sudah: BK1, LimitAdjustment v0.35.**
- Naikkan frekuensi obrolan/sapaan/transaksi antar-NPC (task CHAT, partner task).
- Warga menelepon (task USE_MOBILE_PHONE sudah ada). **Sudah dibuat: MP1, LimitAdjustment v0.34.**
- Kelompok kecil berdiri mengobrol/merokok sesuai daerah & jam.

### Tahap 2 — Rutinitas harian
- Jam sibuk: lalu lintas & pejalan kaki padat pagi dan sore, sepi tengah malam.
- Toko/taman ramai-sepi menurut jam; NPC keluar-masuk pintu bangunan (ide Doorway Life).
- Cuaca: NPC berteduh saat hujan (task WAIT_FOR_DRY_WEATHER sudah ada). **Sudah dibuat: TD1, LimitAdjustment v0.30.**

### Tahap 3 — Kejadian spontan
- Kecelakaan → ambulans & polisi datang; kebakaran → pemadam.
- Kejar-kejaran polisi vs penjahat, pencopetan, perampokan toko (toko tutup sementara setelahnya).
- Saksi bereaksi terhadap kejahatan pemain dari jarak yang lebih masuk akal.

### Tahap 4 — Peran nyata
- Bus berhenti di halte dan mengangkut penumpang; taksi menjemput NPC.
- Pedagang menetap di lapaknya; petugas kebersihan; polisi patroli rutin dan menggeledah acak.
- Penumpang mobil beraktivitas (mengobrol, membaca, minum).

### Tahap 5 — Sedikit NPC "permanen" (opsional, paling berat)
- Beberapa NPC per daerah dilacak khusus: punya nama, rumah, tempat kerja, jadwal.
- Tetap dalam batas pool; sisanya tetap NPC biasa.

## 5. Arsitektur `.so` (usulan)
- Dimuat setelah libGTASA dan mod lain (seperti libLauncherHook dulu), hook dibuat **berantai**.
- Modul terpisah per tahap, masing-masing bisa dimatikan; pengaturan jumlah/frekuensi di satu file konfigurasi.
- Logika memakai task bawaan (`CTaskComplex*` / `CTaskSimple*`) dan attractor bawaan; alamat & simbol dari decomp
  Almamu untuk 2.10 arm64.
- Log ke `cache/logcat.txt` dengan tag sendiri untuk diagnosis.

## 6. Urutan kerja yang disarankan
1. Tahap 0 → hasil cepat, risiko kecil.
2. Tahap 1 → paling terasa untuk usaha yang kecil, karena mesin sudah punya semua task-nya.
3. Tahap 2 & 3.
4. Tahap 4, lalu Tahap 5 kalau performa masih longgar.

## 7. Sudah jadi dan yang disimpan (31 Des 2026)

Sudah jadi di LimitAdjustment (`src/fix/street.inc`): CG1 kelompok mengobrol, CR1 kecelakaan dan ambulans, PI1 polisi memeriksa
warga, TD1 berteduh saat hujan, MP1 menelepon, BK1 bangku dan halte.

Disimpan dulu, belum dikerjakan:

**Aksi aslinya sudah ada di game**
1. Bus lalu lintas berhenti di halte dan yang menunggu naik (sambungan BK1; naiknya sudah ada di `CTaskComplexWaitForBus`)
2. Pemadam turun dan memadamkan api jalan kaki (`CTaskComplexExtinguishFireOnFoot`)
3. Penjahat mencuri mobil lalu dikejar polisi (`CTaskComplexStealCar`)
4. Jam sibuk pagi dan sore, sepi tengah malam

**Perlu kerja lebih banyak**

5. Pencopet dan perampokan toko
6. Warga keluar masuk pintu bangunan
7. Saksi melapor atau bereaksi terhadap kejahatan CJ
8. Penumpang mobil mengobrol atau minum
9. Taksi menjemput warga
10. Petugas kebersihan dan sampah di trotoar
11. ATM, teleskop, dan memancing

**Paling berat**

12. Beberapa warga tetap dengan nama, rumah, dan jadwal
