// post.h - pass akhir ([Post]): pendar 5 tingkat dari seperempat layar, tepi halus (FXAA), kurva layar -> tekstur game asli
#pragma once
#include "core/pass.h"
#include "platform/config.h"

namespace iris::dx {

struct PostSettings { float bloom; bool fxaa; };
extern PostSettings g_Post;
extern const cfg::Section kPostSection;

struct PostIn
{
    unsigned scene;                  // gambar jadi + efek game (cahaya linear)
    int      sw, sh;                 // ukuran teksturnya
    float    view[4];                // viewport tujuan (piksel game)
    float    tex[4];                 // uv layar -> uv tekstur
    unsigned fbo; bool whole;        // FBO game & viewport = seluruh tekstur
};

void PostInit();                     // makro shader (thread game)
void PostRun(const pass::Context& c, const PostIn& in);
unsigned PostBlurred();              // gambar jadi frame lalu, 1/8 ukuran & kabur (tingkat pendar): pantulan di permukaan kasar. 0 = belum ada

} // namespace iris::dx
