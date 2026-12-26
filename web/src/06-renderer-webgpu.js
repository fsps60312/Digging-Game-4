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
  geom_n: vec3<f32>,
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
@group(0) @binding(11) var u_linear_sampler: sampler;
@group(0) @binding(12) var u_tex_terrain: texture_2d<f32>;

const MISS_T: f32 = 1e30;

fn safe_inv_dir(dir: vec3<f32>) -> vec3<f32> {
  return vec3<f32>(
    select(1.0 / dir.x, select(-1e8, 1e8, dir.x >= 0.0), abs(dir.x) < 1e-8),
    select(1.0 / dir.y, select(-1e8, 1e8, dir.y >= 0.0), abs(dir.y) < 1e-8),
    select(1.0 / dir.z, select(-1e8, 1e8, dir.z >= 0.0), abs(dir.z) < 1e-8)
  );
}

fn sky_enabled() -> bool { return u.sun_dir.w > 0.5; }
${CPP_WGSL_SKY_SRC}

fn sample_block_tile(tile_id: i32, uv: vec2<f32>) -> vec3<f32> {
  let tx = f32(tile_id & 3);
  let ty = f32(tile_id >> 2);
  let wrap = (uv.x < 0.0 || uv.x > 1.001 || uv.y < 0.0 || uv.y > 1.001);
  let wuv = select(uv, fract(uv), wrap);
  let inner = clamp(wuv, vec2<f32>(0.01), vec2<f32>(0.99));
  return textureSampleLevel(u_tex_blocks, u_sampler, (vec2<f32>(tx, ty) + inner) * 0.25, 0.0).rgb;
}

