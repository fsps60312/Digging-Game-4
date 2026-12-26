#!/usr/bin/env node
// Headless verification suite for Digging Game 4 WebAssembly + WebGPU/WebGL2 web preview & Blogspot snippet.
const assert = require("assert");
const fs = require("fs");
const path = require("path");

const rootDir = path.resolve(__dirname, "..");
const indexPath = path.join(__dirname, "index.html");
const blogPath = path.join(__dirname, "blogspot-post.html");
const srcDir = path.join(__dirname, "src");
const srcFiles = [
  "00-generated-from-cpp.js",
  "01-wasm-world.js",
  "05-renderer-webgl2.js",
  "06-renderer-webgpu.js",
  "07-app.js"
];

function stripShaderComments(src) {
  return src.replace(/\/\*[\s\S]*?\*\//g, "").replace(/\/\/.*$/gm, "");
}
function extractBraceBody(src, sig) {
  const start = src.lastIndexOf(sig);
  assert.ok(start >= 0, "Missing shader function: " + sig);
  const open = src.indexOf("{", start + sig.length);
  assert.ok(open >= 0, "Missing opening brace for: " + sig);
  let depth = 0;
  for (let i = open; i < src.length; i++) {
    if (src[i] === "{") depth++;
    else if (src[i] === "}") {
      depth--;
      if (depth === 0) return src.slice(open, i + 1);
    }
  }
  assert.fail("Unclosed brace in: " + sig);
}
function checkWebSkyBudgets(label, srcText, startTok, endTok, oceanSig, noiseTok, fbmTok, ridgeTok, traceSig) {
  const raw = stripShaderComments(srcText);
  const s0 = raw.indexOf(startTok);
  const s1 = raw.indexOf(endTok, s0);
  assert.ok(s0 >= 0 && s1 > s0, label + " sky section bounds missing");
  const skySec = raw.slice(s0, s1 + endTok.length + 200);
  assert.strictEqual((skySec.match(/\bwhile\s*\(/g) || []).length, 0, label + " sky section must have 0 while loops");
  let maxForBound = 0;
  const forRe = /\bfor\s*\(([^;]*);([^;]*);[^)]*\)/g;
  for (let m; (m = forRe.exec(skySec)) !== null;) {
    const cmp = m[2].match(/<(=)?\s*(\d+)/);
    if (cmp) maxForBound = Math.max(maxForBound, parseInt(cmp[2], 10) + (cmp[1] ? 1 : 0));
  }
  assert.ok(maxForBound <= 16, label + " sky section for-loop bound too high: " + maxForBound);
  const oceanBody = extractBraceBody(raw, oceanSig);
  assert.strictEqual((oceanBody.match(/\b(for|while)\s*\(/g) || []).length, 0, label + " ocean shader must have 0 loops");
  const oceanNoiseCount = (oceanBody.match(new RegExp(noiseTok + "\\s*\\(", "g")) || []).length;
  assert.ok(oceanNoiseCount <= 4, label + " ocean noise2 count too high: " + oceanNoiseCount);
  assert.strictEqual(oceanBody.includes(fbmTok + "("), false, label + " ocean must not call " + fbmTok);
  assert.strictEqual(oceanBody.includes(ridgeTok + "("), false, label + " ocean must not call " + ridgeTok);
  const traceBody = extractBraceBody(raw, traceSig);
  assert.ok(traceBody.includes("layer < 8") || traceBody.includes("layer: i32 = 0; layer < 8"),
            label + " raytracer must keep 8-layer translucency cap");
  return { maxForBound, oceanNoiseCount };
}

(async () => {
  // 1. Verify root VERSION (SemVer 2.0.0) and both HTML bundles
  const versionStr = fs.readFileSync(path.join(rootDir, "VERSION"), "utf8").trim();
  assert.ok(/^(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)(?:-(?:0|[1-9]\d*|\d*[a-zA-Z-][0-9a-zA-Z-]*)(?:\.(?:0|[1-9]\d*|\d*[a-zA-Z-][0-9a-zA-Z-]*))*)?(?:\+[0-9a-zA-Z-]+(?:\.[0-9a-zA-Z-]+)*)?$/.test(versionStr),
            "Root VERSION must be valid SemVer 2.0.0: " + versionStr);
  const indexHtml = fs.readFileSync(indexPath, "utf8");
  const blogHtml = fs.readFileSync(blogPath, "utf8");
  assert.ok(indexHtml.includes('const DG4_VERSION = "' + versionStr + '";'), "web/index.html must embed exact DG4_VERSION");
  assert.ok(blogHtml.includes('const DG4_VERSION = "' + versionStr + '";'), "web/blogspot-post.html must embed exact DG4_VERSION");
  assert.ok(indexHtml.includes("v" + versionStr) && blogHtml.includes("v" + versionStr), "Both HTML files must display v" + versionStr);
  assert.ok(Buffer.byteLength(indexHtml) < 512 * 1024, "web/index.html must stay < 512 KB");
  assert.ok(Buffer.byteLength(blogHtml) < 512 * 1024, "web/blogspot-post.html must stay < 512 KB");

  const idxMatch = indexHtml.match(/<script>([\s\S]*?)<\/script>/);
  const blogMatch = blogHtml.match(/<script>([\s\S]*?)<\/script>/);
  assert.ok(idxMatch && blogMatch, "Both HTML files must contain a <script> block");
  new Function(idxMatch[1]);
  new Function(blogMatch[1]);
  console.log("[PASS] JS syntax OK (index.html=" + (Buffer.byteLength(indexHtml) / 1024).toFixed(1) +
              " KB, blogspot-post.html=" + (Buffer.byteLength(blogHtml) / 1024).toFixed(1) + " KB)");

  // 2. Verify Blogspot safety invariants
  assert.ok(blogMatch[1].includes("//<![CDATA[") && blogMatch[1].includes("//]]>"),
            "blogspot-post.html must wrap script in //<![CDATA[ ... //]]>");
  assert.ok(!/[^\x00-\x7F]/.test(blogMatch[1]), "blogspot-post.html <script> must be pure 7-bit ASCII");
  assert.ok(blogHtml.includes("https://fsps60312.github.io/Digging-Game-4/assets/"), "GitHub Pages host missing");
  assert.ok(blogHtml.includes("https://raw.githubusercontent.com/fsps60312/Digging-Game-4/main/assets/"), "raw fallback host missing");
  assert.ok(indexHtml.includes("../docs/versions/index.html"), "web/index.html missing interactive changelog link");
  assert.ok(blogHtml.includes("https://fsps60312.github.io/Digging-Game-4/docs/versions/index.html"), "blogspot-post.html missing interactive changelog link");
  assert.ok(blogHtml.includes("precision highp sampler2D;"), "WebGL2 must declare precision highp sampler2D");
  assert.ok(blogHtml.includes("#dg4-root"), "CSS must be scoped under #dg4-root");
  for (const id of ["dg4-power", "dg4-log-btn", "dg4-log-dl", "dg4-log-copy", "dg4-log-view"]) {
    assert.ok(indexHtml.includes(`id="${id}"`), "web/index.html missing UI #" + id);
    assert.ok(blogHtml.includes(`id="${id}"`), "web/blogspot-post.html missing UI #" + id);
  }
  const appSrc = fs.readFileSync(path.join(srcDir, "07-app.js"), "utf8");
  for (const tok of ["cancelAnimationFrame", "visibilitychange", "document.activeElement === stage", "Backslash"]) {
    assert.ok(appSrc.includes(tok), "web/src/07-app.js missing required token: " + tok);
  }
  assert.ok(indexHtml.includes("cross(dx, u_view)") && !indexHtml.includes("cross(u_view, dx)"), "WebGL2 upright dy");
  assert.ok(indexHtml.includes("cross(dx, u.view)") && !indexHtml.includes("cross(u.view, dx)"), "WebGPU upright dy");
  assert.ok(blogHtml.includes("cross(dx, u_view)") && blogHtml.includes("cross(dx, u.view)"), "Blogspot upright dy");
  console.log("[PASS] Blogspot CDATA, pure 7-bit ASCII, GitHub hosts, camera basis & mobile GLSL invariants OK");

  // 3. Verify referenced assets exist
  const blocksDir = path.join(rootDir, "assets", "textures", "blocks");
  const blockFiles = [
    "Soil.png","Coal.png","Sulfur.png","Copper.png","Iron.png","Crystal.png","Jadeite.png","Silver.png",
    "Gold.png","Emerald.png","Ruby.png","Sapphire.png","Diamond.png","Lava.png","Rock.png","Ground.png"
  ];
  for (const f of blockFiles) assert.ok(fs.existsSync(path.join(blocksDir, f)), "Missing block texture: " + f);
  const stationPaths = [
    ["GasStation", "assets/models/gas_station/GasStation.obj", "assets/models/gas_station/GasStation.mtl"],
    ["OreProcessingZone", "assets/models/ore_processing_zone/OreProcessingZone.obj", "assets/models/ore_processing_zone/OreProcessingZone.mtl"],
    ["MaintenancePlant", "assets/models/maintenance_plant/MaintenancePlant.obj", "assets/models/maintenance_plant/MaintenancePlant.mtl"],
    ["UpgradePlant", "assets/models/upgrade_plant/UpgradePlant.obj", "assets/models/upgrade_plant/UpgradePlant.mtl"],
    ["GroceryStore", "assets/models/grocery_store/GroceryStore.obj", "assets/models/grocery_store/GroceryStore.mtl"],
    ["DangerSign", "assets/models/danger_sign/DangerSign.obj", "assets/models/danger_sign/DangerSign.mtl"]
  ];
  for (const [name, obj, mtl] of stationPaths) {
    assert.ok(fs.existsSync(path.join(rootDir, obj)), "Missing OBJ for " + name);
    assert.ok(fs.existsSync(path.join(rootDir, mtl)), "Missing MTL for " + name);
  }
  console.log("[PASS] All 16 block PNGs + 5 station OBJ/MTL assets exist on disk");

  // 4. Verify deterministic cpp2js (WASM embed + GLSL ES3/WGSL sky compiler)
  const cpp2js = require("./tools/cpp2js");
  const genRun1 = fs.readFileSync(cpp2js.generate().outFile, "utf8");
  const genRun2 = fs.readFileSync(cpp2js.generate().outFile, "utf8");
  assert.strictEqual(genRun1, genRun2, "cpp2js output must be byte-identical across runs");
  assert.ok(!/[^\x00-\x7F]/.test(genRun1), "00-generated-from-cpp.js must be pure 7-bit ASCII");
  console.log("[PASS] cpp2js deterministic & pure 7-bit ASCII output OK (" + (Buffer.byteLength(genRun1) / 1024).toFixed(1) + " KB)");

  // Load bundled modules directly
  const bundle = srcFiles.map(f => fs.readFileSync(path.join(srcDir, f), "utf8")).join("\n") +
    "\nmodule.exports = { World, dg4Log, Dg4Logger, formatTimeOfDay, GL_FS_SRC, WGSL_RT_SRC, CPP_GLSL_ES3_SKY_SRC, CPP_WGSL_SKY_SRC };";
  const mod = { exports: {} };
  new Function("module", "require", "console", "URLSearchParams", "setTimeout", bundle)(mod, require, console, URLSearchParams, setTimeout);
  const api = mod.exports;

  // 5. Instantiate real C++23 WASM World & load all 5 real stations
  const tInit = Date.now();
  const world = await api.World.create(0x20261223CAFEBABEn);
  const initMs = Date.now() - tInit;
  for (let i = 0; i < stationPaths.length; i++) {
    const objTxt = fs.readFileSync(path.join(rootDir, stationPaths[i][1]), "utf8");
    const mtlTxt = fs.readFileSync(path.join(rootDir, stationPaths[i][2]), "utf8");
    assert.strictEqual(world.loadStationText(i, objTxt, mtlTxt), true, "Station load failed: " + stationPaths[i][0]);
  }
  assert.strictEqual(world.stationsLoaded, 6, "All 5 stations + DangerSign must load into WASM");
  console.log("[PASS] WASM World initialized & loaded all 5 OBJ/MTL stations + DangerSign (init=" + initMs + " ms)");

  // 5z. Verify Dg4Logger captures native C++ WASM logs & ring-buffer boot pinning
  const wasmLogTxt = api.dg4Log.exportText({ backend: "headless-test", tris: 0 });
  assert.ok(wasmLogTxt.includes("filesystem disabled on wasm"), "Dg4Logger must capture native C++ WASM logs");
  assert.ok(wasmLogTxt.includes("[WASM]"), "WASM logs must carry [WASM] tag");
  assert.ok(wasmLogTxt.includes("backend: headless-test"), "exportText must include snapshot metadata");
  {
    const lg = new api.Dg4Logger(10, 3);
    lg.info("BOOT", "pinned-0"); lg.info("BOOT", "pinned-1"); lg.warn("BOOT", "pinned-2");
    for (let i = 0; i < 12; i++) lg.error("TEST", "mid-" + i);
    const txt = lg.exportText({});
    assert.ok(txt.includes("pinned-0") && txt.includes("pinned-2"), "Boot entries must stay pinned");
    assert.strictEqual(lg.droppedCount, 5, "Ring buffer must track dropped mid-session entries");
    assert.ok(txt.includes("mid-11") && !txt.includes("mid-0\n"), "Ring buffer must retain newest entries");
    console.log("[PASS] Dg4Logger WASM forwarding, snapshot formatting & ring-buffer boot pinning OK");
  }

  // 5a. Procedural Pod liveries (0..2) from native C++
  const liverySamples = [];
  for (let i = 0; i < 3; i++) {
    world.setLivery(i);
    const sp = world.pod.liveryTextures.sidePos;
    const rf = world.pod.liveryTextures.roof;
    assert.strictEqual(sp.length, 256 * 256 * 4, "Livery sidePos must be 256x256 RGBA8");
    assert.strictEqual(rf.length, 256 * 256 * 4, "Livery roof must be 256x256 RGBA8");
    let diff = 0;
    for (let p = 0; p < sp.length; p += 256) if (sp[p] !== sp[0]) diff++;
    assert.ok(diff > 50, "Livery " + i + " should be non-uniform");
    liverySamples.push(sp[1000] + "," + sp[1001] + "," + sp[1002]);
  }
  assert.ok(new Set(liverySamples).size >= 2, "Liveries must differ across presets");
  world.setLivery(0);
  console.log("[PASS] Native C++ WASM Pod liveries (0..2) OK");

  // 5b. DiggingGame2WorldGenerator parity checks
  const ex = world.ex;
  for (const sx of [-30, -15, 0, 15, 30]) {
    assert.strictEqual(ex.dg4_sample_world_gen(sx, -5), 16, "Station foundation must be Ground at gx=" + sx);
  }
  assert.strictEqual(ex.dg4_sample_world_gen(1, -5), 1, "Surface non-station cell must be Soil");
  assert.strictEqual(ex.dg4_sample_world_gen(0, -4), 0, "Above surface must be Empty sky");
  assert.strictEqual(ex.dg4_sample_world_gen(-51, -10), 16, "Left border must be Ground");
  assert.strictEqual(ex.dg4_sample_world_gen(50, -10), 16, "Right border must be Ground");
  let caves = 0, samples = 0;
  for (let gy = -6; gy >= -105; gy--) {
    for (let gx = -25; gx < 25; gx++) { samples++; if (ex.dg4_sample_world_gen(gx, gy) === 0) caves++; }
  }
  const caveRatio = caves / samples;
  assert.ok(caveRatio > 0.16 && caveRatio < 0.24, "Cave ratio out of bounds: " + caveRatio);
  console.log("[PASS] Native C++ DG2 world generator OK (cave_ratio=" + caveRatio.toFixed(4) + ")");

  // 5c. Day/night cycle, constant sun GPU radius & sky events
  world.setTimeOfDay(6.4); world.buildFrame(false);
  assert.ok(world.sky.sun_dir[0] < 0 && world.sky.sun_sphere[3] === 100.0, "Dawn sky OK");
  world.setTimeOfDay(12.0); world.buildFrame(false);
  assert.ok(world.sky.sun_dir[1] > 0.8 && world.sky.night < 0.05 && world.sky.sun_sphere[3] === 100.0, "Noon sky OK");
  world.setTimeOfDay(17.6); world.buildFrame(false);
  assert.ok(world.sky.sun_dir[0] > 0 && world.sky.sun_sphere[3] === 100.0, "Sunset sky OK");
  world.setTimeOfDay(23.5); world.buildFrame(false);
  assert.ok(world.sky.sun_color[0] === 0 && world.sky.night > 0.9 && world.sky.moon_dir[1] > 0 && world.sky.sun_sphere[3] === 100.0, "Night sky OK");
  world.setTimeOfDay(15.0);
  ex.dg4_trigger_sky_event(2, 120000.0);
  world.advance(1 / 30, { thrust: false, brake: false, left: false, right: false });
  world.buildFrame(false);
  assert.strictEqual(world.sky.sky_event_b[2], 2, "Triggered fireworks sky event must be active");
  assert.ok(Math.abs(world.sky.sky_event_a[0] - 120000.0) < 1000.0, "Sky event must anchor near requested X");
  console.log("[PASS] Native C++ day/night cycle, cute sun & viewport-anchored sky events OK");

  // 5d. Physics settling, driving onto Soil (past Ground gx=0), vertical digging & zero-copy BVH2/BVH4
  world.reset();
  for (let i = 0; i < 180; i++) world.advance(1 / 60, { thrust: false, brake: false, left: false, right: false });
  world.buildFrame(false);
  const settleY = world.pod.position[1];
  assert.ok(settleY > -26.0 && settleY < -19.0, "Pod should settle on surface: y=" + settleY);
  const startX = world.pod.position[0];
  for (let i = 0; i < 150; i++) world.advance(1 / 60, { thrust: false, brake: false, left: false, right: true });
  world.buildFrame(false);
  const driveX = world.pod.position[0];
  assert.ok(driveX > startX + 6.0 && driveX > 6.5, "Pod should drive onto Soil (gx>=1): startX=" + startX + " driveX=" + driveX);
  for (let i = 0; i < 300; i++) world.advance(1 / 60, { thrust: false, brake: true, left: false, right: false });
  world.buildFrame(false);
  const digY = world.pod.position[1];
  assert.ok(digY < settleY - 3.0, "Pod should dig downward into Soil: settleY=" + settleY + " digY=" + digY);

  world.buildFrame(false);
  // Regression check: textured block materials must use neutral white (1,1,1) diffuse (not default green),
  // and soil_back_wall must use (0.52,0.52,0.52).
  let whiteBlockMtls = 0, wallMtls = 0;
  for (let i = 0; i < world.mtlCount; i++) {
    const o = i * 12;
    const texId = world.mtlFlat[o + 7];
    const dr = world.mtlFlat[o + 4], dg = world.mtlFlat[o + 5], db = world.mtlFlat[o + 6];
    if (texId >= 0 && texId <= 15) {
      if (texId === 0 && dr < 0.9) {
        assert.ok(Math.abs(dr - 0.52) < 1e-4 && Math.abs(dg - 0.52) < 1e-4 && Math.abs(db - 0.52) < 1e-4,
          "soil_back_wall diffuse must be 0.52x gray: " + [dr, dg, db]);
        wallMtls++;
      } else {
        assert.ok(Math.abs(dr - 1.0) < 1e-4 && Math.abs(dg - 1.0) < 1e-4 && Math.abs(db - 1.0) < 1e-4,
          "Block material tex_id=" + texId + " diffuse must be (1,1,1), got: " + [dr, dg, db]);
        whiteBlockMtls++;
      }
    }
  }
  assert.ok(whiteBlockMtls >= 16, "Expected >=16 neutral white block materials, got " + whiteBlockMtls);
  assert.strictEqual(wallMtls, 1, "Expected exactly 1 soil_back_wall material");
  assert.ok(world.bvh.triCount > 500 && world.bvh.nodeCount > 50, "BVH2 build valid");
  assert.strictEqual(world.bvh.bvhData.length, world.bvh.nodeCount * 8, "BVH2 zero-copy length");
  assert.strictEqual(world.bvh.triGeomData.length, world.bvh.triCount * 12, "Geom RGBA32F length");
  assert.strictEqual(world.bvh.triAttrData.length, world.bvh.triCount * 20, "Attr RGBA32F length");
  world.buildFrame(true);
  assert.ok(world.bvh.node4Count > 20, "BVH4 build valid");
  assert.strictEqual(world.bvh.bvh4Raw.byteLength, world.bvh.node4Count * 64, "BVH4 zero-copy 64B");
  assert.strictEqual(world.bvh.triGeom36.length, world.bvh.triCount * 9, "Geom36 zero-copy length");
  assert.strictEqual(world.bvh.triAttr80Raw.byteLength, world.bvh.triCount * 80, "Attr80 zero-copy 80B");
  console.log("[PASS] Native C++ WASM physics, driving, digging & zero-copy BVH2/BVH4 OK (tris=" +
              world.bvh.triCount + ", bvh2=" + world.bvh.nodeCount + ", bvh4=" + world.bvh.node4Count +
              ", driveX=" + driveX.toFixed(2) + ", digY=" + digY.toFixed(2) + ")");

  // 5e. Golden terrain heights & 18-slot 96x256 RGBA8 biome textures
  const goldenHeights = [
    [0.0, -400.0, -23.074113846],
    [150.0, -750.0, -23.967159271],
    [-320.0, -280.0, 48.869358063],
    [-85000.0, -520.0, 2.525879860],
    [120000.0, -610.0, -5.208347321],
    [0.0, -20.0, -24.000000000]
  ];
  for (const [gx, gz, expH] of goldenHeights) {
    const gotH = ex.dg4_eval_terrain_height(gx, gz);
    assert.ok(Math.abs(gotH - expH) < 1e-6, "TerrainHeight mismatch (" + gx + "," + gz + "): got=" + gotH + " exp=" + expH);
  }
  let occupiedSlots = 0, texturedDiff = 0;
  for (let s = 0; s < 18; s++) {
    const slot = world.farLandscape.slots[s];
    assert.strictEqual(slot.pixels.length, 96 * 256 * 4, "Slot " + s + " must be 96x256 RGBA8");
    if (slot.version > 0) {
      occupiedSlots++;
      for (let k = 4; k < slot.pixels.length; k += 256) {
        if (slot.pixels[k] !== slot.pixels[0] || slot.pixels[k + 1] !== slot.pixels[1]) texturedDiff++;
      }
    }
  }
  assert.ok(occupiedSlots >= 10 && occupiedSlots <= 18, "Expected 10..18 textured slots, got " + occupiedSlots);
  assert.ok(texturedDiff > 500, "Baked biome textures must be non-uniform");
  // Verify exact chunk-0 golden biome texels (slot 5 corresponds to chunk ix=0 in prewarm -5..4)
  const chkTexel = (label, iy, ix, expRgb) => {
    const px = world.farLandscape.slots[5].pixels;
    const o = (iy * 96 + ix) * 4;
    for (let c = 0; c < 3; c++) {
      const got = px[o + c] / 255.0;
      assert.ok(Math.abs(got - expRgb[c]) <= 1.01 / 255.0, label + " c=" + c + " got=" + got.toFixed(4) + " exp=" + expRgb[c].toFixed(4));
    }
  };
  chkTexel("shelf(chunk=0,iy=1,ix=48)", 1, 48, [0.286561161, 0.406717747, 0.146029219]);
  chkTexel("terr(chunk=0,iy=82,ix=48)", 82, 48, [0.466380626, 0.464185715, 0.259592265]);
  console.log("[PASS] Exact C++ golden heights (<1e-6), 18-slot 96x256 biome textures & golden texels OK");

  // 6. Strict WGSL static validator & shader complexity budgets
  assert.ok(!/\b\d+\.\d+[fF]\b/.test(api.CPP_GLSL_ES3_SKY_SRC), "GLSL ES3 sky must not contain 'f' suffixes");
  assert.ok(!api.CPP_GLSL_ES3_SKY_SRC.includes("FLT_MAX"), "GLSL ES3 sky must map FLT_MAX -> MISS_T");
  {
    const w = api.CPP_WGSL_SKY_SRC;
    let br = 0, pa = 0;
    for (const ch of w) {
      if (ch === "{") br++; else if (ch === "}") br--;
      else if (ch === "(") pa++; else if (ch === ")") pa--;
      assert.ok(br >= 0 && pa >= 0, "Negative delimiter balance in CPP_WGSL_SKY_SRC");
    }
    assert.strictEqual(br, 0, "Unbalanced braces in CPP_WGSL_SKY_SRC");
    assert.strictEqual(pa, 0, "Unbalanced parens in CPP_WGSL_SKY_SRC");
    const badWgsl = [
      ["u_sky_", /\bu_sky_/], ["FLT_MAX", /\bFLT_MAX\b/], ["vecN(", /\bvec[234]\s*\(/],
      ["ivec3(", /\bivec3\s*\(/], ["ternary ?", /\?/], ["atan(", /\batan\s*\(/],
      ["float/int/uint cast", /\b(?:float|int|uint)\s*\(/], [".xyz. swizzle", /\.xyz\./],
      ["GLSL decl", /\b(?:float|int|uint|vec[234]|ivec3)\s+\w+/],
      ["uniform-shadowing var u:", /\bvar\s+u\s*:/], ["vec3(c)+0.5", /vec3<f32>\(c\)\s*\+\s*0\.5/]
    ];
    for (const [label, re] of badWgsl) assert.ok(!re.test(w), "CPP_WGSL_SKY_SRC illegal token: " + label);
    console.log("[PASS] Strict WGSL static validator OK (" + (Buffer.byteLength(w) / 1024).toFixed(1) + " KB)");
  }
  assert.ok(api.GL_FS_SRC.includes("SampleMaterialTex(texId, tuv) * m1.xyz"), "WebGL2 0.52x soil wall");
  assert.ok(api.WGSL_RT_SRC.includes("sample_mtl_tex(tex_id, tuv) * mtl.m1.xyz"), "WebGPU 0.52x soil wall");
  const gl2Budget = checkWebSkyBudgets("WebGL2", api.GL_FS_SRC, "SkyPcg(", "vec3 SkyBackdrop(", "vec3 SkyShadeCurvedOcean(", "SkyNoise2", "SkyFbm2", "SkyRidge2", "void main()");
  const gpuBudget = checkWebSkyBudgets("WebGPU", api.WGSL_RT_SRC, "fn SkyPcg(", "fn SkyBackdrop(", "fn SkyShadeCurvedOcean(", "SkyNoise2", "SkyFbm2", "SkyRidge2", "fn cs_main(");
  const webUploadBytes = world.bvh.triGeom36.byteLength + world.bvh.triAttr80Raw.byteLength + world.bvh.node4Count * 64;
  assert.ok(world.bvh.triCount <= 20000 && world.bvh.nodeCount <= 16000 && world.bvh.node4Count <= 3500);
  assert.ok(webUploadBytes <= 3 * 1024 * 1024);
  console.log("[PASS] Device-agnostic shader & upload budgets OK (gl2_maxFor=" + gl2Budget.maxForBound +
              ", gpu_maxFor=" + gpuBudget.maxForBound + ", tris=" + world.bvh.triCount +
              ", bvh4=" + world.bvh.node4Count + ", upload=" + (webUploadBytes / (1024 * 1024)).toFixed(2) + " MiB)");

  // 7. Maintenance-surface budget check (JS + cpp2js.js < 105 KB; down from 283.5 KB baseline)
  const handJsFiles = [path.join(__dirname, "tools", "cpp2js.js"), ...srcFiles.slice(1).map(f => path.join(srcDir, f))];
  let jsBytes = 0, jsLines = 0;
  for (const fp of handJsFiles) {
    const txt = fs.readFileSync(fp, "utf8");
    jsBytes += Buffer.byteLength(txt, "utf8");
    jsLines += txt.split("\n").length;
  }
  const bridgeTxt = fs.readFileSync(path.join(rootDir, "src", "apps", "web_wasm", "wasm_bridge.cpp"), "utf8");
  const bridgeBytes = Buffer.byteLength(bridgeTxt, "utf8");
  assert.ok(jsBytes < 105 * 1024, "JS maintenance surface exceeded 105 KB: " + jsBytes);
  console.log("[PASS] Maintenance surface OK (JS+cpp2js = " + (jsBytes / 1024).toFixed(1) + " KB / " + jsLines +
              " lines; + wasm_bridge.cpp = " + ((jsBytes + bridgeBytes) / 1024).toFixed(1) + " KB; baseline was 283.5 KB)");

  console.log("\nALL WEB VERIFICATION CHECKS PASSED!");
})().catch((err) => {
  console.error(err);
  process.exit(1);
});
