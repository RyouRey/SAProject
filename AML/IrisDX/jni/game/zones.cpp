// zones.cpp - lihat zones.h
#include "game/zones.h"
#include "game/sym.h"
#include "platform/log.h"
#include "platform/mem.h"
#include <math.h>
#include <string.h>

namespace iris::game::zones {

namespace {

constexpr int kStride = 18;           // sizeof(CAttributeZone)
constexpr int kMaxAttr = 1300, kMaxTunnel = 40;

const uint8_t* s_Attr;   const int32_t* s_NAttr;
const uint8_t* s_Tunnel; const int32_t* s_NTunnel;
const uint32_t *s_FlagCam, *s_FlagPlayer;
const int32_t* s_Area;
bool s_Ok;

int16_t I16(const uint8_t* p, int off) { int16_t v; memcpy(&v, p + off, 2); return v; }

int Clamp(const int32_t* n, int max) { int v = n ? *n : 0; return v < 0 ? 0 : v > max ? max : v; }

void Decode(const uint8_t* p, bool tunnel, Zone& z)
{
    z.corner[0] = I16(p, 0); z.corner[1] = I16(p, 2);
    z.v1[0] = I16(p, 4);     z.v1[1] = I16(p, 6);
    z.v2[0] = I16(p, 8);     z.v2[1] = I16(p, 10);
    z.minZ = I16(p, 12);     z.maxZ = I16(p, 14);
    z.flags = (uint16_t)I16(p, 16);
    z.tunnelList = tunnel;
}

// jarak titik xy ke kotak batas zona (0 di dalam)
float BoxDist(const Zone& z, const float p[3])
{
    const float x0 = z.corner[0] + fminf(z.v1[0], 0.0f) + fminf(z.v2[0], 0.0f), x1 = z.corner[0] + fmaxf(z.v1[0], 0.0f) + fmaxf(z.v2[0], 0.0f);
    const float y0 = z.corner[1] + fminf(z.v1[1], 0.0f) + fminf(z.v2[1], 0.0f), y1 = z.corner[1] + fmaxf(z.v1[1], 0.0f) + fmaxf(z.v2[1], 0.0f);
    const float dx = p[0] < x0 ? x0 - p[0] : p[0] > x1 ? p[0] - x1 : 0.0f;
    const float dy = p[1] < y0 ? y0 - p[1] : p[1] > y1 ? p[1] - y1 : 0.0f;
    return sqrtf(dx * dx + dy * dy);
}

} // namespace

bool Init()
{
    if(s_Ok) return true;
    const Ref refs[] =
    {
        { "_ZN10CCullZones15aAttributeZonesE",          &s_Attr },
        { "_ZN10CCullZones17NumAttributeZonesE",        &s_NAttr },
        { "_ZN10CCullZones21aTunnelAttributeZonesE",    &s_Tunnel },
        { "_ZN10CCullZones23NumTunnelAttributeZonesE",  &s_NTunnel },
    };
    const Ref now[] =
    {
        { "_ZN10CCullZones19CurrentFlags_CameraE",      &s_FlagCam },
        { "_ZN10CCullZones19CurrentFlags_PlayerE",      &s_FlagPlayer },
        { "_ZN5CGame8currAreaE",                        &s_Area },
    };
    Resolve("zona", now, 3);
    int missing = Resolve("zona", refs, 4);
    s_Ok = s_Attr && s_NAttr;
    if(!s_Ok) { Log("[game] zona cull: aAttributeZones tidak ada -> tanpa daerah tanpa hujan dari peta"); return false; }
    Log("[game] zona cull: %d zona atribut, %d zona terowongan%s", Clamp(s_NAttr, kMaxAttr), Clamp(s_NTunnel, kMaxTunnel),
        missing ? " (array terowongan tidak ada)" : "");
    return true;
}

int Count() { return s_Ok ? Clamp(s_NAttr, kMaxAttr) + (s_Tunnel ? Clamp(s_NTunnel, kMaxTunnel) : 0) : 0; }

bool Read(int i, Zone* out)
{
    if(!s_Ok || i < 0) return false;
    const int na = Clamp(s_NAttr, kMaxAttr);
    if(i < na) { Decode(s_Attr + i * kStride, false, *out); return true; }
    i -= na;
    if(!s_Tunnel || i >= Clamp(s_NTunnel, kMaxTunnel)) return false;
    Decode(s_Tunnel + i * kStride, true, *out);
    return true;
}

bool IsPointWithin(const Zone& z, const float p[3])
{
    if(!(p[2] > z.minZ && p[2] < z.maxZ)) return false;
    const float tx = p[0] - z.corner[0], ty = p[1] - z.corner[1];
    const float d1 = tx * z.v1[0] + ty * z.v1[1];
    if(!(d1 >= 0.0f && d1 <= z.v1[0] * z.v1[0] + z.v1[1] * z.v1[1])) return false;
    const float d2 = tx * z.v2[0] + ty * z.v2[1];
    return d2 >= 0.0f && d2 <= z.v2[0] * z.v2[0] + z.v2[1] * z.v2[1];
}

int Near(const float p[3], float radius, uint16_t mask, Zone* out, int maxOut)
{
    if(!s_Ok || maxOut <= 0) return 0;
    float dist[64];
    const int cap = maxOut < 64 ? maxOut : 64;
    int n = 0;
    const int total = Count();
    for(int i = 0; i < total; ++i)
    {
        Zone z;
        if(!Read(i, &z) || !(z.flags & mask)) continue;
        const float d = BoxDist(z, p);
        if(d > radius) continue;
        int k = n < cap ? n++ : cap;                              // penuh: ganti yang terjauh kalau lebih dekat
        if(k == cap) { if(d >= dist[cap - 1]) continue; k = cap - 1; }
        while(k > 0 && dist[k - 1] > d) { dist[k] = dist[k - 1]; out[k] = out[k - 1]; --k; }
        dist[k] = d; out[k] = z;
    }
    return n;
}

Flags Current() { return { s_FlagCam ? *s_FlagCam : 0u, s_FlagPlayer ? *s_FlagPlayer : 0u }; }
int   Area()    { return s_Area ? *s_Area : 0; }

} // namespace iris::game::zones
