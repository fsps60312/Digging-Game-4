// ============================================================================
// Diagnostic Ring-Buffer Logger (captures JS + native WASM stdout/stderr logs)
// ============================================================================
class Dg4Logger {
  constructor(maxEntries = 4000, pinnedBoot = 200) {
    this.maxEntries = maxEntries;
    this.pinnedBoot = pinnedBoot;
    this.bootEntries = [];
    this.ringEntries = [];
    this.droppedCount = 0;
    this.startMs = (typeof performance !== "undefined" && performance.now) ? performance.now() : Date.now();
  }
  _stamp() {
    const d = new Date();
    const p2 = (v) => String(v).padStart(2, "0");
    const p3 = (v) => String(v).padStart(3, "0");
    const nowMs = (typeof performance !== "undefined" && performance.now) ? performance.now() : Date.now();
    const el = Math.max(0, (nowMs - this.startMs) / 1000).toFixed(3).padStart(7, " ");
    return `[${d.getFullYear()}-${p2(d.getMonth() + 1)}-${p2(d.getDate())} ${p2(d.getHours())}:${p2(d.getMinutes())}:${p2(d.getSeconds())}.${p3(d.getMilliseconds())}] [+${el}s]`;
  }
  log(level, tag, message) {
    const lv = String(level || "INFO").toUpperCase().padEnd(5, " ").slice(0, 5);
    const tg = String(tag || "APP");
    const line = `${this._stamp()} [${lv}] [${tg}] ${String(message ?? "")}`;
    if (this.bootEntries.length < this.pinnedBoot) {
      this.bootEntries.push(line);
    } else {
      const cap = Math.max(1, this.maxEntries - this.pinnedBoot);
      if (this.ringEntries.length >= cap) {
        this.ringEntries.shift();
        this.droppedCount++;
      }
      this.ringEntries.push(line);
    }
    return line;
  }
  debug(tag, msg) { return this.log("DEBUG", tag, msg); }
  info(tag, msg)  { return this.log("INFO",  tag, msg); }
  warn(tag, msg)  { return this.log("WARN",  tag, msg); }
  error(tag, msg) { return this.log("ERROR", tag, msg); }
  fatal(tag, msg) { return this.log("FATAL", tag, msg); }
  count() { return this.bootEntries.length + this.ringEntries.length; }
  clear() {
    this.bootEntries.length = 0;
    this.ringEntries.length = 0;
    this.droppedCount = 0;
  }
  exportText(snapshot) {
    const ver = (typeof DG4_VERSION !== "undefined") ? DG4_VERSION : "dev";
    const out = [
      `=== Digging Game 4 Web Diagnostic Log (v${ver}) ===`,
      `Exported: ${new Date().toISOString()}`,
      `Entries: ${this.count()} (bootPinned=${this.bootEntries.length}, dropped=${this.droppedCount})`
    ];
    if (snapshot && typeof snapshot === "object") {
      out.push("--- Snapshot ---");
      for (const [k, v] of Object.entries(snapshot)) {
        out.push(`${k}: ${v}`);
      }
    }
    out.push("--- Log ---");
    for (const ln of this.bootEntries) out.push(ln);
    if (this.droppedCount > 0) {
      out.push(`... (${this.droppedCount} older mid-session entries dropped) ...`);
    }
    for (const ln of this.ringEntries) out.push(ln);
    return out.join("\n") + "\n";
  }
}
const dg4Log = new Dg4Logger();

