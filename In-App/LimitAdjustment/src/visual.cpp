// Kategori 4 - limit FLA tahap B: air, warna kendaraan, kotak timecyc, partikel.
#include "limitadjustment.h"
#include <stdlib.h>
#include <string.h>

static int Scale(int v, int num, int den) { return (int)((int64_t)v * num / den); }
static bool Move(const char* name, uint32_t slot, uint32_t old, size_t bytes) {
    void *mem = calloc(1, bytes), *prev;
    return mem && HookSlot(name, slot, old, mem, &prev);
}

// Air: game tidak memeriksa batas mana pun di sini.
static bool ApplyWater(uintptr_t base) {
    bool any = false;
    int v = g_cfg.waterLimit, q = Scale(301, v, 1021), t = Scale(6, v, 1021), l = Scale(700, v, 1021);
    if (v > 1021) {
        if (Move("air: vertex", 0x84F320, 0xCB7578, (size_t)v * 20))   LimitsSetCount("_ZN11CWaterLevel21m_nNumOfWaterVerticesE", v);
        if (Move("air: quad", 0x850C50, 0xCB69B0, (size_t)q * 10))     LimitsSetCount("_ZN11CWaterLevel18m_nNumOfWaterQuadsE", q);
        if (Move("air: segitiga", 0x84A118, 0xCB6980, (size_t)t * 8))  LimitsSetCount("_ZN11CWaterLevel22m_nNumOfWaterTrianglesE", t);
        if (Move("air: daftar", 0x84FC50, 0xCBC65C, (size_t)(l + 2) * 2))
            LimitsSetCount("_ZN11CWaterLevel33m_ElementsOnQuadsAndTrianglesListE", l);
        Log("Air: vertex 1021 -> %d, quad 301 -> %d, segitiga 6 -> %d, daftar 700 -> %d", v, q, t, l);
        any = true;
    }
    int b = g_cfg.waterBlocks;
    if (b > 70) {
        const Word w[] = {{0x6BCECC, 0x7101153F, 0x7100013Fu | (uint32_t)(b - 1) << 10}}; // cmp w9, #b-1
        // array dipindah dulu: lebih besar dari batas lama selalu aman, baru batasnya dinaikkan
        if (Move("air: blok X", 0x84CFB0, 0xCBCBDC, (size_t)b * 2) && Move("air: blok Y", 0x84F530, 0xCBCC68, (size_t)b * 2) &&
            PatchWords(base, "water_blocks", w, 1)) {
            LimitsSetCount("_ZN11CWaterLevel35m_NumBlocksOutsideWorldToBeRenderedE", b);
            Log("Air di luar peta: 70 -> %d blok", b);
            any = true;
        }
    }
    return any;
}

// Partikel: simpul tambahan dimasukkan ke daftar kosong milik FxManager (+0x38), 72 byte per partikel.
static uint8_t* s_prt;
static int (*s_fxInit)(uint8_t*);
static int FxInit_Hook(uint8_t* self) {
    int r = s_fxInit(self);
    auto add = (void (*)(void*, void*))GameSym("_ZN6List_c7AddItemEP10ListItem_c");
    int extra = g_cfg.particleLimit - 1000;
    if (!add || (!s_prt && !(s_prt = (uint8_t*)malloc((size_t)extra * 72)))) return r;
    memset(s_prt, 0, (size_t)extra * 72);
    for (int i = 0; i < extra; i++) add(self + 0x38, s_prt + i * 72);
    return r;
}

bool VisualApply(uintptr_t base) {
    bool any = ApplyWater(base);
    if (g_cfg.carColors > 128 && Move("warna kendaraan", 0x84CCD8, 0xB8D818, (size_t)g_cfg.carColors * 4)) {
        any = true; Log("Warna kendaraan (carcols.dat): 128 -> %d", g_cfg.carColors);
    }
    if (g_cfg.timecycBoxes > 32 && Move("kotak timecyc", 0x851BF8, 0xBD9B4C, (size_t)g_cfg.timecycBoxes * 40)) {
        any = true; Log("Kotak timecyc: 32 -> %d", g_cfg.timecycBoxes);
        LimitsSetCount("_ZN10CTimeCycle10m_NumBoxesE", g_cfg.timecycBoxes);
    }
    if (g_cfg.particleLimit > 1000 && HookSlot("partikel", 0x845AA0, 0x43DC20, (void*)FxInit_Hook, (void**)&s_fxInit)) {
        any = true; Log("Partikel aktif: 1000 -> %d", g_cfg.particleLimit);
    }
    return any;
}
