#include "test_harness.hpp"

#include "render/bvh_builder.hpp"
#include "render/render_scene.hpp"
#include "world/world.hpp"

#include <iostream>
#include <vector>

namespace dg4_test {

using namespace dg4;

void TestPodHeadlightsAndSmoothNormals() {
	std::cout << "[TEST] Pod Headlight Clearance, Cone Shielding & Smooth Normals...\n";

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

		const double sgn = (hl.position.z >= 0.0) ? 1.0 : -1.0;
		const Vec3d hull_samples[] = {
			Vec3d(0.8, 0.8, sgn * 1.501),
			Vec3d(1.2, 0.5, sgn * 1.501),
			Vec3d(1.0, 0.0, sgn * 1.501),
			Vec3d(0.5, 1.42, sgn * 1.2),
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
	EXPECT_TRUE(smooth_tris >= 120);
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

	// Verify in-place livery switching does not bloat texture atlas or material table
	const size_t mtl_count_0 = scene.Materials().size();
	const size_t tex_count_0 = scene.TexturePixels().size();
	const uint64_t tex_ver_0 = scene.TextureVersion();
	pod.SetLivery(scene, PodLivery::CobaltVanguard);
	pod.SetLivery(scene, PodLivery::CrimsonRescue);
	pod.SetLivery(scene, PodLivery::DeepEarthAmber);
	EXPECT_TRUE(scene.Materials().size() == mtl_count_0);
	EXPECT_TRUE(scene.TexturePixels().size() == tex_count_0);
	EXPECT_TRUE(scene.TextureVersion() > tex_ver_0);
}

void TestPhysicsLandingFlightDiggingAnd3DParticles() {
	std::cout << "[TEST] Adaptive 4-Phase Physics, Digging & Genuine 3D Particles...\n";

	RenderScene scene;
	World world(42);
	world.InitRenderResources(scene, "assets");
	const size_t initial_material_count = scene.Materials().size();

	const XYBounds bounds{ -80.0, 80.0, -80.0, 80.0 };
	PodControlInput idle{};

	for (int f = 0; f < 240; ++f) {
		world.Advance(1.0 / 60.0, idle, bounds);
	}
	const Vec3d landed_pos = world.PlayerPod().Body().position;
	EXPECT_TRUE(IsFinite(landed_pos));
	EXPECT_TRUE(landed_pos.y < -15.0 && landed_pos.y > -26.0);
	EXPECT_TRUE(world.PlayerPod().IsOnGround());
	EXPECT_TRUE(world.PlayerPod().IsStableOnGround());
	EXPECT_TRUE(world.Fumes().Count() > 0);
	EXPECT_TRUE(scene.Materials().size() == initial_material_count);
	std::cout << "  Landed cleanly at y=" << landed_pos.y
	          << " | on_ground=" << world.PlayerPod().IsOnGround()
	          << " | stable=" << world.PlayerPod().IsStableOnGround()
	          << " | active 3D fumes=" << world.Fumes().Count() << "\n";

	// 1. Verify Ground at GasStation cell (0, -5) (center x = 3.0) is indestructible
	world.PlayerPod().ResetPose(Vec3d(3.0, -21.0, 0.0));
	for (int f = 0; f < 120; ++f) {
		world.Advance(1.0 / 60.0, idle, bounds);
	}
	PodControlInput dig_down{};
	dig_down.brake = true;
	for (int f = 0; f < 90; ++f) {
		world.Advance(1.0 / 60.0, dig_down, bounds);
	}
	EXPECT_TRUE(world.Terrain().HasBlock(Vec2i(0, -5)));
	EXPECT_TRUE(!world.PlayerPod().IsDigging());

	// Move over Soil cell (1, -5) at x = 9.0, settle, and dig straight down
	world.PlayerPod().ResetPose(Vec3d(9.0, -21.0, 0.0));
	for (int f = 0; f < 120; ++f) {
		world.Advance(1.0 / 60.0, idle, bounds);
	}
	bool saw_gravel = false;
	bool destroyed_block = false;
	for (int f = 0; f < 240; ++f) {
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

	CameraState cam;
	cam.position = after_dig_pos + Vec3d(0.0, 0.0, 30.0);
	world.ExtractRenderScene(scene, cam, 1280, 720);
	EXPECT_TRUE(scene.Triangles().size() > 1000);
	EXPECT_TRUE(scene.Lights().size() == 4);

	int translucent_fume_tris = 0;
	for (const Triangle& t : scene.Triangles()) {
		if (t.alpha_scale > 0.0f && t.alpha_scale < 0.99f) {
			++translucent_fume_tris;
		}
	}
	EXPECT_TRUE(translucent_fume_tris > 0);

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

	PodControlInput fly{};
	fly.thrust = true;
	const double pre_fly_y = world.PlayerPod().Body().position.y;
	for (int f = 0; f < 180; ++f) {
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

	// Verify boundary Danger Signs at both ends of the main map (gx = -51 / x = -303, gx = +50 / x = +303)
	{
		const int32_t red_id = scene.FindMaterial("prop_DangerSign_sign_red");
		const int32_t yellow_id = scene.FindMaterial("prop_DangerSign_sign_yellow");
		EXPECT_TRUE(red_id >= 0);
		EXPECT_TRUE(yellow_id >= 0);

		auto count_sign_tris = [&](double cam_x, double cam_y, double cam_z, int& out_red, int& out_yellow) {
			CameraState c;
			c.position = Vec3d(cam_x, cam_y, cam_z);
			world.ExtractRenderScene(scene, c, 1280, 720);
			out_red = 0;
			out_yellow = 0;
			for (const Triangle& t : scene.Triangles()) {
				if (t.material_id == red_id) ++out_red;
				if (t.material_id == yellow_id) ++out_yellow;
			}
		};

		int red_n = 0, yellow_n = 0;
		count_sign_tris(-303.0, -16.0, 34.0, red_n, yellow_n);
		EXPECT_TRUE(red_n > 0 && yellow_n > 0);
		count_sign_tris(303.0, -16.0, 34.0, red_n, yellow_n);
		EXPECT_TRUE(red_n > 0 && yellow_n > 0);
		count_sign_tris(3.0, -16.0, 34.0, red_n, yellow_n);
		EXPECT_TRUE(red_n == 0 && yellow_n == 0);
	}
}

} // namespace dg4_test
