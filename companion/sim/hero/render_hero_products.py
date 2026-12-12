#!/usr/bin/env python3
"""Render 4 magazine-grade photorealistic Blender 5.1.2 Cycles hero product images
directly from native Rust CAD GLB exports on pre-snapshotted `hsm-blender` Modal L40S GPUs.

Hero shots (1600 x 1000, 16:10, AgX - Very High Contrast):
  1. companion/sim/hero/hero-sinkside-kitchen.png   (companion-sinkside-touchflo.glb)
  2. companion/sim/hero/hero-standalone-counter.png (companion-standalone.glb)
  3. companion/sim/hero/hero-bottle-swap.png        (companion-bottle-swap.glb)
  4. companion/sim/hero/hero-cutaway-studio.png     (companion-cutaway.glb)

Usage:
  video-python companion/sim/hero/render_hero_products.py --samples 48          # fast draft QA
  video-python companion/sim/hero/render_hero_products.py --samples 128         # final hero pass
  video-python companion/sim/hero/render_hero_products.py --only sinkside,swap  # targeted re-render
"""

from __future__ import annotations

import argparse
import json
import math
import random
import struct
import subprocess
import sys
import time
from pathlib import Path
from typing import Any, Callable, Dict, List, Optional, Sequence, Tuple

import numpy as np
from PIL import Image, ImageDraw, ImageFont

REPO_ROOT = Path(__file__).resolve().parents[3]
CAD_SCENES_DIR = REPO_ROOT / "companion" / "hardware" / "cad" / "out" / "scenes"
HERO_DIR = REPO_ROOT / "companion" / "sim" / "hero"
BUILD_SCENES_DIR = HERO_DIR / "scenes"
TEXTURES_DIR = HERO_DIR / "textures"
MODAL_BLENDER_SCRIPT = REPO_ROOT / "tools" / "render" / "modal_blender.py"
FONTS_DIR = REPO_ROOT / "hardware" / "install-guide" / "fonts"

IMG_W = 1600
IMG_H = 1000

# =============================================================================
# COLOR & VECTOR UTILITIES
# =============================================================================


def srgb_to_linear_channel(c: float) -> float:
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def hex_to_linear(hex_str: str) -> List[float]:
    h = hex_str.lstrip("#")
    return [
        srgb_to_linear_channel(int(h[0:2], 16) / 255.0),
        srgb_to_linear_channel(int(h[2:4], 16) / 255.0),
        srgb_to_linear_channel(int(h[4:6], 16) / 255.0),
    ]


def normalize(v: Sequence[float]) -> np.ndarray:
    arr = np.asarray(v, dtype=np.float64)
    n = float(np.linalg.norm(arr))
    return arr / max(n, 1e-12)


def track_euler(direction: Sequence[float]) -> List[float]:
    """XYZ Euler orientation aiming a local -Z area light toward `direction`."""
    d = normalize(direction)
    return [float(math.acos(max(-1.0, min(1.0, -d[2])))), 0.0, float(math.atan2(-d[0], d[1]))]


# =============================================================================
# GLB PARSER + FAST CREASE-ANGLE SPLIT NORMALS (mm -> meters)
# =============================================================================


def parse_glb_meshes(glb_path: Path) -> List[Dict[str, Any]]:
    """Parse all mesh nodes from an `hsm-kernel` glTF 2.0 binary (.glb), converting mm -> meters."""
    data = glb_path.read_bytes()
    magic, version, _ = struct.unpack_from("<4sII", data, 0)
    if magic != b"glTF" or version != 2:
        raise ValueError(f"Unsupported GLB header in {glb_path}")

    jlen, jtype = struct.unpack_from("<II", data, 12)
    if jtype != 0x4E4F534A:  # JSON
        raise ValueError(f"Missing JSON chunk in {glb_path}")
    gltf = json.loads(data[20 : 20 + jlen].decode("utf-8"))

    boff = 20 + jlen
    blen, btype = struct.unpack_from("<II", data, boff)
    if btype != 0x004E4942:  # BIN
        raise ValueError(f"Missing BIN chunk in {glb_path}")
    buf = data[boff + 8 : boff + 8 + blen]

    accessors = gltf["accessors"]
    buffer_views = gltf["bufferViews"]
    materials = gltf.get("materials", [])
    meshes = gltf.get("meshes", [])
    nodes = gltf.get("nodes", [])

    ctype_map = {
        5120: np.int8,
        5121: np.uint8,
        5122: np.int16,
        5123: np.uint16,
        5125: np.uint32,
        5126: np.float32,
    }
    ncomp_map = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}

    def read_accessor(acc_idx: int) -> np.ndarray:
        acc = accessors[acc_idx]
        bv = buffer_views[acc["bufferView"]]
        offset = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
        dtype = ctype_map[acc["componentType"]]
        ncomp = ncomp_map[acc["type"]]
        stride = bv.get("byteStride")
        elem_size = np.dtype(dtype).itemsize * ncomp
        count = acc["count"]
        if stride is None or stride == elem_size:
            arr = np.frombuffer(buf, dtype=dtype, count=count * ncomp, offset=offset)
            return arr.reshape((count, ncomp)) if ncomp > 1 else arr
        # Strided fallback
        raw = np.frombuffer(buf, dtype=np.uint8, count=count * stride, offset=offset).reshape(count, stride)
        arr = np.frombuffer(np.ascontiguousarray(raw[:, :elem_size]), dtype=dtype)
        return arr.reshape((count, ncomp)) if ncomp > 1 else arr

    parsed: List[Dict[str, Any]] = []
    for node in nodes:
        if "mesh" not in node:
            continue
        mesh = meshes[node["mesh"]]
        name = node.get("name") or mesh.get("name") or f"node_{len(parsed)}"
        for pi, prim in enumerate(mesh["primitives"]):
            pos = read_accessor(prim["attributes"]["POSITION"]).astype(np.float32) * np.float32(0.001)
            if "indices" in prim:
                idx = read_accessor(prim["indices"]).astype(np.uint32).reshape(-1, 3)
            else:
                idx = np.arange(len(pos), dtype=np.uint32).reshape(-1, 3)
            mat_idx = prim.get("material")
            base_rgb = [0.5, 0.5, 0.5]
            if mat_idx is not None and mat_idx < len(materials):
                pbr = materials[mat_idx].get("pbrMetallicRoughness", {})
                bf = pbr.get("baseColorFactor")
                if bf and len(bf) >= 3:
                    base_rgb = [float(bf[0]), float(bf[1]), float(bf[2])]
            parsed.append(
                {
                    "name": name if pi == 0 else f"{name}_p{pi}",
                    "vertices": pos,
                    "triangles": idx,
                    "base_rgb": base_rgb,
                }
            )
    return parsed


def compute_crease_split_normals(
    vertices: np.ndarray,
    triangles: np.ndarray,
    crease_deg: float = 36.0,
) -> Tuple[np.ndarray, np.ndarray, np.ndarray]:
    """Compute crisp auto-smooth split normals so flat CAD faces/flutes/cutaways are razor-sharp
    while curved cylinders/fillets/bottles are silky-smooth with zero faceting or normal smears.

    Fast vectorized path: only duplicates vertices that actually sit on a crease (> crease_deg).
    """
    v = np.asarray(vertices, dtype=np.float32)
    t = np.asarray(triangles, dtype=np.uint32)
    n_verts = len(v)
    n_tris = len(t)

    v0 = v[t[:, 0]].astype(np.float64)
    v1 = v[t[:, 1]].astype(np.float64)
    v2 = v[t[:, 2]].astype(np.float64)
    fc = np.cross(v1 - v0, v2 - v0)  # area-weighted face normal (2 * area)
    fl = np.linalg.norm(fc, axis=1)
    valid = fl > 1e-16
    fn = np.zeros_like(fc)
    fn[valid] = fc[valid] / fl[valid, None]

    # Accumulate area-weighted smooth normal per vertex
    vn_sum = np.zeros((n_verts, 3), dtype=np.float64)
    np.add.at(vn_sum, t[:, 0], fc)
    np.add.at(vn_sum, t[:, 1], fc)
    np.add.at(vn_sum, t[:, 2], fc)
    vlen = np.linalg.norm(vn_sum, axis=1)
    vn_avg = np.zeros_like(vn_sum)
    ok_v = vlen > 1e-16
    vn_avg[ok_v] = vn_sum[ok_v] / vlen[ok_v, None]
    vn_avg[~ok_v] = np.array([0.0, 0.0, 1.0])

    # Identify vertices where ANY incident triangle diverges from vn_avg by > crease_deg
    cos_thresh = math.cos(math.radians(crease_deg))
    # Tight pre-check (0.85 * crease_deg) guarantees we never miss a two-sided sharp crease
    cos_pre = math.cos(math.radians(crease_deg * 0.72))

    # Corner-wise dot product with vertex average normal
    dots = np.einsum("ij,ij->i", np.repeat(fn, 3, axis=0), vn_avg[t.ravel()]).reshape(n_tris, 3)
    bad_corner = (dots < cos_pre) & valid[:, None]
    crease_vids = np.unique(t[bad_corner])

    if len(crease_vids) == 0:
        return v, t, vn_avg.astype(np.float32)

    is_crease = np.zeros(n_verts, dtype=bool)
    is_crease[crease_vids] = True

    # Collect only corners touching crease vertices
    t_flat = t.ravel()
    touch_mask = is_crease[t_flat]
    corner_indices = np.nonzero(touch_mask)[0]
    corner_vids = t_flat[corner_indices]

    # Sort crease corners by vertex id for single-pass grouping
    order = np.argsort(corner_vids, kind="mergesort")
    sorted_vids = corner_vids[order]
    sorted_corners = corner_indices[order]
    sorted_tris = sorted_corners // 3

    # Group boundaries
    splits = np.flatnonzero(np.diff(sorted_vids)) + 1
    starts = np.concatenate(([0], splits))
    ends = np.concatenate((splits, [len(sorted_vids)]))

    out_t_flat = t_flat.copy()
    extra_verts: List[np.ndarray] = []
    extra_norms: List[np.ndarray] = []
    out_norms = vn_avg.copy()
    next_vid = n_verts

    for s, e in zip(starts, ends):
        vid = int(sorted_vids[s])
        c_idxs = sorted_corners[s:e]
        tri_idxs = sorted_tris[s:e]
        fns = fn[tri_idxs]
        fcs = fc[tri_idxs]
        m = len(tri_idxs)

        # Greedy angle-threshold clustering of incident faces around `vid`
        clusters: List[List[int]] = []
        cluster_n: List[np.ndarray] = []
        cluster_sum: List[np.ndarray] = []
        for k in range(m):
            n_k = fns[k]
            w_k = fcs[k]
            placed = False
            for ci, cn in enumerate(cluster_n):
                if float(np.dot(n_k, cn)) >= cos_thresh:
                    clusters[ci].append(k)
                    cluster_sum[ci] = cluster_sum[ci] + w_k
                    cl = float(np.linalg.norm(cluster_sum[ci]))
                    if cl > 1e-16:
                        cluster_n[ci] = cluster_sum[ci] / cl
                    placed = True
                    break
            if not placed:
                clusters.append([k])
                cluster_sum.append(w_k.copy())
                cl = float(np.linalg.norm(w_k))
                cluster_n.append(w_k / cl if cl > 1e-16 else n_k.copy())

        # First cluster reuses existing vid; additional clusters duplicate the vertex
        out_norms[vid] = cluster_n[0]
        if len(clusters) > 1:
            v_pos = v[vid]
            for ci in range(1, len(clusters)):
                new_id = next_vid
                next_vid += 1
                extra_verts.append(v_pos)
                extra_norms.append(cluster_n[ci])
                for k in clusters[ci]:
                    out_t_flat[c_idxs[k]] = new_id

    if extra_verts:
        out_v = np.vstack([v, np.asarray(extra_verts, dtype=np.float32)])
        out_n = np.vstack([out_norms.astype(np.float32), np.asarray(extra_norms, dtype=np.float32)])
    else:
        out_v = v
        out_n = out_norms.astype(np.float32)

    return out_v, out_t_flat.reshape(n_tris, 3), out_n


