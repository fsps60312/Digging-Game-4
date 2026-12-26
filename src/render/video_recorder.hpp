#pragma once

#include "render/hud_overlay.hpp"

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace dg4 {

struct VideoRecorderOptions {
	std::string output_path;        // Target .mp4 path (ignored when frames_dir is non-empty)
	std::string frames_dir;         // Optional PNG sequence directory (frame_000001.png, ...; zero external tools)
	int width = 640;
	int height = 360;
	int fps = 24;
	int crf = 20;
	std::string preset = "medium";
};

// Zero-C++-library-dependency MP4 encoder (streams raw RGBA8 over pipe to system ffmpeg/libx264)
// with a built-in lossless PNG-sequence mode for unit tests or systems without ffmpeg.
class VideoRecorder {
public:
	VideoRecorder() = default;
	~VideoRecorder();

	VideoRecorder(const VideoRecorder&) = delete;
	VideoRecorder& operator=(const VideoRecorder&) = delete;

	bool Open(const VideoRecorderOptions& opts, std::string* out_error = nullptr);
	bool WriteFrame(const std::vector<uint8_t>& rgba, std::string* out_error = nullptr);
	bool Close(std::string* out_error = nullptr);

	bool IsOpen() const { return open_; }
	int Width() const { return opts_.width; }
	int Height() const { return opts_.height; }
	int Fps() const { return opts_.fps; }
	uint64_t FrameCount() const { return frame_count_; }
	double DurationSeconds() const {
		return opts_.fps > 0 ? static_cast<double>(frame_count_) / static_cast<double>(opts_.fps) : 0.0;
	}
	uint64_t OutputBytes() const { return output_bytes_; }
	const std::string& OutputPath() const { return active_target_; }

private:
	VideoRecorderOptions opts_;
	std::string active_target_;
	std::FILE* pipe_ = nullptr;
	bool open_ = false;
	bool use_frames_dir_ = false;
	uint64_t frame_count_ = 0;
	uint64_t output_bytes_ = 0;
};

// Alpha-blends a CPU-rasterized HudOverlay onto a tightly packed RGBA8 frame buffer with clipping.
void CompositeHudOverlay(
	std::vector<uint8_t>& frame_rgba,
	int frame_w,
	int frame_h,
	const HudOverlay& hud,
	int dst_x,
	int dst_y);

} // namespace dg4
