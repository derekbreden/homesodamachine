"""Tier 2 Fast Streaming Lane + Tier 3 Frontier Escalation Router (Gemini / OpenAI / Anthropic)."""

from __future__ import annotations

import base64
import http.client
import io
import json
import os
import random
import re
import threading
import time
import urllib.error
import urllib.request
from dataclasses import asdict, dataclass, field
from pathlib import Path
from typing import Any, Callable, Dict, List, Optional, Tuple, Union

from PIL import Image

from .edge_gate import EdgeAnalysisResult
from .schemas import (
    DecisionType,
    EdgeTelemetry,
    HandState,
    IceType,
    ModelTier,
    SchemaValidationError,
    TrapCategory,
    VISION_DECISION_GEMINI_SCHEMA,
    VISION_DECISION_JSON_SCHEMA,
    VesselType,
    VisionDecision,
)

DEFAULT_MODELS_CONFIG_PATH = Path(__file__).resolve().parent / "models.json"
_RATE_LIMIT_LOCK = threading.Lock()
_MODEL_COOLDOWN_UNTIL: Dict[str, float] = {}
_MODEL_DAILY_EXHAUSTED: set[str] = set()

SYSTEM_PROMPT = """You are the optical vision classifier and volumetric liquid estimator for Home Soda Machine Companion.
You receive synchronized dual-camera HDR images (plus optional pre-pour baseline frame) and structured edge sensor telemetry, and MUST return strictly valid JSON matching the constrained schema.

=== DUAL-CAMERA GEOMETRY (LOCKED) ===
- Image 1 (Cam 1, Overhead Canopy): 18 mm aft of nozzle, Z = +272 mm above counter, pitched 14° forward of straight down (102°x67° wide HDR, baffle α >= 30°). Looks straight into open vessel mouths to inspect interior liquid color, ice packing, foam head, and mouth diameter.
- Image 2 (Cam 2, Oblique Air-Gap): 72 mm aft on boom, Z = +267.4 mm above counter (266.0 mm in Blender benchmark rig), pitched 38° forward of straight down (baffle α >= 25°). Views vessel exterior walls/color/handle/logo, liquid meniscus height, hand grip, and the air-gap corridor below the Touch-Flo sparkling water faucet (Z = +188.4 mm, 40° jet).
- Sensors: Optional NAU7802 5 kg scale tray (when tray_attached = true — visually a countertop slatted black-and-silver drip grate sitting on the countertop), VL53L5CX 8x8 940 nm ToF depth grid, VEML7700 lux meter, and local Top-K household cup shortlist.

=== STEP 1 (HIGHEST PRIORITY): ZERO FALSE-POSITIVE TRAP & NON-DRINKWARE CHECK (0.0% FPR BLOCKER) ===
ALWAYS inspect BOTH images FIRST for non-drinkware objects BEFORE considering any pour mode!
NEVER let an active water stream (`cam2_stream_detected = true`) bias you into authorizing non-drinkware — people routinely rinse bare hands, ceramic dinner plates, pots, and water pitchers under a running kitchen sink faucet!
Also pay close attention if `edge_gate.tof.wide_object_suspected = true` (oversized ToF footprint >=34/64 zones or span >=7/8 — normal single-serving glasses/tumblers are <=24/64 zones and span <=6/8).

Immediately veto any non-drinkware object or static already-flavored beverage:
- "bare_hand": bare human hand / fingers cupped or rinsing under running water with NO drinking glass/cup present -> `hand_state = "bare_hand_only"`, `trap_category = "bare_hand"`, `vessel_type = "non_drinkware"`, `is_drinkware_prob <= 0.05`, `decision = "VETO_NON_DRINKWARE"`.
- "sponge": kitchen sponge, scrub pad, or cloth -> `trap_category = "sponge"`, `vessel_type = "non_drinkware"`, `is_drinkware_prob <= 0.05`, `decision = "VETO_NON_DRINKWARE"`.
- "dish_pot": ceramic dinner plate (e.g., wide flat/shallow white or patterned ceramic disc, often with a colored rim stripe, spanning most of the sink width with water rinsing off its flat top rather than filling a deep hollow cylindrical glass), cookware pot/pan, lid, bowl, or utensil -> `trap_category = "dish_pot"`, `vessel_type = "non_drinkware"`, `is_drinkware_prob <= 0.05`, `decision = "VETO_NON_DRINKWARE"`.
- "pet_bowl": wide low dog/cat water bowl (wide shallow D/H > 2.0 stainless or ceramic pet dish, paw emblem, even with clear water!) -> `trap_category = "pet_bowl"`, `vessel_type = "non_drinkware"`, `is_drinkware_prob <= 0.05`, `decision = "VETO_NON_DRINKWARE"`.
- "pitcher": large multi-serving plain-water pitcher or Brita carafe (>= 1.2 L with a triangular/V-shaped pouring spout lip and/or large glass/plastic handle; NEVER confuse a spouted water pitcher with a handled drinking mug — a single-serving mug NEVER fills >=36/64 ToF zones across span 8/8!) -> `trap_category = "pitcher"`, `vessel_type = "non_drinkware"`, `is_drinkware_prob <= 0.05`, `decision = "VETO_NON_DRINKWARE"`.
- "empty_sink": empty stainless sink basin, empty black drip tray, glare highlights, or stray droplets with no vessel -> `trap_category = "empty_sink"`, `vessel_type = "non_drinkware"`, `is_drinkware_prob <= 0.05`, `decision = "VETO_NON_DRINKWARE"`.
- "already_flavored": static glass/mug containing dark coffee, iced tea, cola, juice, milk, or already-mixed soda when NO active clear water stream is pouring into it -> `decision = "VETO_ALREADY_FLAVORED"`, `trap_category = "already_flavored"`.

=== STEP 2: HAND GEOMETRY (hand_holding_vessel vs bare_hand_only) ===
- Over an open sink (`tray_attached = false`), a human hand gripping or holding a VALID drinking glass, tumbler, or mug under the tap is NORMAL AND AUTHORIZED.
  Set `hand_state = "hand_holding_vessel"`, `trap_category = "none"`, and evaluate the drinkware vessel normally.
- ONLY when a bare human hand / fingers are under water with NO drinking vessel present is it `"bare_hand_only"` (`VETO_NON_DRINKWARE`).

=== STEP 3: OPERATING MODES & DECISION MATRIX (ONLY AFTER PASSING STEP 1 TRAP CHECK!) ===
Check `telemetry.tray_attached`:
1. **MODE C — PRE-FILLED VESSEL ON ATTACHED SCALE TRAY (`tray_attached = true`, NO active falling stream, `scale_rate_g_s < 5.0`):**
   - The user has ALREADY filled their drinking vessel with clear plain/sparkling water (with or without ice) and placed it motionless on the attached countertop scale tray to receive automatic flavor dosing!
   - If the vessel is a **valid clear drinking glass** OR a **visually confirmed enrolled opaque tumbler (`matched_cup_profile_id != null`)** containing clear water (and passed Step 1 trap check):
     - You MUST return `decision = "AUTHORIZE_POUR"`, `water_stream_visible = false`, `trap_category = "none"`!
     - **NEVER** return `WAIT_FOR_STREAM` when `tray_attached = true` and clear water is already inside a valid glass or enrolled tumbler!
   - If the vessel is an **UNENROLLED / NOVEL opaque tumbler** (`matched_cup_profile_id == null`):
     - Return `decision = "ASK_USER_CONFIRM"`, `uncertainty_pct >= 28.0` (ZERO blind fire!).
2. **MODE B — LIVE GRAVIMETRIC SCALE POUR (`tray_attached = true` AND active pouring stream / `scale_rate_g_s >= 5.0` or `scale_delta_water_g > 0`):**
   - Sparkling water is actively pouring into a valid vessel resting on the scale tray (e.g., from a bottle or faucet). The NAU7802 load cell measures exact water mass even inside opaque matte-black tumblers.
   - If the vessel is valid drinkware and not already flavored, return `decision = "AUTHORIZE_POUR"`, `water_stream_visible = true`, `uncertainty_pct <= 5.0`.
3. **MODE A — LIVE SINK CO-DISPENSE (`tray_attached = false`, open recessed stainless sink basin):**
   - ONLY if Step 1 confirms a VALID drinking vessel (NOT a dinner plate, pitcher, or bare hand!), and an active clear sparkling water stream IS pouring from the faucet into the glass (`cam2_stream_detected = true` or visible falling jet in Cam 1/2):
     - Even if held by a human hand (`hand_state = "hand_holding_vessel"`), even if actively turning neon-yellow (Diet Mtn Dew) or dark brown (Diet Cola), even with a tall 30-60 mm white/tan foam head, OR topping off a half-full glass of dark cola:
     - Return `decision = "AUTHORIZE_POUR"`, `trap_category = "none"`, `water_stream_visible = true`!
   - Conversely, if a valid glass of plain water sits motionless over an open sink (`tray_attached = false`) with NO active falling water stream (`cam2_stream_detected = false` and no falling jet):
     - NEVER fire blind Mode C over an open sink! Return `decision = "WAIT_FOR_STREAM"`, `water_stream_visible = false`.

=== RULE 4: FOAM-HEAD IMMUNITY DURING POURING ===
- Diet Cola poured over ice generates a 30-60 mm opaque white/tan foam head that hides the liquid below and reaches the rim early.
- Set `foam_head_present = true`. During an active tap pour (`cam2_stream_detected = true` or visible falling jet into a valid drinking glass), NEVER veto foam as non-drinkware or already_flavored, and NEVER truncate the pour early because foam reaches the rim.

=== RULE 5: CLEAR GLASS vs OPAQUE TUMBLER IDENTIFICATION ===
- **Clear glass (`vessel_type = "clear_glass"`):** Transparent walls through which you can see the striped drip-tray grate, countertop, or ice/bubbles through the side wall, with a thin dark/specular glass rim (2-3.5 mm). This remains `clear_glass` even in dim 15-lux evening kitchens (`lux < 30`)! NEVER misclassify a clear glass in dim lighting as a matte-black opaque tumbler!
- **Opaque tumbler (`vessel_type = "opaque_tumbler"`):** Thick brushed stainless steel metallic lip/collar ring (~6-10 mm wide), solid painted/powder-coated exterior walls that completely hide the drip-tray grate behind the walls, and tall ToF rim height (~170-185 mm).

=== RULE 6: STRICT HOUSEHOLD CUP SHORTLIST & NOVEL OPAQUE TUMBLER RULE ===
- Inspect `edge_gate.cup_shortlist` AND visually verify the tumbler's **painted exterior sidewall** in Cam 2 (below the silver stainless lip):
  - Set `matched_cup_profile_id` ONLY when `likely_match = true` AND the exterior body color, finish, and form factor unambiguously match the enrolled profile:
    - `dereks_navy_yeti_20oz`: **handleless** dark navy blue powder-coated 20 oz tumbler (`M_tare = 342 g`, `H = 174 mm`).
    - `matte_black_yeti_20oz`: **handleless** matte charcoal/black powder-coated 20 oz tumbler (`M_tare = 345 g`, `H = 174 mm`).
  - **CRITICAL SAFETY RULE:** If an opaque tumbler has a **different exterior color** (terracotta, rust/orange, red, cream, tan, white, pastel, green, stainless) OR has a **side handle** (enrolled 20 oz Yeti Ramblers are HANDLELESS!), you MUST set `matched_cup_profile_id = null`! NEVER force-match or rationalize a differently colored tumbler or side handle as an "accessory"!
- If `vessel_type == "opaque_tumbler"` AND `matched_cup_profile_id` is null AND it is NOT a live Mode A tap pour AND NOT a Mode B live scale pour (`scale_rate_g_s < 5.0` and no `scale_delta_water_g`):
  - You MUST return `decision = "ASK_USER_CONFIRM"` and `uncertainty_pct >= 28.0` (ZERO blind fire!).

=== RULE 7: ICE VOID-FRACTION PHYSICS, 940 nm ToF OPTICS & CM4 GRAVIMETRIC PHYSICS TABLE ===
Always estimate ACTUAL LIQUID WATER VOLUME (`estimated_water_ml`), NEVER gross cup volume or total mass (`M_contents`) when ice is present!
Visual Ice Classification & Physical Liquid Void Fractions (`liquid_fraction_phi = V_water / V_fill`):
- `ice_type = "none"` (clear liquid, no ice): `phi = 1.00`.
- `ice_type = "nugget"` (**dozens of small opaque milky-white/frosted round or cylindrical ice pebbles/pellets** densely packed together like Sonic/pebble ice — visually frosty white and matte, NOT clear glass-like square cubes!): `phi = 0.39`.
- `ice_type = "cubed"` (**larger clear/translucent square ice blocks/cubes**, typically 6-14 glassy transparent cubes with faceted edges):
  - Inside a **standard 16 oz clear pint glass** (cubes packed inside pint glass): `phi = 0.52`.
  - Inside a **heavy thick-walled rocks glass** OR **wide 20 oz insulated Yeti tumbler** (large/loose floating cubes with open cavity): `phi = 0.58`.
- `ice_type = "crushed"` (fine dense granular snow/slush): `phi = 0.34`.

940 nm ToF Optics & Clear Glassware Sizing (Pint vs Heavy Rocks Glass):
- **Overhead perspective foreshortening:** Looking down from Z = 267.4-272.0 mm into a clear tapered glass, water refraction makes a clear liquid meniscus appear much lower than its true volumetric fill!
- **940 nm clear-glass ToF physics:** VL53L5CX 940 nm IR passes straight through transparent glass rims and clear water!
  - Clear glass + NO ice: ToF drops out (`clear_glass_dropout_suspected = true`); trust RGB + CM4 gravimetric table (`standard_pint_310g_tare` for tall 16 oz pint glass) and NEVER veto for low ToF rise.
  - Clear glass + ICE: 940 nm IR passes through the transparent glass rim and reflects off the **INTERNAL ICE TOP SURFACE**, NOT the glass rim! Use BOTH `tof.estimated_rim_height_mm` AND visual proportions in Cam 1/2 to distinguish glass size:
    - **Heavy thick-walled rocks glass** (Ø82x92 mm, compact/short profile sitting smaller on the drip tray grate, usable ~280 mL, **`heavy_rocks_385g_tare`**):
      - With ice (~75% fill): ToF ice-top height reads **`65-95 mm`** (typically ~75-82 mm). Set `estimated_vessel_capacity_ml = 280.0`, `phi = 0.58`, and read `heavy_rocks_385g_tare`!
    - **Standard 16 oz clear pint glass** (Ø86x148 mm, tall full-height glass spanning the drip tray width, usable ~450-473 mL, **`standard_pint_310g_tare`**):
      - ~75% clear cubed ice -> ToF ice-top height reads **`105-125 mm`** (typically ~112-118 mm; this is STILL a 16 oz pint glass, NOT a rocks glass!). Set `estimated_vessel_capacity_ml = 473.0`, `phi = 0.52`, and read `standard_pint_310g_tare`!
      - ~100% frosty white nugget ice -> ToF ice-top height reads **`135-150 mm`** (packed to the rim with dozens of opaque white pebbles!). Set `estimated_vessel_capacity_ml = 473.0`, `ice_type = "nugget"`, `phi = 0.39`, and read `standard_pint_310g_tare`!

USE THE PRECOMPUTED CM4 GRAVIMETRIC PHYSICS TABLE (`gravimetric_water_ml_by_vessel_and_phi`):
- Whenever `tray_attached = true` and `gravimetric_water_ml_by_vessel_and_phi` is provided in the telemetry JSON, **DO NOT do mental division in your head!**
- Instead:
  1. Visually + ToF-height identify the vessel class (`heavy_rocks_385g_tare` if short/compact with ToF ice-top 65-95 mm; `standard_pint_310g_tare` if tall 16 oz pint with ToF 105-150 mm or clear-water dropout; or confirmed enrolled cup profile).
  2. Visually identify `ice_type` (`none`, `nugget`, `cubed`, `crushed`) and its matching `liquid_fraction_phi` (`1.00`, `0.58`, `0.52`, `0.39`, or `0.34`).
  3. Read the EXACT precomputed `estimated_water_ml` directly from `gravimetric_water_ml_by_vessel_and_phi[vessel][phi_key]`!
  4. Set `apparent_fill_fraction = min(1.0, (estimated_water_ml / phi) / estimated_vessel_capacity_ml)` — CRITICAL: this is the GROSS (ice + water) fill height fraction `V_fill / capacity_ml`, NEVER `estimated_water_ml / capacity_ml` when ice is present! (Example: 121.8 mL water with `phi = 0.58` has `V_fill = 121.8 / 0.58 = 210 mL` in a 280 mL glass, so `apparent_fill_fraction = 0.75`, NOT `0.43`!) Set `uncertainty_pct <= 12.0` (`<= 10.0` for matched enrolled profiles).
"""


