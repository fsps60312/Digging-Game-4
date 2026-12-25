// ============================================================================
// WebGPU Compute Ray-Tracing Renderer (64B FP16 BVH4 + 36B Geom + 80B Attr)
// ============================================================================
const WGSL_RT_SRC = `
struct Uniforms {
  dims: vec2<f32>,
  fov: f32,
  light_count: u32,
  eye: vec3<f32>,
  _p0: f32,
  view: vec3<f32>,
  _p1: f32,
  up: vec3<f32>,
  _p2: f32,
  lights: array<vec4<f32>, 8>,
  sun_dir: vec4<f32>,     // xyz = sun_dir, w = sky_enabled (0 or 1)
  sun_color: vec4<f32>,
  sun_tint: vec4<f32>,
  moon_dir: vec4<f32>,
  moon_color: vec4<f32>,
  ambient: vec4<f32>,
  zenith: vec4<f32>,
  horizon: vec4<f32>,
  cloud_color: vec4<f32>,
  sky_params: vec4<f32>,  // (night, cloud_time, seed, 0)
  sky_geom: vec4<f32>,    // (surface_y, slab_back_z, ground_far_z, 0)
  sun_sphere: vec4<f32>,  // (x, y, z, radius)
  sun_pose: vec4<f32>,    // (yaw, pitch, roll, anim_time)
  sun_eyes: vec4<f32>,    // (gaze_x, gaze_y, blink_l, blink_r)
  sun_face: vec4<f32>,    // (mouth_smile, mouth_o, brow_asym, blush_perk)
  sky_event_a: vec4<f32>, // (x, y, z, progress)
  sky_event_b: vec4<f32>, // (aux_x, aux_y, kind, seed)
};

struct BVH4Node {
  bx: vec4<u32>,
  by: vec4<u32>,
  bz: vec4<u32>,
  child: vec4<i32>,
};

struct TriangleAttr {
  uv0: vec2<f32>,
  uv1: vec2<f32>,
  uv2: vec2<f32>,
  material_id: i32,
  alpha_scale: f32,
  n0: vec4<f32>,
  n1: vec4<f32>,
  n2: vec4<f32>,
};

struct Material {
  m0: vec4<f32>, // ambient.rgb, alpha
  m1: vec4<f32>, // diffuse.rgb, tex_id
  m2: vec4<f32>, // specular.rgb, specular_exp
};

struct Ray {
  pre_obj: i32,
  obj: i32,
  t: f32,
  i: f32,
  pos: vec3<f32>,
  dir: vec3<f32>,
  n: vec3<f32>,
  uv: vec2<f32>,
};

@group(0) @binding(0) var<uniform> u: Uniforms;
@group(0) @binding(1) var<storage, read> buf_bvh: array<BVH4Node>;
@group(0) @binding(2) var<storage, read> buf_tri_geom: array<f32>;
@group(0) @binding(3) var<storage, read> buf_tri_attr: array<TriangleAttr>;
@group(0) @binding(4) var<storage, read> buf_mtl: array<Material>;
@group(0) @binding(5) var u_tex_blocks: texture_2d<f32>;
@group(0) @binding(6) var u_tex_pod_pos: texture_2d<f32>;
@group(0) @binding(7) var u_tex_pod_neg: texture_2d<f32>;
@group(0) @binding(8) var u_tex_pod_roof: texture_2d<f32>;
@group(0) @binding(9) var u_sampler: sampler;
@group(0) @binding(10) var img_output: texture_storage_2d<rgba8unorm, write>;

const MISS_T: f32 = 1e30;

fn safe_inv_dir(dir: vec3<f32>) -> vec3<f32> {
  return vec3<f32>(
    select(1.0 / dir.x, select(-1e8, 1e8, dir.x >= 0.0), abs(dir.x) < 1e-8),
    select(1.0 / dir.y, select(-1e8, 1e8, dir.y >= 0.0), abs(dir.y) < 1e-8),
    select(1.0 / dir.z, select(-1e8, 1e8, dir.z >= 0.0), abs(dir.z) < 1e-8)
  );
}

// ============================================================================
// Procedural Sky & Far Landscape (mirrored with src/render/sky_model.cpp)
// ============================================================================
fn sky_pcg(v: u32) -> u32 {
  let state = v * 747796405u + 2891336453u;
  let word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
  return (word >> 22u) ^ word;
}
fn sky_hash1(i: i32) -> f32 { return f32(sky_pcg(bitcast<u32>(i))) * (1.0 / 4294967296.0); }
fn sky_hash2(x: i32, y: i32) -> f32 { return f32(sky_pcg(bitcast<u32>(x) ^ sky_pcg(bitcast<u32>(y) + 0x9E3779B9u))) * (1.0 / 4294967296.0); }
fn sky_hash3(x: i32, y: i32, z: i32) -> f32 { return f32(sky_pcg(bitcast<u32>(x) ^ sky_pcg(bitcast<u32>(y) ^ sky_pcg(bitcast<u32>(z))))) * (1.0 / 4294967296.0); }

fn sky_noise1(x: f32) -> f32 {
  let i = floor(x); let f = x - i;
  let uu = f * f * (3.0 - 2.0 * f);
  let ii = i32(i);
  return mix(sky_hash1(ii), sky_hash1(ii + 1), uu);
}
fn sky_noise2(x: f32, y: f32) -> f32 {
  let ix = floor(x); let iy = floor(y);
  let fx = x - ix; let fy = y - iy;
  let ux = fx * fx * (3.0 - 2.0 * fx);
  let uy = fy * fy * (3.0 - 2.0 * fy);
  let xi = i32(ix); let yi = i32(iy);
  return mix(mix(sky_hash2(xi, yi), sky_hash2(xi + 1, yi), ux),
             mix(sky_hash2(xi, yi + 1), sky_hash2(xi + 1, yi + 1), ux), uy);
}
fn sky_fbm1(x_in: f32, oct: i32) -> f32 {
  var x = x_in; var s: f32 = 0.0; var a: f32 = 0.5; var norm: f32 = 0.0;
  for (var o: i32 = 0; o < 5; o++) {
    if (o >= oct) { break; }
    s += a * sky_noise1(x); norm += a; x = x * 2.03 + 17.1; a *= 0.5;
  }
  return s / norm;
}
fn sky_ridge1(x_in: f32, oct: i32) -> f32 {
  var x = x_in; var s: f32 = 0.0; var a: f32 = 0.5; var norm: f32 = 0.0;
  for (var o: i32 = 0; o < 5; o++) {
    if (o >= oct) { break; }
    let r = 1.0 - abs(sky_noise1(x) * 2.0 - 1.0);
    s += a * r * r; norm += a; x = x * 2.07 + 31.7; a *= 0.5;
  }
  return s / norm;
}
fn sky_fbm2(x_in: f32, y_in: f32, oct: i32) -> f32 {
  var x = x_in; var y = y_in; var s: f32 = 0.0; var a: f32 = 0.5; var norm: f32 = 0.0;
  for (var o: i32 = 0; o < 5; o++) {
    if (o >= oct) { break; }
    s += a * sky_noise2(x, y); norm += a;
    x = x * 2.02 + 13.7; y = y * 2.02 + 7.3; a *= 0.5;
  }
  return s / norm;
}
fn sky_ridge2(x_in: f32, y_in: f32, oct: i32) -> f32 {
  var x = x_in; var y = y_in; var s: f32 = 0.0; var a: f32 = 0.5; var norm: f32 = 0.0;
  for (var o: i32 = 0; o < 4; o++) {
    if (o >= oct) { break; }
    let r = 1.0 - abs(sky_noise2(x, y) * 2.0 - 1.0);
    s += a * r * r; norm += a;
    let nx = x * 1.95 - y * 0.45 + 11.3;
    let ny = x * 0.45 + y * 1.95 + 5.7;
    x = nx; y = ny; a *= 0.5;
  }
  return s / norm;
}

fn sky_enabled() -> bool { return u.sun_dir.w > 0.5; }
fn sky_surface_factor(y: f32) -> f32 { return smoothstep(u.sky_geom.x - 9.0, u.sky_geom.x + 0.5, y); }
fn sky_ambient_scale(y: f32) -> vec3<f32> {
  if (!sky_enabled()) { return vec3<f32>(1.0); }
  return mix(vec3<f32>(1.0), u.ambient.xyz, sky_surface_factor(y));
}
fn sky_sun_reaches(y: f32) -> bool { return sky_enabled() && (y >= u.sky_geom.x - 0.35); }

fn sky_intersect_analytic(o: vec3<f32>, d: vec3<f32>, max_t: f32) -> vec2<f32> {
  // Returns (t, kind as f32)
  var best_t = max_t;
  var kind: f32 = 0.0;
  if (!sky_enabled()) { return vec2<f32>(best_t, kind); }
  let sy = u.sky_geom.x; let bz = u.sky_geom.y; let fz = u.sky_geom.z;
  if (d.y < -1e-6 && o.y > sy) {
    let tg = (sy - o.y) / d.y;
    if (tg > 1e-4 && tg < best_t) {
      let pz = o.z + d.z * tg;
      if (pz < bz && pz > fz) { best_t = tg; kind = 1.0; }
    }
  }
  let wz = bz - 0.02;
  if (d.z < -1e-6 && o.z > wz) {
    let tw = (wz - o.z) / d.z;
    if (tw > 1e-4 && tw < best_t && o.y + d.y * tw < sy) { best_t = tw; kind = 2.0; }
  }
  return vec2<f32>(best_t, kind);
}

fn sky_analytic_occludes(o: vec3<f32>, d: vec3<f32>, dist: f32) -> bool {
  if (!sky_enabled()) { return false; }
  let sy = u.sky_geom.x; let bz = u.sky_geom.y; let fz = u.sky_geom.z;
  if (abs(d.y) > 1e-6) {
    let tg = (sy - o.y) / d.y;
    if (tg > 1e-3 && tg < dist) {
      let pz = o.z + d.z * tg;
      if (pz < bz && pz > fz) { return true; }
    }
  }
  let wz = bz - 0.02;
  if (abs(d.z) > 1e-6) {
    let tw = (wz - o.z) / d.z;
    if (tw > 1e-3 && tw < dist && o.y + d.y * tw < sy) { return true; }
  }
  return false;
}

fn sample_block_tile(tile_id: i32, uv: vec2<f32>) -> vec3<f32> {
  let tx = f32(tile_id & 3);
  let ty = f32(tile_id >> 2);
  let inner = clamp(uv, vec2<f32>(0.01), vec2<f32>(0.99));
  return textureSampleLevel(u_tex_blocks, u_sampler, (vec2<f32>(tx, ty) + inner) * 0.25, 0.0).rgb;
}

fn sky_analytic_albedo(kind: i32, p: vec3<f32>) -> vec3<f32> {
  let sy = u.sky_geom.x; let bz = u.sky_geom.y; let fz = u.sky_geom.z;
  if (kind == 1) {
    let n1 = sky_fbm2(p.x * 0.055, p.z * 0.055, 3);
    let n2 = sky_noise2(p.x * 0.45, p.z * 0.45);
    var g = mix(vec3<f32>(0.22, 0.38, 0.13), vec3<f32>(0.36, 0.46, 0.17), n1);
    g = mix(g, vec3<f32>(0.43, 0.35, 0.22), smoothstep(0.64, 0.78, sky_fbm2(p.x * 0.022 + 5.0, p.z * 0.022, 3)));
    g *= 0.88 + 0.24 * n2;
    g = mix(g, vec3<f32>(0.40, 0.28, 0.17) * (0.9 + 0.2 * n2), smoothstep(bz - 1.8, bz - 0.2, p.z));
    let fb = smoothstep(fz + 12.0, fz, p.z);
    return mix(g, vec3<f32>(0.22, 0.39, 0.13), fb * 0.65);
  }
  let uv = vec2<f32>(fract(p.x / 6.0), 1.0 - fract(p.y / 6.0));
  let soil = sample_block_tile(0, uv);
  let dd = mix(1.0, 0.78, clamp((sy - p.y) / 900.0, 0.0, 1.0));
  return soil * (0.55 * dd);
}

fn sky_apply_haze(col: vec3<f32>, dist: f32) -> vec3<f32> {
  return mix(col, u.horizon.xyz, 1.0 - exp(-dist * 0.00095));
}

const SKY_SEA_LEVEL_OFFSET: f32   = -4.0;
const SKY_OCEAN_CURVE_Z: f32      = -1150.0;
const SKY_OCEAN_CURVE_RADIUS: f32 = 1400.0;

fn sky_terrain_gauss(dx: f32, dz: f32, rx: f32, rz: f32) -> f32 {
  let u = dx / rx; let v = dz / rz;
  return exp(-(u * u + v * v));
}

fn sky_eval_terrain_h(x: f32, z: f32) -> f32 {
  let sy = u.sky_geom.x; let gz = u.sky_geom.z; let sd = u.sky_params.z;
  let sea_y = sy + SKY_SEA_LEVEL_OFFSET;
  let dt = max(gz - z, 0.0);
  let ls = smoothstep(0.0, 50.0, dt);
  if (ls <= 0.0) { return sy; }
  let wx = x + 62.0 * (sky_fbm2(x * 0.0032 + sd * 0.7 + 3.1, z * 0.0032 + 7.4, 2) - 0.5);
  let wz = z + 62.0 * (sky_fbm2(x * 0.0032 + sd * 1.1 + 19.7, z * 0.0032 + 2.3, 2) - 0.5);
  let cn = (sky_fbm2(wx * 0.0036 + sd + 13.0, wz * 0.0036 + 9.0, 3) - 0.5) * 190.0;
  let cf = 1.0 - smoothstep(430.0, 790.0, dt + cn);
  let mf = smoothstep(180.0, 560.0, dt + cn * 0.65);
  let base_h = mix(sy, sea_y - 10.0, mf);
  var massifs =
    1.02 * sky_terrain_gauss(wx + 116.0, wz + 410.0, 76.0, 165.0) +
    0.98 * sky_terrain_gauss(wx - 110.0, wz + 425.0, 72.0, 165.0) +
    0.88 * sky_terrain_gauss(wx + 372.0, wz + 485.0, 98.0, 190.0) +
    0.90 * sky_terrain_gauss(wx - 385.0, wz + 475.0, 98.0, 190.0) +
    0.22 * sky_terrain_gauss(wx + 24.0,  wz + 490.0, 65.0, 125.0);
  if (abs(wx) > 520.0) {
    let sh_x = wx + 520.0;
    let wxp = sh_x - 1040.0 * floor(sh_x / 1040.0) - 520.0;
    massifs += 0.80 * sky_terrain_gauss(wxp, wz + 495.0, 120.0, 185.0);
  }
  let pm = min(1.0, massifs);
  let ft = 26.0 * sky_fbm2(wx * 0.0085 + sd * 1.3 + 11.0, wz * 0.0085 + 23.0, 3) * smoothstep(45.0, 210.0, dt) * cf;
  let al = 118.0 * (0.45 + 0.55 * sky_ridge2(wx * 0.0052 + sd * 1.9 + 5.0, wz * 0.0052 + 17.0, 4)) * pm * cf;
  let rd = 9.0 * (sky_ridge2(wx * 0.0185 + sd * 2.3 + 31.0, wz * 0.0185 + 13.0, 2) - 0.45) * pm * cf;
  let sl = (1.0 - pm) * smoothstep(120.0, 340.0, dt) * 8.0;
  let h = mix(sea_y - 10.0, base_h + ft * (0.35 + 0.65 * pm) + al + rd - sl, cf);
  return mix(sy, h, ls);
}

fn sky_intersect_curved_ocean(o: vec3<f32>, d: vec3<f32>, max_t: f32) -> vec3<f32> {
  // Returns (t, hit(0/1), curved(0/1))
  var best_t = max_t;
  var hit: f32 = 0.0;
  var curved: f32 = 0.0;
  let sea_y = u.sky_geom.x + SKY_SEA_LEVEL_OFFSET;
  let gz = u.sky_geom.z;
  if (d.y < -1e-6 && o.y > sea_y) {
    let tf = (sea_y - o.y) / d.y;
    if (tf > 1e-3 && tf < best_t) {
      let pz = o.z + d.z * tf;
      if (pz <= gz && pz >= SKY_OCEAN_CURVE_Z) { best_t = tf; hit = 1.0; curved = 0.0; }
    }
  }
  let yc = sea_y - SKY_OCEAN_CURVE_RADIUS;
  let zc = SKY_OCEAN_CURVE_Z;
  let oy = o.y - yc; let oz = o.z - zc;
  let a = d.y * d.y + d.z * d.z;
  if (a > 1e-8) {
    let b = oy * d.y + oz * d.z;
    let c = oy * oy + oz * oz - SKY_OCEAN_CURVE_RADIUS * SKY_OCEAN_CURVE_RADIUS;
    let disc = b * b - a * c;
    if (disc >= 0.0) {
      let sq = sqrt(disc);
      let t0 = (-b - sq) / a; let t1 = (-b + sq) / a;
      if (t0 > 1e-3 && t0 < best_t && (o.z + d.z * t0) <= zc + 0.5) { best_t = t0; hit = 1.0; curved = 1.0; }
      else if (t1 > 1e-3 && t1 < best_t && (o.z + d.z * t1) <= zc + 0.5) { best_t = t1; hit = 1.0; curved = 1.0; }
    }
  }
  return vec3<f32>(best_t, hit, curved);
}

fn sky_intersect_terrain3d(o: vec3<f32>, d: vec3<f32>, max_t: f32) -> f32 {
  let z_near = u.sky_geom.z; let z_far = SKY_OCEAN_CURVE_Z;
  if (d.z >= -1e-4 && (o.z > z_near || o.z < z_far)) { return -1.0; }
  var t_min: f32 = 0.0; var t_max = max_t;
  if (abs(d.z) > 1e-6) {
    let tz0 = (z_near - o.z) / d.z; let tz1 = (z_far - o.z) / d.z;
    t_min = max(t_min, min(tz0, tz1)); t_max = min(t_max, max(tz0, tz1));
  } else if (o.z > z_near || o.z < z_far) { return -1.0; }
  if (t_max <= t_min + 1e-3) { return -1.0; }
  let max_h = u.sky_geom.x + 165.0;
  if (d.y > 1e-6) { if (o.y > max_h || (max_h - o.y) / d.y < t_min) { return -1.0; } }
  else if (d.y < -1e-6 && o.y > max_h) { t_min = max(t_min, (max_h - o.y) / d.y); if (t_max <= t_min + 1e-3) { return -1.0; } }
  else if (o.y > max_h) { return -1.0; }
  var t = t_min; var prev_t = t;
  let p0 = o + d * t;
  if (p0.y - sky_eval_terrain_h(p0.x, p0.z) <= 0.0 && t > 1e-3) { return t; }
  for (var i: i32 = 0; i < 96; i++) {
    t = min(t + max(3.5, 0.032 * t), t_max);
    let p = o + d * t;
    if (p.y - sky_eval_terrain_h(p.x, p.z) <= 0.0) {
      var lo = prev_t; var hi = t;
      for (var k: i32 = 0; k < 6; k++) {
        let mid = 0.5 * (lo + hi);
        let mp = o + d * mid;
        if (mp.y - sky_eval_terrain_h(mp.x, mp.z) <= 0.0) { hi = mid; } else { lo = mid; }
      }
      return hi;
    }
    if (t >= t_max) { break; }
    prev_t = t;
  }
  return -1.0;
}

fn sky_shade_terrain3d(p: vec3<f32>, dist: f32) -> vec3<f32> {
  let eps = max(1.0, 0.005 * dist);
  let raw_n = vec3<f32>(sky_eval_terrain_h(p.x - eps, p.z) - sky_eval_terrain_h(p.x + eps, p.z),
                        2.0 * eps,
                        sky_eval_terrain_h(p.x, p.z - eps) - sky_eval_terrain_h(p.x, p.z + eps));
  let n = select(vec3<f32>(0.0, 1.0, 0.0), normalize(raw_n), length(raw_n) > 1e-6);
  let sea_y = u.sky_geom.x + SKY_SEA_LEVEL_OFFSET; let rel = p.y - u.sky_geom.x; let alt_sea = p.y - sea_y;
  let slope = 1.0 - clamp(n.y, 0.0, 1.0);
  let tn = sky_fbm2(p.x * 0.045 + u.sky_params.z, p.z * 0.045 + 3.0, 3);
  let fnv = sky_noise2(p.x * 0.22, p.z * 0.22);
  let shore = mix(vec3<f32>(0.46, 0.40, 0.28), vec3<f32>(0.32, 0.30, 0.28), smoothstep(0.28, 0.60, slope));
  let meadow = mix(vec3<f32>(0.22, 0.39, 0.13), vec3<f32>(0.34, 0.46, 0.17), tn);
  let forest = mix(vec3<f32>(0.12, 0.25, 0.14), vec3<f32>(0.21, 0.35, 0.17), tn);
  let granite = mix(vec3<f32>(0.33, 0.33, 0.38), vec3<f32>(0.51, 0.47, 0.45), tn);
  var alb = mix(shore, meadow, smoothstep(1.8, 9.5, alt_sea));
  alb = mix(alb, meadow, (1.0 - smoothstep(0.0, 22.0, u.sky_geom.z - p.z)) * 0.85);
  alb = mix(alb, forest, smoothstep(4.0, 16.0, rel) * (1.0 - smoothstep(0.42, 0.66, slope)));
  alb = mix(alb, granite, max(smoothstep(28.0, 52.0, rel + (tn - 0.5) * 18.0), smoothstep(0.34, 0.58, slope)));
  let se = rel + (tn - 0.5) * 22.0 + n.y * 18.0 - slope * 32.0;
  alb = mix(alb, vec3<f32>(0.94, 0.96, 1.0), smoothstep(54.0, 74.0, se) * smoothstep(34.0, 52.0, rel)) * (0.90 + 0.18 * fnv);
  var sh: f32 = 1.0;
  if (u.sun_dir.y > 0.02 && (u.sun_color.x + u.sun_color.y + u.sun_color.z) >= 0.01) {
    for (var i: i32 = 1; i <= 5; i++) {
      let sp = p + u.sun_dir.xyz * (f32(i) * (14.0 + 10.0 * f32(i)));
      if (sp.z > u.sky_geom.z || sp.z < SKY_OCEAN_CURVE_Z) { break; }
      let hh = sky_eval_terrain_h(sp.x, sp.z);
      if (hh > sp.y + 0.5) { sh = min(sh, 1.0 - 0.62 * smoothstep(0.0, 18.0, hh - sp.y)); }
    }
  }
  let fill = mix(u.ambient.xyz, u.zenith.xyz * 0.82 + u.horizon.xyz * 0.36, 0.36);
  let col = alb * (fill * 0.72 + u.sun_color.xyz * (max(dot(n, u.sun_dir.xyz), 0.0) * 1.18 * sh) + u.moon_color.xyz * (max(dot(n, u.moon_dir.xyz), 0.0) * 1.38));
  let mist = (1.0 - smoothstep(0.0, 38.0, alt_sea)) * 0.16 * smoothstep(60.0, 350.0, dist);
  return sky_apply_haze(mix(col, u.horizon.xyz, mist), dist);
}

fn sky_shade_curved_ocean(d: vec3<f32>, p: vec3<f32>, dist: f32, curved: bool) -> vec3<f32> {
  let sea_y = u.sky_geom.x + SKY_SEA_LEVEL_OFFSET; let yc = sea_y - SKY_OCEAN_CURVE_RADIUS; let zc = SKY_OCEAN_CURVE_Z;
  var n = vec3<f32>(0.0, 1.0, 0.0); var t_arc = vec3<f32>(0.0, 0.0, 1.0); var arc_s = p.z - zc;
  if (curved) {
    let raw = vec3<f32>(0.0, p.y - yc, p.z - zc);
    n = select(vec3<f32>(0.0, 1.0, 0.0), normalize(raw), length(raw) > 1e-6);
    arc_s = -atan2(zc - p.z, p.y - yc) * SKY_OCEAN_CURVE_RADIUS;
    t_arc = vec3<f32>(0.0, n.z, -n.y);
  }
  let wf = exp(-dist * 0.00055); let dr = u.sky_params.y * 1.15;
  let w0 = sky_fbm2(p.x * 0.036 + dr * 0.18, arc_s * 0.052 - dr * 0.34, 2);
  let wx = sky_fbm2((p.x + 2.5) * 0.036 + dr * 0.18, arc_s * 0.052 - dr * 0.34, 2);
  let wz = sky_fbm2(p.x * 0.036 + dr * 0.18, (arc_s + 2.5) * 0.052 - dr * 0.34, 2);
  let nw = normalize(n - vec3<f32>((wx - w0) * 0.42 * wf, 0.0, 0.0) - t_arc * ((wz - w0) * 0.56 * wf));
  let v = -d;
  let fr = 0.04 + 0.96 * pow(1.0 - max(dot(nw, v), 0.0), 4.2);
  var body = mix(vec3<f32>(0.03, 0.14, 0.29), vec3<f32>(0.05, 0.22, 0.40), 0.35 + 0.65 * w0);
  var foam: f32 = 0.0;
  if (!curved) {
    let dep = max(sea_y - sky_eval_terrain_h(p.x, p.z), 0.0);
    body = mix(body, vec3<f32>(0.10, 0.46, 0.48), (1.0 - smoothstep(0.0, 9.0, dep)) * 0.72);
    foam = (1.0 - smoothstep(0.0, 1.35, dep)) * (0.65 + 0.35 * sky_noise2(p.x * 0.25 + dr, p.z * 0.25));
  }
  let refl = d - nw * (2.0 * dot(d, nw));
  let sky_refl = mix(u.horizon.xyz, u.zenith.xyz, smoothstep(0.0, 1.0, pow(max(refl.y, 0.0), 0.55)));
  let l_raw = u.sun_sphere.xyz - p;
  let l_sun = select(u.sun_dir.xyz, normalize(l_raw), length(l_raw) > 1e-6);
  let sv = smoothstep(-0.18, 0.05, l_sun.y + 0.06) * (1.0 - u.sky_params.x * 0.92);
  let sh = max(dot(nw, normalize(l_sun + v)), 0.0);
  let s_glint = u.sun_tint.xyz * (sv * (pow(sh, 110.0) * 2.15 + pow(sh, 16.0) * 0.34));
  let ms = pow(max(dot(nw, normalize(u.moon_dir.xyz + v)), 0.0), 64.0) * u.sky_params.x * smoothstep(-0.04, 0.05, u.moon_dir.y);
  let lit_body = body * (u.ambient.xyz * 0.85 + u.sun_color.xyz * (0.45 * max(dot(nw, u.sun_dir.xyz), 0.0)) + u.moon_color.xyz * 0.8);
  var col = mix(lit_body, sky_refl, clamp(fr * 0.88 + 0.14, 0.0, 1.0)) + s_glint + vec3<f32>(0.55, 0.68, 0.96) * (ms * 0.55);
  col = mix(col, mix(vec3<f32>(0.88, 0.93, 0.98), u.horizon.xyz, 0.25), clamp(foam * 0.82, 0.0, 1.0));
  return mix(col, u.horizon.xyz, (1.0 - exp(-min(dist, 2400.0) * 0.00052)) * 0.62);
}

fn sky_cute_sd_ellipse(px: f32, py: f32, rx: f32, ry: f32) -> f32 {
  let nx = px / rx; let ny = py / ry;
  return (sqrt(nx * nx + ny * ny) - 1.0) * min(rx, ry);
}
fn sky_cute_sd_segment(px: f32, py: f32, ax: f32, ay: f32, bx: f32, by: f32) -> f32 {
  let pax = px - ax; let pay = py - ay; let bax = bx - ax; let bay = by - ay;
  let h = clamp((pax * bax + pay * bay) / max(bax * bax + bay * bay, 1e-8), 0.0, 1.0);
  return sqrt((pax - bax * h) * (pax - bax * h) + (pay - bay * h) * (pay - bay * h));
}
fn sky_cute_sd_parabola(px: f32, py: f32, hw: f32, k: f32) -> f32 {
  let cx = clamp(px, -hw, hw); let cy = k * cx * cx;
  let dx = px - cx; let dy = py - cy;
  if (abs(px) <= hw) { let sl = 2.0 * k * cx; return abs(dy) / sqrt(1.0 + sl * sl); }
  return sqrt(dx * dx + dy * dy);
}
fn sky_eval_cute_sun(o: vec3<f32>, d: vec3<f32>, col_in: vec3<f32>) -> vec4<f32> {
  var col = col_in;
  var sun_mask: f32 = 0.0;
  let R = u.sun_sphere.w;
  if (R <= 1.0) { return vec4<f32>(col, 0.0); }
  let C = u.sun_sphere.xyz;
  let oc = o - C;
  let b = dot(oc, d);
  if (-b <= 0.0) { return vec4<f32>(col, 0.0); }
  let perp_sq = max(dot(oc, oc) - b * b, 0.0);
  let rho = sqrt(perp_sq) / R;
  if (rho > 3.6) { return vec4<f32>(col, 0.0); }

  let yaw = u.sun_pose.x; let pitch = u.sun_pose.y; let roll = u.sun_pose.z; let anim_t = u.sun_pose.w;
  let gaze_x = u.sun_eyes.x; let gaze_y = u.sun_eyes.y; let blink_l = u.sun_eyes.z; let blink_r = u.sun_eyes.w;
  let m_smile = u.sun_face.x; let m_o = u.sun_face.y; let brow_a = u.sun_face.z; let blush_p = u.sun_face.w;

  let halo_tint = mix(vec3<f32>(1.0, 0.86, 0.42), u.sun_tint.xyz, 0.5);
  let halo_fade = smoothstep(3.6, 1.25, rho);
  col += halo_tint * ((exp(-max(rho - 0.85, 0.0) * 1.75) * 0.46 + exp(-max(rho - 0.95, 0.0) * 0.80) * 0.15) * halo_fade);

  let cyw = cos(yaw); let syw = sin(yaw);
  let cpt = cos(pitch); let spt = sin(pitch);
  let crl = cos(roll); let srl = sin(roll);
  let r1 = vec3<f32>(cyw, 0.0, -syw);
  let f_fwd = vec3<f32>(syw * cpt, spt, cyw * cpt);
  let u1 = vec3<f32>(-syw * spt, cpt, -cyw * spt);
  let f_right = r1 * crl + u1 * srl; let f_up = u1 * crl - r1 * srl;

  if (rho < 1.55) {
    let q = (o + d * (-b)) - C;
    let ph = atan2(dot(q, f_up), dot(q, f_right)) + anim_t * 0.16;
    let pet = pow(0.5 + 0.5 * cos(ph * 12.0), 1.6);
    let breath = 1.0 + 0.045 * sin(anim_t * 2.4 + ph * 3.0) + 0.08 * blush_p;
    let r_out = 1.02 + (0.28 * pet + 0.04) * breath;
    let pm = smoothstep(r_out + 0.045, r_out - 0.025, rho) * smoothstep(0.88, 1.01, rho);
    if (pm > 0.001) {
      let tt = clamp((rho - 0.96) / max(r_out - 0.96, 0.05), 0.0, 1.0);
      let pc = mix(mix(vec3<f32>(1.0, 0.72, 0.24), u.sun_tint.xyz, 0.35),
                   mix(vec3<f32>(1.0, 0.95, 0.55), u.sun_tint.xyz, 0.25), tt) * (1.02 + 0.12 * pet);
      col = mix(col, pc, pm * 0.92);
      sun_mask = max(sun_mask, pm * 0.62);
    }
  }
  if (perp_sq < R * R) {
    let t_hit = -b - sqrt(max(R * R - perp_sq, 0.0));
    if (t_hit > 0.0) {
      let N = ((o + d * t_hit) - C) / R;
      let ndv = max(dot(N, -d), 0.0);
      let kr = f_fwd * 0.75 + f_up * 0.48 - f_right * 0.42;
      let ndl = max(dot(N, select(f_fwd, kr / length(kr), length(kr) > 1e-6)), 0.0);
      let gran = 0.97 + 0.03 * sky_fbm2(N.x * 7.5 + anim_t * 0.08, N.y * 7.5 - anim_t * 0.06, 2);
      var sc = mix(mix(vec3<f32>(1.0, 0.62, 0.20), u.sun_tint.xyz, 0.25),
                   mix(vec3<f32>(1.0, 0.85, 0.32), u.sun_tint.xyz, 0.25), smoothstep(0.05, 0.58, ndv));
      sc = mix(sc, mix(vec3<f32>(1.0, 0.97, 0.68), u.sun_tint.xyz, 0.18), smoothstep(0.42, 0.96, ndl) * 0.72) * gran;
      sc += vec3<f32>(1.0, 0.93, 0.65) * (pow(1.0 - ndv, 3.0) * 0.42);
      if (dot(N, f_fwd) > 0.0) {
        let fx = dot(N, f_right); let fy = dot(N, f_up);
        let aa: f32 = 0.020;
        let ink = vec3<f32>(0.24, 0.11, 0.05); let cheek_c = vec3<f32>(1.0, 0.44, 0.36);
        let mouth_in = vec3<f32>(0.56, 0.17, 0.12); let tongue_c = vec3<f32>(1.0, 0.52, 0.52);
        let shine_c = vec3<f32>(1.0, 1.0, 0.96);
        let ch_m = smoothstep(0.065, -0.04, min(sky_cute_sd_ellipse(fx + 0.42, fy + 0.07, 0.155, 0.095),
                                                sky_cute_sd_ellipse(fx - 0.42, fy + 0.07, 0.155, 0.095)));
        sc = mix(sc, cheek_c, ch_m * (0.48 + 0.34 * blush_p));
        let gx = gaze_x * 0.055; let gy = gaze_y * 0.045;
        for (var side: i32 = 0; side < 2; side++) {
          let ex = select(0.25, -0.25, side == 0);
          let bv = select(blink_r, blink_l, side == 0);
          let hw = clamp(-bv, 0.0, 1.0); let ww = clamp(bv - 1.0, 0.0, 1.0); let sq = clamp(bv, 0.0, 1.0);
          if (hw > 0.01) {
            let ad = sky_cute_sd_parabola(fx - ex, fy - 0.145, 0.105, -6.5) - 0.026;
            sc = mix(sc, ink, smoothstep(aa, -aa, ad) * hw);
          }
          if (ww > 0.01) {
            let sg = select(-1.0, 1.0, side == 0);
            let wd = min(sky_cute_sd_segment(fx, fy, ex - sg * 0.075, 0.155, ex + sg * 0.055, 0.10),
                         sky_cute_sd_segment(fx, fy, ex + sg * 0.055, 0.10, ex - sg * 0.075, 0.045)) - 0.022;
            sc = mix(sc, ink, smoothstep(aa, -aa, wd) * ww);
          }
          let ow = (1.0 - hw) * (1.0 - ww);
          if (ow > 0.01) {
            let ox = fx - (ex + gx); let oy = fy - (0.10 + gy);
            let em = smoothstep(aa, -aa, sky_cute_sd_ellipse(ox, oy, 0.095, mix(0.112, 0.018, sq)));
            sc = mix(sc, ink, em * ow);
            if (sq < 0.55) {
              let sm = max(smoothstep(0.012, -0.008, sky_cute_sd_ellipse(ox + 0.032, oy - 0.042, 0.033, 0.036)),
                           smoothstep(0.010, -0.006, sky_cute_sd_ellipse(ox - 0.034, oy + 0.038, 0.016, 0.016)));
              sc = mix(sc, shine_c, sm * em * (1.0 - smoothstep(0.15, 0.55, sq)) * ow);
            }
          }
        }
        for (var side: i32 = 0; side < 2; side++) {
          let bx_c = select(0.25, -0.25, side == 0);
          let by_c = select(0.265 + abs(brow_a) * 0.065, 0.265 + max(-brow_a, 0.0) * 0.055 - max(brow_a, 0.0) * 0.015, side == 0);
          let tl = select(-0.10 * brow_a, 0.14 * max(brow_a, 0.0), side == 0);
          let lbx = fx - bx_c;
          let bd = sky_cute_sd_parabola(lbx, fy - (by_c + 0.018) - tl * lbx, 0.082, -2.6) - 0.015;
          sc = mix(sc, ink, smoothstep(0.016, -0.014, bd) * 0.78);
        }
        let sw = 1.0 - smoothstep(0.06, 0.36, m_o);
        if (sw > 0.01) {
          if (m_smile <= 0.06) {
            sc = mix(sc, ink, smoothstep(aa, -aa, sky_cute_sd_parabola(fx, fy + 0.195, 0.155, 2.8) - 0.023) * sw);
          } else {
            let hmw = 0.165 + 0.025 * m_smile; let uu = fx / hmw;
            let yt = -0.115 + 0.024 * uu * uu; let yb = yt - mix(0.015, 0.170, m_smile) * max(0.0, 1.0 - uu * uu);
            let ix = select(0.0, 1.0, abs(uu) <= 1.0);
            let isd = max(max(fy - yt, yb - fy), abs(fx) - hmw);
            let ga = sky_cute_sd_parabola(fx, fy + 0.195, 0.155, 2.8) - 0.023;
            let bo = smoothstep(0.06, 0.25, m_smile);
            let om = smoothstep(0.020, -0.008, isd) * ix;
            let fm = smoothstep(-0.004, -0.022, isd) * ix;
            let tm = smoothstep(0.014, -0.012, sky_cute_sd_ellipse(fx, fy + 0.255, 0.090, 0.056)) * fm;
            sc = mix(sc, ink, smoothstep(aa, -aa, ga) * (1.0 - bo) * sw);
            sc = mix(sc, ink, om * bo * sw);
            sc = mix(sc, mouth_in, fm * bo * sw);
            sc = mix(sc, tongue_c, tm * bo * sw);
          }
        }
        let ow = smoothstep(0.18, 0.52, m_o);
        if (ow > 0.01) {
          let os = mix(0.74, 1.0, clamp((m_o - 0.35) / 0.65, 0.0, 1.0));
          let od = sky_cute_sd_ellipse(fx, fy + 0.175, 0.068 * os, 0.082 * os);
          let fm = smoothstep(0.002, -0.016, od);
          let tm = smoothstep(0.012, -0.010, sky_cute_sd_ellipse(fx, fy + 0.175 + 0.045 * os, 0.044 * os, 0.032 * os)) * fm;
          sc = mix(sc, ink, smoothstep(0.022, 0.002, od) * ow);
          sc = mix(sc, mouth_in, fm * ow);
          sc = mix(sc, tongue_c, tm * ow);
        }
      }
      let eaa = smoothstep(1.006, 0.992, rho);
      col = mix(col, sc, eaa);
      sun_mask = max(sun_mask, eaa);
    }
  }
  return vec4<f32>(col, sun_mask);
}

fn sky_eval_event(o: vec3<f32>, d: vec3<f32>, col_in: vec3<f32>) -> vec3<f32> {
  var col = col_in;
  let ev_u = u.sky_event_a.w;
  let kind = i32(u.sky_event_b.z + 0.5);
  if (ev_u <= 0.0 || kind <= 0 || d.z >= -1e-4) { return col; }
  let t = (u.sky_event_a.z - o.z) / d.z;
  if (t <= 0.0) { return col; }
  let px = o.x + d.x * t; let py = o.y + d.y * t;
  let hx = u.sky_event_a.x; let hy = u.sky_event_a.y;
  let aux_x = u.sky_event_b.x; let aux_y = u.sky_event_b.y; let seed = u.sky_event_b.w;
  let rx = px - hx; let ry = py - hy;
  if (kind == 1) {
    let al = max(sqrt(aux_x * aux_x + aux_y * aux_y), 1e-6);
    let ax = aux_x / al; let ay = aux_y / al;
    let along = rx * ax + ry * ay; let across = -rx * ay + ry * ax;
    if (along > 110.0 || along < -460.0 || abs(across) > 115.0) { return col; }
    let vis = smoothstep(0.0, 0.06, ev_u) * (1.0 - smoothstep(0.88, 1.0, ev_u));
    if (along < -6.0) {
      let back = -along - 6.0;
      let pn = sky_noise1(back * 0.045 + seed * 3.1) * 2.0 - 1.0;
      let pw = sky_noise1(back * 0.085 + seed * 7.3);
      let hw = 5.5 + back * 0.055 + pw * 4.5;
      let smoke = smoothstep(hw + 4.0, hw * 0.25, abs(across - pn * (1.8 + back * 0.015))) * exp(-back * 0.0045) * smoothstep(440.0, 240.0, back);
      col = mix(col, mix(u.cloud_color.xyz * 1.08, vec3<f32>(1.0, 0.80, 0.48), exp(-back * 0.032)), clamp(smoke * 0.90, 0.0, 1.0) * vis);
    }
    if (along >= -58.0 && along <= -4.0) {
      let fl = smoothstep(-58.0, -16.0, along) * smoothstep(-4.0, -10.0, along);
      let fw = exp(-abs(across) / (5.5 * (0.85 + 0.15 * sin(ev_u * 140.0 + along * 0.5))));
      let cr = exp(-abs(across) / 2.6) * smoothstep(-32.0, -10.0, along);
      col += (vec3<f32>(1.0, 0.52, 0.12) * (fw * fl * 1.55) + vec3<f32>(1.0, 0.96, 0.72) * (cr * fl * 1.45)) * vis;
    }
    let hr = sqrt(along * along + across * across);
    col += vec3<f32>(1.0, 0.78, 0.42) * (exp(-hr * 0.035) * smoothstep(100.0, 30.0, hr) * 0.35 * vis);
    if (along >= -12.0 && along <= 22.0 && abs(across) <= 13.0) {
      let bhw = select(5.2, 5.2 * (1.0 - clamp((along - 6.0) / 15.0, 0.0, 1.0)), along > 6.0);
      let bm = smoothstep(bhw + 1.2, bhw - 0.8, abs(across)) * smoothstep(-12.0, -9.5, along) * smoothstep(22.0, 19.5, along);
      let fhw = 5.0 + 7.5 * clamp((-along - 3.0) / 8.0, 0.0, 1.0);
      let fm = select(0.0, smoothstep(fhw + 1.2, fhw - 0.8, abs(across)) * smoothstep(-12.0, -10.5, along), along >= -12.0 && along <= -2.0);
      col = mix(col, vec3<f32>(0.88, 0.22, 0.18), fm * vis);
      let hc = select(vec3<f32>(0.94, 0.95, 0.98) * (0.85 + 0.15 * (1.0 - abs(across) / 5.5)), vec3<f32>(0.92, 0.24, 0.20), along > 6.0);
      col = mix(col, hc, bm * vis);
    }
    return col;
  }
  if (kind == 2) {
    if (ev_u < 0.35) {
      let au = ev_u / 0.35;
      let srx = px - (hx - aux_x * (1.0 - au)); let sry = py - (hy - aux_y * (1.0 - au));
      let al = max(sqrt(aux_x * aux_x + aux_y * aux_y), 1e-6);
      let ax = aux_x / al; let ay = aux_y / al;
      let along = srx * ax + sry * ay; let across = -srx * ay + sry * ax;
      col += vec3<f32>(1.0, 0.90, 0.56) * (exp(-sqrt(srx * srx + sry * sry) * 0.11) * 1.6);
      if (along < 0.0 && along > -130.0 && abs(across) < 10.0) { col += vec3<f32>(1.0, 0.72, 0.32) * (exp(along * 0.022) * exp(-abs(across) / 2.8) * 0.95); }
      return col;
    }
    let bu = clamp((ev_u - 0.35) / 0.65, 0.0, 1.0);
    let rdist = sqrt(rx * rx + ry * ry);
    if (rdist > 205.0) { return col; }
    let fade = 1.0 - smoothstep(0.60, 1.0, bu);
    col += vec3<f32>(1.0, 0.96, 0.80) * (exp(-bu * 8.5) * exp(-rdist * 0.032) * 1.85);
    let pal = i32(seed * 3.0) % 3;
    let ca = select(select(vec3<f32>(1.0, 0.38, 0.56), vec3<f32>(0.28, 0.92, 1.0), pal == 1), vec3<f32>(1.0, 0.86, 0.25), pal == 0);
    let cb = select(select(vec3<f32>(0.45, 1.0, 0.68), vec3<f32>(1.0, 0.36, 0.88), pal == 1), vec3<f32>(1.0, 0.34, 0.26), pal == 0);
    let rad = 148.0 * pow(bu, 0.58); let droop = 48.0 * bu * bu;
    let sb = i32(seed * 53.0);
    var acc = vec3<f32>(0.0);
    for (var k: i32 = 0; k < 16; k++) {
      let ang = (f32(k) / 16.0) * 6.2831853 + (sky_hash1(sb + k * 7) - 0.5) * 0.16;
      let spd = 0.72 + 0.42 * sky_hash1(sb + k * 13 + 3);
      let dk = cos(ang); let dyk = sin(ang);
      let ex = dk * rad * spd; let ey = dyk * rad * spd - droop * spd;
      let tx = dk * rad * spd * 0.58; let ty = dyk * rad * spd * 0.58 - droop * spd * 0.45;
      let tw = 0.78 + 0.22 * sin(bu * 36.0 + f32(k) * 2.3);
      acc += select(cb, ca, k % 2 == 0) * (exp(-sqrt((rx - ex) * (rx - ex) + (ry - ey) * (ry - ey)) * 0.14) * 1.35 * tw + exp(-sky_cute_sd_segment(rx, ry, tx, ty, ex, ey) * 0.22) * 0.52);
    }
    col += acc * fade;
    return col;
  }
  if (kind == 3) {
    let al = max(sqrt(aux_x * aux_x + aux_y * aux_y), 1e-6);
    let ax = aux_x / al; let ay = aux_y / al;
    let along = rx * ax + ry * ay; let across = -rx * ay + ry * ax;
    if (along > 120.0 || along < -380.0 || abs(across) > 120.0) { return col; }
    let vis = smoothstep(0.0, 0.10, ev_u) * (1.0 - smoothstep(0.78, 1.0, ev_u));
    let hdist = sqrt(along * along + across * across);
    let hfade = smoothstep(115.0, 28.0, hdist);
    col += (vec3<f32>(0.88, 0.98, 1.0) * (exp(-hdist * 0.10) * 2.4) + vec3<f32>(1.0, 0.68, 0.25) * (exp(-hdist * 0.042) * 0.95)) * hfade * vis;
    if (along < 4.0) {
      let back = max(-along, 0.0); let tap = max(1.0 - back / 360.0, 0.12);
      let tfade = smoothstep(375.0, 240.0, back) * smoothstep(115.0, 40.0, abs(across));
      let cr = exp(-abs(across) / (3.8 * tap)) * exp(-back * 0.0085);
      let hl = exp(-abs(across) / (11.5 * tap)) * exp(-back * 0.011);
      let em = smoothstep(0.65, 0.95, sky_noise2(back * 0.09 + seed * 5.0, across * 0.18)) * exp(-abs(across) / (15.0 * tap)) * exp(-back * 0.009);
      col += (mix(vec3<f32>(0.70, 0.94, 1.0), vec3<f32>(1.0, 0.54, 0.18), clamp(back / 190.0, 0.0, 1.0)) * (cr * 1.45 + hl * 0.55) + vec3<f32>(1.0, 0.85, 0.42) * (em * 0.75)) * tfade * vis;
    }
  }
  return col;
}

fn sky_dome_color(o: vec3<f32>, d: vec3<f32>) -> vec3<f32> {
  let up_y = max(d.y, 0.0);
  var col = mix(u.horizon.xyz, u.zenith.xyz, smoothstep(0.0, 1.0, pow(up_y, 0.46)));
  col = mix(col, u.horizon.xyz * 1.08, exp(-up_y * 9.0) * 0.25);
  let sdot = max(dot(d, u.sun_dir.xyz), 0.0);
  let sv = smoothstep(-0.12, 0.05, u.sun_dir.y);
  col += u.sun_tint.xyz * (sv * (0.20 * pow(sdot, 3.5) + 0.30 * pow(sdot, 32.0)));
  var cute_sun_mask: f32 = 0.0;
  if (u.sun_sphere.w > 1.0) {
    let cs = sky_eval_cute_sun(o, d, col);
    col = cs.xyz;
    cute_sun_mask = cs.w;
  } else {
    col += u.sun_tint.xyz * (sv * 5.5 * smoothstep(0.99945, 0.99972, sdot));
  }
  col = sky_eval_event(o, d, col);
  let night = u.sky_params.x;
  if (night > 0.01 && d.y > 0.0) {
    let ef = smoothstep(0.01, 0.14, d.y);
    {
      let q = d * 115.0; let c = vec3<i32>(floor(q));
      let h = sky_hash3(c.x, c.y, c.z);
      if (h > 0.978) {
        let j = vec3<f32>(c) + 0.5 + (vec3<f32>(sky_hash3(c.x + 7, c.y, c.z), sky_hash3(c.x, c.y + 13, c.z), sky_hash3(c.x, c.y, c.z + 29)) - 0.5) * 0.65;
        let st = smoothstep(0.28, 0.03, length(q - j)) * (0.45 + 0.95 * (h - 0.978) / 0.022) * night * ef;
        let th = sky_hash3(c.x + 41, c.y + 19, c.z + 3);
        let sc = select(select(vec3<f32>(1.0, 0.90, 0.74), vec3<f32>(0.96, 0.97, 1.0), th < 0.72), vec3<f32>(0.78, 0.88, 1.0), th < 0.35);
        col += sc * (st * 1.45);
      }
    }
    {
      let q = d * 210.0; let c = vec3<i32>(floor(q));
      let h = sky_hash3(c.x + 101, c.y + 211, c.z + 307);
      if (h > 0.986) {
        let j = vec3<f32>(c) + 0.5 + (vec3<f32>(sky_hash3(c.x + 17, c.y, c.z), sky_hash3(c.x, c.y + 23, c.z), sky_hash3(c.x, c.y, c.z + 37)) - 0.5) * 0.6;
        let st = smoothstep(0.30, 0.04, length(q - j)) * ((h - 0.986) / 0.014) * night * ef;
        col += vec3<f32>(0.80, 0.87, 1.0) * (st * 0.85);
      }
    }
    let md = max(dot(d, u.moon_dir.xyz), 0.0);
    let mv = smoothstep(-0.04, 0.04, u.moon_dir.y) * night;
    let mot = 0.68 + 0.32 * sky_fbm2(d.x * 260.0 + 2.0, d.y * 260.0 + 5.0, 3);
    col = mix(col, vec3<f32>(0.96, 0.94, 0.86) * (0.98 * mot), smoothstep(0.99942, 0.99962, md) * mv);
    col += vec3<f32>(0.50, 0.64, 0.92) * (mv * (0.14 * pow(md, 260.0) + 0.06 * pow(md, 20.0)));
  }
  if (d.y > 0.015) {
    let ih = 1.0 / (d.y + 0.16);
    let cu = d.x * ih * 0.72 + u.sky_params.y * 0.008 + u.sky_params.z * 0.37;
    let cv = d.z * ih * 0.72 + u.sky_params.z * 0.21;
    let n = sky_fbm2(cu, cv, 5);
    let ns = sky_fbm2(cu + u.sun_dir.x * 0.09, cv + u.sun_dir.z * 0.09, 4);
    let dens = smoothstep(0.49, 0.72, n);
    let cov = dens * smoothstep(0.015, 0.16, d.y) * 0.92 * mix(1.0, 0.32, cute_sun_mask);
    if (cov > 0.001) {
      let lit = clamp(0.55 + (n - ns) * 3.4, 0.0, 1.0);
      var silver_dot = sdot;
      if (u.sun_sphere.w > 1.0) {
        let ts = u.sun_sphere.xyz - o;
        if (length(ts) > 1e-6) { silver_dot = max(dot(d, ts / length(ts)), 0.0); }
      }
      let silver = pow(silver_dot, 10.0) * sv * (1.0 - dens * 0.55);
      let sh = mix(u.zenith.xyz * 0.70 + u.horizon.xyz * 0.30, u.cloud_color.xyz * 0.58, 0.55);
      let cc = mix(sh, u.cloud_color.xyz * 1.06, lit) + u.sun_tint.xyz * (silver * 0.55);
      col = mix(col, mix(u.horizon.xyz, cc, smoothstep(0.02, 0.24, d.y)), cov);
    }
  }
  return col;
}

fn sky_backdrop(o: vec3<f32>, d: vec3<f32>) -> vec3<f32> {
  let oc = sky_intersect_curved_ocean(o, d, MISS_T);
  let ocean_hit = oc.y > 0.5;
  let ocean_t = oc.x;
  let terr_t = sky_intersect_terrain3d(o, d, select(MISS_T, ocean_t, ocean_hit));
  if (terr_t >= 0.0) { return sky_shade_terrain3d(o + d * terr_t, terr_t); }
  if (ocean_hit) { return sky_shade_curved_ocean(d, o + d * ocean_t, ocean_t, oc.z > 0.5); }
  return select(u.horizon.xyz * 0.6, sky_dome_color(o, d), d.y >= 0.0 || d.z < -1e-4);
}

// ============================================================================
// 64B Conservative FP16 SoA BVH4 Traversal
// ============================================================================
fn triangle_intersect(r: ptr<function, Ray>, obj_id: i32, skip_smoke: bool) {
  if (obj_id == (*r).pre_obj) { return; }
  let base = u32(obj_id) * 9u;
  let e1 = vec3<f32>(buf_tri_geom[base + 3u], buf_tri_geom[base + 4u], buf_tri_geom[base + 5u]);
  let e2 = vec3<f32>(buf_tri_geom[base + 6u], buf_tri_geom[base + 7u], buf_tri_geom[base + 8u]);
  let pvec = cross((*r).dir, e2);
  let det = dot(e1, pvec);
  if (det <= 1e-8) { return; }
  let inv_det = 1.0 / det;
  let v0 = vec3<f32>(buf_tri_geom[base], buf_tri_geom[base + 1u], buf_tri_geom[base + 2u]);
  let o = (*r).pos - v0;
  let s1 = dot(o, pvec) * inv_det;
  if (s1 < 0.0 || s1 > 1.0) { return; }
  let qvec = cross(o, e1);
  let s2 = dot((*r).dir, qvec) * inv_det;
  if (s2 < 0.0 || s1 + s2 > 1.0) { return; }
  let t = dot(e2, qvec) * inv_det;
  if (t > 0.0 && t < (*r).t) {
    if (skip_smoke && buf_tri_attr[u32(obj_id)].alpha_scale < 0.25) { return; }
    (*r).obj = obj_id;
    (*r).t = t;
    (*r).uv = vec2<f32>(s1, s2);
  }
}

fn bvh_intersect(r: ptr<function, Ray>, skip_smoke: bool) {
  let inv_dir = safe_inv_dir((*r).dir);
  var stack: array<i32, 24>;
  var stack_t: array<f32, 24>;
  var sp: i32 = 0;
  var cur: i32 = 0;
  loop {
    if (cur < 0) {
      let packed = ~bitcast<u32>(cur);
      let first = i32(packed & 0xFFFFFFu);
      let end_idx = first + i32(packed >> 24u);
      for (var i: i32 = first; i < end_idx; i++) {
        triangle_intersect(r, i, skip_smoke);
      }
    } else {
      let idx = u32(cur);
      var b = buf_bvh[idx].bx;
      var t1 = (vec4<f32>(unpack2x16float(b.x), unpack2x16float(b.y)) - (*r).pos.x) * inv_dir.x;
      var t2 = (vec4<f32>(unpack2x16float(b.z), unpack2x16float(b.w)) - (*r).pos.x) * inv_dir.x;
      var tmin = min(t1, t2); var tmax = max(t1, t2);

      b = buf_bvh[idx].by;
      t1 = (vec4<f32>(unpack2x16float(b.x), unpack2x16float(b.y)) - (*r).pos.y) * inv_dir.y;
      t2 = (vec4<f32>(unpack2x16float(b.z), unpack2x16float(b.w)) - (*r).pos.y) * inv_dir.y;
      tmin = max(tmin, min(t1, t2)); tmax = min(tmax, max(t1, t2));

      b = buf_bvh[idx].bz;
      t1 = (vec4<f32>(unpack2x16float(b.x), unpack2x16float(b.y)) - (*r).pos.z) * inv_dir.z;
      t2 = (vec4<f32>(unpack2x16float(b.z), unpack2x16float(b.w)) - (*r).pos.z) * inv_dir.z;
      tmin = max(tmin, min(t1, t2)); tmax = min(tmax, max(t1, t2));

      tmin = max(tmin, vec4<f32>(0.0));
      tmax = min(tmax, vec4<f32>((*r).t));

      let ch = buf_bvh[idx].child;
      var best_c: i32 = 0; var best_t: f32 = MISS_T;

      if (ch.x != 0 && tmin.x <= tmax.x) { best_c = ch.x; best_t = tmin.x; }
      if (ch.y != 0 && tmin.y <= tmax.y) {
        if (tmin.y < best_t) { if (best_c != 0 && sp < 24) { stack[sp] = best_c; stack_t[sp] = best_t; sp++; } best_c = ch.y; best_t = tmin.y; }
        else if (sp < 24) { stack[sp] = ch.y; stack_t[sp] = tmin.y; sp++; }
      }
      if (ch.z != 0 && tmin.z <= tmax.z) {
        if (tmin.z < best_t) { if (best_c != 0 && sp < 24) { stack[sp] = best_c; stack_t[sp] = best_t; sp++; } best_c = ch.z; best_t = tmin.z; }
        else if (sp < 24) { stack[sp] = ch.z; stack_t[sp] = tmin.z; sp++; }
      }
      if (ch.w != 0 && tmin.w <= tmax.w) {
        if (tmin.w < best_t) { if (best_c != 0 && sp < 24) { stack[sp] = best_c; stack_t[sp] = best_t; sp++; } best_c = ch.w; best_t = tmin.w; }
        else if (sp < 24) { stack[sp] = ch.w; stack_t[sp] = tmin.w; sp++; }
      }
      if (best_c != 0) { cur = best_c; continue; }
    }
    var popped = false;
    while (sp > 0) {
      sp--;
      if (stack_t[sp] < (*r).t) { cur = stack[sp]; popped = true; break; }
    }
    if (!popped) { break; }
  }
}

fn hit_test(r_in: Ray) -> bool {
  var r = r_in;
  let inv_dir = safe_inv_dir(r.dir);
  var stack: array<i32, 24>;
  var sp: i32 = 0;
  let init_t = r.t;
  var cur: i32 = 0;
  loop {
    if (cur < 0) {
      let packed = ~bitcast<u32>(cur);
      let first = i32(packed & 0xFFFFFFu);
      let end_idx = first + i32(packed >> 24u);
      for (var i: i32 = first; i < end_idx; i++) {
        triangle_intersect(&r, i, true);
        if (r.t != init_t) { return true; }
      }
    } else {
      let idx = u32(cur);
      var b = buf_bvh[idx].bx;
      var t1 = (vec4<f32>(unpack2x16float(b.x), unpack2x16float(b.y)) - r.pos.x) * inv_dir.x;
      var t2 = (vec4<f32>(unpack2x16float(b.z), unpack2x16float(b.w)) - r.pos.x) * inv_dir.x;
      var tmin = min(t1, t2); var tmax = max(t1, t2);
      b = buf_bvh[idx].by;
      t1 = (vec4<f32>(unpack2x16float(b.x), unpack2x16float(b.y)) - r.pos.y) * inv_dir.y;
      t2 = (vec4<f32>(unpack2x16float(b.z), unpack2x16float(b.w)) - r.pos.y) * inv_dir.y;
      tmin = max(tmin, min(t1, t2)); tmax = min(tmax, max(t1, t2));
      b = buf_bvh[idx].bz;
      t1 = (vec4<f32>(unpack2x16float(b.x), unpack2x16float(b.y)) - r.pos.z) * inv_dir.z;
      t2 = (vec4<f32>(unpack2x16float(b.z), unpack2x16float(b.w)) - r.pos.z) * inv_dir.z;
      tmin = max(tmin, min(t1, t2)); tmax = min(tmax, max(t1, t2));
      tmin = max(tmin, vec4<f32>(0.0)); tmax = min(tmax, vec4<f32>(r.t));
      let ch = buf_bvh[idx].child;
      var next: i32 = 0;
      if (ch.x != 0 && tmin.x <= tmax.x) { next = ch.x; }
      if (ch.y != 0 && tmin.y <= tmax.y) { if (next != 0 && sp < 24) { stack[sp] = ch.y; sp++; } else { next = ch.y; } }
      if (ch.z != 0 && tmin.z <= tmax.z) { if (next != 0 && sp < 24) { stack[sp] = ch.z; sp++; } else { next = ch.z; } }
      if (ch.w != 0 && tmin.w <= tmax.w) { if (next != 0 && sp < 24) { stack[sp] = ch.w; sp++; } else { next = ch.w; } }
      if (next != 0) { cur = next; continue; }
    }
    if (sp == 0) { return false; }
    sp--;
    cur = stack[sp];
  }
}

fn intersect_scene(r: ptr<function, Ray>, skip_smoke: bool) {
  (*r).t = MISS_T;
  (*r).pre_obj = (*r).obj;
  (*r).obj = -1;
  bvh_intersect(r, skip_smoke);
  if ((*r).obj != -1) {
    let base = u32((*r).obj) * 9u;
    let e1 = vec3<f32>(buf_tri_geom[base + 3u], buf_tri_geom[base + 4u], buf_tri_geom[base + 5u]);
    let e2 = vec3<f32>(buf_tri_geom[base + 6u], buf_tri_geom[base + 7u], buf_tri_geom[base + 8u]);
    let gn = normalize(cross(e1, e2));
    let attr = buf_tri_attr[u32((*r).obj)];
    if (attr.n0.w > 0.5) {
      let w0 = 1.0 - (*r).uv.x - (*r).uv.y;
      let sn = attr.n0.xyz * w0 + attr.n1.xyz * (*r).uv.x + attr.n2.xyz * (*r).uv.y;
      let sl = length(sn);
      (*r).n = select(gn, sn / sl, sl > 1e-6);
    } else {
      (*r).n = gn;
    }
    (*r).pos += (*r).dir * (*r).t;
  }
}

fn shade_dir(pos: vec3<f32>, dir: vec3<f32>, n: vec3<f32>, skip_obj: i32, diff: vec3<f32>, spec: vec3<f32>, ke: f32, shadows: bool) -> vec3<f32> {
  if (!sky_sun_reaches(pos.y)) { return vec3<f32>(0.0); }
  var ret = vec3<f32>(0.0);
  if (max(u.sun_color.x, max(u.sun_color.y, u.sun_color.z)) > 0.001) {
    let ndl = dot(n, u.sun_dir.xyz);
    if (ndl > 0.0) {
      let h = normalize(-dir + u.sun_dir.xyz);
      let c = (diff * min(ndl, 1.0) + spec * pow(clamp(dot(n, h), 0.0, 1.0), ke)) * u.sun_color.xyz;
      if (!shadows || !hit_test(Ray(-1, skip_obj, 500.0, 0.0, pos + 1e-3 * u.sun_dir.xyz, u.sun_dir.xyz, vec3<f32>(0.0), vec2<f32>(0.0)))) {
        ret += c;
      }
    }
  }
  if (max(u.moon_color.x, max(u.moon_color.y, u.moon_color.z)) > 0.001) {
    let ndl = dot(n, u.moon_dir.xyz);
    if (ndl > 0.0) {
      let h = normalize(-dir + u.moon_dir.xyz);
      let c = (diff * min(ndl, 1.0) + spec * pow(clamp(dot(n, h), 0.0, 1.0), ke)) * u.moon_color.xyz;
      if (!shadows || !hit_test(Ray(-1, skip_obj, 500.0, 0.0, pos + 1e-3 * u.moon_dir.xyz, u.moon_dir.xyz, vec3<f32>(0.0), vec2<f32>(0.0)))) {
        ret += c;
      }
    }
  }
  return ret;
}

fn shade_analytic(pos: vec3<f32>, dir: vec3<f32>, kind: i32) -> vec3<f32> {
  let n = select(vec3<f32>(0.0, 0.0, 1.0), vec3<f32>(0.0, 1.0, 0.0), kind == 1);
  let alb = sky_analytic_albedo(kind, pos);
  let sp = vec3<f32>(0.05); let ke = 8.0;
  var ret = alb * 0.55 * sky_ambient_scale(pos.y) + shade_dir(pos, dir, n, -1, alb, sp, ke, true);
  for (var i: u32 = 0u; i < u.light_count; i++) {
    let to_l = u.lights[i].xyz - pos;
    let ndtl = dot(n, to_l);
    if (ndtl <= 0.0) { continue; }
    let d2 = dot(to_l, to_l); let dist = sqrt(d2);
    let ld = to_l / dist;
    let h = normalize(-dir + ld);
    let c = (alb * min(ndtl / dist, 1.0) + sp * pow(clamp(dot(n, h), 0.0, 1.0), ke)) * (u.lights[i].w / max(d2, 1e-4));
    if (max(c.x, max(c.y, c.z)) < 0.01) { continue; }
    let so = pos + 1e-3 * ld;
    if (!hit_test(Ray(-1, -1, dist, 0.0, so, ld, vec3<f32>(0.0), vec2<f32>(0.0))) && !sky_analytic_occludes(so, ld, dist)) {
      ret += c;
    }
  }
  return ret;
}

fn sample_mtl_tex(tex_id: i32, uv: vec2<f32>) -> vec3<f32> {
  if (tex_id < 16) { return sample_block_tile(tex_id, uv); }
  if (tex_id == 16) { return textureSampleLevel(u_tex_pod_pos, u_sampler, clamp(uv, vec2<f32>(0.0), vec2<f32>(1.0)), 0.0).rgb; }
  if (tex_id == 17) { return textureSampleLevel(u_tex_pod_neg, u_sampler, clamp(uv, vec2<f32>(0.0), vec2<f32>(1.0)), 0.0).rgb; }
  return textureSampleLevel(u_tex_pod_roof, u_sampler, clamp(uv, vec2<f32>(0.0), vec2<f32>(1.0)), 0.0).rgb;
}

fn shade_phong(r: Ray, attr: TriangleAttr, shadows: bool) -> vec3<f32> {
  let mtl = buf_mtl[u32(max(attr.material_id, 0))];
  var amb = mtl.m0.xyz; var diff = mtl.m1.xyz; let spec = mtl.m2.xyz; let ke = mtl.m2.w;
  let tex_id = i32(floor(mtl.m1.w + 0.5));
  if (tex_id >= 0) {
    let tuv = attr.uv1 * r.uv.x + attr.uv2 * r.uv.y + attr.uv0 * (1.0 - r.uv.x - r.uv.y);
    diff = sample_mtl_tex(tex_id, tuv);
    amb = diff * 0.5;
  }
  var ret = amb * sky_ambient_scale(r.pos.y) + shade_dir(r.pos, r.dir, r.n, r.obj, diff, spec, ke, shadows);
  for (var i: u32 = 0u; i < u.light_count; i++) {
    let to_l = u.lights[i].xyz - r.pos;
    let ndtl = dot(r.n, to_l);
    if (ndtl <= 0.0) { continue; }
    let d2 = dot(to_l, to_l); let dist = sqrt(d2);
    let ld = to_l / dist;
    let h = normalize(-r.dir + ld);
    let c = (diff * min(ndtl / dist, 1.0) + spec * pow(clamp(dot(r.n, h), 0.0, 1.0), ke)) * (u.lights[i].w / max(d2, 1e-4));
    if (max(c.x, max(c.y, c.z)) < 0.01) { continue; }
    if (!shadows) { ret += c; }
    else {
      let so = r.pos + 1e-3 * ld;
      if (!hit_test(Ray(-1, r.obj, dist, 0.0, so, ld, vec3<f32>(0.0), vec2<f32>(0.0))) && !sky_analytic_occludes(so, ld, dist)) {
        ret += c;
      }
    }
  }
  return ret;
}

@compute @workgroup_size(8, 8)
fn cs_main(@builtin(global_invocation_id) gid: vec3<u32>) {
  let w = u32(u.dims.x); let h = u32(u.dims.y);
  if (gid.x >= w || gid.y >= h) { return; }

  let dx = normalize(cross(u.view, u.up));
  let dy = normalize(cross(dx, u.view));
  let center = u.eye + u.view * (u.dims.x * 0.5) / tan(u.fov * 0.5);
  let px = f32(gid.x) + 0.5 - u.dims.x * 0.5;
  let py = u.dims.y * 0.5 - (f32(gid.y) + 0.5);
  let rd = normalize(center + px * dx + py * dy - u.eye);

  var r = Ray(-1, -1, MISS_T, 1.0, u.eye, rd, vec3<f32>(0.0), vec2<f32>(0.0));
  var rgb = vec3<f32>(0.0);

  for (var layer: i32 = 0; layer < 8; layer++) {
    if (r.i <= 0.1) { break; }
    let orig = r.pos;
    intersect_scene(&r, false);
    let ah = sky_intersect_analytic(orig, r.dir, r.t);
    let akind = i32(ah.y);
    if (akind != 0) {
      let hp = orig + r.dir * ah.x;
      var ac = shade_analytic(hp, r.dir, akind);
      if (akind == 1) { ac = sky_apply_haze(ac, ah.x); }
      rgb += ac * r.i;
      r.i = 0.0;
      break;
    }
    if (r.obj == -1) {
      if (sky_enabled()) { rgb += sky_backdrop(orig, r.dir) * r.i; }
      r.i = 0.0;
      break;
    }
    let attr = buf_tri_attr[u32(r.obj)];
    let alpha = clamp(buf_mtl[u32(max(attr.material_id, 0))].m0.w * attr.alpha_scale, 0.0, 1.0);
    let weight = r.i * alpha;
    let shadows = (alpha >= 0.25) && (weight >= 0.05);
    rgb += shade_phong(r, attr, shadows) * weight;
    r.i *= (1.0 - alpha);
    r.pos += 1e-3 * r.dir;
  }

  if (r.i > 0.1) {
    let orig = r.pos;
    intersect_scene(&r, true);
    let ah = sky_intersect_analytic(orig, r.dir, r.t);
    let akind = i32(ah.y);
    if (akind != 0) {
      let hp = orig + r.dir * ah.x;
      var ac = shade_analytic(hp, r.dir, akind);
      if (akind == 1) { ac = sky_apply_haze(ac, ah.x); }
      rgb += ac * r.i;
    } else if (r.obj != -1) {
      rgb += shade_phong(r, buf_tri_attr[u32(r.obj)], true) * r.i;
    } else if (sky_enabled()) {
      rgb += sky_backdrop(orig, r.dir) * r.i;
    }
  }

  textureStore(img_output, vec2<i32>(i32(gid.x), i32(gid.y)), vec4<f32>(clamp(rgb, vec3<f32>(0.0), vec3<f32>(1.0)), 1.0));
}
`;

