#include "assets/png_decoder.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#ifndef __wasm__
#include <fstream>
#endif

namespace dg4 {

namespace {

inline void SetError(std::string* out_error, const std::string& msg) {
	if (out_error) *out_error = msg;
}

inline uint32_t ReadBE32(const uint8_t* p) {
	return (static_cast<uint32_t>(p[0]) << 24u) |
	       (static_cast<uint32_t>(p[1]) << 16u) |
	       (static_cast<uint32_t>(p[2]) << 8u) |
	       static_cast<uint32_t>(p[3]);
}

inline uint16_t ReadBE16(const uint8_t* p) {
	return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8u) | p[1]);
}

// Bit reader (LSB-first, as required by RFC 1951 DEFLATE)
class BitReader {
public:
	BitReader(const uint8_t* data, size_t size) : data_(data), size_(size) {}

	bool ReadBits(int count, uint32_t& out) {
		while (bit_count_ < count) {
			if (pos_ >= size_) return false;
			bit_buf_ |= static_cast<uint64_t>(data_[pos_++]) << bit_count_;
			bit_count_ += 8;
		}
		out = static_cast<uint32_t>(bit_buf_ & ((1ULL << count) - 1ULL));
		bit_buf_ >>= count;
		bit_count_ -= count;
		return true;
	}

	void AlignToByte() {
		const int drop = bit_count_ & 7;
		bit_buf_ >>= drop;
		bit_count_ -= drop;
	}

	bool ReadBytes(uint8_t* dst, size_t n) {
		AlignToByte();
		while (n > 0 && bit_count_ >= 8) {
			*dst++ = static_cast<uint8_t>(bit_buf_ & 0xFFu);
			bit_buf_ >>= 8;
			bit_count_ -= 8;
			--n;
		}
		if (pos_ + n > size_) return false;
		if (n > 0) {
			std::memcpy(dst, data_ + pos_, n);
			pos_ += n;
		}
		return true;
	}

private:
	const uint8_t* data_ = nullptr;
	size_t size_ = 0;
	size_t pos_ = 0;
	uint64_t bit_buf_ = 0;
	int bit_count_ = 0;
};

struct HuffmanTree {
	static constexpr int kMaxBits = 15;
	std::array<int, kMaxBits + 1> count{};
	std::vector<uint16_t> symbols;

	bool Build(const uint8_t* lengths, int num_symbols) {
		count.fill(0);
		for (int i = 0; i < num_symbols; ++i) {
			if (lengths[i] > kMaxBits) return false;
			if (lengths[i] > 0) count[lengths[i]]++;
		}
		int total = 0;
		std::array<int, kMaxBits + 1> offsets{};
		for (int bits = 1; bits <= kMaxBits; ++bits) {
			offsets[bits] = total;
			total += count[bits];
		}
		symbols.assign(static_cast<size_t>(total), 0);
		for (int sym = 0; sym < num_symbols; ++sym) {
			const int len = lengths[sym];
			if (len > 0) {
				symbols[static_cast<size_t>(offsets[len]++)] = static_cast<uint16_t>(sym);
			}
		}
		return true;
	}

	bool Decode(BitReader& br, uint16_t& out_sym) const {
		int code = 0;
		int first = 0;
		int index = 0;
		for (int len = 1; len <= kMaxBits; ++len) {
			uint32_t bit = 0;
			if (!br.ReadBits(1, bit)) return false;
			code |= static_cast<int>(bit);
			const int cnt = count[len];
			if (code - cnt < first) {
				out_sym = symbols[static_cast<size_t>(index + (code - first))];
				return true;
			}
			index += cnt;
			first += cnt;
			first <<= 1;
			code <<= 1;
		}
		return false;
	}
};

