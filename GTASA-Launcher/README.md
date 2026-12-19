# GTA SA 2.10 (arm64) — launcher buatan sendiri

Aplikasi Java kecil buatan sendiri yang memuat `libGTASA.so` dan melayani semua yang dibutuhkannya lewat JNI.
Tidak memakai kode Java Rockstar (classes.dex). Kontraknya diambil dari source decompile
github.com/Almamu/gtasa-android-matching (`src/OSWrapper/OS_AND`, `jnilibs/nv_*`, `war_*`).

## Kelas (nama & signature wajib sama, dicari libGTASA lewat JNI)
Rantai activity: `GTASA` → `WarMedia` → `WarBilling` → `WarGamepad` → `WarBase` → `NvEventQueueActivity` → Activity.

| Kelas | Isi |
|---|---|
| `com.nvidia.devtech.NvEventQueueActivity` | 13 native (didaftarkan JNI_OnLoad libGTASA) + jniNvAPKInit; EGL (InitEGLAndGLES2, makeCurrent, unMakeCurrent, swapBuffers) dari thread native; sentuh, tombol, lifecycle, loadFile/loadTexture |
| `com.nvidia.devtech.NvUtil` | STORAGE_ROOT (= Android/data/<paket>/files/) dan STORAGE_ROOT_BASE |
| `com.wardrumstudios.utils.WarMedia` | path OBB, info perangkat, memori, bahasa, wake lock, getar; film, cloud, statistik, keyboard: kosong |
| `WarGamepad`, `WarBilling`, `WarHttp`, `WarService`, `WarAdMob`, `WarBase` | kosong / nilai aman |
| `com.rockstargames.gtasa.GTASA` | memuat libGTASA lalu mod (LimitAdjustment, ModernUI, AML) kalau ada di APK |

Total 103 method/field/native; semuanya dicek ada di dex hasil build.

## Belum ada (sengaja kosong dulu)
Film intro (dilewati), gamepad, keyboard layar (input teks), cloud save, jaringan.

## File .so (pasang sendiri)
- `app/src/main/jniLibs/arm64-v8a/`: libSCAnd.so, libOpenAL64.so (wajib), mod (opsional)
- `app/src/main/gtasaPrebuilt/arm64-v8a/`: libGTASA.so asli

## Saklar libGTASA (gradle.properties)
- `gtasa.fromSource=false` (bawaan): libGTASA.so asli.
- `gtasa.fromSource=true`: dibangun dari `app/src/main/cpp` (711 unit, CMake). Alamat fungsi berbeda dari aslinya:
  mod yang memakai offset tetap (LimitAdjustment, ModernUI, JPatch) tidak jalan.

## Data
`assets/` dari APK asli (tidak ada di repo: salin sendiri ke `app/src/main/assets/`). Source decompile untuk
`gtasa.fromSource=true` juga tidak ada di repo: lihat `app/src/main/cpp/gtasa/AMBIL-SOURCE-DI-SINI.txt`.
 OBB tetap di `Android/obb/com.rockstargames.gtasa/` (main.*.obb, patch.*.obb dicari otomatis).
Save & setting di `Android/data/com.rockstargames.gtasa/files/`. Paket sama dengan aslinya: uninstall APK lama
dulu (tanda tangan berbeda), dan backup save karena uninstall menghapus Android/data.
