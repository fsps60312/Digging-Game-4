#!/usr/bin/env node
// Headless verification suite for Digging Game 4 web preview & Blogspot snippet.
const assert = require("assert");
const fs = require("fs");
const path = require("path");
const vm = require("vm");

const rootDir = path.resolve(__dirname, "..");
const indexPath = path.join(__dirname, "index.html");
const blogPath = path.join(__dirname, "blogspot-post.html");

// 1. Verify both HTML files exist, stay compact, and contain valid JS syntax
const indexHtml = fs.readFileSync(indexPath, "utf8");
const blogHtml = fs.readFileSync(blogPath, "utf8");
assert.ok(Buffer.byteLength(indexHtml) < 512 * 1024, "web/index.html must stay < 512 KB");
assert.ok(Buffer.byteLength(blogHtml) < 512 * 1024, "web/blogspot-post.html must stay < 512 KB");

const idxMatch = indexHtml.match(/<script>([\s\S]*?)<\/script>/);
const blogMatch = blogHtml.match(/<script>([\s\S]*?)<\/script>/);
assert.ok(idxMatch && blogMatch, "Both HTML files must contain a <script> block");
new Function(idxMatch[1]);
new Function(blogMatch[1]);
console.log("[PASS] JS syntax OK (index.html=" + (Buffer.byteLength(indexHtml) / 1024).toFixed(1) +
            " KB, blogspot-post.html=" + (Buffer.byteLength(blogHtml) / 1024).toFixed(1) + " KB)");

// 2. Verify Blogspot-specific safety invariants
assert.ok(blogMatch[1].includes("//<![CDATA[") && blogMatch[1].includes("//]]>"),
          "blogspot-post.html must wrap script in //<![CDATA[ ... //]]>");
assert.ok(!/[^\x00-\x7F]/.test(blogMatch[1]),
          "blogspot-post.html <script> must be pure 7-bit ASCII (no raw Unicode)");
assert.ok(blogHtml.includes("https://fsps60312.github.io/Digging-Game-4/assets/"),
          "blogspot-post.html must configure GitHub Pages asset host");
assert.ok(blogHtml.includes("https://raw.githubusercontent.com/fsps60312/Digging-Game-4/main/assets/"),
          "blogspot-post.html must configure raw.githubusercontent.com fallback host");
assert.ok(blogHtml.includes("precision highp sampler2D;"),
          "WebGL2 shader must declare precision highp sampler2D for mobile GPUs");
assert.ok(blogHtml.includes("#dg4-root"), "CSS must be scoped under #dg4-root");
assert.ok(indexHtml.includes("cross(dx, u_view)") && !indexHtml.includes("cross(u_view, dx)"),
          "WebGL2 camera basis dy must point upward (cross(dx, u_view))");
assert.ok(indexHtml.includes("cross(dx, u.view)") && !indexHtml.includes("cross(u.view, dx)"),
          "WebGPU camera basis dy must point upward (cross(dx, u.view))");
assert.ok(blogHtml.includes("cross(dx, u_view)") && blogHtml.includes("cross(dx, u.view)"),
          "blogspot-post.html must have upright camera basis in both shaders");
console.log("[PASS] Blogspot CDATA, pure 7-bit ASCII, GitHub hosts, camera basis & mobile GLSL invariants OK");

// 3. Verify every referenced asset exists under assets/
const blocksDir = path.join(rootDir, "assets", "textures", "blocks");
const blockFiles = [
  "Soil.png","Coal.png","Sulfur.png","Copper.png","Iron.png","Crystal.png","Jadeite.png","Silver.png",
  "Gold.png","Emerald.png","Ruby.png","Sapphire.png","Diamond.png","Lava.png","Rock.png","Ground.png"
];
for (const f of blockFiles) {
  assert.ok(fs.existsSync(path.join(blocksDir, f)), "Missing block texture: " + f);
}
const stationPaths = [
  ["GasStation", "assets/models/gas_station/GasStation.obj", "assets/models/gas_station/GasStation.mtl"],
  ["OreProcessingZone", "assets/models/ore_processing_zone/OreProcessingZone.obj", "assets/models/ore_processing_zone/OreProcessingZone.mtl"],
  ["MaintenancePlant", "assets/models/maintenance_plant/MaintenancePlant.obj", "assets/models/maintenance_plant/MaintenancePlant.mtl"],
  ["UpgradePlant", "assets/models/upgrade_plant/UpgradePlant.obj", "assets/models/upgrade_plant/UpgradePlant.mtl"],
  ["GroceryStore", "assets/models/grocery_store/GroceryStore.obj", "assets/models/grocery_store/GroceryStore.mtl"]
];
for (const [name, obj, mtl] of stationPaths) {
  assert.ok(fs.existsSync(path.join(rootDir, obj)), "Missing OBJ for " + name);
  assert.ok(fs.existsSync(path.join(rootDir, mtl)), "Missing MTL for " + name);
}
console.log("[PASS] All 16 block PNGs + 5 station OBJ/MTL assets exist on disk");

// 4. Execute web/src modules headlessly in a Node vm sandbox
const srcDir = path.join(__dirname, "src");
const srcFiles = [
  "01-math-and-assets.js",
  "02-bvh.js",
  "03-sky.js",
  "04-physics-and-world.js",
  "05-renderer-webgl2.js",
  "06-renderer-webgpu.js",
  "07-app.js"
];
const bundle = srcFiles.map(f => fs.readFileSync(path.join(srcDir, f), "utf8")).join("\n") +
  "\nmodule.exports = { World, MaterialManager, parseObjModel, generatePodLiveryTextures, " +
  "DiggingGame2WorldGenerator, createSkyState, updateTimeOfDay, mat4Identity, CONST, POD_LIVERIES };";
