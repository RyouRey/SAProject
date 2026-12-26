// gl.h - fungsi GLES 3.x/EGL yang dipakai IrisDX (dimuat lewat dlsym, tanpa header GLES).
// Pemakaian: iris::gl.glBindTexture(...). GLLoad() sekali di thread render sebelum dipakai.
#pragma once
#include <stdint.h>

typedef unsigned int  GLenum;
typedef unsigned int  GLuint;
typedef int           GLint;
typedef int           GLsizei;
typedef unsigned char GLboolean;
typedef float         GLfloat;
typedef unsigned int  GLbitfield;
typedef char          GLchar;
typedef unsigned char GLubyte;
typedef long          GLsizeiptr;
typedef long          GLintptr;

// ---- enum yang dipakai
#define GL_FALSE                         0
#define GL_TRUE                          1
#define GL_POINTS                        0x0000
#define GL_TRIANGLES                     0x0004
#define GL_TRIANGLE_STRIP                0x0005
#define GL_FLOAT                         0x1406
#define GL_HALF_FLOAT                    0x140B
#define GL_ONE                           1
#define GL_ZERO                          0
#define GL_SRC_ALPHA                     0x0302
#define GL_ONE_MINUS_SRC_ALPHA           0x0303
#define GL_ALWAYS                        0x0207
#define GL_LESS                          0x0201
#define GL_UNSIGNED_SHORT                0x1403
#define GL_FUNC_ADD                      0x8006
#define GL_STATIC_DRAW                   0x88E4
#define GL_NONE                          0
#define GL_DEPTH_BUFFER_BIT              0x00000100
#define GL_DEPTH_COMPONENT24             0x81A6
#define GL_DEPTH_ATTACHMENT              0x8D00
#define GL_STENCIL_ATTACHMENT            0x8D20
#define GL_TEXTURE_COMPARE_MODE          0x884C
#define GL_TEXTURE_COMPARE_FUNC          0x884D
#define GL_COMPARE_REF_TO_TEXTURE        0x884E
#define GL_LEQUAL                        0x0203
#define GL_NEAREST                       0x2600
#define GL_LINEAR                        0x2601
#define GL_LINEAR_MIPMAP_LINEAR          0x2703
#define GL_TEXTURE_2D                    0x0DE1
#define GL_TEXTURE_CUBE_MAP              0x8513
#define GL_TEXTURE_CUBE_MAP_POSITIVE_X   0x8515
#define GL_TEXTURE_MIN_FILTER            0x2801
#define GL_TEXTURE_MAG_FILTER            0x2800
#define GL_TEXTURE_WRAP_S                0x2802
#define GL_TEXTURE_WRAP_T                0x2803
#define GL_REPEAT                        0x2901
#define GL_CLAMP_TO_EDGE                 0x812F
#define GL_TEXTURE0                      0x84C0
#define GL_RGBA8                         0x8058
#define GL_RGBA16F                       0x881A
#define GL_COLOR_BUFFER_BIT              0x00004000
#define GL_FRAMEBUFFER                   0x8D40
#define GL_READ_FRAMEBUFFER              0x8CA8
#define GL_DRAW_FRAMEBUFFER              0x8CA9
#define GL_RENDERBUFFER                  0x8D41
#define GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT 0x8A34
#define GL_COLOR_ATTACHMENT0             0x8CE0
#define GL_COLOR_ATTACHMENT1             0x8CE1
#define GL_COLOR_ATTACHMENT2             0x8CE2
#define GL_COLOR_ATTACHMENT3             0x8CE3
#define GL_COLOR                         0x1800
#define GL_FRAMEBUFFER_COMPLETE          0x8CD5
#define GL_ARRAY_BUFFER                  0x8892
#define GL_ELEMENT_ARRAY_BUFFER          0x8893
#define GL_UNIFORM_BUFFER                0x8A11
#define GL_PIXEL_PACK_BUFFER             0x88EB
#define GL_PIXEL_UNPACK_BUFFER           0x88EC
#define GL_DYNAMIC_DRAW                  0x88E8
#define GL_VERTEX_SHADER                 0x8B31
#define GL_FRAGMENT_SHADER               0x8B30
#define GL_COMPILE_STATUS                0x8B81
#define GL_LINK_STATUS                   0x8B82
#define GL_MAX_DRAW_BUFFERS              0x8824
#define GL_DST_COLOR                     0x0306
#define GL_ONE_MINUS_DST_COLOR           0x0307
#define GL_VERSION                       0x1F02
#define GL_RENDERER                      0x1F01
#define GL_SHADING_LANGUAGE_VERSION      0x8B8C
// enable cap
#define GL_BLEND                         0x0BE2
#define GL_CULL_FACE                     0x0B44
#define GL_DEPTH_TEST                    0x0B71
#define GL_STENCIL_TEST                  0x0B90
#define GL_SCISSOR_TEST                  0x0C11
#define GL_DITHER                        0x0BD0
#define GL_POLYGON_OFFSET_FILL           0x8037
#define GL_SAMPLE_ALPHA_TO_COVERAGE      0x809E
#define GL_SAMPLE_COVERAGE               0x80A0
#define GL_RASTERIZER_DISCARD            0x8C89
// query
#define GL_VIEWPORT                      0x0BA2
#define GL_SCISSOR_BOX                   0x0C10
#define GL_MAX_TEXTURE_SIZE              0x0D33
#define GL_MAX_RENDERBUFFER_SIZE         0x84E8
#define GL_EXTENSIONS                    0x1F03
#define GL_CURRENT_PROGRAM               0x8B8D
#define GL_DRAW_FRAMEBUFFER_BINDING      0x8CA6
#define GL_READ_FRAMEBUFFER_BINDING      0x8CAA
#define GL_RENDERBUFFER_BINDING          0x8CA7
#define GL_VERTEX_ARRAY_BINDING          0x85B5
#define GL_ARRAY_BUFFER_BINDING          0x8894
#define GL_ELEMENT_ARRAY_BUFFER_BINDING  0x8895
#define GL_UNIFORM_BUFFER_BINDING        0x8A28
#define GL_PIXEL_PACK_BUFFER_BINDING     0x88ED
#define GL_PIXEL_UNPACK_BUFFER_BINDING   0x88EF
#define GL_ACTIVE_TEXTURE                0x84E0
#define GL_TEXTURE_BINDING_2D            0x8069
#define GL_TEXTURE_2D_ARRAY              0x8C1A
#define GL_TEXTURE_BINDING_2D_ARRAY      0x8C1D
#define GL_TEXTURE_BINDING_CUBE_MAP      0x8514
#define GL_SAMPLER_BINDING               0x8919
#define GL_BLEND_SRC_RGB                 0x80C9
#define GL_BLEND_DST_RGB                 0x80C8
#define GL_BLEND_SRC_ALPHA               0x80CB
#define GL_BLEND_DST_ALPHA               0x80CA
#define GL_BLEND_EQUATION_RGB            0x8009
#define GL_BLEND_EQUATION_ALPHA          0x883D
#define GL_BLEND_COLOR                   0x8005
#define GL_DEPTH_WRITEMASK               0x0B72
#define GL_DEPTH_FUNC                    0x0B74
#define GL_CULL_FACE_MODE                0x0B45
#define GL_FRONT_FACE                    0x0B46
#define GL_COLOR_WRITEMASK               0x0C23
#define GL_STENCIL_WRITEMASK             0x0B98
#define GL_STENCIL_BACK_WRITEMASK        0x8CA5
#define GL_POLYGON_OFFSET_FACTOR         0x8038
#define GL_POLYGON_OFFSET_UNITS          0x2A00
#define GL_FRONT                         0x0404
#define GL_BACK                          0x0405

