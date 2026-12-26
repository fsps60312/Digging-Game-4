#include "test_harness.hpp"

#include "core/version.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
#include <vector>

namespace dg4_test {
namespace {

std::string ReadTrimmed(const std::filesystem::path& p) {
	std::ifstream ifs(p);
	if (!ifs) return {};
	std::string content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
	while (!content.empty() && (content.back() == '\n' || content.back() == '\r' || content.back() == ' ' || content.back() == '\t')) {
		content.pop_back();
	}
	return content;
}

bool HasDirectoryDoc(const std::filesystem::path& dir) {
	namespace fs = std::filesystem;
	return fs::is_regular_file(dir / "README.md") ||
	       fs::is_regular_file(dir / "AGENTS.md") ||
	       fs::is_regular_file(dir / "SKILL.md");
}

bool ShouldSkipDir(const std::filesystem::path& dir_name) {
	const std::string name = dir_name.string();
	return name == ".git" || name == ".vs" || name == "build" || name == "out";
}

} // namespace

void TestVersioningAndDocs() {
	std::cout << "[TEST] SemVer 2.0.0, Release Docs, Galleries & Directory Docs...\n";
	using namespace dg4;
	namespace fs = std::filesystem;

	// 1. Strict SemVer 2.0.0 parsing (valid cases).
	{
		const auto v0 = ParseSemVer("0.6.0");
		EXPECT_TRUE(v0.has_value());
		if (v0) {
			EXPECT_TRUE(v0->major == 0 && v0->minor == 6 && v0->patch == 0);
			EXPECT_TRUE(v0->prerelease.empty() && v0->build.empty());
			EXPECT_TRUE(FormatSemVer(*v0) == "0.6.0");
		}
		const auto v1 = ParseSemVer("1.2.3-alpha.1+exp.sha.5114f85");
		EXPECT_TRUE(v1.has_value());
		if (v1) {
			EXPECT_TRUE(v1->major == 1 && v1->minor == 2 && v1->patch == 3);
			EXPECT_TRUE(v1->prerelease == "alpha.1");
			EXPECT_TRUE(v1->build == "exp.sha.5114f85");
			EXPECT_TRUE(FormatSemVer(*v1) == "1.2.3-alpha.1+exp.sha.5114f85");
		}
		EXPECT_TRUE(ParseSemVer("0.0.0").has_value());
		EXPECT_TRUE(ParseSemVer("1.0.0-0.3.7").has_value());
		EXPECT_TRUE(ParseSemVer("1.0.0-x-y-z.--").has_value());
		EXPECT_TRUE(ParseSemVer("1.0.0-alpha+001").has_value());
		EXPECT_TRUE(ParseSemVer("1.0.0-alpha.01a").has_value()); // Alphanumeric allows leading zero.
		EXPECT_TRUE(ParseSemVer("1.0.0+001").has_value());       // Build metadata allows leading zero.
	}

	// 2. Strict SemVer 2.0.0 rejection (invalid cases).
	{
		const char* invalid[] = {
			"", "1", "1.0", "1.0.0.0", "v1.0.0", "01.0.0", "1.02.0", "1.0.03",
			"1.0.0-", "1.0.0+", "1.0.0-01", "1.0.0-alpha..1", "1.0.0+build..1",
			"1.0.0-alpha_1", "1.0.0+build_1", "1.0.0 -alpha", "-1.0.0"
		};
		for (const char* s : invalid) {
			EXPECT_TRUE(!ParseSemVer(s).has_value());
		}
	}

	// 3. SemVer 2.0.0 Section 11 precedence chain.
	{
		const char* ordered[] = {
			"1.0.0-alpha",
			"1.0.0-alpha.1",
			"1.0.0-alpha.beta",
			"1.0.0-beta",
			"1.0.0-beta.2",
			"1.0.0-beta.11",
			"1.0.0-rc.1",
			"1.0.0",
			"1.0.1",
			"1.1.0",
			"2.0.0"
		};
		const size_t n = sizeof(ordered) / sizeof(ordered[0]);
		for (size_t i = 0; i + 1 < n; ++i) {
			const auto a = ParseSemVer(ordered[i]);
			const auto b = ParseSemVer(ordered[i + 1]);
			EXPECT_TRUE(a.has_value() && b.has_value());
			if (a && b) {
				EXPECT_TRUE(CompareSemVer(*a, *b) < 0);
				EXPECT_TRUE(CompareSemVer(*b, *a) > 0);
				EXPECT_TRUE(CompareSemVer(*a, *a) == 0);
			}
		}
		// Build metadata is ignored for precedence.
		const auto b1 = ParseSemVer("1.0.0+build.1");
		const auto b2 = ParseSemVer("1.0.0+build.999");
		EXPECT_TRUE(b1.has_value() && b2.has_value() && CompareSemVer(*b1, *b2) == 0);
	}

	// 4. EngineVersion() matches root VERSION file.
	const fs::path root = fs::current_path();
	const fs::path version_file = root / "VERSION";
	EXPECT_TRUE(fs::is_regular_file(version_file));
	const std::string file_ver = ReadTrimmed(version_file);
	EXPECT_TRUE(ParseSemVer(file_ver).has_value());
	EXPECT_TRUE(EngineVersionString() == file_ver);
	EXPECT_TRUE(FormatSemVer(EngineVersion()) == file_ver);

	// 5. Current version folder, release.json, interactive HTML viewers & changelog exist.
	const fs::path versions_dir = root / "docs" / "versions";
	EXPECT_TRUE(fs::is_directory(versions_dir));
	EXPECT_TRUE(fs::is_regular_file(versions_dir / "index.html"));
	EXPECT_TRUE(fs::is_regular_file(versions_dir / "unreleased" / "release.json"));
	const fs::path cur_dir = versions_dir / ("v" + file_ver);
	EXPECT_TRUE(fs::is_regular_file(cur_dir / "release.json"));
	EXPECT_TRUE(fs::is_regular_file(cur_dir / "index.html"));
	EXPECT_TRUE(fs::is_regular_file(cur_dir / "README.md"));
	EXPECT_TRUE(fs::is_regular_file(cur_dir / "CHANGELOG.md"));

	for (const auto& entry : fs::directory_iterator(versions_dir)) {
		if (!entry.is_directory()) continue;
		const std::string name = entry.path().filename().string();
		if (name.rfind("v", 0) == 0) {
			EXPECT_TRUE(fs::is_regular_file(entry.path() / "release.json"));
			EXPECT_TRUE(fs::is_regular_file(entry.path() / "index.html"));
		}
	}

	// 6. Every gallery folder uses unified failed/ + iterations/ + passed/ layout.
	int gallery_count = 0;
	for (const auto& entry : fs::directory_iterator(versions_dir)) {
		if (!entry.is_directory()) continue;
		const fs::path gallery = entry.path() / "gallery";
		if (!fs::is_directory(gallery)) continue;
		++gallery_count;
		EXPECT_TRUE(fs::is_regular_file(gallery / "README.md"));
		for (const char* sub : { "failed", "iterations", "passed" }) {
			const fs::path sub_dir = gallery / sub;
			EXPECT_TRUE(fs::is_directory(sub_dir));
			EXPECT_TRUE(fs::is_regular_file(sub_dir / "README.md"));
		}
	}
	EXPECT_TRUE(gallery_count >= 3);

	// 7. Every directory at every level (excluding VCS/build dirs) has README.md, AGENTS.md, or SKILL.md.
	EXPECT_TRUE(HasDirectoryDoc(root));
	std::vector<fs::path> stack = { root };
	int checked_dirs = 0;
	while (!stack.empty()) {
		const fs::path dir = stack.back();
		stack.pop_back();
		++checked_dirs;
		if (!HasDirectoryDoc(dir)) {
			std::cerr << "[FAIL] Missing directory doc (README.md / AGENTS.md / SKILL.md) in: "
			          << dir.string() << "\n";
			RecordFailure(__FILE__, __LINE__, "HasDirectoryDoc(dir)");
		}
		for (const auto& entry : fs::directory_iterator(dir)) {
			if (!entry.is_directory()) continue;
			if (ShouldSkipDir(entry.path().filename())) continue;
			stack.push_back(entry.path());
		}
	}
	EXPECT_TRUE(checked_dirs >= 40);
}

} // namespace dg4_test
