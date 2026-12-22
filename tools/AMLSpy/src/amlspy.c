// AMLSpy - mencatat semua panggilan patch/hook yang dilakukan mod lain lewat interface AML (IAML).
// Cara kerja: di OnModPreLoad (dipanggil untuk semua mod SEBELUM OnModLoad mana pun), tabel virtual
// objek "AMLInterface" disalin, beberapa entri diganti pembungkus yang menulis log lalu memanggil
// fungsi aslinya. Mod lain tidak diubah; perilakunya tetap sama, hanya dicatat.
// Log: Android/data/<pkg>/cache/AMLSpy.log
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <android/log.h>

#define NSLOTS 166
static FILE* g_log;
static void* g_orig[NSLOTS];
static void* g_table[NSLOTS];

static void LogOpen(void) {
    char pkg[128] = {0}, path[400];
    FILE* f = fopen("/proc/self/cmdline", "r");
    if (f) { fread(pkg, 1, sizeof pkg - 1, f); fclose(f); }
    char* c = strchr(pkg, ':'); if (c) *c = 0;
    snprintf(path, sizeof path, "/storage/emulated/%d/Android/data/%s/cache/AMLSpy.log", (int)(getuid() / 100000), pkg);
    g_log = fopen(path, "w");
}
static void L(const char* fmt, ...) {
    char buf[1024];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    __android_log_print(ANDROID_LOG_INFO, "AMLSpy", "%s", buf);
    if (g_log) { fputs(buf, g_log); fputc('\n', g_log); fflush(g_log); }
}
// alamat -> "libX.so+0xOFF (simbol+0xN)"
static const char* Where(uintptr_t a, char* out, size_t n) {
    Dl_info di;
    if (a && dladdr((void*)a, &di) && di.dli_fname) {
        const char* lib = strrchr(di.dli_fname, '/'); lib = lib ? lib + 1 : di.dli_fname;
        int k = snprintf(out, n, "%s+0x%lx", lib, (unsigned long)(a - (uintptr_t)di.dli_fbase));
        if (di.dli_sname && (size_t)k < n)
            snprintf(out + k, n - k, " (%s+0x%lx)", di.dli_sname, (unsigned long)(a - (uintptr_t)di.dli_saddr));
    } else snprintf(out, n, "0x%lx", (unsigned long)a);
    return out;
}
#define CALLER() Where((uintptr_t)__builtin_return_address(0), cw, sizeof cw)
#define W(v) Where((uintptr_t)(v), w1, sizeof w1)
#define W2(v) Where((uintptr_t)(v), w2, sizeof w2)
#define DECL char cw[256], w1[256], w2[256]; (void)w1; (void)w2

