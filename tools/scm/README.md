# Alat skrip (main.scm)

- `scmdis.py`: pembongkar `mainV1.scm` & `scriptv1.img` versi Android 2.10. Definisi opcode: https://github.com/sannybuilder/library (folder `sa` & `sa_mobile`).
- `gen.py`: membuat `In-App/LimitAdjustment/src/fix/script_fix.inc` (batch 57). Berhenti kalau byte di skrip tidak sama dengan yang diharapkan.
- `sim.py` + `uji.c`: menjalankan potongan bytecode asli di 30/60/90/120 FPS untuk membandingkan sebelum dan sesudah.

`SCM_LIB=<library> SCM_DATA=<folder skrip> python3 gen.py`
