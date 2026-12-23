#include "world/particles/particle_systems.hpp"

#include "core/constants.hpp"

#include <cmath>

namespace dg4 {

GravelSystem::GravelSystem() {
	unit_cube_ = MakeCubeTriangles(Vec3d(1.0, 1.0, 1.0), 0);
}

void GravelSystem::RegisterMaterials(RenderScene& scene) {
	Material mtl;
	mtl.diffuse = Vec3f(0.6f, 0.6f, 0.4f);
	mtl.ambient = mtl.diffuse * 0.5f;
	mtl.specular = Vec3f(0.0f);
	mtl.alpha = 1.0f;
	material_id_ = scene.RegisterMaterial("gravel", mtl);
}

void GravelSystem::Spawn(const Vec3d& position, const Vec3d& velocity, Rng& rng) {
	GravelParticle p;
	p.rb.position = position;
	p.rb.velocity = velocity;
	p.rb.mass = 1.0;
	const double s = 0.1 + 0.2 * rng.NextDouble();
	p.half_extents = Vec3d(1.0, 0.5, 0.7) * s;
	p.theta_x = rng.NextDouble() * constants::kTwoPi;
	p.theta_y = rng.NextDouble() * constants::kTwoPi;
	p.theta_z = rng.NextDouble() * constants::kTwoPi;
	p.omega_x = (rng.NextDouble() * 2.0 - 1.0) * constants::kTwoPi;
	p.omega_y = (rng.NextDouble() * 2.0 - 1.0) * constants::kTwoPi;
	p.omega_z = (rng.NextDouble() * 2.0 - 1.0) * constants::kTwoPi;
	particles_.push_back(p);
}

void GravelSystem::ResetForces() {
	for (auto& p : particles_) p.rb.ResetForces();
}

void GravelSystem::ComputeForces() {
	for (auto& p : particles_) {
		p.rb.force = Vec3d(0.0, -constants::kGravity * p.rb.mass, 0.0);
	}
}

void GravelSystem::UpdateVelocity(double secs) {
	for (auto& p : particles_) p.rb.UpdateVelocity(secs);
}

void GravelSystem::UpdatePosition(double secs, const XYBounds& visible_bounds) {
	for (size_t i = 0; i < particles_.size(); ) {
		GravelParticle& p = particles_[i];
		p.rb.UpdatePosition(secs);
		if (p.rb.position.x < visible_bounds.x_min || p.rb.position.x > visible_bounds.x_max ||
		    p.rb.position.y < visible_bounds.y_min || p.rb.position.y > visible_bounds.y_max) {
			particles_[i] = particles_.back();
			particles_.pop_back();
			continue;
		}
		p.theta_x = std::fmod(p.theta_x + p.omega_x * secs, constants::kTwoPi);
		p.theta_y = std::fmod(p.theta_y + p.omega_y * secs, constants::kTwoPi);
		p.theta_z = std::fmod(p.theta_z + p.omega_z * secs, constants::kTwoPi);
		++i;
	}
}

void GravelSystem::EmitTriangles(std::vector<Triangle>& dst) const {
	for (const auto& p : particles_) {
		const Mat4d xform =
			Translate(p.rb.position) *
			Rotate(Vec3d(1.0, 0.0, 0.0), p.theta_x) *
			Rotate(Vec3d(0.0, 1.0, 0.0), p.theta_y) *
			Rotate(Vec3d(0.0, 0.0, 1.0), p.theta_z) *
			Scale(p.half_extents);
		EmitTransformedTriangles(dst, unit_cube_, xform, material_id_, 1.0f);
	}
}

// ============================================================================

FumeSystem::FumeSystem() {
	// Genuine 3D regular tetrahedron (4 outward CCW-wound triangles, visible and lit from all angles)
	const double k = 1.0 / std::sqrt(3.0);
	const Vec3d v0( k,  k,  k);
	const Vec3d v1( k, -k, -k);
	const Vec3d v2(-k,  k, -k);
	const Vec3d v3(-k, -k,  k);
	unit_tetrahedron_ = {
		Triangle(v0, v1, v2, 0),
		Triangle(v0, v3, v1, 0),
		Triangle(v0, v2, v3, 0),
		Triangle(v1, v3, v2, 0),
	};
}

void FumeSystem::RegisterMaterials(RenderScene& scene) {
	// Single shared material; per-particle continuous fading is carried in Triangle::alpha_scale
	Material mtl;
	mtl.ambient = Vec3f(0.5f);
	mtl.diffuse = Vec3f(1.0f);
	mtl.specular = Vec3f(0.0f);
	mtl.alpha = 1.0f;
	material_id_ = scene.RegisterMaterial("fume", mtl);
}

void FumeSystem::Spawn(const FumeSpawnEvent& ev, Rng& rng) {
	FumeParticle p;
	p.origin = ev.position;
	p.velocity = ev.velocity;
	p.initial_radius = ev.initial_radius;
	p.final_radius = ev.final_radius;
	p.initial_alpha = ev.initial_alpha;
	p.duration = std::max(ev.duration, 1e-3);
	p.elapsed = 0.0;
	p.theta_z = rng.NextDouble() * constants::kTwoPi;
	p.theta_x = rng.NextDouble() * constants::kTwoPi;
	p.omega_z = (rng.NextDouble() - 0.5) * constants::kTwoPi;
	p.omega_x = (rng.NextDouble() - 0.5) * constants::kTwoPi;
	particles_.push_back(p);
}

void FumeSystem::UpdatePosition(double secs) {
	for (size_t i = 0; i < particles_.size(); ) {
		FumeParticle& p = particles_[i];
		p.elapsed += secs;
		if (p.elapsed >= p.duration) {
			particles_[i] = particles_.back();
			particles_.pop_back();
			continue;
		}
		p.theta_z = std::fmod(p.theta_z + p.omega_z * secs, constants::kTwoPi);
		p.theta_x = std::fmod(p.theta_x + p.omega_x * secs, constants::kTwoPi);
		++i;
	}
}

void FumeSystem::EmitTriangles(std::vector<Triangle>& dst) const {
	for (const auto& p : particles_) {
		const double r = Clamp(p.elapsed / p.duration, 0.0, 1.0);
		const double radius = p.initial_radius * (1.0 - r) + p.final_radius * r;
		const float alpha = static_cast<float>(p.initial_alpha * (1.0 - r));
		if (alpha <= 0.01f) continue;

		const Mat4d xform =
			Translate(p.origin + p.velocity * p.elapsed) *
			Rotate(Vec3d(0.0, 0.0, 1.0), p.theta_z) *
			Rotate(Vec3d(1.0, 0.0, 0.0), p.theta_x) *
			Scale(Vec3d(radius));
		EmitTransformedTriangles(dst, unit_tetrahedron_, xform, material_id_, alpha);
	}
}

} // namespace dg4