const WGSL_BLIT_SRC = `
@group(0) @binding(0) var src_tex: texture_2d<f32>;

@vertex
fn vs_main(@builtin(vertex_index) vid: u32) -> @builtin(position) vec4<f32> {
  let x = select(-1.0, 3.0, vid == 1u);
  let y = select(-1.0, 3.0, vid == 2u);
  return vec4<f32>(x, y, 0.0, 1.0);
}

@fragment
fn fs_main(@builtin(position) frag_pos: vec4<f32>) -> @location(0) vec4<f32> {
  let dims = vec2<i32>(textureDimensions(src_tex, 0));
  let xy = clamp(vec2<i32>(i32(frag_pos.x), i32(frag_pos.y)), vec2<i32>(0), dims - vec2<i32>(1));
  return textureLoad(src_tex, xy, 0);
}
`;

class WebGPURenderer {
  constructor(canvas, device, ctx, format, computePipeline, blitPipeline, world) {
    this.name = "WebGPU";
    this.isWebGPU = true;
    this.canvas = canvas;
    this.device = device;
    this.ctx = ctx;
    this.format = format;
    this.computePipeline = computePipeline;
    this.blitPipeline = blitPipeline;
    this.destroyed = false;

    this.uniformRaw = new ArrayBuffer(464);
    this.uniformF32 = new Float32Array(this.uniformRaw);
    this.uniformU32 = new Uint32Array(this.uniformRaw);
    this.bufUniform = device.createBuffer({
      size: 464,
      usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST
    });
    this.bufBVH = null; this.bufGeom = null; this.bufAttr = null; this.bufMtl = null;
    this.mtlBuf = new Float32Array(0);
    this.sampler = device.createSampler({ magFilter: "nearest", minFilter: "nearest", addressModeU: "clamp-to-edge", addressModeV: "clamp-to-edge" });
    this.texBlocks = this.makeTex(world.atlas.size, world.atlas.size);
    this.texPodPos = this.makeTex(256, 256);
    this.texPodNeg = this.makeTex(256, 256);
    this.texPodRoof = this.makeTex(256, 256);
    this.uploadedAtlasVer = -1;
    this.uploadedLiveryVer = -1;
    this.outTex = null; this.outW = 0; this.outH = 0;
    this.computeBindGroup = null; this.blitBindGroup = null; this.bindGroupDirty = true;

    this.ensureStorageBuf("bufBVH", 256);
    this.ensureStorageBuf("bufGeom", 256);
    this.ensureStorageBuf("bufAttr", 256);
    this.ensureStorageBuf("bufMtl", 256);
    this.syncTextures(world);
  }

