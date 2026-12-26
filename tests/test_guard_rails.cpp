#include "test_harness.hpp"

#include "core/constants.hpp"
#include "render/render_scene.hpp"
#include "world/world.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>

namespace dg4_test {

using namespace dg4;

void TestGuardRailsLShapeAndFlightPass() {
	std::cout << "[TEST] L-Shaped 3D Guard Rails (Block Drive, Fly Over & Cone Bounce)...\n";

	constexpr double kGroundY = -4.0 * constants::kBlockHeight; // -24.0

	// 1. Spawn culling & static obstacle query bounds
	{
		RenderScene scene;
		World world;
		world.InitRenderResources(scene, "assets");
		EXPECT_TRUE(world.GuardRails().TriangleCount() > 400);
		EXPECT_TRUE(world.GuardRails().BlockingObstacles2D().size() == 2);
		EXPECT_TRUE(world.GuardRails().Colliders3D().size() == 4);

		std::vector<StaticBox2D> obs;
		world.Terrain().CollectStaticObstacles(Vec2d(-40.0, -40.0), Vec2d(40.0, 20.0), obs);
		EXPECT_TRUE(obs.empty());

		const int32_t steel_id = scene.FindMaterial("rail_steel");
		const int32_t yellow_id = scene.FindMaterial("rail_yellow");
		EXPECT_TRUE(steel_id >= 0 && yellow_id >= 0);

		auto count_rail_tris = [&](double cam_x) {
			CameraState cam;
			cam.position = Vec3d(cam_x, -16.0, 34.0);
			world.ExtractRenderScene(scene, cam, 1280, 720);
			int n = 0;
			for (const Triangle& t : scene.Triangles()) {
				if (t.material_id == steel_id || t.material_id == yellow_id) ++n;
			}
			return n;
		};
		EXPECT_TRUE(count_rail_tris(3.0) == 0);
		EXPECT_TRUE(count_rail_tris(315.0) > 200);
		EXPECT_TRUE(count_rail_tris(-315.0) > 200);
	}

	// 2. Ground driving is physically blocked at BOTH ends (cannot push through or drill guardrail)
	{
		World rw;
		rw.PlayerPod().ResetPose(Vec3d(306.0, kGroundY + 2.0, 0.0), Vec3d(0.0), 0.0, 0.0, false);
		PodControlInput drive_r{};
		drive_r.right = true;
		const XYBounds rb{ 280.0, 350.0, -50.0, 30.0 };
		for (int f = 0; f < 240; ++f) {
			rw.Advance(1.0 / 60.0, drive_r, rb);
		}
		const Vec3d rpos = rw.PlayerPod().Body().position;
		EXPECT_TRUE(IsFinite(rpos));
		EXPECT_TRUE(rpos.x > 312.0 && rpos.x < 323.45);
		EXPECT_TRUE(!rw.PlayerPod().IsDigging());
		std::cout << "  Right drive blocked at x=" << rpos.x << " (barrier at 323.45)\n";

		World lw;
		lw.PlayerPod().ResetPose(Vec3d(-306.0, kGroundY + 2.0, 0.0), Vec3d(0.0), 0.0, 0.0, true);
		PodControlInput drive_l{};
		drive_l.left = true;
		const XYBounds lb{ -350.0, -280.0, -50.0, 30.0 };
		for (int f = 0; f < 240; ++f) {
			lw.Advance(1.0 / 60.0, drive_l, lb);
		}
		const Vec3d lpos = lw.PlayerPod().Body().position;
		EXPECT_TRUE(IsFinite(lpos));
		EXPECT_TRUE(lpos.x < -312.0 && lpos.x > -323.45);
		EXPECT_TRUE(!lw.PlayerPod().IsDigging());
		std::cout << "  Left  drive blocked at x=" << lpos.x << " (barrier at -323.45)\n";
	}

	// 3. Flying clears the guardrail at BOTH ends and lands cleanly on the far side
	{
		World rw;
		rw.PlayerPod().ResetPose(Vec3d(314.0, kGroundY + 2.0, 0.0), Vec3d(0.0), 0.0, 0.0, false);
		const XYBounds rb{ 290.0, 360.0, -50.0, 50.0 };
		PodControlInput fly_up{};
		fly_up.thrust = true;
		PodControlInput fly_r{};
		fly_r.thrust = true;
		fly_r.right = true;
		double peak_y = kGroundY;
		for (int f = 0; f < 300; ++f) {
			const PodControlInput& in = (f < 75) ? fly_up : (f < 210 ? fly_r : PodControlInput{});
			rw.Advance(1.0 / 60.0, in, rb);
			peak_y = std::max(peak_y, rw.PlayerPod().Body().position.y);
		}
		const Vec3d rpos = rw.PlayerPod().Body().position;
		EXPECT_TRUE(IsFinite(rpos));
		EXPECT_TRUE(peak_y > kGroundY + GuardRailSystem::kRailHeight + 1.5);
		EXPECT_TRUE(rpos.x > 327.0);
		std::cout << "  Right fly over: peak_y=" << peak_y << " -> landed x=" << rpos.x << " y=" << rpos.y << "\n";

		World lw;
		lw.PlayerPod().ResetPose(Vec3d(-314.0, kGroundY + 2.0, 0.0), Vec3d(0.0), 0.0, 0.0, true);
		const XYBounds lb{ -360.0, -290.0, -50.0, 50.0 };
		PodControlInput fly_l{};
		fly_l.thrust = true;
		fly_l.left = true;
		double lpeak_y = kGroundY;
		for (int f = 0; f < 300; ++f) {
			const PodControlInput& in = (f < 75) ? fly_up : (f < 210 ? fly_l : PodControlInput{});
			lw.Advance(1.0 / 60.0, in, lb);
			lpeak_y = std::max(lpeak_y, lw.PlayerPod().Body().position.y);
		}
		const Vec3d lpos = lw.PlayerPod().Body().position;
		EXPECT_TRUE(IsFinite(lpos));
		EXPECT_TRUE(lpeak_y > kGroundY + GuardRailSystem::kRailHeight + 1.5);
		EXPECT_TRUE(lpos.x < -327.0);
		std::cout << "  Left  fly over: peak_y=" << lpeak_y << " -> landed x=" << lpos.x << " y=" << lpos.y << "\n";
	}

	// 4. Smashed 3D traffic cones collide with the guardrail and stay finite without tunneling into Leg 2
	{
		World w;
		w.PlayerPod().ResetPose(Vec3d(306.0, kGroundY + 2.0, 0.0), Vec3d(20.0, 0.0, 0.0), 0.0, 0.0, false);
		PodControlInput drive_r{};
		drive_r.right = true;
		const XYBounds bounds{ 280.0, 360.0, -60.0, 40.0 };
		for (int f = 0; f < 180; ++f) {
			w.Advance(1.0 / 60.0, (f < 90) ? drive_r : PodControlInput{}, bounds);
		}
		for (const auto& c : w.TrafficCones().Cones()) {
			if (c.spawn_base_pos.x < 0.0) continue;
			EXPECT_TRUE(IsFinite(c.rb.position));
			const bool inside_leg2 =
				(c.rb.position.x > 323.58 && c.rb.position.x < 324.42) &&
				(c.rb.position.y < kGroundY + GuardRailSystem::kRailHeight - 0.15) &&
				(c.rb.position.z > -4.40 && c.rb.position.z < 2.35);
			EXPECT_TRUE(!inside_leg2);
		}
	}
}

} // namespace dg4_test
