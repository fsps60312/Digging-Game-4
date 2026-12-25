#include "test_harness.hpp"

#include "assets/obj_loader.hpp"
#include "core/rng.hpp"
#include "render/bvh_builder.hpp"
#include "render/cpu_raytracer.hpp"
#include "render/hud_overlay.hpp"
#include "render/sky_model.hpp"
#include "world/terrain/far_landscape_mesh.hpp"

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

	// Verify per-material bilinear filtering vs nearest-neighbor on a 2x2 black/white checkerboard
	{
		RenderScene tex_scene;
		const std::vector<Vec4f> checker = {
			Vec4f(0.0f, 0.0f, 0.0f, 1.0f), Vec4f(1.0f, 1.0f, 1.0f, 1.0f),
			Vec4f(1.0f, 1.0f, 1.0f, 1.0f), Vec4f(0.0f, 0.0f, 0.0f, 1.0f)
		};
		const Vec3i tex_info = tex_scene.RegisterProceduralTexture("test_checker2x2", 2, 2, checker);
		Material m_near, m_bilin;
		m_near.diffuse = Vec3f(1.0f);
		m_near.ambient = Vec3f(1.0f);
		m_near.specular = Vec3f(0.0f);
		m_near.diffuse_texture = tex_info;
		m_near.bilinear_filter = false;
		m_bilin = m_near;
		m_bilin.bilinear_filter = true;
		const int32_t id_near = tex_scene.RegisterMaterial("checker_near", m_near);
		const int32_t id_bilin = tex_scene.RegisterMaterial("checker_bilin", m_bilin);

		auto make_quad = [](int32_t mtl_id) {
			std::vector<Triangle> ts;
			Triangle t0(Vec3d(-2.0, -2.0, 0.0), Vec3d(2.0, -2.0, 0.0), Vec3d(2.0, 2.0, 0.0), mtl_id);
			t0.uv[0] = Vec2f(0.0f, 0.0f); t0.uv[1] = Vec2f(1.0f, 0.0f); t0.uv[2] = Vec2f(1.0f, 1.0f);
			Triangle t1(Vec3d(-2.0, -2.0, 0.0), Vec3d(2.0, 2.0, 0.0), Vec3d(-2.0, 2.0, 0.0), mtl_id);
			t1.uv[0] = Vec2f(0.0f, 0.0f); t1.uv[1] = Vec2f(1.0f, 1.0f); t1.uv[2] = Vec2f(0.0f, 1.0f);
			ts.push_back(t0); ts.push_back(t1);
			return ts;
		};
		CpuRenderOptions qo;
		qo.width = 16; qo.height = 16;
		qo.jitter_subpixel = false;
		tex_scene.Camera().position = Vec3d(0.0, 0.0, 4.0);
		tex_scene.Camera().direction = Vec3d(0.0, 0.0, -1.0);

		tex_scene.BeginFrame();
		tex_scene.Triangles() = make_quad(id_near);
		std::vector<uint8_t> img_near, img_bilin;
		rt.Render(tex_scene, qo, img_near);

		tex_scene.BeginFrame();
		tex_scene.Triangles() = make_quad(id_bilin);
		rt.Render(tex_scene, qo, img_bilin);

		// Center pixel hits UV ~ (0.5, 0.5): quad faces +Z (n.y=0 -> hemi=0.94, amb=diff*0.5*0.94=0.47*diff).
		// Nearest picks crisp corner texel (0 or ~120); bilinear blends to ~0.5*0.47*255 (~60).
		const size_t mid = (8u * 16u + 8u) * 4u;
		EXPECT_TRUE(img_near[mid] < 15 || img_near[mid] > 105);
		EXPECT_TRUE(img_bilin[mid] > 45 && img_bilin[mid] < 75);
		EXPECT_TRUE(std::abs(static_cast<int>(img_near[mid]) - static_cast<int>(img_bilin[mid])) > 35);

		std::vector<TriangleGeomData> gg; std::vector<TriangleAttrData> ga;
		std::vector<GpuMaterialData> gm; std::vector<uint32_t> gl;
		tex_scene.PackGpuBuffers(gg, ga, gm, gl);
		EXPECT_NEAR(gm[static_cast<size_t>(id_near)].tex_filter, 0.0, 1e-6);
		EXPECT_NEAR(gm[static_cast<size_t>(id_bilin)].tex_filter, 1.0, 1e-6);
	}
}

