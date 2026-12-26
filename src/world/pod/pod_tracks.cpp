#include "world/pod/pod_tracks.hpp"

#include "core/constants.hpp"
#include "physics/collision2d.hpp"

#include <algorithm>
#include <cmath>

namespace dg4 {

namespace {

std::vector<Triangle> BuildGearTriangles(double radius) {
	constexpr int kSegments = 10;
	Vec3d positions[kSegments];
	for (int i = 0; i < kSegments; ++i) {
		const double a = constants::kTwoPi * i / kSegments;
		positions[i] = Vec3d(radius * std::cos(a), radius * std::sin(a), 0.0);
	}
	std::vector<Triangle> tris;
	for (int i = 2; i < kSegments; ++i) {
		if (i == 5) continue; // notch so gear rotation is clearly visible (matches CSRT)
		tris.emplace_back(positions[0], positions[i - 1], positions[i], 0);
		tris.emplace_back(positions[i], positions[i - 1], positions[0], 0);
	}
	return tris;
}

} // namespace

Vec3d PodTrack::Gear::GetDefaultPosition(const PodPoseRef& pose) const {
	return TransformPoint(pose.mat_t * pose.mat_z * pose.mat_y, relative_position);
}

Vec3d PodTrack::Gear::GetReactForce(const PodPoseRef& pose) const {
	const Vec3d on_pod_vel = pose.body_rb->GetVelocityAt(TransformDirection(pose.mat_y, relative_position));
	const Vec3d elastic = suspension_hardness * (rb.position - GetDefaultPosition(pose));
	const Vec3d damp = -0.5 * (on_pod_vel - rb.velocity);
	return elastic + damp;
}

PodTrack::PodTrack(const Vec3d& offset, const PodPoseRef& initial_pose) {
	constexpr double kHeight = 1.0;
	constexpr double kLengthUp = 4.0;
	constexpr double kLengthDown = 2.5;

	struct GearSpec {
		Vec3d rel;
		double radius;
		double hardness;
		double mass;
	};
	const GearSpec specs[7] = {
		{ offset + Vec3d(-kLengthUp / 2.0,                       -kHeight / 2.0 + 0.4, 0.0), 0.4,  7.0, 0.020 },
		{ offset + Vec3d((kLengthDown * 1 - kLengthUp * 3) / 8., -kHeight / 2.0 + 0.2, 0.0), 0.2, 10.0, 0.025 },
		{ offset + Vec3d((kLengthDown * 2 - kLengthUp * 2) / 8., -kHeight / 2.0 + 0.2, 0.0), 0.2, 10.0, 0.030 },
		{ offset + Vec3d((kLengthDown * 3 - kLengthUp * 1) / 8., -kHeight / 2.0 + 0.2, 0.0), 0.2, 20.0, 0.030 },
		{ offset + Vec3d( kLengthDown / 2.0,                     -kHeight / 2.0 + 0.5, 0.0), 0.5, 15.0, 0.045 },
		{ offset + Vec3d( kLengthUp / 2.0,                        kHeight / 2.0 + 0.0, 0.0), 0.2, 10.0, 0.010 },
		{ offset + Vec3d(-kLengthUp / 10.0,                       kHeight / 2.0 + 0.0, 0.0), 0.3, 10.0, 0.010 },
	};

	gears_.reserve(7);
	for (const GearSpec& sp : specs) {
		Gear g;
		g.relative_position = sp.rel;
		g.radius = sp.radius;
		g.suspension_hardness = sp.hardness;
		g.mass = sp.mass;
		g.pre_matrix_y = initial_pose.mat_y;
		g.rb.mass = sp.mass;
		g.rb.position = g.GetDefaultPosition(initial_pose);
		g.local_tris = BuildGearTriangles(sp.radius);
		gears_.push_back(std::move(g));
	}

	ground_gear_indices_ = { 3, 4 };
	front_gear_index_ = 5;

	const double chain_len = ComputeChainLength(gears_, initial_pose.mat_y);
	tooth_count_ = std::max(1, static_cast<int>(chain_len / 0.3));
	tooth_tris_ = MakeCubeTriangles(Vec3d(0.1, 0.1, 0.1), 0);
}

void PodTrack::ResetToPose(const PodPoseRef& pose, const Vec3d& initial_vel) {
	track_cycle_speed_ = 0.0;
	track_cycle_position_ = 0.0;
	for (auto& g : gears_) {
		g.rb.ResetForces();
		g.rb.position = g.GetDefaultPosition(pose);
		g.rb.prev_position = g.rb.position;
		g.rb.velocity = initial_vel;
		g.rb.prev_velocity = initial_vel;
		g.rb.theta = 0.0;
		g.rb.prev_theta = 0.0;
		g.rb.omega = 0.0;
		g.rb.prev_omega = 0.0;
		g.pre_matrix_y = pose.mat_y;
		g.on_ground_countdown = 0.0;
		g.back_to_track_dv = 0.0;
		g.collided_cell.reset();
		g.last_contact_point = Vec3d(0.0);
		g.last_contact_normal = Vec3d(0.0);
	}
}

void PodTrack::ResetForces() {
	for (auto& g : gears_) {
		g.rb.ResetForces();
		g.back_to_track_dv = 0.0;
	}
}

void PodTrack::ComputeForces(const PodPoseRef& pose) {
	for (auto& g : gears_) {
		const Vec3d f = g.GetReactForce(pose);
		if (f.x * f.x + f.y * f.y > 1e-9) {
			const Vec3d arm = g.GetDefaultPosition(pose) - pose.body_rb->position;
			pose.body_rb->alpha += Cross(arm, f).z;
		}
		pose.body_rb->force += f;
		g.rb.force -= f;
		g.rb.force += Vec3d(0.0, -g.rb.mass * constants::kGravity, 0.0);
	}
}

double PodTrack::GetMaxSafeDt(double max_dt) const {
	double dt = max_dt;
	for (const auto& g : gears_) {
		dt = std::min(dt, g.rb.GetMaxSafeDt(std::min(dt, 1e-3), g.radius / 5.0));
	}
	return dt;
}

void PodTrack::UpdateVelocity(double secs, const PodControlInput& input, const PodStats& stats) {
	const double decel =
		((input.left && input.right) || (input.brake && !input.thrust))
			? stats.track_brake_decel
			: stats.track_coast_decel;

	double accel = (track_cycle_speed_ > 0.0) ? -decel : decel;
	if (IsAnyGearOnGround()) {
		if (input.left && !input.right) accel += stats.track_drive_accel;
		if (input.right && !input.left) accel += stats.track_drive_accel;
	}
	track_cycle_speed_ += accel * secs;

	for (auto& g : gears_) {
		g.rb.UpdateVelocity(secs);
	}
}

void PodTrack::ResolveGearCollisions(Gear& g, const PodPoseRef& pose, const ICollisionWorld& world) {
	if (world.IsCollidable(g.rb.position)) return; // center inside a block: skip

	constexpr double kBounce = 0.1;
	constexpr double kFriction = 0.5;
	const Mat4d inv_y = InverseRigid(pose.mat_y);

	const Vec2i cell_min = world.WorldToCell(g.rb.position - Vec3d(g.radius, g.radius, 0.0));
	const Vec2i cell_max = world.WorldToCell(g.rb.position + Vec3d(g.radius, g.radius, 0.0));

	double best_front_nx = -1.0;
	bool had_contact = false;
	g.last_contact_normal = Vec3d(0.0);

	auto apply_contact = [&](const Vec2i& cell, const Contact2D& c, bool record_cell) {
		Vec2d n = c.normal;

		// Internal-edge guard for corner contacts shared with an adjacent solid block
		if (c.is_corner) {
			if (record_cell) {
				Vec2d nb_min, nb_max;
				if (n.x < -1e-6 && world.GetBlockSolidBounds(Vec2i(cell.x - 1, cell.y), nb_min, nb_max) &&
				    c.point.y >= nb_min.y - 1e-6 && c.point.y <= nb_max.y + 1e-6) {
					n.x = 0.0;
				} else if (n.x > 1e-6 && world.GetBlockSolidBounds(Vec2i(cell.x + 1, cell.y), nb_min, nb_max) &&
				           c.point.y >= nb_min.y - 1e-6 && c.point.y <= nb_max.y + 1e-6) {
					n.x = 0.0;
				}
				if (n.y < -1e-6 && world.GetBlockSolidBounds(Vec2i(cell.x, cell.y - 1), nb_min, nb_max) &&
				    c.point.x >= nb_min.x - 1e-6 && c.point.x <= nb_max.x + 1e-6) {
					n.y = 0.0;
				} else if (n.y > 1e-6 && world.GetBlockSolidBounds(Vec2i(cell.x, cell.y + 1), nb_min, nb_max) &&
				           c.point.x >= nb_min.x - 1e-6 && c.point.x <= nb_max.x + 1e-6) {
					n.y = 0.0;
				}
			} else if (n.y < -1e-6) {
				// Suppress downward normal on static ground-seated obstacles
				n.y = 0.0;
			}
			const double nlen = std::sqrt(n.x * n.x + n.y * n.y);
			if (nlen < 1e-9) return;
			n /= nlen;
		}

		// Record strongest horizontal contact for front-gear horizontal digging detection
		if (record_cell) {
			const double abs_nx = std::abs(n.x);
			if (!had_contact || abs_nx > best_front_nx) {
				g.collided_cell = cell;
				best_front_nx = abs_nx;
				had_contact = true;
			}
		}

		// Project circle cleanly out to exact perimeter touch
		g.rb.position.x += n.x * c.penetration;
		g.rb.position.y += n.y * c.penetration;
		g.last_contact_point = Vec3d(c.point.x, c.point.y, g.rb.position.z);
		g.last_contact_normal = Vec3d(n.x, n.y, 0.0);

		const Vec3d inward_dir(-n.x, -n.y, 0.0);
		const double vn = Dot(g.rb.velocity, inward_dir);
		if (vn > 0.0) {
			if (n.y > 0.5) {
				g.on_ground_countdown = 0.1;
			}
			const double dv = (1.0 + kBounce) * vn;
			g.rb.velocity -= inward_dir * dv;

			// Exact tangent along circular contact normal for Coulomb friction & track belt coupling
			const Vec3d tangent = Cross(inward_dir, Vec3d(0.0, 0.0, 1.0));
			const Vec3d speed_with_rot = g.rb.velocity + TransformDirection(pose.mat_y, tangent) * track_cycle_speed_;
			const Vec3d tan_vel = Dot(tangent, speed_with_rot) * tangent;
			const double slip_len = Length(tan_vel);
			if (slip_len > 1e-12) {
				Vec3d friction_dv = -(tan_vel / slip_len) * dv * kFriction;
				if (Length(friction_dv) > slip_len) friction_dv = -tan_vel;
				g.rb.velocity += friction_dv;
				g.back_to_track_dv += Dot(TransformDirection(inv_y, friction_dv), tangent);
			}
		} else if (n.y > 0.5) {
			// Resting contact on ground (even at near-zero vertical speed)
			g.on_ground_countdown = 0.1;
		}
	};

	std::vector<StaticBox2D> static_boxes;
	world.CollectStaticObstacles(
		Vec2d(g.rb.position.x - g.radius, g.rb.position.y - g.radius),
		Vec2d(g.rb.position.x + g.radius, g.rb.position.y + g.radius),
		static_boxes);

	// Pass 1: Resolve flat face contacts first so flat tiled floors never snag on internal seams
	for (int32_t cy = cell_min.y; cy <= cell_max.y; ++cy) {
		for (int32_t cx = cell_min.x; cx <= cell_max.x; ++cx) {
			Vec2d bmin, bmax;
			const Vec2i cell(cx, cy);
			if (!world.GetBlockSolidBounds(cell, bmin, bmax)) continue;
			Contact2D contact;
			if (IntersectCircleAabb(Vec2d(g.rb.position.x, g.rb.position.y), g.radius, bmin, bmax, contact) &&
			    !contact.is_corner) {
				apply_contact(cell, contact, true);
			}
		}
	}
	for (const StaticBox2D& box : static_boxes) {
		Contact2D contact;
		if (IntersectCircleAabb(Vec2d(g.rb.position.x, g.rb.position.y), g.radius, box.min, box.max, contact) &&
		    !contact.is_corner) {
			apply_contact(Vec2i(0, 0), contact, false);
		}
	}

	// Pass 2: Resolve genuine exposed corner contacts across the full 360-degree circle perimeter
	for (int32_t cy = cell_min.y; cy <= cell_max.y; ++cy) {
		for (int32_t cx = cell_min.x; cx <= cell_max.x; ++cx) {
			Vec2d bmin, bmax;
			const Vec2i cell(cx, cy);
			if (!world.GetBlockSolidBounds(cell, bmin, bmax)) continue;
			Contact2D contact;
			if (IntersectCircleAabb(Vec2d(g.rb.position.x, g.rb.position.y), g.radius, bmin, bmax, contact) &&
			    contact.is_corner) {
				apply_contact(cell, contact, true);
			}
		}
	}
	for (const StaticBox2D& box : static_boxes) {
		Contact2D contact;
		if (IntersectCircleAabb(Vec2d(g.rb.position.x, g.rb.position.y), g.radius, box.min, box.max, contact) &&
		    contact.is_corner) {
			apply_contact(Vec2i(0, 0), contact, false);
		}
	}
}

void PodTrack::UpdatePosition(double secs, const PodPoseRef& pose, const ICollisionWorld& world) {
	double total_mass = 0.0;
	double weighted_dv = 0.0;

	for (auto& g : gears_) {
		g.rb.theta += (secs * track_cycle_speed_) / g.radius;

		// Rotate gear position around pod Y-turn cleanly
		const Mat4d trans = pose.mat_t * pose.mat_z * pose.mat_y * InverseRigid(pose.mat_t * pose.mat_z * g.pre_matrix_y);
		g.rb.position = TransformPoint(trans, g.rb.position);
		g.pre_matrix_y = pose.mat_y;

		g.collided_cell.reset();
		g.rb.UpdatePosition(secs);
		g.on_ground_countdown -= secs;
		ResolveGearCollisions(g, pose, world);

		total_mass += g.mass;
		weighted_dv += g.mass * g.back_to_track_dv;
	}

	if (total_mass > 0.0) {
		track_cycle_speed_ += weighted_dv / total_mass;
	}
	const double chain_len = ComputeChainLength(gears_, pose.mat_y);
	if (chain_len > 1e-9) {
		track_cycle_position_ -= secs * track_cycle_speed_ / chain_len;
		track_cycle_position_ = std::fmod(std::fmod(track_cycle_position_, 1.0) + 1.0, 1.0);
	}
}

void PodTrack::UpdateShowcase(double secs, const PodPoseRef& pose, double cycle_speed) {
	track_cycle_speed_ = cycle_speed;
	for (auto& g : gears_) {
		g.rb.position = g.GetDefaultPosition(pose);
		g.rb.prev_position = g.rb.position;
		g.rb.velocity = Vec3d(0.0);
		g.rb.theta += (secs * track_cycle_speed_) / g.radius;
		g.pre_matrix_y = pose.mat_y;
	}
	const double chain_len = ComputeChainLength(gears_, pose.mat_y);
	if (chain_len > 1e-9) {
		track_cycle_position_ -= secs * track_cycle_speed_ / chain_len;
		track_cycle_position_ = std::fmod(std::fmod(track_cycle_position_, 1.0) + 1.0, 1.0);
	}
}

void PodTrack::ApplyTranslate(const Vec3d& offset, const PodPoseRef& pose) {
	for (auto& g : gears_) {
		g.rb.position += offset;
		g.rb.theta += std::abs(offset.x) / g.radius;
	}
	const double chain_len = ComputeChainLength(gears_, pose.mat_y);
	if (chain_len > 1e-9) {
		track_cycle_position_ = std::fmod(
			std::fmod(track_cycle_position_ - std::abs(offset.x) / chain_len, 1.0) + 1.0, 1.0);
	}
}

bool PodTrack::IsAnyGearOnGround() const {
	for (const auto& g : gears_) {
		if (g.on_ground_countdown > 0.0) return true;
	}
	return false;
}

bool PodTrack::IsOnGround() const {
	for (size_t idx : ground_gear_indices_) {
		if (gears_[idx].on_ground_countdown <= 0.0) return false;
	}
	return true;
}

Vec3d PodTrack::GetTotalReactForce(const PodPoseRef& pose) const {
	Vec3d sum(0.0);
	for (const auto& g : gears_) sum += g.GetReactForce(pose);
	return sum;
}

std::optional<Vec2i> PodTrack::CollideFrontCell() const {
	return gears_[front_gear_index_].collided_cell;
}

void PodTrack::CollectDebugSamples(const PodPoseRef& pose, std::vector<GearDebugSample>& out) const {
	for (const auto& g : gears_) {
		GearDebugSample s;
		s.position = g.rb.position;
		s.anchor_position = g.GetDefaultPosition(pose);
		s.react_force = g.GetReactForce(pose);
		s.contact_point = g.last_contact_point;
		s.contact_normal = g.last_contact_normal;
		s.radius = g.radius;
		s.on_ground = (g.on_ground_countdown > 0.0);
		s.colliding = g.collided_cell.has_value();
		out.push_back(s);
	}
}

Vec3d PodTrack::GearToSubchainVector(const Gear& a, const Gear& b, const Mat4d& mat_y) {
	const double dist = Distance(a.rb.position, b.rb.position);
	if (dist <= 1e-12) return Vec3d(0.0);
	const double cos_val = (a.radius - b.radius) / dist;
	if (cos_val < -1.0 || cos_val > 1.0) return Vec3d(0.0);
	const double angle = constants::kHalfPi - std::acos(cos_val);
	const Vec3d z_axis = TransformDirection(mat_y, Vec3d(0.0, 0.0, 1.0));
	const Mat4d rot = Rotate(z_axis, angle);
	return SafeNormalize(TransformDirection(rot, Cross(b.rb.position - a.rb.position, z_axis)));
}

double PodTrack::ComputeChainLength(const std::vector<Gear>& gears, const Mat4d& mat_y) {
	double ans = 0.0;
	const size_t n = gears.size();
	for (size_t i = 0; i < n; ++i) {
		const Gear& a = gears[i];
		const Gear& b = gears[(i + 1) % n];
		const Gear& c = gears[(i + 2) % n];
		const Vec3d t1 = GearToSubchainVector(a, b, mat_y);
		const Vec3d t2 = GearToSubchainVector(b, c, mat_y);
		const double d = Length(b.rb.position - a.rb.position);
		const double dr = b.radius - a.radius;
		const double t = d * d - dr * dr;
		if (t > 0.0) ans += std::sqrt(t);
		if (LengthSq(t1) > 1e-12 && LengthSq(t2) > 1e-12) {
			ans += AngleBetween(t1, t2) * b.radius;
		}
	}
	return ans;
}

Vec3d PodTrack::ComputeToothPosition(const std::vector<Gear>& gears, const Mat4d& mat_y, double ratio) {
	const double chain_len = ComputeChainLength(gears, mat_y);
	const double target = chain_len * ratio;
	double cur = 0.0;
	const size_t n = gears.size();
	const Vec3d z_axis = TransformDirection(mat_y, Vec3d(0.0, 0.0, 1.0));

	for (size_t i = 0; i < n; ++i) {
		const Gear& a = gears[i];
		const Gear& b = gears[(i + 1) % n];
		const Gear& c = gears[(i + 2) % n];
		const Vec3d t1 = GearToSubchainVector(a, b, mat_y);
		const Vec3d t2 = GearToSubchainVector(b, c, mat_y);

		const double d = Length(b.rb.position - a.rb.position);
		const double dr = b.radius - a.radius;
		const double t = d * d - dr * dr;
		if (t > 0.0) {
			const double l = std::sqrt(t);
			if (cur + l <= target) {
				cur += l;
			} else {
				const double r = (target - cur) / l;
				return (1.0 - r) * (a.rb.position + t1 * a.radius) + r * (b.rb.position + t1 * b.radius);
			}
		}
		if (LengthSq(t1) > 1e-12 && LengthSq(t2) > 1e-12) {
			const double angle = AngleBetween(t1, t2);
			const double l = angle * b.radius;
			if (cur + l <= target) {
				cur += l;
			} else {
				const double r = (target - cur) / l;
				const Mat4d rot = Rotate(z_axis, angle * r);
				return b.rb.position + TransformDirection(rot, t1) * b.radius;
			}
		}
	}
	return gears.front().rb.position;
}

void PodTrack::EmitTriangles(std::vector<Triangle>& dst, const PodPoseRef& pose, const PodMaterialIds& mtls) const {
	for (const auto& g : gears_) {
		const Mat4d xform = Translate(g.rb.position) * pose.mat_y * Rotate(Vec3d(0.0, 0.0, -1.0), g.rb.theta);
		EmitTransformedTriangles(dst, g.local_tris, xform, mtls.track_gear);
	}
	for (int i = 0; i < tooth_count_; ++i) {
		const double ratio = std::fmod(static_cast<double>(i) / tooth_count_ + track_cycle_position_, 1.0);
		const Vec3d pos = ComputeToothPosition(gears_, pose.mat_y, ratio);
		EmitTransformedTriangles(dst, tooth_tris_, Translate(pos), mtls.track_tooth);
	}
}

// ============================================================================

PodTracks::PodTracks(const Vec3d& offset, const PodPoseRef& initial_pose)
	: left_track_(offset + Vec3d(0.0, 0.0, -(2.5 + 1.0) * 0.5), initial_pose),
	  right_track_(offset + Vec3d(0.0, 0.0, (2.5 + 1.0) * 0.5), initial_pose) {}

void PodTracks::ResetToPose(const PodPoseRef& pose, const Vec3d& initial_vel) {
	left_track_.ResetToPose(pose, initial_vel);
	right_track_.ResetToPose(pose, initial_vel);
}

void PodTracks::ResetForces() {
	left_track_.ResetForces();
	right_track_.ResetForces();
}

void PodTracks::ComputeForces(const PodPoseRef& pose) {
	left_track_.ComputeForces(pose);
	right_track_.ComputeForces(pose);
}

double PodTracks::GetMaxSafeDt(double max_dt) const {
	double dt = left_track_.GetMaxSafeDt(max_dt);
	dt = std::min(dt, right_track_.GetMaxSafeDt(dt));
	return dt;
}

void PodTracks::UpdateVelocity(double secs, const PodControlInput& input, const PodStats& stats) {
	left_track_.UpdateVelocity(secs, input, stats);
	right_track_.UpdateVelocity(secs, input, stats);
}

void PodTracks::UpdatePosition(double secs, const PodPoseRef& pose, const ICollisionWorld& world) {
	left_track_.UpdatePosition(secs, pose, world);
	right_track_.UpdatePosition(secs, pose, world);
}

void PodTracks::UpdateShowcase(double secs, const PodPoseRef& pose, double cycle_speed) {
	left_track_.UpdateShowcase(secs, pose, cycle_speed);
	right_track_.UpdateShowcase(secs, pose, cycle_speed);
}

void PodTracks::ApplyTranslate(const Vec3d& offset, const PodPoseRef& pose) {
	left_track_.ApplyTranslate(offset, pose);
	right_track_.ApplyTranslate(offset, pose);
}

bool PodTracks::IsOnGround() const {
	return left_track_.IsOnGround() && right_track_.IsOnGround();
}

Vec3d PodTracks::GetTotalReactForce(const PodPoseRef& pose) const {
	return left_track_.GetTotalReactForce(pose) + right_track_.GetTotalReactForce(pose);
}

std::optional<Vec2i> PodTracks::CollideFrontCell() const {
	const auto l = left_track_.CollideFrontCell();
	const auto r = right_track_.CollideFrontCell();
	if (l.has_value() && r.has_value() && *l == *r) return r;
	return std::nullopt;
}

void PodTracks::CollectDebugSamples(const PodPoseRef& pose, std::vector<GearDebugSample>& out) const {
	left_track_.CollectDebugSamples(pose, out);
	right_track_.CollectDebugSamples(pose, out);
}

void PodTracks::EmitTriangles(std::vector<Triangle>& dst, const PodPoseRef& pose, const PodMaterialIds& mtls) const {
	left_track_.EmitTriangles(dst, pose, mtls);
	right_track_.EmitTriangles(dst, pose, mtls);
}

} // namespace dg4
