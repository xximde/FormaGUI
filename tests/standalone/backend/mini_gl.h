/* Minimal GL 3.3 declarations for the standalone Nuklear SDL3 backend test
 * (P0 section 4.2). Exactly the function/constant/type surface used by
 * nuklear_sdl3_gl3.h — no FormaGUI include paths, no bundled glad. Bare
 * gl* identifiers resolve to local function pointers loaded through
 * SDL_GL_GetProcAddress, so the backend compiles against this header the
 * same way it compiles against any GL loader. */
#ifndef NK_STANDALONE_MINI_GL_H
#define NK_STANDALONE_MINI_GL_H

#include <stddef.h>
#include <string.h>

#if defined(_WIN32)
#define NK_GL_APIENTRY __stdcall
#else
#define NK_GL_APIENTRY
#endif

typedef unsigned int GLenum;
typedef unsigned int GLuint;
typedef int GLint;
typedef int GLsizei;
typedef unsigned char GLboolean;
typedef unsigned char GLubyte;
typedef char GLchar;
typedef float GLfloat;
typedef ptrdiff_t GLsizeiptr;
typedef ptrdiff_t GLintptr;
typedef unsigned int GLbitfield;
typedef unsigned long long GLuint64;
typedef struct __GLsync *GLsync;

#define GL_FALSE 0
#define GL_TRUE 1
#define GL_NO_ERROR 0

#define GL_DEPTH_TEST 0x0B71
#define GL_CULL_FACE 0x0B44
#define GL_BLEND 0x0BE2
#define GL_SCISSOR_TEST 0x0C11
#define GL_TEXTURE_2D 0x0DE1
#define GL_TEXTURE0 0x84C0
#define GL_TEXTURE1 0x84C1
#define GL_ACTIVE_TEXTURE 0x84E0
#define GL_ARRAY_BUFFER 0x8892
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#define GL_STREAM_DRAW 0x88E0
#define GL_VERTEX_ARRAY_BINDING 0x85B5
#define GL_TEXTURE_BINDING_2D 0x8069
#define GL_ARRAY_BUFFER_BINDING 0x8894
#define GL_SCISSOR_BOX 0x0C10
#define GL_VIEWPORT 0x0BA2
#define GL_CURRENT_PROGRAM 0x8B8D
#define GL_MAX_TEXTURE_SIZE 0x0D33
#define GL_VERTEX_SHADER 0x8B31
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_FLOAT 0x1406
#define GL_UNSIGNED_BYTE 0x1401
#define GL_UNSIGNED_SHORT 0x1403
#define GL_UNSIGNED_INT 0x1405
#define GL_HALF_FLOAT 0x140B
#define GL_TRIANGLES 0x0004
#define GL_TRIANGLE_STRIP 0x0005
#define GL_ONE 1
#define GL_ZERO 0
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_FUNC_ADD 0x8006
#define GL_BLEND_EQUATION_RGB 0x8009
#define GL_BLEND_EQUATION_ALPHA 0x883D
#define GL_BLEND_SRC_RGB 0x80C9
#define GL_BLEND_DST_RGB 0x80C8
#define GL_BLEND_SRC_ALPHA 0x80CB
#define GL_BLEND_DST_ALPHA 0x80CA
#define GL_LINEAR 0x2601
#define GL_NEAREST 0x2600
#define GL_R8 0x8229
#define GL_RED 0x1903
#define GL_RGBA 0x1908
#define GL_RGBA16F 0x881A
#define GL_RGBA32F 0x8814
#define GL_TEXTURE_SWIZZLE_RGBA 0x8E46
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_CLAMP_TO_EDGE 0x812F
/* framebuffer objects + sRGB write path (linear pipeline, R03 этап 5) */
#define GL_FRAMEBUFFER 0x8D40
#define GL_DRAW_FRAMEBUFFER_BINDING 0x8CA6
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#define GL_READ_FRAMEBUFFER_BINDING 0x8CAA
#define GL_FRAMEBUFFER_SRGB 0x8DB9
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#define GL_STATIC_DRAW 0x88E4
/* clear state (iso pool pass open) */
#define GL_COLOR_BUFFER_BIT 0x00004000
#define GL_COLOR_CLEAR_VALUE 0x0C22
/* pixel-unpack state (guard вокруг texture uploads) */
#define GL_PIXEL_UNPACK_BUFFER 0x88EC
#define GL_PIXEL_UNPACK_BUFFER_BINDING 0x88EF
#define GL_UNPACK_ALIGNMENT 0x0CF5
#define GL_UNPACK_IMAGE_HEIGHT 0x806E
#define GL_UNPACK_LSB_FIRST 0x0CF1
#define GL_UNPACK_ROW_LENGTH 0x0CF2
#define GL_UNPACK_SKIP_IMAGES 0x806D
#define GL_UNPACK_SKIP_PIXELS 0x0CF4
#define GL_UNPACK_SKIP_ROWS 0x0CF3
#define GL_UNPACK_SWAP_BYTES 0x0CF0
/* sync primitives (publish protocol: fence + consumer wait) */
#define GL_SYNC_GPU_COMMANDS_COMPLETE 0x9117
#define GL_TIMEOUT_IGNORED 0xFFFFFFFFFFFFFFFFull
/* timer queries (Q8 stats: GL_TIME_ELAPSED ping-pong) */
#define GL_QUERY_RESULT 0x8866
#define GL_TIME_ELAPSED 0x88BF

