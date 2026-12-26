#!/usr/bin/env python3
"""Generate Markdown docs and interactive HTML viewers from docs/versions/*/release.json.

Zero external dependencies (Python 3 standard library only).
"""

from __future__ import annotations

import argparse
import functools
import json
import re
import sys
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

PAGES_BASE = "https://fsps60312.github.io/Digging-Game-4/docs/versions"
REPO_URL = "https://github.com/fsps60312/Digging-Game-4"
SEMVER_URL = "https://semver.org/spec/v2.0.0.html"

SEMVER_RE = re.compile(
    r"^(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)"
    r"(?:-((?:0|[1-9]\d*|\d*[A-Za-z-][0-9A-Za-z-]*)(?:\.(?:0|[1-9]\d*|\d*[A-Za-z-][0-9A-Za-z-]*))*))?"
    r"(?:\+([0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*))?$"
)

CATEGORY_ORDER = [("added", "Added"), ("changed", "Changed"), ("fixed", "Fixed"), ("performance", "Performance")]
GALLERY_MEDIA_EXTS = {".png", ".jpg", ".jpeg", ".webp", ".mp4", ".jsonl"}
SUBGALLERY_ORDER = ["failed", "iterations", "passed", "demos"]


def parse_semver(text: str) -> Optional[Tuple[int, int, int, str, str]]:
    m = SEMVER_RE.match(text)
    if not m:
        return None
    return (int(m.group(1)), int(m.group(2)), int(m.group(3)), m.group(4) or "", m.group(5) or "")


def compare_prerelease(a: str, b: str) -> int:
    if a == b:
        return 0
    if not a:
        return 1
    if not b:
        return -1
    pa = a.split(".")
    pb = b.split(".")
    for ia, ib in zip(pa, pb):
        if ia == ib:
            continue
        na = ia.isdigit()
        nb = ib.isdigit()
        if na and nb:
            if len(ia) != len(ib):
                return -1 if len(ia) < len(ib) else 1
            return -1 if ia < ib else 1
        if na != nb:
            return -1 if na else 1
        return -1 if ia < ib else 1
    if len(pa) != len(pb):
        return -1 if len(pa) < len(pb) else 1
    return 0


def compare_semver(a: Tuple[int, int, int, str, str], b: Tuple[int, int, int, str, str]) -> int:
    for idx in range(3):
        if a[idx] != b[idx]:
            return -1 if a[idx] < b[idx] else 1
    return compare_prerelease(a[3], b[3])


def load_and_validate(root: Path) -> Tuple[str, Optional[Dict[str, Any]], List[Dict[str, Any]], List[str]]:
    errors: List[str] = []
    version_file = root / "VERSION"
    if not version_file.is_file():
        return "", None, [], [f"Missing VERSION file: {version_file}"]
    cur_ver = version_file.read_text(encoding="utf-8").strip()
    if parse_semver(cur_ver) is None:
        errors.append(f"Invalid SemVer 2.0.0 in VERSION: {cur_ver!r}")

    versions_dir = root / "docs" / "versions"
    if not versions_dir.is_dir():
        errors.append(f"Missing versions directory: {versions_dir}")
        return cur_ver, None, [], errors

    unreleased: Optional[Dict[str, Any]] = None
    releases: List[Tuple[Tuple[int, int, int, str, str], Dict[str, Any]]] = []

    for child in sorted(versions_dir.iterdir()):
        if not child.is_dir():
            continue
        rj = child / "release.json"
        if child.name == "unreleased":
            if not rj.is_file():
                errors.append("Missing docs/versions/unreleased/release.json")
                continue
            try:
                data = json.loads(rj.read_text(encoding="utf-8"))
            except json.JSONDecodeError as exc:
                errors.append(f"Invalid JSON in {rj.relative_to(root)}: {exc}")
                continue
            if data.get("version") != "unreleased":
                errors.append(f"unreleased/release.json must have version='unreleased', got {data.get('version')!r}")
            unreleased = data
            continue

        if not child.name.startswith("v"):
            errors.append(f"Unexpected directory under docs/versions/: {child.name}")
            continue
        ver_str = child.name[1:]
        parsed = parse_semver(ver_str)
        if parsed is None:
            errors.append(f"Invalid SemVer 2.0.0 directory name: {child.name}")
            continue
        if not rj.is_file():
            errors.append(f"Missing {rj.relative_to(root)}")
            continue
        try:
            data = json.loads(rj.read_text(encoding="utf-8"))
        except json.JSONDecodeError as exc:
            errors.append(f"Invalid JSON in {rj.relative_to(root)}: {exc}")
            continue
        if data.get("version") != ver_str:
            errors.append(f"{rj.relative_to(root)}: version {data.get('version')!r} != folder {ver_str!r}")
        for req in ("date", "summary", "overview", "changes"):
            if req not in data:
                errors.append(f"{rj.relative_to(root)}: missing required field {req!r}")
        if not isinstance(data.get("changes", {}), dict):
            errors.append(f"{rj.relative_to(root)}: 'changes' must be an object")

        gallery = data.get("gallery")
        gallery_dir = child / "gallery"
        if gallery is None:
            if gallery_dir.is_dir():
                errors.append(f"{child.relative_to(root)}: gallery/ exists on disk but release.json has gallery=null")
        else:
            if not isinstance(gallery, dict):
                errors.append(f"{rj.relative_to(root)}: 'gallery' must be object or null")
            else:
                referenced: Dict[str, set] = {k: set() for k in SUBGALLERY_ORDER}
                for sub in ("failed", "iterations", "passed"):
                    for item in gallery.get(sub, []):
                        fn = item.get("file", "")
                        if not fn:
                            errors.append(f"{rj.relative_to(root)}: gallery.{sub} item missing 'file'")
                            continue
                        fp = gallery_dir / sub / fn
                        if not fp.is_file():
                            errors.append(f"{rj.relative_to(root)}: missing media file {fp.relative_to(root)}")
                        referenced[sub].add(fn)
                        rb = item.get("resolvedBy")
                        if rb and not (gallery_dir / "passed" / rb).is_file():
                            errors.append(f"{rj.relative_to(root)}: missing resolvedBy file passed/{rb}")
                for item in gallery.get("demos", []):
                    fn = item.get("file", "")
                    if not fn:
                        errors.append(f"{rj.relative_to(root)}: gallery.demos item missing 'file'")
                        continue
                    fp = gallery_dir / "demos" / fn
                    if not fp.is_file():
                        errors.append(f"{rj.relative_to(root)}: missing demo file {fp.relative_to(root)}")
                    referenced["demos"].add(fn)
                    sb = item.get("storyboard")
                    if sb:
                        sp = gallery_dir / "demos" / sb
                        if not sp.is_file():
                            errors.append(f"{rj.relative_to(root)}: missing storyboard {sp.relative_to(root)}")
                        referenced["demos"].add(sb)
                # Ensure zero orphaned media files on disk
                for sub in SUBGALLERY_ORDER:
                    sdir = gallery_dir / sub
                    if not sdir.is_dir():
                        continue
                    for f in sorted(sdir.iterdir()):
                        if f.is_file() and f.suffix.lower() in GALLERY_MEDIA_EXTS and f.name not in referenced[sub]:
                            errors.append(f"Orphaned media file not listed in {rj.relative_to(root)}: {f.relative_to(root)}")

        releases.append((parsed, data))

    releases.sort(key=functools.cmp_to_key(lambda x, y: -compare_semver(x[0], y[0])))
    sorted_releases = [d for _, d in releases]
    if cur_ver and not any(r.get("version") == cur_ver for r in sorted_releases):
        errors.append(f"Missing release.json for current VERSION={cur_ver}")

    return cur_ver, unreleased, sorted_releases, errors


