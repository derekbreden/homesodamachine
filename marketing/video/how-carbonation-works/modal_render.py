#!/usr/bin/env python3
"""
Parallel cloud WebGL Chromium + FFmpeg renderer on Modal for
"How Carbonation Works" (homesodamachine/marketing/video/how-carbonation-works).

Fans out all 10 Three.js WebGL scenes (3,061 frames) across parallel Modal
containers, encodes every segment directly to broadcast bt709 H.264 High@L4.1
(CRF 16, timescale=30000), and stream-copies locally with audio/mix-master.wav.

Usage:
  modal-python marketing/video/how-carbonation-works/modal_render.py deploy
  modal-python marketing/video/how-carbonation-works/modal_render.py stills [--times ...]
  modal-python marketing/video/how-carbonation-works/modal_render.py render [--fresh] [--shots hook,reveal]
"""
from __future__ import annotations

import argparse
import functools
import gzip
import hashlib
import http.server
import io
import json
import os
import shutil
import socketserver
import subprocess
import sys
import tarfile
import tempfile
import threading
import time
import urllib.request
from pathlib import Path
from typing import Any

import modal

APP_NAME = "hsm-explainer-render"
CLASS_NAME = "ExplainerRenderer"
VOLUME_NAME = "hsm-explainer-assets"
ENCODER_TAG = "modal_bt709_v2"
MAX_CONTAINERS = 10
SCALEDOWN_WINDOW_SECS = 180
DEFAULT_GPU = os.environ.get("HSM_EXPLAINER_GPU", "L4")
LOCKBOX_BIN = Path.home() / ".local/bin/lockbox"

HERE = Path(__file__).resolve().parent
OUT = HERE / "out"
AUDIO = HERE / "audio"

CAD_GZ_NAMES = (
    "enclosure-cad",
    "cold-core-cad",
    "faucet-cad",
    "carbonator-hardware-full",
    "carbonator-hardware-section",
    "magnetic-float-cad",
)
UNCOMPRESSED_CAD_FILES = {f"{name}.json" for name in CAD_GZ_NAMES}

DEFAULT_STILL_TIMES = (
    "4.2,11.3,14.7,18.4,19.9,20.2,24.0,29.7,36.7,41.5,47.2,56.8,"
    "62.5,65.1,68.2,69.8,73.9,77.8,85.0,87.5,90.0,98.5"
)

app = modal.App(APP_NAME)
assets_vol = modal.Volume.from_name(VOLUME_NAME, create_if_missing=True)

render_image = (
    modal.Image.from_registry(
        "nvidia/cuda:12.4.1-runtime-ubuntu22.04",
        add_python="3.13",
    )
    .env({"DEBIAN_FRONTEND": "noninteractive", "NVIDIA_DRIVER_CAPABILITIES": "all"})
    .apt_install(
        "ffmpeg",
        "libatomic1",
        "libegl1",
        "libgl1",
        "libgles2",
        "libvulkan1",
        "mesa-vulkan-drivers",
        "vulkan-tools",
    )
    .uv_pip_install("playwright")
    .run_commands("playwright install --with-deps chromium")
)


class _QuietHandler(http.server.SimpleHTTPRequestHandler):
    def log_message(self, fmt: str, *args: Any) -> None:
        return

    def do_GET(self) -> None:
        if self.path == "/favicon.ico":
            self.send_response(204)
            self.end_headers()
            return
        super().do_GET()

    def end_headers(self) -> None:
        self.send_header("Cache-Control", "no-store")
        super().end_headers()


class _ThreadedServer(socketserver.ThreadingMixIn, http.server.HTTPServer):
    daemon_threads = True
    allow_reuse_address = True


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


def _ensure_three_vendor() -> Path:
    vendor = OUT / "vendor" / "three.min.js"
    if not vendor.is_file():
        vendor.parent.mkdir(parents=True, exist_ok=True)
        url = "https://cdn.jsdelivr.net/npm/three@0.160.1/build/three.min.js"
        with urllib.request.urlopen(url, timeout=60) as resp:
            if resp.status != 200:
                raise RuntimeError(f"Three.js download failed: {resp.status}")
            vendor.write_bytes(resp.read())
    return vendor


