#!/usr/bin/env node
// Headless verification suite for Digging Game 4 web preview & Blogspot snippet.
const assert = require("assert");
const fs = require("fs");
const path = require("path");
const vm = require("vm");

const rootDir = path.resolve(__dirname, "..");
const indexPath = path.join(__dirname, "index.html");
const blogPath = path.join(__dirname, "blogspot-post.html");

// 1. Verify root VERSION (SemVer 2.0.0) and both HTML files exist, stay compact, and contain valid JS syntax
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
const cpp2js = require("./tools/cpp2js");
const genRun1 = fs.readFileSync(cpp2js.generate().outFile, "utf8");
const genRun2 = fs.readFileSync(cpp2js.generate().outFile, "utf8");
assert.strictEqual(genRun1, genRun2, "cpp2js output must be byte-identical across runs");
assert.ok(!/[^\x00-\x7F]/.test(genRun1), "00-generated-from-cpp.js must be pure 7-bit ASCII");
console.log("[PASS] cpp2js deterministic & pure 7-bit ASCII output OK (" + (Buffer.byteLength(genRun1) / 1024).toFixed(1) + " KB)");

const srcDir = path.join(__dirname, "src");
const srcFiles = [
  "00-generated-from-cpp.js",
  "01-math-and-assets.js",
  "02-bvh.js",
  "03-sky.js",
  "04-physics-and-world.js",
  "05-renderer-webgl2.js",
  "06-renderer-webgpu.js",
  "07-app.js"
];
const bundle = srcFiles.map(f => fs.readFileSync(path.join(srcDir, f), "utf8")).join("\n") +
  "\nmodule.exports = { World, WorldGrid, MaterialManager, parseObjModel, generatePodLiveryTextures, " +
  "DiggingGame2WorldGenerator, createSkyState, updateTimeOfDay, computeSunDirection, computeSunPosition, computeVirtualSunPosition, createCuteSunController, updateCuteSun, " +
  "createSkyEventController, triggerSkyEvent, updateSkyEvent, syncSkyEventToSky, mat4Identity, CONST, POD_LIVERIES, " +
  "GL_FS_SRC, WGSL_RT_SRC, CPP_GLSL_ES3_SKY_SRC, CPP_WGSL_SKY_SRC, CPP_CONST, CPP_POD_STATS, CPP_SKY_KEYS, " +
  "cppTerrainHeight, cppEvalTerrainBiomeAlbedo, cppEvalShelfAlbedo, cppComputeSunDirection };";
