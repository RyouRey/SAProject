// assetscrash.log - aset apa yang sedang dipakai game saat crash.
//
// Selama main hanya dicatat hal yang murah: nama tiap berkas di IMG, berkas yang sedang diolah, dan 32 berkas terakhir.
// Saat crash, isi register dan stack dicocokkan dengan daftar benda, model, dan texture milik game untuk mencari nama
// asetnya. Semua memori game dibaca lewat pipe (CrashRead), jadi alamat rusak tidak membuat pencatat ini ikut crash.
// Sesudahnya handler sebelumnya (AML, Android) tetap dipanggil.
#include "limitadjustment.h"
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

// ---- Catatan selama main ----
static const int kIds = 32768, kNameLen = 24, kRing = 32;
static char* s_names;   // "nama\0ext", 24 byte per nomor ID
static uint8_t** s_infoPtr; // CStreaming::ms_aInfoForModel (GOT)
struct Loaded { int id; uint32_t size, head[4]; uint8_t ok, large; };
static Loaded s_ring[kRing];
static volatile uint32_t s_ringAt;
static Loaded s_now;                 // yang sedang diolah
static volatile int s_nowTid, s_texTid;
static uint8_t* volatile s_texDb;
static volatile uint32_t s_texIndex;

static int Tid() { return (int)syscall(SYS_gettid); }

