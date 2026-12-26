// clock.h - waktu game (CClock, CTimer): jam game kontinu, kecepatan waktu, jeda, nomor frame.
#pragma once
#include <stdint.h>

namespace iris::game::clock {

struct Time
{
    bool     valid;
    float    hours;             // jam game 0..24, pecahan menit dari timer (game sendiri hanya maju per menit)
    int      day, month;        // kalender game (1-based)
    uint32_t msPerMinute;       // ms nyata per menit game
    uint32_t ms;                // CTimer::m_snTimeInMilliseconds (berhenti saat jeda)
    uint32_t frame;             // CTimer::m_FrameCounter
    bool     paused;
};

bool     Init();                // false kalau simbol jam / timer tidak lengkap
void     Read(Time* out);       // thread game
uint32_t Frame();               // CTimer::m_FrameCounter, 0 kalau tidak ada

} // namespace iris::game::clock
