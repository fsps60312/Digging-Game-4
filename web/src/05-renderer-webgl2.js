// ============================================================================
// WebGL 2 Fragment-Shader Ray-Tracing Renderer (Automatic Fallback & Baseline)
// ============================================================================
const GL_VS_SRC = `#version 300 es
precision highp float;
void main() {
  vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
  gl_Position = vec4(pos, 0.0, 1.0);
}
`;

const GL_FS_SRC = `#version 300 es
precision highp float;
precision highp int;
precision highp sampler2D; // CRITICAL: prevent mobile Adreno/Mali/Apple lowp texelFetch corruption!

uniform sampler2D u_bvh;
uniform sampler2D u_tri_geom;
uniform sampler2D u_tri_attr;
uniform sampler2D u_materials;
uniform sampler2D u_tex_blocks;   // 200x200 (4x4 grid of 50x50 block PNGs)
uniform sampler2D u_tex_pod_pos;  // 256x256 pod side (+Z) livery
uniform sampler2D u_tex_pod_neg;  // 256x256 pod side (-Z) livery
uniform sampler2D u_tex_pod_roof; // 256x256 pod arch roof livery

uniform vec2  u_dims;
uniform vec3  u_eye;
uniform vec3  u_view;
uniform vec3  u_up;
uniform float u_fov;
uniform int   u_light_count;
uniform vec4  u_lights[8];

uniform int   u_sky_enabled;
uniform vec3  u_sky_sun_dir;
uniform vec3  u_sky_sun_color;
uniform vec3  u_sky_sun_tint;
uniform vec3  u_sky_moon_dir;
uniform vec3  u_sky_moon_color;
uniform vec3  u_sky_ambient;
uniform vec3  u_sky_zenith;
uniform vec3  u_sky_horizon;
uniform vec3  u_sky_cloud_color;
uniform vec4  u_sky_params; // (night, cloud_time, seed, 0)
uniform vec4  u_sky_geom;   // (surface_y, slab_back_z, ground_far_z, 0)
uniform vec4  u_sky_sun_sphere;
uniform vec4  u_sky_sun_pose;
uniform vec4  u_sky_sun_eyes;
uniform vec4  u_sky_sun_face;
uniform vec4  u_sky_event_a;
uniform vec4  u_sky_event_b;

out vec4 fragColor;

const float MISS_T = 1.0e30;
const float MISS_T_THRESH = 1.0e29;

vec4 Fetch(sampler2D tex, int idx) {
  return texelFetch(tex, ivec2(idx & 1023, idx >> 10), 0);
}

vec3 SafeInvDir(vec3 d) {
  return vec3(
    abs(d.x) < 1e-8 ? (d.x >= 0.0 ? 1e8 : -1e8) : 1.0 / d.x,
    abs(d.y) < 1e-8 ? (d.y >= 0.0 ? 1e8 : -1e8) : 1.0 / d.y,
    abs(d.z) < 1e-8 ? (d.z >= 0.0 ? 1e8 : -1e8) : 1.0 / d.z
  );
}

// ============================================================================
// Procedural Sky & Far Landscape (mirrored with src/render/sky_model.cpp)
// ============================================================================
uint SkyPcg(uint v) {
  uint state = v * 747796405u + 2891336453u;
  uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
  return (word >> 22u) ^ word;
}
float SkyHash1(int i) { return float(SkyPcg(uint(i))) * (1.0 / 4294967296.0); }
float SkyHash2(int x, int y) { return float(SkyPcg(uint(x) ^ SkyPcg(uint(y) + 0x9E3779B9u))) * (1.0 / 4294967296.0); }
float SkyHash3(int x, int y, int z) { return float(SkyPcg(uint(x) ^ SkyPcg(uint(y) ^ SkyPcg(uint(z))))) * (1.0 / 4294967296.0); }

float SkyNoise1(float x) {
  float i = floor(x), f = x - i;
  float u = f * f * (3.0 - 2.0 * f);
  int ii = int(i);
  return mix(SkyHash1(ii), SkyHash1(ii + 1), u);
}
float SkyNoise2(float x, float y) {
  float ix = floor(x), iy = floor(y), fx = x - ix, fy = y - iy;
  float ux = fx * fx * (3.0 - 2.0 * fx);
  float uy = fy * fy * (3.0 - 2.0 * fy);
  int xi = int(ix), yi = int(iy);
  return mix(mix(SkyHash2(xi, yi), SkyHash2(xi + 1, yi), ux),
             mix(SkyHash2(xi, yi + 1), SkyHash2(xi + 1, yi + 1), ux), uy);
}
float SkyFbm1(float x, int oct) {
  float s = 0.0, a = 0.5, norm = 0.0;
  for (int o = 0; o < 5; o++) {
    if (o >= oct) break;
    s += a * SkyNoise1(x); norm += a; x = x * 2.03 + 17.1; a *= 0.5;
  }
  return s / norm;
}
float SkyRidge1(float x, int oct) {
  float s = 0.0, a = 0.5, norm = 0.0;
  for (int o = 0; o < 5; o++) {
    if (o >= oct) break;
    float r = 1.0 - abs(SkyNoise1(x) * 2.0 - 1.0);
    s += a * r * r; norm += a; x = x * 2.07 + 31.7; a *= 0.5;
  }
  return s / norm;
}
float SkyFbm2(float x, float y, int oct) {
  float s = 0.0, a = 0.5, norm = 0.0;
  for (int o = 0; o < 5; o++) {
    if (o >= oct) break;
    s += a * SkyNoise2(x, y); norm += a;
    x = x * 2.02 + 13.7; y = y * 2.02 + 7.3; a *= 0.5;
  }
  return s / norm;
}
float SkyRidge2(float x, float y, int oct) {
  float s = 0.0, a = 0.5, norm = 0.0;
  for (int o = 0; o < 4; o++) {
    if (o >= oct) break;
    float r = 1.0 - abs(SkyNoise2(x, y) * 2.0 - 1.0);
    s += a * r * r; norm += a;
    float nx = x * 1.95 - y * 0.45 + 11.3;
    float ny = x * 0.45 + y * 1.95 + 5.7;
    x = nx; y = ny; a *= 0.5;
  }
  return s / norm;
}

float SkySurfaceFactor(float y) { return smoothstep(u_sky_geom.x - 9.0, u_sky_geom.x + 0.5, y); }
vec3 SkyAmbientScale(float y) {
  if (u_sky_enabled == 0) return vec3(1.0);
  return mix(vec3(1.0), u_sky_ambient, SkySurfaceFactor(y));
}
bool SkySunReaches(float y) { return (u_sky_enabled != 0) && (y >= u_sky_geom.x - 0.35); }

bool SkyIntersectAnalytic(vec3 o, vec3 d, float max_t, out float out_t, out int out_kind) {
  out_kind = 0; out_t = max_t;
  if (u_sky_enabled == 0) return false;
  float sy = u_sky_geom.x, bz = u_sky_geom.y, fz = u_sky_geom.z;
  if (d.y < -1e-6 && o.y > sy) {
    float tg = (sy - o.y) / d.y;
    if (tg > 1e-4 && tg < out_t) {
      float pz = o.z + d.z * tg;
      if (pz < bz && pz > fz) { out_t = tg; out_kind = 1; }
    }
  }
  float wz = bz - 0.02;
  if (d.z < -1e-6 && o.z > wz) {
    float tw = (wz - o.z) / d.z;
    if (tw > 1e-4 && tw < out_t && o.y + d.y * tw < sy) { out_t = tw; out_kind = 2; }
  }
  return out_kind != 0;
}

bool SkyAnalyticOccludes(vec3 o, vec3 d, float dist) {
  if (u_sky_enabled == 0) return false;
  float sy = u_sky_geom.x, bz = u_sky_geom.y, fz = u_sky_geom.z;
  if (abs(d.y) > 1e-6) {
    float tg = (sy - o.y) / d.y;
    if (tg > 1e-3 && tg < dist) {
      float pz = o.z + d.z * tg;
      if (pz < bz && pz > fz) return true;
    }
  }
  float wz = bz - 0.02;
  if (abs(d.z) > 1e-6) {
    float tw = (wz - o.z) / d.z;
    if (tw > 1e-3 && tw < dist && o.y + d.y * tw < sy) return true;
  }
  return false;
}

vec3 SampleBlockTile(int tileId, vec2 uv) {
  int tx = tileId & 3;
  int ty = tileId >> 2;
  vec2 inner = clamp(uv, vec2(0.01), vec2(0.99));
  return texture(u_tex_blocks, (vec2(float(tx), float(ty)) + inner) * 0.25).rgb;
}

vec3 SkyAnalyticAlbedo(int kind, vec3 p) {
  float sy = u_sky_geom.x, bz = u_sky_geom.y, fz = u_sky_geom.z;
  if (kind == 1) {
    float n1 = SkyFbm2(p.x * 0.055, p.z * 0.055, 3);
    float n2 = SkyNoise2(p.x * 0.45, p.z * 0.45);
    vec3 g = mix(vec3(0.22, 0.38, 0.13), vec3(0.36, 0.46, 0.17), n1);
    g = mix(g, vec3(0.43, 0.35, 0.22), smoothstep(0.64, 0.78, SkyFbm2(p.x * 0.022 + 5.0, p.z * 0.022, 3)));
    g *= 0.88 + 0.24 * n2;
    g = mix(g, vec3(0.40, 0.28, 0.17) * (0.9 + 0.2 * n2), smoothstep(bz - 1.8, bz - 0.2, p.z));
    float fb = smoothstep(fz + 12.0, fz, p.z);
    return mix(g, vec3(0.22, 0.39, 0.13), fb * 0.65);
  }
  vec2 uv = vec2(fract(p.x / 6.0), 1.0 - fract(p.y / 6.0));
  vec3 soil = SampleBlockTile(0, uv);
  float dd = mix(1.0, 0.78, clamp((sy - p.y) / 900.0, 0.0, 1.0));
  return soil * (0.55 * dd);
}

vec3 SkyApplyAerialHaze(vec3 col, float dist) {
  return mix(col, u_sky_horizon, 1.0 - exp(-dist * 0.00095));
}

const float SKY_SEA_LEVEL_OFFSET   = -4.0;
const float SKY_OCEAN_CURVE_Z      = -1150.0;
const float SKY_OCEAN_CURVE_RADIUS = 1400.0;

float SkyTerrainGauss(float dx, float dz, float rx, float rz) {
  float u = dx / rx, v = dz / rz;
  return exp(-(u * u + v * v));
}

float SkyEvalTerrainHeight(float x, float z) {
  float sy = u_sky_geom.x, gz = u_sky_geom.z, sd = u_sky_params.z;
  float seaY = sy + SKY_SEA_LEVEL_OFFSET;
  float dt = max(gz - z, 0.0);
  float ls = smoothstep(0.0, 50.0, dt);
  if (ls <= 0.0) return sy;
  float wx = x + 62.0 * (SkyFbm2(x * 0.0032 + sd * 0.7 + 3.1, z * 0.0032 + 7.4, 2) - 0.5);
  float wz = z + 62.0 * (SkyFbm2(x * 0.0032 + sd * 1.1 + 19.7, z * 0.0032 + 2.3, 2) - 0.5);
  float cn = (SkyFbm2(wx * 0.0036 + sd + 13.0, wz * 0.0036 + 9.0, 3) - 0.5) * 190.0;
  float cf = 1.0 - smoothstep(430.0, 790.0, dt + cn);
  float mf = smoothstep(180.0, 560.0, dt + cn * 0.65);
  float baseH = mix(sy, seaY - 10.0, mf);
  float massifs =
    1.02 * SkyTerrainGauss(wx + 116.0, wz + 410.0, 76.0, 165.0) +
    0.98 * SkyTerrainGauss(wx - 110.0, wz + 425.0, 72.0, 165.0) +
    0.88 * SkyTerrainGauss(wx + 372.0, wz + 485.0, 98.0, 190.0) +
    0.90 * SkyTerrainGauss(wx - 385.0, wz + 475.0, 98.0, 190.0) +
    0.22 * SkyTerrainGauss(wx + 24.0,  wz + 490.0, 65.0, 125.0);
  if (abs(wx) > 520.0) {
    float wxp = mod(wx + 520.0, 1040.0) - 520.0;
    massifs += 0.80 * SkyTerrainGauss(wxp, wz + 495.0, 120.0, 185.0);
  }
  float pm = min(1.0, massifs);
  float ft = 26.0 * SkyFbm2(wx * 0.0085 + sd * 1.3 + 11.0, wz * 0.0085 + 23.0, 3) * smoothstep(45.0, 210.0, dt) * cf;
  float al = 118.0 * (0.45 + 0.55 * SkyRidge2(wx * 0.0052 + sd * 1.9 + 5.0, wz * 0.0052 + 17.0, 4)) * pm * cf;
  float rd = 9.0 * (SkyRidge2(wx * 0.0185 + sd * 2.3 + 31.0, wz * 0.0185 + 13.0, 2) - 0.45) * pm * cf;
  float sl = (1.0 - pm) * smoothstep(120.0, 340.0, dt) * 8.0;
  float h = mix(seaY - 10.0, baseH + ft * (0.35 + 0.65 * pm) + al + rd - sl, cf);
  return mix(sy, h, ls);
}

bool SkyIntersectCurvedOcean(vec3 o, vec3 d, float maxT, out float outT, out bool outCurved) {
  outT = maxT; outCurved = false;
  float seaY = u_sky_geom.x + SKY_SEA_LEVEL_OFFSET, gz = u_sky_geom.z;
  bool hit = false;
  if (d.y < -1e-6 && o.y > seaY) {
    float tf = (seaY - o.y) / d.y;
    if (tf > 1e-3 && tf < outT) {
      float pz = o.z + d.z * tf;
      if (pz <= gz && pz >= SKY_OCEAN_CURVE_Z) { outT = tf; outCurved = false; hit = true; }
    }
  }
  float yc = seaY - SKY_OCEAN_CURVE_RADIUS, zc = SKY_OCEAN_CURVE_Z;
  float oy = o.y - yc, oz = o.z - zc, a = d.y * d.y + d.z * d.z;
  if (a > 1e-8) {
    float b = oy * d.y + oz * d.z;
    float c = oy * oy + oz * oz - SKY_OCEAN_CURVE_RADIUS * SKY_OCEAN_CURVE_RADIUS;
    float disc = b * b - a * c;
    if (disc >= 0.0) {
      float sq = sqrt(disc);
      float t0 = (-b - sq) / a, t1 = (-b + sq) / a;
      if (t0 > 1e-3 && t0 < outT && (o.z + d.z * t0) <= zc + 0.5) { outT = t0; outCurved = true; hit = true; }
      else if (t1 > 1e-3 && t1 < outT && (o.z + d.z * t1) <= zc + 0.5) { outT = t1; outCurved = true; hit = true; }
    }
  }
  return hit;
}

bool SkyIntersectTerrain3D(vec3 o, vec3 d, float maxT, out float outT, out vec3 outP) {
  outT = maxT; outP = o;
  float zN = u_sky_geom.z, zF = SKY_OCEAN_CURVE_Z;
  if (d.z >= -1e-4 && (o.z > zN || o.z < zF)) return false;
  float tMin = 0.0, tMax = maxT;
  if (abs(d.z) > 1e-6) {
    float tz0 = (zN - o.z) / d.z, tz1 = (zF - o.z) / d.z;
    tMin = max(tMin, min(tz0, tz1)); tMax = min(tMax, max(tz0, tz1));
  } else if (o.z > zN || o.z < zF) return false;
  if (tMax <= tMin + 1e-3) return false;
  float maxH = u_sky_geom.x + 165.0;
  if (d.y > 1e-6) { if (o.y > maxH || (maxH - o.y) / d.y < tMin) return false; }
  else if (d.y < -1e-6 && o.y > maxH) { tMin = max(tMin, (maxH - o.y) / d.y); if (tMax <= tMin + 1e-3) return false; }
  else if (o.y > maxH) return false;
  float t = tMin, prevT = t;
  vec3 p = o + d * t;
  if (p.y - SkyEvalTerrainHeight(p.x, p.z) <= 0.0 && t > 1e-3) { outT = t; outP = p; return true; }
  for (int i = 0; i < 96; i++) {
    t = min(t + max(3.5, 0.032 * t), tMax);
    p = o + d * t;
    if (p.y - SkyEvalTerrainHeight(p.x, p.z) <= 0.0) {
      float lo = prevT, hi = t;
      for (int k = 0; k < 6; k++) {
        float mid = 0.5 * (lo + hi);
        vec3 mp = o + d * mid;
        if (mp.y - SkyEvalTerrainHeight(mp.x, mp.z) <= 0.0) hi = mid; else lo = mid;
      }
      outT = hi; outP = o + d * hi; return true;
    }
    if (t >= tMax) break;
    prevT = t;
  }
  return false;
}

vec3 SkyShadeTerrain3D(vec3 p, float dist) {
  float eps = max(1.0, 0.005 * dist);
  vec3 rawN = vec3(SkyEvalTerrainHeight(p.x - eps, p.z) - SkyEvalTerrainHeight(p.x + eps, p.z),
                   2.0 * eps,
                   SkyEvalTerrainHeight(p.x, p.z - eps) - SkyEvalTerrainHeight(p.x, p.z + eps));
  vec3 n = length(rawN) > 1e-6 ? normalize(rawN) : vec3(0.0, 1.0, 0.0);
  float seaY = u_sky_geom.x + SKY_SEA_LEVEL_OFFSET, rel = p.y - u_sky_geom.x, altSea = p.y - seaY;
  float slope = 1.0 - clamp(n.y, 0.0, 1.0);
  float tn = SkyFbm2(p.x * 0.045 + u_sky_params.z, p.z * 0.045 + 3.0, 3);
  float fn = SkyNoise2(p.x * 0.22, p.z * 0.22);
  vec3 shore = mix(vec3(0.46, 0.40, 0.28), vec3(0.32, 0.30, 0.28), smoothstep(0.28, 0.60, slope));
  vec3 meadow = mix(vec3(0.22, 0.39, 0.13), vec3(0.34, 0.46, 0.17), tn);
  vec3 forest = mix(vec3(0.12, 0.25, 0.14), vec3(0.21, 0.35, 0.17), tn);
  vec3 granite = mix(vec3(0.33, 0.33, 0.38), vec3(0.51, 0.47, 0.45), tn);
  vec3 alb = mix(shore, meadow, smoothstep(1.8, 9.5, altSea));
  alb = mix(alb, meadow, (1.0 - smoothstep(0.0, 22.0, u_sky_geom.z - p.z)) * 0.85);
  alb = mix(alb, forest, smoothstep(4.0, 16.0, rel) * (1.0 - smoothstep(0.42, 0.66, slope)));
  alb = mix(alb, granite, max(smoothstep(28.0, 52.0, rel + (tn - 0.5) * 18.0), smoothstep(0.34, 0.58, slope)));
  float se = rel + (tn - 0.5) * 22.0 + n.y * 18.0 - slope * 32.0;
  alb = mix(alb, vec3(0.94, 0.96, 1.0), smoothstep(54.0, 74.0, se) * smoothstep(34.0, 52.0, rel)) * (0.90 + 0.18 * fn);
  float sh = 1.0;
  if (u_sky_sun_dir.y > 0.02 && (u_sky_sun_color.x + u_sky_sun_color.y + u_sky_sun_color.z) >= 0.01) {
    for (int i = 1; i <= 5; i++) {
      vec3 sp = p + u_sky_sun_dir * (float(i) * (14.0 + 10.0 * float(i)));
      if (sp.z > u_sky_geom.z || sp.z < SKY_OCEAN_CURVE_Z) break;
      float hh = SkyEvalTerrainHeight(sp.x, sp.z);
      if (hh > sp.y + 0.5) sh = min(sh, 1.0 - 0.62 * smoothstep(0.0, 18.0, hh - sp.y));
    }
  }
  vec3 fill = mix(u_sky_ambient, u_sky_zenith * 0.82 + u_sky_horizon * 0.36, 0.36);
  vec3 col = alb * (fill * 0.72 + u_sky_sun_color * (max(dot(n, u_sky_sun_dir), 0.0) * 1.18 * sh) + u_sky_moon_color * (max(dot(n, u_sky_moon_dir), 0.0) * 1.38));
  float mist = (1.0 - smoothstep(0.0, 38.0, altSea)) * 0.16 * smoothstep(60.0, 350.0, dist);
  return SkyApplyAerialHaze(mix(col, u_sky_horizon, mist), dist);
}

vec3 SkyShadeCurvedOcean(vec3 d, vec3 p, float dist, bool curved) {
  float seaY = u_sky_geom.x + SKY_SEA_LEVEL_OFFSET, yc = seaY - SKY_OCEAN_CURVE_RADIUS, zc = SKY_OCEAN_CURVE_Z;
  vec3 n = vec3(0.0, 1.0, 0.0), tArc = vec3(0.0, 0.0, 1.0);
  float arcS = p.z - zc;
  if (curved) {
    vec3 raw = vec3(0.0, p.y - yc, p.z - zc);
    n = length(raw) > 1e-6 ? normalize(raw) : vec3(0.0, 1.0, 0.0);
    arcS = -atan(zc - p.z, p.y - yc) * SKY_OCEAN_CURVE_RADIUS;
    tArc = vec3(0.0, n.z, -n.y);
  }
  float wf = exp(-dist * 0.00055), dr = u_sky_params.y * 1.15;
  float w0 = SkyFbm2(p.x * 0.036 + dr * 0.18, arcS * 0.052 - dr * 0.34, 2);
  float wx = SkyFbm2((p.x + 2.5) * 0.036 + dr * 0.18, arcS * 0.052 - dr * 0.34, 2);
  float wz = SkyFbm2(p.x * 0.036 + dr * 0.18, (arcS + 2.5) * 0.052 - dr * 0.34, 2);
  vec3 nw = normalize(n - vec3((wx - w0) * 0.42 * wf, 0.0, 0.0) - tArc * ((wz - w0) * 0.56 * wf));
  vec3 v = -d;
  float fr = 0.04 + 0.96 * pow(1.0 - max(dot(nw, v), 0.0), 4.2);
  vec3 body = mix(vec3(0.03, 0.14, 0.29), vec3(0.05, 0.22, 0.40), 0.35 + 0.65 * w0);
  float foam = 0.0;
  if (!curved) {
    float dep = max(seaY - SkyEvalTerrainHeight(p.x, p.z), 0.0);
    body = mix(body, vec3(0.10, 0.46, 0.48), (1.0 - smoothstep(0.0, 9.0, dep)) * 0.72);
    foam = (1.0 - smoothstep(0.0, 1.35, dep)) * (0.65 + 0.35 * SkyNoise2(p.x * 0.25 + dr, p.z * 0.25));
  }
  vec3 refl = d - nw * (2.0 * dot(d, nw));
  vec3 skyRefl = mix(u_sky_horizon, u_sky_zenith, smoothstep(0.0, 1.0, pow(max(refl.y, 0.0), 0.55)));
  vec3 lRaw = u_sky_sun_sphere.xyz - p;
  vec3 lSun = length(lRaw) > 1e-6 ? normalize(lRaw) : u_sky_sun_dir;
  float sv = smoothstep(-0.18, 0.05, lSun.y + 0.06) * (1.0 - u_sky_params.x * 0.92);
  float sh = max(dot(nw, normalize(lSun + v)), 0.0);
  vec3 sGlint = u_sky_sun_tint * (sv * (pow(sh, 110.0) * 2.15 + pow(sh, 16.0) * 0.34));
  float ms = pow(max(dot(nw, normalize(u_sky_moon_dir + v)), 0.0), 64.0) * u_sky_params.x * smoothstep(-0.04, 0.05, u_sky_moon_dir.y);
  vec3 litBody = body * (u_sky_ambient * 0.85 + u_sky_sun_color * (0.45 * max(dot(nw, u_sky_sun_dir), 0.0)) + u_sky_moon_color * 0.8);
  vec3 col = mix(litBody, skyRefl, clamp(fr * 0.88 + 0.14, 0.0, 1.0)) + sGlint + vec3(0.55, 0.68, 0.96) * (ms * 0.55);
  col = mix(col, mix(vec3(0.88, 0.93, 0.98), u_sky_horizon, 0.25), clamp(foam * 0.82, 0.0, 1.0));
  return mix(col, u_sky_horizon, (1.0 - exp(-min(dist, 2400.0) * 0.00052)) * 0.62);
}

float SkyCuteSdEllipse(float px, float py, float rx, float ry) {
  float nx = px / rx, ny = py / ry;
  return (sqrt(nx * nx + ny * ny) - 1.0) * min(rx, ry);
}
float SkyCuteSdSegment(float px, float py, float ax, float ay, float bx, float by) {
  float pax = px - ax, pay = py - ay, bax = bx - ax, bay = by - ay;
  float h = clamp((pax * bax + pay * bay) / max(bax * bax + bay * bay, 1e-8), 0.0, 1.0);
  return sqrt((pax - bax * h) * (pax - bax * h) + (pay - bay * h) * (pay - bay * h));
}
float SkyCuteSdParabolaArc(float px, float py, float hw, float k) {
  float cx = clamp(px, -hw, hw), cy = k * cx * cx, dx = px - cx, dy = py - cy;
  if (abs(px) <= hw) { float sl = 2.0 * k * cx; return abs(dy) / sqrt(1.0 + sl * sl); }
  return sqrt(dx * dx + dy * dy);
}
void SkyEvalCuteSun(vec3 o, vec3 d, inout vec3 col, out float sunMask) {
  sunMask = 0.0;
  float R = u_sky_sun_sphere.w;
  if (R <= 1.0) return;
  vec3 C = u_sky_sun_sphere.xyz;
  vec3 oc = o - C;
  float b = dot(oc, d);
  if (-b <= 0.0) return;
  float perpSq = max(dot(oc, oc) - b * b, 0.0);
  float rho = sqrt(perpSq) / R;
  if (rho > 3.6) return;

  float yaw = u_sky_sun_pose.x, pitch = u_sky_sun_pose.y, roll = u_sky_sun_pose.z, animT = u_sky_sun_pose.w;
  float gazeX = u_sky_sun_eyes.x, gazeY = u_sky_sun_eyes.y, blinkL = u_sky_sun_eyes.z, blinkR = u_sky_sun_eyes.w;
  float mSmile = u_sky_sun_face.x, mO = u_sky_sun_face.y, browA = u_sky_sun_face.z, blushP = u_sky_sun_face.w;

  vec3 haloTint = mix(vec3(1.0, 0.86, 0.42), u_sky_sun_tint, 0.5);
  float haloFade = smoothstep(3.6, 1.25, rho);
  col += haloTint * ((exp(-max(rho - 0.85, 0.0) * 1.75) * 0.46 + exp(-max(rho - 0.95, 0.0) * 0.80) * 0.15) * haloFade);

  float cyw = cos(yaw), syw = sin(yaw), cpt = cos(pitch), spt = sin(pitch), crl = cos(roll), srl = sin(roll);
  vec3 r1 = vec3(cyw, 0.0, -syw);
  vec3 fFwd = vec3(syw * cpt, spt, cyw * cpt);
  vec3 u1 = vec3(-syw * spt, cpt, -cyw * spt);
  vec3 fRight = r1 * crl + u1 * srl, fUp = u1 * crl - r1 * srl;

  if (rho < 1.55) {
    vec3 q = (o + d * (-b)) - C;
    float ph = atan(dot(q, fUp), dot(q, fRight)) + animT * 0.16;
    float pet = pow(0.5 + 0.5 * cos(ph * 12.0), 1.6);
    float breath = 1.0 + 0.045 * sin(animT * 2.4 + ph * 3.0) + 0.08 * blushP;
    float rOut = 1.02 + (0.28 * pet + 0.04) * breath;
    float pm = smoothstep(rOut + 0.045, rOut - 0.025, rho) * smoothstep(0.88, 1.01, rho);
    if (pm > 0.001) {
      float tt = clamp((rho - 0.96) / max(rOut - 0.96, 0.05), 0.0, 1.0);
      vec3 pc = mix(mix(vec3(1.0, 0.72, 0.24), u_sky_sun_tint, 0.35),
                    mix(vec3(1.0, 0.95, 0.55), u_sky_sun_tint, 0.25), tt) * (1.02 + 0.12 * pet);
      col = mix(col, pc, pm * 0.92);
      sunMask = max(sunMask, pm * 0.62);
    }
  }
  if (perpSq < R * R) {
    float tHit = -b - sqrt(max(R * R - perpSq, 0.0));
    if (tHit > 0.0) {
      vec3 N = ((o + d * tHit) - C) / R;
      float ndv = max(dot(N, -d), 0.0);
      vec3 kr = fFwd * 0.75 + fUp * 0.48 - fRight * 0.42;
      float kl = length(kr);
      float ndl = max(dot(N, kl > 1e-6 ? kr / kl : fFwd), 0.0);
      float gran = 0.97 + 0.03 * SkyFbm2(N.x * 7.5 + animT * 0.08, N.y * 7.5 - animT * 0.06, 2);
      vec3 sc = mix(mix(vec3(1.0, 0.62, 0.20), u_sky_sun_tint, 0.25),
                    mix(vec3(1.0, 0.85, 0.32), u_sky_sun_tint, 0.25), smoothstep(0.05, 0.58, ndv));
      sc = mix(sc, mix(vec3(1.0, 0.97, 0.68), u_sky_sun_tint, 0.18), smoothstep(0.42, 0.96, ndl) * 0.72) * gran;
      sc += vec3(1.0, 0.93, 0.65) * (pow(1.0 - ndv, 3.0) * 0.42);
      if (dot(N, fFwd) > 0.0) {
        float fx = dot(N, fRight), fy = dot(N, fUp);
        const float aa = 0.020;
        vec3 ink = vec3(0.24, 0.11, 0.05), cheekC = vec3(1.0, 0.44, 0.36);
        vec3 mouthIn = vec3(0.56, 0.17, 0.12), tongueC = vec3(1.0, 0.52, 0.52), shineC = vec3(1.0, 1.0, 0.96);
        float chM = smoothstep(0.065, -0.04, min(SkyCuteSdEllipse(fx + 0.42, fy + 0.07, 0.155, 0.095),
                                                 SkyCuteSdEllipse(fx - 0.42, fy + 0.07, 0.155, 0.095)));
        sc = mix(sc, cheekC, chM * (0.48 + 0.34 * blushP));
        float gx = gazeX * 0.055, gy = gazeY * 0.045;
        for (int side = 0; side < 2; side++) {
          float ex = side == 0 ? -0.25 : 0.25;
          float bv = side == 0 ? blinkL : blinkR;
          float hw = clamp(-bv, 0.0, 1.0), ww = clamp(bv - 1.0, 0.0, 1.0), sq = clamp(bv, 0.0, 1.0);
          if (hw > 0.01) {
            float ad = SkyCuteSdParabolaArc(fx - ex, fy - 0.145, 0.105, -6.5) - 0.026;
            sc = mix(sc, ink, smoothstep(aa, -aa, ad) * hw);
          }
          if (ww > 0.01) {
            float sg = side == 0 ? 1.0 : -1.0;
            float wd = min(SkyCuteSdSegment(fx, fy, ex - sg * 0.075, 0.155, ex + sg * 0.055, 0.10),
                           SkyCuteSdSegment(fx, fy, ex + sg * 0.055, 0.10, ex - sg * 0.075, 0.045)) - 0.022;
            sc = mix(sc, ink, smoothstep(aa, -aa, wd) * ww);
          }
          float ow = (1.0 - hw) * (1.0 - ww);
          if (ow > 0.01) {
            float ox = fx - (ex + gx), oy = fy - (0.10 + gy);
            float em = smoothstep(aa, -aa, SkyCuteSdEllipse(ox, oy, 0.095, mix(0.112, 0.018, sq)));
            sc = mix(sc, ink, em * ow);
            if (sq < 0.55) {
              float sm = max(smoothstep(0.012, -0.008, SkyCuteSdEllipse(ox + 0.032, oy - 0.042, 0.033, 0.036)),
                             smoothstep(0.010, -0.006, SkyCuteSdEllipse(ox - 0.034, oy + 0.038, 0.016, 0.016)));
              sc = mix(sc, shineC, sm * em * (1.0 - smoothstep(0.15, 0.55, sq)) * ow);
            }
          }
        }
        for (int side = 0; side < 2; side++) {
          float bxC = side == 0 ? -0.25 : 0.25;
          float byC = side == 0 ? (0.265 + max(-browA, 0.0) * 0.055 - max(browA, 0.0) * 0.015) : (0.265 + abs(browA) * 0.065);
          float tl = side == 0 ? (0.14 * max(browA, 0.0)) : (-0.10 * browA);
          float lbx = fx - bxC;
          float bd = SkyCuteSdParabolaArc(lbx, fy - (byC + 0.018) - tl * lbx, 0.082, -2.6) - 0.015;
          sc = mix(sc, ink, smoothstep(0.016, -0.014, bd) * 0.78);
        }
        float sw = 1.0 - smoothstep(0.06, 0.36, mO);
        if (sw > 0.01) {
          if (mSmile <= 0.06) {
            sc = mix(sc, ink, smoothstep(aa, -aa, SkyCuteSdParabolaArc(fx, fy + 0.195, 0.155, 2.8) - 0.023) * sw);
          } else {
            float hmw = 0.165 + 0.025 * mSmile, u = fx / hmw;
            float yt = -0.115 + 0.024 * u * u, yb = yt - mix(0.015, 0.170, mSmile) * max(0.0, 1.0 - u * u);
            float ix = abs(u) <= 1.0 ? 1.0 : 0.0;
            float isd = max(max(fy - yt, yb - fy), abs(fx) - hmw);
            float ga = SkyCuteSdParabolaArc(fx, fy + 0.195, 0.155, 2.8) - 0.023;
            float bo = smoothstep(0.06, 0.25, mSmile);
            float om = smoothstep(0.020, -0.008, isd) * ix;
            float fm = smoothstep(-0.004, -0.022, isd) * ix;
            float tm = smoothstep(0.014, -0.012, SkyCuteSdEllipse(fx, fy + 0.255, 0.090, 0.056)) * fm;
            sc = mix(sc, ink, smoothstep(aa, -aa, ga) * (1.0 - bo) * sw);
            sc = mix(sc, ink, om * bo * sw);
            sc = mix(sc, mouthIn, fm * bo * sw);
            sc = mix(sc, tongueC, tm * bo * sw);
          }
        }
        float ow = smoothstep(0.18, 0.52, mO);
        if (ow > 0.01) {
          float os = mix(0.74, 1.0, clamp((mO - 0.35) / 0.65, 0.0, 1.0));
          float od = SkyCuteSdEllipse(fx, fy + 0.175, 0.068 * os, 0.082 * os);
          float fm = smoothstep(0.002, -0.016, od);
          float tm = smoothstep(0.012, -0.010, SkyCuteSdEllipse(fx, fy + 0.175 + 0.045 * os, 0.044 * os, 0.032 * os)) * fm;
          sc = mix(sc, ink, smoothstep(0.022, 0.002, od) * ow);
          sc = mix(sc, mouthIn, fm * ow);
          sc = mix(sc, tongueC, tm * ow);
        }
      }
      float eaa = smoothstep(1.006, 0.992, rho);
      col = mix(col, sc, eaa);
      sunMask = max(sunMask, eaa);
    }
  }
}

void SkyEvalEvent(vec3 o, vec3 d, inout vec3 col) {
  float u = u_sky_event_a.w;
  int kind = int(u_sky_event_b.z + 0.5);
  if (u <= 0.0 || kind <= 0 || d.z >= -1e-4) return;
  float t = (u_sky_event_a.z - o.z) / d.z;
  if (t <= 0.0) return;
  float px = o.x + d.x * t, py = o.y + d.y * t;
  float hx = u_sky_event_a.x, hy = u_sky_event_a.y;
  float auxX = u_sky_event_b.x, auxY = u_sky_event_b.y, seed = u_sky_event_b.w;
  float rx = px - hx, ry = py - hy;
  if (kind == 1) {
    float al = max(sqrt(auxX * auxX + auxY * auxY), 1e-6), ax = auxX / al, ay = auxY / al;
    float along = rx * ax + ry * ay, across = -rx * ay + ry * ax;
    if (along > 110.0 || along < -460.0 || abs(across) > 115.0) return;
    float vis = smoothstep(0.0, 0.06, u) * (1.0 - smoothstep(0.88, 1.0, u));
    if (along < -6.0) {
      float back = -along - 6.0;
      float pn = SkyNoise1(back * 0.045 + seed * 3.1) * 2.0 - 1.0, pw = SkyNoise1(back * 0.085 + seed * 7.3);
      float hw = 5.5 + back * 0.055 + pw * 4.5;
      float smoke = smoothstep(hw + 4.0, hw * 0.25, abs(across - pn * (1.8 + back * 0.015))) * exp(-back * 0.0045) * smoothstep(440.0, 240.0, back);
      col = mix(col, mix(u_sky_cloud_color * 1.08, vec3(1.0, 0.80, 0.48), exp(-back * 0.032)), clamp(smoke * 0.90, 0.0, 1.0) * vis);
    }
    if (along >= -58.0 && along <= -4.0) {
      float fl = smoothstep(-58.0, -16.0, along) * smoothstep(-4.0, -10.0, along);
      float fw = exp(-abs(across) / (5.5 * (0.85 + 0.15 * sin(u * 140.0 + along * 0.5))));
      float cr = exp(-abs(across) / 2.6) * smoothstep(-32.0, -10.0, along);
      col += (vec3(1.0, 0.52, 0.12) * (fw * fl * 1.55) + vec3(1.0, 0.96, 0.72) * (cr * fl * 1.45)) * vis;
    }
    float hr = sqrt(along * along + across * across);
    col += vec3(1.0, 0.78, 0.42) * (exp(-hr * 0.035) * smoothstep(100.0, 30.0, hr) * 0.35 * vis);
    if (along >= -12.0 && along <= 22.0 && abs(across) <= 13.0) {
      float bhw = along > 6.0 ? 5.2 * (1.0 - clamp((along - 6.0) / 15.0, 0.0, 1.0)) : 5.2;
      float bm = smoothstep(bhw + 1.2, bhw - 0.8, abs(across)) * smoothstep(-12.0, -9.5, along) * smoothstep(22.0, 19.5, along);
      float fhw = 5.0 + 7.5 * clamp((-along - 3.0) / 8.0, 0.0, 1.0);
      float fm = (along >= -12.0 && along <= -2.0) ? smoothstep(fhw + 1.2, fhw - 0.8, abs(across)) * smoothstep(-12.0, -10.5, along) : 0.0;
      col = mix(col, vec3(0.88, 0.22, 0.18), fm * vis);
      col = mix(col, along > 6.0 ? vec3(0.92, 0.24, 0.20) : vec3(0.94, 0.95, 0.98) * (0.85 + 0.15 * (1.0 - abs(across) / 5.5)), bm * vis);
    }
    return;
  }
  if (kind == 2) {
    if (u < 0.35) {
      float au = u / 0.35, srx = px - (hx - auxX * (1.0 - au)), sry = py - (hy - auxY * (1.0 - au));
      float al = max(sqrt(auxX * auxX + auxY * auxY), 1e-6), ax = auxX / al, ay = auxY / al;
      float along = srx * ax + sry * ay, across = -srx * ay + sry * ax;
      col += vec3(1.0, 0.90, 0.56) * (exp(-sqrt(srx * srx + sry * sry) * 0.11) * 1.6);
      if (along < 0.0 && along > -130.0 && abs(across) < 10.0) col += vec3(1.0, 0.72, 0.32) * (exp(along * 0.022) * exp(-abs(across) / 2.8) * 0.95);
      return;
    }
    float bu = clamp((u - 0.35) / 0.65, 0.0, 1.0), rdist = sqrt(rx * rx + ry * ry);
    if (rdist > 205.0) return;
    float fade = 1.0 - smoothstep(0.60, 1.0, bu);
    col += vec3(1.0, 0.96, 0.80) * (exp(-bu * 8.5) * exp(-rdist * 0.032) * 1.85);
    int pal = int(seed * 3.0) % 3;
    vec3 ca = pal == 0 ? vec3(1.0, 0.86, 0.25) : (pal == 1 ? vec3(0.28, 0.92, 1.0) : vec3(1.0, 0.38, 0.56));
    vec3 cb = pal == 0 ? vec3(1.0, 0.34, 0.26) : (pal == 1 ? vec3(1.0, 0.36, 0.88) : vec3(0.45, 1.0, 0.68));
    float rad = 148.0 * pow(bu, 0.58), droop = 48.0 * bu * bu;
    int sb = int(seed * 53.0);
    vec3 acc = vec3(0.0);
    for (int k = 0; k < 16; k++) {
      float ang = (float(k) / 16.0) * 6.2831853 + (SkyHash1(sb + k * 7) - 0.5) * 0.16;
      float spd = 0.72 + 0.42 * SkyHash1(sb + k * 13 + 3);
      float dk = cos(ang), dyk = sin(ang);
      float ex = dk * rad * spd, ey = dyk * rad * spd - droop * spd;
      float tx = dk * rad * spd * 0.58, ty = dyk * rad * spd * 0.58 - droop * spd * 0.45;
      float tw = 0.78 + 0.22 * sin(bu * 36.0 + float(k) * 2.3);
      acc += (k % 2 == 0 ? ca : cb) * (exp(-sqrt((rx - ex) * (rx - ex) + (ry - ey) * (ry - ey)) * 0.14) * 1.35 * tw + exp(-SkyCuteSdSegment(rx, ry, tx, ty, ex, ey) * 0.22) * 0.52);
    }
    col += acc * fade;
    return;
  }
  if (kind == 3) {
    float al = max(sqrt(auxX * auxX + auxY * auxY), 1e-6), ax = auxX / al, ay = auxY / al;
    float along = rx * ax + ry * ay, across = -rx * ay + ry * ax;
    if (along > 120.0 || along < -380.0 || abs(across) > 120.0) return;
    float vis = smoothstep(0.0, 0.10, u) * (1.0 - smoothstep(0.78, 1.0, u));
    float hdist = sqrt(along * along + across * across);
    float hfade = smoothstep(115.0, 28.0, hdist);
    col += (vec3(0.88, 0.98, 1.0) * (exp(-hdist * 0.10) * 2.4) + vec3(1.0, 0.68, 0.25) * (exp(-hdist * 0.042) * 0.95)) * hfade * vis;
    if (along < 4.0) {
      float back = max(-along, 0.0), tap = max(1.0 - back / 360.0, 0.12);
      float tfade = smoothstep(375.0, 240.0, back) * smoothstep(115.0, 40.0, abs(across));
      float cr = exp(-abs(across) / (3.8 * tap)) * exp(-back * 0.0085);
      float hl = exp(-abs(across) / (11.5 * tap)) * exp(-back * 0.011);
      float em = smoothstep(0.65, 0.95, SkyNoise2(back * 0.09 + seed * 5.0, across * 0.18)) * exp(-abs(across) / (15.0 * tap)) * exp(-back * 0.009);
      col += (mix(vec3(0.70, 0.94, 1.0), vec3(1.0, 0.54, 0.18), clamp(back / 190.0, 0.0, 1.0)) * (cr * 1.45 + hl * 0.55) + vec3(1.0, 0.85, 0.42) * (em * 0.75)) * tfade * vis;
    }
  }
}

vec3 SkyDomeColor(vec3 o, vec3 d) {
  float upY = max(d.y, 0.0);
  vec3 col = mix(u_sky_horizon, u_sky_zenith, smoothstep(0.0, 1.0, pow(upY, 0.46)));
  col = mix(col, u_sky_horizon * 1.08, exp(-upY * 9.0) * 0.25);
  float sd = max(dot(d, u_sky_sun_dir), 0.0);
  float sv = smoothstep(-0.12, 0.05, u_sky_sun_dir.y);
  col += u_sky_sun_tint * (sv * (0.20 * pow(sd, 3.5) + 0.30 * pow(sd, 32.0)));
  float cuteSunMask = 0.0;
  if (u_sky_sun_sphere.w > 1.0) SkyEvalCuteSun(o, d, col, cuteSunMask);
  else col += u_sky_sun_tint * (sv * 5.5 * smoothstep(0.99945, 0.99972, sd));
  SkyEvalEvent(o, d, col);
  float night = u_sky_params.x;
  if (night > 0.01 && d.y > 0.0) {
    float ef = smoothstep(0.01, 0.14, d.y);
    {
      vec3 q = d * 115.0; ivec3 c = ivec3(floor(q));
      float h = SkyHash3(c.x, c.y, c.z);
      if (h > 0.978) {
        vec3 j = vec3(c) + 0.5 + (vec3(SkyHash3(c.x + 7, c.y, c.z), SkyHash3(c.x, c.y + 13, c.z), SkyHash3(c.x, c.y, c.z + 29)) - 0.5) * 0.65;
        float st = smoothstep(0.28, 0.03, length(q - j)) * (0.45 + 0.95 * (h - 0.978) / 0.022) * night * ef;
        float th = SkyHash3(c.x + 41, c.y + 19, c.z + 3);
        vec3 sc = th < 0.35 ? vec3(0.78, 0.88, 1.0) : (th < 0.72 ? vec3(0.96, 0.97, 1.0) : vec3(1.0, 0.90, 0.74));
        col += sc * (st * 1.45);
      }
    }
    {
      vec3 q = d * 210.0; ivec3 c = ivec3(floor(q));
      float h = SkyHash3(c.x + 101, c.y + 211, c.z + 307);
      if (h > 0.986) {
        vec3 j = vec3(c) + 0.5 + (vec3(SkyHash3(c.x + 17, c.y, c.z), SkyHash3(c.x, c.y + 23, c.z), SkyHash3(c.x, c.y, c.z + 37)) - 0.5) * 0.6;
        float st = smoothstep(0.30, 0.04, length(q - j)) * ((h - 0.986) / 0.014) * night * ef;
        col += vec3(0.80, 0.87, 1.0) * (st * 0.85);
      }
    }
    float md = max(dot(d, u_sky_moon_dir), 0.0);
    float mv = smoothstep(-0.04, 0.04, u_sky_moon_dir.y) * night;
    float mot = 0.68 + 0.32 * SkyFbm2(d.x * 260.0 + 2.0, d.y * 260.0 + 5.0, 3);
    col = mix(col, vec3(0.96, 0.94, 0.86) * (0.98 * mot), smoothstep(0.99942, 0.99962, md) * mv);
    col += vec3(0.50, 0.64, 0.92) * (mv * (0.14 * pow(md, 260.0) + 0.06 * pow(md, 20.0)));
  }
  if (d.y > 0.015) {
    float ih = 1.0 / (d.y + 0.16);
    float cu = d.x * ih * 0.72 + u_sky_params.y * 0.008 + u_sky_params.z * 0.37;
    float cv = d.z * ih * 0.72 + u_sky_params.z * 0.21;
    float n = SkyFbm2(cu, cv, 5);
    float ns = SkyFbm2(cu + u_sky_sun_dir.x * 0.09, cv + u_sky_sun_dir.z * 0.09, 4);
    float dens = smoothstep(0.49, 0.72, n);
    float cov = dens * smoothstep(0.015, 0.16, d.y) * 0.92 * mix(1.0, 0.32, cuteSunMask);
    if (cov > 0.001) {
      float lit = clamp(0.55 + (n - ns) * 3.4, 0.0, 1.0);
      float sDot = sd;
      if (u_sky_sun_sphere.w > 1.0) { vec3 ts = u_sky_sun_sphere.xyz - o; float tl = length(ts); if (tl > 1e-6) sDot = max(dot(d, ts / tl), 0.0); }
      float silver = pow(sDot, 10.0) * sv * (1.0 - dens * 0.55);
      vec3 sh = mix(u_sky_zenith * 0.70 + u_sky_horizon * 0.30, u_sky_cloud_color * 0.58, 0.55);
      vec3 cc = mix(sh, u_sky_cloud_color * 1.06, lit) + u_sky_sun_tint * (silver * 0.55);
      col = mix(col, mix(u_sky_horizon, cc, smoothstep(0.02, 0.24, d.y)), cov);
    }
  }
  return col;
}

vec3 SkyBackdrop(vec3 o, vec3 d) {
  float oceanT = MISS_T; bool oceanCurved = false;
  bool oceanHit = SkyIntersectCurvedOcean(o, d, MISS_T, oceanT, oceanCurved);
  float terrT = MISS_T; vec3 terrP = o;
  bool terrHit = SkyIntersectTerrain3D(o, d, oceanHit ? oceanT : MISS_T, terrT, terrP);
  if (terrHit) return SkyShadeTerrain3D(terrP, terrT);
  if (oceanHit) return SkyShadeCurvedOcean(d, o + d * oceanT, oceanT, oceanCurved);
  return (d.y >= 0.0 || d.z < -1e-4) ? SkyDomeColor(o, d) : u_sky_horizon * 0.6;
}

// ============================================================================
// BVH2 Ray Traversal (preserves if/else branches for mobile/Iris Xe speed)
// ============================================================================
float AABBIntersect(vec3 ro, vec3 invD, vec3 bmin, vec3 bmax, float curT) {
  vec3 t1 = (bmin - ro) * invD;
  vec3 t2 = (bmax - ro) * invD;
  vec3 tmin = min(t1, t2);
  vec3 tmax = max(t1, t2);
  float tEnter = max(max(tmin.x, tmin.y), max(tmin.z, 0.0));
  float tExit  = min(min(tmax.x, tmax.y), min(tmax.z, curT));
  return (tEnter <= tExit) ? tEnter : MISS_T;
}

void TriIntersect(vec3 ro, vec3 rd, int id, int skipObj, bool skipSmoke, inout int hitObj, inout float hitT, inout vec2 hitUV) {
  if (id == skipObj) return;
  int gb = id * 3;
  vec3 e1 = Fetch(u_tri_geom, gb + 1).xyz;
  vec3 e2 = Fetch(u_tri_geom, gb + 2).xyz;
  vec3 pvec = cross(rd, e2);
  float det = dot(e1, pvec);
  if (det <= 1e-8) return;
  float invDet = 1.0 / det;
  vec3 v0 = Fetch(u_tri_geom, gb).xyz;
  vec3 o = ro - v0;
  float s1 = dot(o, pvec) * invDet;
  if (s1 < 0.0 || s1 > 1.0) return;
  vec3 qvec = cross(o, e1);
  float s2 = dot(rd, qvec) * invDet;
  if (s2 < 0.0 || s1 + s2 > 1.0) return;
  float t = dot(e2, qvec) * invDet;
  if (t > 0.0 && t < hitT) {
    if (skipSmoke && Fetch(u_tri_attr, id * 5 + 1).w < 0.25) return;
    hitObj = id;
    hitT = t;
    hitUV = vec2(s1, s2);
  }
}

void IntersectScene(vec3 ro, vec3 rd, int skipObj, bool skipSmoke, out int hitObj, out float hitT, out vec2 hitUV, out vec3 hitN) {
  hitObj = -1; hitT = MISS_T; hitUV = vec2(0.0); hitN = vec3(0.0, 1.0, 0.0);
  vec3 invD = SafeInvDir(rd);
  int stackN[32];
  float stackT[32];
  int sp = 0;
  int cur = 0;

  for (int iter = 0; iter < 512; iter++) {
    vec4 n0 = Fetch(u_bvh, cur * 2);
    vec4 n1 = Fetch(u_bvh, cur * 2 + 1);
    int leftFirst = int(n0.w + 0.5);
    int triCount = int(n1.w + 0.5);
    if (triCount > 0) {
      for (int i = 0; i < 8; i++) {
        if (i >= triCount) break;
        TriIntersect(ro, rd, leftFirst + i, skipObj, skipSmoke, hitObj, hitT, hitUV);
      }
    } else {
      int lc = leftFirst, rc = leftFirst + 1;
      vec4 l0 = Fetch(u_bvh, lc * 2), l1 = Fetch(u_bvh, lc * 2 + 1);
      vec4 r0 = Fetch(u_bvh, rc * 2), r1 = Fetch(u_bvh, rc * 2 + 1);
      float tl = AABBIntersect(ro, invD, l0.xyz, l1.xyz, hitT);
      float tr = AABBIntersect(ro, invD, r0.xyz, r1.xyz, hitT);
      if (tl < MISS_T_THRESH && tr < MISS_T_THRESH) {
        if (tl < tr) {
          if (sp < 32) { stackN[sp] = rc; stackT[sp] = tr; sp++; }
          cur = lc; continue;
        } else {
          if (sp < 32) { stackN[sp] = lc; stackT[sp] = tl; sp++; }
          cur = rc; continue;
        }
      } else if (tl < MISS_T_THRESH) {
        cur = lc; continue;
      } else if (tr < MISS_T_THRESH) {
        cur = rc; continue;
      }
    }
    bool popped = false;
    while (sp > 0) {
      sp--;
      if (stackT[sp] < hitT) { cur = stackN[sp]; popped = true; break; }
    }
    if (!popped) break;
  }

  if (hitObj != -1) {
    int gb = hitObj * 3;
    vec3 e1 = Fetch(u_tri_geom, gb + 1).xyz;
    vec3 e2 = Fetch(u_tri_geom, gb + 2).xyz;
    vec3 gn = normalize(cross(e1, e2));
    int ab = hitObj * 5;
    vec4 sn0 = Fetch(u_tri_attr, ab + 2);
    if (sn0.w > 0.5) {
      vec3 sn1 = Fetch(u_tri_attr, ab + 3).xyz;
      vec3 sn2 = Fetch(u_tri_attr, ab + 4).xyz;
      float w0 = 1.0 - hitUV.x - hitUV.y;
      vec3 sn = sn0.xyz * w0 + sn1 * hitUV.x + sn2 * hitUV.y;
      float sl = length(sn);
      hitN = (sl > 1e-6) ? (sn / sl) : gn;
    } else {
      hitN = gn;
    }
  }
}

bool HitTest(vec3 ro, vec3 rd, float maxT, int skipObj) {
  vec3 invD = SafeInvDir(rd);
  int stackN[32];
  int sp = 0;
  int cur = 0;
  float bestT = maxT;
  int dummyObj = -1;
  vec2 dummyUV = vec2(0.0);

  for (int iter = 0; iter < 512; iter++) {
    vec4 n0 = Fetch(u_bvh, cur * 2);
    vec4 n1 = Fetch(u_bvh, cur * 2 + 1);
    int leftFirst = int(n0.w + 0.5);
    int triCount = int(n1.w + 0.5);
    if (triCount > 0) {
      for (int i = 0; i < 8; i++) {
        if (i >= triCount) break;
        TriIntersect(ro, rd, leftFirst + i, skipObj, true, dummyObj, bestT, dummyUV);
        if (bestT < maxT) return true;
      }
    } else {
      int lc = leftFirst, rc = leftFirst + 1;
      vec4 l0 = Fetch(u_bvh, lc * 2), l1 = Fetch(u_bvh, lc * 2 + 1);
      vec4 r0 = Fetch(u_bvh, rc * 2), r1 = Fetch(u_bvh, rc * 2 + 1);
      float tl = AABBIntersect(ro, invD, l0.xyz, l1.xyz, maxT);
      float tr = AABBIntersect(ro, invD, r0.xyz, r1.xyz, maxT);
      if (tl < MISS_T_THRESH && tr < MISS_T_THRESH) {
        if (sp < 32) { stackN[sp] = rc; sp++; }
        cur = lc; continue;
      } else if (tl < MISS_T_THRESH) {
        cur = lc; continue;
      } else if (tr < MISS_T_THRESH) {
        cur = rc; continue;
      }
    }
    if (sp == 0) return false;
    sp--;
    cur = stackN[sp];
  }
  return false;
}

vec3 ShadeDirectional(vec3 pos, vec3 dir, vec3 n, int skipObj, vec3 diff, vec3 spec, float ksExp, bool shadows) {
  if (!SkySunReaches(pos.y)) return vec3(0.0);
  vec3 ret = vec3(0.0);
  if (max(u_sky_sun_color.r, max(u_sky_sun_color.g, u_sky_sun_color.b)) > 0.001) {
    float ndl = dot(n, u_sky_sun_dir);
    if (ndl > 0.0) {
      vec3 h = normalize(-dir + u_sky_sun_dir);
      vec3 c = (diff * min(ndl, 1.0) + spec * pow(clamp(dot(n, h), 0.0, 1.0), ksExp)) * u_sky_sun_color;
      if (!shadows || !HitTest(pos + 1e-3 * u_sky_sun_dir, u_sky_sun_dir, 500.0, skipObj)) ret += c;
    }
  }
  if (max(u_sky_moon_color.r, max(u_sky_moon_color.g, u_sky_moon_color.b)) > 0.001) {
    float ndl = dot(n, u_sky_moon_dir);
    if (ndl > 0.0) {
      vec3 h = normalize(-dir + u_sky_moon_dir);
      vec3 c = (diff * min(ndl, 1.0) + spec * pow(clamp(dot(n, h), 0.0, 1.0), ksExp)) * u_sky_moon_color;
      if (!shadows || !HitTest(pos + 1e-3 * u_sky_moon_dir, u_sky_moon_dir, 500.0, skipObj)) ret += c;
    }
  }
  return ret;
}

vec3 ShadeAnalytic(vec3 pos, vec3 dir, int kind) {
  vec3 n = (kind == 1) ? vec3(0.0, 1.0, 0.0) : vec3(0.0, 0.0, 1.0);
  vec3 alb = SkyAnalyticAlbedo(kind, pos);
  vec3 sp = vec3(0.05);
  float ke = 8.0;
  vec3 ret = alb * 0.55 * SkyAmbientScale(pos.y) + ShadeDirectional(pos, dir, n, -1, alb, sp, ke, true);
  for (int i = 0; i < 8; i++) {
    if (i >= u_light_count) break;
    vec3 toL = u_lights[i].xyz - pos;
    float ndtl = dot(n, toL);
    if (ndtl <= 0.0) continue;
    float d2 = dot(toL, toL), dist = sqrt(d2);
    vec3 ld = toL / dist;
    vec3 h = normalize(-dir + ld);
    vec3 c = (alb * min(ndtl / dist, 1.0) + sp * pow(clamp(dot(n, h), 0.0, 1.0), ke)) * (u_lights[i].w / max(d2, 1e-4));
    if (max(c.r, max(c.g, c.b)) < 0.01) continue;
    vec3 so = pos + 1e-3 * ld;
    if (!HitTest(so, ld, dist, -1) && !SkyAnalyticOccludes(so, ld, dist)) ret += c;
  }
  return ret;
}

vec3 SampleMaterialTex(int texId, vec2 uv) {
  if (texId < 16) return SampleBlockTile(texId, uv);
  if (texId == 16) return texture(u_tex_pod_pos, clamp(uv, 0.0, 1.0)).rgb;
  if (texId == 17) return texture(u_tex_pod_neg, clamp(uv, 0.0, 1.0)).rgb;
  return texture(u_tex_pod_roof, clamp(uv, 0.0, 1.0)).rgb;
}

vec3 ShadePhong(vec3 pos, vec3 dir, vec3 n, int objId, vec2 bary, bool shadows, out float outAlpha) {
  int ab = objId * 5;
  vec4 a0 = Fetch(u_tri_attr, ab);
  vec4 a1 = Fetch(u_tri_attr, ab + 1);
  int mid = int(a1.z + 0.5);
  vec4 m0 = Fetch(u_materials, mid * 3);
  vec4 m1 = Fetch(u_materials, mid * 3 + 1);
  vec4 m2 = Fetch(u_materials, mid * 3 + 2);
  outAlpha = clamp(m0.w * a1.w, 0.0, 1.0);

  vec3 amb = m0.xyz, diff = m1.xyz, spec = m2.xyz;
  float ke = m2.w;
  int texId = int(floor(m1.w + 0.5));
  if (texId >= 0) {
    vec2 tuv = a0.zw * bary.x + a1.xy * bary.y + a0.xy * (1.0 - bary.x - bary.y);
    diff = SampleMaterialTex(texId, tuv);
    amb = diff * 0.5;
  }

  vec3 ret = amb * SkyAmbientScale(pos.y) + ShadeDirectional(pos, dir, n, objId, diff, spec, ke, shadows);
  for (int i = 0; i < 8; i++) {
    if (i >= u_light_count) break;
    vec3 toL = u_lights[i].xyz - pos;
    float ndtl = dot(n, toL);
    if (ndtl <= 0.0) continue;
    float d2 = dot(toL, toL), dist = sqrt(d2);
    vec3 ld = toL / dist;
    vec3 h = normalize(-dir + ld);
    vec3 c = (diff * min(ndtl / dist, 1.0) + spec * pow(clamp(dot(n, h), 0.0, 1.0), ke)) * (u_lights[i].w / max(d2, 1e-4));
    if (max(c.r, max(c.g, c.b)) < 0.01) continue;
    if (!shadows) { ret += c; }
    else {
      vec3 so = pos + 1e-3 * ld;
      if (!HitTest(so, ld, dist, objId) && !SkyAnalyticOccludes(so, ld, dist)) ret += c;
    }
  }
  return ret;
}

void main() {
  vec3 dx = normalize(cross(u_view, u_up));
  vec3 dy = normalize(cross(dx, u_view));
  vec3 center = u_eye + u_view * (u_dims.x * 0.5) / tan(u_fov * 0.5);
  float px = gl_FragCoord.x - u_dims.x * 0.5;
  float py = gl_FragCoord.y - u_dims.y * 0.5;
  vec3 rd = normalize(center + px * dx + py * dy - u_eye);
  vec3 ro = u_eye;

  vec3 rgb = vec3(0.0);
  float intensity = 1.0;
  int prevObj = -1;

  for (int layer = 0; layer < 8; layer++) {
    if (intensity <= 0.1) break;
    int hitObj; float hitT; vec2 hitUV; vec3 hitN;
    IntersectScene(ro, rd, prevObj, false, hitObj, hitT, hitUV, hitN);
    float at; int akind;
    if (SkyIntersectAnalytic(ro, rd, hitT, at, akind)) {
      vec3 hp = ro + rd * at;
      vec3 ac = ShadeAnalytic(hp, rd, akind);
      if (akind == 1) ac = SkyApplyAerialHaze(ac, at);
      rgb += ac * intensity;
      intensity = 0.0;
      break;
    }
    if (hitObj == -1) {
      if (u_sky_enabled != 0) rgb += SkyBackdrop(ro, rd) * intensity;
      intensity = 0.0;
      break;
    }
    int mid = int(Fetch(u_tri_attr, hitObj * 5 + 1).z + 0.5);
    float alpha = clamp(Fetch(u_materials, mid * 3).w * Fetch(u_tri_attr, hitObj * 5 + 1).w, 0.0, 1.0);
    float weight = intensity * alpha;
    bool shadows = (alpha >= 0.25) && (weight >= 0.05);
    vec3 hp = ro + rd * hitT;
    float dummyA;
    rgb += ShadePhong(hp, rd, hitN, hitObj, hitUV, shadows, dummyA) * weight;
    intensity *= (1.0 - alpha);
    prevObj = hitObj;
    ro = hp + 1e-3 * rd;
  }

  if (intensity > 0.1) {
    int hitObj; float hitT; vec2 hitUV; vec3 hitN;
    IntersectScene(ro, rd, prevObj, true, hitObj, hitT, hitUV, hitN);
    float at; int akind;
    if (SkyIntersectAnalytic(ro, rd, hitT, at, akind)) {
      vec3 hp = ro + rd * at;
      vec3 ac = ShadeAnalytic(hp, rd, akind);
      if (akind == 1) ac = SkyApplyAerialHaze(ac, at);
      rgb += ac * intensity;
    } else if (hitObj != -1) {
      float dummyA;
      rgb += ShadePhong(ro + rd * hitT, rd, hitN, hitObj, hitUV, true, dummyA) * intensity;
    } else if (u_sky_enabled != 0) {
      rgb += SkyBackdrop(ro, rd) * intensity;
    }
  }

  fragColor = vec4(clamp(rgb, 0.0, 1.0), 1.0);
}
`;

