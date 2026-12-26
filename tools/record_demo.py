#!/usr/bin/env python3
"""Zero-dependency Python client & CLI helper for dg4_agent NDJSON MP4 demo recording."""
import argparse
import json
import os
import subprocess
import sys


class Dg4Agent:
    """Context-managed bidirectional NDJSON client talking to build/make/dg4_agent."""

    def __init__(self, binary="build/make/dg4_agent", assets_dir=None):
        cmd = [binary, "--agent"]
        if assets_dir:
            cmd += ["--assets", assets_dir]
        self._proc = subprocess.Popen(
            cmd,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            text=True,
            bufsize=1,
        )

    def cmd(self, payload):
        assert self._proc.stdin is not None and self._proc.stdout is not None
        self._proc.stdin.write(json.dumps(payload) + "\n")
        self._proc.stdin.flush()
        line = self._proc.stdout.readline()
        if not line:
            raise RuntimeError("dg4_agent closed stdout unexpectedly")
        resp = json.loads(line)
        if not resp.get("ok", False):
            raise RuntimeError(f"dg4_agent error for {payload.get('cmd')}: {resp}")
        return resp

    def close(self):
        if self._proc.poll() is None:
            try:
                self.cmd({"cmd": "quit"})
            except Exception:
                pass
            self._proc.wait(timeout=5)

    def __enter__(self):
        return self

    def __exit__(self, exc_type, exc, tb):
        self.close()


def main():
    parser = argparse.ArgumentParser(description="Record Digging Game 4 MP4 demos via dg4_agent.")
    parser.add_argument("--bin", default="build/make/dg4_agent", help="Path to dg4_agent executable")
    parser.add_argument("--assets", default=None, help="Optional assets directory override")
    parser.add_argument("--script", default=None, help="Run a .jsonl storyboard file")
    parser.add_argument("--scenario", default=None, help="Quick-record a physics scenario slug/ID")
    parser.add_argument("--asset", default=None, help="Quick-record an asset_viewer slug/ID")
    parser.add_argument("--out", default=None, help="Output .mp4 path for --scenario/--asset")
    parser.add_argument("--width", type=int, default=640)
    parser.add_argument("--height", type=int, default=360)
    parser.add_argument("--fps", type=int, default=24)
    parser.add_argument("--duration", type=float, default=4.0)
    args = parser.parse_args()

    if args.script:
        cmd = [args.bin, "--script", args.script]
        if args.assets:
            cmd += ["--assets", args.assets]
        sys.exit(subprocess.call(cmd))

    if not args.out or (not args.scenario and not args.asset):
        parser.error("Provide --script <file.jsonl>, OR (--scenario|--asset) with --out <file.mp4>.")

    frames = max(1, round(args.duration * args.fps))
    with Dg4Agent(binary=args.bin, assets_dir=args.assets) as ag:
        ag.cmd({"cmd": "init", "mode": "physics" if args.scenario else "asset",
                "width": args.width, "height": args.height, "fps": args.fps})
        if args.scenario:
            ag.cmd({"cmd": "load_scenario", "slug": args.scenario, "debug_overlay": True})
            ag.cmd({"cmd": "caption", "text": f"# Physics: {args.scenario}\n* dg4_agent showcase"})
        else:
            ag.cmd({"cmd": "load_asset", "slug": args.asset})
            ag.cmd({"cmd": "caption", "text": f"# Asset: {args.asset}\n* dg4_agent showcase"})
        ag.cmd({"cmd": "record_start", "output": args.out, "width": args.width, "height": args.height, "fps": args.fps})
        step_cmd = {"cmd": "step", "frames": frames, "record": True, "scripted": bool(args.scenario)}
        if args.asset:
            step_cmd["orbit_deg_per_sec"] = 360.0 / max(0.5, args.duration)
        ag.cmd(step_cmd)
        done = ag.cmd({"cmd": "record_stop"})
        print(f"Recorded {done['output']} ({done['frames']} frames, {done['duration_s']}s, {done['bytes']} B)")


if __name__ == "__main__":
    main()