bool InflateZlib(const uint8_t* data, size_t size, std::vector<uint8_t>& out, std::string* err) {
	if (size < 6) {
		SetError(err, "zlib stream too short");
		return false;
	}
	const uint8_t cmf = data[0];
	const uint8_t flg = data[1];
	if ((cmf & 0x0Fu) != 8u) {
		SetError(err, "unsupported zlib compression method");
		return false;
	}
	if (((static_cast<uint16_t>(cmf) << 8u) | flg) % 31u != 0u) {
		SetError(err, "invalid zlib header checksum");
		return false;
	}
	if ((flg & 0x20u) != 0u) {
		SetError(err, "zlib preset dictionary not supported");
		return false;
	}

	static constexpr uint16_t kLenBase[29] = {
		3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
		35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
	};
	static constexpr uint8_t kLenExtra[29] = {
		0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
		3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
	};
	static constexpr uint16_t kDistBase[30] = {
		1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
		257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
	};
	static constexpr uint8_t kDistExtra[30] = {
		0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
		7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
	};
	static constexpr uint8_t kCodeLenOrder[19] = {
		16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
	};

	BitReader br(data + 2, size - 2);
	uint32_t bfinal = 0;

	while (!bfinal) {
		uint32_t btype = 0;
		if (!br.ReadBits(1, bfinal) || !br.ReadBits(2, btype)) {
			SetError(err, "unexpected EOF in deflate block header");
			return false;
		}
		if (btype == 0) {
			uint8_t hdr[4];
			if (!br.ReadBytes(hdr, 4)) {
				SetError(err, "unexpected EOF in stored block header");
				return false;
			}
			const uint16_t len = static_cast<uint16_t>(hdr[0] | (hdr[1] << 8u));
			const uint16_t nlen = static_cast<uint16_t>(hdr[2] | (hdr[3] << 8u));
			if (static_cast<uint16_t>(~len) != nlen) {
				SetError(err, "invalid stored block length complement");
				return false;
			}
			const size_t old_size = out.size();
			out.resize(old_size + len);
			if (!br.ReadBytes(out.data() + old_size, len)) {
				SetError(err, "unexpected EOF in stored block payload");
				return false;
			}
		} else if (btype == 1 || btype == 2) {
			HuffmanTree lit_tree;
			HuffmanTree dist_tree;
			if (btype == 1) {
				uint8_t lit_lens[288];
				uint8_t dist_lens[32];
				for (int i = 0; i <= 143; ++i) lit_lens[i] = 8;
				for (int i = 144; i <= 255; ++i) lit_lens[i] = 9;
				for (int i = 256; i <= 279; ++i) lit_lens[i] = 7;
				for (int i = 280; i <= 287; ++i) lit_lens[i] = 8;
				std::fill_n(dist_lens, 32, uint8_t(5));
				lit_tree.Build(lit_lens, 288);
				dist_tree.Build(dist_lens, 32);
			} else {
				uint32_t hlit = 0, hdist = 0, hclen = 0;
				if (!br.ReadBits(5, hlit) || !br.ReadBits(5, hdist) || !br.ReadBits(4, hclen)) {
					SetError(err, "unexpected EOF in dynamic Huffman header");
					return false;
				}
				hlit += 257;
				hdist += 1;
				hclen += 4;
				if (hlit > 286 || hdist > 30) {
					SetError(err, "invalid dynamic Huffman table sizes");
					return false;
				}

				uint8_t cl_lens[19]{};
				for (uint32_t i = 0; i < hclen; ++i) {
					uint32_t v = 0;
					if (!br.ReadBits(3, v)) {
						SetError(err, "unexpected EOF in code-length alphabet");
						return false;
					}
					cl_lens[kCodeLenOrder[i]] = static_cast<uint8_t>(v);
				}
				HuffmanTree cl_tree;
				if (!cl_tree.Build(cl_lens, 19)) {
					SetError(err, "failed to build code-length Huffman tree");
					return false;
				}

				const uint32_t total_codes = hlit + hdist;
				std::vector<uint8_t> lengths(total_codes, 0);
				uint32_t idx = 0;
				while (idx < total_codes) {
					uint16_t sym = 0;
					if (!cl_tree.Decode(br, sym)) {
						SetError(err, "failed to decode code length");
						return false;
					}
					if (sym < 16) {
						lengths[idx++] = static_cast<uint8_t>(sym);
					} else if (sym == 16) {
						if (idx == 0) {
							SetError(err, "invalid repeat code at start");
							return false;
						}
						uint32_t extra = 0;
						if (!br.ReadBits(2, extra)) return false;
						const uint32_t rep = 3 + extra;
						const uint8_t prev = lengths[idx - 1];
						if (idx + rep > total_codes) return false;
						for (uint32_t r = 0; r < rep; ++r) lengths[idx++] = prev;
					} else if (sym == 17 || sym == 18) {
						uint32_t extra = 0;
						const int bits = (sym == 17) ? 3 : 7;
						const uint32_t base = (sym == 17) ? 3 : 11;
						if (!br.ReadBits(bits, extra)) return false;
						const uint32_t rep = base + extra;
						if (idx + rep > total_codes) return false;
						for (uint32_t r = 0; r < rep; ++r) lengths[idx++] = 0;
					} else {
						SetError(err, "invalid code-length symbol");
						return false;
					}
				}
				if (!lit_tree.Build(lengths.data(), static_cast<int>(hlit)) ||
				    !dist_tree.Build(lengths.data() + hlit, static_cast<int>(hdist))) {
					SetError(err, "failed to build dynamic Huffman trees");
					return false;
				}
			}

			while (true) {
				uint16_t sym = 0;
				if (!lit_tree.Decode(br, sym)) {
					SetError(err, "failed to decode literal/length symbol");
					return false;
				}
				if (sym < 256) {
					out.push_back(static_cast<uint8_t>(sym));
				} else if (sym == 256) {
					break;
				} else {
					const int len_idx = sym - 257;
					if (len_idx < 0 || len_idx >= 29) {
						SetError(err, "invalid length symbol");
						return false;
					}
					uint32_t extra = 0;
					if (kLenExtra[len_idx] > 0 && !br.ReadBits(kLenExtra[len_idx], extra)) {
						SetError(err, "unexpected EOF reading length extra bits");
						return false;
					}
					const size_t match_len = kLenBase[len_idx] + extra;

					uint16_t dist_sym = 0;
					if (!dist_tree.Decode(br, dist_sym) || dist_sym >= 30) {
						SetError(err, "invalid distance symbol");
						return false;
					}
					uint32_t dist_extra = 0;
					if (kDistExtra[dist_sym] > 0 && !br.ReadBits(kDistExtra[dist_sym], dist_extra)) {
						SetError(err, "unexpected EOF reading distance extra bits");
						return false;
					}
					const size_t dist = kDistBase[dist_sym] + dist_extra;
					if (dist == 0 || dist > out.size()) {
						SetError(err, "LZ77 distance out of range");
						return false;
					}
					const size_t start = out.size() - dist;
					for (size_t i = 0; i < match_len; ++i) {
						out.push_back(out[start + i]);
					}
				}
			}
		} else {
			SetError(err, "invalid deflate block type 3");
			return false;
		}
	}
	return true;
}

