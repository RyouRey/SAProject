// water.cpp - lihat water.h
#include "game/water.h"
#include "game/sym.h"
#include "platform/iris.h"
#include "platform/log.h"
#include <string.h>

namespace iris::game::water {

namespace {
struct Quad   { int16_t v[4]; uint16_t flags; };                        // 10 byte; flags: 1 digambar frame ini, 2 tak terlihat, 4 terbatas
struct Tri    { int16_t v[3]; uint16_t flags; };                        // 8 byte
struct Vertex { int16_t x, y; float z, big, small; int8_t flowX, flowY, pad[2]; };   // 20 byte
static_assert(sizeof(Quad) == 10 && sizeof(Tri) == 8 && sizeof(Vertex) == 20, "CWaterQuad / CWaterTriangle / CWaterVertex");
enum { F_INVISIBLE = 2, F_LIMITED = 4 };
constexpr int kMaxVertex = 1021, kMaxQuad = 301, kMaxTri = 6;
constexpr float kEdge = 3000.0f, kOut = 12000.0f;

struct Vars
{
    int32_t *nQuad, *nTri, *nVert; Quad* quad; Tri* tri; Vertex* vert;
    uint32_t *offset, *ms; float* wavy; bool (*canSee)();
};
Vars v;
bool s_Ok;
} // namespace

bool Init()
{
    const Ref r[] =
    {
        { "_ZN11CWaterLevel18m_nNumOfWaterQuadsE",     &v.nQuad },
        { "_ZN11CWaterLevel22m_nNumOfWaterTrianglesE", &v.nTri },
        { "_ZN11CWaterLevel21m_nNumOfWaterVerticesE",  &v.nVert },
        { "_ZN11CWaterLevel8m_aQuadsE",                &v.quad },
        { "_ZN11CWaterLevel12m_aTrianglesE",           &v.tri },
        { "_ZN11CWaterLevel11m_aVerticesE",            &v.vert },
        { "_ZN11CWaterLevel18m_nWaterTimeOffsetE",     &v.offset },
        { "_ZN6CTimer22m_snTimeInMillisecondsE",       &v.ms },
        { "_ZN8CWeather8WavynessE",                    &v.wavy },
        { "_ZN5CGame23CanSeeWaterFromCurrAreaEv",      &v.canSee },
    };
    s_Ok = Resolve("air", r, IRIS_COUNTOF(r)) == 0;
    return s_Ok;
}

int Read(iris::water::Body* out, int max)
{
    if(!s_Ok) return 0;
    int n = 0;
    const int nv = *v.nVert < kMaxVertex ? *v.nVert : kMaxVertex;
    auto Good = [&](int i) { return i >= 0 && i < nv; };
    auto Set = [](iris::water::Body& b, int c, const Vertex& p) { b.z[c] = p.z; b.big[c] = p.big; b.small[c] = p.small; };
    for(int i = 0; i < *v.nQuad && i < kMaxQuad && n < max; ++i)
    {
        const Quad& q = v.quad[i];
        if((q.flags & F_INVISIBLE) || !Good(q.v[0]) || !Good(q.v[1]) || !Good(q.v[2]) || !Good(q.v[3])) continue;
        const Vertex* p[4] = { &v.vert[q.v[0]], &v.vert[q.v[1]], &v.vert[q.v[2]], &v.vert[q.v[3]] };   // (x0,y0) (x1,y0) (x0,y1) (x1,y1)
        if(p[0]->z > 900.0f || p[1]->x <= p[0]->x || p[2]->y <= p[0]->y) continue;
        iris::water::Body& b = out[n++];
        memset(&b, 0, sizeof(b));
        b.x0 = p[0]->x; b.y0 = p[0]->y; b.x1 = p[1]->x; b.y1 = p[2]->y;
        for(int c = 0; c < 4; ++c) Set(b, c, *p[c]);
        b.limited = (q.flags & F_LIMITED) != 0;
    }
    for(int i = 0; i < *v.nTri && i < kMaxTri && n < max; ++i)
    {
        // segitiga siku: titik 1 & 2 satu baris (x1 < x2), titik 3 di atas / bawah salah satunya
        const Tri& t = v.tri[i];
        if((t.flags & F_INVISIBLE) || !Good(t.v[0]) || !Good(t.v[1]) || !Good(t.v[2])) continue;
        const Vertex &a = v.vert[t.v[0]], &e = v.vert[t.v[1]], &c = v.vert[t.v[2]];
        if(a.z > 900.0f || e.x <= a.x || c.y == a.y) continue;
        iris::water::Body& b = out[n++];
        memset(&b, 0, sizeof(b));
        const bool up = c.y > a.y, right = c.x == e.x;                  // titik 3 di atas baris / di sisi kanan
        b.x0 = a.x; b.x1 = e.x; b.y0 = up ? a.y : c.y; b.y1 = up ? c.y : a.y;
        const int row = up ? 0 : 2, far = up ? 2 : 0, ic = far + (right ? 1 : 0), im = far + (right ? 0 : 1);
        Set(b, row, a); Set(b, row + 1, e); Set(b, ic, c);
        const int same = row + (right ? 0 : 1), opp = row + (right ? 1 : 0);    // sudut kosong = bidang datar yang sama
        b.z[im] = b.z[ic] + b.z[same] - b.z[opp]; b.big[im] = b.big[ic] + b.big[same] - b.big[opp]; b.small[im] = b.small[ic] + b.small[same] - b.small[opp];
        b.missing = im + 1;
        b.limited = (t.flags & F_LIMITED) != 0;
    }
    const float o[4][4] = { { -kOut, -kOut, kOut, -kEdge }, { -kOut, kEdge, kOut, kOut }, { -kOut, -kEdge, -kEdge, kEdge }, { kEdge, -kEdge, kOut, kEdge } };
    for(int i = 0; i < 4 && n < max; ++i)
    {
        iris::water::Body& b = out[n++];
        memset(&b, 0, sizeof(b));
        b.x0 = o[i][0]; b.y0 = o[i][1]; b.x1 = o[i][2]; b.y1 = o[i][3];
        for(float& g : b.big) g = 1.0f;
    }
    return n;
}

float    Wavyness() { return s_Ok ? *v.wavy : 0.0f; }
uint32_t WaveMs()   { return s_Ok ? *v.ms - *v.offset : 0; }
bool     Seen()     { return s_Ok && v.canSee(); }

} // namespace iris::game::water