void TestSkyAndLandscape() {
	std::cout << "[TEST] Procedural Sky, Far Landscape, Ground Plane & Soil Back Wall...\n";

	SkyState dawn, noon, sunset, night;
	dawn.enabled = noon.enabled = sunset.enabled = night.enabled = true;
	sky::UpdateTimeOfDay(dawn, 6.4f);
	sky::UpdateTimeOfDay(noon, 12.0f);
	sky::UpdateTimeOfDay(sunset, 17.6f);
	sky::UpdateTimeOfDay(night, 23.5f);

	// Sun arc & day/night state invariants
	EXPECT_TRUE(dawn.sun_dir.x < 0.0f);
	EXPECT_TRUE(noon.sun_dir.y > 0.8f);
	EXPECT_TRUE(noon.night < 0.05f);
	EXPECT_TRUE(sunset.sun_dir.x > 0.0f);
	EXPECT_TRUE(Length(sunset.horizon - dawn.horizon) > 0.1f); // distinct dawn vs sunset palettes
	EXPECT_TRUE(Length(night.sun_color) < 1e-4f);
	EXPECT_TRUE(night.night > 0.9f);
	EXPECT_TRUE(night.moon_dir.y > 0.0f);

	// Backdrop brightness & determinism
	const Vec3f eye(0.0f, -10.0f, 30.0f);
	const Vec3f up_ray = SafeNormalize(Vec3f(0.1f, 0.45f, -0.9f));
	const Vec3f noon_sky_a = sky::Backdrop(noon, eye, up_ray);
	const Vec3f noon_sky_b = sky::Backdrop(noon, eye, up_ray);
	const Vec3f night_sky = sky::Backdrop(night, eye, up_ray);
	EXPECT_NEAR(noon_sky_a.x, noon_sky_b.x, 1e-6);
	EXPECT_NEAR(noon_sky_a.y, noon_sky_b.y, 1e-6);
	EXPECT_NEAR(noon_sky_a.z, noon_sky_b.z, 1e-6);
	const float noon_lum = noon_sky_a.x + noon_sky_a.y + noon_sky_a.z;
	const float night_lum = night_sky.x + night_sky.y + night_sky.z;
	EXPECT_TRUE(noon_lum > night_lum + 0.5f);

	// FarLandscapeMesh genuine 3D triangles replace analytic ground/wall & raymarched terrain:
	//   - Zero vertices strictly below curved ocean sea_y(z) (clean Sutherland-Hodgman shoreline clip)
	//   - Outdoor coastal beach behind slab receives daylight; underground cave stays dark
	//   - CpuRaytracer hits recessed brown soil back wall triangles directly via BVH4
	RenderScene mesh_scene;
	FarLandscapeMesh landscape;
	landscape.Init(mesh_scene, noon.surface_y, noon.slab_back_z, noon.ground_far_z, sky::kDefaultTerrainSeed, Vec3i(-1, -1, -1));
	EXPECT_TRUE(landscape.IsInitialized());
	EXPECT_TRUE(landscape.TotalTerrainTriangleCount() > 500u);
	const size_t initial_atlas_size = mesh_scene.TexturePixels().size();
	const double sea_y0 = static_cast<double>(noon.surface_y + sky::kSeaLevelOffset);
	for (size_t ci = 0; ci < landscape.ChunkCount(); ++ci) {
		for (const Triangle& t : landscape.ChunkTriangles(ci)) {
			EXPECT_TRUE(t.has_normals);
			for (int k = 0; k < 3; ++k) {
				const double sea_z = sea_y0 - (t.v[k].z * t.v[k].z) / (2.0 * static_cast<double>(sky::kOceanCylinderRadius));
				EXPECT_TRUE(t.v[k].y >= sea_z - 1e-2);
			}
		}
	}

	EXPECT_TRUE(sky::SunReaches(noon, Vec3f(0.0f, noon.surface_y, 0.0f)));
	EXPECT_TRUE(sky::SunReaches(noon, Vec3f(0.0f, -27.0f, -200.0f))); // outdoor coastal beach
	EXPECT_TRUE(!sky::SunReaches(noon, Vec3f(0.0f, -27.0f, 0.0f)));   // underground cave

	// CpuRaytracer integration: noon sky brighter than midnight sky, and cave wall renders brown soil
	mesh_scene.Sky().enabled = true;
	mesh_scene.Sky().surface_y = noon.surface_y;
	mesh_scene.Sky().slab_back_z = noon.slab_back_z;
	mesh_scene.Sky().ground_far_z = noon.ground_far_z;
	CpuRenderOptions ropts;
	ropts.width = 48;
	ropts.height = 36;
	CpuRaytracer rt;

	std::vector<uint8_t> rgba_noon, rgba_night, rgba_wall;
	mesh_scene.BeginFrame();
	mesh_scene.Camera().position = Vec3d(0.0, -10.0, 40.0);
	mesh_scene.Camera().direction = SafeNormalize(Vec3d(0.0, 0.15, -1.0));
	sky::UpdateTimeOfDay(mesh_scene.Sky(), 12.0f);
	rt.Render(mesh_scene, ropts, rgba_noon);
	sky::UpdateTimeOfDay(mesh_scene.Sky(), 23.5f);
	rt.Render(mesh_scene, ropts, rgba_night);
	const size_t top_px = (2u * 48u + 24u) * 4u;
	const int noon_px_sum = rgba_noon[top_px] + rgba_noon[top_px + 1] + rgba_noon[top_px + 2];
	const int night_px_sum = rgba_night[top_px] + rgba_night[top_px + 1] + rgba_night[top_px + 2];
	EXPECT_TRUE(noon_px_sum > night_px_sum + 180);

	// Looking straight into -Z below surface_y must hit the brown soil back wall triangles (R > B, non-black)
	mesh_scene.BeginFrame();
	mesh_scene.Camera().position = Vec3d(0.0, -45.0, 20.0);
	mesh_scene.Camera().direction = Vec3d(0.0, 0.0, -1.0);
	landscape.EmitVisible(mesh_scene, mesh_scene.Triangles(), XYBounds{ -40.0, 40.0, -70.0, -10.0 }, mesh_scene.Camera());
	mesh_scene.AddLight({ Vec3d(0.0, -45.0, 10.0), 400.0 });
	sky::UpdateTimeOfDay(mesh_scene.Sky(), 12.0f);
	rt.Render(mesh_scene, ropts, rgba_wall);
	const size_t mid_px = (18u * 48u + 24u) * 4u;
	EXPECT_TRUE(rgba_wall[mid_px + 0] > rgba_wall[mid_px + 2] + 10);
	EXPECT_TRUE(rgba_wall[mid_px + 0] > 20);

	// Arbitrary-X non-repeating terrain streaming, LRU eviction round-trip determinism & fixed GPU atlas size
	{
		std::vector<Triangle> origin_tris;
		CameraState cam0;
		cam0.position = Vec3d(0.0, 10.0, 42.0);
		cam0.direction = Vec3d(0.0, 0.0, -1.0);
		landscape.EmitVisible(mesh_scene, origin_tris, XYBounds{ -40.0, 40.0, -10.0, 40.0 }, cam0);
		EXPECT_TRUE(!origin_tris.empty());

		// Stream far-off coordinates (including x = -1255, -50000, +123456) and force full LRU eviction
		for (double cx : { -1255.0, -10000.0, -12000.0, -14000.0, -16000.0, -18000.0, -20000.0, -50000.0, 123456.0 }) {
			std::vector<Triangle> far_tris;
			CameraState cf;
			cf.position = Vec3d(cx, 10.0, 42.0);
			cf.direction = Vec3d(0.0, 0.0, -1.0);
			landscape.EmitVisible(mesh_scene, far_tris, XYBounds{ cx - 40.0, cx + 40.0, -10.0, 40.0 }, cf);
			EXPECT_TRUE(!far_tris.empty());
			bool covers_x = false;
			for (const Triangle& t : far_tris) {
				if (t.v[0].x >= cx - 250.0 && t.v[0].x <= cx + 250.0) { covers_x = true; }
				for (int k = 0; k < 3; ++k) {
					const double sea_z = sea_y0 - (t.v[k].z * t.v[k].z) / (2.0 * static_cast<double>(sky::kOceanCylinderRadius));
					EXPECT_TRUE(t.v[k].y >= sea_z - 1e-2);
					EXPECT_TRUE(std::isfinite(t.v[k].x) && std::isfinite(t.v[k].y) && std::isfinite(t.v[k].z));
				}
			}
			EXPECT_TRUE(covers_x);
		}
		// Static GPU texture atlas MUST NOT grow across arbitrary-X streaming
		EXPECT_TRUE(mesh_scene.TexturePixels().size() == initial_atlas_size);
		EXPECT_TRUE(landscape.OccupiedChunkCount() <= FarLandscapeMesh::kMaxChunkSlots);

		// Returning to x = 0 after full eviction must regenerate bit-for-bit identical terrain geometry & normals
		std::vector<Triangle> return_tris;
		landscape.EmitVisible(mesh_scene, return_tris, XYBounds{ -40.0, 40.0, -10.0, 40.0 }, cam0);
		EXPECT_TRUE(return_tris.size() == origin_tris.size());
		if (return_tris.size() == origin_tris.size()) {
			for (size_t i = 0; i < origin_tris.size(); ++i) {
				for (int k = 0; k < 3; ++k) {
					EXPECT_NEAR(return_tris[i].v[k].x, origin_tris[i].v[k].x, 1e-9);
					EXPECT_NEAR(return_tris[i].v[k].y, origin_tris[i].v[k].y, 1e-9);
					EXPECT_NEAR(return_tris[i].v[k].z, origin_tris[i].v[k].z, 1e-9);
					EXPECT_NEAR(return_tris[i].n[k].x, origin_tris[i].n[k].x, 1e-6);
					EXPECT_NEAR(return_tris[i].n[k].y, origin_tris[i].n[k].y, 1e-6);
					EXPECT_NEAR(return_tris[i].n[k].z, origin_tris[i].n[k].z, 1e-6);
				}
			}
		}
	}

	// Real planetary scale invariants:
	//   - Horizontal ocean cylinder R = 6,371 km (axis parallel to X, constant across X)
	//   - Concentric sun orbit at fixed H_sun = 1 AU (149.6M km) with constant GPU radius w = 100
	//   - Symmetric 1:1 circle bent parallel on cylinder (-14.5 deg midnight .. +14.5 deg noon) for 50/50 day/night
	for (float h : { 0.0f, 3.0f, 5.75f, 6.0f, 9.0f, 12.0f, 15.0f, 18.0f, 21.0f, 23.5f }) {
		SkyState hs = noon;
		sky::UpdateTimeOfDay(hs, h);
		EXPECT_NEAR(hs.sun_sphere.w, sky::kSunGpuRadius, 1e-4);

		const double sea_y_d = static_cast<double>(hs.surface_y + sky::kSeaLevelOffset);
		const Vec3d sp_d = sky::ComputeSunPositionD(hs.surface_y, h);
		const double rad_cyl = std::hypot(sp_d.y - (sea_y_d - static_cast<double>(sky::kOceanCylinderRadius)), sp_d.z);
		EXPECT_NEAR(rad_cyl / sky::kSunOrbitRadiusMeters, 1.0, 1e-6);
	}
	{
		const Vec3f u_noon = sky::ComputeSunDirection(12.0f);
		const Vec3f u_rise = sky::ComputeSunDirection(6.0f);
		const Vec3f u_set  = sky::ComputeSunDirection(18.0f);
		const Vec3f u_mid  = sky::ComputeSunDirection(0.0f);
		EXPECT_TRUE(u_noon.y > 0.24f && u_noon.y < 0.26f); // +14.5 deg
		EXPECT_NEAR(u_noon.x, 0.0, 1e-4);
		EXPECT_NEAR(u_rise.y, 0.0, 1e-4);
		EXPECT_TRUE(u_rise.x < -0.20f);
		EXPECT_NEAR(u_set.y, 0.0, 1e-4);
		EXPECT_TRUE(u_set.x > 0.20f);
		EXPECT_NEAR(u_mid.y, -u_noon.y, 1e-4); // exact symmetric 50/50 day/night (-14.5 deg)
		EXPECT_NEAR(u_mid.x, 0.0, 1e-4);
	}

	// Real 3D background terrain invariants: seamless shelf join, deterministic 64-bit seed, non-repetition & bays
	{
		SkyState ts;
		ts.enabled = true;
		ts.surface_y = -24.0f;
		ts.ground_far_z = -36.0f;
		ts.terrain_seed = sky::kDefaultTerrainSeed;
		const float sea_y = ts.surface_y + sky::kSeaLevelOffset;
		for (double x : { -50000.0, -1255.0, -300.0, 0.0, 300.0, 123456.0 }) {
			EXPECT_NEAR(sky::TerrainHeight(ts, x, ts.ground_far_z), ts.surface_y, 1e-3);
		}
		// Deterministic with fixed seed
		EXPECT_NEAR(sky::TerrainHeight(ts, 92.0, -420.0), sky::TerrainHeight(ts, 92.0, -420.0), 1e-6);

		// Non-repetition across arbitrary X (zero periodic wrapping at 1040 m / 2080 m / large X)
		// Sample a +-336 m window (>2 massif cells) so open coastal bays at x_a & x_b never false-positive.
		auto profile_diff = [&](double x_a, double x_b) {
			double sum = 0.0;
			for (int i = -12; i <= 12; ++i) {
				const double dx = static_cast<double>(i) * 28.0;
				sum += std::abs(sky::TerrainHeight(ts, x_a + dx, -430.0) - sky::TerrainHeight(ts, x_b + dx, -430.0));
			}
			return sum;
		};
		EXPECT_TRUE(profile_diff(0.0, 1040.0) > 25.0);
		EXPECT_TRUE(profile_diff(0.0, 2080.0) > 25.0);
		EXPECT_TRUE(profile_diff(0.0, -1255.0) > 25.0);
		EXPECT_TRUE(profile_diff(0.0, 50000.0) > 25.0);

		// Different startup seed produces distinct terrain at the same (x, z)
		SkyState ts_alt = ts;
		ts_alt.terrain_seed = 0xDEADBEEFCAFE1234ULL;
		double seed_diff = 0.0;
		for (double x = -300.0; x <= 300.0; x += 60.0) {
			seed_diff += std::abs(sky::TerrainHeight(ts, x, -430.0) - sky::TerrainHeight(ts_alt, x, -430.0));
		}
		EXPECT_TRUE(seed_diff > 25.0);

		// Genuine 3D landform diversity across x in [-1200, +1200]: alpine peaks, plateaus/hills, plains/beaches & open ocean
		bool has_alpine = false, has_mid = false, has_low_coast = false, has_ocean = false;
		for (double z = -120.0; z >= -1400.0; z -= 60.0) {
			for (double x = -1200.0; x <= 1200.0; x += 60.0) {
				const float h = sky::TerrainHeight(ts, x, z);
				if (h > ts.surface_y + 75.0f) has_alpine = true;
				if (h >= ts.surface_y + 20.0f && h <= ts.surface_y + 55.0f) has_mid = true;
				if (h >= sea_y && h <= ts.surface_y + 8.0f) has_low_coast = true;
				if (h < sea_y) has_ocean = true;
			}
		}
		EXPECT_TRUE(has_alpine);
		EXPECT_TRUE(has_mid);
		EXPECT_TRUE(has_low_coast);
		EXPECT_TRUE(has_ocean);
		EXPECT_TRUE(sky::TerrainHeight(ts, -117.0, sky::kTerrainFarZ) < sea_y);
		EXPECT_TRUE(sky::TerrainHeight(ts,    0.0, sky::kTerrainFarZ) < sea_y);
		EXPECT_TRUE(sky::TerrainHeight(ts,  117.0, sky::kTerrainFarZ) < sea_y);

		// Horizontal cylinder invariance across X (-50 km, 0, +50 km): identical horizon dip & distance!
		const float dip_test = -0.0028f; // ~-0.16 deg (below 12.87 km ground horizon -0.1157 deg)
		const Vec3f d_hor(0.0f, std::sin(dip_test), -std::cos(dip_test));
		float t_neg = 0.0f, t_mid = 0.0f, t_pos = 0.0f;
		bool c_neg = false, c_mid = false, c_pos = false;
		EXPECT_TRUE(sky::IntersectCurvedOcean(ts, Vec3f(-50000.0f, -15.0f, 42.0f), d_hor, 1e6f, t_neg, c_neg));
		EXPECT_TRUE(sky::IntersectCurvedOcean(ts, Vec3f(     0.0f, -15.0f, 42.0f), d_hor, 1e6f, t_mid, c_mid));
		EXPECT_TRUE(sky::IntersectCurvedOcean(ts, Vec3f( 50000.0f, -15.0f, 42.0f), d_hor, 1e6f, t_pos, c_pos));
		EXPECT_NEAR(t_neg, t_mid, 1.0);
		EXPECT_NEAR(t_pos, t_mid, 1.0);

		// 6,371 km ocean cylinder physically hides midnight sun from BOTH aerial & coastal surface views
		{
			SkyState mid = ts;
			sky::UpdateTimeOfDay(mid, 0.0f);
			const Vec3f to_msun = sky::ComputeSunDirection(0.0f);
			for (const Vec3f eye : { Vec3f(3.0f, 140.0f, 42.0f), Vec3f(3.0f, -15.0f, -36.0f) }) {
				float dt = 0.0f; bool dcurved = false;
				EXPECT_TRUE(sky::IntersectCurvedOcean(mid, eye, to_msun, 1e6f, dt, dcurved));
				const Vec3f c_mid = sky::Backdrop(mid, eye, to_msun);
				// Cool night ocean (may catch full-moon blue glitter path at mirror angle), never warm bright sun disk
				EXPECT_TRUE(c_mid.x < 0.6f && c_mid.y < 0.6f && c_mid.z >= c_mid.x);
			}
			// Grazing ray just below the horizon hits the curved 6,371 km ocean cylinder behind z = -36
			const Vec3f d_graze = SafeNormalize(Vec3f(0.0f, -0.015f, -0.9999f));
			float dt = 0.0f; bool dcurved = false;
			EXPECT_TRUE(sky::IntersectCurvedOcean(mid, Vec3f(3.0f, -15.0f, 42.0f), d_graze, 1e6f, dt, dcurved));
			// Verify grazing-angle ocean wave pre-filter keeps nearby horizon rays smooth & finite
			const Vec3f c_g0 = sky::Backdrop(noon, Vec3f(0.0f, 95.0f, 42.0f), SafeNormalize(Vec3f(0.0f, -0.020f, -1.0f)));
			const Vec3f c_g1 = sky::Backdrop(noon, Vec3f(0.0f, 95.0f, 42.0f), SafeNormalize(Vec3f(0.0f, -0.022f, -1.0f)));
			EXPECT_TRUE(IsFinite(c_g0) && IsFinite(c_g1));
			EXPECT_TRUE(Length(c_g0 - c_g1) < 0.15f);
		}

		// Sunrise (06:00) & Sunset (18:00): upper sun limb clears 12.87 km curved ocean horizon while lower limb is occluded!
		for (float h : { 6.0f, 18.0f }) {
			const Vec3f eye(3.0f, -15.0f, 42.0f);
			SkyState hs = ts;
			sky::UpdateTimeOfDay(hs, h);
			const Vec3f su = sky::ComputeSunDirection(h);
			float ot_hi = 0.0f, ot_lo = 0.0f;
			bool c_hi = false, c_lo = false;
			const Vec3f d_hi = SafeNormalize(su + Vec3f(0.0f, 0.042f, 0.0f)); // +2.4 deg (inside 2.75 deg radius)
			const Vec3f d_lo = SafeNormalize(su - Vec3f(0.0f, 0.042f, 0.0f)); // -2.4 deg (below horizon)
			EXPECT_TRUE(!sky::IntersectCurvedOcean(hs, eye, d_hi, 1e6f, ot_hi, c_hi));
			EXPECT_TRUE(sky::IntersectCurvedOcean(hs, eye, d_lo, 1e6f, ot_lo, c_lo));
		}
	}

	SkyState sun_s;
	sun_s.enabled = true;
	sun_s.surface_y = -24.0f;
	sun_s.ground_far_z = -36.0f;
	sun_s.seed = sky::kFixedTerrainSeed;
	sky::UpdateTimeOfDay(sun_s, 15.0f);
	const Vec3d sc_d = sky::ComputeSunPositionD(sun_s.surface_y, 15.0f);
	const Vec3f sc(sun_s.sun_sphere.x, sun_s.sun_sphere.y, sun_s.sun_sphere.z);
	const float sr = sun_s.sun_sphere.w;
	const Vec3f b_fwd(0.0f, 0.0f, 1.0f);
	const Vec3f b_right(1.0f, 0.0f, 0.0f);
	const Vec3f b_up(0.0f, 1.0f, 0.0f);
	const Vec3f sun_eye(0.0f, -15.0f, 42.0f);

	auto sample_face = [&](float fx, float fy, int preset) {
		sky::ApplyCuteSunPreset(sun_s, preset);
		// Override roll/yaw/pitch to 0 so exact local (fx, fy) hits the intended feature
		sun_s.sun_pose = Vec4f(0.0f, 0.0f, 0.0f, 0.5f);
		const Vec3f n = SafeNormalize(b_right * fx + b_up * fy + b_fwd * std::sqrt(std::max(1.0f - fx * fx - fy * fy, 0.0f)));
		const Vec3f ray_d = SafeNormalize(sc + n * sr);
		return sky::Backdrop(sun_s, sun_eye, ray_d);
	};
	const Vec3f c_forehead = sample_face(0.0f, 0.55f, static_cast<int>(CuteSunMode::IdleSmile));
	const Vec3f c_eye      = sample_face(-0.25f, 0.10f, static_cast<int>(CuteSunMode::IdleSmile));
	const Vec3f c_cheek    = sample_face(0.42f, -0.07f, static_cast<int>(CuteSunMode::HappySquint));
	const Vec3f c_ooh      = sample_face(0.11f, -0.14f, static_cast<int>(CuteSunMode::SurprisedOoh));
	const Vec3f c_wink_m   = sample_face(0.11f, -0.14f, static_cast<int>(CuteSunMode::PlayfulWink));
	EXPECT_TRUE(c_forehead.x > c_eye.x + 0.3f);                                   // bright golden sun vs dark espresso eye
	EXPECT_TRUE((c_cheek.x - c_cheek.y) > (c_forehead.x - c_forehead.y) + 0.25f); // rosy cheek much redder than forehead gold
	EXPECT_TRUE(Length(c_ooh - c_wink_m) > 0.4f);                                 // wide grin corner vs golden skin outside 'o'

	// Animated cute sun controller transitions across modes deterministically over 30s
	CuteSunController ctrl;
	uint32_t rng_s = 12345u;
	uint32_t seen_mask = 0u;
	for (int i = 0; i < 900; ++i) {
		CuteSunInputs in;
		in.sun_pos = sc_d;
		in.surface_y = sun_s.surface_y;
		in.time_of_day = 15.0f;
		in.pod_pos = Vec3f(0.0f, -22.0f, 0.0f);
		sky::UpdateCuteSun(ctrl, 1.0f / 30.0f, in, rng_s);
		seen_mask |= (1u << ctrl.mode);
		EXPECT_TRUE(std::isfinite(ctrl.yaw) && std::isfinite(ctrl.roll) && std::isfinite(ctrl.mouth_o));
	}
	int modes_seen = 0;
	for (int m = 0; m < 8; ++m) if (seen_mask & (1u << m)) ++modes_seen;
	EXPECT_TRUE(modes_seen >= 3);

	// Idle independence: sun does NOT track pod position when not reacting to it
	CuteSunController idle_l, idle_r;
	uint32_t rng_l = 777u, rng_r = 777u;
	for (int i = 0; i < 45; ++i) {
		CuteSunInputs in_l, in_r;
		in_l.sun_pos = in_r.sun_pos = sc_d;
		in_l.surface_y = in_r.surface_y = sun_s.surface_y;
		in_l.time_of_day = in_r.time_of_day = 15.0f;
		in_l.pod_pos = Vec3f(-180.0f, -22.0f, 0.0f);
		in_r.pod_pos = Vec3f( 180.0f, -22.0f, 0.0f);
		sky::UpdateCuteSun(idle_l, 1.0f / 30.0f, in_l, rng_l);
		sky::UpdateCuteSun(idle_r, 1.0f / 30.0f, in_r, rng_r);
	}
	EXPECT_TRUE(!idle_l.reacting_to_pod && !idle_r.reacting_to_pod);
	EXPECT_NEAR(idle_l.yaw, idle_r.yaw, 1e-5);
	EXPECT_NEAR(idle_l.pitch, idle_r.pitch, 1e-5);
	EXPECT_NEAR(idle_l.gaze_x, idle_r.gaze_x, 1e-5);
	EXPECT_NEAR(idle_l.gaze_y, idle_r.gaze_y, 1e-5);

	// Natural reaction delay + screen-consistent virtual-sun facing at Afternoon 15:00
	auto ctrl_fwd = [](const CuteSunController& c) {
		const float cp = std::cos(c.pitch);
		return Vec3f(std::sin(c.yaw) * cp, std::sin(c.pitch), std::cos(c.yaw) * cp);
	};
	CuteSunController react_15;
	uint32_t rng_15 = 888u;
	const Vec3f pod_15(9.0f, -21.0f, 0.0f);
	const Vec3f cam_15(9.0f, -21.0f, 47.4f);
	for (int i = 0; i < 65; ++i) {
		CuteSunInputs in;
		in.sun_pos = sc_d;
		in.cam_pos = cam_15;
		in.has_cam_pos = true;
		in.surface_y = sun_s.surface_y;
		in.time_of_day = 15.0f;
		in.pod_pos = pod_15;
		in.pod_digging_surface = (i == 0);
		sky::UpdateCuteSun(react_15, 1.0f / 30.0f, in, rng_15);
		if (i == 1) {
			// Immediately after trigger, reaction must be queued with a natural notice delay
			EXPECT_TRUE(react_15.has_pending && !react_15.reacting_to_pod);
		}
	}
	EXPECT_TRUE(react_15.reacting_to_pod);
	const Vec3d sun_eff_15 = sky::ComputeVirtualSunPosition(sc_d, Vec3d(cam_15), Vec3d(pod_15));
	EXPECT_TRUE(Dot(Vec3d(ctrl_fwd(react_15)), SafeNormalize(Vec3d(pod_15) - sun_eff_15)) > 0.999);

	// Pod-reactive facing at Noon 12:00 (shared camera sees visible left/right turn toward pod)
	sky::UpdateTimeOfDay(sun_s, 12.0f);
	const Vec3d sc12_d = sky::ComputeSunPositionD(sun_s.surface_y, 12.0f);
	const Vec3f cam_12(0.0f, -22.0f, 47.4f);
	const Vec3f pod_l(-180.0f, -22.0f, 0.0f);
	const Vec3f pod_r( 180.0f, -22.0f, 0.0f);
	CuteSunController react_l, react_r;
	rng_l = 888u; rng_r = 888u;
	for (int i = 0; i < 65; ++i) {
		CuteSunInputs in_l, in_r;
		in_l.sun_pos = in_r.sun_pos = sc12_d;
		in_l.cam_pos = in_r.cam_pos = cam_12;
		in_l.has_cam_pos = in_r.has_cam_pos = true;
		in_l.surface_y = in_r.surface_y = sun_s.surface_y;
		in_l.time_of_day = in_r.time_of_day = 12.0f;
		in_l.pod_pos = pod_l; in_r.pod_pos = pod_r;
		in_l.pod_digging_surface = in_r.pod_digging_surface = (i == 0);
		sky::UpdateCuteSun(react_l, 1.0f / 30.0f, in_l, rng_l);
		sky::UpdateCuteSun(react_r, 1.0f / 30.0f, in_r, rng_r);
	}
	EXPECT_TRUE(react_l.reacting_to_pod && react_r.reacting_to_pod);
	const Vec3d sun_eff_l = sky::ComputeVirtualSunPosition(sc12_d, Vec3d(cam_12), Vec3d(pod_l));
	const Vec3d sun_eff_r = sky::ComputeVirtualSunPosition(sc12_d, Vec3d(cam_12), Vec3d(pod_r));
	EXPECT_TRUE(react_l.yaw < -0.35f && react_r.yaw > 0.35f);
	EXPECT_NEAR(react_l.yaw + react_r.yaw, 0.0, 1e-4);
	EXPECT_TRUE(Dot(Vec3d(ctrl_fwd(react_l)), SafeNormalize(Vec3d(pod_l) - sun_eff_l)) > 0.999);
	EXPECT_TRUE(Dot(Vec3d(ctrl_fwd(react_r)), SafeNormalize(Vec3d(pod_r) - sun_eff_r)) > 0.999);

	// Distant sky spectacles (Rocket, Fireworks, Meteor): render visibly & sun turns to watch after delay
	sky::UpdateTimeOfDay(sun_s, 15.0f);
	for (int ek = 1; ek <= 3; ++ek) {
		SkyEventController ev;
		CuteSunController sun_ev;
		uint32_t ev_rng = 2026u + static_cast<uint32_t>(ek);
		sky::TriggerSkyEvent(ev, static_cast<SkyEventKind>(ek), sun_s.surface_y, sun_s.sun_sphere.x, ev_rng);
		const float tgt_u = (ek == 1) ? 0.56f : ((ek == 2) ? 0.58f : 0.48f);
		const int steps = static_cast<int>(ev.duration * tgt_u * 30.0f);
		Vec3f target_p(0.0f);
		SkyState ev_sky = sun_s;
		for (int i = 0; i < steps; ++i) {
			bool fired = false;
			sky::UpdateSkyEvent(ev, 1.0f / 30.0f, sun_s.surface_y, sun_s.sun_sphere.x, ev_rng, fired);
			sky::SyncSkyEventToSky(ev, ev_sky, &target_p);
			CuteSunInputs in;
			in.sun_pos = sc_d;
			in.cam_pos = cam_15;
			in.has_cam_pos = true;
			in.surface_y = sun_s.surface_y;
			in.time_of_day = 15.0f;
			in.pod_pos = pod_15;
			in.sky_event_active = (ev.kind != 0);
			in.sky_event_kind = ev.kind;
			in.sky_event_progress = ev_sky.sky_event_a.w;
			in.sky_event_pos = target_p;
			in.sky_event_just_happened = fired;
			sky::UpdateCuteSun(sun_ev, 1.0f / 30.0f, in, ev_rng);
		}
		// Measure peak visible delta around the spectacle center (covers firework burst ring too)
		SkyState no_ev_sky = ev_sky;
		no_ev_sky.sky_event_a.w = 0.0f;
		float max_diff = 0.0f;
		for (int sy = -2; sy <= 2; ++sy) {
			for (int sx = -2; sx <= 2; ++sx) {
				const Vec3f sample_p = target_p + Vec3f(sx * 40.0f, sy * 35.0f, 0.0f);
				const Vec3f dir_ev = SafeNormalize(sample_p - sun_eye);
				const float d = Length(sky::Backdrop(ev_sky, sun_eye, dir_ev) - sky::Backdrop(no_ev_sky, sun_eye, dir_ev));
				if (d > max_diff) max_diff = d;
			}
		}
		EXPECT_TRUE(max_diff > 0.15f);
		EXPECT_TRUE(sun_ev.target_kind == 2);
		EXPECT_TRUE(sun_ev.yaw < 0.0f); // event staged opposite afternoon +X sun -> sun looks left (-X)

		// Far-X viewport anchoring: at x=120,000 the spectacle spawns around the viewport and renders visibly
		// with cancellation-free rays while the sun turns by the exact same angle as at x=0.
		constexpr float kFarX = 120000.0f;
		SkyEventController ev_far;
		CuteSunController sun_far;
		uint32_t far_rng = 2026u + static_cast<uint32_t>(ek);
		sky::TriggerSkyEvent(ev_far, static_cast<SkyEventKind>(ek), sun_s.surface_y, sun_s.sun_sphere.x, far_rng, kFarX);
		Vec3f target_far(0.0f);
		SkyState far_sky = sun_s;
		const Vec3f cam_far(kFarX + cam_15.x, cam_15.y, cam_15.z);
		for (int i = 0; i < steps; ++i) {
			bool fired = false;
			sky::UpdateSkyEvent(ev_far, 1.0f / 30.0f, sun_s.surface_y, sun_s.sun_sphere.x, far_rng, fired, kFarX);
			sky::SyncSkyEventToSky(ev_far, far_sky, &target_far);
			CuteSunInputs in;
			in.sun_pos = sc_d;
			in.cam_pos = cam_far;
			in.has_cam_pos = true;
			in.surface_y = sun_s.surface_y;
			in.time_of_day = 15.0f;
			in.pod_pos = Vec3f(kFarX + pod_15.x, pod_15.y, pod_15.z);
			in.sky_event_active = (ev_far.kind != 0);
			in.sky_event_kind = ev_far.kind;
			in.sky_event_progress = far_sky.sky_event_a.w;
			in.sky_event_pos = target_far;
			in.sky_event_just_happened = fired;
			sky::UpdateCuteSun(sun_far, 1.0f / 30.0f, in, far_rng);
		}
		EXPECT_TRUE(std::abs(target_far.x - kFarX) < 900.0f);
		EXPECT_TRUE(sun_far.target_kind == 2 && sun_far.yaw < 0.0f);
		EXPECT_NEAR(sun_far.yaw, sun_ev.yaw, 1e-3);
		SkyState no_far_sky = far_sky;
		no_far_sky.sky_event_a.w = 0.0f;
		float max_far_diff = 0.0f;
		for (int sy = -2; sy <= 2; ++sy) {
			for (int sx = -2; sx <= 2; ++sx) {
				const Vec3f sample_p = target_far + Vec3f(sx * 40.0f, sy * 35.0f, 0.0f);
				const Vec3f dir_ev = SafeNormalize(sample_p - cam_far);
				const float d = Length(sky::Backdrop(far_sky, cam_far, dir_ev) - sky::Backdrop(no_far_sky, cam_far, dir_ev));
				if (d > max_far_diff) max_far_diff = d;
			}
		}
		EXPECT_TRUE(max_far_diff > 0.05f);
	}

	std::cout << "  Verified dawn/noon/sunset/night palettes, ground/soil-wall hits, cute 3D sun, delays & sky spectacles (modes="
	          << modes_seen << ")\n";
}

} // namespace dg4_test
