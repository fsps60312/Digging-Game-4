#pragma once

#include "render/gl_loader.hpp"

#include <string>
#include <unordered_map>

namespace dg4 {

class ShaderProgram {
public:
	ShaderProgram() = default;
	~ShaderProgram();

	ShaderProgram(const ShaderProgram&) = delete;
	ShaderProgram& operator=(const ShaderProgram&) = delete;

	bool LoadCompute(const std::string& compute_path, std::string* out_error = nullptr);
	bool LoadGraphics(const std::string& vertex_path, const std::string& fragment_path, std::string* out_error = nullptr);
	void Destroy();

	void Use() const;
	void Unuse() const;
	GLint Uniform(const std::string& name);

	GLuint Handle() const { return program_; }

private:
	GLuint program_ = 0;
	std::unordered_map<std::string, GLint> uniform_cache_;
};

} // namespace dg4
