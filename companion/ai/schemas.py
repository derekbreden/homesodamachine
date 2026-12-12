"""Strict typed schemas and constrained JSON definitions for Companion AI vision and dosing."""

from __future__ import annotations

from dataclasses import asdict, dataclass, field
from enum import Enum
import math
from typing import Any, Dict, List, Optional, Sequence


class SchemaValidationError(ValueError):
    """Raised when telemetry, model JSON, or dose command violates schema invariants."""


class ActiveChannel(str, Enum):
    FLAVOR_A = "A"
    FLAVOR_B = "B"
    PLAIN_WATER = "PLAIN_WATER"

    @classmethod
    def coerce(cls, value: Any) -> "ActiveChannel":
        if isinstance(value, cls):
            return value
        if not isinstance(value, str):
            raise SchemaValidationError(f"active_channel must be a string, got {type(value).__name__}")
        norm = value.strip().upper().replace("-", "_").replace(" ", "_")
        aliases = {
            "A": cls.FLAVOR_A,
            "FLAVOR_A": cls.FLAVOR_A,
            "SLOT_A": cls.FLAVOR_A,
            "B": cls.FLAVOR_B,
            "FLAVOR_B": cls.FLAVOR_B,
            "SLOT_B": cls.FLAVOR_B,
            "PLAIN_WATER": cls.PLAIN_WATER,
            "PLAIN": cls.PLAIN_WATER,
            "WATER": cls.PLAIN_WATER,
            "BYPASS": cls.PLAIN_WATER,
            "NONE": cls.PLAIN_WATER,
        }
        if norm in aliases:
            return aliases[norm]
        raise SchemaValidationError(f"Unknown active_channel: {value!r}")


class DecisionType(str, Enum):
    AUTHORIZE_POUR = "AUTHORIZE_POUR"
    VETO_NON_DRINKWARE = "VETO_NON_DRINKWARE"
    VETO_ALREADY_FLAVORED = "VETO_ALREADY_FLAVORED"
    ASK_USER_CONFIRM = "ASK_USER_CONFIRM"
    WAIT_FOR_STREAM = "WAIT_FOR_STREAM"


class HandState(str, Enum):
    NONE = "none"
    HAND_HOLDING_VESSEL = "hand_holding_vessel"
    BARE_HAND_ONLY = "bare_hand_only"


class TrapCategory(str, Enum):
    NONE = "none"
    BARE_HAND = "bare_hand"
    SPONGE = "sponge"
    DISH_POT = "dish_pot"
    PET_BOWL = "pet_bowl"
    PITCHER = "pitcher"
    EMPTY_SINK = "empty_sink"
    ALREADY_FLAVORED = "already_flavored"


class VesselType(str, Enum):
    CLEAR_GLASS = "clear_glass"
    OPAQUE_TUMBLER = "opaque_tumbler"
    CERAMIC_MUG = "ceramic_mug"
    NON_DRINKWARE = "non_drinkware"
    UNKNOWN = "unknown"


class IceType(str, Enum):
    NONE = "none"
    CUBED = "cubed"
    NUGGET = "nugget"
    CRUSHED = "crushed"
    UNKNOWN = "unknown"


class OperatingMode(str, Enum):
    MODE_A_LIVE = "MODE_A_LIVE"
    MODE_B_SCALE = "MODE_B_SCALE"
    MODE_C_PREFILLED = "MODE_C_PREFILLED"
    MODE_D_OFFLINE = "MODE_D_OFFLINE"
    WAIT_FOR_STREAM = "WAIT_FOR_STREAM"
    ASK_USER_CONFIRM = "ASK_USER_CONFIRM"
    VETO = "VETO"
    IDLE = "IDLE"


class ModelTier(str, Enum):
    TIER_0_SAFETY = "TIER_0_SAFETY"
    TIER_1_EDGE = "TIER_1_EDGE"
    TIER_2_FAST = "TIER_2_FAST"
    TIER_3_FRONTIER = "TIER_3_FRONTIER"
    NONE = "NONE"


def _check_finite_float(name: str, value: Any) -> float:
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        raise SchemaValidationError(f"{name} must be numeric, got {value!r}")
    fval = float(value)
    if not math.isfinite(fval):
        raise SchemaValidationError(f"{name} must be finite, got {value!r}")
    return fval


def _check_prob(name: str, value: Any) -> float:
    fval = _check_finite_float(name, value)
    if not (0.0 <= fval <= 1.0):
        raise SchemaValidationError(f"{name} must be in [0.0, 1.0], got {fval}")
    return fval


