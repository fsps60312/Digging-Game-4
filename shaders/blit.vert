#version 430 core

out vec2 v_uv;

// Fullscreen triangle via gl_VertexID (no VBO needed)
void main() {
	vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
	v_uv = 0.5 * (pos + 1.0);
	gl_Position = vec4(pos, 0.0, 1.0);
}
