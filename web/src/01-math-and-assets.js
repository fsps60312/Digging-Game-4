// ============================================================================
// Constants & Block Catalog (exact Digging Game 2 / Digging Game 4 parity)
// ============================================================================
const PI = Math.PI;
const TWO_PI = PI * 2.0;
const HALF_PI = PI * 0.5;
const DEG_TO_RAD = PI / 180.0;
const FLT_MAX = 3.402823466e+38;

const CONST = {
  gravity: 9.8,
  block_width: 6.0,
  block_height: 6.0,
  block_depth: 5.0,
  block_gap: 0.2,
  world_width: 100,
  world_height: 300,
  world_min_x: -50,
  world_max_x: 49,
  surface_cell_y: -5,
  cave_probability: 0.20,
  station_xs: [-30, -15, 0, 15, 30]
};

// BlockType IDs (0 = Empty, 1..16 = atlas tile id - 1)
const BLOCK_DEFS = [
  { id: 0,  name: "Empty",    file: "",             hardness: 0,     value: 0,        solid: false, drillable: false, color: [0, 0, 0] },
  { id: 1,  name: "Soil",     file: "Soil.png",     hardness: 0,     value: 0,        solid: true,  drillable: true,  color: [148, 86, 36] },
  { id: 2,  name: "Coal",     file: "Coal.png",     hardness: 1,     value: 10,       solid: true,  drillable: true,  color: [56, 58, 62] },
  { id: 3,  name: "Sulfur",   file: "Sulfur.png",   hardness: 16,    value: 30,       solid: true,  drillable: true,  color: [222, 208, 48] },
  { id: 4,  name: "Copper",   file: "Copper.png",   hardness: 81,    value: 100,      solid: true,  drillable: true,  color: [204, 118, 56] },
  { id: 5,  name: "Iron",     file: "Iron.png",     hardness: 256,   value: 300,      solid: true,  drillable: true,  color: [146, 150, 156] },
  { id: 6,  name: "Crystal",  file: "Crystal.png",  hardness: 625,   value: 1000,     solid: true,  drillable: true,  color: [215, 228, 245] },
  { id: 7,  name: "Jadeite",  file: "Jadeite.png",  hardness: 1296,  value: 3000,     solid: true,  drillable: true,  color: [76, 186, 116] },
  { id: 8,  name: "Silver",   file: "Silver.png",   hardness: 2401,  value: 10000,    solid: true,  drillable: true,  color: [208, 214, 224] },
  { id: 9,  name: "Gold",     file: "Gold.png",     hardness: 4096,  value: 30000,    solid: true,  drillable: true,  color: [242, 198, 46] },
  { id: 10, name: "Emerald",  file: "Emerald.png",  hardness: 6561,  value: 100000,   solid: true,  drillable: true,  color: [40, 204, 92] },
  { id: 11, name: "Ruby",     file: "Ruby.png",     hardness: 10000, value: 300000,   solid: true,  drillable: true,  color: [218, 38, 62] },
  { id: 12, name: "Sapphire", file: "Sapphire.png", hardness: 14641, value: 1000000,  solid: true,  drillable: true,  color: [38, 76, 220] },
  { id: 13, name: "Diamond",  file: "Diamond.png",  hardness: 20736, value: 10000000, solid: true,  drillable: true,  color: [210, 232, 248] },
  { id: 14, name: "Lava",     file: "Lava.png",     hardness: 28561, value: 0,        solid: true,  drillable: true,  color: [232, 92, 24] },
  { id: 15, name: "Rock",     file: "Rock.png",     hardness: 50000, value: 0,        solid: true,  drillable: true,  color: [96, 98, 104] },
  { id: 16, name: "Ground",   file: "Ground.png",   hardness: -1,    value: 0,        solid: true,  drillable: false, color: [88, 134, 52] }
];

// ============================================================================
// 3D Vector & Column-Major 4x4 Matrix Math
// ============================================================================
function v3(x = 0, y = 0, z = 0) { return [x, y, z]; }
function v3Add(a, b) { return [a[0] + b[0], a[1] + b[1], a[2] + b[2]]; }
function v3Sub(a, b) { return [a[0] - b[0], a[1] - b[1], a[2] - b[2]]; }
function v3Mul(a, b) { return [a[0] * b[0], a[1] * b[1], a[2] * b[2]]; }
function v3Scale(a, s) { return [a[0] * s, a[1] * s, a[2] * s]; }
function v3Dot(a, b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
function v3Cross(a, b) {
  return [
    a[1] * b[2] - a[2] * b[1],
    a[2] * b[0] - a[0] * b[2],
    a[0] * b[1] - a[1] * b[0]
  ];
}
function v3LenSq(a) { return a[0] * a[0] + a[1] * a[1] + a[2] * a[2]; }
function v3Len(a) { return Math.hypot(a[0], a[1], a[2]); }
function v3Dist(a, b) { return Math.hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]); }
function v3Norm(a) {
  const l = Math.hypot(a[0], a[1], a[2]);
  return l > 1e-12 ? [a[0] / l, a[1] / l, a[2] / l] : [0, 0, 0];
}
function v3SafeNorm(a, fallback) {
  const l = Math.hypot(a[0], a[1], a[2]);
  return l > 1e-12 ? [a[0] / l, a[1] / l, a[2] / l] : [fallback[0], fallback[1], fallback[2]];
}
function clamp(x, lo, hi) { return x < lo ? lo : (x > hi ? hi : x); }
function mixNum(a, b, t) { return a + (b - a) * t; }
function mix3(a, b, t) {
  const c = clamp(t, 0, 1);
  return [a[0] + (b[0] - a[0]) * c, a[1] + (b[1] - a[1]) * c, a[2] + (b[2] - a[2]) * c];
}
function smoothStep(e0, e1, x) {
  const t = clamp((x - e0) / (e1 - e0), 0, 1);
  return t * t * (3 - 2 * t);
}
function fmod(x, y) { return x - Math.trunc(x / y) * y; }
function floorDiv(a, b) { return Math.floor(a / b); }

