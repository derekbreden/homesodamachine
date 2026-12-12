"""Household cup profile catalog and local perceptual/color/metric shortlist matcher."""

from __future__ import annotations

import colorsys
import math
from dataclasses import asdict, dataclass
from typing import Any, Dict, List, Optional, Sequence, Tuple

try:
    import numpy as np
except ImportError:  # pragma: no cover - fallback when run under plain system python3
    np = None  # type: ignore[assignment]

from PIL import Image


@dataclass(frozen=True)
class CupProfile:
    """Enrolled household drinkware profile with metric geometry, tare mass, and flavor default."""

    profile_id: str
    display_name: str
    vessel_type: str
    tare_grams: float
    capacity_ml: float
    rim_height_mm: float
    mouth_diameter_mm: float
    wall_thickness_mm: float
    preferred_channel: str
    preferred_flavor_name: str
    strength_mult: float
    dominant_rgb: Tuple[int, int, int]
    hsv_hue_range_deg: Optional[Tuple[float, float]]
    min_saturation: float
    max_saturation: float
    max_value: float
    min_value: float
    visual_description: str
    is_enrolled_tare: bool = True

    def to_prompt_dict(self) -> Dict[str, Any]:
        return {
            "profile_id": self.profile_id,
            "display_name": self.display_name,
            "vessel_type": self.vessel_type,
            "tare_grams": self.tare_grams,
            "capacity_ml": self.capacity_ml,
            "rim_height_mm": self.rim_height_mm,
            "mouth_diameter_mm": self.mouth_diameter_mm,
            "preferred_channel": self.preferred_channel,
            "preferred_flavor_name": self.preferred_flavor_name,
            "strength_mult": self.strength_mult,
            "visual_description": self.visual_description,
        }


@dataclass
class CupMatchCandidate:
    """Ranked Tier-1 local candidate shortlist entry passed to Cloud VLM for verification."""

    profile: CupProfile
    score: float
    color_score: float
    metric_score: float
    tare_plausible: bool
    notes: str

    def to_dict(self) -> Dict[str, Any]:
        likely = bool(
            self.score >= 0.65
            and self.color_score >= 0.55
            and self.metric_score >= 0.55
            and self.tare_plausible
        )
        return {
            "profile_id": self.profile.profile_id,
            "display_name": self.profile.display_name,
            "likely_match": likely,
            "score": round(self.score, 3),
            "color_score": round(self.color_score, 3),
            "metric_score": round(self.metric_score, 3),
            "tare_plausible": self.tare_plausible,
            "tare_grams": self.profile.tare_grams,
            "capacity_ml": self.profile.capacity_ml,
            "rim_height_mm": self.profile.rim_height_mm,
            "mouth_diameter_mm": self.profile.mouth_diameter_mm,
            "preferred_channel": self.profile.preferred_channel,
            "preferred_flavor_name": self.profile.preferred_flavor_name,
            "strength_mult": self.profile.strength_mult,
            "visual_description": self.profile.visual_description,
            "notes": self.notes,
        }


DEFAULT_CUP_PROFILES: Tuple[CupProfile, ...] = (
    CupProfile(
        profile_id="dereks_navy_yeti_20oz",
        display_name="Derek's 20 oz Navy Yeti Rambler",
        vessel_type="opaque_tumbler",
        tare_grams=342.0,
        capacity_ml=591.0,
        rim_height_mm=174.0,
        mouth_diameter_mm=88.0,
        wall_thickness_mm=5.5,
        preferred_channel="A",
        preferred_flavor_name="Diet Mountain Dew",
        strength_mult=1.05,
        dominant_rgb=(22, 42, 78),
        hsv_hue_range_deg=(195.0, 250.0),
        min_saturation=0.22,
        max_saturation=1.00,
        min_value=0.06,
        max_value=0.55,
        visual_description=(
            "Handleless opaque dark navy blue powder-coated 20 oz stainless tumbler (H=174 mm, mouth=88 mm) "
            "with a brushed silver stainless steel lip/rim ring and stainless interior wall (no side handle)."
        ),
        is_enrolled_tare=True,
    ),
    CupProfile(
        profile_id="matte_black_yeti_20oz",
        display_name="Matte Black 20 oz Yeti Rambler",
        vessel_type="opaque_tumbler",
        tare_grams=345.0,
        capacity_ml=591.0,
        rim_height_mm=174.0,
        mouth_diameter_mm=88.0,
        wall_thickness_mm=5.5,
        preferred_channel="SCREEN_DEFAULT",
        preferred_flavor_name="Active Selection",
        strength_mult=1.00,
        dominant_rgb=(28, 30, 33),
        hsv_hue_range_deg=None,
        min_saturation=0.00,
        max_saturation=0.20,
        min_value=0.03,
        max_value=0.30,
        visual_description=(
            "Handleless opaque matte black powder-coated 20 oz stainless tumbler (H=174 mm, mouth=88 mm) "
            "with a brushed silver stainless steel rim and dark charcoal/black body (no side handle)."
        ),
        is_enrolled_tare=True,
    ),
)


