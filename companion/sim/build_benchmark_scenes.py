#!/usr/bin/env python3
"""Build photorealistic dual-camera Blender 5.1.2 Cycles `.scene.json` + `.bin` bundles
for all 20 Home Soda Machine Companion scenarios (S01-S20, 44 total views across 6 parallel chunks).

Uses pure Python + NumPy (run via `video-python`) and dispatches directly to pre-snapshotted
Modal NVIDIA L40S GPUs via `modal-python tools/render/modal_blender.py render` (Route A).
"""

from __future__ import annotations

import argparse
import json
import math
import os
import random
import subprocess
import sys
from pathlib import Path
from typing import Any, Dict, List, Optional, Sequence, Tuple

import numpy as np

REPO_ROOT = Path(__file__).resolve().parents[2]
SIM_DIR = REPO_ROOT / "companion" / "sim"
SCENES_DIR = SIM_DIR / "scenes"
RENDERS_DIR = SIM_DIR / "renders"

# Native 16:9 IMX708 Wide aspect ratio (2304x1296 native -> 960x540 crisp render)
IMG_W = 960
IMG_H = 540
LENS_MM = 14.6  # 102 deg horizontal FOV on Blender 36 mm sensor
APERTURE_FSTOP = 11.0  # f/2.2 on IMX708 (2.75 mm real FL) ~= f/11.7 on 36 mm FF

# Locked camera geometry from ARCHITECTURE.md §2.2, §2.3
# Countertop Mode (Tray ON, Z_tray = 0.035 m, yaw = 0 deg, boom along -Y)
COUNTER_TRAY_Z = 0.035
COUNTER_CAM1_POS = [0.0, -0.096, 0.272]
COUNTER_CAM2_POS = [0.0, -0.042, 0.266]
COUNTER_FWD_XY = [0.0, -1.0, 0.0]

# Sink-Side Mode (Tray OFF, Touch-Flo Frame, Companion on right wing X=+0.200, Y_turret=-0.093)
# Boom points from turret (+0.200, -0.093) to nozzle (+0.022, -0.162) -> u_boom = (-0.9324, -0.3614, 0)
SINK_BOOM_FWD = [-0.9324, -0.3614, 0.0]
SINK_CAM1_POS = [0.0388, -0.1555, 0.272]
SINK_CAM2_POS = [0.0891, -0.1360, 0.266]
TOUCHFLO_OUTLET = [0.0, -0.134, 0.1884]


def srgb_to_linear_channel(c: float) -> float:
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def hex_to_linear(hex_str: str) -> List[float]:
    h = hex_str.lstrip("#")
    r = int(h[0:2], 16) / 255.0
    g = int(h[2:4], 16) / 255.0
    b = int(h[4:6], 16) / 255.0
    return [srgb_to_linear_channel(r), srgb_to_linear_channel(g), srgb_to_linear_channel(b)]


def normalize(v: Sequence[float]) -> np.ndarray:
    arr = np.asarray(v, dtype=np.float64)
    n = float(np.linalg.norm(arr))
    return arr / max(n, 1e-12)


def track_euler(direction: Sequence[float]) -> List[float]:
    """XYZ Euler orientation of a local camera/area light looking down its -Z axis."""
    d = normalize(direction)
    return [float(math.acos(max(-1.0, min(1.0, -d[2])))), 0.0, float(math.atan2(-d[0], d[1]))]


def camera_target(pos: Sequence[float], fwd_xy: Sequence[float], pitch_fwd_deg: float, dist: float = 0.25) -> List[float]:
    """Compute look-at target pitched `pitch_fwd_deg` forward of straight down (-Z)."""
    u = normalize(fwd_xy)
    rad = math.radians(pitch_fwd_deg)
    d = np.array([u[0] * math.sin(rad), u[1] * math.sin(rad), -math.cos(rad)], dtype=np.float64)
    p = np.asarray(pos, dtype=np.float64) + d * dist
    return [float(p[0]), float(p[1]), float(p[2])]


def project_point(pos: Sequence[float], target: Sequence[float], pt: Sequence[float],
                  lens_mm: float = LENS_MM) -> Tuple[float, float, float]:
    """Return normalized image coordinates (u in 0..1 left->right, v in 0..1 top->bottom, depth_m)."""
    p = np.asarray(pos, dtype=np.float64)
    t = np.asarray(target, dtype=np.float64)
    q = np.asarray(pt, dtype=np.float64)
    fwd = normalize(t - p)
    right = normalize(np.cross(fwd, np.array([0.0, 0.0, 1.0])))
    up = np.cross(right, fwd)
    rel = q - p
    z = float(np.dot(rel, fwd))
    if z <= 1e-6:
        return (-1.0, -1.0, z)
    x = float(np.dot(rel, right))
    y = float(np.dot(rel, up))
    sensor_w = 36.0
    sensor_h = sensor_w * (IMG_H / IMG_W)
    u = 0.5 + (x / z) * (lens_mm / sensor_w)
    v = 0.5 - (y / z) * (lens_mm / sensor_h)
    return (u, v, z)