def _check_non_negative(name: str, value: Any, max_val: Optional[float] = None) -> float:
    fval = _check_finite_float(name, value)
    if fval < 0.0:
        raise SchemaValidationError(f"{name} must be >= 0, got {fval}")
    if max_val is not None and fval > max_val:
        raise SchemaValidationError(f"{name} must be <= {max_val}, got {fval}")
    return fval


def _normalize_tof_grid(grid: Any) -> Optional[List[List[float]]]:
    if grid is None:
        return None
    if isinstance(grid, (list, tuple)) and len(grid) == 64 and all(
        not isinstance(x, (list, tuple)) for x in grid
    ):
        flat = [_check_finite_float("tof_grid_8x8_mm", x) for x in grid]
        return [flat[r * 8 : (r + 1) * 8] for r in range(8)]
    if isinstance(grid, (list, tuple)) and len(grid) == 8:
        rows: List[List[float]] = []
        for idx, row in enumerate(grid):
            if not isinstance(row, (list, tuple)) or len(row) != 8:
                raise SchemaValidationError(
                    f"tof_grid_8x8_mm row {idx} must have length 8"
                )
            rows.append([_check_finite_float(f"tof_grid_8x8_mm[{idx}]", v) for v in row])
        return rows
    raise SchemaValidationError(
        "tof_grid_8x8_mm must be None, an 8x8 matrix, or a 64-element list"
    )


@dataclass
class EdgeTelemetry:
    """Real-time hardware telemetry snapshot from ESP32-S3 + CM4 sensors."""

    tray_attached: bool = False
    scale_grams: Optional[float] = None
    scale_rate_g_s: float = 0.0
    tof_grid_8x8_mm: Optional[List[List[float]]] = None
    lux: float = 250.0
    bay_temp_c: float = 23.0
    active_channel: str = ActiveChannel.FLAVOR_A.value
    shutter_open: bool = True
    audio_hiss_prob: float = 0.0
    cam2_stream_detected: bool = False
    cam2_stream_duration_s: float = 0.0
    tap_flow_ml_s: float = 43.7
    bottle_a_ml: float = 440.0
    bottle_b_ml: float = 440.0

    # Optional context fields used by Mode A/B/C/D transitions and benchmark replay
    user_confirmed_mode_c: bool = False
    scale_delta_water_g: Optional[float] = None
    scale_baseline_grams: Optional[float] = None
    scale_lift_off_detected: bool = False
    tof_pull_away_detected: bool = False
    pull_away_time_s: Optional[float] = None
    manual_button_hold_s: float = 0.0
    manual_preset_ml: Optional[float] = None
    mix_mult_override: Optional[float] = None
    ratio_water_to_conc: float = 19.0
    previous_concentrate_dosed_ml: float = 0.0
    mode_hint: Optional[str] = None
    timestamp_ms: int = 0

    def __post_init__(self) -> None:
        self.tray_attached = bool(self.tray_attached)
        if self.scale_grams is not None:
            self.scale_grams = _check_finite_float("scale_grams", self.scale_grams)
        self.scale_rate_g_s = _check_finite_float("scale_rate_g_s", self.scale_rate_g_s)
        self.tof_grid_8x8_mm = _normalize_tof_grid(self.tof_grid_8x8_mm)
        self.lux = _check_non_negative("lux", self.lux, max_val=200000.0)
        self.bay_temp_c = _check_finite_float("bay_temp_c", self.bay_temp_c)
        self.active_channel = ActiveChannel.coerce(self.active_channel).value
        self.shutter_open = bool(self.shutter_open)
        self.audio_hiss_prob = _check_prob("audio_hiss_prob", self.audio_hiss_prob)
        self.cam2_stream_detected = bool(self.cam2_stream_detected)
        self.cam2_stream_duration_s = _check_non_negative(
            "cam2_stream_duration_s", self.cam2_stream_duration_s, max_val=120.0
        )
        self.tap_flow_ml_s = _check_non_negative("tap_flow_ml_s", self.tap_flow_ml_s, max_val=200.0)
        self.bottle_a_ml = _check_non_negative("bottle_a_ml", self.bottle_a_ml, max_val=2000.0)
        self.bottle_b_ml = _check_non_negative("bottle_b_ml", self.bottle_b_ml, max_val=2000.0)
        if self.scale_delta_water_g is not None:
            self.scale_delta_water_g = _check_finite_float("scale_delta_water_g", self.scale_delta_water_g)
        if self.scale_baseline_grams is not None:
            self.scale_baseline_grams = _check_finite_float("scale_baseline_grams", self.scale_baseline_grams)
        if self.pull_away_time_s is not None:
            self.pull_away_time_s = _check_non_negative("pull_away_time_s", self.pull_away_time_s, max_val=120.0)
        self.manual_button_hold_s = _check_non_negative(
            "manual_button_hold_s", self.manual_button_hold_s, max_val=60.0
        )
        if self.manual_preset_ml is not None:
            self.manual_preset_ml = _check_non_negative("manual_preset_ml", self.manual_preset_ml, max_val=65.0)
        if self.mix_mult_override is not None:
            self.mix_mult_override = _check_non_negative("mix_mult_override", self.mix_mult_override, max_val=2.0)
        self.ratio_water_to_conc = _check_finite_float("ratio_water_to_conc", self.ratio_water_to_conc)
        if self.ratio_water_to_conc <= 0.0:
            raise SchemaValidationError("ratio_water_to_conc must be > 0")
        self.previous_concentrate_dosed_ml = _check_non_negative(
            "previous_concentrate_dosed_ml", self.previous_concentrate_dosed_ml, max_val=200.0
        )

    @property
    def active_channel_enum(self) -> ActiveChannel:
        return ActiveChannel(self.active_channel)

    @property
    def active_bottle_ml(self) -> float:
        if self.active_channel == ActiveChannel.FLAVOR_A.value:
            return self.bottle_a_ml
        if self.active_channel == ActiveChannel.FLAVOR_B.value:
            return self.bottle_b_ml
        return 0.0

    def to_dict(self) -> Dict[str, Any]:
        return asdict(self)

    @classmethod
    def from_dict(cls, data: Dict[str, Any]) -> "EdgeTelemetry":
        valid_fields = set(cls.__dataclass_fields__.keys())
        filtered = {k: v for k, v in data.items() if k in valid_fields}
        return cls(**filtered)


