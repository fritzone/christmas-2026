// Minimal, self-contained OpenGL 4.6 core-profile loader.
// Deliberately does not include <GL/gl.h>: every type, enum and entry point the
// renderer uses is declared here, so there are no header version conflicts and
// no external loader library (glad/GLEW) is required.
#pragma once

#include <cstddef>
#include <cstdint>

// Our own calling-convention macro: using the name APIENTRY here would clash
// with the one <windows.h> defines, depending on include order.
#define CHR3D_APIENTRY __stdcall

using GLenum     = unsigned int;
using GLboolean  = unsigned char;
using GLbitfield = unsigned int;
using GLbyte     = signed char;
using GLubyte    = unsigned char;
using GLshort    = short;
using GLushort   = unsigned short;
using GLint      = int;
using GLuint     = unsigned int;
using GLsizei    = int;
using GLfloat    = float;
using GLdouble   = double;
using GLchar     = char;
using GLintptr   = std::ptrdiff_t;
using GLsizeiptr = std::ptrdiff_t;
using GLuint64   = std::uint64_t;

using GLDEBUGPROC = void(CHR3D_APIENTRY*)(GLenum source, GLenum type, GLuint id, GLenum severity,
                                    GLsizei length, const GLchar* message, const void* userParam);

// ---------------------------------------------------------------- enums ------
#define GL_FALSE                          0
#define GL_TRUE                           1
#define GL_NONE                           0
#define GL_ZERO                           0
#define GL_ONE                            1

#define GL_POINTS                         0x0000
#define GL_LINES                          0x0001
#define GL_TRIANGLES                      0x0004
#define GL_TRIANGLE_STRIP                 0x0005

#define GL_DEPTH_BUFFER_BIT               0x00000100
#define GL_STENCIL_BUFFER_BIT             0x00000400
#define GL_COLOR_BUFFER_BIT               0x00004000

#define GL_NEVER                          0x0200
#define GL_LESS                           0x0201
#define GL_EQUAL                          0x0202
#define GL_LEQUAL                         0x0203
#define GL_GREATER                        0x0204
#define GL_ALWAYS                         0x0207

#define GL_SRC_ALPHA                      0x0302
#define GL_ONE_MINUS_SRC_ALPHA            0x0303
#define GL_DST_ALPHA                      0x0304
#define GL_FUNC_ADD                       0x8006

#define GL_FRONT                          0x0404
#define GL_BACK                           0x0405
#define GL_FRONT_AND_BACK                 0x0408
#define GL_CW                             0x0900
#define GL_CCW                            0x0901

#define GL_CULL_FACE                      0x0B44
#define GL_DEPTH_TEST                     0x0B71
#define GL_BLEND                          0x0BE2
#define GL_SCISSOR_TEST                   0x0C11
#define GL_MULTISAMPLE                    0x809D
#define GL_POLYGON_OFFSET_FILL            0x8037
#define GL_FRAMEBUFFER_SRGB               0x8DB9
#define GL_DEPTH_CLAMP                    0x864F
#define GL_TEXTURE_CUBE_MAP_SEAMLESS      0x884F
#define GL_PROGRAM_POINT_SIZE             0x8642

#define GL_NO_ERROR                       0
#define GL_DONT_CARE                      0x1100
#define GL_VENDOR                         0x1F00
#define GL_RENDERER                       0x1F01
#define GL_VERSION                        0x1F02
#define GL_EXTENSIONS                     0x1F03
#define GL_SHADING_LANGUAGE_VERSION       0x8B8C
#define GL_MAX_SAMPLES                    0x8D57

#define GL_UNSIGNED_BYTE                  0x1401
#define GL_SHORT                          0x1402
#define GL_UNSIGNED_SHORT                 0x1403
#define GL_INT                            0x1404
#define GL_UNSIGNED_INT                   0x1405
#define GL_FLOAT                          0x1406

#define GL_RED                            0x1903
#define GL_RGB                            0x1907
#define GL_RGBA                           0x1908
#define GL_BGRA                           0x80E1
#define GL_DEPTH_COMPONENT                0x1902
#define GL_R8                             0x8229
#define GL_R16F                           0x822D
#define GL_R32F                           0x822E
#define GL_RG16F                          0x822F
#define GL_RGB16F                         0x881B
#define GL_RGBA16F                        0x881A
#define GL_RGBA8                          0x8058
#define GL_SRGB8_ALPHA8                   0x8C43
#define GL_R11F_G11F_B10F                 0x8C3A
#define GL_DEPTH_COMPONENT24              0x81A6
#define GL_DEPTH_COMPONENT32F             0x8CAC
#define GL_DEPTH24_STENCIL8               0x88F0

