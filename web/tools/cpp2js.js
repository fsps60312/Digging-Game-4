#!/usr/bin/env node
// Deterministic zero-dependency C++23 & GLSL 4.30 -> JS / GLSL ES 3.00 compiler.
// Generates web/src/00-generated-from-cpp.js directly from the native engine sources.
// Invoked automatically by web/build.js; runnable standalone via `node web/tools/cpp2js.js`.
"use strict";

const fs = require("fs");
const path = require("path");

const TOOLS_DIR = __dirname;
const WEB_DIR = path.resolve(TOOLS_DIR, "..");
const ROOT_DIR = path.resolve(WEB_DIR, "..");
const OUT_FILE = path.join(WEB_DIR, "src", "00-generated-from-cpp.js");

function readUtf8(relPath) {
  return fs.readFileSync(path.join(ROOT_DIR, relPath), "utf8").replace(/\r\n/g, "\n");
}

function stripCppComments(src) {
  let out = "";
  let i = 0;
  const n = src.length;
  while (i < n) {
    const ch = src[i];
    const nx = src[i + 1];
    if (ch === "/" && nx === "/") {
      while (i < n && src[i] !== "\n") i++;
    } else if (ch === "/" && nx === "*") {
      i += 2;
      while (i < n && !(src[i] === "*" && src[i + 1] === "/")) i++;
      i += 2;
    } else if (ch === '"') {
      out += ch;
      i++;
      while (i < n) {
        out += src[i];
        if (src[i] === "\\" && i + 1 < n) {
          out += src[i + 1];
          i += 2;
        } else if (src[i] === '"') {
          i++;
          break;
        } else {
          i++;
        }
      }
    } else {
      out += ch;
      i++;
    }
  }
  return out;
}

function findMatchingBrace(src, openIdx) {
  let depth = 0;
  let i = openIdx;
  const n = src.length;
  while (i < n) {
    const ch = src[i];
    if (ch === '"') {
      i++;
      while (i < n) {
        if (src[i] === "\\") { i += 2; continue; }
        if (src[i] === '"') { i++; break; }
        i++;
      }
      continue;
    }
    if (ch === "{") depth++;
    else if (ch === "}") {
      depth--;
      if (depth === 0) return i;
    }
    i++;
  }
  throw new Error("Unmatched brace starting at index " + openIdx);
}

function extractBraceBlock(src, sig) {
  const idx = src.indexOf(sig);
  if (idx < 0) throw new Error("Missing C++/GLSL anchor: " + sig);
  const open = src.indexOf("{", idx + sig.length);
  if (open < 0) throw new Error("Missing '{' after: " + sig);
  const close = findMatchingBrace(src, open);
  return { start: idx, open, close, body: src.slice(open + 1, close) };
}

function evalSimpleCppConst(expr, env) {
  let js = expr.trim();
  js = js.replace(/static_cast<[^>]+>\s*\(([^)]+)\)/g, "($1)");
  js = js.replace(/\b0x([0-9a-fA-F]+)(?:ULL|UL|LL|U|L)?\b/gi, (_, h) => "0x" + h);
  js = js.replace(/\b(\d+\.\d*|\.\d+|\d+)(?:e[+-]?\d+)?[fF]\b/gi, m => m.slice(0, -1));
  js = js.replace(/\b(\d+)(?:ULL|UL|LL|U|L)\b/gi, "$1");
  const keys = Object.keys(env).sort((a, b) => b.length - a.length);
  const fn = new Function(...keys, "return (" + js + ");");
  return fn(...keys.map(k => env[k]));
}

function parseConstexprMap(src, initialEnv = {}) {
  const clean = stripCppComments(src);
  const env = { ...initialEnv };
  const re = /\bconstexpr\s+(?:double|float|int32_t|int64_t|int|size_t)\s+(k\w+)\s*=\s*([^;]+);/g;
  let m;
  while ((m = re.exec(clean)) !== null) {
    const name = m[1];
    const rhs = m[2];
    if (rhs.includes("{") || rhs.includes("::")) continue;
    env[name] = evalSimpleCppConst(rhs, env);
  }
  return env;
}

function parseConstexprArray(src, name) {
  const clean = stripCppComments(src);
  const re = new RegExp("constexpr\\s+std::array<[^>]+>\\s+" + name + "\\s*=\\s*\\{([^}]*)\\}\\s*;");
  const m = clean.match(re);
  if (!m) throw new Error("Missing std::array constant: " + name);
  return m[1].split(",").map(s => Number(s.trim())).filter(v => !Number.isNaN(v));
}

function parsePodStats(src) {
  const blk = extractBraceBlock(stripCppComments(src), "struct PodStats");
  const out = {};
  const re = /\b(?:double|float|int32_t|int)\s+(\w+)\s*=\s*([^;]+);/g;
  let m;
  while ((m = re.exec(blk.body)) !== null) {
    out[m[1]] = evalSimpleCppConst(m[2], out);
  }
  return out;
}

function parseBlockEnum(src) {
  const blk = extractBraceBlock(stripCppComments(src), "enum class BlockType");
  const map = {};
  let next = 0;
  for (const raw of blk.body.split(",")) {
    const line = raw.trim();
    if (!line) continue;
    const parts = line.split("=");
    const name = parts[0].trim();
    if (parts.length > 1) next = Number(parts[1].trim());
    map[name] = next++;
  }
  return map;
}