const mod = { exports: {} };
new Function("module", "console", "URLSearchParams", "setTimeout", bundle)(mod, console, URLSearchParams, setTimeout);
const api = mod.exports;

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
assert.strictEqual(dawn.sun_sphere[3], 100.0, "Dawn sun GPU radius must stay constant 100");
assert.strictEqual(noon.sun_sphere[3], 100.0, "Noon sun GPU radius must stay constant 100");
assert.strictEqual(sunset.sun_sphere[3], 100.0, "Sunset sun GPU radius must stay constant 100");
assert.strictEqual(night.sun_sphere[3], 100.0, "Night sun GPU radius must stay constant 100 (hidden by 6371km ocean cylinder)");
const uNoon = api.computeSunDirection(12.0), uMid = api.computeSunDirection(0.0);
assert.ok(uNoon[1] > 0.24 && uNoon[1] < 0.26, "Noon sun elevation should be +14.5 deg");
assert.ok(Math.abs(uMid[1] + uNoon[1]) < 1e-4, "Midnight sun must be exact symmetric -14.5 deg for 50/50 day/night");
const seaYTest = -24.0 + -4.0;
const rEarthTest = 6371000.0;
const rOrbitTest = rEarthTest + 149600000000.0;
for (const h of [0.0, 3.0, 6.0, 9.0, 12.0, 15.0, 18.0, 21.0]) {
  const sp = api.computeSunPosition(-24.0, h);
  const radCyl = Math.hypot(sp[1] - (seaYTest - rEarthTest), sp[2]);
  assert.ok(Math.abs(radCyl / rOrbitTest - 1.0) < 1e-6, "Radial distance from ocean cylinder must stay 1 AU at h=" + h);
}
const sunTestWorld = new api.World();
sunTestWorld.setTimeOfDay(15.0);
assert.strictEqual(sunTestWorld.sky.sun_sphere[3], 100.0, "Afternoon cute sun constant GPU radius 100");
for (let i = 0; i < 600; i++) sunTestWorld.advance(1 / 30, { thrust: false, brake: false, left: false, right: false });
for (const arr of [sunTestWorld.sky.sun_pose, sunTestWorld.sky.sun_eyes, sunTestWorld.sky.sun_face]) {
  for (const v of arr) assert.ok(Number.isFinite(v), "Cute sun state finite");
}
// Idle independence vs pod-reactive facing
const sky15 = api.createSkyState();
api.updateTimeOfDay(sky15, 15.0);
const idleL = api.createCuteSunController(), idleR = api.createCuteSunController();
for (let i = 0; i < 45; i++) {
  api.updateCuteSun(idleL, sky15, 1 / 30, [-180, -22, 0], [0, 0, 0], false);
  api.updateCuteSun(idleR, sky15, 1 / 30, [ 180, -22, 0], [0, 0, 0], false);
}
assert.ok(!idleL.reacting_to_pod && !idleR.reacting_to_pod, "Idle sun must not react to pod");
assert.ok(Math.abs(idleL.yaw - idleR.yaw) < 1e-5 && Math.abs(idleL.gaze_x - idleR.gaze_x) < 1e-5, "Idle sun pose/gaze must be independent of pod position");
const dotFwdToPod = (ctrl, sp, pp) => {
  const cp = Math.cos(ctrl.pitch);
  const fx = Math.sin(ctrl.yaw) * cp, fy = Math.sin(ctrl.pitch), fz = Math.cos(ctrl.yaw) * cp;
  const dx = pp[0] - sp[0], dy = pp[1] - sp[1], dz = pp[2] - sp[2];
  const dl = Math.hypot(dx, dy, dz);
  return (fx * dx + fy * dy + fz * dz) / dl;
};
const react15 = api.createCuteSunController();
const cam15 = [9, -21, 47.4];
for (let i = 0; i < 65; i++) {
  api.updateCuteSun(react15, sky15, 1 / 30, [9, -21, 0], [0, 0, 0], i === 0, { camPos: cam15 });
  if (i === 1) assert.ok(react15.has_pending && !react15.reacting_to_pod, "Reaction must have a natural notice delay");
}
assert.ok(react15.reacting_to_pod, "Excited sun at 15:00 must react to pod");
const sunEff15 = api.computeVirtualSunPosition(api.computeSunPosition(sky15.surface_y, 15.0), cam15, [9, -21, 0]);
assert.ok(dotFwdToPod(react15, sunEff15, [9, -21, 0]) > 0.999,
  "15:00 sun face_fwd must align with dir(pod - virtual_sun)");

const sky12 = api.createSkyState();
api.updateTimeOfDay(sky12, 12.0);
const cam12 = [0, -22, 47.4];
const reactL = api.createCuteSunController(), reactR = api.createCuteSunController();
for (let i = 0; i < 65; i++) {
  api.updateCuteSun(reactL, sky12, 1 / 30, [-180, -22, 0], [0, 0, 0], i === 0, { camPos: cam12 });
  api.updateCuteSun(reactR, sky12, 1 / 30, [ 180, -22, 0], [0, 0, 0], i === 0, { camPos: cam12 });
}
assert.ok(reactL.reacting_to_pod && reactR.reacting_to_pod, "Excited noon sun must react to pod");
assert.ok(reactL.yaw < -0.35 && reactR.yaw > 0.35, "Noon sun must visibly turn left/right toward pod");
assert.ok(Math.abs(reactL.yaw + reactR.yaw) < 1e-4, "Noon left/right sun yaw must be symmetric");
const sunEffL = api.computeVirtualSunPosition(api.computeSunPosition(sky12.surface_y, 12.0), cam12, [-180, -22, 0]);
const sunEffR = api.computeVirtualSunPosition(api.computeSunPosition(sky12.surface_y, 12.0), cam12, [ 180, -22, 0]);
assert.ok(dotFwdToPod(reactL, sunEffL, [-180, -22, 0]) > 0.999, "Noon sun must face left pod via virtual sun pos");
assert.ok(dotFwdToPod(reactR, sunEffR, [ 180, -22, 0]) > 0.999, "Noon sun must face right pod via virtual sun pos");