#define GL_TEXTURE_2D                     0x0DE1
#define GL_TEXTURE_2D_MULTISAMPLE         0x9100
#define GL_TEXTURE_MAG_FILTER             0x2800
#define GL_TEXTURE_MIN_FILTER             0x2801
#define GL_TEXTURE_WRAP_S                 0x2802
#define GL_TEXTURE_WRAP_T                 0x2803
#define GL_TEXTURE_WRAP_R                 0x8072
#define GL_TEXTURE_BORDER_COLOR           0x1004
#define GL_TEXTURE_COMPARE_MODE           0x884C
#define GL_TEXTURE_COMPARE_FUNC           0x884D
#define GL_COMPARE_REF_TO_TEXTURE         0x884E
#define GL_TEXTURE_MAX_LEVEL              0x813D
#define GL_TEXTURE_BASE_LEVEL             0x813C
#define GL_NEAREST                        0x2600
#define GL_LINEAR                         0x2601
#define GL_NEAREST_MIPMAP_NEAREST         0x2700
#define GL_LINEAR_MIPMAP_NEAREST          0x2701
#define GL_LINEAR_MIPMAP_LINEAR           0x2703
#define GL_CLAMP_TO_EDGE                  0x812F
#define GL_CLAMP_TO_BORDER                0x812D
#define GL_REPEAT                         0x2901
#define GL_TEXTURE0                       0x84C0

#define GL_ARRAY_BUFFER                   0x8892
#define GL_ELEMENT_ARRAY_BUFFER           0x8893
#define GL_UNIFORM_BUFFER                 0x8A11
#define GL_SHADER_STORAGE_BUFFER          0x90D2
#define GL_STREAM_DRAW                    0x88E0
#define GL_STATIC_DRAW                    0x88E4
#define GL_DYNAMIC_DRAW                   0x88E8
#define GL_MAP_READ_BIT                   0x0001
#define GL_MAP_WRITE_BIT                  0x0002
#define GL_MAP_INVALIDATE_BUFFER_BIT      0x0008

#define GL_FRAGMENT_SHADER                0x8B30
#define GL_VERTEX_SHADER                  0x8B31
#define GL_GEOMETRY_SHADER                0x8DD9
#define GL_COMPUTE_SHADER                 0x91B9
#define GL_COMPILE_STATUS                 0x8B81
#define GL_LINK_STATUS                    0x8B82
#define GL_INFO_LOG_LENGTH                0x8B84

#define GL_FRAMEBUFFER                    0x8D40
#define GL_READ_FRAMEBUFFER               0x8CA8
#define GL_DRAW_FRAMEBUFFER               0x8CA9
#define GL_RENDERBUFFER                   0x8D41
#define GL_COLOR_ATTACHMENT0              0x8CE0
#define GL_DEPTH_ATTACHMENT               0x8D00
#define GL_DEPTH_STENCIL_ATTACHMENT       0x821A
#define GL_FRAMEBUFFER_COMPLETE           0x8CD5

#define GL_VERTEX_ATTRIB_ARRAY_BARRIER_BIT 0x00000001
#define GL_SHADER_STORAGE_BARRIER_BIT      0x00002000
#define GL_TEXTURE_FETCH_BARRIER_BIT       0x00000008
#define GL_ALL_BARRIER_BITS                0xFFFFFFFF

#define GL_DEBUG_OUTPUT                   0x92E0
#define GL_DEBUG_OUTPUT_SYNCHRONOUS       0x8242
#define GL_DEBUG_SEVERITY_HIGH            0x9146
#define GL_DEBUG_SEVERITY_MEDIUM          0x9147
#define GL_DEBUG_SEVERITY_LOW             0x9148
#define GL_DEBUG_SEVERITY_NOTIFICATION    0x826B

#define GL_PACK_ALIGNMENT                 0x0D05
#define GL_UNPACK_ALIGNMENT               0x0CF5

