"""Tier 1 CM4 deterministic edge pre-processor, soft ToF fusion, and RAM-only ZDR ring buffer."""

from __future__ import annotations

import io
import math
import time
from collections import deque
from dataclasses import asdict, dataclass, field
from typing import Any, Deque, Dict, List, Optional, Sequence, Tuple

try:
    import numpy as np
except ImportError:  # pragma: no cover - fallback when run under plain system python3
    np = None  # type: ignore[assignment]

from PIL import Image

from .cup_profiles import (
    CupMatchCandidate,
    CupProfile,
    DEFAULT_CUP_PROFILES,
    compute_dhash_hex,
    match_cup_profiles,
)
from .schemas import ActiveChannel, EdgeTelemetry

# Locked Companion optical geometry from ARCHITECTURE.md §2.3
TOF_MOUNT_Z_MM = 268.0
TRAY_SURFACE_Z_MM = 35.0
TOF_FOV_DEG = 45.0
TOF_ZONE_PITCH_DEG = TOF_FOV_DEG / 8.0


@dataclass
class StreamAnalysis:
    """Cam 2 air-gap ROI stream presence and aerated-jet analysis."""

    optical_stream_score: float
    motion_delta_score: float
    jet_streak_score: float
    baseline_compared: bool
    stream_detected_edge: bool
    reason: str

    def to_dict(self) -> Dict[str, Any]:
        return asdict(self)


@dataclass
class TofFusionMetrics:
    """Soft VL53L5CX 8x8 ToF vessel geometry fusion (clear-glass 940 nm dropout safe)."""

    available: bool
    background_depth_mm: float
    min_center_depth_mm: float
    median_center_depth_mm: float
    rim_rise_mm: float
    estimated_rim_height_mm: Optional[float]
    estimated_mouth_diameter_mm: Optional[float]
    alignment_offset_mm: float
    clear_glass_dropout_suspected: bool
    vessel_presence_soft_score: float
    notes: str
    elevated_zone_count: int = 0
    full_grid_span_zones: int = 0
    wide_object_suspected: bool = False

    def to_dict(self) -> Dict[str, Any]:
        return asdict(self)


@dataclass
class LightingMetrics:
    """Fast frame luminance, glare, and dark-kitchen detection for Tier-3 escalation."""

    mean_luma: float
    clipped_highlight_frac: float
    deep_shadow_frac: float
    dim_lighting: bool
    harsh_glare: bool
    optical_vessel_edge_score: float

    def to_dict(self) -> Dict[str, Any]:
        return asdict(self)


@dataclass
class RamAuditEntry:
    """Single cropped pour thumbnail stored strictly in volatile CM4 RAM (0 B disk / 0 B cloud)."""

    timestamp_ms: int
    dhash_cam1: str
    dhash_cam2: str
    cam1_jpeg_bytes: bytes
    cam2_jpeg_bytes: bytes
    summary: Dict[str, Any] = field(default_factory=dict)

    @property
    def total_bytes(self) -> int:
        return len(self.cam1_jpeg_bytes) + len(self.cam2_jpeg_bytes)