// ============================================================================
// WebAssembly Engine Host, Zero-Copy Frame Views & Streaming Asset Loader
// Native C++23 engine runs inside build/wasm/dg4_engine.wasm (compiled by wasi-sdk clang++).
// ============================================================================
const DG4_LIVERY_COUNT = 3;
const DG4_BLOCK_FILES = [
  "Soil.png","Coal.png","Sulfur.png","Copper.png","Iron.png","Crystal.png","Jadeite.png","Silver.png",
  "Gold.png","Emerald.png","Ruby.png","Sapphire.png","Diamond.png","Lava.png","Rock.png","Ground.png"
];
const DG4_BLOCK_COLORS = [
  [148,86,36],[56,58,62],[222,208,48],[204,118,56],[146,150,156],[215,228,245],[76,186,116],[208,214,224],
  [242,198,46],[40,204,92],[218,38,62],[38,76,220],[210,232,248],[232,92,24],[96,98,104],[88,134,52]
];
const DG4_STATION_SPECS = [
  { obj: "models/gas_station/GasStation.obj",               mtl: "models/gas_station/GasStation.mtl" },
  { obj: "models/ore_processing_zone/OreProcessingZone.obj",mtl: "models/ore_processing_zone/OreProcessingZone.mtl" },
  { obj: "models/maintenance_plant/MaintenancePlant.obj",   mtl: "models/maintenance_plant/MaintenancePlant.mtl" },
  { obj: "models/upgrade_plant/UpgradePlant.obj",           mtl: "models/upgrade_plant/UpgradePlant.mtl" },
  { obj: "models/grocery_store/GroceryStore.obj",           mtl: "models/grocery_store/GroceryStore.mtl" },
  { obj: "models/danger_sign/DangerSign.obj",               mtl: "models/danger_sign/DangerSign.mtl" }
];