def get_profile_by_id(
    profile_id: Optional[str],
    profiles: Sequence[CupProfile] = DEFAULT_CUP_PROFILES,
) -> Optional[CupProfile]:
    if not profile_id:
        return None
    for prof in profiles:
        if prof.profile_id == profile_id:
            return prof
    return None


def _image_pixels(image: Image.Image) -> List[Any]:
    if hasattr(image, "get_flattened_data"):
        return list(image.get_flattened_data())
    return list(image.getdata())


def compute_dhash_hex(image: Image.Image) -> str:
    """Compute a fast 64-bit difference hash for local RAM visual fingerprinting."""
    gray = image.convert("L").resize((9, 8), Image.Resampling.BILINEAR)
    pixels = _image_pixels(gray)
    bits = 0
    for row in range(8):
        row_start = row * 9
        for col in range(8):
            bits = (bits << 1) | (1 if pixels[row_start + col] > pixels[row_start + col + 1] else 0)
    return f"{bits:016x}"


def _sample_vessel_pixels_rgb(
    image: Optional[Image.Image],
    is_oblique: bool = False,
) -> List[Tuple[int, int, int]]:
    """Sample vessel exterior sidewall pixels (Cam 2 oblique lower-central body) in <2 ms."""
    if image is None:
        return []
    if is_oblique:
        # In Cam 2 (38 deg oblique), upper half views the canopy baffle and metallic interior cavity;
        # lower-central band [x: 34..66%, y: 54..84%] isolates the painted exterior vessel sidewall.
        w, h = 96, 54
        small = image.convert("RGB").resize((w, h), Image.Resampling.BILINEAR)
        crop = small.crop((int(w * 0.34), int(h * 0.54), int(w * 0.66), int(h * 0.84)))
        return _image_pixels(crop)
    small = image.convert("RGB").resize((64, 36), Image.Resampling.BILINEAR)
    crop = small.crop((14, 6, 50, 34))
    return _image_pixels(crop)


def _score_profile_color(
    pixels_rgb: List[Tuple[int, int, int]],
    profile: CupProfile,
) -> float:
    if not pixels_rgb:
        return 0.0

    if np is not None:
        arr = np.asarray(pixels_rgb, dtype=np.float32) / 255.0
        r, g, b = arr[:, 0], arr[:, 1], arr[:, 2]
        cmax = np.maximum(np.maximum(r, g), b)
        cmin = np.minimum(np.minimum(r, g), b)
        delta = cmax - cmin

        sat = np.where(cmax > 1e-6, delta / np.maximum(cmax, 1e-6), 0.0)
        val = cmax

        hue = np.zeros_like(cmax)
        mask = delta > 1e-6
        r_m = mask & (cmax == r)
        g_m = mask & (cmax == g) & (~r_m)
        b_m = mask & (~r_m) & (~g_m)
        hue[r_m] = (60.0 * ((g[r_m] - b[r_m]) / delta[r_m])) % 360.0
        hue[g_m] = 60.0 * ((b[g_m] - r[g_m]) / delta[g_m]) + 120.0
        hue[b_m] = 60.0 * ((r[b_m] - g[b_m]) / delta[b_m]) + 240.0

        match = (
            (sat >= profile.min_saturation)
            & (sat <= profile.max_saturation)
            & (val >= profile.min_value)
            & (val <= profile.max_value)
        )
        if profile.hsv_hue_range_deg is not None:
            lo, hi = profile.hsv_hue_range_deg
            if lo <= hi:
                in_hue = (hue >= lo) & (hue <= hi)
            else:
                in_hue = (hue >= lo) | (hue <= hi)
            match = match & in_hue
            conflict = (sat >= 0.28) & (val >= 0.15) & (~in_hue)
        else:
            # Achromatic profile (e.g., matte black): strongly penalize colorful exterior sidewalls
            conflict = (sat >= 0.28) & (val >= 0.18)

        frac = float(np.mean(match))
        conflict_frac = float(np.mean(conflict))

        target_rgb = np.asarray(profile.dominant_rgb, dtype=np.float32) / 255.0
        dists = np.linalg.norm(arr - target_rgb[None, :], axis=1)
        close_frac = float(np.mean(dists < 0.24))
        raw = min(1.0, 0.65 * min(1.0, frac / 0.24) + 0.35 * min(1.0, close_frac / 0.18))
        if conflict_frac > 0.12:
            raw *= max(0.0, 1.0 - (conflict_frac - 0.12) * 3.0)
        return raw

    # Pure-Python fallback
    matched = 0
    close = 0
    conflicts = 0
    tr, tg, tb = (c / 255.0 for c in profile.dominant_rgb)
    for r8, g8, b8 in pixels_rgb:
        r, g, b = r8 / 255.0, g8 / 255.0, b8 / 255.0
        h, s, v = colorsys.rgb_to_hsv(r, g, b)
        h_deg = h * 360.0
        ok = (
            profile.min_saturation <= s <= profile.max_saturation
            and profile.min_value <= v <= profile.max_value
        )
        if profile.hsv_hue_range_deg is not None:
            lo, hi = profile.hsv_hue_range_deg
            in_hue = (lo <= h_deg <= hi) if lo <= hi else (h_deg >= lo or h_deg <= hi)
            ok = ok and in_hue
            if s >= 0.28 and v >= 0.15 and not in_hue:
                conflicts += 1
        else:
            if s >= 0.28 and v >= 0.18:
                conflicts += 1
        if ok:
            matched += 1
        dist = math.sqrt((r - tr) ** 2 + (g - tg) ** 2 + (b - tb) ** 2)
        if dist < 0.24:
            close += 1
    n = max(1, len(pixels_rgb))
    raw = min(1.0, 0.65 * min(1.0, (matched / n) / 0.24) + 0.35 * min(1.0, (close / n) / 0.18))
    conflict_frac = conflicts / n
    if conflict_frac > 0.12:
        raw *= max(0.0, 1.0 - (conflict_frac - 0.12) * 3.0)
    return raw


