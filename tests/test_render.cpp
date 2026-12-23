#include "test_harness.hpp"

#include "assets/obj_loader.hpp"
#include "core/rng.hpp"
#include "render/bvh_builder.hpp"
#include "render/cpu_raytracer.hpp"
#include "render/hud_overlay.hpp"

#include <iostream>
#include <string>
#include <vector>

namespace dg4_test {

using namespace dg4;

namespace {

CpuRayHit BruteForceTrace(const std::vector<Triangle>& tris, const Vec3f& orig, const Vec3f& dir) {
	CpuRayHit hit;
	for (size_t i = 0; i < tris.size(); ++i) {
		const Vec3f v0(tris[i].v[0]);
		const Vec3f e1 = Vec3f(tris[i].v[1]) - v0;
		const Vec3f e2 = Vec3f(tris[i].v[2]) - v0;
		const Vec3f pvec = Cross(dir, e2);
		const float det = Dot(e1, pvec);
		if (det <= 1e-8f) continue;
		const float inv_det = 1.0f / det;
		const Vec3f o = orig - v0;
		const float s1 = Dot(o, pvec) * inv_det;
		if (s1 < 0.0f || s1 > 1.0f) continue;
		const Vec3f qvec = Cross(o, e1);
		const float s2 = Dot(dir, qvec) * inv_det;
		if (s2 < 0.0f || s1 + s2 > 1.0f) continue;
		const float t = Dot(e2, qvec) * inv_det;
		if (t > 0.0f && t < hit.t) {
			hit.tri_index = static_cast<int32_t>(i);
			hit.t = t;
			hit.bary = Vec2f(s1, s2);
		}
	}
	return hit;
}

} // namespace

void TestBvh4Parity() {
	std::cout << "[TEST] SBVH/SAH -> 64B FP16 BVH4 Ray-Hit Parity...\n";

	ObjMesh gas;
	EXPECT_TRUE(LoadObjFile("assets/models/gas_station/GasStation.obj", gas, 0, false));
	std::vector<Triangle> base_tris = gas.triangles;
	for (int x = -3; x <= 3; ++x) {
		auto cube = MakeCubeTriangles(Vec3d(1.5, 1.5, 1.5), 1);
		EmitTransformedTriangles(base_tris, cube, Translate(Vec3d(x * 4.0, -4.0, 0.0)));
	}

	for (bool use_sbvh : { false, true }) {
		std::vector<Triangle> tris = base_tris;
		BVHBuilder bvh;
		bvh.enable_sbvh = use_sbvh;
		bvh.Build(tris);

		int depth2 = 0, depth4 = 0;
		EXPECT_TRUE(bvh.VerifyBVH2(tris.size(), depth2));
		EXPECT_TRUE(bvh.VerifyBVH4(tris.size(), depth4));

		Rng rng(use_sbvh ? 999 : 777);
		int hits = 0;
		for (int i = 0; i < 1500; ++i) {
			const Vec3f orig(
				static_cast<float>(rng.Range(-15.0, 15.0)),
				static_cast<float>(rng.Range(-10.0, 12.0)),
				static_cast<float>(rng.Range(8.0, 25.0))
			);
			const Vec3f target(
				static_cast<float>(rng.Range(-12.0, 12.0)),
				static_cast<float>(rng.Range(-6.0, 6.0)),
				static_cast<float>(rng.Range(-4.0, 4.0))
			);
			const Vec3f dir = Normalize(target - orig);

			const CpuRayHit ref = BruteForceTrace(tris, orig, dir);
			const CpuRayHit fast = bvh.TraceRayBVH4(tris, orig, dir);

			if (ref.tri_index == -1) {
				EXPECT_TRUE(fast.tri_index == -1);
			} else {
				++hits;
				EXPECT_TRUE(fast.tri_index != -1);
				EXPECT_NEAR(fast.t, ref.t, 1e-3);
			}
		}
		EXPECT_TRUE(hits > 200);
		std::cout << "  SBVH=" << (use_sbvh ? "ON " : "OFF")
		          << " | tris=" << tris.size()
		          << " | BVH4 nodes=" << bvh.Nodes4().size()
		          << " | depth4=" << depth4
		          << " | verified " << hits << " hits / 1500 rays\n";
	}
}

void TestHudOverlay() {
	std::cout << "[TEST] Headless CPU HUD Overlay Rasterizer...\n";
	HudOverlay hud;
	EXPECT_TRUE(hud.Empty());
	const uint64_t v0 = hud.Version();

	hud.SetText("# HELP\n? / Esc  Toggle help\n---\n* Footer");
	EXPECT_TRUE(!hud.Empty());
	EXPECT_TRUE(hud.Width() > 64 && hud.Height() > 32);
	EXPECT_TRUE(hud.Pixels().size() == static_cast<size_t>(hud.Width()) * static_cast<size_t>(hud.Height()) * 4);
	EXPECT_TRUE(hud.Version() == v0 + 1);

	hud.SetText("# HELP\n? / Esc  Toggle help\n---\n* Footer");
	EXPECT_TRUE(hud.Version() == v0 + 1);

	size_t opaque_fg = 0;
	for (size_t i = 0; i < hud.Pixels().size(); i += 4) {
		if (hud.Pixels()[i + 3] == 255) ++opaque_fg;
	}
	EXPECT_TRUE(opaque_fg > 100);

	std::string all_ascii;
	for (int ch = 0x20; ch <= 0x7E; ++ch) {
		all_ascii.push_back(static_cast<char>(ch));
		if ((ch - 0x20) % 32 == 31) all_ascii.push_back('\n');
	}
	hud.SetText(all_ascii);
	EXPECT_TRUE(!hud.Empty());

	hud.Clear();
	EXPECT_TRUE(hud.Empty());
	std::cout << "  Verified HUD overlay rasterizer (" << opaque_fg << " foreground pixels, full ASCII 0x20..0x7E)\n";

	// Smoke-verify headless CPU BVH4 software ray tracer produces shaded, non-uniform RGBA image
	RenderScene rt_scene;
	Material red;
	red.diffuse = Vec3f(0.9f, 0.2f, 0.15f);
	red.ambient = red.diffuse * 0.35f;
	const int32_t red_id = rt_scene.RegisterMaterial("rt_red", red);
	rt_scene.BeginFrame();
	rt_scene.Triangles() = MakeCubeTriangles(Vec3d(2.0), red_id);
	rt_scene.AddLight({ Vec3d(6.0, 6.0, 8.0), 180.0 });
	rt_scene.Camera().position = Vec3d(4.0, 3.0, 9.0);
	rt_scene.Camera().direction = SafeNormalize(Vec3d(0.0) - rt_scene.Camera().position);
	CpuRenderOptions ropts;
	ropts.width = 64;
	ropts.height = 48;
	CpuRaytracer rt;
	std::vector<uint8_t> rgba;
	rt.Render(rt_scene, ropts, rgba);
	EXPECT_TRUE(rgba.size() == 64u * 48u * 4u);
	// Center pixel should hit the lit red cube (R > B)
	const size_t ci = (24u * 64u + 32u) * 4u;
	EXPECT_TRUE(rgba[ci + 0] > rgba[ci + 2] + 40);
}

} // namespace dg4_test
