#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace dg4 {

// Zero-dependency lossless PNG encoder using valid zlib stored (uncompressed) deflate blocks,
// IEEE CRC-32, and Adler-32. Pairs with LoadPngFile() for full round-trip verification.
// Expects tightly packed top-to-bottom RGBA8 pixels (size == width * height * 4).
bool WritePngFile(
	const std::string& path,
	int width,
	int height,
	const std::vector<uint8_t>& rgba_pixels,
	std::string* out_error = nullptr);

} // namespace dg4
