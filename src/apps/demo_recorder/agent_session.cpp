#include "apps/demo_recorder/agent_session.hpp"

#include "assets/png_encoder.hpp"
#include "core/constants.hpp"
#include "world/pod/pod_livery.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <map>
#include <sstream>
#include <variant>

namespace dg4 {
namespace {

// ---------------------------------------------------------------------------
// Minimal Zero-Dependency JSON Parser & Escaper
// ---------------------------------------------------------------------------
struct JsonVal {
	using Array = std::vector<JsonVal>;
	using Object = std::map<std::string, JsonVal>;
	std::variant<std::nullptr_t, bool, double, std::string, Array, Object> data = nullptr;

	bool IsObject() const { return std::holds_alternative<Object>(data); }
	bool IsArray() const { return std::holds_alternative<Array>(data); }
	bool IsString() const { return std::holds_alternative<std::string>(data); }
	bool IsNumber() const { return std::holds_alternative<double>(data); }
	bool IsBool() const { return std::holds_alternative<bool>(data); }

	const Object& AsObj() const { return std::get<Object>(data); }
	const Array& AsArr() const { return std::get<Array>(data); }

	const JsonVal* Find(const std::string& k) const {
		if (!IsObject()) return nullptr;
		const auto& o = AsObj();
		auto it = o.find(k);
		return it != o.end() ? &it->second : nullptr;
	}
	std::string Str(const std::string& k, const std::string& fb = "") const {
		const JsonVal* v = Find(k);
		return (v && v->IsString()) ? std::get<std::string>(v->data) : fb;
	}
	double Num(const std::string& k, double fb = 0.0) const {
		const JsonVal* v = Find(k);
		return (v && v->IsNumber()) ? std::get<double>(v->data) : fb;
	}
	int Int(const std::string& k, int fb = 0) const {
		const JsonVal* v = Find(k);
		return (v && v->IsNumber()) ? static_cast<int>(std::llround(std::get<double>(v->data))) : fb;
	}
	bool Bool(const std::string& k, bool fb = false) const {
		const JsonVal* v = Find(k);
		return (v && v->IsBool()) ? std::get<bool>(v->data) : fb;
	}
	Vec3d Vec3(const std::string& k, const Vec3d& fb) const {
		const JsonVal* v = Find(k);
		if (!v || !v->IsArray() || v->AsArr().size() < 3) return fb;
		const auto& a = v->AsArr();
		if (!a[0].IsNumber() || !a[1].IsNumber() || !a[2].IsNumber()) return fb;
		return Vec3d(std::get<double>(a[0].data), std::get<double>(a[1].data), std::get<double>(a[2].data));
	}
};

class JsonParser {
public:
	explicit JsonParser(const std::string& s) : s_(s) {}
	bool Parse(JsonVal& out, std::string& err) {
		SkipWs();
		if (!ParseValue(out, err)) return false;
		SkipWs();
		if (p_ != s_.size()) { err = "unexpected trailing characters"; return false; }
		return true;
	}
private:
	void SkipWs() { while (p_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[p_]))) ++p_; }
	bool ParseString(std::string& out, std::string& err) {
		if (p_ >= s_.size() || s_[p_] != '"') { err = "expected '\"'"; return false; }
		++p_;
		out.clear();
		while (p_ < s_.size()) {
			const char c = s_[p_++];
			if (c == '"') return true;
			if (c == '\\') {
				if (p_ >= s_.size()) { err = "unterminated escape"; return false; }
				const char e = s_[p_++];
				switch (e) {
				case '"': out.push_back('"'); break;
				case '\\': out.push_back('\\'); break;
				case '/': out.push_back('/'); break;
				case 'b': out.push_back('\b'); break;
				case 'f': out.push_back('\f'); break;
				case 'n': out.push_back('\n'); break;
				case 'r': out.push_back('\r'); break;
				case 't': out.push_back('\t'); break;
				default: out.push_back(e); break;
				}
			} else {
				out.push_back(c);
			}
		}
		err = "unterminated string";
		return false;
	}
	bool ParseNumber(double& out, std::string& err) {
		const char* start = s_.c_str() + p_;
		char* end = nullptr;
		out = std::strtod(start, &end);
		if (end == start) { err = "invalid number"; return false; }
		p_ = static_cast<size_t>(end - s_.c_str());
		return true;
	}
	bool ParseValue(JsonVal& out, std::string& err) {
		SkipWs();
		if (p_ >= s_.size()) { err = "unexpected end of input"; return false; }
		const char c = s_[p_];
		if (c == '"') {
			std::string str;
			if (!ParseString(str, err)) return false;
			out.data = std::move(str);
			return true;
		}
		if (c == '{') {
			++p_;
			JsonVal::Object obj;
			SkipWs();
			if (p_ < s_.size() && s_[p_] == '}') { ++p_; out.data = std::move(obj); return true; }
			while (p_ < s_.size()) {
				SkipWs();
				std::string key;
				if (!ParseString(key, err)) return false;
				SkipWs();
				if (p_ >= s_.size() || s_[p_] != ':') { err = "expected ':'"; return false; }
				++p_;
				JsonVal val;
				if (!ParseValue(val, err)) return false;
				obj[std::move(key)] = std::move(val);
				SkipWs();
				if (p_ < s_.size() && s_[p_] == ',') { ++p_; continue; }
				if (p_ < s_.size() && s_[p_] == '}') { ++p_; out.data = std::move(obj); return true; }
				err = "expected ',' or '}'";
				return false;
			}
			err = "unterminated object";
			return false;
		}
		if (c == '[') {
			++p_;
			JsonVal::Array arr;
			SkipWs();
			if (p_ < s_.size() && s_[p_] == ']') { ++p_; out.data = std::move(arr); return true; }
			while (p_ < s_.size()) {
				JsonVal val;
				if (!ParseValue(val, err)) return false;
				arr.push_back(std::move(val));
				SkipWs();
				if (p_ < s_.size() && s_[p_] == ',') { ++p_; continue; }
				if (p_ < s_.size() && s_[p_] == ']') { ++p_; out.data = std::move(arr); return true; }
				err = "expected ',' or ']'";
				return false;
			}
			err = "unterminated array";
			return false;
		}
		if (s_.compare(p_, 4, "true") == 0) { p_ += 4; out.data = true; return true; }
		if (s_.compare(p_, 5, "false") == 0) { p_ += 5; out.data = false; return true; }
		if (s_.compare(p_, 4, "null") == 0) { p_ += 4; out.data = nullptr; return true; }
		if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
			double num = 0.0;
			if (!ParseNumber(num, err)) return false;
			out.data = num;
			return true;
		}
		err = "unexpected character";
		return false;
	}
	const std::string& s_;
	size_t p_ = 0;
};

