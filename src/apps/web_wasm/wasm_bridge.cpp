#include "core/constants.hpp"
#include "platform/input.hpp"
#include "render/bvh_builder.hpp"
#include "render/camera_controller.hpp"
#include "render/render_scene.hpp"
#include "render/sky_model.hpp"
#include "world/pod/pod_livery.hpp"
#include "world/terrain/world_generator.hpp"
#include "world/world.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr int kLiverySize = 256;
constexpr int kTerrainW = 96;
constexpr int kTerrainH = 256;
constexpr int kMaxTerrainSlots = 18;
constexpr int kFrameStateFloats = 118;

inline uint8_t ToU8(float v) {
	const float c = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
	return static_cast<uint8_t>(c * 255.0f + 0.5f);
}

inline uint32_t ConvertTextureRgba8(const dg4::RenderScene& scene, const dg4::Vec3i& info,
	int expect_w, int expect_h, std::vector<uint8_t>& out_rgba) {
	const size_t n = static_cast<size_t>(expect_w) * static_cast<size_t>(expect_h);
	out_rgba.resize(n * 4u);
	if (info.z < 0 || info.x != expect_w || info.y != expect_h) return 0u;
	const auto& atlas = scene.TexturePixels();
	const size_t base = static_cast<size_t>(info.z);
	if (base + n > atlas.size()) return 0u;
	uint32_t hash = 2166136261u;
	for (size_t i = 0; i < n; ++i) {
		const dg4::Vec4f& p = atlas[base + i];
		const uint8_t r = ToU8(p.x), g = ToU8(p.y), b = ToU8(p.z), a = ToU8(p.w);
		out_rgba[i * 4u + 0u] = r;
		out_rgba[i * 4u + 1u] = g;
		out_rgba[i * 4u + 2u] = b;
		out_rgba[i * 4u + 3u] = a;
		hash ^= static_cast<uint32_t>(r) | (static_cast<uint32_t>(g) << 8) |
			(static_cast<uint32_t>(b) << 16) | (static_cast<uint32_t>(a) << 24);
		hash *= 16777619u;
	}
	return hash;
}

struct EngineState {
	dg4::World world;
	dg4::RenderScene scene;
	dg4::CameraController camera;
	dg4::BVHBuilder bvh;
	dg4::InputState cam_input;
	dg4::DiggingGame2WorldGenerator probe_gen;

	std::vector<dg4::TriangleGeomData> geom;
	std::vector<dg4::TriangleAttrData> attr;
	std::vector<dg4::GpuMaterialData> mtls;
	std::vector<uint32_t> lights;

	std::vector<float> mtl_flat;
	std::vector<float> bvh2_f32;
	std::vector<float> geom_f32;
	std::vector<float> attr_f32;
	std::array<float, kFrameStateFloats> frame_state{};

	std::array<std::vector<uint8_t>, 3> livery_rgba{};
	std::array<uint32_t, 3> livery_hash{ 0u, 0u, 0u };
	int32_t livery_ver = 0;

	std::array<std::vector<uint8_t>, kMaxTerrainSlots> slot_rgba{};
	std::array<uint32_t, kMaxTerrainSlots> slot_hash{};
	std::array<int32_t, kMaxTerrainSlots> slot_ver{};
	uint64_t last_tex_ver = 0;

	std::vector<float> mtl_tex_ids;
	std::vector<uint8_t> mtl_is_soil_wall;
	size_t mapped_mtl_count = 0;
	int32_t last_w = 960;
	int32_t last_h = 540;
	uint64_t seed = dg4::sky::kDefaultTerrainSeed;

	explicit EngineState(uint64_t s) : world(s), probe_gen(s), seed(s) {
		world.InitRenderResources(scene, "");
		SyncTextures();
		RebuildMaterialMap();
	}

	void Reset(uint64_t s) {
		seed = s;
		probe_gen = dg4::DiggingGame2WorldGenerator(s);
		world.ResetSimulation(s);
		camera = dg4::CameraController{};
		last_tex_ver = 0;
		SyncTextures();
	}