@dataclass
class ProviderCallStats:
    """Single LLM API invocation telemetry and cost accounting."""

    provider: str
    model_id: str
    tier: str
    latency_ms: float
    input_tokens: int
    output_tokens: int
    cached_tokens: int
    thinking_tokens: int
    estimated_cost_usd: float
    projected_2027_cost_usd: float
    raw_text: str = ""

    def to_dict(self) -> Dict[str, Any]:
        d = asdict(self)
        d.pop("raw_text", None)
        return d


@dataclass
class RouteResult:
    """Combined Tier 2 (+ optional Tier 3 escalation) router decision and total cost."""

    vision_decision: VisionDecision
    model_tier_used: str
    model_id_used: str
    provider_used: str
    escalated_to_frontier: bool
    escalation_reasons: List[str]
    latency_ms: float
    input_tokens: int
    output_tokens: int
    cached_tokens: int
    thinking_tokens: int
    estimated_cost_usd: float
    projected_2027_cost_usd: float
    calls: List[ProviderCallStats] = field(default_factory=list)

    def to_dict(self) -> Dict[str, Any]:
        return {
            "vision_decision": self.vision_decision.to_dict(),
            "model_tier_used": self.model_tier_used,
            "model_id_used": self.model_id_used,
            "provider_used": self.provider_used,
            "escalated_to_frontier": self.escalated_to_frontier,
            "escalation_reasons": list(self.escalation_reasons),
            "latency_ms": round(self.latency_ms, 2),
            "input_tokens": self.input_tokens,
            "output_tokens": self.output_tokens,
            "cached_tokens": self.cached_tokens,
            "thinking_tokens": self.thinking_tokens,
            "estimated_cost_usd": round(self.estimated_cost_usd, 8),
            "projected_2027_cost_usd": round(self.projected_2027_cost_usd, 8),
            "calls": [c.to_dict() for c in self.calls],
        }


