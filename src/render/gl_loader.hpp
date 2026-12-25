#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#define DG4_GL_APIENTRY __stdcall
#else
#define DG4_GL_APIENTRY
#endif

#include <GL/gl.h>

namespace dg4 {
namespace gl {

// GL 4.3 constants used by the engine (avoids GLEW / glext.h dependency)
constexpr GLenum kTexture0                    = 0x84C0;
constexpr GLenum kTexture1                    = 0x84C1;
constexpr GLenum kTextureRectangle            = 0x84F5;
constexpr GLenum kClampToEdge                 = 0x812F;
constexpr GLenum kRgba16f                     = 0x881A;
constexpr GLenum kWriteOnly                   = 0x88B9;
constexpr GLenum kStaticDraw                  = 0x88E4;
constexpr GLenum kStreamDraw                  = 0x88E0;
constexpr GLenum kShaderStorageBuffer         = 0x90D2;
constexpr GLenum kFramebuffer                 = 0x8D40;
constexpr GLenum kVertexShader                = 0x8B31;
constexpr GLenum kFragmentShader              = 0x8B30;
constexpr GLenum kComputeShader               = 0x91B9;
constexpr GLenum kCompileStatus               = 0x8B81;
constexpr GLenum kLinkStatus                  = 0x8B82;
constexpr GLenum kInfoLogLength               = 0x8B84;
constexpr GLenum kMajorVersion                = 0x821B;
constexpr GLenum kMinorVersion                = 0x821C;
constexpr GLenum kShadingLanguageVersion      = 0x8B8C;
constexpr GLenum kMaxComputeWorkGroupCount    = 0x91BE;
constexpr GLenum kMaxComputeWorkGroupSize     = 0x91BF;
constexpr GLenum kMaxComputeSharedMemorySize  = 0x8262;
constexpr GLenum kMaxShaderStorageBlockSize   = 0x90DE;
constexpr GLbitfield kShaderImageAccessBarrierBit = 0x00000020;
constexpr GLbitfield kShaderStorageBarrierBit     = 0x00002000;
constexpr GLenum kDebugOutput                 = 0x92E0;
constexpr GLenum kDebugOutputSynchronous      = 0x8242;
constexpr GLenum kDebugSeverityHigh           = 0x9146;
constexpr GLenum kDebugSeverityMedium         = 0x9147;
constexpr GLenum kDebugSeverityLow            = 0x9148;
constexpr GLenum kDebugSeverityNotification   = 0x826B;

using GLchar_t = char;
using GLsizeiptr_t = std::ptrdiff_t;
using GLint64_t = int64_t;
using DebugProc = void(DG4_GL_APIENTRY*)(GLenum source, GLenum type, GLuint id,
	GLenum severity, GLsizei length, const GLchar_t* message, const void* user_param);

extern void   (DG4_GL_APIENTRY* ActiveTexture)(GLenum texture);
extern void   (DG4_GL_APIENTRY* GenBuffers)(GLsizei n, GLuint* buffers);
extern void   (DG4_GL_APIENTRY* DeleteBuffers)(GLsizei n, const GLuint* buffers);
extern void   (DG4_GL_APIENTRY* BindBuffer)(GLenum target, GLuint buffer);
extern void   (DG4_GL_APIENTRY* BufferData)(GLenum target, GLsizeiptr_t size, const void* data, GLenum usage);
extern void   (DG4_GL_APIENTRY* BufferSubData)(GLenum target, GLsizeiptr_t offset, GLsizeiptr_t size, const void* data);
extern void   (DG4_GL_APIENTRY* BindBufferBase)(GLenum target, GLuint index, GLuint buffer);
extern void   (DG4_GL_APIENTRY* GenVertexArrays)(GLsizei n, GLuint* arrays);
extern void   (DG4_GL_APIENTRY* DeleteVertexArrays)(GLsizei n, const GLuint* arrays);
extern void   (DG4_GL_APIENTRY* BindVertexArray)(GLuint array);
extern void   (DG4_GL_APIENTRY* BindFramebuffer)(GLenum target, GLuint framebuffer);
extern GLuint (DG4_GL_APIENTRY* CreateShader)(GLenum type);
extern void   (DG4_GL_APIENTRY* ShaderSource)(GLuint shader, GLsizei count, const GLchar_t* const* string, const GLint* length);
extern void   (DG4_GL_APIENTRY* CompileShader)(GLuint shader);
extern void   (DG4_GL_APIENTRY* GetShaderiv)(GLuint shader, GLenum pname, GLint* params);
extern void   (DG4_GL_APIENTRY* GetShaderInfoLog)(GLuint shader, GLsizei max_length, GLsizei* length, GLchar_t* info_log);
extern void   (DG4_GL_APIENTRY* DeleteShader)(GLuint shader);
extern GLuint (DG4_GL_APIENTRY* CreateProgram)();
extern void   (DG4_GL_APIENTRY* AttachShader)(GLuint program, GLuint shader);
extern void   (DG4_GL_APIENTRY* LinkProgram)(GLuint program);
extern void   (DG4_GL_APIENTRY* GetProgramiv)(GLuint program, GLenum pname, GLint* params);
extern void   (DG4_GL_APIENTRY* GetProgramInfoLog)(GLuint program, GLsizei max_length, GLsizei* length, GLchar_t* info_log);
extern void   (DG4_GL_APIENTRY* DeleteProgram)(GLuint program);
extern void   (DG4_GL_APIENTRY* UseProgram)(GLuint program);
extern GLint  (DG4_GL_APIENTRY* GetUniformLocation)(GLuint program, const GLchar_t* name);
extern void   (DG4_GL_APIENTRY* Uniform1i)(GLint location, GLint v0);
extern void   (DG4_GL_APIENTRY* Uniform1ui)(GLint location, GLuint v0);
extern void   (DG4_GL_APIENTRY* Uniform1f)(GLint location, GLfloat v0);
extern void   (DG4_GL_APIENTRY* Uniform3f)(GLint location, GLfloat v0, GLfloat v1, GLfloat v2);
extern void   (DG4_GL_APIENTRY* Uniform4f)(GLint location, GLfloat v0, GLfloat v1, GLfloat v2, GLfloat v3);
extern void   (DG4_GL_APIENTRY* DispatchCompute)(GLuint num_groups_x, GLuint num_groups_y, GLuint num_groups_z);
extern void   (DG4_GL_APIENTRY* MemoryBarrier)(GLbitfield barriers);
extern void   (DG4_GL_APIENTRY* BindImageTexture)(GLuint unit, GLuint texture, GLint level,
	GLboolean layered, GLint layer, GLenum access, GLenum format);
extern void   (DG4_GL_APIENTRY* GetInteger64v)(GLenum pname, GLint64_t* data);
extern void   (DG4_GL_APIENTRY* GetInteger64i_v)(GLenum target, GLuint index, GLint64_t* data);
extern void   (DG4_GL_APIENTRY* DebugMessageCallback)(DebugProc callback, const void* user_param);

bool LoadGL43(std::string* out_error = nullptr);
void EnableDebugLogging();
void PrintDeviceInfo();
// Drains glGetError() and logs any OpenGL errors with context; returns true if no errors occurred.
bool CheckErrors(const char* context);

} // namespace gl
} // namespace dg4
