// glstate.cpp - lihat glstate.h
#include "platform/glstate.h"
#include <string.h>

namespace iris {

namespace {
const GLenum kCaps[GLSnapshot::NCAPS] =
{
    GL_BLEND, GL_CULL_FACE, GL_DEPTH_TEST, GL_STENCIL_TEST, GL_SCISSOR_TEST, GL_DITHER, GL_POLYGON_OFFSET_FILL,
    GL_SAMPLE_ALPHA_TO_COVERAGE, GL_SAMPLE_COVERAGE, GL_RASTERIZER_DISCARD,
};
}

void GLSave(GLSnapshot& s, int units)
{
    memset(&s, 0, sizeof(s));
    s.units = units < 0 ? 0 : (units > GLSnapshot::MAX_UNITS ? GLSnapshot::MAX_UNITS : units);
    gl.glGetIntegerv(GL_CURRENT_PROGRAM, &s.program);
    gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &s.drawFbo);
    gl.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &s.readFbo);
    gl.glGetIntegerv(GL_RENDERBUFFER_BINDING, &s.rbo);
    gl.glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &s.vao);
    gl.glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &s.arrayBuf);
    gl.glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &s.elemBuf);
    gl.glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &s.uniBuf);
    gl.glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &s.packBuf);
    gl.glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &s.unpackBuf);
    gl.glGetIntegerv(GL_ACTIVE_TEXTURE, &s.activeTex);
    gl.glGetIntegerv(GL_VIEWPORT, s.viewport);
    gl.glGetIntegerv(GL_SCISSOR_BOX, s.scissor);
    for(int i = 0; i < GLSnapshot::NCAPS; ++i) s.caps[i] = gl.glIsEnabled(kCaps[i]);
    gl.glGetIntegerv(GL_BLEND_SRC_RGB, &s.blendSrcRGB);
    gl.glGetIntegerv(GL_BLEND_DST_RGB, &s.blendDstRGB);
    gl.glGetIntegerv(GL_BLEND_SRC_ALPHA, &s.blendSrcA);
    gl.glGetIntegerv(GL_BLEND_DST_ALPHA, &s.blendDstA);
    gl.glGetIntegerv(GL_BLEND_EQUATION_RGB, &s.blendEqRGB);
    gl.glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &s.blendEqA);
    gl.glGetFloatv(GL_BLEND_COLOR, s.blendColor);
    gl.glGetBooleanv(GL_DEPTH_WRITEMASK, &s.depthMask);
    gl.glGetBooleanv(GL_COLOR_WRITEMASK, s.colorMask);
    gl.glGetIntegerv(GL_DEPTH_FUNC, &s.depthFunc);
    gl.glGetIntegerv(GL_CULL_FACE_MODE, &s.cullMode);
    gl.glGetIntegerv(GL_FRONT_FACE, &s.frontFace);
    gl.glGetIntegerv(GL_STENCIL_WRITEMASK, &s.stencilMask);
    gl.glGetIntegerv(GL_STENCIL_BACK_WRITEMASK, &s.stencilBackMask);
    gl.glGetFloatv(GL_POLYGON_OFFSET_FACTOR, &s.polyFactor);
    gl.glGetFloatv(GL_POLYGON_OFFSET_UNITS, &s.polyUnits);
    for(int u = 0; u < s.units; ++u)
    {
        gl.glActiveTexture(GL_TEXTURE0 + (GLenum)u);
        gl.glGetIntegerv(GL_TEXTURE_BINDING_2D, &s.tex2D[u]);
        gl.glGetIntegerv(GL_TEXTURE_BINDING_CUBE_MAP, &s.texCube[u]);
        gl.glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &s.tex2DArray[u]);
        gl.glGetIntegerv(GL_SAMPLER_BINDING, &s.sampler[u]);
    }
    gl.glActiveTexture((GLenum)s.activeTex);
}

void GLRestore(const GLSnapshot& s)
{
    gl.glBindVertexArray((GLuint)s.vao);
    gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, (GLuint)s.elemBuf);    // state VAO: setelah VAO diikat
    gl.glBindBuffer(GL_ARRAY_BUFFER, (GLuint)s.arrayBuf);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)s.uniBuf);
    gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)s.packBuf);
    gl.glBindBuffer(GL_PIXEL_UNPACK_BUFFER, (GLuint)s.unpackBuf);
    gl.glUseProgram((GLuint)s.program);
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)s.drawFbo);
    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)s.readFbo);
    gl.glBindRenderbuffer(GL_RENDERBUFFER, (GLuint)s.rbo);
    gl.glViewport(s.viewport[0], s.viewport[1], s.viewport[2], s.viewport[3]);
    gl.glScissor(s.scissor[0], s.scissor[1], s.scissor[2], s.scissor[3]);
    for(int i = 0; i < GLSnapshot::NCAPS; ++i) { if(s.caps[i]) gl.glEnable(kCaps[i]); else gl.glDisable(kCaps[i]); }
    gl.glBlendFuncSeparate((GLenum)s.blendSrcRGB, (GLenum)s.blendDstRGB, (GLenum)s.blendSrcA, (GLenum)s.blendDstA);
    gl.glBlendEquationSeparate((GLenum)s.blendEqRGB, (GLenum)s.blendEqA);
    gl.glBlendColor(s.blendColor[0], s.blendColor[1], s.blendColor[2], s.blendColor[3]);
    gl.glDepthMask(s.depthMask);
    gl.glColorMask(s.colorMask[0], s.colorMask[1], s.colorMask[2], s.colorMask[3]);
    gl.glDepthFunc((GLenum)s.depthFunc);
    gl.glCullFace((GLenum)s.cullMode);
    gl.glFrontFace((GLenum)s.frontFace);
    gl.glStencilMaskSeparate(GL_FRONT, (GLuint)s.stencilMask);
    gl.glStencilMaskSeparate(GL_BACK, (GLuint)s.stencilBackMask);
    gl.glPolygonOffset(s.polyFactor, s.polyUnits);
    for(int u = 0; u < s.units; ++u)
    {
        gl.glActiveTexture(GL_TEXTURE0 + (GLenum)u);
        gl.glBindTexture(GL_TEXTURE_2D, (GLuint)s.tex2D[u]);
        gl.glBindTexture(GL_TEXTURE_CUBE_MAP, (GLuint)s.texCube[u]);
        gl.glBindTexture(GL_TEXTURE_2D_ARRAY, (GLuint)s.tex2DArray[u]);
        gl.glBindSampler((GLuint)u, (GLuint)s.sampler[u]);
    }
    gl.glActiveTexture((GLenum)s.activeTex);
}

} // namespace iris