function parseBlockCatalog(src, blockEnum) {
  const blk = extractBraceBlock(stripCppComments(src), "BuildBlockCatalog()");
  const catalog = [];
  const re = /set\(\s*BlockType::(\w+)\s*,\s*"([^"]*)"\s*,\s*"([^"]*)"\s*,\s*([^,]+),\s*([^,]+),\s*(true|false)\s*,\s*(true|false)\s*\)\s*;/g;
  let m;
  while ((m = re.exec(blk.body)) !== null) {
    catalog.push({
      id: blockEnum[m[1]],
      name: m[2],
      file: m[3],
      hardness: Number(m[4].trim()),
      value: Number(m[5].trim()),
      solid: m[6] === "true",
      drillable: m[7] === "true"
    });
  }
  catalog.sort((a, b) => a.id - b.id);
  return catalog;
}

function parseWorldGenSpecs(src, blockEnum) {
  const blk = extractBraceBlock(stripCppComments(src), "static constexpr DistSpec kSpecs[] =");
  const specs = [];
  const re = /\{\s*BlockType::(\w+)\s*,\s*([^,]+),\s*([^,]+),\s*([^}]+)\}/g;
  let m;
  while ((m = re.exec(blk.body)) !== null) {
    specs.push({
      type: blockEnum[m[1]],
      avg: Number(m[2].trim()),
      std_dev: Number(m[3].trim()),
      ratio: Number(m[4].trim())
    });
  }
  return specs;
}

function parsePodLiveries(src) {
  const blk = extractBraceBlock(stripCppComments(src), "static constexpr LiveryPalette kPalettes[3] =");
  const fieldNames = [
    "hull_primary", "hull_shade", "stripe_main", "stripe_accent",
    "chassis_dark", "hazard_bright", "hazard_dark",
    "glass_top", "glass_bot", "glass_glint", "stencil_color",
    "propeller_blade", "drill_blade", "drill_support",
    "track_gear", "track_tooth"
  ];
  const liveries = [];
  let pos = 0;
  while (pos < blk.body.length) {
    const open = blk.body.indexOf("{", pos);
    if (open < 0) break;
    const close = findMatchingBrace(blk.body, open);
    const entry = blk.body.slice(open + 1, close);
    pos = close + 1;
    const nameMatch = entry.match(/"([^"]+)"/);
    if (!nameMatch) continue;
    const vecs = [];
    const vecRe = /Vec3f\(\s*([^,]+),\s*([^,]+),\s*([^)]+)\)/g;
    let vm;
    while ((vm = vecRe.exec(entry)) !== null) {
      vecs.push([
        parseFloat(vm[1].replace(/[fF]$/, "")),
        parseFloat(vm[2].replace(/[fF]$/, "")),
        parseFloat(vm[3].replace(/[fF]$/, ""))
      ]);
    }
    if (vecs.length !== fieldNames.length) {
      throw new Error("Expected " + fieldNames.length + " Vec3f entries in livery " + nameMatch[1] + ", got " + vecs.length);
    }
    const obj = { name: nameMatch[1] };
    for (let i = 0; i < fieldNames.length; i++) obj[fieldNames[i]] = vecs[i];
    liveries.push(obj);
  }
  if (liveries.length !== 3) throw new Error("Expected 3 Pod liveries, got " + liveries.length);
  return liveries;
}

function parseSkyKeys(src) {
  const clean = stripCppComments(src);
  const nightBlk = extractBraceBlock(clean, "const Key kNight");
  const parseTupleList = (txt) => {
    const tuples = [];
    let p = 0;
    while (p < txt.length) {
      const o = txt.indexOf("{", p);
      if (o < 0) break;
      const c = findMatchingBrace(txt, o);
      tuples.push(txt.slice(o + 1, c).split(",").map(s => parseFloat(s.trim().replace(/[fF]$/, ""))));
      p = c + 1;
    }
    return tuples;
  };
  const nt = parseTupleList(nightBlk.body);
  const kNight = {
    zenith: nt[0], horizon: nt[1], sun: nt[2], tint: nt[3], amb: nt[4], cloud: nt[5]
  };
  const keysBlk = extractBraceBlock(clean, "static const Key keys[] =");
  const keys = [];
  let pos = 0;
  while (pos < keysBlk.body.length) {
    const open = keysBlk.body.indexOf("{", pos);
    if (open < 0) break;
    const close = findMatchingBrace(keysBlk.body, open);
    const inner = keysBlk.body.slice(open + 1, close).trim();
    pos = close + 1;
    if (!inner) continue;
    if (/^kNight\b/.test(inner)) {
      keys.push({
        h: 0.0,
        zenith: kNight.zenith, horizon: kNight.horizon, sun: kNight.sun,
        tint: kNight.tint, amb: kNight.amb, cloud: kNight.cloud
      });
      continue;
    }
    const hMatch = inner.match(/^([0-9.]+)[fF]?\s*,/);
    if (!hMatch) continue;
    const h = parseFloat(hMatch[1]);
    if (inner.includes("kNight.zenith")) {
      keys.push({
        h,
        zenith: kNight.zenith, horizon: kNight.horizon, sun: kNight.sun,
        tint: kNight.tint, amb: kNight.amb, cloud: kNight.cloud
      });
    } else {
      const ts = parseTupleList(inner);
      if (ts.length !== 6) throw new Error("Expected 6 RGB vectors in sky key h=" + h);
      keys.push({
        h, zenith: ts[0], horizon: ts[1], sun: ts[2], tint: ts[3], amb: ts[4], cloud: ts[5]
      });
    }
  }
  keys.unshift({
    h: 0.0,
    zenith: kNight.zenith, horizon: kNight.horizon, sun: kNight.sun,
    tint: kNight.tint, amb: kNight.amb, cloud: kNight.cloud
  });
  return keys;
}

