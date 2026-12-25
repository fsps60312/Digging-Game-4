#!/usr/bin/env node
"use strict";

const fs = require("fs");
const path = require("path");

const rootDir = path.resolve(__dirname, "..");
const ideasDir = path.join(rootDir, "docs", "developer", "ideas");
const outputPath = path.join(__dirname, "ideas.json");
const statuses = new Set(["inbox", "accepted", "deferred", "closed"]);
const sizes = new Set(["unknown", "small", "medium", "large"]);
const timings = new Set(["ongoing", "time-sensitive"]);
const allowedFields = new Set([
  "id", "title", "status", "area", "size", "time_sensitivity", "review_by",
  "why_deferred", "issue", "files"
]);

function parseIdea(file) {
  const source = fs.readFileSync(file, "utf8");
  const match = source.match(/^---\r?\n([\s\S]*?)\r?\n---\r?\n?([\s\S]*)$/);
  if (!match) throw new Error(`Idea file needs a metadata header: ${file}`);

  const metadata = {};
  let listKey = null;
  for (const line of match[1].split(/\r?\n/)) {
    const item = line.match(/^\s+-\s+(.+)$/);
    if (item && listKey) {
      metadata[listKey].push(item[1].trim());
      continue;
    }
    const field = line.match(/^([a-z_]+):(?:\s*(.*))?$/);
    if (!field) throw new Error(`Invalid metadata in ${file}: ${line}`);
    const [, key, value = ""] = field;
    if (Object.hasOwn(metadata, key)) throw new Error(`Duplicate '${key}' in ${file}`);
    if (!allowedFields.has(key)) throw new Error(`Unknown '${key}' metadata in ${file}`);
    if (key === "files") {
      metadata.files = [];
      listKey = key;
    } else {
      metadata[key] = value.trim();
      listKey = null;
    }
  }

  if (!/^[a-z0-9]+(?:-[a-z0-9]+)*$/.test(metadata.id || "")) {
    throw new Error(`Invalid idea id in ${file}`);
  }
  if (!metadata.title || !metadata.area || !statuses.has(metadata.status)) {
    throw new Error(`Idea needs a title, area, and valid status: ${file}`);
  }
  if (!sizes.has(metadata.size) || !timings.has(metadata.time_sensitivity)) {
    throw new Error(`Invalid size or time_sensitivity in ${file}`);
  }
  if (metadata.status === "deferred" &&
      (!metadata.why_deferred || !/^\d{4}-\d{2}-\d{2}$/.test(metadata.review_by))) {
    throw new Error(`Deferred ideas need why_deferred and a YYYY-MM-DD review_by: ${file}`);
  }

  const relatedFiles = metadata.files || [];
  for (const relatedFile of relatedFiles) {
    if (!/^(src|shaders|tests|web|www|docs)\//.test(relatedFile) ||
        relatedFile.split("/").includes("..") ||
        !fs.existsSync(path.join(rootDir, relatedFile))) {
      throw new Error(`Invalid or missing related file '${relatedFile}' in ${file}`);
    }
  }
  if (!relatedFiles.length) throw new Error(`Idea needs at least one related file: ${file}`);
  if (metadata.issue && !/^https:\/\/github\.com\/[^/]+\/[^/]+\/issues\/\d+$/.test(metadata.issue)) {
    throw new Error(`Issue link must be a GitHub issue URL in ${file}`);
  }
  const details = match[2].trim();
  if (!details) throw new Error(`Idea needs a description: ${file}`);
  return {
    id: metadata.id,
    title: metadata.title,
    status: metadata.status,
    area: metadata.area,
    size: metadata.size,
    timeSensitivity: metadata.time_sensitivity,
    reviewBy: metadata.review_by || "",
    whyDeferred: metadata.why_deferred || "",
    issue: metadata.issue || "",
    files: relatedFiles,
    details
  };
}

const files = fs.readdirSync(ideasDir)
  .filter(file => file.endsWith(".md") && file !== "README.md")
  .sort();
const ids = new Set();
const ideas = files.map(file => {
  const idea = parseIdea(path.join(ideasDir, file));
  if (ids.has(idea.id)) throw new Error(`Duplicate idea id '${idea.id}'`);
  ids.add(idea.id);
  return idea;
});

fs.writeFileSync(outputPath, JSON.stringify(ideas, null, 2) + "\n", "utf8");
console.log(`Built www/ideas.json (${ideas.length} ideas)`);
