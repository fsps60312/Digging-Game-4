#pragma once

#include "core/constants.hpp"

#include <algorithm>
#include <bit>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <limits>
#include <type_traits>

namespace dg4 {

template <typename T>
struct Vec2 {
	T x{};
	T y{};

	constexpr Vec2() = default;
	constexpr explicit Vec2(T v) : x(v), y(v) {}
	constexpr Vec2(T x_, T y_) : x(x_), y(y_) {}

	template <typename U>
	constexpr explicit Vec2(const Vec2<U>& o) : x(static_cast<T>(o.x)), y(static_cast<T>(o.y)) {}

	constexpr T& operator[](int i) {
		assert(i >= 0 && i < 2);
		return i == 0 ? x : y;
	}
	constexpr const T& operator[](int i) const {
		assert(i >= 0 && i < 2);
		return i == 0 ? x : y;
	}

	constexpr Vec2 operator-() const { return Vec2(-x, -y); }
	constexpr Vec2 operator+(const Vec2& o) const { return Vec2(x + o.x, y + o.y); }
	constexpr Vec2 operator-(const Vec2& o) const { return Vec2(x - o.x, y - o.y); }
	constexpr Vec2 operator*(const Vec2& o) const { return Vec2(x * o.x, y * o.y); }
	constexpr Vec2 operator/(const Vec2& o) const { return Vec2(x / o.x, y / o.y); }
	constexpr Vec2 operator*(T s) const { return Vec2(x * s, y * s); }
	constexpr Vec2 operator/(T s) const { return Vec2(x / s, y / s); }

	constexpr Vec2& operator+=(const Vec2& o) { x += o.x; y += o.y; return *this; }
	constexpr Vec2& operator-=(const Vec2& o) { x -= o.x; y -= o.y; return *this; }
	constexpr Vec2& operator*=(T s) { x *= s; y *= s; return *this; }
	constexpr Vec2& operator/=(T s) { x /= s; y /= s; return *this; }

	constexpr bool operator==(const Vec2& o) const { return x == o.x && y == o.y; }
	constexpr bool operator!=(const Vec2& o) const { return !(*this == o); }
};

template <typename T>
constexpr Vec2<T> operator*(T s, const Vec2<T>& v) {
	return Vec2<T>(s * v.x, s * v.y);
}

template <typename T>
struct Vec3 {
	T x{};
	T y{};
	T z{};

	constexpr Vec3() = default;
	constexpr explicit Vec3(T v) : x(v), y(v), z(v) {}
	constexpr Vec3(T x_, T y_, T z_) : x(x_), y(y_), z(z_) {}
	constexpr Vec3(const Vec2<T>& xy, T z_) : x(xy.x), y(xy.y), z(z_) {}

	template <typename U>
	constexpr explicit Vec3(const Vec3<U>& o)
		: x(static_cast<T>(o.x)), y(static_cast<T>(o.y)), z(static_cast<T>(o.z)) {}

	constexpr T& operator[](int i) {
		assert(i >= 0 && i < 3);
		return i == 0 ? x : (i == 1 ? y : z);
	}
	constexpr const T& operator[](int i) const {
		assert(i >= 0 && i < 3);
		return i == 0 ? x : (i == 1 ? y : z);
	}

	constexpr Vec3 operator-() const { return Vec3(-x, -y, -z); }
	constexpr Vec3 operator+(const Vec3& o) const { return Vec3(x + o.x, y + o.y, z + o.z); }
	constexpr Vec3 operator-(const Vec3& o) const { return Vec3(x - o.x, y - o.y, z - o.z); }
	constexpr Vec3 operator*(const Vec3& o) const { return Vec3(x * o.x, y * o.y, z * o.z); }
	constexpr Vec3 operator/(const Vec3& o) const { return Vec3(x / o.x, y / o.y, z / o.z); }
	constexpr Vec3 operator*(T s) const { return Vec3(x * s, y * s, z * s); }
	constexpr Vec3 operator/(T s) const { return Vec3(x / s, y / s, z / s); }

	constexpr Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
	constexpr Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
	constexpr Vec3& operator*=(const Vec3& o) { x *= o.x; y *= o.y; z *= o.z; return *this; }
	constexpr Vec3& operator*=(T s) { x *= s; y *= s; z *= s; return *this; }
	constexpr Vec3& operator/=(T s) { x /= s; y /= s; z /= s; return *this; }

