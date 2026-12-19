// Kategori 5 - jam game.
//
// CTimer::Update menambah tiga penghitung milidetik memakai float lalu membuang pecahannya tiap frame: 8,33 ms
// tercatat 8 dan 16,67 ms tercatat 16, jadi di 60/120 FPS jam game, misi berwaktu, dan jeda spawn berjalan 4% lebih
// lambat. Sesudah 4,6 jam float juga tidak bisa lagi menampung milidetik ganjil. Di sini pecahannya dibawa ke frame berikut.
#include "limitadjustment.h"

static void (*s_update)();
static uint64_t* s_cycles;         // waktu pada Update terakhir
static uint8_t** s_timerDef;       // +8: hitungan per milidetik
static volatile uint32_t *s_now, *s_full, *s_pause;
static float* s_scale;
static uint8_t *s_userPause, *s_codePause;
static double s_restGame, s_restPause;

static uint32_t Whole(double* rest, double add) {
    *rest += add;
    uint32_t n = (uint32_t)*rest;
    *rest -= n;
    return n;
}

static void Update_Hook() {
    const uint64_t t0 = *s_cycles;
    const uint32_t now = *s_now, full = *s_full, pause = *s_pause;
    s_update();
    const uint64_t t1 = *s_cycles;
    const uint32_t perMs = *(uint32_t*)(*s_timerDef + 8);
    if (t1 <= t0 || !perMs) return;
    const double real = (double)(t1 - t0) / perMs;
    if (real > 60000) return; // pertama kali atau habis ditangguhkan: ikuti aslinya
    const bool paused = *s_userPause || *s_codePause;
    const double game = paused ? 0 : real * *s_scale;
    const uint32_t g = Whole(&s_restGame, game);
    *s_full  = full + g;
    *s_now   = now + (g < 300 ? g : 300);
    *s_pause = pause + Whole(&s_restPause, paused ? real : game);
}

bool ClockApply(uintptr_t base) {
    if (!g_cfg.exactClock) return false;
    s_cycles    = (uint64_t*)(base + 0xBDC5B0);
    s_timerDef  = (uint8_t**)(base + 0x84AA20);
    s_now       = (uint32_t*)GameSym("_ZN6CTimer22m_snTimeInMillisecondsE");
    s_full      = (uint32_t*)GameSym("_ZN6CTimer32m_snTimeInMillisecondsNonClippedE");
    s_pause     = (uint32_t*)GameSym("_ZN6CTimer31m_snTimeInMillisecondsPauseModeE");
    s_scale     = (float*)GameSym("_ZN6CTimer13ms_fTimeScaleE");
    s_userPause = (uint8_t*)GameSym("_ZN6CTimer11m_UserPauseE");
    s_codePause = (uint8_t*)GameSym("_ZN6CTimer11m_CodePauseE");
    if (!s_now || !s_full || !s_pause || !s_scale || !s_userPause || !s_codePause) { Log("LEWATI exact_clock: simbol tidak lengkap"); return false; }
    if (!HookSlot("CTimer::Update", 0x842098, 0x5044B4, (void*)Update_Hook, (void**)&s_update)) return false;
    Log("Jam game: pecahan milidetik tidak lagi dibuang");
    return true;
}
