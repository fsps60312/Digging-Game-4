#include "render/shader.hpp"
#include "core/log.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <vector>

namespace dg4 {

namespace {

bool ReadTextFile(const std::string& path, std::string& out, std::string* err) {
	std::ifstream file(path);
	if (!file) {
		if (err) *err = "cannot open shader file: " + path;
		return false;
	}
	std::ostringstream ss;
	ss << file.rdbuf();
	out = ss.str();
	return true;
}

GLuint CompileStage(GLenum type, const std::string& source, const std::string& label, std::string* err) {
	const GLuint shader = gl::CreateShader(type);
	const char* ptr = source.c_str();
	gl::ShaderSource(shader, 1, &ptr, nullptr);
	gl::CompileShader(shader);

	GLint ok = GL_FALSE;
	gl::GetShaderiv(shader, gl::kCompileStatus, &ok);
	GLint log_len = 0;
	gl::GetShaderiv(shader, gl::kInfoLogLength, &log_len);
	std::string info_log;
	if (log_len > 1) {
		std::vector<char> log(static_cast<size_t>(log_len), '\0');
		gl::GetShaderInfoLog(shader, log_len, nullptr, log.data());
		info_log = log.data();
	}
	if (ok != GL_TRUE) {
		const std::string msg = "shader compile failed (" + label + "):\n" + info_log;
		DG4_LOG_ERROR("SHADER", msg);
		if (err) *err = msg;
		gl::DeleteShader(shader);
		return 0;
	}
	if (!info_log.empty()) {
		DG4_LOG_WARN("SHADER", "Compile info log (", label, "):\n", info_log);
	} else {
		DG4_LOG_INFO("SHADER", "Compiled ", label);
	}
	return shader;
}

bool LinkProgramStages(GLuint program, const std::string& label, std::string* err) {
	gl::LinkProgram(program);
	GLint ok = GL_FALSE;
	gl::GetProgramiv(program, gl::kLinkStatus, &ok);
	GLint log_len = 0;
	gl::GetProgramiv(program, gl::kInfoLogLength, &log_len);
	std::string info_log;
	if (log_len > 1) {
		std::vector<char> log(static_cast<size_t>(log_len), '\0');
		gl::GetProgramInfoLog(program, log_len, nullptr, log.data());
		info_log = log.data();
	}
	if (ok != GL_TRUE) {
		const std::string msg = "shader link failed (" + label + "):\n" + info_log;
		DG4_LOG_ERROR("SHADER", msg);
		if (err) *err = msg;
		return false;
	}
	if (!info_log.empty()) {
		DG4_LOG_WARN("SHADER", "Link info log (", label, "):\n", info_log);
	} else {
		DG4_LOG_INFO("SHADER", "Linked program (", label, ")");
	}
	return true;
}

} // namespace

ShaderProgram::~ShaderProgram() {
	Destroy();
}

void ShaderProgram::Destroy() {
	if (program_ != 0 && gl::DeleteProgram) {
		gl::DeleteProgram(program_);
		program_ = 0;
	}
	uniform_cache_.clear();
}

bool ShaderProgram::LoadCompute(const std::string& compute_path, std::string* out_error) {
	Destroy();
	std::string src;
	if (!ReadTextFile(compute_path, src, out_error)) return false;

	const GLuint cs = CompileStage(gl::kComputeShader, src, compute_path, out_error);
	if (cs == 0) return false;

	program_ = gl::CreateProgram();
	gl::AttachShader(program_, cs);
	const bool ok = LinkProgramStages(program_, compute_path, out_error);
	gl::DeleteShader(cs);
	if (!ok) {
		Destroy();
		return false;
	}
	return true;
}

bool ShaderProgram::LoadGraphics(const std::string& vertex_path, const std::string& fragment_path, std::string* out_error) {
	Destroy();
	std::string vs_src, fs_src;
	if (!ReadTextFile(vertex_path, vs_src, out_error)) return false;
	if (!ReadTextFile(fragment_path, fs_src, out_error)) return false;

	const GLuint vs = CompileStage(gl::kVertexShader, vs_src, vertex_path, out_error);
	if (vs == 0) return false;
	const GLuint fs = CompileStage(gl::kFragmentShader, fs_src, fragment_path, out_error);
	if (fs == 0) {
		gl::DeleteShader(vs);
		return false;
	}

	program_ = gl::CreateProgram();
	gl::AttachShader(program_, vs);
	gl::AttachShader(program_, fs);
	const bool ok = LinkProgramStages(program_, vertex_path + " + " + fragment_path, out_error);
	gl::DeleteShader(vs);
	gl::DeleteShader(fs);
	if (!ok) {
		Destroy();
		return false;
	}
	return true;
}

void ShaderProgram::Use() const {
	gl::UseProgram(program_);
}

void ShaderProgram::Unuse() const {
	gl::UseProgram(0);
}

GLint ShaderProgram::Uniform(const std::string& name) {
	auto it = uniform_cache_.find(name);
	if (it != uniform_cache_.end()) return it->second;
	const GLint loc = gl::GetUniformLocation(program_, name.c_str());
	uniform_cache_[name] = loc;
	return loc;
}

} // namespace dg4
