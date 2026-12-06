"""Run native Blender 5.1.2 Cycles scene descriptors on Modal NVIDIA L40S GPUs with parallel chunk fan-out."""
from __future__ import annotations

import argparse
import copy
import json
import os
import subprocess
import sys
import tempfile
import time
import zlib
from pathlib import Path
from typing import Any

import modal

APP_NAME = "hsm-blender"
CLASS_NAME = "BlenderRenderer"
BLENDER_VERSION = "5.1.2"
DEFAULT_GPU = os.environ.get("HSM_MODAL_GPU", "L40S")
SCALEDOWN_WINDOW_SECS = 180
MAX_CONTAINERS = 16
LOCKBOX_BIN = Path.home() / ".local/bin/lockbox"
ADAPTER_LOCAL = Path(__file__).resolve().with_name("blender_adapter.py")

app = modal.App(APP_NAME)

blender_image = (
    modal.Image.debian_slim(python_version="3.13")
    .apt_install(
        "libxrender1",
        "libxi6",
        "libx11-6",
        "libxfixes3",
        "libsm6",
        "libgl1",
        "libxkbcommon0",
        "libxxf86vm1",
        "libxcursor1",
        "libxinerama1",
        "libxrandr2",
        "libglu1-mesa",
        "libgomp1",
        "fontconfig",
    )
    .uv_pip_install(f"bpy=={BLENDER_VERSION}")
    .add_local_file(ADAPTER_LOCAL, remote_path="/opt/hsm/blender_adapter.py")
)


def pack_scene_bundle(scene_path: Path) -> dict[str, Any]:
    """Bundle a `.scene.json` descriptor with its `.bin` buffer, textures, and fonts for remote rendering."""
    scene_path = scene_path.resolve()
    raw_spec = json.loads(scene_path.read_text(encoding="utf-8"))
    spec = copy.deepcopy(raw_spec)
    files: dict[str, bytes] = {}
    bundled_paths: dict[str, str] = {}

    def stage_input(local_path_str: str, prefix: str) -> str:
        resolved = str(Path(local_path_str).resolve())
        if resolved in bundled_paths:
            return bundled_paths[resolved]
        src = Path(resolved)
        if not src.is_file():
            raise FileNotFoundError(f"Scene asset not found: {src}")
        rel = f"{prefix}/{len(bundled_paths):03d}_{src.name}"
        files[rel] = zlib.compress(src.read_bytes(), level=1)
        bundled_paths[resolved] = rel
        return rel

    spec["buffer"] = stage_input(spec["buffer"], "inputs")

    for material in spec.get("materials", []):
        if material.get("texture"):
            material["texture"] = stage_input(material["texture"], "inputs")

    for obj in spec.get("objects", []):
        geom = obj.get("geometry") or {}
        if geom.get("kind") == "text" and geom.get("font"):
            geom["font"] = stage_input(geom["font"], "inputs")

    frame_destinations: list[str] = []
    for index, frame in enumerate(spec.get("frames", [])):
        dest = str(Path(frame["file"]).resolve())
        frame_destinations.append(dest)
        frame["file"] = f"outputs/frame_{index:05d}.png"

    save_destination = str(Path(spec["save"]).resolve()) if spec.get("save") else None
    if save_destination:
        spec["save"] = "outputs/scene.blend"

    return {
        "label": scene_path.name,
        "remote_payload": {
            "label": scene_path.name,
            "spec_zlib": zlib.compress(json.dumps(spec).encode("utf-8"), level=1),
            "files_zlib": files,
        },
        "frame_destinations": frame_destinations,
        "save_destination": save_destination,
    }


def materialize_bundle_result(bundle: dict[str, Any], result: dict[str, Any]) -> list[Path]:
    """Write returned PNG frames (and optional `.blend`) atomically to their requested local paths."""
    written: list[Path] = []
    frame_bytes = result["frames"]
    destinations = bundle["frame_destinations"]
    if len(frame_bytes) != len(destinations):
        raise RuntimeError(
            f"Modal returned {len(frame_bytes)} frame(s) for {bundle['label']}, expected {len(destinations)}"
        )

    def write_atomic(dest_str: str, data: bytes) -> Path:
        dest = Path(dest_str)
        dest.parent.mkdir(parents=True, exist_ok=True)
        fd, tmp_name = tempfile.mkstemp(prefix=f".{dest.name}.", dir=str(dest.parent))
        try:
            os.fchmod(fd, 0o644)
            with os.fdopen(fd, "wb") as fh:
                fh.write(data)
            os.replace(tmp_name, dest)
        except Exception:
            try:
                os.unlink(tmp_name)
            except OSError:
                pass
            raise
        return dest

    for dest_str, data in zip(destinations, frame_bytes):
        written.append(write_atomic(dest_str, data))

    if bundle.get("save_destination") and result.get("blend") is not None:
        written.append(write_atomic(bundle["save_destination"], result["blend"]))

    return written


