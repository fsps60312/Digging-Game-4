#include "world/pod/pod_drill.hpp"

#include "core/constants.hpp"

#include <algorithm>
#include <cmath>

namespace dg4 {

PodDrill::PodDrill(double radius, int blade_count, const Mat4d& local_mount)
	: radius_(radius), blade_count_(blade_count), mount_transform_(local_mount) {
	const double r = radius_ / std::cos(cone_angle_);
	const Vec3d vs[4] = {
		Vec3d(0.0, 0.0, 0.0),
		Vec3d(r, 0.0, 0.0),
		Vec3d(r, r / 7.0, 0.0),
		Vec3d(0.0, r / 30.0, 0.0),
	};
	blade_tris_ = {
		Triangle(vs[0], vs[1], vs[2], 0),
		Triangle(vs[0], vs[2], vs[3], 0),
		Triangle(vs[2], vs[1], vs[0], 0),
		Triangle(vs[3], vs[2], vs[0], 0),
	};

	const double support_thickness = r / 100.0;
	support_tris_ = MakeCubeTriangles(Vec3d(r / 4.0, support_thickness, support_thickness), 0);
}

void PodDrill::UpdatePosition(double secs) {
	constexpr double kFoldSpeed = 2.0;
	if (fold_target_ > fold_state_) {
		fold_state_ = std::min(fold_target_, fold_state_ + kFoldSpeed * secs);
	} else {
		fold_state_ = std::max(fold_target_, fold_state_ - kFoldSpeed * secs);
	}
}

void PodDrill::EmitTriangles(std::vector<Triangle>& dst, const Mat4d& body_transform,
	const PodMaterialIds& mtls) const {

	constexpr double kRatio = 0.3;
	const Mat4d dir_xform = (fold_state_ > 0.0)
		? Mat4d::Identity()
		: Rotate(Vec3d(0.0, 0.0, 1.0), -90.0 * constants::kDegToRad);

	double blade_fold = 0.0;
	Mat4d drill_local;
	if ((1.0 - std::abs(fold_state_)) < kRatio) {
		blade_fold = (1.0 - std::abs(fold_state_)) / kRatio;
		drill_local = dir_xform * mount_transform_;
	} else {
		const double f = ((1.0 - std::abs(fold_state_)) - kRatio) / (1.0 - kRatio);
		blade_fold = 1.0;
		drill_local = dir_xform * mount_transform_ * Translate(Vec3d(0.0, 0.0, -f * radius_ / std::cos(cone_angle_)));
	}

	const Mat4d drill_world = body_transform * drill_local;

	const double r = radius_ / std::cos(cone_angle_);
	const double angle = cone_angle_ + blade_fold * (constants::kHalfPi - cone_angle_);
	const Mat4d blade_local =
		Translate(Vec3d(0.5 * r * std::cos(angle), 0.0, 0.5 * r * std::sin(angle))) *
		Rotate(Vec3d(0.0, 1.0, 0.0), angle) *
		Translate(Vec3d(-r * 0.5, 0.0, 0.0)) *
		Rotate(Vec3d(1.0, 0.0, 0.0), attack_angle_);
	const Mat4d support_local =
		Rotate(Vec3d(0.0, 1.0, 0.0), -angle) *
		Translate(Vec3d(r * 0.25, 0.0, 0.0));

	for (int i = 0; i < blade_count_; ++i) {
		const double a = constants::kTwoPi * i / blade_count_;
		const Mat4d rot_z = drill_world * Rotate(Vec3d(0.0, 0.0, 1.0), a);
		EmitTransformedTriangles(dst, blade_tris_, rot_z * blade_local, mtls.drill_blade);
		EmitTransformedTriangles(dst, support_tris_, rot_z * support_local, mtls.drill_support);
	}
}

} // namespace dg4
