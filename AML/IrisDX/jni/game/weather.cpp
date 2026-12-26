// weather.cpp - lihat weather.h
#include "game/weather.h"
#include "game/sym.h"
#include "platform/iris.h"
#include <stdint.h>
#include <string.h>

namespace iris::game::weather {

namespace {
struct Vars { int16_t *oldType, *newType; float *interp, *rain, *wet, *fog, *sand, *water, *tunnel, *wind; } v;
const bool* s_Flash;
bool s_Ok;
} // namespace

bool Init()
{
    memset(&v, 0, sizeof(v));
    const Ref r[] =
    {
        { "_ZN8CWeather14OldWeatherTypeE",     &v.oldType },
        { "_ZN8CWeather14NewWeatherTypeE",     &v.newType },
        { "_ZN8CWeather18InterpolationValueE", &v.interp },
        { "_ZN8CWeather4RainE",                &v.rain },
        { "_ZN8CWeather8WetRoadsE",            &v.wet },
        { "_ZN8CWeather9FoggynessE",           &v.fog },
        { "_ZN8CWeather9SandstormE",           &v.sand },
        { "_ZN8CWeather14UnderWaternessE",     &v.water },
        { "_ZN8CWeather12InTunnelnessE",       &v.tunnel },
        { "_ZN8CWeather4WindE",                &v.wind },
    };
    const Ref x[] = { { "_ZN8CWeather14LightningFlashE", &s_Flash } };
    s_Ok = Resolve("weather", r, IRIS_COUNTOF(r)) == 0;
    Resolve("weather", x, 1);
    return s_Ok;
}

void Read(Now* o)
{
    memset(o, 0, sizeof(*o));
    if(!s_Ok) return;
    *o = { true, *v.oldType, *v.newType, *v.interp, *v.rain, *v.wet, *v.fog, *v.sand, *v.water, *v.tunnel, *v.wind, s_Flash && *s_Flash };
}

} // namespace iris::game::weather
