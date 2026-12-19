// Kategori 5 - FPS limit, frame pacing, VSync.
//
// Pembatas asli: kalau belum lewat 1000/30 ms, tidur 0,1 ms lalu cek lagi. Frame jadi selalu sedikit terlambat dan
// pelan-pelan bergeser dari refresh layar, sehingga sesekali satu gambar tampil terlalu lama. Di sini awal tiap frame
// dijadwalkan pada denyut refresh layar (dari Choreographer), dan thread game tidur sekali saja sampai saat itu.
// Itu saja belum cukup: gambar yang selesai tepat di sekitar denyut akan tampil bergantian terlalu cepat dan terlalu
// lambat. Karena itu tiap gambar juga diberi jadwal tampil (eglPresentationTimeANDROID).
#include "limitadjustment.h"
#include <dlfcn.h>
#include <pthread.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

typedef int64_t ns;
static const ns kSec = 1000000000, kMs = 1000000;
static ns Now() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (ns)t.tv_sec * kSec + t.tv_nsec; }
static ns Abs(ns v) { return v < 0 ? -v : v; }
static ns DivRound(ns a, ns b) { return a >= 0 ? (a + b / 2) / b : -((-a + b / 2) / b); }

// ---- Denyut layar: waktu denyut terakhir + jarak antar denyut ----
static int s_seq; static ns s_anchor, s_period;
static void Publish(ns anchor, ns period) {
    __atomic_fetch_add(&s_seq, 1, __ATOMIC_ACQ_REL);
    __atomic_store_n(&s_anchor, anchor, __ATOMIC_RELAXED);
    __atomic_store_n(&s_period, period, __ATOMIC_RELAXED);
    __atomic_fetch_add(&s_seq, 1, __ATOMIC_RELEASE);
}
static bool ReadBeat(ns now, ns* anchor, ns* period) {
    for (int i = 0; i < 8; i++) {
        int a = __atomic_load_n(&s_seq, __ATOMIC_ACQUIRE);
        *anchor = __atomic_load_n(&s_anchor, __ATOMIC_RELAXED);
        *period = __atomic_load_n(&s_period, __ATOMIC_RELAXED);
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if (!(a & 1) && a == __atomic_load_n(&s_seq, __ATOMIC_RELAXED)) return *period > 0 && now - *anchor < 2 * kSec;
    }
    return false;
}

struct BeatTracker { // mengubah deretan waktu denyut menjadi (anchor, period)
    ns d[24], first, last, anchor, period; int n, bad; bool tracking;
    void Restart() { n = 0; bad = 0; first = last = 0; tracking = false; }
    // true = cukup dipantau sesekali
    bool Feed(ns t) {
        if (!tracking) {
            if (last) {
                ns gap = t - last;
                if (gap < 3 * kMs || gap > 50 * kMs) { Restart(); last = first = t; return false; }
                d[n++] = gap;
            } else first = t;
            last = t;
            if (n < 24) return false;
            ns s[24];
            for (int i = 0; i < 24; i++) { int k = i; for (; k > 0 && s[k - 1] > d[i]; k--) s[k] = s[k - 1]; s[k] = d[i]; }
            ns mid = s[12], beats = DivRound(last - first, mid);
            period = beats > 0 ? (last - first) / beats : mid;
            anchor = t; tracking = true; bad = 0;
            Publish(anchor, period);
            return true;
        }
        ns beats = DivRound(t - anchor, period), err = t - (anchor + beats * period);
        if (beats <= 0 || beats > 400 || Abs(err) > period / 5) {
            if (++bad >= 2) { Restart(); last = first = t; return false; } // refresh layar berubah
            return true;
        }
        bad = 0;
        period += err / beats / 4;
        anchor += beats * period + err / 2;
        Publish(anchor, period);
        return true;
    }
};

typedef void (*FrameCb)(long, void*);
static struct {
    void* (*prepare)(int); int (*poll)(int, int*, int*, void**);
    void* (*get)(); void (*post)(void*, FrameCb, void*); void (*postLater)(void*, FrameCb, void*, long);
    void* ch; BeatTracker beat;
} s_cho;
static void OnBeat(long t, void*) {
    if (s_cho.beat.Feed(t)) s_cho.postLater(s_cho.ch, OnBeat, nullptr, 250);
    else s_cho.post(s_cho.ch, OnBeat, nullptr);
}
static void* BeatThread(void*) {
    void* h = dlopen("libandroid.so", RTLD_NOW);
    if (h) {
        s_cho.prepare   = (void* (*)(int))dlsym(h, "ALooper_prepare");
        s_cho.poll      = (int (*)(int, int*, int*, void**))dlsym(h, "ALooper_pollOnce");
        s_cho.get       = (void* (*)())dlsym(h, "AChoreographer_getInstance");
        s_cho.post      = (void (*)(void*, FrameCb, void*))dlsym(h, "AChoreographer_postFrameCallback");
        s_cho.postLater = (void (*)(void*, FrameCb, void*, long))dlsym(h, "AChoreographer_postFrameCallbackDelayed");
    }
    if (!h || !s_cho.prepare || !s_cho.poll || !s_cho.get || !s_cho.post || !s_cho.postLater) {
        Log("Refresh layar tidak bisa dibaca, frame diatur dengan jam biasa");
        return nullptr;
    }
    s_cho.prepare(0);
    if (!(s_cho.ch = s_cho.get())) return nullptr;
    s_cho.beat.Restart();
    s_cho.post(s_cho.ch, OnBeat, nullptr);
    for (;;) if (s_cho.poll(-1, nullptr, nullptr, nullptr) == -4) usleep(100000); // -4 = ALOOPER_POLL_ERROR
}