function mat4Identity() {
  return new Float64Array([1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1]);
}
function mat4Mul(a, b) {
  const out = new Float64Array(16);
  for (let c = 0; c < 4; c++) {
    const b0 = b[c*4], b1 = b[c*4+1], b2 = b[c*4+2], b3 = b[c*4+3];
    out[c*4]   = a[0]*b0 + a[4]*b1 + a[8]*b2  + a[12]*b3;
    out[c*4+1] = a[1]*b0 + a[5]*b1 + a[9]*b2  + a[13]*b3;
    out[c*4+2] = a[2]*b0 + a[6]*b1 + a[10]*b2 + a[14]*b3;
    out[c*4+3] = a[3]*b0 + a[7]*b1 + a[11]*b2 + a[15]*b3;
  }
  return out;
}
function mat4Translate(o) {
  return new Float64Array([1,0,0,0, 0,1,0,0, 0,0,1,0, o[0],o[1],o[2],1]);
}
function mat4Scale(s) {
  return new Float64Array([s[0],0,0,0, 0,s[1],0,0, 0,0,s[2],0, 0,0,0,1]);
}
function mat4Rotate(axis, theta) {
  const c = Math.cos(theta), s = Math.sin(theta), t = 1 - c;
  const x = axis[0], y = axis[1], z = axis[2];
  return new Float64Array([
    c + t*x*x,   t*y*x + s*z, t*z*x - s*y, 0,
    t*x*y - s*z, c + t*y*y,   t*z*y + s*x, 0,
    t*x*z + s*y, t*y*z - s*x, c + t*z*z,   0,
    0,           0,           0,           1
  ]);
}
function mat4MulPoint(m, v) {
  return [
    m[0]*v[0] + m[4]*v[1] + m[8]*v[2]  + m[12],
    m[1]*v[0] + m[5]*v[1] + m[9]*v[2]  + m[13],
    m[2]*v[0] + m[6]*v[1] + m[10]*v[2] + m[14]
  ];
}
function mat4MulDir(m, v) {
  return [
    m[0]*v[0] + m[4]*v[1] + m[8]*v[2],
    m[1]*v[0] + m[5]*v[1] + m[9]*v[2],
    m[2]*v[0] + m[6]*v[1] + m[10]*v[2]
  ];
}
function mat4InverseRigid(m) {
  // Inverse of orthonormal rotation + translation
  const out = new Float64Array(16);
  out[0] = m[0]; out[4] = m[1]; out[8]  = m[2];  out[12] = -(m[0]*m[12] + m[1]*m[13] + m[2]*m[14]);
  out[1] = m[4]; out[5] = m[5]; out[9]  = m[6];  out[13] = -(m[4]*m[12] + m[5]*m[13] + m[6]*m[14]);
  out[2] = m[8]; out[6] = m[9]; out[10] = m[10]; out[14] = -(m[8]*m[12] + m[9]*m[13] + m[10]*m[14]);
  out[3] = 0;    out[7] = 0;    out[11] = 0;     out[15] = 1;
  return out;
}
function fromAngular(radius, theta, z = 0) {
  return [radius * Math.cos(theta), radius * Math.sin(theta), z];
}
function angleBetween(a, b) {
  const la = v3Len(a), lb = v3Len(b);
  if (la <= 1e-12 || lb <= 1e-12) return 0.0;
  return Math.acos(clamp(v3Dot(a, b) / (la * lb), -1.0, 1.0));
}
function smoothToVal(v, t, secs, timeToHalf) {
  if (timeToHalf <= 0) return t;
  const x = Math.exp((secs / timeToHalf) * Math.log(0.5));
  return v * x + t * (1 - x);
}
function smoothToVec(v, t, secs, timeToHalf) {
  if (timeToHalf <= 0) { v[0] = t[0]; v[1] = t[1]; v[2] = t[2]; return; }
  const x = Math.exp((secs / timeToHalf) * Math.log(0.5));
  v[0] = v[0] * x + t[0] * (1 - x);
  v[1] = v[1] * x + t[1] * (1 - x);
  v[2] = v[2] * x + t[2] * (1 - x);
}

// ============================================================================
// Deterministic RNG (matches DiggingGame2WorldGenerator SplitMix64)
// ============================================================================
const MASK64 = (1n << 64n) - 1n;
function splitMix64(x) {
  x = (x + 0x9E3779B97F4A7C15n) & MASK64;
  x = ((x ^ (x >> 30n)) * 0xBF58476D1CE4E5B9n) & MASK64;
  x = ((x ^ (x >> 27n)) * 0x94D049BB133111EBn) & MASK64;
  return (x ^ (x >> 31n)) & MASK64;
}
function u64ToUnitDouble(u) {
  return Number(u >> 11n) * (1.0 / 9007199254740992.0);
}