def _collect_bundle_files() -> list[tuple[Path, str]]:
    _ensure_three_vendor()
    entries: list[tuple[Path, str]] = []
    single_rels = [
        "studio.html",
        "scene.js",
        "carbonator.js",
        "audio/timing.json",
        "audio/captions-edited.json",
        "out/vendor/three.min.js",
    ]
    for rel in single_rels:
        p = HERE / rel
        if not p.is_file():
            raise FileNotFoundError(f"Missing explainer render input: {p}")
        entries.append((p, rel))

    assets_dir = HERE / "assets"
    for p in sorted(assets_dir.iterdir()):
        if not p.is_file() or p.name.startswith("."):
            continue
        # Ship only the .json.gz CAD bundles (~7.5 MB vs 35 MB uncompressed) and unpack in container.
        if p.name in UNCOMPRESSED_CAD_FILES and (assets_dir / f"{p.name}.gz").is_file():
            continue
        entries.append((p, f"assets/{p.name}"))
    return entries


def compute_bundle_signature(entries: list[tuple[Path, str]]) -> str:
    h = hashlib.sha256()
    h.update(ENCODER_TAG.encode("utf-8"))
    for abs_path, arcname in entries:
        h.update(arcname.encode("utf-8"))
        h.update(b"\0")
        h.update(abs_path.read_bytes())
        h.update(b"\0")
    return h.hexdigest()[:16]


def ensure_bundle_uploaded(entries: list[tuple[Path, str]], sig: str) -> str:
    vol = modal.Volume.from_name(VOLUME_NAME, create_if_missing=True)
    remote_rel = f"bundles/{sig}.tar"
    try:
        existing = {e.path.lstrip("/") for e in vol.listdir("bundles")}
    except Exception:
        existing = set()
    if remote_rel in existing:
        print(f"[modal] Reusing cached asset bundle {sig} on volume {VOLUME_NAME}", flush=True)
        return f"/assets/{remote_rel}"

    t0 = time.monotonic()
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode="w") as tf:
        for abs_path, arcname in entries:
            tf.add(abs_path, arcname=arcname)
    tar_bytes = buf.getvalue()
    with tempfile.NamedTemporaryFile(suffix=".tar", delete=False) as tmp:
        tmp.write(tar_bytes)
        tmp_path = tmp.name
    try:
        with vol.batch_upload(force=True) as batch:
            batch.put_file(tmp_path, remote_rel)
    finally:
        os.unlink(tmp_path)
    print(
        f"[modal] Uploaded asset bundle {sig} ({len(tar_bytes) / 1e6:.2f} MB) "
        f"in {time.monotonic() - t0:.2f}s",
        flush=True,
    )
    return f"/assets/{remote_rel}"


