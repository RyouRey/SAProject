#include "limitadjustment.h"
#include <dlfcn.h>
#include <unistd.h>

static void*     s_handle = nullptr;
static uintptr_t s_base   = 0;
static int       s_pipe[2] = {-1, -1};

void* GameSym(const char* name) { return s_handle ? dlsym(s_handle, name) : nullptr; }
uintptr_t GameBase() { return s_base; }

bool GameInit() {
    s_handle = dlopen("libGTASA.so", RTLD_NOW | RTLD_NOLOAD); // jangan memuat salinan baru
    if (!s_handle) return false;
    void* p = GameSym("_ZN6CPools10InitialiseEv");
    Dl_info info;
    if (!p || !dladdr(p, &info)) return false;
    s_base = (uintptr_t)info.dli_fbase;
    return pipe(s_pipe) == 0;
}

// Alamat relatif beberapa simbol dari libGTASA.so 2.10 arm64
// (sha256 12527bfdb63889c0...). Cocok semua = alamat simbol lokal boleh dipakai.
bool GameLayoutOk() {
    static int s_ok = -1; // dinilai sekali: sesudah patch, alamat beberapa simbol memang berubah
    if (s_ok >= 0) return s_ok != 0;
    static const struct { const char* name; uintptr_t off; } k[] = {
        {"_ZN6CPools10InitialiseEv",               0x4F1364},
        {"_ZN10CStreaming5Init2Ev",                0x5572F8},
        {"_ZN10CModelInfo14AddAtomicModelEi",      0x45C2AC},
        {"_ZN10CStreaming18ms_memoryAvailableE",   0x85EBD8},
        {"_ZN10CModelInfo16ms_modelInfoPtrsE",     0xB666E0},
        {"RsGlobal",                               0xC9B320},
    };
    for (auto& e : k)
        if ((uintptr_t)GameSym(e.name) != s_base + e.off) { s_ok = 0; return false; }
    s_ok = 1;
    return true;
}

// Pool dihapus & dibuat ulang saat new game / load. Membaca lewat pipe membuat
// kernel yang memeriksa alamatnya: alamat mati = gagal biasa, bukan crash.
bool SafeRead(void* dst, const void* src, size_t n) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    while (n) {
        size_t c = n < 4096 ? n : 4096; // <= PIPE_BUF: tulis atomik, tidak memblokir
        ssize_t w = write(s_pipe[1], s, c);
        if (w <= 0) return false;
        for (ssize_t got = 0; got < w; ) {
            ssize_t r = read(s_pipe[0], d + got, (size_t)(w - got));
            if (r <= 0) return false;
            got += r;
        }
        d += w; s += w; n -= (size_t)w;
    }
    return true;
}