inline uint8_t PaethPredictor(int a, int b, int c) {
	const int p = a + b - c;
	const int pa = std::abs(p - a);
	const int pb = std::abs(p - b);
	const int pc = std::abs(p - c);
	if (pa <= pb && pa <= pc) return static_cast<uint8_t>(a);
	if (pb <= pc) return static_cast<uint8_t>(b);
	return static_cast<uint8_t>(c);
}

bool UnfilterPass(
	const uint8_t* src,
	size_t src_size,
	size_t& src_offset,
	uint32_t pass_w,
	uint32_t pass_h,
	int bpp_bits,
	std::vector<uint8_t>& raw_out,
	std::string* err) {

	const size_t stride = (static_cast<size_t>(pass_w) * static_cast<size_t>(bpp_bits) + 7u) / 8u;
	const size_t bpp_bytes = std::max<size_t>(1, static_cast<size_t>(bpp_bits + 7) / 8u);
	raw_out.assign(static_cast<size_t>(pass_h) * stride, 0);

	for (uint32_t y = 0; y < pass_h; ++y) {
		if (src_offset + 1 + stride > src_size) {
			SetError(err, "PNG decompressed data truncated");
			return false;
		}
		const uint8_t filter = src[src_offset++];
		const uint8_t* in_row = src + src_offset;
		src_offset += stride;
		uint8_t* cur = raw_out.data() + static_cast<size_t>(y) * stride;
		const uint8_t* prev = (y > 0) ? (raw_out.data() + static_cast<size_t>(y - 1) * stride) : nullptr;

		for (size_t x = 0; x < stride; ++x) {
			const uint8_t a = (x >= bpp_bytes) ? cur[x - bpp_bytes] : 0;
			const uint8_t b = prev ? prev[x] : 0;
			const uint8_t c = (prev && x >= bpp_bytes) ? prev[x - bpp_bytes] : 0;
			uint8_t recon = in_row[x];
			switch (filter) {
			case 0: break;
			case 1: recon = static_cast<uint8_t>(in_row[x] + a); break;
			case 2: recon = static_cast<uint8_t>(in_row[x] + b); break;
			case 3: recon = static_cast<uint8_t>(in_row[x] + ((static_cast<int>(a) + static_cast<int>(b)) >> 1)); break;
			case 4: recon = static_cast<uint8_t>(in_row[x] + PaethPredictor(a, b, c)); break;
			default:
				SetError(err, "unknown PNG filter type");
				return false;
			}
			cur[x] = recon;
		}
	}
	return true;
}