	constexpr bool operator==(const Vec3& o) const { return x == o.x && y == o.y && z == o.z; }
	constexpr bool operator!=(const Vec3& o) const { return !(*this == o); }
};

template <typename T>
constexpr Vec3<T> operator*(T s, const Vec3<T>& v) {
	return Vec3<T>(s * v.x, s * v.y, s * v.z);
}

template <typename T>
struct Vec4 {
	T x{};
	T y{};
	T z{};
	T w{};

	constexpr Vec4() = default;
	constexpr explicit Vec4(T v) : x(v), y(v), z(v), w(v) {}
	constexpr Vec4(T x_, T y_, T z_, T w_) : x(x_), y(y_), z(z_), w(w_) {}
	constexpr Vec4(const Vec3<T>& xyz, T w_) : x(xyz.x), y(xyz.y), z(xyz.z), w(w_) {}

	template <typename U>
	constexpr explicit Vec4(const Vec4<U>& o)
		: x(static_cast<T>(o.x)), y(static_cast<T>(o.y)), z(static_cast<T>(o.z)), w(static_cast<T>(o.w)) {}

	constexpr T& operator[](int i) {
		assert(i >= 0 && i < 4);
		switch (i) {
		case 0: return x;
		case 1: return y;
		case 2: return z;
		default: return w;
		}
	}
	constexpr const T& operator[](int i) const {
		assert(i >= 0 && i < 4);
		switch (i) {
		case 0: return x;
		case 1: return y;
		case 2: return z;
		default: return w;
		}
	}

	constexpr Vec3<T> xyz() const { return Vec3<T>(x, y, z); }
	constexpr Vec4 operator+(const Vec4& o) const { return Vec4(x + o.x, y + o.y, z + o.z, w + o.w); }
	constexpr Vec4 operator-(const Vec4& o) const { return Vec4(x - o.x, y - o.y, z - o.z, w - o.w); }
	constexpr Vec4 operator*(T s) const { return Vec4(x * s, y * s, z * s, w * s); }
	constexpr Vec4 operator/(T s) const { return Vec4(x / s, y / s, z / s, w / s); }
	constexpr bool operator==(const Vec4& o) const { return x == o.x && y == o.y && z == o.z && w == o.w; }
	constexpr bool operator!=(const Vec4& o) const { return !(*this == o); }
};

using Vec2f = Vec2<float>;
using Vec3f = Vec3<float>;
using Vec4f = Vec4<float>;
using Vec2d = Vec2<double>;
using Vec3d = Vec3<double>;
using Vec4d = Vec4<double>;
using Vec2i = Vec2<int32_t>;
using Vec3i = Vec3<int32_t>;
using Vec4i = Vec4<int32_t>;
using Vec4u = Vec4<uint32_t>;

static_assert(sizeof(Vec2f) == 8);
static_assert(sizeof(Vec3f) == 12);
static_assert(sizeof(Vec4f) == 16);
static_assert(sizeof(Vec4i) == 16);
static_assert(sizeof(Vec4u) == 16);

// Column-major 4x4 matrix (matches OpenGL / GLM conventions: m[col][row])
template <typename T>
struct Mat4 {
	Vec4<T> cols[4];

	constexpr Mat4() : cols{
		Vec4<T>(T(1), T(0), T(0), T(0)),
		Vec4<T>(T(0), T(1), T(0), T(0)),
		Vec4<T>(T(0), T(0), T(1), T(0)),
		Vec4<T>(T(0), T(0), T(0), T(1))
	} {}

	constexpr Mat4(const Vec4<T>& c0, const Vec4<T>& c1, const Vec4<T>& c2, const Vec4<T>& c3)
		: cols{ c0, c1, c2, c3 } {}

	static constexpr Mat4 Identity() { return Mat4(); }

	constexpr Vec4<T>& operator[](int col) {
		assert(col >= 0 && col < 4);
		return cols[col];
	}
	constexpr const Vec4<T>& operator[](int col) const {
		assert(col >= 0 && col < 4);
		return cols[col];
	}

	constexpr Vec4<T> operator*(const Vec4<T>& v) const {
		return cols[0] * v.x + cols[1] * v.y + cols[2] * v.z + cols[3] * v.w;
	}