	void RebuildMaterialMap() {
		const auto& mats = scene.Materials();
		if (mats.size() == mapped_mtl_count) return;
		mtl_tex_ids.assign(mats.size(), -1.0f);
		mtl_is_soil_wall.assign(mats.size(), 0u);
		const auto catalog = dg4::DiggingGame2WorldGenerator::BuildBlockCatalog();
		for (const auto& def : catalog) {
			if (!def.solid) continue;
			const int32_t id = scene.FindMaterial("block_" + def.name);
			if (id > 0 && static_cast<size_t>(id) < mats.size()) {
				mtl_tex_ids[static_cast<size_t>(id)] = static_cast<float>(def.id - 1u);
			}
		}
		const int32_t wall_id = scene.FindMaterial("soil_back_wall");
		if (wall_id > 0 && static_cast<size_t>(wall_id) < mats.size()) {
			mtl_tex_ids[static_cast<size_t>(wall_id)] = 0.0f;
			mtl_is_soil_wall[static_cast<size_t>(wall_id)] = 1u;
		}
		const char* pod_names[3] = { "pod_body_side_pos", "pod_body_side_neg", "pod_body_roof" };
		for (int i = 0; i < 3; ++i) {
			const int32_t id = scene.FindMaterial(pod_names[i]);
			if (id > 0 && static_cast<size_t>(id) < mats.size()) {
				mtl_tex_ids[static_cast<size_t>(id)] = static_cast<float>(16 + i);
			}
		}
		for (int s = 0; s < kMaxTerrainSlots; ++s) {
			char name[32];
			std::snprintf(name, sizeof(name), "far_landscape_slot_%02d", s);
			const int32_t id = scene.FindMaterial(name);
			if (id > 0 && static_cast<size_t>(id) < mats.size()) {
				mtl_tex_ids[static_cast<size_t>(id)] = static_cast<float>(19 + s);
			}
		}
		mapped_mtl_count = mats.size();
	}

	void SyncTextures() {
		const uint64_t tv = scene.TextureVersion();
		if (tv == last_tex_ver) return;
		last_tex_ver = tv;

		const char* lnames[3] = { "pod_livery_side_pos", "pod_livery_side_neg", "pod_livery_roof" };
		bool livery_changed = false;
		for (int i = 0; i < 3; ++i) {
			const dg4::Vec3i info = scene.FindTexture(lnames[i]);
			const uint32_t h = ConvertTextureRgba8(scene, info, kLiverySize, kLiverySize, livery_rgba[i]);
			if (h != livery_hash[i]) { livery_hash[i] = h; livery_changed = true; }
		}
		if (livery_changed) ++livery_ver;

		for (int s = 0; s < kMaxTerrainSlots; ++s) {
			char name[32];
			std::snprintf(name, sizeof(name), "far_landscape_tex_%02d", s);
			const dg4::Vec3i info = scene.FindTexture(name);
			const uint32_t h = ConvertTextureRgba8(scene, info, kTerrainW, kTerrainH, slot_rgba[s]);
			if (h != slot_hash[s]) { slot_hash[s] = h; ++slot_ver[s]; }
		}
	}