  static async create(canvas, world) {
    if (!navigator.gpu) throw new Error("navigator.gpu unavailable.");
    const adapter = await navigator.gpu.requestAdapter({ powerPreference: "high-performance" });
    if (!adapter) throw new Error("No WebGPU adapter.");
    const device = await adapter.requestDevice();
    const ctx = canvas.getContext("webgpu");
    if (!ctx) { device.destroy(); throw new Error("No webgpu context."); }
    const format = navigator.gpu.getPreferredCanvasFormat();
    ctx.configure({ device, format, alphaMode: "opaque" });

    const rtMod = device.createShaderModule({ code: WGSL_RT_SRC });
    if (rtMod.getCompilationInfo) {
      const info = await rtMod.getCompilationInfo();
      const errs = info.messages.filter(m => m.type === "error");
      if (errs.length > 0) {
        device.destroy();
        throw new Error("WGSL compile error: " + errs.map(e => `L${e.lineNum}: ${e.message}`).join("; "));
      }
    }
    const blitMod = device.createShaderModule({ code: WGSL_BLIT_SRC });
    const [cp, bp] = await Promise.all([
      device.createComputePipelineAsync({ layout: "auto", compute: { module: rtMod, entryPoint: "cs_main" } }),
      device.createRenderPipelineAsync({
        layout: "auto",
        vertex: { module: blitMod, entryPoint: "vs_main" },
        fragment: { module: blitMod, entryPoint: "fs_main", targets: [{ format }] },
        primitive: { topology: "triangle-list" }
      })
    ]);
    return new WebGPURenderer(canvas, device, ctx, format, cp, bp, world);
  }