std::string JsonEsc(const std::string& s) {
	std::string out = "\"";
	for (char c : s) {
		switch (c) {
		case '"': out += "\\\""; break;
		case '\\': out += "\\\\"; break;
		case '\n': out += "\\n"; break;
		case '\r': out += "\\r"; break;
		case '\t': out += "\\t"; break;
		default:
			if (static_cast<unsigned char>(c) < 0x20) out += ' ';
			else out.push_back(c);
			break;
		}
	}
	out.push_back('"');
	return out;
}

double SmoothEase(double t) {
	const double c = Clamp(t, 0.0, 1.0);
	return c * c * (3.0 - 2.0 * c);
}

uint64_t ParseSeedVal(const JsonVal& v, uint64_t fb) {
	const JsonVal* sv = v.Find("seed");
	if (!sv) return fb;
	if (sv->IsString()) return static_cast<uint64_t>(std::strtoull(std::get<std::string>(sv->data).c_str(), nullptr, 0));
	if (sv->IsNumber()) return static_cast<uint64_t>(std::max(0.0, std::get<double>(sv->data)));
	return fb;
}

int ParseSkyEventKind(const std::string& s) {
	if (s == "rocket" || s == "1") return 1;
	if (s == "fireworks" || s == "2") return 2;
	if (s == "meteor" || s == "3") return 3;
	return 0;
}

std::string ErrorJson(const std::string& msg) {
	return std::string("{\"ok\":false,\"error\":") + JsonEsc(msg) + "}";
}

} // namespace

AgentSession::AgentSession(std::string default_assets_dir)
	: assets_dir_(std::move(default_assets_dir)) {}