class LocalRamAuditBuffer:
    """Volatile RAM-only ring buffer holding at most 10 cropped pour frames (strict 0 B ZDR)."""

    def __init__(self, max_frames: int = 10, thumb_size: Tuple[int, int] = (240, 135)) -> None:
        if max_frames < 1 or max_frames > 10:
            raise ValueError("Companion ZDR policy caps local RAM audit buffer at 1..10 frames")
        self._max_frames = max_frames
        self._thumb_size = thumb_size
        self._entries: Deque[RamAuditEntry] = deque(maxlen=max_frames)

    @property
    def max_frames(self) -> int:
        return self._max_frames

    def __len__(self) -> int:
        return len(self._entries)

    def _encode_thumb_ram(self, image: Optional[Image.Image]) -> Tuple[bytes, str]:
        if image is None:
            return b"", ""
        dhash = compute_dhash_hex(image)
        thumb = image.convert("RGB").resize(self._thumb_size, Image.Resampling.BILINEAR)
        buf = io.BytesIO()
        thumb.save(buf, format="JPEG", quality=72)
        return buf.getvalue(), dhash

    def push(
        self,
        cam1: Optional[Image.Image],
        cam2: Optional[Image.Image],
        summary: Optional[Dict[str, Any]] = None,
        timestamp_ms: Optional[int] = None,
    ) -> RamAuditEntry:
        """Store cropped thumbnails strictly in memory; never touches disk or network."""
        c1_bytes, h1 = self._encode_thumb_ram(cam1)
        c2_bytes, h2 = self._encode_thumb_ram(cam2)
        entry = RamAuditEntry(
            timestamp_ms=int(timestamp_ms if timestamp_ms is not None else time.time() * 1000),
            dhash_cam1=h1,
            dhash_cam2=h2,
            cam1_jpeg_bytes=c1_bytes,
            cam2_jpeg_bytes=c2_bytes,
            summary=dict(summary or {}),
        )
        self._entries.append(entry)
        return entry

    def list_entries(self) -> List[RamAuditEntry]:
        return list(self._entries)

    def ram_bytes_used(self) -> int:
        return sum(e.total_bytes for e in self._entries)

    def clear(self) -> None:
        self._entries.clear()


@dataclass
class EdgeAnalysisResult:
    """Complete Tier-1 deterministic edge gate result (<15 ms target on CM4)."""

    processing_ms: float
    should_call_cloud: bool
    hard_block_reason: Optional[str]
    stream: StreamAnalysis
    tof: TofFusionMetrics
    lighting: LightingMetrics
    cup_shortlist: List[CupMatchCandidate]
    escalation_hints: List[str]

    def to_prompt_context(self) -> Dict[str, Any]:
        return {
            "processing_ms": round(self.processing_ms, 2),
            "stream": self.stream.to_dict(),
            "tof": self.tof.to_dict(),
            "lighting": self.lighting.to_dict(),
            "cup_shortlist": [c.to_dict() for c in self.cup_shortlist],
            "escalation_hints": list(self.escalation_hints),
        }


def _to_luma_small(image: Image.Image, size: Tuple[int, int] = (160, 90)) -> Any:
    gray = image.convert("L").resize(size, Image.Resampling.BILINEAR)
    if np is not None:
        return np.asarray(gray, dtype=np.float32)
    w, h = gray.size
    data = list(gray.get_flattened_data()) if hasattr(gray, "get_flattened_data") else list(gray.getdata())
    return [data[r * w : (r + 1) * w] for r in range(h)]


