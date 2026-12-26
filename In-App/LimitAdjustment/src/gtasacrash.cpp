// gtasacrash.log - kenapa game crash: limit yang penuh, mod yang salah, atau kode game sendiri.
// Ditulis ke Android/data/<paket>/cache/ hanya saat crash. Melengkapi aml_crashlog.txt, bukan menggantikannya: handler AML
// tetap dipanggil sesudahnya. Urusan aset (model, texture, OBB, files/) ditulis libAbsolutePath.so di assetscrash.log.
#include "limitadjustment.h"
#include "crashkit.h"
#include <errno.h>
#include <sys/stat.h>

using namespace ck;

static char s_path[400], s_prev[400], s_mainLog[400];
static time_t s_start;
static void (*s_partner)(int, siginfo_t*, void*); // laporan aset milik libAbsolutePath.so
static siginfo_t* s_si; static void* s_uc; static int s_sig;

// Library lain (AbsolutePath) menitipkan laporannya supaya hanya ada satu handler. false = pakai handler sendiri
extern "C" __attribute__((visibility("default"))) bool LimitAdjustment_OnCrash(void (*report)(int, siginfo_t*, void*)) {
    if (!s_on) return false;
    s_partner = report;
    return true;
}
extern "C" __attribute__((visibility("default"))) void** LimitAdjustment_ModelPtrs(int* count) { return ModelPtrs(count); }
extern "C" __attribute__((visibility("default"))) const char* LimitAdjustment_IdKind(int id) { return IdsKind(id); }

// ---- Limit: nama di log -> kunci di LimitAdjustment.ini dan nama fungsi game yang memakainya ----
struct LimitInfo { const char* name; const char* key; const char* words[4]; };
static const LimitInfo kLimits[] = {
    {"Ped", "ped_limit", {"Ped", "Population"}}, {"PedIntelligence", "ped_limit", {"Ped"}}, {"Task", "ped_limit", {"Task"}}, {"Event", "ped_limit", {"Event"}},
    {"Kendaraan", "vehicle_limit", {"Vehicle", "Automobile", "CarCtrl", "CarGenerator"}}, {"Objek", "object_limit", {"Object"}},
    {"Bangunan", "building_limit", {"Building", "FileLoader", "IplStore"}}, {"Dummy", "dummy_limit", {"Dummy", "FileLoader"}},
    {"ColModel", "colmodel_limit", {"ColModel", "ColStore", "Collision"}}, {"Pintu (enex)", "entry_exit_limit", {"EntryExit"}},
    {"Stunt jump", "stunt_jump_limit", {"StuntJump"}}, {"TXD", "txd_files", {"Txd"}}, {"COL file", "col_files", {"ColStore"}},
    {"IPL biner", "ipl_files", {"IplStore"}}, {"PtrNode single", "building_limit", {"PtrNode", "PtrList", "CEntity::Add"}},
    {"PtrNode double", "", {"PtrNode", "PtrList", "CEntity::Add"}}, {"EntryInfoNode", "", {"EntryInfo", "CPhysical::Add"}},
    {"Entity terlihat", "visible_limit", {"CRenderer"}}, {"LOD terlihat", "visible_limit", {"CRenderer"}}, {"Corona", "corona_limit", {"Corona"}},
    {"Bayangan", "shadow_limit", {"Shadow"}}, {"Occluder aktif", "active_occluders", {"Occlu"}}, {"Occluder peta", "occluder_limit", {"Occlu"}},
    {"Cull zone", "cull_zone_limit", {"CullZone"}}, {"Air: vertex", "water_limit", {"Water"}}, {"Air: quad", "water_limit", {"Water"}},
    {"Air: segitiga", "water_limit", {"Water"}}, {"Air: daftar", "water_limit", {"Water"}}, {"Air: luar peta", "water_blocks", {"Water"}},
    {"Kotak timecyc", "timecyc_boxes", {"TimeCycle"}}, {"Zona navigasi", "zone_limit", {"TheZones"}}, {"Info zona", "zone_limit", {"TheZones"}},
    {"Zona peta", "map_zone_limit", {"TheZones"}}, {"Zona audio kotak", "audio_zone_limit", {"AudioZone"}}, {"Cover point", "cover_limit", {"Cover"}},
    {"Car generator", "car_generator_limit", {"CarGenerator"}}, {"Set piece", "set_piece_limit", {"SetPiece"}}, {"Restart RS", "restart_limit", {"Restart"}},
    {"Restart polisi", "restart_limit", {"Restart"}}, {"Blok animasi", "ifp_files", {"AnimManager"}}, {"Animasi", "animations", {"AnimManager"}},
    {"Rekaman kendaraan", "car_recordings", {"VehicleRecording"}}, {"SCM: MAIN", "scm_main_size", {"TheScripts", "RunningScript"}},
    {"SCM: misi terbesar", "scm_mission_size", {"TheScripts", "RunningScript"}}, {"SCM: objek", "used_objects", {"TheScripts"}},
    {"Indeks IPL", "ipl_index_limit", {"IplStore", "FileLoader"}}, {"Arsip IMG", "img_limit", {"CStreaming", "CdStream"}},
    {"Model ID", "model_ids", {"ModelInfo", "FileLoader"}}, {"Model atomic", "extra_models", {"ModelInfo"}}, {"Model rusak", "extra_models", {"ModelInfo"}},
    {"Model waktu", "extra_models", {"ModelInfo"}}, {"Model senjata", "extra_models", {"ModelInfo"}}, {"Model clump", "extra_models", {"ModelInfo"}},
    {"Model kendaraan", "vehicle_models", {"ModelInfo", "Vehicle"}}, {"Model ped", "ped_models", {"ModelInfo", "Ped"}},
    {"Memory model", "model_memory_mb", {"CStreaming"}},
};
static const LimitInfo* InfoOf(const char* name) { for (auto& i : kLimits) if (!strcmp(i.name, name)) return &i; return nullptr; }