void AgentSession::EnsureModeReady(Mode mode, const std::string& assets_dir) {
	if (!assets_dir.empty()) assets_dir_ = assets_dir;
	if (mode == Mode::Game || mode == Mode::Physics) {
		if (!world_initialized_ || loaded_world_assets_ != assets_dir_) {
			world_scene_ = std::make_unique<RenderScene>();
			world_ = std::make_unique<World>(seed_);
			world_->InitRenderResources(*world_scene_, assets_dir_);
			debug_overlay_.RegisterMaterials(*world_scene_);
			world_initialized_ = true;
			loaded_world_assets_ = assets_dir_;
			follow_cam_ = CameraController{};
		}
	} else {
		if (!assets_discovered_ || loaded_world_assets_ != assets_dir_) {
			asset_scene_ = std::make_unique<RenderScene>();
			studio_ = std::make_unique<viewer::StudioScene>();
			studio_->Init(*asset_scene_);
			world_scenario_session_ = std::make_unique<viewer::WorldScenarioSession>();
			asset_entries_ = viewer::DiscoverAssets(assets_dir_, {});
			assets_discovered_ = true;
			loaded_world_assets_ = assets_dir_;
			if (!asset_entries_.empty()) {
				active_asset_idx_ = 0;
				viewer::EnsureAssetLoaded(asset_entries_[0], *asset_scene_);
				asset_bounds_ = studio_->ComputeAssetBounds(asset_entries_[0], asset_entries_, *asset_scene_);
				asset_target_ = asset_bounds_.Center();
				asset_radius_ = std::max(2.0, Length(asset_bounds_.Extent()) * 0.5);
			}
		}
	}
}

void AgentSession::ApplyFixedCameraLerp() {
	if (cam_lerp_total_ <= 0) return;
	if (cam_lerp_frame_ < cam_lerp_total_) ++cam_lerp_frame_;
	const double t = SmoothEase(static_cast<double>(cam_lerp_frame_) / static_cast<double>(cam_lerp_total_));
	cam_pos_ = cam_lerp_start_pos_ + (cam_lerp_end_pos_ - cam_lerp_start_pos_) * t;
	cam_look_at_ = cam_lerp_start_look_ + (cam_lerp_end_look_ - cam_lerp_start_look_) * t;
	cam_fov_deg_ = cam_lerp_start_fov_ + (cam_lerp_end_fov_ - cam_lerp_start_fov_) * t;
}

void AgentSession::UpdateCameraForStep(double dt, double orbit_deg_per_sec) {
	if (cam_mode_ == CamMode::Fixed) {
		ApplyFixedCameraLerp();
	} else if (cam_mode_ == CamMode::Orbit) {
		orbit_yaw_deg_ += orbit_deg_per_sec * dt;
	} else if (mode_ == Mode::Game || mode_ == Mode::Physics) {
		follow_cam_.UpdateFollow(world_->PlayerPod().Body().position, world_->PlayerPod().Body().velocity, dt);
	}
}