  makeTex(w, h) {
    return this.device.createTexture({
      size: [w, h],
      format: "rgba8unorm",
      usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST | GPUTextureUsage.RENDER_ATTACHMENT
    });
  }

  syncTextures(world) {
    if (world.atlas.version !== this.uploadedAtlasVer && world.atlas.canvas) {
      this.device.queue.copyExternalImageToTexture(
        { source: world.atlas.canvas }, { texture: this.texBlocks }, [world.atlas.size, world.atlas.size]
      );
      this.uploadedAtlasVer = world.atlas.version;
    }
    if (world.pod.liveryVersion !== this.uploadedLiveryVer) {
      const liv = world.pod.liveryTextures;
      const bpr = liv.size * 4;
      this.device.queue.writeTexture({ texture: this.texPodPos },  liv.sidePos, { bytesPerRow: bpr }, [liv.size, liv.size]);
      this.device.queue.writeTexture({ texture: this.texPodNeg },  liv.sideNeg, { bytesPerRow: bpr }, [liv.size, liv.size]);
      this.device.queue.writeTexture({ texture: this.texPodRoof }, liv.roof,    { bytesPerRow: bpr }, [liv.size, liv.size]);
      this.uploadedLiveryVer = world.pod.liveryVersion;
    }
  }

  ensureStorageBuf(prop, needed) {
    const cur = this[prop];
    const aligned = Math.max(256, (needed + 15) & ~15);
    if (cur && cur.size >= aligned) return cur;
    let cap = cur ? cur.size : 256;
    while (cap < aligned) cap *= 2;
    if (cur) cur.destroy();
    const buf = this.device.createBuffer({ size: cap, usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST });
    this[prop] = buf;
    this.bindGroupDirty = true;
    return buf;
  }