@app.cls(
    image=render_image,
    gpu=DEFAULT_GPU,
    cpu=4.0,
    memory=8192,
    timeout=900,
    scaledown_window=SCALEDOWN_WINDOW_SECS,
    max_containers=MAX_CONTAINERS,
    volumes={"/assets": assets_vol},
)
class ExplainerRenderer:
    @modal.enter()
    def startup(self) -> None:
        from playwright.sync_api import sync_playwright

        self._pw = sync_playwright().start()
        self._browser = None
        self._gl_backend = "unknown"
        self._loaded_sig: str | None = None
        self._work_dir: Path | None = None
        self._server: _ThreadedServer | None = None
        self._server_thread: threading.Thread | None = None
        self._page = None
        self._errors: list[str] = []

        # Prefer NVIDIA hardware WebGL via OpenGL/EGL (avoids Chromium Skia Vulkan's
        # headless SVG <path> drop bug while keeping Three.js WebGL 100% on the L4 GPU).
        launch_profiles = [
            (
                "chromium-egl",
                "chromium",
                True,
                [
                    "--enable-webgl",
                    "--ignore-gpu-blocklist",
                    "--use-gl=angle",
                    "--use-angle=gl-egl",
                    "--disable-gpu-sandbox",
                    "--force-color-profile=srgb",
                    "--disable-background-timer-throttling",
                    "--no-sandbox",
                    "--disable-dev-shm-usage",
                ],
            ),
            (
                "chromium-gl",
                "chromium",
                True,
                [
                    "--enable-webgl",
                    "--ignore-gpu-blocklist",
                    "--use-gl=egl",
                    "--disable-gpu-sandbox",
                    "--force-color-profile=srgb",
                    "--disable-background-timer-throttling",
                    "--no-sandbox",
                    "--disable-dev-shm-usage",
                ],
            ),
            (
                "chromium-vulkan-sw2d",
                "chromium",
                True,
                [
                    "--enable-webgl",
                    "--ignore-gpu-blocklist",
                    "--use-gl=angle",
                    "--use-angle=vulkan",
                    "--enable-features=Vulkan",
                    "--disable-gpu-rasterization",
                    "--disable-gpu-compositing",
                    "--disable-gpu-sandbox",
                    "--force-color-profile=srgb",
                    "--disable-background-timer-throttling",
                    "--no-sandbox",
                    "--disable-dev-shm-usage",
                ],
            ),
            (
                "swiftshader",
                None,
                False,
                [
                    "--enable-webgl",
                    "--ignore-gpu-blocklist",
                    "--use-gl=angle",
                    "--use-angle=swiftshader",
                    "--enable-unsafe-swiftshader",
                    "--force-color-profile=srgb",
                    "--disable-background-timer-throttling",
                    "--no-sandbox",
                    "--disable-dev-shm-usage",
                ],
            ),
        ]
        for label, channel, require_hw, launch_args in launch_profiles:
            browser = None
            try:
                kwargs: dict[str, Any] = {"headless": True, "args": launch_args}
                if channel:
                    kwargs["channel"] = channel
                browser = self._pw.chromium.launch(**kwargs)
                probe_page = browser.new_page(viewport={"width": 64, "height": 64})
                gl_info = probe_page.evaluate(
                    """() => {
                        const c = document.createElement('canvas');
                        const gl = c.getContext('webgl2') || c.getContext('webgl');
                        if (!gl) return null;
                        const ext = gl.getExtension('WEBGL_debug_renderer_info');
                        return ext ? gl.getParameter(ext.UNMASKED_RENDERER_WEBGL) : gl.getParameter(gl.RENDERER);
                    }"""
                )
                probe_page.close()
                if gl_info:
                    is_sw = any(k in gl_info.lower() for k in ("swiftshader", "llvmpipe", "software"))
                    if require_hw and is_sw:
                        browser.close()
                        browser = None
                        continue
                    self._browser = browser
                    self._gl_backend = f"{label}: {gl_info}"
                    break
            except Exception:
                pass
            if browser is not None:
                try:
                    browser.close()
                except Exception:
                    pass
        if self._browser is None:
            raise RuntimeError("Failed to launch Playwright Chromium with WebGL")

    @modal.exit()
    def shutdown(self) -> None:
        if self._page is not None:
            try:
                self._page.close()
            except Exception:
                pass
        if self._server is not None:
            try:
                self._server.shutdown()
                self._server.server_close()
            except Exception:
                pass
        if self._browser is not None:
            try:
                self._browser.close()
            except Exception:
                pass
        if self._pw is not None:
            try:
                self._pw.stop()
            except Exception:
                pass
        if self._work_dir and self._work_dir.exists():
            shutil.rmtree(self._work_dir, ignore_errors=True)

    def _ensure_stage_loaded(self, bundle_path: str, sig: str) -> None:
        if self._loaded_sig == sig and self._page is not None:
            return
        assets_vol.reload()
        if self._page is not None:
            self._page.close()
            self._page = None
        if self._server is not None:
            self._server.shutdown()
            self._server.server_close()
            self._server = None
        if self._work_dir and self._work_dir.exists():
            shutil.rmtree(self._work_dir, ignore_errors=True)

        work_dir = Path(tempfile.mkdtemp(prefix="hsm-explainer-"))
        with tarfile.open(bundle_path, mode="r") as tf:
            tf.extractall(work_dir)
        # Decompress the 6 CAD .json.gz bundles once into assets/*.json.
        for name in CAD_GZ_NAMES:
            gz_path = work_dir / "assets" / f"{name}.json.gz"
            json_path = work_dir / "assets" / f"{name}.json"
            if gz_path.is_file() and not json_path.is_file():
                with gzip.open(gz_path, "rb") as src:
                    json_path.write_bytes(src.read())

        handler = functools.partial(_QuietHandler, directory=str(work_dir))
        server = _ThreadedServer(("127.0.0.1", 0), handler)
        port = server.server_address[1]
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()

        page = self._browser.new_page(viewport={"width": 1920, "height": 1080})
        errors: list[str] = []
        page.on("pageerror", lambda e: errors.append(str(e)))
        page.on("console", lambda m: errors.append(m.text) if m.type == "error" else None)
        page.on(
            "response",
            lambda r: errors.append(f"{r.status} {r.url}") if r.status >= 400 else None,
        )
        page.goto(f"http://127.0.0.1:{port}/studio.html", wait_until="networkidle", timeout=90000)
        page.wait_for_function("window.filmReady === true", timeout=90000)
        if errors:
            raise RuntimeError("Stage load errors:\n" + "\n".join(errors))

        self._work_dir = work_dir
        self._server = server
        self._server_thread = thread
        self._page = page
        self._errors = errors
        self._loaded_sig = sig

    def _screenshot(self, frame: int, options: dict[str, Any] | None = None) -> tuple[bytes, Any]:
        assert self._page is not None
        self._errors.clear()
        state = self._page.evaluate(
            "async ({frame, options}) => window.renderFrame(frame, options)",
            {"frame": frame, "options": options or {}},
        )
        if self._errors:
            raise RuntimeError(f"Frame {frame} errors:\n" + "\n".join(self._errors))
        data = self._page.screenshot(type="jpeg", quality=96)
        return data, state

    @modal.method()
    def render_stills(
        self, bundle_path: str, sig: str, times: list[float]
    ) -> dict[str, Any]:
        t0 = time.monotonic()
        self._ensure_stage_loaded(bundle_path, sig)
        assert self._page is not None
        stills: list[dict[str, Any]] = []
        for t in times:
            frame = round(t * 30)
            jpg, state = self._screenshot(frame)
            stills.append(
                {
                    "time": t,
                    "filename": f"{t:05.1f}.jpg",
                    "state": state,
                    "jpeg": jpg,
                }
            )
        # Thumbnail at 49.0s matching render.mjs exactly.
        self._screenshot(round(49.0 * 30), {"captionsVisible": False})
        self._page.evaluate(
            """() => {
                document.getElementById('eyebrow').textContent = 'A look inside';
                document.getElementById('headline').textContent = 'How\\ncarbonation\\nworks.';
                document.getElementById('detail').textContent = 'Inside a home soda machine';
                document.getElementById('type').style.opacity = 1;
                document.getElementById('callouts').innerHTML = '';
            }"""
        )
        thumb = self._page.screenshot(type="jpeg", quality=96)
        return {
            "stills": stills,
            "thumbnail": thumb,
            "gl_backend": self._gl_backend,
            "elapsed": round(time.monotonic() - t0, 2),
        }

    @modal.method()
    def render_scene(
        self, bundle_path: str, sig: str, scene_id: str, start_frame: int, end_frame: int
    ) -> dict[str, Any]:
        t0 = time.monotonic()
        self._ensure_stage_loaded(bundle_path, sig)
        n_frames = end_frame - start_frame
        with tempfile.NamedTemporaryFile(suffix=".mp4", delete=False) as tmp:
            out_mp4 = tmp.name

        ffmpeg_cmd = [
            "ffmpeg",
            "-hide_banner",
            "-loglevel",
            "warning",
            "-y",
            "-f",
            "image2pipe",
            "-framerate",
            "30",
            "-vcodec",
            "mjpeg",
            "-i",
            "pipe:0",
            "-an",
            "-vf",
            "scale=in_range=full:out_range=limited:in_color_matrix=bt601:out_color_matrix=bt709,format=yuv420p",
            "-c:v",
            "libx264",
            "-preset",
            "medium",
            "-crf",
            "16",
            "-profile:v",
            "high",
            "-level:v",
            "4.1",
            "-color_range",
            "tv",
            "-colorspace",
            "bt709",
            "-color_primaries",
            "bt709",
            "-color_trc",
            "bt709",
            "-video_track_timescale",
            "30000",
            "-movflags",
            "+faststart",
            out_mp4,
        ]
        proc = subprocess.Popen(
            ffmpeg_cmd,
            stdin=subprocess.PIPE,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.PIPE,
        )
        assert proc.stdin is not None
        try:
            for frame in range(start_frame, end_frame):
                jpg, _ = self._screenshot(frame)
                proc.stdin.write(jpg)
            proc.stdin.close()
            stderr_out = proc.stderr.read().decode("utf-8", errors="replace") if proc.stderr else ""
            rc = proc.wait()
            if rc != 0:
                raise RuntimeError(f"ffmpeg failed for {scene_id} (rc={rc}):\n{stderr_out}")
            mp4_bytes = Path(out_mp4).read_bytes()
        finally:
            if os.path.exists(out_mp4):
                os.unlink(out_mp4)

        elapsed = round(time.monotonic() - t0, 2)
        return {
            "scene_id": scene_id,
            "start_frame": start_frame,
            "frames": n_frames,
            "mp4": mp4_bytes,
            "gl_backend": self._gl_backend,
            "elapsed": elapsed,
        }