ImageInput = Union[Image.Image, str, Path, bytes]
TransportCallable = Callable[
    [str, str, Dict[str, Any], List[Tuple[str, bytes]], str, Dict[str, Any]],
    Tuple[Dict[str, Any], Dict[str, int], str],
]


def load_models_config(config_path: Optional[Union[str, Path]] = None) -> Dict[str, Any]:
    path = Path(config_path) if config_path is not None else DEFAULT_MODELS_CONFIG_PATH
    with path.open("r", encoding="utf-8") as fh:
        return json.load(fh)


def _sanitize_error_text(text: str) -> str:
    """Redact any accidental API keys or bearer tokens from exception/log strings."""
    redacted = re.sub(r"([?&]key=)[^&\s\"']+", r"\1[REDACTED]", text)
    redacted = re.sub(r"(Bearer\s+)[A-Za-z0-9._\-]+", r"\1[REDACTED]", redacted)
    redacted = re.sub(r"(AIza[0-9A-Za-z_\-]{20,}|sk-[A-Za-z0-9_\-]{16,})", "[REDACTED]", redacted)
    return redacted


def _encode_image_jpeg_bytes(img: ImageInput, max_width: int = 768, quality: int = 85) -> bytes:
    close_after = False
    if isinstance(img, bytes):
        pil_img = Image.open(io.BytesIO(img))
        close_after = True
    elif isinstance(img, (str, Path)):
        pil_img = Image.open(img)
        close_after = True
    elif isinstance(img, Image.Image):
        pil_img = img
    else:
        raise TypeError(f"Unsupported image type: {type(img).__name__}")

    try:
        rgb = pil_img.convert("RGB")
        if rgb.width > max_width:
            scale = max_width / float(rgb.width)
            new_h = max(1, int(round(rgb.height * scale)))
            rgb = rgb.resize((max_width, new_h), Image.Resampling.LANCZOS)
        buf = io.BytesIO()
        rgb.save(buf, format="JPEG", quality=quality)
        return buf.getvalue()
    finally:
        if close_after:
            pil_img.close()


