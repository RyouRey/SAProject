# FixPatch (mod AML) v1.0

Perbaikan bug libGTASA.so (GTA SA Android **2.10 arm64**), dipasang di luar APK lewat AML.
Fix diambil dari SilentPatch (MIT, Silent) lewat catatan sa_modern; daftar lengkap kandidat ada di
`plans/FixKode-libGTASA.md`.

## Pasang
1. APK harus sudah memuat AML (libAML.so).
2. Taruh `libFixPatch.so` di folder mods AML (`Android/data/<paket>/mods/`).
3. Jalankan game, lalu buka log `Android/data/<paket>/cache/FixPatch.log` (juga di logcat, tag `FixPatch`).
   Setiap fix tertulis `OK ...` atau `LEWATI ...`, ditutup `selesai: N fix terpasang, M dilewati`.

Aman dipakai bersama mod lain: sebelum menulis, setiap alamat dicocokkan dengan isi aslinya. Kalau sudah
diubah mod lain, fix itu dilewati (tidak menimpa). libGTASA versi lain: tidak ada patch sama sekali.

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

## Build
Termux: `pkg install clang lld && sh build.sh`. PC dengan NDK:
`CC=$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/clang sh build.sh`.