def gallery_counts_label(rel: Dict[str, Any]) -> str:
    g = rel.get("gallery")
    if not g:
        note = rel.get("galleryNote")
        return f"*({note})*" if note else "—"
    parts = [f"{len(g.get('failed', []))} failed", f"{len(g.get('iterations', []))} iter", f"{len(g.get('passed', []))} passed"]
    nd = len(g.get("demos", []))
    if nd:
        parts.append(f"{nd} demo{'s' if nd != 1 else ''}")
    return f"[{' / '.join(parts)}](v{rel['version']}/gallery/README.md)"


def render_versions_readme(cur_ver: str, unreleased: Optional[Dict[str, Any]], releases: List[Dict[str, Any]]) -> str:
    lines = [
        "# Release History & Development Galleries",
        "",
        "<!-- Auto-generated by tools/build_docs.py from docs/versions/*/release.json. Do not edit directly. -->",
        "",
        f"All releases follow [Semantic Versioning 2.0.0]({SEMVER_URL}). Each version keeps a single source-of-truth `release.json` from which Markdown docs and interactive HTML viewers (including playable `.mp4` demos, search, and filters) are generated via `make docs`.",
        "",
        f"- **Interactive Viewer (GitHub Pages)**: [{PAGES_BASE}/index.html]({PAGES_BASE}/index.html)",
        "- **Interactive Viewer (local)**: [`index.html`](index.html)",
        "",
        "```bash",
        "make docs             # regenerate Markdown + interactive HTML from */release.json",
        "make changelog        # write integrated build/make/CHANGELOG.md",
        "```",
        "",
        "## Releases",
        "",
        "| Version | Date | Milestone Summary | Viewer | Changelog | Gallery |",
        "| :--- | :--- | :--- | :--- | :--- | :--- |",
    ]
    if unreleased:
        lines.append(f"| [`unreleased`](unreleased/README.md) | {unreleased.get('date', 'TBD')} | {unreleased['summary']} | [All](index.html#unreleased) | [CHANGELOG](unreleased/CHANGELOG.md) | — |")
    for r in releases:
        v = r["version"]
        cur = " *(current)*" if v == cur_ver else ""
        lines.append(f"| [`v{v}`](v{v}/README.md){cur} | {r['date']} | {r['summary']} | [HTML](v{v}/index.html) | [CHANGELOG](v{v}/CHANGELOG.md) | {gallery_counts_label(r)} |")
    return "\n".join(lines) + "\n"


def render_changelog_md(rel: Dict[str, Any]) -> str:
    ver = rel["version"]
    if ver == "unreleased":
        lines = ["## [Unreleased]"]
        changes = rel.get("changes") or {}
        if not any(changes.get(k) for k, _ in CATEGORY_ORDER):
            lines.extend(["", "*(No unreleased changes yet.)*"])
            return "\n".join(lines) + "\n"
    else:
        lines = [f"## [{ver}] - {rel['date']}"]
        changes = rel.get("changes") or {}
    for key, label in CATEGORY_ORDER:
        items = changes.get(key) or []
        if not items:
            continue
        lines.extend(["", f"### {label}"])
        for it in items:
            lines.append(f"- {it['text']}")
    return "\n".join(lines) + "\n"


def render_release_readme(rel: Dict[str, Any], cur_ver: str) -> str:
    ver = rel["version"]
    if ver == "unreleased":
        lines = [
            "# Unreleased Changes",
            "",
            "<!-- Auto-generated by tools/build_docs.py from release.json. Do not edit directly. -->",
            "",
            rel["overview"],
            "",
            "- [`CHANGELOG.md`](CHANGELOG.md): Running changelog notes awaiting promotion to the next SemVer 2.0.0 release folder.",
            "- [`../index.html#unreleased`](../index.html#unreleased): View inside the interactive release & gallery viewer.",
        ]
        pf = rel.get("plannedFocus") or []
        if pf:
            lines.extend(["", "## Planned Focus", ""])
            for item in pf:
                lines.append(f"- {item}")
        return "\n".join(lines) + "\n"

    g = rel.get("gallery")
    tag = rel.get("tag", f"v{ver}")
    lines = [
        f"# Digging Game 4 — `v{ver}`",
        "",
        "<!-- Auto-generated by tools/build_docs.py from release.json. Do not edit directly. -->",
        "",
        f"**Release Date**: {rel['date']}  ",
    ]
    if rel.get("commitRange"):
        cr = rel["commitRange"]
        if ".." in cr:
            a, b = cr.split("..", 1)
            lines.append(f"**Commit Range**: `{a}`..`{b}`  ")
        else:
            lines.append(f"**Commit Range**: `{cr}`  ")
    tag_note = f"`{tag}` (`HEAD` after release commit)" if ver == cur_ver else f"`{tag}`"
    lines.append(f"**Git Tag**: {tag_note}  ")
    lines.append("**Interactive HTML Viewer**: [`index.html`](index.html) "
                 f"([GitHub Pages]({PAGES_BASE}/v{ver}/index.html))  ")
    lines.append("**Changelog**: [`CHANGELOG.md`](CHANGELOG.md)" + ("  " if g else ""))
    if g:
        nf, ni, np_ = len(g.get("failed", [])), len(g.get("iterations", [])), len(g.get("passed", []))
        nd = len(g.get("demos", []))
        gsum = f"{nf} failed, {ni} iterations, {np_} passed" + (f", {nd} demo{'s' if nd != 1 else ''}" if nd else "")
        lines.append(f"**Gallery**: [`gallery/README.md`](gallery/README.md) ({gsum})")
    lines.extend(["", "## Overview", "", rel["overview"]])

    hls = rel.get("highlights") or []
    if hls:
        lines.extend(["", "## Highlights", ""])
        for h in hls:
            cs = ", ".join(f"`{c}`" for c in h.get("commits", []))
            suffix = f" ({cs})" if cs else ""
            if len(hls) == 1 and not h.get("commits"):
                for p in h.get("points", []):
                    lines.append(f"- {p}")
            else:
                lines.append(f"- **{h['title']}**{suffix}:")
                for p in h.get("points", []):
                    lines.append(f"  - {p}")

    if not g:
        note = rel.get("galleryNote") or "No verification renders archived for this release."
        lines.extend(["", "## Gallery", "", f"*({note})*"])
    return "\n".join(lines) + "\n"


