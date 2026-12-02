#pragma once
// Minimal OpenGL 3.3 core loader: only the functions and constants the
// renderer uses. Entry points are fetched through a caller-supplied function
// (SDL_GL_GetProcAddress in the app), so this library does not depend on SDL.

#include <cstddef>
#include <cstdint>
#include <string>

namespace aeternum::gl {

using GLenum = unsigned int;
using GLuint = unsigned int;
using GLint = int;
using GLsizei = int;
using GLboolean = unsigned char;
using GLbitfield = unsigned int;
using GLfloat = float;
using GLchar = char;
using GLubyte = unsigned char;
using GLsizeiptr = std::ptrdiff_t;
using GLintptr = std::ptrdiff_t;

inline constexpr GLenum kNoError = 0;
inline constexpr GLenum kTriangles = 0x0004;
inline constexpr GLenum kLines = 0x0001;
inline constexpr GLenum kUnsignedByte = 0x1401;
inline constexpr GLenum kUnsignedInt = 0x1405;
inline constexpr GLenum kFloat = 0x1406;
inline constexpr GLenum kColorBufferBit = 0x00004000;
inline constexpr GLenum kBlend = 0x0BE2;
inline constexpr GLenum kSrcAlpha = 0x0302;
inline constexpr GLenum kOneMinusSrcAlpha = 0x0303;
inline constexpr GLenum kMultisample = 0x809D;
inline constexpr GLenum kArrayBuffer = 0x8892;
inline constexpr GLenum kElementArrayBuffer = 0x8893;
inline constexpr GLenum kStaticDraw = 0x88E4;
inline constexpr GLenum kDynamicDraw = 0x88E8;
inline constexpr GLenum kFragmentShader = 0x8B30;
inline constexpr GLenum kVertexShader = 0x8B31;
inline constexpr GLenum kGeometryShader = 0x8DD9;  // core since 3.2: wide lines (map_renderer.cpp)
inline constexpr GLenum kCompileStatus = 0x8B81;
inline constexpr GLenum kLinkStatus = 0x8B82;
inline constexpr GLenum kInfoLogLength = 0x8B84;
inline constexpr GLenum kTexture2D = 0x0DE1;
inline constexpr GLenum kTexture0 = 0x84C0;
inline constexpr GLenum kTextureMinFilter = 0x2801;
inline constexpr GLenum kTextureMagFilter = 0x2800;
inline constexpr GLenum kTextureWrapS = 0x2802;
inline constexpr GLenum kTextureWrapT = 0x2803;
inline constexpr GLenum kNearest = 0x2600;
inline constexpr GLenum kLinear = 0x2601;
inline constexpr GLenum kLinearMipmapLinear = 0x2703;
inline constexpr GLenum kRed = 0x1903;
inline constexpr GLenum kR8 = 0x8229;
inline constexpr GLenum kClampToEdge = 0x812F;
inline constexpr GLenum kRgba = 0x1908;
inline constexpr GLenum kRgba8 = 0x8058;
inline constexpr GLenum kRgb = 0x1907;
inline constexpr GLenum kRgb8 = 0x8051;
inline constexpr GLenum kRepeat = 0x2901;
inline constexpr GLenum kUnpackAlignment = 0x0CF5;
inline constexpr GLenum kPackAlignment = 0x0D05;
inline constexpr GLenum kFramebuffer = 0x8D40;
inline constexpr GLenum kReadFramebuffer = 0x8CA8;
inline constexpr GLenum kDrawFramebuffer = 0x8CA9;
inline constexpr GLenum kRenderbuffer = 0x8D41;
inline constexpr GLenum kColorAttachment0 = 0x8CE0;
inline constexpr GLenum kFramebufferComplete = 0x8CD5;
inline constexpr GLenum kMaxTextureSize = 0x0D33;
inline constexpr GLenum kVendor = 0x1F00;
inline constexpr GLenum kRenderer = 0x1F01;
inline constexpr GLenum kVersion = 0x1F02;
// Depth and culling: the 3D miniatures of the armies (render/miniature_renderer.hpp).
inline constexpr GLenum kDepthBufferBit = 0x00000100;
inline constexpr GLenum kDepthTest = 0x0B71;
inline constexpr GLenum kLequal = 0x0203;
inline constexpr GLenum kDepthComponent24 = 0x81A6;
inline constexpr GLenum kDepthAttachment = 0x8D00;
inline constexpr GLenum kTriangleStrip = 0x0005;
// Clipping of the interface overlay (MapRenderer::push_overlay_clip).
inline constexpr GLenum kScissorTest = 0x0C11;
inline constexpr GLenum kScissorBox = 0x0C10;

#define AETERNUM_GL_FUNCTIONS(X)                                                                   \
    X(void, ClearColor, GLfloat, GLfloat, GLfloat, GLfloat)                                       \
    X(void, Clear, GLbitfield)                                                                     \
    X(void, Viewport, GLint, GLint, GLsizei, GLsizei)                                              \
    X(void, Enable, GLenum)                                                                        \
    X(void, Disable, GLenum)                                                                       \
    X(void, BlendFunc, GLenum, GLenum)                                                             \
    X(GLenum, GetError)                                                                            \
    X(const GLubyte*, GetString, GLenum)                                                           \
    X(void, GetIntegerv, GLenum, GLint*)                                                           \
    X(void, PixelStorei, GLenum, GLint)                                                            \
    X(void, ReadPixels, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*)                     \
    X(void, DrawElements, GLenum, GLsizei, GLenum, const void*)                                    \
    X(void, DrawArrays, GLenum, GLint, GLsizei)                                                    \
    X(void, GenBuffers, GLsizei, GLuint*)                                                          \
    X(void, DeleteBuffers, GLsizei, const GLuint*)                                                 \
    X(void, BindBuffer, GLenum, GLuint)                                                            \
    X(void, BufferData, GLenum, GLsizeiptr, const void*, GLenum)                                   \
    X(void, GenVertexArrays, GLsizei, GLuint*)                                                     \
    X(void, DeleteVertexArrays, GLsizei, const GLuint*)                                            \
    X(void, BindVertexArray, GLuint)                                                               \
    X(void, EnableVertexAttribArray, GLuint)                                                       \
    X(void, VertexAttribPointer, GLuint, GLint, GLenum, GLboolean, GLsizei, const void*)           \
    X(void, VertexAttribIPointer, GLuint, GLint, GLenum, GLsizei, const void*)                     \
    X(GLuint, CreateShader, GLenum)                                                                \
    X(void, ShaderSource, GLuint, GLsizei, const GLchar* const*, const GLint*)                     \
    X(void, CompileShader, GLuint)                                                                 \
    X(void, GetShaderiv, GLuint, GLenum, GLint*)                                                   \
    X(void, GetShaderInfoLog, GLuint, GLsizei, GLsizei*, GLchar*)                                  \
    X(void, DeleteShader, GLuint)                                                                  \
    X(GLuint, CreateProgram)                                                                       \
    X(void, AttachShader, GLuint, GLuint)                                                          \
    X(void, LinkProgram, GLuint)                                                                   \
    X(void, GetProgramiv, GLuint, GLenum, GLint*)                                                  \
    X(void, GetProgramInfoLog, GLuint, GLsizei, GLsizei*, GLchar*)                                 \
    X(void, UseProgram, GLuint)                                                                    \
    X(void, DeleteProgram, GLuint)                                                                 \
    X(GLint, GetUniformLocation, GLuint, const GLchar*)                                            \
    X(void, Uniform1i, GLint, GLint)                                                               \
    X(void, Uniform1f, GLint, GLfloat)                                                             \
    X(void, Uniform2f, GLint, GLfloat, GLfloat)                                                    \
    X(void, Uniform4f, GLint, GLfloat, GLfloat, GLfloat, GLfloat)                                  \
    X(void, GenTextures, GLsizei, GLuint*)                                                         \
    X(void, DeleteTextures, GLsizei, const GLuint*)                                                \
    X(void, BindTexture, GLenum, GLuint)                                                           \
    X(void, ActiveTexture, GLenum)                                                                 \
    X(void, TexParameteri, GLenum, GLenum, GLint)                                                  \
    X(void, TexImage2D, GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*) \
    X(void, TexSubImage2D, GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*) \
    X(void, GenerateMipmap, GLenum)                                                                \
    X(void, GenFramebuffers, GLsizei, GLuint*)                                                     \
    X(void, DeleteFramebuffers, GLsizei, const GLuint*)                                            \
    X(void, BindFramebuffer, GLenum, GLuint)                                                       \
    X(GLenum, CheckFramebufferStatus, GLenum)                                                      \
    X(void, FramebufferRenderbuffer, GLenum, GLenum, GLenum, GLuint)                               \
    X(void, GenRenderbuffers, GLsizei, GLuint*)                                                    \
    X(void, DeleteRenderbuffers, GLsizei, const GLuint*)                                           \
    X(void, BindRenderbuffer, GLenum, GLuint)                                                      \
    X(void, RenderbufferStorage, GLenum, GLenum, GLsizei, GLsizei)                                 \
    X(void, RenderbufferStorageMultisample, GLenum, GLsizei, GLenum, GLsizei, GLsizei)             \
    X(void, BlitFramebuffer, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum) \
    X(void, DepthFunc, GLenum)                                                                     \
    X(void, DepthMask, GLboolean)                                                                  \
    X(void, ClearDepth, double)                                                                    \
    X(void, Uniform3f, GLint, GLfloat, GLfloat, GLfloat)                                           \
    X(void, VertexAttribDivisor, GLuint, GLuint)                                                   \
    X(void, DrawElementsInstanced, GLenum, GLsizei, GLenum, const void*, GLsizei)                 \
    X(void, Scissor, GLint, GLint, GLsizei, GLsizei)                                               \
    X(GLboolean, IsEnabled, GLenum)                                                                \
    X(void, Finish)

// Timer queries (core since 3.3, ARB_timer_query; phase 2.8): optional. A driver without them leaves these null and
// the game measures the CPU only (render/gpu_timer.hpp); gl::load does not fail for them.
using GLuint64 = std::uint64_t;
inline constexpr GLenum kTimeElapsed = 0x88BF;
inline constexpr GLenum kTimestamp = 0x8E28;
inline constexpr GLenum kQueryResult = 0x8866;
inline constexpr GLenum kQueryResultAvailable = 0x8867;
inline constexpr GLenum kQueryCounterBits = 0x8864;

#define AETERNUM_GL_OPTIONAL_FUNCTIONS(X)                \
    X(void, GenQueries, GLsizei, GLuint*)                \
    X(void, DeleteQueries, GLsizei, const GLuint*)       \
    X(void, BeginQuery, GLenum, GLuint)                  \
    X(void, EndQuery, GLenum)                            \
    X(void, QueryCounter, GLuint, GLenum)                \
    X(void, GetQueryiv, GLenum, GLenum, GLint*)          \
    X(void, GetQueryObjectiv, GLuint, GLenum, GLint*)    \
    X(void, GetQueryObjectui64v, GLuint, GLenum, GLuint64*)

// OpenGL entry points use __stdcall on 32-bit Windows (APIENTRY).
#if defined(_WIN32) && !defined(_WIN64)
#define AETERNUM_GL_APIENTRY __stdcall
#else
#define AETERNUM_GL_APIENTRY
#endif

#define AETERNUM_GL_DECLARE(ret, name, ...) \
    using PFN_##name = ret(AETERNUM_GL_APIENTRY*)(__VA_ARGS__); \
    extern PFN_##name name;
AETERNUM_GL_FUNCTIONS(AETERNUM_GL_DECLARE)
AETERNUM_GL_OPTIONAL_FUNCTIONS(AETERNUM_GL_DECLARE)
#undef AETERNUM_GL_DECLARE

using ProcLoader = void* (*)(const char* name);

// Loads every entry point; returns the name of the first missing one, or "". The optional ones are loaded too, and
// left null when missing.
[[nodiscard]] std::string load(ProcLoader loader);
// All the timer-query entry points are there.
[[nodiscard]] bool has_timer_queries();

}  // namespace aeternum::gl