static void (NK_GL_APIENTRY *mgl_glActiveTexture)(GLenum);
static void (NK_GL_APIENTRY *mgl_glAttachShader)(GLuint, GLuint);
static void (NK_GL_APIENTRY *mgl_glBeginQuery)(GLenum, GLuint);
static void (NK_GL_APIENTRY *mgl_glBindBuffer)(GLenum, GLuint);
static void (NK_GL_APIENTRY *mgl_glBindFramebuffer)(GLenum, GLuint);
static void (NK_GL_APIENTRY *mgl_glBindTexture)(GLenum, GLuint);
static void (NK_GL_APIENTRY *mgl_glBindVertexArray)(GLuint);
static void (NK_GL_APIENTRY *mgl_glBlendEquation)(GLenum);
static void (NK_GL_APIENTRY *mgl_glBlendEquationSeparate)(GLenum, GLenum);
static void (NK_GL_APIENTRY *mgl_glBlendFunc)(GLenum, GLenum);
static void (NK_GL_APIENTRY *mgl_glBlendFuncSeparate)(GLenum, GLenum, GLenum, GLenum);
static void (NK_GL_APIENTRY *mgl_glBufferData)(GLenum, GLsizeiptr, const void *, GLenum);
static GLenum (NK_GL_APIENTRY *mgl_glCheckFramebufferStatus)(GLenum);
static void (NK_GL_APIENTRY *mgl_glClear)(GLbitfield);
static void (NK_GL_APIENTRY *mgl_glClearColor)(GLfloat, GLfloat, GLfloat, GLfloat);
static void (NK_GL_APIENTRY *mgl_glCompileShader)(GLuint);
static GLuint (NK_GL_APIENTRY *mgl_glCreateProgram)(void);
static GLuint (NK_GL_APIENTRY *mgl_glCreateShader)(GLenum);
static void (NK_GL_APIENTRY *mgl_glDeleteBuffers)(GLsizei, const GLuint *);
static void (NK_GL_APIENTRY *mgl_glDeleteFramebuffers)(GLsizei, const GLuint *);
static void (NK_GL_APIENTRY *mgl_glDeleteProgram)(GLuint);
static void (NK_GL_APIENTRY *mgl_glDeleteQueries)(GLsizei, const GLuint *);
static void (NK_GL_APIENTRY *mgl_glDeleteShader)(GLuint);
static void (NK_GL_APIENTRY *mgl_glDeleteSync)(GLsync);
static void (NK_GL_APIENTRY *mgl_glDeleteTextures)(GLsizei, const GLuint *);
static void (NK_GL_APIENTRY *mgl_glDeleteVertexArrays)(GLsizei, const GLuint *);
static void (NK_GL_APIENTRY *mgl_glDetachShader)(GLuint, GLuint);
static void (NK_GL_APIENTRY *mgl_glDisable)(GLenum);
static void (NK_GL_APIENTRY *mgl_glDrawArrays)(GLenum, GLint, GLsizei);
static void (NK_GL_APIENTRY *mgl_glDrawArraysInstanced)(GLenum, GLint, GLsizei, GLsizei);
static void (NK_GL_APIENTRY *mgl_glDrawElements)(GLenum, GLsizei, GLenum, const void *);
static void (NK_GL_APIENTRY *mgl_glEnable)(GLenum);
static void (NK_GL_APIENTRY *mgl_glEnableVertexAttribArray)(GLuint);
static void (NK_GL_APIENTRY *mgl_glEndQuery)(GLenum);
static void (NK_GL_APIENTRY *mgl_glFramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
static GLsync (NK_GL_APIENTRY *mgl_glFenceSync)(GLenum, GLbitfield);
static void (NK_GL_APIENTRY *mgl_glFlush)(void);
static void (NK_GL_APIENTRY *mgl_glGenBuffers)(GLsizei, GLuint *);
static void (NK_GL_APIENTRY *mgl_glGenFramebuffers)(GLsizei, GLuint *);
static void (NK_GL_APIENTRY *mgl_glGenQueries)(GLsizei, GLuint *);
static void (NK_GL_APIENTRY *mgl_glGenTextures)(GLsizei, GLuint *);
static void (NK_GL_APIENTRY *mgl_glGenVertexArrays)(GLsizei, GLuint *);
static GLint (NK_GL_APIENTRY *mgl_glGetAttribLocation)(GLuint, const GLchar *);
static GLenum (NK_GL_APIENTRY *mgl_glGetError)(void);
static void (NK_GL_APIENTRY *mgl_glGetFloatv)(GLenum, GLfloat *);
static void (NK_GL_APIENTRY *mgl_glGetIntegerv)(GLenum, GLint *);
static void (NK_GL_APIENTRY *mgl_glGetProgramiv)(GLuint, GLenum, GLint *);
static void (NK_GL_APIENTRY *mgl_glGetQueryObjectui64v)(GLuint, GLenum, GLuint64 *);
static void (NK_GL_APIENTRY *mgl_glGetShaderiv)(GLuint, GLenum, GLint *);
static GLint (NK_GL_APIENTRY *mgl_glGetUniformLocation)(GLuint, const GLchar *);
static GLboolean (NK_GL_APIENTRY *mgl_glIsEnabled)(GLenum);
static void (NK_GL_APIENTRY *mgl_glLinkProgram)(GLuint);
static void (NK_GL_APIENTRY *mgl_glPixelStorei)(GLenum, GLint);
static void (NK_GL_APIENTRY *mgl_glReadPixels)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *);
static void (NK_GL_APIENTRY *mgl_glScissor)(GLint, GLint, GLsizei, GLsizei);
static void (NK_GL_APIENTRY *mgl_glShaderSource)(GLuint, GLsizei, const GLchar *const *, const GLint *);
static void (NK_GL_APIENTRY *mgl_glTexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *);
static void (NK_GL_APIENTRY *mgl_glTexSubImage2D)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *);
static void (NK_GL_APIENTRY *mgl_glTexParameteri)(GLenum, GLenum, GLint);
static void (NK_GL_APIENTRY *mgl_glTexParameteriv)(GLenum, GLenum, const GLint *);
static void (NK_GL_APIENTRY *mgl_glUniform1f)(GLint, GLfloat);
static void (NK_GL_APIENTRY *mgl_glUniform1fv)(GLint, GLsizei, const GLfloat *);
static void (NK_GL_APIENTRY *mgl_glUniform1i)(GLint, GLint);
static void (NK_GL_APIENTRY *mgl_glUniform2f)(GLint, GLfloat, GLfloat);
static void (NK_GL_APIENTRY *mgl_glUniform4f)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);
static void (NK_GL_APIENTRY *mgl_glUniform4fv)(GLint, GLsizei, const GLfloat *);
static void (NK_GL_APIENTRY *mgl_glUniformMatrix4fv)(GLint, GLsizei, GLboolean, const GLfloat *);
static void (NK_GL_APIENTRY *mgl_glUseProgram)(GLuint);
static void (NK_GL_APIENTRY *mgl_glVertexAttribDivisor)(GLuint, GLuint);
static void (NK_GL_APIENTRY *mgl_glVertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void *);
static void (NK_GL_APIENTRY *mgl_glViewport)(GLint, GLint, GLsizei, GLsizei);
static void (NK_GL_APIENTRY *mgl_glWaitSync)(GLsync, GLbitfield, GLuint64);