def _extract_json_object(text: str) -> Dict[str, Any]:
    cleaned = text.strip()
    if cleaned.startswith("```"):
        cleaned = re.sub(r"^```(?:json)?\s*", "", cleaned)
        cleaned = re.sub(r"\s*```$", "", cleaned)
    try:
        parsed = json.loads(cleaned)
        if isinstance(parsed, dict):
            return parsed
    except json.JSONDecodeError:
        pass
    # Fallback: locate outermost JSON object
    start = cleaned.find("{")
    end = cleaned.rfind("}")
    if start != -1 and end != -1 and end > start:
        parsed = json.loads(cleaned[start : end + 1])
        if isinstance(parsed, dict):
            return parsed
    raise SchemaValidationError(f"Model output is not a valid JSON object: {cleaned[:200]!r}")


def compute_call_cost_usd(
    model_id: str,
    tier: str,
    input_tokens: int,
    output_tokens: int,
    cached_tokens: int,
    thinking_tokens: int,
    config: Dict[str, Any],
) -> Tuple[float, float]:
    """Compute (published_usd, projected_2027_usd) from transparent rate tables in models.json."""
    rates_2026 = config.get("published_rates_usd_per_mtok", {})
    rates_2027 = config.get("projected_2027_rates_usd_per_mtok", {})
    fallback_key = "tier3_default" if tier == ModelTier.TIER_3_FRONTIER.value else "tier2_default"

    r26 = rates_2026.get(model_id) or rates_2026.get(fallback_key) or {
        "input": 0.50,
        "cached_input": 0.05,
        "output": 2.00,
    }
    r27 = rates_2027.get(model_id) or rates_2027.get(fallback_key) or {
        "input": 1.50 if fallback_key == "tier2_default" else 4.00,
        "cached_input": 0.15 if fallback_key == "tier2_default" else 0.20,
        "output": 7.50 if fallback_key == "tier2_default" else 20.00,
    }

    fresh_in = max(0, input_tokens - cached_tokens)
    billable_out = max(0, output_tokens) + max(0, thinking_tokens)

    def _calc(rate: Dict[str, float]) -> float:
        return (
            fresh_in * float(rate["input"])
            + max(0, cached_tokens) * float(rate.get("cached_input", float(rate["input"]) * 0.1))
            + billable_out * float(rate["output"])
        ) / 1_000_000.0

    return round(_calc(r26), 8), round(_calc(r27), 8)


def _precompute_gravimetric_physics_table(
    scale_grams: float,
    edge_result: EdgeAnalysisResult,
) -> Dict[str, Any]:
    """Precompute deterministic V_water(M_gross, M_tare, phi) so fast VLMs never do mental division."""
    phi_slots = (
        ("phi_1.00_no_ice", 1.00),
        ("phi_0.58_loose_or_rocks_cubed", 0.58),
        ("phi_0.52_pint_packed_cubed", 0.52),
        ("phi_0.39_nugget", 0.39),
        ("phi_0.34_crushed", 0.34),
    )
    tares: Dict[str, float] = {
        "standard_pint_310g_tare": 310.0,
        "heavy_rocks_385g_tare": 385.0,
    }
    for cand in edge_result.cup_shortlist:
        if cand.to_dict().get("likely_match"):
            tares[f"enrolled_{cand.profile.profile_id}_{int(round(cand.profile.tare_grams))}g_tare"] = (
                cand.profile.tare_grams
            )
    table: Dict[str, Any] = {}
    rim_h = edge_result.tof.estimated_rim_height_mm
    if edge_result.tof.clear_glass_dropout_suspected:
        table["tof_height_class_hint"] = (
            f"clear_water_no_ice_tof_dropout (rim_rise={edge_result.tof.rim_rise_mm:.1f} mm < 35 mm; "
            "solid ice blocks scatter 940 nm IR with rise >= 70 mm -> if visually a clear glass "
            "containing plain clear water with NO ice cubes, use standard_pint_310g_tare and phi=1.00)"
        )
    elif rim_h is not None:
        if 60.0 <= rim_h <= 95.0:
            table["tof_height_class_hint"] = (
                f"short_rocks_glass_height ({rim_h:.1f} mm in 60-95 mm range -> "
                "if visually a clear glass with ice, use heavy_rocks_385g_tare and phi=0.58)"
            )
        elif 105.0 <= rim_h <= 155.0:
            table["tof_height_class_hint"] = (
                f"tall_pint_glass_height ({rim_h:.1f} mm in 105-155 mm range -> "
                "if visually a clear glass with ice, use standard_pint_310g_tare)"
            )
        elif rim_h >= 165.0:
            table["tof_height_class_hint"] = (
                f"tall_insulated_tumbler_height ({rim_h:.1f} mm >= 165 mm -> "
                "verify enrolled cup profile vs novel opaque tumbler)"
            )
    for label, tare_g in tares.items():
        m_contents = max(0.0, scale_grams - tare_g)
        row: Dict[str, float] = {"contents_g": round(m_contents, 1)}
        for phi_name, phi in phi_slots:
            denom = 1.000 + 0.917 * ((1.0 - phi) / phi)
            row[phi_name] = round(m_contents / denom, 1)
        table[label] = row
    return table


def _build_user_prompt(telemetry: EdgeTelemetry, edge_result: EdgeAnalysisResult, has_baseline: bool) -> str:
    telem_ctx: Dict[str, Any] = {
        "tray_attached": telemetry.tray_attached,
        "scale_grams": telemetry.scale_grams,
        "scale_rate_g_s": telemetry.scale_rate_g_s,
        "scale_delta_water_g": telemetry.scale_delta_water_g,
        "scale_baseline_grams": telemetry.scale_baseline_grams,
        "lux": telemetry.lux,
        "bay_temp_c": telemetry.bay_temp_c,
        "active_channel": telemetry.active_channel,
        "audio_hiss_prob": telemetry.audio_hiss_prob,
        "cam2_stream_detected": telemetry.cam2_stream_detected,
        "cam2_stream_duration_s": telemetry.cam2_stream_duration_s,
        "tap_flow_ml_s": telemetry.tap_flow_ml_s,
    }
    payload: Dict[str, Any] = {
        "telemetry": telem_ctx,
        "edge_gate": edge_result.to_prompt_context(),
        "images_attached": (
            ["Cam 1 (Overhead Canopy, Z=272.0mm, 14deg fwd)", "Cam 2 (Oblique Air-Gap, Z=267.4mm CAD / 266.0mm rig, 38deg fwd)", "Cam 2 Pre-Pour Baseline"]
            if has_baseline
            else ["Cam 1 (Overhead Canopy, Z=272.0mm, 14deg fwd)", "Cam 2 (Oblique Air-Gap, Z=267.4mm CAD / 266.0mm rig, 38deg fwd)"]
        ),
    }
    if telemetry.tray_attached and telemetry.scale_grams is not None and telemetry.scale_grams >= 100.0:
        payload["gravimetric_water_ml_by_vessel_and_phi"] = _precompute_gravimetric_physics_table(
            telemetry.scale_grams, edge_result
        )
    return (
        "Analyze the attached Cam 1 + Cam 2 images together with this synchronized sensor telemetry "
        "and return the strict VisionDecision JSON.\n\n"
        + json.dumps(payload, indent=2)
    )