extern "C" {
__attribute__((visibility("hidden"))) uintptr_t la_convert_next = 0, la_finish_next = 0, la_texture_next = 0, la_setcd_orig = 0;
__attribute__((visibility("hidden"))) void la_setcd_note(uint8_t* info, uint32_t, uint32_t, const char* entry, uintptr_t from);
}
#ifdef __aarch64__
// Tiap trampolin berisi 4 instruksi pertama fungsi aslinya, lalu melompat ke instruksi kelima.
extern "C" uint64_t la_convert(uint8_t*, int, int);
extern "C" uint64_t la_finish(uint8_t*, int);
extern "C" uint64_t la_texture(uint8_t*, uint32_t);
extern "C" void la_setcd();
asm(R"(
    .text
    .p2align 2
    .hidden la_convert
    .globl la_convert
    .type la_convert, %function
la_convert:
    sub sp, sp, #0x90
    stp x28, x27, [sp, #0x30]
    stp x26, x25, [sp, #0x40]
    stp x24, x23, [sp, #0x50]
    adrp x17, la_convert_next
    ldr x17, [x17, :lo12:la_convert_next]
    br x17
    .size la_convert, .-la_convert
    .hidden la_finish
    .globl la_finish
    .type la_finish, %function
la_finish:
    sub sp, sp, #0x60
    stp x26, x25, [sp, #0x10]
    stp x24, x23, [sp, #0x20]
    stp x22, x21, [sp, #0x30]
    adrp x17, la_finish_next
    ldr x17, [x17, :lo12:la_finish_next]
    br x17
    .size la_finish, .-la_finish
    .hidden la_texture
    .globl la_texture
    .type la_texture, %function
la_texture:
    sub sp, sp, #0x180
    stp x28, x25, [sp, #0x130]
    stp x24, x23, [sp, #0x140]
    stp x22, x21, [sp, #0x150]
    adrp x17, la_texture_next
    ldr x17, [x17, :lo12:la_texture_next]
    br x17
    .size la_texture, .-la_texture
    // SetCdPosnAndSize: pemanggilnya menyimpan baris direktori IMG di x28
    .hidden la_setcd
    .globl la_setcd
    .type la_setcd, %function
la_setcd:
    stp x0, x1, [sp, #-0x20]!
    stp x2, x30, [sp, #0x10]
    mov x3, x28
    mov x4, x30
    bl la_setcd_note
    ldp x2, x30, [sp, #0x10]
    ldp x0, x1, [sp], #0x20
    adrp x17, la_setcd_orig
    ldr x17, [x17, :lo12:la_setcd_orig]
    br x17
    .size la_setcd, .-la_setcd
)");
#else
static uint64_t la_convert(uint8_t*, int, int) { return 1; }
static uint64_t la_finish(uint8_t*, int) { return 1; }
static uint64_t la_texture(uint8_t*, uint32_t) { return 0; }
static void la_setcd() {}
#endif

void la_setcd_note(uint8_t* info, uint32_t, uint32_t, const char* entry, uintptr_t from) {
    if (from != GameBase() + 0x557B5C || !s_names) return;
    intptr_t id = (info - *s_infoPtr) / 20;
    if (id < 0 || id >= kIds) return;
    char* to = s_names + id * kNameLen;
    memcpy(to, entry + 8, kNameLen); // titiknya sudah diganti 0 oleh game
    to[kNameLen - 1] = 0;
}

static void Begin(uint8_t* data, int id, bool large, Loaded* before) {
    *before = s_now;
    Loaded n = {};
    n.id = id; n.large = large;
    if (id >= 0 && id < kIds) memcpy(&n.size, *s_infoPtr + id * 20 + 0xC, 4);
    n.size *= 2048;
    if (data && n.size) memcpy(n.head, data, 16);
    s_now = n;
    s_nowTid = Tid();
}
static void End(bool ok, const Loaded& before) {
    s_now.ok = ok;
    uint32_t at = s_ringAt;
    s_ring[at % kRing] = s_now;
    s_ringAt = at + 1;
    s_now = before;
    if (!before.size) s_nowTid = 0;
}
static uint64_t Convert_Hook(uint8_t* data, int id, int channel) {
    Loaded before;
    Begin(data, id, false, &before);
    uint64_t r = la_convert(data, id, channel);
    End(r & 1, before);
    return r;
}
static uint64_t Finish_Hook(uint8_t* data, int id) {
    Loaded before;
    Begin(data, id, true, &before);
    uint64_t r = la_finish(data, id);
    End(r & 1, before);
    return r;
}
static uint64_t Texture_Hook(uint8_t* db, uint32_t index) {
    s_texDb = db; s_texIndex = index; s_texTid = Tid();
    uint64_t r = la_texture(db, index);
    s_texTid = 0;
    return r;
}

// ---- Alat saat crash: tanpa malloc, tanpa FILE* ----
static int s_fd = -1, s_probe[2] = {-1, -1};
static char s_path[400], s_prev[400], s_mainLog[400];
static long s_zone; // selisih jam setempat dengan UTC

static bool CrashRead(void* to, const void* from, size_t n) { // seperti SafeRead, tapi pipanya tidak dipakai thread lain
    uint8_t* d = (uint8_t*)to;
    const uint8_t* s = (const uint8_t*)from;
    while (n) {
        ssize_t w = write(s_probe[1], s, n < 4096 ? n : 4096);
        if (w <= 0) return false;
        for (ssize_t got = 0; got < w;) {
            ssize_t r = read(s_probe[0], d + got, (size_t)(w - got));
            if (r <= 0) return false;
            got += r;
        }
        d += w; s += w; n -= (size_t)w;
    }
    return true;
}
template <class T> static bool Get(T* to, uintptr_t from) { return CrashRead(to, (const void*)from, sizeof(T)); }
static bool GetText(char* to, int max, uintptr_t from) { // hanya huruf biasa
    to[0] = 0;
    for (int i = 0; i < max - 1; i++) {
        char c;
        if (!from || !Get(&c, from + (uintptr_t)i)) { to[0] = 0; return false; }
        to[i] = c; to[i + 1] = 0;
        if (!c) return i > 0;
        if (c < 32 || c > 126) { to[0] = 0; return false; }
    }
    return true;
}
static void Out(const char* f, ...) __attribute__((format(printf, 1, 2)));
static void Out(const char* f, ...) {
    static char b[512];
    va_list a;
    va_start(a, f);
    int n = vsnprintf(b, sizeof b - 1, f, a);
    va_end(a);
    if (n < 0) return;
    if (n > (int)sizeof b - 2) n = (int)sizeof b - 2;
    b[n++] = '\n';
    if (write(s_fd, b, (size_t)n) < 0) return;
}

// ---- Menerjemahkan ----
static const char* Kind(const char* ext, int id) {
    if (!strcmp(ext, "dff")) return "model";
    if (!strcmp(ext, "txd")) return "texture TXD";
    if (!strcmp(ext, "col")) return "tabrakan";
    if (!strcmp(ext, "ipl")) return "peta IPL";
    if (!strcmp(ext, "ifp")) return "animasi";
    if (!strcmp(ext, "rrr")) return "rekaman kendaraan";
    if (!strcmp(ext, "scm")) return "script";
    if (!strcmp(ext, "dat")) return "jalur";
    return IdsKind(id);
}
static const char* AssetName(int id) { // "infernus.dff (model, ID 411, dari MODELS\GTA3.IMG)"
    static char out[160];
    char ext[8] = "", img[44] = "";
    const char* name = "";
    if (id >= 0 && id < kIds) {
        name = s_names + id * kNameLen;
        size_t n = strlen(name);
        if (n && n + 2 < (size_t)kNameLen)
            for (int i = 0; i < 3; i++) { char c = name[n + 1 + (size_t)i]; if (!c) break; ext[i] = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c); ext[i + 1] = 0; }
        uint8_t* info = nullptr; uint8_t file = 0; uintptr_t files = 0;
        if (name[0] && Get(&info, (uintptr_t)s_infoPtr) && Get(&file, (uintptr_t)info + (uintptr_t)id * 20 + 7) &&
            Get(&files, GameBase() + 0x84B5D0) && file < 32) GetText(img, 40, files + file * 48u);
    }
    if (name[0]) snprintf(out, sizeof out, "%s.%s (%s, ID %d%s%s)", name, ext, Kind(ext, id), id, img[0] ? ", dari " : "", img);
    else         snprintf(out, sizeof out, "ID %d (%s, tidak ada berkasnya di IMG)", id, Kind("", id));
    return out;
}

// Pemeriksaan kepala berkas. nullptr = tidak ada yang aneh
static const char* Suspicious(const Loaded& a) {
    if (a.id < 0 || a.id >= kIds) return "nomor ID di luar batas";
    if (!a.size) return "ukurannya 0 di direktori IMG";
    if (a.large) return nullptr; // penyangganya mulai dari tengah berkas
    static char out[120];
    const char* name = s_names + a.id * kNameLen;
    size_t n = strlen(name);
    char e = name[0] && n + 2 < (size_t)kNameLen ? (char)(name[n + 1] | 32) : 0;
    const uint32_t tag = a.head[0];
    if (!tag && !a.head[1] && !a.head[2]) return "isinya kosong (nol semua)";
    if (e == 'd' && a.id < 26000) { // dff
        if (tag != 0x10 && tag != 0x2B) { snprintf(out, sizeof out, "bukan DFF yang wajar (kode awal 0x%X, harusnya 0x10 atau 0x2B)", tag); return out; }
        if (a.head[1] + 12 > a.size) { snprintf(out, sizeof out, "berkas terpotong: isinya mengaku %u byte, di IMG hanya %u", a.head[1] + 12, a.size); return out; }
        const uint32_t v = a.head[2];
        if (v != 0x1803FFFF) { snprintf(out, sizeof out, "versi RenderWare 0x%X, DFF GTA SA biasanya 0x1803FFFF", v); return out; }
    } else if (e == 't') {
        if (tag != 0x16) { snprintf(out, sizeof out, "bukan TXD yang wajar (kode awal 0x%X, harusnya 0x16)", tag); return out; }
        if (a.head[1] + 12 > a.size) { snprintf(out, sizeof out, "berkas terpotong: isinya mengaku %u byte, di IMG hanya %u", a.head[1] + 12, a.size); return out; }
    } else if (e == 'c') {
        const uint32_t k = tag & 0xFFFFFF;
        if (k != 0x4C4F43) return "bukan COL yang wajar (tidak diawali COLL/COL2/COL3/COL4)";
        if (a.head[1] + 8 > a.size) return "berkas COL terpotong";
    } else if (e == 'i' && (name[n + 2] | 32) == 'f') {
        if ((tag & 0xFFFFFF) != 0x504E41) return "bukan IFP yang wajar (tidak diawali ANP3/ANPK)";
    }
    return nullptr;
}

// _ZN10CStreaming11RequestIplsERK7CVectori -> CStreaming::RequestIpls
static void Demangle(const char* s, char* out, size_t max) {
    size_t at = 0;
    const char* p = s;
    if (p[0] != '_' || p[1] != 'Z') { snprintf(out, max, "%s", s); return; }
    p += 2;
    const bool nested = *p == 'N';
    if (nested) p++;
    if (*p == 'K') p++;
    out[0] = 0;
    char last[64] = "";
    for (;;) {
        if (*p >= '0' && *p <= '9') {
            size_t n = 0;
            while (*p >= '0' && *p <= '9') n = n * 10 + (size_t)(*p++ - '0');
            if (n > strlen(p) || n >= sizeof last || at + n + 4 > max) break;
            if (at) { out[at++] = ':'; out[at++] = ':'; }
            memcpy(out + at, p, n); memcpy(last, p, n);
            at += n; out[at] = 0; last[n] = 0; p += n;
        } else if (nested && at && (*p == 'C' || *p == 'D') && at + strlen(last) + 4 < max) {
            at += (size_t)snprintf(out + at, max - at, "::%s%s", *p == 'D' ? "~" : "", last);
            break;
        } else break;
        if (!nested) break;
    }
    if (!at) snprintf(out, max, "%s", s);
}
static const char* GameFunction(uint32_t off) { // dari tabel simbol libGTASA.so
    static char out[160];
    const uint8_t* b = (const uint8_t*)GameBase();
    const uint32_t count = *(const uint32_t*)(b + 0x194);
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t* s = b + 0x25890 + i * 24u;
        if ((s[4] & 15) != 2) continue;
        uint64_t v, n; uint32_t name;
        memcpy(&name, s, 4); memcpy(&v, s + 8, 8); memcpy(&n, s + 16, 8);
        if (off < v || off >= v + n) continue;
        Demangle((const char*)b + 0xA5FD8 + name, out, sizeof out);
        return out;
    }
    return "";
}

// ---- Keadaan saat crash ----
static const int kFrames = 24;
struct Where { uintptr_t at, start, off; char file[64]; };
static Where s_where[kFrames];
static int s_frames;
struct Context { uintptr_t reg[31], sp, pc; };
static Context s_ctx;

static void ReadContext(void* uc) {
#ifdef __aarch64__
    const mcontext_t& m = ((ucontext_t*)uc)->uc_mcontext;
    for (int i = 0; i < 31; i++) s_ctx.reg[i] = (uintptr_t)m.regs[i];
    s_ctx.sp = (uintptr_t)m.sp; s_ctx.pc = (uintptr_t)m.pc;
#elif defined(__x86_64__)
    const greg_t* g = ((ucontext_t*)uc)->uc_mcontext.gregs;
    for (int i = 0; i < 16; i++) s_ctx.reg[i] = (uintptr_t)g[i];
    s_ctx.reg[29] = (uintptr_t)g[REG_RBP]; s_ctx.sp = (uintptr_t)g[REG_RSP]; s_ctx.pc = (uintptr_t)g[REG_RIP];
#endif
}
static uintptr_t Strip(uintptr_t p) { // buang tanda tangan pointer (PAC)
#ifdef __aarch64__
    register uintptr_t x30 asm("x30") = p;
    asm volatile("hint #7" : "+r"(x30));
    return x30;
#else
    return p;
#endif
}
static void Walk() {
    s_frames = 0;
    auto add = [](uintptr_t p) { if (p && s_frames < kFrames) { Where w = {}; w.at = p; s_where[s_frames++] = w; } };
    add(s_ctx.pc);
#ifdef __aarch64__
    uintptr_t lr = Strip(s_ctx.reg[30]);
#endif
    uintptr_t fp = s_ctx.reg[29], pair[2];
#ifdef __aarch64__
    if (!Get(&pair, fp) || Strip(pair[1]) != lr) add(lr);
#endif
    while (s_frames < kFrames && fp && !(fp & 7) && Get(&pair, fp)) {
        add(Strip(pair[1]));
        if (pair[0] <= fp) break;
        fp = pair[0];
    }
}
static void FindModules() { // /proc/self/maps, dibaca sedikit demi sedikit
    int fd = open("/proc/self/maps", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return;
    static char buf[4096], line[512], last[256];
    static uintptr_t start;
    size_t len = 0;
    last[0] = 0;
    for (ssize_t n; (n = read(fd, buf, sizeof buf)) > 0;)
        for (ssize_t i = 0; i < n; i++) {
            if (buf[i] != '\n') { if (len < sizeof line - 1) line[len++] = buf[i]; continue; }
            line[len] = 0; len = 0;
            char* p = line;
            uintptr_t lo = strtoull(p, &p, 16), hi = *p == '-' ? strtoull(p + 1, &p, 16) : 0;
            const char* path = strchr(p, '/');
            if (!path) path = strchr(p, '[');
            if (!path) { continue; }
            if (strncmp(path, last, sizeof last - 1)) { snprintf(last, sizeof last, "%s", path); start = lo; }
            for (int k = 0; k < s_frames; k++)
                if (s_where[k].at >= lo && s_where[k].at < hi) {
                    const char* name = path;
                    for (const char* q = path; *q; q++) if (*q == '/') name = q + 1;
                    s_where[k].start = start;
                    s_where[k].off = s_where[k].at - start;
                    snprintf(s_where[k].file, sizeof s_where[k].file, "%s", name);
                }
        }
    close(fd);
}

// Mencari benda/model/texture yang alamatnya ada di register atau stack
struct PoolView { uintptr_t objects, flags; int size, first; };
struct Hit { int model; const char* what; int reg; int entity; };
static const int kHits = 12, kWords = 1024;
static Hit s_hits[kHits];
static int s_hitCount;
static uintptr_t s_words[31 + kWords];
static int s_wordCount;
static char s_texHit[4][96]; static int s_texHits, s_texReg[4];

static void AddHit(int model, const char* what, int word, int entity) {
    const int reg = word < 31 ? word : -1;
    for (int i = 0; i < s_hitCount; i++) if (s_hits[i].model == model) { if (s_hits[i].reg < 0 && reg >= 0) s_hits[i].reg = reg; return; }
    if (s_hitCount < kHits) s_hits[s_hitCount++] = {model, what, reg, entity};
}
static void CollectWords() {
    s_wordCount = 31;
    memcpy(s_words, s_ctx.reg, sizeof s_ctx.reg);
    for (int at = 0; at < kWords; at += 128) {
        if (!CrashRead(s_words + 31 + at, (void*)((s_ctx.sp & ~(uintptr_t)7) + (uintptr_t)at * 8), 1024)) break;
        s_wordCount += 128;
    }
}
static void FindEntities(bool prepare) {
    static const struct { const char* sym; int stride; const char* what; } kPools[] = {
        {"_ZN6CPools11ms_pPedPoolE",      2504, "ped"},      {"_ZN6CPools15ms_pVehiclePoolE", 3176, "kendaraan"},
        {"_ZN6CPools14ms_pObjectPoolE",    544, "objek"},    {"_ZN6CPools13ms_pDummyPoolE",     96, "benda jalanan"},
        {"_ZN6CPools16ms_pBuildingPoolE",   96, "bangunan"},
    };
    static uintptr_t vars[5];
    if (prepare) { for (int i = 0; i < 5; i++) vars[i] = (uintptr_t)GameSym(kPools[i].sym); return; }
    for (int i = 0; i < 5; i++) {
        uintptr_t pool; PoolView v;
        if (!vars[i] || !Get(&pool, vars[i]) || !Get(&v, pool) || v.size <= 0 || v.size > 100000) continue;
        const uintptr_t bytes = (uintptr_t)v.size * (uintptr_t)kPools[i].stride;
        for (int w = 0; w < s_wordCount; w++) {
            if (s_words[w] - v.objects >= bytes) continue;
            const uintptr_t k = (s_words[w] - v.objects) / (uintptr_t)kPools[i].stride;
            uint8_t flag; int16_t model;
            if (!Get(&flag, v.flags + k) || (flag & 0x80) || !Get(&model, v.objects + k * (uintptr_t)kPools[i].stride + 0x32)) continue;
            if (model >= 0) AddHit(model, kPools[i].what, w, (int)k);
        }
    }
}
static void FindModels() {
    int count;
    const uintptr_t table = (uintptr_t)ModelPtrs(&count);
    static uintptr_t part[512];
    for (int at = 0; at < count; at += 512) {
        const int n = count - at < 512 ? count - at : 512;
        if (!CrashRead(part, (void*)(table + (uintptr_t)at * 8), (size_t)n * 8)) return;
        for (int i = 0; i < n; i++) {
            if (!part[i]) continue;
            for (int w = 0; w < s_wordCount; w++) if (s_words[w] == part[i]) AddHit(at + i, "data model", w, -1);
            uintptr_t rw; // model RenderWare miliknya: cukup dicocokkan dengan register
            if (s_hitCount < kHits && Get(&rw, part[i] + 0x40) && rw)
                for (int w = 0; w < 31; w++) if (s_words[w] == rw) AddHit(at + i, "bentuk 3D", w, -1);
        }
    }
}
static const char* TextureName(uintptr_t db, uint32_t index) {
    static char out[96];
    uint32_t count; uintptr_t list, name;
    if (!Get(&count, db + 0x24) || index >= count || !Get(&list, db + 0x28) || !Get(&name, list + index * 31u) ||
        !GetText(out, sizeof out, name)) return nullptr;
    return out;
}
static void FindTextures() {
    struct { uint32_t cap, count; uintptr_t list; } loaded;
    uintptr_t at;
    if (!Get(&at, GameBase() + 0x850EE8) || !Get(&loaded, at) || loaded.count > 64) return;
    for (uint32_t d = 0; d < loaded.count; d++) {
        uintptr_t db, list; uint32_t count;
        if (!Get(&db, loaded.list + d * 8u) || !Get(&count, db + 0x24) || !Get(&list, db + 0x28) || count > 200000) continue;
        for (int w = 0; w < s_wordCount && s_texHits < 4; w++) {
            const uintptr_t k = s_words[w] - list;
            if (k >= (uintptr_t)count * 31 || k % 31) continue;
            const char* n = TextureName(db, (uint32_t)(k / 31));
            bool seen = !n;
            for (int i = 0; i < s_texHits && !seen; i++) seen = !strcmp(s_texHit[i], n);
            if (seen) continue;
            s_texReg[s_texHits] = w < 31 ? w : -1;
            snprintf(s_texHit[s_texHits++], sizeof s_texHit[0], "%s", n);
        }
    }
}

// ---- Isi laporan ----
static bool Has(const char* s, const char* part) {
    const size_t n = strlen(part);
    for (; *s; s++) if (!strncmp(s, part, n)) return true;
    return false;
}
static const char* Activity(const char* f) { // dari nama fungsi
    static const struct { const char* part; const char* text; } k[] = {
        {"ColStore", "memuat data tabrakan"}, {"LoadCollision", "memuat data tabrakan"}, {"Collision", "menghitung tabrakan"}, {"ColModel", "menghitung tabrakan"},
        {"AnimBlend", "memutar animasi"}, {"AnimManager", "memuat animasi"}, {"TextureDatabase", "memuat texture"}, {"TxdStore", "memuat texture"},
        {"RwTexture", "mengolah texture"}, {"StreamRead", "membaca isi berkas model"}, {"IplStore", "memuat peta (IPL)"}, {"FileLoader", "membaca berkas"},
        {"CStreaming", "memuat aset"}, {"Shadow", "menggambar bayangan"}, {"Render", "menggambar"}, {"Audio", "memutar suara"}, {"RunningScript", "menjalankan script"},
    };
    for (auto& i : k) if (Has(f, i.part)) return i.text;
    return nullptr;
}
static const char* SignalName(int s) {
    return s == SIGSEGV ? "SIGSEGV (akses memori salah)" : s == SIGBUS ? "SIGBUS (alamat tidak sejajar/berkas terpotong)" :
           s == SIGABRT ? "SIGABRT (game menghentikan diri)" : s == SIGILL ? "SIGILL (instruksi rusak)" :
           s == SIGFPE ? "SIGFPE (hitungan salah)" : s == SIGTRAP ? "SIGTRAP" : "?";
}
static void Detail(const Loaded& a) {
    if (a.size) Out("    ukuran %u byte, awal berkas %08X %08X %08X%s", a.size, a.head[0], a.head[1], a.head[2], a.large ? " (berkas besar, bagian kedua)" : "");
    if (const char* s = Suspicious(a)) Out("    !! %s", s);
}
static void ModelDetail(int id) { // TXD yang dipakai model itu
    int count; uintptr_t info = 0, var = (uintptr_t)GameBase() + 0x8514E8, pool; int16_t txd; PoolView v;
    const uintptr_t table = (uintptr_t)ModelPtrs(&count);
    if (id < 0 || id >= count || !Get(&info, table + (uintptr_t)id * 8) || !info) { Out("    !! model ID %d tidak terdaftar di IDE", id); return; }
    if (!Get(&txd, info + 0x24)) return;
    char name[24];
    if (txd < 0) { Out("    tidak punya TXD"); return; }
    if (Get(&var, var) && Get(&pool, var) && Get(&v, pool) && txd < v.size && GetText(name, 20, v.objects + (uintptr_t)txd * 64 + 0x10))
        Out("    memakai TXD: %s", name);
}

static void Report(int sig, uintptr_t fault, int tid) {
    static char fn[160];
    timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    const long sec = (long)(((t.tv_sec + s_zone) % 86400 + 86400) % 86400);
    Out("=== Crash aset - LimitAdjustment v%s - jam %02ld:%02ld:%02ld ===", LA_VERSION, sec / 3600, sec / 60 % 60, sec % 60);

    Walk(); FindModules(); CollectWords();
    const char* activity = nullptr;
    const uintptr_t base = GameBase();
    for (int i = 0; i < s_frames && !activity; i++)
        if (s_where[i].start == base) activity = Activity(GameFunction((uint32_t)(s_where[i].off - (i ? 1 : 0))));
    FindEntities(false); FindModels(); FindTextures();

    const bool loading = s_nowTid == tid, texturing = s_texTid == tid;
    Out("\n[1] KESIMPULAN");
    if (activity) Out("  Game sedang: %s", activity);
    int model = -1;
    for (int i = 0; i < s_hitCount && model < 0; i++) if (s_hits[i].reg >= 0) model = i;
    if (loading) {
        Out("  PALING DICURIGAI: %s", AssetName(s_now.id));
        Out("    crash terjadi di tengah pengolahan berkas ini");
        Detail(s_now);
        int total; ModelPtrs(&total);
        if (s_now.id < total) ModelDetail(s_now.id);
    }
    if (texturing) {
        const char* n = TextureName((uintptr_t)s_texDb, s_texIndex);
        Out("  %s: texture \"%s\"", loading ? "Juga sedang dimuat" : "PALING DICURIGAI", n ? n : "?");
    }
    if (!loading && !texturing && model >= 0) {
        Out("  KEMUNGKINAN: %s", AssetName(s_hits[model].model));
        Out("    %s ini sedang dipegang kode yang crash (register x%d)", s_hits[model].what, s_hits[model].reg);
        ModelDetail(s_hits[model].model);
        for (uint32_t i = 0; i < kRing; i++) if (s_ring[i].size && s_ring[i].id == s_hits[model].model) { Detail(s_ring[i]); break; }
    }
    if (!loading && !texturing && model < 0)
        Out(s_hitCount || s_texHits ? "  Tidak ada aset yang jelas terkait. Lihat daftar [3] dan [4] sebagai petunjuk lemah."
                                    : "  Tidak ada aset yang terkait. Kemungkinan penyebabnya bukan texture atau model.");

    Out("\n[2] CRASH");
    if (sig == SIGABRT) Out("  %s", SignalName(sig)); // alamatnya tidak berarti apa-apa
    else Out("  %s, alamat 0x%llx%s", SignalName(sig), (unsigned long long)fault, sig == SIGSEGV && fault < 0x10000 ? " (data yang dicari tidak ada/null)" : "");
    char comm[32] = "";
    char p[64];
    snprintf(p, sizeof p, "/proc/self/task/%d/comm", tid);
    int c = open(p, O_RDONLY | O_CLOEXEC);
    if (c >= 0) { ssize_t n = read(c, comm, sizeof comm - 1); if (n > 0) comm[n - (comm[n - 1] == '\n')] = 0; close(c); }
    Out("  thread %d %s", tid, comm);
    for (int i = 0; i < s_frames; i++) {
        const Where& w = s_where[i];
        fn[0] = 0;
        if (w.start == base) snprintf(fn, sizeof fn, "%s", GameFunction((uint32_t)(w.off - (i ? 1 : 0))));
        if (w.file[0]) Out("  #%02d %s+0x%llx  %s", i, w.file, (unsigned long long)w.off, fn);
        else           Out("  #%02d 0x%llx", i, (unsigned long long)w.at);
    }

    Out("\n[3] BENDA DAN TEXTURE DI SEKITAR CRASH (register = kuat, stack = bisa sisa lama)");
    for (int i = 0; i < s_hitCount; i++) {
        if (s_hits[i].reg >= 0) Out("  register x%-2d  %s: %s", s_hits[i].reg, s_hits[i].what, AssetName(s_hits[i].model));
        else                    Out("  stack         %s: %s", s_hits[i].what, AssetName(s_hits[i].model));
    }
    for (int i = 0; i < s_texHits; i++) Out("  %s  texture: %s", s_texReg[i] >= 0 ? "register    " : "stack       ", s_texHit[i]);
    if (!s_hitCount && !s_texHits) Out("  (tidak ada)");

    Out("\n[4] BERKAS TERAKHIR DARI IMG (paling baru di atas)");
    const uint32_t end = s_ringAt;
    for (uint32_t i = 0; i < kRing && i < end; i++) {
        const Loaded& a = s_ring[(end - 1 - i) % kRing];
        const char* bad = Suspicious(a);
        Out("  %s%s%s%s", AssetName(a.id), a.ok ? "" : " - diminta ulang", bad ? " !! " : "", bad ? bad : "");
    }
    if (!end) Out("  (belum ada)");

    Out("\n[5] KEADAAN");
    int used = 0, room = 0;
    uintptr_t at;
    if (Get(&at, base + 0x851D80) && Get(&used, at) && Get(&at, base + 0x850408) && Get(&room, at))
        Out("  memory model %d / %d MB%s", used >> 20, room >> 20, used >= room ? "  <== PENUH" : "");
    if (!LimitsFull([](const char* n, int u, int l) { Out("  limit PENUH: %s %d/%d", n, u, l); })) Out("  tidak ada limit yang penuh");
    Out("\nSelesai.");
}

// ---- Handler ----
static const int kSignals[] = {SIGSEGV, SIGBUS, SIGABRT, SIGILL, SIGFPE, SIGTRAP};
static const int kSigs = sizeof kSignals / sizeof *kSignals;
static struct sigaction s_chain[kSigs], s_first[kSigs];
static volatile int s_owner, s_entries, s_done;
static void Handler(int sig, siginfo_t* si, void* uc);

static void Default(int sig) {
    struct sigaction d;
    memset(&d, 0, sizeof d);
    d.sa_handler = SIG_DFL;
    sigaction(sig, &d, nullptr);
}
static void Pass(const struct sigaction& a, int sig, siginfo_t* si, void* uc) {
    if (a.sa_flags & SA_SIGINFO) { if (a.sa_sigaction && a.sa_sigaction != Handler) a.sa_sigaction(sig, si, uc); else Default(sig); }
    else if (a.sa_handler == SIG_DFL || a.sa_handler == SIG_IGN) Default(sig); // sinyalnya terulang lalu ditangani Android
    else a.sa_handler(sig);
}
static void Handler(int sig, siginfo_t* si, void* uc) {
    int k = 0;
    while (k < kSigs - 1 && kSignals[k] != sig) k++;
    const int tid = Tid();
    int none = 0;
    if (!__atomic_compare_exchange_n(&s_owner, &none, tid, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST) && s_owner != tid) {
        for (int i = 0; i < 300 && !s_done; i++) usleep(10000); // thread lain juga crash: tunggu laporannya selesai
        Pass(s_first[k], sig, si, uc);
        return;
    }
    const int n = s_entries++;
    if (n == 0) {
        rename(s_path, s_prev);
        s_fd = open(s_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0664);
        if (s_fd >= 0) {
            ReadContext(uc);
            Report(sig, (uintptr_t)si->si_addr, tid);
            close(s_fd);
            s_fd = open(s_mainLog, O_WRONLY | O_APPEND | O_CLOEXEC);
            if (s_fd >= 0) { Out("!! CRASH. Rinciannya di assetscrash.log"); close(s_fd); }
        }
        s_done = 1;
        Pass(s_chain[k], sig, si, uc);
    } else if (n == 1 && memcmp(&s_first[k].sa_sigaction, &s_chain[k].sa_sigaction, sizeof(void*))) { // dipanggil balik oleh handler lain, atau crash terulang
        s_done = 1;
        Pass(s_first[k], sig, si, uc);
    }
    else Default(sig);
}

static bool s_on;
static int s_installs;
static void Install(bool first) {
    for (int i = 0; i < kSigs; i++) {
        struct sigaction now, a;
        if (sigaction(kSignals[i], nullptr, &now)) continue;
        if ((now.sa_flags & SA_SIGINFO) && now.sa_sigaction == Handler) continue;
        s_chain[i] = now;
        if (first) s_first[i] = now;
        memset(&a, 0, sizeof a);
        a.sa_sigaction = Handler;
        a.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
        sigaction(kSignals[i], &a, nullptr);
    }
}
void CrashSecond() { // AML dan mod lain memasang handler belakangan: tetap di urutan pertama, lalu teruskan ke mereka
    static int seconds;
    if (!s_on || ++seconds > 60 || s_owner) return;
    struct sigaction now;
    if (sigaction(SIGSEGV, nullptr, &now) || ((now.sa_flags & SA_SIGINFO) && now.sa_sigaction == Handler) || s_installs >= 5) return;
    s_installs++;
    Install(false);
}

static bool Detour(uintptr_t base, const char* name, uint32_t at, const uint32_t (&old)[4], void* to, uintptr_t* next) {
    *next = base + at + 16;
    const Word w[] = {{at, old[0], 0x58000051}, {at + 4, old[1], 0xD61F0220}, // ldr x17, #8; br x17
                      {at + 8, old[2], (uint32_t)(uintptr_t)to}, {at + 12, old[3], (uint32_t)((uint64_t)(uintptr_t)to >> 32)}};
    return PatchWords(base, name, w, 4);
}

bool CrashApply(uintptr_t base, const char* dir) {
    if (!g_cfg.assetCrashLog) return false;
    snprintf(s_path, sizeof s_path, "%s/assetscrash.log", dir);
    snprintf(s_prev, sizeof s_prev, "%s/assetscrash.prev.log", dir);
    snprintf(s_mainLog, sizeof s_mainLog, "%s/LimitAdjustment.log", dir);
    s_names = (char*)calloc((size_t)kIds, kNameLen);
    s_infoPtr = (uint8_t**)(base + 0x84DBD0);
    if (!s_names || pipe(s_probe)) { Log("LEWATI asset_crashlog"); return false; }
    fcntl(s_probe[0], F_SETFD, FD_CLOEXEC); fcntl(s_probe[1], F_SETFD, FD_CLOEXEC);
    time_t now = time(nullptr);
    struct tm tmv;
    localtime_r(&now, &tmv);
    s_zone = ((tmv.tm_hour * 60L + tmv.tm_min) * 60 + tmv.tm_sec) - (long)(now % 86400);
    FindEntities(true); // menyiapkan alamat pool

    static void* orig;
    if (HookSlot("nama berkas IMG", 0x840C38, 0x391318, (void*)la_setcd, &orig)) la_setcd_orig = (uintptr_t)orig;
    static const uint32_t conv[4] = {0xD10243FF, 0xA9036FFC, 0xA90467FA, 0xA9055FF8}, fin[4] = {0xD10183FF, 0xA90167FA, 0xA9025FF8, 0xA90357F6},
                          tex[4] = {0xD10603FF, 0xA91367FC, 0xA9145FF8, 0xA91557F6};
    Detour(base, "catat berkas", 0x395114, conv, (void*)Convert_Hook, &la_convert_next);
    Detour(base, "catat berkas besar", 0x395948, fin, (void*)Finish_Hook, &la_finish_next);
    Detour(base, "catat texture", 0x28582C, tex, (void*)Texture_Hook, &la_texture_next);
    Install(true);
    s_on = true;
    Log("assetscrash.log siap (hanya dibuat kalau game crash)");
    return true;
}
