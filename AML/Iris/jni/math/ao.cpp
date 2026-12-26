// ao.cpp - lihat ao.h
#include "math/ao.h"
#include <math.h>

namespace iris::ao {

static double Dot3(const double a[3], const double b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

void ViewBasis(const Camera& c, double B[9])
{
    for(int i = 0; i < 3; ++i) { B[0 + i] = c.sr[i]; B[3 + i] = c.up[i]; B[6 + i] = c.at[i]; }
}

void MapMatrix(const Camera& m, const double base[3], const double* B, float out[16])
{
    // baris (dikalikan dengan titik dunia - posisi kamera peta): q = (uv.x d, uv.y d, d, d)
    double r[4][3];
    const double ix = 0.5 / (double)m.vw[0], iy = 0.5 / (double)m.vw[1];
    for(int k = 0; k < 3; ++k)
    {
        r[0][k] = m.sr[k] * ix + 0.5 * m.at[k];
        r[1][k] = m.up[k] * iy + 0.5 * m.at[k];
        r[2][k] = m.at[k];
        r[3][k] = m.at[k];
    }
    double t[3] = { base[0] - m.pos[0], base[1] - m.pos[1], base[2] - m.pos[2] };
    for(int i = 0; i < 4; ++i)
    {
        for(int c = 0; c < 3; ++c)
        {
            double v;
            if(B) v = r[i][0] * B[c * 3 + 0] + r[i][1] * B[c * 3 + 1] + r[i][2] * B[c * 3 + 2];
            else  v = r[i][c];
            out[c * 4 + i] = (float)v;
        }
        out[12 + i] = (float)Dot3(r[i], t);
    }
}

float LinearDepth(float zw, float n, float f)
{
    double d = (double)f - (double)zw * ((double)f - (double)n);
    if(d <= 1e-12) return f;
    return (float)((double)n * (double)f / d);
}

bool CameraCut(const Camera& a, const Camera& b)
{
    if(!a.valid || !b.valid) return true;
    double d[3] = { a.pos[0] - b.pos[0], a.pos[1] - b.pos[1], a.pos[2] - b.pos[2] };
    if(Dot3(d, d) > 8.0 * 8.0) return true;                 // > 8 m dalam satu frame: potong adegan / teleport
    if(Dot3(a.at, b.at) < 0.7) return true;                 // > ~45 derajat dalam satu frame
    if(fabsf(a.vw[1] - b.vw[1]) > 0.25f * b.vw[1]) return true;   // zoom mendadak
    return false;
}

} // namespace iris::ao