	constexpr Mat4 operator*(const Mat4& r) const {
		return Mat4((*this) * r.cols[0], (*this) * r.cols[1], (*this) * r.cols[2], (*this) * r.cols[3]);
	}
};

using Mat4f = Mat4<float>;
using Mat4d = Mat4<double>;

// Vector helpers
template <typename T>
constexpr T Dot(const Vec2<T>& a, const Vec2<T>& b) {
	return a.x * b.x + a.y * b.y;
}

template <typename T>
constexpr T Dot(const Vec3<T>& a, const Vec3<T>& b) {
	return a.x * b.x + a.y * b.y + a.z * b.z;
}

template <typename T>
constexpr Vec3<T> Cross(const Vec3<T>& a, const Vec3<T>& b) {
	return Vec3<T>(
		a.y * b.z - a.z * b.y,
		a.z * b.x - a.x * b.z,
		a.x * b.y - a.y * b.x
	);
}

template <typename T>
constexpr T LengthSq(const Vec3<T>& v) {
	return Dot(v, v);
}

template <typename T>
inline T Length(const Vec3<T>& v) {
	return std::sqrt(LengthSq(v));
}

template <typename T>
inline T Distance(const Vec3<T>& a, const Vec3<T>& b) {
	return Length(a - b);
}

template <typename T>
inline Vec3<T> Normalize(const Vec3<T>& v) {
	const T len = Length(v);
	assert(len > T(0));
	return v / len;
}

template <typename T>
inline Vec3<T> SafeNormalize(const Vec3<T>& v, const Vec3<T>& fallback = Vec3<T>(0)) {
	const T len = Length(v);
	return len > T(1e-12) ? (v / len) : fallback;
}

template <typename T>
constexpr Vec3<T> Min(const Vec3<T>& a, const Vec3<T>& b) {
	return Vec3<T>(std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z));
}

template <typename T>
constexpr Vec3<T> Max(const Vec3<T>& a, const Vec3<T>& b) {
	return Vec3<T>(std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z));
}

template <typename T>
constexpr T Clamp(T v, T lo, T hi) {
	return std::max(lo, std::min(hi, v));
}

template <typename T>
inline bool IsFinite(const Vec3<T>& v) {
	return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

template <typename T>
inline bool IsFinite(const Vec4<T>& v) {
	return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) && std::isfinite(v.w);
}

template <typename T>
inline bool IsFinite(const Mat4<T>& m) {
	return IsFinite(m[0]) && IsFinite(m[1]) && IsFinite(m[2]) && IsFinite(m[3]);
}

inline double AngleBetween(const Vec3d& a, const Vec3d& b) {
	const double la = Length(a);
	const double lb = Length(b);
	if (la <= 1e-12 || lb <= 1e-12) return 0.0;
	return std::acos(Clamp(Dot(a, b) / (la * lb), -1.0, 1.0));
}

inline Vec3d FromAngular(double radius, double theta, double z = 0.0) {
	return Vec3d(radius * std::cos(theta), radius * std::sin(theta), z);
}

inline void SmoothTo(double& value, double target, double secs, double time_to_half) {
	if (time_to_half <= 0.0) {
		value = target;
		return;
	}
	const double k = std::exp(secs / time_to_half * std::log(0.5));
	value = value * k + target * (1.0 - k);
}

inline void SmoothTo(Vec3d& value, const Vec3d& target, double secs, double time_to_half) {
	SmoothTo(value.x, target.x, secs, time_to_half);
	SmoothTo(value.y, target.y, secs, time_to_half);
	SmoothTo(value.z, target.z, secs, time_to_half);
}

// Matrix builders (double precision for simulation transforms)
inline Mat4d Translate(const Vec3d& offset) {
	assert(IsFinite(offset));
	return Mat4d(
		Vec4d(1.0, 0.0, 0.0, 0.0),
		Vec4d(0.0, 1.0, 0.0, 0.0),
		Vec4d(0.0, 0.0, 1.0, 0.0),
		Vec4d(offset.x, offset.y, offset.z, 1.0)
	);
}

inline Mat4d Scale(const Vec3d& s) {
	assert(IsFinite(s));
	return Mat4d(
		Vec4d(s.x, 0.0, 0.0, 0.0),
		Vec4d(0.0, s.y, 0.0, 0.0),
		Vec4d(0.0, 0.0, s.z, 0.0),
		Vec4d(0.0, 0.0, 0.0, 1.0)
	);
}

