cmake_minimum_required(VERSION 3.20)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" DG4_VERSION_RAW)
string(STRIP "${DG4_VERSION_RAW}" DG4_VERSION_STRING)
string(REGEX REPLACE "[-+].*$" "" DG4_VERSION_CORE "${DG4_VERSION_STRING}")

project(DiggingGame4 VERSION ${DG4_VERSION_CORE} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Shared include root
set(DG4_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src")

# ---------------------------------------------------------------------------
# 1. dg4_core — Zero-dependency math, AABB, RNG, PNG decoder, OBJ loader, meshes
# ---------------------------------------------------------------------------
add_library(dg4_core STATIC
	src/core/log.cpp
	src/core/version.cpp
	src/assets/png_decoder.cpp
	src/assets/png_encoder.cpp
	src/assets/obj_loader.cpp
	src/assets/mesh_primitives.cpp
)
target_include_directories(dg4_core PUBLIC "${DG4_SRC_DIR}")
target_compile_definitions(dg4_core PUBLIC DG4_VERSION_STRING="${DG4_VERSION_STRING}")

# ---------------------------------------------------------------------------
# 2. dg4_render_cpu — Headless BVH4/SBVH builder & RenderScene (no GL deps)
# ---------------------------------------------------------------------------
add_library(dg4_render_cpu STATIC
	src/render/bvh_builder.cpp
	src/render/camera_controller.cpp
	src/render/cpu_raytracer.cpp
	src/render/hud_overlay.cpp
	src/render/render_scene.cpp
	src/render/sky_model.cpp
	src/render/video_recorder.cpp
)
target_link_libraries(dg4_render_cpu PUBLIC dg4_core)

# ---------------------------------------------------------------------------
# 3. dg4_sim — Precision adaptive physics, chunked terrain, 3D pod & particles
# ---------------------------------------------------------------------------
add_library(dg4_sim STATIC
	src/physics/collision2d.cpp
	src/physics/rigid_body.cpp
	src/physics/rigid_body_3d.cpp
	src/world/terrain/world_generator.cpp
	src/world/terrain/world_grid.cpp
	src/world/terrain/far_landscape_mesh.cpp
	src/world/particles/particle_systems.cpp
	src/world/props/guard_rail_system.cpp
	src/world/props/traffic_cone_system.cpp
	src/world/pod/pod_propeller.cpp
	src/world/pod/pod_drill.cpp
	src/world/pod/pod_tracks.cpp
	src/world/pod/pod_livery.cpp
	src/world/pod/pod.cpp
	src/world/world.cpp
)
target_link_libraries(dg4_sim PUBLIC dg4_render_cpu)

# ---------------------------------------------------------------------------
# 4. dg4_platform — Native OS window & OpenGL 4.3 context (Win32/WGL or X11/GLX)
# ---------------------------------------------------------------------------
if(WIN32)
	add_library(dg4_platform STATIC src/platform/window_win32.cpp)
	target_link_libraries(dg4_platform PUBLIC dg4_core opengl32 gdi32 user32)
elseif(UNIX AND NOT APPLE)
	add_library(dg4_platform STATIC src/platform/window_x11.cpp)
	target_link_libraries(dg4_platform PUBLIC dg4_core GL X11 dl pthread)
endif()

# ---------------------------------------------------------------------------
# 5. dg4_render_gl — OpenGL 4.3 Compute Shader Ray Tracer
# ---------------------------------------------------------------------------
add_library(dg4_render_gl STATIC
	src/render/gl_loader.cpp
	src/render/shader.cpp
	src/render/raytracer_renderer.cpp
)
target_link_libraries(dg4_render_gl PUBLIC dg4_render_cpu dg4_platform)

# ---------------------------------------------------------------------------
# 6. dg4_scenarios — Headless physics test scenarios & 3D debug overlay
# ---------------------------------------------------------------------------
add_library(dg4_scenarios STATIC
	src/apps/physics_visualizer/scenarios/debug_overlay.cpp
	src/apps/physics_visualizer/scenarios/scenario_runner.cpp
	src/apps/physics_visualizer/scenarios/cases/01_drop_settle.cpp
	src/apps/physics_visualizer/scenarios/cases/02_tilted_recovery.cpp
	src/apps/physics_visualizer/scenarios/cases/03_track_drive.cpp
	src/apps/physics_visualizer/scenarios/cases/04_seam_dig.cpp
	src/apps/physics_visualizer/scenarios/cases/05_horizontal_dig.cpp
	src/apps/physics_visualizer/scenarios/cases/06_hover_slalom.cpp
	src/apps/physics_visualizer/scenarios/cases/07_wall_impact.cpp
	src/apps/physics_visualizer/scenarios/cases/08_particle_chamber.cpp
	src/apps/physics_visualizer/scenarios/cases/09_corner_edge_poke.cpp
	src/apps/physics_visualizer/scenarios/cases/10_gear_corner_step.cpp
	src/apps/physics_visualizer/scenarios/cases/11_spinning_ricochet.cpp
	src/apps/physics_visualizer/scenarios/cases/12_hypersonic_impact.cpp
	src/apps/physics_visualizer/scenarios/cases/13_high_speed_gap_jump.cpp
	src/apps/physics_visualizer/scenarios/cases/14_high_speed_drop.cpp
	src/apps/physics_visualizer/scenarios/cases/15_high_speed_corner_drop.cpp
	src/apps/physics_visualizer/scenarios/cases/16_diagonal_ceiling_impact.cpp
	src/apps/physics_visualizer/scenarios/cases/17_upward_corner_wedge.cpp
	src/apps/physics_visualizer/scenarios/cases/18_ceiling_slide_steer.cpp
)
target_link_libraries(dg4_scenarios PUBLIC dg4_sim)

# ---------------------------------------------------------------------------
# 7. dg4_viewer_core — Headless 3D asset catalog, studio & verification scenarios
# ---------------------------------------------------------------------------
add_library(dg4_viewer_core STATIC
	src/apps/asset_viewer/asset_catalog.cpp
	src/apps/asset_viewer/verification_scenarios.cpp
	src/apps/asset_viewer/studio_scene.cpp
)
target_link_libraries(dg4_viewer_core PUBLIC dg4_sim)

# ---------------------------------------------------------------------------
# Compiler warnings
# ---------------------------------------------------------------------------
foreach(tgt dg4_core dg4_render_cpu dg4_sim dg4_scenarios dg4_viewer_core dg4_platform dg4_render_gl)
	if(MSVC)
		target_compile_options(${tgt} PRIVATE /W4 /MP)
	else()
		target_compile_options(${tgt} PRIVATE -Wall -Wextra -Wpedantic)
	endif()
endforeach()

# ---------------------------------------------------------------------------
# Executable 1: digging_game
# ---------------------------------------------------------------------------
add_executable(digging_game
	src/apps/digging_game/game_app.cpp
	src/apps/digging_game/main.cpp
)
target_link_libraries(digging_game PRIVATE dg4_sim dg4_render_gl)
if(MSVC)
	target_compile_options(digging_game PRIVATE /W4 /MP)
	set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT digging_game)
	set_target_properties(digging_game PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
else()
	target_compile_options(digging_game PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ---------------------------------------------------------------------------
# Executable 2: physics_visualizer (3D interactive + --headless scenario runner)
# ---------------------------------------------------------------------------
add_executable(physics_visualizer
	src/apps/physics_visualizer/visualizer_cli.cpp
	src/apps/physics_visualizer/visualizer_app.cpp
	src/apps/physics_visualizer/main.cpp
)
target_link_libraries(physics_visualizer PRIVATE dg4_scenarios dg4_render_gl)
if(MSVC)
	target_compile_options(physics_visualizer PRIVATE /W4 /MP)
	set_target_properties(physics_visualizer PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
else()
	target_compile_options(physics_visualizer PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ---------------------------------------------------------------------------
# Executable 3: asset_viewer (3D ray-traced asset viewer + --headless check)
# ---------------------------------------------------------------------------
add_executable(asset_viewer
	src/apps/asset_viewer/viewer_app.cpp
	src/apps/asset_viewer/main.cpp
)
target_link_libraries(asset_viewer PRIVATE dg4_viewer_core dg4_render_gl)
if(MSVC)
	target_compile_options(asset_viewer PRIVATE /W4 /MP)
	set_target_properties(asset_viewer PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
else()
	target_compile_options(asset_viewer PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ---------------------------------------------------------------------------
# Executable 4: dg4_agent (headless NDJSON agent interface & MP4 storyboard recorder)
# ---------------------------------------------------------------------------
add_executable(dg4_agent
	src/apps/demo_recorder/agent_session.cpp
	src/apps/demo_recorder/main.cpp
)
target_link_libraries(dg4_agent PRIVATE dg4_viewer_core dg4_scenarios dg4_sim dg4_render_cpu dg4_core)
if(MSVC)
	target_compile_options(dg4_agent PRIVATE /W4 /MP)
	set_target_properties(dg4_agent PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
else()
	target_compile_options(dg4_agent PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ---------------------------------------------------------------------------
# Executable 5: dg4_tests (headless — zero GL/window dependencies)
# ---------------------------------------------------------------------------
add_executable(dg4_tests
	src/apps/demo_recorder/agent_session.cpp
	tests/test_core_math.cpp
	tests/test_version.cpp
	tests/test_collision2d.cpp
	tests/test_assets.cpp
	tests/test_render.cpp
	tests/test_pod_and_world.cpp
	tests/test_world_gen.cpp
	tests/test_scenarios.cpp
	tests/test_perf_budget.cpp
	tests/test_demo_recorder.cpp
	tests/test_traffic_cones.cpp
	tests/test_guard_rails.cpp
	tests/test_main.cpp
)
target_link_libraries(dg4_tests PRIVATE dg4_viewer_core dg4_scenarios dg4_sim dg4_render_cpu dg4_core)
if(MSVC)
	target_compile_options(dg4_tests PRIVATE /W4 /MP)
else()
	target_compile_options(dg4_tests PRIVATE -Wall -Wextra -Wpedantic)
endif()

enable_testing()
add_test(NAME dg4_headless_tests COMMAND dg4_tests WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME dg4_asset_viewer_headless COMMAND asset_viewer --headless WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_FOUND)
	add_custom_target(changelog
		COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate_changelog.py"
			--output "${CMAKE_BINARY_DIR}/CHANGELOG.md"
		WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
		COMMENT "Generating integrated CHANGELOG.md from docs/versions/*/CHANGELOG.md"
	)
endif()