// Distant sky spectacles (Rocket=1, Fireworks=2, Meteor=3) with delayed sun tracking & far-X viewport anchoring
for (const ek of [1, 2, 3]) {
  const runEv = (anchorX) => {
    const ev = api.createSkyEventController();
    const sEv = api.createCuteSunController();
    const evSky = api.createSkyState();
    api.updateTimeOfDay(evSky, 15.0);
    api.triggerSkyEvent(ev, ek, evSky.surface_y, evSky.sun_sphere[0], anchorX);
    const tgtU = ek === 1 ? 0.56 : (ek === 2 ? 0.58 : 0.48);
    const steps = Math.floor(ev.duration * tgtU * 30);
    let evPos = [0, 0, -1600];
    for (let i = 0; i < steps; i++) {
      const fired = api.updateSkyEvent(ev, 1 / 30, evSky.surface_y, evSky.sun_sphere[0], anchorX);
      evPos = api.syncSkyEventToSky(ev, evSky);
      api.updateCuteSun(sEv, evSky, 1 / 30, [anchorX + 9, -21, 0], [0, 0, 0], false, {
        camPos: [anchorX + 9, -21, 47.4], evActive: ev.kind !== 0, evKind: ev.kind, evPos, evJust: fired
      });
    }
    return { evSky, sEv, evPos };
  };
  const r0 = runEv(0.0);
  const rFar = runEv(120000.0);
  assert.ok(r0.evSky.sky_event_a[3] > 0.3, "Sky event " + ek + " progress active");
  assert.strictEqual(r0.sEv.target_kind, 2, "Sun should watch sky event " + ek);
  assert.ok(r0.sEv.yaw < 0, "Afternoon sun should turn left toward spectacle " + ek);
  assert.ok(Math.abs(rFar.evPos[0] - 120000.0) < 900.0, "Far-X sky event " + ek + " must spawn near viewport anchorX=120000");
  assert.ok(rFar.sEv.yaw < 0 && Math.abs(rFar.sEv.yaw - r0.sEv.yaw) < 1e-3, "Far-X sun yaw must match origin yaw for event " + ek);
}
console.log("[PASS] Day/night cycle palettes, cute 3D sun, delays & sky spectacles OK");

// 4e. World physics + dual tracks + 180° turn + vertical/horizontal digging + BVH2/BVH4 checks
const maxGearDrift = (w) => {
  const pose = w.pod.currentPose();
  let maxD = 0;
  for (const tr of [w.pod.tracks.leftTrack, w.pod.tracks.rightTrack]) {
    for (const g of tr.gears) {
      const a = tr.getGearDefaultPos(g, pose);
      const d = Math.hypot(g.rb.position[0] - a[0], g.rb.position[1] - a[1], g.rb.position[2] - a[2]);
      if (d > maxD) maxD = d;
    }
  }
  return maxD;
};
const idle = { thrust: false, brake: false, left: false, right: false };

// Landing & stability (14 gears, both tracks)
const world = new api.World();
world.pod.resetPose([9.0, -21.0, 0.0]); // Soil cell gx=1 beside MaintenancePlant
for (let i = 0; i < 180; i++) world.advance(1 / 60, idle);
assert.ok(Number.isFinite(world.pod.rb.position[1]), "Pod Y finite after landing");
assert.ok(world.pod.isOnGround() && world.pod.isStableOnGround(), "Pod should settle stably onto surface ground");
assert.ok(world.fumes.items.length > 0, "Genuine 3D exhaust fume should spawn");
const settleDrift = maxGearDrift(world);
assert.ok(settleDrift < 0.6, "All 14 gears must stay close to anchors after landing, got drift=" + settleDrift);

// Driving right then 180-degree reverse left (no track yank/explosion!)
const x0 = world.pod.rb.position[0];
for (let i = 0; i < 90; i++) world.advance(1 / 60, { thrust: false, brake: false, left: false, right: true });
const xRight = world.pod.rb.position[0];
assert.ok(xRight > x0 + 2.0, "Driving right should move pod +X: " + x0 + " -> " + xRight);
for (let i = 0; i < 180; i++) world.advance(1 / 60, { thrust: false, brake: false, left: true, right: false });
const xBack = world.pod.rb.position[0];
assert.ok(world.pod.rotationY > 2.0, "Holding A should turn rotationY toward PI, got " + world.pod.rotationY);
assert.ok(xBack < xRight - 1.5, "Reversing left should move pod -X: " + xRight + " -> " + xBack);
assert.ok(world.pod.rb.velocity[0] < -3.0, "Reversing left should reach -X velocity, got " + world.pod.rb.velocity[0]);
const turnDrift = maxGearDrift(world);
assert.ok(turnDrift < 0.8, "All 14 gears must remain attached during 180-deg turn, got drift=" + turnDrift);