struct Row { const char* name; int used, limit, peak; bool now, blamed; };
static Row s_rows[96];
static int s_rowCount;
static void AddRow(const char* name, int used, int limit, int peak) {
    if (limit <= 0 || s_rowCount == 96) return;
    Row& r = s_rows[s_rowCount++];
    r = {name, used, limit, peak > used ? peak : used, used >= limit, false};
    const LimitInfo* i = InfoOf(name);
    if (!i || r.peak < limit) return;
    for (int f = 0; f < s_frames && f < 12; f++) // limit penuh DAN kode yang memakainya ada di jejak crash
        for (const char* w : i->words) if (w && s_f[f].fn[0] && Has(s_f[f].fn, w)) r.blamed = true;
}
static bool RawRead(void* to, const void* from, size_t n) { return Read(to, (uintptr_t)from, n); }

// ---- Mod dan hook ----
static const char* Role(const Module* m) {
    if (!m) return "tidak dikenal";
    if (m->system) return "sistem Android";
    static const struct { const char* name; const char* role; } k[] = {
        {"libGTASA.so", "kode game"}, {"libOpenAL64.so", "mesin suara game"}, {"libSCAnd.so", "Social Club"}, {"libAML.so", "pemuat mod AML"},
        {"libLimitAdjustment.so", "library tanam: limit"}, {"libAbsolutePath.so", "library tanam: file"}, {"libModernUI.so", "library tanam: tampilan"},
    };
    for (auto& i : k) if (!strcmp(m->name, i.name)) return i.role;
    return Has(m->name, ".so") ? "MOD" : "aplikasi";
}
static bool IsGame(const Module* m) { return m && !strcmp(m->name, "libGTASA.so"); }
static bool IsMod(const Module* m) { return m && !m->system && !strcmp(Role(m), "MOD"); }
static bool IsOurs(const Module* m) { return m && !strncmp(Role(m), "library tanam", 13); }