class Rng {
  constructor(seed = 0x20261223) {
    this.state = BigInt(seed) & MASK64;
  }
  nextU64() {
    this.state = (this.state + 0x9E3779B97F4A7C15n) & MASK64;
    let z = this.state;
    z = ((z ^ (z >> 30n)) * 0xBF58476D1CE4E5B9n) & MASK64;
    z = ((z ^ (z >> 27n)) * 0x94D049BB133111EBn) & MASK64;
    return (z ^ (z >> 31n)) & MASK64;
  }
  nextDouble() { return u64ToUnitDouble(this.nextU64()); }
  range(lo, hi) { return lo + (hi - lo) * this.nextDouble(); }
  nextU32() { return Number(this.nextU64() & 0xFFFFFFFFn); }
}

// ============================================================================
// Conservative Float32 -> FP16 Packing (exact watertight BVH4 bounds)
// ============================================================================
const _f32Arr = new Float32Array(1);
const _u32Arr = new Uint32Array(_f32Arr.buffer);
const _f16HalfTest = new Uint16Array(1);

function halfToFloatBits(h) {
  const s = (h & 0x8000) << 16;
  const exp = (h >> 10) & 0x1f;
  const mant = h & 0x03ff;
  let bits;
  if (exp === 0) {
    if (mant === 0) {
      bits = s;
    } else {
      let m = mant, e = -1;
      do { e++; m <<= 1; } while ((m & 0x0400) === 0);
      m &= 0x03ff;
      bits = s | ((e + 127 - 15) << 23) | (m << 13);
    }
  } else if (exp === 31) {
    bits = s | 0x7f800000 | (mant << 13);
  } else {
    bits = s | ((exp - 15 + 127) << 23) | (mant << 13);
  }
  _u32Arr[0] = bits;
  return _f32Arr[0];
}

function floatToHalfConservative(f, roundDown) {
  if (!Number.isFinite(f)) return roundDown ? 0xFBFF : 0x7BFF;
  if (f === 0) return 0;
  const neg = f < 0;
  const af = Math.abs(f);
  if (af > 65504.0) return roundDown ? (neg ? 0xFBFF : 0x7BFF) : (neg ? 0xFBFF : 0x7BFF);
  _f32Arr[0] = af;
  const bits = _u32Arr[0];
  const exp32 = ((bits >> 23) & 0xff) - 127;
  const mant32 = bits & 0x7fffff;
  let h;
  if (exp32 < -24) {
    h = 0;
  } else if (exp32 < -14) {
    const shift = -14 - exp32;
    const m = (mant32 | 0x800000) >> (shift + 13);
    h = m & 0x03ff;
  } else {
    const exp16 = exp32 + 15;
    h = (exp16 << 10) | (mant32 >> 13);
  }
  if (neg) h |= 0x8000;
  const rt = halfToFloatBits(h);
  if (roundDown && rt > f) {
    if (neg) h = Math.min(0xFBFF, h + 1);
    else if (h > 0) h -= 1;
    else h = 0x8001;
  } else if (!roundDown && rt < f) {
    if (neg) {
      if ((h & 0x7fff) > 0) h -= 1;
      else h = 0x0001;
    } else {
      h = Math.min(0x7BFF, h + 1);
    }
  }
  return h & 0xFFFF;
}

// ============================================================================
// Materials, Triangles & Mesh Primitives
// ============================================================================
class Material {
  constructor() {
    this.ambient = [0.125, 0.435, 0.25];
    this.diffuse = [0.25, 0.87, 0.5];
    this.specular = [0.3, 0.3, 0.3];
    this.specular_exp = 20.0;
    this.tex_id = -1; // -1 untextured, 0..15 block atlas tile, 16..18 pod liveries
    this.alpha = 1.0;
  }
}

class MaterialManager {
  constructor() {
    this.materials = [new Material()]; // slot 0 = default CSRT material
    this.nameToId = new Map();
  }
  register(name, props) {
    let id = this.nameToId.get(name);
    if (id === undefined) {
      id = this.materials.length;
      this.materials.push(new Material());
      this.nameToId.set(name, id);
    }
    const m = this.materials[id];
    if (props.ambient) m.ambient = [props.ambient[0], props.ambient[1], props.ambient[2]];
    if (props.diffuse) m.diffuse = [props.diffuse[0], props.diffuse[1], props.diffuse[2]];
    if (props.specular) m.specular = [props.specular[0], props.specular[1], props.specular[2]];
    if (props.specular_exp !== undefined) m.specular_exp = props.specular_exp;
    if (props.tex_id !== undefined) m.tex_id = props.tex_id;
    if (props.alpha !== undefined) m.alpha = props.alpha;
    return id;
  }
  find(name) {
    const id = this.nameToId.get(name);
    return id === undefined ? 0 : id;
  }
}

