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
  const touchLayer = document.getElementById("dg4-touch");
  const touchToggleBtn = document.getElementById("dg4-touch-toggle");

  if (!root || !stage || !canvas || root.dataset.dg4Booted) return;
  root.dataset.dg4Booted = "1";

  const params = new URLSearchParams(window.location.search);
  const customBase = params.get("assets") || window.DG4_ASSET_BASE_URL;
  const assetBases = customBase ? [customBase] : defaultAssetBases;

  let startupSeed = 0x20261223CAFEBABEn;
  const seedParam = params.get("seed");
  if (seedParam) {
    try { startupSeed = BigInt(seedParam); } catch (e) { /* ignore invalid seed */ }
  } else if (typeof crypto !== "undefined" && crypto.getRandomValues) {
    const arr = new Uint32Array(2);
    crypto.getRandomValues(arr);
    startupSeed = (BigInt(arr[0]) << 32n) | BigInt(arr[1]);
  } else {
    startupSeed = (BigInt(Date.now()) << 20n) ^ BigInt(Math.floor(Math.random() * 0xFFFFFFFF));
  }
  if (startupSeed === 0n) startupSeed = 0x20261223CAFEBABEn;

  hud.textContent = `Digging Game 4 v${typeof DG4_VERSION !== "undefined" ? DG4_VERSION : "dev"} | Initializing WASM...`;
  const world = await World.create(startupSeed);
  const loader = new AssetLoader(assetBases, 6);
  let renderer = null;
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
        return true;
      } catch (e) {
        webgpuSupported = false;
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
      return true;
    } catch (err) {
      errBox.style.display = "block";
      errBox.textContent = "Failed to initialize WebGPU/WebGL2 ray tracer: " + err.message;
      hud.textContent = "GPU Error";
      return false;
    }
  }

  const reqBackend = (params.get("renderer") || "webgpu").toLowerCase();
  hud.textContent = `Digging Game 4 v${typeof DG4_VERSION !== "undefined" ? DG4_VERSION : "dev"} | Initializing GPU...`;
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
  resetBtn.addEventListener("click", () => { world.reset(); stage.focus(); });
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
    }
  }
  scaleSel.addEventListener("change", () => { resScale = parseFloat(scaleSel.value) || 1.0; updateResolution(); stage.focus(); });
  window.addEventListener("resize", updateResolution);
  document.addEventListener("fullscreenchange", updateResolution);
  updateResolution();
  syncPauseBtn();

  let lastTime = performance.now();
  let fpsAcc = 0, fpsFrames = 0;

  function loop(now) {
    const dt = Math.min((now - lastTime) / 1000, 0.05);
    lastTime = now;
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

    world.advance(dt, input);
    if (renderer) {
      world.buildFrame(renderer.isWebGPU);
      renderer.render(world);
    }

    if (!scrubbingTime && timeSlider) {
      timeSlider.value = world.timeOfDay.toFixed(2);
    }
    if (timeLabel) timeLabel.textContent = formatTimeOfDay(world.timeOfDay);

    fpsAcc += dt; fpsFrames++;
    if (fpsAcc >= 0.5) {
      const ms = (fpsAcc / fpsFrames) * 1000;
      const fps = fpsFrames / fpsAcc;
      const tag = renderer ? renderer.name : "...";
      const loadTxt = loader.progressText();
      const loadPart = loadTxt ? ` | ${loadTxt}` : "";
      const verTag = typeof DG4_VERSION !== "undefined" ? `v${DG4_VERSION} ` : "";
      hud.textContent = `${verTag}[${tag}] ${ms.toFixed(1)} ms (${fps.toFixed(0)} FPS) | ${world.width}x${world.height} | ${world.bvh.triCount} tris | ${formatTimeOfDay(world.timeOfDay)}${loadPart}`;
      fpsAcc = 0; fpsFrames = 0;
    }
    requestAnimationFrame(loop);
  }
  requestAnimationFrame(loop);
}
