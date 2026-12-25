#!/usr/bin/env node
// Compact deterministic zero-dependency C++23 & GLSL 4.30 -> JS / GLSL ES 3.00 / WGSL compiler.
// Generates web/src/00-generated-from-cpp.js directly from native engine sources.
"use strict";
const fs = require("fs"), path = require("path");
const WEB_DIR = path.resolve(__dirname, ".."), ROOT_DIR = path.resolve(WEB_DIR, "..");
const OUT_FILE = path.join(WEB_DIR, "src", "00-generated-from-cpp.js");
const read = rel => fs.readFileSync(path.join(ROOT_DIR, rel), "utf8").replace(/\r\n/g, "\n");

function stripComments(src) {
  let out = "", i = 0, n = src.length;
  while (i < n) {
    const c = src[i], nx = src[i + 1];
    if (c === "/" && nx === "/") { while (i < n && src[i] !== "\n") i++; }
    else if (c === "/" && nx === "*") { i += 2; while (i < n && !(src[i] === "*" && src[i + 1] === "/")) i++; i += 2; }
    else if (c === '"' || c === "'") {
      const q = c; out += c; i++;
      while (i < n) { out += src[i]; if (src[i] === "\\" && i + 1 < n) out += src[++i]; else if (src[i] === q) { i++; break; } i++; }
    } else { out += c; i++; }
  }
  return out;
}
function matchDelim(s, open, oc = "{", cc = "}") {
  let d = 0, i = open, n = s.length;
  while (i < n) {
    const c = s[i];
    if (c === '"' || c === "'") {
      const q = c; i++;
      while (i < n) { if (s[i] === "\\") i += 2; else if (s[i] === q) { i++; break; } else i++; }
      continue;
    }
    if (c === oc) d++;
    else if (c === cc && --d === 0) return i;
    i++;
  }
  throw new Error(`Unmatched ${oc} at ${open}`);
}
function extractBlock(src, sig, from = 0) {
  const start = src.indexOf(sig, from);
  if (start < 0) throw new Error("Missing anchor: " + sig);
  const open = src.indexOf("{", start + sig.length);
  const close = matchDelim(src, open, "{", "}");
  return { start, open, close, body: src.slice(open + 1, close) };
}
function splitTop(str, sep = ",") {
  const out = []; let d = 0, st = 0;
  for (let i = 0; i < str.length; i++) {
    const c = str[i];
    if (c === "(" || c === "[" || c === "{") d++;
    else if (c === ")" || c === "]" || c === "}") d--;
    else if (c === sep && d === 0) { out.push(str.slice(st, i)); st = i + 1; }
  }
  out.push(str.slice(st));
  return out;
}
function splitStmts(body) {
  const out = []; let cur = "", pd = 0, bd = 0;
  for (let i = 0; i < body.length; i++) {
    const c = body[i];
    if (c === "(") pd++; else if (c === ")") pd--;
    else if (c === "{") bd++;
    else if (c === "}") {
      bd--; cur += c;
      if (bd === 0 && pd === 0) { const t = cur.trim(); if (t) out.push(t); cur = ""; }
      continue;
    }
    if (c === ";" && pd === 0 && bd === 0) { const t = cur.trim(); if (t) out.push(t); cur = ""; }
    else cur += c;
  }
  if (cur.trim()) out.push(cur.trim());
  return out;
}
const stripNum = s => s
  .replace(/\b(0x[0-9a-fA-F]+)(?:ULL|UL|LL|U|L)\b/gi, "$1")
  .replace(/\b(\d+\.\d*(?:e[+-]?\d+)?|\.\d+(?:e[+-]?\d+)?|\d+e[+-]?\d+)[fF]\b/gi, "$1")
  .replace(/\b(\d+)(?:ULL|UL|LL|U|L)\b/gi, "$1");

function replaceCast(s, mode = "js") {
  let g = 0;
  while (s.includes("static_cast<") && g++ < 128) {
    const i = s.indexOf("static_cast<"), gt = s.indexOf(">", i + 12), op = s.indexOf("(", gt + 1);
    const cl = matchDelim(s, op, "(", ")"), ty = s.slice(i + 12, gt).trim(), inn = s.slice(op + 1, cl);
    const r = mode === "js"
      ? (ty === "uint32_t" ? `((${inn}) >>> 0)` : /^(int64_t|int32_t|int|size_t)$/.test(ty) ? `Math.trunc(${inn})` : `(${inn})`)
      : `(${inn})`;
    s = s.slice(0, i) + r + s.slice(cl + 1);
  }
  return s;
}
function evalConst(expr, env) {
  const js = stripNum(replaceCast(expr.trim()));
  const ks = Object.keys(env).sort((a, b) => b.length - a.length);
  return new Function(...ks, `return (${js});`)(...ks.map(k => env[k]));
}
function parseConsts(src, env = {}) {
  const out = { ...env }, re = /\bconstexpr\s+(?:double|float|int32_t|int64_t|int|size_t)\s+(k\w+)\s*=\s*([^;]+);/g;
  for (let m; (m = re.exec(stripComments(src)));) {
    if (!m[2].includes("{") && !m[2].includes("::")) out[m[1]] = evalConst(m[2], out);
  }
  return out;
}
function parseArray(src, name) {
  const m = stripComments(src).match(new RegExp(`constexpr\\s+std::array<[^>]+>\\s+${name}\\s*=\\s*\\{([^}]*)\\}\\s*;`));
  return m[1].split(",").map(x => Number(x.trim())).filter(v => !Number.isNaN(v));
}
function parsePodStats(src) {
  const out = {}, re = /\b(?:double|float|int32_t|int)\s+(\w+)\s*=\s*([^;]+);/g;
  for (let m; (m = re.exec(extractBlock(stripComments(src), "struct PodStats").body));) out[m[1]] = evalConst(m[2], out);
  return out;
}
function parseBlockEnum(src) {
  const map = {}; let nxt = 0;
  for (const raw of extractBlock(stripComments(src), "enum class BlockType").body.split(",")) {
    const t = raw.trim(); if (!t) continue;
    const p = t.split("="); if (p.length > 1) nxt = Number(p[1].trim());
    map[p[0].trim()] = nxt++;
  }
  return map;
}
function parseCatalog(src, be) {
  const out = [], re = /set\(\s*BlockType::(\w+)\s*,\s*"([^"]*)"\s*,\s*"([^"]*)"\s*,\s*([^,]+),\s*([^,]+),\s*(true|false)\s*,\s*(true|false)\s*\)\s*;/g;
  for (let m; (m = re.exec(extractBlock(stripComments(src), "BuildBlockCatalog()").body));) {
    out.push({ id: be[m[1]], name: m[2], file: m[3], hardness: +m[4], value: +m[5], solid: m[6] === "true", drillable: m[7] === "true" });
  }
  return out.sort((a, b) => a.id - b.id);
}
function parseSpecs(src, be) {
  const out = [], re = /\{\s*BlockType::(\w+)\s*,\s*([^,]+),\s*([^,]+),\s*([^}]+)\}/g;
  for (let m; (m = re.exec(extractBlock(stripComments(src), "static constexpr DistSpec kSpecs[] =").body));) {
    out.push({ type: be[m[1]], avg: +m[2], std_dev: +m[3], ratio: +m[4] });
  }
  return out;
}
function parseLiveries(src) {
  const fields = ["hull_primary","hull_shade","stripe_main","stripe_accent","chassis_dark","hazard_bright","hazard_dark","glass_top","glass_bot","glass_glint","stencil_color","propeller_blade","drill_blade","drill_support","track_gear","track_tooth"];
  const body = extractBlock(stripComments(src), "static constexpr LiveryPalette kPalettes[3] =").body;
  const out = []; let p = 0;
  while (p < body.length) {
    const o = body.indexOf("{", p); if (o < 0) break;
    const c = matchDelim(body, o), e = body.slice(o + 1, c); p = c + 1;
    const nm = e.match(/"([^"]+)"/); if (!nm) continue;
    const obj = { name: nm[1] }, vr = /Vec3f\(\s*([^,]+),\s*([^,]+),\s*([^)]+)\)/g;
    for (let i = 0, vm; (vm = vr.exec(e)); i++) obj[fields[i]] = [parseFloat(vm[1]), parseFloat(vm[2]), parseFloat(vm[3])];
    out.push(obj);
  }
  return out;
}
function parseSkyKeys(src) {
  const clean = stripComments(src);
  const tuples = txt => {
    const r = []; let p = 0;
    while (p < txt.length) {
      const o = txt.indexOf("{", p); if (o < 0) break;
      const c = matchDelim(txt, o);
      r.push(txt.slice(o + 1, c).split(",").map(s => parseFloat(s.trim()))); p = c + 1;
    }
    return r;
  };
  const nt = tuples(extractBlock(clean, "const Key kNight").body);
  const kN = { zenith: nt[0], horizon: nt[1], sun_direct: nt[2], sun_tint: nt[3], ambient: nt[4], cloud: nt[5] };
  const kb = extractBlock(clean, "static const Key keys[] =").body, keys = [{ h: 0, ...kN }];
  for (let p = 0; p < kb.length;) {
    const o = kb.indexOf("{", p); if (o < 0) break;
    const c = matchDelim(kb, o), inner = kb.slice(o + 1, c).trim(); p = c + 1;
    const hm = inner.match(/^([0-9.]+)[fF]?\s*,/); if (!hm) continue;
    const ts = inner.includes("kNight.zenith") ? nt : tuples(inner);
    keys.push({ h: +hm[1], zenith: ts[0], horizon: ts[1], sun_direct: ts[2], sun_tint: ts[3], ambient: ts[4], cloud: ts[5] });
  }
  return keys;
}