class Triangle {
  constructor(v0, v1, v2, materialId = 0, uv0 = null, uv1 = null, uv2 = null) {
    this.v0 = v0;
    this.v1 = v1;
    this.v2 = v2;
    this.material_id = materialId;
    this.uv0 = uv0 || [0, 0];
    this.uv1 = uv1 || [0, 0];
    this.uv2 = uv2 || [0, 0];
    this.n0 = null;
    this.n1 = null;
    this.n2 = null;
    this.has_normals = false;
    this.alpha_scale = 1.0;
  }
  setNormals(n0, n1, n2) {
    this.n0 = n0;
    this.n1 = n1;
    this.n2 = n2;
    this.has_normals = true;
    return this;
  }
  transformed(m, overrideMtl = -1, alphaScale = 1.0) {
    const t = new Triangle(
      mat4MulPoint(m, this.v0),
      mat4MulPoint(m, this.v1),
      mat4MulPoint(m, this.v2),
      overrideMtl >= 0 ? overrideMtl : this.material_id,
      this.uv0, this.uv1, this.uv2
    );
    t.alpha_scale = this.alpha_scale * alphaScale;
    if (this.has_normals) {
      t.n0 = v3SafeNorm(mat4MulDir(m, this.n0), [0, 1, 0]);
      t.n1 = v3SafeNorm(mat4MulDir(m, this.n1), [0, 1, 0]);
      t.n2 = v3SafeNorm(mat4MulDir(m, this.n2), [0, 1, 0]);
      t.has_normals = true;
    }
    return t;
  }
}

function makeCubeTriangles(half, materialId = 0) {
  const hx = half[0], hy = half[1], hz = half[2];
  // Exact vertex/face/UV order matching src/assets/mesh_primitives.cpp (fresh UV arrays per vertex
  // so WorldGrid UV peeling never mutates shared references across faces).
  const ps = [
    [-hx, -hy,  hz], // 0
    [ hx, -hy,  hz], // 1
    [-hx, -hy, -hz], // 2
    [ hx, -hy, -hz], // 3
    [-hx,  hy,  hz], // 4
    [ hx,  hy,  hz], // 5
    [-hx,  hy, -hz], // 6
    [ hx,  hy, -hz]  // 7
  ];
  const tri = (a, b, c, u0, v0, u1, v1, u2, v2) =>
    new Triangle(a, b, c, materialId, [u0, v0], [u1, v1], [u2, v2]);
  return [
    // 0..1: Down (-Y)
    tri(ps[0], ps[2], ps[3], 0, 0, 0, 1, 1, 1),
    tri(ps[0], ps[3], ps[1], 0, 0, 1, 1, 1, 0),
    // 2..3: Front (+Z)
    tri(ps[0], ps[1], ps[5], 0, 1, 1, 1, 1, 0),
    tri(ps[0], ps[5], ps[4], 0, 1, 1, 0, 0, 0),
    // 4..5: Left (-X)
    tri(ps[0], ps[4], ps[6], 1, 1, 1, 0, 0, 0),
    tri(ps[0], ps[6], ps[2], 1, 1, 0, 0, 0, 1),
    // 6..7: Up (+Y)
    tri(ps[7], ps[6], ps[4], 1, 0, 0, 0, 0, 1),
    tri(ps[7], ps[4], ps[5], 1, 0, 0, 1, 1, 1),
    // 8..9: Right (+X)
    tri(ps[7], ps[5], ps[1], 1, 0, 0, 0, 0, 1),
    tri(ps[7], ps[1], ps[3], 1, 0, 0, 1, 1, 1),
    // 10..11: Back (-Z)
    tri(ps[7], ps[3], ps[2], 0, 0, 0, 1, 1, 1),
    tri(ps[7], ps[2], ps[6], 0, 0, 1, 1, 1, 0)
  ];
}

function emitTransformedTriangles(dst, tris, xform, overrideMtl = -1, alphaScale = 1.0) {
  for (let i = 0; i < tris.length; i++) {
    dst.push(tris[i].transformed(xform, overrideMtl, alphaScale));
  }
}

// ============================================================================
// Wavefront MTL & OBJ Parser (preserves smooth normals + Blender white-Ka fix)
// ============================================================================
function parseMtlText(text) {
  const mtls = new Map();
  let cur = null;
  const lines = text.split(/\r?\n/);
  for (let i = 0; i < lines.length; i++) {
    const line = lines[i].trim();
    if (!line || line[0] === "#") continue;
    const parts = line.split(/\s+/);
    const key = parts[0];
    if (key === "newmtl" && parts.length >= 2) {
      cur = {
        ambient: [0.2, 0.2, 0.2],
        diffuse: [0.8, 0.8, 0.8],
        specular: [0.2, 0.2, 0.2],
        specular_exp: 20.0,
        alpha: 1.0,
        hasKa: false
      };
      mtls.set(parts.slice(1).join(" "), cur);
    } else if (!cur) {
      continue;
    } else if (key === "Ka" && parts.length >= 4) {
      cur.ambient = [parseFloat(parts[1]), parseFloat(parts[2]), parseFloat(parts[3])];
      cur.hasKa = true;
    } else if (key === "Kd" && parts.length >= 4) {
      cur.diffuse = [parseFloat(parts[1]), parseFloat(parts[2]), parseFloat(parts[3])];
    } else if (key === "Ks" && parts.length >= 4) {
      cur.specular = [parseFloat(parts[1]), parseFloat(parts[2]), parseFloat(parts[3])];
    } else if (key === "Ns" && parts.length >= 2) {
      cur.specular_exp = Math.max(1.0, parseFloat(parts[1]) || 20.0);
    } else if ((key === "d" || key === "Tr") && parts.length >= 2) {
      const val = parseFloat(parts[1]);
      cur.alpha = key === "d" ? clamp(val, 0, 1) : clamp(1.0 - val, 0, 1);
    }
  }
  // Blender pure-white Ka=(1,1,1) safeguard (matches src/world/props/static_prop.cpp)
  for (const [, m] of mtls) {
    if (!m.hasKa || (m.ambient[0] >= 0.99 && m.ambient[1] >= 0.99 && m.ambient[2] >= 0.99)) {
      m.ambient = [m.diffuse[0] * 0.40, m.diffuse[1] * 0.40, m.diffuse[2] * 0.40];
    }
  }
  return mtls;
}