// ---- Jadwal mulai frame ----
static ns s_prev; // jadwal frame sebelumnya
static int s_steps; static ns s_stepNs; // satu gambar = sekian refresh; 0 = refresh layar tidak diketahui
static ns NextStart(ns now, int fps) {
    ns anchor, period, frame;
    if (ReadBeat(now, &anchor, &period)) {
        ns k = (kSec * 10 / (period * fps) + 9 - 1) / 10; // pembulatan ke atas, toleransi 10%
        s_steps = k < 1 ? 1 : (int)k; s_stepNs = period;
        frame = s_steps * period;
    } else {
        s_steps = 0; s_stepNs = 0;
        frame = kSec / fps;
    }
    // Sedikit terlambat boleh dikejar frame berikutnya; terlalu terlambat (atau baru mulai) = jadwal dimulai lagi
    if (!s_prev || now - s_prev > frame * 3 / 2 || s_prev > now + frame) return s_prev = now;
    return s_prev += frame;
}
static void SleepUntil(ns t) {
    static bool ready; // hanya dipanggil thread game
    if (!ready) { ready = true; syscall(__NR_prctl, 29, 1, 0, 0, 0); } // PR_SET_TIMERSLACK: bangun tepat waktu
    struct timespec at = {(time_t)(t / kSec), (long)(t % kSec)};
    while (syscall(__NR_clock_nanosleep, CLOCK_MONOTONIC, 1, &at, nullptr) != 0 && Now() < t) usleep(100);
}

static void (*s_gameState)();
static ns s_active; // terakhir kali frame permainan dijalankan
static uintptr_t s_base;
static int* Var(uint32_t slot) { return *(int**)(s_base + slot); }
static void GameState_Hook() {
    if (*Var(0x851E00) != 9 || !*Var(0x84F910)) { s_prev = 0; s_active = 0; s_gameState(); return; } // 9 = sedang main
    int fps = g_cfg.fpsLimit;
    if (!fps) { // sama dengan aturan game: 30, atau 20 kalau mode hemat dinyalakan dan menu sedang tertutup
        const uint8_t *menu = (uint8_t*)Var(0x8519B0), *settings = (uint8_t*)Var(0x851498);
        bool inMenu = *(int*)(menu + 0x24) || *(void**)(menu + 0x30);
        fps = !inMenu && *(int*)(settings + 0x4C0) ? 20 : 30;
    }
    *(int*)((uint8_t*)Var(0x850240) + 0x10) = fps; // RsGlobal.maxFPS
    ns now = Now(), at = NextStart(now, fps);
    if (at > now) SleepUntil(at);
    s_active = Now();
    (*(void (**)())(s_base + 0x847B28))();                              // UpdateInput
    (*(int (**)(int, void*))(s_base + 0x841400))(0x1A, (void*)1);       // RsEventHandler(rsIDLE)
    int* fg = Var(0x84EDD0);
    if (!*fg) *fg = 1;
}

