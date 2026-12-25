#!/usr/bin/env node
"use strict";

const assert = require("assert");
const fs = require("fs");
const path = require("path");
const vm = require("vm");

const rootDir = path.resolve(__dirname, "..");
const html = fs.readFileSync(path.join(__dirname, "index.html"), "utf8");
const app = fs.readFileSync(path.join(__dirname, "app.js"), "utf8");
const css = fs.readFileSync(path.join(__dirname, "site.css"), "utf8");
const ideas = JSON.parse(fs.readFileSync(path.join(__dirname, "ideas.json"), "utf8"));

assert.ok(html.includes("<title>Developer Ideas &amp; Code Map — Digging Game 4</title>"));
for (const id of ["search", "status", "area", "timing", "ideas", "result-count"]) {
  assert.ok(html.includes(`id="${id}"`), `Website is missing ${id}`);
}
assert.ok(html.includes("Project code map"));
assert.ok(html.includes('href="site.css"') && html.includes('src="app.js"'));
assert.ok(css.includes("@media") && css.includes(":focus-visible"), "Website styles should be responsive and keyboard-visible");
new Function(app);

assert.ok(ideas.length >= 2, "Expected the initial discoverability ideas");
const ideaIds = new Set();
for (const idea of ideas) {
  assert.ok(!ideaIds.has(idea.id), `Duplicate idea id: ${idea.id}`);
  ideaIds.add(idea.id);
  assert.ok(["inbox", "accepted", "deferred", "closed"].includes(idea.status), `Invalid status: ${idea.id}`);
  assert.ok(idea.details && idea.files.length > 0, `Idea must include detail and related files: ${idea.id}`);
  for (const file of idea.files) {
    assert.ok(fs.existsSync(path.join(rootDir, file)), `Missing idea file link target: ${file}`);
  }
}
assert.ok(ideas.some(idea => idea.id === "split-sky-model" && idea.files.includes("src/render/sky_model.cpp")));
assert.ok(ideas.some(idea => idea.id === "modularize-compute-shader" && idea.files.includes("shaders/raytrace.comp")));
const codeLinks = [...html.matchAll(/href="https:\/\/github\.com\/fsps60312\/Digging-Game-4\/blob\/main\/([^"]+)"/g)];
assert.ok(codeLinks.length > 0, "Code map should have repository links");
for (const [, file] of codeLinks) {
  assert.ok(fs.existsSync(path.join(rootDir, file)), `Missing code map file link target: ${file}`);
}

class FakeElement {
  constructor() {
    this.children = [];
    this.listeners = {};
    this.value = "";
    this.textContent = "";
    this.className = "";
  }
  appendChild(child) { this.children.push(child); return child; }
  replaceChildren(...children) { this.children = children; }
  setAttribute() {}
  addEventListener(type, listener) {
    (this.listeners[type] ||= []).push(listener);
  }
  dispatch(type) {
    for (const listener of this.listeners[type] || []) listener();
  }
}

async function verifyFiltering() {
  const elements = new Map();
  const document = {
    getElementById(id) {
      if (!elements.has(id)) elements.set(id, new FakeElement());
      return elements.get(id);
    },
    createElement() { return new FakeElement(); }
  };
  const context = {
    document,
    fetch: () => Promise.resolve({ ok: true, json: () => Promise.resolve(ideas) }),
    console: { error: err => { throw err; } }
  };
  vm.runInNewContext(app, context);
  await new Promise(resolve => setImmediate(resolve));

  const results = elements.get("ideas");
  assert.strictEqual(results.children.length, 2, "Initial view should render all ideas");
  const search = elements.get("search");
  search.value = "compute shader";
  search.dispatch("input");
  assert.strictEqual(results.children.length, 1, "Search should narrow results");
  assert.strictEqual(results.children[0].children[0].children[0].textContent, "Split the compute shader into named modules");

  search.value = "";
  search.dispatch("input");
  elements.get("area").value = "Rendering";
  elements.get("area").dispatch("change");
  assert.strictEqual(results.children.length, 1, "Area filter should narrow results");
  elements.get("status").value = "accepted";
  elements.get("status").dispatch("change");
  assert.strictEqual(results.children.length, 1, "Empty state should replace nonmatching results");
  assert.strictEqual(results.children[0].textContent, "No ideas match these filters.");
}

verifyFiltering().then(() => {
  console.log(`[PASS] Developer site structure and interactive filters OK (${ideas.length} ideas)`);
}).catch(error => {
  console.error(error);
  process.exitCode = 1;
});
