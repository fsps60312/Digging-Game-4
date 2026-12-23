#pragma once

#include <cstdint>

namespace dg4 {

// Pure semantic controls consumed by Pod physics (decoupled from OS keys / GLFW / AI).
struct PodControlInput {
	bool thrust = false; // W: fly / propeller thrust
	bool brake = false;  // S: brake / dig down
	bool left = false;   // A: drive / tilt / dig left
	bool right = false;  // D: drive / tilt / dig right
};

// Upgradeable physical & gameplay parameters (defaults match CSRT's exact tuning).
struct PodStats {
	double body_mass = 0.8;
	double body_radius = 1.5;

	double propeller_friction = 1.0;
	double propeller_max_power = 50.0;
	double propeller_max_torque = 20.0;
	double propeller_folding_time = 0.5;

	double dig_speed = 1.0; // blocks per second
	double track_drive_accel = 25.0;
	double track_brake_decel = 50.0;
	double track_coast_decel = 10.0;
};

enum class PodLivery : uint8_t {
	DeepEarthAmber = 0, // Industrial Amber & Gunmetal mining rig (signature default)
	CobaltVanguard = 1, // Aerospace Cobalt, Arctic White & Orange trim
	CrimsonRescue  = 2, // Signal Red, Cream White & Charcoal rescue rig
	Count
};

struct PodMaterialIds {
	int32_t body_side_pos = 0;
	int32_t body_side_neg = 0;
	int32_t body_roof = 0;
	int32_t chassis = 0;
	int32_t headlight_housing = 0;
	int32_t headlight_reflector = 0;
	int32_t propeller_blade = 0;
	int32_t propeller_pole = 0;
	int32_t drill_blade = 0;
	int32_t drill_support = 0;
	int32_t track_gear = 0;
	int32_t track_tooth = 0;
};

} // namespace dg4
