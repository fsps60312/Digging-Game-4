// Bootstrap, Controls & UI Wiring (standalone page or Blogspot HTML post)
async function bootDiggingGame4(defaultAssetBases) {
  const $ = (id) => document.getElementById(id);
  const root = $("dg4-root"), stage = $("dg4-stage"), hud = $("dg4-hud"), overlay = $("dg4-overlay"), errBox = $("dg4-error");
  let canvas = $("dg4-canvas");
  const backendSel = $("dg4-backend"), scaleSel = $("dg4-scale"), liverySel = $("dg4-livery");
  const timeSlider = $("dg4-time"), timeLabel = $("dg4-time-lbl"), pauseBtn = $("dg4-pause"), powerBtn = $("dg4-power");
  const resetBtn = $("dg4-reset"), fsBtn = $("dg4-fs"), helpBtn = $("dg4-help-btn"), helpBox = $("dg4-help");
  const logBtn = $("dg4-log-btn"), logPanel = $("dg4-log-panel"), logView = $("dg4-log-view"), logMeta = $("dg4-log-meta");
  const logDlBtn = $("dg4-log-dl"), logCopyBtn = $("dg4-log-copy"), logClearBtn = $("dg4-log-clear");
  const touchLayer = $("dg4-touch"), touchToggleBtn = $("dg4-touch-toggle");
  if (!root || !stage || !canvas || root.dataset.dg4Booted) return;
  root.dataset.dg4Booted = "1";

  const ovTitle = overlay?.querySelector(".dg4-title"), ovSub = overlay?.querySelector(".dg4-sub");
  const defOvTitle = ovTitle ? ovTitle.textContent : "", defOvSub = ovSub ? ovSub.textContent : "";
  const verStr = (typeof DG4_VERSION !== "undefined") ? DG4_VERSION : "dev";
  const params = new URLSearchParams(window.location.search);
  const customBase = params.get("assets") || window.DG4_ASSET_BASE_URL;
  const assetBases = customBase ? [customBase] : defaultAssetBases;
  const reqBackend = (params.get("renderer") || "webgpu").toLowerCase();

  let startupSeed = 0x20261223CAFEBABEn;
  const seedParam = params.get("seed");
  if (seedParam) {
    try { startupSeed = BigInt(seedParam); } catch (e) { dg4Log.warn("BOOT", `Invalid seed: ${seedParam}`); }
  } else if (typeof crypto !== "undefined" && crypto.getRandomValues) {
    const a = new Uint32Array(2); crypto.getRandomValues(a);
    startupSeed = (BigInt(a[0]) << 32n) | BigInt(a[1]);
  } else {
    startupSeed = (BigInt(Date.now()) << 20n) ^ BigInt(Math.floor(Math.random() * 0xFFFFFFFF));
  }
  if (startupSeed === 0n) startupSeed = 0x20261223CAFEBABEn;

  let world = null, loader = null, renderer = null, fatalHalted = false;
  let focused = (document.activeElement === stage);
  let gamePaused = params.get("paused") === "1", tabHidden = !!document.hidden, rafId = 0;
  let touchVisible = ("ontouchstart" in window) || (navigator.maxTouchPoints > 0);
  const keys = new Set(), touchKeys = new Set(), activePointers = new Map();

  const syncOverlay = () => {
    if (ovTitle && ovSub) {
      ovTitle.textContent = gamePaused ? "Paused (Battery Saver)" : defOvTitle;
      ovSub.textContent = gamePaused ? "Click stage or press P to resume" : defOvSub;
    }
    overlay.classList.toggle("hidden", !gamePaused && (focused || touchVisible));
  };
  const focusStage = () => {
    focused = true;
    try { stage.focus({ preventScroll: true }); } catch (_) { stage.focus(); }
    syncOverlay();
  };
  // Attach early so clicks during WASM/GPU init are never lost
  stage.addEventListener("focus", () => { focused = true; syncOverlay(); });
  stage.addEventListener("blur", () => { focused = false; keys.clear(); syncOverlay(); });

  const getSnapshot = () => ({
    version: `v${verStr}`, url: window.location.href, paused: gamePaused,
    backend: renderer ? `${renderer.name} (${renderer.gpuInfo || "unknown"})` : "none",
    resolution: world ? `${world.width}x${world.height}` : `${canvas.width}x${canvas.height}`,
    dpr: window.devicePixelRatio || 1, seed: `0x${startupSeed.toString(16)}`,
    wasmBytes: world ? world.wasmBytes : 0, tris: world ? world.bvh.triCount : 0,
    bvh2: world ? world.bvh.nodeCount : 0, bvh4: world ? world.bvh.node4Count : 0,
    podPos: world ? world.pod.position.map(v => v.toFixed(2)).join(",") : "n/a",
    timeOfDay: world ? formatTimeOfDay(world.timeOfDay) : "n/a",
    stationsLoaded: world ? `${world.stationsLoaded}/${DG4_STATION_SPECS.length}` : "0",
    assets: loader ? `${loader.doneJobs}/${loader.totalJobs} (failed=${loader.failedJobs})` : "0"
  });
  const exportLogText = () => dg4Log.exportText(getSnapshot());
  window.DG4_EXPORT_LOG = exportLogText;
  let logTimer=0;
  const refreshLogView=(force=false)=>{
    if(!logView||!logMeta)return;
    const prev=logView.scrollTop,atBot=force||(logView.scrollHeight-prev-logView.clientHeight<=24);
    logView.value=exportLogText();
    logMeta.textContent=`${dg4Log.count()} entries (dropped=${dg4Log.droppedCount})`;
    logView.scrollTop=atBot?logView.scrollHeight:prev;
  };
  dg4Log.onChange=()=>{
    if(!logPanel||logPanel.style.display!=="block"||logTimer)return;
    logTimer=setTimeout(()=>{logTimer=0;refreshLogView(false);},100);
  };
  const showLog=()=>{if(logPanel){logPanel.style.display="block";logBtn?.classList.add("dg4-on");refreshLogView(true);}};
  logBtn?.addEventListener("click",()=>{
    const show=logPanel.style.display!=="block";
    logPanel.style.display=show?"block":"none";
    logBtn.classList.toggle("dg4-on",show);
    if(show)refreshLogView(true);
  });
  logDlBtn?.addEventListener("click", () => {
    const d = new Date(), p2 = (v) => String(v).padStart(2, "0");
    const stamp = `${d.getFullYear()}${p2(d.getMonth() + 1)}${p2(d.getDate())}_${p2(d.getHours())}${p2(d.getMinutes())}${p2(d.getSeconds())}`;
    const url = URL.createObjectURL(new Blob([exportLogText()], { type: "text/plain;charset=utf-8" }));
    const a = document.createElement("a"); a.href = url; a.download = `digging_game_web_v${verStr}_${stamp}.log`;
    document.body.appendChild(a); a.click(); a.remove();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
  });
  logCopyBtn?.addEventListener("click", async () => {
    const txt = exportLogText(); let copied = false;
    try { if (navigator.clipboard?.writeText) { await navigator.clipboard.writeText(txt); copied = true; } } catch (_) {}
    if (!copied && logView) { logView.value = txt; logView.select(); try { copied = document.execCommand("copy"); } catch (_) {} }
    logCopyBtn.textContent = copied ? "Copied!" : "Failed";
    setTimeout(() => { logCopyBtn.textContent = "Copy"; }, 1200);
  });
  logClearBtn?.addEventListener("click",()=>{dg4Log.clear();dg4Log.info("LOG","Cleared by user");refreshLogView(true);});
  window.addEventListener("error", (ev) => {
    dg4Log.fatal("CRASH", `window.error: ${ev.message} (${ev.filename}:${ev.lineno}:${ev.colno})${ev.error?.stack ? " | " + ev.error.stack : ""}`);
    if (logPanel?.style.display === "block") refreshLogView();
  });
  window.addEventListener("unhandledrejection", (ev) => {
    const r = ev.reason;
    dg4Log.fatal("CRASH", `unhandledrejection: ${r?.message || r}${r?.stack ? " | " + r.stack : ""}`);
    if (logPanel?.style.display === "block") refreshLogView();
  });

  dg4Log.info("BOOT", `Digging Game 4 v${verStr} | url=${window.location.href} | req=${reqBackend} | seed=0x${startupSeed.toString(16)}`);
  dg4Log.info("BOOT", `ua=${navigator.userAgent} | cores=${navigator.hardwareConcurrency || "?"} | dpr=${window.devicePixelRatio || 1} | screen=${screen.width}x${screen.height} | touch=${touchVisible}`);
  dg4Log.info("BOOT", `assetBases=${assetBases.join(", ")}`);

  hud.textContent = `Digging Game 4 v${verStr} | Initializing WASM...`;
  try { world = await World.create(startupSeed); }
  catch (err) {
    dg4Log.fatal("WASM", `Init failed: ${err?.message || err}${err?.stack ? " | " + err.stack : ""}`);
    errBox.style.display = "block";
    errBox.textContent = `Failed to initialize WebAssembly engine: ${err?.message || err} (click Log to export)`;
    hud.textContent = "WASM Error"; showLog(); return;
  }
  loader = new AssetLoader(assetBases, 6);
  let webgpuSupported = !!navigator.gpu;

  const replaceCanvas = () => {
    const next = document.createElement("canvas");
    next.id = "dg4-canvas"; next.width = canvas.width; next.height = canvas.height;
    canvas.replaceWith(next); canvas = next; return canvas;
  };
  async function initRenderer(preferred) {
    if (renderer) { renderer.destroy(); renderer = null; replaceCanvas(); }
    errBox.style.display = "none";
    if (preferred === "webgpu" && navigator.gpu) {
      try {
        renderer = await WebGPURenderer.create(canvas, world); webgpuSupported = true;
        if (backendSel) backendSel.value = "webgpu";
        dg4Log.info("GPU", `Active backend: WebGPU (${renderer.gpuInfo})`); return true;
      } catch (e) {
        webgpuSupported = false;
        dg4Log.warn("GPU", `WebGPU init failed, fallback WebGL2: ${e?.message || e}`);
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
      dg4Log.info("GPU", `Active backend: WebGL2 (${renderer.gpuInfo})`); return true;
    } catch (err) {
      dg4Log.fatal("GPU", `GPU init failed: ${err?.message || err}${err?.stack ? " | " + err.stack : ""}`);
      errBox.style.display = "block";
      errBox.textContent = `Failed to initialize WebGPU/WebGL2: ${err.message} (click Log to export)`;
      hud.textContent = "GPU Error"; showLog(); return false;
    }
  }

  hud.textContent = `Digging Game 4 v${verStr} | Initializing GPU...`;
  if (!(await initRenderer(reqBackend === "webgl2" ? "webgl2" : "webgpu"))) return;
  world.loadAssetsAsync(loader, null);

  let scrubbingTime = false, lastTime = performance.now(), fpsAcc = 0, fpsFrames = 0;
  let perfAcc=0, perfFrames=0, perfMaxMs=0, lastStallMs=0;
  let perfAdv=0, perfBvh=0, perfSub=0, lastAdv=0, lastBvh=0, lastSub=0;
  const clearInputs = () => {
    keys.clear(); activePointers.clear(); touchKeys.clear();
    for (const btn of touchLayer.querySelectorAll(".dg4-tbtn")) btn.classList.remove("active");
  };
  const setTouchVisible = (v) => {
    touchVisible = v; touchLayer.classList.toggle("visible", v); touchToggleBtn.classList.toggle("dg4-on", v);
    if (!v) { activePointers.clear(); touchKeys.clear(); for (const b of touchLayer.querySelectorAll(".dg4-tbtn")) b.classList.remove("active"); }
    syncOverlay();
  };
  setTouchVisible(touchVisible);

  const renderOnce = () => {
    if (!renderer || fatalHalted) return;
    try { world.buildFrame(renderer.isWebGPU); renderer.render(world); }
    catch (err) {
      fatalHalted = true; stopLoop();
      dg4Log.fatal("CRASH", `Render failed: ${err?.message || err}${err?.stack ? " | " + err.stack : ""}`);
      errBox.style.display = "block"; errBox.textContent = `Render loop crashed: ${err?.message || err} (click Log to export)`;
      hud.textContent = "Runtime Crash"; showLog();
    }
  };
  const stopLoop = () => { if (rafId) { cancelAnimationFrame(rafId); rafId = 0; } };
  const startLoop = () => {
    if (fatalHalted || gamePaused || tabHidden || rafId) return;
    lastTime = performance.now(); fpsAcc = 0; fpsFrames = 0;
    rafId = requestAnimationFrame(loop);
  };
  const setGamePaused = (p) => {
    gamePaused = !!p;
    if (powerBtn) { powerBtn.textContent = gamePaused ? "Resume (P)" : "Pause (P)"; powerBtn.classList.toggle("dg4-on", gamePaused); }
    if (gamePaused) {
      clearInputs(); stopLoop();
      hud.textContent = `v${verStr} PAUSED (Battery Saver)`;
      dg4Log.info("APP", "Game paused (battery saver)");
    } else {
      dg4Log.info("APP", "Game resumed");
      startLoop();
    }
    syncOverlay();
  };

  for (const btn of touchLayer.querySelectorAll(".dg4-tbtn")) {
    const code = btn.getAttribute("data-key");
    const rel = (e) => {
      const ent = activePointers.get(e.pointerId); if (!ent) return;
      activePointers.delete(e.pointerId); touchKeys.delete(ent.code); ent.btn.classList.remove("active");
    };
    btn.addEventListener("pointerdown", (e) => {
      e.preventDefault(); e.stopPropagation();
      if (activePointers.has(e.pointerId)) return;
      try { btn.setPointerCapture(e.pointerId); } catch (_) {}
      activePointers.set(e.pointerId, { code, btn }); touchKeys.add(code); btn.classList.add("active");
    });
    btn.addEventListener("pointerup", rel); btn.addEventListener("pointercancel", rel); btn.addEventListener("lostpointercapture", rel);
    btn.addEventListener("touchstart", (e) => { e.preventDefault(); e.stopPropagation(); }, { passive: false });
    btn.addEventListener("touchmove", (e) => { e.preventDefault(); e.stopPropagation(); }, { passive: false });
    btn.addEventListener("selectstart", (e) => e.preventDefault());
    btn.addEventListener("contextmenu", (e) => e.preventDefault());
  }
  stage.addEventListener("selectstart", (e) => e.preventDefault());
  stage.addEventListener("contextmenu", (e) => e.preventDefault());
  touchToggleBtn.addEventListener("click", () => setTouchVisible(!touchVisible));

  const GAME_KEYS = new Set([
    "KeyW","KeyA","KeyS","KeyD","ArrowUp","ArrowDown","ArrowLeft","ArrowRight",
    "KeyT","KeyG","KeyF","KeyH","KeyR","KeyY","KeyZ","KeyX","BracketLeft","BracketRight","Backslash","F1","F8","KeyP","Slash"
  ]);
  const toggleHelp = () => { const show = helpBox.style.display !== "block"; helpBox.style.display = show ? "block" : "none"; helpBtn.classList.toggle("dg4-on", show); };
  const syncPauseBtn = () => { pauseBtn.classList.toggle("dg4-on", world.dayCyclePaused); pauseBtn.textContent = world.dayCyclePaused ? "Sun: Hold" : "Sun (\\)"; };

  const onStageActivate = () => { if (gamePaused) setGamePaused(false); focusStage(); };
  stage.addEventListener("pointerdown", onStageActivate);
  stage.addEventListener("click", onStageActivate);
  window.addEventListener("keydown", (e) => {
    if (document.activeElement === stage) focused = true;
    const ae = document.activeElement;
    const typing = ae && (ae.tagName === "INPUT" || ae.tagName === "TEXTAREA" || ae.tagName === "SELECT" || ae.isContentEditable);
    if (e.code === "KeyP" && !e.repeat && !typing && (focused || gamePaused)) {
      e.preventDefault(); const next = !gamePaused; setGamePaused(next); if (!next) focusStage(); return;
    }
    if (gamePaused) return;
    if (!typing && !focused && touchVisible && (e.code === "KeyW" || e.code === "KeyA" || e.code === "KeyS" || e.code === "KeyD")) focusStage();
    if (!focused || !GAME_KEYS.has(e.code)) return;
    e.preventDefault();
    if (!e.repeat) {
      if (e.code === "F1") world.resetCamera();
      else if (e.code === "F8") { const next = (world.pod.liveryIndex + 1) % world.liveryCount; world.setLivery(next); if (liverySel) liverySel.value = String(next); }
      else if (e.code === "Backslash") { world.setDayCyclePaused(!world.dayCyclePaused); syncPauseBtn(); }
      else if (e.code === "Slash") toggleHelp();
    }
    keys.add(e.code);
  });
  window.addEventListener("keyup", (e) => { keys.delete(e.code); });
  document.addEventListener("visibilitychange", () => {
    tabHidden = !!document.hidden;
    if (tabHidden) { clearInputs(); stopLoop(); dg4Log.info("APP", "Tab hidden - loop suspended"); }
    else { dg4Log.info("APP", "Tab visible"); if (!gamePaused) startLoop(); }
  });

  backendSel?.addEventListener("change", async () => {
    const t = backendSel.value; hud.textContent = `Switching to ${t.toUpperCase()}...`;
    await initRenderer(t); fpsAcc = 0; fpsFrames = 0;
    if (gamePaused) renderOnce();
    focusStage();
  });
  liverySel?.addEventListener("change", () => { world.setLivery(parseInt(liverySel.value, 10) || 0); if (gamePaused) renderOnce(); focusStage(); });
  if (timeSlider) {
    timeSlider.addEventListener("pointerdown", () => { scrubbingTime = true; });
    timeSlider.addEventListener("pointerup", () => { scrubbingTime = false; });
    timeSlider.addEventListener("input", () => {
      world.setTimeOfDay(parseFloat(timeSlider.value) || 0);
      if (timeLabel) timeLabel.textContent = formatTimeOfDay(world.timeOfDay);
      if (gamePaused) renderOnce();
    });
  }
  pauseBtn.addEventListener("click", () => { world.setDayCyclePaused(!world.dayCyclePaused); syncPauseBtn(); focusStage(); });
  powerBtn?.addEventListener("click", () => { const next = !gamePaused; setGamePaused(next); if (!next) focusStage(); });
  helpBtn.addEventListener("click", toggleHelp);
  resetBtn.addEventListener("click", () => { dg4Log.info("APP", "World reset requested"); world.reset(); if (gamePaused) renderOnce(); focusStage(); });
  fsBtn.addEventListener("click", () => { if (!document.fullscreenElement) stage.requestFullscreen?.(); else document.exitFullscreen?.(); focusStage(); });

  let resScale = parseFloat(scaleSel.value) || 1.0;
  function updateResolution() {
    const rect = stage.getBoundingClientRect(), isFs = !!document.fullscreenElement;
    const dpr = Math.min(window.devicePixelRatio || 1, isFs ? 1.5 : 1.25);
    let w = Math.max(160, Math.round(rect.width * dpr * resScale));
    let h = Math.max(90, Math.round(rect.height * dpr * resScale));
    const maxW = isFs ? 1920 : 1280;
    if (w > maxW) { h = Math.max(90, Math.round(h * (maxW / w))); w = maxW; }
    if (canvas.width !== w || canvas.height !== h) {
      canvas.width = w; canvas.height = h; world.width = w; world.height = h;
      dg4Log.info("RESIZE", `Canvas=${w}x${h} (scale=${resScale}, dpr=${dpr.toFixed(2)}, fs=${isFs})`);
    }
  }
  scaleSel.addEventListener("change", () => {
    resScale = parseFloat(scaleSel.value) || 1.0; dg4Log.info("APP", `Scale=${resScale}`);
    updateResolution(); if (gamePaused) renderOnce(); focusStage();
  });
  window.addEventListener("resize", () => { updateResolution(); if (gamePaused) renderOnce(); });
  document.addEventListener("fullscreenchange", updateResolution);
  updateResolution();
  syncPauseBtn();
  focused = (document.activeElement === stage);
  if (document.title.includes("Digging Game 4") && !gamePaused && (!document.activeElement || document.activeElement === document.body)) {
    focusStage();
  }
  syncOverlay();

  function loop(now) {
    rafId = 0;
    if (fatalHalted || gamePaused || tabHidden) return;
    const rawMs = now - lastTime, dt = Math.min(rawMs / 1000, 0.05);
    lastTime = now;
    if (rawMs > 120 && !document.hidden && (now - lastStallMs) >= 2000) {
      lastStallMs = now;
      dg4Log.warn("STALL", `Frame gap=${rawMs.toFixed(1)} ms (prev adv=${lastAdv.toFixed(1)} bvh=${lastBvh.toFixed(1)} sub=${lastSub.toFixed(1)} | ${world.width}x${world.height}, tris=${world.bvh.triCount})`);
    }
    updateResolution();
    world.applyManualCameraInput(keys, dt);
    if (keys.has("BracketLeft")) world.setTimeOfDay(world.timeOfDay - 3.0 * dt);
    if (keys.has("BracketRight")) world.setTimeOfDay(world.timeOfDay + 3.0 * dt);
    const input = {
      thrust: keys.has("KeyW") || keys.has("ArrowUp") || touchKeys.has("KeyW"),
      brake: keys.has("KeyS") || keys.has("ArrowDown") || touchKeys.has("KeyS"),
      left: keys.has("KeyA") || keys.has("ArrowLeft") || touchKeys.has("KeyA"),
      right: keys.has("KeyD") || keys.has("ArrowRight") || touchKeys.has("KeyD")
    };
    try {
      const t0=performance.now(); world.advance(dt,input); const t1=performance.now();
      let t2=t1, t3=t1;
      if (renderer) { world.buildFrame(renderer.isWebGPU); t2=performance.now(); renderer.render(world); t3=performance.now(); }
      lastAdv=t1-t0; lastBvh=t2-t1; lastSub=t3-t2;
      perfAdv+=lastAdv; perfBvh+=lastBvh; perfSub+=lastSub;
    } catch (err) {
      fatalHalted = true;
      dg4Log.fatal("CRASH", `Render loop exception: ${err?.message || err}${err?.stack ? " | " + err.stack : ""}`);
      errBox.style.display = "block"; errBox.textContent = `Render loop crashed: ${err?.message || err} (click Log to export)`;
      hud.textContent = "Runtime Crash"; showLog(); return;
    }
    if (!scrubbingTime && timeSlider) timeSlider.value = world.timeOfDay.toFixed(2);
    if (timeLabel) timeLabel.textContent = formatTimeOfDay(world.timeOfDay);

    fpsAcc += dt; fpsFrames++; perfAcc += rawMs; perfFrames++;
    if (rawMs > perfMaxMs) perfMaxMs = rawMs;
    if (perfAcc >= 10000) {
      const n=Math.max(1,perfFrames), avgMs=perfAcc/n, fps=1000/Math.max(0.01,avgMs);
      dg4Log.info("PERF", `[${renderer?renderer.name:"none"}] avg=${avgMs.toFixed(1)} max=${perfMaxMs.toFixed(1)} ms (${fps.toFixed(1)} FPS) | adv=${(perfAdv/n).toFixed(1)} bvh=${(perfBvh/n).toFixed(1)} sub=${(perfSub/n).toFixed(1)} ms | ${world.width}x${world.height} | tris=${world.bvh.triCount} bvh4=${world.bvh.node4Count} | pod=(${world.pod.position.map(v=>v.toFixed(1)).join(",")}) | assets=${loader.doneJobs}/${loader.totalJobs}`);
      perfAcc=0; perfFrames=0; perfMaxMs=0; perfAdv=0; perfBvh=0; perfSub=0;
    }
    if (fpsAcc >= 0.5) {
      const ms = (fpsAcc / fpsFrames) * 1000, fps = fpsFrames / fpsAcc, loadTxt = loader.progressText();
      hud.textContent = `v${verStr} [${renderer ? renderer.name : "..."}] ${ms.toFixed(1)} ms (${fps.toFixed(0)} FPS) | ${world.width}x${world.height} | ${world.bvh.triCount} tris | ${formatTimeOfDay(world.timeOfDay)}${loadTxt ? " | " + loadTxt : ""}`;
      fpsAcc = 0; fpsFrames = 0;
    }
    rafId = requestAnimationFrame(loop);
  }
  if (gamePaused) { renderOnce(); setGamePaused(true); }
  else startLoop();
}