// ============================================================================
// Deterministic C++ Subset Expression/Statement Transpiler (for math & biome)
// ============================================================================
function stripCppNumericSuffixes(s) {
  // Replace hex/dec integer U/UL/ULL/LL suffixes and float 'f' suffixes outside strings
  return s
    .replace(/\b(0x[0-9a-fA-F]+)(?:ULL|UL|LL|U|L)\b/gi, "$1")
    .replace(/\b(\d+\.\d*(?:e[+-]?\d+)?|\.\d+(?:e[+-]?\d+)?|\d+e[+-]?\d+)[fF]\b/gi, "$1")
    .replace(/\b(\d+)(?:ULL|UL|LL|U|L)\b/gi, "$1");
}

function replaceStaticCast(s) {
  let out = s;
  let guard = 0;
  while (out.includes("static_cast<") && guard++ < 64) {
    const idx = out.indexOf("static_cast<");
    const gt = out.indexOf(">", idx + 12);
    const open = out.indexOf("(", gt + 1);
    if (gt < 0 || open < 0) break;
    let depth = 0, close = -1;
    for (let i = open; i < out.length; i++) {
      if (out[i] === "(") depth++;
      else if (out[i] === ")") { depth--; if (depth === 0) { close = i; break; } }
    }
    if (close < 0) break;
    const typeName = out.slice(idx + 12, gt).trim();
    const inner = out.slice(open + 1, close);
    let repl;
    if (typeName === "uint32_t") repl = "((" + inner + ") >>> 0)";
    else if (typeName === "int64_t" || typeName === "int32_t" || typeName === "int") repl = "Math.trunc(" + inner + ")";
    else repl = "(" + inner + ")";
    out = out.slice(0, idx) + repl + out.slice(close + 1);
  }
  return out;
}

function transpileScalarExpr(expr, opts = {}) {
  let s = expr.trim();
  s = replaceStaticCast(s);
  s = stripCppNumericSuffixes(s);
  if (opts.replaceMemberVars) {
    for (const [k, v] of Object.entries(opts.replaceMemberVars)) {
      s = s.replace(new RegExp("\\b" + k + "\\b", "g"), v);
    }
  }
  // Map std:: functions -> JS Math / helpers
  s = s.replace(/\bstd::floor\b/g, "Math.floor");
  s = s.replace(/\bstd::abs\b/g, "Math.abs");
  s = s.replace(/\bstd::sin\b/g, "Math.sin");
  s = s.replace(/\bstd::cos\b/g, "Math.cos");
  s = s.replace(/\bstd::sqrt\b/g, "Math.sqrt");
  s = s.replace(/\bstd::exp\b/g, "Math.exp");
  s = s.replace(/\bstd::pow\b/g, "Math.pow");
  s = s.replace(/\bstd::min\b/g, "Math.min");
  s = s.replace(/\bstd::max\b/g, "Math.max");
  s = s.replace(/\bstd::fmod\b/g, "cppFmod");
  s = s.replace(/\bstd::clamp\b/g, "cppClamp");
  s = s.replace(/\bSmoothStepD\b/g, "cppSmoothStep");
  s = s.replace(/\bSmoothStep\b/g, "cppSmoothStep");
  s = s.replace(/\bSaturate\b/g, "cppSaturate");
  s = s.replace(/\bTerrainGaussD\b/g, "cppTerrainGaussD");
  s = s.replace(/\bHash2DCoord\b/g, "cppHash2DCoord");
  if (opts.fnMap) {
    for (const [k, v] of Object.entries(opts.fnMap)) {
      s = s.replace(new RegExp("\\b" + k + "\\b", "g"), v);
    }
  }
  return s;
}

// Parse balanced top-level function call arguments starting at '(' index.
function splitTopLevelArgs(argStr) {
  const args = [];
  let depth = 0, start = 0;
  for (let i = 0; i < argStr.length; i++) {
    const ch = argStr[i];
    if (ch === "(" || ch === "[" || ch === "{") depth++;
    else if (ch === ")" || ch === "]" || ch === "}") depth--;
    else if (ch === "," && depth === 0) {
      args.push(argStr.slice(start, i).trim());
      start = i + 1;
    }
  }
  const last = argStr.slice(start).trim();
  if (last.length > 0) args.push(last);
  return args;
}

function replaceVec3fCalls(expr) {
  let out = expr;
  let guard = 0;
  while (out.includes("Vec3f(") && guard++ < 64) {
    const idx = out.indexOf("Vec3f(");
    const open = idx + 5;
    let depth = 0, close = -1;
    for (let i = open; i < out.length; i++) {
      if (out[i] === "(") depth++;
      else if (out[i] === ")") { depth--; if (depth === 0) { close = i; break; } }
    }
    if (close < 0) break;
    const args = splitTopLevelArgs(out.slice(open + 1, close));
    const repl = args.length === 1
      ? "[" + args[0] + "," + args[0] + "," + args[0] + "]"
      : "[" + args.join(",") + "]";
    out = out.slice(0, idx) + repl + out.slice(close + 1);
  }
  return out;
}

// Split a C++ block into top-level statements separated by ';' (respecting braces/parens).
function splitCppStatements(body) {
  const stmts = [];
  let cur = "";
  let pDepth = 0, bDepth = 0;
  for (let i = 0; i < body.length; i++) {
    const ch = body[i];
    if (ch === "(") pDepth++;
    else if (ch === ")") pDepth--;
    else if (ch === "{") bDepth++;
    else if (ch === "}") {
      bDepth--;
      cur += ch;
      if (bDepth === 0 && pDepth === 0) {
        const t = cur.trim();
        if (t) stmts.push(t);
        cur = "";
      }
      continue;
    }
    if (ch === ";" && pDepth === 0 && bDepth === 0) {
      const t = cur.trim();
      if (t) stmts.push(t);
      cur = "";
    } else {
      cur += ch;
    }
  }
  const rem = cur.trim();
  if (rem) stmts.push(rem);
  return stmts;
}