fn sample_terrain_tile(slot: i32, uv: vec2<f32>) -> vec3<f32> {
  let col = f32(slot % 6);
  let row = f32(slot / 6);
  let cuv = clamp(uv, vec2<f32>(0.0), vec2<f32>(1.0));
  let local = (vec2<f32>(0.5) + cuv * vec2<f32>(95.0, 255.0)) / vec2<f32>(96.0, 256.0);
  let auv = (vec2<f32>(col, row) + local) / vec2<f32>(6.0, 3.0);
  return textureSampleLevel(u_tex_terrain, u_linear_sampler, auv, 0.0).rgb;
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
    (*r).geom_n = gn;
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

fn shade_dir(pos: vec3<f32>, dir: vec3<f32>, n: vec3<f32>, gn: vec3<f32>, skip_obj: i32, diff: vec3<f32>, spec: vec3<f32>, ke: f32, shadows: bool) -> vec3<f32> {
  if (!SkySunReaches(pos)) { return vec3<f32>(0.0); }
  let mc = max(abs(pos.x), max(abs(pos.y), abs(pos.z)));
  let bias = max(1e-3, 2e-4 * length(pos - u.eye) + 2e-6 * mc);
  var ret = vec3<f32>(0.0);
  if (max(u.sun_color.x, max(u.sun_color.y, u.sun_color.z)) > 0.001) {
    let ndl = dot(n, u.sun_dir.xyz);
    if (ndl > 0.0) {
      let h = normalize(-dir + u.sun_dir.xyz);
      let c = (diff * min(ndl, 1.0) + spec * pow(clamp(dot(n, h), 0.0, 1.0), ke)) * u.sun_color.xyz;
      if (!shadows || !hit_test(Ray(-1, skip_obj, 2000.0, 0.0, pos + (gn + u.sun_dir.xyz) * bias, u.sun_dir.xyz, vec3<f32>(0.0), vec3<f32>(0.0), vec2<f32>(0.0)))) {
        ret += c;
      }
    }
  }
  if (max(u.moon_color.x, max(u.moon_color.y, u.moon_color.z)) > 0.001) {
    let ndl = dot(n, u.moon_dir.xyz);
    if (ndl > 0.0) {
      let h = normalize(-dir + u.moon_dir.xyz);
      let c = (diff * min(ndl, 1.0) + spec * pow(clamp(dot(n, h), 0.0, 1.0), ke)) * u.moon_color.xyz;
      if (!shadows || !hit_test(Ray(-1, skip_obj, 2000.0, 0.0, pos + (gn + u.moon_dir.xyz) * bias, u.moon_dir.xyz, vec3<f32>(0.0), vec3<f32>(0.0), vec2<f32>(0.0)))) {
        ret += c;
      }
    }
  }
  return ret;
}

fn sample_mtl_tex(tex_id: i32, uv: vec2<f32>) -> vec3<f32> {
  if (tex_id < 16) { return sample_block_tile(tex_id, uv); }
  if (tex_id == 16) { return textureSampleLevel(u_tex_pod_pos, u_linear_sampler, clamp(uv, vec2<f32>(0.0), vec2<f32>(1.0)), 0.0).rgb; }
  if (tex_id == 17) { return textureSampleLevel(u_tex_pod_neg, u_linear_sampler, clamp(uv, vec2<f32>(0.0), vec2<f32>(1.0)), 0.0).rgb; }
  if (tex_id == 18) { return textureSampleLevel(u_tex_pod_roof, u_linear_sampler, clamp(uv, vec2<f32>(0.0), vec2<f32>(1.0)), 0.0).rgb; }
  return sample_terrain_tile(tex_id - 19, uv);
}

fn shade_phong(r: Ray, attr: TriangleAttr, shadows: bool) -> vec3<f32> {
  let mtl = buf_mtl[u32(max(attr.material_id, 0))];
  var amb = mtl.m0.xyz; var diff = mtl.m1.xyz; let spec = mtl.m2.xyz; let ke = mtl.m2.w;
  let tex_id = i32(floor(mtl.m1.w + 0.5));
  if (tex_id >= 0) {
    let tuv = attr.uv1 * r.uv.x + attr.uv2 * r.uv.y + attr.uv0 * (1.0 - r.uv.x - r.uv.y);
    diff = sample_mtl_tex(tex_id, tuv) * mtl.m1.xyz;
    amb = diff * 0.5;
  }
  let hemi = mix(0.76, 1.12, r.n.y * 0.5 + 0.5);
  var ret = amb * SkyAmbientScale(r.pos) * hemi + shade_dir(r.pos, r.dir, r.n, r.geom_n, r.obj, diff, spec, ke, shadows);
  let mc = max(abs(r.pos.x), max(abs(r.pos.y), abs(r.pos.z)));
  let pt_bias = max(1e-3, 1e-4 * length(r.pos - u.eye) + 2e-6 * mc);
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
      if (!hit_test(Ray(-1, r.obj, max(dist - pt_bias, 1e-4), 0.0, r.pos + r.geom_n * pt_bias, ld, vec3<f32>(0.0), vec3<f32>(0.0), vec2<f32>(0.0)))) {
        ret += c;
      }
    }
  }
  if (sky_enabled() && r.pos.z < u.sky_geom.y - 0.5) {
    ret = SkyApplyAerialHaze(ret, length(r.pos - u.eye));
  }
  return ret;
}

fn subpixel_jitter(px: vec2<f32>, f: f32) -> vec2<f32> {
  let ign = fract(52.9829189 * fract(0.06711056 * px.x + 0.00583715 * px.y));
  return vec2<f32>(fract(ign + 0.7548776662 * f), fract(fract(ign * 1.6180339887 + 0.317) + 0.5698402910 * f));
}