function parseObjModel(objText, mtlText, prefix, xform, materialMgr, useMtl = true) {
  const mtlMap = (useMtl && mtlText) ? parseMtlText(mtlText) : null;
  const mtlIdCache = new Map();
  let curMtlId = 0;
  if (mtlMap) {
    for (const [name, def] of mtlMap) {
      const regName = prefix + "::" + name;
      mtlIdCache.set(name, materialMgr.register(regName, {
        ambient: def.ambient,
        diffuse: def.diffuse,
        specular: def.specular,
        specular_exp: def.specular_exp,
        alpha: def.alpha,
        tex_id: -1
      }));
    }
  }

  const verts = [];
  const norms = [];
  const tris = [];
  const lines = objText.split(/\r?\n/);

  const resolveIdx = (raw, len) => {
    const idx = parseInt(raw, 10);
    if (!Number.isFinite(idx) || idx === 0) return -1;
    return idx > 0 ? idx - 1 : len + idx;
  };

  for (let i = 0; i < lines.length; i++) {
    const line = lines[i].trim();
    if (!line || line[0] === "#") continue;
    const parts = line.split(/\s+/);
    const key = parts[0];
    if (key === "v" && parts.length >= 4) {
      const px = parseFloat(parts[1]), py = parseFloat(parts[2]), pz = parseFloat(parts[3]);
      if (Number.isFinite(px) && Number.isFinite(py) && Number.isFinite(pz)) {
        verts.push(mat4MulPoint(xform, [px, py, pz]));
      }
    } else if (key === "vn" && parts.length >= 4) {
      const nx = parseFloat(parts[1]), ny = parseFloat(parts[2]), nz = parseFloat(parts[3]);
      if (Number.isFinite(nx) && Number.isFinite(ny) && Number.isFinite(nz)) {
        norms.push(v3SafeNorm(mat4MulDir(xform, [nx, ny, nz]), [0, 1, 0]));
      }
    } else if (key === "usemtl" && mtlMap && parts.length >= 2) {
      const name = parts.slice(1).join(" ");
      curMtlId = mtlIdCache.has(name) ? mtlIdCache.get(name) : 0;
    } else if (key === "f" && parts.length >= 4) {
      const faceV = [];
      const faceN = [];
      let allHaveN = true;
      for (let k = 1; k < parts.length; k++) {
        const seg = parts[k].split("/");
        const vi = resolveIdx(seg[0], verts.length);
        if (vi < 0 || vi >= verts.length) continue;
        faceV.push(vi);
        if (seg.length >= 3 && seg[2] !== "") {
          const ni = resolveIdx(seg[2], norms.length);
          if (ni >= 0 && ni < norms.length) faceN.push(ni);
          else allHaveN = false;
        } else {
          allHaveN = false;
        }
      }
      for (let k = 1; k + 1 < faceV.length; k++) {
        const tri = new Triangle(verts[faceV[0]], verts[faceV[k]], verts[faceV[k + 1]], curMtlId);
        if (allHaveN && faceN.length === faceV.length) {
          tri.setNormals(norms[faceN[0]], norms[faceN[k]], norms[faceN[k + 1]]);
        }
        tris.push(tri);
      }
    }
  }

  let minX = Infinity, maxX = -Infinity, minY = Infinity, maxY = -Infinity;
  for (let i = 0; i < tris.length; i++) {
    const t = tris[i];
    const vs = [t.v0, t.v1, t.v2];
    for (let j = 0; j < 3; j++) {
      const p = vs[j];
      if (p[0] < minX) minX = p[0];
      if (p[0] > maxX) maxX = p[0];
      if (p[1] < minY) minY = p[1];
      if (p[1] > maxY) maxY = p[1];
    }
  }
  return { tris, minX, maxX, minY, maxY };
}

