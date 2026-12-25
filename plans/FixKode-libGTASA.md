# Fix Kode — libGTASA.so

Kumpulan sumber perbaikan bug yang ada di **kode game** (libGTASA.so), untuk di-port ke GTA SA Android 2.10 arm64
(LimitAdjustment atau `.so` sendiri). Pasangannya: `FixData-OBB.md` untuk bug di data/OBB.

Status: **semua sumber di daftar sudah diperiksa** (FixPatch v1.79, sekarang di dalam LimitAdjustment v0.25, rincian per fix di `In-App/LimitAdjustment/FIXES.md`). Bug baru ditambahkan kalau ketemu saat main. Fitur yang ada tapi tidak dijalankan: `FiturTersembunyi-libGTASA.md`.

---

## Cara pakai daftar ini

1. Pilih fix dari sumber di bawah (paling banyak dari SilentPatch, sa_modern, JPatch).
2. Cari fungsi yang sama di decomp Almamu (identik dengan libGTASA 2.10 arm64):
   https://github.com/Almamu/gtasa-android-matching
3. Pastikan bug-nya **memang ada di versi mobile**. Versi mobile diturunkan dari port PC 2005, jadi banyak logika
   sama, tetapi War Drum menulis ulang sebagian (render, input, file, menu). Fix untuk bagian yang ditulis ulang
   sering tidak berlaku.
4. Implementasi sebagai patch/hook, satu fix = satu sakelar, dan dicatat di log.

Catatan versi: banyak mod Android (Cheesepatch, CLEO, SkyGFX versi lama) dibuat untuk **2.00**, bukan 2.10.
Fix berbentuk kode dari mod Android harus di-port ulang, tidak bisa dipakai langsung.

---

## 1. Sumber utama (ada source / dokumentasi per fix)

| Sumber | Link | Kenapa penting |
|---|---|---|
| SilentPatch (CookiePLMonster) — source | https://github.com/CookiePLMonster/SilentPatch | Ratusan fix SA PC, **open source** sejak Okt 2024. Tambang terbesar untuk di-port |
| SilentPatch — halaman & daftar fix | https://cookieplmonster.github.io/mods/gta-sa | Daftar fix per build |
| SilentPatch — rilis open source | https://cookieplmonster.github.io/2024/10/25/silentpatch-goes-open-source | Penjelasan fix baru & perubahan internal |
| SilentPatch — hotfix 1 | https://cookieplmonster.github.io/updates/2024/11/02/silentpatch-open-source-hotfix-1 | Fix tambahan (mis. pendorong jet Hydra) |
| SilentPatch — Corona Update (R32) | https://cookieplmonster.github.io/2019/12/28/silentpatch-corona-update | Fix corona/lampu, fase bulan, motor tanpa mesin |
| SilentPatch — R30 | https://cookieplmonster.github.io/2019/03/09/silentpatch-r30 | Lightbeam fix + daftar pengecualian |
| sa_modern wiki (Almamu) | https://github.com/Almamu/sa_modern/wiki | Halaman **Fixes** per bagian: crash & hang, gameplay & AI, kamera, ketergantungan frame-rate, visual, audio, menu & file, skrip, data; plus **Port fixes** dan **Known issues**. Penulisnya sama dengan decomp yang kita pakai |
| sa_modern (repo) | https://github.com/Almamu/sa_modern | Source fix-nya |
| gtasa_crashfix | https://github.com/Whitetigerswt/gtasa_crashfix | ±30 crash, kode asal dari MTA:SA |
| MTA:SA (mtasa-blue) | https://github.com/multitheftauto/mtasa-blue | Sumber asli banyak crash fix SA |
| Framerate Vigilante | https://github.com/GTAmodding/FramerateVigilante | Bug fisika/logika saat FPS di atas 30 (penting untuk HP 60/90/120 Hz) |
| gta-reversed-modern | https://github.com/gta-reversed/gta-reversed-modern | Kode SA PC terdokumentasi, membantu memahami fungsi sebelum di-patch |

## 2. Android (kode untuk libGTASA mobile)

| Sumber | Link | Catatan |
|---|---|---|
| AndroidModLoader (RusJJ) | https://github.com/RusJJ/AndroidModLoader | Kerangka hook ARM64 (ARMPatch) |
| Semua mod resmi AML (termasuk JPatch, SAUtils, SkyGFX Mobile) | https://github.com/AndroidModLoader?tab=repositories | **JPatch** = kumpulan fix kode versi mobile paling lengkap; cek isinya untuk daftar bug mobile |
| gtasa_vita | https://github.com/XirXes/gtasa_vita | Port libGTASA Android ke PS Vita dengan banyak patch langsung ke libGTASA (source terbuka) |
| opensa-plugin | https://github.com/shadergz/opensa-plugin | Reverse engineering GTA SA Android ARMv8-A |
| gta.android.asiloader | https://github.com/spmn/gta.android.asiloader | Contoh pemuat `.so` |
| Essentials (berisi Cheesepatch, JPatch, BikeFlipFix, BetterFPS) | https://libertycity.net/files/gta-san-andreas-ios-android/220623-essentials-sammlung-notwendiger-mods.html | Daftar fix kode mobile yang dipakai komunitas (versi 2.00) |

## 3. PC lain (ide fix, source tertutup / sebagian)

