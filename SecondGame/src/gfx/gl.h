#pragma once
// Deep Current's own OpenGL 4.3 core loader. Every entry point is a function pointer
// resolved at startup through glfwGetProcAddress (which falls back to opengl32.dll
// for the GL 1.1 functions). No glad/glew/gl3w.
#include <cstddef>
#include <cstdint>

#if defined(_WIN32)
#define DC_APIENTRY __stdcall
#else
#define DC_APIENTRY
#endif

typedef unsigned int GLenum;
typedef unsigned char GLboolean;
typedef unsigned int GLbitfield;
typedef void GLvoid;
typedef int GLint;
typedef unsigned int GLuint;
typedef int GLsizei;
typedef float GLfloat;
typedef double GLdouble;
typedef char GLchar;
typedef unsigned char GLubyte;
typedef std::ptrdiff_t GLintptr;
typedef std::ptrdiff_t GLsizeiptr;
typedef uint64_t GLuint64;
typedef struct __GLsync* GLsync;
typedef void(DC_APIENTRY* GLDEBUGPROC)(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length,
                                        const GLchar* message, const void* userParam);

// ---- constants ----
#define GL_FALSE 0
#define GL_TRUE 1
#define GL_NONE 0
#define GL_ZERO 0
#define GL_ONE 1
#define GL_POINTS 0x0000
#define GL_LINES 0x0001
#define GL_LINE_STRIP 0x0003
#define GL_TRIANGLES 0x0004
#define GL_TRIANGLE_STRIP 0x0005
#define GL_DEPTH_BUFFER_BIT 0x00000100
#define GL_STENCIL_BUFFER_BIT 0x00000400
#define GL_COLOR_BUFFER_BIT 0x00004000
#define GL_NEVER 0x0200
#define GL_LESS 0x0201
#define GL_EQUAL 0x0202
#define GL_LEQUAL 0x0203
#define GL_GREATER 0x0204
#define GL_GEQUAL 0x0206
#define GL_ALWAYS 0x0207
#define GL_SRC_COLOR 0x0300
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_DST_ALPHA 0x0304
#define GL_FRONT 0x0404
#define GL_BACK 0x0405
#define GL_FRONT_AND_BACK 0x0408
#define GL_CULL_FACE 0x0B44
#define GL_DEPTH_TEST 0x0B71
#define GL_BLEND 0x0BE2
#define GL_SCISSOR_TEST 0x0C11
#define GL_UNPACK_ALIGNMENT 0x0CF5
#define GL_PACK_ALIGNMENT 0x0D05
#define GL_TEXTURE_2D 0x0DE1
#define GL_CW 0x0900
#define GL_CCW 0x0901
#define GL_LINE 0x1B01
#define GL_FILL 0x1B02
#define GL_BYTE 0x1400
#define GL_UNSIGNED_BYTE 0x1401
#define GL_SHORT 0x1402
#define GL_UNSIGNED_SHORT 0x1403
#define GL_INT 0x1404
#define GL_UNSIGNED_INT 0x1405
#define GL_FLOAT 0x1406
#define GL_HALF_FLOAT 0x140B
#define GL_DEPTH_COMPONENT 0x1902
#define GL_RED 0x1903
#define GL_RGB 0x1907
#define GL_RGBA 0x1908
#define GL_VENDOR 0x1F00
#define GL_RENDERER 0x1F01
#define GL_VERSION 0x1F02
#define GL_NEAREST 0x2600
#define GL_LINEAR 0x2601
#define GL_NEAREST_MIPMAP_NEAREST 0x2700
#define GL_LINEAR_MIPMAP_NEAREST 0x2701
#define GL_NEAREST_MIPMAP_LINEAR 0x2702
#define GL_LINEAR_MIPMAP_LINEAR 0x2703
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_REPEAT 0x2901
#define GL_POLYGON_OFFSET_FILL 0x8037
#define GL_RGB8 0x8051
#define GL_RGBA8 0x8058
#define GL_TEXTURE_WRAP_R 0x8072
#define GL_TEXTURE_3D 0x806F
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_TEXTURE_BASE_LEVEL 0x813C
#define GL_TEXTURE_MAX_LEVEL 0x813D
#define GL_DEPTH_COMPONENT16 0x81A5
#define GL_DEPTH_COMPONENT24 0x81A6
#define GL_DEPTH_COMPONENT32 0x81A7
#define GL_RG 0x8227
#define GL_R8 0x8229
#define GL_RG8 0x822B
#define GL_R16F 0x822D
#define GL_R32F 0x822E
#define GL_RG16F 0x822F
#define GL_RG32F 0x8230
#define GL_R32UI 0x8236
#define GL_TEXTURE0 0x84C0
#define GL_TEXTURE_MAX_ANISOTROPY 0x84FE
#define GL_TEXTURE_CUBE_MAP 0x8513
#define GL_TEXTURE_CUBE_MAP_POSITIVE_X 0x8515
#define GL_TEXTURE_CUBE_MAP_SEAMLESS 0x884F
#define GL_TEXTURE_COMPARE_MODE 0x884C
#define GL_TEXTURE_COMPARE_FUNC 0x884D
#define GL_COMPARE_REF_TO_TEXTURE 0x884E
#define GL_RGBA32F 0x8814
#define GL_RGB32F 0x8815
#define GL_RGBA16F 0x881A
#define GL_RGB16F 0x881B
#define GL_ARRAY_BUFFER 0x8892
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#define GL_STREAM_DRAW 0x88E0
#define GL_STATIC_DRAW 0x88E4
#define GL_DYNAMIC_DRAW 0x88E8
#define GL_DEPTH24_STENCIL8 0x88F0
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER 0x8B31
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_INFO_LOG_LENGTH 0x8B84
#define GL_TEXTURE_2D_ARRAY 0x8C1A
#define GL_R11F_G11F_B10F 0x8C3A
#define GL_SRGB8_ALPHA8 0x8C43
#define GL_DEPTH_COMPONENT32F 0x8CAC
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_COLOR_ATTACHMENT1 0x8CE1
#define GL_VIEWPORT 0x0BA2
#define GL_COLOR 0x1800
#define GL_DEPTH_ATTACHMENT 0x8D00
#define GL_FRAMEBUFFER 0x8D40
#define GL_RENDERBUFFER 0x8D41
#define GL_FRAMEBUFFER_BINDING 0x8CA6
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#define GL_RENDERBUFFER 0x8D41
#define GL_UNIFORM_BUFFER 0x8A11
#define GL_SHADER_STORAGE_BUFFER 0x90D2
#define GL_COMPUTE_SHADER 0x91B9
#define GL_DEBUG_OUTPUT 0x92E0
#define GL_DEBUG_OUTPUT_SYNCHRONOUS 0x8242
#define GL_DEBUG_SEVERITY_HIGH 0x9146
#define GL_DEBUG_SEVERITY_MEDIUM 0x9147
#define GL_DEBUG_SEVERITY_LOW 0x9148
#define GL_DEBUG_SEVERITY_NOTIFICATION 0x826B
#define GL_DONT_CARE 0x1100
#define GL_SHADER_STORAGE_BARRIER_BIT 0x00002000
#define GL_SHADER_IMAGE_ACCESS_BARRIER_BIT 0x00000020
#define GL_VERTEX_ATTRIB_ARRAY_BARRIER_BIT 0x00000001
#define GL_TEXTURE_FETCH_BARRIER_BIT 0x00000008
#define GL_ALL_BARRIER_BITS 0xFFFFFFFF
#define GL_READ_ONLY 0x88B8
#define GL_WRITE_ONLY 0x88B9
#define GL_READ_WRITE 0x88BA
#define GL_MAP_WRITE_BIT 0x0002
#define GL_MAP_INVALIDATE_BUFFER_BIT 0x0008
#define GL_FUNC_ADD 0x8006
#define GL_MAX 0x8008
#define GL_PROGRAM_POINT_SIZE 0x8642
#define GL_NUM_EXTENSIONS 0x821D
#define GL_MAJOR_VERSION 0x821B
#define GL_MINOR_VERSION 0x821C
#define GL_TEXTURE_SWIZZLE_A 0x8E45
#define GL_GPU_MEMORY_INFO 0x9049

