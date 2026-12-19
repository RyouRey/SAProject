// Menulis ke kode libGTASA.so. Setiap alamat dicocokkan dulu dengan isi aslinya.
#include "limitadjustment.h"
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static void FlushCode(uintptr_t a, size_t n) {
#ifdef __aarch64__
    for (uintptr_t p = a & ~15ul; p < a + n; p += 16) asm volatile("dc cvau, %0" :: "r"(p));
    asm volatile("dsb ish");
    for (uintptr_t p = a & ~15ul; p < a + n; p += 16) asm volatile("ic ivau, %0" :: "r"(p));
    asm volatile("dsb ish\n isb");
#else
    (void)a; (void)n;
#endif
}

bool PatchWords(uintptr_t base, const char* name, const Word* w, int n) {
    for (int i = 0; i < n; i++)
        if (*(volatile uint32_t*)(base + w[i].off) != w[i].expect) {
            Log("LEWATI %s: isi di 0x%X bukan yang asli (sudah diubah mod lain?)", name, w[i].off);
            return false;
        }
    uintptr_t page = (uintptr_t)getpagesize();
    for (int i = 0; i < n; i++) {
        uintptr_t a = base + w[i].off, p = a & ~(page - 1);
        if (mprotect((void*)p, page, PROT_READ | PROT_WRITE | PROT_EXEC) != 0 &&
            mprotect((void*)p, page, PROT_READ | PROT_WRITE) != 0) {
            Log("GAGAL %s: memori tidak bisa ditulis", name);
            for (int k = 0; k < i; k++) { // kembalikan yang sudah ditulis
                uintptr_t b = base + w[k].off, q = b & ~(page - 1);
                if (mprotect((void*)q, page, PROT_READ | PROT_WRITE) == 0) *(volatile uint32_t*)b = w[k].expect;
                mprotect((void*)q, page, PROT_READ | PROT_EXEC);
                FlushCode(b, 4);
            }
            return false;
        }
        *(volatile uint32_t*)a = w[i].value;
        mprotect((void*)p, page, PROT_READ | PROT_EXEC);
        FlushCode(a, 4);
    }
    return true;
}

// ---- Array yang dipindah: dlsym() ikut diarahkan ke tempat baru ----
// Mod lain mengambil alamat array game lewat dlsym. Tanpa ini mereka membaca tempat lama yang sudah tidak dipakai.
static void MoveSymbol(uintptr_t old, uintptr_t to) {
    struct Sym { uint32_t name; uint8_t info, other; uint16_t shndx; uint64_t value, size; };
    const uint8_t* b = (const uint8_t*)GameBase();
    static Sym *s_tab, *s_end;
    if (!s_tab) {
        uint64_t ph = *(const uint64_t*)(b + 0x20), hash = 0, sym = 0;
        int n = *(const uint16_t*)(b + 0x38);
        for (int i = 0; i < n; i++) {
            const uint8_t* p = b + ph + i * 56;
            if (*(const uint32_t*)p != 2) continue; // PT_DYNAMIC
            for (const uint64_t* d = (const uint64_t*)(b + *(const uint64_t*)(p + 16)); d[0]; d += 2) {
                if (d[0] == 4) hash = d[1]; // DT_HASH
                if (d[0] == 6) sym = d[1]; // DT_SYMTAB
            }
        }
        if (!sym || !hash) return;
        s_tab = (Sym*)(b + sym); s_end = s_tab + *(const uint32_t*)(b + hash + 4); // nchain = jumlah simbol
    }
    uintptr_t page = (uintptr_t)getpagesize();
    for (Sym* s = s_tab; s < s_end; s++) {
        if (s->value != old || (s->info & 15) != 1) continue; // 1 = data
        uintptr_t p = (uintptr_t)&s->value & ~(page - 1);
        if (mprotect((void*)p, page, PROT_READ | PROT_WRITE | PROT_EXEC) != 0 && mprotect((void*)p, page, PROT_READ | PROT_WRITE) != 0) return;
        *(volatile uint64_t*)&s->value = to - GameBase();
        mprotect((void*)p, page, PROT_READ | PROT_EXEC);
    }
}

// ---- Ganti tujuan panggilan lewat tabel GOT libGTASA.so ----
bool HookSlot(const char* name, uint32_t slot, uint32_t func, void* to, void** orig) {
    void** p = (void**)(GameBase() + slot);
    if (!*p) { Log("LEWATI %s: alamat kosong", name); return false; }
    if ((uintptr_t)*p != GameBase() + func) Log("%s sudah di-hook mod lain, disambung", name);
    uintptr_t page = (uintptr_t)getpagesize(), a = (uintptr_t)p & ~(page - 1);
    if (mprotect((void*)a, page, PROT_READ | PROT_WRITE) != 0) { Log("GAGAL %s: GOT tidak bisa ditulis", name); return false; }
    *orig = *p;
    *(void* volatile*)p = to;
    mprotect((void*)a, page, PROT_READ);
    if (func >= 0x852000) MoveSymbol(func, (uintptr_t)to); // data, bukan fungsi
    return true;
}

// movz wD, #imm16, lsl #16
static uint32_t MovzHi(int rd, uint32_t value) { return 0x52A00000u | ((value >> 16) << 5) | (uint32_t)rd; }
static uint32_t FloatBits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

bool PatchesApply(uintptr_t base) {
    bool any = false;
    if (g_cfg.textureBudget) {
        uint32_t v = (uint32_t)g_cfg.textureBudget << 20; // texel (lebar x tinggi)
        const Word w[] = {
            {0x285DE4, 0x52A05A18, MovzHi(24, v)},        // UpdateStreaming: batas
            {0x285E50, 0x52BFA60B, MovzHi(11, 0u - v)},   // UpdateStreaming: -batas
            {0x285138, 0x52A05A00, MovzHi(0, v)},         // GetMaxStorage
        };
        if (PatchWords(base, "texture_budget", w, 3)) {
            any = true;
            Log("Budget texture: 45 -> %d (setara texture 1024x1024)", g_cfg.textureBudget);
        }
    }
    if (g_cfg.textureSpeed) {
        uint32_t f = FloatBits((float)g_cfg.textureSpeed * 1000.0f);
        const Word w[] = { // tiga tingkat kecepatan menurut kelas GPU
            {0x7140A0, FloatBits(225280.0f), f},
            {0x7140A4, FloatBits(512000.0f), f},
            {0x7140A8, FloatBits(768000.0f), f},
        };
        if (PatchWords(base, "texture_speed", w, 3)) {
            any = true;
            Log("Kecepatan muat texture: maks 768 -> %d ribu texel/detik", g_cfg.textureSpeed);
        }
    }
    if (g_cfg.filesFirst && FilesHook(base)) {
        any = true;
        Log("File di folder files/ didahulukan dari isi APK");
    }
    if (ExpandApply(base)) any = true;
    if (ListsApply(base)) any = true;
    if (WorldApply(base)) any = true;
    if (VisualApply(base)) any = true;
    if (DataApply(base)) any = true;
    if (ScmApply(base)) any = true;
    if (IdsApply(base)) any = true;
    if (MapApply(base)) any = true;
    if (SaveApply(base)) any = true;
    if (ShadowsApply(base)) any = true;
    if (FrameApply(base)) any = true;
    if (ClockApply(base)) any = true;
    if (CacheApply(base)) any = true;
    if (ProfApply(base)) any = true;
    return any;
}
