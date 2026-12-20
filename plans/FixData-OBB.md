# Fix Data — OBB

Kumpulan sumber perbaikan bug yang ada di **data game** (isi OBB: peta, model, tekstur, animasi, cutscene,
skrip `main.scm`/`script.img`, file `.dat`/`.ide`/`.ipl`, handling). Pasangannya: `FixKode-libGTASA.md`.

Status: **riset / daftar sumber**. Belum ada file.

---

## Cara pakai daftar ini

- Fix data umumnya **tidak bergantung versi 2.00/2.10**, jadi lebih mudah dipakai daripada fix kode.
- Hasil perbaikan dipasang lewat **OBB mod** (`mod.<nama>.obb` di `Android/obb/com.launcher.gtasa/`, dimuat
  libAbsolutePath): tidak mengubah OBB asli, prioritasnya di atas main & patch. Syarat: ZIP **Store**, < 4 GB,
  struktur folder sama dengan OBB asli.
- Ingat format mobile: tekstur ada di **texdb** (`.txt`/`.dat`/`.toc`/`.tmb`, versi dxt/etc/pvr), bukan `.txd`.
  GPU Mali memakai versi **etc**. Model ada di `texdb/*.img` (gta3, gta_int, cutscene, player).
- Banyak paket di bawah dibuat untuk PC; model/tekstur PC perlu dikonversi ke format mobile.
- Hormati izin pembuat: sebagian besar paket model/tekstur hanya boleh dipakai pribadi, tidak boleh disebarkan ulang.

---

## 1. Paket fix untuk mobile (sudah dalam format Android)

| Paket | Link | Isi |
|---|---|---|
| Proper Fixes (Mobile) | https://libertycity.net/files/gta-san-andreas-ios-android/221061-proper-fixes-mobile.html | Port mobile resmi Proper Fixes (paket fix paling lengkap) |
| Essentials – Collection of Necessary Mods | https://libertycity.net/files/gta-san-andreas-ios-android/220623-essentials-sammlung-notwendiger-mods.html | Fix peta dari PC (Aal, ARM, DeadpoolDUDE323, FlavioxD), Interior Shadows Fix, kendaraan PC (fix culling), model pemain klasik ("alpha bug"), main.scm perbaikan, soundtrack dipulihkan |
| PS2 to Mobile + Fixes (dulu "SA Fix for Mobile") | https://libertycity.net/files/143479-ps2-to-mobile-fixes.html | Mugetsuga bugfix, Cutscenes fix v2.0, Pre-lighting Fixes, fix lampu mobil, Animation Fix, Map Fixes (BMWSauberF1.08), tekstur peta (YOEL_44), 2dfx & prelighting (atfburner), vertex color (RJSanModder) |
| SA Patch To Mobile Edition | https://libertycity.net/files/gta-san-andreas-ios-android/165195-sa-patch-to-mobile-edition.html | Fix crash kendaraan (model rusak hilang, lampu salah), objek peta PS2, Pay'n'Spray LV |
| GTA SA Fix Version Edition | https://libertycity.net/files/gta-san-andreas-ios-android/173309-gta-sa-fix-version-edition-v1.3.html | Fokus karakter, kendaraan, senjata; Cutscenes fix; jembatan San Fierro |
| SA SUPER modpack | https://libertycity.net/files/gta-san-andreas-ios-android/207232-sa-super-modpack-v4-0.html | Checklist bug: penanda misi Ryder, RPG, model menembus kamera, jarak pandang, kepadatan lalu lintas, kendaraan hilang di cutscene, save rusak, ikon radar |
| San Andreas Mobile Fixes | https://libertycity.net/files/176332-san-andreas-mobile-fixes.html | Paket fix mobile (1,1 GB) |
| Collection of improvements and fixes | https://libertycity.net/files/gta-san-andreas-ios-android/166894-san-andreas-improvements-pack.html | Fix animasi parasut, tekstur kerusakan, dll. |
| Updated popcycle.dat (mobile) | https://libertycity.net/files/gta-san-andreas-ios-android/189579-updated-popcycle.dat.html | Ped kembar berkurang, spawn sesuai kelas/wilayah/waktu |

## 2. Skrip (main.scm / script.img)

| Sumber | Link | Isi |
|---|---|---|
| sa_scm_sources (Almamu, via sa_modern) | https://github.com/Almamu/sa_modern/wiki | Source skrip PC 1.0; **bug skrip diperbaiki satu commit per fix** — paling mudah dilacak |
| ScriptFixSA | https://libertycity.net/files/gta-san-andreas/239481-scriptfixsa-script-fixes-content.html | 700+ bug misi & skrip diperbaiki, dialog/animasi/cutscene tak terpakai dipulihkan |
| Story Mode 2.0 (Bug Fixes) | https://libertycity.net/files/gta-san-andreas/220950-story-mode-2.0-bug-fixes.html | Fix bug Story Mode |
| Kategori MAIN.SCM mods | https://libertycity.net/files/gta-san-andreas/mods/main-scm-mods/ | Daftar mod skrip lain |

