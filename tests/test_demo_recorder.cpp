#include "test_harness.hpp"

#include "apps/demo_recorder/agent_session.hpp"
#include "render/hud_overlay.hpp"
#include "render/video_recorder.hpp"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace dg4_test {

void TestDemoRecorderAndAgent() {
	std::cout << "[TEST] VideoRecorder (PNG seq), HudOverlay Compositing & dg4_agent NDJSON...\n";
	using namespace dg4;
	namespace fs = std::filesystem;

	const fs::path tmp_dir = fs::temp_directory_path() / "dg4_test_demo_recorder";
	std::error_code ec;
	fs::remove_all(tmp_dir, ec);

	// 1. VideoRecorder PNG-sequence mode + CompositeHudOverlay
	{
		const fs::path seq_dir = tmp_dir / "seq";
		VideoRecorderOptions opts;
		opts.frames_dir = seq_dir.string();
		opts.width = 160;
		opts.height = 90;
		opts.fps = 24;

		VideoRecorder rec;
		std::string err;
		EXPECT_TRUE(rec.Open(opts, &err));
		EXPECT_TRUE(rec.IsOpen());

		HudOverlay hud;
		hud.SetText("# Demo Banner\n* line 2");
		EXPECT_TRUE(!hud.Empty());

		std::vector<uint8_t> rgba(160u * 90u * 4u, 20u);
		for (size_t i = 3; i < rgba.size(); i += 4) rgba[i] = 255u;
		CompositeHudOverlay(rgba, 160, 90, hud, 4, 4);
		// Verify composited region modified pixel RGB
		bool modified = false;
		for (size_t y = 4; y < 20 && !modified; ++y) {
			for (size_t x = 4; x < 40; ++x) {
				if (rgba[(y * 160u + x) * 4u] != 20u) { modified = true; break; }
			}
		}
		EXPECT_TRUE(modified);

		EXPECT_TRUE(rec.WriteFrame(rgba, &err));
		EXPECT_TRUE(rec.WriteFrame(rgba, &err));
		EXPECT_TRUE(rec.Close(&err));
		EXPECT_TRUE(rec.FrameCount() == 2);
		EXPECT_TRUE(fs::is_regular_file(seq_dir / "frame_000001.png"));
		EXPECT_TRUE(fs::is_regular_file(seq_dir / "frame_000002.png"));

		// Verify PNG magic signature
		std::ifstream ifs(seq_dir / "frame_000001.png", std::ios::binary);
		unsigned char magic[8]{};
		ifs.read(reinterpret_cast<char*>(magic), 8);
		EXPECT_TRUE(magic[0] == 0x89 && magic[1] == 'P' && magic[2] == 'N' && magic[3] == 'G');
	}

	// 2. AgentSession NDJSON across all 3 modes (game, physics, asset)
	{
		AgentSession session("assets");
		auto send = [&](const std::string& cmd, bool expect_ok = true) -> std::string {
			const std::string r = session.HandleCommand(cmd);
			const bool ok = r.find("\"ok\":true") != std::string::npos;
			if (ok != expect_ok) {
				std::cerr << "[FAIL] cmd=" << cmd << " resp=" << r << "\n";
			}
			EXPECT_TRUE(ok == expect_ok);
			return r;
		};

		send("{\"cmd\":\"invalid\"", false);
		send("{\"cmd\":\"unknown_xyz\"}", false);

		// Game mode
		const std::string r_init = send("{\"cmd\":\"init\",\"mode\":\"game\",\"width\":128,\"height\":72,\"fps\":24,\"time\":15.0,\"livery\":1}");
		EXPECT_TRUE(r_init.find("\"mode\":\"game\"") != std::string::npos);
		send("{\"cmd\":\"set_time\",\"hours\":17.5,\"paused\":true}");
		send("{\"cmd\":\"set_livery\",\"index\":2}");
		send("{\"cmd\":\"set_camera\",\"mode\":\"fixed\",\"pos\":[3,-15,42],\"look_at\":[3,-17,0],\"fov_deg\":60}");
		send("{\"cmd\":\"trigger_sky_event\",\"kind\":\"fireworks\",\"anchor_x\":3}");
		send("{\"cmd\":\"caption\",\"text\":\"# Game Test\\n* v0.8.0\",\"position\":\"top\"}");

		const fs::path agent_seq = tmp_dir / "agent_seq";
		send("{\"cmd\":\"record_start\",\"frames_dir\":\"" + agent_seq.string() + "\",\"width\":128,\"height\":72,\"fps\":24}");
		const std::string r_step = send("{\"cmd\":\"step\",\"frames\":2,\"right\":true,\"record\":true}");
		EXPECT_TRUE(r_step.find("\"recorded_frames\":2") != std::string::npos);
		EXPECT_TRUE(r_step.find("\"pod\":") != std::string::npos);

		const fs::path snap = tmp_dir / "snap.png";
		send("{\"cmd\":\"snapshot\",\"path\":\"" + snap.string() + "\"}");
		EXPECT_TRUE(fs::is_regular_file(snap));

		// Physics mode
		const std::string r_phys = send("{\"cmd\":\"load_scenario\",\"slug\":\"high-speed-gap-jump\",\"debug_overlay\":true}");
		EXPECT_TRUE(r_phys.find("\"mode\":\"physics\"") != std::string::npos);
		const std::string r_pstep = send("{\"cmd\":\"step\",\"frames\":1,\"scripted\":true,\"record\":true}");
		EXPECT_TRUE(r_pstep.find("\"recorded_frames\":3") != std::string::npos);

		// Asset mode
		const std::string r_asset = send("{\"cmd\":\"load_asset\",\"slug\":\"pod\",\"livery\":0}");
		EXPECT_TRUE(r_asset.find("\"mode\":\"asset\"") != std::string::npos);
		const std::string r_astep = send("{\"cmd\":\"step\",\"frames\":1,\"orbit_deg_per_sec\":90,\"record\":true}");
		EXPECT_TRUE(r_astep.find("\"recorded_frames\":4") != std::string::npos);

		const std::string r_stop = send("{\"cmd\":\"record_stop\"}");
		EXPECT_TRUE(r_stop.find("\"frames\":4") != std::string::npos);
		EXPECT_TRUE(fs::is_regular_file(agent_seq / "frame_000004.png"));

		bool quit = false;
		const std::string r_quit = session.HandleCommand("{\"cmd\":\"quit\"}", &quit);
		EXPECT_TRUE(quit && r_quit.find("\"quit\":true") != std::string::npos);
	}

	fs::remove_all(tmp_dir, ec);
}

} // namespace dg4_test
