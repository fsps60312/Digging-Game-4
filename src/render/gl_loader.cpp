#include "render/gl_loader.hpp"

#include <iostream>

#if defined(__linux__)
#include <GL/glx.h>
#include <dlfcn.h>
#endif

namespace dg4 {
namespace gl {

void   (DG4_GL_APIENTRY* ActiveTexture)(GLenum) = nullptr;
void   (DG4_GL_APIENTRY* GenBuffers)(GLsizei, GLuint*) = nullptr;
void   (DG4_GL_APIENTRY* DeleteBuffers)(GLsizei, const GLuint*) = nullptr;
void   (DG4_GL_APIENTRY* BindBuffer)(GLenum, GLuint) = nullptr;
void   (DG4_GL_APIENTRY* BufferData)(GLenum, GLsizeiptr_t, const void*, GLenum) = nullptr;
void   (DG4_GL_APIENTRY* BindBufferBase)(GLenum, GLuint, GLuint) = nullptr;
void   (DG4_GL_APIENTRY* GenVertexArrays)(GLsizei, GLuint*) = nullptr;
void   (DG4_GL_APIENTRY* DeleteVertexArrays)(GLsizei, const GLuint*) = nullptr;
void   (DG4_GL_APIENTRY* BindVertexArray)(GLuint) = nullptr;
void   (DG4_GL_APIENTRY* BindFramebuffer)(GLenum, GLuint) = nullptr;
GLuint (DG4_GL_APIENTRY* CreateShader)(GLenum) = nullptr;
void   (DG4_GL_APIENTRY* ShaderSource)(GLuint, GLsizei, const GLchar_t* const*, const GLint*) = nullptr;
void   (DG4_GL_APIENTRY* CompileShader)(GLuint) = nullptr;
void   (DG4_GL_APIENTRY* GetShaderiv)(GLuint, GLenum, GLint*) = nullptr;
void   (DG4_GL_APIENTRY* GetShaderInfoLog)(GLuint, GLsizei, GLsizei*, GLchar_t*) = nullptr;
void   (DG4_GL_APIENTRY* DeleteShader)(GLuint) = nullptr;
GLuint (DG4_GL_APIENTRY* CreateProgram)() = nullptr;
void   (DG4_GL_APIENTRY* AttachShader)(GLuint, GLuint) = nullptr;
void   (DG4_GL_APIENTRY* LinkProgram)(GLuint) = nullptr;
void   (DG4_GL_APIENTRY* GetProgramiv)(GLuint, GLenum, GLint*) = nullptr;
void   (DG4_GL_APIENTRY* GetProgramInfoLog)(GLuint, GLsizei, GLsizei*, GLchar_t*) = nullptr;
void   (DG4_GL_APIENTRY* DeleteProgram)(GLuint) = nullptr;
void   (DG4_GL_APIENTRY* UseProgram)(GLuint) = nullptr;
GLint  (DG4_GL_APIENTRY* GetUniformLocation)(GLuint, const GLchar_t*) = nullptr;
void   (DG4_GL_APIENTRY* Uniform1i)(GLint, GLint) = nullptr;
void   (DG4_GL_APIENTRY* Uniform1ui)(GLint, GLuint) = nullptr;
void   (DG4_GL_APIENTRY* Uniform1f)(GLint, GLfloat) = nullptr;
void   (DG4_GL_APIENTRY* Uniform3f)(GLint, GLfloat, GLfloat, GLfloat) = nullptr;
void   (DG4_GL_APIENTRY* DispatchCompute)(GLuint, GLuint, GLuint) = nullptr;
void   (DG4_GL_APIENTRY* MemoryBarrier)(GLbitfield) = nullptr;
void   (DG4_GL_APIENTRY* BindImageTexture)(GLuint, GLuint, GLint, GLboolean, GLint, GLenum, GLenum) = nullptr;
void   (DG4_GL_APIENTRY* GetInteger64v)(GLenum, GLint64_t*) = nullptr;
void   (DG4_GL_APIENTRY* GetInteger64i_v)(GLenum, GLuint, GLint64_t*) = nullptr;
void   (DG4_GL_APIENTRY* DebugMessageCallback)(DebugProc, const void*) = nullptr;

namespace {

void* GetProcAddressAny(const char* name) {
#if defined(_WIN32)
	void* p = reinterpret_cast<void*>(wglGetProcAddress(name));
	if (p == nullptr || p == reinterpret_cast<void*>(0x1) ||
	    p == reinterpret_cast<void*>(0x2) || p == reinterpret_cast<void*>(0x3) ||
	    p == reinterpret_cast<void*>(-1)) {
		static HMODULE opengl32 = LoadLibraryA("opengl32.dll");
		p = opengl32 ? reinterpret_cast<void*>(GetProcAddress(opengl32, name)) : nullptr;
	}
	return p;
#elif defined(__linux__)
	void* p = reinterpret_cast<void*>(glXGetProcAddressARB(reinterpret_cast<const GLubyte*>(name)));
	if (!p) {
		p = dlsym(RTLD_DEFAULT, name);
	}
	return p;
#else
	(void)name;
	return nullptr;
#endif
}

template <typename Fn>
bool LoadFn(Fn& dst, const char* name, std::string* err, bool required = true) {
	dst = reinterpret_cast<Fn>(GetProcAddressAny(name));
	if (!dst && required) {
		if (err) *err = std::string("Missing OpenGL 4.3 function: ") + name;
		return false;
	}
	return true;
}

void DG4_GL_APIENTRY GlDebugCallback(GLenum /*source*/, GLenum /*type*/, GLuint id,
	GLenum severity, GLsizei /*length*/, const GLchar_t* message, const void* /*user_param*/) {
	if (severity == kDebugSeverityNotification) return;
	std::cerr << "[GL Debug #" << id << "] " << message << "\n";
}

} // namespace

bool LoadGL43(std::string* out_error) {
	bool ok = true;
	ok = ok && LoadFn(ActiveTexture,       "glActiveTexture",       out_error);
	ok = ok && LoadFn(GenBuffers,          "glGenBuffers",          out_error);
	ok = ok && LoadFn(DeleteBuffers,       "glDeleteBuffers",       out_error);
	ok = ok && LoadFn(BindBuffer,          "glBindBuffer",          out_error);
	ok = ok && LoadFn(BufferData,          "glBufferData",          out_error);
	ok = ok && LoadFn(BindBufferBase,      "glBindBufferBase",      out_error);
	ok = ok && LoadFn(GenVertexArrays,     "glGenVertexArrays",     out_error);
	ok = ok && LoadFn(DeleteVertexArrays,  "glDeleteVertexArrays",  out_error);
	ok = ok && LoadFn(BindVertexArray,     "glBindVertexArray",     out_error);
	ok = ok && LoadFn(BindFramebuffer,     "glBindFramebuffer",     out_error);
	ok = ok && LoadFn(CreateShader,        "glCreateShader",        out_error);
	ok = ok && LoadFn(ShaderSource,        "glShaderSource",        out_error);
	ok = ok && LoadFn(CompileShader,       "glCompileShader",       out_error);
	ok = ok && LoadFn(GetShaderiv,         "glGetShaderiv",         out_error);
	ok = ok && LoadFn(GetShaderInfoLog,    "glGetShaderInfoLog",    out_error);
	ok = ok && LoadFn(DeleteShader,        "glDeleteShader",        out_error);
	ok = ok && LoadFn(CreateProgram,       "glCreateProgram",       out_error);
	ok = ok && LoadFn(AttachShader,        "glAttachShader",        out_error);
	ok = ok && LoadFn(LinkProgram,         "glLinkProgram",         out_error);
	ok = ok && LoadFn(GetProgramiv,        "glGetProgramiv",        out_error);
	ok = ok && LoadFn(GetProgramInfoLog,   "glGetProgramInfoLog",   out_error);
	ok = ok && LoadFn(DeleteProgram,       "glDeleteProgram",       out_error);
	ok = ok && LoadFn(UseProgram,          "glUseProgram",          out_error);
	ok = ok && LoadFn(GetUniformLocation,  "glGetUniformLocation",  out_error);
	ok = ok && LoadFn(Uniform1i,           "glUniform1i",           out_error);
	ok = ok && LoadFn(Uniform1ui,          "glUniform1ui",          out_error);
	ok = ok && LoadFn(Uniform1f,           "glUniform1f",           out_error);
	ok = ok && LoadFn(Uniform3f,           "glUniform3f",           out_error);
	ok = ok && LoadFn(DispatchCompute,     "glDispatchCompute",     out_error);
	ok = ok && LoadFn(MemoryBarrier,       "glMemoryBarrier",       out_error);
	ok = ok && LoadFn(BindImageTexture,    "glBindImageTexture",    out_error);
	ok = ok && LoadFn(GetInteger64v,       "glGetInteger64v",       out_error);
	ok = ok && LoadFn(GetInteger64i_v,     "glGetInteger64i_v",     out_error);
	LoadFn(DebugMessageCallback, "glDebugMessageCallback", nullptr, false);
	return ok;
}

void EnableDebugLogging() {
	if (DebugMessageCallback) {
		glEnable(kDebugOutput);
		glEnable(kDebugOutputSynchronous);
		DebugMessageCallback(GlDebugCallback, nullptr);
	}
}

void PrintDeviceInfo() {
	GLint64_t maj = 0, min = 0;
	if (GetInteger64v) {
		GetInteger64v(kMajorVersion, &maj);
		GetInteger64v(kMinorVersion, &min);
	}
	const char* renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
	std::clog << "[GL] OpenGL " << maj << "." << min
	          << " | Renderer: " << (renderer ? renderer : "unknown") << "\n";
	if (GetInteger64i_v) {
		GLint64_t sx = 0, sy = 0, sz = 0;
		GetInteger64i_v(kMaxComputeWorkGroupSize, 0, &sx);
		GetInteger64i_v(kMaxComputeWorkGroupSize, 1, &sy);
		GetInteger64i_v(kMaxComputeWorkGroupSize, 2, &sz);
		std::clog << "[GL] Max Compute WorkGroup Size: " << sx << " x " << sy << " x " << sz << "\n";
	}
}

} // namespace gl
} // namespace dg4
