#pragma once

#include "assets/mesh_primitives.hpp"
#include "core/math.hpp"
#include "world/pod/pod_controls.hpp"

#include <vector>

namespace dg4 {

// 50-blade iris-folding conical 3D drill (folds inward when flying, unfolds forward [+1] or downward [-1]).
class PodDrill {
public:
	PodDrill(double radius, int blade_count, const Mat4d& local_mount);

	void Reset() { fold_state_ = 0.0; fold_target_ = 0.0; }
	void SetFoldTarget(double target) { fold_target_ = target; }
	double GetFoldState() const { return fold_state_; }

	void UpdatePosition(double secs);
	void EmitTriangles(std::vector<Triangle>& dst, const Mat4d& body_transform, const PodMaterialIds& mtls) const;

private:
	double radius_ = 1.5;
	int blade_count_ = 50;
	double cone_angle_ = 50.0 * constants::kDegToRad;
	double attack_angle_ = 40.0 * constants::kDegToRad;
	Mat4d mount_transform_;

	double fold_state_ = 0.0;
	double fold_target_ = 0.0;

	std::vector<Triangle> blade_tris_;
	std::vector<Triangle> support_tris_;
};

} // namespace dg4
