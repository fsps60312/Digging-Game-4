DG4_VERSION := $(shell tr -d '\r\n ' < VERSION)
CXX         ?= g++
CXXFLAGS    ?= -std=c++23 -O2 -Wall -Wextra -Wpedantic -MMD -MP -Isrc -DDG4_VERSION_STRING=\"$(DG4_VERSION)\"
LDFLAGS     ?= -lGL -lX11 -ldl -lpthread

BUILD_DIR := build/make

CORE_SRCS := \
	src/core/log.cpp \
	src/core/version.cpp \
	src/assets/png_decoder.cpp \
	src/assets/png_encoder.cpp \
	src/assets/obj_loader.cpp \
	src/assets/mesh_primitives.cpp

RENDER_CPU_SRCS := \
	src/render/bvh_builder.cpp \
	src/render/camera_controller.cpp \
	src/render/cpu_raytracer.cpp \
	src/render/hud_overlay.cpp \
	src/render/render_scene.cpp \
	src/render/sky_model.cpp \
	src/render/video_recorder.cpp

SIM_SRCS := \
	src/physics/collision2d.cpp \
	src/physics/rigid_body.cpp \
	src/physics/rigid_body_3d.cpp \
	src/world/terrain/world_generator.cpp \
	src/world/terrain/world_grid.cpp \
	src/world/terrain/far_landscape_mesh.cpp \
	src/world/particles/particle_systems.cpp \
	src/world/props/guard_rail_system.cpp \
	src/world/props/traffic_cone_system.cpp \
	src/world/pod/pod_propeller.cpp \
	src/world/pod/pod_drill.cpp \
	src/world/pod/pod_tracks.cpp \
	src/world/pod/pod_livery.cpp \
	src/world/pod/pod.cpp \
	src/world/world.cpp

SCENARIO_SRCS := \
	src/apps/physics_visualizer/scenarios/debug_overlay.cpp \
	src/apps/physics_visualizer/scenarios/scenario_runner.cpp \
	src/apps/physics_visualizer/scenarios/cases/01_drop_settle.cpp \
	src/apps/physics_visualizer/scenarios/cases/02_tilted_recovery.cpp \
	src/apps/physics_visualizer/scenarios/cases/03_track_drive.cpp \
	src/apps/physics_visualizer/scenarios/cases/04_seam_dig.cpp \
	src/apps/physics_visualizer/scenarios/cases/05_horizontal_dig.cpp \
	src/apps/physics_visualizer/scenarios/cases/06_hover_slalom.cpp \
	src/apps/physics_visualizer/scenarios/cases/07_wall_impact.cpp \
	src/apps/physics_visualizer/scenarios/cases/08_particle_chamber.cpp \
	src/apps/physics_visualizer/scenarios/cases/09_corner_edge_poke.cpp \
	src/apps/physics_visualizer/scenarios/cases/10_gear_corner_step.cpp \
	src/apps/physics_visualizer/scenarios/cases/11_spinning_ricochet.cpp \
	src/apps/physics_visualizer/scenarios/cases/12_hypersonic_impact.cpp \
	src/apps/physics_visualizer/scenarios/cases/13_high_speed_gap_jump.cpp \
	src/apps/physics_visualizer/scenarios/cases/14_high_speed_drop.cpp \
	src/apps/physics_visualizer/scenarios/cases/15_high_speed_corner_drop.cpp \
	src/apps/physics_visualizer/scenarios/cases/16_diagonal_ceiling_impact.cpp \
	src/apps/physics_visualizer/scenarios/cases/17_upward_corner_wedge.cpp \
	src/apps/physics_visualizer/scenarios/cases/18_ceiling_slide_steer.cpp

PLATFORM_SRCS := \
	src/platform/window_x11.cpp

RENDER_GL_SRCS := \
	src/render/gl_loader.cpp \
	src/render/shader.cpp \
	src/render/raytracer_renderer.cpp

VIEWER_CORE_SRCS := \
	src/apps/asset_viewer/asset_catalog.cpp \
	src/apps/asset_viewer/verification_scenarios.cpp \
	src/apps/asset_viewer/studio_scene.cpp

AGENT_SRCS := \
	src/apps/demo_recorder/agent_session.cpp \
	src/apps/demo_recorder/main.cpp

GAME_SRCS := \
	src/apps/digging_game/game_app.cpp \
	src/apps/digging_game/main.cpp

VIS_SRCS := \
	src/apps/physics_visualizer/visualizer_cli.cpp \
	src/apps/physics_visualizer/visualizer_app.cpp \
	src/apps/physics_visualizer/main.cpp

VIEWER_SRCS := \
	src/apps/asset_viewer/viewer_app.cpp \
	src/apps/asset_viewer/main.cpp

TEST_SRCS := \
	tests/test_core_math.cpp \
	tests/test_version.cpp \
	tests/test_collision2d.cpp \
	tests/test_assets.cpp \
	tests/test_render.cpp \
	tests/test_pod_and_world.cpp \
	tests/test_world_gen.cpp \
	tests/test_scenarios.cpp \
	tests/test_perf_budget.cpp \
	tests/test_demo_recorder.cpp \
	tests/test_traffic_cones.cpp \
	tests/test_guard_rails.cpp \
	tests/test_main.cpp

CORE_OBJS       := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(CORE_SRCS))
RENDER_CPU_OBJS := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(RENDER_CPU_SRCS))
SIM_OBJS        := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(SIM_SRCS))
SCENARIO_OBJS   := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(SCENARIO_SRCS))
VIEWER_CORE_OBJS:= $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(VIEWER_CORE_SRCS))
PLATFORM_OBJS   := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(PLATFORM_SRCS))
RENDER_GL_OBJS  := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(RENDER_GL_SRCS))
GAME_OBJS       := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(GAME_SRCS))
VIS_OBJS        := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(VIS_SRCS))
VIEWER_OBJS     := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(VIEWER_SRCS))
AGENT_OBJS      := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(AGENT_SRCS))
TEST_OBJS       := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(TEST_SRCS))

