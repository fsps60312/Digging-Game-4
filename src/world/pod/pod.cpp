#include "world/pod/pod.hpp"

#include "core/constants.hpp"
#include "physics/collision2d.hpp"
#include "world/pod/pod_livery.hpp"

#include <algorithm>
#include <cmath>

namespace dg4 {

namespace {

// Local material slot tags inside body_local_tris_ (remapped to live PodMaterialIds on EmitTriangles)
enum BodySlot : int32_t {
	kSlotSidePos = 0,
	kSlotSideNeg = 1,
	kSlotRoof    = 2,
	kSlotChassis = 3,
	kSlotHeadlightHousing   = 4,
	kSlotHeadlightReflector = 5,
};

std::vector<Triangle> BuildSpotlightConeTriangles() {
	constexpr int kSegs = 20;
	constexpr double kRadius = 0.20;
	constexpr double kLength = 0.42;
	Vec3d edges[kSegs];
	Vec3d out_normals[kSegs];
	for (int i = 0; i < kSegs; ++i) {
		const double theta = constants::kTwoPi * i / kSegs;
		const double ct = std::cos(theta);
		const double st = std::sin(theta);
		edges[i] = Vec3d(ct * kRadius, st * kRadius, kLength);
		// Analytical outward normal of right circular cone (apex at origin, rim radius R at z = L)
		out_normals[i] = Normalize(Vec3d(kLength * ct, kLength * st, -kRadius));
	}
	const Mat4d xform = Rotate(Vec3d(0.0, 1.0, 0.0), constants::kHalfPi);
	std::vector<Triangle> out;
	out.reserve(kSegs * 2);
	for (int i = 0; i < kSegs; ++i) {
		const int next = (i + 1) % kSegs;
		const double mid_theta = constants::kTwoPi * (static_cast<double>(i) + 0.5) / kSegs;
		const Vec3d mid_out = Normalize(Vec3d(kLength * std::cos(mid_theta), kLength * std::sin(mid_theta), -kRadius));

		// Inner reflector shell: geometric winding (edges[i], edges[next], 0) points INWARD (-out_normal)
		Triangle inner(edges[i], edges[next], Vec3d(0.0), kSlotHeadlightReflector);
		inner.SetNormals(-out_normals[i], -out_normals[next], -mid_out);
		out.push_back(inner.Transformed(xform));

		// Outer housing shell: geometric winding (edges[next], edges[i], 0) points OUTWARD (+out_normal)
		Triangle outer(edges[next], edges[i], Vec3d(0.0), kSlotHeadlightHousing);
		outer.SetNormals(out_normals[next], out_normals[i], mid_out);
		out.push_back(outer.Transformed(xform));
	}
	return out;
}

// Smooth cylindrical 3D exhaust nozzle tucked on the rear-upper arch shoulder (stays within r=1.5)
std::vector<Triangle> BuildExhaustPipeTriangles() {
	constexpr int kSegs = 12;
	constexpr double kRad = 0.13;
	constexpr double kLen = 0.24;
	std::vector<Triangle> out;
	out.reserve(kSegs * 2);
	for (int i = 0; i < kSegs; ++i) {
		const double a0 = constants::kTwoPi * i / kSegs;
		const double a1 = constants::kTwoPi * (i + 1) / kSegs;
		const Vec3d n0(std::cos(a0), 0.0, std::sin(a0));
		const Vec3d n1(std::cos(a1), 0.0, std::sin(a1));
		const Vec3d b0(n0.x * kRad, 0.0,  n0.z * kRad);
		const Vec3d b1(n1.x * kRad, 0.0,  n1.z * kRad);
		const Vec3d t0(n0.x * kRad, kLen, n0.z * kRad);
		const Vec3d t1(n1.x * kRad, kLen, n1.z * kRad);
		Triangle q0(b0, t0, t1, kSlotChassis);
		q0.SetNormals(n0, n0, n1);
		Triangle q1(b0, t1, b1, kSlotChassis);
		q1.SetNormals(n0, n1, n1);
		out.push_back(q0);
		out.push_back(q1);
	}
	return out;
}

// Local mount positions for the twin side-cheek spotlight cones:
// - Outside the 50-blade drill cylinder (y^2 + z^2 > r^2) so the drill never blocks the beams
// - Point light sits INSIDE the opaque cone (at x + 0.14) so backward/inward rays are shielded
//   by the cone housing and never blow out the pod hull to white
// - Cone apex/mouth stay within y <= r for smooth ceiling sliding
constexpr double kHeadlightApexXFactor = 0.65;  // 0.975 at r=1.5 (mouth at 1.395)
constexpr double kHeadlightLocalYFactor = 0.73; // 1.095 at r=1.5 (mouth y in [0.895, 1.295] < 1.5)
constexpr double kHeadlightLocalZFactor = 1.16; // 1.74  at r=1.5 (mouth z in [1.54, 1.94] > 1.5)
constexpr double kHeadlightBulbOffsetX  = 0.14; // inside the 0.42-long opaque spotlight cone

std::vector<Triangle> BuildPodBodyTriangles(double radius) {
	// Rounded-roof extruded 3D pod hull:
	//   - Lower hull: flat bottom at y = -r and vertical walls x = +/-r for y in [-r, 0]
	//   - Upper roof: smooth semicircular arch x^2 + y^2 = r^2 for y >= 0 (centered at CoM)
	// Matches IntersectRoundedTopBodyAabb() exactly so ceiling contact has zero lever arm (r x n = 0).
	constexpr int kArchSegs = 20;
	std::vector<Vec2d> ring;
	ring.reserve(kArchSegs + 3);
	ring.emplace_back(-radius, -radius);
	ring.emplace_back( radius, -radius);
	for (int i = 0; i <= kArchSegs; ++i) {
		const double a = (constants::kPi * i) / static_cast<double>(kArchSegs);
		ring.emplace_back(radius * std::cos(a), radius * std::sin(a));
	}

	std::vector<Triangle> tris;
	tris.reserve(ring.size() * 4 + 120);
	const Vec3d front_center(0.0, 0.0,  radius);
	const Vec3d back_center (0.0, 0.0, -radius);
	const auto side_uv = [&](double x, double y) -> Vec2f {
		return Vec2f(
			static_cast<float>((x + radius) / (2.0 * radius)),
			static_cast<float>((radius - y) / (2.0 * radius)));
	};
	const Vec2f uv_center = side_uv(0.0, 0.0);

	for (size_t i = 0; i < ring.size(); ++i) {
		const Vec2d& p0 = ring[i];
		const Vec2d& p1 = ring[(i + 1) % ring.size()];
		const Vec3d f0(p0.x, p0.y,  radius);
		const Vec3d f1(p1.x, p1.y,  radius);
		const Vec3d b0(p0.x, p0.y, -radius);
		const Vec3d b1(p1.x, p1.y, -radius);
		const Vec2f uv0 = side_uv(p0.x, p0.y);
		const Vec2f uv1 = side_uv(p1.x, p1.y);

		// Front (+Z) and Back (-Z) side cheeks with livery UVs (outward CCW)
		tris.emplace_back(front_center, f0, f1, kSlotSidePos, uv_center, uv0, uv1);
		tris.emplace_back(back_center,  b1, b0, kSlotSideNeg, uv_center, uv1, uv0);

		// Extruded perimeter rim & semicircular roof quads (outward CCW).
		// Ring indices 2..2+kArchSegs-1 are the curved semicircular arch segments: attach exact
		// analytical radial cylinder normals (cos a, sin a, 0) + arc-length roof UVs.
		if (i >= 2 && i < 2 + static_cast<size_t>(kArchSegs)) {
			const float ru0 = 1.0f - static_cast<float>(i - 2) / static_cast<float>(kArchSegs);
			const float ru1 = 1.0f - static_cast<float>(i - 1) / static_cast<float>(kArchSegs);
			const Vec3d n0 = Normalize(Vec3d(p0.x, p0.y, 0.0));
			const Vec3d n1 = Normalize(Vec3d(p1.x, p1.y, 0.0));
			Triangle q0(f0, b0, b1, kSlotRoof, Vec2f(ru0, 1.0f), Vec2f(ru0, 0.0f), Vec2f(ru1, 0.0f));
			Triangle q1(f0, b1, f1, kSlotRoof, Vec2f(ru0, 1.0f), Vec2f(ru1, 0.0f), Vec2f(ru1, 1.0f));
			q0.SetNormals(n0, n0, n1);
			q1.SetNormals(n0, n1, n1);
			tris.push_back(q0);
			tris.push_back(q1);
		} else {
			tris.emplace_back(f0, b0, b1, kSlotChassis);
			tris.emplace_back(f0, b1, f1, kSlotChassis);
		}
	}

	// Mount twin spotlight cones on the outer upper cheeks (bolted into z = +/-r, clear of the drill)
	const auto cone = BuildSpotlightConeTriangles();
	const double sx = radius * kHeadlightApexXFactor;
	const double sy = radius * kHeadlightLocalYFactor;
	const double sz = radius * kHeadlightLocalZFactor;
	const Mat4d left_light  = Translate(Vec3d(sx, sy, -sz));
	const Mat4d right_light = Translate(Vec3d(sx, sy,  sz));
	for (const Triangle& t : cone) {
		tris.push_back(t.Transformed(left_light));
		tris.push_back(t.Transformed(right_light));
	}
	// Short side mounting struts behind the light bulb, connecting each cone apex to the hull cheek
	const auto strut = MakeCubeTriangles(Vec3d(0.08, 0.07, 0.5 * (sz - radius) + 0.04), kSlotChassis);
	EmitTransformedTriangles(tris, strut, Translate(Vec3d(sx + 0.04, sy, -0.5 * (sz + radius))));
	EmitTransformedTriangles(tris, strut, Translate(Vec3d(sx + 0.04, sy,  0.5 * (sz + radius))));

	// Rear-upper shoulder 3D exhaust stack (tucked safely within r=1.5 ceiling arc)
	const auto exhaust = BuildExhaustPipeTriangles();
	const Mat4d exhaust_xform =
		Translate(Vec3d(-radius * 0.64, radius * 0.56, 0.0)) *
		Rotate(Vec3d(0.0, 0.0, 1.0), 48.0 * constants::kDegToRad);
	EmitTransformedTriangles(tris, exhaust, exhaust_xform);
	return tris;
}

} // namespace

Pod::Pod(const PodStats& stats)
	: stats_(stats),
	  propeller_(Translate(Vec3d(0.0, stats.body_radius, 0.0)) * Rotate(Vec3d(1.0, 0.0, 0.0), -constants::kHalfPi)),
	  drill_(stats.body_radius, 50, Translate(Vec3d(stats.body_radius, 0.0, 0.0)) * Rotate(Vec3d(0.0, 1.0, 0.0), constants::kHalfPi)),
	  tracks_(Vec3d(0.0, -stats.body_radius, 0.0), PodPoseRef{ &body_rb_, Mat4d::Identity(), Mat4d::Identity(), Mat4d::Identity() }),
	  body_local_tris_(BuildPodBodyTriangles(stats.body_radius)) {
	body_rb_.mass = stats_.body_mass;
}

void Pod::RegisterMaterials(RenderScene& scene) {
	ApplyPodLivery(scene, livery_, mtls_);
}

void Pod::SetLivery(RenderScene& scene, PodLivery livery) {
	livery_ = livery;
	ApplyPodLivery(scene, livery_, mtls_);
}

void Pod::ResetPose(const Vec3d& pos, const Vec3d& vel, double theta, double omega, bool facing_left) {
	body_rb_.ResetForces();
	body_rb_.mass = stats_.body_mass;
	body_rb_.position = Vec3d(pos.x, pos.y, 0.0);
	body_rb_.prev_position = body_rb_.position;
	body_rb_.velocity = Vec3d(vel.x, vel.y, 0.0);
	body_rb_.prev_velocity = body_rb_.velocity;
	body_rb_.theta = theta;
	body_rb_.prev_theta = theta;
	body_rb_.omega = omega;
	body_rb_.prev_omega = omega;

	rotation_y_ = facing_left ? constants::kPi : 0.0;
	desired_rotation_y_ = rotation_y_;
	on_ground_counter_ = 0.0;
	digging_cell_.reset();
	gravel_accum_ = 0.0;
	fume_accum_ = 0.0;
	has_last_body_contact_ = false;
	last_body_contact_point_ = Vec3d(0.0);
	last_body_contact_normal_ = Vec3d(0.0);

	propeller_.Reset();
	drill_.Reset();
	tracks_.ResetToPose(CurrentPose(), body_rb_.velocity);
}

Mat4d Pod::MatrixT() const { return Translate(body_rb_.position); }
Mat4d Pod::MatrixZ() const { return Rotate(Vec3d(0.0, 0.0, 1.0), body_rb_.theta); }
Mat4d Pod::MatrixY() const { return Rotate(Vec3d(0.0, -1.0, 0.0), rotation_y_); }

PodPoseRef Pod::CurrentPose() {
	return PodPoseRef{ &body_rb_, MatrixT(), MatrixZ(), MatrixY() };
}

PodPoseRef Pod::CurrentPose() const {
	return PodPoseRef{ const_cast<RigidBody*>(&body_rb_), MatrixT(), MatrixZ(), MatrixY() };
}

bool Pod::IsOnGround() const {
	return tracks_.IsOnGround();
}

bool Pod::IsStableOnGround() const {
	if (!IsOnGround()) return false;
	const Vec3d total_force = TotalForce();
	if (Length(total_force) > 2.0) return false;
	if (Length(body_rb_.velocity) > 1.0) return false;
	return true;
}

Vec3d Pod::TotalForce() const {
	return GetBodyExternalForce() + tracks_.GetTotalReactForce(CurrentPose());
}

void Pod::CollectGearDebugSamples(std::vector<GearDebugSample>& out) const {
	tracks_.CollectDebugSamples(CurrentPose(), out);
}

double Pod::GetCorrectiveAlpha() const {
	const double t = -10.0 * body_rb_.theta - body_rb_.omega;
	return std::abs(t) * t - std::abs(body_rb_.omega) * body_rb_.omega - body_rb_.omega;
}

Vec3d Pod::GetBodyExternalForce() const {
	const double lift = propeller_.GetLiftForce(body_rb_);
	return Vec3d(
		-std::sin(body_rb_.theta) * lift,
		-body_rb_.mass * constants::kGravity + std::cos(body_rb_.theta) * lift,
		0.0
	);
}

void Pod::ResetForces() {
	body_rb_.ResetForces();
	tracks_.ResetForces();
}

void Pod::ComputeForces(const PodControlInput& input) {
	if (IsOnGround()) on_ground_counter_ = 0.5;
	propeller_.SetDefaultFoldState(on_ground_counter_ > 0.0);

	// Desired horizontal facing
	if (input.left && !input.right) desired_rotation_y_ = constants::kPi;
	if (input.right && !input.left) desired_rotation_y_ = 0.0;

	// Airborne attitude stabilization & steering torque
	if (!IsOnGround()) {
		body_rb_.alpha += GetCorrectiveAlpha();
		if (input.left)  body_rb_.alpha += 5.0;
		if (input.right) body_rb_.alpha -= 5.0;
	}

	body_rb_.position.z = 0.0;
	body_rb_.velocity.z = 0.0;
	body_rb_.force += GetBodyExternalForce();

	tracks_.ComputeForces(CurrentPose());
}

double Pod::GetMaxSafeDt(double max_dt) const {
	double dt = std::min(max_dt, 1e-3);
	dt = body_rb_.GetMaxSafeDt(dt, stats_.body_radius / 5.0);
	dt = tracks_.GetMaxSafeDt(dt);
	return dt;
}

void Pod::UpdateVelocity(double secs, const PodControlInput& input) {
	body_rb_.UpdateVelocity(secs);
	body_rb_.velocity.z = 0.0;
	propeller_.UpdateVelocity(secs, input, stats_, body_rb_);
	tracks_.UpdateVelocity(secs, input, stats_);
}

Pod::DigIntention Pod::ComputeDigIntention(const PodControlInput& input) {
	if (!IsStableOnGround()) {
		drill_.SetFoldTarget(on_ground_counter_ > 0.0 ? 1.0 : 0.0);
		return DigIntention::None;
	}
	if (input.left && !input.right) {
		drill_.SetFoldTarget(1.0);
		return (drill_.GetFoldState() == 1.0) ? DigIntention::Left : DigIntention::None;
	}
	if (input.right && !input.left) {
		drill_.SetFoldTarget(1.0);
		return (drill_.GetFoldState() == 1.0) ? DigIntention::Right : DigIntention::None;
	}
	if (input.brake && !input.thrust) {
		drill_.SetFoldTarget(-1.0);
		return (drill_.GetFoldState() == -1.0) ? DigIntention::Down : DigIntention::None;
	}
	drill_.SetFoldTarget(IsOnGround() ? 1.0 : 0.0);
	return DigIntention::None;
}

void Pod::ApplyTranslate(const Vec3d& offset) {
	body_rb_.position += offset;
	tracks_.ApplyTranslate(offset, CurrentPose());
}

void Pod::UpdateDigging(double secs, const PodControlInput& input,
	ICollisionWorld& world, WorldEvents& events, Rng& rng) {

	if (!digging_cell_.has_value()) {
		const DigIntention intent = ComputeDigIntention(input);
		const Vec3d face_dir = TransformDirection(MatrixY(), Vec3d(1.0, 0.0, 0.0));

		if ((intent == DigIntention::Left && face_dir.x < 0.0) ||
		    (intent == DigIntention::Right && face_dir.x > 0.0)) {
			const auto front = tracks_.CollideFrontCell();
			if (front.has_value() && world.IsDrillable(*front)) {
				digging_cell_ = *front;
				digging_dir_ = (intent == DigIntention::Left) ? DigDirection::Left : DigDirection::Right;
				world.SetBlockDigState(*digging_cell_, digging_dir_, 0.0);
			}
		} else if (intent == DigIntention::Down) {
			const Vec2i down_cell = world.WorldToCell(body_rb_.position + Vec3d(0.0, -constants::kBlockHeight, 0.0));
			if (world.IsDrillable(down_cell)) {
				digging_cell_ = down_cell;
				digging_dir_ = DigDirection::Down;
				world.SetBlockDigState(*digging_cell_, digging_dir_, 0.0);
			}
		}
		return;
	}

	const Vec2i cell = *digging_cell_;
	if (!world.HasBlock(cell)) {
		digging_cell_.reset();
		return;
	}

	const double prev_progress = world.GetBlockDigProgress(cell);
	const double next_progress = std::min(1.0, prev_progress + secs * stats_.dig_speed);
	const double delta = next_progress - prev_progress;
	world.SetBlockDigState(cell, digging_dir_, next_progress);

	gravel_accum_ += secs * 60.0; // 60 genuine 3D gravels per sec
	const double r = stats_.body_radius;

	switch (digging_dir_) {
	case DigDirection::Down: {
		while (gravel_accum_ >= 1.0) {
			gravel_accum_ -= 1.0;
			events.gravel_spawns.push_back({
				body_rb_.position + Vec3d(0.0, -r, 0.0),
				Vec3d((rng.NextDouble() * 2.0 - 1.0) * 10.0, 5.0 + 5.0 * rng.NextDouble(), (rng.NextDouble() * 2.0 - 1.0) * 5.0)
			});
		}
		// Gently align pod X into the drilled shaft center so digging near a block seam never snags
		const double target_x = world.CellCenter(cell).x;
		double next_x = body_rb_.position.x;
		SmoothTo(next_x, target_x, secs, 0.06);
		ApplyTranslate(Vec3d(next_x - body_rb_.position.x, -constants::kBlockHeight * delta, 0.0));
		break;
	}
	case DigDirection::Left:
		while (gravel_accum_ >= 1.0) {
			gravel_accum_ -= 1.0;
			events.gravel_spawns.push_back({
				body_rb_.position + Vec3d(-r, 0.0, 0.0),
				Vec3d(rng.NextDouble() * 10.0, 5.0 + 5.0 * rng.NextDouble(), (rng.NextDouble() * 2.0 - 1.0) * 5.0)
			});
		}
		ApplyTranslate(Vec3d(-constants::kBlockWidth * delta, 0.0, 0.0));
		break;
	case DigDirection::Right:
		while (gravel_accum_ >= 1.0) {
			gravel_accum_ -= 1.0;
			events.gravel_spawns.push_back({
				body_rb_.position + Vec3d(r, 0.0, 0.0),
				Vec3d(-rng.NextDouble() * 10.0, 5.0 + 5.0 * rng.NextDouble(), (rng.NextDouble() * 2.0 - 1.0) * 5.0)
			});
		}
		ApplyTranslate(Vec3d(constants::kBlockWidth * delta, 0.0, 0.0));
		break;
	}

	if (next_progress >= 1.0) {
		uint16_t destroyed_type = 0;
		world.DestroyBlock(cell, &destroyed_type);
		events.blocks_destroyed.push_back({ cell, destroyed_type });
		digging_cell_.reset();
	}
}

void Pod::UpdateExhaust(double secs, WorldEvents& events, Rng& rng) {
	fume_accum_ += secs * 60.0; // 60 genuine 3D fumes per sec
	const double r = stats_.body_radius;
	const Mat4d full_xform = MatrixT() * MatrixZ() * MatrixY();
	const Mat4d mat_y = MatrixY();

	const double shoulder_angle = 40.0 * constants::kDegToRad;
	const double ex = -r * std::cos(shoulder_angle);
	const double ey =  r * std::sin(shoulder_angle);
	while (fume_accum_ > 1.0) {
		fume_accum_ -= 1.0;
		const Vec3d local_pos(ex, ey, rng.NextDouble() - 0.5);
		const Vec3d local_vel(-rng.NextDouble() * 0.5 - 0.1, 1.0 + rng.NextDouble() * 0.5, 0.0);
		events.fume_spawns.push_back({
			TransformPoint(full_xform, local_pos),
			TransformDirection(mat_y, local_vel),
			0.1, 1.5, 0.12, 3.0
		});
	}
}

void Pod::ResolveBodyBlockCollisions(const ICollisionWorld& world, WorldEvents& events) {
	has_last_body_contact_ = false;
	if (world.IsCollidable(body_rb_.position)) return; // center inside a block: skip

	const double r = stats_.body_radius;
	constexpr double kBounce = 0.5;
	constexpr int kMaxIterations = 4;

	double max_impulse = 0.0;

	for (int iter = 0; iter < kMaxIterations; ++iter) {
		const Vec2d center(body_rb_.position.x, body_rb_.position.y);
		const double theta = body_rb_.theta;
		const double ext = (std::abs(std::cos(theta)) + std::abs(std::sin(theta))) * r;

		const Vec2i cell_min = world.WorldToCell(Vec3d(center.x - ext, center.y - ext, 0.0));
		const Vec2i cell_max = world.WorldToCell(Vec3d(center.x + ext, center.y + ext, 0.0));

		bool found = false;
		Contact2D best_contact{};
		double best_score = -1.0;

		for (int32_t cy = cell_min.y; cy <= cell_max.y; ++cy) {
			for (int32_t cx = cell_min.x; cx <= cell_max.x; ++cx) {
				Vec2d bmin, bmax;
				const Vec2i cell(cx, cy);
				if (!world.GetBlockSolidBounds(cell, bmin, bmax)) continue;

				// Build internal-edge mask for full solid neighbor blocks
				unsigned int blocked_mask = 0u;
				Vec2d nb_min, nb_max;
				if (world.GetBlockSolidBounds(Vec2i(cx - 1, cy), nb_min, nb_max) &&
				    nb_max.x >= bmin.x - 1e-6 && nb_min.y <= bmin.y + 1e-6 && nb_max.y >= bmax.y - 1e-6) {
					blocked_mask |= 1u;
				}
				if (world.GetBlockSolidBounds(Vec2i(cx + 1, cy), nb_min, nb_max) &&
				    nb_min.x <= bmax.x + 1e-6 && nb_min.y <= bmin.y + 1e-6 && nb_max.y >= bmax.y - 1e-6) {
					blocked_mask |= 2u;
				}
				if (world.GetBlockSolidBounds(Vec2i(cx, cy - 1), nb_min, nb_max) &&
				    nb_max.y >= bmin.y - 1e-6 && nb_min.x <= bmin.x + 1e-6 && nb_max.x >= bmax.x - 1e-6) {
					blocked_mask |= 4u;
				}
				if (world.GetBlockSolidBounds(Vec2i(cx, cy + 1), nb_min, nb_max) &&
				    nb_min.y <= bmax.y + 1e-6 && nb_min.x <= bmin.x + 1e-6 && nb_max.x >= bmax.x - 1e-6) {
					blocked_mask |= 8u;
				}

				Contact2D c;
				if (!IntersectRoundedTopBodyAabb(center, r, theta, bmin, bmax, c, blocked_mask)) {
					continue;
				}
				// Prefer non-corner face contacts slightly over corner contacts to avoid seam catching
				const double score = c.penetration + (c.is_corner ? 0.0 : 1e-4);
				if (!found || score > best_score) {
					found = true;
					best_score = score;
					best_contact = c;
				}
			}
		}

		// Indestructible non-grid static obstacles (e.g. L-shaped boundary guardrails)
		std::vector<StaticBox2D> static_boxes;
		world.CollectStaticObstacles(center - Vec2d(ext), center + Vec2d(ext), static_boxes);
		for (const StaticBox2D& box : static_boxes) {
			Contact2D c;
			if (!IntersectRoundedTopBodyAabb(center, r, theta, box.min, box.max, c, 4u)) {
				continue;
			}
			const double score = c.penetration + (c.is_corner ? 0.0 : 1e-4);
			if (!found || score > best_score) {
				found = true;
				best_score = score;
				best_contact = c;
			}
		}

		if (!found || best_contact.penetration <= 1e-9) {
			break;
		}

		// Exact MTV positional separation along full-perimeter contact normal
		const Vec2d n = best_contact.normal;
		body_rb_.position.x += n.x * best_contact.penetration;
		body_rb_.position.y += n.y * best_contact.penetration;

		has_last_body_contact_ = true;
		last_body_contact_point_ = Vec3d(best_contact.point.x, best_contact.point.y, 0.0);
		last_body_contact_normal_ = Vec3d(n.x, n.y, 0.0);

		// Exact 2D rigid-body impulse at perimeter contact point `best_contact.point`
		const Vec2d rel(best_contact.point.x - body_rb_.position.x,
		                best_contact.point.y - body_rb_.position.y);
		const Vec2d v_contact(
			body_rb_.velocity.x - body_rb_.omega * rel.y,
			body_rb_.velocity.y + body_rb_.omega * rel.x);
		const double vn = Dot(v_contact, n);

		if (vn < 0.0) {
			const double r_cross_n = rel.x * n.y - rel.y * n.x;
			const double inv_mass_eff = (1.0 / body_rb_.mass) + (r_cross_n * r_cross_n) / body_rb_.moment_of_inertia;
			const double j = -(1.0 + kBounce) * vn / inv_mass_eff;
			body_rb_.velocity.x += (j * n.x) / body_rb_.mass;
			body_rb_.velocity.y += (j * n.y) / body_rb_.mass;
			body_rb_.omega += (j * r_cross_n) / body_rb_.moment_of_inertia;
			max_impulse = std::max(max_impulse, std::abs(j));
		}
	}

	if (max_impulse > 1e-3) {
		events.pod_impacts.push_back({ body_rb_.position, max_impulse });
	}
}

void Pod::UpdatePosition(double secs, const PodControlInput& input,
	ICollisionWorld& world, WorldEvents& events, Rng& rng) {

	UpdateDigging(secs, input, world, events, rng);
	UpdateExhaust(secs, events, rng);

	const double turn_tau = std::max(std::abs(desired_rotation_y_ - rotation_y_) / constants::kPi, 0.2) * 0.2;
	SmoothTo(rotation_y_, desired_rotation_y_, secs, turn_tau);

	body_rb_.UpdatePosition(secs);
	body_rb_.position.z = 0.0;
	ResolveBodyBlockCollisions(world, events);

	on_ground_counter_ = std::max(0.0, on_ground_counter_ - secs);

	propeller_.UpdatePosition(secs, input, stats_, GetCorrectiveAlpha());
	drill_.UpdatePosition(secs);
	tracks_.UpdatePosition(secs, CurrentPose(), world);
}

void Pod::UpdateShowcase(double secs, bool spin_propeller, double drill_fold_target,
	double track_cycle_speed, bool facing_left) {
	desired_rotation_y_ = facing_left ? constants::kPi : 0.0;
	const double turn_tau = std::max(std::abs(desired_rotation_y_ - rotation_y_) / constants::kPi, 0.2) * 0.2;
	SmoothTo(rotation_y_, desired_rotation_y_, secs, turn_tau);

	PodControlInput prop_in{};
	prop_in.thrust = spin_propeller;
	propeller_.SetDefaultFoldState(!spin_propeller);
	propeller_.UpdateVelocity(secs, prop_in, stats_, body_rb_);
	propeller_.UpdatePosition(secs, prop_in, stats_, 0.0);

	drill_.SetFoldTarget(drill_fold_target);
	drill_.UpdatePosition(secs);

	tracks_.UpdateShowcase(secs, CurrentPose(), track_cycle_speed);
}

void Pod::EmitTriangles(std::vector<Triangle>& dst) const {
	const PodPoseRef pose = CurrentPose();
	const Mat4d body_xform = pose.mat_t * pose.mat_z * pose.mat_y;

	const int32_t slot_map[6] = {
		mtls_.body_side_pos,
		mtls_.body_side_neg,
		mtls_.body_roof,
		mtls_.chassis,
		mtls_.headlight_housing,
		mtls_.headlight_reflector,
	};
	dst.reserve(dst.size() + body_local_tris_.size());
	for (const Triangle& local_t : body_local_tris_) {
		Triangle t = local_t.Transformed(body_xform);
		const int32_t slot = local_t.material_id;
		t.material_id = (slot >= 0 && slot < 6) ? slot_map[slot] : mtls_.chassis;
		dst.push_back(t);
	}
	propeller_.EmitTriangles(dst, body_xform, mtls_);
	drill_.EmitTriangles(dst, body_xform, mtls_);
	tracks_.EmitTriangles(dst, pose, mtls_);
}

void Pod::EmitHeadlights(RenderScene& scene) const {
	const Mat4d body_xform = MatrixT() * MatrixZ() * MatrixY();
	const double r = stats_.body_radius;
	const double sx = r * kHeadlightApexXFactor + kHeadlightBulbOffsetX; // inside the opaque spotlight cone
	const double sy = r * kHeadlightLocalYFactor;
	const double sz = r * kHeadlightLocalZFactor;

	scene.AddLight({ TransformPoint(body_xform, Vec3d(sx, sy, -sz)), 100.0 });
	scene.AddLight({ TransformPoint(body_xform, Vec3d(sx, sy,  sz)), 100.0 });
}

void Pod::EmitLights(RenderScene& scene, double fill_scale) const {
	scene.AddLight({ body_rb_.position + Vec3d( constants::kBlockWidth * 10.0, constants::kBlockHeight * 8.0, 50.0), 3000.0 * fill_scale });
	scene.AddLight({ body_rb_.position + Vec3d(-constants::kBlockWidth *  8.0, constants::kBlockHeight * 6.0, 20.0), 2000.0 * fill_scale });
	EmitHeadlights(scene);
}

} // namespace dg4