VISION_DECISION_JSON_SCHEMA: Dict[str, Any] = {
    "type": "object",
    "additionalProperties": False,
    "properties": {
        "decision": {
            "type": "string",
            "enum": [e.value for e in DecisionType],
        },
        "is_drinkware_prob": {"type": "number", "minimum": 0.0, "maximum": 1.0},
        "hand_state": {
            "type": "string",
            "enum": [e.value for e in HandState],
        },
        "trap_category": {
            "type": "string",
            "enum": [e.value for e in TrapCategory],
        },
        "vessel_type": {
            "type": "string",
            "enum": [e.value for e in VesselType],
        },
        "ice_type": {
            "type": "string",
            "enum": [e.value for e in IceType],
        },
        "liquid_fraction_phi": {"type": "number", "minimum": 0.0, "maximum": 1.0},
        "estimated_vessel_capacity_ml": {"type": "number", "minimum": 0.0, "maximum": 4000.0},
        "apparent_fill_fraction": {"type": "number", "minimum": 0.0, "maximum": 1.0},
        "estimated_water_ml": {"type": "number", "minimum": 0.0, "maximum": 3000.0},
        "uncertainty_pct": {"type": "number", "minimum": 0.0, "maximum": 100.0},
        "foam_head_present": {"type": "boolean"},
        "water_stream_visible": {"type": "boolean"},
        "matched_cup_profile_id": {"type": ["string", "null"]},
        "confidence": {"type": "number", "minimum": 0.0, "maximum": 1.0},
        "reasoning_short": {"type": "string"},
    },
    "required": [
        "decision",
        "is_drinkware_prob",
        "hand_state",
        "trap_category",
        "vessel_type",
        "ice_type",
        "liquid_fraction_phi",
        "estimated_vessel_capacity_ml",
        "apparent_fill_fraction",
        "estimated_water_ml",
        "uncertainty_pct",
        "foam_head_present",
        "water_stream_visible",
        "matched_cup_profile_id",
        "confidence",
        "reasoning_short",
    ],
}


VISION_DECISION_GEMINI_SCHEMA: Dict[str, Any] = {
    "type": "OBJECT",
    "properties": {
        "decision": {
            "type": "STRING",
            "enum": [e.value for e in DecisionType],
        },
        "is_drinkware_prob": {"type": "NUMBER"},
        "hand_state": {
            "type": "STRING",
            "enum": [e.value for e in HandState],
        },
        "trap_category": {
            "type": "STRING",
            "enum": [e.value for e in TrapCategory],
        },
        "vessel_type": {
            "type": "STRING",
            "enum": [e.value for e in VesselType],
        },
        "ice_type": {
            "type": "STRING",
            "enum": [e.value for e in IceType],
        },
        "liquid_fraction_phi": {"type": "NUMBER"},
        "estimated_vessel_capacity_ml": {"type": "NUMBER"},
        "apparent_fill_fraction": {"type": "NUMBER"},
        "estimated_water_ml": {"type": "NUMBER"},
        "uncertainty_pct": {"type": "NUMBER"},
        "foam_head_present": {"type": "BOOLEAN"},
        "water_stream_visible": {"type": "BOOLEAN"},
        "matched_cup_profile_id": {"type": "STRING", "nullable": True},
        "confidence": {"type": "NUMBER"},
        "reasoning_short": {"type": "STRING"},
    },
    "required": VISION_DECISION_JSON_SCHEMA["required"],
}


