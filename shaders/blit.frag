#version 430 core

in vec2 v_uv;
layout(location = 0) out vec4 frag_color;

uniform sampler2DRect u_rendered_texture;
uniform sampler2D u_overlay_texture;
uniform int u_has_overlay;
uniform vec4 u_overlay_rect; // (x0, y0, width, height) in screen pixels, top-left origin

void main() {
	ivec2 sz = textureSize(u_rendered_texture);
	vec4 base = texture(u_rendered_texture, vec2(v_uv.x * sz.x, v_uv.y * sz.y));
	if (u_has_overlay != 0) {
		vec2 px = vec2(v_uv.x * sz.x, (1.0 - v_uv.y) * sz.y);
		vec2 rel = (px - u_overlay_rect.xy) / u_overlay_rect.zw;
		if (rel.x >= 0.0 && rel.x < 1.0 && rel.y >= 0.0 && rel.y < 1.0) {
			vec4 ov = texture(u_overlay_texture, rel);
			base.rgb = mix(base.rgb, ov.rgb, ov.a);
		}
	}
	frag_color = base;
}
