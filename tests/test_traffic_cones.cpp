#include "test_harness.hpp"

#include "core/constants.hpp"
#include "render/render_scene.hpp"
#include "world/world.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>

namespace dg4_test {

using namespace dg4;

void TestTrafficCones3DPhysics() {
	std::cout << "[TEST] Smashable 3D Traffic Cones (6-DOF RigidBody3D + PGS)...\n";

	constexpr double kGroundY = -4.0 * constants::kBlockHeight; // -24.0
	RenderScene scene;
	World world;
	world.InitRenderResources(scene, "assets");

	const auto& cones = world.TrafficCones().Cones();
	EXPECT_TRUE(cones.size() == 10);

	// 1. Initial resting stability & XY culling at spawn center
	{
		const XYBounds far_bounds{ -80.0, 80.0, -80.0, 80.0 };
		PodControlInput idle{};
		for (int f = 0; f < 120; ++f) {
			world.Advance(1.0 / 60.0, idle, far_bounds);
		}
		for (const auto& c : world.TrafficCones().Cones()) {
			EXPECT_TRUE(c.rb.sleeping);
			EXPECT_NEAR(c.rb.position.x, c.spawn_base_pos.x, 1e-6);
			EXPECT_NEAR(c.rb.position.y, kGroundY + world.TrafficCones().ComHeight(), 1e-6);
			EXPECT_NEAR(c.rb.position.z, c.spawn_base_pos.z, 1e-6);
			const Vec3d up = c.rb.orientation.RotateVec(Vec3d(0.0, 1.0, 0.0));
			EXPECT_TRUE(up.y > 0.999);
		}

		// Spawn view emits 0 traffic cone triangles; right & left views emit triangles
		const int32_t orange_id = scene.FindMaterial("cone_orange");
		const int32_t white_id = scene.FindMaterial("cone_white");
		EXPECT_TRUE(orange_id >= 0 && white_id >= 0);

		auto count_cone_tris = [&](double cam_x) {
			CameraState cam;
			cam.position = Vec3d(cam_x, -18.0, 34.0);
			world.ExtractRenderScene(scene, cam, 1280, 720);
			int n = 0;
			for (const Triangle& t : scene.Triangles()) {
				if (t.material_id == orange_id || t.material_id == white_id) ++n;
			}
			return n;
		};
		EXPECT_TRUE(count_cone_tris(3.0) == 0);
		EXPECT_TRUE(count_cone_tris(312.0) > 500);
		EXPECT_TRUE(count_cone_tris(-312.0) > 500);
	}

	// 2. Gentle lateral nudge: cone wobbles and self-rights onto its weighted square base
	{
		World nudge_world;
		nudge_world.ClearProps();
		nudge_world.TrafficCones().SetGroundY(kGroundY);
		nudge_world.TrafficCones().AddCone(Vec3d(310.0, kGroundY, 0.0), false);
		auto& c = nudge_world.TrafficCones().Cones()[0];
		const Vec3d top_pt = c.rb.position + Vec3d(0.0, 1.0, 0.0);
		c.rb.ApplyImpulseAtPoint(Vec3d(0.08, 0.0, 0.0), top_pt);

		double max_tilt = 0.0;
		PodControlInput idle{};
		const XYBounds bounds{ 280.0, 360.0, -60.0, 20.0 };
		for (int f = 0; f < 240; ++f) {
			nudge_world.Advance(1.0 / 60.0, idle, bounds);
			const Vec3d up = nudge_world.TrafficCones().Cones()[0].rb.orientation.RotateVec(Vec3d(0.0, 1.0, 0.0));
			max_tilt = std::max(max_tilt, std::acos(Clamp(up.y, -1.0, 1.0)));
		}
		const auto& end_c = nudge_world.TrafficCones().Cones()[0];
		const Vec3d end_up = end_c.rb.orientation.RotateVec(Vec3d(0.0, 1.0, 0.0));
		EXPECT_TRUE(max_tilt > 0.03);
		EXPECT_TRUE(end_up.y > 0.95);
		std::cout << "  Self-right wobble: max_tilt=" << (max_tilt * 180.0 / constants::kPi)
		          << " deg -> settled up.y=" << end_up.y << "\n";
	}

	// 3. High-speed Pod smash through right boundary cones (x = +307.5..+319.5)
	{
		World smash_world;
		smash_world.PlayerPod().ResetPose(Vec3d(296.0, kGroundY + 2.0, 0.0), Vec3d(24.0, 0.0, 0.0), 0.0, 0.0, false);
		const XYBounds bounds{ 260.0, 380.0, -80.0, 40.0 };
		PodControlInput drive_r{};
		drive_r.right = true;

		double peak_vx = 0.0;
		double peak_vz = 0.0;
		double peak_omega = 0.0;
		int hit_cones = 0;
		int chain_hits = 0;

		for (int f = 0; f < 210; ++f) {
			const PodControlInput& in = (f < 85) ? drive_r : PodControlInput{};
			smash_world.Advance(1.0 / 60.0, in, bounds);
			for (const auto& c : smash_world.TrafficCones().Cones()) {
				if (c.rb.position.x < 0.0) continue;
				EXPECT_TRUE(IsFinite(c.rb.position));
				EXPECT_TRUE(IsFinite(c.rb.velocity));
				EXPECT_TRUE(IsFinite(c.rb.angular_velocity));
				// Cones staying on the playable slab/rear shelf must not tunnel below ground_y
				if (c.rb.position.z >= -36.0 && c.rb.position.z <= 2.5) {
					EXPECT_TRUE(c.rb.position.y >= kGroundY - 0.15);
				}
				peak_vx = std::max(peak_vx, std::abs(c.rb.velocity.x));
				peak_vz = std::max(peak_vz, std::abs(c.rb.velocity.z));
				peak_omega = std::max(peak_omega, Length(c.rb.angular_velocity));
			}
		}

		for (const auto& c : smash_world.TrafficCones().Cones()) {
			if (c.rb.position.x < 0.0) continue;
			if (c.max_displacement > 1.0) ++hit_cones;
			chain_hits += c.cone_hits;
		}
		std::cout << "  Right smash: hit_cones=" << hit_cones << "/5 | chain_hits=" << chain_hits
		          << " | peak_vx=" << peak_vx << " | peak_vz=" << peak_vz
		          << " | peak_omega=" << peak_omega << " rad/s\n";
		EXPECT_TRUE(hit_cones >= 3);
		EXPECT_TRUE(peak_vx > 3.0);
		EXPECT_TRUE(peak_vz > 0.15);
		EXPECT_TRUE(peak_omega > 1.0);
		EXPECT_TRUE(chain_hits > 0);
	}

	// 4. Mirror check: leftward Pod smash through left boundary cones (x = -307.5..-319.5)
	{
		World left_world;
		left_world.PlayerPod().ResetPose(Vec3d(-296.0, kGroundY + 2.0, 0.0), Vec3d(-24.0, 0.0, 0.0), 0.0, 0.0, true);
		const XYBounds bounds{ -380.0, -260.0, -80.0, 40.0 };
		PodControlInput drive_l{};
		drive_l.left = true;

		for (int f = 0; f < 120; ++f) {
			const PodControlInput& in = (f < 75) ? drive_l : PodControlInput{};
			left_world.Advance(1.0 / 60.0, in, bounds);
		}
		int left_hit = 0;
		for (const auto& c : left_world.TrafficCones().Cones()) {
			if (c.spawn_base_pos.x > 0.0) continue;
			EXPECT_TRUE(IsFinite(c.rb.position));
			if (c.max_displacement > 1.0) ++left_hit;
		}
		std::cout << "  Left smash:  hit_cones=" << left_hit << "/5\n";
		EXPECT_TRUE(left_hit >= 3);
	}
}

} // namespace dg4_test