def render_gallery_readmes(rel: Dict[str, Any]) -> Dict[str, str]:
    ver = rel["version"]
    g = rel.get("gallery")
    if not g:
        return {}
    out: Dict[str, str] = {}
    nf, ni, np_ = len(g.get("failed", [])), len(g.get("iterations", [])), len(g.get("passed", []))
    nd = len(g.get("demos", []))

    idx = [
        f"# `v{ver}` Development Render Gallery",
        "",
        "<!-- Auto-generated by tools/build_docs.py from ../release.json. Do not edit directly. -->",
        "",
        g.get("summary", ""),
    ]
    if g.get("note"):
        idx.extend(["", f"> {g['note']}"])
    idx.extend([
        "",
        f"Open [`../index.html`](../index.html) ([GitHub Pages]({PAGES_BASE}/v{ver}/index.html)) for the interactive gallery, lightbox comparison, and playable `.mp4` demos.",
        "",
        "| Category | Count | Link |",
        "| :--- | :---: | :--- |",
        f"| Failed | {nf} | [`failed/README.md`](failed/README.md) |",
        f"| Iterations | {ni} | [`iterations/README.md`](iterations/README.md) |",
        f"| Passed | {np_} | [`passed/README.md`](passed/README.md) |",
    ])
    if nd:
        idx.append(f"| Demos (MP4 showcase videos & storyboards) | {nd} | [`demos/README.md`](demos/README.md) |")
    out["gallery/README.md"] = "\n".join(idx) + "\n"

    # Failed
    fl = [f"# `v{ver}` Gallery — Failed Renders", "", "<!-- Auto-generated by tools/build_docs.py from ../../release.json. Do not edit directly. -->", ""]
    fl.append(g.get("failedIntro", "No failed PNG renders were archived in this release cycle."))
    for item in g.get("failed", []):
        fl.extend(["", f"## `{item['file']}`", f"![{item.get('alt', item['title'])}]({item['file']})",
                   f"- **What is shown**: {item['description']}"])
        if item.get("defect"):
            fl.append(f"- **Defect**: {item['defect']}")
        res = item.get("resolution", "")
        rb = item.get("resolvedBy")
        if res or rb:
            tail = f" See [`../passed/{rb}`](../passed/{rb})." if rb else ""
            fl.append(f"- **Resolution**: {res}{tail}")
    for sec in g.get("failedNotes", []):
        fl.extend(["", f"## {sec['heading']}"])
        for it in sec.get("items", []):
            fl.append(f"- {it}")
    out["gallery/failed/README.md"] = "\n".join(fl) + "\n"

    # Iterations
    il = [f"# `v{ver}` Gallery — Intermediate Iterations", "", "<!-- Auto-generated by tools/build_docs.py from ../../release.json. Do not edit directly. -->", ""]
    il.append(g.get("iterationsIntro", "No intermediate PNG renders were archived in this release cycle."))
    for item in g.get("iterations", []):
        il.extend(["", f"## `{item['file']}`", f"![{item.get('alt', item['title'])}]({item['file']})",
                   f"- **What is shown**: {item['description']}"])
        if item.get("notes"):
            il.append(f"- **Note**: {item['notes']}")
        if item.get("resolvedBy"):
            rb = item["resolvedBy"]
            il.append(f"- **Superseded by**: [`../passed/{rb}`](../passed/{rb}).")
    for sec in g.get("iterationsNotes", []):
        il.extend(["", f"## {sec['heading']}"])
        for it in sec.get("items", []):
            il.append(f"- {it}")
    out["gallery/iterations/README.md"] = "\n".join(il) + "\n"

    # Passed
    pl = [f"# `v{ver}` Gallery — Passed Renders", "", "<!-- Auto-generated by tools/build_docs.py from ../../release.json. Do not edit directly. -->", ""]
    pl.append(g.get("passedIntro", "Verified final renders."))
    for item in g.get("passed", []):
        pl.extend(["", f"## {item['title']}", f"![{item.get('alt', item['title'])}]({item['file']})",
                   f"- **What is shown**: {item['description']}"])
        if item.get("command"):
            pl.append(f"- **Command**: `{item['command']}`")
    out["gallery/passed/README.md"] = "\n".join(pl) + "\n"

    # Demos (only if demos exist)
    if nd:
        dl = [f"# `v{ver}` Demo Videos", "", "<!-- Auto-generated by tools/build_docs.py from ../../release.json. Do not edit directly. -->", "",
              g.get("demosIntro", "Archived MP4 showcase videos generated headlessly via `dg4_agent`."),
              "",
              f"> GitHub Markdown does not play repo-local `.mp4` files inline. Watch playable video in [`../../index.html`](../../index.html) ([GitHub Pages]({PAGES_BASE}/v{ver}/index.html))."]
        for d in g.get("demos", []):
            dl.extend(["", f"## `{d['file']}`"])
            if d.get("storyboard"):
                dl.append(f"- **Storyboard**: [`{d['storyboard']}`]({d['storyboard']})")
            if d.get("specs"):
                dl.append(f"- **Specs**: {d['specs']}")
            acts = d.get("acts") or []
            if acts:
                dl.append("- **Acts**:")
                for i, act in enumerate(acts, 1):
                    dl.append(f"  {i}. {act}")
            if d.get("command"):
                dl.extend(["- **Reproduction**:", "  ```bash", f"  {d['command']}", "  ```"])
        out["gallery/demos/README.md"] = "\n".join(dl) + "\n"

    return out