typedef uintptr_t (*GetSymH_t)(void*, void*, const char*);
static uintptr_t s_GetSymH(void* self, void* h, const char* s) {
    DECL; uintptr_t r = ((GetSymH_t)g_orig[5])(self, h, s);
    L("GetSym      \"%s\" -> %s   <- %s", s ? s : "(null)", W(r), CALLER()); return r;
}
typedef uintptr_t (*GetSymA_t)(void*, uintptr_t, const char*);
static uintptr_t s_GetSymA(void* self, uintptr_t a, const char* s) {
    DECL; uintptr_t r = ((GetSymA_t)g_orig[16])(self, a, s);
    L("GetSym(adr) \"%s\" -> %s   <- %s", s ? s : "(null)", W(r), CALLER()); return r;
}
typedef bool (*Hook_t)(void*, void*, void*, void**);
#define HOOKW(idx, name) static bool s_##name(void* self, void* t, void* fn, void** o) { \
    DECL; bool r = ((Hook_t)g_orig[idx])(self, t, fn, o); \
    L("%-11s %s => %s   <- %s", #name, W(t), W2(fn), CALLER()); return r; }
HOOKW(6, Hook) HOOKW(7, HookPLT) HOOKW(46, HookB) HOOKW(47, HookBL) HOOKW(48, HookBLX)

typedef void (*Write_t)(void*, uintptr_t, uintptr_t, size_t);
static void s_Write(void* self, uintptr_t d, uintptr_t s, size_t n) {
    DECL; char hex[200] = {0}; size_t m = n > 64 ? 64 : n;
    for (size_t i = 0; i < m; i++) snprintf(hex + i * 3, 4, "%02x ", ((uint8_t*)s)[i]);
    L("Write       %s len=%zu : %s%s   <- %s", W(d), n, hex, n > 64 ? "..." : "", CALLER());
    ((Write_t)g_orig[9])(self, d, s, n);
}
typedef int (*AddrN_t)(void*, uintptr_t, size_t);
static int s_PlaceNOP(void* self, uintptr_t a, size_t c) { DECL; L("PlaceNOP    %s count=%zu   <- %s", W(a), c, CALLER()); return ((AddrN_t)g_orig[11])(self, a, c); }
static int s_PlaceNOP4(void* self, uintptr_t a, size_t c) { DECL; L("PlaceNOP4   %s count=%zu   <- %s", W(a), c, CALLER()); return ((AddrN_t)g_orig[44])(self, a, c); }
typedef int (*AddrTo_t)(void*, uintptr_t, uintptr_t);
static int s_PlaceJMP(void* self, uintptr_t a, uintptr_t t) { DECL; L("PlaceJMP    %s -> %s   <- %s", W(a), W2(t), CALLER()); return ((AddrTo_t)g_orig[12])(self, a, t); }
static int s_Redirect(void* self, uintptr_t a, uintptr_t t) { DECL; L("Redirect    %s -> %s   <- %s", W(a), W2(t), CALLER()); return ((AddrTo_t)g_orig[18])(self, a, t); }
typedef void (*AddrToV_t)(void*, uintptr_t, uintptr_t);
static void s_PlaceBL(void* self, uintptr_t a, uintptr_t t) { DECL; L("PlaceBL     %s -> %s   <- %s", W(a), W2(t), CALLER()); ((AddrToV_t)g_orig[19])(self, a, t); }
static void s_PlaceBLX(void* self, uintptr_t a, uintptr_t t) { DECL; L("PlaceBLX    %s -> %s   <- %s", W(a), W2(t), CALLER()); ((AddrToV_t)g_orig[20])(self, a, t); }
typedef int (*Addr_t)(void*, uintptr_t);
static int s_PlaceRET(void* self, uintptr_t a) { DECL; L("PlaceRET    %s   <- %s", W(a), CALLER()); return ((Addr_t)g_orig[13])(self, a); }
typedef void (*HookVt_t)(void*, void*, unsigned, void*, void**, bool);
static void s_HookVt(void* self, void* p, unsigned n, void* fn, void** o, bool inst) {
    DECL; L("HookVtable  obj %s slot=%u => %s   <- %s", W(p), n, W2(fn), CALLER()); ((HookVt_t)g_orig[25])(self, p, n, fn, o, inst);
}
typedef void (*HookVt2_t)(void*, void*, unsigned, unsigned, void*, void**, bool);
static void s_HookVt2(void* self, void* p, unsigned n, unsigned c, void* fn, void** o, bool inst) {
    DECL; L("HookVtable  obj %s slot=%u count=%u => %s   <- %s", W(p), n, c, W2(fn), CALLER()); ((HookVt2_t)g_orig[43])(self, p, n, c, fn, o, inst);
}
typedef void (*RedReg_t)(void*, uintptr_t, uintptr_t, bool, int);
static void s_RedirectReg(void* self, uintptr_t a, uintptr_t t, bool sh, int reg) {
    DECL; L("RedirectReg %s -> %s short=%d reg=%d   <- %s", W(a), W2(t), sh, reg, CALLER()); ((RedReg_t)g_orig[65])(self, a, t, sh, reg);
}
typedef void* (*HookInl_t)(void*, void*, void*, bool);
static void* s_HookInline(void* self, void* t, void* fn, bool sh) {
    DECL; void* r = ((HookInl_t)g_orig[69])(self, t, fn, sh);
    L("HookInline  %s => %s short=%d   <- %s", W(t), W2(fn), sh, CALLER()); return r;
}

static void Install(void) {
    void* aml = dlopen("libAML.so", RTLD_NOW);
    void* (*getIf)(const char*) = aml ? (void* (*)(const char*))dlsym(aml, "GetInterface") : NULL;
    void** obj = getIf ? (void**)getIf("AMLInterface") : NULL;
    if (!obj) { L("GAGAL: AMLInterface tidak ditemukan"); return; }
    void** vt = (void**)*obj;
    memcpy(g_orig, vt, sizeof g_orig);
    memcpy(g_table, vt, sizeof g_table);
    g_table[5] = (void*)s_GetSymH;   g_table[6] = (void*)s_Hook;     g_table[7] = (void*)s_HookPLT;
    g_table[9] = (void*)s_Write;     g_table[11] = (void*)s_PlaceNOP; g_table[12] = (void*)s_PlaceJMP;
    g_table[13] = (void*)s_PlaceRET; g_table[16] = (void*)s_GetSymA; g_table[18] = (void*)s_Redirect;
    g_table[19] = (void*)s_PlaceBL;  g_table[20] = (void*)s_PlaceBLX; g_table[25] = (void*)s_HookVt;
    g_table[43] = (void*)s_HookVt2;  g_table[44] = (void*)s_PlaceNOP4; g_table[46] = (void*)s_HookB;
    g_table[47] = (void*)s_HookBL;   g_table[48] = (void*)s_HookBLX; g_table[65] = (void*)s_RedirectReg;
    g_table[69] = (void*)s_HookInline;
    *obj = (void*)g_table;
    Dl_info di; dladdr(vt[0], &di);
    L("AMLSpy aktif: interface %p, vtable asli di %s", (void*)obj, di.dli_fname ? di.dli_fname : "?");
}

// Dipasang secepat mungkin: konstruktor jalan saat AML me-dlopen mod ini, sebelum OnModPreLoad mod mana pun.
static int g_done;
static void Start(void) { if (g_done) return; g_done = 1; LogOpen(); Install(); }
__attribute__((constructor)) static void SpyCtor(void) { Start(); }
__attribute__((visibility("default"))) void OnModPreLoad(void) { Start(); }
__attribute__((visibility("default"))) void OnAllModsLoaded(void) { L("== semua mod selesai dimuat =="); }

struct AmlModInfo { char guid[48], name[48], version[24], author[48]; unsigned short ver[4]; };
static struct AmlModInfo s_info = {"sa.amlspy", "AMLSpy", "1.0", "SAProject", {1, 0, 0, 0}};
__attribute__((visibility("default"))) struct AmlModInfo* __GetModInfo(void) { return &s_info; }
