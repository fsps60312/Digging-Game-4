#pragma once

#include "assets/mesh_primitives.hpp"
#include "core/aabb.hpp"
#include "core/math.hpp"

#include <cstdint>
#include <vector>

namespace dg4 {

// Compact 32-byte binary BVH node (intermediate tree built by SBVH/SAH).
struct alignas(16) BVHNodeData {
	Vec3f mn{ FLT_MAX, FLT_MAX, FLT_MAX };
	int32_t left_first = -1; // internal (count == 0): left child (right = left_first + 1); leaf: first tri
	Vec3f mx{ -FLT_MAX, -FLT_MAX, -FLT_MAX };
	int32_t count = 0;       // 0 = internal; > 0 = leaf triangle count
};
static_assert(sizeof(BVHNodeData) == 32, "BVHNodeData must be 32 bytes for std430");

// Compact 64-byte SoA 4-wide BVH node with conservative FP16 child AABBs (1 L3 cache line).
struct alignas(16) BVH4NodeData {
	Vec4u bx{ 0u, 0u, 0u, 0u };
	Vec4u by{ 0u, 0u, 0u, 0u };
	Vec4u bz{ 0u, 0u, 0u, 0u };
	Vec4i child{ 0, 0, 0, 0 }; // 0 = empty, >0 = internal BVH4 node, <0 = ~((count << 24) | first_tri)
};
static_assert(sizeof(BVH4NodeData) == 64, "BVH4NodeData must be 64 bytes");

struct CpuRayHit {
	int32_t tri_index = -1;
	float t = FLT_MAX;
	Vec2f bary{ 0.0f, 0.0f };
};

// Instance-based SAH/SBVH + BVH4 builder (zero global state, reusable scratch buffers).
class BVHBuilder {
public:
	bool enable_sbvh = true;

	// Reorders `triangles` into BVH leaf order (may duplicate refs when SBVH splits are active)
	// and builds `bvh2_nodes` + collapsed `bvh4_nodes`.
	void Build(std::vector<Triangle>& triangles);

	const std::vector<BVHNodeData>& Nodes2() const { return bvh2_nodes_; }
	const std::vector<BVH4NodeData>& Nodes4() const { return bvh4_nodes_; }

	// Structural invariants (used in debug builds & unit tests)
	bool VerifyBVH2(size_t tri_count, int& out_max_depth) const;
	bool VerifyBVH4(size_t tri_count, int& out_max_depth) const;

	// CPU reference BVH4 ray intersection (mirrors shaders/raytrace.comp for headless verification)
	CpuRayHit TraceRayBVH4(const std::vector<Triangle>& sorted_triangles,
		const Vec3f& origin, const Vec3f& dir) const;

private:
	struct TriRef {
		Vec3f mn;
		Vec3f mx;
		int32_t tri_id;
	};

	void BuildNode(
		int32_t id,
		int32_t ref_begin,
		int32_t ref_count,
		const std::vector<Triangle>& src_triangles,
		int depth,
		float root_area,
		int& spatial_budget);

	int32_t CollapseToBVH4(int32_t bvh2_id);

	int VerifyNode2(int32_t id, int depth, size_t tri_count, int& max_depth, bool& ok) const;
	int VerifyNode4(int32_t id, int depth, size_t tri_count, int& max_depth, bool& ok) const;

	std::vector<BVHNodeData> bvh2_nodes_;
	std::vector<BVH4NodeData> bvh4_nodes_;
	std::vector<TriRef> ref_stack_;
	std::vector<TriRef> scratch_left_;
	std::vector<TriRef> scratch_right_;
	std::vector<int32_t> leaf_tri_ids_;
	std::vector<Triangle> sorted_triangles_;
	int32_t node_count_ = 0;
};

} // namespace dg4
