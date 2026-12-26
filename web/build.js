#!/usr/bin/env node
// Builds web/index.html (local / GitHub Pages) and web/blogspot-post.html (Blogger HTML post)
// Zero external dependencies; pure Node.js fs/path.
const fs = require("fs");
const path = require("path");
const cpp2js = require("./tools/cpp2js");

cpp2js.generate();

const webDir = __dirname;
const rootDir = path.resolve(webDir, "..");
const srcDir = path.join(webDir, "src");
const DG4_VERSION = fs.readFileSync(path.join(rootDir, "VERSION"), "utf8").trim();
if (!/^(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)(?:-[0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*)?(?:\+[0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*)?$/.test(DG4_VERSION)) {
  throw new Error("Invalid SemVer 2.0.0 string in root VERSION file: " + DG4_VERSION);
}
const files = [
  "00-generated-from-cpp.js",
  "01-wasm-world.js",
  "05-renderer-webgl2.js",
  "06-renderer-webgpu.js",
  "07-app.js"
];

const combinedJs = files.map(f => {
  const txt = fs.readFileSync(path.join(srcDir, f), "utf8");
  return `\n// --- ${f} ---\n` + txt;
}).join("\n");

// Safe line-comment trim + </script> guard + pure 7-bit ASCII \uXXXX escaping so Blogspot/Blogger
// never turns non-ASCII characters into HTML numeric entities inside <script> tags.
function compactJs(src) {
  return src
    .split(/\r?\n/)
    .map(line => line.trimEnd())
    .filter(line => {
      const t = line.trim();
      return t.length > 0 && !t.startsWith("//");
    })
    .join("\n")
    .replace(/<\/script>/gi, "<\\/script>")
    .replace(/[^\x00-\x7F]/g, ch => "\\u" + ch.charCodeAt(0).toString(16).padStart(4, "0"));
}

const css = `
#dg4-root{width:100%;max-width:960px;margin:12px auto;background:#11151d;border:1px solid #2a3140;border-radius:10px;overflow:hidden;box-shadow:0 12px 32px rgba(0,0,0,0.45);font-family:system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;color:#e6edf3;box-sizing:border-box}
#dg4-root *{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
#dg4-stage{position:relative;width:100%;aspect-ratio:16/9;background:#000;cursor:pointer;outline:none;touch-action:pan-y;user-select:none;-webkit-user-select:none;-webkit-touch-callout:none}
#dg4-stage:fullscreen,#dg4-stage:-webkit-full-screen{touch-action:none}
#dg4-canvas{width:100%;height:100%;display:block;touch-action:pan-y;user-select:none;-webkit-user-select:none;-webkit-touch-callout:none}
#dg4-stage:fullscreen #dg4-canvas,#dg4-stage:-webkit-full-screen #dg4-canvas{touch-action:none}
#dg4-overlay{position:absolute;inset:0;display:flex;flex-direction:column;align-items:center;justify-content:center;background:rgba(8,10,16,0.56);color:#fff;text-align:center;pointer-events:none;transition:opacity 0.2s;padding:16px}
#dg4-overlay.hidden{opacity:0}
#dg4-overlay .dg4-title{font-size:20px;font-weight:700;margin-bottom:6px;letter-spacing:0.3px}
#dg4-overlay .dg4-sub{font-size:13px;color:#c8d2e2}
#dg4-hud{position:absolute;top:8px;left:10px;font-size:12px;font-family:ui-monospace,SFMono-Regular,Consolas,monospace;background:rgba(10,13,20,0.70);color:#9be9a8;padding:4px 8px;border-radius:5px;pointer-events:none;user-select:none}
#dg4-bar{display:flex;flex-wrap:wrap;align-items:center;justify-content:space-between;gap:8px;padding:8px 12px;background:#161b26;border-top:1px solid #262e3d;font-size:12px;color:#b8c2d4}
#dg4-bar .dg4-controls,#dg4-bar .dg4-actions{display:flex;flex-wrap:wrap;gap:6px;align-items:center}
#dg4-bar kbd,#dg4-help kbd{background:#242c3d;border:1px solid #39445c;border-radius:4px;padding:1px 5px;font-size:11px;color:#eef3fb;font-family:ui-monospace,SFMono-Regular,Consolas,monospace}
#dg4-bar select,#dg4-bar button{background:#232b3b;color:#e6edf3;border:1px solid #39445c;border-radius:5px;padding:4px 8px;font-size:12px;cursor:pointer;font-family:inherit}
#dg4-bar button:hover,#dg4-bar select:hover{background:#2e3950}
#dg4-bar button.dg4-on{background:#264f78;border-color:#58a6ff;color:#fff}
#dg4-time{width:96px;accent-color:#58a6ff;vertical-align:middle;cursor:pointer}
#dg4-time-lbl{font-family:ui-monospace,SFMono-Regular,Consolas,monospace;color:#7dd3fc;min-width:38px;display:inline-block}
#dg4-touch{position:absolute;inset:0;pointer-events:none;display:none;user-select:none;-webkit-user-select:none;-webkit-touch-callout:none}
#dg4-touch.visible{display:block}
.dg4-pad{position:absolute;bottom:12px;display:flex;gap:10px;pointer-events:none}
.dg4-pad-left{left:12px;flex-direction:row;align-items:flex-end}
.dg4-pad-right{right:12px;flex-direction:column;align-items:flex-end}
.dg4-tbtn{width:clamp(44px,11vw,62px);height:clamp(44px,11vw,62px);border-radius:50%;border:2px solid rgba(255,255,255,0.35);background:rgba(18,24,36,0.55);color:rgba(255,255,255,0.92);font-size:18px;font-weight:700;display:flex;flex-direction:column;align-items:center;justify-content:center;line-height:1;pointer-events:auto;touch-action:none;user-select:none;-webkit-user-select:none;-webkit-touch-callout:none;cursor:pointer}
.dg4-tbtn small{font-size:9px;font-weight:500;opacity:0.8;margin-top:2px;pointer-events:none}
.dg4-tbtn.active{background:rgba(65,140,255,0.75);border-color:#9ecbff;transform:scale(0.95)}
#dg4-help{display:none;padding:10px 14px;background:#121722;border-top:1px solid #262e3d;font-size:12px;line-height:1.65;color:#cbd5e1}
#dg4-help ul{margin:4px 0 0 18px;padding:0}
#dg4-help a{color:#7dd3fc}
#dg4-log-panel{display:none;padding:10px 12px;background:#0e121a;border-top:1px solid #262e3d;font-size:12px;color:#cbd5e1}
#dg4-log-panel .dg4-log-hdr{display:flex;flex-wrap:wrap;gap:6px;align-items:center;justify-content:space-between;margin-bottom:6px}
#dg4-log-panel .dg4-log-btns{display:flex;gap:6px;align-items:center}
#dg4-log-panel button{background:#232b3b;color:#e6edf3;border:1px solid #39445c;border-radius:5px;padding:3px 8px;font-size:11px;cursor:pointer;font-family:inherit}
#dg4-log-panel button:hover{background:#2e3950}
#dg4-log-meta{font-family:ui-monospace,SFMono-Regular,Consolas,monospace;font-size:11px;color:#8b9bb4}
#dg4-log-view{width:100%;height:190px;background:#070a0f;color:#c9d7e8;border:1px solid #2a3140;border-radius:5px;padding:6px 8px;font-family:ui-monospace,SFMono-Regular,Consolas,monospace;font-size:11px;line-height:1.4;resize:vertical}
#dg4-error{display:none;padding:14px;background:#3b151a;color:#ffd0d6;font-size:13px}
`.trim();

const buildWidgetHtml = (changelogUrl) => `
<div id="dg4-root">
  <div id="dg4-stage" tabindex="0" title="Click to focus and control the pod">
    <canvas id="dg4-canvas"></canvas>
    <div id="dg4-hud">Digging Game 4 v${DG4_VERSION} &mdash; Initializing GPU...</div>
    <div id="dg4-overlay">
      <div class="dg4-title">Click to Play &mdash; Digging Game 4 v${DG4_VERSION} Ray-Traced Mining Pod</div>
      <div class="dg4-sub">W/A/S/D or Arrows: Fly, Drive &amp; Dig &middot; [ / ]: Time of Day &middot; F8: Livery &middot; ?: Help</div>
    </div>
    <div id="dg4-touch" aria-label="Touch controls">
      <div class="dg4-pad dg4-pad-left">
        <div class="dg4-tbtn" data-key="KeyA">&#9664;<small>A</small></div>
        <div class="dg4-tbtn" data-key="KeyD">&#9654;<small>D</small></div>
      </div>
      <div class="dg4-pad dg4-pad-right">
        <div class="dg4-tbtn" data-key="KeyW">&#9650;<small>FLY</small></div>
        <div class="dg4-tbtn" data-key="KeyS">&#9660;<small>DIG</small></div>
      </div>
    </div>
  </div>
  <div id="dg4-error"></div>
  <div id="dg4-bar">
    <div class="dg4-controls">
      <span><kbd>W</kbd> Fly</span>
      <span><kbd>A</kbd><kbd>D</kbd> Drive/Dig</span>
      <span><kbd>S</kbd> Dig Down</span>
      <label for="dg4-time">Time:</label>
      <input id="dg4-time" type="range" min="0" max="24" step="0.05" value="15" />
      <span id="dg4-time-lbl">15:00</span>
      <button id="dg4-pause" type="button">Sun (\\)</button>
    </div>
    <div class="dg4-actions">
      <label for="dg4-livery">Livery:</label>
      <select id="dg4-livery">
        <option value="0">Deep-Earth</option>
        <option value="1">Cobalt</option>
        <option value="2">Crimson</option>
      </select>
      <label for="dg4-backend">GPU:</label>
      <select id="dg4-backend">
        <option value="webgpu">WebGPU</option>
        <option value="webgl2">WebGL2</option>
      </select>
      <label for="dg4-scale">Scale:</label>
      <select id="dg4-scale">
        <option value="0.35">35%</option>
        <option value="0.5">50%</option>
        <option value="0.75">75%</option>
        <option value="1.0" selected>100%</option>
      </select>
      <button id="dg4-touch-toggle" type="button">Touch</button>
      <button id="dg4-power" type="button" title="Pause or resume rendering &amp; simulation to save battery">Pause (P)</button>
      <button id="dg4-reset" type="button">Reset</button>
      <button id="dg4-log-btn" type="button" title="View or export diagnostic log">Log</button>
      <button id="dg4-fs" type="button">Fullscreen</button>
      <button id="dg4-help-btn" type="button">?</button>
    </div>
  </div>
  <div id="dg4-help">
    <strong>Digging Game 4 v${DG4_VERSION} &mdash; WebGPU / WebGL 2 Real-Time Ray-Traced Engine</strong>
    <ul>
      <li><kbd>W</kbd>/<kbd>&uarr;</kbd> Propeller thrust (fly) &middot; <kbd>S</kbd>/<kbd>&darr;</kbd> Brake / Dig down &middot; <kbd>A</kbd><kbd>D</kbd>/<kbd>&larr;</kbd><kbd>&rarr;</kbd> Drive, tilt &amp; dig left/right</li>
      <li><kbd>T</kbd><kbd>G</kbd><kbd>F</kbd><kbd>H</kbd><kbd>R</kbd><kbd>Y</kbd> Camera zoom &amp; pan &middot; <kbd>Z</kbd><kbd>X</kbd> FoV &middot; <kbd>F1</kbd> Reset camera</li>
      <li><kbd>[</kbd>/<kbd>]</kbd>/<kbd>\\</kbd> Rewind / forward / hold sun &middot; <kbd>P</kbd> Pause/resume game (battery saver) &middot; <kbd>F8</kbd> Livery &middot; <strong>Log</strong>: view/download diagnostic log</li>
      <li><strong>Surface Stations (park along the meadow):</strong> Gas Station (x=-177), Ore Processing Zone (x=-87), Maintenance Plant (x=+3), Upgrade Plant (x=+93), Grocery Store (x=+183).</li>
      <li><strong>Changelog &amp; Gallery:</strong> <a href="${changelogUrl}" target="_blank" rel="noopener">Interactive Releases, Renders &amp; MP4 Demos (v${DG4_VERSION})</a></li>
      <li><strong>Source:</strong> <a href="https://github.com/fsps60312/Digging-Game-4" target="_blank" rel="noopener">github.com/fsps60312/Digging-Game-4</a> (native C++23 / OpenGL 4.3 + WebGPU/WebGL2 port, zero external dependencies).</li>
    </ul>
  </div>
  <div id="dg4-log-panel">
    <div class="dg4-log-hdr">
      <div class="dg4-log-btns">
        <button id="dg4-log-dl" type="button">Download .log</button>
        <button id="dg4-log-copy" type="button">Copy</button>
        <button id="dg4-log-clear" type="button">Clear</button>
      </div>
      <span id="dg4-log-meta">0 entries</span>
    </div>
    <textarea id="dg4-log-view" readonly rows="10" aria-label="Diagnostic log"></textarea>
  </div>
</div>
`.trim();

const bootSnippet = (defaultBases) => `
(() => {
"use strict";
const DG4_VERSION = ${JSON.stringify(DG4_VERSION)};
const DEFAULT_ASSET_BASES = ${JSON.stringify(defaultBases)};
${compactJs(combinedJs)}
if (typeof document !== "undefined") {
  const start = () => { bootDiggingGame4(DEFAULT_ASSET_BASES); };
  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", start);
  else start();
}
})();
`.trim();

const LOCAL_ASSET_BASES = [
  "../assets/",
  "https://fsps60312.github.io/Digging-Game-4/assets/",
  "https://raw.githubusercontent.com/fsps60312/Digging-Game-4/main/assets/"
];

const BLOGSPOT_ASSET_BASES = [
  "https://fsps60312.github.io/Digging-Game-4/assets/",
  "https://raw.githubusercontent.com/fsps60312/Digging-Game-4/main/assets/"
];

const indexHtml = `<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width, initial-scale=1.0" />
<title>Digging Game 4 v${DG4_VERSION} — Real-Time WebGPU / WebGL2 Ray Tracing</title>
<style>
html, body {
  margin: 0;
  padding: 12px;
  background: #0d1016;
  color: #e6edf3;
  font-family: system-ui, -apple-system, "Segoe UI", Roboto, sans-serif;
  display: flex;
  justify-content: center;
  align-items: center;
  min-height: 100vh;
  box-sizing: border-box;
}
${css}
</style>
</head>
<body>
${buildWidgetHtml("../docs/versions/index.html")}
<script>
${bootSnippet(LOCAL_ASSET_BASES)}
</script>
</body>
</html>
`;

const blogspotHtml = `<!--
  Digging Game 4 - Blogspot HTML Post Snippet
  How to publish on blogspot.com:
    1. Push this repository (including assets/) to GitHub (fsps60312/Digging-Game-4) and enable
       GitHub Pages (Settings -> Pages -> Deploy from branch: main / root) so the 16 block PNGs and
       5 3D station OBJ/MTL models stream via Fastly CDN with zero 403 rate-limit issues.
       (If GitHub Pages is not enabled yet, it automatically falls back to raw.githubusercontent.com
       with throttled concurrency + exponential retry backoff.)
    2. In Blogger, create a New Post, switch to "HTML view" (do NOT switch back to Compose view),
       and paste everything below.
-->
<style>
${css}
</style>
${buildWidgetHtml("https://fsps60312.github.io/Digging-Game-4/docs/versions/index.html")}
<script>
//<![CDATA[
${bootSnippet(BLOGSPOT_ASSET_BASES)}
//]]>
</script>
`;

fs.writeFileSync(path.join(webDir, "index.html"), indexHtml, "utf8");
fs.writeFileSync(path.join(webDir, "blogspot-post.html"), blogspotHtml, "utf8");

console.log(`Built web/index.html (${(Buffer.byteLength(indexHtml) / 1024).toFixed(1)} KB)`);
console.log(`Built web/blogspot-post.html (${(Buffer.byteLength(blogspotHtml) / 1024).toFixed(1)} KB)`);