// ------------------------------------------------------------ entry points ---
// ret, name, (args): one list drives the typedefs, the storage and the loader.
#define CHR3D_GL_FUNCTIONS(X)                                                                     \
    X(void,          glClear,                      (GLbitfield mask))                             \
    X(void,          glClearColor,                 (GLfloat r, GLfloat g, GLfloat b, GLfloat a))  \
    X(void,          glClearDepth,                 (GLdouble d))                                  \
    X(void,          glEnable,                     (GLenum cap))                                  \
    X(void,          glDisable,                    (GLenum cap))                                  \
    X(void,          glDepthFunc,                  (GLenum func))                                 \
    X(void,          glDepthMask,                  (GLboolean flag))                              \
    X(void,          glColorMask,                  (GLboolean, GLboolean, GLboolean, GLboolean))  \
    X(void,          glBlendFunc,                  (GLenum s, GLenum d))                          \
    X(void,          glBlendFuncSeparate,          (GLenum, GLenum, GLenum, GLenum))              \
    X(void,          glBlendEquation,              (GLenum mode))                                 \
    X(void,          glCullFace,                   (GLenum mode))                                 \
    X(void,          glFrontFace,                  (GLenum mode))                                 \
    X(void,          glPolygonOffset,              (GLfloat factor, GLfloat units))               \
    X(void,          glViewport,                   (GLint x, GLint y, GLsizei w, GLsizei h))      \
    X(void,          glScissor,                    (GLint x, GLint y, GLsizei w, GLsizei h))      \
    X(void,          glDrawArrays,                 (GLenum mode, GLint first, GLsizei count))     \
    X(void,          glDrawElements,               (GLenum, GLsizei, GLenum, const void*))        \
    X(void,          glDrawArraysInstanced,        (GLenum, GLint, GLsizei, GLsizei))             \
    X(void,          glDrawElementsInstanced,      (GLenum, GLsizei, GLenum, const void*, GLsizei))\
    X(GLenum,        glGetError,                   (void))                                        \
    X(const GLubyte*,glGetString,                  (GLenum name))                                 \
    X(void,          glGetIntegerv,                (GLenum pname, GLint* data))                   \
    X(void,          glGetFloatv,                  (GLenum pname, GLfloat* data))                 \
    X(void,          glPixelStorei,                (GLenum pname, GLint param))                   \
    X(void,          glReadPixels,                 (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*)) \
    X(void,          glReadBuffer,                 (GLenum src))                                  \
    X(void,          glFinish,                     (void))                                        \
    X(void,          glFlush,                      (void))                                        \
    X(void,          glGenTextures,                (GLsizei n, GLuint* t))                        \
    X(void,          glDeleteTextures,             (GLsizei n, const GLuint* t))                  \
    X(void,          glBindTexture,                (GLenum target, GLuint texture))               \
    X(void,          glActiveTexture,              (GLenum texture))                              \
    X(void,          glTexImage2D,                 (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*)) \
    X(void,          glTexImage2DMultisample,      (GLenum, GLsizei, GLenum, GLsizei, GLsizei, GLboolean)) \
    X(void,          glTexStorage2D,               (GLenum, GLsizei, GLenum, GLsizei, GLsizei))   \
    X(void,          glTexParameteri,              (GLenum, GLenum, GLint))                       \
    X(void,          glTexParameterf,              (GLenum, GLenum, GLfloat))                     \
    X(void,          glTexParameterfv,             (GLenum, GLenum, const GLfloat*))              \
    X(void,          glGenerateMipmap,             (GLenum target))                               \
    X(void,          glGenBuffers,                 (GLsizei n, GLuint* b))                        \
    X(void,          glDeleteBuffers,              (GLsizei n, const GLuint* b))                  \
    X(void,          glBindBuffer,                 (GLenum target, GLuint buffer))                \
    X(void,          glBindBufferBase,             (GLenum, GLuint, GLuint))                      \
    X(void,          glBufferData,                 (GLenum, GLsizeiptr, const void*, GLenum))     \
    X(void,          glBufferSubData,              (GLenum, GLintptr, GLsizeiptr, const void*))   \
    X(void*,         glMapBufferRange,             (GLenum, GLintptr, GLsizeiptr, GLbitfield))    \
    X(GLboolean,     glUnmapBuffer,                (GLenum target))                               \
    X(void,          glGenVertexArrays,            (GLsizei n, GLuint* a))                        \
    X(void,          glDeleteVertexArrays,         (GLsizei n, const GLuint* a))                  \
    X(void,          glBindVertexArray,            (GLuint array))                                \
    X(void,          glEnableVertexAttribArray,    (GLuint index))                                \
    X(void,          glVertexAttribPointer,        (GLuint, GLint, GLenum, GLboolean, GLsizei, const void*)) \
    X(void,          glVertexAttribIPointer,       (GLuint, GLint, GLenum, GLsizei, const void*)) \
    X(void,          glVertexAttribDivisor,        (GLuint index, GLuint divisor))                \
    X(GLuint,        glCreateShader,               (GLenum type))                                 \
    X(void,          glDeleteShader,               (GLuint shader))                               \
    X(void,          glShaderSource,               (GLuint, GLsizei, const GLchar* const*, const GLint*)) \
    X(void,          glCompileShader,              (GLuint shader))                               \
    X(void,          glGetShaderiv,                (GLuint, GLenum, GLint*))                      \
    X(void,          glGetShaderInfoLog,           (GLuint, GLsizei, GLsizei*, GLchar*))          \
    X(GLuint,        glCreateProgram,              (void))                                        \
    X(void,          glDeleteProgram,              (GLuint program))                              \
    X(void,          glAttachShader,               (GLuint, GLuint))                              \
    X(void,          glLinkProgram,                (GLuint program))                              \
    X(void,          glGetProgramiv,               (GLuint, GLenum, GLint*))                      \
    X(void,          glGetProgramInfoLog,          (GLuint, GLsizei, GLsizei*, GLchar*))          \
    X(void,          glUseProgram,                 (GLuint program))                              \
    X(GLint,         glGetUniformLocation,         (GLuint, const GLchar*))                       \
    X(void,          glUniform1i,                  (GLint, GLint))                                \
    X(void,          glUniform1ui,                 (GLint, GLuint))                               \
    X(void,          glUniform1f,                  (GLint, GLfloat))                              \
    X(void,          glUniform2f,                  (GLint, GLfloat, GLfloat))                     \
    X(void,          glUniform3f,                  (GLint, GLfloat, GLfloat, GLfloat))            \
    X(void,          glUniform4f,                  (GLint, GLfloat, GLfloat, GLfloat, GLfloat))   \
    X(void,          glUniform2i,                  (GLint, GLint, GLint))                         \
    X(void,          glUniform3i,                  (GLint, GLint, GLint, GLint))                  \
    X(void,          glUniform1fv,                 (GLint, GLsizei, const GLfloat*))              \
    X(void,          glUniform3fv,                 (GLint, GLsizei, const GLfloat*))              \
    X(void,          glUniform4fv,                 (GLint, GLsizei, const GLfloat*))              \
    X(void,          glUniformMatrix3fv,           (GLint, GLsizei, GLboolean, const GLfloat*))   \
    X(void,          glUniformMatrix4fv,           (GLint, GLsizei, GLboolean, const GLfloat*))   \
    X(void,          glGenFramebuffers,            (GLsizei n, GLuint* f))                        \
    X(void,          glDeleteFramebuffers,         (GLsizei n, const GLuint* f))                  \
    X(void,          glBindFramebuffer,            (GLenum target, GLuint fb))                    \
    X(void,          glFramebufferTexture2D,       (GLenum, GLenum, GLenum, GLuint, GLint))       \
    X(void,          glFramebufferTexture,         (GLenum, GLenum, GLuint, GLint))               \
    X(void,          glGenRenderbuffers,           (GLsizei n, GLuint* r))                        \
    X(void,          glDeleteRenderbuffers,        (GLsizei n, const GLuint* r))                  \
    X(void,          glBindRenderbuffer,           (GLenum target, GLuint rb))                    \
    X(void,          glRenderbufferStorage,        (GLenum, GLenum, GLsizei, GLsizei))            \
    X(void,          glRenderbufferStorageMultisample,(GLenum, GLsizei, GLenum, GLsizei, GLsizei))\
    X(void,          glFramebufferRenderbuffer,    (GLenum, GLenum, GLenum, GLuint))              \
    X(GLenum,        glCheckFramebufferStatus,     (GLenum target))                               \
    X(void,          glBlitFramebuffer,            (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum)) \
    X(void,          glDrawBuffer,                 (GLenum buf))                                  \
    X(void,          glDrawBuffers,                (GLsizei n, const GLenum* bufs))               \
    X(void,          glClearBufferfv,              (GLenum, GLint, const GLfloat*))               \
    X(void,          glClearBufferuiv,             (GLenum, GLint, const GLuint*))                \
    X(void,          glDispatchCompute,            (GLuint, GLuint, GLuint))                      \
    X(void,          glMemoryBarrier,              (GLbitfield barriers))                         \
    X(void,          glDebugMessageCallback,       (GLDEBUGPROC, const void*))                    \
    X(void,          glDebugMessageControl,        (GLenum, GLenum, GLenum, GLsizei, const GLuint*, GLboolean))

#define CHR3D_GL_DECLARE(ret, name, args) \
    using PFN_##name = ret(CHR3D_APIENTRY*) args; extern PFN_##name name;
CHR3D_GL_FUNCTIONS(CHR3D_GL_DECLARE)
#undef CHR3D_GL_DECLARE

namespace gl {
// Resolves every entry point above; returns how many could not be found
// (0 on a healthy 4.6 context).
int loadFunctions();
// Installs the KHR_debug callback when the driver exposes one.
void enableDebugOutput();
const char* errorString(GLenum err);
}  // namespace gl