def analyze_cam2_air_gap_stream(
    cam2: Optional[Image.Image],
    cam2_baseline: Optional[Image.Image] = None,
    telemetry: Optional[EdgeTelemetry] = None,
) -> StreamAnalysis:
    """Detect active water stream in Cam 2's air-gap ROI using frame diff + aerated-jet streak cues."""
    hw_stream = bool(telemetry.cam2_stream_detected) if telemetry else False
    if cam2 is None:
        return StreamAnalysis(
            optical_stream_score=0.90 if hw_stream else 0.0,
            motion_delta_score=0.0,
            jet_streak_score=0.0,
            baseline_compared=False,
            stream_detected_edge=hw_stream,
            reason="no_cam2_image_using_telemetry" if hw_stream else "no_cam2_image",
        )

    w, h = 160, 90
    cur = _to_luma_small(cam2, (w, h))
    # Air-gap ROI between Touch-Flo tip and glass rim: upper-central corridor
    x0, x1 = int(w * 0.25), int(w * 0.75)
    y0, y1 = int(h * 0.05), int(h * 0.62)

    motion_score = 0.0
    baseline_compared = False

    if np is not None:
        roi = cur[y0:y1, x0:x1]
        if cam2_baseline is not None:
            base = _to_luma_small(cam2_baseline, (w, h))
            base_roi = base[y0:y1, x0:x1]
            diff = np.abs(roi - base_roi)
            changed_frac = float(np.mean(diff > 16.0))
            bright_gain_frac = float(np.mean((roi - base_roi) > 22.0))
            col_energy = np.mean(diff, axis=0)
            peak_col_ratio = float(np.max(col_energy) / (np.mean(col_energy) + 1e-3))
            # A real pouring jet creates concentrated bright vertical change across the air gap
            motion_score = min(
                1.0,
                0.55 * min(1.0, changed_frac / 0.12)
                + 0.30 * min(1.0, bright_gain_frac / 0.06)
                + 0.15 * min(1.0, max(0.0, peak_col_ratio - 1.4) / 2.2),
            )
            baseline_compared = True

        # Single-frame vertical/slanted aerated-jet streak extractor
        gx = np.abs(roi[:, 2:] - roi[:, :-2]) * 0.5
        gy = np.abs(roi[2:, :] - roi[:-2, :]) * 0.5
        gx_c = gx[1:-1, :]
        gy_c = gy[:, 1:-1]
        bright_core = roi[1:-1, 1:-1] > 165.0
        # Aerated water stream has strong horizontal intensity transitions (vertical column edges)
        vert_anisotropy = float(np.mean(gx_c) / (np.mean(gy_c) + 1e-3))
        bright_edge_frac = float(np.mean((gx_c > 18.0) & bright_core))
        col_bright_profile = np.mean(roi > 175.0, axis=0)
        # Jet occupies a narrow vertical band (not a uniformly white wall)
        narrow_jet_cols = float(np.sum(col_bright_profile > 0.35)) / max(1, roi.shape[1])
        narrow_bonus = 1.0 if (0.02 <= narrow_jet_cols <= 0.32) else 0.25
        jet_score = min(
            1.0,
            (
                0.50 * min(1.0, bright_edge_frac / 0.045)
                + 0.30 * min(1.0, max(0.0, vert_anisotropy - 1.05) / 1.1)
                + 0.20 * narrow_bonus
            )
            * (0.4 + 0.6 * narrow_bonus),
        )
    else:
        # Pure-Python fallback
        roi_rows = [cur[y][x0:x1] for y in range(y0, y1)]
        rw = x1 - x0
        rh = y1 - y0
        if cam2_baseline is not None:
            base = _to_luma_small(cam2_baseline, (w, h))
            base_rows = [base[y][x0:x1] for y in range(y0, y1)]
            changed = 0
            bright_gain = 0
            total = rw * rh
            for y in range(rh):
                for x in range(rw):
                    d = roi_rows[y][x] - base_rows[y][x]
                    if abs(d) > 16:
                        changed += 1
                    if d > 22:
                        bright_gain += 1
            motion_score = min(1.0, 0.65 * min(1.0, (changed / total) / 0.12) + 0.35 * min(1.0, (bright_gain / total) / 0.06))
            baseline_compared = True

        gx_sum = 0.0
        gy_sum = 0.0
        bright_edges = 0
        count = max(1, (rh - 2) * (rw - 2))
        for y in range(1, rh - 1):
            for x in range(1, rw - 1):
                gx_v = abs(roi_rows[y][x + 1] - roi_rows[y][x - 1]) * 0.5
                gy_v = abs(roi_rows[y + 1][x] - roi_rows[y - 1][x]) * 0.5
                gx_sum += gx_v
                gy_sum += gy_v
                if gx_v > 18.0 and roi_rows[y][x] > 165:
                    bright_edges += 1
        aniso = gx_sum / (gy_sum + 1e-3)
        jet_score = min(
            1.0,
            0.60 * min(1.0, (bright_edges / count) / 0.045)
            + 0.40 * min(1.0, max(0.0, aniso - 1.05) / 1.1),
        )

    if baseline_compared:
        optical_score = max(motion_score, 0.70 * motion_score + 0.30 * jet_score)
        edge_detected = (optical_score >= 0.58) or hw_stream
        reason = "baseline_diff_stream" if edge_detected else "baseline_diff_quiet"
    else:
        optical_score = jet_score
        # Without baseline diff, combine optical streak with hardware Cam2/audio corroboration
        audio_ok = (telemetry.audio_hiss_prob >= 0.55) if telemetry else False
        edge_detected = hw_stream or (jet_score >= 0.78) or (jet_score >= 0.55 and audio_ok)
        reason = "hw_or_single_frame_jet" if edge_detected else "no_stream_detected"

    return StreamAnalysis(
        optical_stream_score=round(optical_score, 3),
        motion_delta_score=round(motion_score, 3),
        jet_streak_score=round(jet_score, 3),
        baseline_compared=baseline_compared,
        stream_detected_edge=edge_detected,
        reason=reason,
    )