// Transpiles the pure C++ albedo computation statements from FarLandscapeMesh::BakeChunkData.
function transpileAlbedoBlock(cppBlock, isShelf) {
  const stmts = splitCppStatements(cppBlock);
  const vecVars = new Set(["albedo", "g", "beach", "coast_rock", "shore", "meadow", "dry_grass", "plain", "steppe", "sandstone", "forest", "granite", "snow"]);
  const out = [];
  const fnMap = { Fbm2D: "cppFlmFbm2D", Noise2D: "cppFlmNoise2D" };
  const memberMap = { surface_y_: "surface_y", slab_back_z_: "slab_back_z", ground_far_z_: "ground_far_z" };

  const convertMixCall = (expr) => {
    let e = expr;
    let guard = 0;
    while (e.includes("Mix(") && guard++ < 64) {
      const idx = e.indexOf("Mix(");
      const open = idx + 3;
      let d = 0, close = -1;
      for (let i = open; i < e.length; i++) {
        if (e[i] === "(") d++;
        else if (e[i] === ")") { d--; if (d === 0) { close = i; break; } }
      }
      if (close < 0) break;
      const args = splitTopLevelArgs(e.slice(open + 1, close));
      const a = args[0], b = args[1], t = args[2];
      const repl = "cppMix3(" + a + "," + b + "," + t + ")";
      e = e.slice(0, idx) + repl + e.slice(close + 1);
    }
    return e;
  };

  for (const rawStmt of stmts) {
    // Skip height/normal grid bilinear lookup lines in terrain branch (passed in as hc, nx, ny, nz).
    if (!isShelf && (
      rawStmt.startsWith("const double fx") ||
      rawStmt.startsWith("const int i0") ||
      rawStmt.startsWith("const float tx") ||
      rawStmt.startsWith("const float h00") || rawStmt.startsWith("const float h10") ||
      rawStmt.startsWith("const float h01") || rawStmt.startsWith("const float h11") ||
      rawStmt.startsWith("const float hc") ||
      rawStmt.startsWith("const Vec3f& n00") || rawStmt.startsWith("const Vec3f& n10") ||
      rawStmt.startsWith("const Vec3f& n01") || rawStmt.startsWith("const Vec3f& n11") ||
      rawStmt.startsWith("const Vec3f n =")
    )) {
      continue;
    }
    // Handle `if (alt_sea < 2.4f) { albedo = Mix(...); }`
    if (rawStmt.startsWith("if (alt_sea <")) {
      const innerOpen = rawStmt.indexOf("{");
      const innerClose = findMatchingBrace(rawStmt, innerOpen);
      const cond = transpileScalarExpr(rawStmt.slice(rawStmt.indexOf("(") + 1, innerOpen - 2), { fnMap, replaceMemberVars: memberMap });
      const inner = transpileAlbedoBlock(rawStmt.slice(innerOpen + 1, innerClose), isShelf).join("\n  ");
      out.push("if (" + cond + ") {\n  " + inner + "\n}");
      continue;
    }
    // Transform `const Vec3f name = expr` / `Vec3f name = expr`
    let m;
    if ((m = rawStmt.match(/^(const\s+)?Vec3f\s+(\w+)\s*=\s*([\s\S]+)$/))) {
      const isConst = !!m[1];
      const name = m[2];
      vecVars.add(name);
      let rhs = transpileScalarExpr(m[3], { fnMap, replaceMemberVars: memberMap });
      rhs = replaceVec3fCalls(rhs);
      // Handle `Vec3f(...) * (scalar)` without allocating a closure via .map()
      rhs = rhs.replace(/\[([^\[\]]+)\]\s*\*\s*\(([^()]+(?:\([^()]*\)[^()]*)*)\)/g, (_, inner, sc) => "cppScale3([" + inner + "]," + sc + ")");
      rhs = convertMixCall(rhs);
      out.push((isConst ? "const " : "let ") + name + " = " + rhs + ";");
      continue;
    }
    if ((m = rawStmt.match(/^const\s+(?:float|double)\s+(\w+)\s*=\s*([\s\S]+)$/))) {
      const name = m[1];
      let rhs = transpileScalarExpr(m[2], { fnMap, replaceMemberVars: memberMap });
      rhs = rhs.replace(/\bn\.y\b/g, "ny");
      out.push("const " + name + " = " + rhs + ";");
      continue;
    }
    if ((m = rawStmt.match(/^(\w+)\s*=\s*([\s\S]+)$/))) {
      const name = m[1];
      let rhs = transpileScalarExpr(m[2], { fnMap, replaceMemberVars: memberMap });
      rhs = replaceVec3fCalls(rhs);
      rhs = rhs.replace(/\[([^\[\]]+)\]\s*\*\s*\(([^()]+(?:\([^()]*\)[^()]*)*)\)/g, (_, inner, sc) => "cppScale3([" + inner + "]," + sc + ")");
      rhs = convertMixCall(rhs);
      if (rhs.startsWith("cppMix3(" + name + ",")) {
        out.push("cppMix3In(" + rhs.slice(8) + ";");
        continue;
      }
      const decl = (name === "albedo" || vecVars.has(name)) ? "" : "let ";
      out.push(decl + name + " = " + rhs + ";");
      continue;
    }
    if ((m = rawStmt.match(/^(\w+)\s*\*=\s*([\s\S]+)$/))) {
      const name = m[1];
      const sc = transpileScalarExpr(m[2], { fnMap, replaceMemberVars: memberMap });
      out.push("const _s_" + name + " = " + sc + "; " + name + "[0] *= _s_" + name + "; " + name + "[1] *= _s_" + name + "; " + name + "[2] *= _s_" + name + ";");
      continue;
    }
    throw new Error("Unsupported statement in FarLandscapeMesh albedo block: " + rawStmt);
  }
  return out;
}