def _mux_master(segment_files: list[Path], signature: str, total_frames: int) -> Path:
    t0 = time.monotonic()
    concat_list = OUT / "concat.txt"
    lines = []
    for p in segment_files:
        escaped = str(p).replace("'", "'\\''")
        lines.append(f"file '{escaped}'")
    concat_list.write_text("\n".join(lines) + "\n", encoding="utf-8")

    picture = OUT / "picture.mp4"
    master = OUT / "how-carbonation-works.mp4"
    subprocess.run(
        [
            "ffmpeg", "-hide_banner", "-loglevel", "warning", "-y",
            "-f", "concat", "-safe", "0", "-i", str(concat_list),
            "-c", "copy", str(picture),
        ],
        check=True,
    )
    subprocess.run(
        [
            "ffmpeg", "-hide_banner", "-loglevel", "warning", "-y",
            "-i", str(picture),
            "-i", str(AUDIO / "mix-master.wav"),
            "-map", "0:v:0", "-map", "1:a:0",
            "-c:v", "copy",
            "-c:a", "aac", "-b:a", "320k", "-ar", "48000",
            "-metadata:s:a:0", "language=eng",
            "-movflags", "+faststart", "-shortest",
            str(master),
        ],
        check=True,
    )
    for ext in ("srt", "vtt"):
        src = AUDIO / f"film.{ext}"
        if src.is_file():
            shutil.copy2(src, OUT / f"how-carbonation-works.{ext}")

    video_sha = hashlib.sha256(master.read_bytes()).hexdigest()
    (OUT / "render-manifest.json").write_text(
        json.dumps(
            {
                "signature": signature,
                "encoder": ENCODER_TAG,
                "backend": f"modal:{APP_NAME}:{DEFAULT_GPU}",
                "width": 1920,
                "height": 1080,
                "fps": 30,
                "frames": total_frames,
                "duration": total_frames / 30.0,
                "videoSha256": video_sha,
            },
            indent=2,
        )
        + "\n",
        encoding="utf-8",
    )
    print(f"[modal] Stream-copy muxed master in {time.monotonic() - t0:.2f}s -> {master}", flush=True)
    return master