Catatan: skrip mobile berbeda dari PC (kontrol sentuh, misi tertentu). Fix skrip PC harus dicek baris per baris.

## 3. Peta (collision, tekstur, lighting, objek)

| Sumber | Link | Isi |
|---|---|---|
| Proper Fixes (PC, MixMods) | https://www.mixmods.com.br/2024/02/sa-proper-fixes/ | Ribuan fix peta: tekstur salah, lighting, sisa beta, model |
| MapFix (NexiusTailer) | https://github.com/NexiusTailer/MapFix | Collision untuk dinding/jendela/lantai yang bisa ditembus, lengkap dengan koordinat |
| Map Fixes (GTAForums) | http://gtaforums.com/topic/739169-wipsa-gta-san-andreas-map-fixes/ | Bayangan, tekstur, dll. |
| Pre-lighting Fixes Pack | https://gamemodding.com/en/gta-san-andreas/maps/90598-pre-lighting-fixes-pack.html | Pencahayaan bawaan objek |
| Radar Map Fixes | https://libertycity.net/files/gta-san-andreas/31894-sanchez-fix.html | Terowongan & jembatan yang hilang di peta radar (disebut di halaman ini) |
| Project Props V2.2 Fixes | https://libertycity.net/files/gta-san-andreas/221956-project-props-v2.2-fixes.html | Contoh perbaikan posisi objek |

## 4. Kendaraan (model & handling)

| Sumber | Link | Isi |
|---|---|---|
| Vehicle Fixes (2022) | https://libertycity.net/files/gta-san-andreas/170788-vehicle-fixes.html | Lampu, interior, stiker, plat, knalpot per kendaraan |
| Fixed Vehicles Pack | https://libertycity.net/files/gta-san-andreas/79835-fix-vehicles-pack.html | Fix model kendaraan |
| Fix handling.cfg | https://libertycity.net/files/gta-san-andreas/169852-fix-handling.cfg.html | Knalpot & animasi masuk mobil |
| Fixed Vehicles (GTAForums) | http://gtaforums.com/topic/725635-wipsagta-san-andreas-fixed-vehicles/ | Proyek fix kendaraan vanilla |
| Improved SA Default Cars (MixMods) | http://www.mixmods.com.br/2015/08/improved-sa-default-cars-carros-originais-melhorados.html | Roda bulat & berbagai fix mobil |
| Fix satuan (Uranus, Sandking, Hotknife, HPV-1000, dll.) | https://libertycity.net/files/gta-san-andreas/31894-sanchez-fix.html | Contoh fix per model |

## 5. Cutscene & karakter

| Sumber | Link | Isi |
|---|---|---|
| SA Community Cutscene Fixes (SACCF) | https://libertycity.net/files/gta-san-andreas/221535-community-cutscene-fixes-improvements.html | Perbaikan semua cutscene secara menyeluruh (ada link GitHub di halamannya) |
| GTA SA Cutscenes fix v2.0 (Masked Man) | (bagian dari PS2 to Mobile + Fixes / Fix Version Edition, lihat bagian 1) | CJ gemuk di cutscene, karakter salah di Grove 4 Life & House Party |
| Original Hands for Proper Fixes | https://libertycity.net/user/catuaba_/files/gta-san-andreas/ | Contoh konsistensi model karakter |

## 6. Dokumentasi bug data & perbedaan versi

| Sumber | Link |
|---|---|
| sa_modern wiki — bagian "data fixes" & "script fixes" | https://github.com/Almamu/sa_modern/wiki |
| TCRF — Version and Platform Differences | https://tcrf.net/Grand_Theft_Auto:_San_Andreas/Version_and_Platform_Differences |
| TCRF — Unused Characters | https://tcrf.net/Grand_Theft_Auto:_San_Andreas/Unused_Characters |
| GTA Wiki — Mobile and PC Differences | https://gta.wiki/w/Mobile_and_PC_Differences |
| Format file data (PEDS, DAT) | https://www.grandtheftwiki.com/PEDS , https://www.grandtheftwiki.com/DAT |

---

## 7. Daftar kerja (diisi saat mulai)

Format: `kategori | bug | file di OBB | sumber fix | status`

| Kategori | Bug | File | Sumber | Status |
|---|---|---|---|---|
| skrip | | `data/script/mainV1.scm` | | |
| peta | | `texdb/gta3.img` / `.ipl` | | |
| kendaraan | | `texdb/gta3.img`, `data/handling.cfg` | | |
| cutscene | | `texdb/cutscene.img`, `anim/` | | |
| tekstur | | `texdb/<db>/*.etc.*` | | |

Urutan yang disarankan: **skrip (save rusak, misi macet) → peta (collision) → kendaraan → cutscene → tekstur**.
Semua dikemas sebagai OBB mod terpisah per kategori, misalnya `mod.10.skrip.obb`, `mod.20.peta.obb`, supaya mudah
dimatikan satu per satu.
