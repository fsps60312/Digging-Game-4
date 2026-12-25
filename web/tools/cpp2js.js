#!/usr/bin/env node
// Compact zero-dependency build compiler for Digging Game 4 Web:
// 1) Compiles shaders/raytrace.comp SkyPcg..SkyBackdrop -> GLSL ES 3.00 & WGSL.
// 2) Deflate-compresses & base64-embeds build/wasm/dg4_engine.wasm (built by wasi-sdk clang++).
"use strict";
const fs = require("fs"), path = require("path"), zlib = require("zlib");
const WEB_DIR = path.resolve(__dirname, ".."), ROOT_DIR = path.resolve(WEB_DIR, "..");
const WASM_PATH = path.join(ROOT_DIR, "build", "wasm", "dg4_engine.wasm");
const OUT_FILE = path.join(WEB_DIR, "src", "00-generated-from-cpp.js");
const read = rel => fs.readFileSync(path.join(ROOT_DIR, rel), "utf8").replace(/\r\n/g, "\n");

function matchDelim(s, open, oc = "{", cc = "}") {
  let d = 0, i = open, n = s.length;
  while (i < n) {
    const c = s[i];
    if (c === oc) d++; else if (c === cc && --d === 0) return i;
    i++;
  }
  throw new Error(`Unmatched ${oc} at ${open}`);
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
const glslTypeToWgsl = t => ({ uint:"u32", int:"i32", float:"f32", bool:"bool", vec2:"vec2<f32>", vec3:"vec3<f32>", vec4:"vec4<f32>", ivec3:"vec3<i32>", void:"void" }[t] || t);
function rewriteTernary(s) {
  let g = 0;
  while (s.includes("?") && g++ < 64) {
    const q = s.indexOf("?");
    let d = 0, col = -1;
    for (let i = q + 1; i < s.length; i++) {
      const c = s[i];
      if (c === "(") d++; else if (c === ")") d--;
      else if (c === "?" && d === 0) d++;
      else if (c === ":" && d === 0) { col = i; break; }
      else if (c === ":" && d > 0) d--;
    }
    if (col < 0) break;
    d = 0; let st = 0;
    for (let i = q - 1; i >= 0; i--) {
      const c = s[i];
      if (c === ")") d++; else if (c === "(") { if (d === 0) { st = i + 1; break; } d--; }
      else if (d === 0 && (c === "=" || c === "," || c === ";")) { st = i + 1; break; }
    }
    d = 0; let en = s.length;
    for (let i = col + 1; i < s.length; i++) {
      const c = s[i];
      if (c === "(") d++; else if (c === ")") { if (d === 0) { en = i; break; } d--; }
      else if (d === 0 && (c === "," || c === ";")) { en = i; break; }
    }
    const cond = s.slice(st, q).trim();
    s = s.slice(0, st) + `select(${rewriteTernary(s.slice(col + 1, en).trim())}, ${rewriteTernary(s.slice(q + 1, col).trim())}, ${cond})` + s.slice(en);
  }
  return s;
}
function joinWgslStmts(body) {
  const out = []; let buf = "", pd = 0;
  for (const rawL of body.split("\n")) {
    const l = rawL.trim(); if (!l) continue;
    buf = buf ? (buf + " " + l) : l;
    for (const ch of l) { if (ch === "(") pd++; else if (ch === ")") pd--; }
    const last = l[l.length - 1];
    if (pd <= 0 && (last === ";" || last === "{" || last === "}")) { out.push(buf); buf = ""; pd = 0; }
  }
  if (buf) out.push(buf);
  return out;
}
function toWgsl(raw) {
  let s = raw.replace(/\b(\d+\.\d*(?:e[+-]?\d+)?|\.\d+(?:e[+-]?\d+)?|\d+e[+-]?\d+)[fF]\b/gi, "$1")
    .replace(/\bFLT_MAX\b/g, "MISS_T")
    .replace(/\bu_sky_enabled\s*==\s*0\b/g, "(u.sun_dir.w <= 0.5)")
    .replace(/\bu_sky_enabled\s*!=\s*0\b/g, "(u.sun_dir.w > 0.5)")
    .replace(/\bu_sky_(sun_dir|sun_color|sun_tint|moon_dir|moon_color|ambient|zenith|horizon|cloud_color)\b(?!\.)/g, "u.$1.xyz")
    .replace(/\bu_sky_(sun_dir|sun_color|sun_tint|moon_dir|moon_color|ambient|zenith|horizon|cloud_color)\b(?=\.)/g, "u.$1")
    .replace(/\bu_sky_(params|geom|event_a|event_b)\b/g, "u.sky_$1")
    .replace(/\bu_sky_(sun_sphere|sun_pose|sun_eyes|sun_face)\b/g, "u.$1")
    .replace(/\batan\(/g, "atan2(")
    .replace(/\bconst\s+float\s+(SKY_\w+)\s*=\s*([^;]+);/g, "const $1: f32 = $2;");
  const out = [], ptrFns = new Map();
  let pos = 0;
  while (pos < s.length) {
    while (pos < s.length && /\s/.test(s[pos])) pos++;
    if (pos >= s.length) break;
    if (s.startsWith("const SKY_", pos)) {
      const semi = s.indexOf(";", pos); out.push(s.slice(pos, semi + 1)); pos = semi + 1; continue;
    }
    const open = s.indexOf("{", pos); if (open < 0) break;
    const hdr = s.slice(pos, open).trim(), close = matchDelim(s, open), bodyRaw = s.slice(open + 1, close);
    pos = close + 1;
    const hm = hdr.match(/^(\w+)\s+(\w+)\s*\(([\s\S]*)\)$/);
    if (!hm) throw new Error("Cannot parse GLSL function header: " + hdr);
    const [, retT, fnName, rawParams] = hm;
    const outPtrParams = [], valParams = [], ptrFlags = [];
    const wgslParams = rawParams.split(",").map(p => p.trim()).filter(Boolean).map(p => {
      const pm = p.match(/^(?:(in|out|inout)\s+)?(\w+)\s+(\w+)$/);
      const qual = pm[1] || "in", ty = glslTypeToWgsl(pm[2]), nm = pm[3];
      const isPtr = qual === "out" || qual === "inout";
      ptrFlags.push(isPtr);
      if (isPtr) { outPtrParams.push(nm); return `${nm}: ptr<function, ${ty}>`; }
      valParams.push(nm); return `${nm}: ${ty}`;
    });
    if (ptrFlags.some(Boolean)) ptrFns.set(fnName, ptrFlags);
    const shadows = valParams.filter(vp => new RegExp(`(?<![=!<>])\\b${vp}\\s*(?:=(?!=)|\\+=|-=|\\*=|/=)`).test(bodyRaw));
    let body = bodyRaw;
    for (const vp of shadows) body = body.replace(new RegExp(`\\b${vp}\\b`, "g"), `${vp}_l`);
    const lines = joinWgslStmts(body).map(l => {
      if (l.startsWith("for (int o = 0; o < octaves; ++o)")) {
        return "for (var o: i32 = 0; o < 6; o++) {\nif (o >= octaves) { break; }";
      }
      l = l.replace(/^for\s*\(\s*int\s+(\w+)\s*=\s*([^;]+);\s*([^;]+);\s*\+\+(\w+)\s*\)/, "for (var $1: i32 = $2; $3; $4++)");
      const dm = l.match(/^(const\s+)?(uint|int|float|bool|vec2|vec3|vec4|ivec3)\s+([\s\S]+);$/);
      if (dm) {
        const kw = dm[1] ? "let" : "var", ty = glslTypeToWgsl(dm[2]);
        return splitTop(dm[3]).map(d => {
          const eq = d.indexOf("=");
          return `${kw} ${d.slice(0, eq).trim()}: ${ty} = ${rewriteTernary(d.slice(eq + 1).trim())};`;
        }).join(" ");
      }
      const ifm = l.match(/^(if\s*\((?:[^()]|\((?:[^()]|\([^()]*\))*\))*\))\s+([^{][\s\S]*)$/);
      return ifm ? `${ifm[1]} { ${rewriteTernary(ifm[2])} }` : rewriteTernary(l);
    }).filter(Boolean).join("\n");
    let wBody = rewriteTernary(lines)
      .replace(/\buint\s*\(/g, "bitcast<u32>(").replace(/\bint\s*\(/g, "i32(")
      .replace(/\bfloat\s*\(/g, "f32(").replace(/\bivec3\s*\(/g, "vec3<i32>(")
      .replace(/\bvec([234])\s*\(/g, "vec$1<f32>(")
      .replace(/vec3<f32>\(c\)\s*\+\s*0\.5/g, "vec3<f32>(c) + vec3<f32>(0.5)")
      .replace(/\)\s*-\s*0\.5\)\s*\*\s*(0\.65|0\.6)\b/g, ") - vec3<f32>(0.5)) * $1");
    if (/\bvar\s+u\s*:/.test(wBody)) wBody = wBody.replace(/(?<![.\w])u(?![.\w])/g, "u_v");
    for (const op of outPtrParams) wBody = wBody.replace(new RegExp(`\\b${op}\\b`, "g"), `(*${op})`);
    for (const [callee, flags] of ptrFns.entries()) {
      wBody = replaceCall(wBody, callee, args => `${callee}(${args.map((a, i) => flags[i] ? `&${a}` : a).join(", ")})`);
    }
    const hs = shadows.map(vp => `var ${vp}_l = ${vp};`).join("\n");
    const retWgsl = retT === "void" ? "" : ` -> ${glslTypeToWgsl(retT)}`;
    out.push(`fn ${fnName}(${wgslParams.join(", ")})${retWgsl} {\n${hs ? hs + "\n" : ""}${wBody}\n}`);
  }
  return out.join("\n\n");
}

function generate() {
  if (!fs.existsSync(WASM_PATH)) {
    throw new Error("Missing " + WASM_PATH + " (run `make wasm` first with wasi-sdk clang++).");
  }
  const wasmBuf = fs.readFileSync(WASM_PATH);
  const wasmDeflate = zlib.deflateRawSync(wasmBuf, { level: 9 });
  const rawSkyGlsl = extractSkyGlsl(read("shaders/raytrace.comp"));
  const output = `// AUTO-GENERATED BY web/tools/cpp2js.js FROM build/wasm/dg4_engine.wasm & shaders/raytrace.comp - DO NOT EDIT
const DG4_WASM_DEFLATE_B64=${JSON.stringify(wasmDeflate.toString("base64"))};
const CPP_GLSL_ES3_SKY_SRC=${JSON.stringify(toGlslEs3(rawSkyGlsl))};
const CPP_WGSL_SKY_SRC=${JSON.stringify(toWgsl(rawSkyGlsl))};
`;
  if (/[^\x00-\x7F]/.test(output)) throw new Error("Non-ASCII in generated output");
  fs.writeFileSync(OUT_FILE, output, "utf8");
  return { outFile: OUT_FILE, bytes: Buffer.byteLength(output, "utf8"), wasmBytes: wasmBuf.length, deflateBytes: wasmDeflate.length };
}
module.exports = { generate };
if (require.main === module) {
  const r = generate();
  console.log(`Generated ${path.relative(ROOT_DIR, r.outFile)} (${(r.bytes / 1024).toFixed(1)} KB; wasm=${(r.wasmBytes / 1024).toFixed(1)} KB, deflate=${(r.deflateBytes / 1024).toFixed(1)} KB)`);
}
