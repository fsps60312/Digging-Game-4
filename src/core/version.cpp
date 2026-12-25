#include "core/version.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <limits>
#include <vector>

#ifndef DG4_VERSION_STRING
#define DG4_VERSION_STRING "0.6.0"
#endif

namespace dg4 {
namespace {

bool IsDigit(char c) {
	return c >= '0' && c <= '9';
}

bool IsIdentChar(char c) {
	return (c >= '0' && c <= '9') ||
	       (c >= 'A' && c <= 'Z') ||
	       (c >= 'a' && c <= 'z') ||
	       c == '-';
}

bool IsAllDigits(std::string_view s) {
	if (s.empty()) return false;
	for (char c : s) {
		if (!IsDigit(c)) return false;
	}
	return true;
}

bool HasNoLeadingZero(std::string_view s) {
	return s.size() == 1 || s[0] != '0';
}

bool ParseNonNegInt(std::string_view s, int& out) {
	if (!IsAllDigits(s) || !HasNoLeadingZero(s)) return false;
	int val = 0;
	const auto res = std::from_chars(s.data(), s.data() + s.size(), val);
	if (res.ec != std::errc{} || res.ptr != s.data() + s.size() || val < 0) {
		return false;
	}
	out = val;
	return true;
}

std::vector<std::string_view> SplitDot(std::string_view s) {
	std::vector<std::string_view> parts;
	size_t start = 0;
	while (true) {
		const size_t dot = s.find('.', start);
		if (dot == std::string_view::npos) {
			parts.push_back(s.substr(start));
			break;
		}
		parts.push_back(s.substr(start, dot - start));
		start = dot + 1;
	}
	return parts;
}

bool ValidateIdentifiers(std::string_view s, bool reject_numeric_leading_zero) {
	if (s.empty()) return false;
	const auto parts = SplitDot(s);
	for (std::string_view part : parts) {
		if (part.empty()) return false;
		bool all_digits = true;
		for (char c : part) {
			if (!IsIdentChar(c)) return false;
			if (!IsDigit(c)) all_digits = false;
		}
		if (reject_numeric_leading_zero && all_digits && !HasNoLeadingZero(part)) {
			return false;
		}
	}
	return true;
}

int CompareInt(int a, int b) {
	return (a < b) ? -1 : ((a > b) ? 1 : 0);
}

int ComparePrerelease(std::string_view a, std::string_view b) {
	if (a == b) return 0;
	if (a.empty()) return 1;  // Normal release > pre-release.
	if (b.empty()) return -1;

	const auto pa = SplitDot(a);
	const auto pb = SplitDot(b);
	const size_t n = std::min(pa.size(), pb.size());
	for (size_t i = 0; i < n; ++i) {
		const std::string_view ia = pa[i];
		const std::string_view ib = pb[i];
		if (ia == ib) continue;

		const bool na = IsAllDigits(ia);
		const bool nb = IsAllDigits(ib);
		if (na && nb) {
			if (ia.size() != ib.size()) {
				return (ia.size() < ib.size()) ? -1 : 1;
			}
			return (ia < ib) ? -1 : 1;
		}
		if (na != nb) {
			return na ? -1 : 1; // Numeric identifiers have lower precedence than non-numeric.
		}
		return (ia < ib) ? -1 : 1; // ASCII lex order.
	}
	if (pa.size() != pb.size()) {
		return (pa.size() < pb.size()) ? -1 : 1;
	}
	return 0;
}

} // namespace

std::optional<SemVer> ParseSemVer(std::string_view text) {
	if (text.empty()) return std::nullopt;

	SemVer out;
	std::string_view rest = text;

	// Strip optional +build metadata.
	const size_t plus = rest.find('+');
	if (plus != std::string_view::npos) {
		const std::string_view build = rest.substr(plus + 1);
		if (!ValidateIdentifiers(build, false)) return std::nullopt;
		out.build = std::string(build);
		rest = rest.substr(0, plus);
	}

	// Strip optional -prerelease.
	const size_t dash = rest.find('-');
	if (dash != std::string_view::npos) {
		const std::string_view pre = rest.substr(dash + 1);
		if (!ValidateIdentifiers(pre, true)) return std::nullopt;
		out.prerelease = std::string(pre);
		rest = rest.substr(0, dash);
	}

	// Core MAJOR.MINOR.PATCH.
	const auto core = SplitDot(rest);
	if (core.size() != 3) return std::nullopt;
	if (!ParseNonNegInt(core[0], out.major)) return std::nullopt;
	if (!ParseNonNegInt(core[1], out.minor)) return std::nullopt;
	if (!ParseNonNegInt(core[2], out.patch)) return std::nullopt;

	return out;
}

int CompareSemVer(const SemVer& a, const SemVer& b) {
	if (int c = CompareInt(a.major, b.major); c != 0) return c;
	if (int c = CompareInt(a.minor, b.minor); c != 0) return c;
	if (int c = CompareInt(a.patch, b.patch); c != 0) return c;
	return ComparePrerelease(a.prerelease, b.prerelease);
}

std::string FormatSemVer(const SemVer& v) {
	std::string s = std::to_string(v.major) + "." +
	                std::to_string(v.minor) + "." +
	                std::to_string(v.patch);
	if (!v.prerelease.empty()) {
		s += "-";
		s += v.prerelease;
	}
	if (!v.build.empty()) {
		s += "+";
		s += v.build;
	}
	return s;
}

std::string_view EngineVersionString() {
	return DG4_VERSION_STRING;
}

const SemVer& EngineVersion() {
	static const SemVer kVersion = []() {
		const auto parsed = ParseSemVer(DG4_VERSION_STRING);
		if (parsed.has_value()) return *parsed;
		return SemVer{0, 6, 0, {}, {}};
	}();
	return kVersion;
}

} // namespace dg4