def match_cup_profiles(
    image_cam1: Optional[Image.Image],
    image_cam2: Optional[Image.Image],
    rim_height_mm: Optional[float] = None,
    mouth_diameter_mm: Optional[float] = None,
    scale_grams: Optional[float] = None,
    tray_attached: bool = False,
    profiles: Sequence[CupProfile] = DEFAULT_CUP_PROFILES,
    top_k: int = 3,
) -> List[CupMatchCandidate]:
    """Return a ranked Top-K local household cup shortlist from Cam 2 sidewall colors + ToF/scale priors."""
    # Prefer Cam 2 oblique exterior sidewall (avoids Cam 1 overhead stainless-interior reflections)
    if image_cam2 is not None:
        pixels = _sample_vessel_pixels_rgb(image_cam2, is_oblique=True)
    else:
        pixels = _sample_vessel_pixels_rgb(image_cam1, is_oblique=False)

    candidates: List[CupMatchCandidate] = []
    for prof in profiles:
        c_score = _score_profile_color(pixels, prof)

        metric_parts: List[float] = []
        notes: List[str] = []
        if rim_height_mm is not None and rim_height_mm > 25.0:
            err_h = abs(rim_height_mm - prof.rim_height_mm)
            h_score = max(0.0, 1.0 - err_h / 45.0)
            metric_parts.append(h_score)
            notes.append(f"rim_h={rim_height_mm:.0f}mm vs {prof.rim_height_mm:.0f}mm")
        if mouth_diameter_mm is not None and mouth_diameter_mm > 30.0:
            err_d = abs(mouth_diameter_mm - prof.mouth_diameter_mm)
            d_score = max(0.0, 1.0 - err_d / 35.0)
            metric_parts.append(d_score)

        metric_score = sum(metric_parts) / len(metric_parts) if metric_parts else 0.55

        tare_plausible = True
        if tray_attached and scale_grams is not None:
            # Contents cannot be negative; max contents is ~1.15x capacity in grams
            if scale_grams < prof.tare_grams - 15.0:
                tare_plausible = False
                notes.append(f"scale {scale_grams:.0f}g < tare {prof.tare_grams:.0f}g")
            elif scale_grams > prof.tare_grams + prof.capacity_ml * 1.25:
                tare_plausible = False
                notes.append(f"scale {scale_grams:.0f}g > max full")
            else:
                notes.append(f"est_contents={scale_grams - prof.tare_grams:.0f}g")

        # Require BOTH exterior color AND metric geometry compatibility (multiplicative gate)
        compat_gate = min(1.0, c_score / 0.35) * min(1.0, metric_score / 0.35)
        combined = (0.60 * c_score + 0.40 * metric_score) * compat_gate
        if not tare_plausible:
            combined *= 0.25

        candidates.append(
            CupMatchCandidate(
                profile=prof,
                score=combined,
                color_score=c_score,
                metric_score=metric_score,
                tare_plausible=tare_plausible,
                notes="; ".join(notes) if notes else "color+geometry prior",
            )
        )

    candidates.sort(key=lambda c: c.score, reverse=True)
    return candidates[:top_k]