// ============================================================================
// Procedural 256x256 Multi-Material Pod Liveries (port of pod_livery.cpp)
// ============================================================================
const POD_LIVERIES = [
  {
    name: "Deep-Earth Rig",
    hull_primary: [0.90, 0.58, 0.09], hull_shade: [0.72, 0.42, 0.05],
    stripe_main: [0.94, 0.95, 0.96],  stripe_accent: [0.84, 0.18, 0.14],
    chassis_dark: [0.18, 0.21, 0.25], hazard_bright: [0.96, 0.72, 0.10],
    hazard_dark: [0.11, 0.12, 0.14],  glass_top: [0.28, 0.76, 0.92],
    glass_bot: [0.06, 0.16, 0.28],    glass_glint: [0.84, 0.96, 1.00],
    stencil_color: [0.12, 0.14, 0.17], propeller_blade: [0.95, 0.76, 0.14],
    drill_blade: [0.36, 0.40, 0.46],  drill_support: [0.62, 0.65, 0.70],
    track_gear: [0.74, 0.54, 0.20],   track_tooth: [0.22, 0.24, 0.28]
  },
  {
    name: "Cobalt Vanguard",
    hull_primary: [0.15, 0.36, 0.76], hull_shade: [0.09, 0.22, 0.54],
    stripe_main: [0.95, 0.96, 0.98],  stripe_accent: [0.96, 0.42, 0.10],
    chassis_dark: [0.17, 0.20, 0.26], hazard_bright: [0.92, 0.94, 0.97],
    hazard_dark: [0.14, 0.26, 0.52],  glass_top: [0.98, 0.76, 0.26],
    glass_bot: [0.36, 0.18, 0.05],    glass_glint: [1.00, 0.95, 0.78],
    stencil_color: [0.10, 0.16, 0.30], propeller_blade: [0.96, 0.46, 0.14],
    drill_blade: [0.42, 0.46, 0.52],  drill_support: [0.70, 0.74, 0.80],
    track_gear: [0.26, 0.62, 0.86],   track_tooth: [0.22, 0.25, 0.30]
  },
  {
    name: "Crimson Rescue",
    hull_primary: [0.80, 0.16, 0.17], hull_shade: [0.56, 0.09, 0.11],
    stripe_main: [0.96, 0.95, 0.90],  stripe_accent: [0.96, 0.76, 0.12],
    chassis_dark: [0.16, 0.17, 0.20], hazard_bright: [0.96, 0.78, 0.12],
    hazard_dark: [0.11, 0.12, 0.14],  glass_top: [0.30, 0.80, 0.88],
    glass_bot: [0.06, 0.18, 0.24],    glass_glint: [0.88, 0.98, 1.00],
    stencil_color: [0.16, 0.12, 0.14], propeller_blade: [0.96, 0.82, 0.18],
    drill_blade: [0.38, 0.40, 0.44],  drill_support: [0.64, 0.66, 0.70],
    track_gear: [0.82, 0.26, 0.24],   track_tooth: [0.20, 0.21, 0.24]
  }
];

function sdfRoundedBox(x, y, cx, cy, hx, hy, rad) {
  const dx = Math.abs(x - cx) - (hx - rad);
  const dy = Math.abs(y - cy) - (hy - rad);
  const outD = Math.hypot(Math.max(dx, 0), Math.max(dy, 0));
  const inD = Math.min(Math.max(dx, dy), 0);
  return outD + inD - rad;
}

const STENCIL_DG04 = {
  "D": [0x1C,0x12,0x11,0x11,0x11,0x12,0x1C],
  "G": [0x0E,0x11,0x10,0x17,0x11,0x11,0x0F],
  "-": [0x00,0x00,0x00,0x1F,0x00,0x00,0x00],
  "0": [0x0E,0x11,0x13,0x15,0x19,0x11,0x0E],
  "4": [0x02,0x06,0x0A,0x12,0x1F,0x02,0x02]
};