@app.cls(
    image=blender_image,
    gpu=DEFAULT_GPU,
    scaledown_window=SCALEDOWN_WINDOW_SECS,
    enable_memory_snapshot=True,
    experimental_options={"enable_gpu_snapshot": True},
    timeout=900,
    max_containers=MAX_CONTAINERS,
)
class BlenderRenderer:
    @modal.enter(snap=True)
    def warmup(self) -> None:
        if "/opt/hsm" not in sys.path:
            sys.path.insert(0, "/opt/hsm")
        import bpy
        import blender_adapter

        bpy.ops.wm.read_factory_settings(use_empty=True)
        scene = bpy.context.scene
        scene.render.engine = "CYCLES"
        backend = blender_adapter.configure_cycles_device(scene)
        if backend not in ("OPTIX", "CUDA"):
            raise RuntimeError(f"Expected NVIDIA GPU Cycles backend on Modal, got {backend}")

        # Trigger one tiny Cycles + OpenImageDenoise pass before snapshotting so OptiX kernels are precompiled.
        mesh = bpy.data.meshes.new("warmup")
        mesh.from_pydata([(0.0, 0.0, 0.0), (1.0, 0.0, 0.0), (0.0, 1.0, 0.0)], [], [(0, 1, 2)])
        obj = bpy.data.objects.new("warmup", mesh)
        scene.collection.objects.link(obj)
        cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
        cam.location = (0.3, 0.3, 2.0)
        scene.collection.objects.link(cam)
        scene.camera = cam
        scene.cycles.samples = 1
        scene.cycles.use_denoising = True
        scene.render.resolution_x = 16
        scene.render.resolution_y = 16
        scene.render.filepath = "/tmp/hsm_warmup.png"
        bpy.ops.render.render(write_still=True)
        try:
            os.unlink("/tmp/hsm_warmup.png")
        except OSError:
            pass
        self.backend = backend

    @modal.method()
    def render_bundle(self, payload: dict[str, Any]) -> dict[str, Any]:
        if "/opt/hsm" not in sys.path:
            sys.path.insert(0, "/opt/hsm")
        import blender_adapter

        t0 = time.monotonic()
        with tempfile.TemporaryDirectory(prefix="hsm-render-") as work:
            root = Path(work)
            for rel, compressed in payload["files_zlib"].items():
                dst = root / rel
                dst.parent.mkdir(parents=True, exist_ok=True)
                dst.write_bytes(zlib.decompress(compressed))

            spec = json.loads(zlib.decompress(payload["spec_zlib"]).decode("utf-8"))
            spec["buffer"] = str(root / spec["buffer"])
            for material in spec.get("materials", []):
                if material.get("texture"):
                    material["texture"] = str(root / material["texture"])
            for obj in spec.get("objects", []):
                geom = obj.get("geometry") or {}
                if geom.get("kind") == "text" and geom.get("font"):
                    geom["font"] = str(root / geom["font"])

            out_dir = root / "outputs"
            out_dir.mkdir(parents=True, exist_ok=True)
            frame_paths: list[Path] = []
            for frame in spec.get("frames", []):
                out_path = root / frame["file"]
                out_path.parent.mkdir(parents=True, exist_ok=True)
                frame["file"] = str(out_path)
                frame_paths.append(out_path)

            blend_path: Path | None = None
            if spec.get("save"):
                blend_path = root / spec["save"]
                blend_path.parent.mkdir(parents=True, exist_ok=True)
                spec["save"] = str(blend_path)

            spec_path = root / "scene.json"
            spec_path.write_text(json.dumps(spec), encoding="utf-8")

            backend = blender_adapter.apply(str(spec_path))
            if backend not in ("OPTIX", "CUDA"):
                raise RuntimeError(f"Expected NVIDIA GPU Cycles backend on Modal, got {backend}")

            frames = [p.read_bytes() for p in frame_paths]
            blend = blend_path.read_bytes() if blend_path and blend_path.is_file() else None

        elapsed = time.monotonic() - t0
        return {
            "label": payload["label"],
            "backend": backend,
            "frames": frames,
            "blend": blend,
            "render_seconds": round(elapsed, 3),
            "frame_count": len(frames),
        }