// ---- Jadwal tampil ----
// Setiap gambar diberi denyut tampil yang pasti, dengan jarak aman supaya GPU sempat selesai. Jarak itu menyesuaikan
// diri dari waktu tampil sebenarnya yang dilaporkan Android.
static ns s_show;                        // denyut tempat gambar sebelumnya dijadwalkan tampil
static ns s_extra; static int s_good;    // tambahan jarak aman; berapa gambar berturut-turut tepat waktu
static int s_early;
static ns NextShow(ns now, ns anchor, ns period, int steps) {
    ns margin = period + s_extra, show = s_show + steps * period;
    if (!s_show || now - s_show > kSec / 4 || show - now > kSec / 4) show = 0; // mulai baru
    if (show < now + margin) { show = now + margin; s_early = 0; }
    else if (show - period < now + margin + period / 4) s_early = 0;
    else if (++s_early > 60) { show -= period; s_early = 0; }                  // lama menunggu tanpa perlu: maju satu denyut
    ns beat = DivRound(show - anchor, period);
    if (anchor + beat * period < now + margin - period / 8) beat++;
    return s_show = anchor + beat * period;
}
static ns s_lastErr, s_lastReal; static bool s_hasLast; static int s_strike;
static int s_shown, s_uneven; // untuk log: gambar yang dilaporkan, dan yang jarak tampilnya tidak sama dengan jadwal
// Laporan: kapan sebuah gambar benar-benar tampil. Selisih yang tetap itu wajar (Android menyusun gambar beberapa
// refresh di depan); yang membuat gerakan patah adalah selisih yang berubah-ubah, jadi hanya itu yang dihitung.
static void Shown(ns planned, ns real, ns period, int steps) {
    ns err = real - planned;
    if (s_hasLast) {
        __atomic_fetch_add(&s_shown, 1, __ATOMIC_RELAXED);
        if (Abs(real - s_lastReal - steps * period) > period / 2) __atomic_fetch_add(&s_uneven, 1, __ATOMIC_RELAXED);
        if (err - s_lastErr > period / 2) s_strike += 10; // tiba-tiba lebih lambat dari jadwal
        else if (s_strike > 0) s_strike--;
        ns cap = (steps > 2 ? steps : 2) * period;
        if (s_strike >= 30) {                             // berulang, bukan sekali saja: GPU butuh waktu lebih
            s_strike = 0; s_good = 0;
            if (s_extra < cap) s_extra += period / 4;
        } else if (++s_good > 1800) { s_good = 0; s_extra = s_extra > period / 4 ? s_extra - period / 4 : 0; }
    }
    s_lastErr = err; s_lastReal = real; s_hasLast = true;
}

