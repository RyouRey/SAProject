// Kategori 4 - limit FLA tahap E bagian 2: ukuran dunia.
//
// Benda disimpan di kisi sektor 50 x 50 meter (120 x 120 = koordinat -3000 s.d. 3000) dan benda jauh (LOD) di kisi
// 200 x 200 meter (30 x 30). Di luar itu semua benda dipaksa masuk sektor tepi. Di sini kisinya dua kali lipat
// (240 x 240 dan 60 x 60): ukuran sektornya tetap, jadi beban per frame tidak berubah.
#include "limitadjustment.h"
#include <stdlib.h>
#include "map_table.h"

// Batas koordinat dipanggil dari tabel angka yang dipakai bersama kode lain, jadi pemakainya diarahkan ke angka baru
struct FloatRef { Ref adrp; uint8_t index; }; // add/addWord = instruksi ldr-nya
static const float kEdges[] = {-6000.0f, 6000.0f, 5999.0f};
static const FloatRef kEdgeRefs[] = {
    {{0x4CD5E0, 0, 0x4CD5E4, 0}, 0}, {{0x4CD5E8, 0, 0x4CD5F0, 0}, 1}, {{0x4CD5F4, 0, 0x4CD5FC, 0}, 2}, // CEntity::Add
    {{0x4CD8B8, 0, 0x4CD8BC, 0}, 0}, {{0x4CD8C0, 0, 0x4CD8C4, 0}, 1}, {{0x4CD8C8, 0, 0x4CD8CC, 0}, 2}, // CEntity::Remove
    {{0x6FC668, 0, 0x6FC698, 0}, 0}, {{0x6FC66C, 0, 0x6FC69C, 0}, 1},                                  // peluru
};
static const uint32_t kEdgeWords[][2] = {
    {0xD0001368, 0xBD440105}, {0xD0001368, 0xBD43FD06}, {0xD0001408, 0xBD4F7107}, {0xD0001368, 0xBD440105}, {0xD0001368, 0xBD43FD06}, {0xD0001408, 0xBD4F7107}, {0xF00001E9, 0xBD44012F}, {0xF00001EA, 0xBD43FD49},
};

static bool ApplyTracks(uintptr_t base) { // ukuran penampung saat berkas dibaca
    if (!g_cfg.tracksBig) return false;
    const Word w[] = {{0x6A0220, 0x5296A600, 0x52A00200}, {0x6A0234, 0x5296A602, 0x52A00202}}; // 46384 -> 1 MB
    if (!PatchWords(base, "tracks.dat", w, 2)) return false;
    Log("Rel kereta (tracks.dat): 46384 -> 1048576 byte");
    return true;
}

bool MapApply(uintptr_t base) {
    bool any = ApplyTracks(base);
    if (g_cfg.worldSize <= 6000) return any;
    const int n2x = sizeof kWorld2x / sizeof *kWorld2x, nEdge = sizeof kEdgeRefs / sizeof *kEdgeRefs;
    if (*(uintptr_t*)(base + 0x84AEC0) != base + 0xBDCB20 || *(uintptr_t*)(base + 0x84C750) != base + 0xC16720) {
        Log("LEWATI ukuran dunia: sudah diubah pihak lain");
        return any;
    }
    void *sectors = calloc(240 * 240, 16), *lods = calloc(60 * 60, 8), *prev;
    float* f = (float*)NearAlloc(base, sizeof kEdges);
    if (!sectors || !lods || !f) { Log("GAGAL ukuran dunia: memori"); return any; }
    for (int i = 0; i < 3; i++) f[i] = kEdges[i];

    static Word w[n2x + nEdge * 2];
    int n = 0;
    for (auto& x : kWorld2x) w[n++] = x;
    for (int i = 0; i < nEdge; i++) {
        Ref r = kEdgeRefs[i].adrp;
        r.adrpWord = kEdgeWords[i][0]; r.addWord = kEdgeWords[i][1];
        const uint8_t* to = (const uint8_t*)(f + kEdgeRefs[i].index);
        w[n++] = PointAdrp(base, r, to);
        w[n++] = {r.add, r.addWord, (r.addWord & ~(0xFFFu << 10)) | (uint32_t)(((uintptr_t)to & 0xFFF) / 4) << 10};
    }
    if (!PatchWords(base, "ukuran dunia", w, n)) return any;
    HookSlot("sektor dunia", 0x84AEC0, 0xBDCB20, sectors, &prev);
    HookSlot("sektor LOD", 0x84C750, 0xC16720, lods, &prev);
    Log("Ukuran dunia: 6000 -> 12000 (koordinat -6000 s.d. 6000), %d tempat di kode disesuaikan", n);
    return true;
}