inline Mat4d Rotate(const Vec3d& axis_raw, double theta) {
	const Vec3d a = Normalize(axis_raw);
	const double c = std::cos(theta);
	const double s = std::sin(theta);
	const double omc = 1.0 - c;
	return Mat4d(
		Vec4d(c + omc * a.x * a.x,         omc * a.y * a.x + s * a.z, omc * a.z * a.x - s * a.y, 0.0),
		Vec4d(omc * a.x * a.y - s * a.z,   c + omc * a.y * a.y,       omc * a.z * a.y + s * a.x, 0.0),
		Vec4d(omc * a.x * a.z + s * a.y,   omc * a.y * a.z - s * a.x, c + omc * a.z * a.z,       0.0),
		Vec4d(0.0, 0.0, 0.0, 1.0)
	);
}

inline Vec3d TransformPoint(const Mat4d& m, const Vec3d& p) {
	const Vec4d r = m * Vec4d(p, 1.0);
	return r.xyz();
}

inline Vec3d TransformDirection(const Mat4d& m, const Vec3d& d) {
	const Vec4d r = m * Vec4d(d, 0.0);
	return r.xyz();
}

// Exact normal transform via 3x3 cofactor matrix (inverse-transpose up to positive scale).
inline Vec3d TransformNormal(const Mat4d& m, const Vec3d& n) {
	const Vec3d c0 = m[0].xyz();
	const Vec3d c1 = m[1].xyz();
	const Vec3d c2 = m[2].xyz();
	const Vec3d cof0 = Cross(c1, c2);
	const Vec3d cof1 = Cross(c2, c0);
	const Vec3d cof2 = Cross(c0, c1);
	const double det = Dot(c0, cof0);
	Vec3d out = cof0 * n.x + cof1 * n.y + cof2 * n.z;
	if (det < 0.0) out = -out;
	return SafeNormalize(out, n);
}

// Fast exact inverse for rigid (rotation + translation) transforms: M = [R t; 0 1] => M^-1 = [R^T -R^T t; 0 1]
inline Mat4d InverseRigid(const Mat4d& m) {
	const Vec3d c0 = m[0].xyz();
	const Vec3d c1 = m[1].xyz();
	const Vec3d c2 = m[2].xyz();
	const Vec3d t = m[3].xyz();
	return Mat4d(
		Vec4d(c0.x, c1.x, c2.x, 0.0),
		Vec4d(c0.y, c1.y, c2.y, 0.0),
		Vec4d(c0.z, c1.z, c2.z, 0.0),
		Vec4d(-Dot(c0, t), -Dot(c1, t), -Dot(c2, t), 1.0)
	);
}

// General 4x4 inverse via Gauss-Jordan with partial pivoting
inline Mat4d Inverse(const Mat4d& m) {
	double a[4][8];
	for (int r = 0; r < 4; ++r) {
		for (int c = 0; c < 4; ++c) {
			a[r][c] = m[c][r];
			a[r][c + 4] = (r == c) ? 1.0 : 0.0;
		}
	}
	for (int col = 0; col < 4; ++col) {
		int pivot = col;
		double max_val = std::abs(a[col][col]);
		for (int r = col + 1; r < 4; ++r) {
			if (std::abs(a[r][col]) > max_val) {
				max_val = std::abs(a[r][col]);
				pivot = r;
			}
		}
		assert(max_val > 1e-15);
		if (pivot != col) {
			for (int k = 0; k < 8; ++k) std::swap(a[col][k], a[pivot][k]);
		}
		const double inv_p = 1.0 / a[col][col];
		for (int k = 0; k < 8; ++k) a[col][k] *= inv_p;
		for (int r = 0; r < 4; ++r) {
			if (r == col) continue;
			const double f = a[r][col];
			for (int k = 0; k < 8; ++k) a[r][k] -= f * a[col][k];
		}
	}
	Mat4d inv;
	for (int r = 0; r < 4; ++r) {
		for (int c = 0; c < 4; ++c) {
			inv[c][r] = a[r][c + 4];
		}
	}
	return inv;
}

// Bit-level float helpers & IEEE-754 binary16 (FP16) conversion
inline uint32_t FloatBitsToUint(float f) {
	return std::bit_cast<uint32_t>(f);
}

