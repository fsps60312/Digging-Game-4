"use strict";

const statusNames = { inbox: "Inbox", accepted: "Accepted", deferred: "Deferred", closed: "Closed" };
const byId = id => document.getElementById(id);
const list = byId("ideas");
const resultCount = byId("result-count");

function addText(parent, tag, text, className) {
  const node = document.createElement(tag);
  if (className) node.className = className;
  node.textContent = text;
  parent.appendChild(node);
  return node;
}

function renderIdeas(ideas) {
  const query = byId("search").value.trim().toLowerCase();
  const status = byId("status").value;
  const area = byId("area").value;
  const timing = byId("timing").value;
  const matches = ideas.filter(idea => {
    const haystack = [idea.title, idea.area, idea.details, idea.whyDeferred, ...idea.files].join(" ").toLowerCase();
    return (!query || haystack.includes(query)) &&
      (!status || idea.status === status) &&
      (!area || idea.area === area) &&
      (!timing || idea.timeSensitivity === timing);
  });

  list.replaceChildren();
  resultCount.textContent = matches.length + (matches.length === 1 ? " idea" : " ideas");
  for (const idea of matches) {
    const card = document.createElement("article");
    card.className = "idea-card";
    const heading = document.createElement("div");
    heading.className = "idea-heading";
    addText(heading, "h3", idea.title);
    addText(heading, "span", statusNames[idea.status], "badge badge-" + idea.status);
    card.appendChild(heading);

    const tags = document.createElement("div");
    tags.className = "tags";
    addText(tags, "span", idea.area, "tag");
    addText(tags, "span", idea.size + " effort", "tag");
    addText(tags, "span", idea.timeSensitivity, "tag");
    if (idea.reviewBy) addText(tags, "span", "Review by " + idea.reviewBy, "tag");
    card.appendChild(tags);
    addText(card, "p", idea.details);
    if (idea.whyDeferred) addText(card, "p", "Deferred: " + idea.whyDeferred, "defer-note");

    if (idea.files.length) {
      const related = document.createElement("div");
      related.className = "related";
      related.setAttribute("aria-label", "Related source files");
      for (const file of idea.files) {
        const link = document.createElement("a");
        link.href = "https://github.com/fsps60312/Digging-Game-4/blob/main/" + file;
        link.textContent = file;
        link.target = "_blank";
        link.rel = "noopener";
        related.appendChild(link);
      }
      card.appendChild(related);
    }
    if (idea.issue) {
      const link = document.createElement("a");
      link.className = "issue-link";
      link.href = idea.issue;
      link.textContent = "Related issue";
      link.target = "_blank";
      link.rel = "noopener";
      card.appendChild(link);
    }
    list.appendChild(card);
  }
  if (!matches.length) addText(list, "div", "No ideas match these filters.", "panel empty");
}

function showLoadError(error) {
  const message = document.createElement("div");
  message.className = "load-error";
  message.setAttribute("role", "alert");
  message.textContent = "Could not load the ideas backlog: " + error.message;
  list.replaceChildren(message);
  resultCount.textContent = "Ideas unavailable";
  console.error(error);
}

fetch("ideas.json")
  .then(response => {
    if (!response.ok) throw new Error("ideas.json returned HTTP " + response.status);
    return response.json();
  })
  .then(ideas => {
    if (!Array.isArray(ideas)) throw new Error("ideas.json must contain an array");
    const areaSelect = byId("area");
    for (const area of [...new Set(ideas.map(idea => idea.area))].sort()) {
      const option = document.createElement("option");
      option.value = area;
      option.textContent = area;
      areaSelect.appendChild(option);
    }
    byId("search").addEventListener("input", () => renderIdeas(ideas));
    for (const id of ["status", "area", "timing"]) {
      byId(id).addEventListener("change", () => renderIdeas(ideas));
    }
    renderIdeas(ideas);
  })
  .catch(showLoadError);
