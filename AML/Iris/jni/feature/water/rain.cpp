// rain.cpp - lihat rain.h
#include "feature/water/rain.h"
#include "core/pass.h"
#include "core/shader.h"
#include "feature/water/caustic.h"
#include "math/water.h"
#include "platform/gl.h"
#include "platform/log.h"
#include "platform/util.h"
#include <string.h>

namespace iris::water::rain {

namespace {
struct Gl { unsigned serial; bool tried; GLuint prog, vao; GLint uR; };
Gl    R;
float s_Amp;
} // namespace

void Init(float mss) { s_Amp = RainAmplitude(mss); }

bool Render(unsigned serial, unsigned fbo, float t, float rain)
{
    if(R.serial != serial) { memset(&R, 0, sizeof(R)); R.serial = serial; }
    if(!R.tried)
    {
        R.tried = true;
        shader::Program pg; SB err; char log[1024] = {};
        const int r = shader::ComposePass("water_rain", 0, pg, err);
        R.prog = r == 1 ? pass::CompileProgram(pg.vs, pg.fs, log, sizeof(log)) : 0;
        if(!R.prog) Log("[air] water_rain %s: %s -> hujan hanya membuat laut lebih kasar", r == 1 ? "gagal compile/link" : "tidak tersusun", r == 1 ? log : err.c_str());
        shader::ProgramFree(pg);
        if(R.prog) { R.uR = gl.glGetUniformLocation(R.prog, "uR"); gl.glGenVertexArrays(1, &R.vao); }
    }
    if(!R.prog || !fbo) return false;
    const int n = (int)(rain * (float)RAIN_DROPS + 0.999f);
    gl.glDisable(GL_SCISSOR_TEST); gl.glDisable(GL_CULL_FACE); gl.glDisable(GL_STENCIL_TEST); gl.glDisable(GL_DEPTH_TEST); gl.glDepthMask(GL_FALSE);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, fbo); gl.glViewport(0, 0, caustic::MAP, caustic::MAP);
    const float zero[4] = { 0, 0, 0, 0 }; gl.glClearBufferfv(GL_COLOR, 0, zero);
    gl.glEnable(GL_BLEND); gl.glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE);
    const float u[4] = { t, s_Amp, rain * (float)RAIN_DROPS, 0.0f };
    gl.glUseProgram(R.prog); gl.glUniform4fv(R.uR, 1, u); gl.glBindVertexArray(R.vao);
    gl.glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, n * 4);
    gl.glDisable(GL_BLEND);
    return true;
}

void ResetForTest() { memset(&R, 0, sizeof(R)); }

} // namespace iris::water::rain
