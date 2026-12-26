// surf.cpp - lihat surf.h
#include "feature/water/surf.h"
#include "game/ground.h"
#include <math.h>
#include <string.h>

namespace iris::water::surf {

namespace {
namespace S = iris::shore;
constexpr int   kNew = 40, kRecheck = 6;       // tanya tabrakan per frame: sel baru, sel tanpa dasar (tabrakannya mungkin baru dimuat)
constexpr float kNoFloor = -40.0f;
S::Map   s_Map;
Map      s_Out[3];
int      s_Last = -1, s_Recheck;
unsigned s_Queries, s_Serial;
float    s_Level;                              // muka air di sel laut terdekat yang terakhir ditanya
bool     s_Ok;

// permukaan air di (x, y): false kalau tidak ada air atau airnya kolam
bool Surface(const Body* b, int n, float x, float y, float* z)
{
    for(int i = 0; i < n; ++i)
    {
        const Body& q = b[i];
        if(x < q.x0 || x > q.x1 || y < q.y0 || y > q.y1 || q.missing) continue;
        float wav = 0; for(int c = 0; c < 4; ++c) wav += fabsf(q.big[c]) + fabsf(q.small[c]);
        if(q.limited && wav < 1e-3f) continue;
        const float u = (x - q.x0) / (q.x1 - q.x0), v = (y - q.y0) / (q.y1 - q.y0);
        *z = (q.z[0] * (1 - u) + q.z[1] * u) * (1 - v) + (q.z[2] * (1 - u) + q.z[3] * u) * v;
        return true;
    }
    return false;
}

void Ask(int cell, const Body* b, int n)
{
    float x, y, w, z;
    S::CellPos(s_Map, cell, &x, &y);
    if(!Surface(b, n, x, y, &w)) { S::Set(s_Map, cell, S::LAND, 3.0f); return; }
    if(fabsf(x) > 2990.0f || fabsf(y) > 2990.0f) { S::Set(s_Map, cell, S::SEA, kNoFloor); return; }      // di luar sektor dunia
    s_Level = w;
    ++s_Queries;
    if(game::ground::Below(x, y, w + 1.0f, &z)) { S::Set(s_Map, cell, z > w - 0.02f ? S::LAND : S::SEA, z - w); return; }
    ++s_Queries;
    if(game::ground::Below(x, y, w + 150.0f, &z) && z > w + 1.0f) { S::Set(s_Map, cell, S::COVER, z - w); return; }    // tanah lebih tinggi dari 1 m / jembatan
    if(s_Map.st[cell] != S::SEA || s_Map.h[cell] != kNoFloor) S::Set(s_Map, cell, S::SEA, kNoFloor);
}
} // namespace

bool Init() { S::Prime(); S::Reset(s_Map); s_Last = -1; s_Recheck = 0; s_Ok = game::ground::Init(); return s_Ok; }

void Tick(const float cam[3], const Body* b, int n)
{
    if(!s_Ok) return;
    S::Recenter(s_Map, cam[0], cam[1]);
    int c[kNew]; const int k = S::Next(s_Map, c, kNew);
    for(int i = 0; i < k; ++i) Ask(c[i], b, n);
    if(k == 0) for(int i = 0, asked = 0; i < 512 && asked < kRecheck; ++i)
    {
        s_Recheck = (s_Recheck + 1) % (S::N * S::N);
        if(s_Map.st[s_Recheck] == S::SEA && s_Map.h[s_Recheck] <= kNoFloor) { Ask(s_Recheck, b, n); ++asked; }
    }
    const int o = (s_Last + 1) % 3;
    if(!S::Step(s_Map, s_Out[o].px)) return;
    s_Out[o].x = (float)s_Map.ox * S::CELL; s_Out[o].y = (float)s_Map.oy * S::CELL; s_Out[o].level = s_Level; s_Out[o].serial = ++s_Serial;
    s_Last = o;
}

const Map* Latest() { return s_Last < 0 ? nullptr : &s_Out[s_Last]; }
void GetInfo(Info* o)
{
    o->queries = s_Queries; o->published = s_Serial; o->known = 0;
    for(uint8_t s : s_Map.st) o->known += s != S::UNKNOWN;
}
void ResetForTest() { S::Reset(s_Map); s_Last = -1; s_Recheck = 0; s_Queries = s_Serial = 0; s_Level = 0; s_Ok = false; }

} // namespace iris::water::surf
