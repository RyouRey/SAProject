// Cache bawaan game di files/: MINFO.BIN (nomor model untuk tiap baris IPL) dan CINFO.BIN (data tabrakan dan IPL).
//
// Keduanya dibuat sekali lalu dipakai terus selama filenya ada. Kalau isi peta, urutan file, nomor ID,
// atau limit berubah sesudah cache dibuat, isinya basi:
//  - MINFO.BIN: GetModelInfoFast tidak mencari ulang saat nomor di cache tidak cocok, bangunan itu tidak
//    dibuat sama sekali -> dunia bolong, pemain jatuh menembus tanah.
//    Bufernya juga tetap 20550 baris tanpa batas: peta yang lebih besar menulis melewati bufer.
//  - CINFO.BIN: tabrakan dan bagian IPL dipakai dari isi lama.
// FLA punya pilihan yang sama ("Disable CINFO.BIN and MINFO.BIN loading"). Di sini cache tetap ditulis
// ulang tiap start (selalu cocok dengan keadaan sekarang), tapi tidak pernah dibaca.
#include "limitadjustment.h"
#include <string.h>
#include <stdlib.h>

static void (*s_begin)(uint8_t*, char*);
static void (*s_startCache)();
static void* (*s_newArray)(size_t);

static void Begin_Hook(uint8_t* acc, char* name) {
    s_begin(acc, name);
    if (acc[0x1E]) return;   // accelerator dimatikan oleh game sendiri
    acc[0x1F] = 0;           // anggap file tidak ada: semua nama dicari biasa, hasilnya dicatat
    // indeks baris 16 bit tanpa batas: bufer dibuat cukup untuk 65536 baris supaya tidak pernah meluap
    void** buf = (void**)acc;
    void* big = s_newArray ? s_newArray(65536 * 2) : malloc(65536 * 2);
    if (big) {
        memset(big, 0xFF, 65536 * 2);
        *buf = big; // bufer lama 41100 byte dibiarkan (sekali saat start)
    }
}

static void StartCache_Hook() {
    uint8_t* dontBuild = (uint8_t*)GameSym("bDontBuildPaths");
    if (!dontBuild) { s_startCache(); return; }
    const uint8_t old = *dontBuild;
    *dontBuild = 0; // CINFO.BIN hanya dibaca bila flag ini nyala: dimatikan sebentar agar cache dibuat baru
    s_startCache();
    *dontBuild = old;
}

bool CacheApply(uintptr_t base) {
    (void)base;
    if (g_cfg.gameCache) { Log("Cache CINFO.BIN dan MINFO.BIN: dipakai (game_cache=1)"); return false; }
    *(void**)&s_newArray = GameSym("_Znam");
    bool a = HookSlot("cache MINFO.BIN", 0x848C30, 0x45D3FC, (void*)Begin_Hook, (void**)&s_begin);
    bool b = HookSlot("cache CINFO.BIN", 0x841F60, 0x5511E0, (void*)StartCache_Hook, (void**)&s_startCache);
    Log("Cache CINFO.BIN dan MINFO.BIN: tidak dibaca, dihitung ulang tiap start%s", a && b ? "" : " (sebagian gagal, lihat di atas)");
    return a || b;
}
