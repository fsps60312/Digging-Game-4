#include "world/pod/pod_livery.hpp"

#include "core/constants.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace dg4 {
namespace {

struct LiveryPalette {
	const char* name;
	Vec3f hull_primary;
	Vec3f hull_shade;
	Vec3f stripe_main;
	Vec3f stripe_accent;
	Vec3f chassis_dark;
	Vec3f hazard_bright;
	Vec3f hazard_dark;
	Vec3f glass_top;
	Vec3f glass_bot;
	Vec3f glass_glint;
	Vec3f stencil_color;
	Vec3f propeller_blade;
	Vec3f drill_blade;
	Vec3f drill_support;
	Vec3f track_gear;
	Vec3f track_tooth;
};

const LiveryPalette& GetPalette(PodLivery livery) {
	static constexpr LiveryPalette kPalettes[3] = {
		// 0: Deep-Earth Rig (Industrial Amber, Gunmetal, Arctic White & Safety Red)
		{
			"Deep-Earth Rig",
			Vec3f(0.90f, 0.58f, 0.09f), // warm industrial amber
			Vec3f(0.72f, 0.42f, 0.05f), // lower amber shade
			Vec3f(0.94f, 0.95f, 0.96f), // crisp arctic white stripe
			Vec3f(0.84f, 0.18f, 0.14f), // safety red accent
			Vec3f(0.18f, 0.21f, 0.25f), // matte charcoal gunmetal
			Vec3f(0.96f, 0.72f, 0.10f), // hazard amber
			Vec3f(0.11f, 0.12f, 0.14f), // hazard black
			Vec3f(0.28f, 0.76f, 0.92f), // cyan-sapphire glass top
			Vec3f(0.06f, 0.16f, 0.28f), // deep navy glass bottom
			Vec3f(0.84f, 0.96f, 1.00f), // sky glint
			Vec3f(0.12f, 0.14f, 0.17f), // dark stencil on white band
			Vec3f(0.95f, 0.76f, 0.14f), // amber-gold rotor blades
			Vec3f(0.36f, 0.40f, 0.46f), // hardened titanium drill
			Vec3f(0.62f, 0.65f, 0.70f), // brushed steel support
			Vec3f(0.74f, 0.54f, 0.20f), // anodized brass-gold gears
			Vec3f(0.22f, 0.24f, 0.28f), // dark rubber-steel treads
		},
		// 1: Cobalt Vanguard (Aerospace Cobalt, White, Vivid Orange & Gold Visor)
		{
			"Cobalt Vanguard",
			Vec3f(0.15f, 0.36f, 0.76f), // deep aerospace cobalt
			Vec3f(0.09f, 0.22f, 0.54f), // cobalt shade
			Vec3f(0.95f, 0.96f, 0.98f), // bright aerospace white
			Vec3f(0.96f, 0.42f, 0.10f), // vivid orange accent
			Vec3f(0.17f, 0.20f, 0.26f), // slate gunmetal
			Vec3f(0.92f, 0.94f, 0.97f), // crisp white chevrons
			Vec3f(0.14f, 0.26f, 0.52f), // navy chevrons
			Vec3f(0.98f, 0.76f, 0.26f), // gold astronaut visor top
			Vec3f(0.36f, 0.18f, 0.05f), // bronze visor bottom
			Vec3f(1.00f, 0.95f, 0.78f), // warm gold glint
			Vec3f(0.10f, 0.16f, 0.30f), // navy stencil
			Vec3f(0.96f, 0.46f, 0.14f), // aerospace orange blades
			Vec3f(0.42f, 0.46f, 0.52f), // titanium steel drill
			Vec3f(0.70f, 0.74f, 0.80f), // bright alloy support
			Vec3f(0.26f, 0.62f, 0.86f), // anodized cyan-blue gears
			Vec3f(0.22f, 0.25f, 0.30f), // dark treads
		},
		// 2: Crimson Rescue (Signal Red, Cream White, Charcoal & Yellow Hazard)
		{
			"Crimson Rescue",
			Vec3f(0.80f, 0.16f, 0.17f), // vivid signal crimson
			Vec3f(0.56f, 0.09f, 0.11f), // deep crimson shade
			Vec3f(0.96f, 0.95f, 0.90f), // warm cream white stripe
			Vec3f(0.96f, 0.76f, 0.12f), // rescue yellow accent
			Vec3f(0.16f, 0.17f, 0.20f), // dark charcoal skirt
			Vec3f(0.96f, 0.78f, 0.12f), // yellow rescue chevrons
			Vec3f(0.11f, 0.12f, 0.14f), // charcoal chevrons
			Vec3f(0.30f, 0.80f, 0.88f), // rescue cyan visor top
			Vec3f(0.06f, 0.18f, 0.24f), // dark teal visor bottom
			Vec3f(0.88f, 0.98f, 1.00f), // crisp white glint
			Vec3f(0.16f, 0.12f, 0.14f), // dark stencil
			Vec3f(0.96f, 0.82f, 0.18f), // rescue yellow blades
			Vec3f(0.38f, 0.40f, 0.44f), // steel drill
			Vec3f(0.64f, 0.66f, 0.70f), // steel support
			Vec3f(0.82f, 0.26f, 0.24f), // anodized red gears
			Vec3f(0.20f, 0.21f, 0.24f), // dark treads
		}
	};
	const size_t idx = static_cast<size_t>(livery) % 3;
	return kPalettes[idx];
}

inline Vec3f Mix3(const Vec3f& a, const Vec3f& b, float t) {
	const float c = Clamp(t, 0.0f, 1.0f);
	return a * (1.0f - c) + b * c;
}

inline float SmoothStep(float e0, float e1, float x) {
	const float t = Clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

// Signed distance to an axis-aligned rounded box centered at (cx, cy) with half-extents (hx, hy)
float SdfRoundedBox(float x, float y, float cx, float cy, float hx, float hy, float rad) {
	const float dx = std::abs(x - cx) - (hx - rad);
	const float dy = std::abs(y - cy) - (hy - rad);
	const float out_d = std::sqrt(std::max(dx, 0.0f) * std::max(dx, 0.0f) +
	                              std::max(dy, 0.0f) * std::max(dy, 0.0f));
	const float in_d = std::min(std::max(dx, dy), 0.0f);
	return out_d + in_d - rad;
}

// Crisp 5x7 stencil glyphs for "DG-04"
bool SampleStencilGlyph(char ch, int gx, int gy) {
	if (gx < 0 || gx >= 5 || gy < 0 || gy >= 7) return false;
	static constexpr std::array<uint8_t, 7> kD = {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C};
	static constexpr std::array<uint8_t, 7> kG = {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F};
	static constexpr std::array<uint8_t, 7> kDash = {0x00,0x00,0x00,0x1F,0x00,0x00,0x00};
	static constexpr std::array<uint8_t, 7> k0 = {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E};
	static constexpr std::array<uint8_t, 7> k4 = {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02};
	const std::array<uint8_t, 7>* g = nullptr;
	switch (ch) {
	case 'D': g = &kD; break;
	case 'G': g = &kG; break;
	case '-': g = &kDash; break;
	case '0': g = &k0; break;
	case '4': g = &k4; break;
	default: return false;
	}
	return (((*g)[static_cast<size_t>(gy)] & (0x10u >> gx)) != 0);
}

std::vector<Vec4f> GenerateSideLiveryTexture(const LiveryPalette& pal, int size, bool mirror_text_x) {
	std::vector<Vec4f> pixels(static_cast<size_t>(size) * static_cast<size_t>(size));
	const float px = 1.0f / static_cast<float>(size);

	for (int iy = 0; iy < size; ++iy) {
		const float v = (static_cast<float>(iy) + 0.5f) * px; // 0 = roof apex (+Y), 1 = bottom (-Y)
		for (int ix = 0; ix < size; ++ix) {
			const float u = (static_cast<float>(ix) + 0.5f) * px; // 0 = rear (-X), 1 = front (+X)

			// 1. Primary hull vertical satin gradient
			Vec3f col = Mix3(pal.hull_primary, pal.hull_shade, SmoothStep(0.08f, 0.65f, v));

			// Subtle arch-rim armor highlight/panel border following the semicircular roof silhouette
			const float du = u - 0.5f;
			const float dv = v - 0.5f;
			const float arch_r = std::sqrt(du * du + dv * dv);
			if (v < 0.52f) {
				const float seam = 1.0f - SmoothStep(0.0f, 0.008f, std::abs(arch_r - 0.455f));
				col = Mix3(col, pal.chassis_dark, seam * 0.55f);
				// Subtle bright bevel inside the arch seam
				const float hi = 1.0f - SmoothStep(0.0f, 0.008f, std::abs(arch_r - 0.445f));
				col = Mix3(col, pal.stripe_main, hi * 0.22f);
			}

			// 2. Vertical armor hatch seam at u = 0.43 (upper hull)
			if (v > 0.06f && v < 0.52f) {
				const float vseam = 1.0f - SmoothStep(0.0f, 0.006f, std::abs(u - 0.43f));
				col = Mix3(col, pal.chassis_dark, vseam * 0.50f);
			}

			// 3. Waist racing stripe band (v in [0.51, 0.64])
			if (v >= 0.50f && v <= 0.655f) {
				if (v < 0.515f || v > 0.640f) {
					col = pal.chassis_dark; // crisp dark pinstripe borders
				} else if (v < 0.538f) {
					col = pal.stripe_accent; // vivid top accent pinstripe
				} else {
					col = pal.stripe_main; // clean main white band
				}
			}

			// 4. Lower armored gunmetal chassis skirt (v > 0.655)
			if (v > 0.655f) {
				col = Mix3(pal.chassis_dark * 1.12f, pal.chassis_dark * 0.78f, SmoothStep(0.66f, 0.98f, v));

				// Diagonal industrial hazard chevron belt along rocker panel
				const float d_haz = SdfRoundedBox(u, v, 0.50f, 0.805f, 0.43f, 0.065f, 0.015f);
				if (d_haz < 0.008f) {
					if (d_haz > -0.006f) {
						col = pal.hazard_dark; // recessed dark frame
					} else {
						const float stripe_phase = std::fmod((u * 11.0f - v * 11.0f) + 20.0f, 1.0f);
						const float mask = SmoothStep(0.47f, 0.53f, stripe_phase);
						col = Mix3(pal.hazard_bright, pal.hazard_dark, mask);
					}
				}
			}

			// 5. Rear engine intake louvers (4 recessed slats on rear upper cheek)
			for (int k = 0; k < 4; ++k) {
				const float ly = 0.305f + static_cast<float>(k) * 0.038f;
				const float d_lv = SdfRoundedBox(u, v, 0.27f, ly, 0.095f, 0.010f, 0.005f);
				if (d_lv < 0.004f) {
					col = (v > ly) ? Mix3(pal.chassis_dark, pal.stripe_main, 0.25f) : pal.chassis_dark * 0.45f;
				}
			}

			// 6. Armored Cockpit Canopy Viewport (front-upper cheek, tucked cleanly inside arch)
			{
				const float d_win = SdfRoundedBox(u, v, 0.64f, 0.355f, 0.145f, 0.092f, 0.038f);
				if (d_win < 0.022f) {
					if (d_win >= 0.0f) {
						// Heavy metallic window bezel frame
						const float bevel = SmoothStep(0.022f, 0.0f, d_win);
						col = Mix3(pal.chassis_dark * 0.65f, pal.chassis_dark * 1.45f, bevel * (v < 0.35f ? 1.0f : 0.45f));
					} else {
						// Tinted armored glass gradient + twin diagonal sky glints
						const float gt = Clamp((v - 0.26f) / 0.19f, 0.0f, 1.0f);
						Vec3f glass = Mix3(pal.glass_top, pal.glass_bot, gt);
						const float g1 = 1.0f - SmoothStep(0.012f, 0.024f, std::abs((u - 0.58f) + (v - 0.34f) * 0.85f));
						const float g2 = 1.0f - SmoothStep(0.006f, 0.014f, std::abs((u - 0.67f) + (v - 0.34f) * 0.85f));
						glass = Mix3(glass, pal.glass_glint, std::max(g1 * 0.48f, g2 * 0.32f));
						// Inner recessed rim shadow
						const float rim = 1.0f - SmoothStep(-0.018f, 0.0f, d_win);
						col = Mix3(pal.chassis_dark * 0.3f, glass, rim);
					}
				}
			}

			// 7. Crisp "DG-04" stencil badge on the waist white band (reads L->R from both sides)
			{
				const float tx0 = 0.14f;
				const float tx1 = 0.44f;
				const float ty0 = 0.550f;
				const float ty1 = 0.625f;
				if (u >= tx0 && u < tx1 && v >= ty0 && v < ty1) {
					const float local_u = mirror_text_x ? (tx1 - u) / (tx1 - tx0) : (u - tx0) / (tx1 - tx0);
					const float local_v = (v - ty0) / (ty1 - ty0);
					static constexpr const char kBadge[6] = "DG-04";
					const float cell_f = local_u * 5.0f;
					const int ci = std::clamp(static_cast<int>(cell_f), 0, 4);
					const float in_cell_u = cell_f - static_cast<float>(ci);
					const int gx = static_cast<int>(in_cell_u * 6.0f);
					const int gy = static_cast<int>(local_v * 7.0f);
					if (SampleStencilGlyph(kBadge[ci], gx, gy)) {
						col = pal.stencil_color;
					}
				}
			}

			// 8. Metallic micro-rivets along the skirt & arch panel corners
			const Vec2f rivets[] = {
				{0.10f, 0.685f}, {0.30f, 0.685f}, {0.50f, 0.685f}, {0.70f, 0.685f}, {0.90f, 0.685f},
				{0.10f, 0.925f}, {0.30f, 0.925f}, {0.50f, 0.925f}, {0.70f, 0.925f}, {0.90f, 0.925f},
				{0.40f, 0.16f},  {0.46f, 0.16f},  {0.40f, 0.46f},  {0.46f, 0.46f},
			};
			for (const Vec2f& rv : rivets) {
				const float rd = std::sqrt((u - rv.x) * (u - rv.x) + (v - rv.y) * (v - rv.y));
				if (rd < 0.009f) {
					col = (rd < 0.0055f) ? Mix3(pal.chassis_dark, pal.stripe_main, 0.55f) : pal.chassis_dark * 0.45f;
				}
			}

			pixels[static_cast<size_t>(iy) * static_cast<size_t>(size) + static_cast<size_t>(ix)] =
				Vec4f(col.x, col.y, col.z, 1.0f);
		}
	}
	return pixels;
}

std::vector<Vec4f> GenerateRoofLiveryTexture(const LiveryPalette& pal, int size) {
	std::vector<Vec4f> pixels(static_cast<size_t>(size) * static_cast<size_t>(size));
	const float px = 1.0f / static_cast<float>(size);

	for (int iy = 0; iy < size; ++iy) {
		const float v = (static_cast<float>(iy) + 0.5f) * px; // 0 = -Z side, 0.5 = centerline, 1 = +Z side
		for (int ix = 0; ix < size; ++ix) {
			const float u = (static_cast<float>(ix) + 0.5f) * px; // 0 = rear (-X), 0.5 = top apex, 1 = front (+X)

			// Base primary hull color (slightly brighter along crown)
			const float arch_t = 1.0f - std::abs(u - 0.5f) * 2.0f;
			Vec3f col = Mix3(pal.hull_shade * 1.08f, pal.hull_primary, SmoothStep(0.0f, 0.6f, arch_t));

			// Bold twin racing crown stripes running front-to-back over the smooth arch
			const float dc = std::abs(v - 0.5f);
			if (dc < 0.145f) {
				if (dc > 0.132f) {
					col = pal.chassis_dark; // crisp outer pinstripe
				} else if (dc < 0.036f) {
					col = pal.stripe_accent; // vivid center racing accent stripe
				} else if (dc < 0.046f) {
					col = pal.chassis_dark; // inner dark divider
				} else {
					col = pal.stripe_main; // twin crisp arctic-white crown bands
				}
			}

			// Outer shoulder edge trim strips near z = +/-r
			if (v < 0.04f || v > 0.96f) {
				col = Mix3(col, pal.chassis_dark, 0.45f);
			}

			// Transverse armor panel seams at u = 0.24 and u = 0.76
			const float s1 = 1.0f - SmoothStep(0.0f, 0.007f, std::abs(u - 0.24f));
			const float s2 = 1.0f - SmoothStep(0.0f, 0.007f, std::abs(u - 0.76f));
			col = Mix3(col, pal.chassis_dark, std::max(s1, s2) * 0.55f);

			// Circular brushed-gunmetal propeller rotor collar flange at roof apex (u=0.5, v=0.5)
			const float ru = u - 0.5f;
			const float rv = v - 0.5f;
			const float rad = std::sqrt(ru * ru + rv * rv);
			if (rad < 0.125f) {
				if (rad > 0.112f) {
					col = pal.chassis_dark * 0.55f;
				} else if (rad > 0.055f) {
					col = Mix3(pal.chassis_dark * 1.35f, pal.chassis_dark * 0.85f, (rad - 0.055f) / 0.057f);
					// 8 flange bolts around the collar
					const float ang = std::atan2(rv, ru);
					const float step = static_cast<float>(constants::kTwoPi) / 8.0f;
					const float nearest = std::round(ang / step) * step;
					const float bx = 0.085f * std::cos(nearest);
					const float by = 0.085f * std::sin(nearest);
					const float bd = std::sqrt((ru - bx) * (ru - bx) + (rv - by) * (rv - by));
					if (bd < 0.011f) {
						col = Mix3(pal.chassis_dark, pal.stripe_main, 0.65f);
					}
				} else {
					col = pal.chassis_dark * 0.40f; // dark rotor shaft well
				}
			}

			pixels[static_cast<size_t>(iy) * static_cast<size_t>(size) + static_cast<size_t>(ix)] =
				Vec4f(col.x, col.y, col.z, 1.0f);
		}
	}
	return pixels;
}

} // namespace

const char* PodLiveryName(PodLivery livery) {
	return GetPalette(livery).name;
}

void ApplyPodLivery(RenderScene& scene, PodLivery livery, PodMaterialIds& out_mtls) {
	const LiveryPalette& pal = GetPalette(livery);
	constexpr int kTexSize = 256;

	const Vec3i tex_side_pos = scene.RegisterProceduralTexture(
		"pod_livery_side_pos", kTexSize, kTexSize, GenerateSideLiveryTexture(pal, kTexSize, false));
	const Vec3i tex_side_neg = scene.RegisterProceduralTexture(
		"pod_livery_side_neg", kTexSize, kTexSize, GenerateSideLiveryTexture(pal, kTexSize, true));
	const Vec3i tex_roof = scene.RegisterProceduralTexture(
		"pod_livery_roof", kTexSize, kTexSize, GenerateRoofLiveryTexture(pal, kTexSize));

	auto make_textured = [](const Vec3i& tex, float spec, float exp) {
		Material m;
		m.diffuse = Vec3f(1.0f);
		m.ambient = Vec3f(0.45f);
		m.specular = Vec3f(spec);
		m.specular_exp = exp;
		m.diffuse_texture = tex;
		m.alpha = 1.0f;
		m.bilinear_filter = true;
		return m;
	};
	auto make_solid = [](const Vec3f& diff, float spec, float exp, float amb = 0.45f) {
		Material m;
		m.diffuse = diff;
		m.ambient = diff * amb;
		m.specular = Vec3f(spec);
		m.specular_exp = exp;
		m.alpha = 1.0f;
		return m;
	};

	out_mtls.body_side_pos = scene.RegisterMaterial("pod_body_side_pos", make_textured(tex_side_pos, 0.42f, 44.0f));
	out_mtls.body_side_neg = scene.RegisterMaterial("pod_body_side_neg", make_textured(tex_side_neg, 0.42f, 44.0f));
	out_mtls.body_roof     = scene.RegisterMaterial("pod_body_roof",     make_textured(tex_roof,     0.48f, 52.0f));
	out_mtls.chassis       = scene.RegisterMaterial("pod_chassis",       make_solid(pal.chassis_dark, 0.34f, 32.0f));

	out_mtls.headlight_housing   = scene.RegisterMaterial("pod_headlight_housing",   make_solid(pal.chassis_dark * 1.15f, 0.58f, 64.0f));
	out_mtls.headlight_reflector = scene.RegisterMaterial("pod_headlight_reflector", make_solid(Vec3f(0.96f, 0.94f, 0.86f), 0.90f, 96.0f, 0.70f));

	out_mtls.propeller_blade = scene.RegisterMaterial("pod_blade_basic",       make_solid(pal.propeller_blade, 0.45f, 36.0f));
	out_mtls.propeller_pole  = scene.RegisterMaterial("pod_propeller_pole",    make_solid(pal.chassis_dark * 1.5f, 0.55f, 48.0f));
	out_mtls.drill_blade     = scene.RegisterMaterial("pod_drill_blade_basic", make_solid(pal.drill_blade, 0.62f, 52.0f));
	out_mtls.drill_support   = scene.RegisterMaterial("pod_drill_blade_support", make_solid(pal.drill_support, 0.55f, 44.0f));
	out_mtls.track_gear      = scene.RegisterMaterial("pod_track_gear",        make_solid(pal.track_gear, 0.50f, 42.0f));
	out_mtls.track_tooth     = scene.RegisterMaterial("pod_track_tooth",       make_solid(pal.track_tooth, 0.25f, 20.0f));
}

} // namespace dg4