#define glActiveTexture mgl_glActiveTexture
#define glAttachShader mgl_glAttachShader
#define glBeginQuery mgl_glBeginQuery
#define glBindBuffer mgl_glBindBuffer
#define glBindFramebuffer mgl_glBindFramebuffer
#define glBindTexture mgl_glBindTexture
#define glBindVertexArray mgl_glBindVertexArray
#define glBlendEquation mgl_glBlendEquation
#define glBlendEquationSeparate mgl_glBlendEquationSeparate
#define glBlendFunc mgl_glBlendFunc
#define glBlendFuncSeparate mgl_glBlendFuncSeparate
#define glBufferData mgl_glBufferData
#define glCheckFramebufferStatus mgl_glCheckFramebufferStatus
#define glClear mgl_glClear
#define glClearColor mgl_glClearColor
#define glCompileShader mgl_glCompileShader
#define glCreateProgram mgl_glCreateProgram
#define glCreateShader mgl_glCreateShader
#define glDeleteBuffers mgl_glDeleteBuffers
#define glDeleteFramebuffers mgl_glDeleteFramebuffers
#define glDeleteProgram mgl_glDeleteProgram
#define glDeleteQueries mgl_glDeleteQueries
#define glDeleteShader mgl_glDeleteShader
#define glDeleteSync mgl_glDeleteSync
#define glDeleteTextures mgl_glDeleteTextures
#define glDeleteVertexArrays mgl_glDeleteVertexArrays
#define glDetachShader mgl_glDetachShader
#define glDisable mgl_glDisable
#define glDrawArrays mgl_glDrawArrays
#define glDrawArraysInstanced mgl_glDrawArraysInstanced
#define glDrawElements mgl_glDrawElements
#define glEnable mgl_glEnable
#define glEnableVertexAttribArray mgl_glEnableVertexAttribArray
#define glEndQuery mgl_glEndQuery
#define glFramebufferTexture2D mgl_glFramebufferTexture2D
#define glFenceSync mgl_glFenceSync
#define glFlush mgl_glFlush
#define glGenBuffers mgl_glGenBuffers
#define glGenFramebuffers mgl_glGenFramebuffers
#define glGenQueries mgl_glGenQueries
#define glGenTextures mgl_glGenTextures
#define glGenVertexArrays mgl_glGenVertexArrays
#define glGetAttribLocation mgl_glGetAttribLocation
#define glGetError mgl_glGetError
#define glGetFloatv mgl_glGetFloatv
#define glGetIntegerv mgl_glGetIntegerv
#define glGetProgramiv mgl_glGetProgramiv
#define glGetQueryObjectui64v mgl_glGetQueryObjectui64v
#define glGetShaderiv mgl_glGetShaderiv
#define glGetUniformLocation mgl_glGetUniformLocation
#define glIsEnabled mgl_glIsEnabled
#define glLinkProgram mgl_glLinkProgram
#define glPixelStorei mgl_glPixelStorei
#define glReadPixels mgl_glReadPixels
#define glScissor mgl_glScissor
#define glShaderSource mgl_glShaderSource
#define glTexImage2D mgl_glTexImage2D
#define glTexSubImage2D mgl_glTexSubImage2D
#define glTexParameteri mgl_glTexParameteri
#define glTexParameteriv mgl_glTexParameteriv
#define glUniform1f mgl_glUniform1f
#define glUniform1fv mgl_glUniform1fv
#define glUniform1i mgl_glUniform1i
#define glUniform2f mgl_glUniform2f
#define glUniform4f mgl_glUniform4f
#define glUniform4fv mgl_glUniform4fv
#define glUniformMatrix4fv mgl_glUniformMatrix4fv
#define glUseProgram mgl_glUseProgram
#define glVertexAttribDivisor mgl_glVertexAttribDivisor
#define glVertexAttribPointer mgl_glVertexAttribPointer
#define glViewport mgl_glViewport
#define glWaitSync mgl_glWaitSync