// Verify dual outer-tangent belt teeth triangles around z = +/- 1.75
const trackTris = [];
world.pod.tracks.emitTriangles(trackTris, world.pod.currentPose(), world.pod.mtls);
let teethNegZ = 0, teethPosZ = 0;
for (const t of trackTris) {
  for (const v of [t.v0, t.v1, t.v2]) {
    assert.ok(Number.isFinite(v[0]) && Number.isFinite(v[1]) && Number.isFinite(v[2]), "Track triangle coords finite");
  }
  if (t.material_id === world.pod.mtls.tooth) {
    if (t.v0[2] < -1.2) teethNegZ++;
    if (t.v0[2] >  1.2) teethPosZ++;
  }
}
assert.ok(teethNegZ > 100 && teethPosZ > 100, "Both tracks must emit belt teeth at z=+/-1.75");

// Vertical digging (S): excavate Soil cell (1, -5) cleanly without falling through floor
world.reset();
for (let i = 0; i < 180; i++) world.advance(1 / 60, idle);
for (let i = 0; i < 150; i++) world.advance(1 / 60, { thrust: false, brake: true, left: false, right: false });
assert.strictEqual(world.grid.getCell(1, -5).type, 0, "Vertical dig should destroy Soil cell (1, -5)");
assert.ok(world.grid.getCell(1, -6).dig_progress > 0.4, "Should smoothly continue digging Soil cell (1, -6), got " + world.grid.getCell(1, -6).dig_progress);
assert.ok(world.gravels.items.length > 0, "Digging should spawn genuine 3D gravel");
assert.ok(world.pod.rb.position[1] > -32.0 && world.pod.rb.position[1] < -29.5, "Pod must stay supported on partial block (1, -6), got y=" + world.pod.rb.position[1]);
assert.ok(world.pod.isOnGround() && world.pod.isStableOnGround(), "Pod should remain stably grounded while digging");

// Horizontal digging (D): place Soil wall at (2, -4) and dig straight through it
const hWorld = new api.World();
hWorld.grid.getCell(2, -4).type = 1;
hWorld.grid.getCell(2, -4).dig_progress = 0;
hWorld.pod.resetPose([9.0, -21.0, 0.0], false);
for (let i = 0; i < 120; i++) hWorld.advance(1 / 60, idle);
for (let i = 0; i < 180; i++) hWorld.advance(1 / 60, { thrust: false, brake: false, left: false, right: true });
assert.strictEqual(hWorld.grid.getCell(2, -4).type, 0, "Horizontal dig should destroy Soil wall (2, -4)");
assert.ok(hWorld.pod.rb.position[0] > 13.0, "Pod should advance into dug wall, got x=" + hWorld.pod.rb.position[0]);

// Post-180-deg-turn vertical digging: Z-axis gear offsets must relax so digging is never locked out
const tWorld = new api.World();
tWorld.pod.resetPose([9.0, -21.0, 0.0]);
for (let i = 0; i < 120; i++) tWorld.advance(1 / 60, idle);
for (let i = 0; i < 40; i++) tWorld.advance(1 / 60, { thrust: false, brake: false, left: false, right: true });
for (let i = 0; i < 40; i++) tWorld.advance(1 / 60, { thrust: false, brake: false, left: true, right: false });
for (let i = 0; i < 180; i++) tWorld.advance(1 / 60, { thrust: false, brake: true, left: false, right: false });
assert.ok(Math.abs(tWorld.pod.totalForce()[2]) < 0.05, "Residual Z force must vanish after 180-deg turn, got " + tWorld.pod.totalForce()[2]);
assert.ok(tWorld.pod.rb.position[1] < -25.0, "Pod must dig down after 180-deg turn, got y=" + tWorld.pod.rb.position[1]);
assert.strictEqual(tWorld.grid.getCell(1, -5).type, 0, "Post-turn vertical dig should destroy Soil cell (1, -5)");

// Post-dig horizontal left digging: dig down 1 block then dig left through Soil (0, -6)
const lWorld = new api.World();
lWorld.grid.getCell(0, -6).type = 1;
lWorld.grid.getCell(0, -6).dig_progress = 0;
lWorld.pod.resetPose([9.0, -21.0, 0.0]);
for (let i = 0; i < 120; i++) lWorld.advance(1 / 60, idle);
for (let i = 0; i < 125; i++) lWorld.advance(1 / 60, { thrust: false, brake: true, left: false, right: false });
for (let i = 0; i < 240; i++) lWorld.advance(1 / 60, { thrust: false, brake: false, left: true, right: false });
assert.strictEqual(lWorld.grid.getCell(0, -6).type, 0, "Post-dig horizontal left dig should destroy Soil cell (0, -6)");
assert.ok(lWorld.pod.rb.position[0] < 3.0, "Pod should advance left through dug wall (0, -6), got x=" + lWorld.pod.rb.position[0]);

