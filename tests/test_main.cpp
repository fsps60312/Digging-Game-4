#include "assets/mesh_primitives.hpp"
#include "assets/obj_loader.hpp"
#include "assets/png_decoder.hpp"
#include "core/aabb.hpp"
#include "core/constants.hpp"
#include "core/math.hpp"
#include "core/rng.hpp"
#include "physics/collision2d.hpp"
#include "render/bvh_builder.hpp"
#include "render/hud_overlay.hpp"
#include "render/render_scene.hpp"
#include "scenarios/debug_overlay.hpp"
#include "scenarios/scenario.hpp"
#include "world/world.hpp"

#include <cmath>
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

using namespace dg4;

namespace {

int g_failures = 0;

#define EXPECT_TRUE(cond) \
	do { \
		if (!(cond)) { \
			std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << " -> " << #cond << "\n"; \
			++g_failures; \
		} \
	} while (false)

#define EXPECT_NEAR(a, b, eps) \
	do { \
		const double _va = static_cast<double>(a); \
		const double _vb = static_cast<double>(b); \
		if (!(std::abs(_va - _vb) <= (eps))) { \
			std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << " -> |" << _va << " - " << _vb << "| > " << (eps) << "\n"; \
			++g_failures; \
		} \
	} while (false)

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

void TestMathAndFp16() {
	std::cout << "[TEST] Math & Conservative FP16...\n";

	const Mat4d m = Translate(Vec3d(3.0, -7.5, 2.25)) * Rotate(Vec3d(0.0, 1.0, 0.0), 0.7) * Rotate(Vec3d(0.0, 0.0, 1.0), -0.4);
	const Mat4d inv_rigid = InverseRigid(m);
	const Mat4d inv_gen = Inverse(m);
	const Mat4d prod1 = m * inv_rigid;
	const Mat4d prod2 = m * inv_gen;

	for (int c = 0; c < 4; ++c) {
		for (int r = 0; r < 4; ++r) {
			const double expected = (c == r) ? 1.0 : 0.0;
			EXPECT_NEAR(prod1[c][r], expected, 1e-12);
			EXPECT_NEAR(prod2[c][r], expected, 1e-12);
		}
	}

	// Conservative FP16 bounds test across edge cases and 10k random floats
	const float edge_cases[] = {
		0.0f, -0.0f, 1e-7f, -1e-7f, 1e-5f, -1e-5f, 1e-4f, -1e-4f,
		0.1f, -0.1f, 1.0f, -1.0f, 3.14159265f, -3.14159265f,
		2049.0f, -2049.0f, 65504.0f, -65504.0f, 1e6f, -1e6f
	};
	for (float f : edge_cases) {
		const float lo = HalfToFloat(FloatToHalfConservative(f, true));
		const float hi = HalfToFloat(FloatToHalfConservative(f, false));
		EXPECT_TRUE(lo <= f);
		EXPECT_TRUE(hi >= f);
	}

	Rng rng(12345);
	for (int i = 0; i < 10000; ++i) {
		const float f = static_cast<float>(rng.Range(-50000.0, 50000.0));
		const float lo = HalfToFloat(FloatToHalfConservative(f, true));
		const float hi = HalfToFloat(FloatToHalfConservative(f, false));
		EXPECT_TRUE(lo <= f);
		EXPECT_TRUE(hi >= f);
	}
}

void TestFullPerimeterCollision2D() {
	std::cout << "[TEST] Full-Perimeter 2D Circle & OBB vs AABB Collision...\n";

	// 1. Circle vs AABB at 45-degree diagonal corner (missed by old 4-cardinal-point check!)
	{
		Contact2D c;
		// Box [0, 6] x [0, 6]; circle of radius 1.0 placed at (6.6, 6.6) -> dist to corner (6,6) is sqrt(0.72) ~= 0.8485 < 1.0
		// Note: all 4 cardinal points (5.6,6.6), (7.6,6.6), (6.6,5.6), (6.6,7.6) are strictly OUTSIDE [0,6]x[0,6]!
		const bool hit = IntersectCircleAabb(Vec2d(6.6, 6.6), 1.0, Vec2d(0.0, 0.0), Vec2d(6.0, 6.0), c);
		EXPECT_TRUE(hit);
		EXPECT_TRUE(c.is_corner);
		EXPECT_NEAR(c.point.x, 6.0, 1e-12);
		EXPECT_NEAR(c.point.y, 6.0, 1e-12);
		EXPECT_NEAR(c.normal.x, std::sqrt(0.5), 1e-9);
		EXPECT_NEAR(c.normal.y, std::sqrt(0.5), 1e-9);
		EXPECT_NEAR(c.penetration, 1.0 - std::sqrt(0.72), 1e-9);
	}

	// 2. Circle non-overlapping just outside corner
	{
		Contact2D c;
		const bool hit = IntersectCircleAabb(Vec2d(6.8, 6.8), 1.0, Vec2d(0.0, 0.0), Vec2d(6.0, 6.0), c);
		EXPECT_TRUE(!hit); // sqrt(1.28) ~= 1.131 > 1.0
	}

	// 3. OBB edge interior poked by a block corner (missed by old 8-sample-point check!)
	{
		Contact2D c;
		// Block [0, 6] x [0, 6], top-right corner at (6, 6).
		// Rotated square OBB (half_extents 1.5 x 1.5, theta = -30 deg) so local +v points up-right toward (6,6).
		const double theta = -30.0 * constants::kDegToRad;
		const Vec2d u(std::cos(theta), std::sin(theta));
		const Vec2d v(-std::sin(theta), std::cos(theta));
		// Place OBB center so corner (6,6) lies at local (-0.6, -1.35) — strictly inside bottom edge, far from vertices & mid-edge!
		const Vec2d center = Vec2d(6.0, 6.0) + u * 0.6 + v * 1.35;
		const bool hit = IntersectObbAabb(center, Vec2d(1.5, 1.5), theta, Vec2d(0.0, 0.0), Vec2d(6.0, 6.0), c);
		EXPECT_TRUE(hit);
		EXPECT_TRUE(c.is_corner); // OBB edge axis won -> block corner hit OBB edge!
		EXPECT_NEAR(c.point.x, 6.0, 1e-9);
		EXPECT_NEAR(c.point.y, 6.0, 1e-9);
		EXPECT_NEAR(c.normal.x, v.x, 1e-9);
		EXPECT_NEAR(c.normal.y, v.y, 1e-9);
		EXPECT_NEAR(c.penetration, 0.15, 1e-9);
	}

	// 4. OBB flat-face resting on AABB top face with internal-edge mask
	{
		Contact2D c;
		// Suppress -X/+X internal edges (mask = 3u); OBB overlaps top by 0.1
		const bool hit = IntersectObbAabb(Vec2d(3.0, 7.4), Vec2d(1.5, 1.5), 0.0, Vec2d(0.0, 0.0), Vec2d(6.0, 6.0), c, 3u);
		EXPECT_TRUE(hit);
		EXPECT_NEAR(c.normal.x, 0.0, 1e-12);
		EXPECT_NEAR(c.normal.y, 1.0, 1e-12);
		EXPECT_NEAR(c.penetration, 0.1, 1e-9);
		EXPECT_NEAR(c.point.x, 3.0, 1e-9);
		EXPECT_NEAR(c.point.y, 6.0, 1e-9);
	}

	// 5. Rounded-roof body pinned against a flat ceiling: zero lever arm (r x n == 0) across tilt angles!
	for (double deg : { -45.0, -25.0, 0.0, 25.0, 45.0 }) {
		Contact2D c;
		// Ceiling block [0, 6] x [6, 12]; rounded-roof pod (r = 1.5) at (3.0, 4.6) -> overlaps ceiling by 0.1
		const double th = deg * constants::kDegToRad;
		const bool hit = IntersectRoundedTopBodyAabb(Vec2d(3.0, 4.6), 1.5, th, Vec2d(0.0, 6.0), Vec2d(6.0, 12.0), c, 3u);
		EXPECT_TRUE(hit);
		EXPECT_NEAR(c.normal.x, 0.0, 1e-12);
		EXPECT_NEAR(c.normal.y, -1.0, 1e-12);
		EXPECT_NEAR(c.penetration, 0.1, 1e-9);
		EXPECT_NEAR(c.point.x, 3.0, 1e-9);
		EXPECT_NEAR(c.point.y, 6.0, 1e-9);
		// Verify torque arm rel x n is identically zero!
		const Vec2d rel = c.point - Vec2d(3.0, 4.6);
		const double r_cross_n = rel.x * c.normal.y - rel.y * c.normal.x;
		EXPECT_NEAR(r_cross_n, 0.0, 1e-9);
	}

	// 6. Rounded-roof curved dome vs exposed overhead block corner
	{
		Contact2D c;
		// Ceiling block [0, 6] x [6, 12], exposed bottom-left corner at (0, 6).
		// Pod (r = 1.5, theta = 0) at (-0.9, 5.1) -> dist to (0, 6) = sqrt(1.62) ~= 1.2728 < 1.5
		const bool hit = IntersectRoundedTopBodyAabb(Vec2d(-0.9, 5.1), 1.5, 0.0, Vec2d(0.0, 6.0), Vec2d(6.0, 12.0), c, 0u);
		EXPECT_TRUE(hit);
		EXPECT_TRUE(c.is_corner);
		EXPECT_NEAR(c.point.x, 0.0, 1e-9);
		EXPECT_NEAR(c.point.y, 6.0, 1e-9);
		EXPECT_NEAR(c.normal.x, -std::sqrt(0.5), 1e-9);
		EXPECT_NEAR(c.normal.y, -std::sqrt(0.5), 1e-9);
		EXPECT_NEAR(c.penetration, 1.5 - std::sqrt(1.62), 1e-9);
	}

	// 7. Ray-traced headlight clearance & self-blasting test:
	//    (a) Both headlights shine straight forward (+X) unobstructed past the unfolded 50-blade drill.
	//    (b) Pod hull cheek/arch surfaces are shielded by the opaque spotlight cones (no point-blank white blowout).
	{
		RenderScene scene;
		Pod pod;
		pod.RegisterMaterials(scene);
		pod.ResetPose(Vec3d(0.0, 0.0, 0.0));
		pod.UpdateShowcase(1.0, false, 1.0, 0.0, false); // drill fully unfolded forward
		scene.BeginFrame();
		pod.EmitTriangles(scene.Triangles());
		pod.EmitHeadlights(scene);
		EXPECT_TRUE(scene.Lights().size() == 2);

		BVHBuilder bvh;
		bvh.Build(scene.Triangles());
		for (const PointLight& hl : scene.Lights()) {
			const Vec3f orig(static_cast<float>(hl.position.x),
			                 static_cast<float>(hl.position.y),
			                 static_cast<float>(hl.position.z));
			const CpuRayHit hit_fwd = bvh.TraceRayBVH4(scene.Triangles(), orig, Vec3f(1.0f, 0.0f, 0.0f));
			EXPECT_TRUE(hit_fwd.tri_index < 0);
			const CpuRayHit hit_up = bvh.TraceRayBVH4(scene.Triangles(), orig, Normalize(Vec3f(1.0f, 0.15f, 0.0f)));
			EXPECT_TRUE(hit_up.tri_index < 0);

			// Verify shadow rays from representative points on the pod hull cheek & roof are blocked by the cone
			const double sgn = (hl.position.z >= 0.0) ? 1.0 : -1.0;
			const Vec3d hull_samples[] = {
				Vec3d(0.8, 0.8, sgn * 1.501),  // side cheek near headlight
				Vec3d(1.2, 0.5, sgn * 1.501),  // front side cheek
				Vec3d(1.0, 0.0, sgn * 1.501),  // mid lower side cheek
				Vec3d(0.5, 1.42, sgn * 1.2),   // upper arch roof
			};
			for (const Vec3d& p : hull_samples) {
				const Vec3d to_l = hl.position - p;
				const double dist = Length(to_l);
				const Vec3d dir = to_l / dist;
				const Vec3f p_f(static_cast<float>(p.x + dir.x * 1e-3),
				                static_cast<float>(p.y + dir.y * 1e-3),
				                static_cast<float>(p.z + dir.z * 1e-3));
				const Vec3f d_f(static_cast<float>(dir.x), static_cast<float>(dir.y), static_cast<float>(dir.z));
				const CpuRayHit shadow = bvh.TraceRayBVH4(scene.Triangles(), p_f, d_f);
				EXPECT_TRUE(shadow.tri_index >= 0 && shadow.t < static_cast<float>(dist));
			}
		}

		// 8. Verify smooth vertex normals on the rounded roof and headlight cones:
		//    - Smooth triangles must exist and have unit normals aligned with geometric face winding
		//    - GPU attribute packing must flag n0.w == 1.0f for smooth triangles and 0.0f for flat ones
		size_t smooth_tris = 0;
		size_t flat_tris = 0;
		for (const Triangle& t : scene.Triangles()) {
			if (t.has_normals) {
				++smooth_tris;
				const Vec3d gn = SafeNormalize(Cross(t.v[1] - t.v[0], t.v[2] - t.v[0]), Vec3d(0.0));
				for (int k = 0; k < 3; ++k) {
					EXPECT_NEAR(Length(t.n[k]), 1.0, 1e-6);
					EXPECT_TRUE(Dot(t.n[k], gn) > 0.85);
				}
			} else {
				++flat_tris;
			}
		}
		EXPECT_TRUE(smooth_tris >= 120); // 40 roof arch tris + 80 cone inner/outer tris
		EXPECT_TRUE(flat_tris > 0);

		std::vector<TriangleGeomData> geom;
		std::vector<TriangleAttrData> attr;
		std::vector<GpuMaterialData> mtls;
		std::vector<uint32_t> lights;
		scene.PackGpuBuffers(geom, attr, mtls, lights);
		size_t packed_smooth = 0;
		for (const TriangleAttrData& a : attr) {
			if (a.n0.w > 0.5f) {
				++packed_smooth;
				EXPECT_NEAR(Length(Vec3f(a.n0.x, a.n0.y, a.n0.z)), 1.0f, 1e-4f);
				EXPECT_NEAR(Length(Vec3f(a.n1.x, a.n1.y, a.n1.z)), 1.0f, 1e-4f);
				EXPECT_NEAR(Length(Vec3f(a.n2.x, a.n2.y, a.n2.z)), 1.0f, 1e-4f);
			}
		}
		EXPECT_TRUE(packed_smooth == smooth_tris);

		// Verify TransformNormal under non-uniform scale
		const Vec3d tn = TransformNormal(Scale(Vec3d(2.0, 1.0, 1.0)), Normalize(Vec3d(1.0, 1.0, 0.0)));
		const Vec3d expected = Normalize(Vec3d(0.5, 1.0, 0.0));
		EXPECT_NEAR(tn.x, expected.x, 1e-9);
		EXPECT_NEAR(tn.y, expected.y, 1e-9);
		EXPECT_NEAR(tn.z, expected.z, 1e-9);
	}
}

void TestPngAndObjLoaders() {
	std::cout << "[TEST] Zero-Dep PNG Decoder & OBJ Loader...\n";

	const char* block_pngs[] = {
		"assets/textures/blocks/Coal.png",
		"assets/textures/blocks/Copper.png",
		"assets/textures/blocks/Crystal.png",
		"assets/textures/blocks/Diamond.png",
		"assets/textures/blocks/Emerald.png",
		"assets/textures/blocks/Gold.png",
		"assets/textures/blocks/Ground.png",
		"assets/textures/blocks/Iron.png",
		"assets/textures/blocks/Jadeite.png",
		"assets/textures/blocks/Lava.png",
		"assets/textures/blocks/Rock.png",
		"assets/textures/blocks/Ruby.png",
		"assets/textures/blocks/Sapphire.png",
		"assets/textures/blocks/Silver.png",
		"assets/textures/blocks/Soil.png",
		"assets/textures/blocks/Sulfur.png",
	};

	for (const char* path : block_pngs) {
		ImageRgba8 img;
		std::string err;
		const bool ok = LoadPngFile(path, img, &err);
		if (!ok) {
			std::cerr << "  PNG error on " << path << ": " << err << "\n";
		}
		EXPECT_TRUE(ok);
		EXPECT_TRUE(img.width == 50 && img.height == 50);
		EXPECT_TRUE(img.pixels.size() == 50u * 50u * 4u);
		uint64_t sum = 0;
		for (uint8_t b : img.pixels) sum += b;
		EXPECT_TRUE(sum > 0);
	}

	ObjMesh gas_station;
	std::string err;
	EXPECT_TRUE(LoadObjFile("assets/models/gas_station/GasStation.obj", gas_station, 0, false, &err));
	EXPECT_TRUE(gas_station.triangles.size() > 100);
	for (const Triangle& t : gas_station.triangles) {
		for (int i = 0; i < 3; ++i) EXPECT_TRUE(IsFinite(t.v[i]));
	}
	std::cout << "  Decoded 16 PNGs (50x50 RGBA) + GasStation.obj (" << gas_station.triangles.size() << " tris)\n";
}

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

void TestPhysicsLandingFlightDiggingAnd3DParticles() {
	std::cout << "[TEST] Adaptive 4-Phase Physics, Digging & Genuine 3D Particles...\n";

	RenderScene scene;
	World world(42);
	world.InitRenderResources(scene, "assets");
	const size_t initial_material_count = scene.Materials().size();

	const XYBounds bounds{ -80.0, 80.0, -80.0, 80.0 };
	PodControlInput idle{};

	// 1. Drop pod onto floor (y <= -5 => top surface at y = -24.0) and verify stable landing
	for (int f = 0; f < 240; ++f) { // 4.0s at 60 Hz
		world.Advance(1.0 / 60.0, idle, bounds);
	}
	const Vec3d landed_pos = world.PlayerPod().Body().position;
	EXPECT_TRUE(IsFinite(landed_pos));
	EXPECT_TRUE(landed_pos.y < -15.0 && landed_pos.y > -26.0);
	EXPECT_TRUE(world.PlayerPod().IsOnGround());
	EXPECT_TRUE(world.PlayerPod().IsStableOnGround());
	EXPECT_TRUE(world.Fumes().Count() > 0);
	// Material count must NOT grow from fume emission
	EXPECT_TRUE(scene.Materials().size() == initial_material_count);
	std::cout << "  Landed cleanly at y=" << landed_pos.y
	          << " | on_ground=" << world.PlayerPod().IsOnGround()
	          << " | stable=" << world.PlayerPod().IsStableOnGround()
	          << " | active 3D fumes=" << world.Fumes().Count() << "\n";

	// 2. Dig straight down using S (brake) and verify block destruction + genuine 3D gravel spawn
	PodControlInput dig_down{};
	dig_down.brake = true;
	bool saw_gravel = false;
	bool destroyed_block = false;
	for (int f = 0; f < 240; ++f) { // 4.0s (drill folds down ~1s, digs 1 block in ~1s)
		world.Advance(1.0 / 60.0, dig_down, bounds);
		if (world.Gravels().Count() > 0) saw_gravel = true;
		if (!world.LastFrameEvents().blocks_destroyed.empty()) {
			destroyed_block = true;
			break;
		}
	}
	EXPECT_TRUE(saw_gravel);
	EXPECT_TRUE(destroyed_block);
	const Vec3d after_dig_pos = world.PlayerPod().Body().position;
	EXPECT_TRUE(after_dig_pos.y < landed_pos.y - 4.0);
	std::cout << "  Dug down to y=" << after_dig_pos.y
	          << " | active 3D gravels=" << world.Gravels().Count() << "\n";

	// 3. Extract full scene (including genuine 3D Gravel & Fume) and verify BVH4 + GPU packing
	CameraState cam;
	cam.position = after_dig_pos + Vec3d(0.0, 0.0, 30.0);
	world.ExtractRenderScene(scene, cam, 1280, 720);
	EXPECT_TRUE(scene.Triangles().size() > 1000);
	EXPECT_TRUE(scene.Lights().size() == 4);

	// Check that genuine 3D translucent Fume triangles have alpha_scale in (0, 1)
	int translucent_fume_tris = 0;
	for (const Triangle& t : scene.Triangles()) {
		if (t.alpha_scale > 0.0f && t.alpha_scale < 0.99f) {
			++translucent_fume_tris;
		}
	}
	EXPECT_TRUE(translucent_fume_tris > 0);

	// Verify FumeSystem tetrahedron faces are strictly outward CCW-wound
	{
		FumeSystem single_fume;
		Rng test_rng(1);
		FumeSpawnEvent ev;
		ev.position = Vec3d(0.0, 0.0, 0.0);
		ev.velocity = Vec3d(0.0, 0.0, 0.0);
		ev.initial_radius = 1.0;
		ev.final_radius = 1.0;
		ev.initial_alpha = 0.5;
		ev.duration = 2.0;
		single_fume.Spawn(ev, test_rng);
		std::vector<Triangle> fume_tris;
		single_fume.EmitTriangles(fume_tris);
		EXPECT_TRUE(fume_tris.size() == 4);
		for (const Triangle& t : fume_tris) {
			const Vec3d n = Cross(t.v[1] - t.v[0], t.v[2] - t.v[0]);
			const Vec3d centroid = (t.v[0] + t.v[1] + t.v[2]) / 3.0;
			EXPECT_TRUE(Dot(n, centroid) > 0.0);
		}
	}

	BVHBuilder bvh;
	bvh.Build(scene.Triangles());
	int d2 = 0, d4 = 0;
	EXPECT_TRUE(bvh.VerifyBVH2(scene.Triangles().size(), d2));
	EXPECT_TRUE(bvh.VerifyBVH4(scene.Triangles().size(), d4));

	std::vector<TriangleGeomData> geom;
	std::vector<TriangleAttrData> attr;
	std::vector<GpuMaterialData> mtls;
	std::vector<uint32_t> lights;
	scene.PackGpuBuffers(geom, attr, mtls, lights);
	EXPECT_TRUE(geom.size() == scene.Triangles().size());
	EXPECT_TRUE(attr.size() == scene.Triangles().size());
	EXPECT_TRUE(mtls.size() == initial_material_count);
	EXPECT_TRUE(lights.size() == 4 + 4 * 4);

	// 4. Thrust upward with W and verify propeller lift
	PodControlInput fly{};
	fly.thrust = true;
	const double pre_fly_y = world.PlayerPod().Body().position.y;
	for (int f = 0; f < 180; ++f) { // 3.0s
		world.Advance(1.0 / 60.0, fly, bounds);
	}
	const double post_fly_y = world.PlayerPod().Body().position.y;
	EXPECT_TRUE(IsFinite(world.PlayerPod().Body().position));
	EXPECT_TRUE(world.PlayerPod().PropellerOmega() > 1.0);
	EXPECT_TRUE(post_fly_y > pre_fly_y + 5.0);
	std::cout << "  Flew up from y=" << pre_fly_y << " to y=" << post_fly_y
	          << " | propeller omega=" << world.PlayerPod().PropellerOmega()
	          << " | scene tris=" << scene.Triangles().size()
	          << " | translucent 3D fume tris=" << translucent_fume_tris << "\n";
}

void TestAllPhysicsScenarios() {
	std::cout << "[TEST] Shared Physics Simulation Scenarios (+ 3D Debug Overlay)...\n";
	RenderScene scene;
	PhysicsDebugOverlay overlay;
	overlay.RegisterMaterials(scene);

	const auto& all = GetAllPhysicsScenarios();
	EXPECT_TRUE(!all.empty());
	for (size_t i = 0; i < all.size(); ++i) {
		EXPECT_TRUE(all[i].id == static_cast<int>(i) + 1);
		EXPECT_TRUE(!all[i].slug.empty());
		EXPECT_TRUE(!all[i].category.empty());
		EXPECT_TRUE(FindScenarioIndex(all[i].slug) == i);
		EXPECT_TRUE(FindScenarioIndex(std::to_string(all[i].id)) == i);

		std::string report;
		const bool ok = RunScenarioHeadless(i, scene, "assets", report);
		std::cout << "  " << report << "\n";
		EXPECT_TRUE(ok);
	}
	EXPECT_TRUE(!FilterScenariosByCategory("Digging").empty());

	// Verify 3D debug overlay emits finite 3D triangles for a live world
	World w(123);
	w.InitRenderResources(scene, "assets");
	ScenarioRunner runner;
	runner.LoadScenario(3, w); // Seam-Edge Vertical Dig
	for (int f = 0; f < 100; ++f) {
		runner.Step(1.0 / 60.0, w, XYBounds{ -80, 80, -80, 80 });
	}
	std::vector<Triangle> overlay_tris;
	overlay.EmitTriangles(overlay_tris, w);
	EXPECT_TRUE(overlay_tris.size() > 100);
	for (const Triangle& t : overlay_tris) {
		for (int k = 0; k < 3; ++k) EXPECT_TRUE(IsFinite(t.v[k]));
	}
	std::cout << "  Verified 3D physics debug overlay (" << overlay_tris.size() << " finite 3D tris)\n";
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

	// Verify setting identical text does not bump version
	hud.SetText("# HELP\n? / Esc  Toggle help\n---\n* Footer");
	EXPECT_TRUE(hud.Version() == v0 + 1);

	// Verify foreground text pixels (alpha == 255) were actually rasterized
	size_t opaque_fg = 0;
	for (size_t i = 0; i < hud.Pixels().size(); i += 4) {
		if (hud.Pixels()[i + 3] == 255) ++opaque_fg;
	}
	EXPECT_TRUE(opaque_fg > 100);

	// Verify all printable ASCII characters (0x20..0x7E) rasterize safely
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
}

} // namespace

int main() {
	TestMathAndFp16();
	TestFullPerimeterCollision2D();
	TestPngAndObjLoaders();
	TestBvh4Parity();
	TestHudOverlay();
	TestPhysicsLandingFlightDiggingAnd3DParticles();
	TestAllPhysicsScenarios();

	if (g_failures == 0) {
		std::cout << "\nALL HEADLESS TESTS PASSED!\n";
		return 0;
	}
	std::cerr << "\nTESTS FAILED: " << g_failures << " assertion(s) failed.\n";
	return 1;
}
