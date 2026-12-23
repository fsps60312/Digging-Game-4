#version 430 core

in vec2 v_uv;
layout(location = 0) out vec4 frag_color;

uniform sampler2DRect u_rendered_texture;

void main() {
	ivec2 sz = textureSize(u_rendered_texture);
	frag_color = texture(u_rendered_texture, vec2(v_uv.x * sz.x, v_uv.y * sz.y));
}
