#!/usr/bin/env python3
"""Zero-dependency social & delta video production pipeline for Digging Game 4.

Drives build/make/dg4_agent per clip with content-hash caching, composites crisp
scaled vector typography via ffmpeg (textfile= avoids escaping bugs), adds
crossfade transitions, blurred branded outro, and silent stereo AAC audio for
universal social-platform compatibility (YouTube, X, Reddit, Discord, etc.).
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from typing import Any, Dict, List, Optional

PRESETS: Dict[str, Dict[str, Any]] = {
    "draft": {"width": 640, "height": 360, "fps": 24, "crf": 22, "preset": "veryfast"},
    "hd": {"width": 1280, "height": 720, "fps": 30, "crf": 18, "preset": "medium"},
    "full": {"width": 1920, "height": 1080, "fps": 30, "crf": 17, "preset": "slow"},
    "ultra": {"width": 1920, "height": 1080, "fps": 60, "crf": 16, "preset": "slow"},
    # Renders 1080p30 (reuses cache) and Lanczos-upscales to 1440p to trigger YouTube VP9/AV1 bitrate.
    "youtube_1440p": {"width": 1920, "height": 1080, "out_width": 2560, "out_height": 1440, "fps": 30, "crf": 16, "preset": "slow"},
}

FONT_BOLD = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
FONT_REG = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"


def find_font(bold: bool) -> str:
    candidates = (
        [FONT_BOLD, "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf"]
        if bold
        else [FONT_REG, "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf"]
    )
    for c in candidates:
        if os.path.isfile(c):
            return c
    raise FileNotFoundError(f"No suitable {'bold' if bold else 'regular'} TTF font found on system")


def read_version(root: Path, spec: Optional[str]) -> str:
    if spec and spec != "auto":
        return spec
    vp = root / "VERSION"
    if vp.is_file():
        return vp.read_text(encoding="utf-8").strip()
    return "dev"


def expand_vars(text: str, version: str) -> str:
    return text.replace("{version}", version)


def probe_duration(path: Path) -> float:
    out = subprocess.check_output(
        [
            "ffprobe", "-v", "error",
            "-show_entries", "format=duration",
            "-of", "default=noprint_wrappers=1:nokey=1",
            str(path),
        ],
        text=True,
    ).strip()
    return float(out)


def alpha_expr(start: float, end: float, fade_in: float = 0.28, fade_out: float = 0.30) -> str:
    fi = max(0.05, fade_in)
    fo = max(0.05, fade_out)
    return (
        f"if(lt(t,{start:.3f}),0,"
        f"if(lt(t,{start + fi:.3f}),(t-{start:.3f})/{fi:.3f},"
        f"if(lt(t,{end - fo:.3f}),1,"
        f"if(lt(t,{end:.3f}),({end:.3f}-t)/{fo:.3f},0))))"
    )


def write_textfile(tmp_dir: Path, name: str, content: str) -> str:
    p = tmp_dir / name
    p.write_text(content, encoding="utf-8")
    return str(p)


def translate_cmd(cmd: Dict[str, Any], fps: int) -> Dict[str, Any]:
    out = dict(cmd)
    if "duration" in out and out.get("cmd") == "step":
        dur = float(out.pop("duration"))
        out["frames"] = max(1, round(dur * fps))
    if "lerp_sec" in out and out.get("cmd") == "set_camera":
        ls = float(out.pop("lerp_sec"))
        out["lerp_frames"] = max(1, round(ls * fps))
    return out


def clip_nominal_duration(clip: Dict[str, Any], fps: int) -> float:
    total = 0.0
    for act in clip.get("actions", []):
        if act.get("cmd") == "step":
            if "duration" in act:
                total += max(1, round(float(act["duration"]) * fps)) / fps
            else:
                total += int(act.get("frames", 1)) / fps
    return max(0.5, total)


def clip_cache_key(clip: Dict[str, Any], width: int, height: int, fps: int, ssaa: bool, assets_dir: Optional[str]) -> str:
    payload = {
        "v": 1,
        "init": clip.get("init", {}),
        "setup": clip.get("setup", []),
        "actions": clip.get("actions", []),
        "w": width,
        "h": height,
        "fps": fps,
        "ssaa": ssaa,
        "assets": assets_dir or "",
    }
    digest = hashlib.sha256(json.dumps(payload, sort_keys=True).encode("utf-8")).hexdigest()[:10]
    tag = "_ssaa" if ssaa else ""
    return f"{clip['id']}_{width}x{height}_{fps}fps{tag}_{digest}.mp4"


def render_raw_clip(
    clip: Dict[str, Any],
    out_mp4: Path,
    binary: str,
    assets_dir: Optional[str],
    width: int,
    height: int,
    fps: int,
    ssaa: bool,
) -> None:
    out_mp4.parent.mkdir(parents=True, exist_ok=True)
    tmp_mp4 = out_mp4.with_suffix(".tmp.mp4")
    if tmp_mp4.exists():
        tmp_mp4.unlink()

    init_cfg = dict(clip.get("init", {}))
    init_cmd = {"cmd": "init", "mode": init_cfg.get("mode", "game"), "width": width, "height": height, "fps": fps}
    for k in ("time", "livery", "seed", "assets_dir"):
        if k in init_cfg:
            init_cmd[k] = init_cfg[k]

    # Run setup commands BEFORE record_start so pre-settle steps are never recorded.
    script_cmds: List[Dict[str, Any]] = [init_cmd]
    for s in clip.get("setup", []):
        tc = translate_cmd(s, fps)
        if tc.get("cmd") == "step":
            tc["record"] = False
        script_cmds.append(tc)

    # Raw clip encoded near-lossless so compositing + final encode stay razor sharp.
    script_cmds.append({
        "cmd": "record_start",
        "output": str(tmp_mp4),
        "width": width,
        "height": height,
        "fps": fps,
        "crf": 14,
        "preset": "veryfast",
        "ssaa": ssaa,
    })

    total_frames = 0
    for a in clip.get("actions", []):
        tc = translate_cmd(a, fps)
        if tc.get("cmd") == "step":
            tc.setdefault("record", True)
            if tc["record"]:
                total_frames += int(tc.get("frames", 1))
        script_cmds.append(tc)

    script_cmds.append({"cmd": "record_stop"})
    script_cmds.append({"cmd": "quit"})

    cmd_line = [binary, "--agent"]
    if assets_dir:
        cmd_line += ["--assets", assets_dir]

    t0 = time.time()
    print(f"  [RENDER] {clip['id']} ({width}x{height} @ {fps}fps, {total_frames} frames, ssaa={ssaa})...", flush=True)
    proc = subprocess.Popen(cmd_line, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, bufsize=1)
    assert proc.stdin is not None and proc.stdout is not None
    try:
        for i, payload in enumerate(script_cmds):
            proc.stdin.write(json.dumps(payload) + "\n")
            proc.stdin.flush()
            resp_line = proc.stdout.readline()
            while resp_line.startswith("["):  # skip native DG4_LOG lines on stdout
                resp_line = proc.stdout.readline()
            if not resp_line:
                stderr = proc.stderr.read() if proc.stderr else ""
                raise RuntimeError(f"dg4_agent exited early on {clip['id']} cmd #{i} ({payload.get('cmd')}): {stderr}")
            resp = json.loads(resp_line)
            if not resp.get("ok", False):
                raise RuntimeError(f"dg4_agent error in {clip['id']} cmd ({payload.get('cmd')}): {resp}")
        proc.wait(timeout=60)
    finally:
        if proc.poll() is None:
            proc.kill()

    if proc.returncode != 0:
        raise RuntimeError(f"dg4_agent failed with code {proc.returncode} on {clip['id']}")
    tmp_mp4.replace(out_mp4)
    dt = time.time() - t0
    print(f"  [DONE]   {clip['id']} in {dt:.1f}s ({dt / max(1, total_frames):.2f}s/frame)", flush=True)


def compose_clip(
    raw_mp4: Path,
    out_mp4: Path,
    clip: Dict[str, Any],
    manifest: Dict[str, Any],
    version: str,
    width: int,
    height: int,
    fps: int,
    tmp_dir: Path,
    idx: int,
    bold_font: str,
    reg_font: str,
) -> float:
    dur = probe_duration(raw_mp4)
    sc = height / 1080.0
    def px(v: float) -> int:
        return max(1, round(v * sc))

    filters: List[str] = [f"fps={fps}", f"scale={width}:{height}:flags=lanczos", "format=yuv420p"]
    prefix = f"c{idx}_"

    # Subtle top-left watermark pill
    wm = expand_vars(manifest.get("watermark", ""), version).strip()
    if wm:
        wm_file = write_textfile(tmp_dir, prefix + "wm.txt", wm)
        wx, wy = px(34), px(28)
        wm_fs = max(10, px(22))
        box_w = min(width - px(68), px(max(360, int(len(wm) * 18.5 + 56))))
        box_h = px(48)
        filters.append(f"drawbox=x={wx}:y={wy}:w={box_w}:h={box_h}:color=0x080d16@0.82:t=fill")
        filters.append(f"drawbox=x={wx}:y={wy}:w={px(5)}:h={box_h}:color=0x58a6ff@1.0:t=fill")
        filters.append(
            f"drawtext=fontfile='{bold_font}':textfile='{wm_file}'"
            f":fontsize={wm_fs}:fontcolor=0xf0f6fc@0.98"
            f":x={wx + px(20)}:y={wy + (box_h - wm_fs) // 2}"
        )

    # Opening centered hero title card
    hero = clip.get("hero_title")
    if hero:
        hs = float(hero.get("start_sec", 0.2))
        he = min(dur, float(hero.get("end_sec", 2.8)))
        if he > hs + 0.3:
            ha = alpha_expr(hs, he, 0.32, 0.38)
            scrim_y = px(330)
            scrim_h = px(410)
            filters.append(
                f"drawbox=x=0:y={scrim_y}:w=iw:h={scrim_h}:color=0x070b12@0.68:t=fill:enable='between(t,{hs:.3f},{he:.3f})'"
            )
            filters.append(
                f"drawbox=x=0:y={scrim_y}:w=iw:h={px(3)}:color=0x58a6ff@0.85:t=fill:enable='between(t,{hs:.3f},{he:.3f})'"
            )
            filters.append(
                f"drawbox=x=0:y={scrim_y + scrim_h - px(3)}:w=iw:h={px(3)}:color=0x58a6ff@0.85:t=fill:enable='between(t,{hs:.3f},{he:.3f})'"
            )
            t_file = write_textfile(tmp_dir, prefix + "ht.txt", expand_vars(hero["title"], version))
            filters.append(
                f"drawtext=fontfile='{bold_font}':textfile='{t_file}'"
                f":fontsize={max(18, px(98))}:fontcolor=white:shadowcolor=0x000000@0.65:shadowx={px(3)}:shadowy={px(4)}"
                f":x=(w-text_w)/2:y={px(395)}:alpha='{ha}'"
            )
            if hero.get("subtitle"):
                s_file = write_textfile(tmp_dir, prefix + "hs.txt", expand_vars(hero["subtitle"], version))
                filters.append(
                    f"drawtext=fontfile='{reg_font}':textfile='{s_file}'"
                    f":fontsize={max(11, px(34))}:fontcolor=0xd2deee:shadowcolor=0x000000@0.55:shadowx={px(2)}:shadowy={px(2)}"
                    f":x=(w-text_w)/2:y={px(535)}:alpha='{ha}'"
                )
            if hero.get("badges"):
                b_file = write_textfile(tmp_dir, prefix + "hb.txt", expand_vars(hero["badges"], version))
                filters.append(
                    f"drawtext=fontfile='{bold_font}':textfile='{b_file}'"
                    f":fontsize={max(9, px(24))}:fontcolor=#7dd3fc:x=(w-text_w)/2:y={px(615)}:alpha='{ha}'"
                )

    # Lower-left chapter card
    lt = clip.get("lower_third")
    if lt:
        ls = float(lt.get("start_sec", 0.35))
        le = min(dur - 0.1, float(lt.get("end_sec", dur - 0.2)))
        if le > ls + 0.4:
            la = alpha_expr(ls, le, 0.28, 0.32)
            accent = str(lt.get("accent", "#58a6ff")).replace("0x", "#")
            bx, by = px(44), px(874)
            bw = min(width - px(88), px(1240))
            bh = px(146)
            filters.append(
                f"drawbox=x={bx}:y={by}:w={bw}:h={bh}:color=0x080d16@0.80:t=fill:enable='between(t,{ls:.3f},{le:.3f})'"
            )
            filters.append(
                f"drawbox=x={bx}:y={by}:w={px(8)}:h={bh}:color={accent}@1.0:t=fill:enable='between(t,{ls:.3f},{le:.3f})'"
            )
            if lt.get("kicker"):
                k_file = write_textfile(tmp_dir, prefix + "lk.txt", expand_vars(lt["kicker"], version))
                filters.append(
                    f"drawtext=fontfile='{bold_font}':textfile='{k_file}'"
                    f":fontsize={max(9, px(22))}:fontcolor={accent}:x={bx + px(28)}:y={by + px(18)}:alpha='{la}'"
                )
            if lt.get("title"):
                tt_file = write_textfile(tmp_dir, prefix + "lt.txt", expand_vars(lt["title"], version))
                filters.append(
                    f"drawtext=fontfile='{bold_font}':textfile='{tt_file}'"
                    f":fontsize={max(12, px(40))}:fontcolor=0xffffff:x={bx + px(28)}:y={by + px(48)}:alpha='{la}'"
                )
            if lt.get("subtitle"):
                st_file = write_textfile(tmp_dir, prefix + "ls.txt", expand_vars(lt["subtitle"], version))
                filters.append(
                    f"drawtext=fontfile='{reg_font}':textfile='{st_file}'"
                    f":fontsize={max(9, px(24))}:fontcolor=0xc5d2e4:x={bx + px(28)}:y={by + px(99)}:alpha='{la}'"
                )

    vf = ",".join(filters)
    subprocess.run(
        [
            "ffmpeg", "-y", "-loglevel", "error",
            "-i", str(raw_mp4),
            "-vf", vf,
            "-c:v", "libx264", "-pix_fmt", "yuv420p",
            "-crf", "14", "-preset", "veryfast",
            "-r", str(fps),
            str(out_mp4),
        ],
        check=True,
    )
    return probe_duration(out_mp4)


def build_outro_clip(
    last_raw_mp4: Path,
    out_mp4: Path,
    outro: Dict[str, Any],
    version: str,
    width: int,
    height: int,
    fps: int,
    tmp_dir: Path,
    bold_font: str,
    reg_font: str,
) -> float:
    dur = float(outro.get("duration", 3.5))
    bg_png = tmp_dir / "outro_bg.png"
    subprocess.run(
        ["ffmpeg", "-y", "-loglevel", "error", "-sseof", "-0.1", "-i", str(last_raw_mp4), "-frames:v", "1", str(bg_png)],
        check=True,
    )
    sc = height / 1080.0
    def px(v: float) -> int:
        return max(1, round(v * sc))

    filters = [
        f"scale={width}:{height}",
        f"gblur=sigma={max(6, px(20))}",
        "eq=brightness=-0.26:saturation=0.72",
        "format=yuv420p",
        f"drawbox=x={px(140)}:y={px(240)}:w={width - px(280)}:h={px(600)}:color=0x070b12@0.64:t=fill",
        f"drawbox=x={px(140)}:y={px(240)}:w={width - px(280)}:h={px(4)}:color=0x58a6ff@0.95:t=fill",
        f"drawbox=x={px(140)}:y={px(836)}:w={width - px(280)}:h={px(4)}:color=0x58a6ff@0.95:t=fill",
    ]
    a_expr = alpha_expr(0.15, dur, 0.35, 0.1)
    if outro.get("title"):
        tf = write_textfile(tmp_dir, "ot.txt", expand_vars(outro["title"], version))
        filters.append(
            f"drawtext=fontfile='{bold_font}':textfile='{tf}':fontsize={max(18, px(92))}:fontcolor=white"
            f":x=(w-text_w)/2:y={px(330)}:alpha='{a_expr}'"
        )
    if outro.get("subtitle"):
        sf = write_textfile(tmp_dir, "os.txt", expand_vars(outro["subtitle"], version))
        filters.append(
            f"drawtext=fontfile='{reg_font}':textfile='{sf}':fontsize={max(11, px(34))}:fontcolor=0xd2deee"
            f":x=(w-text_w)/2:y={px(465)}:alpha='{a_expr}'"
        )
    if outro.get("url"):
        uf = write_textfile(tmp_dir, "ou.txt", expand_vars(outro["url"], version))
        filters.append(
            f"drawtext=fontfile='{bold_font}':textfile='{uf}':fontsize={max(11, px(36))}:fontcolor=#7dd3fc"
            f":x=(w-text_w)/2:y={px(585)}:alpha='{a_expr}'"
        )
    if outro.get("footer"):
        ff = write_textfile(tmp_dir, "of.txt", expand_vars(outro["footer"], version))
        filters.append(
            f"drawtext=fontfile='{reg_font}':textfile='{ff}':fontsize={max(9, px(24))}:fontcolor=0x9eb0c9"
            f":x=(w-text_w)/2:y={px(705)}:alpha='{a_expr}'"
        )

    subprocess.run(
        [
            "ffmpeg", "-y", "-loglevel", "error",
            "-loop", "1", "-t", f"{dur:.3f}", "-i", str(bg_png),
            "-vf", ",".join(filters),
            "-c:v", "libx264", "-pix_fmt", "yuv420p",
            "-crf", "14", "-preset", "veryfast",
            "-r", str(fps),
            str(out_mp4),
        ],
        check=True,
    )
    return probe_duration(out_mp4)


def concat_with_xfade(
    clip_paths: List[Path],
    clip_durs: List[float],
    out_mp4: Path,
    transition_sec: float,
    out_width: int,
    out_height: int,
    fps: int,
    crf: int,
    preset: str,
) -> None:
    out_mp4.parent.mkdir(parents=True, exist_ok=True)
    cmd = ["ffmpeg", "-y", "-loglevel", "error"]
    for p in clip_paths:
        cmd += ["-i", str(p)]
    # Silent stereo AAC track for universal social-platform compatibility.
    cmd += ["-f", "lavfi", "-i", "anullsrc=channel_layout=stereo:sample_rate=48000"]

    tb = fps * 1000
    parts: List[str] = []
    for i in range(len(clip_paths)):
        parts.append(f"[{i}:v]fps={fps},format=yuv420p,settb=1/{tb},setpts=PTS-STARTPTS[v{i}]")

    if len(clip_paths) == 1:
        acc = clip_durs[0]
        last = "v0"
    else:
        acc = clip_durs[0]
        last = "v0"
        for i in range(1, len(clip_paths)):
            td = min(transition_sec, acc * 0.4, clip_durs[i] * 0.4)
            offset = max(0.0, acc - td)
            nxt = f"x{i}"
            parts.append(f"[{last}][v{i}]xfade=transition=fade:duration={td:.3f}:offset={offset:.3f}[{nxt}]")
            acc = offset + clip_durs[i]
            last = nxt

    fade_out_start = max(0.0, acc - 0.55)
    parts.append(
        f"[{last}]fade=t=in:st=0:d=0.40,fade=t=out:st={fade_out_start:.3f}:d=0.55,format=yuv420p[vout]"
    )

    h264_level = "5.1" if (out_width > 1920 or out_height > 1080) else "4.2"
    audio_idx = len(clip_paths)
    cmd += [
        "-filter_complex", ";".join(parts),
        "-map", "[vout]",
        "-map", f"{audio_idx}:a",
        "-c:v", "libx264", "-profile:v", "high", "-level", h264_level,
        "-pix_fmt", "yuv420p", "-crf", str(crf), "-preset", preset,
        "-c:a", "aac", "-b:a", "128k",
        "-shortest",
        "-movflags", "+faststart",
        str(out_mp4),
    ]
    print(f"  [MUX]    Assembling {len(clip_paths)} clips (~{acc:.1f}s) -> {out_mp4} ...", flush=True)
    subprocess.run(cmd, check=True)


def fmt_timestamp(sec: float) -> str:
    s = max(0, int(sec))
    h, rem = divmod(s, 3600)
    m, sec_i = divmod(rem, 60)
    return f"{h}:{m:02d}:{sec_i:02d}" if h else f"{m}:{sec_i:02d}"


def write_youtube_metadata(
    out_mp4: Path,
    manifest: Dict[str, Any],
    clips: List[Dict[str, Any]],
    comp_durs: List[float],
    transition_sec: float,
    version: str,
) -> Path:
    yt_path = out_mp4.with_name(f"{out_mp4.stem}_youtube.txt")
    title = expand_vars(manifest.get("youtube_title") or manifest.get("title", "Digging Game 4"), version)
    summary = expand_vars(manifest.get("youtube_summary") or manifest.get("subtitle", ""), version)
    lines = [
        f"TITLE: {title}",
        "",
        "DESCRIPTION:",
    ]
    if summary:
        lines.extend([summary, ""])
    lines.append("CHAPTERS:")
    starts: List[float] = [0.0]
    acc = comp_durs[0] if comp_durs else 0.0
    for i in range(1, len(comp_durs)):
        td = min(transition_sec, acc * 0.4, comp_durs[i] * 0.4)
        offset = max(0.0, acc - td)
        starts.append(offset)
        acc = offset + comp_durs[i]
    has_explicit_chapters = any("chapter" in c for c in clips)
    emitted_starts: List[float] = []
    for i, clip in enumerate(clips):
        if has_explicit_chapters:
            label = clip.get("chapter")
            if not label:
                continue
        else:
            lt = clip.get("lower_third") or {}
            label = lt.get("title") or clip["id"]
        st = starts[i]
        if emitted_starts and (st - emitted_starts[-1]) < 10.0:
            print(
                f"  [WARN]   YouTube chapter gap < 10s ({st - emitted_starts[-1]:.2f}s) before '{label}'",
                flush=True,
            )
        emitted_starts.append(st)
        lines.append(f"{fmt_timestamp(st)} {expand_vars(label, version)}")
    outro = manifest.get("outro") or {}
    outro_chapter = outro.get("chapter")
    if outro_chapter and len(starts) > len(clips):
        st = starts[len(clips)]
        if emitted_starts and (st - emitted_starts[-1]) < 10.0:
            print(
                f"  [WARN]   YouTube chapter gap < 10s ({st - emitted_starts[-1]:.2f}s) before '{outro_chapter}'",
                flush=True,
            )
        emitted_starts.append(st)
        lines.append(f"{fmt_timestamp(st)} {expand_vars(outro_chapter, version)}")
    lines.extend([
        "",
        "LINKS:",
        "GitHub: https://github.com/fsps60312/Digging-Game-4",
        "Web Preview (WebGPU / WebGL2 / WASM): https://fsps60312.github.io/Digging-Game-4/web/index.html",
        "Interactive Changelog & Gallery: https://fsps60312.github.io/Digging-Game-4/docs/versions/index.html",
        "",
        "#cpp23 #raytracing #gamedev #opengl #webgpu #webassembly #indiedev #bvh #physics",
        "",
    ])
    yt_path.write_text("\n".join(lines), encoding="utf-8")
    return yt_path


def generate_thumbnail(
    thumb_cfg: Dict[str, Any],
    clips: List[Dict[str, Any]],
    raw_paths: List[Path],
    out_png: Path,
    version: str,
    tmp_dir: Path,
    bold_font: str,
    reg_font: str,
) -> Optional[Path]:
    target_id = thumb_cfg.get("clip_id")
    src: Optional[Path] = None
    for clip, rp in zip(clips, raw_paths):
        if clip["id"] == target_id:
            src = rp
            break
    if src is None:
        return None
    at_sec = float(thumb_cfg.get("at_sec", 1.0))
    tw, th = 1280, 720
    filters = [
        f"scale={tw}:{th}:force_original_aspect_ratio=increase:flags=lanczos",
        f"crop={tw}:{th}",
        "eq=contrast=1.08:saturation=1.18",
        # Dark left panel for high-contrast clickable typography
        f"drawbox=x=0:y=0:w={int(tw * 0.56)}:h={th}:color=0x060a12@0.60:t=fill",
        f"drawbox=x=0:y=0:w=10:h={th}:color=#58a6ff@1.0:t=fill",
    ]
    if thumb_cfg.get("badge"):
        bf = write_textfile(tmp_dir, "th_b.txt", expand_vars(thumb_cfg["badge"], version))
        filters.append(f"drawbox=x=44:y=66:w=420:h=44:color=#1d4ed8@0.92:t=fill")
        filters.append(f"drawtext=fontfile='{bold_font}':textfile='{bf}':fontsize=24:fontcolor=white:x=64:y=77")
    if thumb_cfg.get("title"):
        tf = write_textfile(tmp_dir, "th_t.txt", expand_vars(thumb_cfg["title"], version))
        filters.append(
            f"drawtext=fontfile='{bold_font}':textfile='{tf}':fontsize=78:fontcolor=white"
            f":shadowcolor=0x000000@0.80:shadowx=4:shadowy=5:x=44:y=168:line_spacing=12"
        )
    if thumb_cfg.get("subtitle"):
        sf = write_textfile(tmp_dir, "th_s.txt", expand_vars(thumb_cfg["subtitle"], version))
        filters.append(
            f"drawtext=fontfile='{bold_font}':textfile='{sf}':fontsize=34:fontcolor=#7dd3fc"
            f":shadowcolor=0x000000@0.80:shadowx=3:shadowy=3:x=44:y=455:line_spacing=8"
        )
    if thumb_cfg.get("footer"):
        ff = write_textfile(tmp_dir, "th_f.txt", expand_vars(thumb_cfg["footer"], version))
        filters.append(
            f"drawtext=fontfile='{reg_font}':textfile='{ff}':fontsize=24:fontcolor=0xe6edf3"
            f":shadowcolor=0x000000@0.80:shadowx=2:shadowy=2:x=44:y=615"
        )
    out_png.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(
        [
            "ffmpeg", "-y", "-loglevel", "error",
            "-ss", f"{at_sec:.3f}", "-i", str(src),
            "-vf", ",".join(filters),
            "-frames:v", "1",
            str(out_png),
        ],
        check=True,
    )
    return out_png


def main() -> int:
    parser = argparse.ArgumentParser(description="Produce social-ready MP4 videos from Digging Game 4 JSON manifests.")
    parser.add_argument("manifest", type=Path, help="Path to JSON video manifest (e.g. docs/videos/intro_v0_9_1.json)")
    parser.add_argument("--quality", choices=sorted(PRESETS.keys()), default="draft", help="Render quality preset")
    parser.add_argument("--ssaa", action="store_true", help="Enable 2x2 supersampled ray tracing in dg4_agent")
    parser.add_argument("--out", type=Path, default=None, help="Output MP4 path override")
    parser.add_argument("--bin", default="build/make/dg4_agent", help="Path to dg4_agent binary")
    parser.add_argument("--assets", default=None, help="Optional assets dir override")
    parser.add_argument("--cache-dir", type=Path, default=Path("build/videos/cache"), help="Per-clip raw MP4 cache")
    parser.add_argument("--no-cache", action="store_true", help="Re-render clips even if cached")
    args = parser.parse_args()

    if not args.manifest.is_file():
        print(f"[ERROR] Manifest not found: {args.manifest}", file=sys.stderr)
        return 1
    if not os.path.isfile(args.bin):
        print(f"[ERROR] dg4_agent binary not found: {args.bin} (run `make -j4`)", file=sys.stderr)
        return 1

    root = Path(__file__).resolve().parent.parent
    manifest = json.loads(args.manifest.read_text(encoding="utf-8"))
    version = read_version(root, manifest.get("version", "auto"))
    preset = PRESETS[args.quality]
    width, height, fps = preset["width"], preset["height"], preset["fps"]
    out_width = preset.get("out_width", width)
    out_height = preset.get("out_height", height)
    crf, x264_preset = preset["crf"], preset["preset"]

    if args.out is not None:
        out_mp4 = args.out
    elif manifest.get("default_output"):
        out_mp4 = Path(expand_vars(manifest["default_output"], version).replace("{quality}", args.quality))
    else:
        out_mp4 = Path("out/videos") / f"{args.manifest.stem}_{out_width}x{out_height}.mp4"

    bold_font = find_font(True)
    reg_font = find_font(False)
    clips = manifest.get("clips") or []
    if not clips:
        print("[ERROR] Manifest has no clips", file=sys.stderr)
        return 1

    est_total = sum(clip_nominal_duration(c, fps) for c in clips) + float((manifest.get("outro") or {}).get("duration", 0))
    scale_note = f" -> {out_width}x{out_height}" if (out_width != width or out_height != height) else ""
    print(f"=== DG4 Video Producer | {args.manifest.name} | v{version} | {args.quality} ({width}x{height}{scale_note}@{fps}fps, ssaa={args.ssaa}) | ~{est_total:.1f}s ===", flush=True)
    t_all = time.time()

    tmp_dir = Path(tempfile.mkdtemp(prefix="dg4_vid_"))
    try:
        raw_paths: List[Path] = []
        for i, clip in enumerate(clips, 1):
            cache_name = clip_cache_key(clip, width, height, fps, args.ssaa, args.assets)
            raw_path = args.cache_dir / cache_name
            if not args.no_cache and raw_path.is_file() and raw_path.stat().st_size > 1024:
                print(f"  [CACHE]  ({i}/{len(clips)}) {clip['id']} -> {raw_path.name}", flush=True)
            else:
                print(f"  [CLIP]   ({i}/{len(clips)}) {clip['id']}", flush=True)
                render_raw_clip(clip, raw_path, args.bin, args.assets, width, height, fps, args.ssaa)
            raw_paths.append(raw_path)

        comp_paths: List[Path] = []
        comp_durs: List[float] = []
        for i, (clip, raw_path) in enumerate(zip(clips, raw_paths)):
            comp_path = tmp_dir / f"comp_{i:02d}.mp4"
            dur = compose_clip(raw_path, comp_path, clip, manifest, version, out_width, out_height, fps, tmp_dir, i, bold_font, reg_font)
            comp_paths.append(comp_path)
            comp_durs.append(dur)

        outro = manifest.get("outro")
        if outro:
            outro_path = tmp_dir / "comp_outro.mp4"
            odur = build_outro_clip(raw_paths[-1], outro_path, outro, version, out_width, out_height, fps, tmp_dir, bold_font, reg_font)
            comp_paths.append(outro_path)
            comp_durs.append(odur)

        transition_sec = float(manifest.get("transition_sec", 0.35))
        concat_with_xfade(comp_paths, comp_durs, out_mp4, transition_sec, out_width, out_height, fps, crf, x264_preset)
        if manifest.get("write_youtube_meta") or args.quality == "youtube_1440p":
            yt_txt = write_youtube_metadata(out_mp4, manifest, clips, comp_durs, transition_sec, version)
            print(f"  [META]   Wrote YouTube chapters -> {yt_txt}", flush=True)
        if manifest.get("thumbnail"):
            th_png = out_mp4.with_name(f"{out_mp4.stem}_thumbnail.png")
            if generate_thumbnail(manifest["thumbnail"], clips, raw_paths, th_png, version, tmp_dir, bold_font, reg_font):
                print(f"  [THUMB]  Wrote thumbnail -> {th_png}", flush=True)
        size_mb = out_mp4.stat().st_size / (1024 * 1024)
        final_dur = probe_duration(out_mp4)
        print(f"=== COMPLETE in {time.time() - t_all:.1f}s | {out_mp4} ({final_dur:.2f}s, {size_mb:.2f} MiB) ===", flush=True)
    finally:
        shutil.rmtree(tmp_dir, ignore_errors=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