void AgentSession::BuildAndRender(int w, int h, bool ssaa, std::vector<uint8_t>& out_rgba) {
	RenderScene* active_scene = nullptr;
	CameraState cam;
	if (mode_ == Mode::Asset) {
		active_scene = asset_scene_.get();
		if (active_asset_idx_ < asset_entries_.size() &&
		    asset_entries_[active_asset_idx_].kind == viewer::AssetKind::WorldScenario) {
			cam = scenario_cam_;
			if (cam_mode_ == CamMode::Fixed) {
				cam.position = cam_pos_;
				cam.direction = SafeNormalize(cam_look_at_ - cam_pos_, Vec3d(0.0, 0.0, -1.0));
				cam.up = Vec3d(0.0, 1.0, 0.0);
				cam.fov = Clamp(cam_fov_deg_, 20.0, 110.0) * constants::kDegToRad;
			}
			world_scenario_session_->ExtractFrame(*active_scene, cam, w, h);
		} else {
			active_scene->BeginFrame();
			const double pitch_rad = orbit_pitch_deg_ * constants::kDegToRad;
			const double yaw_rad = orbit_yaw_deg_ * constants::kDegToRad;
			const double dist = std::max(5.0, asset_radius_ * orbit_dist_scale_);
			if (cam_mode_ == CamMode::Fixed) {
				cam.position = cam_pos_;
				cam.direction = SafeNormalize(cam_look_at_ - cam_pos_, Vec3d(0.0, 0.0, -1.0));
				cam.fov = Clamp(cam_fov_deg_, 20.0, 110.0) * constants::kDegToRad;
			} else {
				const Vec3d off(
					dist * std::cos(pitch_rad) * std::sin(yaw_rad),
					dist * std::sin(pitch_rad),
					dist * std::cos(pitch_rad) * std::cos(yaw_rad));
				cam.position = asset_target_ + off;
				cam.direction = SafeNormalize(asset_target_ - cam.position, Vec3d(0.0, 0.0, -1.0));
				cam.fov = Clamp(cam_fov_deg_, 20.0, 110.0) * constants::kDegToRad;
			}
			cam.up = Vec3d(0.0, 1.0, 0.0);
			active_scene->Camera() = cam;
			if (active_asset_idx_ < asset_entries_.size()) {
				studio_->BuildFrame(*active_scene, asset_entries_[active_asset_idx_],
					asset_entries_, asset_bounds_, asset_radius_, asset_target_, studio_opts_);
			}
		}
	} else {
		active_scene = world_scene_.get();
		if (cam_mode_ == CamMode::Fixed) {
			cam.position = cam_pos_;
			cam.direction = SafeNormalize(cam_look_at_ - cam_pos_, Vec3d(0.0, 0.0, -1.0));
			cam.up = Vec3d(0.0, 1.0, 0.0);
			cam.fov = Clamp(cam_fov_deg_, 20.0, 110.0) * constants::kDegToRad;
		} else if (cam_mode_ == CamMode::Orbit) {
			const Vec3d target = world_->PlayerPod().Body().position;
			const double pitch_rad = orbit_pitch_deg_ * constants::kDegToRad;
			const double yaw_rad = orbit_yaw_deg_ * constants::kDegToRad;
			const double dist = std::max(8.0, 18.0 * orbit_dist_scale_);
			cam.position = target + Vec3d(
				dist * std::cos(pitch_rad) * std::sin(yaw_rad),
				dist * std::sin(pitch_rad),
				dist * std::cos(pitch_rad) * std::cos(yaw_rad));
			cam.direction = SafeNormalize(target - cam.position, Vec3d(0.0, 0.0, -1.0));
			cam.up = Vec3d(0.0, 1.0, 0.0);
			cam.fov = Clamp(cam_fov_deg_, 20.0, 110.0) * constants::kDegToRad;
		} else {
			cam = follow_cam_.State();
		}
		world_->ExtractRenderScene(*active_scene, cam, w, h);
		if (mode_ == Mode::Physics && show_debug_overlay_) {
			debug_overlay_.EmitTriangles(active_scene->Triangles(), *world_);
		}
	}

	CpuRenderOptions ropts;
	ropts.width = w;
	ropts.height = h;
	ropts.enable_sbvh = enable_sbvh_;
	ropts.ssaa_2x = ssaa;
	ropts.frame_seed = static_cast<uint32_t>(frame_index_ & 0xFFFFu);
	ropts.sky_gradient = (mode_ == Mode::Asset);
	raytracer_.Render(*active_scene, ropts, out_rgba);
	last_tris_ = static_cast<int>(active_scene->Triangles().size());
	last_bvh4_ = static_cast<int>(raytracer_.LastBvh().Nodes4().size());

	if (!caption_hud_.Empty()) {
		const int dy = (caption_pos_ == "bottom") ? std::max(8, h - caption_hud_.Height() - 12) : 12;
		CompositeHudOverlay(out_rgba, w, h, caption_hud_, 12, dy);
	}
}

std::string AgentSession::BuildTelemetryJson(bool ok, const std::string& error,
	int blocks_destroyed, int impacts) const {
	std::ostringstream oss;
	oss << std::fixed << std::setprecision(4);
	oss << "{\"ok\":" << (ok ? "true" : "false");
	if (!error.empty()) oss << ",\"error\":" << JsonEsc(error);
	const char* mstr = (mode_ == Mode::Physics) ? "physics" : ((mode_ == Mode::Asset) ? "asset" : "game");
	oss << ",\"mode\":" << JsonEsc(mstr)
	    << ",\"frame\":" << frame_index_
	    << ",\"recorded_frames\":" << recorder_.FrameCount()
	    << ",\"recording\":" << (recorder_.IsOpen() ? "true" : "false")
	    << ",\"sim_time\":" << sim_time_;

	if (mode_ != Mode::Asset && world_) {
		const auto& pod = world_->PlayerPod();
		const auto& rb = pod.Body();
		const auto& cam = (cam_mode_ == CamMode::Fixed) ? cam_pos_ : follow_cam_.State().position;
		const auto& sky = world_scene_->Sky();
		oss << ",\"pod\":{\"pos\":[" << rb.position.x << "," << rb.position.y << "," << rb.position.z << "]"
		    << ",\"vel\":[" << rb.velocity.x << "," << rb.velocity.y << "," << rb.velocity.z << "]"
		    << ",\"theta\":" << rb.theta
		    << ",\"on_ground\":" << (pod.IsOnGround() ? "true" : "false")
		    << ",\"stable\":" << (pod.IsStableOnGround() ? "true" : "false")
		    << ",\"digging\":" << (pod.IsDigging() ? "true" : "false")
		    << ",\"livery\":" << static_cast<int>(pod.Livery()) << "}"
		    << ",\"camera\":{\"pos\":[" << cam.x << "," << cam.y << "," << cam.z << "]}"
		    << ",\"sky\":{\"time\":" << world_->TimeOfDay()
		    << ",\"night\":" << sky.night
		    << ",\"event_kind\":" << world_->SkyEvent().kind << "}"
		    << ",\"events\":{\"blocks_destroyed\":" << blocks_destroyed
		    << ",\"impacts\":" << impacts << "}";
	} else {
		oss << ",\"camera\":{\"yaw_deg\":" << orbit_yaw_deg_ << ",\"pitch_deg\":" << orbit_pitch_deg_ << "}";
	}
	oss << ",\"scene\":{\"tris\":" << last_tris_ << ",\"bvh4\":" << last_bvh4_ << "}}";
	return oss.str();
}

