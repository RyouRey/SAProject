// state.cpp - lihat state.h. Tipe tiap variabel sesuai ukuran ekspor libGTASA 2.10 (01_exports.txt).
#include "game/state.h"
#include "game/sym.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <string.h>

namespace iris::game {

namespace {

struct Vars
{
    uint8_t  *hours, *minutes, *days, *months;
    uint16_t *seconds;
    uint32_t *msPerMinute, *lastTick, *timerMs, *frame;
    float    *timeStep;
    bool     *userPause, *codePause;
    int16_t  *oldType, *newType;
    float    *interp, *rain, *wetRoads, *fog, *clouds, *sand, *underWater, *tunnel, *wind, *rainbow, *haze, *sunGlare;
    uint32_t *zoneCam, *zonePlayer;
    float    *camPos;
    uint8_t  *theCamera;
    int32_t  *area;
} v;

bool s_Core = false;

// TheCamera (CCamera, 3504 byte): LODDistMultiplier +0xF4, GenerationDistMultiplier +0xF8 (DWARF)
const uint32_t kCamLodMul = 0xF4, kCamGenMul = 0xF8;

} // namespace

uint32_t FrameCounter() { return v.frame ? *v.frame : 0; }

bool StateInit()
{
    memset(&v, 0, sizeof(v));
    const Ref core[] =
    {
        { "_ZN6CClock18ms_nGameClockHoursE",            &v.hours },
        { "_ZN6CClock20ms_nGameClockMinutesE",          &v.minutes },
        { "_ZN6CClock20ms_nGameClockSecondsE",          &v.seconds },
        { "_ZN6CClock17ms_nGameClockDaysE",             &v.days },
        { "_ZN6CClock19ms_nGameClockMonthsE",           &v.months },
        { "_ZN6CClock29ms_nMillisecondsPerGameMinuteE", &v.msPerMinute },
        { "_ZN6CClock17ms_nLastClockTickE",             &v.lastTick },
        { "_ZN6CTimer22m_snTimeInMillisecondsE",        &v.timerMs },
        { "_ZN6CTimer14m_FrameCounterE",                &v.frame },
        { "_ZN6CTimer12ms_fTimeStepE",                  &v.timeStep },
        { "_ZN6CTimer11m_UserPauseE",                   &v.userPause },
        { "_ZN6CTimer11m_CodePauseE",                   &v.codePause },
        { "_ZN8CWeather14OldWeatherTypeE",              &v.oldType },
        { "_ZN8CWeather14NewWeatherTypeE",              &v.newType },
        { "_ZN8CWeather18InterpolationValueE",          &v.interp },
        { "_ZN8CWeather4RainE",                         &v.rain },
        { "_ZN8CWeather8WetRoadsE",                     &v.wetRoads },
        { "_ZN8CWeather9FoggynessE",                    &v.fog },
        { "_ZN8CWeather13CloudCoverageE",               &v.clouds },
        { "_ZN8CWeather9SandstormE",                    &v.sand },
        { "_ZN8CWeather14UnderWaternessE",              &v.underWater },
        { "_ZN8CWeather12InTunnelnessE",                &v.tunnel },
        { "_ZN8CWeather4WindE",                         &v.wind },
        { "_ZN8CWeather7RainbowE",                      &v.rainbow },
        { "_ZN8CWeather8HeatHazeE",                     &v.haze },
        { "_ZN8CWeather8SunGlareE",                     &v.sunGlare },
    };
    const Ref extra[] =
    {
        { "_ZN10CCullZones19CurrentFlags_CameraE",      &v.zoneCam },
        { "_ZN10CCullZones19CurrentFlags_PlayerE",      &v.zonePlayer },
        { "_ZN9CRenderer20ms_vecCameraPositionE",       &v.camPos },
        { "TheCamera",                                  &v.theCamera },
        { "_ZN5CGame8currAreaE",                        &v.area },
    };
    int missCore = Resolve("state", core, IRIS_COUNTOF(core));
    int missExtra = Resolve("state", extra, IRIS_COUNTOF(extra));
    s_Core = missCore == 0;
    Log("[game] state: jam/timer/cuaca %s, zona/kamera/area %d dari %d", s_Core ? "lengkap" : "TIDAK LENGKAP",
        IRIS_COUNTOF(extra) - missExtra, IRIS_COUNTOF(extra));
    return s_Core;
}

void Capture(State* s)
{
    memset(s, 0, sizeof(*s));
    if(s_Core)
    {
        s->valid = true;
        s->clock = { *v.hours, *v.minutes, *v.seconds, *v.days, *v.months, *v.msPerMinute, *v.lastTick };
        s->timer = { *v.timerMs, *v.frame, *v.timeStep, *v.userPause, *v.codePause };
        s->weather = { *v.oldType, *v.newType, *v.interp, *v.rain, *v.wetRoads, *v.fog, *v.clouds, *v.sand,
                       *v.underWater, *v.tunnel, *v.wind, *v.rainbow, *v.haze, *v.sunGlare };
    }
    if(v.zoneCam)    s->zones.camera = *v.zoneCam;
    if(v.zonePlayer) s->zones.player = *v.zonePlayer;
    if(v.camPos)     memcpy(s->camera.pos, v.camPos, sizeof(s->camera.pos));
    if(v.theCamera)
    {
        memcpy(&s->camera.lodDistMul, v.theCamera + kCamLodMul, 4);
        memcpy(&s->camera.genDistMul, v.theCamera + kCamGenMul, 4);
    }
    if(v.area) s->area = *v.area;
}

} // namespace iris::game
