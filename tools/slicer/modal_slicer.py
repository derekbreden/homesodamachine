#!/usr/bin/env python3
"""
Headless Bambu Studio v02.08.02.61 slicer on Modal (8 vCPU / 8 GB RAM, memory-snapshotted).

Runs the exact matching Bambu Studio 02.08.02.61 Linux release via Xvfb so single heavy plates
and parallel multi-variant support/orientation sweeps stay completely off the local Mac.

Usage:
  modal-python tools/slicer/modal_slicer.py deploy
  modal-python tools/slicer/modal_slicer.py slice PROJECT.3mf --output-dir DIR [--export-3mf OUT.gcode.3mf]
  modal-python tools/slicer/modal_slicer.py batch P1.3mf:DIR1[:OUT1] P2.3mf:DIR2[:OUT2] ...
"""
from __future__ import annotations

import argparse
import io
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
import zipfile
import zlib
from pathlib import Path
from typing import Any

import modal

APP_NAME = "hsm-slicer"
CLASS_NAME = "BambuSlicer"
BAMBU_TAG = "v02.08.02.61"
BAMBU_APPIMAGE = "BambuStudio_ubuntu24.04-v02.08.02.61-20260820225108.AppImage"
BAMBU_URL = f"https://github.com/bambulab/BambuStudio/releases/download/{BAMBU_TAG}/{BAMBU_APPIMAGE}"
MAX_CONTAINERS = 16
SCALEDOWN_WINDOW_SECS = 180
LOCKBOX_BIN = Path.home() / ".local/bin/lockbox"

app = modal.App(APP_NAME)

slicer_image = (
    modal.Image.from_registry("ubuntu:24.04", add_python="3.12")
    .env({"DEBIAN_FRONTEND": "noninteractive", "APPIMAGE_EXTRACT_AND_RUN": "1"})
    .apt_install(
        "ca-certificates",
        "curl",
        "xvfb",
        "xauth",
        "libgl1",
        "libglu1-mesa",
        "libegl1",
        "libgtk-3-0t64",
        "libwebkit2gtk-4.1-0",
        "libglib2.0-0t64",
        "libx11-6",
        "libxext6",
        "libxrender1",
        "libxkbcommon0",
        "libdbus-1-3",
        "libcurl4t64",
        "libgstreamer1.0-0",
        "libgstreamer-plugins-base1.0-0",
        "libsecret-1-0",
        "libfuse2t64",
        "libgomp1",
        "libstdc++6",
        "fonts-dejavu-core",
    )
    .run_commands(
        f"curl -fsSL -o /tmp/bambu.AppImage '{BAMBU_URL}' "
        "&& chmod +x /tmp/bambu.AppImage "
        "&& cd /opt && /tmp/bambu.AppImage --appimage-extract "
        "&& mv /opt/squashfs-root /opt/bambustudio "
        "&& rm -f /tmp/bambu.AppImage "
        "&& ls -la /opt/bambustudio/bin/bambu-studio /opt/bambustudio/AppRun"
    )
)


def _ensure_lockbox_env() -> None:
    if os.environ.get("MODAL_TOKEN_ID") and os.environ.get("MODAL_TOKEN_SECRET"):
        return
    if not LOCKBOX_BIN.is_file():
        return
    for env_key, box_name in (
        ("MODAL_TOKEN_ID", "modal-token-id"),
        ("MODAL_TOKEN_SECRET", "modal"),
    ):
        if os.environ.get(env_key):
            continue
        res = subprocess.run(
            [str(LOCKBOX_BIN), "get", box_name],
            capture_output=True,
            text=True,
            check=False,
        )
        if res.returncode == 0 and res.stdout.strip():
            os.environ[env_key] = res.stdout.strip()