// Awal fungsi yang diganti lompatan -> ke mana lompatannya
static uintptr_t Jump(uintptr_t at) {
    uint32_t w[6];
    if (!Read(w, at, sizeof w)) return 0;
    const int o = w[0] == 0xD503201F ? 1 : 0; // NOP perata alamat
    const uint32_t r = w[o] & 31;
    uint64_t to = 0;
    if ((w[o] & 0xFFFFFFE0) == 0x58000040 && w[o + 1] == (0xD61F0000 | r << 5)) { memcpy(&to, w + o + 2, 8); return Strip((uintptr_t)to); } // ldr xN, #8; br xN
    if ((w[0] & 0x9F000000) == 0x90000000 && (w[1] & 0xFFC00000) == 0x91000000 && (w[2] & 0xFFFFFC1F) == 0xD61F0000) { // adrp; add; br
        int64_t page = (int64_t)(((w[0] >> 5 & 0x7FFFF) << 2) | (w[0] >> 29 & 3));
        if (page & 0x100000) page -= 0x200000;
        return (at & ~(uintptr_t)4095) + (uintptr_t)(page * 4096) + (w[1] >> 10 & 0xFFF);
    }
    if ((w[0] & 0xFC000000) == 0x14000000) { int64_t d = w[0] & 0x3FFFFFF; if (d & 0x2000000) d -= 0x4000000; return at + (uintptr_t)(d * 4); } // b
    return 0;
}
static const Module* Hooker(uintptr_t fn) {
    if (!fn) return nullptr;
    const Module* own = ModuleAt(fn);
    for (int hop = 0; hop < 3; hop++) {
        if (!(fn = Jump(fn))) return nullptr;
        const Module* m = ModuleAt(fn);
        if (m && m != own) return m;
    }
    return nullptr;
}
// Membandingkan kode di memori dengan isi file aslinya. -1 = tidak bisa dibandingkan, 0 = sama, 1 = berubah
static uintptr_t s_ask, s_lo, s_off; static char s_file[256];
static int CodeChanged(uintptr_t at, uint32_t* was, uint32_t* now) {
    s_ask = at; s_file[0] = 0;
    EachMap([](uintptr_t lo, uintptr_t hi, const char*, uintptr_t off, const char* path) {
        if (s_ask >= lo && s_ask < hi && path[0] == '/') { s_lo = lo; s_off = off; snprintf(s_file, sizeof s_file, "%s", path); }
    });
    if (!s_file[0]) return -1;
    int fd = open(s_file, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    const bool ok = pread(fd, was, 4, (off_t)(s_off + (at - s_lo))) == 4 && Get(now, at);
    close(fd);
    return !ok ? -1 : *was != *now;
}

static const char* AbortCause() {
    static const struct { const char* fn; const char* text; } k[] = {
        {"stack_chk_fail", "penyangga di stack meluber: ada kode yang menulis melewati batas (biasanya hook atau patch mod yang salah)"},
        {"scudo", "memori heap rusak: ada yang menulis di luar batas, atau membebaskan memori dua kali. Pelakunya bisa kode lain yang jalan lebih dulu"},
        {"je_", "memori heap rusak atau dibebaskan dua kali"}, {"fortify", "pemeriksaan keamanan libc gagal (ukuran penyangga salah)"},
        {"__assert", "pemeriksaan (assert) gagal"}, {"terminate", "exception C++ tidak ditangani"}, {"JniAbort", "kesalahan pemanggilan Java (JNI)"},
        {"art::", "kesalahan di mesin Java Android (ART)"}, {"__cxa_pure_virtual", "memanggil fungsi milik objek yang sudah dihapus"},
        {"pthread_mutex", "kunci thread dipakai sesudah dihapus"},
    };
    for (int i = 0; i < s_frames; i++) for (auto& e : k) if (Has(s_f[i].fn, e.fn)) return e.text;
    for (int i = 0; i < s_frames; i++) if (s_f[i].mod && !strcmp(s_f[i].mod->name, "libart.so")) return "kesalahan di mesin Java Android (ART/JNI)";
    return nullptr;
}
static const char* CodeName(int sig, int code) {
    if (sig == SIGSEGV) return code == 1 ? "alamatnya tidak ada" : code == 2 ? "alamatnya ada tapi dilarang (hak akses)" : "dikirim manual";
    if (sig == SIGILL) return "bukan instruksi yang sah";
    if (sig == SIGBUS) return code == 1 ? "alamat tidak sejajar" : "isi file yang dipetakan hilang";
    return "";
}
static long FileKb(const char* path, const char* key) { // "VmRSS:   123 kB"
    static char b[4096];
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    ssize_t n = read(fd, b, sizeof b - 1);
    close(fd);
    if (n <= 0) return -1;
    b[n] = 0;
    for (char* p = b; *p; p++)
        if ((p == b || p[-1] == '\n') && !strncmp(p, key, strlen(key))) return strtol(p + strlen(key), nullptr, 10);
    return -1;
}
template <class T> static bool GameVar(T* to, const char* sym) { void* p = GameSym(sym); return p && Get(to, (uintptr_t)p); }
static uintptr_t s_symPlayers, s_symScripts, s_symHour, s_symMinute, s_symArea; // dlsym disiapkan sebelum crash

static void Place(const Frame& f, char* out, size_t n) {
    if (!f.mod) { snprintf(out, n, "alamat 0x%llx", (unsigned long long)f.at); return; }
    snprintf(out, n, "%s+0x%llx%s%s", f.mod->name, (unsigned long long)(f.at - f.mod->start), f.fn[0] ? ", fungsi " : "", f.fn);
}

static void GameReport() {
    if (!ck::Begin(s_path, s_prev)) return;
    char t[40], place[300], place2[300];
    Clock(t, sizeof t);
    const long played = (long)(time(nullptr) - s_start);
    Out("=== Crash game - LimitAdjustment v%s - %s ===", LA_VERSION, t);
    Out("Game berjalan %ld menit %ld detik, %d frame", played / 60, played % 60, (int)PerfFrames());
    Walk();

    // ---- bahan ----
    int first = 0; // frame pertama yang bukan milik sistem = pelaku langsung
    while (first < s_frames && (!s_f[first].mod || s_f[first].mod->system)) first++;
    const Frame* f = first < s_frames ? &s_f[first] : nullptr;
    const Module* suspect = nullptr; const char* how = ""; const char* where = "";
    for (int i = 0; i < s_frames && !suspect; i++) if (IsMod(s_f[i].mod)) { suspect = s_f[i].mod; how = "ada di jejak pemanggil"; where = s_f[i].fn; }
    for (int i = 0; i < s_frames && !suspect; i++)
        if (IsGame(s_f[i].mod)) if (const Module* m = Hooker(s_f[i].start)) if (IsMod(m)) { suspect = m; how = "mengubah fungsi game di jalur crash"; where = s_f[i].fn; }

    s_rowCount = 0;
    LimitsEach(RawRead, AddRow);
    int used = 0, room = 0; uintptr_t at;
    const uintptr_t base = GameBase();
    if (Get(&at, base + 0x851D80) && Get(&used, at) && Get(&at, base + 0x850408) && Get(&room, at)) AddRow("Memory model", used >> 20, room >> 20, 0);
    const Row* limit = nullptr;
    for (int i = 0; i < s_rowCount; i++) if (s_rows[i].blamed && (!limit || (s_rows[i].now && !limit->now))) limit = &s_rows[i];

    const bool abortSig = s_c.sig == SIGABRT, null = !abortSig && s_c.fault < 0x10000;
    const bool badCode = (s_c.sig == SIGSEGV && s_c.code == 2 && s_c.fault == s_c.pc) || s_c.sig == SIGILL;
    uint32_t was = 0, now = 0; uintptr_t probe;
    const bool overflow = s_c.sig == SIGSEGV && !null && s_c.fault + 65536 > s_c.sp && s_c.fault < s_c.sp + 65536 && !Get(&probe, s_c.sp & ~(uintptr_t)7);
    const int changed = s_f[0].mod && !s_f[0].mod->system ? CodeChanged(s_c.pc & ~(uintptr_t)3, &was, &now) : -1;
    const long avail = FileKb("/proc/meminfo", "MemAvailable:");

    // ---- kesimpulan ----
    Out("\n[1] KESIMPULAN");
    if (f) Place(*f, place, sizeof place); else snprintf(place, sizeof place, "tidak diketahui");
    if (badCode) {
        Out("  JENIS: KODE RUSAK ATAU TERKUNCI");
        Out("  Tempat: %s", place);
        if (s_c.sig == SIGILL) Out("  Prosesor menemukan instruksi yang tidak sah. Biasanya kode di situ sedang atau salah ditimpa oleh mod.");
        else Out("  Kodenya ada tapi sedang tidak boleh dijalankan. Biasanya sebuah mod mengubah kode di halaman yang sama saat game berjalan.");
        if (suspect) Out("  Dicurigai: %s (%s%s%s)", suspect->name, how, where[0] ? ": " : "", where);
    } else if (overflow) {
        Out("  JENIS: STACK HABIS");
        Out("  Tempat: %s", place);
        Out("  Ada fungsi yang memanggil dirinya terus-menerus. Lihat fungsi yang berulang di [3].");
        if (suspect) Out("  Dicurigai: %s (%s)", suspect->name, how);
    } else if (f && IsMod(f->mod)) {
        Out("  JENIS: CRASH MOD");
        Out("  Pelaku: %s", place);
        Out("  File  : %s", f->mod->path);
        for (int i = first + 1; i < s_frames; i++) if (IsGame(s_f[i].mod)) { Place(s_f[i], place2, sizeof place2); Out("  Dipanggil dari %s", place2); break; }
        if (abortSig) if (const char* c = AbortCause()) Out("  Sebab : %s", c);
        Out("  Saran : keluarkan mod ini dari folder mods, lalu coba lagi di tempat yang sama.");
        if (limit) Out("  Catatan: limit \"%s\" juga penuh (%d/%d).", limit->name, limit->peak, limit->limit);
    } else if (limit) {
        const LimitInfo* i = InfoOf(limit->name);
        Out("  JENIS: CRASH LIMIT%s", null ? "" : " (kemungkinan besar)");
        Out("  Limit yang penuh: %s, %d dari %d%s", limit->name, limit->used, limit->limit, limit->now ? "" : " (penuh sesaat sebelumnya)");
        Out("  Tempat: %s", place);
        Out("  Kode yang memakai limit itu sedang berjalan saat crash%s.", null ? ", dan yang didapatnya kosong" : "");
        if (i->key[0]) Out("  Saran : naikkan %s di LimitAdjustment.ini", i->key);
    } else {
        const bool ours = f && IsOurs(f->mod);
        Out("  JENIS: %s", ours ? "CRASH DI LIBRARY TANAM" : f && IsGame(f->mod) ? (suspect ? "CRASH DI KODE GAME, MUNGKIN KARENA MOD" : "CRASH DI KODE GAME") :
            f ? "CRASH DI LIBRARY APLIKASI" : "CRASH DI LUAR GAME");
        Out("  Tempat: %s", place);
        if (abortSig) if (const char* c = AbortCause()) Out("  Sebab : %s", c);
        if (suspect) Out("  Dicurigai: %s (%s%s%s)", suspect->name, how, where[0] ? ": " : "", where);
        else if (f && IsGame(f->mod)) Out("  Tidak ada mod di jalur crash dan tidak ada limit terkait yang penuh. %s",
                                          s_partner ? "Periksa assetscrash.log: bisa jadi model, texture, atau file data." : "Bisa jadi model, texture, atau file data.");
    }
    if (!s_f[0].mod && s_frames > 1) Out("  Kode di tempat itu memanggil alamat yang bukan fungsi%s.", s_c.pc < 0x10000 ? " (kosong)" : "");
    else if (null) Out("  Data yang dicari ternyata kosong (null)%s.", s_c.fault ? ", bukan alamat yang rusak" : "");
    if (changed == 1) Out("  Instruksi yang crash sudah diubah dari aslinya: file %08X, di memori %08X.", was, now);
    if (avail >= 0 && avail < 150 * 1024) Out("  Memori HP hampir habis: sisa %ld MB. Ini bisa ikut menjadi penyebab.", avail >> 10);

    // ---- crash ----
    Out("\n[2] CRASH");
    ThreadName(s_c.tid, t, sizeof t);
    if (abortSig) Out("  %s", SignalName(s_c.sig));
    else Out("  %s: %s, alamat 0x%llx", SignalName(s_c.sig), CodeName(s_c.sig, s_c.code), (unsigned long long)s_c.fault);
    Out("  thread %d %s%s", s_c.tid, t, s_c.tid == getpid() ? " (thread tampilan)" : "");
    if (!s_f[0].mod) {
        const Frame* c = s_frames > 1 ? &s_f[1] : nullptr;
        if (c) Place(*c, place, sizeof place);
        Out("  Program melompat ke alamat yang bukan kode%s%s", c ? ", dari " : "", c ? place : "");
    }
#ifdef __aarch64__
    uint32_t op;
    if (!abortSig && Get(&op, s_c.pc)) {
        const uint32_t rn = op >> 5 & 31;
        if ((op & 0x0A000000) == 0x08000000 && (op & 0x3B000000) != 0x18000000 && s_c.sig != SIGILL) {
            const uintptr_t v = rn == 31 ? s_c.sp : s_c.reg[rn];
            char r[8] = "sp";
            if (rn < 31) snprintf(r, sizeof r, "x%u", rn);
            Out("  Instruksi %08X %s memori lewat %s = 0x%llx%s", op, op & 1u << 22 ? "membaca" : "menulis", r, (unsigned long long)v, v < 0x10000 ? "  <== kosong" : "");
        } else Out("  Instruksi %08X", op);
    }
#endif

    Out("\n[3] JEJAK PEMANGGIL (paling atas = tempat crash)");
    Frames();

    // ---- mod ----
    Out("\n[4] MOD DAN HOOK DI JALUR CRASH");
    bool any = false;
    for (int i = 0; i < s_frames; i++) {
        const Module* m = s_f[i].mod;
        if (m && !m->system && !IsGame(m)) { Out("  #%02d berada di %s (%s)", i, m->name, Role(m)); any = true; }
        if (IsGame(m) && s_f[i].start) if (const Module* h = Hooker(s_f[i].start)) { Out("  #%02d %s sudah diganti oleh %s (%s)", i, s_f[i].fn, h->name, Role(h)); any = true; }
    }
    if (!any) Out("  (tidak ada)");

    // ---- limit ----
    Out("\n[5] LIMIT");
    int shown = 0;
    for (int pass = 0; pass < 3; pass++)
        for (int i = 0; i < s_rowCount; i++) {
            const Row& r = s_rows[i];
            const int pc = (int)((int64_t)r.peak * 100 / r.limit), group = r.now ? 0 : r.peak >= r.limit ? 1 : pc >= 90 ? 2 : 3;
            if (group != pass) continue;
            const LimitInfo* k = InfoOf(r.name);
            Out("  %-14s %-20s %6d / %-6d %s%s", pass == 0 ? "PENUH" : pass == 1 ? "pernah penuh" : "hampir penuh", r.name, pass ? r.peak : r.used, r.limit,
                k && k->key[0] ? k->key : "", r.blamed ? "  <== dipakai kode yang crash" : "");
            shown++;
        }
    if (!shown) Out("  Semua masih longgar (di bawah 90%%)");
    else Out("  Penuh belum tentu penyebab crash: beberapa limit hanya membuang sisanya.");

    // ---- keadaan ----
    Out("\n[6] KEADAAN");
    Out("  Memori game %ld MB, sisa memori HP %ld MB, %ld thread", FileKb("/proc/self/status", "VmRSS:") >> 10, avail >> 10, FileKb("/proc/self/status", "Threads:"));
    Out("  Memory model %d / %d MB", used >> 20, room >> 20);
    uint8_t h = 255, m = 255; int area = 0; uintptr_t ped = 0, mtx = 0; float p[3];
    if (s_symHour) Get(&h, s_symHour);
    if (s_symMinute) Get(&m, s_symMinute);
    if (s_symArea) Get(&area, s_symArea);
    if (h < 24 && m < 60) Out("  Jam di game %02d:%02d, interior %d", h, m, area);
    if (s_symPlayers && Get(&ped, s_symPlayers) && ped && Get(&mtx, ped + 0x18) && Read(p, mtx ? mtx + 0x30 : ped + 8, 12)) Out("  Posisi CJ %.1f, %.1f, %.1f", (double)p[0], (double)p[1], (double)p[2]);
    else Out("  CJ belum ada (masih memuat atau di menu)");
    if (s_symScripts && Get(&at, s_symScripts)) // script yang datanya sedang dipegang kode yang crash
        for (int n = 0; at && n < 200; n++) {
            char name[9] = "";
            Read(name, at + 16, 8);
            for (int r = 0; r < 31; r++) if (s_c.reg[r] == at) { Out("  Script yang sedang dijalankan: %s", name); r = 31; n = 200; }
            if (!Get(&at, at)) break;
        }

    Out("\n[7] REGISTER");
    for (int i = 0; i < 31; i++) {
        const Module* r = ModuleAt(s_c.reg[i]);
        char fn[160] = "";
        if (r && !r->system) Symbol(r, s_c.reg[i], fn, sizeof fn, nullptr);
        if (r) Out("  x%-2d 0x%llx  %s+0x%llx %s", i, (unsigned long long)s_c.reg[i], r->name, (unsigned long long)(s_c.reg[i] - r->start), fn);
        else   Out("  x%-2d 0x%llx", i, (unsigned long long)s_c.reg[i]);
    }
    Out("  sp  0x%llx\n  pc  0x%llx", (unsigned long long)s_c.sp, (unsigned long long)s_c.pc);

    Out("\n[8] LIBRARY YANG TERMUAT (selain milik Android)");
    for (int i = 0; i < s_mods; i++) if (!s_mod[i].system && Has(s_mod[i].name, ".so")) Out("  0x%llx  %-26s %s", (unsigned long long)s_mod[i].start, s_mod[i].name, Role(&s_mod[i]));
    Out("\nSelesai.%s", s_partner ? " Rincian model, texture, dan file: assetscrash.log" : "");
    ck::End();
    s_fd = open(s_mainLog, O_WRONLY | O_APPEND | O_CLOEXEC);
    if (s_fd >= 0) { Out("!! CRASH. Rinciannya di cache/gtasacrash.log%s", s_partner ? " dan cache/assetscrash.log" : ""); ck::End(); }
}
static void PartnerReport() { if (s_partner) s_partner(s_sig, s_si, s_uc); }

void CrashSecond() { ck::Second(); }
static void Remember(int sig, siginfo_t* si, void* uc) { s_sig = sig; s_si = si; s_uc = uc; }

bool CrashApply(const char* dir) { // dir = .../Android/data/<paket>/files
    if (!g_cfg.gameCrashLog) return false;
    char cache[400];
    snprintf(cache, sizeof cache, "%s", dir);
    if (char* s = strrchr(cache, '/')) snprintf(s, sizeof cache - (size_t)(s - cache), "/cache");
    mkdir(cache, 0775);
    snprintf(s_path, sizeof s_path, "%.370s/gtasacrash.log", cache);
    snprintf(s_prev, sizeof s_prev, "%.370s/gtasacrash.prev.log", cache);
    snprintf(s_mainLog, sizeof s_mainLog, "%s/LimitAdjustment.log", dir);
    if (!Prepare()) { Log("LEWATI game_crashlog"); return false; }
    s_start = time(nullptr);
    s_symPlayers = (uintptr_t)GameSym("_ZN6CWorld7PlayersE");
    s_symScripts = (uintptr_t)GameSym("_ZN11CTheScripts14pActiveScriptsE");
    s_symHour    = (uintptr_t)GameSym("_ZN6CClock18ms_nGameClockHoursE");
    s_symMinute  = (uintptr_t)GameSym("_ZN6CClock20ms_nGameClockMinutesE");
    s_symArea    = (uintptr_t)GameSym("_ZN5CGame8currAreaE");
    s_before = Remember;
    s_stage[0] = GameReport;
    s_stage[1] = PartnerReport;
    Install();
    Log("cache/gtasacrash.log siap (hanya dibuat kalau game crash)");
    return true;
}