// Convert GLSL-like C++ `eval_belt` & `EvalTerrainHeightRaw` directly from sky_model.cpp.
function transpileEvalTerrainHeightRaw(skyCpp) {
  const clean = stripCppComments(skyCpp);
  const blk = extractBraceBlock(clean, "float EvalTerrainHeightRaw(");
  // Extract the body line by line cleanly from the C++ function
  let body = blk.body;

  // Replace the C++ `auto eval_belt = [&](...) { ... };` lambda with a JS function
  body = body.replace(
    /auto\s+eval_belt\s*=\s*\[&\]\(([\s\S]*?)\)\s*\{/,
    (_, params) => {
      const pList = params.split(",").map(p => p.trim().split(/\s+/).pop()).join(", ");
      return "function eval_belt(" + pList + ") {";
    }
  );
  // Remove trailing `};` on eval_belt only -> `}`
  body = body.replace(/\n(\s*)\};\s*\n/, "\n$1}\n");

  // Convert C++ typed declarations
  body = body.replace(/\bconst\s+(?:double|float|int64_t|int32_t|int|uint64_t|uint32_t)\s+/g, "const ");
  body = body.replace(/\b(?:double|float|int64_t|int32_t|int|uint64_t|uint32_t)\s+(?=[A-Za-z_])/g, "let ");

  // Handle eff_seed = terrain_seed ^ 0x81F33556F40E429DULL -> already passed in as (s_lo, s_hi)
  body = body.replace(/const eff_seed = terrain_seed \^ 0x81F33556F40E429DULL;/, "");
  body = body.replace(/const s_lo = static_cast<uint32_t>\(eff_seed\);/, "");
  body = body.replace(/const s_hi = static_cast<uint32_t>\(eff_seed >> 32\);/, "");
  body = body.replace(/const sea_y = surface_y \+ static_cast<double>\(kSeaLevelOffset\);/, "const sea_y = surface_y + CPP_SKY_CONSTANTS.kSeaLevelOffset;");

  // Clean casts and suffixes
  body = replaceStaticCast(body);
  body = stripCppNumericSuffixes(body);

  // Convert `Math.trunc` for int64_t loop vars (already numeric) and map helpers
  body = body.replace(/\bstd::floor\b/g, "Math.floor");
  body = body.replace(/\bstd::abs\b/g, "Math.abs");
  body = body.replace(/\bstd::sin\b/g, "Math.sin");
  body = body.replace(/\bstd::cos\b/g, "Math.cos");
  body = body.replace(/\bstd::pow\b/g, "Math.pow");
  body = body.replace(/\bstd::min\b/g, "Math.min");
  body = body.replace(/\bstd::max\b/g, "Math.max");
  body = body.replace(/\bSmoothStepD\b/g, "cppSmoothStep");
  body = body.replace(/\bTerrainGaussD\b/g, "cppTerrainGaussD");
  body = body.replace(/\bHash2DCoord\b/g, "cppHash2DCoord");
  body = body.replace(/\bFbm2D\b/g, "cppSkyFbm2D");
  body = body.replace(/\bRidge2D\b/g, "cppSkyRidge2D");
  // Ensure salt_base + N is uint32
  body = body.replace(/\bsalt_base\s*\+\s*(\d+)\b/g, "((salt_base + $1) >>> 0)");

  return `function cppEvalTerrainHeightRaw(surface_y, ground_far_z, s_lo, s_hi, x, z) {
${body}
}`;
}

