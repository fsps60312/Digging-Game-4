#pragma once

#include "assets/mesh_primitives.hpp"
#include "core/events.hpp"
#include "core/math.hpp"
#include "core/rng.hpp"
#include "physics/rigid_body.hpp"
#include "render/render_scene.hpp"
#include "world/terrain/world_grid.hpp"

#include <cstdint>
#include <vector>

namespace dg4 {

// Genuine 3D tumbling gravel polyhedra pooled contiguously (zero per-particle heap churn).
class GravelSystem {
public:
	GravelSystem();

	void RegisterMaterials(RenderScene& scene);
	void Spawn(const Vec3d& position, const Vec3d& velocity, Rng& rng);
	void Clear() { particles_.clear(); }

	void ResetForces();
	void ComputeForces();
	void UpdateVelocity(double secs);
	void UpdatePosition(double secs, const XYBounds& visible_bounds);

	void EmitTriangles(std::vector<Triangle>& dst) const;
	size_t Count() const { return particles_.size(); }

private:
	struct GravelParticle {
		RigidBody rb;
		Vec3d half_extents;
		double theta_x = 0.0, theta_y = 0.0, theta_z = 0.0;
		double omega_x = 0.0, omega_y = 0.0, omega_z = 0.0;
	};

	std::vector<GravelParticle> particles_;
	std::vector<Triangle> unit_cube_;
	int32_t material_id_ = 0;
};

// Genuine 3D translucent ray-traced fume puffs (spinning 3D tetrahedra with continuous
// per-instance alpha_scale — zero per-frame material allocation or 2D billboard hacks).
class FumeSystem {
public:
	FumeSystem();

	void RegisterMaterials(RenderScene& scene);
	void Spawn(const FumeSpawnEvent& ev, Rng& rng);
	void Clear() { particles_.clear(); }

	void UpdatePosition(double secs);

	void EmitTriangles(std::vector<Triangle>& dst) const;
	size_t Count() const { return particles_.size(); }

private:
	struct FumeParticle {
		Vec3d origin;
		Vec3d velocity;
		double initial_radius = 0.1;
		double final_radius = 1.5;
		double initial_alpha = 0.1;
		double duration = 3.0;
		double elapsed = 0.0;
		double theta_z = 0.0;
		double theta_x = 0.0;
		double omega_z = 0.0;
		double omega_x = 0.0;
	};

	std::vector<FumeParticle> particles_;
	std::vector<Triangle> unit_tetrahedron_;
	int32_t material_id_ = 0;
};

} // namespace dg4
