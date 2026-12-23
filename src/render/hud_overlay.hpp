#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace dg4 {

// Zero-dependency CPU RGBA8 panel + 5x7 ASCII bitmap text rasterizer for on-screen HUD overlays
// (e.g. '?' help card). Lives in dg4_render_cpu with zero OpenGL/OS dependencies so it is
// reusable across the game, visualizers, asset viewers, and headless unit tests.
//
// Lightweight line styling conventions:
//   "# Title"            -> gold header text + thin divider line below
//   "---"                -> horizontal separator line
//   "KEY  Description"   -> left segment (before two spaces) in cyan, right segment in white
//   "* Footer note"      -> muted silver-blue footer text
//   plain line           -> crisp off-white text
class HudOverlay {
public:
	void Clear();
	void SetText(const std::string& text);

	bool Empty() const { return pixels_.empty() || width_ <= 0 || height_ <= 0; }
	int Width() const { return width_; }
	int Height() const { return height_; }
	const std::string& Text() const { return text_; }
	const std::vector<uint8_t>& Pixels() const { return pixels_; } // RGBA8, row 0 = top
	uint64_t Version() const { return version_; }

private:
	std::string text_;
	int width_ = 0;
	int height_ = 0;
	std::vector<uint8_t> pixels_;
	uint64_t version_ = 0;
};

} // namespace dg4
