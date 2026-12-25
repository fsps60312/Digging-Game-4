#include "render/gl_loader.hpp"
#include "core/log.hpp"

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
void   (DG4_GL_APIENTRY* BufferSubData)(GLenum, GLsizeiptr_t, GLsizeiptr_t, const void*) = nullptr;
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
void   (DG4_GL_APIENTRY* Uniform4f)(GLint, GLfloat, GLfloat, GLfloat, GLfloat) = nullptr;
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
		DG4_LOG_ERROR("GL", "Missing required OpenGL 4.3 function: ", name);
		if (err && err->empty()) *err = std::string("Missing OpenGL 4.3 function: ") + name;
		return false;
	}
	return true;
}

const char* GlErrorName(GLenum err) {
	switch (err) {
	case GL_NO_ERROR:          return "GL_NO_ERROR";
	case GL_INVALID_ENUM:      return "GL_INVALID_ENUM";
	case GL_INVALID_VALUE:     return "GL_INVALID_VALUE";
	case GL_INVALID_OPERATION: return "GL_INVALID_OPERATION";
	case GL_OUT_OF_MEMORY:     return "GL_OUT_OF_MEMORY";
	default:                   return "GL_UNKNOWN_ERROR";
	}
}

void DG4_GL_APIENTRY GlDebugCallback(GLenum /*source*/, GLenum /*type*/, GLuint id,
	GLenum severity, GLsizei /*length*/, const GLchar_t* message, const void* /*user_param*/) {
	if (severity == kDebugSeverityNotification) return;
	if (severity == kDebugSeverityHigh) {
		DG4_LOG_ERROR("GL_DBG", "id=", id, " [HIGH] ", message);
	} else if (severity == kDebugSeverityMedium) {
		DG4_LOG_WARN("GL_DBG", "id=", id, " [MEDIUM] ", message);
	} else {
		DG4_LOG_DEBUG("GL_DBG", "id=", id, " [LOW] ", message);
	}
}

} // namespace

bool LoadGL43(std::string* out_error) {
	// Load all required functions (keep going even if one fails so the log lists ALL missing symbols)
	bool ok = true;
	ok = LoadFn(ActiveTexture,       "glActiveTexture",       out_error) && ok;
	ok = LoadFn(GenBuffers,          "glGenBuffers",          out_error) && ok;
	ok = LoadFn(DeleteBuffers,       "glDeleteBuffers",       out_error) && ok;
	ok = LoadFn(BindBuffer,          "glBindBuffer",          out_error) && ok;
	ok = LoadFn(BufferData,          "glBufferData",          out_error) && ok;
	ok = LoadFn(BufferSubData,       "glBufferSubData",       out_error) && ok;
	ok = LoadFn(BindBufferBase,      "glBindBufferBase",      out_error) && ok;
	ok = LoadFn(GenVertexArrays,     "glGenVertexArrays",     out_error) && ok;
	ok = LoadFn(DeleteVertexArrays,  "glDeleteVertexArrays",  out_error) && ok;
	ok = LoadFn(BindVertexArray,     "glBindVertexArray",     out_error) && ok;
	ok = LoadFn(BindFramebuffer,     "glBindFramebuffer",     out_error) && ok;
	ok = LoadFn(CreateShader,        "glCreateShader",        out_error) && ok;
	ok = LoadFn(ShaderSource,        "glShaderSource",        out_error) && ok;
	ok = LoadFn(CompileShader,       "glCompileShader",       out_error) && ok;
	ok = LoadFn(GetShaderiv,         "glGetShaderiv",         out_error) && ok;
	ok = LoadFn(GetShaderInfoLog,    "glGetShaderInfoLog",    out_error) && ok;
	ok = LoadFn(DeleteShader,        "glDeleteShader",        out_error) && ok;
	ok = LoadFn(CreateProgram,       "glCreateProgram",       out_error) && ok;
	ok = LoadFn(AttachShader,        "glAttachShader",        out_error) && ok;
	ok = LoadFn(LinkProgram,         "glLinkProgram",         out_error) && ok;
	ok = LoadFn(GetProgramiv,        "glGetProgramiv",        out_error) && ok;
	ok = LoadFn(GetProgramInfoLog,   "glGetProgramInfoLog",   out_error) && ok;
	ok = LoadFn(DeleteProgram,       "glDeleteProgram",       out_error) && ok;
	ok = LoadFn(UseProgram,          "glUseProgram",          out_error) && ok;
	ok = LoadFn(GetUniformLocation,  "glGetUniformLocation",  out_error) && ok;
	ok = LoadFn(Uniform1i,           "glUniform1i",           out_error) && ok;
	ok = LoadFn(Uniform1ui,          "glUniform1ui",          out_error) && ok;
	ok = LoadFn(Uniform1f,           "glUniform1f",           out_error) && ok;
	ok = LoadFn(Uniform3f,           "glUniform3f",           out_error) && ok;
	ok = LoadFn(Uniform4f,           "glUniform4f",           out_error) && ok;
	ok = LoadFn(DispatchCompute,     "glDispatchCompute",     out_error) && ok;
	ok = LoadFn(MemoryBarrier,       "glMemoryBarrier",       out_error) && ok;
	ok = LoadFn(BindImageTexture,    "glBindImageTexture",    out_error) && ok;
	ok = LoadFn(GetInteger64v,       "glGetInteger64v",       out_error) && ok;
	ok = LoadFn(GetInteger64i_v,     "glGetInteger64i_v",     out_error) && ok;
	LoadFn(DebugMessageCallback, "glDebugMessageCallback", nullptr, false);
	if (ok) {
		DG4_LOG_INFO("GL", "All required OpenGL 4.3 Core functions loaded");
	}
	return ok;
}