std::string AgentSession::HandleCommand(const std::string& json_line, bool* out_quit) {
	if (out_quit) *out_quit = false;
	JsonVal root;
	std::string err;
	JsonParser parser(json_line);
	if (!parser.Parse(root, err) || !root.IsObject()) {
		return ErrorJson("invalid JSON: " + err);
	}
	const std::string cmd = root.Str("cmd");
	if (cmd.empty()) return ErrorJson("missing 'cmd' field");

	if (cmd == "quit") {
		if (recorder_.IsOpen()) recorder_.Close(nullptr);
		if (out_quit) *out_quit = true;
		return "{\"ok\":true,\"quit\":true}";
	}

	if (cmd == "init") {
		const std::string m = root.Str("mode", "game");
		mode_ = (m == "physics") ? Mode::Physics : ((m == "asset") ? Mode::Asset : Mode::Game);
		width_ = std::max(64, root.Int("width", 640));
		height_ = std::max(64, root.Int("height", 360));
		fps_ = std::max(1, root.Int("fps", 24));
		seed_ = ParseSeedVal(root, seed_);
		EnsureModeReady(mode_, root.Str("assets_dir", assets_dir_));
		frame_index_ = 0;
		sim_time_ = 0.0;
		if (mode_ != Mode::Asset) {
			world_->ResetSimulation(seed_);
			if (root.Find("time")) world_->SetTimeOfDay(root.Num("time", 15.0));
			if (root.Find("livery")) world_->PlayerPod().SetLivery(*world_scene_, static_cast<PodLivery>(((root.Int("livery", 0) % 3) + 3) % 3));
			follow_cam_ = CameraController{};
			cam_mode_ = CamMode::Follow;
			world_->ExtractRenderScene(*world_scene_, follow_cam_.State(), width_, height_);
		}
		return BuildTelemetryJson(true);
	}

	if (cmd == "record_start") {
		VideoRecorderOptions ro;
		ro.output_path = root.Str("output");
		ro.frames_dir = root.Str("frames_dir");
		ro.width = std::max(64, root.Int("width", width_));
		ro.height = std::max(64, root.Int("height", height_));
		ro.fps = std::max(1, root.Int("fps", fps_));
		ro.crf = root.Int("crf", 20);
		ro.preset = root.Str("preset", "medium");
		width_ = ro.width;
		height_ = ro.height;
		fps_ = ro.fps;
		ssaa_ = root.Bool("ssaa", false);
		if (!recorder_.Open(ro, &err)) return ErrorJson(err);
		std::ostringstream oss;
		oss << "{\"ok\":true,\"recording\":true,\"output\":" << JsonEsc(recorder_.OutputPath())
		    << ",\"width\":" << ro.width << ",\"height\":" << ro.height << ",\"fps\":" << ro.fps << "}";
		return oss.str();
	}

	if (cmd == "record_stop") {
		const std::string out_path = recorder_.OutputPath();
		const uint64_t frames = recorder_.FrameCount();
		const double dur = recorder_.DurationSeconds();
		if (!recorder_.Close(&err)) return ErrorJson(err);
		std::ostringstream oss;
		oss << std::fixed << std::setprecision(3)
		    << "{\"ok\":true,\"recording\":false,\"output\":" << JsonEsc(out_path)
		    << ",\"frames\":" << frames << ",\"duration_s\":" << dur
		    << ",\"bytes\":" << recorder_.OutputBytes() << "}";
		return oss.str();
	}

	if (cmd == "caption") {
		const std::string text = root.Str("text");
		caption_pos_ = root.Str("position", caption_pos_);
		if (text.empty()) caption_hud_.Clear();
		else caption_hud_.SetText(text);
		return "{\"ok\":true}";
	}

	if (cmd == "set_camera") {
		const std::string cm = root.Str("mode", "fixed");
		if (cm == "follow") {
			cam_mode_ = CamMode::Follow;
		} else if (cm == "orbit") {
			cam_mode_ = CamMode::Orbit;
			orbit_yaw_deg_ = root.Num("yaw_deg", orbit_yaw_deg_);
			orbit_pitch_deg_ = root.Num("pitch_deg", orbit_pitch_deg_);
			orbit_dist_scale_ = root.Num("dist_scale", orbit_dist_scale_);
			cam_fov_deg_ = root.Num("fov_deg", cam_fov_deg_);
		} else {
			const Vec3d new_pos = root.Vec3("pos", cam_pos_);
			const Vec3d new_look = root.Vec3("look_at", cam_look_at_);
			const double new_fov = root.Num("fov_deg", cam_fov_deg_);
			const int lerp_n = root.Int("lerp_frames", 0);
			if (lerp_n > 0) {
				cam_lerp_start_pos_ = cam_pos_;
				cam_lerp_start_look_ = cam_look_at_;
				cam_lerp_start_fov_ = cam_fov_deg_;
				cam_lerp_end_pos_ = new_pos;
				cam_lerp_end_look_ = new_look;
				cam_lerp_end_fov_ = new_fov;
				cam_lerp_frame_ = 0;
				cam_lerp_total_ = lerp_n;
			} else {
				cam_pos_ = new_pos;
				cam_look_at_ = new_look;
				cam_fov_deg_ = new_fov;
				cam_lerp_total_ = 0;
			}
			cam_mode_ = CamMode::Fixed;
		}
		return "{\"ok\":true}";
	}

	if (cmd == "load_scenario") {
		const std::string slug = root.Str("slug");
		const auto idx = FindScenarioIndex(slug);
		if (!idx.has_value()) return ErrorJson("unknown scenario: " + slug);
		mode_ = Mode::Physics;
		EnsureModeReady(Mode::Physics, assets_dir_);
		show_debug_overlay_ = root.Bool("debug_overlay", true);
		scenario_runner_.LoadScenario(*idx, *world_);
		follow_cam_ = CameraController{};
		follow_cam_.State().position = world_->PlayerPod().Body().position + Vec3d(0.0, 2.0, 34.0);
		cam_mode_ = CamMode::Follow;
		sim_time_ = 0.0;
		world_->ExtractRenderScene(*world_scene_, follow_cam_.State(), width_, height_);
		return BuildTelemetryJson(true);
	}

	if (cmd == "load_asset") {
		const std::string slug = root.Str("slug");
		mode_ = Mode::Asset;
		EnsureModeReady(Mode::Asset, assets_dir_);
		const size_t idx = viewer::FindAssetIndex(asset_entries_, slug);
		if (idx >= asset_entries_.size()) return ErrorJson("unknown asset: " + slug);
		active_asset_idx_ = idx;
		auto& entry = asset_entries_[idx];
		if (root.Find("livery")) {
			studio_->SetPodLivery(*asset_scene_, static_cast<PodLivery>(((root.Int("livery", 0) % 3) + 3) % 3));
		}
		if (root.Find("light")) studio_opts_.light_preset = std::clamp(root.Int("light", 0), 0, 2);
		if (root.Find("floor")) studio_opts_.show_floor = root.Bool("floor", true);
		if (root.Find("gizmo")) studio_opts_.show_gizmo = root.Bool("gizmo", false);
		if (entry.kind == viewer::AssetKind::WorldScenario) {
			const auto& scs = viewer::GetVerificationScenarios();
			world_scenario_session_->LoadPreset(scs[static_cast<size_t>(entry.scenario_index)], *asset_scene_, assets_dir_, scenario_cam_);
			world_scenario_session_->SetLivePlay(root.Bool("live_play", true));
			cam_mode_ = CamMode::Fixed;
			cam_pos_ = scenario_cam_.position;
			cam_look_at_ = scenario_cam_.position + scenario_cam_.direction * 40.0;
			cam_fov_deg_ = scenario_cam_.fov / constants::kDegToRad;
		} else {
			viewer::EnsureAssetLoaded(entry, *asset_scene_);
			asset_bounds_ = studio_->ComputeAssetBounds(entry, asset_entries_, *asset_scene_);
			asset_target_ = asset_bounds_.Center();
			asset_radius_ = std::max(2.0, Length(asset_bounds_.Extent()) * 0.5);
			orbit_yaw_deg_ = root.Num("yaw_deg", 31.5);
			orbit_pitch_deg_ = root.Num("pitch_deg", 17.2);
			orbit_dist_scale_ = root.Num("dist_scale", 2.55);
			cam_fov_deg_ = root.Num("fov_deg", 52.0);
			cam_mode_ = CamMode::Orbit;
		}
		return BuildTelemetryJson(true);
	}

	if (cmd == "set_time") {
		if (mode_ != Mode::Asset) {
			EnsureModeReady(mode_, assets_dir_);
			if (root.Find("hours")) world_->SetTimeOfDay(root.Num("hours", 15.0));
			if (root.Find("paused")) world_->SetDayCyclePaused(root.Bool("paused", false));
			if (root.Find("speed")) world_->SetDayCycleSpeed(root.Num("speed", 0.1));
		} else if (world_scenario_session_) {
			if (root.Find("hours")) world_scenario_session_->SetTimeOfDay(root.Num("hours", 15.0));
		}
		return "{\"ok\":true}";
	}

	if (cmd == "set_livery") {
		const PodLivery liv = static_cast<PodLivery>(((root.Int("index", 0) % 3) + 3) % 3);
		if (mode_ == Mode::Asset) {
			EnsureModeReady(Mode::Asset, assets_dir_);
			studio_->SetPodLivery(*asset_scene_, liv);
			if (world_scenario_session_) world_scenario_session_->SetPodLivery(*asset_scene_, liv);
		} else {
			EnsureModeReady(mode_, assets_dir_);
			world_->PlayerPod().SetLivery(*world_scene_, liv);
		}
		return "{\"ok\":true}";
	}

	if (cmd == "set_seed") {
		seed_ = ParseSeedVal(root, seed_);
		if (mode_ == Mode::Asset && world_scenario_session_) world_scenario_session_->SetWorldSeed(seed_);
		else { EnsureModeReady(mode_, assets_dir_); world_->SetWorldSeed(seed_); }
		return "{\"ok\":true}";
	}

	if (cmd == "set_pod_pose") {
		if (mode_ == Mode::Asset) return ErrorJson("set_pod_pose not supported in asset mode");
		EnsureModeReady(mode_, assets_dir_);
		auto& pod = world_->PlayerPod();
		const Vec3d p = root.Vec3("pos", pod.Body().position);
		const Vec3d v = root.Vec3("vel", Vec3d(0.0));
		const double th = root.Num("theta", 0.0);
		pod.ResetPose(p, v, th, 0.0, root.Bool("facing_left", false));
		if (root.Bool("snap_camera", true)) {
			follow_cam_.State().position = p + Vec3d(0.0, 2.0, 34.0);
			follow_cam_.State().direction = Vec3d(0.0, 0.0, -1.0);
		}
		return BuildTelemetryJson(true);
	}

	if (cmd == "trigger_sky_event") {
		EnsureModeReady(mode_, assets_dir_);
		const int kind = ParseSkyEventKind(root.Str("kind", "fireworks"));
		if (kind == 0) return ErrorJson("unknown sky event kind");
		if (mode_ == Mode::Asset && world_scenario_session_) {
			world_scenario_session_->CycleSkyEvent();
		} else {
			uint32_t rng = 0x2468ACE1u;
			const float sy = static_cast<float>(-4.0 * constants::kBlockHeight);
			const auto sun = sky::ComputeSunPositionD(sy, static_cast<float>(world_->TimeOfDay()));
			const float anchor = static_cast<float>(root.Num("anchor_x",
				cam_mode_ == CamMode::Fixed ? cam_pos_.x : follow_cam_.State().position.x));
			sky::TriggerSkyEvent(world_->SkyEvent(), static_cast<SkyEventKind>(kind), sy, static_cast<float>(sun.x), rng, anchor);
		}
		return "{\"ok\":true}";
	}

	if (cmd == "set_sun_preset") {
		EnsureModeReady(mode_, assets_dir_);
		if (mode_ == Mode::Asset && world_scenario_session_) {
			world_scenario_session_->SetSunExpression(std::clamp(root.Int("preset", -1), -1, 7));
		} else {
			world_->CuteSun().reacting_to_pod = root.Bool("react_to_pod", false);
			if (root.Bool("react_to_pod", false)) {
				world_->CuteSun().target_kind = 1;
				world_->CuteSun().mode = std::clamp(root.Int("preset", 1), 0, 7);
				world_->CuteSun().mode_timer = 10.0f;
			}
		}
		return "{\"ok\":true}";
	}

	if (cmd == "reset") {
		EnsureModeReady(mode_, assets_dir_);
		if (mode_ != Mode::Asset) {
			world_->ResetSimulation(seed_);
			follow_cam_ = CameraController{};
		}
		frame_index_ = 0;
		sim_time_ = 0.0;
		return BuildTelemetryJson(true);
	}

	if (cmd == "state") {
		EnsureModeReady(mode_, assets_dir_);
		return BuildTelemetryJson(true);
	}

	if (cmd == "snapshot") {
		EnsureModeReady(mode_, assets_dir_);
		const std::string path = root.Str("path");
		if (path.empty()) return ErrorJson("missing 'path' for snapshot");
		std::vector<uint8_t> rgba;
		BuildAndRender(width_, height_, root.Bool("ssaa", ssaa_), rgba);
		if (!WritePngFile(path, width_, height_, rgba, &err)) return ErrorJson(err);
		std::ostringstream oss;
		oss << "{\"ok\":true,\"path\":" << JsonEsc(path) << ",\"width\":" << width_
		    << ",\"height\":" << height_ << ",\"tris\":" << last_tris_ << "}";
		return oss.str();
	}

	if (cmd == "step") {
		EnsureModeReady(mode_, assets_dir_);
		const int frames = std::max(1, root.Int("frames", 1));
		const double dt = root.Num("dt", 1.0 / static_cast<double>(std::max(1, fps_)));
		const bool do_record = root.Bool("record", recorder_.IsOpen());
		const bool use_scripted = root.Bool("scripted", mode_ == Mode::Physics);
		const double orbit_dps = root.Num("orbit_deg_per_sec", 0.0);

		PodControlInput inp;
		inp.thrust = root.Bool("thrust", false);
		inp.brake = root.Bool("brake", false);
		inp.left = root.Bool("left", false);
		inp.right = root.Bool("right", false);

		int blocks_total = 0;
		int impacts_total = 0;
		std::vector<uint8_t> rgba;

		for (int f = 0; f < frames; ++f) {
			if (mode_ == Mode::Asset) {
				if (active_asset_idx_ < asset_entries_.size() &&
				    asset_entries_[active_asset_idx_].kind == viewer::AssetKind::WorldScenario) {
					world_scenario_session_->Update(dt, scenario_cam_);
				} else if (active_asset_idx_ < asset_entries_.size()) {
					studio_->UpdateAnimations(dt, asset_entries_[active_asset_idx_].kind, studio_opts_);
				}
			} else if (mode_ == Mode::Physics) {
				const XYBounds cull = WorldGrid::ComputeVisibleXYBounds(follow_cam_.State(), width_, height_);
				const auto st = scenario_runner_.Step(dt, *world_, cull, !use_scripted, inp);
				blocks_total += static_cast<int>(world_->LastFrameEvents().blocks_destroyed.size());
				impacts_total += static_cast<int>(world_->LastFrameEvents().pod_impacts.size());
				(void)st;
			} else {
				const XYBounds cull = WorldGrid::ComputeVisibleXYBounds(
					cam_mode_ == CamMode::Fixed ? CameraState{ cam_pos_, SafeNormalize(cam_look_at_ - cam_pos_, Vec3d(0, 0, -1)), Vec3d(0, 1, 0), cam_fov_deg_ * constants::kDegToRad } : follow_cam_.State(),
					width_, height_);
				world_->Advance(dt, inp, cull);
				blocks_total += static_cast<int>(world_->LastFrameEvents().blocks_destroyed.size());
				impacts_total += static_cast<int>(world_->LastFrameEvents().pod_impacts.size());
			}
			UpdateCameraForStep(dt, orbit_dps);
			sim_time_ += dt;
			++frame_index_;

			if (do_record && recorder_.IsOpen()) {
				BuildAndRender(width_, height_, ssaa_, rgba);
				if (!recorder_.WriteFrame(rgba, &err)) return ErrorJson(err);
			}
		}
		return BuildTelemetryJson(true, "", blocks_total, impacts_total);
	}

	return ErrorJson("unknown command: " + cmd);
}

} // namespace dg4