function transpileSkyGlslToEs3(compGlsl) {
  const startTok = "uint SkyPcg(in uint v)";
  const endTok = "vec3 SkyBackdrop(in vec3 o, in vec3 d)";
  const s0 = compGlsl.indexOf(startTok);
  if (s0 < 0) throw new Error("Missing SkyPcg in shaders/raytrace.comp");
  const endHdr = compGlsl.indexOf(endTok, s0);
  if (endHdr < 0) throw new Error("Missing SkyBackdrop in shaders/raytrace.comp");
  const open = compGlsl.indexOf("{", endHdr);
  const close = findMatchingBrace(compGlsl, open);
  let src = compGlsl.slice(s0, close + 1);

  // Strip // line comments (keeps output compact & safe for Blogspot)
  src = src.split("\n").map(line => {
    const idx = line.indexOf("//");
    return (idx >= 0 ? line.slice(0, idx) : line).trimEnd();
  }).filter(line => line.trim().length > 0).join("\n");

  // GLSL 4.30 -> GLSL ES 3.00: strip 'f'/'F' suffixes on float literals
  src = src.replace(/\b(\d+\.\d*(?:e[+-]?\d+)?|\.\d+(?:e[+-]?\d+)?|\d+e[+-]?\d+)[fF]\b/gi, "$1");
  // Map FLT_MAX to WebGL2's MISS_T
  src = src.replace(/\bFLT_MAX\b/g, "MISS_T");
  // Rewrite dynamic octave loops to strict GLSL ES 3.00 fixed upper bound (<= 6 <= 16 budget)
  src = src.replace(
    /for\s*\(\s*int\s+o\s*=\s*0\s*;\s*o\s*<\s*octaves\s*;\s*\+\+o\s*\)\s*\{/g,
    "for (int o = 0; o < 6; ++o) {\n\t\tif (o >= octaves) break;"
  );
  // Check no stray f-suffixes remain
  if (/\b\d+\.\d+[fF]\b/.test(src)) {
    throw new Error("GLSL ES 3.00 conversion left a float 'f' suffix");
  }
  return src;
}

function generate() {
  const constantsHpp = readUtf8("src/core/constants.hpp");
  const podControlsHpp = readUtf8("src/world/pod/pod_controls.hpp");
  const worldGenHpp = readUtf8("src/world/terrain/world_generator.hpp");
  const worldGenCpp = readUtf8("src/world/terrain/world_generator.cpp");
  const podLiveryCpp = readUtf8("src/world/pod/pod_livery.cpp");
  const skyModelHpp = readUtf8("src/render/sky_model.hpp");
  const skyModelCpp = readUtf8("src/render/sky_model.cpp");
  const flmHpp = readUtf8("src/world/terrain/far_landscape_mesh.hpp");
  const flmCpp = readUtf8("src/world/terrain/far_landscape_mesh.cpp");
  const raytraceComp = readUtf8("shaders/raytrace.comp");

  // 1. Constants
  const coreConst = parseConstexprMap(constantsHpp);
  const wgConst = parseConstexprMap(worldGenHpp, coreConst);
  const stationXs = parseConstexprArray(worldGenHpp, "kStationCellXs");
  const cppConst = {
    kPi: coreConst.kPi,
    kTwoPi: coreConst.kTwoPi,
    kHalfPi: coreConst.kHalfPi,
    kDegToRad: coreConst.kDegToRad,
    kGravity: coreConst.kGravity,
    kBlockWidth: coreConst.kBlockWidth,
    kBlockHeight: coreConst.kBlockHeight,
    kBlockDepth: coreConst.kBlockDepth,
    kBlockGap: coreConst.kBlockGap,
    kWorldWidth: wgConst.kWorldWidth,
    kWorldHeight: wgConst.kWorldHeight,
    kWorldMinX: wgConst.kWorldMinX,
    kWorldMaxX: wgConst.kWorldMaxX,
    kSurfaceCellY: wgConst.kSurfaceCellY,
    kCaveProbability: wgConst.kCaveProbability,
    kStationCellXs: stationXs
  };

  // 2. PodStats, BlockCatalog, WorldGenSpecs, Liveries
  const podStats = parsePodStats(podControlsHpp);
  const blockEnum = parseBlockEnum(readUtf8("src/world/terrain/block_types.hpp"));
  const blockCatalog = parseBlockCatalog(worldGenCpp, blockEnum);
  const worldGenSpecs = parseWorldGenSpecs(worldGenCpp, blockEnum);
  const podLiveries = parsePodLiveries(podLiveryCpp);

  // 3. Sky constants & keyframes
  const skyConstAll = parseConstexprMap(skyModelHpp);
  const skyConstants = {
    kSeaLevelOffset: skyConstAll.kSeaLevelOffset,
    kTerrainFarZ: skyConstAll.kTerrainFarZ,
    kOceanCylinderRadius: skyConstAll.kOceanCylinderRadius,
    kSunAltitudeMeters: skyConstAll.kSunAltitudeMeters,
    kSunOrbitRadiusMeters: skyConstAll.kSunOrbitRadiusMeters,
    kSunOrbitHalfAngleDeg: skyConstAll.kSunOrbitHalfAngleDeg,
    kSunAngularRadiusRad: skyConstAll.kSunAngularRadiusRad,
    kSunRadiusMeters: skyConstAll.kSunRadiusMeters,
    kSunGpuRadius: skyConstAll.kSunGpuRadius,
    kSunOrbitInGpuUnits: skyConstAll.kSunOrbitInGpuUnits,
    kSunLookMinDistMeters: skyConstAll.kSunLookMinDistMeters,
    kSunLookDistScale: skyConstAll.kSunLookDistScale,
    kSunLookMaxYawRad: skyConstAll.kSunLookMaxYawRad,
    kSunLookMinPitchRad: skyConstAll.kSunLookMinPitchRad,
    kSunLookMaxPitchRad: skyConstAll.kSunLookMaxPitchRad
  };
  const skyKeys = parseSkyKeys(skyModelCpp);

  // 4. FarLandscapeMesh constants
  const flmHppConst = parseConstexprMap(flmHpp);
  const flmCppConst = parseConstexprMap(flmCpp, flmHppConst);
  const flmConst = {
    kChunkWidth: flmHppConst.kChunkWidth,
    kMaxChunkSlots: flmHppConst.kMaxChunkSlots,
    kColsPerChunk: flmCppConst.kColsPerChunk,
    kShelfRows: flmCppConst.kShelfRows,
    kTerrainRows: flmCppConst.kTerrainRows,
    kChunkTexW: flmCppConst.kChunkTexW,
    kChunkTexH: flmCppConst.kChunkTexH,
    kHGridW: flmCppConst.kHGridW,
    kHGridH: flmCppConst.kHGridH,
    kHPadW: flmCppConst.kHPadW,
    kHPadH: flmCppConst.kHPadH,
    kWallTileSize: flmCppConst.kWallTileSize,
    kMaxViewHalfX: flmCppConst.kMaxViewHalfX
  };

  // 5. Extract & transpile FarLandscapeMesh shelf & biome albedo branches directly from C++
  const flmClean = stripCppComments(flmCpp);
  const shelfBlk = extractBraceBlock(flmClean, "if (z > ground_far_z_)");
  const terrainElseStart = flmClean.indexOf("else {", shelfBlk.close);
  if (terrainElseStart < 0) throw new Error("Missing terrain else block in FarLandscapeMesh::BakeChunkData");
  const terrainOpen = flmClean.indexOf("{", terrainElseStart);
  const terrainClose = findMatchingBrace(flmClean, terrainOpen);
  const terrainBlkBody = flmClean.slice(terrainOpen + 1, terrainClose);

  const shelfLines = transpileAlbedoBlock(shelfBlk.body, true);
  const terrainLines = transpileAlbedoBlock(terrainBlkBody, false);

  // 6. Transpile EvalTerrainHeightRaw from sky_model.cpp
  const evalTerrainHeightJs = transpileEvalTerrainHeightRaw(skyModelCpp);

  // 7. Transpile GLSL 4.30 sky shader from shaders/raytrace.comp -> GLSL ES 3.00
  const glslEs3Sky = transpileSkyGlslToEs3(raytraceComp);

  const output = `// AUTO-GENERATED BY web/tools/cpp2js.js FROM C++/GLSL SOURCES - DO NOT EDIT
// Deterministic compilation of constants, tables, terrain/sky math, biome baking & GLSL ES 3.00 sky.

const CPP_CONST = ${JSON.stringify(cppConst)};
const CPP_POD_STATS = ${JSON.stringify(podStats)};
const CPP_BLOCK_CATALOG = ${JSON.stringify(blockCatalog)};
const CPP_WORLD_GEN_SPECS = ${JSON.stringify(worldGenSpecs)};
const CPP_POD_LIVERIES = ${JSON.stringify(podLiveries)};
const CPP_SKY_CONSTANTS = ${JSON.stringify(skyConstants)};
const CPP_SKY_KEYS = ${JSON.stringify(skyKeys)};
const CPP_FAR_LANDSCAPE_CONST = ${JSON.stringify(flmConst)};

// --- Compiled math helpers (bit-identical 32-bit unsigned & 64-bit coord hash) ---
function cppFmod(x, y) { return x - Math.trunc(x / y) * y; }
function cppClamp(x, lo, hi) { return x < lo ? lo : (x > hi ? hi : x); }
function cppSaturate(x) { return x < 0.0 ? 0.0 : (x > 1.0 ? 1.0 : x); }
function cppSmoothStep(e0, e1, x) {
  const t = cppSaturate((x - e0) / (e1 - e0));
  return t * t * (3.0 - 2.0 * t);
}
function cppMix3(a, b, t) {
  return [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t];
}
function cppMix3In(dst, b, t) {
  dst[0] += (b[0] - dst[0]) * t;
  dst[1] += (b[1] - dst[1]) * t;
  dst[2] += (b[2] - dst[2]) * t;
  return dst;
}
function cppScale3(a, s) {
  return [a[0] * s, a[1] * s, a[2] * s];
}
function cppTerrainGaussD(dx, dz, rx, rz) {
  const u = dx / rx;
  const v = dz / rz;
  const q = u * u + v * v;
  if (q > 14.0) return 0.0;
  return Math.exp(-q);
}
function cppSkyPcg(v) {
  const state = (Math.imul(v >>> 0, 747796405) + 2891336453) >>> 0;
  const word = Math.imul(((state >>> ((state >>> 28) + 4)) ^ state) >>> 0, 277803737) >>> 0;
  return ((word >>> 22) ^ word) >>> 0;
}
function cppHash2DCoordU32(ix, iy, s_lo, s_hi, salt) {
  const uxLo = (ix | 0) >>> 0;
  const uxHi = (Math.floor(ix / 4294967296.0) | 0) >>> 0;
  const uyLo = (iy | 0) >>> 0;
  const uyHi = (Math.floor(iy / 4294967296.0) | 0) >>> 0;
  let h = cppSkyPcg((uxLo ^ (salt >>> 0)) >>> 0);
  h = cppSkyPcg((h ^ uxHi) >>> 0);
  h = cppSkyPcg((h ^ ((uyLo + 0x9E3779B9) >>> 0)) >>> 0);
  h = cppSkyPcg((h ^ uyHi) >>> 0);
  h = cppSkyPcg((h ^ (s_lo >>> 0)) >>> 0);
  h = cppSkyPcg((h ^ (s_hi >>> 0)) >>> 0);
  return h;
}
function cppHash2DCoord(ix, iy, s_lo, s_hi, salt) {
  return cppHash2DCoordU32(ix, iy, s_lo, s_hi, salt) * (1.0 / 4294967296.0);
}
function cppSkyNoise2D(x, y, s_lo, s_hi, salt) {
  const ix_d = Math.floor(x), iy_d = Math.floor(y);
  const fx = x - ix_d, fy = y - iy_d;
  const ux = fx * fx * (3.0 - 2.0 * fx);
  const uy = fy * fy * (3.0 - 2.0 * fy);
  const a = cppHash2DCoord(ix_d, iy_d, s_lo, s_hi, salt);
  const b = cppHash2DCoord(ix_d + 1, iy_d, s_lo, s_hi, salt);
  const c = cppHash2DCoord(ix_d, iy_d + 1, s_lo, s_hi, salt);
  const d = cppHash2DCoord(ix_d + 1, iy_d + 1, s_lo, s_hi, salt);
  const ab = a + (b - a) * ux;
  const cd = c + (d - c) * ux;
  return ab + (cd - ab) * uy;
}
function cppSkyFbm2D(x, y, s_lo, s_hi, salt, octaves) {
  let sum = 0.0, amp = 0.5, norm = 0.0;
  for (let o = 0; o < octaves; o++) {
    sum += amp * cppSkyNoise2D(x, y, s_lo, s_hi, (salt + Math.imul(o, 0x1003)) >>> 0);
    norm += amp;
    x = x * 2.02 + 13.7;
    y = y * 2.02 + 7.3;
    amp *= 0.5;
  }
  return sum / norm;
}
function cppSkyRidge2D(x, y, s_lo, s_hi, salt, octaves) {
  let sum = 0.0, amp = 0.5, norm = 0.0;
  for (let o = 0; o < octaves; o++) {
    const r = 1.0 - Math.abs(cppSkyNoise2D(x, y, s_lo, s_hi, (salt + Math.imul(o, 0x2017)) >>> 0) * 2.0 - 1.0);
    sum += amp * r * r;
    norm += amp;
    const nx = x * 1.95 - y * 0.45 + 11.3;
    const ny = x * 0.45 + y * 1.95 + 5.7;
    x = nx;
    y = ny;
    amp *= 0.5;
  }
  return sum / norm;
}

// --- Compiled from src/render/sky_model.cpp ---
${evalTerrainHeightJs}

function cppTerrainHeight(surface_y, ground_far_z, s_lo, s_hi, x, z) {
  return cppEvalTerrainHeightRaw(surface_y, ground_far_z, s_lo, s_hi, x, z);
}
function cppEvalSunCylinderUnit(hours) {
  hours = cppFmod(hours, 24.0);
  if (hours < 0.0) hours += 24.0;
  const halfAngle = CPP_SKY_CONSTANTS.kSunOrbitHalfAngleDeg * (CPP_CONST.kPi / 180.0);
  const th = (hours - 6.0) / 12.0 * CPP_CONST.kPi;
  const phi = halfAngle * Math.sin(th);
  const x_over_r = -halfAngle * Math.cos(th);
  return [x_over_r, Math.sin(phi), -Math.cos(phi)];
}
function cppComputeSunDirection(hours) {
  const u = cppEvalSunCylinderUnit(hours);
  const l = Math.hypot(u[0], u[1], u[2]);
  return l > 1e-12 ? [u[0] / l, u[1] / l, u[2] / l] : [0.0, 0.0, -1.0];
}
function cppComputeVirtualSunPosition(sunPos1au, camPos, targetPos) {
  const dx = sunPos1au[0] - camPos[0], dy = sunPos1au[1] - camPos[1], dz = sunPos1au[2] - camPos[2];
  const l = Math.hypot(dx, dy, dz);
  const ux = l > 1e-12 ? dx / l : 0.0;
  const uy = l > 1e-12 ? dy / l : 0.0;
  const uz = l > 1e-12 ? dz / l : -1.0;
  const targetDist = Math.hypot(targetPos[0] - camPos[0], targetPos[1] - camPos[1], targetPos[2] - camPos[2]);
  const dEff = Math.max(CPP_SKY_CONSTANTS.kSunLookMinDistMeters, CPP_SKY_CONSTANTS.kSunLookDistScale * targetDist);
  return [camPos[0] + ux * dEff, camPos[1] + uy * dEff, camPos[2] + uz * dEff];
}
function cppComputeSunPositionD(surface_y, hours) {
  const cyl = cppEvalSunCylinderUnit(hours);
  const sea_y = surface_y + CPP_SKY_CONSTANTS.kSeaLevelOffset;
  const r_earth = CPP_SKY_CONSTANTS.kOceanCylinderRadius;
  return [
    cyl[0] * CPP_SKY_CONSTANTS.kSunOrbitRadiusMeters,
    (sea_y - r_earth) + cyl[1] * CPP_SKY_CONSTANTS.kSunOrbitRadiusMeters,
    cyl[2] * CPP_SKY_CONSTANTS.kSunOrbitRadiusMeters
  ];
}
function cppCloudSeedFromWorldSeed(worldSeedBigInt) {
  const ws = BigInt(worldSeedBigInt);
  const lo = Number(ws & 0xFFFFFFFFn) >>> 0;
  const hi = Number((ws >> 32n) & 0xFFFFFFFFn) >>> 0;
  const h = cppSkyPcg((lo ^ cppSkyPcg((hi + 0x9E3779B9) >>> 0)) >>> 0);
  return (h & 0x00FFFFFF) * (1024.0 / 16777216.0);
}

// --- Compiled from src/world/terrain/far_landscape_mesh.cpp ---
function cppCurvedSeaY(sea_y0, z) {
  return sea_y0 - (z * z) / (2.0 * CPP_SKY_CONSTANTS.kOceanCylinderRadius);
}
const cppFlmHash2D = cppHash2DCoord;
const cppFlmNoise2D = cppSkyNoise2D;
const cppFlmFbm2D = cppSkyFbm2D;

function cppEvalShelfAlbedo(x, z, slab_back_z, ground_far_z, s_lo, s_hi, outRgb) {
  let albedo;
  ${shelfLines.join("\n  ")}
  outRgb[0] = albedo[0];
  outRgb[1] = albedo[1];
  outRgb[2] = albedo[2];
}
function cppEvalTerrainBiomeAlbedo(x, z, hc, nx, ny, nz, surface_y, sea_y, ground_far_z, s_lo, s_hi, outRgb) {
  let albedo;
  ${terrainLines.join("\n  ")}
  outRgb[0] = albedo[0];
  outRgb[1] = albedo[1];
  outRgb[2] = albedo[2];
}

// --- Compiled from shaders/raytrace.comp (GLSL 4.30 -> GLSL ES 3.00) ---
const CPP_GLSL_ES3_SKY_SRC = ${JSON.stringify(glslEs3Sky)};
`;

  // Guarantee strict 7-bit ASCII
  if (/[^\x00-\x7F]/.test(output)) {
    throw new Error("Generated 00-generated-from-cpp.js contains non-ASCII characters");
  }

  fs.writeFileSync(OUT_FILE, output, "utf8");
  return { outFile: OUT_FILE, bytes: Buffer.byteLength(output, "utf8") };
}

module.exports = { generate };

if (require.main === module) {
  const res = generate();
  console.log("Generated " + path.relative(ROOT_DIR, res.outFile) + " (" + (res.bytes / 1024).toFixed(1) + " KB)");
}