void EnableDebugLogging() {
	if (DebugMessageCallback) {
		glEnable(kDebugOutput);
		glEnable(kDebugOutputSynchronous);
		DebugMessageCallback(GlDebugCallback, nullptr);
		DG4_LOG_INFO("GL", "GL_KHR_debug callback enabled");
	} else {
		DG4_LOG_DEBUG("GL", "glDebugMessageCallback unavailable on this context");
	}
}

void PrintDeviceInfo() {
	auto safe_str = [](GLenum pname) -> const char* {
		const char* s = reinterpret_cast<const char*>(glGetString(pname));
		return s ? s : "unknown";
	};
	GLint64_t maj = 0, min = 0;
	if (GetInteger64v) {
		GetInteger64v(kMajorVersion, &maj);
		GetInteger64v(kMinorVersion, &min);
	}
	DG4_LOG_INFO("GL", "Version: ", maj, ".", min, " (", safe_str(GL_VERSION), ")");
	DG4_LOG_INFO("GL", "Vendor: ", safe_str(GL_VENDOR), " | Renderer: ", safe_str(GL_RENDERER));
	DG4_LOG_INFO("GL", "GLSL: ", safe_str(kShadingLanguageVersion));
	if (GetInteger64i_v) {
		GLint64_t cx = 0, cy = 0, cz = 0;
		GetInteger64i_v(kMaxComputeWorkGroupCount, 0, &cx);
		GetInteger64i_v(kMaxComputeWorkGroupCount, 1, &cy);
		GetInteger64i_v(kMaxComputeWorkGroupCount, 2, &cz);
		GLint64_t sx = 0, sy = 0, sz = 0;
		GetInteger64i_v(kMaxComputeWorkGroupSize, 0, &sx);
		GetInteger64i_v(kMaxComputeWorkGroupSize, 1, &sy);
		GetInteger64i_v(kMaxComputeWorkGroupSize, 2, &sz);
		DG4_LOG_INFO("GL", "Compute max groups=", cx, "x", cy, "x", cz,
			" | max local size=", sx, "x", sy, "x", sz);
	}
	if (GetInteger64v) {
		GLint64_t shm = 0, ssbo = 0;
		GetInteger64v(kMaxComputeSharedMemorySize, &shm);
		GetInteger64v(kMaxShaderStorageBlockSize, &ssbo);
		DG4_LOG_INFO("GL", "Compute shared mem=", shm, " B | max SSBO=", ssbo, " B");
	}
}

bool CheckErrors(const char* context) {
	bool ok = true;
	for (int i = 0; i < 16; ++i) {
		const GLenum err = glGetError();
		if (err == GL_NO_ERROR) break;
		DG4_LOG_ERROR("GL", "glGetError at [", (context ? context : "?"), "]: ",
			GlErrorName(err), " (0x", std::hex, err, std::dec, ")");
		ok = false;
	}
	return ok;
}

} // namespace gl
} // namespace dg4
