# FixPatch: wadah uji coba

Tempat mencoba perbaikan dan fitur baru libGTASA.so sebagai mod AML di luar APK. Yang sudah matang dipindahkan ke LimitAdjustment.

**Sekarang kosong.** Isinya sampai v1.79 sudah pindah ke `In-App/LimitAdjustment` v0.25 (`src/fix/`, daftar di `FIXES.md`).
Versi terpisah yang terakhir masih ada di riwayat repo: commit `3dadd6d`.

Untuk uji coba berikutnya: mulai dari `src/fix/fix.c` (alat tambal di bagian awalnya), dan jangan memakai penanda `FIXPATCH_LOADED`,
karena LimitAdjustment memakainya untuk mematikan libFixPatch.so lama.
