// glstate.h - simpan & pulihkan state GL di sekitar pass IrisDX, supaya cache state RenderQueue/ES2 game tetap cocok
// dengan GL sebenarnya. Unit tekstur 0..units-1 ikut disimpan (unit di atasnya dipegang IrisDX sendiri).
#pragma once
#include "platform/gl.h"

namespace iris {

struct GLSnapshot
{
    enum { MAX_UNITS = 8, NCAPS = 10 };
    int       units;
    GLint     program, drawFbo, readFbo, rbo, vao, arrayBuf, elemBuf, uniBuf, packBuf, unpackBuf, activeTex;
    GLint     viewport[4], scissor[4];
    GLboolean caps[NCAPS];
    GLint     blendSrcRGB, blendDstRGB, blendSrcA, blendDstA, blendEqRGB, blendEqA;
    GLfloat   blendColor[4];
    GLboolean depthMask, colorMask[4];
    GLint     depthFunc, cullMode, frontFace, stencilMask, stencilBackMask;
    GLfloat   polyFactor, polyUnits;
    GLint     tex2D[MAX_UNITS], texCube[MAX_UNITS], tex2DArray[MAX_UNITS], sampler[MAX_UNITS];
};

void GLSave(GLSnapshot& s, int units);
void GLRestore(const GLSnapshot& s);

} // namespace iris