.PHONY: all test wasm docs changelog clean

all: $(BUILD_DIR)/digging_game $(BUILD_DIR)/physics_visualizer $(BUILD_DIR)/asset_viewer $(BUILD_DIR)/dg4_agent $(BUILD_DIR)/dg4_tests

docs:
	python3 -B tools/build_docs.py

changelog:
	python3 -B tools/generate_changelog.py --output $(BUILD_DIR)/CHANGELOG.md

$(BUILD_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/libdg4_core.a: $(CORE_OBJS)
	ar rcs $@ $^

$(BUILD_DIR)/libdg4_render_cpu.a: $(RENDER_CPU_OBJS)
	ar rcs $@ $^

$(BUILD_DIR)/libdg4_sim.a: $(SIM_OBJS)
	ar rcs $@ $^

$(BUILD_DIR)/libdg4_scenarios.a: $(SCENARIO_OBJS)
	ar rcs $@ $^

$(BUILD_DIR)/libdg4_viewer_core.a: $(VIEWER_CORE_OBJS)
	ar rcs $@ $^

$(BUILD_DIR)/libdg4_platform.a: $(PLATFORM_OBJS)
	ar rcs $@ $^

$(BUILD_DIR)/libdg4_render_gl.a: $(RENDER_GL_OBJS)
	ar rcs $@ $^

$(BUILD_DIR)/digging_game: $(GAME_OBJS) \
	$(BUILD_DIR)/libdg4_sim.a \
	$(BUILD_DIR)/libdg4_render_gl.a \
	$(BUILD_DIR)/libdg4_platform.a \
	$(BUILD_DIR)/libdg4_render_cpu.a \
	$(BUILD_DIR)/libdg4_core.a
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(BUILD_DIR)/physics_visualizer: $(VIS_OBJS) \
	$(BUILD_DIR)/libdg4_scenarios.a \
	$(BUILD_DIR)/libdg4_sim.a \
	$(BUILD_DIR)/libdg4_render_gl.a \
	$(BUILD_DIR)/libdg4_platform.a \
	$(BUILD_DIR)/libdg4_render_cpu.a \
	$(BUILD_DIR)/libdg4_core.a
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(BUILD_DIR)/asset_viewer: $(VIEWER_OBJS) \
	$(BUILD_DIR)/libdg4_viewer_core.a \
	$(BUILD_DIR)/libdg4_sim.a \
	$(BUILD_DIR)/libdg4_render_gl.a \
	$(BUILD_DIR)/libdg4_platform.a \
	$(BUILD_DIR)/libdg4_render_cpu.a \
	$(BUILD_DIR)/libdg4_core.a
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(BUILD_DIR)/dg4_agent: $(AGENT_OBJS) \
	$(BUILD_DIR)/libdg4_viewer_core.a \
	$(BUILD_DIR)/libdg4_scenarios.a \
	$(BUILD_DIR)/libdg4_sim.a \
	$(BUILD_DIR)/libdg4_render_cpu.a \
	$(BUILD_DIR)/libdg4_core.a
	$(CXX) $(CXXFLAGS) -o $@ $^ -lpthread

$(BUILD_DIR)/dg4_tests: $(TEST_OBJS) $(BUILD_DIR)/src/apps/demo_recorder/agent_session.o \
	$(BUILD_DIR)/libdg4_viewer_core.a \
	$(BUILD_DIR)/libdg4_scenarios.a \
	$(BUILD_DIR)/libdg4_sim.a \
	$(BUILD_DIR)/libdg4_render_cpu.a \
	$(BUILD_DIR)/libdg4_core.a
	$(CXX) $(CXXFLAGS) -o $@ $^

test: $(BUILD_DIR)/dg4_tests $(BUILD_DIR)/asset_viewer
	./$(BUILD_DIR)/dg4_tests
	./$(BUILD_DIR)/asset_viewer --headless

WASI_CXX ?= $(HOME)/.local/wasi-sdk/bin/clang++
WASM_SRCS := \
	src/core/log.cpp \
	src/core/version.cpp \
	src/assets/obj_loader.cpp \
	src/assets/mesh_primitives.cpp \
	src/assets/png_decoder.cpp \
	src/render/bvh_builder.cpp \
	src/render/render_scene.cpp \
	src/render/sky_model.cpp \
	src/render/camera_controller.cpp \
	$(SIM_SRCS) \
	src/apps/web_wasm/wasm_bridge.cpp

wasm: build/wasm/dg4_engine.wasm

build/wasm/dg4_engine.wasm: $(WASM_SRCS)
	@mkdir -p build/wasm
	$(WASI_CXX) --target=wasm32-wasi -std=c++23 -O2 -fno-exceptions -fno-rtti -flto \
		-mexec-model=reactor -Isrc -DDG4_VERSION_STRING=\"$(DG4_VERSION)\" \
		-Wl,--gc-sections -Wl,--strip-all $(WASM_SRCS) -o $@

clean:
	rm -rf $(BUILD_DIR)

ALL_DEPS := $(patsubst %.o,%.d,$(CORE_OBJS) $(RENDER_CPU_OBJS) $(SIM_OBJS) $(SCENARIO_OBJS) $(VIEWER_CORE_OBJS) $(PLATFORM_OBJS) $(RENDER_GL_OBJS) $(GAME_OBJS) $(VIS_OBJS) $(VIEWER_OBJS) $(AGENT_OBJS) $(TEST_OBJS))
-include $(ALL_DEPS)
