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
uniform sampler2D u_tex_pod_pos;  // 256x256 pod side (+Z) livery (bilinear)
uniform sampler2D u_tex_pod_neg;  // 256x256 pod side (-Z) livery (bilinear)
uniform sampler2D u_tex_pod_roof; // 256x256 pod arch roof livery (bilinear)
uniform sampler2D u_tex_terrain;  // 576x768 (6x3 atlas of 96x256 terrain biome textures, bilinear)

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
${CPP_GLSL_ES3_SKY_SRC}
  return SkyDomeColor(o, d);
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

void IntersectScene(vec3 ro, vec3 rd, int skipObj, bool skipSmoke, out int hitObj, out float hitT, out vec2 hitUV, out vec3 hitN, out vec3 hitGN) {
  hitObj = -1; hitT = MISS_T; hitUV = vec2(0.0); hitN = vec3(0.0, 1.0, 0.0); hitGN = vec3(0.0, 1.0, 0.0);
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
    hitGN = gn;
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

vec3 ShadeDirectional(vec3 pos, vec3 dir, vec3 n, vec3 gn, int skipObj, vec3 diff, vec3 spec, float ksExp, bool shadows) {
  if (!SkySunReaches(pos)) return vec3(0.0);
  float mc = max(abs(pos.x), max(abs(pos.y), abs(pos.z)));
  float bias = max(1e-3, 2e-4 * length(pos - u_eye) + 2e-6 * mc);
  vec3 ret = vec3(0.0);
  if (max(u_sky_sun_color.r, max(u_sky_sun_color.g, u_sky_sun_color.b)) > 0.001) {
    float ndl = dot(n, u_sky_sun_dir);
    if (ndl > 0.0) {
      vec3 h = normalize(-dir + u_sky_sun_dir);
      vec3 c = (diff * min(ndl, 1.0) + spec * pow(clamp(dot(n, h), 0.0, 1.0), ksExp)) * u_sky_sun_color;
      if (!shadows || !HitTest(pos + (gn + u_sky_sun_dir) * bias, u_sky_sun_dir, 2000.0, skipObj)) ret += c;
    }
  }
  if (max(u_sky_moon_color.r, max(u_sky_moon_color.g, u_sky_moon_color.b)) > 0.001) {
    float ndl = dot(n, u_sky_moon_dir);
    if (ndl > 0.0) {
      vec3 h = normalize(-dir + u_sky_moon_dir);
      vec3 c = (diff * min(ndl, 1.0) + spec * pow(clamp(dot(n, h), 0.0, 1.0), ksExp)) * u_sky_moon_color;
      if (!shadows || !HitTest(pos + (gn + u_sky_moon_dir) * bias, u_sky_moon_dir, 2000.0, skipObj)) ret += c;
    }
  }
  return ret;
}

vec3 SampleBlockTile(int tileId, vec2 uv) {
  int tx = tileId & 3;
  int ty = tileId >> 2;
  bool wrap = (uv.x < 0.0 || uv.x > 1.001 || uv.y < 0.0 || uv.y > 1.001);
  vec2 wuv = wrap ? fract(uv) : uv;
  vec2 inner = clamp(wuv, vec2(0.01), vec2(0.99));
  return texture(u_tex_blocks, (vec2(float(tx), float(ty)) + inner) * 0.25).rgb;
}

vec3 SampleTerrainTile(int slot, vec2 uv) {
  int col = slot % 6;
  int row = slot / 6;
  vec2 cuv = clamp(uv, 0.0, 1.0);
  vec2 local = (vec2(0.5) + cuv * vec2(95.0, 255.0)) / vec2(96.0, 256.0);
  vec2 auv = (vec2(float(col), float(row)) + local) / vec2(6.0, 3.0);
  return texture(u_tex_terrain, auv).rgb;
}

vec3 SampleMaterialTex(int texId, vec2 uv) {
  if (texId < 16) return SampleBlockTile(texId, uv);
  if (texId == 16) return texture(u_tex_pod_pos, clamp(uv, 0.0, 1.0)).rgb;
  if (texId == 17) return texture(u_tex_pod_neg, clamp(uv, 0.0, 1.0)).rgb;
  if (texId == 18) return texture(u_tex_pod_roof, clamp(uv, 0.0, 1.0)).rgb;
  return SampleTerrainTile(texId - 19, uv);
}

vec3 ShadePhong(vec3 pos, vec3 dir, vec3 n, vec3 gn, int objId, vec2 bary, bool shadows, out float outAlpha) {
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
    diff = SampleMaterialTex(texId, tuv) * m1.xyz;
    amb = diff * 0.5;
  }

  float hemi = mix(0.76, 1.12, n.y * 0.5 + 0.5);
  vec3 ret = amb * SkyAmbientScale(pos) * hemi + ShadeDirectional(pos, dir, n, gn, objId, diff, spec, ke, shadows);
  float mc = max(abs(pos.x), max(abs(pos.y), abs(pos.z)));
  float ptBias = max(1e-3, 1e-4 * length(pos - u_eye) + 2e-6 * mc);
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
      if (!HitTest(pos + gn * ptBias, ld, max(dist - ptBias, 1e-4), objId)) ret += c;
    }
  }
  if (u_sky_enabled != 0 && pos.z < u_sky_geom.y - 0.5) {
    ret = SkyApplyAerialHaze(ret, length(pos - u_eye));
  }
  return ret;
}