	void PackFrameState() {
		RebuildMaterialMap();
		const auto& cam = camera.State();
		const auto& sky = scene.Sky();
		const auto& pod = world.PlayerPod();
		const auto& rb = pod.Body();
		float* f = frame_state.data();
		std::fill(frame_state.begin(), frame_state.end(), 0.0f);
		f[0] = static_cast<float>(cam.position.x);  f[1] = static_cast<float>(cam.position.y);  f[2] = static_cast<float>(cam.position.z);
		f[3] = static_cast<float>(cam.direction.x); f[4] = static_cast<float>(cam.direction.y); f[5] = static_cast<float>(cam.direction.z);
		f[6] = static_cast<float>(cam.up.x);        f[7] = static_cast<float>(cam.up.y);        f[8] = static_cast<float>(cam.up.z);
		f[9] = static_cast<float>(cam.fov);
		const auto& ls = scene.Lights();
		const size_t lc = std::min<size_t>(8, ls.size());
		f[10] = static_cast<float>(lc);
		f[11] = sky.enabled ? 1.0f : 0.0f;
		for (size_t i = 0; i < lc; ++i) {
			const size_t o = 12 + i * 4;
			f[o] = static_cast<float>(ls[i].position.x);
			f[o + 1] = static_cast<float>(ls[i].position.y);
			f[o + 2] = static_cast<float>(ls[i].position.z);
			f[o + 3] = static_cast<float>(ls[i].power);
		}
		f[44] = static_cast<float>(world.TimeOfDay());
		f[45] = sky.sun_dir.x;     f[46] = sky.sun_dir.y;     f[47] = sky.sun_dir.z;
		f[48] = sky.sun_color.x;   f[49] = sky.sun_color.y;   f[50] = sky.sun_color.z;
		f[51] = sky.sun_tint.x;    f[52] = sky.sun_tint.y;    f[53] = sky.sun_tint.z;
		f[54] = sky.moon_dir.x;    f[55] = sky.moon_dir.y;    f[56] = sky.moon_dir.z;
		f[57] = sky.moon_color.x;  f[58] = sky.moon_color.y;  f[59] = sky.moon_color.z;
		f[60] = sky.ambient.x;     f[61] = sky.ambient.y;     f[62] = sky.ambient.z;
		f[63] = sky.zenith.x;      f[64] = sky.zenith.y;      f[65] = sky.zenith.z;
		f[66] = sky.horizon.x;     f[67] = sky.horizon.y;     f[68] = sky.horizon.z;
		f[69] = sky.cloud_color.x; f[70] = sky.cloud_color.y; f[71] = sky.cloud_color.z;
		f[72] = sky.night;
		f[73] = sky.cloud_time;
		f[74] = sky.seed;
		f[75] = sky.surface_y;
		f[76] = sky.slab_back_z;
		f[77] = sky.ground_far_z;
		f[78] = sky.sun_sphere.x;  f[79] = sky.sun_sphere.y;  f[80] = sky.sun_sphere.z;  f[81] = sky.sun_sphere.w;
		f[82] = sky.sun_pose.x;    f[83] = sky.sun_pose.y;    f[84] = sky.sun_pose.z;    f[85] = sky.sun_pose.w;
		f[86] = sky.sun_eyes.x;    f[87] = sky.sun_eyes.y;    f[88] = sky.sun_eyes.z;    f[89] = sky.sun_eyes.w;
		f[90] = sky.sun_face.x;    f[91] = sky.sun_face.y;    f[92] = sky.sun_face.z;    f[93] = sky.sun_face.w;
		f[94] = sky.sky_event_a.x; f[95] = sky.sky_event_a.y; f[96] = sky.sky_event_a.z; f[97] = sky.sky_event_a.w;
		f[98] = sky.sky_event_b.x; f[99] = sky.sky_event_b.y; f[100] = sky.sky_event_b.z; f[101] = sky.sky_event_b.w;
		f[102] = static_cast<float>(rb.position.x); f[103] = static_cast<float>(rb.position.y); f[104] = static_cast<float>(rb.position.z);
		f[105] = static_cast<float>(rb.velocity.x); f[106] = static_cast<float>(rb.velocity.y); f[107] = static_cast<float>(rb.velocity.z);
		f[108] = static_cast<float>(rb.theta);
		f[109] = static_cast<float>(static_cast<int>(pod.Livery()));
		f[110] = world.IsDayCyclePaused() ? 1.0f : 0.0f;
		f[111] = static_cast<float>(geom.size());
		f[112] = static_cast<float>(bvh.Nodes2().size());
		f[113] = static_cast<float>(bvh.Nodes4().size());
		f[114] = static_cast<float>(mtls.size());
		f[115] = static_cast<float>(livery_ver);
		f[116] = pod.IsDigging() ? 1.0f : 0.0f;
		f[117] = pod.IsOnGround() ? 1.0f : 0.0f;
	}
};

std::unique_ptr<EngineState> g_engine;

} // namespace