inline float UintBitsToFloat(uint32_t u) {
	return std::bit_cast<float>(u);
}

inline float HalfToFloat(uint16_t h) {
	const uint32_t sign = (static_cast<uint32_t>(h & 0x8000u)) << 16u;
	const uint32_t exp = (h >> 10u) & 0x1Fu;
	const uint32_t mant = h & 0x03FFu;

	uint32_t out = 0;
	if (exp == 0) {
		if (mant == 0) {
			out = sign;
		} else {
			// Subnormal half -> normalized float
			uint32_t m = mant;
			int32_t e = -14;
			while ((m & 0x0400u) == 0u) {
				m <<= 1u;
				--e;
			}
			m &= 0x03FFu;
			out = sign | (static_cast<uint32_t>(e + 127) << 23u) | (m << 13u);
		}
	} else if (exp == 31) {
		out = sign | 0x7F800000u | (mant << 13u);
	} else {
		out = sign | ((exp - 15u + 127u) << 23u) | (mant << 13u);
	}
	return UintBitsToFloat(out);
}

inline uint16_t FloatToHalfNearest(float f) {
	const uint32_t bits = FloatBitsToUint(f);
	const uint16_t sign = static_cast<uint16_t>((bits >> 16u) & 0x8000u);
	const int32_t exp = static_cast<int32_t>((bits >> 23u) & 0xFFu) - 127;
	const uint32_t mant = bits & 0x7FFFFFu;

	if (exp == 128) {
		// Inf or NaN
		if (mant == 0) return static_cast<uint16_t>(sign | 0x7C00u);
		return static_cast<uint16_t>(sign | 0x7E00u | (mant >> 13u));
	}
	if (exp > 15) {
		return static_cast<uint16_t>(sign | 0x7C00u); // Overflow -> Inf
	}
	if (exp >= -14) {
		// Normal binary16 with round-to-nearest-even
		const uint32_t h_exp = static_cast<uint32_t>(exp + 15);
		const uint32_t h_mant = mant >> 13u;
		const uint32_t rem = mant & 0x1FFFu;
		uint32_t res = (h_exp << 10u) | h_mant;
		if (rem > 0x1000u || (rem == 0x1000u && (h_mant & 1u) != 0u)) {
			++res;
		}
		return static_cast<uint16_t>(sign | res);
	}
	if (exp >= -25) {
		// Subnormal binary16
		const uint32_t full_mant = 0x800000u | mant;
		const uint32_t shift = static_cast<uint32_t>(-14 - exp + 13);
		uint32_t h_mant = full_mant >> shift;
		const uint32_t half_bit = 1u << (shift - 1u);
		const uint32_t rem = full_mant & ((1u << shift) - 1u);
		if (rem > half_bit || (rem == half_bit && (h_mant & 1u) != 0u)) {
			++h_mant;
		}
		return static_cast<uint16_t>(sign | h_mant);
	}
	return sign; // Underflow to signed zero
}

// Conservative float32 -> binary16 conversion for watertight BVH4 AABBs:
//   round_down == true  => guarantees HalfToFloat(h) <= f (for AABB min)
//   round_down == false => guarantees HalfToFloat(h) >= f (for AABB max)
inline uint16_t FloatToHalfConservative(float f, bool round_down) {
	constexpr float kHalfMax = 65504.0f;
	if (f <= -kHalfMax) return round_down ? 0xFC00u : 0xFBFFu;
	if (f >= kHalfMax)  return round_down ? 0x7BFFu : 0x7C00u;

	uint16_t h = FloatToHalfNearest(f);
	const float back = HalfToFloat(h);

	if (round_down) {
		if (back > f) {
			if ((h & 0x7FFFu) == 0u)      h = 0x8001u;
			else if ((h & 0x8000u) == 0u) --h;
			else                          ++h;
		}
	} else {
		if (back < f) {
			if ((h & 0x7FFFu) == 0u)      h = 0x0001u;
			else if ((h & 0x8000u) == 0u) ++h;
			else                          --h;
		}
	}
	return h;
}

inline uint32_t PackHalfPair(uint16_t lo, uint16_t hi) {
	return static_cast<uint32_t>(lo) | (static_cast<uint32_t>(hi) << 16u);
}

} // namespace dg4