// ============================================================================
// Compact C++ -> JS Transpiler (scalar, u32, Vec2/3/4 value semantics, albedo)
// ============================================================================
function replaceCall(s, name, fn) {
  let g = 0, pos = 0;
  while (g++ < 256) {
    const idx = s.indexOf(name + "(", pos); if (idx < 0) break;
    if (idx > 0 && /[A-Za-z0-9_]/.test(s[idx - 1])) { pos = idx + 1; continue; }
    const op = idx + name.length, cl = matchDelim(s, op, "(", ")");
    const args = splitTop(s.slice(op + 1, cl)).map(a => a.trim()).filter(a => a.length > 0);
    const repl = fn(args);
    s = s.slice(0, idx) + repl + s.slice(cl + 1);
    pos = idx + (repl.includes(name + "(") ? name.length + 1 : 0);
  }
  return s;
}
function mapStd(s, opts = {}) {
  s = stripNum(replaceCast(s));
  for (const [k, v] of Object.entries(opts.members || {})) s = s.replace(new RegExp(`\\b${k}\\b`, "g"), v);
  s = s.replace(/\bstd::(floor|abs|sin|cos|sqrt|exp|pow|min|max|round|atan2|asin|acos)\b/g, "Math.$1")
       .replace(/\bstd::fmod\b/g, "cppFmod").replace(/\bstd::clamp\b/g, "cppClamp")
       .replace(/\b(?:SmoothStepD|SmoothStep)\b/g, "cppSmoothStep").replace(/\bSaturate\b/g, "cppSaturate")
       .replace(/\bClamp\b/g, "cppClamp").replace(/\bTerrainGaussD\b/g, "cppTerrainGaussD")
       .replace(/\bHash2DCoord\b/g, "cppHash2DCoord").replace(/\bSafeNormalize\b/g, "cppVNorm");
  for (const [k, v] of Object.entries(opts.fnMap || {})) s = s.replace(new RegExp(`\\b${k}\\b`, "g"), v);
  s = replaceCall(s, "Vec2d", a => a.length === 1 ? `[${a[0]},${a[0]}]` : `[${a.join(",")}]`);
  s = replaceCall(s, "Vec3f", a => a.length === 1 ? `[${a[0]},${a[0]},${a[0]}]` : `[${a.join(",")}]`);
  s = replaceCall(s, "Vec3d", a => a.length === 1 ? `[${a[0]},${a[0]},${a[0]}]` : `[${a.join(",")}]`);
  s = replaceCall(s, "Vec4f", a => a.length === 1 ? `[${a[0]},${a[0]},${a[0]},${a[0]}]` : `[${a.join(",")}]`);
  return s;
}
function transpileAlbedo(cppBlock, isShelf) {
  const out = [], vecVars = new Set(["albedo", "g"]), opts = {
    fnMap: { Fbm2D: "cppFlmFbm2D", Noise2D: "cppFlmNoise2D" },
    members: { surface_y_: "surface_y", slab_back_z_: "slab_back_z", ground_far_z_: "ground_far_z" }
  };
  for (const st of splitStmts(cppBlock)) {
    if (!isShelf && /^const (?:double fx|int i0|float tx|float h[01c]|Vec3f&? n)/.test(st)) continue;
    if (st.startsWith("if (alt_sea <")) {
      const o = st.indexOf("{"), c = matchDelim(st, o);
      out.push(`if (${mapStd(st.slice(st.indexOf("(") + 1, o - 2), opts)}) { ${transpileAlbedo(st.slice(o + 1, c), isShelf).join(" ")} }`);
      continue;
    }
    let m;
    const rhsFix = r => replaceCall(
      mapStd(r, opts).replace(/\[([^\[\]]+)\]\s*\*\s*\(([^()]+(?:\([^()]*\)[^()]*)*)\)/g, (_, a, b) => `cppScale3([${a}],${b})`),
      "Mix", a => `cppMix3(${a.join(",")})`
    );
    if ((m = st.match(/^(const\s+)?Vec3f\s+(\w+)\s*=\s*([\s\S]+)$/))) {
      vecVars.add(m[2]); out.push(`${m[1] ? "const " : "let "}${m[2]} = ${rhsFix(m[3])};`);
    } else if ((m = st.match(/^const\s+(?:float|double)\s+(\w+)\s*=\s*([\s\S]+)$/))) {
      out.push(`const ${m[1]} = ${mapStd(m[2], opts).replace(/\bn\.y\b/g, "ny")};`);
    } else if ((m = st.match(/^(\w+)\s*=\s*([\s\S]+)$/))) {
      const rhs = rhsFix(m[2]);
      out.push(rhs.startsWith(`cppMix3(${m[1]},`) ? `cppMix3In(${rhs.slice(8)};` : `${vecVars.has(m[1]) ? "" : "let "}${m[1]} = ${rhs};`);
    } else if ((m = st.match(/^(\w+)\s*\*=\s*([\s\S]+)$/))) {
      out.push(`{ const _s = ${mapStd(m[2], opts)}; ${m[1]}[0]*=_s; ${m[1]}[1]*=_s; ${m[1]}[2]*=_s; }`);
    } else throw new Error("Unsupported albedo stmt: " + st);
  }
  return out;
}
function transpileTerrainHeight(skyCpp) {
  let b = extractBlock(stripComments(skyCpp), "float EvalTerrainHeightRaw(").body
    .replace(/auto\s+eval_belt\s*=\s*\[&\]\(([\s\S]*?)\)\s*\{/, (_, p) => `function eval_belt(${p.split(",").map(x => x.trim().split(/\s+/).pop()).join(",")}) {`)
    .replace(/\n(\s*)\};\s*\n/, "\n$1}\n")
    .replace(/\bconst\s+(?:double|float|int64_t|int32_t|int|uint64_t|uint32_t)\s+/g, "const ")
    .replace(/\b(?:double|float|int64_t|int32_t|int|uint64_t|uint32_t)\s+(?=[A-Za-z_])/g, "let ")
    .replace(/const eff_seed = [^;]+;|const s_lo = [^;]+;|const s_hi = [^;]+;/g, "")
    .replace(/const sea_y = surface_y \+ static_cast<double>\(kSeaLevelOffset\);/, "const sea_y = surface_y + CPP_SKY_CONSTANTS.kSeaLevelOffset;");
  b = mapStd(b, { fnMap: { Fbm2D: "cppSkyFbm2D", Ridge2D: "cppSkyRidge2D" } })
    .replace(/\bsalt_base\s*\+\s*(\d+)\b/g, "(($1+salt_base)>>>0)");
  return `function cppEvalTerrainHeightRaw(surface_y,ground_far_z,s_lo,s_hi,x,z){${b}}`;
}
function transpileVec2Ops(cpp) {
  // Rewrite C++ Vec2d expressions cleanly via tiny inline helpers (_v2a/_v2s/_v2m/_v2d)
  return mapStd(cpp)
    .replace(/\bDot\(/g, "cppV2Dot(")
    .replace(/\bLengthSq2\(/g, "cppV2LenSq(")
    .replace(/\.x\b/g, "[0]").replace(/\.y\b/g, "[1]");
}
function stripStruct(src, name) {
  const marker = `struct ${name}`;
  let p = 0;
  while ((p = src.indexOf(marker, p)) >= 0) {
    const o = src.indexOf("{", p + marker.length);
    if (o < 0) break;
    const cl = matchDelim(src, o, "{", "}");
    const semi = src.indexOf(";", cl + 1);
    src = src.slice(0, p) + src.slice(semi >= 0 ? semi + 1 : cl + 1);
  }
  return src;
}
function transpileCollisionCpp(colCpp) {
  const clean = stripComments(colCpp);
  const toJs = (body, sigName, params) => {
    let b = stripStruct(body, "Candidate")
      .replace(/auto\s+(\w+)\s*=\s*\[&\]\(([\s\S]*?)\)\s*(?:->\s*\w+\s*)?\{/g, (_, nm, ps) =>
        `function ${nm}(${ps.split(",").filter(x => x.trim()).map(x => x.trim().split(/\s+/).pop()).join(",")}) {`)
      .replace(/\n(\s*)\};/g, "\n$1}")
      .replace(/\bconst\s+Vec2d\s+(\w+)\(([^;]+)\);/g, "const $1 = [$2];")
      .replace(/\bVec2d\s+(\w+)\(([^;]+)\);/g, "let $1 = [$2];")
      .replace(/\bconst\s+Vec2d\s+(\w+)\[4\]\s*=\s*\{([\s\S]*?)\};?/g, (_, nm, inn) => `const ${nm} = [${inn}];`)
      .replace(/\bVec2d\s+(\w+)\[2\];/g, "const $1 = [[0,0],[0,0]];")
      .replace(/\bCandidate\s+cands\[10\];/g, "const cands = [];")
      .replace(/\bconst\s+Vec2d\s+axes\[4\]\s*=\s*\{([\s\S]*?)\};?/g, "const axes = [$1];")
      .replace(/\bconst\s+Candidate&\s+(\w+)\s*=\s*([^;]+);/g, "const $1 = $2;")
      .replace(/\bconst\s+(?:Vec2d|double|int|bool|unsigned int)\s*&\s*/g, "const ")
      .replace(/\bconst\s+(?:Vec2d|double|int|bool|unsigned int)\s+/g, "const ")
      .replace(/\bconstexpr\s+double\s+/g, "const ")
      .replace(/\b(?:Vec2d|double|int|bool|unsigned int)\s+(?=[A-Za-z_])/g, "let ")
      .replace(/\bdouble\s+(\w+)\[4\]\{\};/g, "const $1 = [0,0,0,0];")
      .replace(/\bbool\s+(\w+)\[4\]\{\};/g, "const $1 = [false,false,false,false];")
      .replace(/\bCandidate\s*\{\s*([^}]+)\}/g, (_, a) => { const f = splitTop(a).map(x => x.trim()); return `{normal:${f[0]},overlap:${f[1]},axis_kind:${f[2]},blocked:${f[3]}}`; })
      .replace(/\bcands\[cand_count\+\+\]\s*=\s*/g, "cands[cand_count++] = ")
      .replace(/\bfor\s*\(\s*const\s+(\w+)\s*:\s*(\w+)\s*\)/g, "for (const $1 of $2)")
      .replace(/\bfor\s*\(\s*const\s+pt\s*:\s*(\w+)\s*\)/g, "for (const pt of $1)")
      .replace(/\bDBL_MAX\b/g, "1e308")
      .replace(/\b(\w+)\s*\[([01])\]\s*=/g, "$1[$2] =")
      .replace(/\b(\w+)\s*=\s*(\w+)\.normal\b/g, "$1 = $2.normal");
    b = transpileVec2Ops(b);
    // Vec2d operator rewrites (only the exact expressions used in collision2d.cpp)
    b = b.replace(/out_contact\.normal\s*=\s*diff\s*\/\s*dist;/g, "out_contact.normal = [diff[0]/dist, diff[1]/dist];")
         .replace(/const diff = (\w+) - closest;/g, "const diff = [$1[0]-closest[0], $1[1]-closest[1]];")
         .replace(/const box_center = \(box_min \+ box_max\) \* 0\.5;/g, "const box_center = [(box_min[0]+box_max[0])*0.5,(box_min[1]+box_max[1])*0.5];")
         .replace(/const box_half = \(box_max - box_min\) \* 0\.5;/g, "const box_half = [(box_max[0]-box_min[0])*0.5,(box_max[1]-box_min[1])*0.5];")
         .replace(/const delta = obb_center - box_center;/g, "const delta = [obb_center[0]-box_center[0], obb_center[1]-box_center[1]];")
         .replace(/const n = a \* sign;/g, "const n = [a[0]*sign, a[1]*sign];")
         .replace(/const d = -n;/g, "const d = [-n[0], -n[1]];")
         .replace(/const a = diff \/ Math\.sqrt\(dist_sq\);/g, "const _il=1/Math.sqrt(dist_sq), a=[diff[0]*_il,diff[1]*_il];")
         .replace(/([a-z_]\w*)\s*([+-])\s*u\s*\*\s*([\w.\[\]]+)\s*([+-])\s*v\s*\*\s*([\w.\[\]]+)/g, (_, c, s1, rx, s2, ry) =>
           `[${c}[0]${s1}u[0]*${rx}${s2}v[0]*${ry},${c}[1]${s1}u[1]*${rx}${s2}v[1]*${ry}]`)
         .replace(/([a-z_]\w*)\s*([+-])\s*u\s*\*\s*([\w.\[\]]+)/g, (_, c, s1, rx) => `[${c}[0]${s1}u[0]*${rx},${c}[1]${s1}u[1]*${rx}]`)
         .replace(/([a-z_]\w*)\s*([+-])\s*v\s*\*\s*([\w.\[\]]+)/g, (_, c, s1, ry) => `[${c}[0]${s1}v[0]*${ry},${c}[1]${s1}v[1]*${ry}]`)
         .replace(/body_center \+ d \* radius/g, "[body_center[0]+d[0]*radius,body_center[1]+d[1]*radius]")
         .replace(/body_center \+ tan_dir \* t_mid \+ n \* n_off/g, "[body_center[0]+tan_dir[0]*t_mid+n[0]*n_off,body_center[1]+tan_dir[1]*t_mid+n[1]*n_off]")
         .replace(/deepest\[(\d+)\] - body_center/g, "[deepest[$1][0]-body_center[0],deepest[$1][1]-body_center[1]]")
         .replace(/deepest\[(\d+)\] - obb_center/g, "[deepest[$1][0]-obb_center[0],deepest[$1][1]-obb_center[1]]")
         .replace(/-a(?=[\s,)])/g, "[-a[0],-a[1]]")
         .replace(/\b(let contact_pt = )deepest\[0\];/g, "$1deepest[0].slice();");
    return `function ${sigName}(${params}){${b}}`;
  };
  return [
    toJs(extractBlock(clean, "bool IntersectCircleAabb(").body, "cppIntersectCircleAabb", "center,radius,box_min,box_max,out_contact"),
    toJs(extractBlock(clean, "bool IntersectRoundedTopBodyAabb(").body, "cppIntersectRoundedTopBodyAabb", "body_center,radius,body_theta,box_min,box_max,out_contact,blocked_face_mask=0")
  ].join("\n");
}
function transpileLiveryCpp(livCpp) {
  const clean = stripComments(livCpp);
  const sdf = extractBlock(clean, "float SdfRoundedBox(").body.replace(/\bconst float\s+/g, "const ");
  const glyph = extractBlock(clean, "bool SampleStencilGlyph(").body
    .replace(/static constexpr std::array<uint8_t, 7> (\w+) = \{([^}]+)\};/g, "const $1=[$2];")
    .replace(/const std::array<uint8_t, 7>\* g = nullptr;/g, "let g=null;")
    .replace(/g = &(\w+);/g, "g=$1;").replace(/\(\*g\)\[([^\]]+)\]/g, "g[$1]");
  const fixCol = body => {
    let b = body
      .replace(/std::vector<Vec4f> pixels\([^;]+;/, "const pixels = new Uint8Array(size * size * 4);")
      .replace(/const Vec2f rivets\[\] = \{([\s\S]*?)\};/g, (_, inn) => `const rivets = [${inn.replace(/\{([^}]+)\}/g, "[$1]")}];`)
      .replace(/for\s*\(\s*const Vec2f& rv : rivets\s*\)/g, "for (const rv of rivets)")
      .replace(/static constexpr const char kBadge\[6\] = "DG-04";/g, 'const kBadge = "DG-04";')
      .replace(/const float step = [^;]+;/, "const step = CPP_CONST.kTwoPi / 8.0;")
      .replace(/\bconst\s+(?:float|int|bool)\s+/g, "const ")
      .replace(/\b(?:float|int|bool)\s+(?=[A-Za-z_])/g, "let ")
      .replace(/\b(?:Vec3f)\s+(\w+)\s*=\s*([^;]+);/g, "let $1 = $2;")
      .replace(/\bpixels\[[^\]]+\]\s*=\s*Vec4f\(col\.x,\s*col\.y,\s*col\.z,\s*1\.0f\);/g,
        "{ const _o=(iy*size+ix)*4; pixels[_o]=Math.round(cppClamp(col[0],0,1)*255); pixels[_o+1]=Math.round(cppClamp(col[1],0,1)*255); pixels[_o+2]=Math.round(cppClamp(col[2],0,1)*255); pixels[_o+3]=255; }")
      .replace(/\bMix3\(/g, "cppMix3(").replace(/\bSdfRoundedBox\(/g, "cppSdfRoundedBox(").replace(/\bSampleStencilGlyph\(/g, "cppSampleStencilGlyph(")
      .replace(/pal\.(\w+)\s*\*\s*([0-9.]+f?)/g, (_, k, s) => `cppScale3(pal.${k},${parseFloat(s)})`)
      .replace(/rv\.x/g, "rv[0]").replace(/rv\.y/g, "rv[1]");
    return mapStd(b);
  };
  return [
    `function cppSdfRoundedBox(x,y,cx,cy,hx,hy,rad){${mapStd(sdf)}}`,
    `function cppSampleStencilGlyph(ch,gx,gy){${stripNum(replaceCast(glyph))}}`,
    `function cppGenerateSideLiveryTexture(pal,size,mirror_text_x){${fixCol(extractBlock(clean, "GenerateSideLiveryTexture(").body)}}`,
    `function cppGenerateRoofLiveryTexture(pal,size){${fixCol(extractBlock(clean, "GenerateRoofLiveryTexture(").body)}}`
  ].join("\n");
}
function transpileSkyControllers(skyCpp) {
  const clean = stripComments(skyCpp);
  const fix = (body, extra = {}) => {
    let b = body
      .replace(/struct Key[\s\S]*?static const Key keys\[\][\s\S]*?constexpr size_t kKeyCount = [^;]+;/, "const keys = CPP_SKY_KEYS; const kKeyCount = keys.length;")
      .replace(/constexpr float kEarthInGpuUnits = [^;]+;/, "const kEarthInGpuUnits = (CPP_SKY_CONSTANTS.kOceanCylinderRadius / CPP_SKY_CONSTANTS.kSunRadiusMeters) * CPP_SKY_CONSTANTS.kSunGpuRadius;")
      .replace(/constexpr float kPi = [^;]+;/, "const kPi = CPP_CONST.kPi;")
      .replace(/auto\s+(\w+)\s*=\s*\[&\]\(([\s\S]*?)\)\s*(?:->\s*\w+\s*)?\{/g, (_, nm, ps) =>
        `function ${nm}(${ps.split(",").filter(x => x.trim()).map(x => x.trim().split(/\s+/).pop()).join(",")}) {`)
      .replace(/\n(\s*)\};/g, "\n$1}")
      .replace(/\bconst\s+(?:bool|float|int|uint32_t|size_t|Vec3f|Vec3d|Key&)\s+/g, "const ")
      .replace(/\b(?:bool|float|int|uint32_t|size_t)\s+(?=[A-Za-z_])/g, "let ")
      .replace(/\bCuteSunMode::(\w+)/g, (_, m) => ({ IdleSmile:0,CuriousTilt:1,PlayfulWink:2,HappySquint:3,LookAround:4,SurprisedOoh:5,Wince:6,Sleepy:7 }[m]))
      .replace(/\bSkyEventKind::(\w+)/g, (_, m) => ({ None:0,Rocket:1,Fireworks:2,Meteor:3 }[m]))
      .replace(/\bstd::size_t\b/g, "let")
      .replace(/\brng_state\s*=\s*Pcg\(\(?\s*rng_state\s*\+\s*0x9E3779B9u?\)?\)/g, "rng.v = cppSkyPcg((rng.v + 0x9E3779B9) >>> 0)")
      .replace(/\bTriggerSkyEvent\(([^,]+),([^,]+),([^,]+),([^,]+),\s*rng_state\s*,/g, "cppTriggerSkyEvent($1,$2,$3,$4,rng,")
      .replace(/\brng_state\b/g, "rng.v")
      .replace(/\bout_just_happened\b/g, "out_fired.v")
      .replace(/\*out_target_pos\s*=/g, "out_target_pos.v =")
      .replace(/Vec3d\(in\.pod_pos\)\s*\+\s*Vec3d\(0\.0,\s*0\.0,\s*47\.434\)/g, "[in.pod_pos[0],in.pod_pos[1],in.pod_pos[2]+47.434]")
      .replace(/Vec3d\(in\.(cam_pos|pod_pos|sky_event_pos)\)/g, "in.$1")
      .replace(/Mix\(([^,]+),\s*([^,]+),\s*([^)]+)\)/g, (m, a, c, t) => /^(a\.|k)/.test(a.trim()) ? `cppMix3(${a},${c},${t})` : `(${a}+(${c}-${a})*${t})`)
      .replace(/\bLength\(/g, "cppV3Len(")
      .replace(/\.x\b/g, "[0]").replace(/\.y\b/g, "[1]").replace(/\.z\b/g, "[2]").replace(/\.w\b/g, "[3]")
      .replace(/const head = ev\.start_pos \+ \(ev\.end_pos - ev\.start_pos\) \* u;/,
        "const head = [ev.start_pos[0]+dx*u, ev.start_pos[1]+dy*u, ev.start_pos[2]+(ev.end_pos[2]-ev.start_pos[2])*u];")
      .replace(/const sun_cyl = EvalSunCylinderUnit\(hours\);/, "const sun_cyl = cppEvalSunCylinderUnit(hours);")
      .replace(/(?<!\.)\b(kSunOrbitInGpuUnits|kSunGpuRadius|kSunLookMaxYawRad|kSunLookMinPitchRad|kSunLookMaxPitchRad)\b/g, "CPP_SKY_CONSTANTS.$1")
      .replace(/ComputeVirtualSunPosition\(/g, "cppComputeVirtualSunPosition(")
      .replace(/\(void\)0;/g, "");
    b = mapStd(b, extra);
    // Post-mapStd Vec3 scalar multiplies & field cleanup
    b = b.replace(/s\.sun_color\s*=\s*cppMix3\(([^)]+)\)\s*\*\s*([^;]+);/, "s.sun_color = cppScale3(cppMix3($1), $2);")
         .replace(/s\.moon_color\s*=\s*\[([^\]]+)\]\s*\*\s*([^;]+);/, "s.moon_color = cppScale3([$1], $2);")
         .replace(/\(ev\.end_pos\[([012])\] - ev\.start_pos\[\1\]\)/g, "(ev.end_pos[$1]-ev.start_pos[$1])")
         .replace(/kNight\./g, "keys[0].")
         .replace(/const to_tgt = cppVNorm\(target_d - sun_eff,/g, "const to_tgt = cppVNorm([target_d[0]-sun_eff[0],target_d[1]-sun_eff[1],target_d[2]-sun_eff[2]],")
         .replace(/\bcppMix3\(ctrl\.(\w+),\s*([^,]+),\s*([^)]+)\)/g, "(ctrl.$1+($2-ctrl.$1)*$3)");
    return b;
  };
  const ex = sig => extractBlock(clean, sig).body;
  return [
    `function cppSkySurfaceFactor(s,p){${fix(ex("float SurfaceFactor("))}}`,
    `function cppUpdateTimeOfDay(s,hours){${fix(ex("void UpdateTimeOfDay("))}}`,
    `function cppTriggerSkyEvent(ev,kind,surface_y,sun_x,rng,anchor_x=0){${fix(ex("void TriggerSkyEvent("))}}`,
    `function cppUpdateSkyEvent(ev,dt,surface_y,sun_x,rng,out_fired,anchor_x=0){${fix(ex("void UpdateSkyEvent("))}}`,
    `function cppSyncSkyEventToSky(ev,s,out_target_pos){${fix(ex("void SyncSkyEventToSky("))}}`,
    `function cppUpdateCuteSun(ctrl,dt,inp,rng){${fix(ex("void UpdateCuteSun(")).replace(/\bin\./g, "inp.")}}`,
    `function cppApplyCuteSunPreset(s,preset_id){${fix(ex("void ApplyCuteSunPreset("))}}`
  ].join("\n");
}

// ============================================================================
// GLSL 4.30 -> GLSL ES 3.00 and WGSL Sky Shader Compilers
// ============================================================================
function extractSkyGlsl(compGlsl) {
  const s0 = compGlsl.indexOf("uint SkyPcg(in uint v)");
  const eHdr = compGlsl.indexOf("vec3 SkyBackdrop(in vec3 o, in vec3 d)", s0);
  if (s0 < 0 || eHdr < 0) throw new Error("Missing SkyPcg..SkyBackdrop in shaders/raytrace.comp");
  const end = matchDelim(compGlsl, compGlsl.indexOf("{", eHdr));
  return compGlsl.slice(s0, end + 1).split("\n").map(l => {
    const i = l.indexOf("//"); return (i >= 0 ? l.slice(0, i) : l).trimEnd();
  }).filter(l => l.trim().length > 0).join("\n");
}
function toGlslEs3(raw) {
  return raw.replace(/\b(\d+\.\d*(?:e[+-]?\d+)?|\.\d+(?:e[+-]?\d+)?|\d+e[+-]?\d+)[fF]\b/gi, "$1")
    .replace(/\bFLT_MAX\b/g, "MISS_T")
    .replace(/for\s*\(\s*int\s+o\s*=\s*0\s*;\s*o\s*<\s*octaves\s*;\s*\+\+o\s*\)\s*\{/g,
      "for (int o = 0; o < 6; ++o) {\n\t\tif (o >= octaves) break;");
}
function glslTypeToWgsl(t) {
  return { uint:"u32", int:"i32", float:"f32", bool:"bool", vec2:"vec2<f32>", vec3:"vec3<f32>", vec4:"vec4<f32>", ivec3:"vec3<i32>", void:"void" }[t] || t;
}
function rewriteTernary(s) {
  // Scan for top-level '?' ':' inside parens/assignments and emit select(falseV, trueV, cond)
  let g = 0;
  while (s.includes("?") && g++ < 64) {
    const q = s.indexOf("?");
    // Find matching ':' at paren depth 0 after q
    let d = 0, col = -1;
    for (let i = q + 1; i < s.length; i++) {
      const c = s[i];
      if (c === "(") d++; else if (c === ")") d--;
      else if (c === "?" && d === 0) d++; // nested ternary
      else if (c === ":" && d === 0) { col = i; break; }
      else if (c === ":" && d > 0) d--;
    }
    if (col < 0) break;
    // Find start of cond (back to '(' or '=' or ',' or ';' at depth 0)
    d = 0; let st = 0;
    for (let i = q - 1; i >= 0; i--) {
      const c = s[i];
      if (c === ")") d++; else if (c === "(") { if (d === 0) { st = i + 1; break; } d--; }
      else if (d === 0 && (c === "=" || c === "," || c === ";")) { st = i + 1; break; }
    }
    // Find end of falseExpr (forward to ')' or ',' or ';' at depth 0)
    d = 0; let en = s.length;
    for (let i = col + 1; i < s.length; i++) {
      const c = s[i];
      if (c === "(") d++; else if (c === ")") { if (d === 0) { en = i; break; } d--; }
      else if (d === 0 && (c === "," || c === ";")) { en = i; break; }
    }
    const cond = s.slice(st, q).trim();
    const tVal = rewriteTernary(s.slice(q + 1, col).trim());
    const fVal = rewriteTernary(s.slice(col + 1, en).trim());
    s = s.slice(0, st) + `select(${fVal}, ${tVal}, ${cond})` + s.slice(en);
  }
  return s;
}
function joinWgslStmts(body) {
  const out = [];
  let buf = "", pd = 0;
  for (const rawL of body.split("\n")) {
    const l = rawL.trim();
    if (!l) continue;
    buf = buf ? (buf + " " + l) : l;
    for (const ch of l) { if (ch === "(") pd++; else if (ch === ")") pd--; }
    const last = l[l.length - 1];
    if (pd <= 0 && (last === ";" || last === "{" || last === "}")) { out.push(buf); buf = ""; pd = 0; }
  }
  if (buf) out.push(buf);
  return out;
}
function toWgsl(raw) {
  const es3 = raw.replace(/\b(\d+\.\d*(?:e[+-]?\d+)?|\.\d+(?:e[+-]?\d+)?|\d+e[+-]?\d+)[fF]\b/gi, "$1")
                 .replace(/\bFLT_MAX\b/g, "MISS_T");
  // Map GLSL uniforms to WebGPU struct Uniforms fields
  let s = es3
    .replace(/\bu_sky_enabled\s*==\s*0\b/g, "(u.sun_dir.w <= 0.5)")
    .replace(/\bu_sky_enabled\s*!=\s*0\b/g, "(u.sun_dir.w > 0.5)")
    .replace(/\bu_sky_(sun_dir|sun_color|sun_tint|moon_dir|moon_color|ambient|zenith|horizon|cloud_color)\b(?!\.)/g, "u.$1.xyz")
    .replace(/\bu_sky_(sun_dir|sun_color|sun_tint|moon_dir|moon_color|ambient|zenith|horizon|cloud_color)\b(?=\.)/g, "u.$1")
    .replace(/\bu_sky_(params|geom|event_a|event_b)\b/g, "u.sky_$1")
    .replace(/\bu_sky_(sun_sphere|sun_pose|sun_eyes|sun_face)\b/g, "u.$1")
    .replace(/\batan\(/g, "atan2(")
    .replace(/\bconst\s+float\s+(SKY_\w+)\s*=\s*([^;]+);/g, "const $1: f32 = $2;");

  // Parse and rewrite each top-level function cleanly
  const out = [], ptrFns = new Map();
  let pos = 0;
  while (pos < s.length) {
    while (pos < s.length && /\s/.test(s[pos])) pos++;
    if (pos >= s.length) break;
    if (s.startsWith("const SKY_", pos)) {
      const semi = s.indexOf(";", pos); out.push(s.slice(pos, semi + 1)); pos = semi + 1; continue;
    }
    const open = s.indexOf("{", pos); if (open < 0) break;
    const hdr = s.slice(pos, open).trim();
    const close = matchDelim(s, open);
    const bodyRaw = s.slice(open + 1, close);
    pos = close + 1;

    const hm = hdr.match(/^(\w+)\s+(\w+)\s*\(([\s\S]*)\)$/);
    if (!hm) { throw new Error("Cannot parse GLSL function header: " + hdr); }
    const [, retT, fnName, rawParams] = hm;
    const outPtrParams = [], valParams = [], ptrFlags = [];
    const wgslParams = rawParams.split(",").map(p => p.trim()).filter(Boolean).map(p => {
      const pm = p.match(/^(?:(in|out|inout)\s+)?(\w+)\s+(\w+)$/);
      const qual = pm[1] || "in", ty = glslTypeToWgsl(pm[2]), nm = pm[3];
      const isPtr = qual === "out" || qual === "inout";
      ptrFlags.push(isPtr);
      if (isPtr) { outPtrParams.push(nm); return `${nm}: ptr<function, ${ty}>`; }
      valParams.push(nm);
      return `${nm}: ${ty}`;
    });
    if (ptrFlags.some(Boolean)) ptrFns.set(fnName, ptrFlags);

    // Shadow any value parameter mutated inside the body (WGSL params are immutable)
    const shadows = valParams.filter(vp => new RegExp(`(?<![=!<>])\\b${vp}\\s*(?:=(?!=)|\\+=|-=|\\*=|/=)`).test(bodyRaw));
    let body = bodyRaw;
    for (const vp of shadows) {
      body = body.replace(new RegExp(`\\b${vp}\\b`, "g"), `${vp}_l`);
    }
    // Rewrite multi-line logical statements, multi-declarator lines & types inside body
    const lines = joinWgslStmts(body).map(l => {
      if (l.startsWith("for (int o = 0; o < octaves; ++o)")) {
        return "for (var o: i32 = 0; o < 6; o++) {\nif (o >= octaves) { break; }";
      }
      l = l.replace(/^for\s*\(\s*int\s+(\w+)\s*=\s*([^;]+);\s*([^;]+);\s*\+\+(\w+)\s*\)/, "for (var $1: i32 = $2; $3; $4++)");
      // Split comma-separated local declarations: `[const] <type> a = ..., b = ...;`
      const dm = l.match(/^(const\s+)?(uint|int|float|bool|vec2|vec3|vec4|ivec3)\s+([\s\S]+);$/);
      if (dm) {
        const kw = dm[1] ? "let" : "var", ty = glslTypeToWgsl(dm[2]);
        const decls = splitTop(dm[3]).map(d => {
          const eq = d.indexOf("=");
          return `${kw} ${d.slice(0, eq).trim()}: ${ty} = ${rewriteTernary(d.slice(eq + 1).trim())};`;
        });
        return decls.join(" ");
      }
      // Wrap single-line unbraced if / else
      const ifm = l.match(/^(if\s*\((?:[^()]|\((?:[^()]|\([^()]*\))*\))*\))\s+([^{][\s\S]*)$/);
      if (ifm) return `${ifm[1]} { ${rewriteTernary(ifm[2])} }`;
      return rewriteTernary(l);
    }).filter(Boolean).join("\n");

    let wBody = rewriteTernary(lines)
      .replace(/\buint\s*\(/g, "bitcast<u32>(")
      .replace(/\bint\s*\(/g, "i32(")
      .replace(/\bfloat\s*\(/g, "f32(")
      .replace(/\bivec3\s*\(/g, "vec3<i32>(")
      .replace(/\bvec([234])\s*\(/g, "vec$1<f32>(")
      .replace(/vec3<f32>\(c\)\s*\+\s*0\.5/g, "vec3<f32>(c) + vec3<f32>(0.5)")
      .replace(/\)\s*-\s*0\.5\)\s*\*\s*(0\.65|0\.6)\b/g, ") - vec3<f32>(0.5)) * $1");
    // Avoid local `u` shadowing module-scope uniform `u: Uniforms`
    if (/\bvar\s+u\s*:/.test(wBody)) {
      wBody = wBody.replace(/(?<![.\w])u(?![.\w])/g, "u_v");
    }
    // Dereference out/inout parameters
    for (const op of outPtrParams) wBody = wBody.replace(new RegExp(`\\b${op}\\b`, "g"), `(*${op})`);
    // Prefix '&' on ptr-param call sites
    for (const [callee, flags] of ptrFns.entries()) {
      wBody = replaceCall(wBody, callee, args => `${callee}(${args.map((a, i) => flags[i] ? `&${a}` : a).join(", ")})`);
    }
    const headerShadow = shadows.map(vp => `var ${vp}_l = ${vp};`).join("\n");
    const retWgsl = retT === "void" ? "" : ` -> ${glslTypeToWgsl(retT)}`;
    out.push(`fn ${fnName}(${wgslParams.join(", ")})${retWgsl} {\n${headerShadow ? headerShadow + "\n" : ""}${wBody}\n}`);
  }
  return out.join("\n\n");
}

function generate() {
  const coreC = parseConsts(read("src/core/constants.hpp"));
  const wgH = read("src/world/terrain/world_generator.hpp"), wgC = parseConsts(wgH, coreC);
  const cppConst = {
    kPi: coreC.kPi, kTwoPi: coreC.kTwoPi, kHalfPi: coreC.kHalfPi, kDegToRad: coreC.kDegToRad,
    kGravity: coreC.kGravity, kBlockWidth: coreC.kBlockWidth, kBlockHeight: coreC.kBlockHeight,
    kBlockDepth: coreC.kBlockDepth, kBlockGap: coreC.kBlockGap,
    kWorldWidth: wgC.kWorldWidth, kWorldHeight: wgC.kWorldHeight, kWorldMinX: wgC.kWorldMinX,
    kWorldMaxX: wgC.kWorldMaxX, kSurfaceCellY: wgC.kSurfaceCellY, kCaveProbability: wgC.kCaveProbability,
    kStationCellXs: parseArray(wgH, "kStationCellXs")
  };
  const be = parseBlockEnum(read("src/world/terrain/block_types.hpp"));
  const wgCpp = read("src/world/terrain/world_generator.cpp");
  const skyH = parseConsts(read("src/render/sky_model.hpp")), skyCpp = read("src/render/sky_model.cpp");
  const skyConst = {};
  for (const k of ["kSeaLevelOffset","kTerrainFarZ","kOceanCylinderRadius","kSunAltitudeMeters","kSunOrbitRadiusMeters","kSunOrbitHalfAngleDeg","kSunAngularRadiusRad","kSunRadiusMeters","kSunGpuRadius","kSunOrbitInGpuUnits","kSunLookMinDistMeters","kSunLookDistScale","kSunLookMaxYawRad","kSunLookMinPitchRad","kSunLookMaxPitchRad"]) skyConst[k] = skyH[k];
  const flmH = parseConsts(read("src/world/terrain/far_landscape_mesh.hpp")), flmCpp = read("src/world/terrain/far_landscape_mesh.cpp"), flmC = parseConsts(flmCpp, flmH);
  const flmConst = {};
  for (const k of ["kChunkWidth","kMaxChunkSlots","kColsPerChunk","kShelfRows","kTerrainRows","kChunkTexW","kChunkTexH","kHGridW","kHGridH","kHPadW","kHPadH","kWallTileSize","kMaxViewHalfX"]) flmConst[k] = flmC[k];

  const flmClean = stripComments(flmCpp);
  const shBlk = extractBlock(flmClean, "if (z > ground_far_z_)");
  const trOpen = flmClean.indexOf("{", flmClean.indexOf("else {", shBlk.close));
  const trBody = flmClean.slice(trOpen + 1, matchDelim(flmClean, trOpen));
  const rawSkyGlsl = extractSkyGlsl(read("shaders/raytrace.comp"));

  const output = `// AUTO-GENERATED BY web/tools/cpp2js.js FROM C++/GLSL SOURCES - DO NOT EDIT
const CPP_CONST=${JSON.stringify(cppConst)};
const CPP_POD_STATS=${JSON.stringify(parsePodStats(read("src/world/pod/pod_controls.hpp")))};
const CPP_BLOCK_CATALOG=${JSON.stringify(parseCatalog(wgCpp, be))};
const CPP_WORLD_GEN_SPECS=${JSON.stringify(parseSpecs(wgCpp, be))};
const CPP_POD_LIVERIES=${JSON.stringify(parseLiveries(read("src/world/pod/pod_livery.cpp")))};
const CPP_SKY_CONSTANTS=${JSON.stringify(skyConst)};
const CPP_SKY_KEYS=${JSON.stringify(parseSkyKeys(skyCpp))};
const CPP_FAR_LANDSCAPE_CONST=${JSON.stringify(flmConst)};
const cppFmod=(x,y)=>x-Math.trunc(x/y)*y;
const cppClamp=(x,lo,hi)=>x<lo?lo:(x>hi?hi:x);
const cppSaturate=x=>x<0?0:(x>1?1:x);
function cppSmoothStep(e0,e1,x){const t=cppSaturate((x-e0)/(e1-e0));return t*t*(3-2*t);}
const cppMix3=(a,b,t)=>[a[0]+(b[0]-a[0])*t,a[1]+(b[1]-a[1])*t,a[2]+(b[2]-a[2])*t];
function cppMix3In(d,b,t){d[0]+=(b[0]-d[0])*t;d[1]+=(b[1]-d[1])*t;d[2]+=(b[2]-d[2])*t;return d;}
const cppScale3=(a,s)=>[a[0]*s,a[1]*s,a[2]*s];
const cppV2Dot=(a,b)=>a[0]*b[0]+a[1]*b[1];
const cppV2LenSq=a=>a[0]*a[0]+a[1]*a[1];
const cppV3Len=a=>Math.hypot(a[0],a[1],a[2]);
function cppVNorm(a,fb){const l=Math.hypot(a[0],a[1],a[2]);return l>1e-12?[a[0]/l,a[1]/l,a[2]/l]:fb.slice();}
function cppTerrainGaussD(dx,dz,rx,rz){const u=dx/rx,v=dz/rz,q=u*u+v*v;return q>14?0:Math.exp(-q);}
function cppSkyPcg(v){const s=(Math.imul(v>>>0,747796405)+2891336453)>>>0;const w=Math.imul(((s>>>((s>>>28)+4))^s)>>>0,277803737)>>>0;return((w>>>22)^w)>>>0;}
function cppHash2DCoordU32(ix,iy,sLo,sHi,salt){
  let h=cppSkyPcg(((ix|0)>>>0^(salt>>>0))>>>0);
  h=cppSkyPcg((h^((Math.floor(ix/4294967296)|0)>>>0))>>>0);
  h=cppSkyPcg((h^(((iy|0)>>>0)+0x9E3779B9)>>>0)>>>0);
  h=cppSkyPcg((h^((Math.floor(iy/4294967296)|0)>>>0))>>>0);
  return cppSkyPcg((cppSkyPcg((h^(sLo>>>0))>>>0)^(sHi>>>0))>>>0);
}
const cppHash2DCoord=(ix,iy,sLo,sHi,salt)=>cppHash2DCoordU32(ix,iy,sLo,sHi,salt)*(1/4294967296);
function cppSkyNoise2D(x,y,sLo,sHi,salt){
  const ix=Math.floor(x),iy=Math.floor(y),fx=x-ix,fy=y-iy,ux=fx*fx*(3-2*fx),uy=fy*fy*(3-2*fy);
  const a=cppHash2DCoord(ix,iy,sLo,sHi,salt),b=cppHash2DCoord(ix+1,iy,sLo,sHi,salt);
  const c=cppHash2DCoord(ix,iy+1,sLo,sHi,salt),d=cppHash2DCoord(ix+1,iy+1,sLo,sHi,salt);
  const ab=a+(b-a)*ux;return ab+(c+(d-c)*ux-ab)*uy;
}
function cppSkyFbm2D(x,y,sLo,sHi,salt,oct){let s=0,a=0.5,n=0;for(let o=0;o<oct;o++){s+=a*cppSkyNoise2D(x,y,sLo,sHi,(salt+Math.imul(o,0x1003))>>>0);n+=a;x=x*2.02+13.7;y=y*2.02+7.3;a*=0.5;}return s/n;}
function cppSkyRidge2D(x,y,sLo,sHi,salt,oct){let s=0,a=0.5,n=0;for(let o=0;o<oct;o++){const r=1-Math.abs(cppSkyNoise2D(x,y,sLo,sHi,(salt+Math.imul(o,0x2017))>>>0)*2-1);s+=a*r*r;n+=a;const nx=x*1.95-y*0.45+11.3;y=x*0.45+y*1.95+5.7;x=nx;a*=0.5;}return s/n;}
${transpileTerrainHeight(skyCpp)}
const cppTerrainHeight=(sy,gfz,sLo,sHi,x,z)=>cppEvalTerrainHeightRaw(sy,gfz,sLo,sHi,x,z);
function cppEvalSunCylinderUnit(h){h=cppFmod(h,24);if(h<0)h+=24;const ha=CPP_SKY_CONSTANTS.kSunOrbitHalfAngleDeg*(CPP_CONST.kPi/180),th=(h-6)/12*CPP_CONST.kPi,phi=ha*Math.sin(th);return[-ha*Math.cos(th),Math.sin(phi),-Math.cos(phi)];}
const cppComputeSunDirection=h=>cppVNorm(cppEvalSunCylinderUnit(h),[0,0,-1]);
function cppComputeVirtualSunPosition(sp,cp,tp){const u=cppVNorm([sp[0]-cp[0],sp[1]-cp[1],sp[2]-cp[2]],[0,0,-1]),d=Math.max(CPP_SKY_CONSTANTS.kSunLookMinDistMeters,CPP_SKY_CONSTANTS.kSunLookDistScale*Math.hypot(tp[0]-cp[0],tp[1]-cp[1],tp[2]-cp[2]));return[cp[0]+u[0]*d,cp[1]+u[1]*d,cp[2]+u[2]*d];}
function cppComputeSunPositionD(sy,h){const c=cppEvalSunCylinderUnit(h),r=CPP_SKY_CONSTANTS.kSunOrbitRadiusMeters;return[c[0]*r,(sy+CPP_SKY_CONSTANTS.kSeaLevelOffset-CPP_SKY_CONSTANTS.kOceanCylinderRadius)+c[1]*r,c[2]*r];}
function cppCloudSeedFromWorldSeed(w){const b=BigInt(w);return(cppSkyPcg(((Number(b&0xFFFFFFFFn)>>>0)^cppSkyPcg(((Number((b>>32n)&0xFFFFFFFFn)>>>0)+0x9E3779B9)>>>0))>>>0)&0xFFFFFF)*(1024/16777216);}
${transpileSkyControllers(skyCpp)}
const cppCurvedSeaY=(sy0,z)=>sy0-(z*z)/(2*CPP_SKY_CONSTANTS.kOceanCylinderRadius);
const cppFlmHash2D=cppHash2DCoord,cppFlmNoise2D=cppSkyNoise2D,cppFlmFbm2D=cppSkyFbm2D;
function cppEvalShelfAlbedo(x,z,slab_back_z,ground_far_z,s_lo,s_hi,outRgb){let albedo;${transpileAlbedo(shBlk.body,true).join("\n")}outRgb[0]=albedo[0];outRgb[1]=albedo[1];outRgb[2]=albedo[2];}
function cppEvalTerrainBiomeAlbedo(x,z,hc,nx,ny,nz,surface_y,sea_y,ground_far_z,s_lo,s_hi,outRgb){let albedo;${transpileAlbedo(trBody,false).join("\n")}outRgb[0]=albedo[0];outRgb[1]=albedo[1];outRgb[2]=albedo[2];}
${transpileLiveryCpp(read("src/world/pod/pod_livery.cpp"))}
${transpileCollisionCpp(read("src/physics/collision2d.cpp"))}
const CPP_GLSL_ES3_SKY_SRC=${JSON.stringify(toGlslEs3(rawSkyGlsl))};
const CPP_WGSL_SKY_SRC=${JSON.stringify(toWgsl(rawSkyGlsl))};
`;
  if (/[^\x00-\x7F]/.test(output)) throw new Error("Non-ASCII in generated output");
  fs.writeFileSync(OUT_FILE, output, "utf8");
  return { outFile: OUT_FILE, bytes: Buffer.byteLength(output, "utf8") };
}
module.exports = { generate };
if (require.main === module) {
  const r = generate();
  console.log(`Generated ${path.relative(ROOT_DIR, r.outFile)} (${(r.bytes / 1024).toFixed(1)} KB)`);
}
