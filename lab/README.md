# Lab

GTA SA dibangun dari source decompile [Almamu/gtasa-android-matching](https://github.com/Almamu/gtasa-android-matching)
(port Linux, x86 32-bit), dijalankan di layar virtual dengan render software. Dipakai untuk mencoba ide bore up di
source (gambar benar? crash?), melacak bug memori (ASan/gdb), dan mengambil screenshot sendiri.

Batasan: FPS di sini tidak mewakili HP, dan mod arm64 (In-App/AML) tidak bisa dimuat di lab ini.
Ukuran performa asli tetap dari dyno LimitAdjustment di HP.

```sh
sudo sh lab/setup.sh GTA_SA_2_10.apk main.8.com.rockstargames.gtasa.obb patch.8.com.rockstargames.gtasa.obb
sh lab/run.sh 300
```

- `patches/port-linux-head.patch`: untuk commit `3522df15`. Dua patch port (hud, credits_overlay) disesuaikan dengan
  source terbaru, dan standar C++ dinaikkan ke 14 supaya bisa dikompilasi clang 18.
- Mesin tanpa kartu suara wajib `ALSOFT_DRIVERS=null` (sudah di `run.sh`), kalau tidak kode audio game
  (`OALService`) memakai `OALSource` yang sudah dibebaskan dan game crash acak beberapa detik setelah masuk permainan.
- ASan 32-bit: build dengan gcc (`lib32asan8`), clang di Ubuntu tidak punya runtime ASan i386.
  gcc butuh `-include` header berisi `#define __builtin_assume(x) ((void)0)`.