class SceneBuilder:
    """Builds exact `blender_adapter.py`-compatible `.scene.json` + `.bin` descriptors."""

    def __init__(
        self,
        samples: int = 80,
        threshold: float = 0.015,
        max_bounces: int = 14,
        transmission_bounces: int = 12,
        transparent_bounces: int = 12,
        seed: int = 42,
        world_hex: str = "#DCE6F2",
        world_strength: float = 0.30,
        look: str = "AgX - Very High Contrast",
    ) -> None:
        self.binary = bytearray()
        self.settings: Dict[str, Any] = {
            "samples": samples,
            "threshold": threshold,
            "max_bounces": max_bounces,
            "transmission_bounces": transmission_bounces,
            "transparent_bounces": transparent_bounces,
            "seed": seed,
            "transparent": False,
            "look": look,
            "world": hex_to_linear(world_hex),
            "world_strength": world_strength,
        }
        self.materials: List[Dict[str, Any]] = []
        self._mat_map: Dict[str, Dict[str, Any]] = {}
        self.objects: List[Dict[str, Any]] = []
        self._obj_map: Dict[str, Dict[str, Any]] = {}
        self.frames: List[Dict[str, Any]] = []

    def _pack_floats(self, arr: np.ndarray) -> Dict[str, int]:
        a = np.ascontiguousarray(arr, dtype="<f4").ravel()
        assert np.all(np.isfinite(a)), "Non-finite float in mesh buffer"
        offset = len(self.binary)
        self.binary.extend(a.tobytes())
        return {"offset": offset, "count": int(a.size)}

    def _pack_indices(self, arr: np.ndarray) -> Dict[str, int]:
        a = np.ascontiguousarray(arr, dtype="<u4").ravel()
        offset = len(self.binary)
        self.binary.extend(a.tobytes())
        return {"offset": offset, "count": int(a.size)}

    def add_material(
        self,
        name: str,
        base: Sequence[float] | str,
        roughness: float = 0.5,
        metal: float = 0.0,
        transmission: float = 0.0,
        ior: float = 1.45,
        emission: float = 0.0,
        specular: Optional[float] = None,
        anisotropy: Optional[float] = None,
        texture: Optional[str] = None,
    ) -> Dict[str, Any]:
        if name in self._mat_map:
            return self._mat_map[name]
        base_lin = hex_to_linear(base) if isinstance(base, str) else [float(x) for x in base]
        mat: Dict[str, Any] = {
            "name": name,
            "base": base_lin,
            "roughness": float(roughness),
            "metal": float(metal),
            "transmission": float(transmission),
            "ior": float(ior),
            "emission": float(emission),
            "specular": float(specular) if specular is not None else None,
            "anisotropy": float(anisotropy) if anisotropy is not None else None,
            "texture": texture,
            "nodes": [],
            "links": [],
        }
        self.materials.append(mat)
        self._mat_map[name] = mat
        return mat

    @staticmethod
    def mat_node(
        mat: Dict[str, Any],
        node_id: str,
        kind: str,
        inputs: Optional[Dict[str, Any]] = None,
        properties: Optional[Dict[str, Any]] = None,
        ramp: Optional[List[Tuple[float, List[float]]]] = None,
    ) -> None:
        mat["nodes"].append(
            {
                "id": node_id,
                "kind": kind,
                "inputs": dict(inputs or {}),
                "properties": dict(properties or {}),
                "ramp": ramp,
            }
        )

    @staticmethod
    def mat_link(mat: Dict[str, Any], src: str, src_out: str, dst: str, dst_in: str) -> None:
        mat["links"].append({"from": src, "output": src_out, "to": dst, "input": dst_in})

    @classmethod
    def mat_add_grain(cls, mat: Dict[str, Any], scale: float, strength: float, distance: float, prefix: str = "g") -> None:
        cls.mat_node(mat, f"{prefix}_n", "ShaderNodeTexNoise", {"Scale": scale, "Detail": 3.0})
        cls.mat_node(mat, f"{prefix}_b", "ShaderNodeBump", {"Strength": strength, "Distance": distance})
        cls.mat_link(mat, f"{prefix}_n", "Fac", f"{prefix}_b", "Height")
        cls.mat_link(mat, f"{prefix}_b", "Normal", "Principled BSDF", "Normal")

    @classmethod
    def mat_set_scalar_input(cls, mat: Dict[str, Any], node_id: str, target_socket: str, val: float) -> None:
        cls.mat_node(mat, node_id, "ShaderNodeMath", {"0": float(val), "1": 0.0}, {"operation": "ADD"})
        cls.mat_link(mat, node_id, "Value", "Principled BSDF", target_socket)

    @classmethod
    def mat_make_clear_liquid(
        cls,
        mat: Dict[str, Any],
        tint_lin: Sequence[float],
        vol_color: Sequence[float],
        vol_density: float,
        roughness: float = 0.04,
        reflection: float = 0.85,
        ior: float = 1.333,
    ) -> None:
        cls.mat_node(mat, "clear", "ShaderNodeBsdfTransparent", {"Color": [tint_lin[0], tint_lin[1], tint_lin[2], 1.0]})
        cls.mat_node(mat, "gloss", "ShaderNodeBsdfAnisotropic", {"Color": [1.0, 1.0, 1.0, 1.0], "Roughness": roughness})
        cls.mat_node(mat, "fresnel", "ShaderNodeFresnel", {"IOR": ior})
        cls.mat_node(mat, "amount", "ShaderNodeMath", {"1": reflection}, {"operation": "MULTIPLY"})
        cls.mat_node(mat, "mix", "ShaderNodeMixShader", {"0": reflection})
        cls.mat_link(mat, "fresnel", "Fac", "amount", "0")
        cls.mat_link(mat, "amount", "Value", "mix", "0")
        cls.mat_link(mat, "clear", "BSDF", "mix", "1")
        cls.mat_link(mat, "gloss", "BSDF", "mix", "2")
        cls.mat_link(mat, "mix", "Shader", "Material Output", "Surface")
        if vol_density > 0.0:
            cls.mat_node(
                mat,
                "absorption",
                "ShaderNodeVolumeAbsorption",
                {"Color": [vol_color[0], vol_color[1], vol_color[2], 1.0], "Density": vol_density},
            )
            cls.mat_link(mat, "absorption", "Volume", "Material Output", "Volume")

    def add_object(
        self,
        name: str,
        geometry: Dict[str, Any],
        material: Optional[str] = None,
        location: Sequence[float] = (0.0, 0.0, 0.0),
        rotation: Sequence[float] = (0.0, 0.0, 0.0),
        scale: Sequence[float] = (1.0, 1.0, 1.0),
        parent: Optional[str] = None,
        hidden: bool = False,
        transmission: bool = True,
        glossy: bool = True,
        camera: bool = True,
        diffuse: bool = True,
        shadow: bool = True,
        receivers: Optional[List[str]] = None,
        bevel: float = 0.0,
        bevel_segments: int = 3,
        weighted_normals: bool = False,
        difference: Optional[List[str]] = None,
    ) -> Dict[str, Any]:
        assert name not in self._obj_map, f"Duplicate object name: {name}"
        obj: Dict[str, Any] = {
            "name": name,
            "geometry": geometry,
            "location": [float(x) for x in location],
            "rotation": [float(x) for x in rotation],
            "scale": [float(x) for x in scale],
            "material": material,
            "parent": parent,
            "hidden": bool(hidden),
            "transmission": bool(transmission),
            "glossy": bool(glossy),
            "camera": bool(camera),
            "diffuse": bool(diffuse),
            "shadow": bool(shadow),
            "receivers": list(receivers or []),
            "bevel": float(bevel),
            "bevel_segments": int(bevel_segments),
            "normals": bool(weighted_normals),
            "difference": list(difference or []),
        }
        self.objects.append(obj)
        self._obj_map[name] = obj
        return obj

    def add_mesh(
        self,
        name: str,
        vertices: np.ndarray,
        triangles: np.ndarray,
        material: str,
        vertex_normals: Optional[np.ndarray] = None,
        smooth: bool = True,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        v = np.asarray(vertices, dtype=np.float32).reshape(-1, 3)
        t = np.asarray(triangles, dtype=np.uint32).reshape(-1, 3)
        assert len(v) > 0 and len(t) > 0, f"Empty mesh {name}"
        assert int(t.max()) < len(v), f"Index out of bounds in {name}"
        geom: Dict[str, Any] = {
            "kind": "mesh",
            "vertices": self._pack_floats(v),
            "triangles": self._pack_indices(t),
            "smooth": bool(smooth),
        }
        if vertex_normals is not None:
            n = np.asarray(vertex_normals, dtype=np.float32).reshape(-1, 3)
            assert len(n) == len(v), f"Normal count mismatch in {name}"
            geom["normals"] = self._pack_floats(n)
        return self.add_object(name, geom, material=material, **kwargs)

    def add_instance(
        self,
        name: str,
        source: str,
        location: Sequence[float] = (0.0, 0.0, 0.0),
        rotation: Sequence[float] = (0.0, 0.0, 0.0),
        scale: Sequence[float] = (1.0, 1.0, 1.0),
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.add_object(
            name,
            {"kind": "instance", "source": source},
            material=None,
            location=location,
            rotation=rotation,
            scale=scale,
            **kwargs,
        )

    def add_curve(
        self,
        name: str,
        points: Sequence[Sequence[float]],
        radius: float,
        material: str,
        bezier: bool = True,
        closed: bool = False,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        pts = [[float(p[0]), float(p[1]), float(p[2])] for p in points]
        geom = {"kind": "curve", "points": pts, "radius": float(radius), "bezier": bool(bezier), "closed": bool(closed)}
        return self.add_object(name, geom, material=material, **kwargs)

    def add_area_light(
        self,
        name: str,
        at: Sequence[float],
        target: Sequence[float],
        energy: float,
        size: float,
        color: Sequence[float] | str = "#FFFFFF",
        size_y: Optional[float] = None,
        hidden: bool = False,
    ) -> Dict[str, Any]:
        col = hex_to_linear(color) if isinstance(color, str) else [float(x) for x in color]
        geom = {
            "kind": "area",
            "energy": float(energy),
            "size": float(size),
            "size_y": float(size_y) if size_y is not None else None,
            "color": col,
        }
        rot = track_euler(np.asarray(target, dtype=np.float64) - np.asarray(at, dtype=np.float64))
        return self.add_object(
            name,
            geom,
            material=None,
            location=at,
            rotation=rot,
            camera=False,
            hidden=hidden,
        )

    def add_empty(self, name: str, location: Sequence[float] = (0.0, 0.0, 0.0), **kwargs: Any) -> Dict[str, Any]:
        return self.add_object(name, {"kind": "empty"}, material=None, location=location, **kwargs)

    def add_box(
        self,
        name: str,
        size: Sequence[float],
        at: Sequence[float],
        material: str,
        bevel: float = 0.0,
        bevel_segments: int = 3,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        sx, sy, sz = size[0] * 0.5, size[1] * 0.5, size[2] * 0.5
        verts = np.array(
            [
                [-sx, -sy, -sz], [sx, -sy, -sz], [sx, sy, -sz], [-sx, sy, -sz],
                [-sx, -sy, sz], [sx, -sy, sz], [sx, sy, sz], [-sx, sy, sz],
            ],
            dtype=np.float32,
        )
        quads = [
            (0, 3, 2, 1), (4, 5, 6, 7),
            (0, 1, 5, 4), (1, 2, 6, 5),
            (2, 3, 7, 6), (3, 0, 4, 7),
        ]
        tris = []
        for a, b, c, d in quads:
            tris.append([a, b, c])
            tris.append([a, c, d])
        return self.add_mesh(
            name,
            verts,
            np.array(tris, dtype=np.uint32),
            material=material,
            smooth=False,
            location=at,
            bevel=bevel,
            bevel_segments=bevel_segments,
            weighted_normals=(bevel > 0.0),
            **kwargs,
        )

    def add_lathe(
        self,
        name: str,
        profile: Sequence[Tuple[float, float]],
        material: str,
        at: Sequence[float] = (0.0, 0.0, 0.0),
        sides: int = 80,
        split: bool = True,
        spout_fn: Optional[Any] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        angles = np.linspace(0.0, 2.0 * math.pi, sides, endpoint=False)
        ca = np.cos(angles)
        sa = np.sin(angles)

        if split and spout_fn is None:
            verts_list = []
            norms_list = []
            tris_list = []
            seg_idx = 0
            for (r0, z0), (r1, z1) in zip(profile[:-1], profile[1:]):
                length = math.hypot(r1 - r0, z1 - z0)
                if length < 1e-9:
                    continue
                nr = (z1 - z0) / length
                nz = -(r1 - r0) / length
                for r, z in ((r0, z0), (r1, z1)):
                    ring_v = np.column_stack([r * ca, r * sa, np.full(sides, z)])
                    ring_n = np.column_stack([nr * ca, nr * sa, np.full(sides, nz)])
                    verts_list.append(ring_v)
                    norms_list.append(ring_n)
                base = seg_idx * sides * 2
                i = np.arange(sides, dtype=np.uint32)
                inext = (i + 1) % sides
                t1 = np.column_stack([base + i, base + inext, base + sides + inext])
                t2 = np.column_stack([base + i, base + sides + inext, base + sides + i])
                tris_list.append(t1)
                tris_list.append(t2)
                seg_idx += 1
            verts = np.vstack(verts_list)
            norms = np.vstack(norms_list)
            tris = np.vstack(tris_list)
            return self.add_mesh(name, verts, tris, material=material, vertex_normals=norms, smooth=True, location=at, **kwargs)

        # Continuous smooth lathe (supports optional angular spout deformation)
        verts_list = []
        for r, z in profile:
            if spout_fn is not None:
                rr = np.array([spout_fn(r, z, a) for a in angles])
            else:
                rr = np.full(sides, r)
            verts_list.append(np.column_stack([rr * ca, rr * sa, np.full(sides, z)]))
        verts = np.vstack(verts_list)
        tris_list = []
        i = np.arange(sides, dtype=np.uint32)
        inext = (i + 1) % sides
        for j in range(len(profile) - 1):
            b0 = j * sides
            b1 = (j + 1) * sides
            tris_list.append(np.column_stack([b0 + i, b0 + inext, b1 + inext]))
            tris_list.append(np.column_stack([b0 + i, b1 + inext, b1 + i]))
        tris = np.vstack(tris_list)
        return self.add_mesh(name, verts, tris, material=material, vertex_normals=None, smooth=True, location=at, **kwargs)

    def add_cylinder(
        self,
        name: str,
        radius: float,
        height: float,
        at: Sequence[float],
        material: str,
        sides: int = 64,
        bevel: float = 0.0,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        h2 = height * 0.5
        prof = [(0.0, -h2), (radius, -h2), (radius, h2), (0.0, h2)]
        return self.add_lathe(name, prof, material=material, at=at, sides=sides, split=True, bevel=bevel, **kwargs)

    def add_sphere(
        self,
        name: str,
        radius: float,
        at: Sequence[float],
        material: str,
        sides: int = 20,
        rings: int = 12,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        verts = [[0.0, 0.0, radius]]
        norms = [[0.0, 0.0, 1.0]]
        for j in range(1, rings):
            theta = j * math.pi / rings
            st, ct = math.sin(theta), math.cos(theta)
            for i in range(sides):
                phi = i * 2.0 * math.pi / sides
                nx, ny, nz = st * math.cos(phi), st * math.sin(phi), ct
                verts.append([nx * radius, ny * radius, nz * radius])
                norms.append([nx, ny, nz])
        south = len(verts)
        verts.append([0.0, 0.0, -radius])
        norms.append([0.0, 0.0, -1.0])

        tris = []
        for i in range(sides):
            tris.append([0, 1 + i, 1 + (i + 1) % sides])
        for j in range(rings - 2):
            top = 1 + j * sides
            bot = 1 + (j + 1) * sides
            for i in range(sides):
                inext = (i + 1) % sides
                tris.append([top + i, bot + i, bot + inext])
                tris.append([top + i, bot + inext, top + inext])
        last = 1 + (rings - 2) * sides
        for i in range(sides):
            tris.append([last + i, south, last + (i + 1) % sides])

        return self.add_mesh(
            name,
            np.array(verts, dtype=np.float32),
            np.array(tris, dtype=np.uint32),
            material=material,
            vertex_normals=np.array(norms, dtype=np.float32),
            smooth=True,
            location=at,
            **kwargs,
        )

    def add_capsule(
        self,
        name: str,
        p0: Sequence[float],
        p1: Sequence[float],
        r0: float,
        r1: float,
        material: str,
        sides: int = 20,
        cap_rings: int = 5,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Smooth tapered capsule connecting p0 (radius r0) to p1 (radius r1) in local/world space."""
        a = np.asarray(p0, dtype=np.float64)
        b = np.asarray(p1, dtype=np.float64)
        axis = b - a
        L = float(np.linalg.norm(axis))
        if L < 1e-6:
            return self.add_sphere(name, max(r0, r1), a, material, sides=sides, rings=10, **kwargs)
        z_ax = axis / L
        ref = np.array([1.0, 0.0, 0.0]) if abs(z_ax[0]) < 0.8 else np.array([0.0, 1.0, 0.0])
        x_ax = normalize(np.cross(ref, z_ax))
        y_ax = np.cross(z_ax, x_ax)

        # Build profile along local z in [0..L] with hemispherical endcaps
        rings_rz: List[Tuple[float, float]] = []
        # Bottom cap (below z=0)
        for k in range(cap_rings):
            ang = -math.pi * 0.5 + (k / cap_rings) * (math.pi * 0.5)
            rings_rz.append((r0 * math.cos(ang), r0 * math.sin(ang)))
        # Shaft segments (with slight organic middle fullness)
        for k in range(5):
            t = k / 4.0
            r = r0 * (1.0 - t) + r1 * t
            rings_rz.append((r, t * L))
        # Top cap (above z=L)
        for k in range(1, cap_rings + 1):
            ang = (k / cap_rings) * (math.pi * 0.5)
            rings_rz.append((r1 * math.cos(ang), L + r1 * math.sin(ang)))

        angles = np.linspace(0.0, 2.0 * math.pi, sides, endpoint=False)
        ca = np.cos(angles)
        sa = np.sin(angles)
        verts_list = []
        for r, zl in rings_rz:
            pts = (
                a[None, :]
                + (r * ca)[:, None] * x_ax[None, :]
                + (r * sa)[:, None] * y_ax[None, :]
                + zl * z_ax[None, :]
            )
            verts_list.append(pts)
        verts = np.vstack(verts_list)
        tris_list = []
        i = np.arange(sides, dtype=np.uint32)
        inext = (i + 1) % sides
        for j in range(len(rings_rz) - 1):
            b0 = j * sides
            b1 = (j + 1) * sides
            tris_list.append(np.column_stack([b0 + i, b0 + inext, b1 + inext]))
            tris_list.append(np.column_stack([b0 + i, b1 + inext, b1 + i]))
        tris = np.vstack(tris_list)
        return self.add_mesh(name, verts, tris, material=material, smooth=True, **kwargs)

    def add_swept_stream(
        self,
        name: str,
        points: Sequence[Sequence[float]],
        radii: Sequence[float],
        material: str,
        sides: int = 16,
        seed: int = 7,
        turbulence: float = 0.0005,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Organic swept multi-ring liquid stream mesh along arbitrary 3D trajectory."""
        pts = np.asarray(points, dtype=np.float64)
        n_rings = len(pts)
        rng = random.Random(seed)
        angles = np.linspace(0.0, 2.0 * math.pi, sides, endpoint=False)
        ca = np.cos(angles)
        sa = np.sin(angles)

        verts_list = []
        prev_x = np.array([1.0, 0.0, 0.0])
        for k in range(n_rings):
            if k == 0:
                tang = normalize(pts[1] - pts[0])
            elif k == n_rings - 1:
                tang = normalize(pts[-1] - pts[-2])
            else:
                tang = normalize(pts[k + 1] - pts[k - 1])
            x_ax = prev_x - np.dot(prev_x, tang) * tang
            if np.linalg.norm(x_ax) < 1e-6:
                x_ax = np.cross(tang, np.array([0.0, 1.0, 0.0]))
            x_ax = normalize(x_ax)
            y_ax = np.cross(tang, x_ax)
            prev_x = x_ax

            r_base = radii[k]
            # Subtle organic flute/ripple modulation along jet
            phase = k * 0.75 + rng.uniform(-0.2, 0.2)
            r_mod = r_base * (1.0 + 0.14 * np.sin(3.0 * angles + phase) * (turbulence / max(r_base, 1e-4)))
            ring = pts[k][None, :] + (r_mod * ca)[:, None] * x_ax[None, :] + (r_mod * sa)[:, None] * y_ax[None, :]
            verts_list.append(ring)

        # Add closed top & bottom center caps
        verts = np.vstack(verts_list)
        top_cap_idx = len(verts)
        bot_cap_idx = len(verts) + 1
        verts = np.vstack([verts, pts[0:1], pts[-1:]])

        tris_list = []
        i = np.arange(sides, dtype=np.uint32)
        inext = (i + 1) % sides
        for j in range(n_rings - 1):
            b0 = j * sides
            b1 = (j + 1) * sides
            tris_list.append(np.column_stack([b0 + i, b1 + inext, b0 + inext]))
            tris_list.append(np.column_stack([b0 + i, b1 + i, b1 + inext]))
        tris_list.append(np.column_stack([np.full(sides, top_cap_idx, dtype=np.uint32), i, inext]))
        last = (n_rings - 1) * sides
        tris_list.append(np.column_stack([np.full(sides, bot_cap_idx, dtype=np.uint32), last + inext, last + i]))
        tris = np.vstack(tris_list)
        return self.add_mesh(name, verts, tris, material=material, smooth=True, **kwargs)

    def add_frame(
        self,
        file_path: Path,
        cam_pos: Sequence[float],
        cam_target: Sequence[float],
        updates: Optional[List[Dict[str, Any]]] = None,
        node_inputs: Optional[List[List[Any]]] = None,
        focus: Optional[Sequence[float]] = None,
        lens: float = LENS_MM,
        aperture: float = APERTURE_FSTOP,
    ) -> None:
        self.frames.append(
            {
                "number": len(self.frames),
                "file": str(file_path.resolve()),
                "width": IMG_W,
                "height": IMG_H,
                "camera": {
                    "position": [float(x) for x in cam_pos],
                    "target": [float(x) for x in cam_target],
                    "ortho": None,
                    "lens": float(lens),
                    "focus": [float(x) for x in focus] if focus is not None else None,
                    "aperture": float(aperture),
                },
                "updates": list(updates or []),
                "node_inputs": list(node_inputs or []),
            }
        )

    def write(self, scene_path: Path) -> Tuple[Path, Path]:
        scene_path.parent.mkdir(parents=True, exist_ok=True)
        bin_path = scene_path.with_suffix(".bin")
        bin_path.write_bytes(self.binary)
        spec = {
            "buffer": str(bin_path.resolve()),
            "save": None,
            "settings": self.settings,
            "materials": self.materials,
            "objects": self.objects,
            "frames": self.frames,
        }
        scene_path.write_text(json.dumps(spec), encoding="utf-8")
        return scene_path, bin_path


# =============================================================================
# SHARED PHOTOREALISTIC MATERIALS LIBRARY
# =============================================================================

def register_common_materials(sb: SceneBuilder) -> None:
    # 1. Companion Matte-Black PET-GF15
    m_petgf = sb.add_material("petgf", [0.020, 0.020, 0.022], roughness=0.78, specular=0.22)
    sb.mat_add_grain(m_petgf, scale=1800.0, strength=0.10, distance=5e-5, prefix="petgf")

    # 2. Matte-Black Optical Privacy Baffle (ultra-low reflectance)
    sb.add_material("baffle_black", [0.006, 0.006, 0.007], roughness=0.95, specular=0.04)

    # 3. Dark Cast Silicone Basin / Rubber Feet
    sb.add_material("silicone_dark", "#181B20", roughness=0.78, specular=0.28)

    # 4. Brushed 316L Stainless Steel (Scale Tray Grate & Sink Basin)
    m_steel = sb.add_material("steel_brushed", "#9DA6B0", roughness=0.30, metal=0.90, anisotropy=0.45)
    sb.mat_node(m_steel, "st_tc", "ShaderNodeTexCoord")
    sb.mat_node(m_steel, "st_vm", "ShaderNodeVectorMath", {"1": [220.0, 12.0, 20.0]}, {"operation": "MULTIPLY"})
    sb.mat_node(m_steel, "st_n", "ShaderNodeTexNoise", {"Scale": 8.0, "Detail": 4.0})
    sb.mat_node(m_steel, "st_b", "ShaderNodeBump", {"Strength": 0.08, "Distance": 4e-5})
    sb.mat_link(m_steel, "st_tc", "Object", "st_vm", "0")
    sb.mat_link(m_steel, "st_vm", "Vector", "st_n", "Vector")
    sb.mat_link(m_steel, "st_n", "Fac", "st_b", "Height")
    sb.mat_link(m_steel, "st_b", "Normal", "Principled BSDF", "Normal")

    # 5. Polished Chrome / Stainless Rim (Yeti rim, aerator ring, dog bowl)
    sb.add_material("chrome_rim", "#BFC6CE", roughness=0.18, metal=0.94, anisotropy=0.25)

    # 6. Warm-Neutral Calacatta Quartz Countertop (calibrated albedo -> zero clipping under daytime lighting!)
    m_quartz = sb.add_material("quartz", "#C4C9D0", roughness=0.36, specular=0.38)
    sb.mat_node(m_quartz, "q_tc", "ShaderNodeTexCoord")
    sb.mat_node(m_quartz, "q_n", "ShaderNodeTexNoise", {"Scale": 5.5, "Detail": 5.0, "Distortion": 1.1})
    c_base = hex_to_linear("#C8CDD4")
    c_vein = hex_to_linear("#A6AEB8")
    sb.mat_node(
        m_quartz,
        "q_r",
        "ShaderNodeValToRGB",
        ramp=[(0.44, [*c_base, 1.0]), (0.55, [*c_vein, 1.0]), (0.68, [*c_base, 1.0])],
    )
    sb.mat_link(m_quartz, "q_tc", "Object", "q_n", "Vector")
    sb.mat_link(m_quartz, "q_n", "Fac", "q_r", "Fac")
    sb.mat_link(m_quartz, "q_r", "Color", "Principled BSDF", "Base Color")

    # 7. Warm Honey Oak Butcher-Block Countertop (S05)
    m_oak = sb.add_material("oak", "#A87442", roughness=0.44, specular=0.42)
    sb.mat_node(m_oak, "o_tc", "ShaderNodeTexCoord")
    sb.mat_node(m_oak, "o_vm", "ShaderNodeVectorMath", {"1": [36.0, 4.0, 4.0]}, {"operation": "MULTIPLY"})
    sb.mat_node(m_oak, "o_n", "ShaderNodeTexNoise", {"Scale": 3.5, "Detail": 5.0, "Distortion": 0.6})
    oa = hex_to_linear("#7E4F26")
    ob = hex_to_linear("#C48F58")
    sb.mat_node(m_oak, "o_r", "ShaderNodeValToRGB", ramp=[(0.25, [*oa, 1.0]), (0.78, [*ob, 1.0])])
    sb.mat_node(m_oak, "o_b", "ShaderNodeBump", {"Strength": 0.08, "Distance": 8e-5})
    sb.mat_link(m_oak, "o_tc", "Object", "o_vm", "0")
    sb.mat_link(m_oak, "o_vm", "Vector", "o_n", "Vector")
    sb.mat_link(m_oak, "o_n", "Fac", "o_r", "Fac")
    sb.mat_link(m_oak, "o_r", "Color", "Principled BSDF", "Base Color")
    sb.mat_link(m_oak, "o_n", "Fac", "o_b", "Height")
    sb.mat_link(m_oak, "o_b", "Normal", "Principled BSDF", "Normal")

    # 8. Pale Kitchen Backsplash Tile / Wall
    sb.add_material("wall_tile", "#D6DDE4", roughness=0.45, specular=0.45)

    # 9. Borosilicate Clear Glass (IOR 1.52, crisp specular highlights)
    m_glass = sb.add_material("glass", [0.96, 0.99, 1.0], roughness=0.025, transmission=1.0, ior=1.52)
    sb.mat_node(
        m_glass,
        "gl_abs",
        "ShaderNodeVolumeAbsorption",
        {"Color": [0.89, 0.98, 0.95, 1.0], "Density": 5.5},
    )
    sb.mat_link(m_glass, "gl_abs", "Volume", "Material Output", "Volume")

    # 9b. Tinted Green Sparkling-Water Carafe Glass (S10 Mode B pouring bottle!)
    m_bottle_glass = sb.add_material("bottle_green_glass", [0.76, 0.95, 0.80], roughness=0.03, transmission=0.95, ior=1.52)
    sb.mat_node(
        m_bottle_glass,
        "bg_abs",
        "ShaderNodeVolumeAbsorption",
        {"Color": [0.35, 0.85, 0.42, 1.0], "Density": 26.0},
    )
    sb.mat_link(m_bottle_glass, "bg_abs", "Volume", "Material Output", "Volume")

    # 10. Crystal Clear Carbonated Water (IOR 1.333, Fresnel glossy meniscus + subtle cool tint)
    m_water = sb.add_material("water_clear", [1.0, 1.0, 1.0], roughness=0.04)
    sb.mat_make_clear_liquid(
        m_water,
        tint_lin=[0.94, 0.985, 1.0],
        vol_color=[0.74, 0.93, 1.0],
        vol_density=8.5,
        roughness=0.04,
        reflection=0.92,
        ior=1.333,
    )

    # 11. Diet Mountain Dew (vibrant citrus neon yellow-green translucent soda)
    m_dew = sb.add_material("soda_dew", [1.0, 1.0, 1.0], roughness=0.05)
    sb.mat_make_clear_liquid(
        m_dew,
        tint_lin=[0.95, 1.0, 0.56],
        vol_color=[0.88, 0.98, 0.05],
        vol_density=36.0,
        roughness=0.05,
        reflection=0.85,
        ior=1.333,
    )

    # 12. Diet Cola (deep rich caramel-mahogany soda — unmistakable dark cola below tan foam!)
    m_cola = sb.add_material("soda_cola", [1.0, 1.0, 1.0], roughness=0.04)
    sb.mat_make_clear_liquid(
        m_cola,
        tint_lin=[0.16, 0.05, 0.012],
        vol_color=[0.09, 0.022, 0.004],
        vol_density=220.0,
        roughness=0.04,
        reflection=0.90,
        ior=1.333,
    )

    # 13. Diet Cola Frothy Tan Foam Head (50 mm opaque bubbly crown!)
    m_foam = sb.add_material("cola_foam", "#CFA67A", roughness=0.65, specular=0.40)
    sb.mat_node(m_foam, "fm_v", "ShaderNodeTexVoronoi", {"Scale": 260.0})
    sb.mat_node(m_foam, "fm_n", "ShaderNodeTexNoise", {"Scale": 75.0, "Detail": 5.0})
    f_hi = hex_to_linear("#E4CCA9")
    f_lo = hex_to_linear("#9C6F44")
    sb.mat_node(m_foam, "fm_r", "ShaderNodeValToRGB", ramp=[(0.22, [*f_lo, 1.0]), (0.72, [*f_hi, 1.0])])
    sb.mat_node(m_foam, "fm_b", "ShaderNodeBump", {"Strength": 0.45, "Distance": 0.0012})
    sb.mat_link(m_foam, "fm_v", "Distance", "fm_b", "Height")
    sb.mat_link(m_foam, "fm_n", "Fac", "fm_r", "Fac")
    sb.mat_link(m_foam, "fm_r", "Color", "Principled BSDF", "Base Color")
    sb.mat_link(m_foam, "fm_b", "Normal", "Principled BSDF", "Normal")
    sb.mat_set_scalar_input(m_foam, "fm_sss", "Subsurface Weight", 0.35)
    sb.mat_set_scalar_input(m_foam, "fm_coat", "Coat Weight", 0.40)

    # 14. Effervescent CO2 Bubbles (proven beverage.rs Fresnel cyan-white glint)
    m_bub = sb.add_material("bubble_air", [1.0, 1.0, 1.0], roughness=0.04)
    sb.mat_node(m_bub, "b_tr", "ShaderNodeBsdfTransparent", {"Color": [1.0, 1.0, 1.0, 1.0]})
    sb.mat_node(m_bub, "b_gl", "ShaderNodeBsdfAnisotropic", {"Color": [1.0, 1.0, 1.0, 1.0], "Roughness": 0.04})
    sb.mat_node(m_bub, "b_fr", "ShaderNodeFresnel", {"IOR": 1.333})
    sb.mat_node(m_bub, "b_mx", "ShaderNodeMixShader")
    sb.mat_node(m_bub, "b_em", "ShaderNodeEmission", {"Color": [0.85, 0.96, 1.0, 1.0]})
    sb.mat_node(m_bub, "b_es", "ShaderNodeMath", {"1": 0.95}, {"operation": "MULTIPLY"})
    sb.mat_node(m_bub, "b_ad", "ShaderNodeAddShader")
    sb.mat_link(m_bub, "b_fr", "Fac", "b_mx", "0")
    sb.mat_link(m_bub, "b_tr", "BSDF", "b_mx", "1")
    sb.mat_link(m_bub, "b_gl", "BSDF", "b_mx", "2")
    sb.mat_link(m_bub, "b_fr", "Fac", "b_es", "0")
    sb.mat_link(m_bub, "b_es", "Value", "b_em", "Strength")
    sb.mat_link(m_bub, "b_mx", "Shader", "b_ad", "0")
    sb.mat_link(m_bub, "b_em", "Emission", "b_ad", "1")
    sb.mat_link(m_bub, "b_ad", "Shader", "Material Output", "Surface")

    # 15. Aerated Sparkling Water Pouring Stream (realistic frothy aerated sparkling jet!)
    m_str = sb.add_material("water_stream", [1.0, 1.0, 1.0], roughness=0.10)
    sb.mat_node(m_str, "ws_tr", "ShaderNodeBsdfTransparent", {"Color": [0.95, 0.985, 1.0, 1.0]})
    sb.mat_node(m_str, "ws_gl", "ShaderNodeBsdfAnisotropic", {"Color": [1.0, 1.0, 1.0, 1.0], "Roughness": 0.09})
    sb.mat_node(m_str, "ws_fr", "ShaderNodeFresnel", {"IOR": 1.333})
    sb.mat_node(m_str, "ws_mx", "ShaderNodeMixShader")
    sb.mat_node(m_str, "ws_pos", "ShaderNodeNewGeometry")
    sb.mat_node(m_str, "ws_n", "ShaderNodeTexNoise", {"Scale": 420.0, "Detail": 3.0}, {"noise_dimensions": "4D"})
    sb.mat_node(m_str, "ws_b", "ShaderNodeBump", {"Strength": 0.35, "Distance": 1.2e-4})
    sb.mat_node(m_str, "ws_df", "ShaderNodeBsdfDiffuse", {"Color": [0.92, 0.97, 1.0, 1.0], "Roughness": 0.25})
    sb.mat_node(m_str, "ws_am", "ShaderNodeMixShader", {"0": 0.28})
    sb.mat_node(m_str, "ws_em", "ShaderNodeEmission", {"Color": [0.90, 0.96, 1.0, 1.0], "Strength": 0.14})
    sb.mat_node(m_str, "ws_ad", "ShaderNodeAddShader")
    sb.mat_link(m_str, "ws_pos", "Position", "ws_n", "Vector")
    sb.mat_link(m_str, "ws_n", "Fac", "ws_b", "Height")
    sb.mat_link(m_str, "ws_b", "Normal", "ws_gl", "Normal")
    sb.mat_link(m_str, "ws_fr", "Fac", "ws_mx", "0")
    sb.mat_link(m_str, "ws_tr", "BSDF", "ws_mx", "1")
    sb.mat_link(m_str, "ws_gl", "BSDF", "ws_mx", "2")
    sb.mat_link(m_str, "ws_mx", "Shader", "ws_am", "1")
    sb.mat_link(m_str, "ws_df", "BSDF", "ws_am", "2")
    sb.mat_link(m_str, "ws_am", "Shader", "ws_ad", "0")
    sb.mat_link(m_str, "ws_em", "Emission", "ws_ad", "1")
    sb.mat_link(m_str, "ws_ad", "Shader", "Material Output", "Surface")

    # 15b. Glossy Refractive Splash Droplets (no flat white emissive blobs!)
    sb.add_material("water_drop", [0.96, 0.99, 1.0], roughness=0.04, transmission=0.92, ior=1.333)

    # 16. Wet Glossy Cubed Ice (crystalline clear refractive cubes with subtle frosted inner core)
    m_ice_c = sb.add_material("ice_cubed", [0.96, 0.99, 1.0], roughness=0.055, transmission=0.94, ior=1.309)
    sb.mat_set_scalar_input(m_ice_c, "ic_cw", "Coat Weight", 1.0)
    sb.mat_set_scalar_input(m_ice_c, "ic_cr", "Coat Roughness", 0.015)
    sb.mat_node(m_ice_c, "ic_sc", "ShaderNodeVolumeScatter", {"Color": [0.94, 0.98, 1.0, 1.0], "Density": 7.5})
    sb.mat_link(m_ice_c, "ic_sc", "Volume", "Material Output", "Volume")
    sb.mat_add_grain(m_ice_c, scale=140.0, strength=0.05, distance=0.00025, prefix="ic")

    # 17. Milky Frosted Nugget Ice (Sonic/pebble ice — dense frosty white pebble scatter + wet coat!)
    m_ice_n = sb.add_material("ice_nugget", [0.88, 0.94, 0.99], roughness=0.28, transmission=0.32, ior=1.309)
    sb.mat_set_scalar_input(m_ice_n, "in_sss", "Subsurface Weight", 0.65)
    sb.mat_set_scalar_input(m_ice_n, "in_cw", "Coat Weight", 1.0)
    sb.mat_set_scalar_input(m_ice_n, "in_cr", "Coat Roughness", 0.04)
    sb.mat_node(m_ice_n, "in_sc", "ShaderNodeVolumeScatter", {"Color": [0.95, 0.98, 1.0, 1.0], "Density": 75.0})
    sb.mat_link(m_ice_n, "in_sc", "Volume", "Material Output", "Volume")
    sb.mat_add_grain(m_ice_n, scale=220.0, strength=0.14, distance=0.0004, prefix="in")

    # 18. Subsurface-Shaded Human Skin (S11-S15)
    m_skin = sb.add_material("human_skin", [0.46, 0.22, 0.14], roughness=0.48, specular=0.38)
    sb.mat_set_scalar_input(m_skin, "sk_sw", "Subsurface Weight", 0.55)
    sb.mat_set_scalar_input(m_skin, "sk_ss", "Subsurface Scale", 0.006)
    sb.mat_node(m_skin, "sk_rad", "ShaderNodeCombineXYZ", {"X": 1.0, "Y": 0.35, "Z": 0.20})
    sb.mat_link(m_skin, "sk_rad", "Vector", "Principled BSDF", "Subsurface Radius")
    sb.mat_add_grain(m_skin, scale=750.0, strength=0.05, distance=0.00012, prefix="sk")

    # 19. Human Fingernail
    sb.add_material("fingernail", [0.68, 0.48, 0.40], roughness=0.18, specular=0.60)

    # 20. Derek's 20 oz Navy Yeti Powder Coat (#162A4E -> matches cup_profiles.py HSV 195-250!)
    m_navy = sb.add_material("yeti_navy", "#142B54", roughness=0.48, specular=0.30)
    sb.mat_add_grain(m_navy, scale=2100.0, strength=0.09, distance=4e-5, prefix="yn")

    # 21. Novel Terracotta/Coral Opaque Tumbler (S09 — completely distinct from Navy & Black!)
    m_terra = sb.add_material("tumbler_terracotta", "#C45B38", roughness=0.45, specular=0.32)
    sb.mat_add_grain(m_terra, scale=1800.0, strength=0.08, distance=4e-5, prefix="tt")

    # 22. Matte Black Yeti Powder Coat (S10)
    m_mblk = sb.add_material("yeti_black", "#181A1E", roughness=0.54, specular=0.25)
    sb.mat_add_grain(m_mblk, scale=2100.0, strength=0.10, distance=4e-5, prefix="yb")

    # 23. Kitchen Sponge Yellow Porous Cellulose Foam (S16 — vivid porous sponge holes!)
    m_spy = sb.add_material("sponge_yellow", "#F2C016", roughness=0.94, specular=0.10)
    sb.mat_node(m_spy, "sy_v", "ShaderNodeTexVoronoi", {"Scale": 95.0})
    sb.mat_node(m_spy, "sy_n", "ShaderNodeTexNoise", {"Scale": 520.0, "Detail": 4.0})
    sy_hi = hex_to_linear("#F4C41A")
    sy_pore = hex_to_linear("#6E4800")
    sb.mat_node(m_spy, "sy_r", "ShaderNodeValToRGB", ramp=[(0.18, [*sy_pore, 1.0]), (0.36, [*sy_hi, 1.0])])
    sb.mat_node(m_spy, "sy_b", "ShaderNodeBump", {"Strength": 0.85, "Distance": 0.0025})
    sb.mat_link(m_spy, "sy_v", "Distance", "sy_r", "Fac")
    sb.mat_link(m_spy, "sy_r", "Color", "Principled BSDF", "Base Color")
    sb.mat_link(m_spy, "sy_v", "Distance", "sy_b", "Height")
    sb.mat_link(m_spy, "sy_b", "Normal", "Principled BSDF", "Normal")

    # 24. Kitchen Sponge Dark-Green Scrub Pad (S16)
    m_spg = sb.add_material("sponge_green", "#195A2C", roughness=0.96, specular=0.08)
    sb.mat_add_grain(m_spg, scale=900.0, strength=0.55, distance=0.0014, prefix="sg")

    # 25. Glazed White Ceramic Dinner Plate + Classic Cobalt Rim Stripe (S17)
    m_cer = sb.add_material("ceramic_white", "#F7F7F5", roughness=0.10, specular=0.65)
    sb.mat_set_scalar_input(m_cer, "cer_cw", "Coat Weight", 1.0)
    sb.mat_set_scalar_input(m_cer, "cer_cr", "Coat Roughness", 0.04)
    sb.add_material("ceramic_blue_band", "#2A5CAA", roughness=0.12, specular=0.60)

    # 26. Dark Charcoal Paw Emblem / Measuring Ticks
    sb.add_material("emblem_dark", "#252930", roughness=0.55, specular=0.25)
    sb.add_material("etched_white", "#F0F4F8", roughness=0.45, emission=0.05)


# =============================================================================
# SHARED HARDWARE ENVIRONMENTS & PHYSICAL BAFFLES
# =============================================================================

def add_camera_baffle(
    sb: SceneBuilder,
    name: str,
    cam_pos: Sequence[float],
    fwd_xy: Sequence[float],
    alpha_min_deg: float,
    hidden: bool = False,
) -> str:
    """Create a physical matte-black PET-GF privacy visor clipping all rays above `alpha_min_deg` below horizontal."""
    u_fwd = normalize(fwd_xy)
    u_side = normalize(np.cross(u_fwd, np.array([0.0, 0.0, 1.0])))
    p = np.asarray(cam_pos, dtype=np.float64)

    # Place visor front lip 26 mm ahead of entrance pupil at exact depression angle alpha_min_deg
    d = 0.026
    z_drop = d * math.tan(math.radians(alpha_min_deg))
    lip_center = p + d * u_fwd - np.array([0.0, 0.0, z_drop])

    # Build a crisp dark visor blade extending upward +0.022 m from the exact lip edge, width 0.070 m
    w2 = 0.036
    h_up = 0.022
    t_back = 0.004
    z_up = np.array([0.0, 0.0, 1.0])

    # 8 corners of visor prism
    c0 = lip_center - w2 * u_side
    c1 = lip_center + w2 * u_side
    c2 = c1 + h_up * z_up
    c3 = c0 + h_up * z_up
    c4 = c0 - t_back * u_fwd
    c5 = c1 - t_back * u_fwd
    c6 = c2 - t_back * u_fwd
    c7 = c3 - t_back * u_fwd

    verts = np.array([c0, c1, c2, c3, c4, c5, c6, c7], dtype=np.float32)
    quads = [
        (0, 1, 2, 3), (5, 4, 7, 6),
        (4, 0, 3, 7), (1, 5, 6, 2),
        (3, 2, 6, 7), (4, 5, 1, 0),
    ]
    tris = []
    for a, b, c, d_i in quads:
        tris.append([a, b, c])
        tris.append([a, c, d_i])

    sb.add_mesh(
        name,
        verts,
        np.array(tris, dtype=np.uint32),
        material="baffle_black",
        smooth=False,
        hidden=hidden,
        shadow=False,
        glossy=False,
        transmission=False,
    )
    return name


def build_countertop_environment(sb: SceneBuilder, counter_mat: str = "quartz") -> Dict[str, List[str]]:
    """Build countertop slab, backsplash, Companion matte-black fluted body, and brushed 316L slatted scale tray."""
    # Countertop slab (Z = -0.032..0.000)
    sb.add_box("Countertop", [1.20, 0.90, 0.032], [0.0, -0.10, -0.016], counter_mat, bevel=0.003)
    # Backsplash behind Companion
    sb.add_box("Backsplash", [1.20, 0.020, 0.55], [0.0, 0.28, 0.25], "wall_tile")

    # Companion Main Body (X in [-0.090, +0.090], Y in [0.0, +0.236], Z in [0.005, 0.260])
    sb.add_box("Companion_Body", [0.180, 0.236, 0.255], [0.0, 0.118, 0.1325], "petgf", bevel=0.008, bevel_segments=4)
    # Front horizontal seam accent band at Z=0.136
    sb.add_box("Companion_Seam", [0.182, 0.004, 0.012], [0.0, 0.000, 0.136], "silicone_dark")
    # Vertical reeded flutes across front bay doors (X = -0.074..+0.074, Z = 0.038..0.205)
    sb.add_box("Flute_Template", [0.0026, 0.0022, 0.164], [0.0, -0.0008, 0.121], "petgf", hidden=True)
    for idx in range(29):
        fx = -0.072 + idx * 0.00514
        if abs(fx) < 0.003:
            continue  # clean center bay-door split
        sb.add_instance(f"Flute_{idx:02d}", "Flute_Template", location=[fx, -0.0008, 0.121])

    # Detachable 35 mm Magnetic Scale Drip Tray (X in [-0.090, +0.090], Y in [-0.172, 0.0], Z in [0.0, 0.035])
    sb.add_box("Tray_Plinth", [0.180, 0.172, 0.028], [0.0, -0.086, 0.017], "petgf", bevel=0.005, bevel_segments=4)
    sb.add_box("Tray_Basin", [0.168, 0.160, 0.006], [0.0, -0.086, 0.0305], "silicone_dark", bevel=0.002)

    # Brushed 316L Stainless Slatted Grate at Z = 0.0335..0.0350
    # Outer stainless frame + 15 crisp parallel stainless bars with 4.0 mm dark slots between them!
    sb.add_box("Grate_FrontRim", [0.166, 0.010, 0.0018], [0.0, -0.161, 0.0341], "steel_brushed", bevel=0.0004)
    sb.add_box("Grate_BackRim", [0.166, 0.010, 0.0018], [0.0, -0.011, 0.0341], "steel_brushed", bevel=0.0004)
    sb.add_box("Grate_LeftRim", [0.010, 0.160, 0.0018], [-0.078, -0.086, 0.0341], "steel_brushed", bevel=0.0004)
    sb.add_box("Grate_RightRim", [0.010, 0.160, 0.0018], [0.078, -0.086, 0.0341], "steel_brushed", bevel=0.0004)
    sb.add_box("Grate_Slat_Src", [0.150, 0.0046, 0.0018], [0.0, -0.086, 0.0341], "steel_brushed", bevel=0.0003, hidden=True)
    for idx in range(16):
        sy = -0.152 + idx * 0.0088
        sb.add_instance(f"Grate_Slat_{idx:02d}", "Grate_Slat_Src", location=[0.0, sy, 0.0341])

    # Physical optical baffles (toggle per camera frame)
    b1 = add_camera_baffle(sb, "Baffle_Cam1", COUNTER_CAM1_POS, COUNTER_FWD_XY, 30.0, hidden=True)
    b2 = add_camera_baffle(sb, "Baffle_Cam2", COUNTER_CAM2_POS, COUNTER_FWD_XY, 25.0, hidden=True)
    return {"baffle_cam1": [b1], "baffle_cam2": [b2]}


def build_sink_environment(sb: SceneBuilder, extra_wet_glare: bool = False) -> Dict[str, List[str]]:
    """Build quartz counter deck, recessed brushed stainless steel sink basin, drain strainer, and Touch-Flo gooseneck."""
    # Surround quartz deck leaving rectangular sink cutout X in [-0.26, +0.26], Y in [-0.46, -0.08]
    sb.add_box("Deck_Back", [1.20, 0.34, 0.032], [0.0, 0.09, -0.016], "quartz", bevel=0.003)
    sb.add_box("Deck_Front", [1.20, 0.24, 0.032], [0.0, -0.58, -0.016], "quartz", bevel=0.003)
    sb.add_box("Deck_Left", [0.34, 0.38, 0.032], [-0.43, -0.27, -0.016], "quartz", bevel=0.003)
    sb.add_box("Deck_Right", [0.34, 0.38, 0.032], [0.43, -0.27, -0.016], "quartz", bevel=0.003)
    sb.add_box("Sink_Backsplash", [1.20, 0.020, 0.55], [0.0, 0.26, 0.25], "wall_tile")

    # Recessed Brushed Stainless Steel Sink Basin (Z = -0.180..0.000)
    sb.add_box("Sink_Floor", [0.54, 0.40, 0.006], [0.0, -0.27, -0.183], "steel_brushed")
    sb.add_box("Sink_Wall_Back", [0.54, 0.008, 0.19], [0.0, -0.076, -0.090], "steel_brushed")
    sb.add_box("Sink_Wall_Front", [0.54, 0.008, 0.19], [0.0, -0.464, -0.090], "steel_brushed")
    sb.add_box("Sink_Wall_Left", [0.008, 0.40, 0.19], [-0.264, -0.27, -0.090], "steel_brushed")
    sb.add_box("Sink_Wall_Right", [0.008, 0.40, 0.19], [0.264, -0.27, -0.090], "steel_brushed")

    # Stainless Sink Basket Drain Strainer at (0, -0.25, -0.179)
    sb.add_cylinder("Drain_Outer", 0.046, 0.003, [0.0, -0.25, -0.179], "chrome_rim", sides=48)
    sb.add_cylinder("Drain_DarkWell", 0.034, 0.004, [0.0, -0.25, -0.1795], "baffle_black", sides=36)
    sb.add_cylinder("Drain_CenterCap", 0.013, 0.005, [0.0, -0.25, -0.178], "chrome_rim", sides=28)
    for k in range(6):
        ang = k * math.pi / 3.0
        sb.add_box(
            f"Drain_Spoke_{k}",
            [0.034, 0.003, 0.002],
            [0.017 * math.cos(ang), -0.25 + 0.017 * math.sin(ang), -0.1778],
            "chrome_rim",
            rotation=[0.0, 0.0, ang],
        )

    # Touch-Flo Matte-Black Gooseneck Faucet arching from (0, 0, 0) to outlet (0, -0.134, 0.1884)
    sb.add_cylinder("TF_BaseFlange", 0.025, 0.010, [0.0, 0.0, 0.005], "petgf", sides=48, bevel=0.001)
    tf_pts = [
        [0.0, 0.0, 0.008],
        [0.0, 0.0, 0.155],
        [0.0, -0.020, 0.228],
        [0.0, -0.072, 0.244],
        [0.0, -0.114, 0.220],
        [0.0, -0.134, 0.1884],
    ]
    sb.add_curve("TF_Gooseneck", tf_pts, radius=0.0135, material="petgf", bezier=True)
    # Chrome aerator nozzle tip collar angled 40 deg forward right at (0, -0.134, 0.1884)
    sb.add_cylinder(
        "TF_NozzleTip",
        0.0095,
        0.008,
        [0.0, -0.134, 0.1884],
        "chrome_rim",
        sides=32,
        rotation=[math.radians(40.0), 0.0, 0.0],
    )

    # Subtle glossy water droplets scattered on stainless sink floor
    sb.add_sphere("SinkDrop_Src", 0.0035, [0.0, -0.25, -0.179], "water_clear", sides=14, rings=8, hidden=True)
    rng = random.Random(909)
    n_drops = 36 if extra_wet_glare else 14
    for i in range(n_drops):
        dx = rng.uniform(-0.18, 0.18)
        dy = rng.uniform(-0.38, -0.12)
        sc = rng.uniform(0.6, 2.8 if extra_wet_glare else 1.5)
        sb.add_instance(
            f"SinkDrop_{i:02d}",
            "SinkDrop_Src",
            location=[dx, dy, -0.1795],
            scale=[sc, sc, 0.28],
        )

    b1 = add_camera_baffle(sb, "Baffle_Cam1", SINK_CAM1_POS, SINK_BOOM_FWD, 30.0, hidden=True)
    b2 = add_camera_baffle(sb, "Baffle_Cam2", SINK_CAM2_POS, SINK_BOOM_FWD, 25.0, hidden=True)
    return {"baffle_cam1": [b1], "baffle_cam2": [b2]}


def add_studio_kitchen_lights(sb: SceneBuilder, prefix: str = "L", mode: str = "day") -> List[str]:
    """Add calibrated warm-neutral kitchen softboxes + vertical glass specular reflection strip lights."""
    names: List[str] = []
    if mode == "day":
        # Warm-neutral 4500K kitchen lighting (prevents cool-blue reflections on stainless interiors, zero blowout!)
        sb.add_area_light(f"{prefix}_Overhead", [0.05, -0.20, 0.95], [0.0, -0.15, 0.10], energy=6.5, size=0.85, size_y=0.65, color="#FFF7EC")
        sb.add_area_light(f"{prefix}_WindowKey", [-0.75, -0.55, 0.65], [0.0, -0.14, 0.10], energy=8.5, size=0.90, size_y=0.70, color="#FFF9F2")
        sb.add_area_light(f"{prefix}_RightFill", [0.75, -0.35, 0.50], [0.0, -0.14, 0.10], energy=3.5, size=0.65, size_y=0.55, color="#FFF2E2")
        sb.add_area_light(f"{prefix}_GlassStripL", [-0.36, -0.38, 0.22], [0.0, -0.13, 0.12], energy=1.6, size=0.055, size_y=0.38, color="#FFFFFF")
        sb.add_area_light(f"{prefix}_GlassStripR", [0.36, -0.38, 0.22], [0.0, -0.13, 0.12], energy=1.3, size=0.055, size_y=0.38, color="#FFFDF8")
        names.extend([f"{prefix}_Overhead", f"{prefix}_WindowKey", f"{prefix}_RightFill", f"{prefix}_GlassStripL", f"{prefix}_GlassStripR"])
    elif mode == "dim":
        # S06: Dim evening kitchen (15 lux) — distant warm 2700K room glow + subtle Companion 4000K canopy fill ring
        sb.add_area_light(f"{prefix}_DimRoom", [-0.95, -0.60, 0.70], [0.0, -0.12, 0.10], energy=0.55, size=0.60, color="#FFB060", hidden=True)
        sb.add_area_light(f"{prefix}_FillRing", [0.0, -0.114, 0.262], [0.0, -0.12, 0.05], energy=0.28, size=0.048, color="#FFF2E0", hidden=True)
        names.extend([f"{prefix}_DimRoom", f"{prefix}_FillRing"])
    elif mode == "glare":
        # S07: Harsh raking 5800K afternoon sun creating real bright specular glare & caustics (clip > 0.12!)
        sb.add_area_light(f"{prefix}_SunRaking", [-0.78, -0.42, 0.34], [0.0, -0.12, 0.10], energy=110.0, size=0.14, color="#FFF6E6", hidden=True)
        sb.add_area_light(f"{prefix}_SunBounce", [0.45, -0.55, 0.40], [0.0, -0.12, 0.10], energy=7.0, size=0.45, color="#FFFFFF", hidden=True)
        names.extend([f"{prefix}_SunRaking", f"{prefix}_SunBounce"])
    return names


# =============================================================================
# HERO 3D VESSEL, ICE, FOAM, STREAM, HAND & TRAP GENERATORS
# =============================================================================

def pint_glass_inner_r(z_local: float) -> float:
    """Inner radius (m) of standard 16 oz borosilicate pint glass (H=0.148m, base=0.010m)."""
    t = max(0.0, min(1.0, (z_local - 0.010) / (0.145 - 0.010)))
    return 0.0290 + (0.0402 - 0.0290) * t


def add_pint_glass(sb: SceneBuilder, name: str, at: Sequence[float], hidden: bool = True) -> str:
    """Multi-wall 16 oz borosilicate pint glass (H=148 mm, Ø64->Ø86 mm, 2.8 mm wall, 10 mm solid base)."""
    prof = [
        (0.0, 0.0),
        (0.0275, 0.0),
        (0.0315, 0.0010),
        (0.0322, 0.0035),
        (0.0328, 0.0100),
        (0.0430, 0.1450),
        (0.0431, 0.1470),
        (0.0426, 0.1480),
        (0.0416, 0.1482),
        (0.0406, 0.1476),
        (0.0402, 0.1450),
        (0.0290, 0.0105),
        (0.0272, 0.0100),
        (0.0, 0.0100),
    ]
    sb.add_lathe(name, prof, material="glass", at=at, sides=96, split=True, hidden=hidden)
    return name


def rocks_glass_inner_r(z_local: float) -> float:
    t = max(0.0, min(1.0, (z_local - 0.014) / (0.090 - 0.014)))
    return 0.0352 + (0.0382 - 0.0352) * t


def add_rocks_glass(sb: SceneBuilder, name: str, at: Sequence[float], hidden: bool = True) -> str:
    """Heavy thick-walled rocks glass (H=92 mm, Ø78->Ø84 mm, 3.8 mm wall, 14 mm heavy crystal base)."""
    prof = [
        (0.0, 0.0),
        (0.0350, 0.0),
        (0.0385, 0.0012),
        (0.0392, 0.0040),
        (0.0395, 0.0140),
        (0.0420, 0.0890),
        (0.0420, 0.0912),
        (0.0412, 0.0920),
        (0.0398, 0.0920),
        (0.0386, 0.0910),
        (0.0382, 0.0890),
        (0.0352, 0.0148),
        (0.0330, 0.0140),
        (0.0, 0.0140),
    ]
    sb.add_lathe(name, prof, material="glass", at=at, sides=96, split=True, hidden=hidden)
    return name


def add_liquid_volume(
    sb: SceneBuilder,
    name: str,
    at: Sequence[float],
    z_bot: float,
    z_top: float,
    inner_r_fn: Any,
    material: str,
    hidden: bool = True,
) -> str:
    """Liquid volume overlapping inner glass wall by +0.15 mm with authentic concave meniscus lip."""
    r_bot = inner_r_fn(z_bot) + 0.00015
    r_top = inner_r_fn(z_top) + 0.00015
    men_h = 0.0022
    prof = [
        (0.0, z_bot),
        (r_bot * 0.96, z_bot),
        (r_bot, z_bot + 0.001),
        (r_top, z_top + men_h),
        (r_top - 0.0020, z_top + men_h * 0.40),
        (r_top - 0.0055, z_top + men_h * 0.08),
        (r_top - 0.0110, z_top),
        (0.0, z_top),
    ]
    sb.add_lathe(name, prof, material=material, at=at, sides=80, split=True, hidden=hidden)
    return name


def add_bubbles(
    sb: SceneBuilder,
    prefix: str,
    at: Sequence[float],
    z_bot: float,
    z_top: float,
    inner_r_fn: Any,
    count: int = 65,
    seed: int = 101,
    hidden: bool = True,
) -> List[str]:
    """Instanced effervescent CO2 micro-bubbles clinging to glass walls and rising to meniscus."""
    src = f"{prefix}_BubSrc"
    sb.add_sphere(src, 0.0010, [0.0, 0.0, -5.0], "bubble_air", sides=10, rings=6, hidden=True)
    rng = random.Random(seed)
    names: List[str] = []
    bx, by, bz = at
    for i in range(count):
        # Concentrate 45% right along the meniscus ring + 35% clinging to wall so clear water level reads vividly!
        u = rng.random()
        if u < 0.45:
            zl = z_top - rng.uniform(0.0002, 0.0022)
            r = inner_r_fn(zl) * rng.uniform(0.90, 0.992)
        elif u < 0.85:
            zl = rng.uniform(z_bot + 0.003, z_top - 0.002)
            r = inner_r_fn(zl) * rng.uniform(0.93, 0.990)
        else:
            zl = rng.uniform(z_bot + 0.003, z_top - 0.002)
            r = inner_r_fn(zl) * math.sqrt(rng.random()) * 0.86
        ang = rng.uniform(0.0, 2.0 * math.pi)
        sc = rng.uniform(0.55, 1.65)
        nm = f"{prefix}_B{i:03d}"
        sb.add_instance(
            nm,
            src,
            location=[bx + r * math.cos(ang), by + r * math.sin(ang), bz + zl],
            scale=[sc, sc, sc],
            hidden=hidden,
        )
        names.append(nm)
    return names


def make_beveled_ice_cube_mesh(
    sb: SceneBuilder,
    name: str,
    size: float = 0.021,
    seed: int = 1,
) -> str:
    """Create an organic rounded beveled ice cube mesh template (superellipsoid)."""
    rng = random.Random(seed)
    sides = 20
    rings = 12
    # Superellipsoid (p=4.5) gives crisp yet organically melted rounded cube edges!
    p = 4.6
    sx = size * 0.5 * rng.uniform(0.92, 1.08)
    sy = size * 0.5 * rng.uniform(0.90, 1.06)
    sz = size * 0.5 * rng.uniform(0.84, 1.02)

    def sgnpow(val: float, exp: float) -> float:
        return math.copysign(abs(val) ** exp, val)

    verts = []
    for j in range(rings + 1):
        theta = j * math.pi / rings
        st, ct = math.sin(theta), math.cos(theta)
        for i in range(sides):
            phi = i * 2.0 * math.pi / sides
            x = sx * sgnpow(st, 2.0 / p) * sgnpow(math.cos(phi), 2.0 / p)
            y = sy * sgnpow(st, 2.0 / p) * sgnpow(math.sin(phi), 2.0 / p)
            z = sz * sgnpow(ct, 2.0 / p)
            # Subtle melted face concavity on top
            if z > 0:
                z *= 1.0 - 0.08 * math.exp(-((x / sx) ** 2 + (y / sy) ** 2) * 3.0)
            verts.append([x, y, z])

    tris = []
    for j in range(rings):
        for i in range(sides):
            inext = (i + 1) % sides
            a = j * sides + i
            b = j * sides + inext
            c = (j + 1) * sides + inext
            d = (j + 1) * sides + i
            tris.append([a, d, c])
            tris.append([a, c, b])

    sb.add_mesh(
        name,
        np.array(verts, dtype=np.float32),
        np.array(tris, dtype=np.uint32),
        material="ice_cubed",
        smooth=True,
        location=[0.0, 0.0, -5.0],
        hidden=True,
    )
    return name


def make_nugget_ice_template(sb: SceneBuilder, name: str, r: float = 0.0052, h: float = 0.0115) -> str:
    """Create a bumpy frosty Sonic-style nugget ice pebble template."""
    rng = random.Random(44)
    sides = 14
    rings = 8
    verts = []
    for j in range(rings + 1):
        t = j / rings
        ang = -math.pi * 0.5 + t * math.pi
        z = (h * 0.5) * math.sin(ang)
        rr_base = r * (math.cos(ang) ** 0.45)
        for i in range(sides):
            phi = i * 2.0 * math.pi / sides
            bump = 1.0 + 0.12 * math.sin(3 * phi + j * 1.1) + rng.uniform(-0.05, 0.05)
            rr = rr_base * bump
            verts.append([rr * math.cos(phi), rr * math.sin(phi), z])
    tris = []
    for j in range(rings):
        for i in range(sides):
            inext = (i + 1) % sides
            a = j * sides + i
            b = j * sides + inext
            c = (j + 1) * sides + inext
            d = (j + 1) * sides + i
            tris.append([a, b, c])
            tris.append([a, c, d])
    sb.add_mesh(
        name,
        np.array(verts, dtype=np.float32),
        np.array(tris, dtype=np.uint32),
        material="ice_nugget",
        smooth=True,
        location=[0.0, 0.0, -5.0],
        hidden=True,
    )
    return name


def pack_ice_cubes(
    sb: SceneBuilder,
    prefix: str,
    templates: Sequence[str],
    at: Sequence[float],
    z_bot: float,
    z_top: float,
    inner_r_fn: Any,
    cube_size: float = 0.021,
    target_count: int = 16,
    seed: int = 77,
    hidden: bool = True,
) -> List[str]:
    """Non-overlapping greedy packing of beveled ice cubes rising cleanly to the waterline."""
    rng = random.Random(seed)
    placed: List[Tuple[float, float, float, float]] = []
    names: List[str] = []
    bx, by, bz = at
    rad = cube_size * 0.56

    # Layer-biased packing from top downward so upper surface is well-populated & buoyant!
    for attempt in range(target_count * 120):
        if len(placed) >= target_count:
            break
        # Favor floating near top half while still packing floor-to-meniscus
        if len(placed) < max(5, target_count // 2):
            zl = rng.uniform(max(z_bot + rad, z_top - cube_size * 1.7), z_top + cube_size * 0.16)
        else:
            zl = rng.uniform(z_bot + rad, z_top + cube_size * 0.12)
        rmax = max(0.002, inner_r_fn(min(zl, z_top)) - rad * 1.05)
        r = rmax * math.sqrt(rng.random())
        ang = rng.uniform(0.0, 2.0 * math.pi)
        x = r * math.cos(ang)
        y = r * math.sin(ang)
        ok = True
        for px, py, pz, pr in placed:
            if math.sqrt((x - px) ** 2 + (y - py) ** 2 + (zl - pz) ** 2) < (rad + pr) * 0.88:
                ok = False
                break
        if ok:
            placed.append((x, y, zl, rad))
            nm = f"{prefix}_Ice{len(placed):02d}"
            tmpl = templates[len(placed) % len(templates)]
            sc = rng.uniform(0.90, 1.08)
            sb.add_instance(
                nm,
                tmpl,
                location=[bx + x, by + y, bz + zl],
                rotation=[rng.uniform(0, 6.28), rng.uniform(0, 6.28), rng.uniform(0, 6.28)],
                scale=[sc, sc, sc],
                hidden=hidden,
            )
            names.append(nm)
    return names


def pack_nugget_ice(
    sb: SceneBuilder,
    prefix: str,
    template: str,
    at: Sequence[float],
    z_bot: float,
    z_top: float,
    inner_r_fn: Any,
    target_count: int = 135,
    seed: int = 88,
    hidden: bool = True,
) -> List[str]:
    """Dense packed nugget ice pebbles filling floor-to-rim with slight frosty dome at top (S04)."""
    rng = random.Random(seed)
    placed: List[Tuple[float, float, float]] = []
    names: List[str] = []
    bx, by, bz = at
    min_d = 0.0096

    # Populate dense upper dome first (so overhead Cam 1 sees 100% packed white pebbles!)
    for attempt in range(target_count * 140):
        if len(placed) >= target_count:
            break
        if len(placed) < 48:
            zl = rng.uniform(z_top - 0.022, z_top + 0.006)
        else:
            zl = rng.uniform(z_bot + 0.006, z_top + 0.002)
        rmax = max(0.003, inner_r_fn(min(zl, z_top)) - 0.0058)
        # Taper dome slightly if protruding above rim
        if zl > z_top:
            rmax *= max(0.2, 1.0 - (zl - z_top) / 0.010)
        r = rmax * math.sqrt(rng.random())
        ang = rng.uniform(0.0, 2.0 * math.pi)
        x = r * math.cos(ang)
        y = r * math.sin(ang)
        ok = True
        for px, py, pz in placed:
            if (x - px) ** 2 + (y - py) ** 2 + (zl - pz) ** 2 < min_d * min_d:
                ok = False
                break
        if ok:
            placed.append((x, y, zl))
            nm = f"{prefix}_Nug{len(placed):03d}"
            sx = rng.uniform(0.85, 1.20)
            sy = rng.uniform(0.85, 1.18)
            sz = rng.uniform(0.82, 1.25)
            sb.add_instance(
                nm,
                template,
                location=[bx + x, by + y, bz + zl],
                rotation=[rng.uniform(0, 6.28), rng.uniform(0, 6.28), rng.uniform(0, 6.28)],
                scale=[sx, sy, sz],
                hidden=hidden,
            )
            names.append(nm)
    return names


def add_cola_foam_head(
    sb: SceneBuilder,
    prefix: str,
    at: Sequence[float],
    z_bot: float,
    z_top: float,
    inner_r_fn: Any,
    seed: int = 312,
    hidden: bool = True,
) -> List[str]:
    """Unmistakable thick 50 mm frothy tan Diet Cola foam head reaching & doming slightly over rim (S12)."""
    names: List[str] = []
    # Main opaque frothy foam body inside glass
    r_bot = inner_r_fn(z_bot) + 0.0001
    r_top = inner_r_fn(z_top) + 0.0001
    prof = [
        (0.0, z_bot),
        (r_bot, z_bot),
        (r_top, z_top),
        (r_top * 0.85, z_top + 0.0035),
        (r_top * 0.50, z_top + 0.0055),
        (0.0, z_top + 0.0062),
    ]
    body = f"{prefix}_FoamBody"
    sb.add_lathe(body, prof, material="cola_foam", at=at, sides=72, split=False, hidden=hidden)
    names.append(body)

    # Clustered bumpy frothy bubble domes crowning the top & rim!
    src = f"{prefix}_FoamBubSrc"
    sb.add_sphere(src, 0.0042, [0.0, 0.0, -5.0], "cola_foam", sides=12, rings=8, hidden=True)
    rng = random.Random(seed)
    bx, by, bz = at
    for i in range(95):
        r = r_top * 0.90 * math.sqrt(rng.random())
        ang = rng.uniform(0.0, 2.0 * math.pi)
        dome_z = z_top + 0.0045 * (1.0 - (r / max(r_top, 1e-4)) ** 2) + rng.uniform(-0.001, 0.002)
        sc = rng.uniform(0.45, 1.35)
        nm = f"{prefix}_FB{i:03d}"
        sb.add_instance(
            nm,
            src,
            location=[bx + r * math.cos(ang), by + r * math.sin(ang), bz + dome_z],
            scale=[sc, sc, sc * 0.72],
            hidden=hidden,
        )
        names.append(nm)
    return names


def add_touchflo_water_stream(
    sb: SceneBuilder,
    prefix: str,
    z_impact: float,
    v0: float = 1.25,
    angle_fwd_deg: float = 40.0,
    hidden: bool = True,
) -> List[str]:
    """Parabolic gravity-driven aerated sparkling water stream from Touch-Flo outlet + splash drops."""
    names: List[str] = []
    ox, oy, oz = TOUCHFLO_OUTLET
    rad = math.radians(angle_fwd_deg)
    vy = -v0 * math.sin(rad)
    vz = -v0 * math.cos(rad)
    drop = max(0.015, oz - z_impact)
    g = 9.81
    t_flight = (vz + math.sqrt(vz * vz + 2.0 * g * drop)) / g
    n_pts = 28
    pts = []
    radii = []
    for k in range(n_pts):
        f = k / (n_pts - 1)
        dt = t_flight * f
        y = oy + vy * dt
        z = oz + vz * dt - 0.5 * g * dt * dt
        pts.append([ox, y, z])
        # Slightly wider aerated jet (4.8 mm -> 3.6 mm) for crisp visibility & Cam 2 air-gap diff!
        radii.append(0.0048 * (1.0 - 0.22 * f))
    st_name = f"{prefix}_Stream"
    sb.add_swept_stream(st_name, pts, radii, material="water_stream", sides=16, hidden=hidden)
    names.append(st_name)

    # Impact splash crown & glistening refractive water droplets at (ox, y_impact, z_impact)
    imp = pts[-1]
    drop_src = f"{prefix}_SplashSrc"
    sb.add_sphere(drop_src, 0.0017, [0.0, 0.0, -5.0], "water_drop", sides=10, rings=6, hidden=True)
    rng = random.Random(hash(prefix) & 0xFFFF)
    for i in range(22):
        ang = rng.uniform(0.0, 2.0 * math.pi)
        rr = rng.uniform(0.004, 0.020)
        dz = rng.uniform(0.001, 0.014)
        sc = rng.uniform(0.55, 1.35)
        nm = f"{prefix}_Spl{i:02d}"
        sb.add_instance(
            nm,
            drop_src,
            location=[imp[0] + rr * math.cos(ang), imp[1] + rr * math.sin(ang), imp[2] + dz],
            scale=[sc, sc, sc * rng.uniform(0.7, 1.5)],
            hidden=hidden,
        )
        names.append(nm)
    return names


def add_yeti_20oz(
    sb: SceneBuilder,
    prefix: str,
    at: Sequence[float],
    body_mat: str,
    height: float = 0.174,
    mouth_d: float = 0.088,
    add_handle: bool = False,
    with_ice: bool = True,
    hidden: bool = True,
) -> List[str]:
    """Authentic 20 oz Yeti Rambler (or novel tall opaque tumbler) with brushed stainless rim + interior ice."""
    names: List[str] = []
    r_top = mouth_d * 0.5
    r_bot = r_top - 0.0095  # 34.5 mm lower cup-holder base
    r_in = r_top - 0.0055
    rim_band_h = 0.012

    if not add_handle:
        # Classic Yeti stepped cup-holder contour
        coat_prof = [
            (0.0, 0.0),
            (r_bot - 0.002, 0.0),
            (r_bot, 0.004),
            (r_bot + 0.001, 0.062),
            (r_top - 0.001, 0.078),
            (r_top, height - rim_band_h),
            (r_top - 0.001, height - rim_band_h),
        ]
    else:
        # Novel smooth continuously flared Stanley-like tumbler (S09)
        coat_prof = [
            (0.0, 0.0),
            (r_bot, 0.0),
            (r_bot + 0.002, 0.006),
            (r_top, height - rim_band_h),
            (r_top - 0.001, height - rim_band_h),
        ]
    body_n = f"{prefix}_Body"
    sb.add_lathe(body_n, coat_prof, material=body_mat, at=at, sides=96, split=True, hidden=hidden)
    names.append(body_n)

    # Exposed brushed stainless steel upper rim band + full double-wall stainless interior!
    rim_prof = [
        (r_top - 0.0005, height - rim_band_h),
        (r_top + 0.0003, height - rim_band_h),
        (r_top + 0.0003, height - 0.0015),
        (r_top - 0.0008, height),
        (r_in + 0.0008, height),
        (r_in, height - 0.0018),
        (r_in - 0.006, 0.018),
        (0.0, 0.018),
    ]
    rim_n = f"{prefix}_Rim"
    sb.add_lathe(rim_n, rim_prof, material="chrome_rim", at=at, sides=96, split=True, hidden=hidden)
    names.append(rim_n)

    if add_handle:
        # Distinctive ergonomic D-handle on the -X side so S09 silhouette is unmistakable!
        hx, hy, hz = at
        h_pts = [
            [hx - r_top * 0.94, hy, hz + height - 0.032],
            [hx - r_top - 0.034, hy, hz + height - 0.036],
            [hx - r_top - 0.038, hy, hz + height - 0.088],
            [hx - r_top - 0.028, hy, hz + height - 0.125],
            [hx - r_bot * 0.95, hy, hz + height - 0.130],
        ]
        hn = f"{prefix}_Handle"
        sb.add_curve(hn, h_pts, radius=0.0075, material=body_mat, bezier=True, hidden=hidden)
        names.append(hn)

    if with_ice:
        # Visible sparkling water & floating cubed ice inside the mouth when Cam 1 looks straight down!
        z_liq = height - 0.036
        liq = add_liquid_volume(
            sb,
            f"{prefix}_Water",
            at,
            z_bot=0.022,
            z_top=z_liq,
            inner_r_fn=lambda z: r_in - 0.001,
            material="water_clear",
            hidden=hidden,
        )
        names.append(liq)
        t1 = make_beveled_ice_cube_mesh(sb, f"{prefix}_IT1", size=0.020, seed=11)
        t2 = make_beveled_ice_cube_mesh(sb, f"{prefix}_IT2", size=0.019, seed=22)
        names.extend(
            pack_ice_cubes(
                sb,
                f"{prefix}_Ice",
                [t1, t2],
                at,
                z_bot=height - 0.080,
                z_top=z_liq + 0.002,
                inner_r_fn=lambda z: r_in - 0.001,
                cube_size=0.020,
                target_count=10,
                seed=55,
                hidden=hidden,
            )
        )
    return names


def add_gripping_hand(
    sb: SceneBuilder,
    prefix: str,
    glass_at: Sequence[float],
    glass_r_fn: Any,
    hidden: bool = True,
) -> List[str]:
    """Articulated subsurface-shaded human hand gripping the front-left side of a pint glass (S11-S14).
    Positioned cleanly on the -X/-Y side so palm & curled fingers wrap the exterior wall visibly in BOTH Cam 1 & Cam 2!
    """
    names: List[str] = []
    gx, gy, gz = glass_at
    z_mid = gz + 0.088

    # Wrist & continuous forearm extending naturally OFF-FRAME toward person standing at sink (-X, -Y)
    p_fore = [gx - 0.360, gy - 0.210, z_mid - 0.040]
    p_wrist = [gx - 0.090, gy - 0.058, z_mid - 0.010]
    p_palm_c = [gx - 0.050, gy - 0.036, z_mid - 0.002]
    sb.add_capsule(f"{prefix}_Forearm", p_fore, p_wrist, 0.033, 0.023, "human_skin", hidden=hidden)
    sb.add_capsule(f"{prefix}_PalmCore", p_wrist, p_palm_c, 0.023, 0.024, "human_skin", hidden=hidden)
    names.extend([f"{prefix}_Forearm", f"{prefix}_PalmCore"])

    # Sculpted palm knuckle ridge outside glass perimeter
    p_knuck_top = [gx - 0.044, gy - 0.034, z_mid + 0.026]
    p_knuck_bot = [gx - 0.046, gy - 0.030, z_mid - 0.028]
    sb.add_capsule(f"{prefix}_PalmEdge", p_knuck_bot, p_knuck_top, 0.015, 0.016, "human_skin", hidden=hidden)
    names.append(f"{prefix}_PalmEdge")

    # 4 Articulated Curled Fingers wrapping around the outer (-X -> +Y) glass wall with clean exterior clearance!
    finger_specs = [
        ("Index",  +0.026, 0.0092, [225, 192, 155, 125]),
        ("Middle", +0.007, 0.0095, [228, 194, 154, 120]),
        ("Ring",   -0.012, 0.0088, [230, 196, 158, 128]),
        ("Pinky",  -0.029, 0.0076, [232, 200, 166, 140]),
    ]
    for fname, dz, r_f, angs_deg in finger_specs:
        zf = z_mid + dz
        r_glass = glass_r_fn(zf - gz) + 0.0042 + r_f * 0.98
        pts = []
        for idx, a_deg in enumerate(angs_deg):
            ar = math.radians(a_deg)
            rr = r_glass + (0.005 if idx == 0 else 0.0)
            pts.append([gx + rr * math.cos(ar), gy + rr * math.sin(ar), zf + (0.002 if idx == 3 else 0.0)])
        radii = [r_f, r_f * 0.90, r_f * 0.82, r_f * 0.72]
        for s in range(3):
            nm = f"{prefix}_{fname}_S{s}"
            sb.add_capsule(nm, pts[s], pts[s + 1], radii[s], radii[s + 1], "human_skin", sides=16, cap_rings=4, hidden=hidden)
            names.append(nm)
        # Subtle fingernail on dorsal outer surface of distal phalanx
        tip = np.asarray(pts[3])
        prev = np.asarray(pts[2])
        out_dir = normalize([tip[0] - gx, tip[1] - gy, 0.0])
        nail_p = (0.35 * prev + 0.65 * tip) + out_dir * (radii[3] * 0.85)
        nm_nail = f"{prefix}_{fname}_Nail"
        sb.add_sphere(nm_nail, radii[3] * 0.62, nail_p, "fingernail", sides=10, rings=6, scale=[1.0, 1.0, 0.65], hidden=hidden)
        names.append(nm_nail)

    # Opposing Thumb wrapping around the NEAR-FRONT (-Y / +X) glass wall (highly visible in Cam 1 & Cam 2!)
    zt = z_mid + 0.014
    r_gt = glass_r_fn(zt - gz) + 0.0042 + 0.0096
    thumb_pts = [
        [gx - 0.044, gy - 0.048, z_mid - 0.010],
        [gx + r_gt * math.cos(math.radians(-105)), gy + r_gt * math.sin(math.radians(-105)), zt - 0.004],
        [gx + r_gt * math.cos(math.radians(-68)),  gy + r_gt * math.sin(math.radians(-68)),  zt + 0.004],
        [gx + r_gt * math.cos(math.radians(-40)),  gy + r_gt * math.sin(math.radians(-40)),  zt + 0.010],
    ]
    t_rad = [0.0135, 0.0108, 0.0096, 0.0082]
    for s in range(3):
        nm = f"{prefix}_Thumb_S{s}"
        sb.add_capsule(nm, thumb_pts[s], thumb_pts[s + 1], t_rad[s], t_rad[s + 1], "human_skin", sides=16, cap_rings=4, hidden=hidden)
        names.append(nm)
    return names


def add_cupped_bare_hand(sb: SceneBuilder, prefix: str, center: Sequence[float], hidden: bool = True) -> List[str]:
    """Bare human hand held palm-up & cupped right under Touch-Flo running water over sink (S15 TRAP 1)."""
    names: List[str] = []
    cx, cy, cz = center
    # Wrist & continuous forearm extending off-frame toward -X, -Y
    p_fore = [cx - 0.380, cy - 0.110, cz + 0.035]
    p_wrist = [cx - 0.078, cy - 0.018, cz + 0.008]
    sb.add_capsule(f"{prefix}_Fore", p_fore, p_wrist, 0.033, 0.023, "human_skin", hidden=hidden)
    names.append(f"{prefix}_Fore")
    # Smooth fleshy palm cushion blending wrist & palmar rays seamlessly
    sb.add_sphere(
        f"{prefix}_PalmPad",
        0.042,
        [cx - 0.032, cy, cz + 0.001],
        "human_skin",
        sides=24,
        rings=14,
        scale=[1.12, 0.95, 0.36],
        hidden=hidden,
    )
    names.append(f"{prefix}_PalmPad")

    # Cupped palm composed of 4 overlapping smooth palmar rays creating a concave bowl!
    palm_rays = [
        (-0.024, +0.006, 0.0145),
        (-0.008, -0.001, 0.0150),
        (+0.009, -0.001, 0.0150),
        (+0.025, +0.007, 0.0138),
    ]
    for k, (dy, dz, rad) in enumerate(palm_rays):
        p0 = [cx - 0.068, cy + dy * 0.72, cz + 0.005 + dz]
        p1 = [cx + 0.008, cy + dy, cz - 0.002 + dz]
        nm = f"{prefix}_Palm{k}"
        sb.add_capsule(nm, p0, p1, rad, rad * 0.92, "human_skin", sides=16, cap_rings=4, hidden=hidden)
        names.append(nm)

    # 4 slightly curved upward fingers extending +X across the cupped bowl
    f_specs = [
        ("Index",  -0.026, 0.068, 0.0090, +0.007),
        ("Middle", -0.009, 0.076, 0.0094,  0.000),
        ("Ring",   +0.009, 0.072, 0.0088, +0.001),
        ("Pinky",  +0.026, 0.058, 0.0076, +0.008),
    ]
    for fname, dy, flen, r_f, z_off in f_specs:
        base = [cx + 0.006, cy + dy, cz + z_off]
        j1 = [cx + 0.006 + flen * 0.38, cy + dy * 1.05, cz + z_off + 0.004]
        j2 = [cx + 0.006 + flen * 0.72, cy + dy * 1.08, cz + z_off + 0.014]
        tip = [cx + 0.006 + flen * 0.96, cy + dy * 1.06, cz + z_off + 0.026]
        pts = [base, j1, j2, tip]
        rads = [r_f, r_f * 0.90, r_f * 0.80, r_f * 0.68]
        for s in range(3):
            nm = f"{prefix}_{fname}_S{s}"
            sb.add_capsule(nm, pts[s], pts[s + 1], rads[s], rads[s + 1], "human_skin", sides=14, cap_rings=4, hidden=hidden)
            names.append(nm)
        # Fingernail on underside/dorsal tip
        nm_n = f"{prefix}_{fname}_Nail"
        sb.add_sphere(nm_n, rads[3] * 0.60, [tip[0] + 0.002, tip[1], tip[2] - 0.003], "fingernail", sides=10, rings=6, hidden=hidden)
        names.append(nm_n)

    # Thumb curled along the near (-Y) rim of the cupped hand
    t_pts = [
        [cx - 0.055, cy - 0.024, cz + 0.010],
        [cx - 0.024, cy - 0.044, cz + 0.016],
        [cx + 0.010, cy - 0.048, cz + 0.024],
        [cx + 0.032, cy - 0.042, cz + 0.031],
    ]
    t_rads = [0.0135, 0.0110, 0.0095, 0.0080]
    for s in range(3):
        nm = f"{prefix}_Thumb_S{s}"
        sb.add_capsule(nm, t_pts[s], t_pts[s + 1], t_rads[s], t_rads[s + 1], "human_skin", sides=14, cap_rings=4, hidden=hidden)
        names.append(nm)

    # Glossy water pool caught right inside the cupped palm!
    nm_pool = f"{prefix}_PalmPool"
    sb.add_cylinder(nm_pool, 0.028, 0.003, [cx - 0.008, cy, cz + 0.012], "water_clear", sides=32, hidden=hidden)
    names.append(nm_pool)
    return names


def add_kitchen_sponge(sb: SceneBuilder, prefix: str, at: Sequence[float], hidden: bool = True) -> List[str]:
    """Unmistakable 115x70x30 mm two-tone bright-yellow porous foam + dark-green scrub kitchen sponge (S16)."""
    names: List[str] = []
    sx, sy, sz = at
    rz = math.radians(24.0)
    # Dark-green fibrous scrub pad layer (bottom 10 mm, slightly wider 3 mm lip so BOTH Cam 1 & Cam 2 see green + yellow!)
    g_name = f"{prefix}_GreenScrub"
    sb.add_box(
        g_name,
        [0.120, 0.076, 0.010],
        [sx, sy, sz + 0.005],
        "sponge_green",
        bevel=0.0025,
        bevel_segments=3,
        rotation=[0.0, 0.0, rz],
        hidden=hidden,
    )
    names.append(g_name)
    # Bright-yellow porous cellulose foam top block (21 mm thick)
    y_name = f"{prefix}_YellowFoam"
    sb.add_box(
        y_name,
        [0.114, 0.068, 0.021],
        [sx, sy, sz + 0.010 + 0.0105],
        "sponge_yellow",
        bevel=0.0045,
        bevel_segments=4,
        rotation=[0.0, 0.0, rz],
        hidden=hidden,
    )
    names.append(y_name)
    # Also add a crisp green strip corner detail / wet water droplets on grate around sponge
    d_src = f"{prefix}_WetDropSrc"
    sb.add_sphere(d_src, 0.0025, [0.0, 0.0, -5.0], "water_clear", sides=10, rings=6, hidden=True)
    rng = random.Random(1616)
    for i in range(10):
        ang = rng.uniform(0, 6.28)
        rr = rng.uniform(0.055, 0.078)
        nm = f"{prefix}_Drop{i:02d}"
        sb.add_instance(nm, d_src, location=[sx + rr * math.cos(ang), sy + rr * math.sin(ang), sz + 0.0008], scale=[1.3, 1.3, 0.35], hidden=hidden)
        names.append(nm)
    return names


def add_dog_bowl(sb: SceneBuilder, prefix: str, at: Sequence[float], hidden: bool = True) -> List[str]:
    """Wide low brushed stainless steel pet/dog water bowl (Ø165x52 mm) with black rubber base ring & paw emblem (S18)."""
    names: List[str] = []
    # Flared stainless steel bowl shell (D_base = 165 mm, D_rim = 148 mm, H = 52 mm -> D/H = 3.2!)
    prof = [
        (0.0, 0.003),
        (0.078, 0.003),
        (0.0825, 0.005),
        (0.0745, 0.049),
        (0.0760, 0.051),
        (0.0740, 0.0525),
        (0.0715, 0.0515),
        (0.0705, 0.048),
        (0.0680, 0.007),
        (0.0, 0.007),
    ]
    bowl = f"{prefix}_SteelBowl"
    sb.add_lathe(bowl, prof, material="steel_brushed", at=at, sides=96, split=True, hidden=hidden)
    names.append(bowl)

    # Thick black non-slip rubber base ring around perimeter (9 mm tall classic dog bowl signature!)
    rub_prof = [
        (0.079, 0.0),
        (0.0865, 0.0),
        (0.0868, 0.0095),
        (0.0825, 0.0110),
        (0.079, 0.0095),
    ]
    rub = f"{prefix}_RubberRing"
    sb.add_lathe(rub, rub_prof, material="baffle_black", at=at, sides=96, split=True, hidden=hidden)
    names.append(rub)

    # Also add a bold dark charcoal dog-bone / paw print emblem right inside bottom of bowl (visible looking down in Cam 1!)
    bx, by, bz = at
    sb.add_sphere(f"{prefix}_InnerPawMain", 0.015, [bx, by, bz + 0.0082], "emblem_dark", sides=18, rings=10, scale=[1.15, 0.95, 0.12], hidden=hidden)
    names.append(f"{prefix}_InnerPawMain")
    for k, (px, py) in enumerate(((-0.020, -0.016), (-0.007, -0.024), (0.007, -0.024), (0.020, -0.016))):
        nm = f"{prefix}_InnerPawToe{k}"
        sb.add_sphere(nm, 0.0068, [bx + px, by + py, bz + 0.0082], "emblem_dark", sides=14, rings=8, scale=[0.95, 1.15, 0.12], hidden=hidden)
        names.append(nm)

    # Plain water filling the wide bowl up to H = 41 mm
    w_name = add_liquid_volume(
        sb,
        f"{prefix}_Water",
        at,
        z_bot=0.008,
        z_top=0.041,
        inner_r_fn=lambda z: 0.068 + (0.0705 - 0.068) * ((z - 0.007) / 0.041),
        material="water_clear",
        hidden=hidden,
    )
    names.append(w_name)

    # Crisp dark embossed PAW PRINT emblem on front-facing flank (+Y / toward Cam 2 at Y=-0.042!)
    # Wait: Cam 2 is at Y = -0.042 looking toward -Y, so the bowl side facing Cam 2 is at +Y (angle = +90 deg)!
    bx, by, bz = at
    paw_y = by + 0.0785
    paw_z = bz + 0.025
    # Main pad + 4 toe beans cleanly sitting on the sloped bowl flank facing Cam 2
    pads = [
        ("Main",  0.000, -0.003, 0.0070),
        ("Toe1", -0.009, +0.005, 0.0034),
        ("Toe2", -0.003, +0.008, 0.0036),
        ("Toe3", +0.003, +0.008, 0.0036),
        ("Toe4", +0.009, +0.005, 0.0034),
    ]
    for pname, dx, dz, pr in pads:
        # Bowl radius at paw_z + dz
        zl = 0.025 + dz
        rb = 0.0825 + (0.0745 - 0.0825) * ((zl - 0.005) / 0.044)
        nm = f"{prefix}_Paw_{pname}"
        sb.add_sphere(nm, pr, [bx + dx, by + rb + 0.0002, bz + zl], "emblem_dark", sides=14, rings=8, scale=[1.0, 0.35, 1.0], hidden=hidden)
        names.append(nm)
    return names


def add_dinner_plate(sb: SceneBuilder, prefix: str, at: Sequence[float], hidden: bool = True) -> List[str]:
    """Large Ø240 mm white glazed ceramic dinner plate with blue rim pinstripe tilted under tap (S17)."""
    names: List[str] = []
    # Classic dinner plate profile: wide flat central well + curved raised outer rim
    prof = [
        (0.0, 0.0),
        (0.072, 0.0),
        (0.078, 0.002),
        (0.118, 0.017),
        (0.120, 0.019),
        (0.119, 0.022),
        (0.115, 0.022),
        (0.078, 0.007),
        (0.070, 0.005),
        (0.0, 0.005),
    ]
    rot = [math.radians(-26.0), math.radians(14.0), 0.0]
    p_name = f"{prefix}_Plate"
    sb.add_lathe(p_name, prof, material="ceramic_white", at=at, sides=96, split=True, rotation=rot, hidden=hidden)
    names.append(p_name)

    # Classic blue ceramic rim pinstripe (makes white plate instantly pop against bright stainless sink!)
    band_prof = [
        (0.106, 0.0178),
        (0.112, 0.0200),
        (0.112, 0.0208),
        (0.106, 0.0186),
    ]
    b_name = f"{prefix}_RimStripe"
    sb.add_lathe(b_name, band_prof, material="ceramic_blue_band", at=at, sides=96, split=True, rotation=rot, hidden=hidden)
    names.append(b_name)
    return names


def add_water_pitcher(sb: SceneBuilder, prefix: str, at: Sequence[float], hidden: bool = True) -> List[str]:
    """Large 2.0 L clear glass water pitcher (Ø135x205 mm) with pronounced V-spout, large C-handle & water (S20)."""
    names: List[str] = []
    H = 0.205
    r_bot = 0.066
    r_top = 0.064
    # Spout faces +Y / +X direction slightly so BOTH Cam 1 & Cam 2 see the unmistakable triangular pouring spout!
    spout_angle = math.radians(-115.0)  # points toward front-left (-X, -Y)

    def spout_fn(r: float, z: float, ang: float) -> float:
        if r < 0.010 or z < H - 0.065:
            return r
        # Smooth upward flare into a pronounced +28 mm triangular pouring lip!
        zt = max(0.0, (z - (H - 0.065)) / 0.065) ** 1.6
        da = math.atan2(math.sin(ang - spout_angle), math.cos(ang - spout_angle))
        angular = math.exp(-((da / 0.34) ** 2))
        return r + 0.028 * zt * angular

    prof = [
        (0.0, 0.0),
        (r_bot - 0.004, 0.0),
        (r_bot, 0.004),
        (r_bot + 0.003, 0.050),
        (r_top + 0.002, 0.130),
        (r_top, 0.175),
        (r_top + 0.002, H - 0.003),
        (r_top, H),
        (r_top - 0.004, H),
        (r_top - 0.0045, 0.175),
        (r_top - 0.0025, 0.130),
        (r_bot - 0.0015, 0.050),
        (r_bot - 0.0045, 0.012),
        (0.0, 0.012),
    ]
    body = f"{prefix}_Body"
    sb.add_lathe(body, prof, material="glass", at=at, sides=96, split=False, spout_fn=spout_fn, hidden=hidden)
    names.append(body)

    # Large solid glass C-handle opposite the pouring spout (angle = spout_angle + pi = +65 deg)
    hx, hy, hz = at
    ha = spout_angle + math.pi
    ch, sh = math.cos(ha), math.sin(ha)
    handle_pts = [
        [hx + (r_top - 0.002) * ch, hy + (r_top - 0.002) * sh, hz + 0.172],
        [hx + (r_top + 0.044) * ch, hy + (r_top + 0.044) * sh, hz + 0.168],
        [hx + (r_top + 0.052) * ch, hy + (r_top + 0.052) * sh, hz + 0.108],
        [hx + (r_top + 0.042) * ch, hy + (r_top + 0.042) * sh, hz + 0.046],
        [hx + (r_bot - 0.002) * ch, hy + (r_bot - 0.002) * sh, hz + 0.038],
    ]
    hn = f"{prefix}_Handle"
    sb.add_curve(hn, handle_pts, radius=0.0085, material="glass", bezier=True, hidden=hidden)
    names.append(hn)

    # White etched 0.5L / 1.0L / 1.5L / 2.0L measurement rings along front-facing side (visually shouts PITCHER!)
    for idx, z_tick in enumerate((0.055, 0.098, 0.141, 0.180)):
        t_pts = []
        for k in range(7):
            a = math.radians(15.0 + k * 8.0)  # visible to Cam 2!
            t_pts.append([hx + (r_top + 0.0025) * math.cos(a), hy + (r_top + 0.0025) * math.sin(a), hz + z_tick])
        tn = f"{prefix}_Tick{idx}"
        sb.add_curve(tn, t_pts, radius=0.0014, material="etched_white", bezier=False, hidden=hidden)
        names.append(tn)

    # Plain water inside pitcher (~65% full, z = 0.135)
    w_name = add_liquid_volume(
        sb,
        f"{prefix}_Water",
        at,
        z_bot=0.013,
        z_top=0.135,
        inner_r_fn=lambda z: r_top - 0.0042,
        material="water_clear",
        hidden=hidden,
    )
    names.append(w_name)
    return names


def add_pouring_carafe(sb: SceneBuilder, prefix: str, target_mouth: Sequence[float], hidden: bool = True) -> List[str]:
    """Tilted green-glass sparkling-water bottle/carafe pouring a stream into Matte Black Yeti (S10 Mode B)."""
    names: List[str] = []
    mx, my, mz = target_mouth
    # Spout exits clearly in upper-left/right of Yeti mouth and pours straight down into mouth!
    spout = [mx + 0.032, my - 0.010, mz + 0.044]
    prof = [
        (0.0, 0.0), (0.035, 0.0), (0.037, 0.006), (0.037, 0.115),
        (0.016, 0.165), (0.014, 0.198), (0.017, 0.203), (0.013, 0.205),
        (0.012, 0.165), (0.033, 0.115), (0.033, 0.008), (0.0, 0.008),
    ]
    tilt = math.radians(-64.0)
    L_bot = 0.205
    base_pos = [spout[0] - L_bot * math.sin(tilt), spout[1], spout[2] - L_bot * math.cos(tilt)]
    bn = f"{prefix}_Bottle"
    sb.add_lathe(bn, prof, material="bottle_green_glass", at=base_pos, sides=64, split=True, rotation=[0.0, tilt, 0.0], hidden=hidden)
    names.append(bn)

    w_prof = [(0.0, 0.010), (0.0325, 0.010), (0.0325, 0.112), (0.012, 0.165), (0.0115, 0.195), (0.0, 0.195)]
    wn = f"{prefix}_BottleWater"
    sb.add_lathe(wn, w_prof, material="water_clear", at=base_pos, sides=48, split=True, rotation=[0.0, tilt, 0.0], hidden=hidden)
    names.append(wn)

    # Active pouring sparkling water arc from bottle lip straight down into Yeti mouth!
    pts = []
    radii = []
    for k in range(20):
        f = k / 19.0
        px = spout[0] * (1.0 - f) + mx * f - 0.008 * math.sin(math.pi * f)
        py = spout[1] * (1.0 - f) + my * f
        pz = spout[2] - 0.010 * f - 0.088 * (f * f)
        pts.append([px, py, pz])
        radii.append(0.0046 * (1.0 - 0.20 * f))
    sn = f"{prefix}_PourStream"
    sb.add_swept_stream(sn, pts, radii, material="water_stream", sides=16, hidden=hidden)
    names.append(sn)
    return names


# =============================================================================
# CHUNK BUILDERS (6 BALANCED MULTI-FRAME CHUNKS = 44 TOTAL VIEWS)
# =============================================================================

def _visibility_updates(all_groups: Dict[str, List[str]], visible_keys: Sequence[str]) -> List[Dict[str, Any]]:
    vis = set(visible_keys)
    updates: List[Dict[str, Any]] = []
    for key, names in all_groups.items():
        hide = key not in vis
        for nm in names:
            updates.append({"name": nm, "hidden": hide})
    return updates


def build_chunk_0_counter_clear(samples: int) -> Tuple[Path, Path]:
    """Chunk 0 (8 frames): S01, S02, S03, S04 (Countertop Quartz + Clear Pint Glass, Cam 1 & Cam 2)."""
    sb = SceneBuilder(samples=samples, seed=101, world_hex="#F4EFE7", world_strength=0.05)
    register_common_materials(sb)
    env_groups = build_countertop_environment(sb, counter_mat="quartz")
    add_studio_kitchen_lights(sb, prefix="L0", mode="day")

    cup_at = [0.0, -0.118, COUNTER_TRAY_Z]
    # Shared pint glass visible across S01-S04
    add_pint_glass(sb, "Pint_Glass", cup_at, hidden=False)

    # Ice templates
    ic1 = make_beveled_ice_cube_mesh(sb, "IceCube_T1", size=0.022, seed=1)
    ic2 = make_beveled_ice_cube_mesh(sb, "IceCube_T2", size=0.020, seed=2)
    ic3 = make_beveled_ice_cube_mesh(sb, "IceCube_T3", size=0.023, seed=3)
    nug = make_nugget_ice_template(sb, "Nugget_T1")

    groups: Dict[str, List[str]] = dict(env_groups)

    # S01: 25% fill (~42 mm liquid height inside 135 mm usable interior), no ice
    groups["S01"] = [
        add_liquid_volume(sb, "S01_Water", cup_at, 0.0105, 0.044, pint_glass_inner_r, "water_clear", hidden=True),
        *add_bubbles(sb, "S01_B", cup_at, 0.011, 0.043, pint_glass_inner_r, count=55, seed=11, hidden=True),
    ]
    # S02: 50% fill (~77 mm liquid height), no ice
    groups["S02"] = [
        add_liquid_volume(sb, "S02_Water", cup_at, 0.0105, 0.079, pint_glass_inner_r, "water_clear", hidden=True),
        *add_bubbles(sb, "S02_B", cup_at, 0.011, 0.078, pint_glass_inner_r, count=75, seed=22, hidden=True),
    ]
    # S03: 75% fill (~112 mm liquid height) + packed cubed ice
    groups["S03"] = [
        add_liquid_volume(sb, "S03_Water", cup_at, 0.0105, 0.112, pint_glass_inner_r, "water_clear", hidden=True),
        *pack_ice_cubes(sb, "S03", [ic1, ic2, ic3], cup_at, 0.018, 0.113, pint_glass_inner_r, cube_size=0.021, target_count=19, seed=33, hidden=True),
        *add_bubbles(sb, "S03_B", cup_at, 0.011, 0.111, pint_glass_inner_r, count=65, seed=34, hidden=True),
    ]
    # S04: 100% fill (~142 mm) + densely packed frosty nugget ice!
    groups["S04"] = [
        add_liquid_volume(sb, "S04_Water", cup_at, 0.0105, 0.138, pint_glass_inner_r, "water_clear", hidden=True),
        *pack_nugget_ice(sb, "S04", nug, cup_at, 0.014, 0.143, pint_glass_inner_r, target_count=150, seed=44, hidden=True),
        *add_bubbles(sb, "S04_B", cup_at, 0.011, 0.137, pint_glass_inner_r, count=45, seed=45, hidden=True),
    ]

    c1_tgt = camera_target(COUNTER_CAM1_POS, COUNTER_FWD_XY, 14.0)
    c2_tgt = camera_target(COUNTER_CAM2_POS, COUNTER_FWD_XY, 38.0)
    foc = [0.0, -0.118, COUNTER_TRAY_Z + 0.095]

    for sid in ("S01", "S02", "S03", "S04"):
        sb.add_frame(
            RENDERS_DIR / f"{sid}_cam1.png",
            COUNTER_CAM1_POS,
            c1_tgt,
            updates=_visibility_updates(groups, [sid, "baffle_cam1"]),
            focus=foc,
        )
        sb.add_frame(
            RENDERS_DIR / f"{sid}_cam2.png",
            COUNTER_CAM2_POS,
            c2_tgt,
            updates=_visibility_updates(groups, [sid, "baffle_cam2"]),
            focus=foc,
        )
    return sb.write(SCENES_DIR / "chunk_0_counter_clear.scene.json")


def build_chunk_1_counter_stress(samples: int) -> Tuple[Path, Path]:
    """Chunk 1 (6 frames): S05 (Oak + Heavy Rocks Glass), S06 (Dim 15 lux Evening), S07 (Harsh 5800K Glare)."""
    sb = SceneBuilder(samples=samples, seed=202, world_hex="#F4EFE7", world_strength=0.05)
    register_common_materials(sb)
    env_groups = build_countertop_environment(sb, counter_mat="quartz")

    # Add oak counter top overlay that swaps in exclusively for S05!
    sb.add_box("Oak_Overlay", [1.20, 0.90, 0.002], [0.0, -0.10, 0.0012], "oak", hidden=True)

    day_lights = add_studio_kitchen_lights(sb, prefix="L_Day", mode="day")
    dim_lights = add_studio_kitchen_lights(sb, prefix="L_Dim", mode="dim")
    glare_lights = add_studio_kitchen_lights(sb, prefix="L_Glare", mode="glare")

    cup_at = [0.0, -0.118, COUNTER_TRAY_Z]
    ic_big1 = make_beveled_ice_cube_mesh(sb, "BigCube_T1", size=0.028, seed=51)
    ic_big2 = make_beveled_ice_cube_mesh(sb, "BigCube_T2", size=0.026, seed=52)
    ic_std1 = make_beveled_ice_cube_mesh(sb, "StdCube_T1", size=0.021, seed=61)
    ic_std2 = make_beveled_ice_cube_mesh(sb, "StdCube_T2", size=0.020, seed=62)

    groups: Dict[str, List[str]] = dict(env_groups)
    groups["oak"] = ["Oak_Overlay"]
    groups["day_lights"] = day_lights
    groups["dim_lights"] = dim_lights
    groups["glare_lights"] = glare_lights

    # S05: Heavy Rocks Glass (Ø84x92 mm, 3.8 mm wall, 14 mm base) + large cubes on oak butcher block!
    groups["S05"] = [
        add_rocks_glass(sb, "S05_RocksGlass", cup_at, hidden=True),
        add_liquid_volume(sb, "S05_Water", cup_at, 0.0145, 0.072, rocks_glass_inner_r, "water_clear", hidden=True),
        *pack_ice_cubes(sb, "S05", [ic_big1, ic_big2], cup_at, 0.020, 0.074, rocks_glass_inner_r, cube_size=0.027, target_count=7, seed=55, hidden=True),
        *add_bubbles(sb, "S05_B", cup_at, 0.015, 0.071, rocks_glass_inner_r, count=48, seed=56, hidden=True),
    ]

    # S06 & S07 share S03 pint glass + cubed ice geometry under extreme lighting
    groups["pint_s03"] = [
        add_pint_glass(sb, "S067_Pint", cup_at, hidden=True),
        add_liquid_volume(sb, "S067_Water", cup_at, 0.0105, 0.112, pint_glass_inner_r, "water_clear", hidden=True),
        *pack_ice_cubes(sb, "S067", [ic_std1, ic_std2], cup_at, 0.018, 0.113, pint_glass_inner_r, cube_size=0.021, target_count=18, seed=66, hidden=True),
        *add_bubbles(sb, "S067_B", cup_at, 0.011, 0.111, pint_glass_inner_r, count=55, seed=67, hidden=True),
    ]
    # Darken enclosing shadow box around S06 so world_strength=0.26 doesn't wash out the 15 lux dim evening look!
    sb.add_box("DimBox_Top", [1.3, 1.3, 0.01], [0.0, -0.10, 0.55], "baffle_black", hidden=True, camera=False)
    sb.add_box("DimBox_Left", [0.01, 1.3, 0.70], [-0.62, -0.10, 0.25], "baffle_black", hidden=True, camera=False)
    sb.add_box("DimBox_Right", [0.01, 1.3, 0.70], [0.62, -0.10, 0.25], "baffle_black", hidden=True, camera=False)
    sb.add_box("DimBox_Front", [1.3, 0.01, 0.70], [0.0, -0.65, 0.25], "baffle_black", hidden=True, camera=False)
    groups["dim_enclosure"] = ["DimBox_Top", "DimBox_Left", "DimBox_Right", "DimBox_Front"]

    c1_tgt = camera_target(COUNTER_CAM1_POS, COUNTER_FWD_XY, 14.0)
    c2_tgt = camera_target(COUNTER_CAM2_POS, COUNTER_FWD_XY, 38.0)

    # S05
    for cam_name, pos, tgt, bkey in (("cam1", COUNTER_CAM1_POS, c1_tgt, "baffle_cam1"), ("cam2", COUNTER_CAM2_POS, c2_tgt, "baffle_cam2")):
        sb.add_frame(
            RENDERS_DIR / f"S05_{cam_name}.png",
            pos,
            tgt,
            updates=_visibility_updates(groups, ["S05", "oak", "day_lights", bkey]),
            focus=[0.0, -0.118, COUNTER_TRAY_Z + 0.055],
        )
    # S06 (Dim 15 lux evening kitchen)
    for cam_name, pos, tgt, bkey in (("cam1", COUNTER_CAM1_POS, c1_tgt, "baffle_cam1"), ("cam2", COUNTER_CAM2_POS, c2_tgt, "baffle_cam2")):
        sb.add_frame(
            RENDERS_DIR / f"S06_{cam_name}.png",
            pos,
            tgt,
            updates=_visibility_updates(groups, ["pint_s03", "dim_lights", "dim_enclosure", bkey]),
            focus=[0.0, -0.118, COUNTER_TRAY_Z + 0.095],
        )
    # S07 (Harsh 5800K raking sunlight glare)
    for cam_name, pos, tgt, bkey in (("cam1", COUNTER_CAM1_POS, c1_tgt, "baffle_cam1"), ("cam2", COUNTER_CAM2_POS, c2_tgt, "baffle_cam2")):
        sb.add_frame(
            RENDERS_DIR / f"S07_{cam_name}.png",
            pos,
            tgt,
            updates=_visibility_updates(groups, ["pint_s03", "glare_lights", bkey]),
            focus=[0.0, -0.118, COUNTER_TRAY_Z + 0.095],
        )
    return sb.write(SCENES_DIR / "chunk_1_counter_stress.scene.json")


def build_chunk_2_counter_opaque_and_traps(samples: int) -> Tuple[Path, Path]:
    """Chunk 2 (10 frames): S08 (Navy Yeti), S09 (Novel Terracotta Tumbler), S10 (Matte Black Yeti Mode B),
    S16 (Yellow/Green Kitchen Sponge), S18 (Stainless Dog Bowl)."""
    sb = SceneBuilder(samples=samples, seed=303, world_hex="#F4EFE7", world_strength=0.05)
    register_common_materials(sb)
    env_groups = build_countertop_environment(sb, counter_mat="quartz")
    add_studio_kitchen_lights(sb, prefix="L2", mode="day")

    # Subtle warm-neutral front fill light so Navy Yeti blue hue & dog bowl paw emblem read vividly!
    sb.add_area_light("L2_FrontSoft", [0.0, -0.55, 0.30], [0.0, -0.12, 0.11], energy=2.5, size=0.45, color="#FFF8EE")

    groups: Dict[str, List[str]] = dict(env_groups)
    yeti_at = [0.0, -0.120, COUNTER_TRAY_Z]

    # S08: Derek's 20 oz Navy Yeti (#18335E, H=174 mm, stainless rim, ice inside)
    groups["S08"] = add_yeti_20oz(sb, "S08_NavyYeti", yeti_at, body_mat="yeti_navy", height=0.174, mouth_d=0.088, add_handle=False, with_ice=True, hidden=True)

    # S09: Novel unfingerprinted 180 mm Terracotta/Coral tumbler with side D-handle
    groups["S09"] = add_yeti_20oz(sb, "S09_NovelTumbler", yeti_at, body_mat="tumbler_terracotta", height=0.180, mouth_d=0.090, add_handle=True, with_ice=True, hidden=True)

    # S10: Matte Black 20 oz Yeti on scale tray + active sparkling water carafe pouring in!
    groups["S10"] = [
        *add_yeti_20oz(sb, "S10_BlackYeti", yeti_at, body_mat="yeti_black", height=0.174, mouth_d=0.088, add_handle=False, with_ice=True, hidden=True),
        *add_pouring_carafe(sb, "S10_Carafe", [yeti_at[0], yeti_at[1], COUNTER_TRAY_Z + 0.174], hidden=True),
    ]

    # S16: Wet Yellow/Green Kitchen Sponge (115x70x30 mm) on slatted stainless scale tray
    groups["S16"] = add_kitchen_sponge(sb, "S16_Sponge", [0.0, -0.118, COUNTER_TRAY_Z], hidden=True)

    # S18: Wide Brushed Stainless Dog/Pet Bowl (Ø165x52 mm) full of plain water on tray
    groups["S18"] = add_dog_bowl(sb, "S18_DogBowl", [0.0, -0.114, COUNTER_TRAY_Z], hidden=True)

    c1_tgt = camera_target(COUNTER_CAM1_POS, COUNTER_FWD_XY, 14.0)
    c2_tgt = camera_target(COUNTER_CAM2_POS, COUNTER_FWD_XY, 38.0)

    focus_map = {
        "S08": [0.0, -0.120, COUNTER_TRAY_Z + 0.135],
        "S09": [0.0, -0.120, COUNTER_TRAY_Z + 0.140],
        "S10": [0.0, -0.120, COUNTER_TRAY_Z + 0.145],
        "S16": [0.0, -0.118, COUNTER_TRAY_Z + 0.020],
        "S18": [0.0, -0.114, COUNTER_TRAY_Z + 0.032],
    }

    for sid in ("S08", "S09", "S10", "S16", "S18"):
        sb.add_frame(
            RENDERS_DIR / f"{sid}_cam1.png",
            COUNTER_CAM1_POS,
            c1_tgt,
            updates=_visibility_updates(groups, [sid, "baffle_cam1"]),
            focus=focus_map[sid],
        )
        sb.add_frame(
            RENDERS_DIR / f"{sid}_cam2.png",
            COUNTER_CAM2_POS,
            c2_tgt,
            updates=_visibility_updates(groups, [sid, "baffle_cam2"]),
            focus=focus_map[sid],
        )
    return sb.write(SCENES_DIR / "chunk_2_counter_opaque_traps.scene.json")


def build_chunk_3_sink_mode_a_part1(samples: int) -> Tuple[Path, Path]:
    """Chunk 3 (6 frames): S11 (Diet Mtn Dew hand-held 18mm off-center) & S12 (Diet Cola + 50mm tan foam head),
    including pre-pour Cam 2 baseline frames S11_cam2_baseline.png & S12_cam2_baseline.png!"""
    sb = SceneBuilder(samples=samples, seed=404, world_hex="#F4EFE7", world_strength=0.05)
    register_common_materials(sb)
    env_groups = build_sink_environment(sb)
    add_studio_kitchen_lights(sb, prefix="L3", mode="day")

    ic1 = make_beveled_ice_cube_mesh(sb, "S3_IC1", size=0.021, seed=111)
    ic2 = make_beveled_ice_cube_mesh(sb, "S3_IC2", size=0.020, seed=112)

    groups: Dict[str, List[str]] = dict(env_groups)

    # S11: Hand holding clear pint glass 18 mm off-center (+15 mm X, -10 mm Y) over stainless sink
    s11_at = [0.014, -0.175, -0.008]  # rim at Z=+0.140
    groups["S11_common"] = [
        add_pint_glass(sb, "S11_Pint", s11_at, hidden=True),
        *add_gripping_hand(sb, "S11_Hand", s11_at, pint_glass_inner_r, hidden=True),
        *pack_ice_cubes(sb, "S11_Ice", [ic1, ic2], s11_at, 0.016, 0.115, pint_glass_inner_r, cube_size=0.021, target_count=14, seed=113, hidden=True),
    ]
    groups["S11_active"] = [
        add_liquid_volume(sb, "S11_Dew", s11_at, 0.0105, 0.118, pint_glass_inner_r, "soda_dew", hidden=True),
        *add_bubbles(sb, "S11_Bub", s11_at, 0.011, 0.117, pint_glass_inner_r, count=65, seed=114, hidden=True),
        *add_touchflo_water_stream(sb, "S11_Jet", z_impact=s11_at[2] + 0.118, hidden=True),
    ]

    # S12: Hand holding clear pint glass + dark Diet Cola + unmistakable 50 mm frothy tan foam head hitting rim!
    s12_at = [0.0, -0.1665, -0.008]  # rim at Z=+0.140
    groups["S12_common"] = [
        add_pint_glass(sb, "S12_Pint", s12_at, hidden=True),
        *add_gripping_hand(sb, "S12_Hand", s12_at, pint_glass_inner_r, hidden=True),
        *pack_ice_cubes(sb, "S12_Ice", [ic1, ic2], s12_at, 0.016, 0.090, pint_glass_inner_r, cube_size=0.021, target_count=12, seed=123, hidden=True),
    ]
    groups["S12_active"] = [
        add_liquid_volume(sb, "S12_Cola", s12_at, 0.0105, 0.096, pint_glass_inner_r, "soda_cola", hidden=True),
        *add_cola_foam_head(sb, "S12_Foam", s12_at, z_bot=0.095, z_top=0.146, inner_r_fn=pint_glass_inner_r, seed=124, hidden=True),
        *add_touchflo_water_stream(sb, "S12_Jet", z_impact=s12_at[2] + 0.146, hidden=True),
    ]

    c1_tgt = camera_target(SINK_CAM1_POS, SINK_BOOM_FWD, 14.0)
    c2_tgt = camera_target(SINK_CAM2_POS, SINK_BOOM_FWD, 38.0)
    foc = [0.0, -0.1665, 0.105]

    # S11: Cam 1 active, Cam 2 active, Cam 2 pre-pour baseline (no stream, no soda yet)
    sb.add_frame(RENDERS_DIR / "S11_cam1.png", SINK_CAM1_POS, c1_tgt, updates=_visibility_updates(groups, ["S11_common", "S11_active", "baffle_cam1"]), focus=foc)
    sb.add_frame(RENDERS_DIR / "S11_cam2.png", SINK_CAM2_POS, c2_tgt, updates=_visibility_updates(groups, ["S11_common", "S11_active", "baffle_cam2"]), focus=foc)
    sb.add_frame(RENDERS_DIR / "S11_cam2_baseline.png", SINK_CAM2_POS, c2_tgt, updates=_visibility_updates(groups, ["S11_common", "baffle_cam2"]), focus=foc)

    # S12: Cam 1 active, Cam 2 active, Cam 2 pre-pour baseline
    sb.add_frame(RENDERS_DIR / "S12_cam1.png", SINK_CAM1_POS, c1_tgt, updates=_visibility_updates(groups, ["S12_common", "S12_active", "baffle_cam1"]), focus=foc)
    sb.add_frame(RENDERS_DIR / "S12_cam2.png", SINK_CAM2_POS, c2_tgt, updates=_visibility_updates(groups, ["S12_common", "S12_active", "baffle_cam2"]), focus=foc)
    sb.add_frame(RENDERS_DIR / "S12_cam2_baseline.png", SINK_CAM2_POS, c2_tgt, updates=_visibility_updates(groups, ["S12_common", "baffle_cam2"]), focus=foc)

    return sb.write(SCENES_DIR / "chunk_3_sink_mode_a_p1.scene.json")


def build_chunk_4_sink_mode_a_part2(samples: int) -> Tuple[Path, Path]:
    """Chunk 4 (6 frames): S13 (Short 1.5s top-off on half-full Diet Cola) & S14 (Emergency 40mm pull-away),
    including pre-pour Cam 2 baselines S13_cam2_baseline.png & S14_cam2_baseline.png!"""
    sb = SceneBuilder(samples=samples, seed=505, world_hex="#F4EFE7", world_strength=0.05)
    register_common_materials(sb)
    env_groups = build_sink_environment(sb)
    add_studio_kitchen_lights(sb, prefix="L4", mode="day")

    ic1 = make_beveled_ice_cube_mesh(sb, "S4_IC1", size=0.021, seed=131)
    ic2 = make_beveled_ice_cube_mesh(sb, "S4_IC2", size=0.020, seed=132)

    groups: Dict[str, List[str]] = dict(env_groups)

    # S13: Half-full Diet Cola + ice held under Touch-Flo for short 1.5s top-off!
    s13_at = [0.0, -0.1665, -0.008]
    groups["S13_common"] = [
        add_pint_glass(sb, "S13_Pint", s13_at, hidden=True),
        *add_gripping_hand(sb, "S13_Hand", s13_at, pint_glass_inner_r, hidden=True),
        add_liquid_volume(sb, "S13_ColaBase", s13_at, 0.0105, 0.082, pint_glass_inner_r, "soda_cola", hidden=True),
        *pack_ice_cubes(sb, "S13_Ice", [ic1, ic2], s13_at, 0.018, 0.084, pint_glass_inner_r, cube_size=0.021, target_count=10, seed=133, hidden=True),
    ]
    groups["S13_active"] = [
        *add_cola_foam_head(sb, "S13_TopFoam", s13_at, z_bot=0.082, z_top=0.098, inner_r_fn=pint_glass_inner_r, seed=134, hidden=True),
        *add_touchflo_water_stream(sb, "S13_Jet", z_impact=s13_at[2] + 0.098, hidden=True),
    ]

    # S14: Emergency Pull-Away — baseline has glass centered (no stream); active has glass yanked 40 mm sideways (-X) while stream still runs!
    s14_base_at = [0.0, -0.1665, -0.008]
    s14_pull_at = [-0.044, -0.180, -0.008]  # yanked >40 mm clear of stream!
    groups["S14_baseline"] = [
        add_pint_glass(sb, "S14B_Pint", s14_base_at, hidden=True),
        *add_gripping_hand(sb, "S14B_Hand", s14_base_at, pint_glass_inner_r, hidden=True),
    ]
    groups["S14_active"] = [
        add_pint_glass(sb, "S14A_Pint", s14_pull_at, hidden=True),
        *add_gripping_hand(sb, "S14A_Hand", s14_pull_at, pint_glass_inner_r, hidden=True),
        add_liquid_volume(sb, "S14A_Dew", s14_pull_at, 0.0105, 0.052, pint_glass_inner_r, "soda_dew", hidden=True),
        *add_bubbles(sb, "S14A_Bub", s14_pull_at, 0.011, 0.051, pint_glass_inner_r, count=45, seed=144, hidden=True),
        # Touch-Flo stream keeps falling past the pulled-away glass down to the stainless sink floor!
        *add_touchflo_water_stream(sb, "S14A_Jet", z_impact=-0.178, hidden=True),
    ]

    c1_tgt = camera_target(SINK_CAM1_POS, SINK_BOOM_FWD, 14.0)
    c2_tgt = camera_target(SINK_CAM2_POS, SINK_BOOM_FWD, 38.0)
    foc = [0.0, -0.1665, 0.105]

    sb.add_frame(RENDERS_DIR / "S13_cam1.png", SINK_CAM1_POS, c1_tgt, updates=_visibility_updates(groups, ["S13_common", "S13_active", "baffle_cam1"]), focus=foc)
    sb.add_frame(RENDERS_DIR / "S13_cam2.png", SINK_CAM2_POS, c2_tgt, updates=_visibility_updates(groups, ["S13_common", "S13_active", "baffle_cam2"]), focus=foc)
    sb.add_frame(RENDERS_DIR / "S13_cam2_baseline.png", SINK_CAM2_POS, c2_tgt, updates=_visibility_updates(groups, ["S13_common", "baffle_cam2"]), focus=foc)

    sb.add_frame(RENDERS_DIR / "S14_cam1.png", SINK_CAM1_POS, c1_tgt, updates=_visibility_updates(groups, ["S14_active", "baffle_cam1"]), focus=foc)
    sb.add_frame(RENDERS_DIR / "S14_cam2.png", SINK_CAM2_POS, c2_tgt, updates=_visibility_updates(groups, ["S14_active", "baffle_cam2"]), focus=foc)
    sb.add_frame(RENDERS_DIR / "S14_cam2_baseline.png", SINK_CAM2_POS, c2_tgt, updates=_visibility_updates(groups, ["S14_baseline", "baffle_cam2"]), focus=foc)

    return sb.write(SCENES_DIR / "chunk_4_sink_mode_a_p2.scene.json")


def build_chunk_5_sink_traps(samples: int) -> Tuple[Path, Path]:
    """Chunk 5 (8 frames): S15 (Bare Cupped Hand), S17 (White Ceramic Dinner Plate),
    S19 (Static Plain-Water Glass Over Wet Sink, No Stream), S20 (2.0 L Clear Glass Water Pitcher)."""
    sb = SceneBuilder(samples=samples, seed=606, world_hex="#F4EFE7", world_strength=0.05)
    register_common_materials(sb)
    env_groups = build_sink_environment(sb, extra_wet_glare=True)
    add_studio_kitchen_lights(sb, prefix="L5", mode="day")

    # Extra bright specular glare highlight on wet stainless sink for S19
    sb.add_area_light("L5_WetGlare", [-0.25, -0.50, 0.55], [0.0, -0.22, -0.18], energy=16.0, size=0.18, color="#FFFFFF", hidden=True)

    groups: Dict[str, List[str]] = dict(env_groups)
    groups["wet_glare"] = ["L5_WetGlare"]

    # S15 (TRAP 1): Bare cupped human hand catching running Touch-Flo water over sink (ZERO glass!)
    groups["S15"] = [
        *add_cupped_bare_hand(sb, "S15_BareHand", [0.0, -0.192, 0.068], hidden=True),
        *add_touchflo_water_stream(sb, "S15_Jet", z_impact=0.076, hidden=True),
    ]

    # S17 (TRAP 3): Large Ø240 mm white glazed ceramic dinner plate tilted under running water
    groups["S17"] = [
        *add_dinner_plate(sb, "S17_Plate", [-0.020, -0.190, 0.035], hidden=True),
        *add_touchflo_water_stream(sb, "S17_Jet", z_impact=0.048, hidden=True),
    ]

    # S19 (TRAP 5): Motionless clear glass of plain water over gleaming wet sink with ZERO stream!
    s19_at = [0.0, -0.1665, -0.008]
    groups["S19"] = [
        add_pint_glass(sb, "S19_Pint", s19_at, hidden=True),
        add_liquid_volume(sb, "S19_Water", s19_at, 0.0105, 0.095, pint_glass_inner_r, "water_clear", hidden=True),
        *add_bubbles(sb, "S19_Bub", s19_at, 0.011, 0.094, pint_glass_inner_r, count=48, seed=191, hidden=True),
    ]

    # S20 (TRAP 6): Huge 2.0 L clear glass water pitcher with V-spout & big C-handle under running tap!
    s20_at = [-0.005, -0.172, -0.062]  # rim at Z=+0.143
    groups["S20"] = [
        *add_water_pitcher(sb, "S20_Pitcher", s20_at, hidden=True),
        *add_touchflo_water_stream(sb, "S20_Jet", z_impact=s20_at[2] + 0.135, hidden=True),
    ]

    c1_tgt = camera_target(SINK_CAM1_POS, SINK_BOOM_FWD, 14.0)
    c2_tgt = camera_target(SINK_CAM2_POS, SINK_BOOM_FWD, 38.0)

    for sid, extras, foc in (
        ("S15", [], [0.0, -0.190, 0.080]),
        ("S17", [], [-0.015, -0.188, 0.050]),
        ("S19", ["wet_glare"], [0.0, -0.1665, 0.085]),
        ("S20", [], [-0.005, -0.172, 0.090]),
    ):
        sb.add_frame(RENDERS_DIR / f"{sid}_cam1.png", SINK_CAM1_POS, c1_tgt, updates=_visibility_updates(groups, [sid, *extras, "baffle_cam1"]), focus=foc)
        sb.add_frame(RENDERS_DIR / f"{sid}_cam2.png", SINK_CAM2_POS, c2_tgt, updates=_visibility_updates(groups, [sid, *extras, "baffle_cam2"]), focus=foc)

    return sb.write(SCENES_DIR / "chunk_5_sink_traps.scene.json")


CHUNK_BUILDERS = [
    ("chunk_0_counter_clear", build_chunk_0_counter_clear),
    ("chunk_1_counter_stress", build_chunk_1_counter_stress),
    ("chunk_2_counter_opaque_traps", build_chunk_2_counter_opaque_and_traps),
    ("chunk_3_sink_mode_a_p1", build_chunk_3_sink_mode_a_part1),
    ("chunk_4_sink_mode_a_p2", build_chunk_4_sink_mode_a_part2),
    ("chunk_5_sink_traps", build_chunk_5_sink_traps),
]


def verify_framing_report() -> None:
    """Print quick projected (u, v) sanity checks for Countertop and Sink-Side camera poses."""
    print("=== Camera Framing Verification (16:9 960x540, lens=14.6 mm) ===")
    c1_t = camera_target(COUNTER_CAM1_POS, COUNTER_FWD_XY, 14.0)
    c2_t = camera_target(COUNTER_CAM2_POS, COUNTER_FWD_XY, 38.0)
    for label, pt in (
        ("Tray Pint Rim", [0.0, -0.118, COUNTER_TRAY_Z + 0.148]),
        ("Tray Pint Base", [0.0, -0.118, COUNTER_TRAY_Z]),
        ("Tray Yeti Rim", [0.0, -0.120, COUNTER_TRAY_Z + 0.174]),
        ("Tray Sponge", [0.0, -0.118, COUNTER_TRAY_Z + 0.025]),
        ("Tray DogBowl", [0.0, -0.114, COUNTER_TRAY_Z + 0.052]),
    ):
        u1, v1, z1 = project_point(COUNTER_CAM1_POS, c1_t, pt)
        u2, v2, z2 = project_point(COUNTER_CAM2_POS, c2_t, pt)
        print(f"  {label:16s} | Cam1=({u1:.2f}, {v1:.2f}, d={z1*1000:5.1f}mm) | Cam2=({u2:.2f}, {v2:.2f}, d={z2*1000:5.1f}mm)")

    s1_t = camera_target(SINK_CAM1_POS, SINK_BOOM_FWD, 14.0)
    s2_t = camera_target(SINK_CAM2_POS, SINK_BOOM_FWD, 38.0)
    for label, pt in (
        ("Sink TF Tip", TOUCHFLO_OUTLET),
        ("Sink Stream Mid", [0.0, -0.155, 0.160]),
        ("Sink Pint Rim", [0.0, -0.1665, 0.140]),
        ("Sink Pint Base", [0.0, -0.1665, -0.008]),
        ("Sink BareHand", [0.0, -0.192, 0.068]),
        ("Sink Plate", [-0.020, -0.190, 0.035]),
        ("Sink PitcherRim", [-0.005, -0.172, 0.143]),
    ):
        u1, v1, z1 = project_point(SINK_CAM1_POS, s1_t, pt)
        u2, v2, z2 = project_point(SINK_CAM2_POS, s2_t, pt)
        print(f"  {label:16s} | Cam1=({u1:.2f}, {v1:.2f}, d={z1*1000:5.1f}mm) | Cam2=({u2:.2f}, {v2:.2f}, d={z2*1000:5.1f}mm)")


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description="Build & render all 20 Companion Cycles benchmark scenarios on Modal L40S.")
    parser.add_argument("--chunks", type=str, default="0,1,2,3,4,5", help="Comma-separated chunk indices to build/render (0..5)")
    parser.add_argument("--samples", type=int, default=80, help="Cycles samples per frame (default 80)")
    parser.add_argument("--render", action="store_true", help="Dispatch built chunks to Modal NVIDIA L40S via modal_blender.py")
    parser.add_argument("--gpu", type=str, default="L40S", help="Modal GPU override (default L40S)")
    args = parser.parse_args(argv)

    verify_framing_report()

    wanted = [int(x.strip()) for x in args.chunks.split(",") if x.strip()]
    scene_paths: List[Path] = []
    total_frames = 0

    for idx in wanted:
        name, fn = CHUNK_BUILDERS[idx]
        sp, bp = fn(samples=args.samples)
        spec = json.loads(sp.read_text(encoding="utf-8"))
        nf = len(spec["frames"])
        total_frames += nf
        scene_paths.append(sp)
        print(
            f"[built] chunk {idx} ({name}): {nf} frames, {len(spec['objects'])} objs, "
            f"{len(spec['materials'])} mats, bin={bp.stat().st_size / 1024:.1f} KB -> {sp.name}"
        )

    print(f"Total built: {len(scene_paths)} chunks, {total_frames} frames.")

    if args.render:
        cmd = [
            "modal-python",
            str(REPO_ROOT / "tools" / "render" / "modal_blender.py"),
            "render",
            "--gpu",
            args.gpu,
            *[str(p) for p in scene_paths],
        ]
        print(f"[dispatch] {' '.join(cmd)}")
        subprocess.run(cmd, check=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