HTML_CSS = r"""
:root{
  --bg:#0d1117;--panel:#131923;--panel2:#18202c;--line:#273142;--line2:#36435a;
  --fg:#e6edf3;--muted:#93a1b8;--accent:#58a6ff;--accent-bg:#1b3352;
  --add:#3fb950;--add-bg:#122d1b;--chg:#58a6ff;--chg-bg:#122742;
  --fix:#f85149;--fix-bg:#381719;--prf:#d29922;--prf-bg:#332711;--pur:#bc8cff;
  --mono:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;
  --sans:system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;
}
*{box-sizing:border-box}
html,body{margin:0;padding:0;background:var(--bg);color:var(--fg);font-family:var(--sans);font-size:14px;line-height:1.55}
a{color:var(--accent);text-decoration:none}
a:hover{text-decoration:underline}
code{font-family:var(--mono);font-size:0.88em;background:#1f2837;color:#c9e1ff;padding:1px 5px;border-radius:4px;border:1px solid #2b374b;word-break:break-word}
.wrap{max-width:1180px;margin:0 auto;padding:18px 16px 64px}
.hdr{display:flex;flex-wrap:wrap;align-items:flex-start;justify-content:space-between;gap:14px;padding:16px 18px;background:linear-gradient(135deg,#131b29,#0f1622);border:1px solid var(--line);border-radius:12px;margin-bottom:14px}
.hdr-left h1{margin:0 0 6px;font-size:21px;font-weight:700;display:flex;flex-wrap:wrap;align-items:center;gap:8px}
.hdr-left p{margin:0;color:var(--muted);font-size:13px;max-width:740px}
.badge{display:inline-flex;align-items:center;font-family:var(--mono);font-size:11px;font-weight:600;padding:2px 8px;border-radius:999px;background:var(--accent-bg);color:#9ecbff;border:1px solid #2f5b8f}
.badge.cur{background:var(--add-bg);color:#8be498;border-color:#266335}
.badge.unrel{background:var(--prf-bg);color:#f0c46c;border-color:#694e1c}
.hdr-nav{display:flex;flex-wrap:wrap;gap:8px;align-items:center}
.btn{display:inline-flex;align-items:center;gap:5px;background:var(--panel2);color:var(--fg);border:1px solid var(--line2);border-radius:7px;padding:6px 11px;font-size:12px;font-family:inherit;cursor:pointer;text-decoration:none}
.btn:hover{background:#232f42;text-decoration:none}
.btn.primary{background:var(--accent-bg);border-color:#3a6ca6;color:#d6e9ff}
.stats{display:grid;grid-template-columns:repeat(auto-fit,minmax(130px,1fr));gap:8px;margin-bottom:14px}
.stat{background:var(--panel);border:1px solid var(--line);border-radius:9px;padding:10px 12px}
.stat .k{font-size:11px;color:var(--muted);text-transform:uppercase;letter-spacing:0.04em}
.stat .v{font-size:20px;font-weight:700;font-family:var(--mono);margin-top:2px;color:#fff}
.toolbar{position:sticky;top:0;z-index:20;background:rgba(13,17,23,0.94);backdrop-filter:blur(8px);border:1px solid var(--line);border-radius:10px;padding:10px 12px;margin-bottom:14px;display:flex;flex-direction:column;gap:8px}
.tb-row{display:flex;flex-wrap:wrap;gap:6px;align-items:center}
.search{flex:1 1 240px;background:#0a0e14;color:var(--fg);border:1px solid var(--line2);border-radius:7px;padding:7px 11px;font-size:13px;font-family:inherit;outline:none}
.search:focus{border-color:var(--accent)}
.lbl{font-size:11px;color:var(--muted);margin-right:2px;user-select:none}
.chip{background:#151c27;color:var(--muted);border:1px solid var(--line);border-radius:999px;padding:3px 9px;font-size:11px;cursor:pointer;font-family:inherit;transition:all 0.12s}
.chip:hover{border-color:var(--line2);color:var(--fg)}
.chip.on{background:var(--accent-bg);border-color:#4176b5;color:#dbeaff}
.chip.cat-added.on{background:var(--add-bg);border-color:#2e7d3c;color:#98eba3}
.chip.cat-changed.on{background:var(--chg-bg);border-color:#3b76b8;color:#9ecbff}
.chip.cat-fixed.on{background:var(--fix-bg);border-color:#9e3c37;color:#ffa198}
.chip.cat-performance.on{background:var(--prf-bg);border-color:#8a6823;color:#f3cb72}
.jumps{display:flex;flex-wrap:wrap;gap:5px}
.jpill{font-family:var(--mono);font-size:11px;padding:2px 8px;border-radius:5px;background:#161d29;border:1px solid var(--line);color:#b7c5db;cursor:pointer}
.jpill:hover{border-color:var(--accent);color:#fff;text-decoration:none}
.count-note{font-size:12px;color:var(--muted);margin-left:auto;font-family:var(--mono)}
.rel{background:var(--panel);border:1px solid var(--line);border-radius:12px;margin-bottom:14px;overflow:hidden;scroll-margin-top:140px}
.rel-hdr{display:flex;flex-wrap:wrap;align-items:center;justify-content:space-between;gap:10px;padding:12px 16px;background:var(--panel2);cursor:pointer;user-select:none;border-bottom:1px solid transparent}
.rel.open .rel-hdr{border-bottom-color:var(--line)}
.rel-title{display:flex;flex-wrap:wrap;align-items:center;gap:8px;min-width:0}
.rel-ver{font-family:var(--mono);font-size:16px;font-weight:700;color:#fff}
.rel-date{font-family:var(--mono);font-size:12px;color:var(--muted)}
.rel-sum{color:#c9d4e4;font-size:13px;width:100%;margin-top:2px}
.rel-meta{display:flex;flex-wrap:wrap;gap:5px;align-items:center}
.mpill{font-size:11px;font-family:var(--mono);padding:2px 7px;border-radius:5px;background:#0e131b;border:1px solid var(--line);color:var(--muted)}
.mpill.demo{color:#d2a8ff;border-color:#533978;background:#1f162e}
.mpill.pass{color:#8be498;border-color:#255b31;background:#112618}
.mpill.fail{color:#ffa198;border-color:#782f2c;background:#2b1416}
.chev{font-family:var(--mono);color:var(--muted);font-size:13px;width:18px;text-align:center}
.rel-body{display:none;padding:14px 16px 16px}
.rel.open .rel-body{display:block}
.overview{margin:0 0 12px;color:#d6deeb}
.kv{display:flex;flex-wrap:wrap;gap:12px;font-size:12px;color:var(--muted);margin-bottom:12px;padding:8px 10px;background:#0e131b;border:1px solid var(--line);border-radius:7px}
.kv b{color:var(--fg)}
.sec-h{font-size:12px;font-weight:700;text-transform:uppercase;letter-spacing:0.06em;color:var(--muted);margin:16px 0 8px;display:flex;align-items:center;gap:8px}
.sec-h::after{content:"";flex:1;height:1px;background:var(--line)}
.hl-grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(280px,1fr));gap:10px;margin-bottom:10px}
.hl-card{background:#0f141d;border:1px solid var(--line);border-radius:8px;padding:10px 12px}
.hl-card h4{margin:0 0 6px;font-size:13px;color:#fff}
.hl-card ul{margin:0;padding-left:18px;color:#c9d4e4;font-size:12.5px}
.hl-card li{margin-bottom:3px}
.ch-group{margin-bottom:10px}
.ch-cat{display:inline-block;font-size:11px;font-weight:700;text-transform:uppercase;letter-spacing:0.05em;padding:2px 8px;border-radius:5px;margin-bottom:6px}
.ch-cat.added{background:var(--add-bg);color:#8be498;border:1px solid #266335}
.ch-cat.changed{background:var(--chg-bg);color:#9ecbff;border:1px solid #2f5b8f}
.ch-cat.fixed{background:var(--fix-bg);color:#ffa198;border:1px solid #82312e}
.ch-cat.performance{background:var(--prf-bg);color:#f3cb72;border:1px solid #75581f}
.ch-list{list-style:none;margin:0;padding:0;display:flex;flex-direction:column;gap:5px}
.ch-item{background:#0f141d;border:1px solid var(--line);border-radius:7px;padding:7px 10px;font-size:13px}
.ch-tags{display:flex;flex-wrap:wrap;gap:4px;margin-top:4px}
.tag{font-family:var(--mono);font-size:10px;padding:1px 6px;border-radius:4px;background:#1a2230;color:#93b4dc;border:1px solid #29364a;cursor:pointer}
.tag:hover{border-color:var(--accent);color:#fff}
.cmt{font-family:var(--mono);font-size:10px;padding:1px 6px;border-radius:4px;background:#201c2b;color:#cdb4f5;border:1px solid #403259}
.gtabs{display:flex;flex-wrap:wrap;gap:6px;margin-bottom:10px}
.gtab{background:#0f141d;border:1px solid var(--line);color:var(--muted);border-radius:7px;padding:5px 10px;font-size:12px;cursor:pointer;font-family:inherit}
.gtab.on{background:var(--accent-bg);border-color:#4176b5;color:#fff}
.gtab.demo.on{background:#231836;border-color:#744ba8;color:#ebd9ff}
.gtab.fail.on{background:var(--fix-bg);border-color:#9e3c37;color:#ffd0cc}
.note-box{background:#121926;border:1px solid #2c3f5e;border-left:3px solid var(--accent);border-radius:6px;padding:8px 11px;font-size:12.5px;color:#cdd8ea;margin-bottom:10px}
.note-box ul{margin:4px 0 0;padding-left:18px}
.demo-card{background:#0c1017;border:1px solid #35294a;border-radius:10px;padding:12px;margin-bottom:10px}
.demo-card h4{margin:0 0 4px;font-size:14px;color:#f1e6ff}
.demo-specs{font-family:var(--mono);font-size:11px;color:#b297d9;margin-bottom:8px}
.demo-card video{width:100%;max-width:760px;aspect-ratio:16/9;background:#000;border-radius:7px;border:1px solid #2b3446;display:block;margin-bottom:8px}
.demo-card ol{margin:4px 0 8px;padding-left:20px;font-size:12.5px;color:#d2dcee}
.cmd-row{display:flex;align-items:center;gap:6px;background:#090c11;border:1px solid var(--line);border-radius:6px;padding:5px 8px;margin-top:6px}
.cmd-row code{flex:1;background:none;border:none;padding:0;font-size:11px;color:#a5d6ff;overflow-x:auto;white-space:nowrap}
.copy-btn{background:#1d2736;color:#d6e2f2;border:1px solid var(--line2);border-radius:5px;padding:2px 8px;font-size:11px;cursor:pointer;white-space:nowrap}
.copy-btn:hover{background:#29364a}
.img-grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(300px,1fr));gap:10px}
.img-card{background:#0d121a;border:1px solid var(--line);border-radius:9px;overflow:hidden;display:flex;flex-direction:column}
.img-card.fail{border-color:#5b2b2b}
.img-card img{width:100%;aspect-ratio:4/3;object-fit:contain;background:#070a0f;cursor:zoom-in;display:block}
.img-meta{padding:9px 11px;font-size:12.5px;flex:1;display:flex;flex-direction:column;gap:5px}
.img-meta h4{margin:0;font-size:13px;color:#fff}
.img-meta .file{font-family:var(--mono);font-size:11px;color:var(--muted)}
.defect{background:var(--fix-bg);border:1px solid #6e2d2a;border-radius:5px;padding:5px 7px;color:#ffc8c4;font-size:12px}
.resol{background:var(--add-bg);border:1px solid #245c30;border-radius:5px;padding:5px 7px;color:#b8f2c2;font-size:12px}
.empty{padding:28px;text-align:center;color:var(--muted);background:var(--panel);border:1px dashed var(--line2);border-radius:10px}
.lb{position:fixed;inset:0;z-index:100;background:rgba(4,7,11,0.92);display:none;flex-direction:column;align-items:center;justify-content:center;padding:16px}
.lb.on{display:flex}
.lb-bar{width:100%;max-width:1280px;display:flex;flex-wrap:wrap;gap:8px;align-items:center;justify-content:space-between;margin-bottom:8px;color:#e6edf3}
.lb-imgs{display:flex;gap:12px;width:100%;max-width:1280px;max-height:74vh;justify-content:center;align-items:center}
.lb-pane{flex:1;min-width:0;display:flex;flex-direction:column;align-items:center;gap:4px}
.lb-pane span{font-family:var(--mono);font-size:11px;color:#9eb0c9}
.lb-pane img{max-width:100%;max-height:70vh;object-fit:contain;border:1px solid var(--line2);border-radius:6px;background:#000}
.lb-cap{max-width:960px;text-align:center;color:#c9d4e4;font-size:12.5px;margin-top:8px}
.nav-pair{display:flex;justify-content:space-between;gap:10px;margin-top:16px}
.ftr{margin-top:26px;padding-top:14px;border-top:1px solid var(--line);font-size:12px;color:var(--muted);display:flex;flex-wrap:wrap;justify-content:space-between;gap:8px}
@media(max-width:640px){.lb-imgs{flex-direction:column}.img-grid{grid-template-columns:1fr}}
"""