static int mini_gl_load(void *(*proc)(const char *)) {
    /* void* -> function pointer roundtrip is legal on all supported
     * platforms; memcpy keeps the C17 type system intact (GCC 15 makes
     * incompatible-pointer assignment an error). */
#define MGL_LOAD(name) \
    do { void *mgl_sym = proc(#name); \
         if (!mgl_sym) return 0; \
         memcpy(&mgl_##name, &mgl_sym, sizeof(mgl_sym)); } while (0)
    MGL_LOAD(glActiveTexture);
    MGL_LOAD(glAttachShader);
    MGL_LOAD(glBeginQuery);
    MGL_LOAD(glBindBuffer);
    MGL_LOAD(glBindFramebuffer);
    MGL_LOAD(glBindTexture);
    MGL_LOAD(glBindVertexArray);
    MGL_LOAD(glBlendEquation);
    MGL_LOAD(glBlendEquationSeparate);
    MGL_LOAD(glBlendFunc);
    MGL_LOAD(glBlendFuncSeparate);
    MGL_LOAD(glBufferData);
    MGL_LOAD(glCheckFramebufferStatus);
    MGL_LOAD(glClear);
    MGL_LOAD(glClearColor);
    MGL_LOAD(glCompileShader);
    MGL_LOAD(glCreateProgram);
    MGL_LOAD(glCreateShader);
    MGL_LOAD(glDeleteBuffers);
    MGL_LOAD(glDeleteFramebuffers);
    MGL_LOAD(glDeleteProgram);
    MGL_LOAD(glDeleteQueries);
    MGL_LOAD(glDeleteShader);
    MGL_LOAD(glDeleteSync);
    MGL_LOAD(glDeleteTextures);
    MGL_LOAD(glDeleteVertexArrays);
    MGL_LOAD(glDetachShader);
    MGL_LOAD(glDisable);
    MGL_LOAD(glDrawArrays);
    MGL_LOAD(glDrawArraysInstanced);
    MGL_LOAD(glDrawElements);
    MGL_LOAD(glEnable);
    MGL_LOAD(glEnableVertexAttribArray);
    MGL_LOAD(glEndQuery);
    MGL_LOAD(glFramebufferTexture2D);
    MGL_LOAD(glFenceSync);
    MGL_LOAD(glFlush);
    MGL_LOAD(glGenBuffers);
    MGL_LOAD(glGenFramebuffers);
    MGL_LOAD(glGenQueries);
    MGL_LOAD(glGenTextures);
    MGL_LOAD(glGenVertexArrays);
    MGL_LOAD(glGetAttribLocation);
    MGL_LOAD(glGetError);
    MGL_LOAD(glGetFloatv);
    MGL_LOAD(glGetIntegerv);
    MGL_LOAD(glGetProgramiv);
    MGL_LOAD(glGetQueryObjectui64v);
    MGL_LOAD(glGetShaderiv);
    MGL_LOAD(glGetUniformLocation);
    MGL_LOAD(glIsEnabled);
    MGL_LOAD(glLinkProgram);
    MGL_LOAD(glPixelStorei);
    MGL_LOAD(glReadPixels);
    MGL_LOAD(glScissor);
    MGL_LOAD(glShaderSource);
    MGL_LOAD(glTexImage2D);
    MGL_LOAD(glTexSubImage2D);
    MGL_LOAD(glTexParameteri);
    MGL_LOAD(glTexParameteriv);
    MGL_LOAD(glUniform1f);
    MGL_LOAD(glUniform1fv);
    MGL_LOAD(glUniform1i);
    MGL_LOAD(glUniform2f);
    MGL_LOAD(glUniform4f);
    MGL_LOAD(glUniform4fv);
    MGL_LOAD(glUniformMatrix4fv);
    MGL_LOAD(glUseProgram);
    MGL_LOAD(glVertexAttribDivisor);
    MGL_LOAD(glVertexAttribPointer);
    MGL_LOAD(glViewport);
    MGL_LOAD(glWaitSync);
#undef MGL_LOAD
    return 1;
}

#endif