function generateSideLivery(pal, size, mirrorTextX) {
  const out = new Uint8Array(size * size * 4);
  const px = 1.0 / size;
  const rivets = [
    [0.10, 0.685], [0.30, 0.685], [0.50, 0.685], [0.70, 0.685], [0.90, 0.685],
    [0.10, 0.925], [0.30, 0.925], [0.50, 0.925], [0.70, 0.925], [0.90, 0.925],
    [0.40, 0.16],  [0.46, 0.16],  [0.40, 0.46],  [0.46, 0.46]
  ];
  const badge = "DG-04";
  for (let iy = 0; iy < size; iy++) {
    const v = (iy + 0.5) * px;
    for (let ix = 0; ix < size; ix++) {
      const u = (ix + 0.5) * px;
      let col = mix3(pal.hull_primary, pal.hull_shade, smoothStep(0.08, 0.65, v));
      if (v < 0.52) {
        const archR = Math.hypot(u - 0.5, v - 0.5);
        const seam = 1.0 - smoothStep(0.0, 0.008, Math.abs(archR - 0.455));
        col = mix3(col, pal.chassis_dark, seam * 0.55);
        const hi = 1.0 - smoothStep(0.0, 0.008, Math.abs(archR - 0.445));
        col = mix3(col, pal.stripe_main, hi * 0.22);
      }
      if (v > 0.06 && v < 0.52) {
        const vseam = 1.0 - smoothStep(0.0, 0.006, Math.abs(u - 0.43));
        col = mix3(col, pal.chassis_dark, vseam * 0.50);
      }
      if (v >= 0.50 && v <= 0.655) {
        if (v < 0.515 || v > 0.640) col = pal.chassis_dark;
        else if (v < 0.538) col = pal.stripe_accent;
        else col = pal.stripe_main;
      }
      if (v > 0.655) {
        const f = smoothStep(0.66, 0.98, v);
        col = mix3(v3Scale(pal.chassis_dark, 1.12), v3Scale(pal.chassis_dark, 0.78), f);
        const dHaz = sdfRoundedBox(u, v, 0.50, 0.805, 0.43, 0.065, 0.015);
        if (dHaz < 0.008) {
          if (dHaz > -0.006) {
            col = pal.hazard_dark;
          } else {
            const phase = ((u * 11.0 - v * 11.0) + 20.0) % 1.0;
            col = mix3(pal.hazard_bright, pal.hazard_dark, smoothStep(0.47, 0.53, phase));
          }
        }
      }
      for (let k = 0; k < 4; k++) {
        const ly = 0.305 + k * 0.038;
        if (sdfRoundedBox(u, v, 0.27, ly, 0.095, 0.010, 0.005) < 0.004) {
          col = (v > ly) ? mix3(pal.chassis_dark, pal.stripe_main, 0.25) : v3Scale(pal.chassis_dark, 0.45);
        }
      }
      const dWin = sdfRoundedBox(u, v, 0.64, 0.355, 0.145, 0.092, 0.038);
      if (dWin < 0.022) {
        if (dWin >= 0.0) {
          const bevel = smoothStep(0.022, 0.0, dWin);
          col = mix3(v3Scale(pal.chassis_dark, 0.65), v3Scale(pal.chassis_dark, 1.45), bevel * (v < 0.35 ? 1.0 : 0.45));
        } else {
          let glass = mix3(pal.glass_top, pal.glass_bot, clamp((v - 0.26) / 0.19, 0, 1));
          const g1 = 1.0 - smoothStep(0.012, 0.024, Math.abs((u - 0.58) + (v - 0.34) * 0.85));
          const g2 = 1.0 - smoothStep(0.006, 0.014, Math.abs((u - 0.67) + (v - 0.34) * 0.85));
          glass = mix3(glass, pal.glass_glint, Math.max(g1 * 0.48, g2 * 0.32));
          col = mix3(v3Scale(pal.chassis_dark, 0.3), glass, 1.0 - smoothStep(-0.018, 0.0, dWin));
        }
      }
      if (u >= 0.14 && u < 0.44 && v >= 0.550 && v < 0.625) {
        const localU = mirrorTextX ? (0.44 - u) / 0.30 : (u - 0.14) / 0.30;
        const localV = (v - 0.550) / 0.075;
        const cellF = localU * 5.0;
        const ci = clamp(Math.floor(cellF), 0, 4);
        const gx = Math.floor((cellF - ci) * 6.0);
        const gy = Math.floor(localV * 7.0);
        const glyph = STENCIL_DG04[badge[ci]];
        if (glyph && gx >= 0 && gx < 5 && gy >= 0 && gy < 7 && (glyph[gy] & (0x10 >> gx))) {
          col = pal.stencil_color;
        }
      }
      for (let k = 0; k < rivets.length; k++) {
        const rv = rivets[k];
        const rd = Math.hypot(u - rv[0], v - rv[1]);
        if (rd < 0.009) {
          col = (rd < 0.0055) ? mix3(pal.chassis_dark, pal.stripe_main, 0.55) : v3Scale(pal.chassis_dark, 0.45);
        }
      }
      const o = (iy * size + ix) * 4;
      out[o]     = Math.round(clamp(col[0], 0, 1) * 255);
      out[o + 1] = Math.round(clamp(col[1], 0, 1) * 255);
      out[o + 2] = Math.round(clamp(col[2], 0, 1) * 255);
      out[o + 3] = 255;
    }
  }
  return out;
}

function generateRoofLivery(pal, size) {
  const out = new Uint8Array(size * size * 4);
  const px = 1.0 / size;
  for (let iy = 0; iy < size; iy++) {
    const v = (iy + 0.5) * px;
    for (let ix = 0; ix < size; ix++) {
      const u = (ix + 0.5) * px;
      const archT = 1.0 - Math.abs(u - 0.5) * 2.0;
      let col = mix3(v3Scale(pal.hull_shade, 1.08), pal.hull_primary, smoothStep(0.0, 0.6, archT));
      const dc = Math.abs(v - 0.5);
      if (dc < 0.145) {
        if (dc > 0.132) col = pal.chassis_dark;
        else if (dc < 0.036) col = pal.stripe_accent;
        else if (dc < 0.046) col = pal.chassis_dark;
        else col = pal.stripe_main;
      }
      if (v < 0.04 || v > 0.96) col = mix3(col, pal.chassis_dark, 0.45);
      const s1 = 1.0 - smoothStep(0.0, 0.007, Math.abs(u - 0.24));
      const s2 = 1.0 - smoothStep(0.0, 0.007, Math.abs(u - 0.76));
      col = mix3(col, pal.chassis_dark, Math.max(s1, s2) * 0.55);
      const ru = u - 0.5, rv = v - 0.5;
      const rad = Math.hypot(ru, rv);
      if (rad < 0.125) {
        if (rad > 0.112) col = v3Scale(pal.chassis_dark, 0.55);
        else if (rad > 0.055) {
          col = mix3(v3Scale(pal.chassis_dark, 1.35), v3Scale(pal.chassis_dark, 0.85), (rad - 0.055) / 0.057);
          const ang = Math.atan2(rv, ru);
          const step = TWO_PI / 8.0;
          const nearest = Math.round(ang / step) * step;
          if (Math.hypot(ru - 0.085 * Math.cos(nearest), rv - 0.085 * Math.sin(nearest)) < 0.011) {
            col = mix3(pal.chassis_dark, pal.stripe_main, 0.65);
          }
        } else col = v3Scale(pal.chassis_dark, 0.40);
      }
      const o = (iy * size + ix) * 4;
      out[o]     = Math.round(clamp(col[0], 0, 1) * 255);
      out[o + 1] = Math.round(clamp(col[1], 0, 1) * 255);
      out[o + 2] = Math.round(clamp(col[2], 0, 1) * 255);
      out[o + 3] = 255;
    }
  }
  return out;
}