HTML_JS = r"""
(() => {
"use strict";
const DATA = JSON.parse(document.getElementById("dg4-data").textContent);
const IS_SINGLE = DATA.mode === "single";
const MEDIA_PREFIX = DATA.mediaPrefix || ""; // "" for docs/versions/index.html, "" (with v stripped) handled below
const CATS = [["added","Added"],["changed","Changed"],["fixed","Fixed"],["performance","Performance"]];

const esc = (s) => String(s ?? "").replace(/&/g,"&amp;").replace(/</g,"&lt;").replace(/>/g,"&gt;").replace(/"/g,"&quot;");
const safeHref = (u) => {
  const s = String(u || "").trim();
  if (/^(https?:\/\/|\/|\.\/|\.\.\/|#|[A-Za-z0-9_./-]+(?:#.*)?$)/.test(s) && !/^javascript:/i.test(s)) return s;
  return "#";
};
function mdInline(src) {
  let s = esc(src);
  s = s.replace(/`([^`]+)`/g, (_, c) => `<code>${c}</code>`);
  s = s.replace(/\*\*([^*]+)\*\*/g, (_, b) => `<strong>${b}</strong>`);
  s = s.replace(/\[([^\]]+)\]\(([^)]+)\)/g, (_, label, url) => {
    const href = safeHref(url.replace(/&amp;/g, "&"));
    const ext = /^https?:\/\//.test(href) ? ' target="_blank" rel="noopener"' : "";
    return `<a href="${esc(href)}"${ext}>${label}</a>`;
  });
  return s;
}
function mediaPath(rel, sub, file) {
  if (IS_SINGLE) return `gallery/${sub}/${file}`;
  return `v${rel.version}/gallery/${sub}/${file}`;
}
function allTags() {
  const counts = new Map();
  for (const r of DATA.releases) {
    for (const [k] of CATS) {
      for (const it of (r.changes?.[k] || [])) {
        for (const t of (it.tags || [])) counts.set(t, (counts.get(t) || 0) + 1);
      }
    }
  }
  return [...counts.entries()].sort((a, b) => b[1] - a[1] || a[0].localeCompare(b[0]));
}

const state = {
  q: new URLSearchParams(location.search).get("q") || "",
  cats: new Set(),
  tags: new Set(),
  media: "all",
  open: new Set(IS_SINGLE ? [DATA.releases[0].version] : (location.hash ? [location.hash.slice(1).replace(/^v/,"")] : [DATA.currentVersion])),
  tab: new Map(),
};
if (!IS_SINGLE && state.open.size === 1 && !DATA.releases.some(r => state.open.has(r.version))) {
  state.open = new Set([DATA.currentVersion]);
}

function defaultTab(g) {
  if (!g) return "passed";
  if ((g.demos || []).length) return "demos";
  if ((g.passed || []).length) return "passed";
  if ((g.failed || []).length) return "failed";
  return "iterations";
}

const root = document.getElementById("app");
const tagList = allTags();

// Lightbox state
let lbItems = [], lbIdx = 0, lbCompare = false;
const lbEl = document.createElement("div");
lbEl.className = "lb";
lbEl.innerHTML = `<div class="lb-bar"><div id="lb-title" style="font-weight:600"></div><div style="display:flex;gap:6px;flex-wrap:wrap"><button class="btn" id="lb-cmp" style="display:none">Compare with Passed</button><button class="btn" id="lb-prev">&larr; Prev</button><button class="btn" id="lb-next">Next &rarr;</button><button class="btn" id="lb-close">Close (Esc)</button></div></div><div class="lb-imgs" id="lb-imgs"></div><div class="lb-cap" id="lb-cap"></div>`;
document.body.appendChild(lbEl);

function renderLightbox() {
  if (!lbItems.length) return;
  const it = lbItems[lbIdx];
  document.getElementById("lb-title").textContent = `[${lbIdx + 1}/${lbItems.length}] ${it.title} (${it.file})`;
  const cmpBtn = document.getElementById("lb-cmp");
  if (it.compareSrc) {
    cmpBtn.style.display = "inline-flex";
    cmpBtn.textContent = lbCompare ? "Single View" : "Compare with Passed";
    cmpBtn.classList.toggle("primary", lbCompare);
  } else {
    cmpBtn.style.display = "none";
  }
  const imgs = document.getElementById("lb-imgs");
  if (lbCompare && it.compareSrc) {
    imgs.innerHTML = `<div class="lb-pane"><span>${esc(it.sub.toUpperCase())}: ${esc(it.file)}</span><img src="${esc(it.src)}" alt="${esc(it.alt || it.title)}" /></div><div class="lb-pane"><span>PASSED: ${esc(it.compareFile)}</span><img src="${esc(it.compareSrc)}" alt="Passed reference" /></div>`;
  } else {
    imgs.innerHTML = `<div class="lb-pane"><span>${esc(it.sub.toUpperCase())}: ${esc(it.file)}</span><img src="${esc(it.src)}" alt="${esc(it.alt || it.title)}" /></div>`;
  }
  let cap = mdInline(it.description || "");
  if (it.defect) cap += `<br><span style="color:#ffa198"><b>Defect:</b> ${mdInline(it.defect)}</span>`;
  if (it.resolution) cap += `<br><span style="color:#8be498"><b>Resolution:</b> ${mdInline(it.resolution)}</span>`;
  document.getElementById("lb-cap").innerHTML = cap;
}
function openLightbox(items, idx) { lbItems = items; lbIdx = idx; lbCompare = false; lbEl.classList.add("on"); renderLightbox(); }
function closeLightbox() { lbEl.classList.remove("on"); }
lbEl.addEventListener("click", (e) => { if (e.target === lbEl) closeLightbox(); });
document.getElementById("lb-close").onclick = closeLightbox;
document.getElementById("lb-prev").onclick = () => { if (lbItems.length) { lbIdx = (lbIdx - 1 + lbItems.length) % lbItems.length; lbCompare = false; renderLightbox(); } };
document.getElementById("lb-next").onclick = () => { if (lbItems.length) { lbIdx = (lbIdx + 1) % lbItems.length; lbCompare = false; renderLightbox(); } };
document.getElementById("lb-cmp").onclick = () => { lbCompare = !lbCompare; renderLightbox(); };
window.addEventListener("keydown", (e) => {
  if (!lbEl.classList.contains("on")) return;
  if (e.key === "Escape") closeLightbox();
  else if (e.key === "ArrowLeft") document.getElementById("lb-prev").click();
  else if (e.key === "ArrowRight") document.getElementById("lb-next").click();
});

function matchQuery(text, q) { return !q || String(text || "").toLowerCase().includes(q); }

function filterRelease(r) {
  const q = state.q.trim().toLowerCase();
  const g = r.gallery;
  if (state.media === "demos" && !(g && (g.demos || []).length)) return null;
  if (state.media === "gallery" && !g) return null;
  if (state.media === "failed" && !(g && (g.failed || []).length)) return null;

  const relText = [r.version, r.date, r.summary, r.overview, r.commitRange || "", ...(r.plannedFocus || [])].join(" ").toLowerCase();
  const filteredChanges = {};
  let totalChanges = 0;
  for (const [k] of CATS) {
    if (state.cats.size && !state.cats.has(k)) continue;
    const arr = (r.changes?.[k] || []).filter(it => {
      if (state.tags.size && !(it.tags || []).some(t => state.tags.has(t))) return false;
      if (!q) return true;
      return matchQuery([it.text, ...(it.commits || []), ...(it.tags || []), r.version].join(" "), q);
    });
    if (arr.length) { filteredChanges[k] = arr; totalChanges += arr.length; }
  }

  let matchedGallery = false;
  const gMatches = { failed: [], iterations: [], passed: [], demos: [] };
  if (g && !state.tags.size && !state.cats.size) {
    for (const sub of ["failed", "iterations", "passed", "demos"]) {
      for (const it of (g[sub] || [])) {
        const hay = [it.file, it.title, it.description, it.defect, it.resolution, it.notes, it.command, it.specs, ...(it.acts || [])].join(" ");
        if (matchQuery(hay, q)) { gMatches[sub].push(it); matchedGallery = true; }
      }
    }
  } else if (g) {
    for (const sub of ["failed", "iterations", "passed", "demos"]) gMatches[sub] = g[sub] || [];
  }

  const anyFilter = !!(q || state.cats.size || state.tags.size || state.media !== "all");
  if (anyFilter && totalChanges === 0) {
    if (state.cats.size || state.tags.size) return null;
    if (q && !matchedGallery && !matchQuery(relText, q)) return null;
  }
  return { r, filteredChanges, totalChanges, gMatches, forceOpen: !!(q && (totalChanges > 0 || matchedGallery)) || IS_SINGLE };
}

function renderGalleryHtml(r, gMatches) {
  const g = r.gallery;
  if (!g) return "";
  const tabs = [
    ["demos", `Demos (MP4) · ${gMatches.demos.length}`, "demo"],
    ["passed", `Passed · ${gMatches.passed.length}`, "pass"],
    ["iterations", `Iterations · ${gMatches.iterations.length}`, "iter"],
    ["failed", `Failed · ${gMatches.failed.length}`, "fail"],
  ].filter(([k]) => (g[k] || []).length > 0 || (k === "failed" && (g.failedNotes || []).length) || (k === "iterations" && (g.iterationsNotes || []).length));
  if (!tabs.length) return "";
  let active = state.tab.get(r.version);
  if (!active || !tabs.some(([k]) => k === active)) {
    active = defaultTab(g);
    if (!tabs.some(([k]) => k === active)) active = tabs[0][0];
    state.tab.set(r.version, active);
  }
  const tabBtns = tabs.map(([k, lbl, cls]) => `<button class="gtab ${cls} ${active === k ? "on" : ""}" data-ver="${esc(r.version)}" data-tab="${k}">${esc(lbl)}</button>`).join("");
  let panel = "";
  if (active === "demos") {
    const intro = g.demosIntro ? `<div class="note-box">${mdInline(g.demosIntro)}</div>` : "";
    panel = intro + gMatches.demos.map(d => {
      const src = mediaPath(r, "demos", d.file);
      const sb = d.storyboard ? `<a href="${esc(mediaPath(r, "demos", d.storyboard))}">${esc(d.storyboard)}</a>` : "";
      const acts = (d.acts || []).map(a => `<li>${mdInline(a)}</li>`).join("");
      const cmd = d.command ? `<div class="cmd-row"><code>${esc(d.command)}</code><button class="copy-btn" data-copy="${esc(d.command)}">Copy</button></div>` : "";
      return `<div class="demo-card"><h4>${esc(d.title || d.file)}</h4><div class="demo-specs">${esc(d.specs || "")}${sb ? ` · Storyboard: ${sb}` : ""} · <a href="${esc(src)}" download>Download MP4</a></div><video controls playsinline preload="metadata" src="${esc(src)}"></video>${acts ? `<ol>${acts}</ol>` : ""}${cmd}</div>`;
    }).join("");
  } else {
    const introKey = active + "Intro";
    const notesKey = active + "Notes";
    const items = gMatches[active] || [];
    const intro = g[introKey] ? `<div class="note-box">${mdInline(g[introKey])}</div>` : "";
    const notes = (g[notesKey] || []).map(s => `<div class="note-box"><b>${esc(s.heading)}</b><ul>${(s.items || []).map(x => `<li>${mdInline(x)}</li>`).join("")}</ul></div>`).join("");
    const cards = items.map((it, idx) => {
      const src = mediaPath(r, active, it.file);
      const def = it.defect ? `<div class="defect"><b>Defect:</b> ${mdInline(it.defect)}</div>` : "";
      const res = it.resolution ? `<div class="resol"><b>Resolution:</b> ${mdInline(it.resolution)}</div>` : "";
      const nts = it.notes ? `<div class="note-box" style="margin:2px 0 0">${mdInline(it.notes)}</div>` : "";
      const cmd = it.command ? `<div class="cmd-row"><code>${esc(it.command)}</code><button class="copy-btn" data-copy="${esc(it.command)}">Copy</button></div>` : "";
      const cmp = it.resolvedBy ? ` <a href="#" class="lb-trigger" data-ver="${esc(r.version)}" data-sub="${active}" data-idx="${idx}" data-cmp="1">Compare &rarr;</a>` : "";
      return `<div class="img-card ${active === "failed" ? "fail" : ""}"><img loading="lazy" src="${esc(src)}" alt="${esc(it.alt || it.title)}" class="lb-trigger" data-ver="${esc(r.version)}" data-sub="${active}" data-idx="${idx}" /><div class="img-meta"><h4>${mdInline(it.title)}</h4><div class="file">${esc(it.file)}${cmp}</div><div>${mdInline(it.description || "")}</div>${def}${res}${nts}${cmd}</div></div>`;
    }).join("");
    panel = intro + notes + (cards ? `<div class="img-grid">${cards}</div>` : "");
  }
  return `<div class="sec-h">Gallery &amp; Demos</div>${g.note ? `<div class="note-box">${mdInline(g.note)}</div>` : ""}<div class="gtabs">${tabBtns}</div>${panel}`;
}

function renderStats() {
  const rels = DATA.releases.filter(r => r.version !== "unreleased");
  let ch = 0, imgs = 0, demos = 0, fails = 0;
  for (const r of rels) {
    for (const [k] of CATS) ch += (r.changes?.[k] || []).length;
    if (r.gallery) {
      imgs += (r.gallery.passed || []).length + (r.gallery.iterations || []).length + (r.gallery.failed || []).length;
      fails += (r.gallery.failed || []).length;
      demos += (r.gallery.demos || []).length;
    }
  }
  if (IS_SINGLE) {
    const r = DATA.releases[0];
    return `<div class="stats"><div class="stat"><div class="k">Changes</div><div class="v">${ch}</div></div><div class="stat"><div class="k">MP4 Demos</div><div class="v">${demos}</div></div><div class="stat"><div class="k">Renders</div><div class="v">${imgs}</div></div><div class="stat"><div class="k">Failed Archived</div><div class="v">${fails}</div></div></div>`;
  }
  return `<div class="stats"><div class="stat"><div class="k">Releases</div><div class="v">${rels.length}</div></div><div class="stat"><div class="k">Changelog Items</div><div class="v">${ch}</div></div><div class="stat"><div class="k">Archived Renders</div><div class="v">${imgs}</div></div><div class="stat"><div class="k">MP4 Demos</div><div class="v">${demos}</div></div><div class="stat"><div class="k">Failed Captures</div><div class="v">${fails}</div></div></div>`;
}

function render() {
  const filtered = DATA.releases.map(filterRelease).filter(Boolean);
  const shownChanges = filtered.reduce((a, x) => a + x.totalChanges, 0);

  const webUrl = IS_SINGLE ? "../../../web/index.html" : "../../web/index.html";
  const allUrl = "../index.html";
  let hdrTitle = IS_SINGLE
    ? `Digging Game 4 <span class="badge ${DATA.releases[0].version === DATA.currentVersion ? "cur" : ""}">v${esc(DATA.releases[0].version)}</span>`
    : `Digging Game 4 — Releases &amp; Gallery <span class="badge cur">v${esc(DATA.currentVersion)}</span>`;
  let hdrSub = IS_SINGLE ? mdInline(DATA.releases[0].summary) : "Interactive changelog, verification render galleries, and playable headless MP4 demos generated directly from per-version <code>release.json</code> files.";
  let navBtns = IS_SINGLE
    ? `<a class="btn primary" href="${allUrl}">&larr; All Releases</a><a class="btn" href="${webUrl}">Web Preview</a><a class="btn" href="README.md">README.md</a><a class="btn" href="release.json">release.json</a>`
    : `<a class="btn primary" href="${webUrl}">Play Web Preview</a><a class="btn" href="README.md">README.md</a><a class="btn" href="${esc(DATA.repoUrl)}" target="_blank" rel="noopener">GitHub</a>`;

  let toolbar = "";
  if (!IS_SINGLE) {
    const catChips = CATS.map(([k, lbl]) => `<button class="chip cat-${k} ${state.cats.has(k) ? "on" : ""}" data-cat="${k}">${lbl}</button>`).join("");
    const tagChips = tagList.map(([t, n]) => `<button class="chip ${state.tags.has(t) ? "on" : ""}" data-tag="${esc(t)}">${esc(t)} (${n})</button>`).join("");
    const medChips = [["all","All"],["demos","Demos (MP4)"],["gallery","Has Gallery"],["failed","Has Failed"]].map(([k, l]) => `<button class="chip ${state.media === k ? "on" : ""}" data-media="${k}">${l}</button>`).join("");
    const jumps = DATA.releases.map(r => `<a class="jpill" href="#${esc(r.version === "unreleased" ? "unreleased" : "v" + r.version)}" data-jump="${esc(r.version)}">${r.version === "unreleased" ? "unrel" : "v" + esc(r.version)}</a>`).join("");
    toolbar = `<div class="toolbar">
      <div class="tb-row">
        <input id="dg4-q" class="search" type="search" placeholder="Search changes, commits, files, defects, commands..." value="${esc(state.q)}" />
        <button class="btn" id="btn-exp">Expand All</button>
        <button class="btn" id="btn-col">Collapse All</button>
        <button class="btn" id="btn-rst">Reset</button>
        <span class="count-note">${filtered.length}/${DATA.releases.length} releases · ${shownChanges} items</span>
      </div>
      <div class="tb-row"><span class="lbl">Type:</span>${catChips}<span class="lbl" style="margin-left:8px">Media:</span>${medChips}</div>
      <div class="tb-row"><span class="lbl">Tag:</span>${tagChips}</div>
      <div class="tb-row"><span class="lbl">Jump:</span><div class="jumps">${jumps}</div></div>
    </div>`;
  } else {
    const catChips = CATS.map(([k, lbl]) => `<button class="chip cat-${k} ${state.cats.has(k) ? "on" : ""}" data-cat="${k}">${lbl}</button>`).join("");
    toolbar = `<div class="toolbar"><div class="tb-row"><input id="dg4-q" class="search" type="search" placeholder="Filter this release..." value="${esc(state.q)}" /><span class="lbl">Type:</span>${catChips}<button class="btn" id="btn-rst">Reset</button></div></div>`;
  }

  const cards = filtered.length ? filtered.map(({ r, filteredChanges, gMatches, forceOpen }) => {
    const isUnrel = r.version === "unreleased";
    const isCur = r.version === DATA.currentVersion;
    const isOpen = forceOpen || state.open.has(r.version);
    const id = isUnrel ? "unreleased" : "v" + r.version;
    const g = r.gallery;
    const badges = [];
    if (isCur) badges.push('<span class="badge cur">current</span>');
    if (isUnrel) badges.push('<span class="badge unrel">unreleased</span>');
    const mpills = [];
    const nch = Object.values(filteredChanges).reduce((a, x) => a + x.length, 0);
    if (nch) mpills.push(`<span class="mpill">${nch} chg</span>`);
    if (g && (g.demos || []).length) mpills.push(`<span class="mpill demo">${g.demos.length} MP4</span>`);
    if (g && (g.passed || []).length) mpills.push(`<span class="mpill pass">${g.passed.length} passed</span>`);
    if (g && (g.failed || []).length) mpills.push(`<span class="mpill fail">${g.failed.length} failed</span>`);
    if (!IS_SINGLE && !isUnrel) mpills.push(`<a class="mpill" href="v${esc(r.version)}/index.html" onclick="event.stopPropagation()">Standalone &rarr;</a>`);

    const kv = [];
    kv.push(`<span><b>Date:</b> ${esc(r.date)}</span>`);
    if (r.tag) kv.push(`<span><b>Tag:</b> <code>${esc(r.tag)}</code></span>`);
    if (r.commitRange) kv.push(`<span><b>Commits:</b> <code>${esc(r.commitRange)}</code></span>`);
    if (!isUnrel) {
      const rp = IS_SINGLE ? "release.json" : `v${r.version}/release.json`;
      const cp = IS_SINGLE ? "CHANGELOG.md" : `v${r.version}/CHANGELOG.md`;
      kv.push(`<span><a href="${esc(cp)}">CHANGELOG.md</a> · <a href="${esc(rp)}">release.json</a></span>`);
    }

    const hls = (r.highlights || []).length
      ? `<div class="sec-h">Highlights</div><div class="hl-grid">${r.highlights.map(h => `<div class="hl-card"><h4>${mdInline(h.title)}${(h.commits || []).length ? " " + h.commits.map(c => `<span class="cmt">${esc(c)}</span>`).join(" ") : ""}</h4><ul>${(h.points || []).map(p => `<li>${mdInline(p)}</li>`).join("")}</ul></div>`).join("")}</div>`
      : "";

    const pf = (r.plannedFocus || []).length
      ? `<div class="sec-h">Planned Focus</div><div class="hl-card"><ul>${r.plannedFocus.map(p => `<li>${mdInline(p)}</li>`).join("")}</ul></div>`
      : "";

    const chHtml = Object.keys(filteredChanges).length
      ? `<div class="sec-h">Changelog</div>` + CATS.filter(([k]) => filteredChanges[k]).map(([k, lbl]) =>
          `<div class="ch-group"><span class="ch-cat ${k}">${lbl} (${filteredChanges[k].length})</span><ul class="ch-list">${filteredChanges[k].map(it =>
            `<li class="ch-item">${mdInline(it.text)}${((it.tags || []).length || (it.commits || []).length) ? `<div class="ch-tags">${(it.commits || []).map(c => `<span class="cmt">${esc(c)}</span>`).join("")}${(it.tags || []).map(t => `<span class="tag" data-tag="${esc(t)}">#${esc(t)}</span>`).join("")}</div>` : ""}</li>`
          ).join("")}</ul></div>`
        ).join("")
      : "";

    return `<section class="rel ${isOpen ? "open" : ""}" id="${esc(id)}">
      <div class="rel-hdr" data-toggle="${esc(r.version)}">
        <div class="rel-title"><span class="chev">${isOpen ? "▾" : "▸"}</span><span class="rel-ver">${isUnrel ? "Unreleased" : "v" + esc(r.version)}</span><span class="rel-date">${esc(r.date)}</span>${badges.join("")}<div class="rel-sum">${mdInline(r.summary)}</div></div>
        <div class="rel-meta">${mpills.join("")}</div>
      </div>
      <div class="rel-body"><div class="kv">${kv.join("")}</div><p class="overview">${mdInline(r.overview)}</p>${pf}${hls}${chHtml}${renderGalleryHtml(r, gMatches)}</div>
    </section>`;
  }).join("") : `<div class="empty">No releases or items match the current filters.</div>`;

  let navPair = "";
  if (IS_SINGLE && (DATA.prevVersion || DATA.nextVersion)) {
    navPair = `<div class="nav-pair">${DATA.prevVersion ? `<a class="btn" href="../v${esc(DATA.prevVersion)}/index.html">&larr; v${esc(DATA.prevVersion)}</a>` : "<span></span>"}${DATA.nextVersion ? `<a class="btn" href="../v${esc(DATA.nextVersion)}/index.html">v${esc(DATA.nextVersion)} &rarr;</a>` : "<span></span>"}</div>`;
  }

  root.innerHTML = `<div class="wrap">
    <div class="hdr"><div class="hdr-left"><h1>${hdrTitle}</h1><p>${hdrSub}</p></div><div class="hdr-nav">${navBtns}</div></div>
    ${renderStats()}
    ${toolbar}
    ${cards}
    ${navPair}
    <div class="ftr"><span>Generated from <code>docs/versions/*/release.json</code> by <code>tools/build_docs.py</code> (zero external deps).</span><span>Current version: <code>v${esc(DATA.currentVersion)}</code></span></div>
  </div>`;

  // Wire events
  const qEl = document.getElementById("dg4-q");
  if (qEl) {
    qEl.addEventListener("input", () => {
      const pos = qEl.selectionStart;
      state.q = qEl.value;
      render();
      const nq = document.getElementById("dg4-q");
      if (nq) { nq.focus(); try { nq.setSelectionRange(pos, pos); } catch (_) {} }
    });
  }
  root.querySelectorAll("[data-cat]").forEach(b => b.onclick = () => { const c = b.dataset.cat; state.cats.has(c) ? state.cats.delete(c) : state.cats.add(c); render(); });
  root.querySelectorAll("[data-tag]").forEach(b => b.onclick = () => { const t = b.dataset.tag; state.tags.has(t) ? state.tags.delete(t) : state.tags.add(t); render(); });
  root.querySelectorAll("[data-media]").forEach(b => b.onclick = () => { state.media = b.dataset.media; render(); });
  root.querySelectorAll("[data-toggle]").forEach(b => b.onclick = () => { if (IS_SINGLE) return; const v = b.dataset.toggle; state.open.has(v) ? state.open.delete(v) : state.open.add(v); render(); });
  root.querySelectorAll("[data-jump]").forEach(b => b.onclick = () => { const v = b.dataset.jump; state.open.add(v); render(); });
  root.querySelectorAll("[data-tab]").forEach(b => b.onclick = () => { state.tab.set(b.dataset.ver, b.dataset.tab); render(); });
  root.querySelectorAll(".copy-btn").forEach(b => b.onclick = async () => {
    const txt = b.dataset.copy; let ok = false;
    try { if (navigator.clipboard?.writeText) { await navigator.clipboard.writeText(txt); ok = true; } } catch (_) {}
    b.textContent = ok ? "Copied!" : "Copy failed";
    setTimeout(() => { b.textContent = "Copy"; }, 1200);
  });
  root.querySelectorAll(".lb-trigger").forEach(el => el.onclick = (e) => {
    e.preventDefault();
    const ver = el.dataset.ver, sub = el.dataset.sub, idx = parseInt(el.dataset.idx, 10) || 0;
    const rel = DATA.releases.find(x => x.version === ver);
    if (!rel || !rel.gallery) return;
    const arr = (rel.gallery[sub] || []).map(it => ({
      ...it, sub,
      src: mediaPath(rel, sub, it.file),
      compareFile: it.resolvedBy || "",
      compareSrc: it.resolvedBy ? mediaPath(rel, "passed", it.resolvedBy) : "",
    }));
    lbCompare = el.dataset.cmp === "1";
    lbItems = arr; lbIdx = idx; lbEl.classList.add("on"); renderLightbox();
  });
  const be = document.getElementById("btn-exp"), bc = document.getElementById("btn-col"), br = document.getElementById("btn-rst");
  if (be) be.onclick = () => { DATA.releases.forEach(r => state.open.add(r.version)); render(); };
  if (bc) bc.onclick = () => { state.open.clear(); render(); };
  if (br) br.onclick = () => { state.q = ""; state.cats.clear(); state.tags.clear(); state.media = "all"; render(); };
}
render();
})();
"""