def ensure_modal_auth_env() -> dict[str, str]:
    """Populate MODAL_TOKEN_ID and MODAL_TOKEN_SECRET from env or lockbox without printing values."""
    env = dict(os.environ)
    if not env.get("MODAL_TOKEN_ID") and LOCKBOX_BIN.is_file():
        res = subprocess.run([str(LOCKBOX_BIN), "get", "modal-token-id"], capture_output=True, text=True)
        if res.returncode == 0 and res.stdout.strip():
            env["MODAL_TOKEN_ID"] = res.stdout.strip()
    if not env.get("MODAL_TOKEN_SECRET") and LOCKBOX_BIN.is_file():
        res = subprocess.run([str(LOCKBOX_BIN), "get", "modal"], capture_output=True, text=True)
        if res.returncode == 0 and res.stdout.strip():
            env["MODAL_TOKEN_SECRET"] = res.stdout.strip()
    if not env.get("MODAL_TOKEN_ID") or not env.get("MODAL_TOKEN_SECRET"):
        raise RuntimeError(
            "Modal credentials missing; set MODAL_TOKEN_ID/MODAL_TOKEN_SECRET or store "
            "'modal-token-id' and 'modal' in lockbox"
        )
    os.environ["MODAL_TOKEN_ID"] = env["MODAL_TOKEN_ID"]
    os.environ["MODAL_TOKEN_SECRET"] = env["MODAL_TOKEN_SECRET"]
    return env


def run_render(scene_paths: list[Path], gpu: str | None) -> None:
    ensure_modal_auth_env()
    t_total = time.monotonic()
    bundles = [pack_scene_bundle(p) for p in scene_paths]
    payloads = [b["remote_payload"] for b in bundles]
    total_kb = sum(
        len(p["spec_zlib"]) + sum(len(v) for v in p["files_zlib"].values())
        for p in payloads
    ) / 1024.0
    total_frames = sum(len(b["frame_destinations"]) for b in bundles)

    cls = modal.Cls.from_name(APP_NAME, CLASS_NAME)
    if gpu and gpu != DEFAULT_GPU:
        cls = cls.with_options(gpu=gpu)
    renderer = cls()

    print(
        f"[modal] dispatching {len(bundles)} scene(s), {total_frames} frame(s), "
        f"{total_kb:.0f} KB compressed to {gpu or DEFAULT_GPU}",
        file=sys.stderr,
        flush=True,
    )

    if len(bundles) == 1:
        res = renderer.render_bundle.remote(payloads[0])
        written = materialize_bundle_result(bundles[0], res)
        wall = time.monotonic() - t_total
        print(
            f"[modal] {res['label']}: {res['frame_count']} frame(s) in {res['render_seconds']:.2f}s GPU "
            f"({wall:.2f}s wall, {res['backend']}) -> {len(written)} file(s)",
            file=sys.stderr,
            flush=True,
        )
    else:
        for index, res in enumerate(renderer.render_bundle.map(payloads)):
            materialize_bundle_result(bundles[index], res)
            print(
                f"[modal] {res['label']}: {res['frame_count']} frame(s) in {res['render_seconds']:.2f}s GPU ({res['backend']})",
                file=sys.stderr,
                flush=True,
            )
        wall = time.monotonic() - t_total
        print(
            f"[modal] completed {len(bundles)} scene(s), {total_frames} frame(s) in {wall:.2f}s wall",
            file=sys.stderr,
            flush=True,
        )


def run_deploy() -> None:
    env = ensure_modal_auth_env()
    modal_cli = Path(sys.executable).with_name("modal")
    cmd = [str(modal_cli) if modal_cli.is_file() else "modal", "deploy", str(Path(__file__).resolve())]
    subprocess.run(cmd, env=env, check=True)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)

    p_render = sub.add_parser("render", help="Render one or more .scene.json bundles on Modal GPUs.")
    p_render.add_argument("--gpu", default=None, help=f"Override Modal GPU type (default: {DEFAULT_GPU}).")
    p_render.add_argument("scenes", nargs="+", type=Path, help="Paths to .scene.json descriptors.")

    sub.add_parser("deploy", help="Deploy or update the Modal hsm-blender GPU app.")

    args = parser.parse_args(argv)
    if args.command == "deploy":
        run_deploy()
    else:
        run_render(args.scenes, args.gpu)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