// ---- Tukar gambar: jadwal tampil, VSync, dan pengukuran jarak antar gambar yang sebenarnya ----
static void (*s_swap)();
static ns s_lastSwap; static int s_count, s_late; static ns s_sum, s_max;
static struct {
    void* (*display)(); void* (*surface)(int); int (*error)(); unsigned (*interval)(void*, int); unsigned (*time)(void*, void*, int64_t);
    unsigned (*attrib)(void*, void*, int, int); unsigned (*nextId)(void*, void*, uint64_t*);
    unsigned (*stamps)(void*, void*, uint64_t, int, const int*, int64_t*);
    struct { uint64_t id; ns show; } ring[8]; unsigned pos; void* stampSurface; bool stampOk;
    void* intervalDone; bool loaded, timeSaid;
} s_egl;
static void BeforeSwap() {
    if (!s_egl.loaded) {
        s_egl.loaded = true;
        if (void* h = dlopen("libEGL.so", RTLD_NOW)) {
            s_egl.display  = (void* (*)())dlsym(h, "eglGetCurrentDisplay");
            s_egl.surface  = (void* (*)(int))dlsym(h, "eglGetCurrentSurface");
            s_egl.interval = (unsigned (*)(void*, int))dlsym(h, "eglSwapInterval");
            s_egl.error    = (int (*)())dlsym(h, "eglGetError");
            s_egl.attrib   = (unsigned (*)(void*, void*, int, int))dlsym(h, "eglSurfaceAttrib");
            if (auto proc = (void* (*)(const char*))dlsym(h, "eglGetProcAddress")) {
                s_egl.time   = (unsigned (*)(void*, void*, int64_t))proc("eglPresentationTimeANDROID");
                s_egl.nextId = (unsigned (*)(void*, void*, uint64_t*))proc("eglGetNextFrameIdANDROID");
                s_egl.stamps = (unsigned (*)(void*, void*, uint64_t, int, const int*, int64_t*))proc("eglGetFrameTimestampsANDROID");
            }
        }
    }
    if (!s_egl.display || !s_egl.surface) return;
    void* s = s_egl.surface(0x3059); // EGL_DRAW
    if (!s) return;
    if (!g_cfg.vsync && s_egl.interval && s != s_egl.intervalDone) { // berubah setiap layar dibuat ulang
        s_egl.intervalDone = s;
        Log("VSync mati: %s", s_egl.interval(s_egl.display(), 0) ? "diterima" : "ditolak perangkat");
    }
    ns now = Now(), anchor, period;
    int steps = s_steps;
    if (!s_gameState || !g_cfg.vsync || !s_egl.time || steps < 1 || now - s_active > kSec / 4 || !ReadBeat(now, &anchor, &period)) {
        s_show = 0; s_hasLast = false;
        for (auto& r : s_egl.ring) r.show = 0;
        return;
    }
    void* d = s_egl.display();
    if (s != s_egl.stampSurface) { // EGL_TIMESTAMPS_ANDROID
        s_egl.stampSurface = s;
        for (auto& r : s_egl.ring) r.show = 0;
        s_egl.stampOk = s_egl.attrib && s_egl.nextId && s_egl.stamps && s_egl.attrib(d, s, 0x3430, 1);
        if (!s_egl.stampOk && s_egl.error) s_egl.error(); // jangan tinggalkan kode galat untuk game
        if (!s_egl.stampOk) s_extra = period / 2; // tanpa laporan waktu tampil: pakai jarak aman tetap
    }
    ns show = NextShow(now, anchor, period, steps);
    if (s_egl.stampOk) {
        auto& r = s_egl.ring[s_egl.pos++ % 8]; // gambar 8 putaran lalu, laporannya pasti sudah ada
        static const int what = 0x343A;        // EGL_DISPLAY_PRESENT_TIME_ANDROID
        int64_t real = 0;
        if (r.show && s_egl.stamps(d, s, r.id, 1, &what, &real) && real > 0) Shown(r.show, real, period, steps);
        else s_hasLast = false;
        r.show = s_egl.nextId(d, s, &r.id) ? show : 0;
    }
    unsigned ok = s_egl.time(d, s, show - period / 2);
    if (!s_egl.timeSaid) { s_egl.timeSaid = true; Log("Jadwal tampil gambar: %s", ok ? (s_egl.stampOk ? "aktif, dengan laporan waktu tampil" : "aktif, tanpa laporan waktu tampil") : "ditolak perangkat"); }
    if (!ok) s_egl.time = nullptr;
}
static void Swap_Hook() {
    BeforeSwap();
    ns t0 = Now();
    s_swap();
    ns t = Now(), d = t - s_lastSwap;
    ProfSwap(t - t0);
    int fps = *(int*)((uint8_t*)Var(0x850240) + 0x10);
    if (s_lastSwap && d < 10 * kSec) {
        __atomic_fetch_add(&s_count, 1, __ATOMIC_RELAXED);
        __atomic_fetch_add(&s_sum, d, __ATOMIC_RELAXED);
        if (fps > 0 && d > kSec * 3 / 2 / fps) __atomic_fetch_add(&s_late, 1, __ATOMIC_RELAXED);
        if (d > __atomic_load_n(&s_max, __ATOMIC_RELAXED)) __atomic_store_n(&s_max, d, __ATOMIC_RELAXED);
    }
    s_lastSwap = t;
}
bool FrameStats(int* frames, double* avgMs, double* maxMs, int* late) {
    if (!s_swap) return false;
    *frames = __atomic_exchange_n(&s_count, 0, __ATOMIC_RELAXED);
    ns sum = __atomic_exchange_n(&s_sum, (ns)0, __ATOMIC_RELAXED), max = __atomic_exchange_n(&s_max, (ns)0, __ATOMIC_RELAXED);
    *late = __atomic_exchange_n(&s_late, 0, __ATOMIC_RELAXED);
    *avgMs = *frames ? (double)sum / *frames / 1e6 : 0;
    *maxMs = (double)max / 1e6;
    return true;
}
void FrameTable() {
    if (!s_gameState) return;
    if (!s_steps) { Log("[5] FRAME: diatur dengan jam biasa"); return; }
    Log("[5] FRAME: refresh layar %.2f Hz, satu gambar tiap %d refresh, jarak aman GPU +%.1f ms",
        1e9 / (double)s_stepNs, s_steps, (double)s_extra / 1e6);
    int n = __atomic_exchange_n(&s_shown, 0, __ATOMIC_RELAXED), bad = __atomic_exchange_n(&s_uneven, 0, __ATOMIC_RELAXED);
    if (n) Log("[5] FRAME: tampil di layar tidak rata %d dari %d gambar (%.1f%%)", bad, n, 100.0 * bad / n);
}

bool FrameApply(uintptr_t base) {
    s_base = base;
    HookSlot("tukar gambar", 0x83F028, 0x31E2A4, (void*)Swap_Hook, (void**)&s_swap);
    if (g_cfg.fpsRejected) Log("!  fps_limit=%d ditolak: isi dengan jumlah FPS, paling kecil 20. Dipakai bawaan game (30)", g_cfg.fpsRejected);
    if (!g_cfg.framePacing && !g_cfg.fpsLimit) return false; // pembatas asli
    if (!HookSlot("pengatur frame", 0x847F80, 0x70A208, (void*)GameState_Hook, (void**)&s_gameState)) return false;
    if (g_cfg.framePacing) {
        pthread_t t;
        if (pthread_create(&t, nullptr, BeatThread, nullptr) == 0) pthread_detach(t);
    }
    const char* how = g_cfg.framePacing ? "Frame pacing aktif" : "Frame pacing mati";
    if (g_cfg.fpsLimit) Log("%s, batas %d FPS", how, g_cfg.fpsLimit);
    else Log("%s, batas FPS ikut game (30, atau 20 kalau mode hemat nyala)", how);
    return true;
}