vec2 SubpixelJitter(vec2 px, float f) {
  float ign = fract(52.9829189 * fract(0.06711056 * px.x + 0.00583715 * px.y));
  return vec2(fract(ign + 0.7548776662 * f), fract(fract(ign * 1.6180339887 + 0.317) + 0.5698402910 * f));
}

void main() {
  vec2 jit = SubpixelJitter(floor(gl_FragCoord.xy), u_sky_params.w);
  vec3 dx = normalize(cross(u_view, u_up));
  vec3 dy = normalize(cross(dx, u_view));
  vec3 center = u_eye + u_view * (u_dims.x * 0.5) / tan(u_fov * 0.5);
  float px = (floor(gl_FragCoord.x) + jit.x) - u_dims.x * 0.5;
  float py = (floor(gl_FragCoord.y) + jit.y) - u_dims.y * 0.5;
  vec3 rd = normalize(center + px * dx + py * dy - u_eye);
  vec3 ro = u_eye;

  vec3 rgb = vec3(0.0);
  float intensity = 1.0;
  int prevObj = -1;

  for (int layer = 0; layer < 8; layer++) {
    if (intensity <= 0.1) break;
    int hitObj; float hitT; vec2 hitUV; vec3 hitN; vec3 hitGN;
    IntersectScene(ro, rd, prevObj, false, hitObj, hitT, hitUV, hitN, hitGN);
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
    rgb += ShadePhong(hp, rd, hitN, hitGN, hitObj, hitUV, shadows, dummyA) * weight;
    intensity *= (1.0 - alpha);
    prevObj = hitObj;
    float contEps = max(1e-3, 2e-6 * max(abs(hp.x), max(abs(hp.y), abs(hp.z))));
    ro = hp + contEps * rd;
  }

  if (intensity > 0.1) {
    int hitObj; float hitT; vec2 hitUV; vec3 hitN; vec3 hitGN;
    IntersectScene(ro, rd, prevObj, true, hitObj, hitT, hitUV, hitN, hitGN);
    if (hitObj != -1) {
      float dummyA;
      rgb += ShadePhong(ro + rd * hitT, rd, hitN, hitGN, hitObj, hitUV, true, dummyA) * intensity;
    } else if (u_sky_enabled != 0) {
      rgb += SkyBackdrop(ro, rd) * intensity;
    }
  }

  rgb += vec3((jit.x + jit.y - 1.0) * (0.5 / 255.0));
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
    this.canvas = canvas;
    this.TEX_W = 1024;
    const dbg = gl.getExtension("WEBGL_debug_renderer_info");
    const vendor = gl.getParameter(gl.VENDOR);
    const rendererStr = gl.getParameter(gl.RENDERER);
    const glVer = gl.getParameter(gl.VERSION);
    const glslVer = gl.getParameter(gl.SHADING_LANGUAGE_VERSION);
    const unVendor = dbg ? gl.getParameter(dbg.UNMASKED_VENDOR_WEBGL) : "";
    const unRenderer = dbg ? gl.getParameter(dbg.UNMASKED_RENDERER_WEBGL) : "";
    const maxTex = gl.getParameter(gl.MAX_TEXTURE_SIZE);
    const floatBufExt = !!gl.getExtension("EXT_color_buffer_float");
    this.gpuInfo = unRenderer || rendererStr || "WebGL2";
    if (typeof dg4Log !== "undefined") {
      dg4Log.info("WEBGL2", `vendor=${vendor} | renderer=${rendererStr} | version=${glVer} | glsl=${glslVer}`);
      if (dbg) dg4Log.info("WEBGL2", `unmaskedVendor=${unVendor} | unmaskedRenderer=${unRenderer}`);
      dg4Log.info("WEBGL2", `MAX_TEXTURE_SIZE=${maxTex} | EXT_color_buffer_float=${floatBufExt}`);
    }
    this._onLost = (e) => {
      e.preventDefault();
      if (typeof dg4Log !== "undefined") dg4Log.error("WEBGL2", "webglcontextlost event fired");
    };
    this._onRestored = () => {
      if (typeof dg4Log !== "undefined") dg4Log.info("WEBGL2", "webglcontextrestored event fired");
    };
    canvas.addEventListener("webglcontextlost", this._onLost);
    canvas.addEventListener("webglcontextrestored", this._onRestored);
    this.program = this.createProgram(GL_VS_SRC, GL_FS_SRC);
    this.vao = gl.createVertexArray();
    this.texBVH = this.createDataTex();
    this.texGeom = this.createDataTex();
    this.texAttr = this.createDataTex();
    this.texMtl = this.createDataTex();
    this.texBlocks = this.createColorTex(false);
    this.texPodPos = this.createColorTex(true);
    this.texPodNeg = this.createColorTex(true);
    this.texPodRoof = this.createColorTex(true);
    this.texTerrain = this.createTerrainAtlasTex();
    this.uploadedSlotVersion = new Int32Array(18);
    this.uploadedAtlasVer = -1;
    this.uploadedLiveryVer = -1;
    this.frameIndex = 0;
    this.scratch = new Float32Array(0);
    this.lightFlat = new Float32Array(32);

    const loc = (n) => gl.getUniformLocation(this.program, n);
    this.u = {
      bvh: loc("u_bvh"), geom: loc("u_tri_geom"), attr: loc("u_tri_attr"), mtl: loc("u_materials"),
      blocks: loc("u_tex_blocks"), podPos: loc("u_tex_pod_pos"), podNeg: loc("u_tex_pod_neg"), podRoof: loc("u_tex_pod_roof"),
      terrain: loc("u_tex_terrain"),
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
    const log = gl.getShaderInfoLog(s) || "";
    if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) {
      if (typeof dg4Log !== "undefined") dg4Log.error("SHADER", "GLSL compile error: " + log);
      throw new Error("GLSL compile error:\n" + log);
    }
    if (log.trim() && typeof dg4Log !== "undefined") dg4Log.warn("SHADER", "GLSL info log: " + log.trim());
    return s;
  }
  createProgram(vs, fs) {
    const gl = this.gl;
    const p = gl.createProgram();
    gl.attachShader(p, this.compile(gl.VERTEX_SHADER, vs));
    gl.attachShader(p, this.compile(gl.FRAGMENT_SHADER, fs));
    gl.linkProgram(p);
    const log = gl.getProgramInfoLog(p) || "";
    if (!gl.getProgramParameter(p, gl.LINK_STATUS)) {
      if (typeof dg4Log !== "undefined") dg4Log.error("SHADER", "GLSL link error: " + log);
      throw new Error("GLSL link error:\n" + log);
    }
    if (log.trim() && typeof dg4Log !== "undefined") dg4Log.warn("SHADER", "GLSL link info log: " + log.trim());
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
  createColorTex(linear = false) {
    const gl = this.gl, t = gl.createTexture();
    const filter = linear ? gl.LINEAR : gl.NEAREST;
    gl.bindTexture(gl.TEXTURE_2D, t);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, filter);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, filter);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array([128,128,128,255]));
    return t;
  }
  createTerrainAtlasTex() {
    const gl = this.gl, t = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, t);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 96 * 6, 256 * 3, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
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
    const slots = world.farLandscape && world.farLandscape.slots;
    if (slots) {
      let boundTerrain = false;
      for (let s = 0; s < slots.length; s++) {
        const slot = slots[s];
        if (slot.occupied && slot.version !== this.uploadedSlotVersion[s]) {
          if (!boundTerrain) {
            gl.bindTexture(gl.TEXTURE_2D, this.texTerrain);
            gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false);
            boundTerrain = true;
          }
          const ox = (s % 6) * 96;
          const oy = Math.floor(s / 6) * 256;
          gl.texSubImage2D(gl.TEXTURE_2D, 0, ox, oy, 96, 256, gl.RGBA, gl.UNSIGNED_BYTE, slot.pixels);
          this.uploadedSlotVersion[s] = slot.version;
        }
      }
    }
  }
  render(world) {
    const gl = this.gl;
    const bvh = world.bvh;
    this.syncTextures(world);

    this.uploadRGBA32F(this.texBVH,  bvh.bvhData,     Math.max(1, bvh.nodeCount) * 2);
    this.uploadRGBA32F(this.texGeom, bvh.triGeomData, Math.max(1, bvh.triCount) * 3);
    this.uploadRGBA32F(this.texAttr, bvh.triAttrData, Math.max(1, bvh.triCount) * 5);
    this.uploadRGBA32F(this.texMtl,  world.mtlFlat,   Math.max(1, world.mtlCount) * 3);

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
    bind(8, this.texTerrain, this.u.terrain);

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
    this.frameIndex = (this.frameIndex + 1) & 0xFFFF;
    gl.uniform4f(this.u.skyParams,  sky.night, sky.cloud_time, sky.seed, this.frameIndex);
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
      if (this.canvas) {
        this.canvas.removeEventListener("webglcontextlost", this._onLost);
        this.canvas.removeEventListener("webglcontextrestored", this._onRestored);
      }
      const ext = this.gl.getExtension("WEBGL_lose_context");
      if (ext) ext.loseContext();
    } catch (_) {}
  }
}