# =============================================================================
# SCENE DESCRIPTOR BUILDER (blender_adapter.py / hsm-blender schema)
# =============================================================================


class HeroSceneBuilder:
    """Builds exact `blender_adapter.py`-compatible `.scene.json` + `.bin` descriptors."""

    def __init__(
        self,
        samples: int = 128,
        threshold: float = 0.012,
        max_bounces: int = 14,
        transmission_bounces: int = 12,
        transparent_bounces: int = 12,
        seed: int = 108,
        world_hex: str = "#EAEFF6",
        world_strength: float = 0.34,
        look: str = "AgX - Very High Contrast",
    ) -> None:
        self.binary = bytearray()
        self.settings: Dict[str, Any] = {
            "samples": int(samples),
            "threshold": float(threshold),
            "max_bounces": int(max_bounces),
            "transmission_bounces": int(transmission_bounces),
            "transparent_bounces": int(transparent_bounces),
            "seed": int(seed),
            "transparent": False,
            "look": look,
            "world": hex_to_linear(world_hex),
            "world_strength": float(world_strength),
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
    def mat_set_scalar(cls, mat: Dict[str, Any], node_id: str, target_socket: str, val: float) -> None:
        cls.mat_node(mat, node_id, "ShaderNodeMath", {"0": float(val), "1": 0.0}, {"operation": "ADD"})
        cls.mat_link(mat, node_id, "Value", "Principled BSDF", target_socket)

    @classmethod
    def mat_add_grain(
        cls, mat: Dict[str, Any], scale: float, strength: float, distance: float, detail: float = 3.5, prefix: str = "g"
    ) -> None:
        cls.mat_node(mat, f"{prefix}_tc", "ShaderNodeTexCoord")
        cls.mat_node(mat, f"{prefix}_n", "ShaderNodeTexNoise", {"Scale": scale, "Detail": detail})
        cls.mat_node(mat, f"{prefix}_b", "ShaderNodeBump", {"Strength": strength, "Distance": distance})
        cls.mat_link(mat, f"{prefix}_tc", "Object", f"{prefix}_n", "Vector")
        cls.mat_link(mat, f"{prefix}_n", "Fac", f"{prefix}_b", "Height")
        cls.mat_link(mat, f"{prefix}_b", "Normal", "Principled BSDF", "Normal")

    @classmethod
    def mat_make_clear_liquid(
        cls,
        mat: Dict[str, Any],
        tint_lin: Sequence[float],
        vol_color: Sequence[float],
        vol_density: float,
        roughness: float = 0.035,
        reflection: float = 0.88,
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
        uvs: Optional[np.ndarray] = None,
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
        if uvs is not None:
            u = np.asarray(uvs, dtype=np.float32).reshape(-1, 2)
            assert len(u) == len(v), f"UV count mismatch in {name}"
            geom["uv"] = self._pack_floats(u)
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
        receivers: Optional[List[str]] = None,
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
            receivers=receivers,
        )

    def add_box(
        self,
        name: str,
        size: Sequence[float],
        at: Sequence[float],
        material: str,
        bevel: float = 0.0,
        bevel_segments: int = 4,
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
        sides: int = 128,
        split: bool = True,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        angles = np.linspace(0.0, 2.0 * math.pi, sides, endpoint=False)
        ca = np.cos(angles)
        sa = np.sin(angles)

        if split:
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
                tris_list.append(np.column_stack([base + i, base + inext, base + sides + inext]))
                tris_list.append(np.column_stack([base + i, base + sides + inext, base + sides + i]))
                seg_idx += 1
            verts = np.vstack(verts_list)
            norms = np.vstack(norms_list)
            tris = np.vstack(tris_list)
            return self.add_mesh(name, verts, tris, material=material, vertex_normals=norms, smooth=True, location=at, **kwargs)

        verts_list = [np.column_stack([np.full(sides, r) * ca, np.full(sides, r) * sa, np.full(sides, z)]) for r, z in profile]
        verts = np.vstack(verts_list)
        tris_list = []
        i = np.arange(sides, dtype=np.uint32)
        inext = (i + 1) % sides
        for j in range(len(profile) - 1):
            b0 = j * sides
            b1 = (j + 1) * sides
            tris_list.append(np.column_stack([b0 + i, b0 + inext, b1 + inext]))
            tris_list.append(np.column_stack([b0 + i, b1 + inext, b1 + i]))
        return self.add_mesh(name, verts, np.vstack(tris_list), material=material, smooth=True, location=at, **kwargs)

    def add_cylinder(
        self,
        name: str,
        radius: float,
        height: float,
        at: Sequence[float],
        material: str,
        sides: int = 64,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        h2 = height * 0.5
        return self.add_lathe(name, [(0.0, -h2), (radius, -h2), (radius, h2), (0.0, h2)], material, at=at, sides=sides, split=True, **kwargs)

    def add_sphere(
        self,
        name: str,
        radius: float,
        at: Sequence[float],
        material: str,
        sides: int = 18,
        rings: int = 10,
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

    def add_swept_stream(
        self,
        name: str,
        points: Sequence[Sequence[float]],
        radii: Sequence[float],
        material: str,
        sides: int = 24,
        seed: int = 11,
        ripple_amp: float = 0.08,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Organic swept liquid stream along arbitrary 3D trajectory with gentle spiral ripples."""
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

            t_frac = k / max(n_rings - 1, 1)
            r_base = radii[k]
            phase = k * 0.65 + rng.uniform(-0.15, 0.15)
            env = math.sin(math.pi * min(1.0, max(0.0, t_frac)))  # zero ripple at nozzle exit
            r_mod = r_base * (1.0 + ripple_amp * env * np.sin(3.0 * angles + phase))
            ring = pts[k][None, :] + (r_mod * ca)[:, None] * x_ax[None, :] + (r_mod * sa)[:, None] * y_ax[None, :]
            verts_list.append(ring)

        verts = np.vstack(verts_list)
        top_cap = len(verts)
        bot_cap = len(verts) + 1
        verts = np.vstack([verts, pts[0:1], pts[-1:]])

        tris_list = []
        i = np.arange(sides, dtype=np.uint32)
        inext = (i + 1) % sides
        for j in range(n_rings - 1):
            b0 = j * sides
            b1 = (j + 1) * sides
            tris_list.append(np.column_stack([b0 + i, b1 + inext, b0 + inext]))
            tris_list.append(np.column_stack([b0 + i, b1 + i, b1 + inext]))
        tris_list.append(np.column_stack([np.full(sides, top_cap, dtype=np.uint32), i, inext]))
        last = (n_rings - 1) * sides
        tris_list.append(np.column_stack([np.full(sides, bot_cap, dtype=np.uint32), last + inext, last + i]))
        return self.add_mesh(name, verts, np.vstack(tris_list), material=material, smooth=True, **kwargs)

    def add_cyclorama(
        self,
        name: str,
        width: float,
        y_front: float,
        y_curve: float,
        z_floor: float,
        z_top: float,
        radius: float,
        material: str,
    ) -> Dict[str, Any]:
        """Seamless architectural studio sweep (floor curving smoothly up into backdrop wall)."""
        prof: List[Tuple[float, float]] = [(y_front, z_floor), (y_curve - radius, z_floor)]
        n_arc = 20
        for k in range(1, n_arc + 1):
            ang = -math.pi * 0.5 + (k / n_arc) * (math.pi * 0.5)
            prof.append((y_curve - radius + radius * math.cos(ang), z_floor + radius + radius * math.sin(ang)))
        prof.append((y_curve, z_top))

        hw = width * 0.5
        verts = []
        for py, pz in prof:
            verts.append([-hw, py, pz])
            verts.append([hw, py, pz])
        tris = []
        for j in range(len(prof) - 1):
            a, b, c, d = 2 * j, 2 * j + 1, 2 * (j + 1) + 1, 2 * (j + 1)
            # Outward normal faces +Z on floor and -Y on rear wall
            tris.append([a, b, c])
            tris.append([a, c, d])
        return self.add_mesh(
            name,
            np.array(verts, dtype=np.float32),
            np.array(tris, dtype=np.uint32),
            material=material,
            smooth=True,
        )

    def add_frame(
        self,
        file_path: Path,
        cam_pos: Sequence[float],
        cam_target: Sequence[float],
        lens: float = 62.0,
        focus: Optional[Sequence[float]] = None,
        aperture: float = 5.6,
        width: int = IMG_W,
        height: int = IMG_H,
    ) -> None:
        self.frames.append(
            {
                "number": len(self.frames),
                "file": str(file_path.resolve()),
                "width": int(width),
                "height": int(height),
                "camera": {
                    "position": [float(x) for x in cam_pos],
                    "target": [float(x) for x in cam_target],
                    "ortho": None,
                    "lens": float(lens),
                    "focus": [float(x) for x in focus] if focus is not None else None,
                    "aperture": float(aperture),
                },
                "updates": [],
                "node_inputs": [],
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
# HIGH-RES LANDSCAPE WAVESHARE 1.47" BIG BLUE OLED TEXTURES (640 x 344 px)
# =============================================================================


def _load_font(name: str, size: int) -> ImageFont.FreeTypeFont | ImageFont.ImageFont:
    p = FONTS_DIR / name
    if p.is_file():
        return ImageFont.truetype(str(p), size)
    return ImageFont.load_default()


def generate_oled_textures() -> Dict[str, Path]:
    """Generate crisp 2x landscape (640x344 px) Big Blue #1749D1 Waveshare 1.47" OLED screens."""
    TEXTURES_DIR.mkdir(parents=True, exist_ok=True)
    W, H = 640, 344
    BG_BLUE = (23, 73, 209)      # #1749D1 Big Blue
    NAVY = (16, 49, 156)         # #10319C Navy card/pill
    ICE = (220, 230, 255)        # #DCE6FF Ice secondary text
    ORANGE = (255, 145, 82)      # #FF9152 Brand Orange
    GREEN = (64, 214, 128)       # Citrus/Mtn Dew accent
    WHITE = (255, 255, 255)

    f_pill = _load_font("Plex-Bold.ttf", 26)
    f_title = _load_font("Plex-Bold.ttf", 52)
    f_big = _load_font("Plex-Bold.ttf", 68)
    f_sub = _load_font("Plex-Semibold.ttf", 28)
    f_small = _load_font("Plex-Regular.ttf", 24)

    paths: Dict[str, Path] = {}

    # 1. POURING state (Sink-Side Hero)
    img = Image.new("RGB", (W, H), BG_BLUE)
    d = ImageDraw.Draw(img)
    # Subtle dark navy card accent on right for progress gauge
    d.rounded_rectangle([24, 22, 310, 74], radius=24, fill=NAVY)
    d.ellipse([44, 39, 62, 57], fill=ORANGE)
    d.text((76, 32), "POURING", font=f_pill, fill=WHITE)
    d.text((28, 104), "Diet Mtn", font=f_title, fill=WHITE)
    d.text((28, 162), "Dew", font=f_title, fill=WHITE)
    d.text((28, 240), "Target 18.0 mL · 1:19", font=f_small, fill=ICE)
    d.rounded_rectangle([24, 282, 318, 322], radius=18, fill=NAVY)
    d.text((44, 288), "Mode A · Sink Co-Pour", font=f_small, fill=ICE)
    # Circular pouring progress ring on right side
    cx, cy, r = 492, 174, 114
    d.arc([cx - r, cy - r, cx + r, cy + r], start=0, end=360, fill=NAVY, width=24)
    d.arc([cx - r, cy - r, cx + r, cy + r], start=-90, end=158, fill=ORANGE, width=24)
    d.text((cx - 72, cy - 42), "12.4", font=f_big, fill=WHITE)
    d.text((cx - 24, cy + 32), "mL", font=f_sub, fill=ICE)
    p1 = TEXTURES_DIR / "oled_pouring.png"
    img.save(p1)
    paths["pouring"] = p1

    # 2. READY / ACTIVE FLAVOR state (Standalone & Cutaway Heroes)
    img = Image.new("RGB", (W, H), BG_BLUE)
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([24, 22, 270, 74], radius=24, fill=NAVY)
    d.ellipse([44, 39, 62, 57], fill=GREEN)
    d.text((76, 32), "FLAVOR A", font=f_pill, fill=WHITE)
    d.rounded_rectangle([396, 22, 616, 74], radius=24, fill=NAVY)
    d.text((422, 32), "READY · 74%", font=f_pill, fill=ICE)
    # Green droplet icon on right
    d.ellipse([468, 118, 566, 216], fill=NAVY)
    d.polygon([(517, 134), (489, 178), (545, 178)], fill=GREEN)
    d.ellipse([489, 158, 545, 206], fill=GREEN)
    d.text((28, 102), "Diet Mtn Dew", font=f_title, fill=WHITE)
    d.text((28, 172), "Ready · Scale 20 oz Yeti", font=f_sub, fill=ICE)
    # Bottle fill bar
    d.rounded_rectangle([28, 246, 612, 276], radius=14, fill=NAVY)
    d.rounded_rectangle([28, 246, 28 + int(584 * 0.74), 276], radius=14, fill=GREEN)
    d.text((28, 292), "Bottle A · ~18 pours left", font=f_small, fill=ICE)
    d.text((488, 292), "Day 6", font=f_small, fill=ICE)
    p2 = TEXTURES_DIR / "oled_ready.png"
    img.save(p2)
    paths["ready"] = p2

    # 3. BOTTLE A SWAP state (Bottle-Swap Hero)
    img = Image.new("RGB", (W, H), BG_BLUE)
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([24, 22, 344, 74], radius=24, fill=NAVY)
    d.ellipse([44, 39, 62, 57], fill=ORANGE)
    d.text((76, 32), "BOTTLE A SWAP", font=f_pill, fill=WHITE)
    d.text((28, 102), "Air-Cleared", font=f_title, fill=WHITE)
    d.rounded_rectangle([28, 176, 360, 224], radius=20, fill=NAVY)
    d.ellipse([48, 191, 66, 209], fill=GREEN)
    d.text((80, 185), "1.5 s air-clear OK", font=f_sub, fill=WHITE)
    d.text((28, 244), "Swap upright 440 mL bottle", font=f_sub, fill=ICE)
    d.text((28, 288), "Bay A Open · Hall OK", font=f_small, fill=ORANGE)
    # Right badge
    d.ellipse([454, 114, 590, 250], fill=NAVY)
    d.rounded_rectangle([502, 146, 542, 220], radius=10, outline=WHITE, width=6)
    d.rectangle([512, 134, 532, 148], fill=WHITE)
    d.ellipse([532, 198, 576, 242], fill=GREEN)
    p3 = TEXTURES_DIR / "oled_swap.png"
    img.save(p3)
    paths["swap"] = p3

    return paths


# =============================================================================
# SHARED MAGAZINE-GRADE PBR MATERIAL LIBRARY
# =============================================================================


def register_hero_materials(sb: HeroSceneBuilder, oled_texture_path: Path) -> None:
    # 1. Matte Polymaker Fiberon PET-GF15 (exact prompt spec: [0.045, 0.045, 0.048], roughness 0.78, subtle carbon/glass-fiber sheen)
    m_petgf = sb.add_material("petgf", [0.045, 0.045, 0.048], roughness=0.78, specular=0.33)
    sb.mat_set_scalar(m_petgf, "gf_cw", "Coat Weight", 0.11)
    sb.mat_set_scalar(m_petgf, "gf_cr", "Coat Roughness", 0.40)
    sb.mat_add_grain(m_petgf, scale=2400.0, strength=0.14, distance=4.0e-5, detail=4.0, prefix="petgf")

    # 2. Satin Black Mechanical PETG / Engineering Polymer (dock rail, carriage, shutter slider, bezel frame)
    m_petg = sb.add_material("petg_satin", [0.025, 0.026, 0.030], roughness=0.36, specular=0.45)
    sb.mat_add_grain(m_petg, scale=2800.0, strength=0.05, distance=2.5e-5, detail=2.5, prefix="petg")

    # 3. Cast 40A Dark Matte Silicone (feet, drip tray basin, nozzle cross-slit boot, tactile button, gasket)
    m_sil_d = sb.add_material("silicone_dark", [0.015, 0.016, 0.019], roughness=0.60, specular=0.30)
    sb.mat_add_grain(m_sil_d, scale=3200.0, strength=0.05, distance=2.0e-5, detail=2.0, prefix="sild")

    # 4. Brushed 316L Stainless Steel (slatted scale grate, sink basin, Yeti rim)
    m_ss = sb.add_material("stainless_316l", "#BCC4CE", roughness=0.23, metal=0.95, anisotropy=0.55)
    sb.mat_node(m_ss, "ss_tc", "ShaderNodeTexCoord")
    sb.mat_node(m_ss, "ss_vm", "ShaderNodeVectorMath", {"1": [260.0, 12.0, 22.0]}, {"operation": "MULTIPLY"})
    sb.mat_node(m_ss, "ss_n", "ShaderNodeTexNoise", {"Scale": 8.0, "Detail": 4.5})
    sb.mat_node(m_ss, "ss_b", "ShaderNodeBump", {"Strength": 0.085, "Distance": 3.5e-5})
    sb.mat_link(m_ss, "ss_tc", "Object", "ss_vm", "0")
    sb.mat_link(m_ss, "ss_vm", "Vector", "ss_n", "Vector")
    sb.mat_link(m_ss, "ss_n", "Fac", "ss_b", "Height")
    sb.mat_link(m_ss, "ss_b", "Normal", "Principled BSDF", "Normal")

    # 5. Polished Chrome / Mirror Stainless (sink drain, Yeti top lip accent)
    sb.add_material("chrome", "#D8DFE8", roughness=0.12, metal=0.97, anisotropy=0.20)

    # 6. SendCutSend 4.76 mm A36 Steel Base Ballast (dark hot-rolled / CNC chamfered steel)
    m_a36 = sb.add_material("steel_a36", [0.135, 0.148, 0.172], roughness=0.35, metal=0.89, anisotropy=0.25)
    sb.mat_node(m_a36, "a36_tc", "ShaderNodeTexCoord")
    sb.mat_node(m_a36, "a36_n", "ShaderNodeTexNoise", {"Scale": 45.0, "Detail": 6.0})
    sb.mat_node(m_a36, "a36_mr", "ShaderNodeMapRange", {"From Min": 0.25, "From Max": 0.75, "To Min": 0.28, "To Max": 0.44})
    sb.mat_node(m_a36, "a36_b", "ShaderNodeBump", {"Strength": 0.08, "Distance": 4.0e-5})
    sb.mat_link(m_a36, "a36_tc", "Object", "a36_n", "Vector")
    sb.mat_link(m_a36, "a36_n", "Fac", "a36_mr", "Value")
    sb.mat_link(m_a36, "a36_mr", "Result", "Principled BSDF", "Roughness")
    sb.mat_link(m_a36, "a36_n", "Fac", "a36_b", "Height")
    sb.mat_link(m_a36, "a36_b", "Normal", "Principled BSDF", "Normal")

    # 7. CNC Bead-Blasted 6061 Aluminum (TAL220B shear-beam load cell)
    m_alu = sb.add_material("aluminum_cnc", "#CFD7E0", roughness=0.26, metal=0.93, anisotropy=0.30)
    sb.mat_add_grain(m_alu, scale=1800.0, strength=0.05, distance=2.5e-5, detail=3.0, prefix="alu")

    # 8. Kamoer KPHM600 Pump Sub-Materials
    m_khead = sb.add_material("kamoer_head", [0.024, 0.025, 0.030], roughness=0.32, specular=0.52)
    sb.mat_set_scalar(m_khead, "kh_cw", "Coat Weight", 0.20)
    sb.mat_set_scalar(m_khead, "kh_cr", "Coat Roughness", 0.25)

    m_krot = sb.add_material("kamoer_rotor", [0.80, 0.79, 0.74], roughness=0.25, specular=0.45)
    sb.mat_set_scalar(m_krot, "kr_sss", "Subsurface Weight", 0.35)
    sb.mat_set_scalar(m_krot, "kr_ss", "Subsurface Scale", 0.005)

    m_kmot = sb.add_material("kamoer_motor", "#B8C2CE", roughness=0.23, metal=0.94, anisotropy=0.55)
    sb.mat_add_grain(m_kmot, scale=1600.0, strength=0.05, distance=2.0e-5, detail=3.0, prefix="km")

    sb.add_material("kamoer_fasteners", "#E0E6EE", roughness=0.15, metal=0.97)
    sb.add_material("kamoer_primer", "#E88814", roughness=0.30, specular=0.45)

    m_ktube = sb.add_material("kamoer_tubing", [0.82, 0.77, 0.62], roughness=0.28, specular=0.42)
    sb.mat_set_scalar(m_ktube, "kt_sss", "Subsurface Weight", 0.55)
    sb.mat_set_scalar(m_ktube, "kt_ss", "Subsurface Scale", 0.006)

    # 9. 24K Gold-Plated YYFKGCP Magnetic Pogo Interface
    sb.add_material("gold_pogo", "#EBB63A", roughness=0.14, metal=0.98)

    # 10. Glossy Emerald FR-4 Solder-Mask PCB (NAU7802 tray scale, CM4 IO Base A, IMX708 cameras)
    m_pcbg = sb.add_material("pcb_green", [0.012, 0.145, 0.040], roughness=0.24, specular=0.55)
    sb.mat_set_scalar(m_pcbg, "pg_cw", "Coat Weight", 0.85)
    sb.mat_set_scalar(m_pcbg, "pg_cr", "Coat Roughness", 0.07)

    # 11. Matte-Black ENIG Mainboard PCB (companion-mainboard, CM4 module)
    m_pcbb = sb.add_material("pcb_black", [0.014, 0.016, 0.020], roughness=0.32, specular=0.45)
    sb.mat_set_scalar(m_pcbb, "pb_cw", "Coat Weight", 0.45)
    sb.mat_set_scalar(m_pcbb, "pb_cr", "Coat Roughness", 0.14)

    # 12. Black Anodized Extruded Aluminum Heatsink & IC packages
    sb.add_material("anodized_dark", [0.055, 0.060, 0.070], roughness=0.30, metal=0.86)

    # 13. Tin-Nickel RF Shield & Metallic Headers (ESP32-S3 shield, IO headers)
    sb.add_material("rf_shield", "#CFD6DF", roughness=0.22, metal=0.95)

    # 14. Tapered White 40A Platinum-Silicone Bung (translucent milky food-grade silicone!)
    m_bung = sb.add_material("silicone_white", [0.88, 0.91, 0.92], roughness=0.28, transmission=0.16, ior=1.41, specular=0.42)
    sb.mat_set_scalar(m_bung, "bg_sss", "Subsurface Weight", 0.65)
    sb.mat_set_scalar(m_bung, "bg_ss", "Subsurface Scale", 0.008)
    sb.mat_set_scalar(m_bung, "bg_cw", "Coat Weight", 0.35)
    sb.mat_set_scalar(m_bung, "bg_cr", "Coat Roughness", 0.16)

    # 15. Rigid Virgin PTFE Dip Tube (smooth satin pearl-white Teflon!)
    m_ptfe = sb.add_material("ptfe_white", [0.94, 0.94, 0.92], roughness=0.22, specular=0.40)
    sb.mat_set_scalar(m_ptfe, "pt_sss", "Subsurface Weight", 0.40)
    sb.mat_set_scalar(m_ptfe, "pt_ss", "Subsurface Scale", 0.004)
    sb.mat_set_scalar(m_ptfe, "pt_cw", "Coat Weight", 0.25)
    sb.mat_set_scalar(m_ptfe, "pt_cr", "Coat Roughness", 0.15)

    # 16. Rear Nameplate White Silkscreen Ink
    sb.add_material("white_ink", "#E8E8E4", roughness=0.42, specular=0.30)

    # 17. Brand Orange Privacy Shutter Flag (#FF9152)
    sb.add_material("brand_orange", "#FF9152", roughness=0.32, specular=0.45)

    # 18. Companion Optics Ring (cool optical sapphire glass)
    sb.add_material("optics_ring", [0.68, 0.80, 1.0], roughness=0.06, transmission=0.72, ior=1.54, emission=0.20)

    # 19. Waveshare 1.47" Glossy Black Optical Cover Bezel
    m_wglass = sb.add_material("display_bezel_glass", [0.006, 0.007, 0.010], roughness=0.04, specular=0.65)
    sb.mat_set_scalar(m_wglass, "dg_cw", "Coat Weight", 1.0)
    sb.mat_set_scalar(m_wglass, "dg_cr", "Coat Roughness", 0.015)

    # 20. Waveshare 1.47" Big Blue Glowing OLED Screen (anti-glare satin glass so #1749D1 stays vivid from all 3/4 angles!)
    m_oled = sb.add_material(
        "oled_screen",
        "#1749D1",
        roughness=0.12,
        emission=0.88,
        specular=0.32,
        texture=str(oled_texture_path.resolve()),
    )
    sb.mat_set_scalar(m_oled, "ol_cw", "Coat Weight", 0.42)
    sb.mat_set_scalar(m_oled, "ol_cr", "Coat Roughness", 0.05)

    # 21. Recessed Cobalt ON LED (luminous jewel glow emerging softly through recessed Ø1.5 mm bore!)
    sb.add_material("on_led_blue", [0.05, 0.40, 1.0], roughness=0.12, emission=15.0)

    # 22. Powder-Coated Deep Navy Yeti (#162642 exact prompt spec!)
    m_yeti = sb.add_material("yeti_navy", "#162642", roughness=0.45, specular=0.35)
    sb.mat_set_scalar(m_yeti, "yn_cw", "Coat Weight", 0.10)
    sb.mat_set_scalar(m_yeti, "yn_cr", "Coat Roughness", 0.36)
    sb.mat_add_grain(m_yeti, scale=2200.0, strength=0.12, distance=4.0e-5, detail=3.5, prefix="yn")

    # 23. Translucent Green Diet Mountain Dew 440 mL rPET Bottle (jewel-like glossy emerald rPET!)
    m_bdew = sb.add_material("bottle_dew_pet", [0.30, 0.86, 0.32], roughness=0.04, transmission=0.88, ior=1.57, specular=0.62)
    sb.mat_set_scalar(m_bdew, "bd_cw", "Coat Weight", 1.0)
    sb.mat_set_scalar(m_bdew, "bd_cr", "Coat Roughness", 0.018)
    sb.mat_node(
        m_bdew,
        "bd_abs",
        "ShaderNodeVolumeAbsorption",
        {"Color": [0.09, 0.62, 0.10, 1.0], "Density": 36.0},
    )
    sb.mat_link(m_bdew, "bd_abs", "Volume", "Material Output", "Volume")

    # 24. Translucent Sapphire-Blue SodaStream 440 mL rPET Bottle (Bay B in cutaway — reveals inner wall & PTFE!)
    m_bcola = sb.add_material("bottle_cola_pet", [0.20, 0.42, 0.92], roughness=0.04, transmission=0.88, ior=1.57, specular=0.62)
    sb.mat_set_scalar(m_bcola, "bc_cw", "Coat Weight", 1.0)
    sb.mat_set_scalar(m_bcola, "bc_cr", "Coat Roughness", 0.018)
    sb.mat_node(
        m_bcola,
        "bc_abs",
        "ShaderNodeVolumeAbsorption",
        {"Color": [0.05, 0.16, 0.72, 1.0], "Density": 42.0},
    )
    sb.mat_link(m_bcola, "bc_abs", "Volume", "Material Output", "Volume")

    # 25. Serene Architectural Calacatta Bianco Quartz (90% calm warm-white slab with delicate feathery silver-taupe veins!)
    m_q = sb.add_material("calacatta_quartz", "#E0E3E6", roughness=0.16, specular=0.46)
    sb.mat_set_scalar(m_q, "cq_cw", "Coat Weight", 0.55)
    sb.mat_set_scalar(m_q, "cq_cr", "Coat Roughness", 0.07)
    sb.mat_node(m_q, "cq_tc", "ShaderNodeTexCoord")
    sb.mat_node(m_q, "cq_vm", "ShaderNodeVectorMath", {"1": [0.95, 2.35, 1.35]}, {"operation": "MULTIPLY"})
    sb.mat_node(m_q, "cq_n1", "ShaderNodeTexNoise", {"Scale": 1.85, "Detail": 5.5, "Roughness": 0.55, "Distortion": 1.05})
    c_white = hex_to_linear("#E4E6E4")
    c_mist = hex_to_linear("#D6D9DD")
    c_vein = hex_to_linear("#BCC2C9")
    c_warm = hex_to_linear("#CFC9BF")
    sb.mat_node(
        m_q,
        "cq_r",
        "ShaderNodeValToRGB",
        ramp=[
            (0.00, [*c_white, 1.0]),
            (0.47, [*c_white, 1.0]),
            (0.515, [*c_mist, 1.0]),
            (0.54, [*c_vein, 1.0]),
            (0.56, [*c_warm, 1.0]),
            (0.59, [*c_white, 1.0]),
            (1.00, [*c_white, 1.0]),
        ],
    )
    sb.mat_node(m_q, "cq_b", "ShaderNodeBump", {"Strength": 0.018, "Distance": 3.5e-5})
    sb.mat_link(m_q, "cq_tc", "Object", "cq_vm", "0")
    sb.mat_link(m_q, "cq_vm", "Vector", "cq_n1", "Vector")
    sb.mat_link(m_q, "cq_n1", "Fac", "cq_r", "Fac")
    sb.mat_link(m_q, "cq_r", "Color", "Principled BSDF", "Base Color")
    sb.mat_link(m_q, "cq_n1", "Fac", "cq_b", "Height")
    sb.mat_link(m_q, "cq_b", "Normal", "Principled BSDF", "Normal")

    # 25b. Ultra-Calm Architectural Honed White Quartz Backsplash (whisper-soft veining so matte-black hardware pops!)
    m_qb = sb.add_material("calacatta_backsplash", "#E6E7E5", roughness=0.26, specular=0.38)
    sb.mat_node(m_qb, "qb_tc", "ShaderNodeTexCoord")
    sb.mat_node(m_qb, "qb_vm", "ShaderNodeVectorMath", {"1": [0.85, 1.0, 2.1]}, {"operation": "MULTIPLY"})
    sb.mat_node(m_qb, "qb_n", "ShaderNodeTexNoise", {"Scale": 1.65, "Detail": 4.5, "Roughness": 0.52, "Distortion": 0.90})
    cb_w = hex_to_linear("#EAEAE7")
    cb_v = hex_to_linear("#D2D5D9")
    sb.mat_node(
        m_qb,
        "qb_r",
        "ShaderNodeValToRGB",
        ramp=[(0.00, [*cb_w, 1.0]), (0.48, [*cb_w, 1.0]), (0.54, [*cb_v, 1.0]), (0.60, [*cb_w, 1.0]), (1.00, [*cb_w, 1.0])],
    )
    sb.mat_link(m_qb, "qb_tc", "Object", "qb_vm", "0")
    sb.mat_link(m_qb, "qb_vm", "Vector", "qb_n", "Vector")
    sb.mat_link(m_qb, "qb_n", "Fac", "qb_r", "Fac")
    sb.mat_link(m_qb, "qb_r", "Color", "Principled BSDF", "Base Color")

    # 26. Architectural Warm-Alabaster Studio Plinth (clean crisp separation against cyclorama backdrop!)
    m_plinth = sb.add_material("studio_plinth", "#CDD2DA", roughness=0.38, specular=0.36)
    sb.mat_add_grain(m_plinth, scale=650.0, strength=0.045, distance=5.5e-5, detail=4.0, prefix="pl")

    # 27. Seamless Architectural Studio Cyclorama Backdrop
    sb.add_material("studio_cyc", "#DCE1E8", roughness=0.86, specular=0.14)
    sb.add_material("kitchen_wall", "#E2DFD9", roughness=0.72, specular=0.18)
    sb.add_material("cabinet_oak", "#9A7A54", roughness=0.45, specular=0.32)

    # 28. Borosilicate Clear Pint Glass (crisp IOR 1.51 crystal with faint emerald-aqua optical edge absorption)
    m_gl = sb.add_material("borosilicate_glass", [0.97, 0.995, 1.0], roughness=0.018, transmission=1.0, ior=1.51)
    sb.mat_node(
        m_gl,
        "gl_abs",
        "ShaderNodeVolumeAbsorption",
        {"Color": [0.90, 0.985, 0.96, 1.0], "Density": 4.5},
    )
    sb.mat_link(m_gl, "gl_abs", "Volume", "Material Output", "Volume")

    # 29. Sparkling Carbonated Diet Mountain Dew Soda (golden-citrus translucent fizz!)
    m_soda = sb.add_material("soda_dew", [1.0, 1.0, 1.0], roughness=0.035)
    sb.mat_make_clear_liquid(
        m_soda,
        tint_lin=[0.96, 0.99, 0.62],
        vol_color=[0.92, 0.95, 0.12],
        vol_density=24.0,
        roughness=0.035,
        reflection=0.88,
        ior=1.333,
    )

    # 30. Aerated Carbonated Water Stream (crystal-clear sparkling jet with lively frothy micro-aeration!)
    m_ws = sb.add_material("water_stream", [1.0, 1.0, 1.0], roughness=0.07)
    sb.mat_node(m_ws, "ws_tr", "ShaderNodeBsdfTransparent", {"Color": [0.94, 0.985, 1.0, 1.0]})
    sb.mat_node(m_ws, "ws_gl", "ShaderNodeBsdfAnisotropic", {"Color": [1.0, 1.0, 1.0, 1.0], "Roughness": 0.06})
    sb.mat_node(m_ws, "ws_fr", "ShaderNodeFresnel", {"IOR": 1.333})
    sb.mat_node(m_ws, "ws_mx", "ShaderNodeMixShader")
    sb.mat_node(m_ws, "ws_pos", "ShaderNodeNewGeometry")
    sb.mat_node(m_ws, "ws_n", "ShaderNodeTexNoise", {"Scale": 520.0, "Detail": 4.0}, {"noise_dimensions": "4D"})
    sb.mat_node(m_ws, "ws_b", "ShaderNodeBump", {"Strength": 0.36, "Distance": 1.0e-4})
    sb.mat_node(m_ws, "ws_df", "ShaderNodeBsdfDiffuse", {"Color": [0.92, 0.98, 1.0, 1.0], "Roughness": 0.20})
    sb.mat_node(m_ws, "ws_am", "ShaderNodeMixShader", {"0": 0.17})
    sb.mat_node(m_ws, "ws_em", "ShaderNodeEmission", {"Color": [0.90, 0.97, 1.0, 1.0], "Strength": 0.05})
    sb.mat_node(m_ws, "ws_ad", "ShaderNodeAddShader")
    sb.mat_link(m_ws, "ws_pos", "Position", "ws_n", "Vector")
    sb.mat_link(m_ws, "ws_n", "Fac", "ws_b", "Height")
    sb.mat_link(m_ws, "ws_b", "Normal", "ws_gl", "Normal")
    sb.mat_link(m_ws, "ws_fr", "Fac", "ws_mx", "0")
    sb.mat_link(m_ws, "ws_tr", "BSDF", "ws_mx", "1")
    sb.mat_link(m_ws, "ws_gl", "BSDF", "ws_mx", "2")
    sb.mat_link(m_ws, "ws_mx", "Shader", "ws_am", "1")
    sb.mat_link(m_ws, "ws_df", "BSDF", "ws_am", "2")
    sb.mat_link(m_ws, "ws_am", "Shader", "ws_ad", "0")
    sb.mat_link(m_ws, "ws_em", "Emission", "ws_ad", "1")
    sb.mat_link(m_ws, "ws_ad", "Shader", "Material Output", "Surface")

    # 31. Golden-Citrus Diet Mountain Dew Concentrate Stream (sunlit golden-citrus translucent nectar!)
    m_fs = sb.add_material("flavor_stream", [1.0, 0.90, 0.14], roughness=0.03, transmission=0.88, ior=1.38, emission=0.05)
    sb.mat_set_scalar(m_fs, "fs_cw", "Coat Weight", 1.0)
    sb.mat_set_scalar(m_fs, "fs_cr", "Coat Roughness", 0.012)
    sb.mat_node(
        m_fs,
        "fs_abs",
        "ShaderNodeVolumeAbsorption",
        {"Color": [0.98, 0.78, 0.02, 1.0], "Density": 135.0},
    )
    sb.mat_link(m_fs, "fs_abs", "Volume", "Material Output", "Volume")

    # 32. Wet Crystalline Cubed Ice (clear refractive outer shell + frosty inner scatter!)
    m_ice = sb.add_material("ice_cubed", [0.96, 0.99, 1.0], roughness=0.045, transmission=0.95, ior=1.309)
    sb.mat_set_scalar(m_ice, "ic_cw", "Coat Weight", 1.0)
    sb.mat_set_scalar(m_ice, "ic_cr", "Coat Roughness", 0.012)
    sb.mat_node(m_ice, "ic_sc", "ShaderNodeVolumeScatter", {"Color": [0.95, 0.985, 1.0, 1.0], "Density": 11.0})
    sb.mat_link(m_ice, "ic_sc", "Volume", "Material Output", "Volume")
    sb.mat_add_grain(m_ice, scale=150.0, strength=0.045, distance=2.2e-4, detail=3.0, prefix="ic")

    # 33. Effervescent CO2 Micro-Bubbles & Splash Drops
    m_bub = sb.add_material("bubble_air", [1.0, 1.0, 1.0], roughness=0.03)
    sb.mat_node(m_bub, "b_tr", "ShaderNodeBsdfTransparent", {"Color": [1.0, 1.0, 1.0, 1.0]})
    sb.mat_node(m_bub, "b_gl", "ShaderNodeBsdfAnisotropic", {"Color": [1.0, 1.0, 1.0, 1.0], "Roughness": 0.03})
    sb.mat_node(m_bub, "b_fr", "ShaderNodeFresnel", {"IOR": 1.333})
    sb.mat_node(m_bub, "b_mx", "ShaderNodeMixShader")
    sb.mat_node(m_bub, "b_em", "ShaderNodeEmission", {"Color": [0.92, 0.98, 1.0, 1.0]})
    sb.mat_node(m_bub, "b_es", "ShaderNodeMath", {"1": 0.80}, {"operation": "MULTIPLY"})
    sb.mat_node(m_bub, "b_ad", "ShaderNodeAddShader")
    sb.mat_link(m_bub, "b_fr", "Fac", "b_mx", "0")
    sb.mat_link(m_bub, "b_tr", "BSDF", "b_mx", "1")
    sb.mat_link(m_bub, "b_gl", "BSDF", "b_mx", "2")
    sb.mat_link(m_bub, "b_fr", "Fac", "b_es", "0")
    sb.mat_link(m_bub, "b_es", "Value", "b_em", "Strength")
    sb.mat_link(m_bub, "b_mx", "Shader", "b_ad", "0")
    sb.mat_link(m_bub, "b_em", "Emission", "b_ad", "1")
    sb.mat_link(m_bub, "b_ad", "Shader", "Material Output", "Surface")

    sb.add_material("water_drop", [0.96, 0.99, 1.0], roughness=0.03, transmission=0.94, ior=1.333)
    sb.add_material("drain_well", [0.008, 0.009, 0.011], roughness=0.85)


# =============================================================================
# CAD GLB -> CYCLES MATERIAL MAPPER + UV PROJECTION FOR WAVESHARE SCREEN
# =============================================================================


def classify_cad_material(node_name: str) -> str:
    n = node_name.lower()
    if n == "waveshare-147-screen":
        return "oled_screen"
    if n == "waveshare-147-glass":
        return "display_bezel_glass"
    if n == "front-on-led":
        return "on_led_blue"
    if "ballast-plate" in n:
        return "steel_a36"
    if "grate" in n or n == "yeti-20oz-rim":
        return "stainless_316l"
    if n == "yeti-20oz-body":
        return "yeti_navy"
    if "tal220b" in n:
        return "aluminum_cnc"
    if "pogo-" in n:
        return "gold_pogo"
    if "bung" in n:
        return "silicone_white"
    if "ptfe" in n:
        return "ptfe_white"
    if "nameplate-ink" in n:
        return "white_ink"
    if "orange-flag" in n:
        return "brand_orange"
    if "optics-ring" in n:
        return "optics_ring"
    if "bottle-gen1" in n or "bottle-gen2-left" in n:
        return "bottle_dew_pet"
    if "bottle-gen2-right" in n:
        return "bottle_cola_pet"
    if "kamoer" in n:
        if "motor_body" in n:
            return "kamoer_motor"
        if "rotor_housing" in n:
            return "kamoer_rotor"
        if "fasteners" in n:
            return "kamoer_fasteners"
        if "primer" in n:
            return "kamoer_primer"
        if "silicone_outlets" in n:
            return "kamoer_tubing"
        return "kamoer_head"
    if n in ("tray-scale-pcb", "cm4-io-base-a", "cam1-imx708", "cam2-imx708"):
        return "pcb_green"
    if n in ("companion-mainboard-pcb", "cm4-module"):
        return "pcb_black"
    if n in ("cm4-heatsink", "companion-mainboard-comps"):
        return "anodized_dark"
    if n in ("cm4-io-headers", "companion-mainboard-esp32"):
        return "rf_shield"
    if any(k in n for k in ("feet", "silicone-basin", "nozzle-tip-boot", "front-tactile-button", "touchflo-gasket")):
        return "silicone_dark"
    if any(
        k in n
        for k in (
            "dock-slide",
            "dock-head-left-carriage",
            "dock-head-right-carriage",
            "dock-head-left-body",
            "dock-head-right-body",
            "dock-head-left-raised-carriage",
            "dock-head-left-raised-body",
            "privacy-shutter-slider",
            "waveshare-147-body",
            "dc-barrel-jack",
            "nameplate-base",
        )
    ):
        return "petg_satin"
    # Primary Companion & Touch-Flo fluted structural parts: matte Fiberon PET-GF15
    return "petgf"


def compute_screen_uvs(vertices_m: np.ndarray) -> np.ndarray:
    """Planar UV projection for the 15-deg front-brow landscape Waveshare 1.47" OLED panel."""
    pitch = math.radians(15.0)
    brow_up = np.array([0.0, math.sin(pitch), math.cos(pitch)], dtype=np.float64)
    x = vertices_m[:, 0].astype(np.float64)
    s = vertices_m.astype(np.float64) @ brow_up
    u = (x - x.min()) / max(float(x.max() - x.min()), 1e-6)
    v = (s - s.min()) / max(float(s.max() - s.min()), 1e-6)
    return np.column_stack([np.clip(u, 0.0, 1.0), np.clip(v, 0.0, 1.0)]).astype(np.float32)


def import_cad_glb(
    sb: HeroSceneBuilder,
    glb_path: Path,
    skip_names: Optional[set[str]] = None,
    mat_overrides: Optional[Dict[str, str]] = None,
    crease_deg: float = 36.0,
) -> int:
    """Import all CAD solids from a GLB with crisp crease-split normals and PBR materials."""
    skip = skip_names or set()
    overrides = mat_overrides or {}
    parts = parse_glb_meshes(glb_path)
    total_tris = 0
    for part in parts:
        name = part["name"]
        if name in skip:
            continue
        mat = overrides.get(name) or classify_cad_material(name)
        v = part["vertices"]
        t = part["triangles"]
        total_tris += len(t)

        # Tiny 12-tri planar boxes (PCBs, headers) render cleanest with flat shading
        if len(t) <= 32 and name != "waveshare-147-screen":
            sb.add_mesh(name, v, t, material=mat, smooth=False)
            continue

        sv, st, sn = compute_crease_split_normals(v, t, crease_deg=crease_deg)
        uvs = compute_screen_uvs(sv) if name == "waveshare-147-screen" else None
        sb.add_mesh(name, sv, st, material=mat, vertex_normals=sn, uvs=uvs, smooth=True)
    return total_tris


# =============================================================================
# PHOTOREALISTIC BEVERAGE, GLASS, ICE & STREAM GENERATORS
# =============================================================================


def pint_inner_r(z_local: float) -> float:
    t = max(0.0, min(1.0, (z_local - 0.011) / (0.140 - 0.011)))
    return 0.0282 + (0.0394 - 0.0282) * t


def add_hero_pint_glass_and_soda(
    sb: HeroSceneBuilder,
    at: Sequence[float],
    fill_z: float = 0.104,
) -> None:
    """Museum-grade 128-sided borosilicate pint glass + sparkling Diet Mtn Dew + cubed ice + CO2 bubbles."""
    # 1. Double-walled borosilicate pint glass (H=142 mm, Ø62->Ø84 mm matching CAD pint-glass-140mm!)
    prof = [
        (0.0, 0.0),
        (0.0270, 0.0),
        (0.0305, 0.0012),
        (0.0312, 0.0038),
        (0.0318, 0.0110),
        (0.0419, 0.1390),
        (0.0420, 0.1410),
        (0.0415, 0.1420),
        (0.0405, 0.1422),
        (0.0397, 0.1414),
        (0.0394, 0.1390),
        (0.0282, 0.0115),
        (0.0265, 0.0110),
        (0.0, 0.0110),
    ]
    sb.add_lathe("Hero_PintGlass", prof, material="borosilicate_glass", at=at, sides=128, split=True)

    # 2. Sparkling Diet Mountain Dew liquid volume (+0.15 mm overlap with inner wall to eliminate TIR air-gap!)
    z_bot = 0.0112
    r_bot = pint_inner_r(z_bot) + 0.00015
    r_top = pint_inner_r(fill_z) + 0.00015
    men_h = 0.0024
    liq_prof = [
        (0.0, z_bot),
        (r_bot * 0.96, z_bot),
        (r_bot, z_bot + 0.001),
        (r_top, fill_z + men_h),
        (r_top - 0.0022, fill_z + men_h * 0.40),
        (r_top - 0.0060, fill_z + men_h * 0.08),
        (r_top - 0.0110, fill_z),
        (0.0, fill_z),
    ]
    sb.add_lathe("Hero_SodaVolume", liq_prof, material="soda_dew", at=at, sides=96, split=True)

    # 3. Organic superellipsoid crystal cubed ice (10 cubes packed naturally & bobbing above meniscus!)
    def sgnpow(val: float, exp: float) -> float:
        return math.copysign(abs(val) ** exp, val)

    def make_ice_template(name: str, sz_m: float, seed: int) -> None:
        rng = random.Random(seed)
        sides, rings = 22, 14
        p = 4.4
        sx = sz_m * 0.5 * rng.uniform(0.92, 1.08)
        sy = sz_m * 0.5 * rng.uniform(0.90, 1.06)
        sz = sz_m * 0.5 * rng.uniform(0.84, 1.00)
        verts = []
        for j in range(rings + 1):
            theta = j * math.pi / rings
            st, ct = math.sin(theta), math.cos(theta)
            for i in range(sides):
                phi = i * 2.0 * math.pi / sides
                x = sx * sgnpow(st, 2.0 / p) * sgnpow(math.cos(phi), 2.0 / p)
                y = sy * sgnpow(st, 2.0 / p) * sgnpow(math.sin(phi), 2.0 / p)
                z = sz * sgnpow(ct, 2.0 / p)
                if z > 0:
                    z *= 1.0 - 0.09 * math.exp(-((x / sx) ** 2 + (y / sy) ** 2) * 3.0)
                verts.append([x, y, z])
        tris = []
        for j in range(rings):
            for i in range(sides):
                inext = (i + 1) % sides
                a, b = j * sides + i, j * sides + inext
                c, d = (j + 1) * sides + inext, (j + 1) * sides + i
                tris.append([a, d, c])
                tris.append([a, c, b])
        sb.add_mesh(name, np.array(verts, dtype=np.float32), np.array(tris, dtype=np.uint32), material="ice_cubed", smooth=True, hidden=True)

    make_ice_template("IceCube_A", 0.0225, seed=17)
    make_ice_template("IceCube_B", 0.0205, seed=31)
    bx, by, bz = at
    # Hand-placed collision-free stack inside pint glass so top cubes gleam right through the meniscus!
    ice_poses = [
        # Lower submerged layer
        (-0.013, -0.010, 0.052, (0.35, 0.22, 0.60), "IceCube_A"),
        (0.014, -0.008, 0.056, (-0.28, 0.41, 1.15), "IceCube_B"),
        (0.001, 0.014, 0.060, (0.45, -0.30, 2.10), "IceCube_A"),
        # Mid layer
        (-0.015, 0.010, 0.078, (-0.42, 0.28, 0.85), "IceCube_B"),
        (0.015, 0.011, 0.082, (0.31, -0.48, 1.72), "IceCube_A"),
        (-0.003, -0.016, 0.080, (0.20, 0.36, 2.65), "IceCube_B"),
        # Upper floating layer peeking cleanly above fill_z=0.104 (leaving center clear for both streams!)
        (-0.018, -0.006, 0.103, (0.28, -0.32, 0.42), "IceCube_A"),
        (0.019, 0.006, 0.105, (-0.36, 0.24, 1.38), "IceCube_B"),
        (-0.007, 0.019, 0.106, (0.40, 0.18, 2.25), "IceCube_A"),
        (0.014, -0.016, 0.102, (-0.22, -0.38, 0.95), "IceCube_B"),
    ]
    for idx, (dx, dy, dz, rot, src) in enumerate(ice_poses):
        sb.add_instance(f"Hero_Ice_{idx:02d}", src, location=[bx + dx, by + dy, bz + dz], rotation=rot)

    # 4. Effervescent CO2 micro-bubbles clinging to glass inner wall & rising along meniscus
    sb.add_sphere("Hero_BubSrc", 0.00095, [0.0, 0.0, -5.0], "bubble_air", sides=10, rings=6, hidden=True)
    rng = random.Random(2026)
    for i in range(110):
        u = rng.random()
        if u < 0.42:
            zl = fill_z - rng.uniform(0.0003, 0.0028)
            r = pint_inner_r(zl) * rng.uniform(0.86, 0.992)
        elif u < 0.84:
            zl = rng.uniform(0.016, fill_z - 0.002)
            r = pint_inner_r(zl) * rng.uniform(0.94, 0.992)
        else:
            zl = rng.uniform(0.020, fill_z - 0.003)
            r = pint_inner_r(zl) * math.sqrt(rng.random()) * 0.78
        ang = rng.uniform(0.0, 2.0 * math.pi)
        sc = rng.uniform(0.55, 1.65)
        sb.add_instance(
            f"Hero_Bub_{i:03d}",
            "Hero_BubSrc",
            location=[bx + r * math.cos(ang), by + r * math.sin(ang), bz + zl],
            scale=[sc, sc, sc],
        )

    # 5. Subtle splash micro-beads & fizz ring right where the twin streams enter the soda surface
    sb.add_sphere("Hero_DropSrc", 0.0014, [0.0, 0.0, -5.0], "water_drop", sides=12, rings=8, hidden=True)
    for i in range(22):
        ang = rng.uniform(0.0, 2.0 * math.pi)
        rr = rng.uniform(0.003, 0.018)
        dz = rng.uniform(0.001, 0.014)
        sc = rng.uniform(0.55, 1.45)
        sb.add_instance(
            f"Hero_Splash_{i:02d}",
            "Hero_DropSrc",
            location=[bx + 0.003 + rr * math.cos(ang), by - 0.004 + rr * math.sin(ang), bz + fill_z + dz],
            scale=[sc, sc, sc * rng.uniform(0.8, 1.3)],
        )


def add_sinkside_converging_streams(sb: HeroSceneBuilder, fill_z: float = 0.104) -> None:
    """Exact CAD-aligned aerated carbonated water jet (Touch-Flo 40°) + golden-citrus concentrate jet (Companion 8°)."""
    # 1. Touch-Flo aerated carbonated water stream:
    #    Exits (0, -0.134, 0.1884) at 40° forward from vertical, curving naturally under gravity into (0, -0.173, fill_z)
    p0 = np.array([0.0, -0.1344, 0.1880], dtype=np.float64)
    p1 = np.array([0.0, -0.1725, fill_z - 0.006], dtype=np.float64)
    tf_rad = math.radians(40.0)
    t0 = np.array([0.0, -math.sin(tf_rad), -math.cos(tf_rad)], dtype=np.float64) * 0.076
    t1 = np.array([0.0, -0.018, -0.105], dtype=np.float64)
    w_pts = []
    w_rads = []
    n_seg = 28
    for k in range(n_seg):
        s = k / (n_seg - 1)
        h00 = 2 * s**3 - 3 * s**2 + 1
        h10 = s**3 - 2 * s**2 + s
        h01 = -2 * s**3 + 3 * s**2
        h11 = s**3 - s**2
        pt = h00 * p0 + h10 * t0 + h01 * p1 + h11 * t1
        w_pts.append(pt)
        # Slightly thicker aerated core widening gently at impact
        w_rads.append(0.00235 * (1.0 - 0.14 * s + 0.18 * (s**3)))
    sb.add_swept_stream("Hero_WaterStream", w_pts, w_rads, material="water_stream", sides=26, seed=41, ripple_amp=0.11)

    # 2. Companion golden-citrus Diet Mountain Dew concentrate laminar stream:
    #    Exits Companion nozzle (0.022, -0.162, 0.2158) along exact rotated 8° tilt toward Touch-Flo!
    tilt = math.radians(8.0)
    yaw = math.radians(-68.81014)
    f_dir = normalize([math.sin(tilt) * math.sin(yaw), -math.sin(tilt) * math.cos(yaw), -math.cos(tilt)])
    f_start = np.array([0.0220, -0.1620, 0.2157], dtype=np.float64)
    total_dz = f_start[2] - (fill_z - 0.006)
    f_pts = []
    f_rads = []
    n_f = 24
    for k in range(n_f):
        s = k / (n_f - 1)
        # Gentle gravity acceleration curve downward while preserving initial 8° launch vector
        dist = (total_dz * s) / (-f_dir[2])
        pt = f_start + f_dir * dist + np.array([0.0, 0.0, -0.0025 * (s**2)])
        f_pts.append(pt)
        f_rads.append(0.00145 * (1.0 - 0.12 * s))
    sb.add_swept_stream("Hero_FlavorStream", f_pts, f_rads, material="flavor_stream", sides=22, seed=73, ripple_amp=0.05)


def add_yeti_ice_and_liner(sb: HeroSceneBuilder, cx: float = 0.0, cy: float = -0.114, z_base: float = 0.035) -> None:
    """Add authentic brushed stainless inner liner + glistening cubed ice inside the open 20 oz Navy Yeti!"""
    # Brushed stainless inner vacuum liner inside Yeti mouth (r=38.8 mm < 39.4 mm CAD inner bore!)
    liner_prof = [
        (0.0, 0.110),
        (0.0360, 0.110),
        (0.0388, 0.165),
        (0.0391, 0.166),
    ]
    sb.add_lathe("Yeti_InnerLiner", liner_prof, material="stainless_316l", at=[cx, cy, z_base], sides=64, split=True)
    # Soda fill inside Yeti (z_local = 0.115 .. 0.150 -> world Z = 0.150 .. 0.185)
    sb.add_lathe(
        "Yeti_SodaFill",
        [(0.0, 0.115), (0.0365, 0.115), (0.0382, 0.150), (0.0, 0.150)],
        material="soda_dew",
        at=[cx, cy, z_base],
        sides=64,
        split=True,
    )
    # 4 ice cubes peeking realistically inside the Yeti rim
    def sgnpow(val: float, exp: float) -> float:
        return math.copysign(abs(val) ** exp, val)

    sides, rings, p = 18, 12, 4.4
    sx = sy = sz = 0.0105
    verts = []
    for j in range(rings + 1):
        theta = j * math.pi / rings
        st, ct = math.sin(theta), math.cos(theta)
        for i in range(sides):
            phi = i * 2.0 * math.pi / sides
            verts.append([
                sx * sgnpow(st, 2.0 / p) * sgnpow(math.cos(phi), 2.0 / p),
                sy * sgnpow(st, 2.0 / p) * sgnpow(math.sin(phi), 2.0 / p),
                sz * sgnpow(ct, 2.0 / p),
            ])
    tris = []
    for j in range(rings):
        for i in range(sides):
            inext = (i + 1) % sides
            a, b = j * sides + i, j * sides + inext
            c, d = (j + 1) * sides + inext, (j + 1) * sides + i
            tris.append([a, d, c])
            tris.append([a, c, b])
    sb.add_mesh("Yeti_IceSrc", np.array(verts, dtype=np.float32), np.array(tris, dtype=np.uint32), material="ice_cubed", smooth=True, hidden=True)
    for idx, (dx, dy, dz, rot) in enumerate([
        (-0.014, -0.010, 0.153, (0.3, 0.4, 0.5)),
        (0.014, -0.007, 0.155, (-0.25, 0.35, 1.4)),
        (0.002, 0.014, 0.156, (0.4, -0.25, 2.1)),
        (-0.004, -0.016, 0.149, (0.2, -0.4, 0.9)),
    ]):
        sb.add_instance(f"Yeti_Ice_{idx}", "Yeti_IceSrc", location=[cx + dx, cy + dy, z_base + dz], rotation=rot)


# =============================================================================
# 4 HERO SCENE CONSTRUCTORS
# =============================================================================


def build_hero_sinkside(samples: int, oled_tex: Path) -> Tuple[Path, Path, int]:
    """Hero 1: Companion sink-side beside brushed stainless undermount sink & Derek's real Touch-Flo."""
    sb = HeroSceneBuilder(
        samples=samples,
        threshold=0.012 if samples >= 96 else 0.022,
        max_bounces=16,
        transmission_bounces=14,
        transparent_bounces=14,
        seed=101,
        world_hex="#CFD7E2",
        world_strength=0.14,
    )
    register_hero_materials(sb, oled_tex)

    # Import real native Rust CAD GLB (skip placeholder pint glass & CAD preview jets!)
    n_tris = import_cad_glb(
        sb,
        CAD_SCENES_DIR / "companion-sinkside-touchflo.glb",
        skip_names={"pint-glass-140mm", "preview-water-jet", "preview-flavor-jet"},
        crease_deg=36.0,
    )

    # Photorealistic borosilicate pint glass + ice + carbonated soda + converging water & flavor streams!
    add_hero_pint_glass_and_soda(sb, at=[0.0, -0.1665, 0.0], fill_z=0.104)
    add_sinkside_converging_streams(sb, fill_z=0.104)

    # Architectural Calacatta Quartz Countertop Wing (Z = -0.036 .. 0.000 m) with beveled undermount sink cutout!
    # Cutout sits cleanly beside Touch-Flo & pint glass: X in [-0.46, -0.068], Y in [-0.30, -0.010]
    counter = sb.add_box("Quartz_Countertop", [1.90, 0.64, 0.036], [0.05, -0.12, -0.018], "calacatta_quartz", bevel=0.0035, bevel_segments=5)
    cut = sb.add_box("Sink_Cutout", [0.392, 0.29, 0.14], [-0.264, -0.155, 0.0], "calacatta_quartz", bevel=0.026, bevel_segments=8, hidden=True)
    counter["difference"].append(cut["name"])

    # Brushed 316L Stainless Undermount Sink Basin right beneath cutout
    sink = sb.add_box("Undermount_Sink", [0.416, 0.314, 0.175], [-0.264, -0.155, -0.092], "stainless_316l", bevel=0.028, bevel_segments=8)
    sink_hol = sb.add_box("Sink_Hollow", [0.400, 0.298, 0.20], [-0.264, -0.155, -0.068], "stainless_316l", bevel=0.024, bevel_segments=8, hidden=True)
    sink["difference"].append(sink_hol["name"])

    # Chrome basket drain strainer inside sink floor (Z = -0.178)
    sb.add_cylinder("Sink_DrainRing", 0.044, 0.003, [-0.22, -0.155, -0.178], "chrome", sides=48)
    sb.add_cylinder("Sink_DrainWell", 0.032, 0.004, [-0.22, -0.155, -0.1785], "drain_well", sides=36)
    sb.add_cylinder("Sink_DrainCap", 0.012, 0.004, [-0.22, -0.155, -0.177], "chrome", sides=28)

    # Subtle brushed stainless kitchen main faucet arching gracefully over the left sink basin
    sb.add_cylinder("MainTap_Base", 0.022, 0.011, [-0.215, 0.028, 0.0055], "stainless_316l", sides=48)
    sb.add_curve(
        "MainTap_Neck",
        [
            [-0.215, 0.028, 0.010],
            [-0.215, 0.028, 0.225],
            [-0.215, -0.028, 0.305],
            [-0.215, -0.115, 0.298],
            [-0.215, -0.152, 0.232],
        ],
        radius=0.0105,
        material="stainless_316l",
        bezier=True,
    )
    sb.add_curve(
        "MainTap_Lever",
        [[-0.202, 0.028, 0.048], [-0.168, 0.028, 0.054], [-0.166, -0.008, 0.084]],
        radius=0.0048,
        material="stainless_316l",
        bezier=True,
    )

    # Whisper-Calm Honed Calacatta Architectural Backsplash Slab (Y = +0.072 m)
    sb.add_box("Quartz_Backsplash", [2.60, 0.022, 0.70], [0.05, 0.083, 0.34], "calacatta_backsplash", bevel=0.002, bevel_segments=3)
    sb.add_box("Base_Cabinet", [2.60, 0.48, 0.60], [0.05, -0.16, -0.336], "cabinet_oak")

    # Calibrated Architectural Kitchen + Studio Lighting Rig (~14-18 W/m^2 under AgX - Very High Contrast!)
    sb.add_area_light("Key_Window", [-1.05, -0.95, 0.78], [0.12, -0.08, 0.14], energy=14.5, size=1.10, size_y=0.85, color="#FFF7ED")
    sb.add_area_light("Top_Scrim", [0.14, -0.22, 1.15], [0.06, -0.10, 0.14], energy=6.5, size=1.05, size_y=0.70, color="#F6F9FF")
    sb.add_area_light("Fill_Right", [1.05, -0.60, 0.42], [0.16, -0.10, 0.14], energy=6.2, size=0.85, size_y=0.65, color="#E6F0FF")
    sb.add_area_light("Rim_Back", [0.65, 0.25, 0.68], [0.10, -0.10, 0.18], energy=7.2, size=0.75, size_y=0.35, color="#FFFFFF")
    sb.add_area_light("Glass_StripL", [-0.36, -0.44, 0.22], [0.00, -0.166, 0.095], energy=1.8, size=0.05, size_y=0.40, color="#FFFFFF")
    sb.add_area_light("Glass_StripR", [0.22, -0.58, 0.24], [0.00, -0.166, 0.095], energy=1.5, size=0.05, size_y=0.38, color="#FFFDF5")

    # Hero 3/4 Front-Left Architectural Camera: cleanly frames stainless undermount sink + main tap (left),
    # full Touch-Flo + pint glass + converging aerated water & golden-citrus streams (center), and full Companion (right)!
    out_png = HERO_DIR / "hero-sinkside-kitchen.png"
    sb.add_frame(
        out_png,
        cam_pos=[-0.355, -0.960, 0.445],
        cam_target=[0.025, -0.105, 0.142],
        lens=50.0,
        focus=[0.045, -0.165, 0.145],
        aperture=7.1,
    )

    scene_path, bin_path = sb.write(BUILD_SCENES_DIR / "hero_sinkside.scene.json")
    return scene_path, bin_path, n_tris


def build_hero_standalone(samples: int, oled_tex: Path) -> Tuple[Path, Path, int]:
    """Hero 2: Companion standalone countertop mode with 35 mm magnetic scale tray & 20 oz Navy Yeti."""
    sb = HeroSceneBuilder(
        samples=samples,
        threshold=0.012 if samples >= 96 else 0.022,
        max_bounces=14,
        transmission_bounces=12,
        transparent_bounces=12,
        seed=202,
        world_hex="#D6DEE8",
        world_strength=0.16,
    )
    register_hero_materials(sb, oled_tex)

    n_tris = import_cad_glb(
        sb,
        CAD_SCENES_DIR / "companion-standalone.glb",
        crease_deg=36.0,
    )

    # Add authentic stainless vacuum liner + glistening ice inside the open Navy Yeti mouth!
    add_yeti_ice_and_liner(sb, cx=0.0, cy=-0.114, z_base=0.035)

    # Calacatta Quartz Architectural Countertop Slab + Calm Architectural Backsplash Wall
    sb.add_box("Quartz_Counter", [3.00, 1.40, 0.036], [0.0, 0.08, -0.018], "calacatta_quartz", bevel=0.004, bevel_segments=5)
    sb.add_cyclorama("Studio_Sweep", width=10.0, y_front=-1.40, y_curve=0.80, z_floor=-0.037, z_top=2.40, radius=0.30, material="studio_cyc")
    sb.add_box("Rear_Wall", [5.00, 0.02, 1.40], [0.0, 0.45, 0.68], "kitchen_wall")

    # Calibrated Raking Product Studio Rig (crisp highlights along ALL 164 matte-black flutes, R12 corners & Navy Yeti!)
    sb.add_area_light("Key_LeftRake", [-1.05, -0.62, 0.68], [-0.02, 0.04, 0.14], energy=16.5, size=1.00, size_y=0.80, color="#FFF7EE")
    sb.add_area_light("Top_Softbox", [0.04, -0.18, 1.12], [0.0, -0.02, 0.14], energy=7.2, size=0.95, size_y=0.70, color="#F8FAFF")
    sb.add_area_light("Fill_Right", [0.98, -0.78, 0.44], [0.0, -0.02, 0.13], energy=6.0, size=0.80, size_y=0.65, color="#E4EFFF")
    sb.add_area_light("Rim_BackLeft", [-0.68, 0.56, 0.60], [-0.02, 0.06, 0.18], energy=9.5, size=0.65, size_y=0.45, color="#FFFFFF")
    sb.add_area_light("Yeti_Strip", [-0.46, -0.56, 0.25], [0.0, -0.114, 0.12], energy=2.1, size=0.065, size_y=0.42, color="#FFFFFF")

    # Hero Front-Left 3/4 Camera: commanding, balanced unclipped framing from tray feet to Z=293.5mm turret crown!
    out_png = HERO_DIR / "hero-standalone-counter.png"
    sb.add_frame(
        out_png,
        cam_pos=[-0.495, -0.810, 0.365],
        cam_target=[-0.006, -0.012, 0.144],
        lens=55.0,
        focus=[-0.015, -0.055, 0.155],
        aperture=7.1,
    )

    scene_path, bin_path = sb.write(BUILD_SCENES_DIR / "hero_standalone.scene.json")
    return scene_path, bin_path, n_tris


def build_hero_bottle_swap(samples: int, oled_tex: Path) -> Tuple[Path, Path, int]:
    """Hero 3: 25° upright Bay A tilt-out bottle swap with 2-stage captive rail, silicone bung & PTFE dip tube."""
    sb = HeroSceneBuilder(
        samples=samples,
        threshold=0.012 if samples >= 96 else 0.022,
        max_bounces=14,
        transmission_bounces=12,
        transparent_bounces=12,
        seed=303,
        world_hex="#D6DEE8",
        world_strength=0.16,
    )
    register_hero_materials(sb, oled_tex)

    n_tris = import_cad_glb(
        sb,
        CAD_SCENES_DIR / "companion-bottle-swap.glb",
        crease_deg=36.0,
    )

    # Full-width Calacatta quartz countertop (no visible far table cutoff!) + wide seamless architectural backdrop
    sb.add_box("Quartz_Counter", [4.40, 1.60, 0.036], [0.0, 0.22, -0.018], "calacatta_quartz", bevel=0.004, bevel_segments=5)
    sb.add_cyclorama("Studio_Sweep", width=10.0, y_front=-1.40, y_curve=0.90, z_floor=-0.037, z_top=2.60, radius=0.35, material="studio_cyc")

    # Calibrated 3-Point + Luminous Rim + Bay-A Bottle Key (makes translucent emerald rPET bottle glow cleanly!)
    sb.add_area_light("Key_FrontRight", [0.95, -0.90, 0.80], [-0.04, -0.02, 0.21], energy=16.5, size=1.10, size_y=0.90, color="#FFF7EE")
    sb.add_area_light("Fill_FrontLeft", [-1.08, -0.80, 0.58], [-0.04, 0.00, 0.20], energy=7.6, size=0.95, size_y=0.75, color="#EAF2FF")
    sb.add_area_light("Top_Softbox", [-0.05, -0.18, 1.25], [-0.04, -0.02, 0.22], energy=7.2, size=1.00, size_y=0.80, color="#FFFFFF")
    sb.add_area_light("Rim_Back", [0.48, 0.65, 0.68], [-0.05, 0.00, 0.24], energy=11.0, size=0.85, size_y=0.60, color="#FFFFFF")
    sb.add_area_light("Bottle_Key", [0.18, -0.58, 0.34], [-0.042, 0.00, 0.13], energy=2.8, size=0.22, size_y=0.38, color="#FFFDF8")

    # Hero Elevated 3/4 Front-Right Camera: full Z = 0..408 mm unclipped with tight commanding magazine framing!
    out_png = HERO_DIR / "hero-bottle-swap.png"
    sb.add_frame(
        out_png,
        cam_pos=[0.415, -0.955, 0.480],
        cam_target=[-0.042, -0.015, 0.202],
        lens=50.0,
        focus=[-0.045, -0.020, 0.205],
        aperture=8.0,
    )

    scene_path, bin_path = sb.write(BUILD_SCENES_DIR / "hero_bottle_swap.scene.json")
    return scene_path, bin_path, n_tris


def build_hero_cutaway(samples: int, oled_tex: Path) -> Tuple[Path, Path, int]:
    """Hero 4: Dramatic studio technical cutaway on a clean light architectural studio plinth."""
    sb = HeroSceneBuilder(
        samples=samples,
        threshold=0.012 if samples >= 96 else 0.022,
        max_bounces=14,
        transmission_bounces=12,
        transparent_bounces=12,
        seed=404,
        world_hex="#DCE2EB",
        world_strength=0.18,
    )
    register_hero_materials(sb, oled_tex)

    n_tris = import_cad_glb(
        sb,
        CAD_SCENES_DIR / "companion-cutaway.glb",
        crease_deg=35.0,
    )

    # Clean beveled light architectural studio plinth + extra-wide 10 m seamless cyclorama (ZERO edge artifacts!)
    sb.add_box("Studio_Plinth", [0.54, 0.54, 0.050], [0.0, 0.025, -0.025], "studio_plinth", bevel=0.004, bevel_segments=5)
    sb.add_cyclorama("Studio_Sweep", width=10.0, y_front=-1.80, y_curve=1.15, z_floor=-0.050, z_top=3.00, radius=0.40, material="studio_cyc")

    # Dramatic Studio Technical Cutaway Rig:
    # Illuminates BOTH the forward bay (ballast, sapphire bottle, Kamoer pump, load cell, gold pogos) AND
    # deep into the rear electronics chimney (CM4102000 heatsink, CM4-IO-BASE-A, companion-mainboard & ESP32 shield)!
    sb.add_area_light("Key_Cutaway", [1.08, -0.66, 0.70], [0.02, 0.04, 0.14], energy=16.5, size=1.10, size_y=0.85, color="#FFF8F0")
    sb.add_area_light("Chimney_Fill", [0.85, 0.14, 0.30], [0.00, 0.16, 0.15], energy=8.5, size=0.55, size_y=0.45, color="#F6FAFF")
    sb.add_area_light("Fill_Left", [-0.98, -0.84, 0.52], [-0.02, -0.02, 0.13], energy=7.2, size=0.90, size_y=0.70, color="#E6F0FF")
    sb.add_area_light("Top_Strip", [0.10, -0.15, 1.15], [0.00, 0.02, 0.14], energy=6.8, size=0.95, size_y=0.70, color="#FFFFFF")
    sb.add_area_light("Rim_BackRight", [0.85, 0.68, 0.58], [0.02, 0.05, 0.14], energy=9.2, size=0.80, size_y=0.55, color="#FFFFFF")
    sb.add_area_light("Detail_Kicker", [0.50, -0.48, 0.15], [0.01, -0.04, 0.03], energy=2.5, size=0.22, size_y=0.14, color="#FFFDF5")

    # Hero Dramatic Studio 3/4 Front-Right Cutaway Camera: full unclipped framing showcasing studio plinth & every subsystem!
    out_png = HERO_DIR / "hero-cutaway-studio.png"
    sb.add_frame(
        out_png,
        cam_pos=[0.650, -0.640, 0.360],
        cam_target=[-0.006, 0.024, 0.144],
        lens=53.0,
        focus=[0.015, 0.015, 0.135],
        aperture=8.0,
    )

    scene_path, bin_path = sb.write(BUILD_SCENES_DIR / "hero_cutaway.scene.json")
    return scene_path, bin_path, n_tris


# =============================================================================
# MAIN CLI + PARALLEL MODAL L40S DISPATCH
# =============================================================================


SHOT_BUILDERS: Dict[str, Tuple[str, Callable[[int, Path], Tuple[Path, Path, int]], str]] = {
    "sinkside": ("hero-sinkside-kitchen.png", build_hero_sinkside, "pouring"),
    "standalone": ("hero-standalone-counter.png", build_hero_standalone, "ready"),
    "bottle-swap": ("hero-bottle-swap.png", build_hero_bottle_swap, "swap"),
    "cutaway": ("hero-cutaway-studio.png", build_hero_cutaway, "ready"),
}


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--samples", type=int, default=128, help="Cycles samples per hero render (default: 128).")
    parser.add_argument(
        "--only",
        type=str,
        default=None,
        help="Comma-separated subset of shots to build/render: sinkside,standalone,bottle-swap,cutaway",
    )
    parser.add_argument("--gpu", type=str, default="L40S", help="Modal GPU type (default: L40S).")
    parser.add_argument("--no-render", action="store_true", help="Only build .scene.json + .bin without dispatching to Modal.")
    args = parser.parse_args(argv)

    selected = list(SHOT_BUILDERS.keys())
    if args.only:
        selected = [s.strip() for s in args.only.split(",") if s.strip()]
        for s in selected:
            if s not in SHOT_BUILDERS:
                raise SystemExit(f"Unknown shot '{s}'. Valid choices: {', '.join(SHOT_BUILDERS.keys())}")

    t_build0 = time.monotonic()
    oled_textures = generate_oled_textures()
    scene_paths: List[Path] = []

    for key in selected:
        out_name, builder, oled_state = SHOT_BUILDERS[key]
        ts = time.monotonic()
        scene_path, bin_path, n_tris = builder(args.samples, oled_textures[oled_state])
        dt = time.monotonic() - ts
        print(
            f"[build] {key:12s} -> {out_name:28s} | {n_tris:7,d} CAD tris | "
            f"{bin_path.stat().st_size / (1024*1024):.1f} MB bin | {dt:.2f}s",
            flush=True,
        )
        scene_paths.append(scene_path)

    print(f"[build] prepared {len(scene_paths)} scene(s) in {time.monotonic() - t_build0:.2f}s", flush=True)

    if args.no_render:
        return 0

    cmd = ["modal-python", str(MODAL_BLENDER_SCRIPT), "render", "--gpu", args.gpu, *[str(p) for p in scene_paths]]
    print(f"[dispatch] running: {' '.join(cmd)}", flush=True)
    t_ren0 = time.monotonic()
    subprocess.run(cmd, check=True)
    t_ren = time.monotonic() - t_ren0
    print(f"[done] Modal render finished in {t_ren:.2f}s wall", flush=True)

    for key in selected:
        out_path = HERO_DIR / SHOT_BUILDERS[key][0]
        if out_path.is_file():
            sz_kb = out_path.stat().st_size / 1024.0
            with Image.open(out_path) as im:
                print(f"[output] {out_path.name:28s} | {im.size[0]}x{im.size[1]} | {sz_kb:.1f} KB", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