@app.cls(
    image=slicer_image,
    cpu=8.0,
    memory=8192,
    timeout=900,
    scaledown_window=SCALEDOWN_WINDOW_SECS,
    max_containers=MAX_CONTAINERS,
    enable_memory_snapshot=True,
)
class BambuSlicer:
    @modal.enter(snap=True)
    def warmup(self) -> None:
        # Touch binary and profiles into OS page cache before snapshotting.
        self._apprun = "/opt/bambustudio/AppRun"
        if not os.path.exists(self._apprun):
            raise RuntimeError(f"Missing Bambu Studio AppRun at {self._apprun}")

    @modal.method()
    def slice_project(
        self,
        project_zlib: bytes,
        project_name: str,
        export_name: str,
        single_thread: bool = False,
    ) -> dict[str, Any]:
        t0 = time.monotonic()
        work = Path(tempfile.mkdtemp(prefix="hsm-slice-"))
        try:
            in_dir = work / "in"
            out_dir = work / "out"
            in_dir.mkdir()
            out_dir.mkdir()
            project_path = in_dir / project_name
            project_path.write_bytes(zlib.decompress(project_zlib))

            env = os.environ.copy()
            env["HOME"] = str(work / "home")
            env["XDG_CONFIG_HOME"] = str(work / "config")
            env["XDG_CACHE_HOME"] = str(work / "cache")
            Path(env["HOME"]).mkdir(exist_ok=True)
            Path(env["XDG_CONFIG_HOME"]).mkdir(exist_ok=True)
            Path(env["XDG_CACHE_HOME"]).mkdir(exist_ok=True)
            if single_thread:
                env["OMP_NUM_THREADS"] = "1"
                env["OPENBLAS_NUM_THREADS"] = "1"

            cmd = [
                "xvfb-run",
                "-a",
                "-s",
                "-screen 0 1280x1024x24",
                self._apprun,
                "--slice",
                "0",
                "--arrange",
                "0",
                "--orient",
                "0",
                "--outputdir",
                str(out_dir),
                "--export-3mf",
                export_name,
                str(project_path),
            ]
            proc = subprocess.run(
                cmd,
                cwd=str(out_dir),
                env=env,
                capture_output=True,
                check=False,
            )
            log_bytes = proc.stdout + proc.stderr
            files: dict[str, bytes] = {}
            for p in sorted(out_dir.iterdir()):
                if not p.is_file():
                    continue
                if p.name == export_name or p.name.endswith((".gcode.3mf", ".gcode", ".json")):
                    files[p.name] = zlib.compress(p.read_bytes(), level=1)

            return {
                "returncode": proc.returncode,
                "elapsed": round(time.monotonic() - t0, 3),
                "log_zlib": zlib.compress(log_bytes, level=3),
                "files": files,
                "version": BAMBU_TAG,
            }
        finally:
            shutil.rmtree(work, ignore_errors=True)


def _write_result(res: dict[str, Any], out_dir: Path) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    log_bytes = zlib.decompress(res["log_zlib"])
    (out_dir / "bambu-cli.log").write_bytes(log_bytes)
    for name, payload_z in res["files"].items():
        (out_dir / name).write_bytes(zlib.decompress(payload_z))


def cmd_deploy() -> int:
    _ensure_lockbox_env()
    modal_bin = Path(sys.executable).with_name("modal")
    return subprocess.run([str(modal_bin), "deploy", str(Path(__file__).resolve())], check=False).returncode


def _prepare_cli_project_bytes(project: Path) -> bytes:
    """Strip known macOS petgf-cooling post_process hook (matching slice::cli_project) before CLI slicing."""
    raw = project.read_bytes()
    try:
        with zipfile.ZipFile(io.BytesIO(raw), "r") as zin:
            if "Metadata/project_settings.config" not in zin.namelist():
                return raw
            cfg = json.loads(zin.read("Metadata/project_settings.config"))
            scripts = [s for s in (cfg.get("post_process") or []) if s]
            if not scripts:
                return raw
            if not all(s.endswith("/petgf-cooling") or "/cadlib/petgf_cooling.py" in s for s in scripts):
                return raw
            cfg["post_process"] = []
            new_cfg = json.dumps(cfg, indent=4).encode("utf-8")
            out = io.BytesIO()
            with zipfile.ZipFile(out, "w") as zout:
                for info in zin.infolist():
                    data = new_cfg if info.filename == "Metadata/project_settings.config" else zin.read(info.filename)
                    zout.writestr(info, data)
            return out.getvalue()
    except Exception:
        return raw


