#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace dg4 {

struct ImageRgba8 {
	uint32_t width = 0;
	uint32_t height = 0;
	std::vector<uint8_t> pixels; // width * height * 4 (RGBA, top-to-bottom)

	bool Empty() const { return width == 0 || height == 0 || pixels.empty(); }
};

// Self-contained zero-dependency PNG decoder (supports color types 0/2/3/4/6, tRNS, Adam7, zlib/DEFLATE).
bool DecodePngFromMemory(const uint8_t* data, size_t size, ImageRgba8& out_image, std::string* out_error = nullptr);
bool LoadPngFile(const std::string& path, ImageRgba8& out_image, std::string* out_error = nullptr);

} // namespace dg4
