// crashkit.h - alat pencatat crash, dipakai bersama libLimitAdjustment.so (gtasacrash.log) dan libAbsolutePath.so
// (assetscrash.log). Isinya harus sama di kedua proyek.
//
// Aturan di dalam handler: tanpa malloc, tanpa FILE*. Memori game dibaca lewat pipe, jadi alamat rusak = gagal biasa.
// Kalau satu laporan tetap gagal di tengah jalan, laporan berikutnya tetap ditulis, lalu handler lain (AML, Android)
// dipanggil seperti biasa.
#pragma once
#include <elf.h>
#include <fcntl.h>
#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

namespace ck {

static int Tid() { return (int)syscall(SYS_gettid); }

// ---- Membaca memori dengan aman ----
static int s_probe[2] = {-1, -1};
static bool Read(void* to, uintptr_t from, size_t n) {
    uint8_t* d = (uint8_t*)to;
    while (n) {
        ssize_t w = write(s_probe[1], (const void*)from, n < 4096 ? n : 4096);
        if (w <= 0) return false;
        for (ssize_t got = 0; got < w;) {
            ssize_t r = read(s_probe[0], d + got, (size_t)(w - got));
            if (r <= 0) return false;
            got += r;
        }
        d += w; from += (uintptr_t)w; n -= (size_t)w;
    }
    return true;
}
template <class T> static bool Get(T* to, uintptr_t from) { return Read(to, from, sizeof(T)); }
static bool GetText(char* to, int max, uintptr_t from) { // hanya huruf biasa
    to[0] = 0;
    for (int i = 0; i < max - 1; i++) {
        char c;
        if (!from || !Get(&c, from + (uintptr_t)i)) { to[0] = 0; return false; }
        to[i] = c; to[i + 1] = 0;
        if (!c) return i > 0;
        if ((c < 32 && c != '\t') || c > 126) { to[0] = 0; return false; }
    }
    return true;
}

// ---- Menulis laporan ----
static int s_fd = -1;
static long s_zone; // selisih jam setempat dengan UTC
__attribute__((format(printf, 1, 2))) static void Out(const char* f, ...) {
    static char b[768];
    va_list a;
    va_start(a, f);
    int n = vsnprintf(b, sizeof b - 1, f, a);
    va_end(a);
    if (n < 0) return;
    if (n > (int)sizeof b - 2) n = (int)sizeof b - 2;
    b[n++] = '\n';
    if (write(s_fd, b, (size_t)n) < 0) return;
}
static bool Begin(const char* path, const char* prev) {
    rename(path, prev);
    s_fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0664);
    return s_fd >= 0;
}
static void End() { if (s_fd >= 0) close(s_fd); s_fd = -1; }
static void Clock(char* out, size_t n) {
    timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    const long long local = (long long)t.tv_sec + s_zone;
    long days = (long)(local / 86400), sec = (long)(local % 86400);
    days += 719468; // hari -> tanggal
    const long era = days / 146097, doe = days - era * 146097, yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365,
               doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153, d = doy - (153 * mp + 2) / 5 + 1, m = mp < 10 ? mp + 3 : mp - 9;
    snprintf(out, n, "%04ld-%02ld-%02ld %02ld:%02ld:%02ld", yoe + era * 400 + (m <= 2), m, d, sec / 3600, sec / 60 % 60, sec % 60);
}
static bool Has(const char* s, const char* part) {
    const size_t n = strlen(part);
    for (; *s; s++) if (!strncmp(s, part, n)) return true;
    return false;
}

// ---- Keadaan saat crash ----
struct Crash { int sig, code, tid; uintptr_t fault, reg[31], sp, pc; };
static Crash s_c;
static uintptr_t Strip(uintptr_t p) { // buang tanda tangan pointer (PAC)
#ifdef __aarch64__
    register uintptr_t x30 asm("x30") = p;
    asm volatile("hint #7" : "+r"(x30));
    return x30;
#else
    return p;
#endif
}
static void ReadContext(int sig, siginfo_t* si, void* uc) {
    s_c.sig = sig; s_c.code = si->si_code; s_c.tid = Tid(); s_c.fault = (uintptr_t)si->si_addr;
#ifdef __aarch64__
    const mcontext_t& m = ((ucontext_t*)uc)->uc_mcontext;
    for (int i = 0; i < 31; i++) s_c.reg[i] = (uintptr_t)m.regs[i];
    s_c.sp = (uintptr_t)m.sp; s_c.pc = (uintptr_t)m.pc;
#elif defined(__x86_64__)
    const greg_t* g = ((ucontext_t*)uc)->uc_mcontext.gregs;
    for (int i = 0; i < 16; i++) s_c.reg[i] = (uintptr_t)g[i];
    s_c.reg[29] = (uintptr_t)g[REG_RBP]; s_c.sp = (uintptr_t)g[REG_RSP]; s_c.pc = (uintptr_t)g[REG_RIP];
#endif
}
static const char* SignalName(int s) {
    return s == SIGSEGV ? "SIGSEGV (akses memori salah)" : s == SIGBUS ? "SIGBUS (alamat tidak sejajar atau file terpotong)" :
           s == SIGABRT ? "SIGABRT (program menghentikan diri)" : s == SIGILL ? "SIGILL (instruksi rusak)" :
           s == SIGFPE ? "SIGFPE (hitungan salah)" : s == SIGTRAP ? "SIGTRAP (jebakan pemeriksaan)" : "?";
}
static void ThreadName(int tid, char* out, size_t n) {
    char p[64];
    out[0] = 0;
    snprintf(p, sizeof p, "/proc/self/task/%d/comm", tid);
    int c = open(p, O_RDONLY | O_CLOEXEC);
    if (c < 0) return;
    ssize_t r = read(c, out, n - 1);
    if (r > 0) out[r - (out[r - 1] == '\n')] = 0;
    close(c);
}

