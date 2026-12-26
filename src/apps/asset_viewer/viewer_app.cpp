#include "apps/asset_viewer/viewer_app.hpp"

#include "core/constants.hpp"
#include "core/log.hpp"
#include "core/version.hpp"
#include "platform/window.hpp"
#include "render/cpu_raytracer.hpp"
#include "render/gl_loader.hpp"
#include "render/raytracer_renderer.hpp"
#include "apps/asset_viewer/studio_scene.hpp"
#include "apps/asset_viewer/verification_scenarios.hpp"
#include "world/pod/pod_livery.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace dg4 {
namespace viewer {

int RunAssetViewerGui(const ViewerConfig& cfg, std::vector<AssetEntry>& entries) {
	PlatformWindow window;
	WindowConfig win_cfg;
	win_cfg.title = std::string("Digging Game 4 v") + std::string(EngineVersionString()) + " — 3D Asset Viewer | ?=Help";
	win_cfg.width = cfg.width;
	win_cfg.height = cfg.height;
	win_cfg.resizable = true;
	win_cfg.vsync = cfg.vsync;

	std::string err;
	if (!window.Create(win_cfg, &err)) {
		DG4_LOG_FATAL("VIEWER", "Window creation failed: ", err);
		return 1;
	}
	if (!gl::LoadGL43(&err)) {
		DG4_LOG_FATAL("VIEWER", "OpenGL 4.3 loader failed: ", err);
		return 1;
	}
	gl::EnableDebugLogging();
	gl::PrintDeviceInfo();

	RaytracerRenderer renderer;
	if (!renderer.Init(window.Width(), window.Height(), cfg.shaders_dir, &err)) {
		DG4_LOG_FATAL("VIEWER", "Renderer init failed: ", err);
		return 1;
	}
	renderer.Bvh().enable_sbvh = cfg.enable_sbvh;

	RenderScene scene;
	StudioScene studio;
	studio.Init(scene);
	WorldScenarioSession world_session;
	if (cfg.has_explicit_seed) {
		world_session.SetWorldSeed(cfg.world_seed);
	}

	size_t active_pos = cfg.start_pos;
	bool auto_turntable = true;
	bool show_help = false;
	StudioDisplayOptions opts;
	int pod_drill_mode = 1;
	int pod_track_mode = 1;
	static constexpr const char* kLightNames[3] = { "Studio", "Headlight", "Dramatic" };
	static constexpr double kDrillTargets[3] = { 0.0, 1.0, -1.0 };
	static constexpr double kTrackSpeeds[3] = { 0.0, 4.0, -4.0 };

	double orbit_yaw = 0.55;
	double orbit_pitch = 0.30;
	double orbit_dist = 14.0;
	double cam_fov = 52.0 * constants::kDegToRad;
	Vec3d cam_target(0.0, 2.0, 0.0);
	double asset_radius = 4.0;
	Bounds3d asset_bounds;

	// Free-look world camera state for WorldScenario entries
	Vec3d world_cam_pos(3.0, -15.0, 42.0);
	double world_yaw = 0.0;
	double world_pitch = 0.0;
	double world_fov = 60.0 * constants::kDegToRad;

	auto refresh_help_if_open = [&]() {
		if (!show_help) return;
		if (entries[active_pos].kind == AssetKind::WorldScenario) {
			renderer.SetOverlayText(BuildScenarioHelpOverlay(
				entries, active_pos, FormatTimeHours(world_session.TimeOfDay()),
				world_session.IsLivePlay(), SunExprName(world_session.SunExpression()),
				SkyEventName(world_session.CurrentSkyEvent()),
				world_session.SupportsTerrainSeed(),
				world_session.FormatSeedHex()));
		} else {
			renderer.SetOverlayText(BuildAssetHelpOverlay(
				entries, active_pos, kLightNames[opts.light_preset], opts.use_mtl, opts.show_floor, opts.show_gizmo));
		}
	};

	auto frame_current_asset = [&]() {
		AssetEntry& e = entries[active_pos];
		if (e.kind == AssetKind::WorldScenario) {
			const auto& scenarios = GetVerificationScenarios();
			const WorldScenarioPreset& p = scenarios[static_cast<size_t>(e.scenario_index)];
			CameraState wcam;
			world_session.LoadPreset(p, scene, cfg.assets_dir, wcam);
			world_cam_pos = wcam.position;
			world_yaw = std::atan2(wcam.direction.x, -wcam.direction.z);
			world_pitch = std::asin(Clamp(wcam.direction.y, -0.99, 0.99));
			world_fov = wcam.fov;
			DG4_LOG_INFO("VIEWER", "Selected #", e.id, "/", entries.size(),
				" [Scenario] '", e.name, "' (time=", FormatTimeHours(p.time_of_day), ")");
			refresh_help_if_open();
			return;
		}
		scene.Sky().enabled = false;
		asset_bounds = studio.ComputeAssetBounds(e, entries, scene);
		cam_target = asset_bounds.Center();
		asset_radius = std::max(2.0, Length(asset_bounds.Extent()) * 0.5);
		orbit_dist = std::max(5.0, asset_radius * 2.55);
		orbit_yaw = 0.55;
		orbit_pitch = 0.30;
		cam_fov = 52.0 * constants::kDegToRad;

		DG4_LOG_INFO("VIEWER", "Selected #", e.id, "/", entries.size(),
			" [", e.category, "] '", e.name, "' (radius=", asset_radius, ")");
		refresh_help_if_open();
	};

	frame_current_asset();

	using Clock = std::chrono::steady_clock;
	auto last_time = Clock::now();
	auto last_report = last_time;
	int frame_count = 0;

	while (!window.ShouldClose()) {
		window.PollEvents();
		const InputState& in = window.Input();

		if (in.WasPressed(Key::Slash)) {
			show_help = !show_help;
			if (show_help) {
				refresh_help_if_open();
				PrintControlsLegend(entries);
			} else {
				renderer.SetOverlayText("");
			}
		}
		if (in.WasPressed(Key::Escape)) {
			if (show_help) {
				show_help = false;
				renderer.SetOverlayText("");
			} else {
				window.RequestClose();
				break;
			}
		}
		if (window.ConsumeResized()) {
			renderer.Resize(window.Width(), window.Height());
		}

		const size_t total = entries.size();
		if (in.WasPressed(Key::LeftBracket) || in.WasPressed(Key::P)) {
			active_pos = (active_pos + total - 1) % total;
			frame_current_asset();
		}
		if (in.WasPressed(Key::RightBracket) || in.WasPressed(Key::N)) {
			active_pos = (active_pos + 1) % total;
			frame_current_asset();
		}
		const size_t total_pages = (total + kPageSize - 1) / kPageSize;
		if (total_pages > 1) {
			const size_t cur_page = active_pos / kPageSize;
			if (in.WasPressed(Key::PageDown) || in.WasPressed(Key::Tab)) {
				active_pos = ((cur_page + 1) % total_pages) * kPageSize;
				frame_current_asset();
			}
			if (in.WasPressed(Key::PageUp)) {
				active_pos = ((cur_page + total_pages - 1) % total_pages) * kPageSize;
				frame_current_asset();
			}
		}
		const Key digit_keys[10] = {
			Key::Digit1, Key::Digit2, Key::Digit3, Key::Digit4, Key::Digit5,
			Key::Digit6, Key::Digit7, Key::Digit8, Key::Digit9, Key::Digit0
		};
		const size_t page_base = (active_pos / kPageSize) * kPageSize;
		for (size_t slot = 0; slot < 10; ++slot) {
			if (in.WasPressed(digit_keys[slot])) {
				const size_t target = page_base + slot;
				if (target < total) {
					active_pos = target;
					frame_current_asset();
				}
			}
		}

		const bool is_scenario = (entries[active_pos].kind == AssetKind::WorldScenario);
		if (in.WasPressed(Key::C)) PrintAssetList(entries, active_pos);
		if (in.WasPressed(Key::Space)) {
			if (is_scenario) {
				world_session.ToggleLivePlay();
				DG4_LOG_INFO("VIEWER", "Scenario playback = ", world_session.IsLivePlay() ? "PLAY" : "HOLD");
				refresh_help_if_open();
			} else {
				auto_turntable = !auto_turntable;
				DG4_LOG_INFO("VIEWER", "Turntable = ", auto_turntable ? "ON" : "OFF");
			}
		}
		if (!is_scenario && in.WasPressed(Key::M)) {
			opts.use_mtl = !opts.use_mtl;
			DG4_LOG_INFO("VIEWER", "OBJ material mode = ", opts.use_mtl ? "MTL" : "Default");
			refresh_help_if_open();
		}
		if (!is_scenario && in.WasPressed(Key::L)) {
			opts.light_preset = (opts.light_preset + 1) % 3;
			DG4_LOG_INFO("VIEWER", "Lighting preset = ", kLightNames[opts.light_preset]);
			refresh_help_if_open();
		}
		if (in.WasPressed(Key::F1)) frame_current_asset();
		if (in.WasPressed(Key::F2)) {
			if (is_scenario) {
				const int expr = world_session.CycleSunExpression();
				DG4_LOG_INFO("VIEWER", "Cute Sun expression = ", SunExprName(expr));
				refresh_help_if_open();
			} else if (entries[active_pos].kind == AssetKind::Particles3D) {
				opts.particles_paused = !opts.particles_paused;
				DG4_LOG_INFO("VIEWER", "Particles = ", opts.particles_paused ? "PAUSED" : "RUNNING");
			} else {
				opts.pod_spin_prop = !opts.pod_spin_prop;
				DG4_LOG_INFO("VIEWER", "Pod propeller = ", opts.pod_spin_prop ? "SPINNING" : "FOLDED");
			}
		}
		if (in.WasPressed(Key::F3)) {
			if (is_scenario) {
				world_session.TriggerSunReact();
				DG4_LOG_INFO("VIEWER", "Triggered Cute Sun pod-reactive facing");
				refresh_help_if_open();
			} else {
				pod_drill_mode = (pod_drill_mode + 1) % 3;
				opts.pod_drill_target = kDrillTargets[pod_drill_mode];
				DG4_LOG_INFO("VIEWER", "Pod drill fold target = ", opts.pod_drill_target);
			}
		}
		if (in.WasPressed(Key::F4)) {
			if (is_scenario) {
				const int ev = world_session.CycleSkyEvent();
				DG4_LOG_INFO("VIEWER", "Sky spectacle = ", SkyEventName(ev));
				refresh_help_if_open();
			} else {
				pod_track_mode = (pod_track_mode + 1) % 3;
				opts.pod_track_speed = kTrackSpeeds[pod_track_mode];
				DG4_LOG_INFO("VIEWER", "Pod track speed = ", opts.pod_track_speed);
			}
		}
		if (!is_scenario && in.WasPressed(Key::F5)) {
			opts.show_floor = !opts.show_floor;
			DG4_LOG_INFO("VIEWER", "Studio floor = ", opts.show_floor ? "ON" : "OFF");
			refresh_help_if_open();
		}
		if (!is_scenario && in.WasPressed(Key::F6)) {
			opts.show_gizmo = !opts.show_gizmo;
			DG4_LOG_INFO("VIEWER", "3D axes & AABB gizmo = ", opts.show_gizmo ? "ON" : "OFF");
			refresh_help_if_open();
		}
		if (in.WasPressed(Key::F7)) {
			if (is_scenario) {
				if (world_session.SupportsTerrainSeed()) {
					if (in.IsDown(Key::LeftShift)) {
						world_session.ResetTerrainSeed();
						DG4_LOG_INFO("VIEWER", "Reset terrain seed to default: ", world_session.FormatSeedHex());
					} else {
						world_session.RandomizeTerrainSeed();
						DG4_LOG_INFO("VIEWER", "Randomized terrain seed: ", world_session.FormatSeedHex());
					}
					refresh_help_if_open();
				} else {
					DG4_LOG_INFO("VIEWER", "Terrain seed refresh is not applicable to this scenario");
				}
			} else {
				opts.pod_facing_left = !opts.pod_facing_left;
				DG4_LOG_INFO("VIEWER", "Pod facing = ", opts.pod_facing_left ? "LEFT (180 deg)" : "RIGHT (0 deg)");
			}
		}
		if (in.WasPressed(Key::F8)) {
			const auto next = static_cast<PodLivery>((static_cast<uint8_t>(studio.CurrentPodLivery()) + 1u) %
				static_cast<uint8_t>(PodLivery::Count));
			studio.SetPodLivery(scene, next);
			world_session.SetPodLivery(scene, next);
			DG4_LOG_INFO("VIEWER", "Pod livery = ", PodLiveryName(next));
		}
		if (in.WasPressed(Key::F12)) {
			const std::string out_path = entries[active_pos].slug + "_snapshot.png";
			CpuRenderOptions ropts;
			ropts.width = window.Width();
			ropts.height = window.Height();
			ropts.enable_sbvh = cfg.enable_sbvh;
			CpuRaytracer snap;
			std::string snap_err;
			if (snap.RenderToPng(scene, ropts, out_path, &snap_err)) {
				DG4_LOG_INFO("VIEWER", "Saved PNG screenshot -> ", out_path);
			} else {
				DG4_LOG_ERROR("VIEWER", "Failed to save PNG screenshot: ", snap_err);
			}
		}

		const auto now = Clock::now();
		const double dt = std::min(std::chrono::duration<double>(now - last_time).count(), 0.05);
		last_time = now;

		AssetEntry& active = entries[active_pos];
		if (active.kind == AssetKind::WorldScenario) {
			const double speed_mult = in.IsDown(Key::LeftShift) ? 3.0 : 1.0;
			if (in.IsDown(Key::A) || in.IsDown(Key::Left))  world_yaw   -= 1.2 * dt;
			if (in.IsDown(Key::D) || in.IsDown(Key::Right)) world_yaw   += 1.2 * dt;
			if (in.IsDown(Key::W) || in.IsDown(Key::Up))    world_pitch  = Clamp(world_pitch + 1.0 * dt, -1.45, 1.45);
			if (in.IsDown(Key::S) || in.IsDown(Key::Down))  world_pitch  = Clamp(world_pitch - 1.0 * dt, -1.45, 1.45);

			const Vec3d fwd(
				std::sin(world_yaw) * std::cos(world_pitch),
				std::sin(world_pitch),
				-std::cos(world_yaw) * std::cos(world_pitch));
			const Vec3d right = SafeNormalize(Cross(fwd, Vec3d(0.0, 1.0, 0.0)), Vec3d(1.0, 0.0, 0.0));
			if (in.IsDown(Key::T) || in.IsDown(Key::Q)) world_cam_pos += fwd * (38.0 * speed_mult * dt);
			if (in.IsDown(Key::G) || in.IsDown(Key::E)) world_cam_pos -= fwd * (38.0 * speed_mult * dt);
			if (in.IsDown(Key::F)) world_cam_pos -= right * (38.0 * speed_mult * dt);
			if (in.IsDown(Key::H)) world_cam_pos += right * (38.0 * speed_mult * dt);
			if (in.IsDown(Key::R)) world_cam_pos.y += 32.0 * speed_mult * dt;
			if (in.IsDown(Key::Y)) world_cam_pos.y -= 32.0 * speed_mult * dt;
			if (in.IsDown(Key::Z)) world_fov = Clamp(world_fov - 0.6 * dt, 10.0 * constants::kDegToRad, 105.0 * constants::kDegToRad);
			if (in.IsDown(Key::X)) world_fov = Clamp(world_fov + 0.6 * dt, 10.0 * constants::kDegToRad, 105.0 * constants::kDegToRad);
			if (in.IsDown(Key::F5)) world_session.ScrubTime(-1.8 * dt);
			if (in.IsDown(Key::F6)) world_session.ScrubTime( 1.8 * dt);

			CameraState wcam;
			wcam.position = world_cam_pos;
			wcam.direction = fwd;
			wcam.up = Vec3d(0.0, 1.0, 0.0);
			wcam.fov = world_fov;
			world_session.Update(dt, wcam);
			world_session.ExtractFrame(scene, wcam, window.Width(), window.Height());
		} else {
			const bool yaw_l = in.IsDown(Key::A) || in.IsDown(Key::Left) || in.IsDown(Key::F);
			const bool yaw_r = in.IsDown(Key::D) || in.IsDown(Key::Right) || in.IsDown(Key::H);
			const bool pit_u = in.IsDown(Key::W) || in.IsDown(Key::Up) || in.IsDown(Key::R);
			const bool pit_d = in.IsDown(Key::S) || in.IsDown(Key::Down) || in.IsDown(Key::Y);
			const bool zoom_in  = in.IsDown(Key::T) || in.IsDown(Key::Q);
			const bool zoom_out = in.IsDown(Key::G) || in.IsDown(Key::E);

			if (yaw_l) orbit_yaw -= 1.6 * dt;
			if (yaw_r) orbit_yaw += 1.6 * dt;
			if (auto_turntable && !yaw_l && !yaw_r) orbit_yaw += 0.45 * dt;
			if (pit_u) orbit_pitch = Clamp(orbit_pitch + 1.3 * dt, -1.48, 1.48);
			if (pit_d) orbit_pitch = Clamp(orbit_pitch - 1.3 * dt, -1.48, 1.48);
			if (zoom_in)  orbit_dist = Clamp(orbit_dist * std::exp(-1.2 * dt), asset_radius * 0.7, asset_radius * 12.0);
			if (zoom_out) orbit_dist = Clamp(orbit_dist * std::exp( 1.2 * dt), asset_radius * 0.7, asset_radius * 12.0);
			if (in.IsDown(Key::Z)) cam_fov = Clamp(cam_fov - 0.6 * dt, 0.35, 1.85);
			if (in.IsDown(Key::X)) cam_fov = Clamp(cam_fov + 0.6 * dt, 0.35, 1.85);

			studio.UpdateAnimations(dt, active.kind, opts);

			scene.BeginFrame();
			const Vec3d cam_offset(
				orbit_dist * std::cos(orbit_pitch) * std::sin(orbit_yaw),
				orbit_dist * std::sin(orbit_pitch),
				orbit_dist * std::cos(orbit_pitch) * std::cos(orbit_yaw));
			scene.Camera().position = cam_target + cam_offset;
			scene.Camera().direction = SafeNormalize(cam_target - scene.Camera().position, Vec3d(0.0, 0.0, -1.0));
			scene.Camera().up = Vec3d(0.0, 1.0, 0.0);
			scene.Camera().fov = cam_fov;

			studio.BuildFrame(scene, active, entries, asset_bounds, asset_radius, cam_target, opts);
		}

		const RenderStats rstats = renderer.Render(scene, studio.NextSeed());
		window.SwapBuffers();

		++frame_count;
		const double report_dt = std::chrono::duration<double>(now - last_report).count();
		if (report_dt >= 0.5) {
			char title[288];
			if (active.kind == AssetKind::WorldScenario) {
				const std::string t_str = FormatTimeHours(world_session.TimeOfDay());
				char seed_short[16];
				std::snprintf(seed_short, sizeof(seed_short), "%08X",
					static_cast<unsigned>(world_session.WorldSeed() & 0xFFFFFFFFULL));
				std::snprintf(title, sizeof(title),
					"DG4 v%s [#%d/%zu Scenario: %s] %.1f FPS | %dx%d | %d tris | %d BVH4 | T=%s %s | Sun:%s Ev:%s | Seed:%s | ?=Help",
					EngineVersionString().data(),
					active.id, total, active.name.c_str(),
					frame_count / report_dt, window.Width(), window.Height(),
					rstats.triangle_count, rstats.bvh4_node_count,
					t_str.c_str(), world_session.IsLivePlay() ? "PLAY" : "HOLD",
					SunExprName(world_session.SunExpression()),
					SkyEventName(world_session.CurrentSkyEvent()),
					seed_short);
			} else {
				std::snprintf(title, sizeof(title),
					"DG4 v%s [#%d/%zu %s: %s] %.1f FPS | %dx%d | %d tris | %d BVH4 | Light:%s %s | %s | ?=Help",
					EngineVersionString().data(),
					active.id, total, active.category.c_str(), active.name.c_str(),
					frame_count / report_dt, window.Width(), window.Height(),
					rstats.triangle_count, rstats.bvh4_node_count,
					kLightNames[opts.light_preset], auto_turntable ? "SPIN" : "HOLD",
					(active.kind == AssetKind::Pod) ? PodLiveryName(studio.CurrentPodLivery()) : "F8=Livery");
			}
			window.SetTitle(title);
			frame_count = 0;
			last_report = now;
		}
	}

	renderer.Shutdown();
	window.Destroy();
	return 0;
}

} // namespace viewer
} // namespace dg4