def analyze_lighting_and_edges(
    cam1: Optional[Image.Image],
    cam2: Optional[Image.Image],
    lux: float,
) -> LightingMetrics:
    """Measure brightness, specular glare, and optical vessel edge structure in <5 ms."""
    imgs = [im for im in (cam1, cam2) if im is not None]
    if not imgs:
        return LightingMetrics(
            mean_luma=120.0,
            clipped_highlight_frac=0.0,
            deep_shadow_frac=0.0,
            dim_lighting=(lux < 30.0),
            harsh_glare=False,
            optical_vessel_edge_score=0.5,
        )

    lumas: List[float] = []
    clips: List[float] = []
    shadows: List[float] = []
    edges: List[float] = []

    for im in imgs:
        arr = _to_luma_small(im, (128, 72))
        if np is not None:
            lumas.append(float(np.mean(arr)))
            clips.append(float(np.mean(arr >= 244.0)))
            shadows.append(float(np.mean(arr <= 22.0)))
            # Central vessel region gradient magnitude
            c = arr[10:64, 24:104]
            gx = np.abs(c[:, 1:] - c[:, :-1])[:-1, :]
            gy = np.abs(c[1:, :] - c[:-1, :])[:, :-1]
            grad = np.hypot(gx, gy)
            edge_frac = float(np.mean(grad > 14.0))
            edges.append(min(1.0, edge_frac / 0.14))
        else:
            flat = [px for row in arr for px in row]
            n = max(1, len(flat))
            lumas.append(sum(flat) / n)
            clips.append(sum(1 for px in flat if px >= 244) / n)
            shadows.append(sum(1 for px in flat if px <= 22) / n)
            strong = 0
            tot = 0
            for y in range(10, 63):
                for x in range(24, 103):
                    gx = abs(arr[y][x + 1] - arr[y][x])
                    gy = abs(arr[y + 1][x] - arr[y][x])
                    if math.hypot(gx, gy) > 14.0:
                        strong += 1
                    tot += 1
            edges.append(min(1.0, (strong / max(1, tot)) / 0.14))

    mean_luma = sum(lumas) / len(lumas)
    clip_frac = max(clips)
    shadow_frac = sum(shadows) / len(shadows)
    edge_score = max(edges)

    dim_lighting = (lux < 30.0) or (mean_luma < 45.0 and shadow_frac > 0.40)
    harsh_glare = (clip_frac > 0.25) or (lux > 3000.0)

    return LightingMetrics(
        mean_luma=round(mean_luma, 1),
        clipped_highlight_frac=round(clip_frac, 4),
        deep_shadow_frac=round(shadow_frac, 4),
        dim_lighting=dim_lighting,
        harsh_glare=harsh_glare,
        optical_vessel_edge_score=round(edge_score, 3),
    )