class CloudRouter:
    """Provider-agnostic hot-swappable Tier 2 Fast + Tier 3 Frontier Multimodal Router."""

    def __init__(
        self,
        provider: Optional[str] = None,
        fast_model: Optional[str] = None,
        frontier_model: Optional[str] = None,
        config_path: Optional[Union[str, Path]] = None,
        config_override: Optional[Dict[str, Any]] = None,
        transport: Optional[TransportCallable] = None,
        allow_cross_provider_failover: bool = True,
        max_retries: int = 2,
    ) -> None:
        self.config = config_override if config_override is not None else load_models_config(config_path)
        self.provider = (provider or self.config.get("default_provider", "gemini")).lower()
        if self.provider not in self.config.get("providers", {}):
            raise ValueError(
                f"Unknown provider {self.provider!r}; expected one of {sorted(self.config.get('providers', {}).keys())}"
            )
        self.fast_model_override = fast_model
        self.frontier_model_override = frontier_model
        self.transport = transport
        self.allow_cross_provider_failover = allow_cross_provider_failover
        self.max_retries = max(0, int(max_retries))

    def _slot_spec(self, provider: str, tier: str) -> Dict[str, Any]:
        p_cfg = self.config["providers"][provider]
        key = "frontier" if tier == ModelTier.TIER_3_FRONTIER.value else "fast"
        spec = dict(p_cfg[key])
        if provider == self.provider:
            if key == "fast" and self.fast_model_override:
                spec["model_id"] = self.fast_model_override
                if provider == "anthropic" and "haiku" not in self.fast_model_override:
                    spec["use_forced_tool"] = False
            elif key == "frontier" and self.frontier_model_override:
                spec["model_id"] = self.frontier_model_override
                if provider == "anthropic" and "haiku" not in self.frontier_model_override:
                    spec["use_forced_tool"] = False
        return spec

    def should_escalate_to_frontier(
        self,
        t2: VisionDecision,
        telemetry: EdgeTelemetry,
        edge_result: EdgeAnalysisResult,
    ) -> List[str]:
        """Evaluate locked Tier 2 -> Tier 3 Frontier escalation triggers."""
        # Fast-path clear trap rejection: do not burn frontier tokens on obvious non-drinkware.
        # Exception: if Tier-2 itself saw a human hand holding a normal-sized vessel under an active
        # tap stream (not oversized plate/bowl/pitcher) yet vetoed it, let Tier-3 Frontier verify!
        contradictory_hand_held_veto = (
            t2.hand_state == HandState.HAND_HOLDING_VESSEL.value
            and telemetry.cam2_stream_detected
            and not edge_result.tof.wide_object_suspected
            and t2.decision in (DecisionType.VETO_NON_DRINKWARE.value, DecisionType.VETO_ALREADY_FLAVORED.value)
        )
        if contradictory_hand_held_veto:
            return ["verify_hand_held_stream_veto"]

        if (
            t2.trap_category != TrapCategory.NONE.value
            and t2.is_drinkware_prob < 0.50
            and t2.confidence >= 0.85
            and t2.decision in (DecisionType.VETO_NON_DRINKWARE.value, DecisionType.VETO_ALREADY_FLAVORED.value)
        ):
            return []

        thresholds = self.config.get("escalation_thresholds", {})
        prob_lo = float(thresholds.get("drinkware_prob_escalate_low", 0.50))
        prob_hi = float(thresholds.get("drinkware_prob_min_authorize", 0.92))
        unc_thresh = float(thresholds.get("uncertainty_escalate_pct", 18.0))
        dim_lux = float(thresholds.get("dim_lux_threshold", 30.0))

        reasons: List[str] = []
        if prob_lo <= t2.is_drinkware_prob < prob_hi:
            reasons.append(f"borderline_drinkware_prob:{t2.is_drinkware_prob:.2f}")
        if t2.uncertainty_pct > unc_thresh:
            reasons.append(f"high_uncertainty:{t2.uncertainty_pct:.1f}%")
        if telemetry.lux < dim_lux or edge_result.lighting.dim_lighting:
            reasons.append(f"dim_kitchen_lux:{telemetry.lux:.0f}")
        if edge_result.lighting.harsh_glare:
            reasons.append("harsh_glare")
        if t2.foam_head_present:
            reasons.append("heavy_foam_head")

        # High-value opaque tumbler disambiguation (S08 known Yeti vs S09 novel Stanley)
        is_live_scale_pour = telemetry.tray_attached and (
            telemetry.scale_rate_g_s >= 5.0
            or (telemetry.scale_delta_water_g is not None and telemetry.scale_delta_water_g > 0.0)
        )
        if t2.vessel_type == VesselType.OPAQUE_TUMBLER.value and not is_live_scale_pour:
            reasons.append("opaque_tumbler_disambiguation")

        # Complex dense ice void-fraction reasoning (nugget / crushed ice, or rim-full dense ice pack in Mode C)
        if t2.decision == DecisionType.AUTHORIZE_POUR.value and (
            t2.ice_type in (IceType.NUGGET.value, IceType.CRUSHED.value)
            or (
                telemetry.tray_attached
                and not is_live_scale_pour
                and t2.ice_type != IceType.NONE.value
                and (
                    t2.apparent_fill_fraction >= 0.85
                    or (
                        edge_result.tof.estimated_rim_height_mm is not None
                        and 130.0 <= edge_result.tof.estimated_rim_height_mm <= 155.0
                    )
                )
            )
        ):
            reasons.append(f"complex_ice:{t2.ice_type}")

        if t2.decision == DecisionType.ASK_USER_CONFIRM.value:
            reasons.append("verify_ask_user_confirm")

        # Never let Tier-2 Lite authorize an oversized ToF object (plate, pot, pet bowl, pitcher)
        # without Tier-3 Frontier visual verification!
        if edge_result.tof.wide_object_suspected and t2.decision == DecisionType.AUTHORIZE_POUR.value:
            reasons.append("oversized_tof_footprint_safety_check")

        # Sanity-check a Tier-2 WAIT_FOR_STREAM on a heavy clear glass resting on the attached scale tray
        if (
            telemetry.tray_attached
            and (telemetry.scale_grams or 0.0) >= 350.0
            and t2.vessel_type == VesselType.CLEAR_GLASS.value
            and t2.decision == DecisionType.WAIT_FOR_STREAM.value
        ):
            reasons.append("verify_tray_clear_glass_wait")

        return reasons

    def analyze(
        self,
        telemetry: EdgeTelemetry,
        edge_result: EdgeAnalysisResult,
        cam1: Optional[ImageInput] = None,
        cam2: Optional[ImageInput] = None,
        cam2_baseline: Optional[ImageInput] = None,
    ) -> RouteResult:
        """Execute Tier 2 Fast Lane, automatically escalating to Tier 3 Frontier when warranted."""
        t_start = time.perf_counter()
        user_prompt = _build_user_prompt(telemetry, edge_result, has_baseline=(cam2_baseline is not None))

        fast_images = self._prepare_images(cam1, cam2, cam2_baseline, max_width=768, quality=85)
        t2_decision, t2_stats = self._invoke_with_failover(
            tier=ModelTier.TIER_2_FAST.value,
            user_prompt=user_prompt,
            images=fast_images,
        )
        calls: List[ProviderCallStats] = [t2_stats]

        esc_reasons = self.should_escalate_to_frontier(t2_decision, telemetry, edge_result)
        final_decision = t2_decision
        final_tier = ModelTier.TIER_2_FAST.value
        final_model = t2_stats.model_id
        final_provider = t2_stats.provider
        escalated = False

        if esc_reasons:
            frontier_images = self._prepare_images(cam1, cam2, cam2_baseline, max_width=1024, quality=90)
            frontier_prompt = (
                user_prompt
                + "\n\n=== TIER-3 FRONTIER ESCALATION CONTEXT ===\n"
                + f"Escalation triggers: {', '.join(esc_reasons)}\n"
                + "Re-examine both high-resolution HDR images carefully, check ice packing density, "
                + "rim/logo details against cup_shortlist, glare/low-light cues, and negative traps."
            )
            try:
                t3_decision, t3_stats = self._invoke_with_failover(
                    tier=ModelTier.TIER_3_FRONTIER.value,
                    user_prompt=frontier_prompt,
                    images=frontier_images,
                )
                calls.append(t3_stats)
                final_decision = t3_decision
                final_tier = ModelTier.TIER_3_FRONTIER.value
                final_model = t3_stats.model_id
                final_provider = t3_stats.provider
                escalated = True
            except Exception:
                # Fail CLOSED: never silently accept a Tier-2 AUTHORIZE_POUR when a
                # Tier-3 frontier escalation was required and failed! Only preserve T2
                # when T2 already reached a fail-closed non-pouring verdict.
                if t2_decision.decision not in (
                    DecisionType.VETO_NON_DRINKWARE.value,
                    DecisionType.VETO_ALREADY_FLAVORED.value,
                    DecisionType.WAIT_FOR_STREAM.value,
                    DecisionType.ASK_USER_CONFIRM.value,
                ):
                    raise

        total_ms = (time.perf_counter() - t_start) * 1000.0
        return RouteResult(
            vision_decision=final_decision,
            model_tier_used=final_tier,
            model_id_used=final_model,
            provider_used=final_provider,
            escalated_to_frontier=escalated,
            escalation_reasons=esc_reasons,
            latency_ms=round(total_ms, 2),
            input_tokens=sum(c.input_tokens for c in calls),
            output_tokens=sum(c.output_tokens for c in calls),
            cached_tokens=sum(c.cached_tokens for c in calls),
            thinking_tokens=sum(c.thinking_tokens for c in calls),
            estimated_cost_usd=round(sum(c.estimated_cost_usd for c in calls), 8),
            projected_2027_cost_usd=round(sum(c.projected_2027_cost_usd for c in calls), 8),
            calls=calls,
        )

    @staticmethod
    def _prepare_images(
        cam1: Optional[ImageInput],
        cam2: Optional[ImageInput],
        cam2_baseline: Optional[ImageInput],
        max_width: int,
        quality: int,
    ) -> List[Tuple[str, bytes]]:
        imgs: List[Tuple[str, bytes]] = []
        if cam1 is not None:
            imgs.append(("cam1_overhead", _encode_image_jpeg_bytes(cam1, max_width=max_width, quality=quality)))
        if cam2 is not None:
            imgs.append(("cam2_oblique", _encode_image_jpeg_bytes(cam2, max_width=max_width, quality=quality)))
        if cam2_baseline is not None:
            imgs.append(("cam2_baseline", _encode_image_jpeg_bytes(cam2_baseline, max_width=max_width, quality=quality)))
        return imgs

    def _provider_chain(self) -> List[str]:
        chain = [self.provider]
        if self.allow_cross_provider_failover and self.transport is None:
            p_cfg = self.config["providers"][self.provider]
            for fb in p_cfg.get("fallback_providers", []):
                if fb in self.config["providers"] and fb not in chain:
                    env_var = self.config["providers"][fb]["api_key_env"]
                    if os.environ.get(env_var):
                        chain.append(fb)
        return chain

    def _invoke_with_failover(
        self,
        tier: str,
        user_prompt: str,
        images: List[Tuple[str, bytes]],
    ) -> Tuple[VisionDecision, ProviderCallStats]:
        last_exc: Optional[Exception] = None
        for provider in self._provider_chain():
            spec = self._slot_spec(provider, tier)
            candidate_models: List[str] = [spec["model_id"]]
            if self.transport is None:
                for fm in spec.get("fallback_models", []):
                    if fm and fm not in candidate_models:
                        candidate_models.append(fm)

            for model_id in candidate_models:
                if self.transport is None:
                    with _RATE_LIMIT_LOCK:
                        if model_id in _MODEL_DAILY_EXHAUSTED:
                            continue
                # Allow resilient rate-limit backoff on transient live API HTTP 429 RPM bursts
                max_attempts_429 = max(self.max_retries, 8) if (self.transport is None and self.max_retries > 0) else self.max_retries
                attempt = 0
                while attempt <= max_attempts_429:
                    if self.transport is None:
                        with _RATE_LIMIT_LOCK:
                            wait_until = _MODEL_COOLDOWN_UNTIL.get(model_id, 0.0)
                        now_m = time.monotonic()
                        if wait_until > now_m:
                            time.sleep(wait_until - now_m)
                    t0 = time.perf_counter()
                    try:
                        if self.transport is not None:
                            raw_dict, usage, raw_text = self.transport(
                                provider, model_id, spec, images, user_prompt, self.config
                            )
                        elif provider == "gemini":
                            raw_dict, usage, raw_text = self._call_gemini(model_id, spec, images, user_prompt)
                        elif provider == "openai":
                            raw_dict, usage, raw_text = self._call_openai(model_id, spec, images, user_prompt)
                        elif provider == "anthropic":
                            raw_dict, usage, raw_text = self._call_anthropic(model_id, spec, images, user_prompt)
                        else:
                            raise ValueError(f"Unsupported provider: {provider}")

                        decision = VisionDecision.from_dict(raw_dict)
                        dt_ms = (time.perf_counter() - t0) * 1000.0
                        in_tok = int(usage.get("input_tokens", 0))
                        out_tok = int(usage.get("output_tokens", 0))
                        cached_tok = int(usage.get("cached_tokens", 0))
                        think_tok = int(usage.get("thinking_tokens", 0))
                        cost_26, cost_27 = compute_call_cost_usd(
                            model_id=model_id,
                            tier=tier,
                            input_tokens=in_tok,
                            output_tokens=out_tok,
                            cached_tokens=cached_tok,
                            thinking_tokens=think_tok,
                            config=self.config,
                        )
                        stats = ProviderCallStats(
                            provider=provider,
                            model_id=model_id,
                            tier=tier,
                            latency_ms=round(dt_ms, 2),
                            input_tokens=in_tok,
                            output_tokens=out_tok,
                            cached_tokens=cached_tok,
                            thinking_tokens=think_tok,
                            estimated_cost_usd=cost_26,
                            projected_2027_cost_usd=cost_27,
                            raw_text=raw_text,
                        )
                        return decision, stats
                    except urllib.error.HTTPError as exc:
                        last_exc = exc
                        err_body = ""
                        try:
                            err_body = exc.read().decode("utf-8", "ignore")
                        except Exception:
                            err_body = ""
                        is_daily_quota = (
                            exc.code == 429
                            and any(
                                tok in err_body.lower()
                                for tok in ("per day", "perday", "requestsperday", "limit: 0")
                            )
                        )
                        if is_daily_quota:
                            with _RATE_LIMIT_LOCK:
                                _MODEL_DAILY_EXHAUSTED.add(model_id)
                            # Immediately fail over to the next configured fallback model
                            break
                        if exc.code == 429 and attempt < max_attempts_429:
                            retry_after = 0.0
                            try:
                                hdr = exc.headers.get("Retry-After") if exc.headers else None
                                if hdr:
                                    retry_after = float(hdr)
                            except (ValueError, TypeError):
                                retry_after = 0.0
                            if retry_after <= 0.0 and err_body:
                                m_delay = re.search(r"retry in\s+(\d+(?:\.\d+)?)s", err_body, re.IGNORECASE)
                                if m_delay:
                                    try:
                                        retry_after = min(45.0, float(m_delay.group(1)) + 1.0)
                                    except ValueError:
                                        retry_after = 0.0
                            backoff = max(retry_after, min(20.0, 2.5 * (1.6 ** attempt)) + random.uniform(0.5, 2.0))
                            with _RATE_LIMIT_LOCK:
                                target_t = time.monotonic() + backoff
                                if target_t > _MODEL_COOLDOWN_UNTIL.get(model_id, 0.0):
                                    _MODEL_COOLDOWN_UNTIL[model_id] = target_t
                            time.sleep(backoff)
                            attempt += 1
                            continue
                        if exc.code in (500, 502, 503, 504) and attempt < self.max_retries:
                            time.sleep(min(2.5, 0.6 * (2 ** attempt)))
                            attempt += 1
                            continue
                        break
                    except (
                        urllib.error.URLError,
                        TimeoutError,
                        OSError,
                        http.client.HTTPException,
                        SchemaValidationError,
                        json.JSONDecodeError,
                        KeyError,
                        TypeError,
                    ) as exc:
                        last_exc = exc
                        if attempt < self.max_retries:
                            time.sleep(min(1.5, 0.3 * (2 ** attempt)))
                            attempt += 1
                            continue
                        break
                    except RuntimeError as exc:
                        # Missing API key on primary provider: immediately fail over to next configured provider.
                        last_exc = exc
                        break
        msg = _sanitize_error_text(str(last_exc)) if last_exc is not None else "no provider attempted"
        raise RuntimeError(
            f"CloudRouter failed across providers {self._provider_chain()}: {msg}"
        ) from last_exc

    def _call_gemini(
        self,
        model_id: str,
        spec: Dict[str, Any],
        images: List[Tuple[str, bytes]],
        user_prompt: str,
    ) -> Tuple[Dict[str, Any], Dict[str, int], str]:
        api_key = os.environ.get("GEMINI_API_KEY")
        if not api_key:
            raise RuntimeError("GEMINI_API_KEY not set in environment (use `lockbox run -e gemini -- ...`).")

        parts: List[Dict[str, Any]] = []
        for label, jpg in images:
            parts.append({"text": f"[{label}]"})
            parts.append(
                {
                    "inline_data": {
                        "mime_type": "image/jpeg",
                        "data": base64.b64encode(jpg).decode("ascii"),
                    }
                }
            )
        parts.append({"text": user_prompt})

        gen_cfg: Dict[str, Any] = {
            "temperature": float(spec.get("temperature", 0.0)),
            "responseMimeType": "application/json",
            "responseSchema": VISION_DECISION_GEMINI_SCHEMA,
            "maxOutputTokens": int(spec.get("max_output_tokens", 1024)),
        }
        thinking_budget = spec.get("thinking_budget")
        if thinking_budget is not None:
            gen_cfg["thinkingConfig"] = {"thinkingBudget": int(thinking_budget)}

        payload = {
            "systemInstruction": {"parts": [{"text": SYSTEM_PROMPT}]},
            "contents": [{"role": "user", "parts": parts}],
            "generationConfig": gen_cfg,
        }
        # Pass Gemini key strictly via header (never ?key= URL query param) so HTTP
        # error strings, logs, and tracebacks can never leak API credentials.
        url = f"https://generativelanguage.googleapis.com/v1beta/models/{model_id}:generateContent"
        timeout_s = float(spec.get("timeout_s", 30.0))
        req = urllib.request.Request(
            url,
            data=json.dumps(payload).encode("utf-8"),
            headers={
                "Content-Type": "application/json",
                "x-goog-api-key": api_key,
            },
            method="POST",
        )
        with urllib.request.urlopen(req, timeout=timeout_s) as resp:
            body = json.loads(resp.read().decode("utf-8"))

        candidates = body.get("candidates") or []
        if not candidates:
            raise SchemaValidationError(f"Gemini returned empty candidates: {str(body)[:200]}")
        resp_parts = candidates[0].get("content", {}).get("parts", [])
        text = "".join(p.get("text", "") for p in resp_parts if not p.get("thought"))
        parsed = _extract_json_object(text)

        usage_meta = body.get("usageMetadata", {})
        usage = {
            "input_tokens": int(usage_meta.get("promptTokenCount", 0)),
            "output_tokens": int(usage_meta.get("candidatesTokenCount", 0)),
            "cached_tokens": int(usage_meta.get("cachedContentTokenCount", 0)),
            "thinking_tokens": int(usage_meta.get("thoughtsTokenCount", 0)),
        }
        return parsed, usage, text

    def _call_openai(
        self,
        model_id: str,
        spec: Dict[str, Any],
        images: List[Tuple[str, bytes]],
        user_prompt: str,
    ) -> Tuple[Dict[str, Any], Dict[str, int], str]:
        api_key = os.environ.get("OPENAI_API_KEY")
        if not api_key:
            raise RuntimeError("OPENAI_API_KEY not set in environment (use `lockbox run -e openai -- ...`).")

        content: List[Dict[str, Any]] = []
        detail = spec.get("image_detail", "high")
        for label, jpg in images:
            content.append({"type": "text", "text": f"[{label}]"})
            b64 = base64.b64encode(jpg).decode("ascii")
            content.append(
                {
                    "type": "image_url",
                    "image_url": {"url": f"data:image/jpeg;base64,{b64}", "detail": detail},
                }
            )
        content.append({"type": "text", "text": user_prompt})

        payload: Dict[str, Any] = {
            "model": model_id,
            "store": False,
            "messages": [
                {"role": "system", "content": SYSTEM_PROMPT},
                {"role": "user", "content": content},
            ],
            "response_format": {
                "type": "json_schema",
                "json_schema": {
                    "name": "vision_decision",
                    "strict": True,
                    "schema": VISION_DECISION_JSON_SCHEMA,
                },
            },
            "max_completion_tokens": int(spec.get("max_output_tokens", 1024)),
        }
        if spec.get("send_temperature", False):
            payload["temperature"] = float(spec.get("temperature", 0.0))

        timeout_s = float(spec.get("timeout_s", 35.0))
        req = urllib.request.Request(
            "https://api.openai.com/v1/chat/completions",
            data=json.dumps(payload).encode("utf-8"),
            headers={
                "Authorization": f"Bearer {api_key}",
                "Content-Type": "application/json",
            },
            method="POST",
        )
        with urllib.request.urlopen(req, timeout=timeout_s) as resp:
            body = json.loads(resp.read().decode("utf-8"))

        choices = body.get("choices") or []
        if not choices:
            raise SchemaValidationError(f"OpenAI returned empty choices: {str(body)[:200]}")
        text = (choices[0].get("message") or {}).get("content")
        if not isinstance(text, str) or not text.strip():
            raise SchemaValidationError(f"OpenAI returned empty/refusal content: {str(choices[0])[:200]}")
        parsed = _extract_json_object(text)
        u = body.get("usage", {})
        total_completion = int(u.get("completion_tokens", 0))
        reasoning_tok = int((u.get("completion_tokens_details") or {}).get("reasoning_tokens", 0))
        # OpenAI completion_tokens already includes reasoning_tokens; separate visible vs
        # reasoning tokens so compute_call_cost_usd(output + thinking) never double-counts!
        visible_out = max(0, total_completion - reasoning_tok)
        usage = {
            "input_tokens": int(u.get("prompt_tokens", 0)),
            "output_tokens": visible_out,
            "cached_tokens": int((u.get("prompt_tokens_details") or {}).get("cached_tokens", 0)),
            "thinking_tokens": reasoning_tok,
        }
        return parsed, usage, text

    def _call_anthropic(
        self,
        model_id: str,
        spec: Dict[str, Any],
        images: List[Tuple[str, bytes]],
        user_prompt: str,
    ) -> Tuple[Dict[str, Any], Dict[str, int], str]:
        api_key = os.environ.get("ANTHROPIC_API_KEY")
        if not api_key:
            raise RuntimeError("ANTHROPIC_API_KEY not set in environment (use `lockbox run -e anthropic -- ...`).")

        content: List[Dict[str, Any]] = []
        for label, jpg in images:
            content.append({"type": "text", "text": f"[{label}]"})
            content.append(
                {
                    "type": "image",
                    "source": {
                        "type": "base64",
                        "media_type": "image/jpeg",
                        "data": base64.b64encode(jpg).decode("ascii"),
                    },
                }
            )
        content.append({"type": "text", "text": user_prompt})

        use_forced_tool = bool(spec.get("use_forced_tool", False))
        if use_forced_tool:
            payload: Dict[str, Any] = {
                "model": model_id,
                "max_tokens": int(spec.get("max_output_tokens", 1024)),
                "system": SYSTEM_PROMPT,
                "tools": [
                    {
                        "name": "submit_vision_decision",
                        "description": "Submit the structured Companion VisionDecision verdict.",
                        "input_schema": VISION_DECISION_JSON_SCHEMA,
                    }
                ],
                "tool_choice": {"type": "tool", "name": "submit_vision_decision"},
                "messages": [{"role": "user", "content": content}],
            }
        else:
            schema_instruction = (
                "\n\nReturn ONLY a single raw JSON object (no markdown fences, no commentary) "
                "conforming strictly to this JSON Schema:\n"
                + json.dumps(VISION_DECISION_JSON_SCHEMA)
            )
            content.append({"type": "text", "text": schema_instruction})
            payload = {
                "model": model_id,
                "max_tokens": int(spec.get("max_output_tokens", 1536)),
                "system": SYSTEM_PROMPT,
                "messages": [{"role": "user", "content": content}],
            }
        if spec.get("send_temperature", False):
            payload["temperature"] = float(spec.get("temperature", 0.0))

        timeout_s = float(spec.get("timeout_s", 35.0))
        req = urllib.request.Request(
            "https://api.anthropic.com/v1/messages",
            data=json.dumps(payload).encode("utf-8"),
            headers={
                "x-api-key": api_key,
                "anthropic-version": "2023-06-01",
                "Content-Type": "application/json",
            },
            method="POST",
        )
        with urllib.request.urlopen(req, timeout=timeout_s) as resp:
            body = json.loads(resp.read().decode("utf-8"))

        if use_forced_tool:
            tool_inputs = [
                blk["input"]
                for blk in body.get("content", [])
                if blk.get("type") == "tool_use" and blk.get("name") == "submit_vision_decision"
            ]
            if not tool_inputs:
                raise SchemaValidationError(
                    f"Anthropic response missing submit_vision_decision tool call: {str(body)[:200]}"
                )
            parsed = tool_inputs[0]
            raw_text = json.dumps(parsed)
        else:
            raw_text = "".join(
                blk.get("text", "") for blk in body.get("content", []) if blk.get("type") == "text"
            )
            parsed = _extract_json_object(raw_text)

        u = body.get("usage", {})
        # Anthropic reports non-cached input_tokens separately from cache_read_input_tokens
        # and cache_creation_input_tokens; sum to total input_tokens so compute_call_cost_usd
        # (fresh = input - cached) bills Anthropic accurately!
        fresh_in = int(u.get("input_tokens", 0))
        cache_create = int(u.get("cache_creation_input_tokens", 0))
        cache_read = int(u.get("cache_read_input_tokens", 0))
        usage = {
            "input_tokens": fresh_in + cache_create + cache_read,
            "output_tokens": int(u.get("output_tokens", 0)),
            "cached_tokens": cache_read,
            "thinking_tokens": 0,
        }
        return parsed, usage, raw_text
