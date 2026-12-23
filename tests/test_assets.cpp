#include "test_harness.hpp"

#include "assets/obj_loader.hpp"
#include "assets/png_decoder.hpp"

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
	std::cout << "  Decoded 16 PNGs (50x50 RGBA) + GasStation.obj (" << gas_station.triangles.size() << " tris)\n";
}

} // namespace dg4_test
