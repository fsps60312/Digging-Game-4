#include "render/video_recorder.hpp"

#include "assets/png_encoder.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <sstream>

namespace dg4 {
namespace {

std::string QuoteShellArg(const std::string& s) {
#if defined(_WIN32)
	std::string out = "\"";
	for (char c : s) {
		if (c == '"') out += "\\\"";
		else out += c;
	}
	out += '"';
	return out;
#else
	std::string out = "'";
	for (char c : s) {
		if (c == '\'') out += "'\\''";
		else out += c;
	}
	out += '\'';
	return out;
#endif
}

std::FILE* OpenPipeWrite(const std::string& cmd) {
#if defined(_WIN32)
	return _popen(cmd.c_str(), "wb");
#else
	return popen(cmd.c_str(), "w");
#endif
}

int ClosePipe(std::FILE* p) {
#if defined(_WIN32)
	return _pclose(p);
#else
	return pclose(p);
#endif
}

} // namespace

VideoRecorder::~VideoRecorder() {
	if (open_) {
		Close(nullptr);
	}
}

bool VideoRecorder::Open(const VideoRecorderOptions& opts, std::string* out_error) {
	if (open_) Close(nullptr);
	if (opts.width <= 0 || opts.height <= 0 || opts.fps <= 0) {
		if (out_error) *out_error = "invalid video dimensions or fps";
		return false;
	}
	if (opts.frames_dir.empty() && opts.output_path.empty()) {
		if (out_error) *out_error = "missing output_path and frames_dir";
		return false;
	}

	opts_ = opts;
	frame_count_ = 0;
	output_bytes_ = 0;
	use_frames_dir_ = !opts_.frames_dir.empty();

	namespace fs = std::filesystem;
	std::error_code ec;
	if (use_frames_dir_) {
		fs::create_directories(opts_.frames_dir, ec);
		if (ec) {
			if (out_error) *out_error = "failed to create frames_dir: " + opts_.frames_dir;
			return false;
		}
		active_target_ = opts_.frames_dir;
		open_ = true;
		return true;
	}

	// Ensure H.264 yuv420p even dimensions
	if ((opts_.width & 1) != 0 || (opts_.height & 1) != 0) {
		if (out_error) *out_error = "MP4 libx264 yuv420p requires even width and height";
		return false;
	}

	const fs::path out_p(opts_.output_path);
	if (out_p.has_parent_path()) {
		fs::create_directories(out_p.parent_path(), ec);
		if (ec) {
			if (out_error) *out_error = "failed to create output directory for: " + opts_.output_path;
			return false;
		}
	}

	const int crf = std::clamp(opts_.crf, 0, 51);
	const std::string preset = opts_.preset.empty() ? "medium" : opts_.preset;
	std::ostringstream cmd;
	cmd << "ffmpeg -y -loglevel error -f rawvideo -pix_fmt rgba"
	    << " -s " << opts_.width << "x" << opts_.height
	    << " -r " << opts_.fps
	    << " -i - -c:v libx264 -pix_fmt yuv420p"
	    << " -crf " << crf
	    << " -preset " << QuoteShellArg(preset)
	    << " -movflags +faststart "
	    << QuoteShellArg(opts_.output_path);

	pipe_ = OpenPipeWrite(cmd.str());
	if (!pipe_) {
		if (out_error) *out_error = "failed to launch ffmpeg pipe";
		return false;
	}
	active_target_ = opts_.output_path;
	open_ = true;
	return true;
}

bool VideoRecorder::WriteFrame(const std::vector<uint8_t>& rgba, std::string* out_error) {
	if (!open_) {
		if (out_error) *out_error = "VideoRecorder is not open";
		return false;
	}
	const size_t expected = static_cast<size_t>(opts_.width) * static_cast<size_t>(opts_.height) * 4u;
	if (rgba.size() != expected) {
		if (out_error) *out_error = "frame RGBA buffer size mismatch";
		return false;
	}

	if (use_frames_dir_) {
		char name[64];
		std::snprintf(name, sizeof(name), "frame_%06llu.png",
			static_cast<unsigned long long>(frame_count_ + 1));
		const std::string p = (std::filesystem::path(opts_.frames_dir) / name).string();
		if (!WritePngFile(p, opts_.width, opts_.height, rgba, out_error)) return false;
		++frame_count_;
		std::error_code ec;
		const auto sz = std::filesystem::file_size(p, ec);
		if (!ec) output_bytes_ += static_cast<uint64_t>(sz);
		return true;
	}

	const size_t written = std::fwrite(rgba.data(), 1, rgba.size(), pipe_);
	if (written != rgba.size()) {
		if (out_error) *out_error = "short write to ffmpeg pipe (is ffmpeg installed?)";
		return false;
	}
	++frame_count_;
	return true;
}

bool VideoRecorder::Close(std::string* out_error) {
	if (!open_) return true;
	open_ = false;
	if (use_frames_dir_) {
		return true;
	}
	bool ok = true;
	if (pipe_) {
		std::fflush(pipe_);
		const int status = ClosePipe(pipe_);
		pipe_ = nullptr;
		if (status != 0) {
			ok = false;
			if (out_error) *out_error = "ffmpeg exited with non-zero status " + std::to_string(status);
		}
	}
	std::error_code ec;
	const auto sz = std::filesystem::file_size(active_target_, ec);
	if (!ec) output_bytes_ = static_cast<uint64_t>(sz);
	return ok;
}

void CompositeHudOverlay(
	std::vector<uint8_t>& frame_rgba,
	int frame_w,
	int frame_h,
	const HudOverlay& hud,
	int dst_x,
	int dst_y) {
	if (hud.Empty() || frame_w <= 0 || frame_h <= 0) return;
	if (frame_rgba.size() != static_cast<size_t>(frame_w) * static_cast<size_t>(frame_h) * 4u) return;

	const auto& src = hud.Pixels();
	const int hw = hud.Width();
	const int hh = hud.Height();
	for (int sy = 0; sy < hh; ++sy) {
		const int dy = dst_y + sy;
		if (dy < 0 || dy >= frame_h) continue;
		for (int sx = 0; sx < hw; ++sx) {
			const int dx = dst_x + sx;
			if (dx < 0 || dx >= frame_w) continue;
			const size_t si = (static_cast<size_t>(sy) * static_cast<size_t>(hw) + static_cast<size_t>(sx)) * 4u;
			const float a = static_cast<float>(src[si + 3u]) / 255.0f;
			if (a <= 0.001f) continue;
			const float inv_a = 1.0f - a;
			const size_t di = (static_cast<size_t>(dy) * static_cast<size_t>(frame_w) + static_cast<size_t>(dx)) * 4u;
			frame_rgba[di + 0u] = static_cast<uint8_t>(std::clamp(static_cast<float>(src[si + 0u]) * a + static_cast<float>(frame_rgba[di + 0u]) * inv_a, 0.0f, 255.0f));
			frame_rgba[di + 1u] = static_cast<uint8_t>(std::clamp(static_cast<float>(src[si + 1u]) * a + static_cast<float>(frame_rgba[di + 1u]) * inv_a, 0.0f, 255.0f));
			frame_rgba[di + 2u] = static_cast<uint8_t>(std::clamp(static_cast<float>(src[si + 2u]) * a + static_cast<float>(frame_rgba[di + 2u]) * inv_a, 0.0f, 255.0f));
			frame_rgba[di + 3u] = 255u;
		}
	}
}

} // namespace dg4