  ensureOutputTex(w, h) {
    if (this.outTex && this.outW === w && this.outH === h) return;
    if (this.outTex) this.outTex.destroy();
    this.outW = w; this.outH = h;
    this.outTex = this.device.createTexture({
      size: [w, h], format: "rgba8unorm",
      usage: GPUTextureUsage.STORAGE_BINDING | GPUTextureUsage.TEXTURE_BINDING
    });
    this.blitBindGroup = this.device.createBindGroup({
      layout: this.blitPipeline.getBindGroupLayout(0),
      entries: [{ binding: 0, resource: this.outTex.createView() }]
    });
    this.bindGroupDirty = true;
  }

  rebuildBindGroup() {
    this.computeBindGroup = this.device.createBindGroup({
      layout: this.computePipeline.getBindGroupLayout(0),
      entries: [
        { binding: 0,  resource: { buffer: this.bufUniform } },
        { binding: 1,  resource: { buffer: this.bufBVH } },
        { binding: 2,  resource: { buffer: this.bufGeom } },
        { binding: 3,  resource: { buffer: this.bufAttr } },
        { binding: 4,  resource: { buffer: this.bufMtl } },
        { binding: 5,  resource: this.texBlocks.createView() },
        { binding: 6,  resource: this.texPodPos.createView() },
        { binding: 7,  resource: this.texPodNeg.createView() },
        { binding: 8,  resource: this.texPodRoof.createView() },
        { binding: 9,  resource: this.sampler },
        { binding: 10, resource: this.outTex.createView() }
      ]
    });
    this.bindGroupDirty = false;
  }