// Verify partial-block isCollidable parity (Down/Left/Right)
const pGrid = new api.WorldGrid();
pGrid.getCell(0, 0).type = 1;
pGrid.setBlockDigState(0, 0, 0, 0.5); // Down 50%: y in [0, 3] solid, [3, 6] empty
assert.strictEqual(pGrid.isCollidable(3.0, 1.5), true);
assert.strictEqual(pGrid.isCollidable(3.0, 4.5), false);
pGrid.setBlockDigState(0, 0, 1, 0.5); // Left 50%: x in [0, 3] solid, [3, 6] empty
assert.strictEqual(pGrid.isCollidable(1.5, 3.0), true);
assert.strictEqual(pGrid.isCollidable(4.5, 3.0), false);
pGrid.setBlockDigState(0, 0, 2, 0.5); // Right 50%: x in [3, 6] solid, [0, 3] empty
assert.strictEqual(pGrid.isCollidable(1.5, 3.0), false);
assert.strictEqual(pGrid.isCollidable(4.5, 3.0), true);

// Build both WebGL2 BVH2 and WebGPU 64B FP16 BVH4
world.buildFrame(false);
assert.ok(world.bvh.triCount > 500 && world.bvh.nodeCount > 50, "BVH2 build valid");
world.buildFrame(true);
assert.ok(world.bvh.node4Count > 20, "BVH4 build valid");
assert.strictEqual(world.bvh.triAttr80Raw.byteLength >= world.bvh.triCount * 80, true);
assert.strictEqual(world.bvh.triGeom36.length >= world.bvh.triCount * 9, true);
console.log("[PASS] World physics, dual tracks, 180-deg turn, vert/horiz digging & BVH2/BVH4 builds OK (tris=" +
            world.bvh.triCount + ", bvh2=" + world.bvh.nodeCount + ", bvh4=" + world.bvh.node4Count +
            ", settleDrift=" + settleDrift.toFixed(3) + ", turnDrift=" + turnDrift.toFixed(3) +
            ", digY=" + world.pod.rb.position[1].toFixed(2) + ", hDigX=" + hWorld.pod.rb.position[0].toFixed(2) + ")");