def cmd_deploy() -> int:
    _ensure_lockbox_env()
    modal_bin = Path(sys.executable).with_name("modal")
    cmd = [str(modal_bin), "deploy", str(Path(__file__).resolve())]
    return subprocess.run(cmd, check=False).returncode


def cmd_stills(times_str: str) -> int:
    _ensure_lockbox_env()
    t0 = time.monotonic()
    entries = _collect_bundle_files()
    sig = compute_bundle_signature(entries)
    bundle_path = ensure_bundle_uploaded(entries, sig)
    times = [float(x) for x in times_str.split(",") if x.strip()]

    renderer_cls = modal.Cls.from_name(APP_NAME, CLASS_NAME)
    renderer = renderer_cls()
    res = renderer.render_stills.remote(bundle_path, sig, times)

    review_dir = OUT / "review"
    review_dir.mkdir(parents=True, exist_ok=True)
    for row in res["stills"]:
        out_path = review_dir / row["filename"]
        out_path.write_bytes(row["jpeg"])
        info = dict(row["state"]) if isinstance(row["state"], dict) else {"state": row["state"]}
        info["file"] = str(out_path)
        print(json.dumps(info))
    thumb_path = OUT / "thumbnail-1920.jpg"
    thumb_path.write_bytes(res["thumbnail"])
    print(
        f"[modal] Rendered {len(times)} stills + thumbnail in {time.monotonic() - t0:.2f}s wall "
        f"({res['elapsed']:.2f}s cloud, {res['gl_backend']})",
        flush=True,
    )
    return 0