function generatePodLiveryTextures(index, size = 256) {
  const pal = POD_LIVERIES[((index | 0) % POD_LIVERIES.length + POD_LIVERIES.length) % POD_LIVERIES.length];
  return {
    pal,
    size,
    sidePos: generateSideLivery(pal, size, false),
    sideNeg: generateSideLivery(pal, size, true),
    roof:    generateRoofLivery(pal, size)
  };
}

// ============================================================================
// Block 4x4 Atlas (200x200 RGBA: 16 tiles of 50x50, instant fallback colors)
// ============================================================================
class BlockAtlas {
  constructor() {
    this.tileSize = 50;
    this.size = 200; // 4x4 tiles
    this.pixels = new Uint8Array(this.size * this.size * 4);
    this.canvas = (typeof document !== "undefined") ? document.createElement("canvas") : null;
    this.ctx = null;
    if (this.canvas) {
      this.canvas.width = this.size;
      this.canvas.height = this.size;
      this.ctx = this.canvas.getContext("2d");
    }
    this.version = 1;
    this.loadedCount = 0;
    this.fillFallbacks();
  }
  fillFallbacks() {
    for (let id = 0; id < 16; id++) {
      const def = BLOCK_DEFS[id + 1];
      const tx = (id & 3) * this.tileSize;
      const ty = (id >> 2) * this.tileSize;
      const r0 = def.color[0], g0 = def.color[1], b0 = def.color[2];
      for (let y = 0; y < this.tileSize; y++) {
        for (let x = 0; x < this.tileSize; x++) {
          const n = (((x * 37 + y * 17 + id * 53) & 31) - 16) * 0.8;
          const border = (x === 0 || y === 0 || x === 49 || y === 49) ? -22 : 0;
          const o = ((ty + y) * this.size + (tx + x)) * 4;
          this.pixels[o]     = clamp(Math.round(r0 + n + border), 0, 255);
          this.pixels[o + 1] = clamp(Math.round(g0 + n + border), 0, 255);
          this.pixels[o + 2] = clamp(Math.round(b0 + n + border), 0, 255);
          this.pixels[o + 3] = 255;
        }
      }
    }
    if (this.ctx) {
      const idata = new ImageData(new Uint8ClampedArray(this.pixels.buffer), this.size, this.size);
      this.ctx.putImageData(idata, 0, 0);
    }
  }
  setTileFromImage(tileId, img) {
    if (!this.ctx || tileId < 0 || tileId >= 16) return;
    const tx = (tileId & 3) * this.tileSize;
    const ty = (tileId >> 2) * this.tileSize;
    this.ctx.drawImage(img, tx, ty, this.tileSize, this.tileSize);
    this.loadedCount++;
    this.version++;
  }
}

// ============================================================================
// Throttled Multi-Host Asset Loader (GitHub Pages CDN + raw fallback)
// ============================================================================
class AssetLoader {
  constructor(baseUrls, maxConcurrent = 6) {
    this.baseUrls = baseUrls.map(u => u.endsWith("/") ? u : (u + "/"));
    this.maxConcurrent = maxConcurrent;
    this.active = 0;
    this.queue = [];
    this.totalJobs = 0;
    this.doneJobs = 0;
    this.failedJobs = 0;
  }
  progressText() {
    if (this.doneJobs >= this.totalJobs) return "";
    return `${this.doneJobs}/${this.totalJobs} assets`;
  }
  _enqueue(fn) {
    this.totalJobs++;
    return new Promise((resolve) => {
      this.queue.push({ fn, resolve });
      this._pump();
    });
  }
  _pump() {
    while (this.active < this.maxConcurrent && this.queue.length > 0) {
      const item = this.queue.shift();
      this.active++;
      Promise.resolve().then(item.fn).then(
        (res) => { this.active--; this.doneJobs++; item.resolve(res); this._pump(); },
        ()    => { this.active--; this.doneJobs++; this.failedJobs++; item.resolve(null); this._pump(); }
      );
    }
  }
  fetchText(relPath) {
    const delays = [300, 700, 1500, 3000];
    return this._enqueue(async () => {
      let lastErr = null;
      for (let attempt = 0; attempt <= delays.length; attempt++) {
        const base = this.baseUrls[attempt % this.baseUrls.length];
        try {
          const resp = await fetch(base + relPath, { mode: "cors" });
          if (!resp.ok) throw new Error(`HTTP ${resp.status}`);
          return await resp.text();
        } catch (err) {
          lastErr = err;
          if (attempt < delays.length) {
            await new Promise(r => setTimeout(r, delays[attempt]));
          }
        }
      }
      throw lastErr || new Error("Failed to fetch " + relPath);
    });
  }
  loadImage(relPath) {
    const delays = [300, 700, 1500, 3000];
    return this._enqueue(async () => {
      for (let attempt = 0; attempt <= delays.length; attempt++) {
        const base = this.baseUrls[attempt % this.baseUrls.length];
        try {
          const img = await new Promise((resolve, reject) => {
            const el = new Image();
            el.crossOrigin = "anonymous";
            el.onload = () => resolve(el);
            el.onerror = () => reject(new Error("img error"));
            el.src = base + relPath;
          });
          return img;
        } catch (_) {
          if (attempt < delays.length) {
            await new Promise(r => setTimeout(r, delays[attempt]));
          }
        }
      }
      throw new Error("Failed to load image " + relPath);
    });
  }
}