// 4e-2. Arbitrary-X non-repeating far terrain, LRU round-trip determinism & startup seed uniqueness
{
  const originTris = [];
  const cam0 = { position: [0.0, 10.0, 42.0], fov: 60.0 * Math.PI / 180.0 };
  world.farLandscape.emitVisible(originTris, { xMin: -40, xMax: 40, yMin: -10, yMax: 40 }, cam0);
  assert.ok(originTris.length > 500, "Origin terrain chunks must emit triangles");

  // Non-repetition across arbitrary X (zero periodic wrapping)
  const profileDiff = (xa, xb) => {
    let s = 0;
    for (let i = -12; i <= 12; i++) {
      const dx = i * 28.0;
      s += Math.abs(world.farLandscape.evalHeight(xa + dx, -430.0) - world.farLandscape.evalHeight(xb + dx, -430.0));
    }
    return s;
  };
  assert.ok(profileDiff(0.0, 1040.0) > 25.0, "Terrain must not repeat at +1040 m");
  assert.ok(profileDiff(0.0, 2080.0) > 25.0, "Terrain must not repeat at +2080 m");
  assert.ok(profileDiff(0.0, -1255.0) > 25.0, "Terrain must be distinct at -1255 m");
  assert.ok(profileDiff(0.0, 50000.0) > 25.0, "Terrain must be distinct at +50000 m");

  // Force LRU eviction across distant chunks then return to x=0
  for (const cx of [-1255, -10000, -18000, 123456]) {
    const farTris = [];
    world.farLandscape.emitVisible(farTris, { xMin: cx - 40, xMax: cx + 40, yMin: -10, yMax: 40 }, { position: [cx, 10.0, 42.0], fov: 60.0 * Math.PI / 180.0 });
    assert.ok(farTris.length > 200, "Far terrain must emit triangles at x=" + cx);
  }
  assert.ok(world.farLandscape.chunkCache.size <= world.farLandscape.maxCachedChunks, "LRU cache must stay bounded");
  const returnTris = [];
  world.farLandscape.emitVisible(returnTris, { xMin: -40, xMax: 40, yMin: -10, yMax: 40 }, cam0);
  assert.strictEqual(returnTris.length, originTris.length, "Returning to x=0 must match exact triangle count");
  for (let i = 0; i < originTris.length; i += 7) {
    assert.ok(Math.abs(returnTris[i].v0[1] - originTris[i].v0[1]) < 1e-9, "Returning to x=0 must reproduce exact height");
  }

  // Distinct startup seed produces distinct terrain
  const altWorld = new api.World(0xDEADBEEFCAFE1234n);
  let seedDiff = 0;
  for (let x = -300; x <= 300; x += 60) {
    seedDiff += Math.abs(world.farLandscape.evalHeight(x, -430.0) - altWorld.farLandscape.evalHeight(x, -430.0));
  }
  assert.ok(seedDiff > 25.0, "Different startup seed must generate distinct far terrain");

  // C++ <-> JS golden numerical parity checks (seed 0x20261223CAFEBABE)
  const goldenHeights = [
    [0.0, -400.0, -23.074113846],
    [150.0, -750.0, -23.967159271],
    [-320.0, -280.0, 48.869358063],
    [-85000.0, -520.0, 2.525879860],
    [120000.0, -610.0, -5.208347321],
    [0.0, -20.0, -24.000000000]
  ];
  for (const [gx, gz, expH] of goldenHeights) {
    const gotH = world.farLandscape.evalHeight(gx, gz);
    assert.ok(Math.abs(gotH - expH) < 1e-4, "TerrainHeight parity mismatch at (" + gx + "," + gz + "): got=" + gotH + " exp=" + expH);
  }
  const goldenSunDirs = [
    [0.0, [-0.000000000, -0.250380009, -0.968147635]],
    [6.0, [-0.245338216, 0.000000000, -0.969437540]],
    [12.0, [-0.000000000, 0.250380009, -0.968147635]],
    [15.0, [0.176151246, 0.175212607, -0.968644083]],
    [18.0, [0.245338216, 0.000000000, -0.969437540]]
  ];
  for (const [hr, expD] of goldenSunDirs) {
    const gotD = api.cppComputeSunDirection(hr);
    for (let c = 0; c < 3; c++) {
      assert.ok(Math.abs(gotD[c] - expD[c]) < 1e-5, "ComputeSunDirection parity mismatch at h=" + hr + " c=" + c + ": got=" + gotD[c] + " exp=" + expD[c]);
    }
  }
  // Benchmark 10-chunk prewarm & verify baked RGBA8 biome texels against C++ golden RGB
  const prewarmWorld = new api.World(0x20261223CAFEBABEn);
  const tPre = Date.now();
  prewarmWorld.farLandscape.prewarm(-5, 4);
  const preMs = Date.now() - tPre;
  const c0SlotIdx = prewarmWorld.farLandscape.chunkCache.get(0);
  const c0Px = prewarmWorld.farLandscape.slots[c0SlotIdx].pixels;
  const chkTexel = (label, iy, ix, expRgb) => {
    const o = (iy * 96 + ix) * 4;
    for (let c = 0; c < 3; c++) {
      const got = c0Px[o + c] / 255.0;
      assert.ok(Math.abs(got - expRgb[c]) <= 1.01 / 255.0, label + " texel mismatch c=" + c + ": got=" + got.toFixed(4) + " exp=" + expRgb[c].toFixed(4));
    }
  };
  chkTexel("shelf(chunk=0,iy=1,ix=48)", 1, 48, [0.286561161, 0.406717747, 0.146029219]);
  chkTexel("terr(chunk=0,iy=82,ix=48)", 82, 48, [0.466380626, 0.464185715, 0.259592265]);
  console.log("[PASS] C++ <-> JS golden parity OK (6 heights, 5 sun dirs, 2 biome texels, 10-chunk prewarm=" + preMs + " ms)");

  // Baked 96x256 RGBA8 biome textures across 18 reusable LRU slots (tex_id >= 19)
  assert.strictEqual(prewarmWorld.farLandscape.maxSlots, 18, "FarLandscapeMesh must have 18 reusable LRU slots");
  assert.strictEqual(prewarmWorld.farLandscape.slots.length, 18, "FarLandscapeMesh slots array must have length 18");
  let occupiedCount = 0, texturedDiff = 0;
  for (let s = 0; s < prewarmWorld.farLandscape.slots.length; s++) {
    const slot = prewarmWorld.farLandscape.slots[s];
    const mtl = prewarmWorld.materials.materials[slot.materialId];
    assert.strictEqual(mtl.tex_id, 19 + s, "Terrain slot " + s + " must bind tex_id " + (19 + s));
    if (slot.occupied) {
      occupiedCount++;
      assert.strictEqual(slot.pixels.length, 96 * 256 * 4, "Terrain slot texture must be 96x256 RGBA8");
      assert.ok(slot.version >= 1, "Occupied slot must have monotonic version >= 1");
      const p0 = slot.pixels[0], p1 = slot.pixels[1], p2 = slot.pixels[2];
      for (let k = 4; k < slot.pixels.length; k += 64) {
        if (slot.pixels[k] !== p0 || slot.pixels[k + 1] !== p1 || slot.pixels[k + 2] !== p2) texturedDiff++;
      }
    }
  }
  assert.ok(occupiedCount >= 10 && occupiedCount <= 18, "Expected 10..18 occupied terrain slots, got " + occupiedCount);
  assert.ok(texturedDiff > 500, "Baked biome textures must be non-uniform");

  // Block material specular/side parity, particle color parity & camera controller parity
  const soilMtl = world.materials.materials[world.grid.frontMtlIds[1]];
  const diamondMtl = world.materials.materials[world.grid.frontMtlIds[13]];
  const goldMtl = world.materials.materials[world.grid.frontMtlIds[9]];
  const lavaMtl = world.materials.materials[world.grid.frontMtlIds[14]];
  assert.strictEqual(world.grid.sideMtlIds[13], world.grid.frontMtlIds[13], "Diamond side faces must use Diamond material");
  assert.ok(Math.abs(diamondMtl.specular_exp - 64.0) < 1e-6 && Math.abs(diamondMtl.specular[0] - 0.65) < 1e-6, "Diamond specular parity");
  assert.ok(Math.abs(goldMtl.specular_exp - 36.0) < 1e-6 && Math.abs(goldMtl.specular[0] - 0.48) < 1e-6, "Gold specular parity");
  assert.ok(Math.abs(lavaMtl.specular_exp - 16.0) < 1e-6 && Math.abs(lavaMtl.specular[0] - 0.45) < 1e-6, "Lava specular parity");
  assert.ok(Math.abs(soilMtl.specular_exp - 12.0) < 1e-6 && Math.abs(soilMtl.specular[0] - 0.15) < 1e-6, "Soil specular parity");
  const gravelMtl = world.materials.materials[world.gravels.mtlId];
  assert.ok(Math.abs(gravelMtl.diffuse[0] - 0.6) < 1e-6 && Math.abs(gravelMtl.diffuse[2] - 0.4) < 1e-6 && gravelMtl.specular[0] === 0, "Gravel C++ color parity");
  const fumeMtl = world.materials.materials[world.fumes.mtlId];
  assert.ok(Math.abs(fumeMtl.diffuse[0] - 1.0) < 1e-6 && Math.abs(fumeMtl.ambient[0] - 0.5) < 1e-6 && fumeMtl.specular[0] === 0, "Fume C++ color parity");
  assert.ok(Number.isFinite(world.camera.position[2]) && world.camera.position[2] > 30.0, "CameraController C++ follow Z finite");
  console.log("[PASS] Arbitrary-X terrain, 96x256 biome textures, materials, particles & camera parity OK");
}

