# SAProject

Mod untuk GTA San Andreas Android **2.10 arm64**.

| Folder | Isi |
|---|---|
| `GTASA-Launcher/` | Launcher Java buatan sendiri (project Code on the Go) yang memuat libGTASA.so, pengganti kode Java asli |
| `In-App/` | Mod yang ditanam di APK (`lib/arm64-v8a/`, dimuat lewat `System.loadLibrary` di smali) |
| `AML/` | Mod biasa di luar APK (folder mods AML) |
| `tools/` | Skrip build arm64 (freestanding, tanpa NDK) dan alat analisis libGTASA |
| `lab/` | Lab pengujian: GTA SA dari source decompile, jalan di Linux tanpa GPU |

## Urutan muat di smali (mod In-App)

```
GTASA → LimitAdjustment → ModernUI → AML
```

GTASA harus paling awal (mod menempel ke libGTASA yang sudah dimuat). ModernUI sebelum AML,
karena ModernUI melewati slot yang sudah diubah mod lain.

## Build

Butuh `clang` dan `lld` (Linux, atau Termux: `pkg install clang lld`).

```sh
sh tools/build/build_stubs.sh   # sekali
sh tools/build/build_la.sh      # In-App/LimitAdjustment/bin/libLimitAdjustment.so (Termux atau NDK)
sh tools/build/build_mu.sh      # In-App/ModernUI/bin/libModernUI.so (tanam APK)
sh tools/build/build_mu.sh aml  # In-App/ModernUI/bin/libModernUI-aml.so (folder mods AML)
```

## Yang tidak ada di repo ini

libGTASA.so, APK, OBB, dan source decompile game milik Rockstar. Siapkan sendiri dari salinan game sendiri.
