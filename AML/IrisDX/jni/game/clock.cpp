// clock.cpp - lihat clock.h. Tipe tiap variabel sesuai ukuran ekspor libGTASA 2.10.
#include "game/clock.h"
#include "game/sym.h"
#include "platform/iris.h"
#include <math.h>
#include <string.h>

namespace iris::game::clock {

namespace {
struct Vars
{
    uint8_t  *hours, *minutes, *day, *month;
    uint32_t *msPerMinute, *lastTick, *ms, *frame;
    bool     *userPause, *codePause;
} v;
bool s_Ok;
} // namespace

bool Init()
{
    memset(&v, 0, sizeof(v));
    const Ref r[] =
    {
        { "_ZN6CClock18ms_nGameClockHoursE",            &v.hours },
        { "_ZN6CClock20ms_nGameClockMinutesE",          &v.minutes },
        { "_ZN6CClock17ms_nGameClockDaysE",             &v.day },
        { "_ZN6CClock19ms_nGameClockMonthsE",           &v.month },
        { "_ZN6CClock29ms_nMillisecondsPerGameMinuteE", &v.msPerMinute },
        { "_ZN6CClock17ms_nLastClockTickE",             &v.lastTick },
        { "_ZN6CTimer22m_snTimeInMillisecondsE",        &v.ms },
        { "_ZN6CTimer14m_FrameCounterE",                &v.frame },
        { "_ZN6CTimer11m_UserPauseE",                   &v.userPause },
        { "_ZN6CTimer11m_CodePauseE",                   &v.codePause },
    };
    s_Ok = Resolve("clock", r, IRIS_COUNTOF(r)) == 0;
    return s_Ok;
}

void Read(Time* t)
{
    memset(t, 0, sizeof(*t));
    if(!s_Ok) return;
    t->valid = true;
    float h = (float)*v.hours + (float)*v.minutes / 60.0f;
    if(*v.msPerMinute > 0)
    {
        const float f = (float)(int32_t)(*v.ms - *v.lastTick) / (float)*v.msPerMinute;
        h += (f < 0.0f ? 0.0f : f > 0.999f ? 0.999f : f) / 60.0f;
    }
    t->hours = fmodf(h, 24.0f);
    t->day = *v.day; t->month = *v.month;
    t->msPerMinute = *v.msPerMinute; t->ms = *v.ms; t->frame = *v.frame;
    t->paused = *v.userPause || *v.codePause;
}

uint32_t Frame() { return v.frame ? *v.frame : 0; }

} // namespace iris::game::clock
