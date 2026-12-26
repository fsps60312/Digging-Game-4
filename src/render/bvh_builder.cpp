#include "render/bvh_builder.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>

namespace dg4 {

namespace {

constexpr int kNumObjectBins = 12;
constexpr int kNumSpatialBins = 8;
constexpr int kMaxDepth = 31;
constexpr int kMaxSpatialDepth = 12;
constexpr float kSpatialAlpha = 5e-4f;

struct ObjectBin {
	Vec3f mn{ FLT_MAX, FLT_MAX, FLT_MAX };
	Vec3f mx{ -FLT_MAX, -FLT_MAX, -FLT_MAX };
	int count = 0;

	void Add(const Vec3f& bmn, const Vec3f& bmx) {
		mn = Min(mn, bmn);
		mx = Max(mx, bmx);
		++count;
	}
};

struct SpatialBin {
	Vec3f mn{ FLT_MAX, FLT_MAX, FLT_MAX };
	Vec3f mx{ -FLT_MAX, -FLT_MAX, -FLT_MAX };
	int enter = 0;
	int exit = 0;

	void Expand(const Vec3f& bmn, const Vec3f& bmx) {
		mn = Min(mn, bmn);
		mx = Max(mx, bmx);
	}
};

void SplitTriangleBox(
	const Triangle& tri,
	const Vec3f& ref_mn,
	const Vec3f& ref_mx,
	int axis,
	float plane_pos,
	Vec3f& out_l_mn, Vec3f& out_l_mx,
	Vec3f& out_r_mn, Vec3f& out_r_mx) {

	out_l_mn = Vec3f(FLT_MAX);
	out_l_mx = Vec3f(-FLT_MAX);
	out_r_mn = Vec3f(FLT_MAX);
	out_r_mx = Vec3f(-FLT_MAX);

	const Vec3f v[3] = { Vec3f(tri.v[0]), Vec3f(tri.v[1]), Vec3f(tri.v[2]) };

	for (int i = 0; i < 3; ++i) {
		const Vec3f& a = v[i];
		const Vec3f& b = v[(i + 1) % 3];
		const float da = a[axis];
		const float db = b[axis];

		if (da <= plane_pos) {
			out_l_mn = Min(out_l_mn, a);
			out_l_mx = Max(out_l_mx, a);
		}
		if (da >= plane_pos) {
			out_r_mn = Min(out_r_mn, a);
			out_r_mx = Max(out_r_mx, a);
		}
		if ((da < plane_pos && db > plane_pos) || (da > plane_pos && db < plane_pos)) {
			const float t = (plane_pos - da) / (db - da);
			Vec3f hit = a + (b - a) * t;
			hit[axis] = plane_pos;
			out_l_mn = Min(out_l_mn, hit);
			out_l_mx = Max(out_l_mx, hit);
			out_r_mn = Min(out_r_mn, hit);
			out_r_mx = Max(out_r_mx, hit);
		}
	}

	out_l_mn = Max(out_l_mn, ref_mn);
	out_l_mx = Min(out_l_mx, ref_mx);
	out_l_mx[axis] = std::min(out_l_mx[axis], plane_pos);

	out_r_mn = Max(out_r_mn, ref_mn);
	out_r_mx = Min(out_r_mx, ref_mx);
	out_r_mn[axis] = std::max(out_r_mn[axis], plane_pos);

	if (out_l_mn.x > out_l_mx.x || out_l_mn.y > out_l_mx.y || out_l_mn.z > out_l_mx.z) {
		out_l_mn = ref_mn;
		out_l_mx = ref_mx;
		out_l_mx[axis] = std::min(out_l_mx[axis], plane_pos);
	}
	if (out_r_mn.x > out_r_mx.x || out_r_mn.y > out_r_mx.y || out_r_mn.z > out_r_mx.z) {
		out_r_mn = ref_mn;
		out_r_mx = ref_mx;
		out_r_mn[axis] = std::max(out_r_mn[axis], plane_pos);
	}
}

void IntersectTriangleCpu(const Triangle& tri, int32_t idx, const Vec3f& orig, const Vec3f& dir, CpuRayHit& hit) {
	const Vec3f v0(tri.v[0]);
	const Vec3f e1 = Vec3f(tri.v[1]) - v0;
	const Vec3f e2 = Vec3f(tri.v[2]) - v0;

	const Vec3f pvec = Cross(dir, e2);
	const float det = Dot(e1, pvec);
	if (det <= 1e-8f) return;

	const float inv_det = 1.0f / det;
	const Vec3f o = orig - v0;
	const float s1 = Dot(o, pvec) * inv_det;
	if (s1 < 0.0f || s1 > 1.0f) return;

	const Vec3f qvec = Cross(o, e1);
	const float s2 = Dot(dir, qvec) * inv_det;
	if (s2 < 0.0f || s1 + s2 > 1.0f) return;

	const float t = Dot(e2, qvec) * inv_det;
	if (t > 0.0f && t < hit.t) {
		hit.tri_index = idx;
		hit.t = t;
		hit.bary = Vec2f(s1, s2);
	}
}

} // namespace

void BVHBuilder::Build(std::vector<Triangle>& triangles) {
	const int n = static_cast<int>(triangles.size());
	if (n == 0) {
		bvh2_nodes_.assign(2, BVHNodeData());
		bvh4_nodes_.assign(1, BVH4NodeData());
		return;
	}

	int spatial_budget = enable_sbvh ? std::max(64, n / 3) : 0;
	const int max_refs = n + spatial_budget;
	const int max_nodes = std::max(2, 2 * max_refs + 4);
	bvh2_nodes_.clear();
	bvh2_nodes_.reserve(static_cast<size_t>(max_nodes));
	bvh2_nodes_.resize(2);
	node_count_ = 2; // 0 = root, 1 = padding so sibling pairs are even/odd aligned

	ref_stack_.clear();
	ref_stack_.reserve(static_cast<size_t>(max_refs));
	ref_stack_.resize(static_cast<size_t>(n));
	Vec3f root_mn(FLT_MAX), root_mx(-FLT_MAX);
	for (int i = 0; i < n; ++i) {
		AABB box;
		box.Expand(Vec3f(triangles[static_cast<size_t>(i)].v[0]));
		box.Expand(Vec3f(triangles[static_cast<size_t>(i)].v[1]));
		box.Expand(Vec3f(triangles[static_cast<size_t>(i)].v[2]));
		ref_stack_[static_cast<size_t>(i)] = { box.mn, box.mx, i };
		root_mn = Min(root_mn, box.mn);
		root_mx = Max(root_mx, box.mx);
	}
	const float root_area = AABB::SurfaceArea(root_mn, root_mx);

	leaf_tri_ids_.clear();
	leaf_tri_ids_.reserve(static_cast<size_t>(max_refs));

	BuildNode(0, 0, n, triangles, 0, root_area, spatial_budget);
	assert(ref_stack_.empty());

	sorted_triangles_.clear();
	sorted_triangles_.reserve(leaf_tri_ids_.size());
	for (int32_t tid : leaf_tri_ids_) {
		sorted_triangles_.push_back(triangles[static_cast<size_t>(tid)]);
	}
	triangles.swap(sorted_triangles_);

	bvh4_nodes_.clear();
	bvh4_nodes_.reserve(std::max<size_t>(1, bvh2_nodes_.size() / 2));
	CollapseToBVH4(0);
}

void BVHBuilder::BuildNode(
	int32_t id,
	int32_t ref_begin,
	int32_t ref_count,
	const std::vector<Triangle>& src_triangles,
	int depth,
	float root_area,
	int& spatial_budget) {

	assert(ref_count > 0);
	assert(static_cast<size_t>(ref_begin + ref_count) == ref_stack_.size());
	TriRef* refs = ref_stack_.data() + ref_begin;

	Vec3f b_mn(FLT_MAX), b_mx(-FLT_MAX);
	Vec3f c_mn(FLT_MAX), c_mx(-FLT_MAX);
	for (int32_t i = 0; i < ref_count; ++i) {
		b_mn = Min(b_mn, refs[i].mn);
		b_mx = Max(b_mx, refs[i].mx);
		const Vec3f c = (refs[i].mn + refs[i].mx) * 0.5f;
		c_mn = Min(c_mn, c);
		c_mx = Max(c_mx, c);
	}

	auto make_leaf = [&]() {
		BVHNodeData& node = bvh2_nodes_[static_cast<size_t>(id)];
		node.mn = b_mn;
		node.mx = b_mx;
		node.left_first = static_cast<int32_t>(leaf_tri_ids_.size());
		node.count = ref_count;
		for (int32_t i = 0; i < ref_count; ++i) {
			leaf_tri_ids_.push_back(refs[i].tri_id);
		}
		ref_stack_.resize(static_cast<size_t>(ref_begin));
	};

	if (ref_count <= 4 || depth >= kMaxDepth) {
		make_leaf();
		return;
	}

	// 1. Evaluate Binned Object Split (single-pass 3-axis binning on centroids)
	int obj_axis = -1;
	int obj_split_bin = -1;
	float obj_cost = FLT_MAX;
	float obj_scale = 0.0f;
	float obj_c_min = 0.0f;
	Vec3f obj_l_mn(FLT_MAX), obj_l_mx(-FLT_MAX);
	Vec3f obj_r_mn(FLT_MAX), obj_r_mx(-FLT_MAX);

	bool active[3]{};
	float axis_scale[3]{};
	float axis_c_min[3]{};
	ObjectBin bins[3][kNumObjectBins];
	bool any_active = false;
	for (int axis = 0; axis < 3; ++axis) {
		const float extent = c_mx[axis] - c_mn[axis];
		if (extent > 1e-6f) {
			active[axis] = true;
			axis_scale[axis] = static_cast<float>(kNumObjectBins) / extent;
			axis_c_min[axis] = c_mn[axis];
			any_active = true;
		}
	}

	if (any_active) {
		for (int32_t i = 0; i < ref_count; ++i) {
			const Vec3f& rmn = refs[i].mn;
			const Vec3f& rmx = refs[i].mx;
			const Vec3f c = (rmn + rmx) * 0.5f;
			for (int axis = 0; axis < 3; ++axis) {
				if (!active[axis]) continue;
				const int b = Clamp(static_cast<int>((c[axis] - axis_c_min[axis]) * axis_scale[axis]), 0, kNumObjectBins - 1);
				bins[axis][b].Add(rmn, rmx);
			}
		}

		for (int axis = 0; axis < 3; ++axis) {
			if (!active[axis]) continue;
			Vec3f left_mn[kNumObjectBins - 1];
			Vec3f left_mx[kNumObjectBins - 1];
			float left_area[kNumObjectBins - 1];
			int left_count[kNumObjectBins - 1];
			Vec3f l_mn(FLT_MAX), l_mx(-FLT_MAX);
			int l_cnt = 0;
			for (int b = 0; b < kNumObjectBins - 1; ++b) {
				if (bins[axis][b].count > 0) {
					l_mn = Min(l_mn, bins[axis][b].mn);
					l_mx = Max(l_mx, bins[axis][b].mx);
					l_cnt += bins[axis][b].count;
				}
				left_mn[b] = l_mn;
				left_mx[b] = l_mx;
				left_count[b] = l_cnt;
				left_area[b] = l_cnt > 0 ? AABB::SurfaceArea(l_mn, l_mx) : 0.0f;
			}

			Vec3f r_mn(FLT_MAX), r_mx(-FLT_MAX);
			int r_cnt = 0;
			for (int b = kNumObjectBins - 1; b > 0; --b) {
				if (bins[axis][b].count > 0) {
					r_mn = Min(r_mn, bins[axis][b].mn);
					r_mx = Max(r_mx, bins[axis][b].mx);
					r_cnt += bins[axis][b].count;
				}
				const int split = b - 1;
				if (left_count[split] > 0 && r_cnt > 0) {
					const float cost = static_cast<float>(left_count[split]) * left_area[split] +
					                   static_cast<float>(r_cnt) * AABB::SurfaceArea(r_mn, r_mx);
					if (cost < obj_cost) {
						obj_cost = cost;
						obj_axis = axis;
						obj_split_bin = split;
						obj_scale = axis_scale[axis];
						obj_c_min = axis_c_min[axis];
						obj_l_mn = left_mn[split];
						obj_l_mx = left_mx[split];
						obj_r_mn = r_mn;
						obj_r_mx = r_mx;
					}
				}
			}
		}
	}

	// 2. Evaluate Binned Spatial Split (SBVH)
	int sp_axis = -1;
	float sp_plane = 0.0f;
	float sp_cost = FLT_MAX;
	Vec3f sp_l_mn(FLT_MAX), sp_l_mx(-FLT_MAX);
	Vec3f sp_r_mn(FLT_MAX), sp_r_mx(-FLT_MAX);
	int sp_l_cnt = 0, sp_r_cnt = 0;

	if (enable_sbvh && depth < kMaxSpatialDepth && spatial_budget > 0 && obj_axis != -1 && root_area > 0.0f) {
		const float ov_area = AABB::OverlapArea(obj_l_mn, obj_l_mx, obj_r_mn, obj_r_mx);
		if (ov_area > kSpatialAlpha * root_area) {
			for (int axis = 0; axis < 3; ++axis) {
				const float extent = b_mx[axis] - b_mn[axis];
				if (extent <= 1e-6f) continue;

				const float bin_width = extent / static_cast<float>(kNumSpatialBins);
				const float inv_bin_width = static_cast<float>(kNumSpatialBins) / extent;
				const float a_min = b_mn[axis];

				SpatialBin sbins[kNumSpatialBins];
				for (int32_t i = 0; i < ref_count; ++i) {
					const TriRef& ref = refs[i];
					int b0 = Clamp(static_cast<int>((ref.mn[axis] - a_min) * inv_bin_width), 0, kNumSpatialBins - 1);
					int b1 = Clamp(static_cast<int>((ref.mx[axis] - a_min) * inv_bin_width), b0, kNumSpatialBins - 1);

					sbins[b0].enter++;
					sbins[b1].exit++;

					if (b0 == b1) {
						sbins[b0].Expand(ref.mn, ref.mx);
					} else {
						Vec3f cur_mn = ref.mn;
						Vec3f cur_mx = ref.mx;
						const Triangle& tri = src_triangles[static_cast<size_t>(ref.tri_id)];
						for (int b = b0; b < b1; ++b) {
							const float plane = a_min + static_cast<float>(b + 1) * bin_width;
							Vec3f l_mn, l_mx, r_mn, r_mx;
							SplitTriangleBox(tri, cur_mn, cur_mx, axis, plane, l_mn, l_mx, r_mn, r_mx);
							sbins[b].Expand(l_mn, l_mx);
							cur_mn = r_mn;
							cur_mx = r_mx;
						}
						sbins[b1].Expand(cur_mn, cur_mx);
					}
				}

				Vec3f left_mn[kNumSpatialBins - 1];
				Vec3f left_mx[kNumSpatialBins - 1];
				float left_area[kNumSpatialBins - 1];
				int left_count[kNumSpatialBins - 1];
				Vec3f l_mn(FLT_MAX), l_mx(-FLT_MAX);
				int l_cnt = 0;
				for (int b = 0; b < kNumSpatialBins - 1; ++b) {
					l_cnt += sbins[b].enter;
					if (sbins[b].mn.x <= sbins[b].mx.x) {
						l_mn = Min(l_mn, sbins[b].mn);
						l_mx = Max(l_mx, sbins[b].mx);
					}
					left_mn[b] = l_mn;
					left_mx[b] = l_mx;
					left_count[b] = l_cnt;
					left_area[b] = (l_cnt > 0 && l_mn.x <= l_mx.x) ? AABB::SurfaceArea(l_mn, l_mx) : 0.0f;
				}

				Vec3f r_mn(FLT_MAX), r_mx(-FLT_MAX);
				int r_cnt = 0;
				for (int b = kNumSpatialBins - 1; b > 0; --b) {
					r_cnt += sbins[b].exit;
					if (sbins[b].mn.x <= sbins[b].mx.x) {
						r_mn = Min(r_mn, sbins[b].mn);
						r_mx = Max(r_mx, sbins[b].mx);
					}
					const int split = b - 1;
					const int lc = left_count[split];
					const int rc = r_cnt;
					const int extra_refs = lc + rc - ref_count;
					if (lc > 0 && rc > 0 && (lc < ref_count || rc < ref_count) && extra_refs <= spatial_budget) {
						const float r_area = (r_mn.x <= r_mx.x) ? AABB::SurfaceArea(r_mn, r_mx) : 0.0f;
						const float cost = static_cast<float>(lc) * left_area[split] + static_cast<float>(rc) * r_area;
						if (cost < sp_cost) {
							sp_cost = cost;
							sp_axis = axis;
							sp_plane = a_min + static_cast<float>(split + 1) * bin_width;
							sp_l_mn = left_mn[split];
							sp_l_mx = left_mx[split];
							sp_r_mn = r_mn;
							sp_r_mx = r_mx;
							sp_l_cnt = lc;
							sp_r_cnt = rc;
						}
					}
				}
			}
		}
	}

	const bool use_spatial = (sp_axis != -1 && sp_cost < obj_cost);
	const float best_cost = use_spatial ? sp_cost : obj_cost;

	const float parent_area = AABB::SurfaceArea(b_mn, b_mx);
	if (ref_count <= 8 && ((obj_axis == -1 && sp_axis == -1) || best_cost >= static_cast<float>(ref_count) * parent_area)) {
		make_leaf();
		return;
	}

	// Partition so RIGHT sits in [ref_begin .. ref_begin + r_cnt) and LEFT sits on top of ref_stack_
	// in [ref_begin + r_cnt .. ref_begin + r_cnt + l_cnt).
	int32_t l_cnt = 0;
	int32_t r_cnt = 0;

	if (use_spatial) {
		scratch_left_.clear();
		scratch_right_.clear();

		Vec3f cur_l_mn = sp_l_mn, cur_l_mx = sp_l_mx;
		Vec3f cur_r_mn = sp_r_mn, cur_r_mx = sp_r_mx;
		int cur_lc = sp_l_cnt, cur_rc = sp_r_cnt;
		int dups_used = 0;

		for (int32_t i = 0; i < ref_count; ++i) {
			const TriRef& ref = refs[i];
			if (ref.mx[sp_axis] <= sp_plane) {
				scratch_left_.push_back(ref);
			} else if (ref.mn[sp_axis] >= sp_plane) {
				scratch_right_.push_back(ref);
			} else {
				const Vec3f ul_mn = Min(cur_l_mn, ref.mn);
				const Vec3f ul_mx = Max(cur_l_mx, ref.mx);
				const Vec3f ur_mn = Min(cur_r_mn, ref.mn);
				const Vec3f ur_mx = Max(cur_r_mx, ref.mx);

				const float area_l = AABB::SurfaceArea(cur_l_mn, cur_l_mx);
				const float area_r = AABB::SurfaceArea(cur_r_mn, cur_r_mx);
				const float c_both = area_l * static_cast<float>(cur_lc) + area_r * static_cast<float>(cur_rc);
				const float c_left = AABB::SurfaceArea(ul_mn, ul_mx) * static_cast<float>(cur_lc) + area_r * static_cast<float>(cur_rc - 1);
				const float c_right = area_l * static_cast<float>(cur_lc - 1) + AABB::SurfaceArea(ur_mn, ur_mx) * static_cast<float>(cur_rc);

				if (c_left <= c_both && c_left <= c_right) {
					scratch_left_.push_back(ref);
					cur_l_mn = ul_mn;
					cur_l_mx = ul_mx;
					--cur_rc;
				} else if (c_right <= c_both) {
					scratch_right_.push_back(ref);
					cur_r_mn = ur_mn;
					cur_r_mx = ur_mx;
					--cur_lc;
				} else if (dups_used < spatial_budget) {
					Vec3f l_mn, l_mx, r_mn, r_mx;
					SplitTriangleBox(src_triangles[static_cast<size_t>(ref.tri_id)], ref.mn, ref.mx,
						sp_axis, sp_plane, l_mn, l_mx, r_mn, r_mx);
					scratch_left_.push_back({ l_mn, l_mx, ref.tri_id });
					scratch_right_.push_back({ r_mn, r_mx, ref.tri_id });
					++dups_used;
				} else {
					if (0.5f * (ref.mn[sp_axis] + ref.mx[sp_axis]) <= sp_plane) {
						scratch_left_.push_back(ref);
					} else {
						scratch_right_.push_back(ref);
					}
				}
			}
		}

		const int32_t sl = static_cast<int32_t>(scratch_left_.size());
		const int32_t sr = static_cast<int32_t>(scratch_right_.size());
		if (sl == 0 || sr == 0 || (sl >= ref_count && sr >= ref_count)) {
			l_cnt = ref_count / 2;
			r_cnt = ref_count - l_cnt;
		} else {
			l_cnt = sl;
			r_cnt = sr;
			const int net_dups = std::max(0, (l_cnt + r_cnt) - ref_count);
			spatial_budget = std::max(0, spatial_budget - net_dups);
			ref_stack_.resize(static_cast<size_t>(ref_begin + r_cnt + l_cnt));
			std::copy(scratch_right_.begin(), scratch_right_.end(), ref_stack_.begin() + ref_begin);
			std::copy(scratch_left_.begin(), scratch_left_.end(), ref_stack_.begin() + ref_begin + r_cnt);
		}
	} else {
		if (obj_axis != -1) {
			// In-place Hoare partition: RIGHT (b > obj_split_bin) at low indices, LEFT at high indices.
			int32_t i = 0;
			int32_t j = ref_count - 1;
			while (i <= j) {
				const float c = 0.5f * (refs[i].mn[obj_axis] + refs[i].mx[obj_axis]);
				const int b = Clamp(static_cast<int>((c - obj_c_min) * obj_scale), 0, kNumObjectBins - 1);
				if (b > obj_split_bin) {
					++i;
				} else {
					std::swap(refs[i], refs[j]);
					--j;
				}
			}
			r_cnt = i;
			l_cnt = ref_count - i;
		}
		if (l_cnt == 0 || r_cnt == 0) {
			l_cnt = ref_count / 2;
			r_cnt = ref_count - l_cnt;
		}
	}

	const int32_t lch_id = node_count_;
	node_count_ += 2;
	const int32_t rch_id = lch_id + 1;
	assert((lch_id & 1) == 0);
	bvh2_nodes_.resize(static_cast<size_t>(node_count_));

	BVHNodeData& node = bvh2_nodes_[static_cast<size_t>(id)];
	node.mn = b_mn;
	node.mx = b_mx;
	node.left_first = lch_id;
	node.count = 0;

	// Recurse LEFT first (top of ref_stack_), then RIGHT.
	BuildNode(lch_id, ref_begin + r_cnt, l_cnt, src_triangles, depth + 1, root_area, spatial_budget);
	BuildNode(rch_id, ref_begin, r_cnt, src_triangles, depth + 1, root_area, spatial_budget);
}

int32_t BVHBuilder::CollapseToBVH4(int32_t bvh2_id) {
	const int32_t my_id = static_cast<int32_t>(bvh4_nodes_.size());
	bvh4_nodes_.emplace_back();

	const BVHNodeData& root2 = bvh2_nodes_[static_cast<size_t>(bvh2_id)];
	int32_t children2[4];
	int num_children = 0;

	if (root2.count > 0) {
		children2[num_children++] = bvh2_id;
	} else {
		children2[num_children++] = root2.left_first;
		children2[num_children++] = root2.left_first + 1;

		while (num_children < 4) {
			int best_slot = -1;
			float best_area = -1.0f;
			for (int i = 0; i < num_children; ++i) {
				const BVHNodeData& cn = bvh2_nodes_[static_cast<size_t>(children2[i])];
				if (cn.count == 0) {
					const float area = AABB::SurfaceArea(cn.mn, cn.mx);
					if (area > best_area) {
						best_area = area;
						best_slot = i;
					}
				}
			}
			if (best_slot == -1) break;
			const BVHNodeData& exp = bvh2_nodes_[static_cast<size_t>(children2[best_slot])];
			children2[best_slot] = exp.left_first;
			children2[num_children++] = exp.left_first + 1;
		}
	}

	BVH4NodeData out;
	uint16_t mnx[4]{}, mxx[4]{};
	uint16_t mny[4]{}, mxy[4]{};
	uint16_t mnz[4]{}, mxz[4]{};
	for (int k = 0; k < num_children; ++k) {
		const BVHNodeData& cn = bvh2_nodes_[static_cast<size_t>(children2[k])];
		mnx[k] = FloatToHalfConservative(cn.mn.x, true);
		mny[k] = FloatToHalfConservative(cn.mn.y, true);
		mnz[k] = FloatToHalfConservative(cn.mn.z, true);
		mxx[k] = FloatToHalfConservative(cn.mx.x, false);
		mxy[k] = FloatToHalfConservative(cn.mx.y, false);
		mxz[k] = FloatToHalfConservative(cn.mx.z, false);
		if (cn.count > 0) {
			assert(cn.count <= 127 && cn.left_first <= 0xFFFFFF);
			const uint32_t packed = (static_cast<uint32_t>(cn.count) << 24u) | static_cast<uint32_t>(cn.left_first);
			out.child[k] = static_cast<int32_t>(~packed);
		} else {
			out.child[k] = CollapseToBVH4(children2[k]);
		}
	}

	out.bx = Vec4u(PackHalfPair(mnx[0], mnx[1]), PackHalfPair(mnx[2], mnx[3]),
	               PackHalfPair(mxx[0], mxx[1]), PackHalfPair(mxx[2], mxx[3]));
	out.by = Vec4u(PackHalfPair(mny[0], mny[1]), PackHalfPair(mny[2], mny[3]),
	               PackHalfPair(mxy[0], mxy[1]), PackHalfPair(mxy[2], mxy[3]));
	out.bz = Vec4u(PackHalfPair(mnz[0], mnz[1]), PackHalfPair(mnz[2], mnz[3]),
	               PackHalfPair(mxz[0], mxz[1]), PackHalfPair(mxz[2], mxz[3]));

	bvh4_nodes_[static_cast<size_t>(my_id)] = out;
	return my_id;
}

int BVHBuilder::VerifyNode2(int32_t id, int depth, size_t tri_count, int& max_depth, bool& ok) const {
	max_depth = std::max(max_depth, depth);
	if (id < 0 || static_cast<size_t>(id) >= bvh2_nodes_.size()) {
		ok = false;
		return 0;
	}
	const BVHNodeData& node = bvh2_nodes_[static_cast<size_t>(id)];
	if (node.count > 0) {
		if (node.left_first < 0 || static_cast<size_t>(node.left_first + node.count) > tri_count) {
			ok = false;
		}
		return 1;
	}
	if ((node.left_first & 1) != 0 || static_cast<size_t>(node.left_first + 1) >= bvh2_nodes_.size()) {
		ok = false;
		return 1;
	}
	return 1 + VerifyNode2(node.left_first, depth + 1, tri_count, max_depth, ok)
	         + VerifyNode2(node.left_first + 1, depth + 1, tri_count, max_depth, ok);
}

int BVHBuilder::VerifyNode4(int32_t id, int depth, size_t tri_count, int& max_depth, bool& ok) const {
	max_depth = std::max(max_depth, depth);
	if (id < 0 || static_cast<size_t>(id) >= bvh4_nodes_.size()) {
		ok = false;
		return 0;
	}
	const BVH4NodeData& node = bvh4_nodes_[static_cast<size_t>(id)];
	int visited = 1;
	for (int k = 0; k < 4; ++k) {
		const int32_t c = node.child[k];
		if (c == 0) continue;
		if (c < 0) {
			const uint32_t u = ~static_cast<uint32_t>(c);
			const int32_t first = static_cast<int32_t>(u & 0xFFFFFFu);
			const int32_t cnt = static_cast<int32_t>(u >> 24u);
			if (cnt <= 0 || cnt > 127 || first < 0 || static_cast<size_t>(first + cnt) > tri_count) {
				ok = false;
			}
			max_depth = std::max(max_depth, depth + 1);
		} else {
			visited += VerifyNode4(c, depth + 1, tri_count, max_depth, ok);
		}
	}
	return visited;
}

bool BVHBuilder::VerifyBVH2(size_t tri_count, int& out_max_depth) const {
	out_max_depth = 0;
	if (tri_count == 0) return !bvh2_nodes_.empty();
	bool ok = true;
	const int visited = VerifyNode2(0, 0, tri_count, out_max_depth, ok);
	return ok && (visited + 1 == static_cast<int>(bvh2_nodes_.size())) && out_max_depth <= kMaxDepth;
}

bool BVHBuilder::VerifyBVH4(size_t tri_count, int& out_max_depth) const {
	out_max_depth = 0;
	if (tri_count == 0) return !bvh4_nodes_.empty();
	bool ok = true;
	const int visited = VerifyNode4(0, 0, tri_count, out_max_depth, ok);
	return ok && (visited == static_cast<int>(bvh4_nodes_.size())) && out_max_depth <= 20;
}

CpuRayHit BVHBuilder::TraceRayBVH4(const std::vector<Triangle>& sorted_triangles,
	const Vec3f& origin, const Vec3f& dir) const {
	CpuRayHit hit;
	if (sorted_triangles.empty() || bvh4_nodes_.empty()) return hit;

	auto safe_inv = [](float d) {
		return std::abs(d) < 1e-12f ? (d >= 0.0f ? 1e12f : -1e12f) : (1.0f / d);
	};
	const Vec3f inv_dir(safe_inv(dir.x), safe_inv(dir.y), safe_inv(dir.z));

	int32_t stack_c[64];
	float stack_t[64];
	int sp = 0;
	int32_t cur = 0;

	auto unpack_axis = [](const Vec4u& b, float mn_out[4], float mx_out[4]) {
		mn_out[0] = HalfToFloat(static_cast<uint16_t>(b.x & 0xFFFFu));
		mn_out[1] = HalfToFloat(static_cast<uint16_t>(b.x >> 16u));
		mn_out[2] = HalfToFloat(static_cast<uint16_t>(b.y & 0xFFFFu));
		mn_out[3] = HalfToFloat(static_cast<uint16_t>(b.y >> 16u));
		mx_out[0] = HalfToFloat(static_cast<uint16_t>(b.z & 0xFFFFu));
		mx_out[1] = HalfToFloat(static_cast<uint16_t>(b.z >> 16u));
		mx_out[2] = HalfToFloat(static_cast<uint16_t>(b.w & 0xFFFFu));
		mx_out[3] = HalfToFloat(static_cast<uint16_t>(b.w >> 16u));
	};

	while (true) {
		if (cur < 0) {
			const uint32_t u = ~static_cast<uint32_t>(cur);
			const int32_t first = static_cast<int32_t>(u & 0xFFFFFFu);
			const int32_t end = first + static_cast<int32_t>(u >> 24u);
			for (int32_t i = first; i < end; ++i) {
				IntersectTriangleCpu(sorted_triangles[static_cast<size_t>(i)], i, origin, dir, hit);
			}
		} else {
			const BVH4NodeData& node = bvh4_nodes_[static_cast<size_t>(cur)];
			float mnx[4], mxx[4], mny[4], mxy[4], mnz[4], mxz[4];
			unpack_axis(node.bx, mnx, mxx);
			unpack_axis(node.by, mny, mxy);
			unpack_axis(node.bz, mnz, mxz);

			int32_t best_c = 0;
			float best_t = FLT_MAX;
			for (int k = 0; k < 4; ++k) {
				const int32_t ch = node.child[k];
				if (ch == 0) continue;
				const float tx1 = (mnx[k] - origin.x) * inv_dir.x;
				const float tx2 = (mxx[k] - origin.x) * inv_dir.x;
				const float ty1 = (mny[k] - origin.y) * inv_dir.y;
				const float ty2 = (mxy[k] - origin.y) * inv_dir.y;
				const float tz1 = (mnz[k] - origin.z) * inv_dir.z;
				const float tz2 = (mxz[k] - origin.z) * inv_dir.z;

				const float tmin = std::max({ 0.0f, std::min(tx1, tx2), std::min(ty1, ty2), std::min(tz1, tz2) });
				const float tmax = std::min({ hit.t, std::max(tx1, tx2), std::max(ty1, ty2), std::max(tz1, tz2) });
				if (tmin <= tmax) {
					if (tmin < best_t) {
						if (best_c != 0) {
							stack_c[sp] = best_c;
							stack_t[sp] = best_t;
							++sp;
						}
						best_c = ch;
						best_t = tmin;
					} else {
						stack_c[sp] = ch;
						stack_t[sp] = tmin;
						++sp;
					}
				}
			}
			if (best_c != 0) {
				cur = best_c;
				continue;
			}
		}

		bool popped = false;
		while (sp > 0) {
			--sp;
			if (stack_t[sp] < hit.t) {
				cur = stack_c[sp];
				popped = true;
				break;
			}
		}
		if (!popped) break;
	}
	return hit;
}

} // namespace dg4
