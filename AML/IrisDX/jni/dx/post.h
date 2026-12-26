// post.h - pass akhir IrisDX (thread render): berkas matahari, pendar, lalu gambar jadi ke layar game (final.fragment).
#pragma once
#include "core/pass.h"
#include "dx/look.h"
#include "platform/config.h"

namespace iris::dx {

struct PostSettings { float bloom, vignette; bool fxaa, lensDrops, streaks, dof, motion; };     // [Post]
extern PostSettings g_Post;
extern const cfg::Section kPostSection;

struct CamInfo { float pos[3], r[3], u[3], f[3], tx, ty, n, fz; };

struct PostIn
{
    unsigned scene;              // layar IrisDX + efek game
    unsigned lin;                // jarak pandang setengah ukuran
    unsigned depth;              // kedalaman (hanya kalau PostNeedsDepth)
    int      sw, sh;             // ukuran tekstur layar
    float    view[4], tex[4];    // viewport tujuan (xy awal, zw ukuran), uv layar -> uv tekstur (xy geser, zw skala)
    unsigned fbo;                // tujuan (layar game)
    bool     whole;              // viewport = seluruh tujuan
    CamInfo  cam, prev;
    bool     prevOk;
    const FrameUBO* frame;
};
void PostInit();                 // makro shader
bool PostNeedsDepth();           // kabur jauh / kabur gerak menyala
void PostRun(const pass::Context& c, const PostIn& in);

} // namespace iris::dx
