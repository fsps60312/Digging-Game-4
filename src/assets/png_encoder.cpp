#include "assets/png_encoder.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <fstream>

namespace dg4 {
namespace {

uint32_t Crc32(const uint8_t* data, size_t len) {
	static const std::array<uint32_t, 256> kTable = []() {
		std::array<uint32_t, 256> t{};
		for (uint32_t i = 0; i < 256; ++i) {
			uint32_t c = i;
			for (int k = 0; k < 8; ++k) {
				c = (c & 1u) ? (0xEDB88320u ^ (c >> 1u)) : (c >> 1u);
			}
			t[i] = c;
		}
		return t;
	}();

	uint32_t crc = 0xFFFFFFFFu;
	for (size_t i = 0; i < len; ++i) {
		crc = kTable[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8u);
	}
	return crc ^ 0xFFFFFFFFu;
}

uint32_t Adler32(const uint8_t* data, size_t len) {
	constexpr uint32_t kMod = 65521u;
	uint32_t s1 = 1u;
	uint32_t s2 = 0u;
	for (size_t i = 0; i < len; ++i) {
		s1 += data[i];
		if (s1 >= kMod) s1 -= kMod;
		s2 += s1;
		if (s2 >= kMod) s2 -= kMod;
	}
	return (s2 << 16u) | s1;
}

void AppendBE32(std::vector<uint8_t>& out, uint32_t v) {
	out.push_back(static_cast<uint8_t>((v >> 24u) & 0xFFu));
	out.push_back(static_cast<uint8_t>((v >> 16u) & 0xFFu));
	out.push_back(static_cast<uint8_t>((v >>  8u) & 0xFFu));
	out.push_back(static_cast<uint8_t>( v         & 0xFFu));
}

void AppendLE16(std::vector<uint8_t>& out, uint16_t v) {
	out.push_back(static_cast<uint8_t>( v        & 0xFFu));
	out.push_back(static_cast<uint8_t>((v >> 8u) & 0xFFu));
}

void AppendChunk(std::vector<uint8_t>& png, const char type[4], const uint8_t* data, size_t len) {
	AppendBE32(png, static_cast<uint32_t>(len));
	const size_t type_pos = png.size();
	png.push_back(static_cast<uint8_t>(type[0]));
	png.push_back(static_cast<uint8_t>(type[1]));
	png.push_back(static_cast<uint8_t>(type[2]));
	png.push_back(static_cast<uint8_t>(type[3]));
	if (len > 0 && data != nullptr) {
		png.insert(png.end(), data, data + len);
	}
	const uint32_t crc = Crc32(png.data() + type_pos, 4 + len);
	AppendBE32(png, crc);
}

} // namespace

bool WritePngFile(
	const std::string& path,
	int width,
	int height,
	const std::vector<uint8_t>& rgba_pixels,
	std::string* out_error) {

	if (width <= 0 || height <= 0) {
		if (out_error) *out_error = "invalid PNG dimensions";
		return false;
	}
	const size_t row_bytes = static_cast<size_t>(width) * 4u;
	if (rgba_pixels.size() != row_bytes * static_cast<size_t>(height)) {
		if (out_error) *out_error = "RGBA pixel buffer size mismatch";
		return false;
	}

	// Build raw PNG scanlines: 1 filter byte (0 = None) + RGBA row bytes
	const size_t raw_size = (1u + row_bytes) * static_cast<size_t>(height);
	std::vector<uint8_t> raw;
	raw.reserve(raw_size);
	for (int y = 0; y < height; ++y) {
		raw.push_back(0u);
		const uint8_t* src = rgba_pixels.data() + static_cast<size_t>(y) * row_bytes;
		raw.insert(raw.end(), src, src + row_bytes);
	}

	// Wrap raw scanlines in valid zlib stream with stored (uncompressed) deflate blocks
	constexpr size_t kMaxBlock = 65535u;
	std::vector<uint8_t> zlib;
	zlib.reserve(raw.size() + 6u + 5u * ((raw.size() / kMaxBlock) + 1u));
	zlib.push_back(0x78u); // CMF: deflate, 32K window
	zlib.push_back(0x01u); // FLG: fastest/no-dict, (0x7801 % 31 == 0)

	size_t offset = 0;
	while (offset < raw.size() || offset == 0) {
		const size_t chunk = std::min(kMaxBlock, raw.size() - offset);
		const bool is_final = (offset + chunk >= raw.size());
		zlib.push_back(is_final ? 0x01u : 0x00u); // BFINAL | BTYPE=00 (stored)
		const uint16_t len16 = static_cast<uint16_t>(chunk);
		AppendLE16(zlib, len16);
		AppendLE16(zlib, static_cast<uint16_t>(~len16));
		zlib.insert(zlib.end(), raw.begin() + static_cast<std::ptrdiff_t>(offset),
		            raw.begin() + static_cast<std::ptrdiff_t>(offset + chunk));
		offset += chunk;
		if (is_final) break;
	}
	AppendBE32(zlib, Adler32(raw.data(), raw.size()));

	// Assemble PNG container
	std::vector<uint8_t> png;
	png.reserve(8u + 25u + (12u + zlib.size()) + 12u);
	static constexpr uint8_t kSig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
	png.insert(png.end(), kSig, kSig + 8);

	std::vector<uint8_t> ihdr;
	ihdr.reserve(13);
	AppendBE32(ihdr, static_cast<uint32_t>(width));
	AppendBE32(ihdr, static_cast<uint32_t>(height));
	ihdr.push_back(8u); // bit depth
	ihdr.push_back(6u); // color type: RGBA
	ihdr.push_back(0u); // compression: deflate
	ihdr.push_back(0u); // filter: adaptive
	ihdr.push_back(0u); // interlace: none
	AppendChunk(png, "IHDR", ihdr.data(), ihdr.size());
	AppendChunk(png, "IDAT", zlib.data(), zlib.size());
	AppendChunk(png, "IEND", nullptr, 0);

	std::ofstream out(path, std::ios::binary);
	if (!out) {
		if (out_error) *out_error = "cannot open PNG file for writing: " + path;
		return false;
	}
	out.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
	if (!out) {
		if (out_error) *out_error = "failed writing PNG file: " + path;
		return false;
	}
	return true;
}

} // namespace dg4