const sandbox = { module: { exports: {} }, console, Math, Float32Array, Float64Array, Uint8Array, Uint16Array, Uint32Array, Int32Array, ArrayBuffer, Map, Set, BigInt, Promise, URLSearchParams, setTimeout };
vm.runInNewContext(bundle, sandbox);
const api = sandbox.module.exports;

// 4a. Parse all 5 real station OBJ + MTL models with the JS parser
const mm = new api.MaterialManager();
let totalStationTris = 0;
for (const [name, objRel, mtlRel] of stationPaths) {
  const objTxt = fs.readFileSync(path.join(rootDir, objRel), "utf8");
  const mtlTxt = fs.readFileSync(path.join(rootDir, mtlRel), "utf8");
  const parsed = api.parseObjModel(objTxt, mtlTxt, name, api.mat4Identity(), mm, true);
  assert.ok(parsed.tris.length > 100, name + " should have > 100 triangles");
  assert.ok(Number.isFinite(parsed.minX) && Number.isFinite(parsed.maxY), name + " bounds must be finite");
  totalStationTris += parsed.tris.length;
}
console.log("[PASS] Parsed all 5 OBJ/MTL stations (" + totalStationTris + " tris, " + mm.materials.length + " materials)");

// 4b. Procedural pod liveries (0..2)
for (let i = 0; i < 3; i++) {
  const liv = api.generatePodLiveryTextures(i, 64);
  assert.strictEqual(liv.sidePos.length, 64 * 64 * 4);
  assert.strictEqual(liv.roof.length, 64 * 64 * 4);
  let diff = 0;
  for (let p = 0; p < liv.sidePos.length; p += 16) {
    if (liv.sidePos[p] !== liv.sidePos[0]) diff++;
  }
  assert.ok(diff > 100, "Livery " + i + " should be non-uniform");
}
console.log("[PASS] Generated all 3 procedural Pod liveries");

// 4c. DiggingGame2WorldGenerator parity checks
const gen = new api.DiggingGame2WorldGenerator();
for (const sx of [-30, -15, 0, 15, 30]) {
  assert.strictEqual(gen.sample(sx, -5), 16, "Station foundation must be Ground at gx=" + sx);
}
assert.strictEqual(gen.sample(1, -5), 1, "Surface non-station cell must be Soil");
assert.strictEqual(gen.sample(0, -4), 0, "Above surface must be Empty sky");
assert.strictEqual(gen.sample(-51, -10), 16, "Left border must be Ground");
assert.strictEqual(gen.sample(50, -10), 16, "Right border must be Ground");
let caves = 0, samples = 0;
for (let gy = -6; gy >= -105; gy--) {
  for (let gx = -25; gx < 25; gx++) {
    samples++;
    if (gen.sample(gx, gy) === 0) caves++;
  }
}
const caveRatio = caves / samples;
assert.ok(caveRatio > 0.16 && caveRatio < 0.24, "Cave ratio out of bounds: " + caveRatio);
console.log("[PASS] DG2 world generator OK (cave_ratio=" + caveRatio.toFixed(4) + ")");

// 4d. Sky day/night cycle checks
const dawn = api.createSkyState(), noon = api.createSkyState(), sunset = api.createSkyState(), night = api.createSkyState();
api.updateTimeOfDay(dawn, 6.4);
api.updateTimeOfDay(noon, 12.0);
api.updateTimeOfDay(sunset, 17.6);
api.updateTimeOfDay(night, 23.5);
assert.ok(dawn.sun_dir[0] < 0, "Dawn sun should be in east (-X)");
assert.ok(noon.sun_dir[1] > 0.8 && noon.night < 0.05, "Noon sun high, night ~0");
assert.ok(sunset.sun_dir[0] > 0, "Sunset sun should be in west (+X)");
assert.ok(night.sun_color[0] === 0 && night.night > 0.9 && night.moon_dir[1] > 0, "Night state OK");
console.log("[PASS] Day/night cycle palettes & sun/moon arcs OK");

// 4e. World physics + digging + genuine 3D particles + BVH2 & BVH4 build checks
const world = new api.World();
world.pod.resetPose([9.0, -21.0, 0.0]); // Soil cell gx=1 beside MaintenancePlant
for (let i = 0; i < 180; i++) world.advance(1 / 60, { thrust: false, brake: false, left: false, right: false });
assert.ok(Number.isFinite(world.pod.rb.position[1]), "Pod Y finite after landing");
assert.ok(world.pod.isOnGround(), "Pod should settle onto surface ground");
assert.ok(world.fumes.items.length > 0, "Genuine 3D exhaust fume should spawn");

// Dig down for 2s to verify drill destroys/excavates a block and emits 3D gravel
for (let i = 0; i < 120; i++) world.advance(1 / 60, { thrust: false, brake: true, left: false, right: false });
assert.ok(world.gravels.items.length > 0, "Digging should spawn genuine 3D gravel");

// Build both WebGL2 BVH2 and WebGPU 64B FP16 BVH4
world.buildFrame(false);
assert.ok(world.bvh.triCount > 500 && world.bvh.nodeCount > 50, "BVH2 build valid");
world.buildFrame(true);
assert.ok(world.bvh.node4Count > 20, "BVH4 build valid");
assert.strictEqual(world.bvh.triAttr80Raw.byteLength >= world.bvh.triCount * 80, true);
assert.strictEqual(world.bvh.triGeom36.length >= world.bvh.triCount * 9, true);
console.log("[PASS] World physics, digging, 3D Gravel/Fume & BVH2/BVH4 builds OK (tris=" +
            world.bvh.triCount + ", bvh2=" + world.bvh.nodeCount + ", bvh4=" + world.bvh.node4Count + ")");

console.log("\nALL WEB VERIFICATION CHECKS PASSED!");