| Sumber | Link | Isi |
|---|---|---|
| TweaksV / TweaksSA (vladvo) | https://boosty.to/vladvo/posts/3fc2301c-0e26-417f-9faa-b48bae98f540 | Banyak fix & tweak, mis. crash di lokasi tertentu saat wanted level |
| Vehicle Spawn Fix | https://libertycity.net/files/gta-san-andreas/245028-vehicle-spawn-fix.html | Masalah Car Generator |
| Improved Ped Spawn | https://libertycity.net/files/gta-san-andreas/233437-improved-ped-spawn.html | Sistem spawn ped |
| Anniversary Full Fixes Pack | https://libertycity.net/files/217063-anniversary-full-fixes-pack-2-0.html | Gabungan fix PC (termasuk SilentPatch) |
| SilentPatch lama (Build 26/28) | https://libertycity.net/files/gta-san-andreas/95988-silentpatchsa-1-1-build-26.html | Penjelasan opsi seperti EnableScriptFixes (gym, basket, Mountain Cloud Boys) |
| SA-MP fixes (sisi server, untuk ide) | https://github.com/pawn-lang/sa-mp-fixes | Daftar perilaku SA yang aneh/bermasalah |

## 4. Dokumentasi bug & perbedaan versi

| Sumber | Link |
|---|---|
| TCRF — Version and Platform Differences | https://tcrf.net/Grand_Theft_Auto:_San_Andreas/Version_and_Platform_Differences |
| TCRF — Unused Code | https://tcrf.net/Grand_Theft_Auto:_San_Andreas/Unused_Code |
| GTA Wiki — Mobile and PC Differences | https://gta.wiki/w/Mobile_and_PC_Differences |
| Rockstar — catatan update mobile | https://support.rockstargames.com/articles/KlYrReNNBKJIkCUhUb0bR/grand-theft-auto-san-andreas-mobile-title-update-notes-android-and-ios |
| Rockstar — patch notes Android/iOS | https://support.rockstargames.com/en-US/articles/2lcsTztpc6hYKfOa3BCjLn/patch-notes-for-san-andreas-on-android-kindle-and-ios |

---

## 5. Daftar kerja (diisi saat mulai)

Format: `kategori | bug | sumber fix | fungsi di decomp | ada di mobile? | status`

| Sumber | Status (FixPatch v1.79) |
|---|---|
| JPatch | selesai, kecuali yang sengaja dilewati (mouse/gamepad, memori streaming, NEON, khusus perangkat) |
| SilentPatch & sa_modern | crash, gameplay, kendaraan, visual, audio, frame-rate, dan skrip misi sudah digarap |
| sa_modern, dicek v1.62 | setang Quadbike difix (QB1). Tidak ada di Android: wilayah geng di luar peta, macet di layar hitam, panah awal minigame, kotak bantuan saat Mission Passed, jangkauan `rand()`, jumlah tag geng di simpanan |
| sa_modern, sisa enam bug (v1.63) | selesai di batch 59: tangga Firela, Good Citizen Bonus, senjata cheat, cat mobil di garasi, satuan kaki, fase bulan |
| Framerate Vigilante | selesai: 1 fix baru (HF51), sisanya sudah tercakup |
| gtasa_crashfix, MTA:SA | selesai di batch 60 (v1.64). gtasa_crashfix hanya salinan lama dari berkas crash MTA |
| gtasa_vita, opensa-plugin | selesai: tekstur CJ penuh (HD1) & Resume (RV1) dari gtasa_vita. opensa-plugin tidak berisi fix |
| gta-reversed, TCRF, GTA Wiki | rujukan, bukan daftar fix |

Urutan yang disarankan: **crash → frame-rate → gameplay/AI → sisanya**. Crash dan frame-rate paling terasa di HP.

## 6. Lisensi
- SilentPatch, sa_modern, gtasa_crashfix, MTA:SA, gta-reversed, AML: source terbuka. Cek lisensi masing-masing
  dan cantumkan kredit saat memakai kodenya.
- Mod tanpa source (TweaksSA, Cheesepatch, dll.) hanya dipakai sebagai daftar bug & ide; fix ditulis ulang sendiri.

## 7. Kredit & sumber

credit: RusJJ (JPatch — batch 23 FixPatch v1.22 memakai titik patch dan mekanisme yang sama dengan JPatch, dibaca dari log AMLSpy dan disassembly libJPatch64.so; kode ditulis ulang, tidak disalin. JPatch berlisensi proprietary freeware; dipakai untuk keperluan pribadi dengan izin. Unduh JPatch hanya dari tautan resminya)

Thank you very much: Silent / CookiePLMonster (SilentPatch, MIT), Almamu (sa_modern, GPLv3), Almamu (gtasa-android-matching, GPLv3), tim MTA:SA (mtasa-blue, GPLv3), Andy "TheFloW" Nguyen dkk. (gtasa_vita, MIT), Junior_Djjr dkk. (Framerate Vigilante, MIT), B1ack_Wh1te (fix pintu belakang van & masuk motor dari depan, lewat SilentPatch), RusJJ (AndroidModLoader / AML), The Barlow Project Authors (font Barlow Condensed untuk huruf rambu jalan, SIL OFL 1.1)

source:
SilentPatch (https://github.com/CookiePLMonster/SilentPatch),
sa_modern (https://github.com/Almamu/sa_modern),
sa_modern wiki — daftar fix (https://github.com/Almamu/sa_modern/wiki),
sa_scm_sources — fix skrip misi (https://github.com/Almamu/sa_scm_sources),
MTA:SA mtasa-blue (https://github.com/multitheftauto/mtasa-blue),
gtasa_vita (https://github.com/XirXes/gtasa_vita),
Framerate Vigilante (https://github.com/GTAmodding/FramerateVigilante),
Sanny Builder Library — definisi opcode (https://github.com/sannybuilder/library),
gtasa-android-matching (https://github.com/Almamu/gtasa-android-matching),
JPatch (https://github.com/AndroidModLoader/JPatch),
AndroidModLoader (https://github.com/RusJJ/AndroidModLoader),
Barlow (https://github.com/jpt/barlow)