function decodeBase64(b64) {
  if (typeof Buffer !== "undefined") return new Uint8Array(Buffer.from(b64, "base64"));
  const bin = atob(b64), out = new Uint8Array(bin.length);
  for (let i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
  return out;
}
async function inflateRawBytes(u8) {
  if (typeof DecompressionStream !== "undefined") {
    const ds = new DecompressionStream("deflate-raw");
    const w = ds.writable.getWriter();
    w.write(u8); w.close();
    const buf = await new Response(ds.readable).arrayBuffer();
    return new Uint8Array(buf);
  }
  return new Uint8Array(require("zlib").inflateRawSync(u8));
}

async function instantiateDg4Wasm() {
  const t0 = (typeof performance !== "undefined" && performance.now) ? performance.now() : Date.now();
  const compressed = decodeBase64(DG4_WASM_DEFLATE_B64);
  const bytes = await inflateRawBytes(compressed);
  const t1 = (typeof performance !== "undefined" && performance.now) ? performance.now() : Date.now();
  const decoder = (typeof TextDecoder !== "undefined") ? new TextDecoder("utf-8") : null;
  let lineBuf = "";
  const emitWasmLine = (raw) => {
    const line = raw.replace(/\r$/, "").trim();
    if (!line) return;
    let level = "INFO";
    let body = line;
    const m = line.match(/^\[(DEBUG|INFO |WARN |ERROR|FATAL)\]\s*(.*)$/);
    if (m) { level = m[1].trim(); body = m[2]; }
    dg4Log.log(level, "WASM", body);
  };
  let inst = null;
  const wasi = {
    fd_write: (fd, iovs, n, nw) => {
      const dv = new DataView(inst.exports.memory.buffer);
      let tot = 0;
      for (let i = 0; i < n; i++) {
        const ptr = dv.getUint32(iovs + i * 8, true);
        const len = dv.getUint32(iovs + i * 8 + 4, true);
        tot += len;
        if ((fd === 1 || fd === 2) && len > 0) {
          const chunk = new Uint8Array(inst.exports.memory.buffer, ptr, len);
          const txt = decoder ? decoder.decode(chunk, { stream: true }) : String.fromCharCode(...chunk);
          lineBuf += txt;
          let nl;
          while ((nl = lineBuf.indexOf("\n")) >= 0) {
            emitWasmLine(lineBuf.slice(0, nl));
            lineBuf = lineBuf.slice(nl + 1);
          }
        }
      }
      dv.setUint32(nw, tot, true);
      return 0;
    },
    fd_close: () => 0,
    fd_seek: () => 0,
    fd_fdstat_get: (fd, statPtr) => {
      if (fd !== 1 && fd !== 2) return 8;
      const u8 = new Uint8Array(inst.exports.memory.buffer, statPtr, 24);
      u8.fill(0);
      u8[0] = 2; // __WASI_FILETYPE_CHARACTER_DEVICE
      return 0;
    },
    fd_prestat_get: () => 8,
    fd_prestat_dir_name: () => 8,
    environ_sizes_get: (c, s) => {
      const dv = new DataView(inst.exports.memory.buffer);
      dv.setUint32(c, 0, true); dv.setUint32(s, 0, true); return 0;
    },
    environ_get: () => 0,
    random_get: (ptr, len) => {
      const u8 = new Uint8Array(inst.exports.memory.buffer, ptr, len);
      if (typeof crypto !== "undefined" && crypto.getRandomValues) crypto.getRandomValues(u8);
      else for (let i = 0; i < len; i++) u8[i] = (i * 131 + 17) & 255;
      return 0;
    },
    proc_exit: (code) => {
      dg4Log.fatal("WASM", `proc_exit(${code})`);
      throw new Error("WASI exit(" + code + ")");
    }
  };
  const res = await WebAssembly.instantiate(bytes, { wasi_snapshot_preview1: wasi });
  inst = res.instance;
  if (inst.exports._initialize) inst.exports._initialize();
  if (lineBuf.trim()) { emitWasmLine(lineBuf); lineBuf = ""; }
  const t2 = (typeof performance !== "undefined" && performance.now) ? performance.now() : Date.now();
  const memMiB = (inst.exports.memory.buffer.byteLength / (1024 * 1024)).toFixed(2);
  dg4Log.info("WASM", `Loaded dg4_engine.wasm (deflate=${(compressed.byteLength / 1024).toFixed(1)} KB, raw=${(bytes.byteLength / 1024).toFixed(1)} KB, mem=${memMiB} MiB, inflate=${(t1 - t0).toFixed(1)} ms, inst=${(t2 - t1).toFixed(1)} ms)`);
  return { exports: inst.exports, wasmBytes: bytes.byteLength, compressedBytes: compressed.byteLength, inflateMs: t1 - t0, initMs: t2 - t1 };
}

class BlockAtlas {
  constructor() {
    this.tileSize = 50; this.size = 200;
    this.pixels = new Uint8Array(this.size * this.size * 4);
    this.canvas = (typeof document !== "undefined") ? document.createElement("canvas") : null;
    this.ctx = this.canvas ? this.canvas.getContext("2d") : null;
    if (this.canvas) { this.canvas.width = this.size; this.canvas.height = this.size; }
    this.version = 1; this.loadedCount = 0;
    for (let id = 0; id < 16; id++) {
      const tx = (id & 3) * 50, ty = (id >> 2) * 50, c = DG4_BLOCK_COLORS[id];
      for (let y = 0; y < 50; y++) {
        for (let x = 0; x < 50; x++) {
          const n = (((x * 37 + y * 17 + id * 53) & 31) - 16) * 0.8 + ((x === 0 || y === 0 || x === 49 || y === 49) ? -22 : 0);
          const o = ((ty + y) * 200 + (tx + x)) * 4;
          this.pixels[o]     = Math.max(0, Math.min(255, Math.round(c[0] + n)));
          this.pixels[o + 1] = Math.max(0, Math.min(255, Math.round(c[1] + n)));
          this.pixels[o + 2] = Math.max(0, Math.min(255, Math.round(c[2] + n)));
          this.pixels[o + 3] = 255;
        }
      }
    }
    if (this.ctx) this.ctx.putImageData(new ImageData(new Uint8ClampedArray(this.pixels.buffer), 200, 200), 0, 0);
  }
  setTileFromImage(tileId, img) {
    if (!this.ctx || tileId < 0 || tileId >= 16) return;
    this.ctx.drawImage(img, (tileId & 3) * 50, (tileId >> 2) * 50, 50, 50);
    this.loadedCount++; this.version++;
  }
}

class AssetLoader {
  constructor(baseUrls, maxConcurrent = 6) {
    this.baseUrls = baseUrls.map(u => u.endsWith("/") ? u : (u + "/"));
    this.maxConcurrent = maxConcurrent;
    this.active = 0; this.queue = []; this.totalJobs = 0; this.doneJobs = 0; this.failedJobs = 0;
  }
  progressText() { return this.doneJobs >= this.totalJobs ? "" : `${this.doneJobs}/${this.totalJobs} assets`; }
  _enqueue(fn) {
    this.totalJobs++;
    return new Promise((resolve) => { this.queue.push({ fn, resolve }); this._pump(); });
  }
  _pump() {
    while (this.active < this.maxConcurrent && this.queue.length > 0) {
      const item = this.queue.shift(); this.active++;
      const done = (res, failed) => {
        this.active--; this.doneJobs++;
        if (failed) this.failedJobs++;
        item.resolve(res);
        if (this.doneJobs === this.totalJobs && this.active === 0) {
          dg4Log.info("ASSET", `Streaming complete: ${this.doneJobs - this.failedJobs}/${this.totalJobs} OK, ${this.failedJobs} failed`);
        }
        this._pump();
      };
      Promise.resolve().then(item.fn).then(res => done(res, false), () => done(null, true));
    }
  }
  _retry(label, fn) {
    const delays = [300, 700, 1500, 3000];
    return this._enqueue(async () => {
      for (let i = 0; i <= delays.length; i++) {
        const base = this.baseUrls[i % this.baseUrls.length];
        try { return await fn(base); }
        catch (err) {
          if (i === delays.length) {
            dg4Log.warn("ASSET", `Failed permanently: ${label} (${err.message || err})`);
            throw err;
          }
          dg4Log.warn("ASSET", `Retry ${i + 1}/${delays.length} for ${label} from ${base}: ${err.message || err}`);
          await new Promise(r => setTimeout(r, delays[i]));
        }
      }
    });
  }
  fetchText(relPath) {
    return this._retry(relPath, async (base) => {
      const r = await fetch(base + relPath, { mode: "cors" });
      if (!r.ok) throw new Error(`HTTP ${r.status}`);
      return await r.text();
    });
  }
  loadImage(relPath) {
    return this._retry(relPath, (base) => new Promise((resolve, reject) => {
      const el = new Image(); el.crossOrigin = "anonymous";
      el.onload = () => resolve(el); el.onerror = () => reject(new Error("img error"));
      el.src = base + relPath;
    }));
  }
}

class WasmWorld {
  constructor(ex, seed) {
    this.ex = ex;
    this.worldSeed = BigInt(seed) & 0xFFFFFFFFFFFFFFFFn;
    this.width = 960; this.height = 540;
    this.liveryCount = DG4_LIVERY_COUNT;
    this.atlas = new BlockAtlas();
    this.encoder = new TextEncoder();
    this.lights = [];
    this.camera = { position: [0, 0, 30], direction: [0, 0, -1], up: [0, 1, 0], fov: Math.PI / 3 };
    this.sky = { enabled: true };
    this.bvh = { triCount: 0, nodeCount: 0, node4Count: 0, bvhData: null, triGeomData: null, triAttrData: null, bvh4Raw: null, triGeom36: null, triAttr80Raw: null };
    this.mtlFlat = new Float32Array(0);
    this.mtlCount = 0;
    this.pod = { liveryIndex: 0, liveryVersion: -1, liveryTextures: { size: 256, sidePos: null, sideNeg: null, roof: null }, position: [0, 0, 0], velocity: [0, 0, 0], theta: 0, isDigging: false, onGround: false };
    this.farLandscape = { maxSlots: 18, slots: Array.from({ length: 18 }, () => ({ occupied: true, version: 0, pixels: null })) };
    this.dayCyclePaused = false;
    this.timeOfDay = 15.0;
    this.stationsLoaded = 0;
    this.lastInitMs = 0;
    this.wasmBytes = 0;

    const lo = Number(this.worldSeed & 0xFFFFFFFFn) >>> 0;
    const hi = Number((this.worldSeed >> 32n) & 0xFFFFFFFFn) >>> 0;
    const tInit = (typeof performance !== "undefined" && performance.now) ? performance.now() : Date.now();
    this.ex.dg4_init(lo, hi);
    this.lastInitMs = ((typeof performance !== "undefined" && performance.now) ? performance.now() : Date.now()) - tInit;
    dg4Log.info("WORLD", `Initialized WASM world (seed=0x${this.worldSeed.toString(16)}, init=${this.lastInitMs.toFixed(1)} ms)`);
    this.syncFromWasm(false);
  }
  static async create(seed = 0x20261223CAFEBABEn) {
    const info = await instantiateDg4Wasm();
    const w = new WasmWorld(info.exports, seed);
    w.wasmBytes = info.wasmBytes;
    return w;
  }
  reset() {
    const lo = Number(this.worldSeed & 0xFFFFFFFFn) >>> 0;
    const hi = Number((this.worldSeed >> 32n) & 0xFFFFFFFFn) >>> 0;
    this.ex.dg4_reset(lo, hi);
    this.syncFromWasm(false);
  }
  setWorldSeed(seed) {
    this.worldSeed = BigInt(seed) & 0xFFFFFFFFFFFFFFFFn;
    const lo = Number(this.worldSeed & 0xFFFFFFFFn) >>> 0;
    const hi = Number((this.worldSeed >> 32n) & 0xFFFFFFFFn) >>> 0;
    this.ex.dg4_set_world_seed(lo, hi);
  }
  setTimeOfDay(hours) {
    const h = ((hours % 24) + 24) % 24;
    this.timeOfDay = h;
    this.ex.dg4_set_time_of_day(h);
  }
  setDayCyclePaused(paused) {
    this.dayCyclePaused = !!paused;
    this.ex.dg4_set_day_paused(paused ? 1 : 0);
  }
  setLivery(idx) {
    this.ex.dg4_set_livery(idx | 0);
    this.syncFromWasm(false);
  }
  resetCamera() { this.ex.dg4_reset_camera(); }
  applyManualCameraInput(keys, dt) {
    let mask = 0;
    if (keys.has("KeyT")) mask |= 1;
    if (keys.has("KeyG")) mask |= 2;
    if (keys.has("KeyF")) mask |= 4;
    if (keys.has("KeyH")) mask |= 8;
    if (keys.has("KeyR")) mask |= 16;
    if (keys.has("KeyY")) mask |= 32;
    if (keys.has("KeyZ")) mask |= 64;
    if (keys.has("KeyX")) mask |= 128;
    if (mask !== 0) this.ex.dg4_apply_camera_input(mask, dt);
  }
  loadStationText(idx, objTxt, mtlTxt) {
    const ob = this.encoder.encode(objTxt || "");
    const mb = this.encoder.encode(mtlTxt || "");
    if (!ob.length) return false;
    const op = this.ex.dg4_alloc(ob.length);
    const mp = mb.length ? this.ex.dg4_alloc(mb.length) : 0;
    new Uint8Array(this.ex.memory.buffer, op, ob.length).set(ob);
    if (mp) new Uint8Array(this.ex.memory.buffer, mp, mb.length).set(mb);
    const ok = this.ex.dg4_load_station_obj(idx, op, ob.length, mp, mb.length) !== 0;
    this.ex.dg4_free(op);
    if (mp) this.ex.dg4_free(mp);
    if (ok) this.stationsLoaded++;
    return ok;
  }
  loadAssetsAsync(loader, onUpdate) {
    for (let i = 0; i < DG4_BLOCK_FILES.length; i++) {
      loader.loadImage("textures/blocks/" + DG4_BLOCK_FILES[i]).then((img) => {
        if (img) { this.atlas.setTileFromImage(i, img); if (onUpdate) onUpdate(); }
      });
    }
    for (let i = 0; i < DG4_STATION_SPECS.length; i++) {
      const sp = DG4_STATION_SPECS[i];
      Promise.all([loader.fetchText(sp.obj), loader.fetchText(sp.mtl)]).then(([o, m]) => {
        if (!o) {
          dg4Log.warn("ASSET", `Station #${i} missing OBJ: ${sp.obj}`);
        } else if (this.loadStationText(i, o, m)) {
          dg4Log.info("ASSET", `Loaded station #${i}: ${sp.obj} (${o.length} B obj, ${(m || "").length} B mtl)`);
          if (onUpdate) onUpdate();
        } else {
          dg4Log.warn("ASSET", `WASM rejected station #${i}: ${sp.obj}`);
        }
      });
    }
  }
  advance(dt, input) {
    const mask = (input.thrust ? 1 : 0) | (input.brake ? 2 : 0) | (input.left ? 4 : 0) | (input.right ? 8 : 0);
    this.ex.dg4_advance(dt, mask);
  }
  buildFrame(forWebGPU = false) {
    this.ex.dg4_build_frame(this.width, this.height, forWebGPU ? 1 : 0);
    this.syncFromWasm(forWebGPU);
  }
  syncFromWasm(forWebGPU) {
    const ex = this.ex, buf = ex.memory.buffer;
    const f = new Float32Array(buf, ex.dg4_get_frame_state_ptr(), 118);
    this.camera.position  = [f[0], f[1], f[2]];
    this.camera.direction = [f[3], f[4], f[5]];
    this.camera.up        = [f[6], f[7], f[8]];
    this.camera.fov       = f[9];
    const lc = f[10] | 0;
    this.lights.length = lc;
    for (let i = 0; i < lc; i++) { const o = 12 + i * 4; this.lights[i] = [f[o], f[o + 1], f[o + 2], f[o + 3]]; }
    this.timeOfDay = f[44];
    this.sky = {
      enabled: f[11] > 0.5, time_of_day: f[44],
      sun_dir: [f[45], f[46], f[47]], sun_color: [f[48], f[49], f[50]], sun_tint: [f[51], f[52], f[53]],
      moon_dir: [f[54], f[55], f[56]], moon_color: [f[57], f[58], f[59]],
      ambient: [f[60], f[61], f[62]], zenith: [f[63], f[64], f[65]], horizon: [f[66], f[67], f[68]],
      cloud_color: [f[69], f[70], f[71]], night: f[72], cloud_time: f[73], seed: f[74],
      surface_y: f[75], slab_back_z: f[76], ground_far_z: f[77],
      sun_sphere: [f[78], f[79], f[80], f[81]], sun_pose: [f[82], f[83], f[84], f[85]],
      sun_eyes: [f[86], f[87], f[88], f[89]], sun_face: [f[90], f[91], f[92], f[93]],
      sky_event_a: [f[94], f[95], f[96], f[97]], sky_event_b: [f[98], f[99], f[100], f[101]]
    };
    this.pod.position = [f[102], f[103], f[104]];
    this.pod.velocity = [f[105], f[106], f[107]];
    this.pod.theta = f[108];
    this.pod.liveryIndex = f[109] | 0;
    this.dayCyclePaused = f[110] > 0.5;
    this.pod.isDigging = f[116] > 0.5;
    this.pod.onGround = f[117] > 0.5;
    const tc = f[111] | 0, n2 = f[112] | 0, n4 = f[113] | 0, mc = f[114] | 0, lv = f[115] | 0;
    this.bvh.triCount = tc; this.bvh.nodeCount = n2; this.bvh.node4Count = n4;
    this.mtlCount = mc;
    this.mtlFlat = mc > 0 ? new Float32Array(buf, ex.dg4_get_mtl_f32_ptr(), mc * 12) : new Float32Array(0);
    if (forWebGPU) {
      this.bvh.bvh4Raw      = n4 > 0 ? new Uint8Array(buf, ex.dg4_get_bvh4_ptr(), n4 * 64) : new Uint8Array(0);
      this.bvh.triGeom36    = tc > 0 ? new Float32Array(buf, ex.dg4_get_geom36_ptr(), tc * 9) : new Float32Array(0);
      this.bvh.triAttr80Raw = tc > 0 ? new Uint8Array(buf, ex.dg4_get_attr80_ptr(), tc * 80) : new Uint8Array(0);
    } else {
      this.bvh.bvhData     = n2 > 0 ? new Float32Array(buf, ex.dg4_get_bvh2_f32_ptr(), n2 * 8) : new Float32Array(0);
      this.bvh.triGeomData = tc > 0 ? new Float32Array(buf, ex.dg4_get_geom_f32_ptr(), tc * 12) : new Float32Array(0);
      this.bvh.triAttrData = tc > 0 ? new Float32Array(buf, ex.dg4_get_attr_f32_ptr(), tc * 20) : new Float32Array(0);
    }
    this.pod.liveryVersion = lv;
    this.pod.liveryTextures.sidePos = new Uint8Array(buf, ex.dg4_get_pod_livery_ptr(0), 256 * 256 * 4);
    this.pod.liveryTextures.sideNeg = new Uint8Array(buf, ex.dg4_get_pod_livery_ptr(1), 256 * 256 * 4);
    this.pod.liveryTextures.roof    = new Uint8Array(buf, ex.dg4_get_pod_livery_ptr(2), 256 * 256 * 4);
    for (let s = 0; s < 18; s++) {
      const slot = this.farLandscape.slots[s];
      slot.version = ex.dg4_get_terrain_slot_version(s);
      slot.pixels = new Uint8Array(buf, ex.dg4_get_terrain_slot_ptr(s), 96 * 256 * 4);
    }
  }
}
const World = WasmWorld;

function formatTimeOfDay(hours) {
  const mins = Math.floor(((hours % 24) + 24) % 24 * 60) % (24 * 60);
  return `${String(Math.floor(mins / 60)).padStart(2, "0")}:${String(mins % 60).padStart(2, "0")}`;
}
