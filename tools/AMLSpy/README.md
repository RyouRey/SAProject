# AMLSpy

Mod AML kecil untuk **mencatat** semua patch dan hook yang dipasang mod lain lewat interface AML
(`GetSym`, `Hook`, `HookPLT`, `HookB/BL/BLX`, `HookVtableFunc`, `HookInline`, `Write`, `PlaceNOP`,
`PlaceNOP4`, `PlaceJMP`, `PlaceRET`, `PlaceBL/BLX`, `Redirect`, `RedirectReg`).
Mod lain tidak diubah: tiap panggilan dicatat lalu diteruskan ke fungsi AML aslinya.

## Pakai
1. Taruh `libAMLSpy.so` di folder mods AML bersama mod yang mau diamati.
2. Jalankan game sampai menu utama, lalu tutup.
3. Ambil `Android/data/<pkg>/cache/AMLSpy.log` (juga ada di logcat tag `AMLSpy`).

Format baris:

    Write       libGTASA.so+0x61ae04 (...) len=4 : a7 38 22 1e    <- libJPatch64.so+0x6c86c
    GetSym      "_ZN...Ev" -> libGTASA.so+0x... (...)            <- libJPatch64.so+0x...
    Hook        libGTASA.so+0x... (simbol) => libJPatch64.so+0x... <- libJPatch64.so+0x...

Alamat `libX.so+0xOFF` = offset di file itu, jadi bisa langsung dicari di disassembly.
Fitur yang dimatikan di config mod yang diamati tidak akan muncul (tidak dipasang).

Lepas `libAMLSpy.so` lagi setelah selesai.
