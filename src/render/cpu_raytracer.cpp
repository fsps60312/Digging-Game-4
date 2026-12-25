#include "render/cpu_raytracer.hpp"

#include "assets/png_encoder.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <thread>

namespace dg4 {
namespace {

struct TraceHit {
	int32_t obj = -1;
	float t = FLT_MAX;
	Vec2f uv{ 0.0f, 0.0f };
	Vec3f n{ 0.0f, 1.0f, 0.0f };
	Vec3f geom_n{ 0.0f, 1.0f, 0.0f };
};

inline float FractF(float x) { return x - std::floor(x); }

// Interleaved Gradient Noise + R2 low-discrepancy sub-pixel jitter (matches shaders/raytrace.comp).
inline Vec2f SubpixelJitter(int px, int py, uint32_t seed) {
	const float ign = FractF(52.9829189f * FractF(0.06711056f * static_cast<float>(px) + 0.00583715f * static_cast<float>(py)));
	const float f = static_cast<float>(seed & 0xFFFFu);
	const float jx = FractF(ign + 0.7548776662f * f);
	const float jy = FractF(FractF(ign * 1.6180339887f + 0.317f) + 0.5698402910f * f);
	return Vec2f(jx, jy);
}

struct PixelWork {
	uint32_t primary_rays = 0;
	uint32_t shadow_rays = 0;
	uint32_t bvh4_nodes = 0;
	uint32_t tri_tests = 0;
	uint32_t backdrop_evals = 0;
	uint32_t layers = 0;
};

inline Vec3f SafeInvDir(const Vec3f& d) {
	auto inv = [](float v) {
		return std::abs(v) < 1e-12f ? (v >= 0.0f ? 1e12f : -1e12f) : (1.0f / v);
	};
	return Vec3f(inv(d.x), inv(d.y), inv(d.z));
}

inline void UnpackAxis(const Vec4u& b, float mn_out[4], float mx_out[4]) {
	mn_out[0] = HalfToFloat(static_cast<uint16_t>(b.x & 0xFFFFu));
	mn_out[1] = HalfToFloat(static_cast<uint16_t>(b.x >> 16u));
	mn_out[2] = HalfToFloat(static_cast<uint16_t>(b.y & 0xFFFFu));
	mn_out[3] = HalfToFloat(static_cast<uint16_t>(b.y >> 16u));
	mx_out[0] = HalfToFloat(static_cast<uint16_t>(b.z & 0xFFFFu));
	mx_out[1] = HalfToFloat(static_cast<uint16_t>(b.z >> 16u));
	mx_out[2] = HalfToFloat(static_cast<uint16_t>(b.w & 0xFFFFu));
	mx_out[3] = HalfToFloat(static_cast<uint16_t>(b.w >> 16u));
}

bool IntersectBvh4(
	const std::vector<BVH4NodeData>& nodes,
	const std::vector<Triangle>& tris,
	const Vec3f& origin,
	const Vec3f& dir,
	float max_t,
	int32_t skip_obj,
	bool skip_faint_smoke,
	bool any_hit,
	TraceHit& out_hit,
	PixelWork* work) {

	out_hit.obj = -1;
	out_hit.t = max_t;
	if (tris.empty() || nodes.empty()) return false;

	const Vec3f inv_dir = SafeInvDir(dir);
	int32_t stack_c[64];
	float stack_t[64];
	int sp = 0;
	int32_t cur = 0;

	while (true) {
		if (cur < 0) {
			const uint32_t u = ~static_cast<uint32_t>(cur);
			const int32_t first = static_cast<int32_t>(u & 0xFFFFFFu);
			const int32_t end = first + static_cast<int32_t>(u >> 24u);
			for (int32_t i = first; i < end; ++i) {
				if (i == skip_obj) continue;
				if (work) ++work->tri_tests;
				const Triangle& tri = tris[static_cast<size_t>(i)];
				const Vec3f v0(tri.v[0]);
				const Vec3f e1 = Vec3f(tri.v[1]) - v0;
				const Vec3f e2 = Vec3f(tri.v[2]) - v0;
				const Vec3f pvec = Cross(dir, e2);
				const float det = Dot(e1, pvec);
				if (det <= 1e-8f) continue;

				const float inv_det = 1.0f / det;
				const Vec3f o = origin - v0;
				const float s1 = Dot(o, pvec) * inv_det;
				if (s1 < 0.0f || s1 > 1.0f) continue;

				const Vec3f qvec = Cross(o, e1);
				const float s2 = Dot(dir, qvec) * inv_det;
				if (s2 < 0.0f || s1 + s2 > 1.0f) continue;

				const float t = Dot(e2, qvec) * inv_det;
				if (t > 0.0f && t < out_hit.t) {
					if (skip_faint_smoke && tri.alpha_scale < 0.25f) continue;
					out_hit.obj = i;
					out_hit.t = t;
					out_hit.uv = Vec2f(s1, s2);
					if (any_hit) return true;
				}
			}
		} else {
			if (work) ++work->bvh4_nodes;
			const BVH4NodeData& node = nodes[static_cast<size_t>(cur)];
			float mnx[4], mxx[4], mny[4], mxy[4], mnz[4], mxz[4];
			UnpackAxis(node.bx, mnx, mxx);
			UnpackAxis(node.by, mny, mxy);
			UnpackAxis(node.bz, mnz, mxz);

			int32_t best_c = 0;
			float best_t = FLT_MAX;
			for (int k = 0; k < 4; ++k) {
				const int32_t ch = node.child[k];
				if (ch == 0) continue;
				const float tx1 = (mnx[k] - origin.x) * inv_dir.x;
				const float tx2 = (mxx[k] - origin.x) * inv_dir.x;
				const float ty1 = (mny[k] - origin.y) * inv_dir.y;
				const float ty2 = (mxy[k] - origin.y) * inv_dir.y;
				const float tz1 = (mnz[k] - origin.z) * inv_dir.z;
				const float tz2 = (mxz[k] - origin.z) * inv_dir.z;

				const float tmin = std::max({ 0.0f, std::min(tx1, tx2), std::min(ty1, ty2), std::min(tz1, tz2) });
				const float tmax = std::min({ out_hit.t, std::max(tx1, tx2), std::max(ty1, ty2), std::max(tz1, tz2) });
				if (tmin <= tmax) {
					if (tmin < best_t) {
						if (best_c != 0 && sp < 64) {
							stack_c[sp] = best_c;
							stack_t[sp] = best_t;
							++sp;
						}
						best_c = ch;
						best_t = tmin;
					} else if (sp < 64) {
						stack_c[sp] = ch;
						stack_t[sp] = tmin;
						++sp;
					}
				}
			}
			if (best_c != 0) {
				cur = best_c;
				continue;
			}
		}

		bool popped = false;
		while (sp > 0) {
			--sp;
			if (stack_t[sp] < out_hit.t) {
				cur = stack_c[sp];
				popped = true;
				break;
			}
		}
		if (!popped) break;
	}

	if (out_hit.obj >= 0 && !any_hit) {
		const Triangle& tri = tris[static_cast<size_t>(out_hit.obj)];
		const Vec3f v0(tri.v[0]);
		const Vec3f geom_n = SafeNormalize(Cross(Vec3f(tri.v[1]) - v0, Vec3f(tri.v[2]) - v0), Vec3f(0.0f, 1.0f, 0.0f));
		out_hit.geom_n = geom_n;
		if (tri.has_normals) {
			const float w0 = 1.0f - out_hit.uv.x - out_hit.uv.y;
			const Vec3f sn =
				Vec3f(tri.n[0]) * w0 +
				Vec3f(tri.n[1]) * out_hit.uv.x +
				Vec3f(tri.n[2]) * out_hit.uv.y;
			out_hit.n = SafeNormalize(sn, geom_n);
		} else {
			out_hit.n = geom_n;
		}
		return true;
	}
	return false;
}

Vec3f SampleTexture(const std::vector<Vec4f>& atlas, const Vec3i& info, const Vec2f& uv, bool bilinear) {
	if (info.z < 0 || info.x <= 0 || info.y <= 0) return Vec3f(1.0f, 0.0f, 1.0f);
	const int w = info.x;
	const int h = info.y;
	if (!bilinear) {
		const int x = std::clamp(static_cast<int>(std::round(uv.x * static_cast<float>(w - 1))), 0, w - 1);
		const int y = std::clamp(static_cast<int>(std::round(uv.y * static_cast<float>(h - 1))), 0, h - 1);
		const size_t idx = static_cast<size_t>(info.z) + static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
		if (idx >= atlas.size()) return Vec3f(1.0f, 0.0f, 1.0f);
		return Vec3f(atlas[idx].x, atlas[idx].y, atlas[idx].z);
	}
	const float cu = std::clamp(uv.x, 0.0f, 1.0f);
	const float cv = std::clamp(uv.y, 0.0f, 1.0f);
	const float fx = cu * static_cast<float>(w - 1);
	const float fy = cv * static_cast<float>(h - 1);
	const int x0 = static_cast<int>(std::floor(fx));
	const int y0 = static_cast<int>(std::floor(fy));
	const int x1 = std::min(x0 + 1, w - 1);
	const int y1 = std::min(y0 + 1, h - 1);
	const float tx = fx - static_cast<float>(x0);
	const float ty = fy - static_cast<float>(y0);
	auto fetch = [&](int x, int y) -> Vec3f {
		const size_t idx = static_cast<size_t>(info.z) + static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
		if (idx >= atlas.size()) return Vec3f(1.0f, 0.0f, 1.0f);
		return Vec3f(atlas[idx].x, atlas[idx].y, atlas[idx].z);
	};
	const Vec3f c00 = fetch(x0, y0);
	const Vec3f c10 = fetch(x1, y0);
	const Vec3f c01 = fetch(x0, y1);
	const Vec3f c11 = fetch(x1, y1);
	const Vec3f top = c00 + (c10 - c00) * tx;
	const Vec3f bot = c01 + (c11 - c01) * tx;
	return top + (bot - top) * ty;
}

Vec3f ShadeDirectional(
	const RenderScene& scene,
	const std::vector<BVH4NodeData>& nodes,
	const std::vector<Triangle>& tris,
	const Vec3f& pos,
	const Vec3f& dir,
	const Vec3f& n,
	const Vec3f& geom_n,
	int32_t skip_obj,
	const Vec3f& diffuse,
	const Vec3f& specular,
	float ks_exp,
	bool cast_shadows,
	PixelWork* work) {

	const SkyState& sky = scene.Sky();
	if (!sky::SunReaches(sky, pos)) return Vec3f(0.0f);

	const float cam_dist = Length(pos - Vec3f(scene.Camera().position));
	const float max_coord = std::max({ std::abs(pos.x), std::abs(pos.y), std::abs(pos.z) });
	const float bias = std::max(1e-3f, 2e-4f * cam_dist + 2e-6f * max_coord);
	Vec3f ret(0.0f);
	if (std::max({ sky.sun_color.x, sky.sun_color.y, sky.sun_color.z }) > 0.001f) {
		const float ndl = Dot(n, sky.sun_dir);
		if (ndl > 0.0f) {
			const Vec3f h = SafeNormalize(-dir + sky.sun_dir, sky.sun_dir);
			const float spec = std::pow(std::clamp(Dot(n, h), 0.0f, 1.0f), ks_exp);
			const Vec3f contrib = (diffuse * std::min(ndl, 1.0f) + specular * spec) * sky.sun_color;
			if (!cast_shadows) {
				ret += contrib;
			} else {
				if (work) ++work->shadow_rays;
				TraceHit shadow;
				if (!IntersectBvh4(nodes, tris, pos + (geom_n + sky.sun_dir) * bias, sky.sun_dir, 2000.0f, skip_obj, true, true, shadow, work)) {
					ret += contrib;
				}
			}
		}
	}
	if (std::max({ sky.moon_color.x, sky.moon_color.y, sky.moon_color.z }) > 0.001f) {
		const float ndl = Dot(n, sky.moon_dir);
		if (ndl > 0.0f) {
			const Vec3f h = SafeNormalize(-dir + sky.moon_dir, sky.moon_dir);
			const float spec = std::pow(std::clamp(Dot(n, h), 0.0f, 1.0f), ks_exp);
			const Vec3f contrib = (diffuse * std::min(ndl, 1.0f) + specular * spec) * sky.moon_color;
			if (!cast_shadows) {
				ret += contrib;
			} else {
				if (work) ++work->shadow_rays;
				TraceHit shadow;
				if (!IntersectBvh4(nodes, tris, pos + (geom_n + sky.moon_dir) * bias, sky.moon_dir, 2000.0f, skip_obj, true, true, shadow, work)) {
					ret += contrib;
				}
			}
		}
	}
	return ret;
}

Vec3f ShadePhong(
	const RenderScene& scene,
	const std::vector<BVH4NodeData>& nodes,
	const std::vector<Triangle>& tris,
	const Vec3f& hit_pos,
	const Vec3f& ray_dir,
	const TraceHit& hit,
	bool cast_shadows,
	PixelWork* work) {

	const Triangle& tri = tris[static_cast<size_t>(hit.obj)];
	const auto& mtls = scene.Materials();
	const int32_t mid = (tri.material_id >= 0 && static_cast<size_t>(tri.material_id) < mtls.size()) ? tri.material_id : 0;
	const Material& mtl = mtls[static_cast<size_t>(mid)];

	Vec3f ambient = mtl.ambient;
	Vec3f diffuse = mtl.diffuse;
	if (mtl.diffuse_texture.z != -1) {
		const Vec2f tex_uv = tri.uv[1] * hit.uv.x + tri.uv[2] * hit.uv.y + tri.uv[0] * (1.0f - hit.uv.x - hit.uv.y);
		diffuse = SampleTexture(scene.TexturePixels(), mtl.diffuse_texture, tex_uv, mtl.bilinear_filter);
		ambient = diffuse * 0.5f;
	}

	const SkyState& sky = scene.Sky();
	const float hemi = 0.76f + (1.12f - 0.76f) * (hit.n.y * 0.5f + 0.5f);
	Vec3f ret = ambient * sky::AmbientScale(sky, hit_pos) * hemi;
	ret += ShadeDirectional(scene, nodes, tris, hit_pos, ray_dir, hit.n, hit.geom_n, hit.obj, diffuse, mtl.specular, mtl.specular_exp, cast_shadows, work);
	const float cam_dist = Length(hit_pos - Vec3f(scene.Camera().position));
	const float max_coord = std::max({ std::abs(hit_pos.x), std::abs(hit_pos.y), std::abs(hit_pos.z) });
	const float pt_bias = std::max(1e-3f, 1e-4f * cam_dist + 2e-6f * max_coord);
	for (const PointLight& l : scene.Lights()) {
		const Vec3f light_pos(l.position);
		const Vec3f to_light = light_pos - hit_pos;
		const float n_dot_to_light = Dot(hit.n, to_light);
		if (n_dot_to_light <= 0.0f) continue;

		const float dist_sq = Dot(to_light, to_light);
		const float dist = std::sqrt(dist_sq);
		if (dist < 1e-6f) continue;
		const Vec3f light_dir = to_light / dist;

		const Vec3f h = SafeNormalize(-ray_dir + light_dir, light_dir);
		const float diff_factor = std::min(n_dot_to_light / dist, 1.0f);
		const float spec_factor = std::pow(std::clamp(Dot(hit.n, h), 0.0f, 1.0f), mtl.specular_exp);
		const float atten = static_cast<float>(l.power) / std::max(dist_sq, 1e-4f);
		const Vec3f contrib = (diffuse * diff_factor + mtl.specular * spec_factor) * atten;
		if (std::max({ contrib.x, contrib.y, contrib.z }) < 0.01f) continue;

		if (!cast_shadows) {
			ret += contrib;
		} else {
			if (work) ++work->shadow_rays;
			const Vec3f so = hit_pos + hit.geom_n * pt_bias;
			TraceHit shadow;
			if (!IntersectBvh4(nodes, tris, so, light_dir, std::max(dist - pt_bias, 1e-4f), hit.obj, true, true, shadow, work)) {
				ret += contrib;
			}
		}
	}
	if (sky.enabled && hit_pos.z < sky.slab_back_z - 0.5f) {
		ret = sky::ApplyAerialHaze(sky, ret, cam_dist);
	}
	return ret;
}

Vec3f BackgroundColor(const SkyState& sky, const Vec3f& orig, const Vec3f& dir, const CpuRenderOptions& opts, PixelWork* work) {
	if (sky.enabled) {
		if (work) ++work->backdrop_evals;
		return sky::Backdrop(sky, orig, dir);
	}
	if (!opts.sky_gradient) return Vec3f(0.0f);
	const float t = std::clamp(dir.y * 0.5f + 0.5f, 0.0f, 1.0f);
	return opts.sky_horizon * (1.0f - t) + opts.sky_top * t;
}

Vec3f TracePrimaryRay(
	const RenderScene& scene,
	const std::vector<BVH4NodeData>& nodes,
	const std::vector<Triangle>& tris,
	const Vec3f& eye,
	const Vec3f& dir,
	const CpuRenderOptions& opts,
	PixelWork* work) {

	Vec3f rgb(0.0f);
	Vec3f pos = eye;
	float intensity = 1.0f;
	int32_t prev_obj = -1;

	const SkyState& sky = scene.Sky();
	const auto& mtls = scene.Materials();
	for (int layer = 0; layer < 8 && intensity > 0.1f; ++layer) {
		if (work) {
			++work->primary_rays;
			++work->layers;
		}
		TraceHit hit;
		if (!IntersectBvh4(nodes, tris, pos, dir, FLT_MAX, prev_obj, false, false, hit, work)) {
			return rgb + BackgroundColor(sky, pos, dir, opts, work) * intensity;
		}
		const Triangle& tri = tris[static_cast<size_t>(hit.obj)];
		const int32_t mid = (tri.material_id >= 0 && static_cast<size_t>(tri.material_id) < mtls.size()) ? tri.material_id : 0;
		const float alpha = std::clamp(mtls[static_cast<size_t>(mid)].alpha * tri.alpha_scale, 0.0f, 1.0f);
		const float weight = intensity * alpha;
		const bool cast_shadows = (alpha >= 0.25f) && (weight >= 0.05f);
		const Vec3f hit_pos = pos + dir * hit.t;
		rgb += ShadePhong(scene, nodes, tris, hit_pos, dir, hit, cast_shadows, work) * weight;
		intensity *= (1.0f - alpha);
		prev_obj = hit.obj;
		const float cont_eps = std::max(1e-3f, 2e-6f * std::max({ std::abs(hit_pos.x), std::abs(hit_pos.y), std::abs(hit_pos.z) }));
		pos = hit_pos + dir * cont_eps;
	}

	if (intensity > 0.1f) {
		if (work) {
			++work->primary_rays;
			++work->layers;
		}
		TraceHit hit;
		if (IntersectBvh4(nodes, tris, pos, dir, FLT_MAX, prev_obj, true, false, hit, work)) {
			const Vec3f hit_pos = pos + dir * hit.t;
			rgb += ShadePhong(scene, nodes, tris, hit_pos, dir, hit, true, work) * intensity;
		} else {
			rgb += BackgroundColor(sky, pos, dir, opts, work) * intensity;
		}
	}
	return rgb;
}

inline uint8_t ToU8(float v) {
	return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
}

} // namespace

void CpuRaytracer::Render(RenderScene& scene, const CpuRenderOptions& opts, std::vector<uint8_t>& out_rgba,
	CpuTraceStats* out_stats) {
	const int w = std::max(1, opts.width);
	const int h = std::max(1, opts.height);
	out_rgba.assign(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u, 255u);
	if (out_stats) *out_stats = CpuTraceStats{};

	bvh_.enable_sbvh = opts.enable_sbvh;
	bvh_.Build(scene.Triangles());
	const auto& nodes = bvh_.Nodes4();
	const auto& tris = scene.Triangles();

	const CameraState& cam = scene.Camera();
	const Vec3f eye(cam.position);
	const Vec3f view = SafeNormalize(Vec3f(cam.direction), Vec3f(0.0f, 0.0f, -1.0f));
	const Vec3f up_in = SafeNormalize(Vec3f(cam.up), Vec3f(0.0f, 1.0f, 0.0f));
	const Vec3f dx = SafeNormalize(Cross(view, up_in), Vec3f(1.0f, 0.0f, 0.0f));
	const Vec3f up_screen = SafeNormalize(Cross(dx, view), Vec3f(0.0f, 1.0f, 0.0f));
	const float focal = (static_cast<float>(w) * 0.5f) / std::tan(static_cast<float>(cam.fov) * 0.5f);
	const Vec3f center = eye + view * focal;

	auto render_rows = [&](int y0, int y1, CpuTraceStats* local_stats) {
		for (int py = y0; py < y1; ++py) {
			for (int px = 0; px < w; ++px) {
				Vec3f col(0.0f);
				PixelWork work;
				PixelWork* work_ptr = local_stats ? &work : nullptr;
				const Vec2f dither_jit = opts.jitter_subpixel ? SubpixelJitter(px, py, opts.frame_seed) : Vec2f(0.5f, 0.5f);
				if (opts.ssaa_2x) {
					for (int sy = 0; sy < 2; ++sy) {
						for (int sx = 0; sx < 2; ++sx) {
							const Vec2f sj = opts.jitter_subpixel ? SubpixelJitter(px * 2 + sx, py * 2 + sy, opts.frame_seed) : Vec2f(0.5f, 0.5f);
							const float fx = (static_cast<float>(px) + (static_cast<float>(sx) + sj.x) * 0.5f) - static_cast<float>(w) * 0.5f;
							const float fy = static_cast<float>(h) * 0.5f - (static_cast<float>(py) + (static_cast<float>(sy) + sj.y) * 0.5f);
							const Vec3f dir = SafeNormalize(center + dx * fx + up_screen * fy - eye, view);
							col += TracePrimaryRay(scene, nodes, tris, eye, dir, opts, work_ptr);
						}
					}
					col *= 0.25f;
				} else {
					const float ox = opts.jitter_subpixel ? (0.5f + (dither_jit.x - 0.5f) * 0.7f) : 0.5f;
					const float oy = opts.jitter_subpixel ? (0.5f + (dither_jit.y - 0.5f) * 0.7f) : 0.5f;
					const float fx = (static_cast<float>(px) + ox) - static_cast<float>(w) * 0.5f;
					const float fy = static_cast<float>(h) * 0.5f - (static_cast<float>(py) + oy);
					const Vec3f dir = SafeNormalize(center + dx * fx + up_screen * fy - eye, view);
					col = TracePrimaryRay(scene, nodes, tris, eye, dir, opts, work_ptr);
				}
				const float dither = (dither_jit.x + dither_jit.y - 1.0f) * (0.5f / 255.0f);
				col.x += dither;
				col.y += dither;
				col.z += dither;

				if (local_stats) {
					++local_stats->pixels;
					local_stats->primary_rays += work.primary_rays;
					local_stats->shadow_rays += work.shadow_rays;
					local_stats->bvh4_node_visits += work.bvh4_nodes;
					local_stats->tri_tests += work.tri_tests;
					local_stats->backdrop_evals += work.backdrop_evals;
					local_stats->max_bvh4_nodes_per_pixel = std::max(local_stats->max_bvh4_nodes_per_pixel, work.bvh4_nodes);
					local_stats->max_tri_tests_per_pixel = std::max(local_stats->max_tri_tests_per_pixel, work.tri_tests);
					local_stats->max_shadow_rays_per_pixel = std::max(local_stats->max_shadow_rays_per_pixel, work.shadow_rays);
					local_stats->max_layers_per_pixel = std::max(local_stats->max_layers_per_pixel, work.layers);
				}

				const size_t idx = (static_cast<size_t>(py) * static_cast<size_t>(w) + static_cast<size_t>(px)) * 4u;
				out_rgba[idx + 0] = ToU8(col.x);
				out_rgba[idx + 1] = ToU8(col.y);
				out_rgba[idx + 2] = ToU8(col.z);
				out_rgba[idx + 3] = 255u;
			}
		}
	};

	const unsigned int hw = std::thread::hardware_concurrency();
	const int num_threads = std::clamp(static_cast<int>(hw == 0 ? 4 : hw), 1, std::max(1, h / 16));
	if (num_threads <= 1) {
		render_rows(0, h, out_stats);
		return;
	}

	std::vector<CpuTraceStats> worker_stats;
	if (out_stats) worker_stats.resize(static_cast<size_t>(num_threads));
	std::vector<std::thread> workers;
	workers.reserve(static_cast<size_t>(num_threads));
	const int rows_per = (h + num_threads - 1) / num_threads;
	for (int t = 0; t < num_threads; ++t) {
		const int y0 = t * rows_per;
		const int y1 = std::min(h, y0 + rows_per);
		if (y0 >= y1) break;
		CpuTraceStats* ls = out_stats ? &worker_stats[static_cast<size_t>(t)] : nullptr;
		workers.emplace_back(render_rows, y0, y1, ls);
	}
	for (std::thread& th : workers) {
		th.join();
	}
	if (out_stats) {
		for (const CpuTraceStats& ls : worker_stats) {
			out_stats->pixels += ls.pixels;
			out_stats->primary_rays += ls.primary_rays;
			out_stats->shadow_rays += ls.shadow_rays;
			out_stats->bvh4_node_visits += ls.bvh4_node_visits;
			out_stats->tri_tests += ls.tri_tests;
			out_stats->backdrop_evals += ls.backdrop_evals;
			out_stats->max_bvh4_nodes_per_pixel = std::max(out_stats->max_bvh4_nodes_per_pixel, ls.max_bvh4_nodes_per_pixel);
			out_stats->max_tri_tests_per_pixel = std::max(out_stats->max_tri_tests_per_pixel, ls.max_tri_tests_per_pixel);
			out_stats->max_shadow_rays_per_pixel = std::max(out_stats->max_shadow_rays_per_pixel, ls.max_shadow_rays_per_pixel);
			out_stats->max_layers_per_pixel = std::max(out_stats->max_layers_per_pixel, ls.max_layers_per_pixel);
		}
	}
}

bool CpuRaytracer::RenderToPng(RenderScene& scene, const CpuRenderOptions& opts,
	const std::string& png_path, std::string* out_error) {
	std::vector<uint8_t> rgba;
	Render(scene, opts, rgba);
	return WritePngFile(png_path, std::max(1, opts.width), std::max(1, opts.height), rgba, out_error);
}

} // namespace dg4