#define GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE    0x8CD0
#define GL_FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE 0x8211
#define GL_FRAMEBUFFER_ATTACHMENT_DEPTH_SIZE     0x8216
#define GL_FRAMEBUFFER_ATTACHMENT_STENCIL_SIZE   0x8217
#define GL_DEPTH                         0x1801
#define GL_DEPTH_STENCIL_ATTACHMENT      0x821A
#define GL_DEPTH24_STENCIL8              0x88F0
#define GL_DEPTH32F_STENCIL8             0x8CAD
#define GL_DEPTH_COMPONENT16             0x81A5
#define GL_DEPTH_COMPONENT32F            0x8CAC
#define GL_RG16F                         0x822F
#define GL_R8                            0x8229
#define GL_TEXTURE_3D                    0x806F
#define GL_TEXTURE_WRAP_R                0x8072
#define GL_LINEAR_MIPMAP_NEAREST         0x2701
#define GL_UNSIGNED_BYTE                 0x1401
#define GL_RGBA                          0x1908
#define GL_INVALID_ENUM                  0x0500
#define GL_SYNC_GPU_COMMANDS_COMPLETE    0x9117
#define GL_ALREADY_SIGNALED              0x911A
#define GL_CONDITION_SATISFIED           0x911C
#define GL_MAP_READ_BIT                  0x0001
#define GL_STREAM_READ                   0x88E1
#define GL_TEXTURE_MAX_LEVEL             0x813D
#define GL_RGBA16F                       0x881A
#define GL_R11F_G11F_B10F                0x8C3A
#define GL_HALF_FLOAT                    0x140B
#define GL_RGB                           0x1907
#define GL_RGB8                          0x8051
#define GL_RGB565                        0x8D62
#define GL_TEXTURE_WIDTH                 0x1000
#define GL_TEXTURE_HEIGHT                0x1001
#define GL_TEXTURE_INTERNAL_FORMAT       0x1003
#define GL_TEXTURE_IMMUTABLE_FORMAT      0x912F
#define GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME 0x8CD1
#define GL_TEXTURE                       0x1702
#define GL_RGB10_A2                      0x8059
#define GL_R32F                          0x822E
#define GL_RG8                           0x822B
#define GL_RG                            0x8227
#define GL_UNPACK_ALIGNMENT              0x0CF5