class WebGL2Renderer {
  constructor(canvas, world) {
    this.name = "WebGL2";
    this.isWebGPU = false;
    const gl = canvas.getContext("webgl2", { antialias: false, alpha: false, depth: false, stencil: false, powerPreference: "high-performance" });
    if (!gl) throw new Error("WebGL 2 is not supported by this browser.");
    this.gl = gl;
    this.TEX_W = 1024;
    this.program = this.createProgram(GL_VS_SRC, GL_FS_SRC);
    this.vao = gl.createVertexArray();
    this.texBVH = this.createDataTex();
    this.texGeom = this.createDataTex();
    this.texAttr = this.createDataTex();
    this.texMtl = this.createDataTex();
    this.texBlocks = this.createColorTex();
    this.texPodPos = this.createColorTex();
    this.texPodNeg = this.createColorTex();
    this.texPodRoof = this.createColorTex();
    this.uploadedAtlasVer = -1;
    this.uploadedLiveryVer = -1;
    this.mtlBuf = new Float32Array(0);
    this.scratch = new Float32Array(0);
    this.lightFlat = new Float32Array(32);

    const loc = (n) => gl.getUniformLocation(this.program, n);
    this.u = {
      bvh: loc("u_bvh"), geom: loc("u_tri_geom"), attr: loc("u_tri_attr"), mtl: loc("u_materials"),
      blocks: loc("u_tex_blocks"), podPos: loc("u_tex_pod_pos"), podNeg: loc("u_tex_pod_neg"), podRoof: loc("u_tex_pod_roof"),
      dims: loc("u_dims"), eye: loc("u_eye"), view: loc("u_view"), up: loc("u_up"), fov: loc("u_fov"),
      lightCount: loc("u_light_count"), lights: loc("u_lights"),
      skyEnabled: loc("u_sky_enabled"), sunDir: loc("u_sky_sun_dir"), sunColor: loc("u_sky_sun_color"),
      sunTint: loc("u_sky_sun_tint"), moonDir: loc("u_sky_moon_dir"), moonColor: loc("u_sky_moon_color"),
      ambient: loc("u_sky_ambient"), zenith: loc("u_sky_zenith"), horizon: loc("u_sky_horizon"),
      cloudColor: loc("u_sky_cloud_color"), skyParams: loc("u_sky_params"), skyGeom: loc("u_sky_geom"),
      sunSphere: loc("u_sky_sun_sphere"), sunPose: loc("u_sky_sun_pose"), sunEyes: loc("u_sky_sun_eyes"), sunFace: loc("u_sky_sun_face"),
      evA: loc("u_sky_event_a"), evB: loc("u_sky_event_b")
    };
    this.syncTextures(world);
  }
  compile(type, src) {
    const gl = this.gl;
    const s = gl.createShader(type);
    gl.shaderSource(s, src);
    gl.compileShader(s);
    if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) {
      throw new Error("GLSL compile error:\n" + gl.getShaderInfoLog(s));
    }
    return s;
  }
  createProgram(vs, fs) {
    const gl = this.gl;
    const p = gl.createProgram();
    gl.attachShader(p, this.compile(gl.VERTEX_SHADER, vs));
    gl.attachShader(p, this.compile(gl.FRAGMENT_SHADER, fs));
    gl.linkProgram(p);
    if (!gl.getProgramParameter(p, gl.LINK_STATUS)) {
      throw new Error("GLSL link error:\n" + gl.getProgramInfoLog(p));
    }
    return p;
  }
  createDataTex() {
    const gl = this.gl, t = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, t);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    return t;
  }
  createColorTex() {
    const gl = this.gl, t = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, t);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array([128,128,128,255]));
    return t;
  }
  uploadRGBA32F(tex, arr, texelCount) {
    const gl = this.gl, w = this.TEX_W;
    const h = Math.max(1, Math.ceil(texelCount / w));
    const needed = w * h * 4;
    if (this.scratch.length < needed) this.scratch = new Float32Array(needed);
    this.scratch.set(arr.subarray(0, texelCount * 4), 0);
    gl.bindTexture(gl.TEXTURE_2D, tex);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32F, w, h, 0, gl.RGBA, gl.FLOAT, this.scratch.subarray(0, needed));
  }
  syncTextures(world) {
    const gl = this.gl;
    if (world.atlas.version !== this.uploadedAtlasVer && world.atlas.canvas) {
      gl.bindTexture(gl.TEXTURE_2D, this.texBlocks);
      gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false);
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, world.atlas.canvas);
      this.uploadedAtlasVer = world.atlas.version;
    }
    if (world.pod.liveryVersion !== this.uploadedLiveryVer) {
      const liv = world.pod.liveryTextures;
      const up = (tex, buf) => {
        gl.bindTexture(gl.TEXTURE_2D, tex);
        gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, liv.size, liv.size, 0, gl.RGBA, gl.UNSIGNED_BYTE, buf);
      };
      up(this.texPodPos, liv.sidePos);
      up(this.texPodNeg, liv.sideNeg);
      up(this.texPodRoof, liv.roof);
      this.uploadedLiveryVer = world.pod.liveryVersion;
    }
  }
  render(world) {
    const gl = this.gl;
    const bvh = world.bvh;
    this.syncTextures(world);

    this.uploadRGBA32F(this.texBVH,  bvh.bvhData,     Math.max(1, bvh.nodeCount) * 2);
    this.uploadRGBA32F(this.texGeom, bvh.triGeomData, Math.max(1, bvh.triCount) * 3);
    this.uploadRGBA32F(this.texAttr, bvh.triAttrData, Math.max(1, bvh.triCount) * 5);

    const mtls = world.materials.materials;
    const mTexels = Math.max(1, mtls.length) * 3;
    if (this.mtlBuf.length < mTexels * 4) this.mtlBuf = new Float32Array(mTexels * 4);
    for (let i = 0; i < mtls.length; i++) {
      const m = mtls[i], o = i * 12;
      this.mtlBuf[o]   = m.ambient[0];  this.mtlBuf[o+1] = m.ambient[1];  this.mtlBuf[o+2] = m.ambient[2];  this.mtlBuf[o+3] = m.alpha;
      this.mtlBuf[o+4] = m.diffuse[0];  this.mtlBuf[o+5] = m.diffuse[1];  this.mtlBuf[o+6] = m.diffuse[2];  this.mtlBuf[o+7] = m.tex_id;
      this.mtlBuf[o+8] = m.specular[0]; this.mtlBuf[o+9] = m.specular[1]; this.mtlBuf[o+10]= m.specular[2]; this.mtlBuf[o+11]= m.specular_exp;
    }
    this.uploadRGBA32F(this.texMtl, this.mtlBuf, mTexels);

    gl.viewport(0, 0, world.width, world.height);
    gl.useProgram(this.program);

    const bind = (unit, tex, loc) => {
      gl.activeTexture(gl.TEXTURE0 + unit);
      gl.bindTexture(gl.TEXTURE_2D, tex);
      gl.uniform1i(loc, unit);
    };
    bind(0, this.texBVH,     this.u.bvh);
    bind(1, this.texGeom,    this.u.geom);
    bind(2, this.texAttr,    this.u.attr);
    bind(3, this.texMtl,     this.u.mtl);
    bind(4, this.texBlocks,  this.u.blocks);
    bind(5, this.texPodPos,  this.u.podPos);
    bind(6, this.texPodNeg,  this.u.podNeg);
    bind(7, this.texPodRoof, this.u.podRoof);

    const cam = world.camera;
    gl.uniform2f(this.u.dims, world.width, world.height);
    gl.uniform3f(this.u.eye,  cam.position[0],  cam.position[1],  cam.position[2]);
    gl.uniform3f(this.u.view, cam.direction[0], cam.direction[1], cam.direction[2]);
    gl.uniform3f(this.u.up,   cam.up[0],        cam.up[1],        cam.up[2]);
    gl.uniform1f(this.u.fov,  cam.fov);

    const ls = world.lights;
    const lc = Math.min(8, ls.length);
    gl.uniform1i(this.u.lightCount, lc);
    for (let i = 0; i < lc; i++) {
      this.lightFlat[i*4]   = ls[i][0];
      this.lightFlat[i*4+1] = ls[i][1];
      this.lightFlat[i*4+2] = ls[i][2];
      this.lightFlat[i*4+3] = ls[i][3];
    }
    gl.uniform4fv(this.u.lights, this.lightFlat);

    const sky = world.sky;
    gl.uniform1i(this.u.skyEnabled, sky.enabled ? 1 : 0);
    gl.uniform3f(this.u.sunDir,     sky.sun_dir[0],     sky.sun_dir[1],     sky.sun_dir[2]);
    gl.uniform3f(this.u.sunColor,   sky.sun_color[0],   sky.sun_color[1],   sky.sun_color[2]);
    gl.uniform3f(this.u.sunTint,    sky.sun_tint[0],    sky.sun_tint[1],    sky.sun_tint[2]);
    gl.uniform3f(this.u.moonDir,    sky.moon_dir[0],    sky.moon_dir[1],    sky.moon_dir[2]);
    gl.uniform3f(this.u.moonColor,  sky.moon_color[0],  sky.moon_color[1],  sky.moon_color[2]);
    gl.uniform3f(this.u.ambient,    sky.ambient[0],     sky.ambient[1],     sky.ambient[2]);
    gl.uniform3f(this.u.zenith,     sky.zenith[0],      sky.zenith[1],      sky.zenith[2]);
    gl.uniform3f(this.u.horizon,    sky.horizon[0],     sky.horizon[1],     sky.horizon[2]);
    gl.uniform3f(this.u.cloudColor, sky.cloud_color[0], sky.cloud_color[1], sky.cloud_color[2]);
    gl.uniform4f(this.u.skyParams,  sky.night, sky.cloud_time, sky.seed, 0.0);
    gl.uniform4f(this.u.skyGeom,    sky.surface_y, sky.slab_back_z, sky.ground_far_z, 0.0);
    gl.uniform4f(this.u.sunSphere,  sky.sun_sphere[0], sky.sun_sphere[1], sky.sun_sphere[2], sky.sun_sphere[3]);
    gl.uniform4f(this.u.sunPose,    sky.sun_pose[0],   sky.sun_pose[1],   sky.sun_pose[2],   sky.sun_pose[3]);
    gl.uniform4f(this.u.sunEyes,    sky.sun_eyes[0],   sky.sun_eyes[1],   sky.sun_eyes[2],   sky.sun_eyes[3]);
    gl.uniform4f(this.u.sunFace,    sky.sun_face[0],   sky.sun_face[1],   sky.sun_face[2],   sky.sun_face[3]);
    gl.uniform4f(this.u.evA,        sky.sky_event_a[0],sky.sky_event_a[1],sky.sky_event_a[2],sky.sky_event_a[3]);
    gl.uniform4f(this.u.evB,        sky.sky_event_b[0],sky.sky_event_b[1],sky.sky_event_b[2],sky.sky_event_b[3]);

    gl.bindVertexArray(this.vao);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
  }
  destroy() {
    try {
      const ext = this.gl.getExtension("WEBGL_lose_context");
      if (ext) ext.loseContext();
    } catch (_) {}
  }
}