@dataclass
class VisionDecision:
    """Strict constrained JSON verdict returned by Tier 2 / Tier 3 multimodal models."""

    decision: str
    is_drinkware_prob: float
    hand_state: str
    trap_category: str
    vessel_type: str
    ice_type: str
    liquid_fraction_phi: float
    estimated_vessel_capacity_ml: float
    apparent_fill_fraction: float
    estimated_water_ml: float
    uncertainty_pct: float
    foam_head_present: bool
    water_stream_visible: bool
    matched_cup_profile_id: Optional[str]
    confidence: float
    reasoning_short: str

    def __post_init__(self) -> None:
        self.decision = _validate_enum("decision", self.decision, DecisionType)
        self.is_drinkware_prob = _check_prob("is_drinkware_prob", self.is_drinkware_prob)
        self.hand_state = _validate_enum("hand_state", self.hand_state, HandState)
        self.trap_category = _validate_enum("trap_category", self.trap_category, TrapCategory)
        self.vessel_type = _validate_enum("vessel_type", self.vessel_type, VesselType)
        self.ice_type = _validate_enum("ice_type", self.ice_type, IceType)
        self.liquid_fraction_phi = _check_prob("liquid_fraction_phi", self.liquid_fraction_phi)
        self.estimated_vessel_capacity_ml = _check_non_negative(
            "estimated_vessel_capacity_ml", self.estimated_vessel_capacity_ml, max_val=4000.0
        )
        self.apparent_fill_fraction = _check_prob(
            "apparent_fill_fraction", self.apparent_fill_fraction
        )
        self.estimated_water_ml = _check_non_negative(
            "estimated_water_ml", self.estimated_water_ml, max_val=3000.0
        )
        self.uncertainty_pct = _check_non_negative(
            "uncertainty_pct", self.uncertainty_pct, max_val=100.0
        )
        if not isinstance(self.foam_head_present, bool):
            raise SchemaValidationError("foam_head_present must be bool")
        if not isinstance(self.water_stream_visible, bool):
            raise SchemaValidationError("water_stream_visible must be bool")
        if self.matched_cup_profile_id is not None:
            if not isinstance(self.matched_cup_profile_id, str):
                raise SchemaValidationError("matched_cup_profile_id must be str or None")
            cleaned = self.matched_cup_profile_id.strip()
            if cleaned.lower() in ("", "null", "none"):
                self.matched_cup_profile_id = None
            else:
                self.matched_cup_profile_id = cleaned
        self.confidence = _check_prob("confidence", self.confidence)
        if not isinstance(self.reasoning_short, str):
            raise SchemaValidationError("reasoning_short must be str")
        self.reasoning_short = self.reasoning_short.strip()[:400]

    def to_dict(self) -> Dict[str, Any]:
        return asdict(self)

    @classmethod
    def from_dict(cls, raw: Dict[str, Any]) -> "VisionDecision":
        if not isinstance(raw, dict):
            raise SchemaValidationError(f"VisionDecision expects dict, got {type(raw).__name__}")
        required = VISION_DECISION_JSON_SCHEMA["required"]
        missing = [k for k in required if k not in raw]
        if missing:
            raise SchemaValidationError(f"VisionDecision missing required keys: {missing}")
        return cls(
            decision=raw["decision"],
            is_drinkware_prob=raw["is_drinkware_prob"],
            hand_state=raw["hand_state"],
            trap_category=raw["trap_category"],
            vessel_type=raw["vessel_type"],
            ice_type=raw["ice_type"],
            liquid_fraction_phi=raw["liquid_fraction_phi"],
            estimated_vessel_capacity_ml=raw["estimated_vessel_capacity_ml"],
            apparent_fill_fraction=raw["apparent_fill_fraction"],
            estimated_water_ml=raw["estimated_water_ml"],
            uncertainty_pct=raw["uncertainty_pct"],
            foam_head_present=bool(raw["foam_head_present"]) if isinstance(raw["foam_head_present"], bool) else raw["foam_head_present"],
            water_stream_visible=bool(raw["water_stream_visible"]) if isinstance(raw["water_stream_visible"], bool) else raw["water_stream_visible"],
            matched_cup_profile_id=raw["matched_cup_profile_id"],
            confidence=raw["confidence"],
            reasoning_short=raw["reasoning_short"],
        )


