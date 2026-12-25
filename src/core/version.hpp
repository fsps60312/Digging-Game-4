#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace dg4 {

struct SemVer {
	int major = 0;
	int minor = 0;
	int patch = 0;
	std::string prerelease;
	std::string build;

	bool operator==(const SemVer& other) const = default;
};

// Strict Semantic Versioning 2.0.0 parser.
// Accepts MAJOR.MINOR.PATCH[-prerelease][+build].
// Rejects leading 'v', leading zeros on numeric identifiers (except "0"),
// empty dot-separated segments, and characters outside [0-9A-Za-z-].
std::optional<SemVer> ParseSemVer(std::string_view text);

// Semantic Versioning 2.0.0 precedence comparison (Section 11).
// Returns -1 if a < b, 0 if a == b, +1 if a > b. Build metadata is ignored.
int CompareSemVer(const SemVer& a, const SemVer& b);

// Formats a SemVer struct back into canonical MAJOR.MINOR.PATCH[-prerelease][+build] form.
std::string FormatSemVer(const SemVer& v);

// Immutable engine version derived from compile-time DG4_VERSION_STRING (root VERSION file).
std::string_view EngineVersionString();
const SemVer& EngineVersion();

} // namespace dg4