// 5. Device-agnostic performance & shader complexity budgets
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
  let m;
  while ((m = forRe.exec(skySec)) !== null) {
    const cond = m[2];
    const cmp = cond.match(/<(=)?\s*(\d+)/);
    if (cmp) {
      const bound = parseInt(cmp[2], 10) + (cmp[1] ? 1 : 0);
      if (bound > maxForBound) maxForBound = bound;
    }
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
assert.ok(!/\b\d+\.\d+[fF]\b/.test(api.CPP_GLSL_ES3_SKY_SRC), "Compiled GLSL ES3 sky must not contain float 'f' suffixes");
assert.ok(!api.CPP_GLSL_ES3_SKY_SRC.includes("FLT_MAX"), "Compiled GLSL ES3 sky must map FLT_MAX -> MISS_T");
// Strict WGSL static validator for compiled CPP_WGSL_SKY_SRC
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
    ["u_sky_", /\bu_sky_/],
    ["FLT_MAX", /\bFLT_MAX\b/],
    ["vecN(", /\bvec[234]\s*\(/],
    ["ivec3(", /\bivec3\s*\(/],
    ["ternary ?", /\?/],
    ["atan(", /\batan\s*\(/],
    ["float/int/uint cast", /\b(?:float|int|uint)\s*\(/],
    [".xyz. swizzle", /\.xyz\./],
    ["GLSL decl", /\b(?:float|int|uint|vec[234]|ivec3)\s+\w+/],
    ["uniform-shadowing var u:", /\bvar\s+u\s*:/],
    ["vec3(c)+0.5 broadcast", /vec3<f32>\(c\)\s*\+\s*0\.5/]
  ];
  for (const [label, re] of badWgsl) {
    assert.ok(!re.test(w), "CPP_WGSL_SKY_SRC contains illegal token (" + label + ")");
  }
  console.log("[PASS] Strict WGSL static validator OK (" + (Buffer.byteLength(w) / 1024).toFixed(1) + " KB)");
}
assert.ok(api.GL_FS_SRC.includes("SampleMaterialTex(texId, tuv) * m1.xyz"), "WebGL2 must multiply texture by material diffuse (soil wall 0.52x)");
assert.ok(api.WGSL_RT_SRC.includes("sample_mtl_tex(tex_id, tuv) * mtl.m1.xyz"), "WebGPU must multiply texture by material diffuse (soil wall 0.52x)");
const gl2Budget = checkWebSkyBudgets(
  "WebGL2", api.GL_FS_SRC,
  "SkyPcg(", "vec3 SkyBackdrop(", "vec3 SkyShadeCurvedOcean(",
  "SkyNoise2", "SkyFbm2", "SkyRidge2", "void main()"
);
const gpuBudget = checkWebSkyBudgets(
  "WebGPU", api.WGSL_RT_SRC,
  "fn SkyPcg(", "fn SkyBackdrop(", "fn SkyShadeCurvedOcean(",
  "SkyNoise2", "SkyFbm2", "SkyRidge2", "fn cs_main("
);
const webUploadBytes = world.bvh.triGeom36.byteLength + world.bvh.triAttr80Raw.byteLength + world.bvh.node4Count * 64;
assert.ok(world.bvh.triCount <= 20000, "Web triCount budget exceeded: " + world.bvh.triCount);
assert.ok(world.bvh.nodeCount <= 16000, "Web BVH2 nodeCount budget exceeded: " + world.bvh.nodeCount);
assert.ok(world.bvh.node4Count <= 3500, "Web BVH4 node4Count budget exceeded: " + world.bvh.node4Count);
assert.ok(webUploadBytes <= 3 * 1024 * 1024, "Web GPU upload budget exceeded: " + webUploadBytes);
console.log("[PASS] Device-agnostic performance & shader complexity budgets OK (gl2_maxFor=" + gl2Budget.maxForBound +
            ", gl2_oceanNoise=" + gl2Budget.oceanNoiseCount + ", gpu_maxFor=" + gpuBudget.maxForBound +
            ", gpu_oceanNoise=" + gpuBudget.oceanNoiseCount + ", web_tris=" + world.bvh.triCount +
            ", web_bvh4=" + world.bvh.node4Count + ", upload=" + (webUploadBytes / (1024 * 1024)).toFixed(2) + " MiB)");

// 6. Maintenance-surface budget: cpp2js.js + handwritten web/src/01..07.js < 235 KB
{
  const handFiles = [
    path.join(__dirname, "tools", "cpp2js.js"),
    ...srcFiles.slice(1).map(f => path.join(srcDir, f))
  ];
  let totalBytes = 0, totalLines = 0;
  for (const fp of handFiles) {
    const txt = fs.readFileSync(fp, "utf8");
    const b = Buffer.byteLength(txt, "utf8");
    const ln = txt.split("\n").length;
    totalBytes += b;
    totalLines += ln;
  }
  assert.ok(totalBytes < 235 * 1024, "Maintenance surface budget exceeded: " + totalBytes + " bytes");
  console.log("[PASS] Maintenance surface OK (cpp2js.js + 01..07.js = " +
              (totalBytes / 1024).toFixed(1) + " KB / " + totalLines + " lines; budget < 235 KB)");
}

console.log("\nALL WEB VERIFICATION CHECKS PASSED!");
