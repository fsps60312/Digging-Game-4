#include "apps/asset_viewer/studio_scene.hpp"
#include "apps/asset_viewer/verification_scenarios.hpp"

#include "assets/png_encoder.hpp"
#include "render/bvh_builder.hpp"
#include "render/cpu_raytracer.hpp"
#include "render/hud_overlay.hpp"
#include "render/video_recorder.hpp"
#include "world/pod/pod_livery.hpp"
#include "world/world.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>

namespace dg4 {
namespace viewer {

namespace {

StudioMaterials RegisterStudioMaterials(RenderScene& scene) {
	StudioMaterials m;
	auto reg = [&](const char* name, const Vec3f& diff, const Vec3f& spec, float exp, float amb_scale = 0.45f) {
		Material mtl;
		mtl.diffuse = diff;
		mtl.ambient = diff * amb_scale;
		mtl.specular = spec;
		mtl.specular_exp = exp;
		mtl.alpha = 1.0f;
		return scene.RegisterMaterial(name, mtl);
	};
	m.floor_light = reg("viewer_floor_light", Vec3f(0.28f, 0.31f, 0.36f), Vec3f(0.18f), 28.0f);
	m.floor_dark  = reg("viewer_floor_dark",  Vec3f(0.17f, 0.20f, 0.24f), Vec3f(0.12f), 20.0f);
	m.axis_x      = reg("viewer_axis_x",      Vec3f(0.95f, 0.22f, 0.22f), Vec3f(0.25f), 24.0f, 0.65f);
	m.axis_y      = reg("viewer_axis_y",      Vec3f(0.22f, 0.92f, 0.32f), Vec3f(0.25f), 24.0f, 0.65f);
	m.axis_z      = reg("viewer_axis_z",      Vec3f(0.25f, 0.55f, 0.98f), Vec3f(0.25f), 24.0f, 0.65f);
	m.bbox_wire   = reg("viewer_bbox_wire",   Vec3f(0.96f, 0.78f, 0.24f), Vec3f(0.20f), 16.0f, 0.70f);
	m.nozzle      = reg("viewer_nozzle",      Vec3f(0.42f, 0.46f, 0.52f), Vec3f(0.45f), 40.0f, 0.50f);
	return m;
}

void EmitRod3D(std::vector<Triangle>& dst, const Vec3d& a, const Vec3d& b, double radius, int32_t mtl) {
	const Vec3d d = b - a;
	const double len = Length(d);
	if (len < 1e-6 || radius <= 0.0) return;

	const Vec3d dir = d / len;
	const Vec3d up_ref = (std::abs(dir.y) < 0.9) ? Vec3d(0.0, 1.0, 0.0) : Vec3d(1.0, 0.0, 0.0);
	const Vec3d right = SafeNormalize(Cross(dir, up_ref), Vec3d(1.0, 0.0, 0.0)) * radius;
	const Vec3d up    = SafeNormalize(Cross(right, dir), Vec3d(0.0, 1.0, 0.0)) * radius;

	const Vec3d p0[4] = { a - right - up, a + right - up, a + right + up, a - right + up };
	const Vec3d p1[4] = { b - right - up, b + right - up, b + right + up, b - right + up };
	for (int i = 0; i < 4; ++i) {
		const int n = (i + 1) % 4;
		dst.emplace_back(p0[i], p0[n], p1[n], mtl);
		dst.emplace_back(p0[i], p1[n], p1[i], mtl);
	}
	dst.emplace_back(p0[0], p0[3], p0[2], mtl);
	dst.emplace_back(p0[0], p0[2], p0[1], mtl);
	dst.emplace_back(p1[0], p1[1], p1[2], mtl);
	dst.emplace_back(p1[0], p1[2], p1[3], mtl);
}

void EmitStudioFloor(std::vector<Triangle>& dst, double radius, const StudioMaterials& mtls) {
	const double extent = std::max(6.0, radius * 2.2);
	constexpr int kTiles = 8;
	const double step = (2.0 * extent) / static_cast<double>(kTiles);
	const double y_top = 0.0;
	const double y_bot = -std::max(0.25, radius * 0.04);

	for (int iz = 0; iz < kTiles; ++iz) {
		for (int ix = 0; ix < kTiles; ++ix) {
			const double x0 = -extent + ix * step;
			const double x1 = x0 + step;
			const double z0 = -extent + iz * step;
			const double z1 = z0 + step;
			const int32_t mtl = ((ix + iz) % 2 == 0) ? mtls.floor_light : mtls.floor_dark;
			dst.emplace_back(Vec3d(x0, y_top, z1), Vec3d(x1, y_top, z1), Vec3d(x1, y_top, z0), mtl);
			dst.emplace_back(Vec3d(x0, y_top, z1), Vec3d(x1, y_top, z0), Vec3d(x0, y_top, z0), mtl);
		}
	}
	const Vec3d t0(-extent, y_top,  extent), t1( extent, y_top,  extent);
	const Vec3d t2( extent, y_top, -extent), t3(-extent, y_top, -extent);
	const Vec3d b0(-extent, y_bot,  extent), b1( extent, y_bot,  extent);
	const Vec3d b2( extent, y_bot, -extent), b3(-extent, y_bot, -extent);
	auto quad = [&](const Vec3d& a, const Vec3d& b, const Vec3d& c, const Vec3d& d) {
		dst.emplace_back(a, b, c, mtls.floor_dark);
		dst.emplace_back(a, c, d, mtls.floor_dark);
	};
	quad(b0, b1, t1, t0);
	quad(b1, b2, t2, t1);
	quad(b2, b3, t3, t2);
	quad(b3, b0, t0, t3);
	quad(b0, b3, b2, b1);
}

void EmitGizmo3D(std::vector<Triangle>& dst, const Bounds3d& box, double radius, const StudioMaterials& mtls) {
	const double axis_len = std::max(2.0, radius * 1.15);
	const double axis_r = std::max(0.03, radius * 0.012);
	const Vec3d origin(0.0, 0.02, 0.0);
	EmitRod3D(dst, origin, origin + Vec3d(axis_len, 0.0, 0.0), axis_r, mtls.axis_x);
	EmitRod3D(dst, origin, origin + Vec3d(0.0, axis_len, 0.0), axis_r, mtls.axis_y);
	EmitRod3D(dst, origin, origin + Vec3d(0.0, 0.0, axis_len), axis_r, mtls.axis_z);

	if (box.IsValid()) {
		const Vec3d mn = box.min;
		const Vec3d mx = box.max;
		const double wr = std::max(0.018, radius * 0.006);
		const Vec3d c[8] = {
			{mn.x, mn.y, mn.z}, {mx.x, mn.y, mn.z}, {mx.x, mx.y, mn.z}, {mn.x, mx.y, mn.z},
			{mn.x, mn.y, mx.z}, {mx.x, mn.y, mx.z}, {mx.x, mx.y, mx.z}, {mn.x, mx.y, mx.z}
		};
		const int edges[12][2] = {
			{0,1},{1,2},{2,3},{3,0},
			{4,5},{5,6},{6,7},{7,4},
			{0,4},{1,5},{2,6},{3,7}
		};
		for (const auto& e : edges) {
			EmitRod3D(dst, c[e[0]], c[e[1]], wr, mtls.bbox_wire);
		}
	}
}

void EmitStudioLights(RenderScene& scene, int preset, const Vec3d& target, double radius,
	const Vec3d& cam_pos, bool include_pod_lights, const Pod& pod) {
	const double d = std::max(8.0, radius * 2.6);
	const double p_scale = (d * d) / 900.0;

	if (preset == 0) {
		// Balanced studio 3-point rig: rich shading contrast without clipping whites/roofs
		scene.AddLight({ target + Vec3d( 0.85 * d,  0.95 * d,  1.05 * d), 1450.0 * p_scale });
		scene.AddLight({ target + Vec3d(-1.05 * d,  0.55 * d,  0.65 * d),  620.0 * p_scale });
		scene.AddLight({ target + Vec3d( 0.10 * d,  0.80 * d, -1.20 * d),  540.0 * p_scale });
	} else if (preset == 1) {
		scene.AddLight({ cam_pos, 1500.0 * p_scale });
		scene.AddLight({ target + Vec3d(0.0, 1.2 * d, 0.0), 500.0 * p_scale });
	} else {
		scene.AddLight({ target + Vec3d(1.15 * d, 1.25 * d, 0.75 * d), 2200.0 * p_scale });
	}

	if (include_pod_lights) {
		pod.EmitHeadlights(scene);
	}
}

} // namespace

void StudioScene::Init(RenderScene& scene) {
	mtls_ = RegisterStudioMaterials(scene);
	pod_.RegisterMaterials(scene);
	pod_.ResetPose(Vec3d(0.0, 2.0, 0.0));
	gravels_.RegisterMaterials(scene);
	fumes_.RegisterMaterials(scene);
}

void StudioScene::SetPodLivery(RenderScene& scene, PodLivery livery) {
	pod_.SetLivery(scene, livery);
}

Bounds3d StudioScene::ComputeAssetBounds(AssetEntry& entry, std::vector<AssetEntry>& all_entries, RenderScene& scene) {
	EnsureAssetLoaded(entry, scene);
	if (entry.kind == AssetKind::Pod) {
		return Bounds3d{ Vec3d(-3.2, 0.0, -2.5), Vec3d(3.2, 5.5, 2.5) };
	}
	if (entry.kind == AssetKind::BlockGallery) {
		std::vector<Triangle> tmp;
		EmitGalleryTriangles(tmp, all_entries, scene);
		return ComputeBounds(tmp);
	}
	if (entry.kind == AssetKind::Particles3D) {
		return Bounds3d{ Vec3d(-4.5, 0.0, -4.5), Vec3d(4.5, 8.5, 4.5) };
	}
	return entry.bounds.IsValid() ? entry.bounds : Bounds3d{ Vec3d(-3.0, 0.0, -3.0), Vec3d(3.0, 6.0, 3.0) };
}

void StudioScene::UpdateAnimations(double dt, AssetKind active_kind, const StudioDisplayOptions& opts) {
	if (active_kind == AssetKind::Pod) {
		pod_.UpdateShowcase(dt, opts.pod_spin_prop, opts.pod_drill_target,
			opts.pod_track_speed, opts.pod_facing_left);
	} else if (active_kind == AssetKind::Particles3D && !opts.particles_paused) {
		particle_emit_accum_ += dt;
		while (particle_emit_accum_ >= 0.045) {
			particle_emit_accum_ -= 0.045;
			gravels_.Spawn(Vec3d(0.0, 1.1, 0.0),
				Vec3d(rng_.Range(-3.5, 3.5), rng_.Range(6.5, 11.5), rng_.Range(-3.5, 3.5)), rng_);
			fumes_.Spawn({
				Vec3d(0.0, 1.2, 0.0),
				Vec3d(rng_.Range(-0.8, 0.8), rng_.Range(3.0, 4.8), rng_.Range(-0.8, 0.8)),
				0.25, 2.4, 0.55, 2.6
			}, rng_);
		}
		gravels_.ResetForces();
		gravels_.ComputeForces();
		gravels_.UpdateVelocity(dt);
		gravels_.UpdatePosition(dt, XYBounds{ -20.0, 20.0, 0.0, 25.0 });
		fumes_.UpdatePosition(dt);
	}
}

void StudioScene::BuildFrame(RenderScene& scene, AssetEntry& active, std::vector<AssetEntry>& all_entries,
	const Bounds3d& asset_bounds, double asset_radius, const Vec3d& cam_target,
	const StudioDisplayOptions& opts) {
	scene.Sky().enabled = false;
	EmitStudioLights(scene, opts.light_preset, cam_target, asset_radius,
		scene.Camera().position, active.kind == AssetKind::Pod, pod_);

	if (opts.show_floor) {
		EmitStudioFloor(scene.Triangles(), asset_radius, mtls_);
	}

	if (active.kind == AssetKind::Pod) {
		pod_.EmitTriangles(scene.Triangles());
	} else if (active.kind == AssetKind::ObjModel) {
		if (opts.use_mtl || !active.has_mtl) {
			scene.Triangles().insert(scene.Triangles().end(), active.mesh_tris.begin(), active.mesh_tris.end());
		} else {
			for (Triangle t : active.mesh_tris) {
				t.material_id = 0;
				scene.Triangles().push_back(t);
			}
		}
	} else if (active.kind == AssetKind::BlockGallery) {
		EmitGalleryTriangles(scene.Triangles(), all_entries, scene);
	} else if (active.kind == AssetKind::BlockCube) {
		scene.Triangles().insert(scene.Triangles().end(), active.mesh_tris.begin(), active.mesh_tris.end());
	} else if (active.kind == AssetKind::Particles3D) {
		const auto nozzle = MakeCubeTriangles(Vec3d(0.7, 0.5, 0.7), mtls_.nozzle);
		EmitTransformedTriangles(scene.Triangles(), nozzle, Translate(Vec3d(0.0, 0.5, 0.0)));
		gravels_.EmitTriangles(scene.Triangles());
		fumes_.EmitTriangles(scene.Triangles());
	}

	if (opts.show_gizmo) {
		EmitGizmo3D(scene.Triangles(), asset_bounds, asset_radius, mtls_);
	}
}

int RunHeadlessVerify(std::vector<AssetEntry>& entries, const std::vector<size_t>& targets,
	const std::string& assets_dir, bool enable_sbvh) {
	RenderScene scene;
	StudioScene studio;
	studio.Init(scene);
	WorldScenarioSession world_session;
	StudioDisplayOptions opts;
	opts.show_floor = false;
	opts.show_gizmo = false;
	studio.UpdateAnimations(0.5, AssetKind::Pod, opts);
	for (int f = 0; f < 40; ++f) {
		studio.UpdateAnimations(1.0 / 60.0, AssetKind::Particles3D, opts);
	}

	BVHBuilder bvh;
	bvh.enable_sbvh = enable_sbvh;
	int failures = 0;

	std::cout << "=== Digging Game 4 — Headless 3D Asset Verification (" << targets.size() << " asset(s)) ===\n";
	for (size_t idx : targets) {
		AssetEntry& e = entries[idx];
		scene.BeginFrame();
		bool ok = false;
		if (e.kind == AssetKind::WorldScenario) {
			const auto& scenarios = GetVerificationScenarios();
			if (e.scenario_index >= 0 && static_cast<size_t>(e.scenario_index) < scenarios.size()) {
				CameraState cam;
				world_session.LoadPreset(scenarios[static_cast<size_t>(e.scenario_index)], scene, assets_dir, cam);
				world_session.ExtractFrame(scene, cam, 960, 540);
				ok = scene.Sky().enabled &&
					std::isfinite(scene.Sky().sun_sphere.x) &&
					std::isfinite(scene.Sky().sun_sphere.y) &&
					std::isfinite(scene.Sky().sun_sphere.z) &&
					std::isfinite(scene.Sky().sun_sphere.w);
			}
		} else {
			ok = EnsureAssetLoaded(e, scene);
			if (ok) {
				const Bounds3d b = studio.ComputeAssetBounds(e, entries, scene);
				studio.BuildFrame(scene, e, entries, b, 4.0, Vec3d(0.0), opts);
			}
		}

		const Bounds3d bounds = ComputeBounds(scene.Triangles());
		bool finite = !scene.Triangles().empty() && bounds.IsValid();
		for (const Triangle& t : scene.Triangles()) {
			for (int k = 0; k < 3; ++k) {
				if (!IsFinite(t.v[k])) { finite = false; break; }
			}
			if (!finite) break;
		}

		int d2 = 0, d4 = 0;
		bool bvh_ok = false;
		if (ok && finite) {
			bvh.Build(scene.Triangles());
			bvh_ok = bvh.VerifyBVH2(scene.Triangles().size(), d2) &&
			         bvh.VerifyBVH4(scene.Triangles().size(), d4);
		}

		const bool pass = ok && finite && bvh_ok;
		if (!pass) ++failures;
		const Vec3d sz = bounds.IsValid() ? bounds.Extent() : Vec3d(0.0);
		std::cout << "  [" << (pass ? "PASS" : "FAIL") << "] #" << e.id
		          << " [" << e.category << "] " << e.name
		          << " (" << e.slug << "): tris=" << scene.Triangles().size()
		          << " bvh4=" << bvh.Nodes4().size() << " depth4=" << d4
		          << " size=(" << std::fixed << std::setprecision(1)
		          << sz.x << "x" << sz.y << "x" << sz.z << ")\n";
	}

	if (failures == 0) {
		std::cout << "ALL " << targets.size() << " 3D ASSETS VERIFIED!\n";
		return 0;
	}
	std::cerr << failures << " ASSET(S) FAILED VERIFICATION!\n";
	return 1;
}

int RunRenderToPng(std::vector<AssetEntry>& entries, size_t target_idx,
	const std::string& assets_dir, const PngExportOptions& opts) {
	if (target_idx >= entries.size()) {
		std::cerr << "Invalid asset index for PNG export.\n";
		return 1;
	}
	AssetEntry& active = entries[target_idx];

	if (active.kind == AssetKind::WorldScenario) {
		const auto& scenarios = GetVerificationScenarios();
		if (active.scenario_index < 0 || static_cast<size_t>(active.scenario_index) >= scenarios.size()) {
			std::cerr << "Invalid scenario index for PNG export.\n";
			return 1;
		}
		RenderScene scene;
		WorldScenarioSession world_session;
		if (opts.has_seed_override) {
			world_session.SetWorldSeed(opts.seed_override);
		}
		world_session.SetPodLivery(scene, static_cast<PodLivery>(opts.livery_index % static_cast<int>(PodLivery::Count)));
		WorldScenarioPreset preset = scenarios[static_cast<size_t>(active.scenario_index)];
		if (opts.has_time_override) preset.time_of_day = opts.time_override;
		if (opts.has_fov_override) preset.fov_deg = opts.fov_deg;

		CameraState cam;
		const int out_w = std::max(64, opts.width);
		const int out_h = std::max(64, opts.height);
		world_session.LoadPreset(preset, scene, assets_dir, cam);
		world_session.ExtractFrame(scene, cam, out_w, out_h);

		CpuRaytracer raytracer;
		CpuRenderOptions ropts;
		ropts.width = out_w;
		ropts.height = out_h;
		ropts.enable_sbvh = opts.enable_sbvh;
		ropts.ssaa_2x = opts.ssaa_2x;
		std::vector<uint8_t> rgba;
		raytracer.Render(scene, ropts, rgba);
		std::string err;
		if (!WritePngFile(opts.output_path, out_w, out_h, rgba, &err)) {
			std::cerr << "Failed to write PNG '" << opts.output_path << "': " << err << "\n";
			return 1;
		}
		std::cout << "Rendered #" << active.id << " [Scenario] " << active.name
		          << " (" << scene.Triangles().size() << " tris) -> " << opts.output_path
		          << " (" << out_w << "x" << out_h << ")\n";
		return 0;
	}

	RenderScene scene;
	StudioScene studio;
	studio.Init(scene);
	studio.SetPodLivery(scene, static_cast<PodLivery>(opts.livery_index % static_cast<int>(PodLivery::Count)));
	studio.UpdateAnimations(0.5, AssetKind::Pod, opts.display);
	if (active.kind == AssetKind::Particles3D) {
		for (int f = 0; f < 55; ++f) {
			studio.UpdateAnimations(1.0 / 60.0, AssetKind::Particles3D, opts.display);
		}
	}

	const Bounds3d asset_bounds = studio.ComputeAssetBounds(active, entries, scene);
	const Vec3d cam_target = asset_bounds.Center();
	const double asset_radius = std::max(2.0, Length(asset_bounds.Extent()) * 0.5);
	const double orbit_dist = std::max(5.0, asset_radius * opts.dist_scale);
	const double fov_rad = Clamp(opts.fov_deg, 20.0, 105.0) * constants::kDegToRad;

	CpuRaytracer raytracer;
	auto render_angle = [&](double yaw_rad, double pitch_rad, int w, int h, std::vector<uint8_t>& out_rgba) {
		scene.BeginFrame();
		const Vec3d offset(
			orbit_dist * std::cos(pitch_rad) * std::sin(yaw_rad),
			orbit_dist * std::sin(pitch_rad),
			orbit_dist * std::cos(pitch_rad) * std::cos(yaw_rad));
		scene.Camera().position = cam_target + offset;
		scene.Camera().direction = SafeNormalize(cam_target - scene.Camera().position, Vec3d(0.0, 0.0, -1.0));
		scene.Camera().up = Vec3d(0.0, 1.0, 0.0);
		scene.Camera().fov = fov_rad;

		studio.BuildFrame(scene, active, entries, asset_bounds, asset_radius, cam_target, opts.display);

		CpuRenderOptions ropts;
		ropts.width = w;
		ropts.height = h;
		ropts.enable_sbvh = opts.enable_sbvh;
		ropts.ssaa_2x = opts.ssaa_2x;
		ropts.sky_gradient = opts.sky_gradient;
		raytracer.Render(scene, ropts, out_rgba);
	};

	std::string err;
	const int out_w = std::max(64, opts.width);
	const int out_h = std::max(64, opts.height);

	if (!opts.quad_views) {
		std::vector<uint8_t> rgba;
		render_angle(opts.yaw_deg * constants::kDegToRad, opts.pitch_deg * constants::kDegToRad, out_w, out_h, rgba);
		if (!WritePngFile(opts.output_path, out_w, out_h, rgba, &err)) {
			std::cerr << "Failed to write PNG '" << opts.output_path << "': " << err << "\n";
			return 1;
		}
		std::cout << "Rendered #" << active.id << " " << active.name << " (" << scene.Triangles().size()
		          << " tris) -> " << opts.output_path << " (" << out_w << "x" << out_h << ")\n";
		return 0;
	}

	// 2x2 multi-angle contact sheet: Front, 3/4 Hero, Right Side, Rear-Left Elevated
	const int tw = std::max(32, out_w / 2);
	const int th = std::max(32, out_h / 2);
	const int sheet_w = tw * 2;
	const int sheet_h = th * 2;
	std::vector<uint8_t> sheet(static_cast<size_t>(sheet_w) * static_cast<size_t>(sheet_h) * 4u, 255u);

	struct AngleSpec { double yaw; double pitch; int qx; int qy; };
	const AngleSpec angles[4] = {
		{   0.0, 10.0, 0, 0 }, // top-left: front
		{  35.0, 18.0, 1, 0 }, // top-right: 3/4 hero
		{  90.0, 12.0, 0, 1 }, // bottom-left: right side
		{ -142.0, 22.0, 1, 1 } // bottom-right: rear-left elevated
	};

	for (const AngleSpec& a : angles) {
		std::vector<uint8_t> tile;
		render_angle(a.yaw * constants::kDegToRad, a.pitch * constants::kDegToRad, tw, th, tile);
		for (int y = 0; y < th; ++y) {
			const int dst_y = a.qy * th + y;
			for (int x = 0; x < tw; ++x) {
				const int dst_x = a.qx * tw + x;
				const size_t si = (static_cast<size_t>(y) * static_cast<size_t>(tw) + static_cast<size_t>(x)) * 4u;
				const size_t di = (static_cast<size_t>(dst_y) * static_cast<size_t>(sheet_w) + static_cast<size_t>(dst_x)) * 4u;
				sheet[di + 0] = tile[si + 0];
				sheet[di + 1] = tile[si + 1];
				sheet[di + 2] = tile[si + 2];
				sheet[di + 3] = 255u;
			}
		}
	}

	// Crisp 2px slate divider lines between the 4 quadrants
	for (int x = 0; x < sheet_w; ++x) {
		for (int dy = -1; dy <= 0; ++dy) {
			const size_t di = (static_cast<size_t>(th + dy) * static_cast<size_t>(sheet_w) + static_cast<size_t>(x)) * 4u;
			sheet[di + 0] = 24; sheet[di + 1] = 32; sheet[di + 2] = 44; sheet[di + 3] = 255;
		}
	}
	for (int y = 0; y < sheet_h; ++y) {
		for (int dx = -1; dx <= 0; ++dx) {
			const size_t di = (static_cast<size_t>(y) * static_cast<size_t>(sheet_w) + static_cast<size_t>(tw + dx)) * 4u;
			sheet[di + 0] = 24; sheet[di + 1] = 32; sheet[di + 2] = 44; sheet[di + 3] = 255;
		}
	}

	if (!WritePngFile(opts.output_path, sheet_w, sheet_h, sheet, &err)) {
		std::cerr << "Failed to write PNG '" << opts.output_path << "': " << err << "\n";
		return 1;
	}
	std::cout << "Rendered 4-view sheet #" << active.id << " " << active.name
	          << " (" << scene.Triangles().size() << " tris) -> " << opts.output_path
	          << " (" << sheet_w << "x" << sheet_h << ")\n";
	return 0;
}

int RunWorldRenderToPng(const WorldPngOptions& opts) {
	RenderScene scene;
	World world(opts.has_seed_override ? opts.seed_override : sky::kDefaultTerrainSeed);
	world.InitRenderResources(scene, opts.assets_dir);
	world.SetDayCyclePaused(true);

	const double surface_y = -4.0 * constants::kBlockHeight; // -24.0
	Vec3d cam_pos(opts.cam_x, opts.cam_y, opts.cam_z);
	Vec3d look_target(opts.cam_x, opts.cam_y + opts.look_y_offset, 0.0);

	if (opts.underground) {
		// Carve a small pocket & position the pod underground with headlights on
		for (int gx = -1; gx <= 2; ++gx) {
			world.Terrain().SetBlock(Vec2i(gx, -10), 0);
		}
		world.Terrain().SetBlock(Vec2i(1, -11), 0);
		const Vec3d pod_pos(3.0, -9.5 * constants::kBlockHeight, 0.0);
		world.PlayerPod().ResetPose(pod_pos);
		cam_pos = Vec3d(3.0, pod_pos.y + 1.5, 34.0);
		look_target = Vec3d(3.0, pod_pos.y - 1.0, 0.0);
	} else {
		// Place pod cleanly on the ground surface near MaintenancePlant
		world.PlayerPod().ResetPose(Vec3d(opts.cam_x - 8.0, surface_y + 2.6, 0.0));
		// Step a few ticks so OreProcessingZone chimneys emit 3D smoke puffs
		const XYBounds sim_bounds{ opts.cam_x - 160.0, opts.cam_x + 160.0, -120.0, 80.0 };
		PodControlInput idle{};
		for (int i = 0; i < 45; ++i) {
			world.Advance(1.0 / 30.0, idle, sim_bounds);
		}
	}

	CpuRaytracer raytracer;
	auto render_tod = [&](double hours, int w, int h, int expr_override, bool aim_at_sun, std::vector<uint8_t>& out_rgba) {
		world.SetTimeOfDay(hours);
		CameraState cam;
		cam.position = cam_pos;
		cam.up = Vec3d(0.0, 1.0, 0.0);
		if (aim_at_sun) {
			cam.direction = Vec3d(sky::ComputeSunDirection(static_cast<float>(hours)));
			cam.fov = 13.0 * constants::kDegToRad;
		} else {
			cam.direction = SafeNormalize(look_target - cam_pos, Vec3d(0.0, 0.0, -1.0));
			cam.fov = Clamp(opts.fov_deg, 25.0, 105.0) * constants::kDegToRad;
		}
		world.ExtractRenderScene(scene, cam, w, h);
		if (expr_override >= 0) {
			sky::ApplyCuteSunPreset(scene.Sky(), expr_override);
		} else if (opts.sky_event > 0) {
			SkyEventController ev_ctrl;
			CuteSunController sun_ctrl;
			uint32_t ev_rng = 0x2468ACE1u;
			const float sun_x = scene.Sky().sun_sphere.x;
			const float anchor_x = static_cast<float>(cam.position.x);
			sky::TriggerSkyEvent(ev_ctrl, static_cast<SkyEventKind>(opts.sky_event),
				static_cast<float>(surface_y), sun_x, ev_rng, anchor_x);
			const float target_u = (opts.sky_event == 1) ? 0.56f : ((opts.sky_event == 2) ? 0.58f : 0.48f);
			const float total_t = ev_ctrl.duration * target_u;
			const int steps = std::max(1, static_cast<int>(total_t * 30.0f));
			const float step_dt = total_t / static_cast<float>(steps);
			const Vec3d sp = sky::ComputeSunPositionD(static_cast<float>(surface_y), static_cast<float>(hours));
			const Vec3f pp(world.PlayerPod().Body().position);
			for (int i = 0; i < steps; ++i) {
				bool fired = false;
				sky::UpdateSkyEvent(ev_ctrl, step_dt, static_cast<float>(surface_y), sun_x, ev_rng, fired, anchor_x);
				Vec3f target_p(0.0f);
				sky::SyncSkyEventToSky(ev_ctrl, scene.Sky(), &target_p);
				CuteSunInputs in;
				in.sun_pos = sp;
				in.cam_pos = Vec3f(scene.Camera().position);
				in.has_cam_pos = true;
				in.surface_y = static_cast<float>(surface_y);
				in.time_of_day = static_cast<float>(hours);
				in.pod_pos = pp;
				in.sky_event_active = (ev_ctrl.kind != 0);
				in.sky_event_kind = ev_ctrl.kind;
				in.sky_event_progress = scene.Sky().sky_event_a.w;
				in.sky_event_pos = target_p;
				in.sky_event_just_happened = fired;
				sky::UpdateCuteSun(sun_ctrl, step_dt, in, ev_rng);
			}
			sky::SyncCuteSunToSky(sun_ctrl, scene.Sky());
			sky::SyncSkyEventToSky(ev_ctrl, scene.Sky());
		} else if (opts.sun_react) {
			CuteSunController react_ctrl;
			uint32_t react_rng = 0x12345678u;
			const Vec3d sp = sky::ComputeSunPositionD(static_cast<float>(surface_y), static_cast<float>(hours));
			const Vec3f pp(world.PlayerPod().Body().position);
			for (int i = 0; i < 45; ++i) {
				CuteSunInputs in;
				in.sun_pos = sp;
				in.cam_pos = Vec3f(scene.Camera().position);
				in.has_cam_pos = true;
				in.surface_y = static_cast<float>(surface_y);
				in.time_of_day = static_cast<float>(hours);
				in.pod_pos = pp;
				in.pod_digging_surface = (i == 0);
				sky::UpdateCuteSun(react_ctrl, 1.0f / 30.0f, in, react_rng);
			}
			sky::SyncCuteSunToSky(react_ctrl, scene.Sky());
		}

		CpuRenderOptions ropts;
		ropts.width = w;
		ropts.height = h;
		ropts.enable_sbvh = opts.enable_sbvh;
		ropts.ssaa_2x = opts.ssaa_2x;
		raytracer.Render(scene, ropts, out_rgba);
	};

	std::string err;
	const int out_w = std::max(64, opts.width);
	const int out_h = std::max(64, opts.height);

	if (opts.sun_sheet) {
		const int tw = std::max(32, out_w / 2);
		const int th = std::max(32, out_h / 2);
		const int sheet_w = tw * 2;
		const int sheet_h = th * 2;
		std::vector<uint8_t> sheet(static_cast<size_t>(sheet_w) * static_cast<size_t>(sheet_h) * 4u, 255u);

		struct ExprTile { int expr; int qx; int qy; };
		const ExprTile tiles[4] = {
			{ static_cast<int>(CuteSunMode::IdleSmile),    0, 0 },
			{ static_cast<int>(CuteSunMode::CuriousTilt),  1, 0 },
			{ static_cast<int>(CuteSunMode::PlayfulWink),  0, 1 },
			{ static_cast<int>(CuteSunMode::SurprisedOoh), 1, 1 },
		};
		for (const ExprTile& et : tiles) {
			std::vector<uint8_t> tile;
			render_tod(opts.time_of_day, tw, th, et.expr, true, tile);
			for (int y = 0; y < th; ++y) {
				const int dst_y = et.qy * th + y;
				for (int x = 0; x < tw; ++x) {
					const int dst_x = et.qx * tw + x;
					const size_t si = (static_cast<size_t>(y) * static_cast<size_t>(tw) + static_cast<size_t>(x)) * 4u;
					const size_t di = (static_cast<size_t>(dst_y) * static_cast<size_t>(sheet_w) + static_cast<size_t>(dst_x)) * 4u;
					sheet[di + 0] = tile[si + 0];
					sheet[di + 1] = tile[si + 1];
					sheet[di + 2] = tile[si + 2];
					sheet[di + 3] = 255u;
				}
			}
		}
		for (int x = 0; x < sheet_w; ++x) {
			for (int dy = -1; dy <= 0; ++dy) {
				const size_t di = (static_cast<size_t>(th + dy) * static_cast<size_t>(sheet_w) + static_cast<size_t>(x)) * 4u;
				sheet[di + 0] = 24; sheet[di + 1] = 32; sheet[di + 2] = 44; sheet[di + 3] = 255;
			}
		}
		for (int y = 0; y < sheet_h; ++y) {
			for (int dx = -1; dx <= 0; ++dx) {
				const size_t di = (static_cast<size_t>(y) * static_cast<size_t>(sheet_w) + static_cast<size_t>(tw + dx)) * 4u;
				sheet[di + 0] = 24; sheet[di + 1] = 32; sheet[di + 2] = 44; sheet[di + 3] = 255;
			}
		}
		if (!WritePngFile(opts.output_path, sheet_w, sheet_h, sheet, &err)) {
			std::cerr << "Failed to write PNG '" << opts.output_path << "': " << err << "\n";
			return 1;
		}
		std::cout << "Rendered Cute Sun Expressions sheet (Idle/Curious/Wink/Ooh) -> "
		          << opts.output_path << " (" << sheet_w << "x" << sheet_h << ")\n";
		return 0;
	}

	if (!opts.tod_sheet) {
		std::vector<uint8_t> rgba;
		render_tod(opts.time_of_day, out_w, out_h, opts.sun_expr, false, rgba);
		if (!WritePngFile(opts.output_path, out_w, out_h, rgba, &err)) {
			std::cerr << "Failed to write PNG '" << opts.output_path << "': " << err << "\n";
			return 1;
		}
		std::cout << "Rendered World Vista (t=" << std::fixed << std::setprecision(2) << opts.time_of_day
		          << "h, " << scene.Triangles().size() << " tris) -> " << opts.output_path
		          << " (" << out_w << "x" << out_h << ")\n";
		return 0;
	}

	// 2x2 Time-of-Day contact sheet: Dawn, Noon, Sunset, Night
	const int tw = std::max(32, out_w / 2);
	const int th = std::max(32, out_h / 2);
	const int sheet_w = tw * 2;
	const int sheet_h = th * 2;
	std::vector<uint8_t> sheet(static_cast<size_t>(sheet_w) * static_cast<size_t>(sheet_h) * 4u, 255u);

	struct TodTile { double hours; int qx; int qy; };
	const TodTile tiles[4] = {
		{  6.4, 0, 0 }, // top-left: Dawn
		{ 12.0, 1, 0 }, // top-right: Noon
		{ 17.6, 0, 1 }, // bottom-left: Sunset
		{ 23.5, 1, 1 }, // bottom-right: Night
	};

	for (const TodTile& tt : tiles) {
		std::vector<uint8_t> tile;
		render_tod(tt.hours, tw, th, opts.sun_expr, false, tile);
		for (int y = 0; y < th; ++y) {
			const int dst_y = tt.qy * th + y;
			for (int x = 0; x < tw; ++x) {
				const int dst_x = tt.qx * tw + x;
				const size_t si = (static_cast<size_t>(y) * static_cast<size_t>(tw) + static_cast<size_t>(x)) * 4u;
				const size_t di = (static_cast<size_t>(dst_y) * static_cast<size_t>(sheet_w) + static_cast<size_t>(dst_x)) * 4u;
				sheet[di + 0] = tile[si + 0];
				sheet[di + 1] = tile[si + 1];
				sheet[di + 2] = tile[si + 2];
				sheet[di + 3] = 255u;
			}
		}
	}
	for (int x = 0; x < sheet_w; ++x) {
		for (int dy = -1; dy <= 0; ++dy) {
			const size_t di = (static_cast<size_t>(th + dy) * static_cast<size_t>(sheet_w) + static_cast<size_t>(x)) * 4u;
			sheet[di + 0] = 24; sheet[di + 1] = 32; sheet[di + 2] = 44; sheet[di + 3] = 255;
		}
	}
	for (int y = 0; y < sheet_h; ++y) {
		for (int dx = -1; dx <= 0; ++dx) {
			const size_t di = (static_cast<size_t>(y) * static_cast<size_t>(sheet_w) + static_cast<size_t>(tw + dx)) * 4u;
			sheet[di + 0] = 24; sheet[di + 1] = 32; sheet[di + 2] = 44; sheet[di + 3] = 255;
		}
	}

	if (!WritePngFile(opts.output_path, sheet_w, sheet_h, sheet, &err)) {
		std::cerr << "Failed to write PNG '" << opts.output_path << "': " << err << "\n";
		return 1;
	}
	std::cout << "Rendered 4-TOD World Vista sheet (Dawn/Noon/Sunset/Night, " << scene.Triangles().size()
	          << " tris) -> " << opts.output_path << " (" << sheet_w << "x" << sheet_h << ")\n";
	return 0;
}

int RunRecordToMp4(std::vector<AssetEntry>& entries, size_t target_idx,
	const std::string& assets_dir, const VideoExportOptions& opts) {
	if (target_idx >= entries.size()) {
		std::cerr << "Invalid asset index for MP4 export.\n";
		return 1;
	}
	const int out_w = std::max(64, opts.width & ~1);
	const int out_h = std::max(64, opts.height & ~1);
	const int fps = std::max(1, opts.fps);
	const int total_frames = std::max(1, static_cast<int>(std::round(std::max(0.1, opts.duration_sec) * fps)));
	const double dt = 1.0 / static_cast<double>(fps);

	VideoRecorderOptions rec_opts;
	rec_opts.output_path = opts.output_path;
	rec_opts.frames_dir = opts.frames_dir;
	rec_opts.width = out_w;
	rec_opts.height = out_h;
	rec_opts.fps = fps;
	rec_opts.crf = opts.crf;

	VideoRecorder recorder;
	std::string err;
	if (!recorder.Open(rec_opts, &err)) {
		std::cerr << "Failed to open VideoRecorder: " << err << "\n";
		return 1;
	}

	AssetEntry& active = entries[target_idx];
	HudOverlay hud;
	if (!opts.caption.empty()) {
		hud.SetText(opts.caption);
	} else {
		hud.SetText("# " + active.name + "\n* asset_viewer | " + std::to_string(out_w) + "x" + std::to_string(out_h) + " @ " + std::to_string(fps) + " fps");
	}

	CpuRaytracer raytracer;
	CpuRenderOptions ropts;
	ropts.width = out_w;
	ropts.height = out_h;
	ropts.enable_sbvh = opts.base.enable_sbvh;
	ropts.ssaa_2x = opts.base.ssaa_2x;
	ropts.sky_gradient = opts.base.sky_gradient;
	std::vector<uint8_t> rgba;

	if (active.kind == AssetKind::WorldScenario) {
		const auto& scenarios = GetVerificationScenarios();
		if (active.scenario_index < 0 || static_cast<size_t>(active.scenario_index) >= scenarios.size()) {
			std::cerr << "Invalid scenario index for MP4 export.\n";
			return 1;
		}
		RenderScene scene;
		WorldScenarioSession session;
		if (opts.base.has_seed_override) session.SetWorldSeed(opts.base.seed_override);
		session.SetPodLivery(scene, static_cast<PodLivery>(opts.base.livery_index % static_cast<int>(PodLivery::Count)));
		WorldScenarioPreset preset = scenarios[static_cast<size_t>(active.scenario_index)];
		if (opts.base.has_time_override) preset.time_of_day = opts.base.time_override;
		if (opts.base.has_fov_override) preset.fov_deg = opts.base.fov_deg;

		CameraState cam;
		session.LoadPreset(preset, scene, assets_dir, cam);
		session.SetLivePlay(opts.live_play);
		for (int f = 0; f < total_frames; ++f) {
			if (f > 0) session.Update(dt, cam);
			session.ExtractFrame(scene, cam, out_w, out_h);
			ropts.frame_seed = static_cast<uint32_t>(f);
			raytracer.Render(scene, ropts, rgba);
			CompositeHudOverlay(rgba, out_w, out_h, hud, 12, 12);
			if (!recorder.WriteFrame(rgba, &err)) {
				std::cerr << "Failed writing frame " << f << ": " << err << "\n";
				return 1;
			}
		}
	} else {
		RenderScene scene;
		StudioScene studio;
		studio.Init(scene);
		studio.SetPodLivery(scene, static_cast<PodLivery>(opts.base.livery_index % static_cast<int>(PodLivery::Count)));
		if (active.kind == AssetKind::Particles3D) {
			for (int p = 0; p < 30; ++p) studio.UpdateAnimations(1.0 / 60.0, AssetKind::Particles3D, opts.base.display);
		}
		const Bounds3d asset_bounds = studio.ComputeAssetBounds(active, entries, scene);
		const Vec3d cam_target = asset_bounds.Center();
		const double asset_radius = std::max(2.0, Length(asset_bounds.Extent()) * 0.5);
		const double orbit_dist = std::max(5.0, asset_radius * opts.base.dist_scale);
		const double fov_rad = Clamp(opts.base.fov_deg, 20.0, 105.0) * constants::kDegToRad;
		const double pitch_rad = opts.base.pitch_deg * constants::kDegToRad;

		for (int f = 0; f < total_frames; ++f) {
			if (f > 0) studio.UpdateAnimations(dt, active.kind, opts.base.display);
			const double t = static_cast<double>(f) / static_cast<double>(total_frames);
			const double yaw_rad = (opts.base.yaw_deg + opts.orbit_deg * t) * constants::kDegToRad;
			scene.BeginFrame();
			const Vec3d offset(
				orbit_dist * std::cos(pitch_rad) * std::sin(yaw_rad),
				orbit_dist * std::sin(pitch_rad),
				orbit_dist * std::cos(pitch_rad) * std::cos(yaw_rad));
			scene.Camera().position = cam_target + offset;
			scene.Camera().direction = SafeNormalize(cam_target - scene.Camera().position, Vec3d(0.0, 0.0, -1.0));
			scene.Camera().up = Vec3d(0.0, 1.0, 0.0);
			scene.Camera().fov = fov_rad;
			studio.BuildFrame(scene, active, entries, asset_bounds, asset_radius, cam_target, opts.base.display);
			ropts.frame_seed = static_cast<uint32_t>(f);
			raytracer.Render(scene, ropts, rgba);
			CompositeHudOverlay(rgba, out_w, out_h, hud, 12, 12);
			if (!recorder.WriteFrame(rgba, &err)) {
				std::cerr << "Failed writing frame " << f << ": " << err << "\n";
				return 1;
			}
		}
	}

	if (!recorder.Close(&err)) {
		std::cerr << "Failed finalizing video: " << err << "\n";
		return 1;
	}
	std::cout << "Recorded #" << active.id << " " << active.name
	          << " (" << recorder.FrameCount() << " frames, " << std::fixed << std::setprecision(2)
	          << recorder.DurationSeconds() << "s, " << recorder.OutputBytes() << " B) -> "
	          << recorder.OutputPath() << "\n";
	return 0;
}

} // namespace viewer
} // namespace dg4