// ---- Library yang termuat, dari /proc/self/maps ----
struct Module { uintptr_t start, end; char path[200]; char name[64]; bool system; };
static const int kModules = 384;
static Module s_mod[kModules];
static int s_mods;
static const char* BaseName(const char* p) { const char* n = p; for (; *p; p++) if (*p == '/') n = p + 1; return n; }
template <class F> static void EachMap(F f) { // f(lo, hi, hak akses, offset file, path)
    int fd = open("/proc/self/maps", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return;
    static char buf[4096], line[640];
    size_t len = 0;
    for (ssize_t n; (n = read(fd, buf, sizeof buf)) > 0;)
        for (ssize_t i = 0; i < n; i++) {
            if (buf[i] != '\n') { if (len < sizeof line - 1) line[len++] = buf[i]; continue; }
            line[len] = 0; len = 0;
            char* p = line;
            const uintptr_t lo = strtoull(p, &p, 16), hi = *p == '-' ? strtoull(p + 1, &p, 16) : 0;
            while (*p == ' ') p++;
            const char* prot = p;
            while (*p && *p != ' ') p++;
            const uintptr_t off = strtoull(p, &p, 16);
            const char* path = strchr(p, '/');
            if (!path) path = strchr(p, '[');
            f(lo, hi, prot, off, path ? path : "");
        }
    close(fd);
}
static bool ElfInfo(uintptr_t base, uintptr_t* symtab, uintptr_t* strtab, uint32_t* count, uintptr_t* soname, uintptr_t* hi) {
    Elf64_Ehdr h;
    *symtab = *strtab = *soname = *hi = 0; *count = 0;
    if (!Get(&h, base) || memcmp(h.e_ident, ELFMAG, 4) || h.e_phentsize != sizeof(Elf64_Phdr)) return false;
    uintptr_t dyn = 0, first = ~(uintptr_t)0, hash = 0, gnu = 0;
    for (int i = 0; i < h.e_phnum && i < 32; i++) {
        Elf64_Phdr p;
        if (!Get(&p, base + h.e_phoff + (uintptr_t)i * sizeof p)) return false;
        if (p.p_type == PT_LOAD) { if (p.p_vaddr < first) first = p.p_vaddr & ~(uintptr_t)4095; if (p.p_vaddr + p.p_memsz > *hi) *hi = p.p_vaddr + p.p_memsz; }
        if (p.p_type == PT_DYNAMIC) dyn = p.p_vaddr;
    }
    if (!dyn || first == ~(uintptr_t)0) return false;
    const uintptr_t bias = base - first;
    auto fix = [&](uintptr_t v) { return v >= base ? v : bias + v; }; // sebagian linker sudah menggeser isinya
    for (int i = 0; i < 128; i++) {
        Elf64_Dyn d;
        if (!Get(&d, bias + dyn + (uintptr_t)i * sizeof d) || d.d_tag == DT_NULL) break;
        if (d.d_tag == DT_SYMTAB) *symtab = fix(d.d_un.d_ptr);
        if (d.d_tag == DT_STRTAB) *strtab = fix(d.d_un.d_ptr);
        if (d.d_tag == DT_HASH) hash = fix(d.d_un.d_ptr);
        if (d.d_tag == DT_GNU_HASH) gnu = fix(d.d_un.d_ptr);
        if (d.d_tag == DT_SONAME) *soname = d.d_un.d_val;
    }
    if (*soname) *soname += *strtab;
    *hi = bias + *hi;
    uint32_t v[4];
    if (hash && Read(v, hash, 8)) *count = v[1];
    else if (gnu && Read(v, gnu, 16)) { // jumlah simbol = rantai terakhir
        uint32_t last = 0;
        const uintptr_t buckets = gnu + 16 + (uintptr_t)v[2] * 8, chains = buckets + (uintptr_t)v[0] * 4;
        static uint32_t part[256];
        for (uint32_t at = 0; at < v[0]; at += 256) {
            const uint32_t n = v[0] - at < 256 ? v[0] - at : 256;
            if (!Read(part, buckets + at * 4u, n * 4)) break;
            for (uint32_t i = 0; i < n; i++) if (part[i] > last) last = part[i];
        }
        for (uint32_t c; last >= v[1] && Get(&c, chains + (last - v[1]) * 4u); last++) if (c & 1) { last++; break; }
        *count = last;
    }
    return *symtab && *strtab;
}
static void FindModules() {
    s_mods = 0;
    static uintptr_t lo0;
    static char prev[200];
    lo0 = 0; prev[0] = 0;
    EachMap([](uintptr_t lo, uintptr_t hi, const char* prot, uintptr_t off, const char* path) {
        if (path[0] != '/') return;
        if (strncmp(path, prev, sizeof prev - 1)) { snprintf(prev, sizeof prev, "%s", path); lo0 = lo; }
        const char* n = BaseName(path);
        const bool apk = Has(n, ".apk"); // library yang dimuat langsung dari dalam APK
        if (!Has(n, ".so") && !apk && strncmp(n, "app_process", 11)) return;
        if (apk && off && prot[0] == 'r') { uint32_t m; if (Get(&m, lo) && !memcmp(&m, ELFMAG, 4)) lo0 = lo; }
        if (s_mods && s_mod[s_mods - 1].start == lo0) { if (hi > s_mod[s_mods - 1].end) s_mod[s_mods - 1].end = hi; return; }
        if (s_mods == kModules) return;
        Module& m = s_mod[s_mods++];
        m.start = lo0; m.end = hi;
        snprintf(m.path, sizeof m.path, "%s", path);
        snprintf(m.name, sizeof m.name, "%s", n);
        m.system = !strncmp(path, "/system", 7) || !strncmp(path, "/apex/", 6) || !strncmp(path, "/vendor/", 8) || !strncmp(path, "/product/", 9) ||
                   !strncmp(path, "/odm/", 5) || !strncmp(path, "/usr/", 5) || !strncmp(path, "/lib", 4);
    });
    for (int i = 0; i < s_mods; i++) {
        Module& m = s_mod[i];
        if (m.system && !Has(m.name, ".apk")) continue;
        uintptr_t a, b, name, hi; uint32_t c;
        char t[64];
        if (!ElfInfo(m.start, &a, &b, &c, &name, &hi)) continue;
        if (hi > m.end && (i + 1 == s_mods || hi <= s_mod[i + 1].start)) m.end = hi; // .bss
        if (Has(m.name, ".apk") && name && GetText(t, sizeof t, name)) snprintf(m.name, sizeof m.name, "%s", t);
    }
}
static const Module* ModuleAt(uintptr_t p) {
    for (int i = 0; i < s_mods; i++) if (p >= s_mod[i].start && p < s_mod[i].end) return &s_mod[i];
    return nullptr;
}

// _ZN10CStreaming11RequestIplsERK7CVectori -> CStreaming::RequestIpls
static void Demangle(const char* s, char* out, size_t max) {
    size_t at = 0;
    const char* p = s;
    if (p[0] != '_' || p[1] != 'Z') { snprintf(out, max, "%s", s); return; }
    p += 2;
    if (*p == 'L') p++;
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
// Nama fungsi di alamat p. start = awal fungsinya (0 = tidak diketahui)
static bool Symbol(const Module* m, uintptr_t p, char* out, size_t max, uintptr_t* start) {
    out[0] = 0;
    if (start) *start = 0;
    uintptr_t sym, str, name, hi; uint32_t count;
    if (!m || !ElfInfo(m->start, &sym, &str, &count, &name, &hi)) return false;
    static Elf64_Sym part[128];
    for (uint32_t at = 0; at < count; at += 128) {
        const uint32_t n = count - at < 128 ? count - at : 128;
        if (!Read(part, sym + at * sizeof(Elf64_Sym), n * sizeof(Elf64_Sym))) return false;
        for (uint32_t i = 0; i < n; i++) {
            const Elf64_Sym& s = part[i];
            if ((s.st_info & 15) != STT_FUNC || !s.st_value || p < m->start + s.st_value || p >= m->start + s.st_value + s.st_size) continue;
            char raw[200];
            if (!GetText(raw, sizeof raw, str + s.st_name)) return false;
            Demangle(raw, out, max);
            if (start) *start = m->start + s.st_value;
            return true;
        }
    }
    return false;
}

// ---- Jejak pemanggil ----
struct Frame { uintptr_t at, start; const Module* mod; char fn[160]; };
static const int kFrames = 32;
static Frame s_f[kFrames];
static int s_frames;
static void Walk() {
    s_frames = 0;
    auto add = [](uintptr_t p) { if (p && s_frames < kFrames) { memset(&s_f[s_frames], 0, sizeof(Frame)); s_f[s_frames++].at = p; } };
    add(s_c.pc);
    if (!s_frames) { add(1); s_f[0].at = 0; } // melompat ke alamat 0
    uintptr_t fp = s_c.reg[29], pair[2];
#ifdef __aarch64__
    const uintptr_t lr = Strip(s_c.reg[30]);
    if (!Get(&pair, fp) || Strip(pair[1]) != lr) add(lr);
#endif
    while (s_frames < kFrames && fp && !(fp & 7) && Get(&pair, fp)) {
        add(Strip(pair[1]));
        if (pair[0] <= fp) break;
        fp = pair[0];
    }
    FindModules();
    for (int i = 0; i < s_frames; i++) {
        Frame& f = s_f[i];
        f.mod = ModuleAt(f.at);
        Symbol(f.mod, f.at - (i ? 1 : 0), f.fn, sizeof f.fn, &f.start);
    }
}
static void Frames() {
    for (int i = 0; i < s_frames; i++) {
        const Frame& f = s_f[i];
        if (f.mod) Out("  #%02d %s+0x%llx  %s", i, f.mod->name, (unsigned long long)(f.at - f.mod->start), f.fn);
        else       Out("  #%02d 0x%llx  (di luar semua library)", i, (unsigned long long)f.at);
    }
}

// ---- Handler sinyal ----
typedef void (*Stage)();
static const int kSignals[] = {SIGSEGV, SIGBUS, SIGABRT, SIGILL, SIGFPE, SIGTRAP};
static const int kSigs = sizeof kSignals / sizeof *kSignals, kStages = 4;
static struct sigaction s_chain[kSigs], s_first[kSigs];
static volatile int s_owner, s_done, s_passes, s_busy;
static Stage s_stage[kStages];
static void (*s_before)(int, siginfo_t*, void*); // boleh kosong
static sigjmp_buf s_back;
static bool s_on;
static int s_installs;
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
    if (s_busy && s_owner == tid) siglongjmp(s_back, 1); // laporannya sendiri yang crash: lanjut ke laporan berikutnya
    int none = 0;
    if (!__atomic_compare_exchange_n(&s_owner, &none, tid, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST) && s_owner != tid) {
        for (int i = 0; i < 400 && !s_done; i++) usleep(10000); // thread lain juga crash: tunggu laporannya selesai
        Pass(s_first[k], sig, si, uc);
        return;
    }
    const int n = s_passes++;
    if (n == 0) {
        ReadContext(sig, si, uc);
        if (s_before) s_before(sig, si, uc);
        static volatile int i;
        for (i = 0; i < kStages; i++) {
            if (!s_stage[i]) continue;
            if (sigsetjmp(s_back, 1) == 0) { s_busy = 1; s_stage[i](); }
            else if (s_fd >= 0) Out("\n!! Laporan ini terhenti di sini: pencatatnya sendiri gagal membaca data yang rusak.");
            s_busy = 0;
            End();
        }
        s_done = 1;
        Pass(s_chain[k], sig, si, uc);
    } else if (n == 1 && memcmp(&s_first[k].sa_sigaction, &s_chain[k].sa_sigaction, sizeof(void*))) { // dipanggil balik oleh handler lain
        Pass(s_first[k], sig, si, uc);
    }
    else Default(sig);
}
static void InstallAll(bool first) {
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
static bool Prepare() { // pipa dan jam, dipanggil sekali sebelum Install
    if (s_probe[0] >= 0) return true;
    if (pipe(s_probe)) return false;
    fcntl(s_probe[0], F_SETFD, FD_CLOEXEC); fcntl(s_probe[1], F_SETFD, FD_CLOEXEC);
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    s_zone = t.tm_gmtoff;
    return true;
}
static void Install() { InstallAll(true); s_on = true; }
static void Second() { // AML dan mod lain memasang handler belakangan: tetap di urutan pertama, lalu teruskan ke mereka
    static int seconds;
    if (!s_on || ++seconds > 60 || s_owner) return;
    struct sigaction now;
    if (sigaction(SIGSEGV, nullptr, &now) || ((now.sa_flags & SA_SIGINFO) && now.sa_sigaction == Handler) || s_installs >= 5) return;
    s_installs++;
    InstallAll(false);
}

} // namespace ck