def build_html_page(title: str, payload: Dict[str, Any]) -> str:
    safe_json = json.dumps(payload, ensure_ascii=False, separators=(",", ":")).replace("</", "<\\/").replace("\u2028", "\\u2028").replace("\u2029", "\\u2029")
    return (
        "<!DOCTYPE html>\n"
        '<html lang="en">\n<head>\n<meta charset="utf-8" />\n'
        '<meta name="viewport" content="width=device-width, initial-scale=1.0" />\n'
        f"<title>{title}</title>\n"
        f"<style>{HTML_CSS.strip()}</style>\n"
        "</head>\n<body>\n"
        '<div id="app"></div>\n'
        f'<script id="dg4-data" type="application/json">{safe_json}</script>\n'
        f"<script>{HTML_JS.strip()}</script>\n"
        "</body>\n</html>\n"
    )


def build_all_outputs(root: Path, cur_ver: str, unreleased: Optional[Dict[str, Any]], releases: List[Dict[str, Any]]) -> Dict[Path, str]:
    vdir = root / "docs" / "versions"
    out: Dict[Path, str] = {}

    out[vdir / "README.md"] = render_versions_readme(cur_ver, unreleased, releases)
    all_list = ([unreleased] if unreleased else []) + releases
    out[vdir / "index.html"] = build_html_page(
        f"Digging Game 4 v{cur_ver} — Releases, Changelog & Gallery",
        {"mode": "all", "currentVersion": cur_ver, "repoUrl": REPO_URL, "releases": all_list},
    )

    if unreleased:
        udir = vdir / "unreleased"
        out[udir / "README.md"] = render_release_readme(unreleased, cur_ver)
        out[udir / "CHANGELOG.md"] = render_changelog_md(unreleased)

    for i, rel in enumerate(releases):
        rdir = vdir / f"v{rel['version']}"
        out[rdir / "README.md"] = render_release_readme(rel, cur_ver)
        out[rdir / "CHANGELOG.md"] = render_changelog_md(rel)
        next_v = releases[i - 1]["version"] if i > 0 else None
        prev_v = releases[i + 1]["version"] if i + 1 < len(releases) else None
        out[rdir / "index.html"] = build_html_page(
            f"Digging Game 4 v{rel['version']} — Release Notes & Gallery",
            {"mode": "single", "currentVersion": cur_ver, "repoUrl": REPO_URL,
             "prevVersion": prev_v, "nextVersion": next_v, "releases": [rel]},
        )
        for rel_sub, content in render_gallery_readmes(rel).items():
            out[rdir / rel_sub] = content

    return out