  render(world) {
    if (this.destroyed || world.width <= 0 || world.height <= 0) return;
    const device = this.device, bvh = world.bvh;
    this.syncTextures(world);

    const bvhBytes  = Math.max(1, bvh.node4Count) * 64;
    const geomBytes = Math.max(1, bvh.triCount) * 36;
    const attrBytes = Math.max(1, bvh.triCount) * 80;
    const mtls = world.materials.materials;
    const mtlFloats = Math.max(1, mtls.length) * 12;
    const mtlBytes = mtlFloats * 4;
    if (this.mtlBuf.length < mtlFloats) this.mtlBuf = new Float32Array(mtlFloats);
    for (let i = 0; i < mtls.length; i++) {
      const m = mtls[i], o = i * 12;
      this.mtlBuf[o]   = m.ambient[0];  this.mtlBuf[o+1] = m.ambient[1];  this.mtlBuf[o+2] = m.ambient[2];  this.mtlBuf[o+3] = m.alpha;
      this.mtlBuf[o+4] = m.diffuse[0];  this.mtlBuf[o+5] = m.diffuse[1];  this.mtlBuf[o+6] = m.diffuse[2];  this.mtlBuf[o+7] = m.tex_id;
      this.mtlBuf[o+8] = m.specular[0]; this.mtlBuf[o+9] = m.specular[1]; this.mtlBuf[o+10]= m.specular[2]; this.mtlBuf[o+11]= m.specular_exp;
    }

    this.ensureStorageBuf("bufBVH", bvhBytes);
    this.ensureStorageBuf("bufGeom", geomBytes);
    this.ensureStorageBuf("bufAttr", attrBytes);
    this.ensureStorageBuf("bufMtl", mtlBytes);
    this.ensureOutputTex(world.width, world.height);
    if (this.bindGroupDirty) this.rebuildBindGroup();

    device.queue.writeBuffer(this.bufBVH,  0, bvh.bvh4Raw,      0, bvhBytes);
    device.queue.writeBuffer(this.bufGeom, 0, bvh.triGeom36.buffer, bvh.triGeom36.byteOffset, geomBytes);
    device.queue.writeBuffer(this.bufAttr, 0, bvh.triAttr80Raw, 0, attrBytes);
    device.queue.writeBuffer(this.bufMtl,  0, this.mtlBuf.buffer, this.mtlBuf.byteOffset, mtlBytes);

    const f = this.uniformF32, u32 = this.uniformU32;
    const cam = world.camera, sky = world.sky, ls = world.lights;
    f[0] = world.width; f[1] = world.height; f[2] = cam.fov; u32[3] = Math.min(8, ls.length) >>> 0;
    f[4] = cam.position[0];  f[5] = cam.position[1];  f[6] = cam.position[2];  f[7] = 0;
    f[8] = cam.direction[0]; f[9] = cam.direction[1]; f[10]= cam.direction[2]; f[11]= 0;
    f[12]= cam.up[0];        f[13]= cam.up[1];        f[14]= cam.up[2];        f[15]= 0;
    for (let i = 0; i < 8; i++) {
      const o = 16 + i * 4;
      if (i < ls.length) { f[o] = ls[i][0]; f[o+1] = ls[i][1]; f[o+2] = ls[i][2]; f[o+3] = ls[i][3]; }
      else { f[o] = f[o+1] = f[o+2] = f[o+3] = 0; }
    }
    // Offset 48 floats (192 bytes)
    f[48] = sky.sun_dir[0];     f[49] = sky.sun_dir[1];     f[50] = sky.sun_dir[2];     f[51] = sky.enabled ? 1.0 : 0.0;
    f[52] = sky.sun_color[0];   f[53] = sky.sun_color[1];   f[54] = sky.sun_color[2];   f[55] = 0;
    f[56] = sky.sun_tint[0];    f[57] = sky.sun_tint[1];    f[58] = sky.sun_tint[2];    f[59] = 0;
    f[60] = sky.moon_dir[0];    f[61] = sky.moon_dir[1];    f[62] = sky.moon_dir[2];    f[63] = 0;
    f[64] = sky.moon_color[0];  f[65] = sky.moon_color[1];  f[66] = sky.moon_color[2];  f[67] = 0;
    f[68] = sky.ambient[0];     f[69] = sky.ambient[1];     f[70] = sky.ambient[2];     f[71] = 0;
    f[72] = sky.zenith[0];      f[73] = sky.zenith[1];      f[74] = sky.zenith[2];      f[75] = 0;
    f[76] = sky.horizon[0];     f[77] = sky.horizon[1];     f[78] = sky.horizon[2];     f[79] = 0;
    f[80] = sky.cloud_color[0]; f[81] = sky.cloud_color[1]; f[82] = sky.cloud_color[2]; f[83] = 0;
    f[84] = sky.night;          f[85] = sky.cloud_time;     f[86] = sky.seed;           f[87] = 0;
    f[88] = sky.surface_y;      f[89] = sky.slab_back_z;    f[90] = sky.ground_far_z;   f[91] = 0;
    f[92] = sky.sun_sphere[0];  f[93] = sky.sun_sphere[1];  f[94] = sky.sun_sphere[2];  f[95] = sky.sun_sphere[3];
    f[96] = sky.sun_pose[0];    f[97] = sky.sun_pose[1];    f[98] = sky.sun_pose[2];    f[99] = sky.sun_pose[3];
    f[100]= sky.sun_eyes[0];    f[101]= sky.sun_eyes[1];    f[102]= sky.sun_eyes[2];    f[103]= sky.sun_eyes[3];
    f[104]= sky.sun_face[0];    f[105]= sky.sun_face[1];    f[106]= sky.sun_face[2];    f[107]= sky.sun_face[3];
    f[108]= sky.sky_event_a[0]; f[109]= sky.sky_event_a[1]; f[110]= sky.sky_event_a[2]; f[111]= sky.sky_event_a[3];
    f[112]= sky.sky_event_b[0]; f[113]= sky.sky_event_b[1]; f[114]= sky.sky_event_b[2]; f[115]= sky.sky_event_b[3];
    device.queue.writeBuffer(this.bufUniform, 0, this.uniformRaw);

    const enc = device.createCommandEncoder();
    const cp = enc.beginComputePass();
    cp.setPipeline(this.computePipeline);
    cp.setBindGroup(0, this.computeBindGroup);
    cp.dispatchWorkgroups((world.width + 7) >> 3, (world.height + 7) >> 3, 1);
    cp.end();

    const rp = enc.beginRenderPass({
      colorAttachments: [{ view: this.ctx.getCurrentTexture().createView(), loadOp: "clear", storeOp: "store", clearValue: { r: 0, g: 0, b: 0, a: 1 } }]
    });
    rp.setPipeline(this.blitPipeline);
    rp.setBindGroup(0, this.blitBindGroup);
    rp.draw(3);
    rp.end();
    device.queue.submit([enc.finish()]);
  }

  destroy() {
    this.destroyed = true;
    try {
      this.bufUniform?.destroy(); this.bufBVH?.destroy(); this.bufGeom?.destroy();
      this.bufAttr?.destroy(); this.bufMtl?.destroy();
      this.texBlocks?.destroy(); this.texPodPos?.destroy(); this.texPodNeg?.destroy(); this.texPodRoof?.destroy();
      this.outTex?.destroy(); this.device?.destroy();
    } catch (_) {}
  }
}
