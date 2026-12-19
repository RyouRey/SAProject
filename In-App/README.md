# Mod di dalam APK

- **LimitAdjustment** (v0.24): pengganti FLA + libthreadfix. Limit, pool, streaming, frame pacing, crash log,
  dan dyno (pengukur waktu tiap bagian frame, tahap awal bore up mesin). Catatan versi: `LimitAdjustment/ROADMAP.md`.
- **ModernUI** (v0.9.7): menu modern bergaya game shooter, semuanya OpenGL tanpa tekstur game. `bin/libModernUI.so`
  versi tanam (tanpa log/.ini), `bin/libModernUI-aml.so` versi folder mods AML. Catatan versi: `ModernUI/README.md`.

Tes di PC: `LimitAdjustment/test/*.cpp` (crash handler dan tabel), `sh tools/build/test_mu.sh` (semua layar ModernUI).