def main() -> int:
    parser = argparse.ArgumentParser(description="Build Markdown & interactive HTML docs from docs/versions/*/release.json")
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parent.parent, help="Repository root")
    parser.add_argument("--check", action="store_true", help="Validate JSON/media and verify outputs match disk without writing")
    args = parser.parse_args()

    root = args.root.resolve()
    cur_ver, unreleased, releases, errors = load_and_validate(root)
    if errors:
        for e in errors:
            print(f"[ERROR] {e}", file=sys.stderr)
        return 1

    outputs = build_all_outputs(root, cur_ver, unreleased, releases)
    if args.check:
        stale = []
        for path, content in sorted(outputs.items()):
            if not path.is_file() or path.read_text(encoding="utf-8") != content:
                stale.append(str(path.relative_to(root)))
        if stale:
            print("[ERROR] Out-of-date generated docs (run `make docs`):", file=sys.stderr)
            for s in stale:
                print(f"  - {s}", file=sys.stderr)
            return 1
        print(f"[PASS] Verified {len(outputs)} generated doc/HTML files for VERSION={cur_ver} ({len(releases)} releases)")
        return 0

    for path, content in sorted(outputs.items()):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")
    print(f"Generated {len(outputs)} Markdown & HTML files from {len(releases) + (1 if unreleased else 0)} release.json files (VERSION={cur_ver})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