extern "C" {

__attribute__((export_name("dg4_alloc")))
void* dg4_alloc(uint32_t size) { return std::malloc(size == 0 ? 1u : size); }

__attribute__((export_name("dg4_free")))
void dg4_free(void* ptr) { std::free(ptr); }

__attribute__((export_name("dg4_init")))
int32_t dg4_init(uint32_t seed_lo, uint32_t seed_hi) {
	const uint64_t seed = (static_cast<uint64_t>(seed_hi) << 32) | static_cast<uint64_t>(seed_lo);
	g_engine = std::make_unique<EngineState>(seed);
	g_engine->world.ExtractRenderScene(g_engine->scene, g_engine->camera.State(), 960, 540);
	g_engine->PackFrameState();
	return 1;
}

__attribute__((export_name("dg4_reset")))
void dg4_reset(uint32_t seed_lo, uint32_t seed_hi) {
	if (!g_engine) return;
	const uint64_t seed = (static_cast<uint64_t>(seed_hi) << 32) | static_cast<uint64_t>(seed_lo);
	g_engine->Reset(seed);
}

__attribute__((export_name("dg4_set_world_seed")))
void dg4_set_world_seed(uint32_t seed_lo, uint32_t seed_hi) {
	if (!g_engine) return;
	const uint64_t seed = (static_cast<uint64_t>(seed_hi) << 32) | static_cast<uint64_t>(seed_lo);
	g_engine->seed = seed;
	g_engine->probe_gen = dg4::DiggingGame2WorldGenerator(seed);
	g_engine->world.SetWorldSeed(seed);
}

__attribute__((export_name("dg4_load_station_obj")))
int32_t dg4_load_station_obj(int32_t idx, const char* obj, uint32_t obj_len, const char* mtl, uint32_t mtl_len) {
	if (!g_engine || !obj || obj_len == 0) return 0;
	const bool ok = g_engine->world.LoadStationFromMemory(
		idx, std::string_view(obj, obj_len), std::string_view(mtl ? mtl : "", mtl ? mtl_len : 0u), g_engine->scene);
	if (ok) g_engine->RebuildMaterialMap();
	return ok ? 1 : 0;
}

__attribute__((export_name("dg4_set_time_of_day")))
void dg4_set_time_of_day(double hours) { if (g_engine) g_engine->world.SetTimeOfDay(hours); }

__attribute__((export_name("dg4_set_day_paused")))
void dg4_set_day_paused(int32_t paused) { if (g_engine) g_engine->world.SetDayCyclePaused(paused != 0); }

__attribute__((export_name("dg4_set_livery")))
void dg4_set_livery(int32_t idx) {
	if (!g_engine) return;
	const int wrapped = ((idx % 3) + 3) % 3;
	g_engine->world.PlayerPod().SetLivery(g_engine->scene, static_cast<dg4::PodLivery>(wrapped));
	g_engine->SyncTextures();
}

__attribute__((export_name("dg4_apply_camera_input")))
void dg4_apply_camera_input(uint32_t mask, double dt) {
	if (!g_engine) return;
	auto& in = g_engine->cam_input;
	in.BeginFrame();
	in.SetKey(dg4::Key::T, (mask & 1u) != 0);
	in.SetKey(dg4::Key::G, (mask & 2u) != 0);
	in.SetKey(dg4::Key::F, (mask & 4u) != 0);
	in.SetKey(dg4::Key::H, (mask & 8u) != 0);
	in.SetKey(dg4::Key::R, (mask & 16u) != 0);
	in.SetKey(dg4::Key::Y, (mask & 32u) != 0);
	in.SetKey(dg4::Key::Z, (mask & 64u) != 0);
	in.SetKey(dg4::Key::X, (mask & 128u) != 0);
	in.SetKey(dg4::Key::F1, (mask & 256u) != 0);
	g_engine->camera.ApplyManualInput(in, dt);
}

__attribute__((export_name("dg4_reset_camera")))
void dg4_reset_camera() {
	if (!g_engine) return;
	g_engine->cam_input.BeginFrame();
	g_engine->cam_input.SetKey(dg4::Key::F1, true);
	g_engine->camera.ApplyManualInput(g_engine->cam_input, 0.016);
	g_engine->cam_input.SetKey(dg4::Key::F1, false);
}

__attribute__((export_name("dg4_set_camera_pos")))
void dg4_set_camera_pos(double x, double y, double z) {
	if (g_engine) g_engine->camera.State().position = dg4::Vec3d(x, y, z);
}

__attribute__((export_name("dg4_trigger_sky_event")))
void dg4_trigger_sky_event(int32_t kind, float anchor_x) {
	if (!g_engine) return;
	uint32_t rng = 0x2468ACE1u;
	const float surface_y = static_cast<float>(-4.0 * dg4::constants::kBlockHeight);
	const auto sun = dg4::sky::ComputeSunPositionD(surface_y, static_cast<float>(g_engine->world.TimeOfDay()));
	dg4::sky::TriggerSkyEvent(g_engine->world.SkyEvent(), static_cast<dg4::SkyEventKind>(kind),
		surface_y, static_cast<float>(sun.x), rng, anchor_x);
}

__attribute__((export_name("dg4_advance")))
void dg4_advance(double dt, uint32_t input_mask) {
	if (!g_engine) return;
	dg4::PodControlInput input;
	input.thrust = (input_mask & 1u) != 0;
	input.brake  = (input_mask & 2u) != 0;
	input.left   = (input_mask & 4u) != 0;
	input.right  = (input_mask & 8u) != 0;
	const dg4::XYBounds cull = dg4::WorldGrid::ComputeVisibleXYBounds(
		g_engine->camera.State(), g_engine->last_w, g_engine->last_h);
	g_engine->world.Advance(dt, input, cull);
	g_engine->camera.UpdateFollow(
		g_engine->world.PlayerPod().Body().position,
		g_engine->world.PlayerPod().Body().velocity, dt);
}

__attribute__((export_name("dg4_build_frame")))
void dg4_build_frame(int32_t viewport_w, int32_t viewport_h, int32_t for_webgpu) {
	if (!g_engine) return;
	g_engine->last_w = viewport_w > 0 ? viewport_w : 960;
	g_engine->last_h = viewport_h > 0 ? viewport_h : 540;
	g_engine->world.ExtractRenderScene(g_engine->scene, g_engine->camera.State(), g_engine->last_w, g_engine->last_h);
	g_engine->bvh.Build(g_engine->scene.Triangles());
	g_engine->scene.PackGpuBuffers(g_engine->geom, g_engine->attr, g_engine->mtls, g_engine->lights);
	g_engine->RebuildMaterialMap();
	g_engine->SyncTextures();

	const size_t mc = g_engine->mtls.size();
	g_engine->mtl_flat.resize(mc * 12u);
	for (size_t i = 0; i < mc; ++i) {
		const auto& m = g_engine->mtls[i];
		float* o = &g_engine->mtl_flat[i * 12u];
		const bool is_wall = (i < g_engine->mtl_is_soil_wall.size() && g_engine->mtl_is_soil_wall[i] != 0u);
		const float tex_id = (i < g_engine->mtl_tex_ids.size()) ? g_engine->mtl_tex_ids[i] : -1.0f;
		if (tex_id >= 0.0f) {
			// Native shaders ignore Material::diffuse (default green) when textured; emit neutral white
			// (or 0.52x for darkened cave soil_back_wall) since WebGL2/WebGPU multiply tex * m1.xyz.
			const float tint = is_wall ? 0.52f : 1.0f;
			o[0] = tint * 0.5f; o[1] = tint * 0.5f; o[2] = tint * 0.5f; o[3] = m.alpha;
			o[4] = tint;        o[5] = tint;        o[6] = tint;        o[7] = tex_id;
		} else {
			o[0] = m.ambient.x; o[1] = m.ambient.y; o[2] = m.ambient.z; o[3] = m.alpha;
			o[4] = m.diffuse.x; o[5] = m.diffuse.y; o[6] = m.diffuse.z; o[7] = -1.0f;
		}
		o[8] = m.specular.x; o[9] = m.specular.y; o[10] = m.specular.z; o[11] = m.specular_exp;
	}

	if (for_webgpu == 0) {
		const auto& n2 = g_engine->bvh.Nodes2();
		g_engine->bvh2_f32.resize(n2.size() * 8u);
		for (size_t i = 0; i < n2.size(); ++i) {
			float* o = &g_engine->bvh2_f32[i * 8u];
			o[0] = n2[i].mn.x; o[1] = n2[i].mn.y; o[2] = n2[i].mn.z; o[3] = static_cast<float>(n2[i].left_first);
			o[4] = n2[i].mx.x; o[5] = n2[i].mx.y; o[6] = n2[i].mx.z; o[7] = static_cast<float>(n2[i].count);
		}
		const size_t tc = g_engine->geom.size();
		g_engine->geom_f32.resize(tc * 12u);
		g_engine->attr_f32.resize(tc * 20u);
		for (size_t i = 0; i < tc; ++i) {
			const auto& g = g_engine->geom[i];
			float* go = &g_engine->geom_f32[i * 12u];
			go[0] = g.v0.x; go[1] = g.v0.y; go[2] = g.v0.z; go[3] = 0.0f;
			go[4] = g.e1.x; go[5] = g.e1.y; go[6] = g.e1.z; go[7] = 0.0f;
			go[8] = g.e2.x; go[9] = g.e2.y; go[10] = g.e2.z; go[11] = 0.0f;
			const auto& a = g_engine->attr[i];
			float* ao = &g_engine->attr_f32[i * 20u];
			ao[0] = a.uv0.x; ao[1] = a.uv0.y; ao[2] = a.uv1.x; ao[3] = a.uv1.y;
			ao[4] = a.uv2.x; ao[5] = a.uv2.y; ao[6] = static_cast<float>(a.material_id); ao[7] = a.alpha_scale;
			ao[8] = a.n0.x;  ao[9] = a.n0.y;  ao[10] = a.n0.z;  ao[11] = a.n0.w;
			ao[12] = a.n1.x; ao[13] = a.n1.y; ao[14] = a.n1.z; ao[15] = a.n1.w;
			ao[16] = a.n2.x; ao[17] = a.n2.y; ao[18] = a.n2.z; ao[19] = a.n2.w;
		}
	}
	g_engine->PackFrameState();
}

__attribute__((export_name("dg4_get_frame_state_ptr")))
const float* dg4_get_frame_state_ptr() { return g_engine ? g_engine->frame_state.data() : nullptr; }

__attribute__((export_name("dg4_get_bvh4_ptr")))
const void* dg4_get_bvh4_ptr() { return g_engine ? g_engine->bvh.Nodes4().data() : nullptr; }

__attribute__((export_name("dg4_get_geom36_ptr")))
const void* dg4_get_geom36_ptr() { return g_engine ? g_engine->geom.data() : nullptr; }

__attribute__((export_name("dg4_get_attr80_ptr")))
const void* dg4_get_attr80_ptr() { return g_engine ? g_engine->attr.data() : nullptr; }

__attribute__((export_name("dg4_get_bvh2_f32_ptr")))
const float* dg4_get_bvh2_f32_ptr() { return g_engine ? g_engine->bvh2_f32.data() : nullptr; }

__attribute__((export_name("dg4_get_geom_f32_ptr")))
const float* dg4_get_geom_f32_ptr() { return g_engine ? g_engine->geom_f32.data() : nullptr; }

__attribute__((export_name("dg4_get_attr_f32_ptr")))
const float* dg4_get_attr_f32_ptr() { return g_engine ? g_engine->attr_f32.data() : nullptr; }

__attribute__((export_name("dg4_get_mtl_f32_ptr")))
const float* dg4_get_mtl_f32_ptr() { return g_engine ? g_engine->mtl_flat.data() : nullptr; }

__attribute__((export_name("dg4_get_pod_livery_ptr")))
const uint8_t* dg4_get_pod_livery_ptr(int32_t which) {
	if (!g_engine || which < 0 || which >= 3) return nullptr;
	return g_engine->livery_rgba[static_cast<size_t>(which)].data();
}

__attribute__((export_name("dg4_get_terrain_slot_ptr")))
const uint8_t* dg4_get_terrain_slot_ptr(int32_t slot) {
	if (!g_engine || slot < 0 || slot >= kMaxTerrainSlots) return nullptr;
	return g_engine->slot_rgba[static_cast<size_t>(slot)].data();
}

__attribute__((export_name("dg4_get_terrain_slot_version")))
int32_t dg4_get_terrain_slot_version(int32_t slot) {
	if (!g_engine || slot < 0 || slot >= kMaxTerrainSlots) return 0;
	return g_engine->slot_ver[static_cast<size_t>(slot)];
}

__attribute__((export_name("dg4_eval_terrain_height")))
double dg4_eval_terrain_height(double x, double z) {
	dg4::SkyState s;
	s.surface_y = static_cast<float>(-4.0 * dg4::constants::kBlockHeight);
	s.ground_far_z = -36.0f;
	s.terrain_seed = g_engine ? g_engine->seed : dg4::sky::kDefaultTerrainSeed;
	return dg4::sky::TerrainHeight(s, x, z);
}

__attribute__((export_name("dg4_sample_world_gen")))
uint32_t dg4_sample_world_gen(int32_t gx, int32_t gy) {
	return g_engine ? static_cast<uint32_t>(g_engine->probe_gen.Sample(gx, gy)) : 0u;
}

} // extern "C"
