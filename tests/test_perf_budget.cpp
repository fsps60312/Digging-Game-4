#include "test_harness.hpp"

#include "core/constants.hpp"
#include "render/cpu_raytracer.hpp"
#include "render/render_scene.hpp"
#include "render/sky_model.hpp"
#include "world/world.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace dg4_test {
namespace {

std::string ReadFileText(const std::string& path) {
	std::ifstream ifs(path);
	if (!ifs) return {};
	std::ostringstream oss;
	oss << ifs.rdbuf();
	return oss.str();
}

// Removes C/C++/GLSL `//` line comments and `/* ... */` block comments while preserving newlines.
std::string StripComments(const std::string& src) {
	std::string out;
	out.reserve(src.size());
	const size_t n = src.size();
	for (size_t i = 0; i < n; ++i) {
		if (i + 1 < n && src[i] == '/' && src[i + 1] == '/') {
			while (i < n && src[i] != '\n') ++i;
			if (i < n) out.push_back('\n');
		} else if (i + 1 < n && src[i] == '/' && src[i + 1] == '*') {
			i += 2;
			while (i + 1 < n && !(src[i] == '*' && src[i + 1] == '/')) {
				if (src[i] == '\n') out.push_back('\n');
				++i;
			}
			if (i + 1 < n) ++i;
		} else {
			out.push_back(src[i]);
		}
	}
	return out;
}

size_t CountNonBlankLines(const std::string& stripped) {
	size_t count = 0;
	bool has_non_ws = false;
	for (char c : stripped) {
		if (c == '\n') {
			if (has_non_ws) ++count;
			has_non_ws = false;
		} else if (!std::isspace(static_cast<unsigned char>(c))) {
			has_non_ws = true;
		}
	}
	if (has_non_ws) ++count;
	return count;
}

bool IsIdentChar(char c) {
	return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

size_t CountWordOccurrences(const std::string& text, std::string_view token) {
	size_t count = 0;
	size_t pos = 0;
	while ((pos = text.find(token, pos)) != std::string::npos) {
		const bool left_ok = (pos == 0) || !IsIdentChar(text[pos - 1]);
		const bool right_ok = (pos + token.size() >= text.size()) || !IsIdentChar(text[pos + token.size()]);
		if (left_ok && right_ok) ++count;
		pos += token.size();
	}
	return count;
}

size_t CountSubstr(const std::string& text, std::string_view token) {
	size_t count = 0;
	size_t pos = 0;
	while ((pos = text.find(token, pos)) != std::string::npos) {
		++count;
		pos += token.size();
	}
	return count;
}

// Extracts the brace-matched body `{ ... }` of a function definition matching `signature_needle`.
std::string ExtractFunctionBody(const std::string& stripped, std::string_view signature_needle) {
	size_t pos = stripped.find(signature_needle);
	if (pos == std::string::npos) return {};
	size_t brace = stripped.find('{', pos + signature_needle.size());
	if (brace == std::string::npos) return {};
	int depth = 0;
	for (size_t i = brace; i < stripped.size(); ++i) {
		if (stripped[i] == '{') ++depth;
		else if (stripped[i] == '}') {
			--depth;
			if (depth == 0) {
				return stripped.substr(brace, i - brace + 1);
			}
		}
	}
	return {};
}

// Scans every `for (...)` header and returns the largest constant numeric upper bound found.
int MaxForLoopConstantBound(const std::string& text, int& out_loop_count) {
	out_loop_count = 0;
	int max_bound = 0;
	size_t pos = 0;
	while ((pos = text.find("for", pos)) != std::string::npos) {
		const bool left_ok = (pos == 0) || !IsIdentChar(text[pos - 1]);
		const bool right_ok = (pos + 3 >= text.size()) || !IsIdentChar(text[pos + 3]);
		if (!left_ok || !right_ok) {
			pos += 3;
			continue;
		}
		size_t lp = text.find('(', pos + 3);
		if (lp == std::string::npos) break;
		int pdepth = 0;
		size_t rp = lp;
		for (; rp < text.size(); ++rp) {
			if (text[rp] == '(') ++pdepth;
			else if (text[rp] == ')') {
				--pdepth;
				if (pdepth == 0) break;
			}
		}
		if (rp >= text.size()) break;
		++out_loop_count;
		const std::string header = text.substr(lp + 1, rp - lp - 1);
		// Parse the condition segment (between first and second ';') for `< N` or `<= N`.
		const size_t s1 = header.find(';');
		const size_t s2 = (s1 != std::string::npos) ? header.find(';', s1 + 1) : std::string::npos;
		if (s1 != std::string::npos && s2 != std::string::npos) {
			const std::string cond = header.substr(s1 + 1, s2 - s1 - 1);
			for (size_t i = 0; i < cond.size(); ++i) {
				if (cond[i] == '<') {
					size_t j = i + 1;
					const bool inclusive = (j < cond.size() && cond[j] == '=');
					if (inclusive) ++j;
					while (j < cond.size() && std::isspace(static_cast<unsigned char>(cond[j]))) ++j;
					if (j < cond.size() && std::isdigit(static_cast<unsigned char>(cond[j]))) {
						int val = 0;
						while (j < cond.size() && std::isdigit(static_cast<unsigned char>(cond[j]))) {
							val = val * 10 + (cond[j] - '0');
							++j;
						}
						if (inclusive) ++val;
						max_bound = std::max(max_bound, val);
					}
				}
			}
		}
		pos = rp + 1;
	}
	return max_bound;
}

size_t ComputeUploadBytes(
	const std::vector<dg4::TriangleGeomData>& geom,
	const std::vector<dg4::TriangleAttrData>& attr,
	const std::vector<dg4::GpuMaterialData>& mtls,
	const std::vector<uint32_t>& lights,
	size_t bvh4_nodes) {
	return geom.size() * sizeof(dg4::TriangleGeomData) +
	       attr.size() * sizeof(dg4::TriangleAttrData) +
	       mtls.size() * sizeof(dg4::GpuMaterialData) +
	       lights.size() * sizeof(uint32_t) +
	       bvh4_nodes * sizeof(dg4::BVH4NodeData);
}

void CheckShaderComplexityAndPipelineGuards() {
	using namespace dg4;

	const std::string shader_raw = ReadFileText("shaders/raytrace.comp");
	EXPECT_TRUE(!shader_raw.empty());
	const std::string shader = StripComments(shader_raw);
	const size_t code_lines = CountNonBlankLines(shader);

	const size_t sky_start = shader.find("uint SkyPcg(");
	const size_t sky_end = shader.find("vec3 ShadeDirectional(");
	EXPECT_TRUE(sky_start != std::string::npos && sky_end != std::string::npos && sky_end > sky_start);
	const std::string sky_sec = (sky_start != std::string::npos && sky_end != std::string::npos && sky_end > sky_start)
		? shader.substr(sky_start, sky_end - sky_start)
		: std::string{};

	const size_t sky_whiles = CountWordOccurrences(sky_sec, "while");
	int sky_for_count = 0;
	const int sky_max_for = MaxForLoopConstantBound(sky_sec, sky_for_count);

	const std::string ocean_body = ExtractFunctionBody(shader, "vec3 SkyShadeCurvedOcean(");
	const std::string dome_body = ExtractFunctionBody(shader, "vec3 SkyDomeColor(");
	const std::string backdrop_body = ExtractFunctionBody(shader, "vec3 SkyBackdrop(");
	const std::string raytrace_body = ExtractFunctionBody(shader, "vec3 RayTracing(");
	EXPECT_TRUE(!ocean_body.empty() && !dome_body.empty() && !backdrop_body.empty() && !raytrace_body.empty());

	const size_t ocean_loops = CountWordOccurrences(ocean_body, "for") + CountWordOccurrences(ocean_body, "while");
	const size_t ocean_noise2 = CountSubstr(ocean_body, "SkyNoise2(");
	const size_t ocean_fbm = CountSubstr(ocean_body, "SkyFbm2(") + CountSubstr(ocean_body, "SkyRidge2(");

	const size_t dome_loops = CountWordOccurrences(dome_body, "for") + CountWordOccurrences(dome_body, "while");
	const size_t dome_fbm2 = CountSubstr(dome_body, "SkyFbm2(");
	const size_t dome_ridge2 = CountSubstr(dome_body, "SkyRidge2(");

	const size_t backdrop_loops = CountWordOccurrences(backdrop_body, "for") + CountWordOccurrences(backdrop_body, "while");
	const size_t backdrop_noise =
		CountSubstr(backdrop_body, "SkyNoise") +
		CountSubstr(backdrop_body, "SkyFbm") +
		CountSubstr(backdrop_body, "SkyRidge");

	const bool has_layer_cap = raytrace_body.find("layer < 8") != std::string::npos;

	const std::string renderer_raw = ReadFileText("src/render/raytracer_renderer.cpp");
	EXPECT_TRUE(!renderer_raw.empty());
	const std::string renderer = StripComments(renderer_raw);
	size_t orphan_uploads = 0;
	if (renderer.find("upload_stream") != std::string::npos &&
	    renderer.find("nullptr, gl::kStreamDraw") != std::string::npos &&
	    renderer.find("gl::BufferSubData(") != std::string::npos) {
		orphan_uploads = CountSubstr(renderer, "upload_stream(");
	} else {
		orphan_uploads = CountSubstr(renderer, "nullptr, gl::kStreamDraw");
	}

	std::cout << "  [PERF-BENCH] Shader guards: code_lines=" << code_lines << " (<=1150)"
	          << " | sky_while=" << sky_whiles << " (==0)"
	          << " | sky_max_for=" << sky_max_for << " (<=16, loops=" << sky_for_count << ")"
	          << " | ocean_noise2=" << ocean_noise2 << " (<=4, loops=" << ocean_loops << ")"
	          << " | dome_fbm2=" << dome_fbm2 << " (<=3, loops=" << dome_loops << ")"
	          << " | orphan_ssbos=" << orphan_uploads << " (>=5)\n";

	EXPECT_TRUE(code_lines <= 1150);
	EXPECT_TRUE(sky_whiles == 0);
	EXPECT_TRUE(sky_max_for <= 16);
	EXPECT_TRUE(ocean_loops == 0 && ocean_noise2 <= 4 && ocean_fbm == 0);
	EXPECT_TRUE(dome_loops == 0 && dome_fbm2 <= 3 && dome_ridge2 == 0);
	EXPECT_TRUE(backdrop_loops == 0 && backdrop_noise == 0);
	EXPECT_TRUE(has_layer_cap);
	EXPECT_TRUE(orphan_uploads >= 5);
}

struct ViewBudgetResult {
	size_t input_tris = 0;
	size_t sorted_tris = 0;
	size_t bvh4_nodes = 0;
	int bvh4_depth = 0;
	size_t upload_bytes = 0;
	dg4::CpuTraceStats stats{};
};

ViewBudgetResult RunViewBudget(
	dg4::World& world,
	dg4::RenderScene& scene,
	dg4::CpuRaytracer& rt,
	const dg4::CameraState& cam,
	std::vector<uint8_t>& rgba,
	std::vector<dg4::TriangleGeomData>& geom,
	std::vector<dg4::TriangleAttrData>& attr,
	std::vector<dg4::GpuMaterialData>& mtls,
	std::vector<uint32_t>& lights) {
	constexpr int kW = 160;
	constexpr int kH = 100;
	ViewBudgetResult res;
	world.ExtractRenderScene(scene, cam, kW, kH);
	res.input_tris = scene.Triangles().size();

	dg4::CpuRenderOptions opts;
	opts.width = kW;
	opts.height = kH;
	opts.enable_sbvh = true;
	opts.ssaa_2x = false;
	rt.Render(scene, opts, rgba, &res.stats);

	res.sorted_tris = scene.Triangles().size();
	res.bvh4_nodes = rt.LastBvh().Nodes4().size();
	EXPECT_TRUE(rt.LastBvh().VerifyBVH4(res.sorted_tris, res.bvh4_depth));

	scene.PackGpuBuffers(geom, attr, mtls, lights);
	res.upload_bytes = ComputeUploadBytes(geom, attr, mtls, lights, res.bvh4_nodes);
	return res;
}

void PrintViewSummary(const char* label, const ViewBudgetResult& r) {
	const double sbvh_ratio = r.input_tris > 0
		? static_cast<double>(r.sorted_tris) / static_cast<double>(r.input_tris)
		: 0.0;
	std::cout << std::fixed << std::setprecision(2)
	          << "  [PERF-BENCH] View " << label
	          << " | tris=" << r.input_tris << " (sbvh=" << sbvh_ratio << "x)"
	          << " | bvh4=" << r.bvh4_nodes << " d=" << r.bvh4_depth
	          << " | upload=" << (static_cast<double>(r.upload_bytes) / (1024.0 * 1024.0)) << " MiB"
	          << " | avg(n=" << r.stats.AvgBvh4NodesPerPixel()
	          << ", tri=" << r.stats.AvgTriTestsPerPixel()
	          << ", shd=" << r.stats.AvgShadowRaysPerPixel() << ")"
	          << " | max(n=" << r.stats.max_bvh4_nodes_per_pixel
	          << ", tri=" << r.stats.max_tri_tests_per_pixel
	          << ", shd=" << r.stats.max_shadow_rays_per_pixel
	          << ", lyr=" << r.stats.max_layers_per_pixel << ")"
	          << " | sky=" << r.stats.backdrop_evals << "\n";
}

} // namespace

void TestPerformanceRegressionBudgets() {
	std::cout << "[TEST] Device-Agnostic Performance Regression Budgets...\n";
	using namespace dg4;

	// Pillar A: Static shader complexity & GPU pipeline guards (zero GL deps).
	CheckShaderComplexityAndPipelineGuards();

	// Pillar B: Deterministic scene geometry, BVH4 quality, GPU upload & traversal budgets.
	constexpr size_t kMaxUploadBytes = 3u * 1024u * 1024u;
	RenderScene scene;
	World world(0x20261223CAFEBABEULL);
	world.InitRenderResources(scene, "assets");
	world.SetDayCyclePaused(true);
	world.SetTimeOfDay(15.0);

	const double block = constants::kBlockWidth;
	// Advance 240 frames at 1/60 s so exhaust + chimney 3D fume particles populate deterministically.
	for (int i = 0; i < 240; ++i) {
		PodControlInput inp{};
		inp.thrust = (i >= 180 && i < 200);
		const Vec3d p = world.PlayerPod().Body().position;
		const XYBounds cull{ p.x - 160.0, p.x + 160.0, p.y - 100.0, p.y + 100.0 };
		world.Advance(1.0 / 60.0, inp, cull);
	}
	EXPECT_TRUE(world.Fumes().Count() >= 40);

	CpuRaytracer rt;
	std::vector<uint8_t> rgba;
	std::vector<TriangleGeomData> geom;
	std::vector<TriangleAttrData> attr;
	std::vector<GpuMaterialData> mtls;
	std::vector<uint32_t> lights;

	// View 1: Surface Vista + Dense 3D Fume (15:00)
	CameraState cam_surface;
	cam_surface.position = Vec3d(world.PlayerPod().Body().position.x, world.PlayerPod().Body().position.y + 4.5, 46.0);
	cam_surface.direction = Vec3d(0.0, 0.0, -1.0);
	cam_surface.up = Vec3d(0.0, 1.0, 0.0);
	const ViewBudgetResult v1 = RunViewBudget(world, scene, rt, cam_surface, rgba, geom, attr, mtls, lights);
	PrintViewSummary("Surface+Fume(15:00)", v1);

	const double v1_sbvh_ratio = static_cast<double>(v1.sorted_tris) / static_cast<double>(std::max<size_t>(1, v1.input_tris));
	EXPECT_TRUE(v1.input_tris > 1000 && v1.input_tris <= 20000);
	EXPECT_TRUE(v1_sbvh_ratio <= 1.35);
	EXPECT_TRUE(v1.bvh4_nodes <= 3500);
	EXPECT_TRUE(v1.bvh4_depth <= 16);
	EXPECT_TRUE(v1.upload_bytes <= kMaxUploadBytes);
	EXPECT_TRUE(v1.stats.max_layers_per_pixel <= 9);
	EXPECT_TRUE(v1.stats.AvgBvh4NodesPerPixel() <= 35.0);
	EXPECT_TRUE(v1.stats.AvgTriTestsPerPixel() <= 25.0);
	EXPECT_TRUE(v1.stats.AvgShadowRaysPerPixel() <= 2.5);
	EXPECT_TRUE(v1.stats.max_bvh4_nodes_per_pixel <= 750);
	EXPECT_TRUE(v1.stats.max_tri_tests_per_pixel <= 1600);
	EXPECT_TRUE(v1.stats.max_shadow_rays_per_pixel <= 12);

	// Save View 1's real BVH4 + sorted triangles for Pillar D's self-calibrated cost ratio.
	const std::vector<Triangle> bench_tris = scene.Triangles();
	const BVHBuilder bench_bvh = rt.LastBvh();

	// View 2: Underground Cave Vista
	for (int gx = 0; gx <= 2; ++gx) {
		for (int gy = -11; gy <= -9; ++gy) {
			world.Terrain().SetBlock(Vec2i(gx, gy), static_cast<uint16_t>(BlockType::Empty));
		}
	}
	world.PlayerPod().ResetPose(Vec3d(1.5 * block, -9.5 * block, 0.0));
	CameraState cam_cave;
	cam_cave.position = Vec3d(1.5 * block, -9.5 * block, 42.0);
	cam_cave.direction = Vec3d(0.0, 0.0, -1.0);
	cam_cave.up = Vec3d(0.0, 1.0, 0.0);
	const ViewBudgetResult v2 = RunViewBudget(world, scene, rt, cam_cave, rgba, geom, attr, mtls, lights);
	PrintViewSummary("UndergroundCave", v2);

	EXPECT_TRUE(v2.input_tris <= 18000);
	EXPECT_TRUE(v2.bvh4_depth <= 16);
	EXPECT_TRUE(v2.upload_bytes <= kMaxUploadBytes);
	EXPECT_TRUE(v2.stats.AvgBvh4NodesPerPixel() <= 35.0);
	EXPECT_TRUE(v2.stats.AvgTriTestsPerPixel() <= 25.0);
	EXPECT_TRUE(v2.stats.AvgShadowRaysPerPixel() <= 4.0);
	EXPECT_TRUE(v2.stats.max_bvh4_nodes_per_pixel <= 200);
	EXPECT_TRUE(v2.stats.max_tri_tests_per_pixel <= 300);

	// View 3: Aerial Curved-Ocean Sunset Vista (18:00)
	world.SetTimeOfDay(18.0);
	CameraState cam_aerial;
	cam_aerial.position = Vec3d(0.0, 26.0, 20.0);
	cam_aerial.direction = SafeNormalize(Vec3d(0.0, -0.10, -1.0), Vec3d(0.0, 0.0, -1.0));
	cam_aerial.up = Vec3d(0.0, 1.0, 0.0);
	const ViewBudgetResult v3 = RunViewBudget(world, scene, rt, cam_aerial, rgba, geom, attr, mtls, lights);
	PrintViewSummary("AerialSunset(18:00)", v3);

	EXPECT_TRUE(v3.input_tris <= 20000);
	EXPECT_TRUE(v3.bvh4_depth <= 16);
	EXPECT_TRUE(v3.stats.AvgBvh4NodesPerPixel() <= 25.0);
	EXPECT_TRUE(v3.stats.AvgTriTestsPerPixel() <= 20.0);
	EXPECT_TRUE(v3.stats.max_bvh4_nodes_per_pixel <= 150);
	EXPECT_TRUE(v3.stats.max_tri_tests_per_pixel <= 150);
	EXPECT_TRUE(v3.stats.backdrop_evals > 1000);

	// Pillar C: Deterministic Adaptive Physics Substep Budget (90 frames: settle / drive / dig).
	World phys_world(0x20261223CAFEBABEULL);
	phys_world.ClearProps();
	phys_world.Terrain().SetBlock(Vec2i(1, -5), static_cast<uint16_t>(BlockType::Soil));
	phys_world.PlayerPod().ResetPose(Vec3d(9.0, -21.0, 0.0));
	uint64_t total_substeps = 0;
	int max_substeps = 0;
	for (int f = 0; f < 90; ++f) {
		PodControlInput inp{};
		if (f >= 30 && f < 60) inp.right = true;
		else if (f >= 60) inp.brake = true;
		const Vec3d p = phys_world.PlayerPod().Body().position;
		const XYBounds cull{ p.x - 80.0, p.x + 80.0, p.y - 60.0, p.y + 60.0 };
		const StepStats st = phys_world.Advance(1.0 / 60.0, inp, cull);
		total_substeps += static_cast<uint64_t>(st.substeps);
		max_substeps = std::max(max_substeps, st.substeps);
	}
	const double avg_substeps = static_cast<double>(total_substeps) / 90.0;
	// PodTrack::GetMaxSafeDt() caps dt <= 1e-3 s, so a 60 Hz frame executes ceil((1/60)/1e-3) = 17 substeps minimum.
	std::cout << std::fixed << std::setprecision(2)
	          << "  [PERF-BENCH] Physics substeps (90f settle/drive/dig, 1kHz cap): avg=" << avg_substeps
	          << " (<=22.00) | max=" << max_substeps << " (<=30)\n";
	EXPECT_TRUE(avg_substeps <= 22.0);
	EXPECT_TRUE(max_substeps <= 30);

	// Pillar D: Self-calibrated relative cost ratio (sky::Backdrop vs. real BVH4::TraceRayBVH4).
	SkyState sky_18h{};
	sky_18h.enabled = true;
	sky_18h.surface_y = static_cast<float>(-4.0 * block);
	sky_18h.slab_back_z = -static_cast<float>(constants::kBlockDepth * 0.5);
	sky_18h.ground_far_z = sky_18h.slab_back_z - 1047.0f;
	sky::UpdateTimeOfDay(sky_18h, 18.0);

	constexpr int kBenchRays = 4096;
	std::vector<Vec3f> bench_dirs;
	bench_dirs.reserve(kBenchRays);
	for (int i = 0; i < kBenchRays; ++i) {
		const float u = (static_cast<float>(i % 64) + 0.5f) / 64.0f;
		const float v = (static_cast<float>(i / 64) + 0.5f) / 64.0f;
		const float dx = (u * 2.0f - 1.0f) * 0.95f;
		const float dy = (v * 2.0f - 1.0f) * 0.55f + 0.08f;
		bench_dirs.push_back(SafeNormalize(Vec3f(dx, dy, -1.0f), Vec3f(0.0f, 0.0f, -1.0f)));
	}
	const Vec3f bvh_eye(cam_surface.position);
	const Vec3f sky_eye(0.0f, 26.0f, 20.0f);

	int64_t min_bvh_ns = 0;
	int64_t min_sky_ns = 0;
	volatile float sink = 0.0f;
	for (int burst = 0; burst < 5; ++burst) {
		float acc_bvh = 0.0f;
		const auto t0 = std::chrono::steady_clock::now();
		for (int i = 0; i < kBenchRays; ++i) {
			const CpuRayHit h = bench_bvh.TraceRayBVH4(bench_tris, bvh_eye, bench_dirs[static_cast<size_t>(i)]);
			acc_bvh += (h.tri_index >= 0) ? h.t : 0.0f;
		}
		const auto t1 = std::chrono::steady_clock::now();
		const int64_t dt_bvh = std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count();
		if (burst == 0 || dt_bvh < min_bvh_ns) min_bvh_ns = dt_bvh;
		sink = sink + acc_bvh * 1e-6f;

		float acc_sky = 0.0f;
		const auto t2 = std::chrono::steady_clock::now();
		for (int i = 0; i < kBenchRays; ++i) {
			const Vec3f c = sky::Backdrop(sky_18h, sky_eye, bench_dirs[static_cast<size_t>(i)]);
			acc_sky += c.x + c.y + c.z;
		}
		const auto t3 = std::chrono::steady_clock::now();
		const int64_t dt_sky = std::chrono::duration_cast<std::chrono::nanoseconds>(t3 - t2).count();
		if (burst == 0 || dt_sky < min_sky_ns) min_sky_ns = dt_sky;
		sink = sink + acc_sky * 1e-6f;
	}
	EXPECT_TRUE(std::isfinite(static_cast<float>(sink)));
	const double cost_ratio = static_cast<double>(min_sky_ns) / static_cast<double>(std::max<int64_t>(1, min_bvh_ns));
	std::cout << std::fixed << std::setprecision(2)
	          << "  [PERF-BENCH] Relative cost ratio: sky::Backdrop / BVH4::TraceRay = "
	          << cost_ratio << "x (budget <= 4.00x | min_sky=" << (static_cast<double>(min_sky_ns) / 1e6)
	          << " ms, min_bvh=" << (static_cast<double>(min_bvh_ns) / 1e6) << " ms)\n";
	EXPECT_TRUE(cost_ratio <= 4.0);
}

} // namespace dg4_test
