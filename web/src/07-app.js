// ============================================================================
// Bootstrap, Controls & UI Wiring (standalone page or Blogspot HTML post)
// ============================================================================
async function bootDiggingGame4(defaultAssetBases) {
  const root = document.getElementById("dg4-root");
  const stage = document.getElementById("dg4-stage");
  let canvas = document.getElementById("dg4-canvas");
  const hud = document.getElementById("dg4-hud");
  const overlay = document.getElementById("dg4-overlay");
  const errBox = document.getElementById("dg4-error");
  const backendSel = document.getElementById("dg4-backend");
  const scaleSel = document.getElementById("dg4-scale");
  const liverySel = document.getElementById("dg4-livery");
  const timeSlider = document.getElementById("dg4-time");
  const timeLabel = document.getElementById("dg4-time-lbl");
  const pauseBtn = document.getElementById("dg4-pause");
  const resetBtn = document.getElementById("dg4-reset");
  const fsBtn = document.getElementById("dg4-fs");
  const helpBtn = document.getElementById("dg4-help-btn");
  const helpBox = document.getElementById("dg4-help");
  const logBtn = document.getElementById("dg4-log-btn");
  const logPanel = document.getElementById("dg4-log-panel");
  const logView = document.getElementById("dg4-log-view");
  const logMeta = document.getElementById("dg4-log-meta");
  const logDlBtn = document.getElementById("dg4-log-dl");
  const logCopyBtn = document.getElementById("dg4-log-copy");
  const logClearBtn = document.getElementById("dg4-log-clear");
  const touchLayer = document.getElementById("dg4-touch");
  const touchToggleBtn = document.getElementById("dg4-touch-toggle");

  if (!root || !stage || !canvas || root.dataset.dg4Booted) return;
  root.dataset.dg4Booted = "1";

  const verStr = (typeof DG4_VERSION !== "undefined") ? DG4_VERSION : "dev";
  const params = new URLSearchParams(window.location.search);
  const customBase = params.get("assets") || window.DG4_ASSET_BASE_URL;
  const assetBases = customBase ? [customBase] : defaultAssetBases;
  const reqBackend = (params.get("renderer") || "webgpu").toLowerCase();

  let startupSeed = 0x20261223CAFEBABEn;
  const seedParam = params.get("seed");
  if (seedParam) {
    try { startupSeed = BigInt(seedParam); } catch (e) { dg4Log.warn("BOOT", `Invalid seed query param: ${seedParam}`); }
  } else if (typeof crypto !== "undefined" && crypto.getRandomValues) {
    const arr = new Uint32Array(2);
    crypto.getRandomValues(arr);
    startupSeed = (BigInt(arr[0]) << 32n) | BigInt(arr[1]);
  } else {
    startupSeed = (BigInt(Date.now()) << 20n) ^ BigInt(Math.floor(Math.random() * 0xFFFFFFFF));
  }
  if (startupSeed === 0n) startupSeed = 0x20261223CAFEBABEn;

  // Wire diagnostic log panel, export API & crash handlers BEFORE WASM/GPU init
  let world = null;
  let loader = null;
  let renderer = null;
  let fatalHalted = false;
  const getSnapshot = () => ({
    version: `v${verStr}`,
    url: window.location.href,
    backend: renderer ? `${renderer.name} (${renderer.gpuInfo || "unknown"})` : "none",
    resolution: world ? `${world.width}x${world.height}` : `${canvas.width}x${canvas.height}`,
    dpr: window.devicePixelRatio || 1,
    seed: `0x${startupSeed.toString(16)}`,
    wasmBytes: world ? world.wasmBytes : 0,
    tris: world ? world.bvh.triCount : 0,
    bvh2: world ? world.bvh.nodeCount : 0,
    bvh4: world ? world.bvh.node4Count : 0,
    podPos: world ? world.pod.position.map(v => v.toFixed(2)).join(",") : "n/a",
    timeOfDay: world ? formatTimeOfDay(world.timeOfDay) : "n/a",
    stationsLoaded: world ? `${world.stationsLoaded}/${DG4_STATION_SPECS.length}` : "0",
    assets: loader ? `${loader.doneJobs}/${loader.totalJobs} (failed=${loader.failedJobs})` : "0"
  });
  const exportLogText = () => dg4Log.exportText(getSnapshot());
  window.DG4_EXPORT_LOG = exportLogText;
  const refreshLogView = () => {
    if (!logView || !logMeta) return;
    logView.value = exportLogText();
    logMeta.textContent = `${dg4Log.count()} entries (dropped=${dg4Log.droppedCount})`;
    logView.scrollTop = logView.scrollHeight;
  };
  if (logBtn && logPanel) {
    logBtn.addEventListener("click", () => {
      const show = logPanel.style.display !== "block";
      logPanel.style.display = show ? "block" : "none";
      logBtn.classList.toggle("dg4-on", show);
      if (show) refreshLogView();
    });
  }
  if (logDlBtn) {
    logDlBtn.addEventListener("click", () => {
      const d = new Date();
      const p2 = (v) => String(v).padStart(2, "0");
      const stamp = `${d.getFullYear()}${p2(d.getMonth() + 1)}${p2(d.getDate())}_${p2(d.getHours())}${p2(d.getMinutes())}${p2(d.getSeconds())}`;
      const fname = `digging_game_web_v${verStr}_${stamp}.log`;
      const blob = new Blob([exportLogText()], { type: "text/plain;charset=utf-8" });
      const url = URL.createObjectURL(blob);
      const a = document.createElement("a");
      a.href = url; a.download = fname;
      document.body.appendChild(a); a.click(); a.remove();
      setTimeout(() => URL.revokeObjectURL(url), 1000);
    });
  }
  if (logCopyBtn) {
    logCopyBtn.addEventListener("click", async () => {
      const txt = exportLogText();
      let copied = false;
      try {
        if (navigator.clipboard?.writeText) { await navigator.clipboard.writeText(txt); copied = true; }
      } catch (_) {}
      if (!copied && logView) {
        logView.value = txt; logView.select();
        try { copied = document.execCommand("copy"); } catch (_) {}
      }
      logCopyBtn.textContent = copied ? "Copied!" : "Failed";
      setTimeout(() => { logCopyBtn.textContent = "Copy"; }, 1200);
    });
  }
  if (logClearBtn) {
    logClearBtn.addEventListener("click", () => { dg4Log.clear(); dg4Log.info("LOG", "Cleared by user"); refreshLogView(); });
  }
  window.addEventListener("error", (ev) => {
    dg4Log.fatal("CRASH", `window.error: ${ev.message} (${ev.filename}:${ev.lineno}:${ev.colno})${ev.error?.stack ? " | " + ev.error.stack : ""}`);
    if (logPanel && logPanel.style.display === "block") refreshLogView();
  });
  window.addEventListener("unhandledrejection", (ev) => {
    const r = ev.reason;
    dg4Log.fatal("CRASH", `unhandledrejection: ${r?.message || r}${r?.stack ? " | " + r.stack : ""}`);
    if (logPanel && logPanel.style.display === "block") refreshLogView();
  });

  dg4Log.info("BOOT", `Digging Game 4 v${verStr} | url=${window.location.href} | reqBackend=${reqBackend} | seed=0x${startupSeed.toString(16)}`);
  dg4Log.info("BOOT", `ua=${navigator.userAgent} | cores=${navigator.hardwareConcurrency || "?"} | dpr=${window.devicePixelRatio || 1} | screen=${screen.width}x${screen.height} | touch=${("ontouchstart" in window) || (navigator.maxTouchPoints > 0)}`);
  dg4Log.info("BOOT", `assetBases=${assetBases.join(", ")}`);

  hud.textContent = `Digging Game 4 v${verStr} | Initializing WASM...`;
  try {
    world = await World.create(startupSeed);
  } catch (err) {
    dg4Log.fatal("WASM", `Failed to initialize WASM: ${err?.message || err}${err?.stack ? " | " + err.stack : ""}`);
    errBox.style.display = "block";
    errBox.textContent = "Failed to initialize WebAssembly engine: " + (err?.message || err) + " (click Log to export details)";
    hud.textContent = "WASM Error";
    if (logPanel) { logPanel.style.display = "block"; logBtn?.classList.add("dg4-on"); refreshLogView(); }
    return;
  }
  loader = new AssetLoader(assetBases, 6);
  let webgpuSupported = !!navigator.gpu;

  function replaceCanvas() {
    const next = document.createElement("canvas");
    next.id = "dg4-canvas";
    next.width = canvas.width;
    next.height = canvas.height;
    canvas.replaceWith(next);
    canvas = next;
    return canvas;
  }

  async function initRenderer(preferred) {
    if (renderer) {
      renderer.destroy();
      renderer = null;
      replaceCanvas();
    }
    errBox.style.display = "none";
    if (preferred === "webgpu" && navigator.gpu) {
      try {
        renderer = await WebGPURenderer.create(canvas, world);
        webgpuSupported = true;
        if (backendSel) backendSel.value = "webgpu";
        dg4Log.info("GPU", `Active backend: WebGPU (${renderer.gpuInfo})`);
        return true;
      } catch (e) {
        webgpuSupported = false;
        dg4Log.warn("GPU", `WebGPU init failed, falling back to WebGL2: ${e?.message || e}`);
        replaceCanvas();
      }
    }
    try {
      renderer = new WebGL2Renderer(canvas, world);
      if (backendSel) {
        backendSel.value = "webgl2";
        const opt = backendSel.querySelector('option[value="webgpu"]');
        if (opt && !webgpuSupported) opt.disabled = true;
      }
      dg4Log.info("GPU", `Active backend: WebGL2 (${renderer.gpuInfo})`);
      return true;
    } catch (err) {
      dg4Log.fatal("GPU", `Failed to initialize WebGPU/WebGL2: ${err?.message || err}${err?.stack ? " | " + err.stack : ""}`);
      errBox.style.display = "block";
      errBox.textContent = "Failed to initialize WebGPU/WebGL2 ray tracer: " + err.message + " (click Log to export details)";
      hud.textContent = "GPU Error";
      if (logPanel) { logPanel.style.display = "block"; logBtn?.classList.add("dg4-on"); refreshLogView(); }
      return false;
    }
  }

  hud.textContent = `Digging Game 4 v${verStr} | Initializing GPU...`;
  const ok = await initRenderer(reqBackend === "webgl2" ? "webgl2" : "webgpu");
  if (!ok) return;

  // Start streaming 16 block PNGs + 5 3D stations from local/GitHub Pages/raw fallback
  world.loadAssetsAsync(loader, null);

  let focused = false;
  const keys = new Set();
  const touchKeys = new Set();
  const activePointers = new Map();
  let touchVisible = ("ontouchstart" in window) || (navigator.maxTouchPoints > 0);
  let scrubbingTime = false;

  function syncOverlay() {
    if (focused || touchVisible) overlay.classList.add("hidden");
    else overlay.classList.remove("hidden");
  }
  function setTouchVisible(v) {
    touchVisible = v;
    touchLayer.classList.toggle("visible", v);
    touchToggleBtn.classList.toggle("dg4-on", v);
    if (!v) {
      activePointers.clear();
      touchKeys.clear();
      for (const btn of touchLayer.querySelectorAll(".dg4-tbtn")) btn.classList.remove("active");
    }
    syncOverlay();
  }
  setTouchVisible(touchVisible);

  // Multi-touch pointer bindings (prevents Android long-press vibration & text selection)
  for (const btn of touchLayer.querySelectorAll(".dg4-tbtn")) {
    const code = btn.getAttribute("data-key");
    const release = (e) => {
      const ent = activePointers.get(e.pointerId);
      if (!ent) return;
      activePointers.delete(e.pointerId);
      touchKeys.delete(ent.code);
      ent.btn.classList.remove("active");
    };
    btn.addEventListener("pointerdown", (e) => {
      e.preventDefault(); e.stopPropagation();
      if (activePointers.has(e.pointerId)) return;
      try { btn.setPointerCapture(e.pointerId); } catch (_) {}
      activePointers.set(e.pointerId, { code, btn });
      touchKeys.add(code);
      btn.classList.add("active");
    });
    btn.addEventListener("pointerup", release);
    btn.addEventListener("pointercancel", release);
    btn.addEventListener("lostpointercapture", release);
    btn.addEventListener("touchstart", (e) => { e.preventDefault(); e.stopPropagation(); }, { passive: false });
    btn.addEventListener("touchmove",  (e) => { e.preventDefault(); e.stopPropagation(); }, { passive: false });
    btn.addEventListener("selectstart", (e) => e.preventDefault());
    btn.addEventListener("contextmenu", (e) => e.preventDefault());
  }
  stage.addEventListener("selectstart", (e) => e.preventDefault());
  stage.addEventListener("contextmenu", (e) => e.preventDefault());
  touchToggleBtn.addEventListener("click", () => setTouchVisible(!touchVisible));

  const GAME_KEYS = new Set([
    "KeyW", "KeyA", "KeyS", "KeyD", "ArrowUp", "ArrowDown", "ArrowLeft", "ArrowRight",
    "KeyT", "KeyG", "KeyF", "KeyH", "KeyR", "KeyY", "KeyZ", "KeyX",
    "BracketLeft", "BracketRight", "F1", "F8", "KeyP", "Slash"
  ]);
  const toggleHelp = () => {
    const show = helpBox.style.display !== "block";
    helpBox.style.display = show ? "block" : "none";
    helpBtn.classList.toggle("dg4-on", show);
  };
  const syncPauseBtn = () => {
    pauseBtn.classList.toggle("dg4-on", world.dayCyclePaused);
    pauseBtn.textContent = world.dayCyclePaused ? "Resume (P)" : "Pause (P)";
  };

  stage.addEventListener("click", () => stage.focus());
  stage.addEventListener("focus", () => { focused = true; syncOverlay(); });
  stage.addEventListener("blur",  () => { focused = false; keys.clear(); syncOverlay(); });
  window.addEventListener("keydown", (e) => {
    if (!focused) return;
    if (!GAME_KEYS.has(e.code)) return;
    e.preventDefault();
    if (!e.repeat) {
      if (e.code === "F1") world.resetCamera();
      else if (e.code === "F8") {
        const next = (world.pod.liveryIndex + 1) % world.liveryCount;
        world.setLivery(next);
        if (liverySel) liverySel.value = String(next);
      } else if (e.code === "KeyP") {
        world.setDayCyclePaused(!world.dayCyclePaused);
        syncPauseBtn();
      } else if (e.code === "Slash") {
        toggleHelp();
      }
    }
    keys.add(e.code);
  });
  window.addEventListener("keyup", (e) => { keys.delete(e.code); });

  if (backendSel) {
    backendSel.addEventListener("change", async () => {
      const target = backendSel.value;
      hud.textContent = `Switching to ${target.toUpperCase()}...`;
      await initRenderer(target);
      fpsAcc = 0; fpsFrames = 0;
      stage.focus();
    });
  }
  if (liverySel) {
    liverySel.addEventListener("change", () => {
      world.setLivery(parseInt(liverySel.value, 10) || 0);
      stage.focus();
    });
  }
  if (timeSlider) {
    timeSlider.addEventListener("pointerdown", () => { scrubbingTime = true; });
    timeSlider.addEventListener("pointerup", () => { scrubbingTime = false; });
    timeSlider.addEventListener("input", () => {
      world.setTimeOfDay(parseFloat(timeSlider.value) || 0);
      if (timeLabel) timeLabel.textContent = formatTimeOfDay(world.timeOfDay);
    });
  }
  pauseBtn.addEventListener("click", () => {
    world.setDayCyclePaused(!world.dayCyclePaused);
    syncPauseBtn();
    stage.focus();
  });
  helpBtn.addEventListener("click", () => { toggleHelp(); });
  resetBtn.addEventListener("click", () => { dg4Log.info("APP", "World reset requested"); world.reset(); stage.focus(); });
  fsBtn.addEventListener("click", () => {
    if (!document.fullscreenElement) stage.requestFullscreen?.();
    else document.exitFullscreen?.();
    stage.focus();
  });

  let resScale = parseFloat(scaleSel.value) || 1.0;
  function updateResolution() {
    const rect = stage.getBoundingClientRect();
    const isFs = !!document.fullscreenElement;
    const dpr = Math.min(window.devicePixelRatio || 1, isFs ? 1.5 : 1.25);
    let w = Math.max(160, Math.round(rect.width * dpr * resScale));
    let h = Math.max(90,  Math.round(rect.height * dpr * resScale));
    const maxW = isFs ? 1920 : 1280;
    if (w > maxW) {
      h = Math.max(90, Math.round(h * (maxW / w)));
      w = maxW;
    }
    if (canvas.width !== w || canvas.height !== h) {
      canvas.width = w; canvas.height = h;
      world.width = w; world.height = h;
      dg4Log.info("RESIZE", `Canvas=${w}x${h} (scale=${resScale}, dpr=${dpr.toFixed(2)}, fs=${isFs})`);
    }
  }
  scaleSel.addEventListener("change", () => { resScale = parseFloat(scaleSel.value) || 1.0; dg4Log.info("APP", `Resolution scale=${resScale}`); updateResolution(); stage.focus(); });
  window.addEventListener("resize", updateResolution);
  document.addEventListener("fullscreenchange", updateResolution);
  updateResolution();
  syncPauseBtn();

  let lastTime = performance.now();
  let fpsAcc = 0, fpsFrames = 0;
  let perfAcc = 0, perfFrames = 0, perfMaxMs = 0, lastStallMs = 0;

  function loop(now) {
    if (fatalHalted) return;
    const rawMs = now - lastTime;
    const dt = Math.min(rawMs / 1000, 0.05);
    lastTime = now;
    if (rawMs > 120 && !document.hidden && (now - lastStallMs) >= 2000) {
      lastStallMs = now;
      dg4Log.warn("STALL", `Frame gap=${rawMs.toFixed(1)} ms (${world.width}x${world.height}, tris=${world.bvh.triCount})`);
    }
    updateResolution();

    world.applyManualCameraInput(keys, dt);
    if (keys.has("BracketLeft")) world.setTimeOfDay(world.timeOfDay - 3.0 * dt);
    if (keys.has("BracketRight")) world.setTimeOfDay(world.timeOfDay + 3.0 * dt);

    const input = {
      thrust: keys.has("KeyW") || keys.has("ArrowUp")    || touchKeys.has("KeyW"),
      brake:  keys.has("KeyS") || keys.has("ArrowDown")  || touchKeys.has("KeyS"),
      left:   keys.has("KeyA") || keys.has("ArrowLeft")  || touchKeys.has("KeyA"),
      right:  keys.has("KeyD") || keys.has("ArrowRight") || touchKeys.has("KeyD")
    };

    try {
      world.advance(dt, input);
      if (renderer) {
        world.buildFrame(renderer.isWebGPU);
        renderer.render(world);
      }
    } catch (err) {
      fatalHalted = true;
      dg4Log.fatal("CRASH", `Render loop exception: ${err?.message || err}${err?.stack ? " | " + err.stack : ""}`);
      errBox.style.display = "block";
      errBox.textContent = "Render loop crashed: " + (err?.message || err) + " (click Log to export details)";
      hud.textContent = "Runtime Crash";
      if (logPanel) { logPanel.style.display = "block"; logBtn?.classList.add("dg4-on"); refreshLogView(); }
      return;
    }

    if (!scrubbingTime && timeSlider) {
      timeSlider.value = world.timeOfDay.toFixed(2);
    }
    if (timeLabel) timeLabel.textContent = formatTimeOfDay(world.timeOfDay);

    fpsAcc += dt; fpsFrames++;
    perfAcc += rawMs; perfFrames++;
    if (rawMs > perfMaxMs) perfMaxMs = rawMs;
    if (perfAcc >= 10000) {
      const avgMs = perfAcc / perfFrames;
      const fps = 1000 / Math.max(0.01, avgMs);
      const pos = world.pod.position.map(v => v.toFixed(1)).join(",");
      dg4Log.info("PERF", `[${renderer ? renderer.name : "none"}] avg=${avgMs.toFixed(1)} ms max=${perfMaxMs.toFixed(1)} ms (${fps.toFixed(1)} FPS) | ${world.width}x${world.height} | tris=${world.bvh.triCount} bvh4=${world.bvh.node4Count} | pod=(${pos}) | assets=${loader.doneJobs}/${loader.totalJobs}`);
      perfAcc = 0; perfFrames = 0; perfMaxMs = 0;
    }
    if (fpsAcc >= 0.5) {
      const ms = (fpsAcc / fpsFrames) * 1000;
      const fps = fpsFrames / fpsAcc;
      const tag = renderer ? renderer.name : "...";
      const loadTxt = loader.progressText();
      const loadPart = loadTxt ? ` | ${loadTxt}` : "";
      hud.textContent = `v${verStr} [${tag}] ${ms.toFixed(1)} ms (${fps.toFixed(0)} FPS) | ${world.width}x${world.height} | ${world.bvh.triCount} tris | ${formatTimeOfDay(world.timeOfDay)}${loadPart}`;
      fpsAcc = 0; fpsFrames = 0;
    }
    requestAnimationFrame(loop);
  }
  requestAnimationFrame(loop);
}
