#include "test_harness.hpp"

#include "assets/obj_loader.hpp"
#include "assets/png_decoder.hpp"
#include "assets/png_encoder.hpp"

#include <cstdio>
#include <iostream>
#include <string>

namespace dg4_test {

using namespace dg4;

void TestPngAndObjLoaders() {
	std::cout << "[TEST] Zero-Dep PNG Decoder & OBJ Loader...\n";

	const char* block_pngs[] = {
		"assets/textures/blocks/Coal.png",
		"assets/textures/blocks/Copper.png",
		"assets/textures/blocks/Crystal.png",
		"assets/textures/blocks/Diamond.png",
		"assets/textures/blocks/Emerald.png",
		"assets/textures/blocks/Gold.png",
		"assets/textures/blocks/Ground.png",
		"assets/textures/blocks/Iron.png",
		"assets/textures/blocks/Jadeite.png",
		"assets/textures/blocks/Lava.png",
		"assets/textures/blocks/Rock.png",
		"assets/textures/blocks/Ruby.png",
		"assets/textures/blocks/Sapphire.png",
		"assets/textures/blocks/Silver.png",
		"assets/textures/blocks/Soil.png",
		"assets/textures/blocks/Sulfur.png",
	};

	for (const char* path : block_pngs) {
		ImageRgba8 img;
		std::string err;
		const bool ok = LoadPngFile(path, img, &err);
		if (!ok) {
			std::cerr << "  PNG error on " << path << ": " << err << "\n";
		}
		EXPECT_TRUE(ok);
		EXPECT_TRUE(img.width == 50 && img.height == 50);
		EXPECT_TRUE(img.pixels.size() == 50u * 50u * 4u);
		uint64_t sum = 0;
		for (uint8_t b : img.pixels) sum += b;
		EXPECT_TRUE(sum > 0);
	}

	ObjMesh gas_station;
	std::string err;
	EXPECT_TRUE(LoadObjFile("assets/models/gas_station/GasStation.obj", gas_station, 0, false, &err));
	EXPECT_TRUE(gas_station.triangles.size() > 100);
	for (const Triangle& t : gas_station.triangles) {
		for (int i = 0; i < 3; ++i) EXPECT_TRUE(IsFinite(t.v[i]));
	}

	struct StationSpec {
		const char* path;
		size_t min_tris;
		size_t min_mtls;
		size_t min_smooth;
	};
	const StationSpec stations[] = {
		{ "assets/models/ore_processing_zone/OreProcessingZone.obj", 1000, 12, 500 },
		{ "assets/models/maintenance_plant/MaintenancePlant.obj",    1500, 10, 500 },
		{ "assets/models/upgrade_plant/UpgradePlant.obj",            1000, 15, 200 },
		{ "assets/models/grocery_store/GroceryStore.obj",            1500, 18, 100 },
		{ "assets/models/danger_sign/DangerSign.obj",                1000, 10, 500 },
	};
	for (const StationSpec& st : stations) {
		ObjMesh mesh;
		EXPECT_TRUE(LoadObjFile(st.path, mesh, 0, true, &err));
		EXPECT_TRUE(mesh.triangles.size() >= st.min_tris);
		EXPECT_TRUE(mesh.materials.size() >= st.min_mtls);
		size_t smooth_n = 0;
		for (const Triangle& t : mesh.triangles) {
			for (int i = 0; i < 3; ++i) EXPECT_TRUE(IsFinite(t.v[i]));
			if (t.has_normals) ++smooth_n;
		}
		EXPECT_TRUE(smooth_n >= st.min_smooth);
	}
	std::cout << "  Decoded 16 PNGs (50x50 RGBA) + all 5 3D stations (GasStation: "
	          << gas_station.triangles.size() << " tris + 4 custom multi-MTL stations)\n";

	// Round-trip test for zero-dependency PNG encoder -> decoder
	{
		constexpr int kW = 19, kH = 13;
		std::vector<uint8_t> src(static_cast<size_t>(kW) * static_cast<size_t>(kH) * 4u);
		for (int y = 0; y < kH; ++y) {
			for (int x = 0; x < kW; ++x) {
				const size_t i = (static_cast<size_t>(y) * static_cast<size_t>(kW) + static_cast<size_t>(x)) * 4u;
				src[i + 0] = static_cast<uint8_t>(x * 13);
				src[i + 1] = static_cast<uint8_t>(y * 19);
				src[i + 2] = static_cast<uint8_t>((x + y) * 7);
				src[i + 3] = 255u;
			}
		}
		const std::string tmp_png = "dg4_roundtrip_test.png";
		EXPECT_TRUE(WritePngFile(tmp_png, kW, kH, src, &err));
		ImageRgba8 decoded;
		EXPECT_TRUE(LoadPngFile(tmp_png, decoded, &err));
		EXPECT_TRUE(decoded.width == kW && decoded.height == kH);
		EXPECT_TRUE(decoded.pixels == src);
		std::remove(tmp_png.c_str());
	}
}

} // namespace dg4_test