def cmd_render(fresh: bool, shots_str: str) -> int:
    _ensure_lockbox_env()
    t0 = time.monotonic()
    clock = json.loads((AUDIO / "timing.json").read_text(encoding="utf-8"))
    total_frames = int(round(clock["frames"]))
    scenes = clock["scenes"]

    entries = _collect_bundle_files()
    sig = compute_bundle_signature(entries)
    segment_dir = OUT / "segments"
    segment_dir.mkdir(parents=True, exist_ok=True)
    selected = {s.strip() for s in shots_str.split(",") if s.strip()}

    all_files: list[Path] = []
    todo: list[tuple[str, int, int, Path, Path]] = []
    for i, s in enumerate(scenes):
        sid = s["id"]
        start = round(s["start"] * 30)
        end = round(scenes[i + 1]["start"] * 30) if i + 1 < len(scenes) else total_frames
        movie = segment_dir / f"{sid}.mp4"
        manifest = segment_dir / f"{sid}.mp4.json"
        all_files.append(movie)
        if selected and sid not in selected:
            continue
        prior = None
        if manifest.is_file():
            try:
                prior = json.loads(manifest.read_text(encoding="utf-8"))
            except Exception:
                prior = None
        if (
            not fresh
            and movie.is_file()
            and prior
            and prior.get("signature") == sig
            and prior.get("encoder") == ENCODER_TAG
            and prior.get("frames") == end - start
        ):
            print(f"Reuse {sid}: {end - start} frames", flush=True)
            continue
        todo.append((sid, start, end, movie, manifest))

    if todo:
        bundle_path = ensure_bundle_uploaded(entries, sig)
        print(
            f"[modal] Dispatching {len(todo)} scene(s) ({sum(e - s for _, s, e, _, _ in todo)} frames) "
            f"across {APP_NAME} ({DEFAULT_GPU})...",
            flush=True,
        )
        renderer_cls = modal.Cls.from_name(APP_NAME, CLASS_NAME)
        renderer = renderer_cls()
        map_iter = renderer.render_scene.map(
            [bundle_path] * len(todo),
            [sig] * len(todo),
            [row[0] for row in todo],
            [row[1] for row in todo],
            [row[2] for row in todo],
        )
        for idx, res in enumerate(map_iter):
            sid, start, end, movie, manifest = todo[idx]
            movie.write_bytes(res["mp4"])
            manifest.write_text(
                json.dumps(
                    {
                        "signature": sig,
                        "encoder": ENCODER_TAG,
                        "startFrame": start,
                        "frames": end - start,
                        "glBackend": res["gl_backend"],
                        "cloudSeconds": res["elapsed"],
                    },
                    indent=2,
                )
                + "\n",
                encoding="utf-8",
            )
            fps_rate = (end - start) / max(res["elapsed"], 0.01)
            print(
                f"[modal] {sid}: {end - start} frames in {res['elapsed']:.2f}s "
                f"({fps_rate:.1f} fps, {len(res['mp4']) / 1e6:.2f} MB, {res['gl_backend']})",
                flush=True,
            )

    if all(p.is_file() for p in all_files):
        _mux_master(all_files, sig, total_frames)
    print(f"[modal] Total wall time: {time.monotonic() - t0:.2f}s", flush=True)
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description="Modal cloud renderer for How Carbonation Works")
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("deploy")
    p_stills = sub.add_parser("stills")
    p_stills.add_argument("--times", default=DEFAULT_STILL_TIMES)
    p_render = sub.add_parser("render")
    p_render.add_argument("--fresh", action="store_true")
    p_render.add_argument("--shots", default="")
    args = ap.parse_args()

    if args.cmd == "deploy":
        return cmd_deploy()
    if args.cmd == "stills":
        return cmd_stills(args.times)
    if args.cmd == "render":
        return cmd_render(args.fresh, args.shots)
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