@compute @workgroup_size(8, 8)
fn cs_main(@builtin(global_invocation_id) gid: vec3<u32>) {
  let w = u32(u.dims.x); let h = u32(u.dims.y);
  if (gid.x >= w || gid.y >= h) { return; }

  let jit = subpixel_jitter(vec2<f32>(f32(gid.x), f32(gid.y)), u.sky_params.w);
  let dx = normalize(cross(u.view, u.up));
  let dy = normalize(cross(dx, u.view));
  let center = u.eye + u.view * (u.dims.x * 0.5) / tan(u.fov * 0.5);
  let px = (f32(gid.x) + jit.x) - u.dims.x * 0.5;
  let py = u.dims.y * 0.5 - (f32(gid.y) + jit.y);
  let rd = normalize(center + px * dx + py * dy - u.eye);

  var r = Ray(-1, -1, MISS_T, 1.0, u.eye, rd, vec3<f32>(0.0), vec3<f32>(0.0), vec2<f32>(0.0));
  var rgb = vec3<f32>(0.0);

  for (var layer: i32 = 0; layer < 8; layer++) {
    if (r.i <= 0.1) { break; }
    let orig = r.pos;
    intersect_scene(&r, false);
    if (r.obj == -1) {
      if (sky_enabled()) { rgb += SkyBackdrop(orig, r.dir) * r.i; }
      r.i = 0.0;
      break;
    }
    let attr = buf_tri_attr[u32(r.obj)];
    let alpha = clamp(buf_mtl[u32(max(attr.material_id, 0))].m0.w * attr.alpha_scale, 0.0, 1.0);
    let weight = r.i * alpha;
    let shadows = (alpha >= 0.25) && (weight >= 0.05);
    rgb += shade_phong(r, attr, shadows) * weight;
    r.i *= (1.0 - alpha);
    let cont_eps = max(1e-3, 2e-6 * max(abs(r.pos.x), max(abs(r.pos.y), abs(r.pos.z))));
    r.pos += cont_eps * r.dir;
  }

  if (r.i > 0.1) {
    let orig = r.pos;
    intersect_scene(&r, true);
    if (r.obj != -1) {
      rgb += shade_phong(r, buf_tri_attr[u32(r.obj)], true) * r.i;
    } else if (sky_enabled()) {
      rgb += SkyBackdrop(orig, r.dir) * r.i;
    }
  }

  rgb += vec3<f32>((jit.x + jit.y - 1.0) * (0.5 / 255.0));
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
    this.gpuInfo = "WebGPU";
    device.addEventListener?.("uncapturederror", (ev) => {
      if (typeof dg4Log !== "undefined") {
        dg4Log.error("WEBGPU", `uncapturederror: ${ev.error ? ev.error.message : String(ev)}`);
      }
    });
    device.lost?.then((info) => {
      if (!this.destroyed && typeof dg4Log !== "undefined") {
        dg4Log.error("WEBGPU", `device lost (reason=${info.reason}): ${info.message}`);
      }
    });

    this.uniformRaw = new ArrayBuffer(464);
    this.uniformF32 = new Float32Array(this.uniformRaw);
    this.uniformU32 = new Uint32Array(this.uniformRaw);
    this.bufUniform = device.createBuffer({
      size: 464,
      usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST
    });
    this.bufBVH = null; this.bufGeom = null; this.bufAttr = null; this.bufMtl = null;
    this.sampler = device.createSampler({ magFilter: "nearest", minFilter: "nearest", addressModeU: "clamp-to-edge", addressModeV: "clamp-to-edge" });
    this.linearSampler = device.createSampler({ magFilter: "linear", minFilter: "linear", addressModeU: "clamp-to-edge", addressModeV: "clamp-to-edge" });
    this.texBlocks = this.makeTex(world.atlas.size, world.atlas.size);
    this.texPodPos = this.makeTex(256, 256);
    this.texPodNeg = this.makeTex(256, 256);
    this.texPodRoof = this.makeTex(256, 256);
    this.texTerrain = this.makeTex(96 * 6, 256 * 3);
    this.uploadedSlotVersion = new Int32Array(18);
    this.uploadedAtlasVer = -1;
    this.uploadedLiveryVer = -1;
    this.frameIndex = 0;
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
    const ai = adapter.info || {};
    const infoStr = [ai.vendor, ai.architecture, ai.device, ai.description].filter(Boolean).join(" / ") || "WebGPU";
    const lim = adapter.limits || {};
    if (typeof dg4Log !== "undefined") {
      dg4Log.info("WEBGPU", `adapter=${infoStr}`);
      dg4Log.info("WEBGPU", `limits: maxStorageBuf=${lim.maxStorageBufferBindingSize || "?"} maxBuf=${lim.maxBufferSize || "?"} wgSize=${lim.maxComputeWorkgroupSizeX || "?"}x${lim.maxComputeWorkgroupSizeY || "?"}`);
    }
    const device = await adapter.requestDevice();
    const ctx = canvas.getContext("webgpu");
    if (!ctx) { device.destroy(); throw new Error("No webgpu context."); }
    const format = navigator.gpu.getPreferredCanvasFormat();
    if (typeof dg4Log !== "undefined") dg4Log.info("WEBGPU", `format=${format}`);
    ctx.configure({ device, format, alphaMode: "opaque" });

    const rtMod = device.createShaderModule({ code: WGSL_RT_SRC });
    if (rtMod.getCompilationInfo) {
      const info = await rtMod.getCompilationInfo();
      for (const m of info.messages) {
        if (m.type !== "error" && typeof dg4Log !== "undefined") {
          dg4Log.warn("SHADER", `WGSL ${m.type} L${m.lineNum}: ${m.message}`);
        }
      }
      const errs = info.messages.filter(m => m.type === "error");
      if (errs.length > 0) {
        const msg = errs.map(e => `L${e.lineNum}: ${e.message}`).join("; ");
        if (typeof dg4Log !== "undefined") dg4Log.error("SHADER", "WGSL compile error: " + msg);
        device.destroy();
        throw new Error("WGSL compile error: " + msg);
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
    const r = new WebGPURenderer(canvas, device, ctx, format, cp, bp, world);
    r.gpuInfo = infoStr;
    return r;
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
    const slots = world.farLandscape && world.farLandscape.slots;
    if (slots) {
      for (let s = 0; s < slots.length; s++) {
        const slot = slots[s];
        if (slot.occupied && slot.version !== this.uploadedSlotVersion[s]) {
          const ox = (s % 6) * 96;
          const oy = Math.floor(s / 6) * 256;
          this.device.queue.writeTexture(
            { texture: this.texTerrain, origin: [ox, oy, 0] },
            slot.pixels,
            { bytesPerRow: 96 * 4, rowsPerImage: 256 },
            [96, 256, 1]
          );
          this.uploadedSlotVersion[s] = slot.version;
        }
      }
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
        { binding: 10, resource: this.outTex.createView() },
        { binding: 11, resource: this.linearSampler },
        { binding: 12, resource: this.texTerrain.createView() }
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
    const mtlBytes  = Math.max(1, world.mtlCount) * 48;

    this.ensureStorageBuf("bufBVH", bvhBytes);
    this.ensureStorageBuf("bufGeom", geomBytes);
    this.ensureStorageBuf("bufAttr", attrBytes);
    this.ensureStorageBuf("bufMtl", mtlBytes);
    this.ensureOutputTex(world.width, world.height);
    if (this.bindGroupDirty) this.rebuildBindGroup();

    if (bvh.node4Count > 0) device.queue.writeBuffer(this.bufBVH,  0, bvh.bvh4Raw.buffer,      bvh.bvh4Raw.byteOffset,      bvhBytes);
    if (bvh.triCount > 0)   device.queue.writeBuffer(this.bufGeom, 0, bvh.triGeom36.buffer,    bvh.triGeom36.byteOffset,    geomBytes);
    if (bvh.triCount > 0)   device.queue.writeBuffer(this.bufAttr, 0, bvh.triAttr80Raw.buffer, bvh.triAttr80Raw.byteOffset, attrBytes);
    if (world.mtlCount > 0) device.queue.writeBuffer(this.bufMtl,  0, world.mtlFlat.buffer,    world.mtlFlat.byteOffset,    mtlBytes);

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
    this.frameIndex = (this.frameIndex + 1) & 0xFFFF;
    f[84] = sky.night;          f[85] = sky.cloud_time;     f[86] = sky.seed;           f[87] = this.frameIndex;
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
      this.texTerrain?.destroy();
      this.outTex?.destroy(); this.device?.destroy();
    } catch (_) {}
  }
}