#define IRIS_GL_FUNCS(X) \
    X(void,      glGetIntegerv,          (GLenum, GLint*)) \
    X(void,      glGetIntegeri_v,        (GLenum, GLuint, GLint*)) \
    X(void,      glGetFloatv,            (GLenum, GLfloat*)) \
    X(void,      glGetBooleanv,          (GLenum, GLboolean*)) \
    X(GLboolean, glIsEnabled,            (GLenum)) \
    X(void,      glEnable,               (GLenum)) \
    X(void,      glDisable,              (GLenum)) \
    X(GLenum,    glGetError,             (void)) \
    X(void,      glUseProgram,           (GLuint)) \
    X(void,      glBindFramebuffer,      (GLenum, GLuint)) \
    X(void,      glBindRenderbuffer,     (GLenum, GLuint)) \
    X(void,      glViewport,             (GLint, GLint, GLsizei, GLsizei)) \
    X(void,      glScissor,              (GLint, GLint, GLsizei, GLsizei)) \
    X(void,      glBlendFuncSeparate,    (GLenum, GLenum, GLenum, GLenum)) \
    X(void,      glBlendEquationSeparate,(GLenum, GLenum)) \
    X(void,      glBlendColor,           (GLfloat, GLfloat, GLfloat, GLfloat)) \
    X(void,      glDepthMask,            (GLboolean)) \
    X(void,      glDepthFunc,            (GLenum)) \
    X(void,      glCullFace,             (GLenum)) \
    X(void,      glFrontFace,            (GLenum)) \
    X(void,      glColorMask,            (GLboolean, GLboolean, GLboolean, GLboolean)) \
    X(void,      glStencilMaskSeparate,  (GLenum, GLuint)) \
    X(void,      glPolygonOffset,        (GLfloat, GLfloat)) \
    X(void,      glActiveTexture,        (GLenum)) \
    X(void,      glBindTexture,          (GLenum, GLuint)) \
    X(void,      glBindSampler,          (GLuint, GLuint)) \
    X(void,      glGenSamplers,          (GLsizei, GLuint*)) \
    X(void,      glSamplerParameteri,    (GLuint, GLenum, GLint)) \
    X(void,      glBindBuffer,           (GLenum, GLuint)) \
    X(void,      glBindBufferBase,       (GLenum, GLuint, GLuint)) \
    X(void,      glBindBufferRange,      (GLenum, GLuint, GLuint, GLintptr, GLsizeiptr)) \
    X(void,      glBindVertexArray,      (GLuint)) \
    X(void,      glGenVertexArrays,      (GLsizei, GLuint*)) \
    X(void,      glDeleteVertexArrays,   (GLsizei, const GLuint*)) \
    X(void,      glGenBuffers,           (GLsizei, GLuint*)) \
    X(void,      glDeleteBuffers,        (GLsizei, const GLuint*)) \
    X(void,      glBufferData,           (GLenum, GLsizeiptr, const void*, GLenum)) \
    X(void,      glBufferSubData,        (GLenum, GLintptr, GLsizeiptr, const void*)) \
    X(void,      glDrawArrays,           (GLenum, GLint, GLsizei)) \
    X(void,      glGenTextures,          (GLsizei, GLuint*)) \
    X(void,      glDeleteTextures,       (GLsizei, const GLuint*)) \
    X(void,      glTexStorage2D,         (GLenum, GLsizei, GLenum, GLsizei, GLsizei)) \
    X(void,      glTexStorage3D,         (GLenum, GLsizei, GLenum, GLsizei, GLsizei, GLsizei)) \
    X(void,      glTexParameteri,        (GLenum, GLenum, GLint)) \
    X(void,      glTexParameterf,        (GLenum, GLenum, GLfloat)) \
    X(const GLubyte*, glGetString,        (GLenum)) \
    X(void,      glGenFramebuffers,      (GLsizei, GLuint*)) \
    X(void,      glDeleteFramebuffers,   (GLsizei, const GLuint*)) \
    X(void,      glFramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) \
    X(void,      glFramebufferTextureLayer,(GLenum, GLenum, GLuint, GLint, GLint)) \
    X(GLenum,    glCheckFramebufferStatus,(GLenum)) \
    X(void,      glBlitFramebuffer,      (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum)) \
    X(GLuint,    glCreateShader,         (GLenum)) \
    X(void,      glShaderSource,         (GLuint, GLsizei, const GLchar* const*, const GLint*)) \
    X(void,      glCompileShader,        (GLuint)) \
    X(void,      glGetShaderiv,          (GLuint, GLenum, GLint*)) \
    X(void,      glGetShaderInfoLog,     (GLuint, GLsizei, GLsizei*, GLchar*)) \
    X(void,      glDeleteShader,         (GLuint)) \
    X(GLuint,    glCreateProgram,        (void)) \
    X(void,      glAttachShader,         (GLuint, GLuint)) \
    X(void,      glFinish,               (void)) \
    X(void,      glBindAttribLocation,   (GLuint, GLuint, const GLchar*)) \
    X(void,      glLinkProgram,          (GLuint)) \
    X(void,      glGetProgramiv,         (GLuint, GLenum, GLint*)) \
    X(void,      glGetProgramInfoLog,    (GLuint, GLsizei, GLsizei*, GLchar*)) \
    X(void,      glDeleteProgram,        (GLuint)) \
    X(GLint,     glGetUniformLocation,   (GLuint, const GLchar*)) \
    X(void,      glUniform1f,            (GLint, GLfloat)) \
    X(void,      glUniform1i,            (GLint, GLint)) \
    X(void,      glUniform2fv,           (GLint, GLsizei, const GLfloat*)) \
    X(void,      glUniform3fv,           (GLint, GLsizei, const GLfloat*)) \
    X(void,      glUniform4fv,           (GLint, GLsizei, const GLfloat*)) \
    X(void,      glUniformMatrix3fv,     (GLint, GLsizei, GLboolean, const GLfloat*)) \
    X(void,      glDrawElements,         (GLenum, GLsizei, GLenum, const void*)) \
    X(void,      glGenRenderbuffers,     (GLsizei, GLuint*)) \
    X(void,      glRenderbufferStorageMultisample, (GLenum, GLsizei, GLenum, GLsizei, GLsizei)) \
    X(void,      glFramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint)) \
    X(void,      glTexSubImage3D,        (GLenum, GLint, GLint, GLint, GLint, GLsizei, GLsizei, GLsizei, GLenum, GLenum, const void*)) \
    X(void,      glInvalidateFramebuffer, (GLenum, GLsizei, const GLenum*)) \
    X(void,      glDrawArraysInstanced,  (GLenum, GLint, GLsizei, GLsizei)) \
    X(void,      glDrawElementsInstanced,(GLenum, GLsizei, GLenum, const void*, GLsizei)) \
    X(void,      glVertexAttribPointer,  (GLuint, GLint, GLenum, GLboolean, GLsizei, const void*)) \
    X(void,      glVertexAttrib4f,       (GLuint, GLfloat, GLfloat, GLfloat, GLfloat)) \
    X(void,      glEnableVertexAttribArray, (GLuint)) \
    X(void,      glClear,                (GLbitfield)) \
    X(void,      glClearDepthf,          (GLfloat)) \
    X(void,      glDrawBuffers,          (GLsizei, const GLenum*)) \
    X(void,      glReadBuffer,           (GLenum)) \
    X(void,      glGetFramebufferAttachmentParameteriv, (GLenum, GLenum, GLenum, GLint*)) \
    X(void,      glUniformMatrix4fv,     (GLint, GLsizei, GLboolean, const GLfloat*)) \
    X(void,      glTexSubImage2D,        (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*)) \
    X(void,      glGenerateMipmap,       (GLenum)) \
    X(void,      glCopyTexSubImage2D,    (GLenum, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei)) \
    X(void,      glCopyImageSubData,     (GLuint, GLenum, GLint, GLint, GLint, GLint, GLuint, GLenum, GLint, GLint, GLint, GLint, GLsizei, GLsizei, GLsizei)) \
    X(void,      glReadPixels,           (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*)) \
    X(void*,     glFenceSync,            (GLenum, GLbitfield)) \
    X(GLenum,    glClientWaitSync,       (void*, GLbitfield, uint64_t)) \
    X(void,      glDeleteSync,           (void*)) \
    X(void*,     glMapBufferRange,       (GLenum, GLintptr, GLsizeiptr, GLbitfield)) \
    X(GLboolean, glUnmapBuffer,          (GLenum)) \
    X(void,      glTexImage2D,           (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*)) \
    X(void,      glGetTexLevelParameteriv, (GLenum, GLint, GLenum, GLint*)) \
    X(void,      glGetTexParameteriv,    (GLenum, GLenum, GLint*)) \
    X(void,      glClearBufferfv,        (GLenum, GLint, const GLfloat*)) \
    X(void,      glPixelStorei,          (GLenum, GLint))

namespace iris {

struct GLApi
{
#define IRIS_GL_DECL(r, n, a) r (*n) a;
    IRIS_GL_FUNCS(IRIS_GL_DECL)
#undef IRIS_GL_DECL
    void* (*eglGetCurrentContext)(void);
};
extern GLApi gl;

// muat semua fungsi (libGLESv3/v2 + libEGL). false = ada yang tidak ada (nama dicatat di log)
bool GLLoad();
bool GLReady();

} // namespace iris