// ---- entry points: X(return, name, (params)) ----
#define DC_GL_FUNCS(X)                                                                                              \
    X(void, glClear, (GLbitfield))                                                                                  \
    X(void, glClearColor, (GLfloat, GLfloat, GLfloat, GLfloat))                                                     \
    X(void, glClearDepth, (GLdouble))                                                                               \
    X(void, glViewport, (GLint, GLint, GLsizei, GLsizei))                                                           \
    X(void, glScissor, (GLint, GLint, GLsizei, GLsizei))                                                            \
    X(void, glEnable, (GLenum))                                                                                     \
    X(void, glDisable, (GLenum))                                                                                    \
    X(void, glCullFace, (GLenum))                                                                                   \
    X(void, glFrontFace, (GLenum))                                                                                  \
    X(void, glDepthMask, (GLboolean))                                                                               \
    X(void, glDepthFunc, (GLenum))                                                                                  \
    X(void, glColorMask, (GLboolean, GLboolean, GLboolean, GLboolean))                                              \
    X(void, glBlendFunc, (GLenum, GLenum))                                                                          \
    X(void, glBlendFuncSeparate, (GLenum, GLenum, GLenum, GLenum))                                                  \
    X(void, glBlendEquation, (GLenum))                                                                              \
    X(void, glPolygonMode, (GLenum, GLenum))                                                                        \
    X(void, glPolygonOffset, (GLfloat, GLfloat))                                                                    \
    X(void, glLineWidth, (GLfloat))                                                                                 \
    X(void, glPixelStorei, (GLenum, GLint))                                                                         \
    X(void, glReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*))                                  \
    X(void, glFinish, (void))                                                                                       \
    X(void, glFlush, (void))                                                                                        \
    X(GLenum, glGetError, (void))                                                                                   \
    X(void, glGetIntegerv, (GLenum, GLint*))                                                                        \
    X(void, glGetFloatv, (GLenum, GLfloat*))                                                                        \
    X(const GLubyte*, glGetString, (GLenum))                                                                        \
    X(const GLubyte*, glGetStringi, (GLenum, GLuint))                                                               \
    X(void, glDrawArrays, (GLenum, GLint, GLsizei))                                                                 \
    X(void, glDrawElements, (GLenum, GLsizei, GLenum, const void*))                                                 \
    X(void, glDrawArraysInstanced, (GLenum, GLint, GLsizei, GLsizei))                                               \
    X(void, glDrawElementsInstanced, (GLenum, GLsizei, GLenum, const void*, GLsizei))                               \
    X(void, glDrawElementsBaseVertex, (GLenum, GLsizei, GLenum, const void*, GLint))                                \
    X(void, glGenTextures, (GLsizei, GLuint*))                                                                      \
    X(void, glDeleteTextures, (GLsizei, const GLuint*))                                                             \
    X(void, glBindTexture, (GLenum, GLuint))                                                                        \
    X(void, glActiveTexture, (GLenum))                                                                              \
    X(void, glTexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*))             \
    X(void, glTexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*))          \
    X(void, glTexImage3D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*))    \
    X(void, glTexSubImage3D,                                                                                        \
      (GLenum, GLint, GLint, GLint, GLint, GLsizei, GLsizei, GLsizei, GLenum, GLenum, const void*))                 \
    X(void, glTexStorage2D, (GLenum, GLsizei, GLenum, GLsizei, GLsizei))                                            \
    X(void, glTexStorage3D, (GLenum, GLsizei, GLenum, GLsizei, GLsizei, GLsizei))                                   \
    X(void, glTexParameteri, (GLenum, GLenum, GLint))                                                               \
    X(void, glTexParameterf, (GLenum, GLenum, GLfloat))                                                             \
    X(void, glTexParameterfv, (GLenum, GLenum, const GLfloat*))                                                     \
    X(void, glGenerateMipmap, (GLenum))                                                                             \
    X(void, glBindImageTexture, (GLuint, GLuint, GLint, GLboolean, GLint, GLenum, GLenum))                          \
    X(void, glGenBuffers, (GLsizei, GLuint*))                                                                       \
    X(void, glDeleteBuffers, (GLsizei, const GLuint*))                                                              \
    X(void, glBindBuffer, (GLenum, GLuint))                                                                         \
    X(void, glBufferData, (GLenum, GLsizeiptr, const void*, GLenum))                                                \
    X(void, glBufferSubData, (GLenum, GLintptr, GLsizeiptr, const void*))                                           \
    X(void, glBindBufferBase, (GLenum, GLuint, GLuint))                                                             \
    X(void, glBindBufferRange, (GLenum, GLuint, GLuint, GLintptr, GLsizeiptr))                                      \
    X(void*, glMapBufferRange, (GLenum, GLintptr, GLsizeiptr, GLbitfield))                                          \
    X(GLboolean, glUnmapBuffer, (GLenum))                                                                           \
    X(void, glGenVertexArrays, (GLsizei, GLuint*))                                                                  \
    X(void, glDeleteVertexArrays, (GLsizei, const GLuint*))                                                         \
    X(void, glBindVertexArray, (GLuint))                                                                            \
    X(void, glEnableVertexAttribArray, (GLuint))                                                                    \
    X(void, glDisableVertexAttribArray, (GLuint))                                                                   \
    X(void, glVertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void*))                        \
    X(void, glVertexAttribIPointer, (GLuint, GLint, GLenum, GLsizei, const void*))                                  \
    X(void, glVertexAttribDivisor, (GLuint, GLuint))                                                                \
    X(void, glVertexAttrib4f, (GLuint, GLfloat, GLfloat, GLfloat, GLfloat))                                         \
    X(GLuint, glCreateShader, (GLenum))                                                                             \
    X(void, glShaderSource, (GLuint, GLsizei, const GLchar* const*, const GLint*))                                  \
    X(void, glCompileShader, (GLuint))                                                                              \
    X(void, glGetShaderiv, (GLuint, GLenum, GLint*))                                                                \
    X(void, glGetShaderInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*))                                               \
    X(void, glDeleteShader, (GLuint))                                                                               \
    X(GLuint, glCreateProgram, (void))                                                                              \
    X(void, glAttachShader, (GLuint, GLuint))                                                                       \
    X(void, glLinkProgram, (GLuint))                                                                                \
    X(void, glGetProgramiv, (GLuint, GLenum, GLint*))                                                               \
    X(void, glGetProgramInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*))                                              \
    X(void, glDeleteProgram, (GLuint))                                                                              \
    X(void, glUseProgram, (GLuint))                                                                                 \
    X(GLint, glGetUniformLocation, (GLuint, const GLchar*))                                                         \
    X(GLuint, glGetUniformBlockIndex, (GLuint, const GLchar*))                                                      \
    X(void, glUniformBlockBinding, (GLuint, GLuint, GLuint))                                                        \
    X(void, glUniform1i, (GLint, GLint))                                                                            \
    X(void, glUniform1f, (GLint, GLfloat))                                                                          \
    X(void, glUniform2f, (GLint, GLfloat, GLfloat))                                                                 \
    X(void, glUniform3f, (GLint, GLfloat, GLfloat, GLfloat))                                                        \
    X(void, glUniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat))                                               \
    X(void, glUniform1iv, (GLint, GLsizei, const GLint*))                                                           \
    X(void, glUniform1fv, (GLint, GLsizei, const GLfloat*))                                                         \
    X(void, glUniform2fv, (GLint, GLsizei, const GLfloat*))                                                         \
    X(void, glUniform3fv, (GLint, GLsizei, const GLfloat*))                                                         \
    X(void, glUniform4fv, (GLint, GLsizei, const GLfloat*))                                                         \
    X(void, glUniformMatrix3fv, (GLint, GLsizei, GLboolean, const GLfloat*))                                        \
    X(void, glUniformMatrix4fv, (GLint, GLsizei, GLboolean, const GLfloat*))                                        \
    X(void, glDispatchCompute, (GLuint, GLuint, GLuint))                                                            \
    X(void, glMemoryBarrier, (GLbitfield))                                                                          \
    X(void, glGenFramebuffers, (GLsizei, GLuint*))                                                                  \
    X(void, glDeleteFramebuffers, (GLsizei, const GLuint*))                                                         \
    X(void, glBindFramebuffer, (GLenum, GLuint))                                                                    \
    X(void, glFramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint))                                        \
    X(void, glFramebufferTextureLayer, (GLenum, GLenum, GLuint, GLint, GLint))                                      \
    X(GLenum, glCheckFramebufferStatus, (GLenum))                                                                   \
    X(void, glDrawBuffers, (GLsizei, const GLenum*))                                                                \
    X(void, glBlitFramebuffer, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum))        \
    X(void, glGenRenderbuffers, (GLsizei, GLuint*)) \
    X(void, glDeleteRenderbuffers, (GLsizei, const GLuint*)) \
    X(void, glBindRenderbuffer, (GLenum, GLuint)) \
    X(void, glRenderbufferStorageMultisample, (GLenum, GLsizei, GLenum, GLsizei, GLsizei)) \
    X(void, glFramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint)) \
    X(void, glClearBufferfv, (GLenum, GLint, const GLfloat*))                                                       \
    X(void, glDebugMessageCallback, (GLDEBUGPROC, const void*))                                                     \
    X(void, glDebugMessageControl, (GLenum, GLenum, GLenum, GLsizei, const GLuint*, GLboolean))

#define DC_GL_DECLARE(ret, name, params)                    \
    typedef ret(DC_APIENTRY* PFN_##name) params;            \
    extern PFN_##name name;
DC_GL_FUNCS(DC_GL_DECLARE)
#undef DC_GL_DECLARE

namespace gl {
// Loads every entry point. Returns false (and logs which) if any is missing.
bool load();
// Installs a debug-output callback that logs GL errors/warnings (needs a debug context to be verbose).
void enableDebugOutput();
// Logs and clears any pending glGetError() codes; `where` names the call site.
void checkError(const char* where);
}  // namespace gl