def cmd_slice(project: Path, out_dir: Path, export_name: str | None, single_thread: bool) -> int:
    _ensure_lockbox_env()
    t0 = time.monotonic()
    project = project.resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    export = export_name or f"{project.stem}.gcode.3mf"
    payload = zlib.compress(_prepare_cli_project_bytes(project), level=1)

    slicer = modal.Cls.from_name(APP_NAME, CLASS_NAME)()
    res = slicer.slice_project.remote(payload, project.name, export, single_thread)
    _write_result(res, out_dir)
    wall = time.monotonic() - t0
    print(
        f"[modal-slicer] {project.name} -> rc={res['returncode']} "
        f"({res['elapsed']:.2f}s cloud / {wall:.2f}s wall, {len(res['files'])} files)",
        flush=True,
    )
    return int(res["returncode"])


def cmd_batch(specs: list[str], single_thread: bool) -> int:
    _ensure_lockbox_env()
    t0 = time.monotonic()
    jobs: list[tuple[Path, Path, str, bytes]] = []
    for spec in specs:
        parts = spec.split(":")
        if len(parts) < 2 or len(parts) > 3:
            raise ValueError(f"Expected PROJECT.3mf:OUT_DIR[:EXPORT.gcode.3mf], got {spec!r}")
        proj = Path(parts[0]).resolve()
        out_dir = Path(parts[1]).resolve()
        export = parts[2] if len(parts) == 3 and parts[2] else f"{proj.stem}.gcode.3mf"
        jobs.append((proj, out_dir, export, zlib.compress(_prepare_cli_project_bytes(proj), level=1)))

    slicer = modal.Cls.from_name(APP_NAME, CLASS_NAME)()
    results_iter = slicer.slice_project.map(
        [j[3] for j in jobs],
        [j[0].name for j in jobs],
        [j[2] for j in jobs],
        [single_thread] * len(jobs),
    )
    worst_rc = 0
    for idx, res in enumerate(results_iter):
        proj, out_dir, export, _ = jobs[idx]
        _write_result(res, out_dir)
        rc = int(res["returncode"])
        if rc != 0:
            worst_rc = rc
        print(
            f"[modal-slicer] [{idx + 1}/{len(jobs)}] {proj.name} -> rc={rc} "
            f"({res['elapsed']:.2f}s cloud, {len(res['files'])} files)",
            flush=True,
        )
    print(
        f"[modal-slicer] Batch of {len(jobs)} finished in {time.monotonic() - t0:.2f}s wall",
        flush=True,
    )
    return worst_rc


def main() -> int:
    ap = argparse.ArgumentParser(description="Modal cloud Bambu Studio v02.08.02.61 slicer")
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("deploy")

    p_slice = sub.add_parser("slice")
    p_slice.add_argument("project", type=Path)
    p_slice.add_argument("--output-dir", type=Path, required=True)
    p_slice.add_argument("--export-3mf", default=None)
    p_slice.add_argument("--single-thread", action="store_true")

    p_batch = sub.add_parser("batch")
    p_batch.add_argument("specs", nargs="+", help="PROJECT.3mf:OUT_DIR[:EXPORT.gcode.3mf]")
    p_batch.add_argument("--single-thread", action="store_true")

    args = ap.parse_args()
    if args.cmd == "deploy":
        return cmd_deploy()
    if args.cmd == "slice":
        return cmd_slice(args.project, args.output_dir, args.export_3mf, args.single_thread)
    if args.cmd == "batch":
        return cmd_batch(args.specs, args.single_thread)
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
