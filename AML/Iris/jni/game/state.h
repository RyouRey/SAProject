// state.h - potret data dunia game per frame (diambil di thread game, dibaca core/ & feature/).
// Isinya data mentah game apa adanya (satuan game); turunannya (fisika) dihitung di core/.
#pragma once
#include <stdint.h>

namespace iris::game {

struct Clock
{
    int      hours, minutes, seconds;     // jam game
    int      day, month;                  // hari & bulan game (1-based)
    uint32_t msPerGameMinute;             // ms nyata per menit game
    uint32_t lastTick;                    // CTimer ms saat menit terakhir berganti
};

struct Timer
{
    uint32_t ms;                          // CTimer::m_snTimeInMilliseconds
    uint32_t frame;                       // CTimer::m_FrameCounter
    float    timeStep;                    // CTimer::ms_fTimeStep (1 = 1/50 detik)
    bool     userPause, codePause;
};

struct Weather
{
    int   oldType, newType;               // eWeatherType
    float interp;                         // 0 = old, 1 = new
    float rain, wetRoads, foggyness, cloudCoverage, sandstorm;
    float underWaterness, inTunnelness;   // 0..1
    float wind, rainbow, heatHaze, sunGlare;
};

// atribut CCullZones (zonecull.h)
enum : uint32_t
{
    ZONE_NORAIN = 0x8, ZONE_TUNNELTRANSITION = 0x80, ZONE_TUNNEL = 0x800, ZONE_INTUNNELNESS = 0x2000,
};

struct Zones
{
    uint32_t camera;                      // CCullZones::CurrentFlags_Camera
    uint32_t player;                      // CCullZones::CurrentFlags_Player
};

struct Camera
{
    float pos[3];                         // CRenderer::ms_vecCameraPosition (posisi saat daftar render dibangun)
    float lodDistMul, genDistMul;         // TheCamera.LODDistMultiplier / GenerationDistMultiplier
};

struct State
{
    bool    valid;                        // jam, timer, cuaca terbaca
    Clock   clock;
    Timer   timer;
    Weather weather;
    Zones   zones;
    Camera  camera;
    int     area;                         // CGame::currArea (0 = luar, >0 = interior)
};

bool StateInit();                         // sekali setelah game::Open(); false kalau data inti tidak lengkap
void Capture(State* out);                 // thread game
uint32_t FrameCounter();                  // CTimer::m_FrameCounter (0 kalau tidak ada)

} // namespace iris::game