inline uint8_t ScaleSampleTo8(uint32_t v, int bit_depth) {
	switch (bit_depth) {
	case 1: return v ? 255 : 0;
	case 2: return static_cast<uint8_t>(v * 85u);
	case 4: return static_cast<uint8_t>(v * 17u);
	case 8: return static_cast<uint8_t>(v);
	case 16: return static_cast<uint8_t>(v >> 8u);
	default: return 0;
	}
}

inline uint32_t ExtractSample(const uint8_t* row, size_t sample_idx, int bit_depth) {
	if (bit_depth == 8) return row[sample_idx];
	if (bit_depth == 16) return ReadBE16(row + sample_idx * 2u);
	const int samples_per_byte = 8 / bit_depth;
	const uint8_t byte = row[sample_idx / static_cast<size_t>(samples_per_byte)];
	const int shift = 8 - bit_depth * (static_cast<int>(sample_idx % static_cast<size_t>(samples_per_byte)) + 1);
	return static_cast<uint32_t>((byte >> shift) & ((1u << bit_depth) - 1u));
}

} // namespace

bool DecodePngFromMemory(const uint8_t* data, size_t size, ImageRgba8& out_image, std::string* out_error) {
	static constexpr uint8_t kSig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
	if (!data || size < 33 || std::memcmp(data, kSig, 8) != 0) {
		SetError(out_error, "not a valid PNG signature");
		return false;
	}

	uint32_t width = 0, height = 0;
	int bit_depth = 0, color_type = 0, interlace = 0;
	bool saw_ihdr = false;
	std::vector<uint8_t> idat;
	std::vector<uint8_t> palette;
	std::vector<uint8_t> trns;

	size_t pos = 8;
	while (pos + 12 <= size) {
		const uint32_t chunk_len = ReadBE32(data + pos);
		const char* chunk_type = reinterpret_cast<const char*>(data + pos + 4);
		pos += 8;
		if (pos + chunk_len + 4 > size) {
			SetError(out_error, "truncated PNG chunk");
			return false;
		}
		const uint8_t* chunk_data = data + pos;

		if (std::memcmp(chunk_type, "IHDR", 4) == 0) {
			if (chunk_len != 13) {
				SetError(out_error, "invalid IHDR length");
				return false;
			}
			width = ReadBE32(chunk_data);
			height = ReadBE32(chunk_data + 4);
			bit_depth = chunk_data[8];
			color_type = chunk_data[9];
			const int compression = chunk_data[10];
			const int filter = chunk_data[11];
			interlace = chunk_data[12];
			if (width == 0 || height == 0 || compression != 0 || filter != 0 || (interlace != 0 && interlace != 1)) {
				SetError(out_error, "unsupported IHDR parameters");
				return false;
			}
			saw_ihdr = true;
		} else if (std::memcmp(chunk_type, "PLTE", 4) == 0) {
			palette.assign(chunk_data, chunk_data + chunk_len);
		} else if (std::memcmp(chunk_type, "tRNS", 4) == 0) {
			trns.assign(chunk_data, chunk_data + chunk_len);
		} else if (std::memcmp(chunk_type, "IDAT", 4) == 0) {
			idat.insert(idat.end(), chunk_data, chunk_data + chunk_len);
		} else if (std::memcmp(chunk_type, "IEND", 4) == 0) {
			break;
		}
		pos += chunk_len + 4; // skip payload + CRC
	}

	if (!saw_ihdr || idat.empty()) {
		SetError(out_error, "missing IHDR or IDAT chunk");
		return false;
	}

	int channels = 0;
	switch (color_type) {
	case 0: channels = 1; break; // Grayscale
	case 2: channels = 3; break; // RGB
	case 3: channels = 1; break; // Indexed
	case 4: channels = 2; break; // Grayscale + Alpha
	case 6: channels = 4; break; // RGBA
	default:
		SetError(out_error, "unsupported PNG color type");
		return false;
	}
	if (bit_depth != 1 && bit_depth != 2 && bit_depth != 4 && bit_depth != 8 && bit_depth != 16) {
		SetError(out_error, "unsupported PNG bit depth");
		return false;
	}
	if (color_type == 3 && palette.size() < 3) {
		SetError(out_error, "indexed PNG missing PLTE chunk");
		return false;
	}

	std::vector<uint8_t> inflated;
	if (!InflateZlib(idat.data(), idat.size(), inflated, out_error)) {
		return false;
	}

	out_image.width = width;
	out_image.height = height;
	out_image.pixels.assign(static_cast<size_t>(width) * static_cast<size_t>(height) * 4u, 255);

	auto write_pixel = [&](uint32_t dst_x, uint32_t dst_y, const uint8_t* row, uint32_t src_x) {
		uint8_t r = 0, g = 0, b = 0, a = 255;
		const size_t base = static_cast<size_t>(src_x) * static_cast<size_t>(channels);
		if (color_type == 0) {
			const uint32_t raw_g = ExtractSample(row, base, bit_depth);
			r = g = b = ScaleSampleTo8(raw_g, bit_depth);
			if (trns.size() >= 2 && raw_g == ReadBE16(trns.data())) a = 0;
		} else if (color_type == 2) {
			const uint32_t rr = ExtractSample(row, base + 0, bit_depth);
			const uint32_t gg = ExtractSample(row, base + 1, bit_depth);
			const uint32_t bb = ExtractSample(row, base + 2, bit_depth);
			r = ScaleSampleTo8(rr, bit_depth);
			g = ScaleSampleTo8(gg, bit_depth);
			b = ScaleSampleTo8(bb, bit_depth);
			if (trns.size() >= 6 &&
			    rr == ReadBE16(trns.data() + 0) &&
			    gg == ReadBE16(trns.data() + 2) &&
			    bb == ReadBE16(trns.data() + 4)) {
				a = 0;
			}
		} else if (color_type == 3) {
			const uint32_t idx = ExtractSample(row, base, bit_depth);
			if (static_cast<size_t>(idx) * 3u + 2u < palette.size()) {
				r = palette[idx * 3u + 0u];
				g = palette[idx * 3u + 1u];
				b = palette[idx * 3u + 2u];
			}
			if (idx < trns.size()) a = trns[idx];
		} else if (color_type == 4) {
			r = g = b = ScaleSampleTo8(ExtractSample(row, base + 0, bit_depth), bit_depth);
			a = ScaleSampleTo8(ExtractSample(row, base + 1, bit_depth), bit_depth);
		} else if (color_type == 6) {
			r = ScaleSampleTo8(ExtractSample(row, base + 0, bit_depth), bit_depth);
			g = ScaleSampleTo8(ExtractSample(row, base + 1, bit_depth), bit_depth);
			b = ScaleSampleTo8(ExtractSample(row, base + 2, bit_depth), bit_depth);
			a = ScaleSampleTo8(ExtractSample(row, base + 3, bit_depth), bit_depth);
		}
		uint8_t* dst = out_image.pixels.data() + (static_cast<size_t>(dst_y) * width + dst_x) * 4u;
		dst[0] = r;
		dst[1] = g;
		dst[2] = b;
		dst[3] = a;
	};

	const int bpp_bits = channels * bit_depth;
	size_t src_offset = 0;
	std::vector<uint8_t> raw_pass;

	if (interlace == 0) {
		if (!UnfilterPass(inflated.data(), inflated.size(), src_offset, width, height, bpp_bits, raw_pass, out_error)) {
			return false;
		}
		const size_t stride = (static_cast<size_t>(width) * static_cast<size_t>(bpp_bits) + 7u) / 8u;
		for (uint32_t y = 0; y < height; ++y) {
			const uint8_t* row = raw_pass.data() + static_cast<size_t>(y) * stride;
			for (uint32_t x = 0; x < width; ++x) {
				write_pixel(x, y, row, x);
			}
		}
	} else {
		static constexpr uint32_t kStartX[7] = { 0, 4, 0, 2, 0, 1, 0 };
		static constexpr uint32_t kStartY[7] = { 0, 0, 4, 0, 2, 0, 1 };
		static constexpr uint32_t kStepX[7]  = { 8, 8, 4, 4, 2, 2, 1 };
		static constexpr uint32_t kStepY[7]  = { 8, 8, 8, 4, 4, 2, 2 };
		for (int pass = 0; pass < 7; ++pass) {
			if (width <= kStartX[pass] || height <= kStartY[pass]) continue;
			const uint32_t pw = (width - kStartX[pass] + kStepX[pass] - 1u) / kStepX[pass];
			const uint32_t ph = (height - kStartY[pass] + kStepY[pass] - 1u) / kStepY[pass];
			if (!UnfilterPass(inflated.data(), inflated.size(), src_offset, pw, ph, bpp_bits, raw_pass, out_error)) {
				return false;
			}
			const size_t stride = (static_cast<size_t>(pw) * static_cast<size_t>(bpp_bits) + 7u) / 8u;
			for (uint32_t y = 0; y < ph; ++y) {
				const uint8_t* row = raw_pass.data() + static_cast<size_t>(y) * stride;
				for (uint32_t x = 0; x < pw; ++x) {
					write_pixel(kStartX[pass] + x * kStepX[pass], kStartY[pass] + y * kStepY[pass], row, x);
				}
			}
		}
	}
	return true;
}

bool LoadPngFile(const std::string& path, ImageRgba8& out_image, std::string* out_error) {
#ifdef __wasm__
	(void)out_image;
	SetError(out_error, "filesystem disabled on wasm: " + path);
	return false;
#else
	std::ifstream file(path, std::ios::binary | std::ios::ate);
	if (!file) {
		SetError(out_error, "cannot open file: " + path);
		return false;
	}
	const std::streamsize size = file.tellg();
	if (size <= 0) {
		SetError(out_error, "empty file: " + path);
		return false;
	}
	std::vector<uint8_t> bytes(static_cast<size_t>(size));
	file.seekg(0, std::ios::beg);
	if (!file.read(reinterpret_cast<char*>(bytes.data()), size)) {
		SetError(out_error, "failed reading file: " + path);
		return false;
	}
	return DecodePngFromMemory(bytes.data(), bytes.size(), out_image, out_error);
#endif
}

} // namespace dg4