def analyze_tof_soft_fusion(
    telemetry: EdgeTelemetry,
    optical_vessel_edge_score: float,
) -> TofFusionMetrics:
    """Soft VL53L5CX 8x8 ToF vessel-presence fusion that never hard-vetoes 940 nm clear glass."""
    grid = telemetry.tof_grid_8x8_mm
    surface_z_mm = TRAY_SURFACE_Z_MM if telemetry.tray_attached else 0.0
    expected_bg_mm = TOF_MOUNT_Z_MM - surface_z_mm

    if grid is None:
        scale_present = telemetry.tray_attached and (telemetry.scale_grams or 0.0) >= 40.0
        soft_score = 0.85 if scale_present else max(0.45, optical_vessel_edge_score)
        return TofFusionMetrics(
            available=False,
            background_depth_mm=expected_bg_mm,
            min_center_depth_mm=expected_bg_mm,
            median_center_depth_mm=expected_bg_mm,
            rim_rise_mm=0.0,
            estimated_rim_height_mm=None,
            estimated_mouth_diameter_mm=None,
            alignment_offset_mm=0.0,
            clear_glass_dropout_suspected=False,
            vessel_presence_soft_score=round(soft_score, 3),
            notes="ToF unavailable; using scale + optical presence",
        )

    # Perimeter zones estimate background plane (countertop, tray grate, or sink floor).
    # Use 85th percentile so a wide flat object (e.g., 240 mm dinner plate) covering >50% of
    # the perimeter does not pull background depth up onto the object itself.
    perimeter: List[float] = []
    for r in range(8):
        for c in range(8):
            if r in (0, 7) or c in (0, 7):
                v = grid[r][c]
                if 20.0 <= v <= 1500.0:
                    perimeter.append(v)
    perimeter.sort()
    bg_depth = max(perimeter[int(0.90 * (len(perimeter) - 1))], expected_bg_mm) if perimeter else expected_bg_mm

    # Full 8x8 footprint scan detects oversized non-drinkware (dinner plates, pet bowls, 2L pitchers)
    all_elevated: List[Tuple[int, int, float]] = []
    for r in range(8):
        for c in range(8):
            v = grid[r][c]
            if 10.0 < v < 1200.0 and (bg_depth - v) >= 28.0:
                all_elevated.append((r, c, v))
    elevated_zone_count = len(all_elevated)
    if all_elevated:
        all_rs = [rc[0] for rc in all_elevated]
        all_cs = [rc[1] for rc in all_elevated]
        full_grid_span_zones = max(max(all_rs) - min(all_rs) + 1, max(all_cs) - min(all_cs) + 1)
    else:
        full_grid_span_zones = 0
    # Normal single-serving glasses/tumblers (Ø78-96 mm) span <=6 zones and <=24 zones total;
    # dinner plates (240 mm), dog bowls (165 mm), and large pitchers span 7-8 full zones (>=34 zones).
    wide_object_suspected = (elevated_zone_count >= 34) or (full_grid_span_zones >= 7)

    # Central 4x4 zones cover the vessel dispense axis
    center_vals: List[float] = []
    elevated_coords: List[Tuple[int, int, float]] = []
    invalid_or_far_center = 0
    for r in range(2, 6):
        for c in range(2, 6):
            v = grid[r][c]
            if v <= 10.0 or v >= 1200.0:
                invalid_or_far_center += 1
            else:
                center_vals.append(v)
                if (bg_depth - v) >= 28.0:
                    elevated_coords.append((r, c, v))

    center_vals.sort()
    min_center = center_vals[0] if center_vals else bg_depth
    med_center = center_vals[len(center_vals) // 2] if center_vals else bg_depth
    rim_rise = max(0.0, bg_depth - min_center)

    # Estimate rim height above tray/counter and rough mouth diameter from elevated zone span
    est_rim_height: Optional[float] = None
    est_mouth_diam: Optional[float] = None
    align_offset_mm = 0.0

    if elevated_coords:
        est_rim_height = max(0.0, (TOF_MOUNT_Z_MM - min_center) - surface_z_mm)
        rs = [rc[0] for rc in elevated_coords]
        cs = [rc[1] for rc in elevated_coords]
        span_zones = max(max(rs) - min(rs) + 1, max(cs) - min(cs) + 1)
        zone_mm = 2.0 * min_center * math.tan(math.radians(TOF_ZONE_PITCH_DEG / 2.0))
        est_mouth_diam = span_zones * zone_mm
        mean_r = sum(rs) / len(rs)
        mean_c = sum(cs) / len(cs)
        offset_zones = math.hypot(mean_r - 3.5, mean_c - 3.5)
        align_offset_mm = offset_zones * zone_mm

    # 940 nm clear-glass multi-path attenuation check (DD-10!):
    # Clear glass with clear water frequently returns near-background depth or noisy dropouts
    scale_confirms_vessel = telemetry.tray_attached and (telemetry.scale_grams or 0.0) >= 40.0
    optical_confirms_vessel = optical_vessel_edge_score >= 0.28
    clear_glass_dropout = (
        rim_rise < 35.0
        and (scale_confirms_vessel or optical_confirms_vessel or invalid_or_far_center >= 2)
    )

    if rim_rise >= 35.0:
        soft_score = min(1.0, 0.70 + 0.30 * min(1.0, (rim_rise - 35.0) / 100.0))
        if rim_rise < 155.0:
            notes = (
                f"ToF highest IR-reflective surface rise {rim_rise:.0f} mm "
                "(on clear glass with ice, 940 nm IR passes through the transparent glass rim and "
                "reflects off the internal ice top surface, NOT the glass rim; mouth_diameter is only "
                "the inner IR cluster width)"
            )
        else:
            notes = (
                f"ToF solid opaque rim rise {rim_rise:.0f} mm "
                "(mouth_diameter is inner ToF cluster width; trust Cam 1/2 for true rim diameter)"
            )
    elif clear_glass_dropout:
        # NEVER hard-veto clear glass on low ToF rise!
        soft_score = 0.85 if scale_confirms_vessel else max(0.60, optical_vessel_edge_score)
        notes = (
            f"Low ToF rise ({rim_rise:.0f} mm) overridden by "
            f"{'scale mass' if scale_confirms_vessel else 'optical edges'} "
            "(940 nm clear-glass multi-path attenuation)"
        )
    else:
        soft_score = max(0.0, min(0.45, rim_rise / 75.0))
        notes = f"Low ToF rise ({rim_rise:.0f} mm) and no scale/edge confirmation"

    if wide_object_suspected:
        notes += (
            f"; WARNING oversized ToF footprint ({elevated_zone_count}/64 zones, span={full_grid_span_zones}/8) "
            "— verify carefully whether this is a dinner plate, pet bowl, pot, or large multi-serving pitcher!"
        )

    return TofFusionMetrics(
        available=True,
        background_depth_mm=round(bg_depth, 1),
        min_center_depth_mm=round(min_center, 1),
        median_center_depth_mm=round(med_center, 1),
        rim_rise_mm=round(rim_rise, 1),
        estimated_rim_height_mm=round(est_rim_height, 1) if est_rim_height is not None else None,
        estimated_mouth_diameter_mm=round(est_mouth_diam, 1) if est_mouth_diam is not None else None,
        alignment_offset_mm=round(align_offset_mm, 1),
        clear_glass_dropout_suspected=clear_glass_dropout,
        vessel_presence_soft_score=round(soft_score, 3),
        notes=notes,
        elevated_zone_count=elevated_zone_count,
        full_grid_span_zones=full_grid_span_zones,
        wide_object_suspected=wide_object_suspected,
    )


class EdgeGate:
    """Tier 1 deterministic CM4 edge gate uniting stream ROI, soft ToF, cup matching, and RAM ZDR."""

    def __init__(
        self,
        cup_profiles: Sequence[CupProfile] = DEFAULT_CUP_PROFILES,
        audit_buffer: Optional[LocalRamAuditBuffer] = None,
    ) -> None:
        self.cup_profiles = tuple(cup_profiles)
        self.audit_buffer = audit_buffer if audit_buffer is not None else LocalRamAuditBuffer(max_frames=10)

    def analyze(
        self,
        telemetry: EdgeTelemetry,
        cam1: Optional[Image.Image] = None,
        cam2: Optional[Image.Image] = None,
        cam2_baseline: Optional[Image.Image] = None,
        record_ram_audit: bool = False,
    ) -> EdgeAnalysisResult:
        t0 = time.perf_counter()

        # Hard hardware privacy gate: closed shutter cuts 5V_CM4 = 0.0 V (ZERO cloud calls!)
        if not telemetry.shutter_open:
            dt = (time.perf_counter() - t0) * 1000.0
            return EdgeAnalysisResult(
                processing_ms=dt,
                should_call_cloud=False,
                hard_block_reason="PRIVACY_SHUTTER_CLOSED",
                stream=StreamAnalysis(0.0, 0.0, 0.0, False, False, "shutter_closed"),
                tof=TofFusionMetrics(False, 268.0, 268.0, 268.0, 0.0, None, None, 0.0, False, 0.0, "shutter_closed"),
                lighting=LightingMetrics(0.0, 0.0, 1.0, True, False, 0.0),
                cup_shortlist=[],
                escalation_hints=[],
            )

        # Defense-in-depth Plain Water bypass: never wake cloud or store audit frames.
        if telemetry.active_channel == ActiveChannel.PLAIN_WATER.value:
            dt = (time.perf_counter() - t0) * 1000.0
            return EdgeAnalysisResult(
                processing_ms=dt,
                should_call_cloud=False,
                hard_block_reason="PLAIN_WATER_BYPASS",
                stream=StreamAnalysis(0.0, 0.0, 0.0, False, False, "plain_water_bypass"),
                tof=TofFusionMetrics(False, 268.0, 268.0, 268.0, 0.0, None, None, 0.0, False, 0.0, "plain_water_bypass"),
                lighting=LightingMetrics(0.0, 0.0, 0.0, False, False, 0.0),
                cup_shortlist=[],
                escalation_hints=[],
            )

        lighting = analyze_lighting_and_edges(cam1, cam2, telemetry.lux)
        stream = analyze_cam2_air_gap_stream(cam2, cam2_baseline=cam2_baseline, telemetry=telemetry)
        tof = analyze_tof_soft_fusion(telemetry, optical_vessel_edge_score=lighting.optical_vessel_edge_score)

        shortlist = match_cup_profiles(
            image_cam1=cam1,
            image_cam2=cam2,
            rim_height_mm=tof.estimated_rim_height_mm,
            mouth_diameter_mm=tof.estimated_mouth_diameter_mm,
            scale_grams=telemetry.scale_grams,
            tray_attached=telemetry.tray_attached,
            profiles=self.cup_profiles,
            top_k=3,
        )

        escalation_hints: List[str] = []
        if lighting.dim_lighting:
            escalation_hints.append("dim_lighting")
        if lighting.harsh_glare:
            escalation_hints.append("harsh_glare")
        if tof.clear_glass_dropout_suspected:
            escalation_hints.append("clear_glass_tof_dropout")
        if tof.wide_object_suspected:
            escalation_hints.append("oversized_non_drinkware_suspected")
        if (
            shortlist
            and shortlist[0].score >= 0.65
            and shortlist[0].color_score >= 0.55
            and shortlist[0].metric_score >= 0.55
            and shortlist[0].tare_plausible
            and shortlist[0].profile.vessel_type == "opaque_tumbler"
            and not lighting.dim_lighting
        ):
            escalation_hints.append(f"opaque_candidate:{shortlist[0].profile.profile_id}")

        # Determine if there is any candidate signal worth spending cloud tokens on.
        # Note: if cameras are provided directly (e.g., benchmark evaluation), we allow cloud
        # verification unless hardware shutter is closed or Plain Water bypass is active.
        scale_present = telemetry.tray_attached and (telemetry.scale_grams or 0.0) >= 35.0
        any_signal = (
            tof.vessel_presence_soft_score >= 0.45
            or scale_present
            or stream.stream_detected_edge
            or telemetry.audio_hiss_prob >= 0.50
            or lighting.optical_vessel_edge_score >= 0.25
        )
        should_call_cloud = any_signal or (cam1 is not None or cam2 is not None)
        hard_block_reason: Optional[str] = None
        if not should_call_cloud:
            hard_block_reason = "NO_VESSEL_OR_STREAM_IN_ZONE"

        dt = (time.perf_counter() - t0) * 1000.0
        result = EdgeAnalysisResult(
            processing_ms=dt,
            should_call_cloud=should_call_cloud,
            hard_block_reason=hard_block_reason,
            stream=stream,
            tof=tof,
            lighting=lighting,
            cup_shortlist=shortlist,
            escalation_hints=escalation_hints,
        )

        if record_ram_audit and (cam1 is not None or cam2 is not None):
            self.audit_buffer.push(
                cam1=cam1,
                cam2=cam2,
                summary={
                    "tray_attached": telemetry.tray_attached,
                    "active_channel": telemetry.active_channel,
                    "stream_detected_edge": stream.stream_detected_edge,
                    "tof_rim_rise_mm": tof.rim_rise_mm,
                },
                timestamp_ms=telemetry.timestamp_ms or None,
            )

        return result