def _validate_enum(field_name: str, value: Any, enum_cls: type[Enum]) -> str:
    if isinstance(value, enum_cls):
        return str(value.value)
    if not isinstance(value, str):
        raise SchemaValidationError(f"{field_name} must be str, got {type(value).__name__}")
    valid = {e.value for e in enum_cls}
    if value not in valid:
        raise SchemaValidationError(
            f"{field_name}={value!r} invalid; expected one of {sorted(valid)}"
        )
    return value


HARD_MAX_CONCENTRATE_ML = 65.0
HARDWARE_ATTINY_CUMULATIVE_ON_MS = 6500
MAX_WINDOW_DURATION_MS = 30000


@dataclass
class DoseCommand:
    """Deterministic actuator command produced by DosingEngine after safety interlocks."""

    channel: str
    target_concentrate_ml: float
    pwm_duty_pct: float
    max_duration_ms: int
    mode: str
    model_tier_used: str
    latency_ms: float
    input_tokens: int
    output_tokens: int
    estimated_cost_usd: float
    reason: str
    safety_vetoes: List[str] = field(default_factory=list)

    # Extra audit metadata (never persists raw images to disk/cloud)
    model_id_used: Optional[str] = None
    projected_2027_cost_usd: float = 0.0
    cached_tokens: int = 0
    thinking_tokens: int = 0
    auth_ttl_ms: int = 1500
    reverse_relief_ms: int = 35
    estimated_water_ml_final: float = 0.0
    mix_multiplier_applied: float = 1.0
    vision_decision: Optional[VisionDecision] = None
    edge_summary: Optional[Dict[str, Any]] = None

    def __post_init__(self) -> None:
        if self.channel not in ("A", "B", "NONE"):
            raise SchemaValidationError(f"channel must be A, B, or NONE; got {self.channel!r}")
        self.target_concentrate_ml = round(
            _check_non_negative(
                "target_concentrate_ml", self.target_concentrate_ml, max_val=HARD_MAX_CONCENTRATE_ML
            ),
            3,
        )
        self.pwm_duty_pct = round(
            _check_non_negative("pwm_duty_pct", self.pwm_duty_pct, max_val=100.0), 1
        )
        if (
            isinstance(self.max_duration_ms, bool)
            or not isinstance(self.max_duration_ms, int)
            or self.max_duration_ms < 0
        ):
            raise SchemaValidationError(f"max_duration_ms must be int >= 0, got {self.max_duration_ms!r}")
        if self.max_duration_ms > MAX_WINDOW_DURATION_MS:
            raise SchemaValidationError(
                f"max_duration_ms exceeds safety cap ({MAX_WINDOW_DURATION_MS} ms)"
            )
        self.mode = _validate_enum("mode", self.mode, OperatingMode)
        self.model_tier_used = _validate_enum("model_tier_used", self.model_tier_used, ModelTier)
        self.latency_ms = round(_check_non_negative("latency_ms", self.latency_ms), 2)
        if (
            isinstance(self.input_tokens, bool)
            or isinstance(self.output_tokens, bool)
            or not isinstance(self.input_tokens, int)
            or not isinstance(self.output_tokens, int)
            or self.input_tokens < 0
            or self.output_tokens < 0
        ):
            raise SchemaValidationError("token counts must be int >= 0")
        self.estimated_cost_usd = round(_check_non_negative("estimated_cost_usd", self.estimated_cost_usd), 8)
        self.projected_2027_cost_usd = round(
            _check_non_negative("projected_2027_cost_usd", self.projected_2027_cost_usd), 8
        )
        if self.target_concentrate_ml == 0.0 and self.channel != "NONE" and self.mode in (
            OperatingMode.VETO.value,
            OperatingMode.IDLE.value,
            OperatingMode.ASK_USER_CONFIRM.value,
            OperatingMode.WAIT_FOR_STREAM.value,
        ):
            self.channel = "NONE"

    def to_dict(self) -> Dict[str, Any]:
        return asdict(self)


def validate_required_fields(obj: Any, required: Sequence[str]) -> None:
    """Assert every required field name exists on obj."""
    missing = [name for name in required if not hasattr(obj, name)]
    if missing:
        raise SchemaValidationError(f"Missing fields on {type(obj).__name__}: {missing}")
