"""End-to-end Companion Dosing Orchestrator uniting Edge Gate, Cloud Router, and hard safety interlocks."""

from __future__ import annotations

import math
import time
from typing import Any, Dict, List, Optional, Protocol, Sequence, Tuple

from PIL import Image

from .cloud_router import _sanitize_error_text
from .cup_profiles import CupProfile, DEFAULT_CUP_PROFILES, get_profile_by_id
from .edge_gate import EdgeAnalysisResult, EdgeGate, LocalRamAuditBuffer
from .schemas import (
    ActiveChannel,
    DecisionType,
    DoseCommand,
    EdgeTelemetry,
    HARD_MAX_CONCENTRATE_ML,
    HandState,
    IceType,
    MAX_WINDOW_DURATION_MS,
    ModelTier,
    OperatingMode,
    TrapCategory,
    VesselType,
    VisionDecision,
)

# Calibrated KPHM600 laminar flow rate at 20 kHz PWM (ARCHITECTURE.md §2.5, §3.1)
LAMINAR_FLOW_ML_S = 2.30
MODE_A_B_PWM_DUTY_PCT = 40.0
MODE_C_PWM_DUTY_PCT = 45.0
MODE_D_PWM_DUTY_PCT = 40.0
DRINKWARE_MIN_PROB = 0.92
MODE_C_MAX_UNCERTAINTY_PCT = 22.0
ICE_DENSITY_G_ML = 0.917
WATER_DENSITY_G_ML = 1.000
CONCENTRATE_DENSITY_G_ML = 1.020
JET_DROP_HEIGHT_M = 0.150
GRAVITY_M_S2 = 9.81

DEFAULT_PHI_BY_ICE: Dict[str, float] = {
    IceType.NONE.value: 1.00,
    IceType.CUBED.value: 0.55,
    IceType.NUGGET.value: 0.39,
    IceType.CRUSHED.value: 0.34,
    IceType.UNKNOWN.value: 0.58,
}


class CloudRouterLike(Protocol):
    """Protocol satisfied by CloudRouter and deterministic test mocks."""

    def analyze(
        self,
        telemetry: EdgeTelemetry,
        edge_result: EdgeAnalysisResult,
        cam1: Optional[Image.Image] = None,
        cam2: Optional[Image.Image] = None,
        cam2_baseline: Optional[Image.Image] = None,
    ) -> Any:
        ...


def compute_water_ml_from_scale_and_phi(contents_grams: float, phi: float) -> float:
    """Closed-form Mode C water volume from scale contents mass and ice liquid void fraction."""
    if contents_grams <= 0.0:
        return 0.0
    clamped_phi = max(0.20, min(1.0, float(phi)))
    denom = WATER_DENSITY_G_ML + ICE_DENSITY_G_ML * ((1.0 - clamped_phi) / clamped_phi)
    return contents_grams / denom


def compute_jet_impact_grams(scale_rate_g_s: float, drop_height_m: float = JET_DROP_HEIGHT_M) -> float:
    """Hydrodynamic stream impact force equivalent mass F_imp / g (r1-ai-simulation.md §2.3)."""
    if scale_rate_g_s <= 0.0 or drop_height_m <= 0.0:
        return 0.0
    mass_flow_kg_s = scale_rate_g_s / 1000.0
    v_impact = math.sqrt(2.0 * GRAVITY_M_S2 * drop_height_m)
    force_n = mass_flow_kg_s * v_impact
    return (force_n / GRAVITY_M_S2) * 1000.0


def _compute_max_duration_ms(target_ml: float, flow_ml_s: float = LAMINAR_FLOW_ML_S) -> int:
    if target_ml <= 0.0:
        return 0
    expected_ms = (target_ml / max(0.5, flow_ml_s)) * 1000.0
    bounded = int(round(expected_ms * 1.15 + 350.0))
    return min(MAX_WINDOW_DURATION_MS, max(250, bounded))


def _clamp_concentrate_ml(raw_ml: float) -> float:
    return round(max(0.0, min(HARD_MAX_CONCENTRATE_ML, float(raw_ml))), 2)


class DosingEngine:
    """Orchestrates Tier-1 EdgeGate, Tier-2/3 CloudRouter, and non-negotiable Tier-0 safety interlocks."""

    def __init__(
        self,
        cloud_router: Optional[CloudRouterLike] = None,
        edge_gate: Optional[EdgeGate] = None,
        cup_profiles: Sequence[CupProfile] = DEFAULT_CUP_PROFILES,
        audit_buffer: Optional[LocalRamAuditBuffer] = None,
    ) -> None:
        self.cup_profiles = tuple(cup_profiles)
        self.edge_gate = (
            edge_gate
            if edge_gate is not None
            else EdgeGate(cup_profiles=self.cup_profiles, audit_buffer=audit_buffer)
        )
        self.cloud_router = cloud_router

    def evaluate_mode_d_offline(self, telemetry: EdgeTelemetry) -> DoseCommand:
        """Deterministic ESP32-S3 Mode D physical button hold/preset (zero cloud dependency)."""
        t0 = time.perf_counter()
        if telemetry.active_channel == ActiveChannel.PLAIN_WATER.value:
            return self._zero_command(
                mode=OperatingMode.IDLE.value,
                tier=ModelTier.TIER_0_SAFETY.value,
                latency_ms=(time.perf_counter() - t0) * 1000.0,
                reason="Plain Water bypass active; manual concentrate dispense inhibited.",
                vetoes=["PLAIN_WATER_BYPASS"],
            )

        if telemetry.manual_preset_ml is not None and telemetry.manual_preset_ml > 0.0:
            raw_ml = telemetry.manual_preset_ml
            reason = f"Mode D offline preset shot ({raw_ml:.2f} mL)."
        elif telemetry.manual_button_hold_s > 0.0:
            raw_ml = telemetry.manual_button_hold_s * LAMINAR_FLOW_ML_S
            reason = f"Mode D offline hold ({telemetry.manual_button_hold_s:.2f} s @ {LAMINAR_FLOW_ML_S:.2f} mL/s)."
        else:
            return self._zero_command(
                mode=OperatingMode.IDLE.value,
                tier=ModelTier.TIER_0_SAFETY.value,
                latency_ms=(time.perf_counter() - t0) * 1000.0,
                reason="Mode D idle (no button press).",
                vetoes=[],
            )

        if telemetry.active_bottle_ml <= 0.5:
            return self._zero_command(
                mode=OperatingMode.VETO.value,
                tier=ModelTier.TIER_0_SAFETY.value,
                latency_ms=(time.perf_counter() - t0) * 1000.0,
                reason=f"Channel {telemetry.active_channel} bottle empty.",
                vetoes=["BOTTLE_EMPTY"],
            )

        target_ml = _clamp_concentrate_ml(raw_ml)
        return DoseCommand(
            channel=telemetry.active_channel,
            target_concentrate_ml=target_ml,
            pwm_duty_pct=MODE_D_PWM_DUTY_PCT,
            max_duration_ms=_compute_max_duration_ms(target_ml),
            mode=OperatingMode.MODE_D_OFFLINE.value,
            model_tier_used=ModelTier.TIER_0_SAFETY.value,
            latency_ms=(time.perf_counter() - t0) * 1000.0,
            input_tokens=0,
            output_tokens=0,
            estimated_cost_usd=0.0,
            projected_2027_cost_usd=0.0,
            reason=reason,
            safety_vetoes=[],
        )

    def evaluate(
        self,
        telemetry: EdgeTelemetry,
        cam1: Optional[Image.Image] = None,
        cam2: Optional[Image.Image] = None,
        cam2_baseline: Optional[Image.Image] = None,
        record_ram_audit: bool = True,
    ) -> DoseCommand:
        """Run full hybrid edge + cloud + safety-interlock pipeline and return a DoseCommand."""
        t0 = time.perf_counter()

        # HARD INVARIANT 1: Plain Water channel ALWAYS returns 0.00 mL with zero cloud calls.
        if telemetry.active_channel == ActiveChannel.PLAIN_WATER.value:
            return self._zero_command(
                mode=OperatingMode.IDLE.value,
                tier=ModelTier.TIER_0_SAFETY.value,
                latency_ms=(time.perf_counter() - t0) * 1000.0,
                reason="Plain Water bypass active; concentrate output locked to 0.00 mL.",
                vetoes=["PLAIN_WATER_BYPASS"],
            )

        # Explicit Mode D tactile button press (100% offline, FREE forever, works even
        # when physical privacy shutter is closed and 5V_CM4 = 0.0 V; ARCHITECTURE.md §2.5, §5.1).
        if telemetry.manual_button_hold_s > 0.0 or (
            telemetry.manual_preset_ml is not None and telemetry.manual_preset_ml > 0.0
        ):
            return self.evaluate_mode_d_offline(telemetry)

        # HARD INVARIANT 2: Closed physical privacy shutter cuts 5V_CM4 = 0.0 V
        # (ALL optical modes return 0.00 mL with ZERO cloud calls!).
        if not telemetry.shutter_open:
            return self._zero_command(
                mode=OperatingMode.VETO.value,
                tier=ModelTier.TIER_0_SAFETY.value,
                latency_ms=(time.perf_counter() - t0) * 1000.0,
                reason="Physical privacy shutter closed (5V_CM4 = 0.0 V); optical dosing disabled.",
                vetoes=["PRIVACY_SHUTTER_CLOSED"],
            )

        # Instant hardware lift-off abort on Mode B scale
        if telemetry.scale_lift_off_detected:
            return self._zero_command(
                mode=OperatingMode.VETO.value,
                tier=ModelTier.TIER_0_SAFETY.value,
                latency_ms=(time.perf_counter() - t0) * 1000.0,
                reason="Scale lift-off detected (Δm < -15 g); immediate hardware abort.",
                vetoes=["SCALE_LIFT_OFF_ABORT"],
            )

        # Instant hardware pull-away abort with zero prior poured interval
        if telemetry.tof_pull_away_detected and (
            telemetry.pull_away_time_s is None or telemetry.pull_away_time_s <= 0.0
        ):
            return self._zero_command(
                mode=OperatingMode.VETO.value,
                tier=ModelTier.TIER_0_SAFETY.value,
                latency_ms=(time.perf_counter() - t0) * 1000.0,
                reason="ToF/optical vessel pull-away detected; immediate cutoff (0 drops into sink).",
                vetoes=["TOF_PULL_AWAY_ABORT"],
            )

        # TIER 1: CM4 Deterministic Edge Gate (<15 ms) + volatile RAM-only audit ring buffer
        edge_result = self.edge_gate.analyze(
            telemetry=telemetry,
            cam1=cam1,
            cam2=cam2,
            cam2_baseline=cam2_baseline,
            record_ram_audit=record_ram_audit,
        )

        if not edge_result.should_call_cloud:
            return self._zero_command(
                mode=OperatingMode.IDLE.value,
                tier=ModelTier.TIER_1_EDGE.value,
                latency_ms=(time.perf_counter() - t0) * 1000.0,
                reason=f"Edge gate idle: {edge_result.hard_block_reason}",
                vetoes=[edge_result.hard_block_reason] if edge_result.hard_block_reason else [],
                edge_summary=edge_result.to_prompt_context(),
            )

        if self.cloud_router is None:
            return self._zero_command(
                mode=OperatingMode.VETO.value,
                tier=ModelTier.TIER_1_EDGE.value,
                latency_ms=(time.perf_counter() - t0) * 1000.0,
                reason="Cloud router not configured; failing closed to 0.00 mL.",
                vetoes=["CLOUD_ROUTER_UNAVAILABLE"],
                edge_summary=edge_result.to_prompt_context(),
            )

        # TIER 2 / TIER 3: Adaptive Multimodal Cloud Router (strictly fail-closed on any error/timeout!)
        edge_summary = edge_result.to_prompt_context()
        try:
            route_res = self.cloud_router.analyze(
                telemetry=telemetry,
                edge_result=edge_result,
                cam1=cam1,
                cam2=cam2,
                cam2_baseline=cam2_baseline,
            )
        except Exception as exc:
            total_latency_ms = (time.perf_counter() - t0) * 1000.0
            err_clean = _sanitize_error_text(str(exc))[:240]
            return self._zero_command(
                mode=OperatingMode.VETO.value,
                tier=ModelTier.TIER_2_FAST.value,
                latency_ms=total_latency_ms,
                reason=f"Cloud router error/timeout; failing closed to 0.00 mL ({err_clean}).",
                vetoes=["CLOUD_ERROR_FAIL_CLOSED"],
                edge_summary=edge_summary,
            )
        vision: VisionDecision = route_res.vision_decision
        total_latency_ms = (time.perf_counter() - t0) * 1000.0
        tier_used = route_res.model_tier_used
        model_id = route_res.model_id_used
        in_tok = route_res.input_tokens
        out_tok = route_res.output_tokens
        cached_tok = getattr(route_res, "cached_tokens", 0)
        think_tok = getattr(route_res, "thinking_tokens", 0)
        cost_usd = route_res.estimated_cost_usd
        cost_2027_usd = getattr(route_res, "projected_2027_cost_usd", cost_usd)

        # HARD INVARIANT 3: Semantic & Physical LiDAR Safety Vetoes (enforced even if LLM hallucinated AUTHORIZE_POUR!)
        hard_vetoes = self._collect_semantic_safety_vetoes(vision)
        if (
            edge_result.tof.available
            and edge_result.tof.elevated_zone_count >= 36
            and edge_result.tof.full_grid_span_zones >= 8
        ):
            hard_vetoes.append("OVERSIZED_TOF_FOOTPRINT_NON_DRINKWARE")
        if hard_vetoes:
            return self._zero_command(
                mode=OperatingMode.VETO.value,
                tier=tier_used,
                latency_ms=total_latency_ms,
                reason=f"Safety veto ({', '.join(hard_vetoes)}): {vision.reasoning_short}",
                vetoes=hard_vetoes,
                input_tokens=in_tok,
                output_tokens=out_tok,
                cached_tokens=cached_tok,
                thinking_tokens=think_tok,
                cost_usd=cost_usd,
                cost_2027_usd=cost_2027_usd,
                model_id=model_id,
                vision=vision,
                edge_summary=edge_summary,
            )

        # Bottle depletion check before dosing
        matched_profile = get_profile_by_id(vision.matched_cup_profile_id, self.cup_profiles)
        channel, mix_mult = self._resolve_channel_and_multiplier(telemetry, matched_profile)
        bottle_ml = telemetry.bottle_a_ml if channel == "A" else telemetry.bottle_b_ml
        if bottle_ml <= 0.5:
            return self._zero_command(
                mode=OperatingMode.VETO.value,
                tier=tier_used,
                latency_ms=total_latency_ms,
                reason=f"Active concentrate bottle {channel} is empty ({bottle_ml:.1f} mL remaining).",
                vetoes=["BOTTLE_EMPTY"],
                input_tokens=in_tok,
                output_tokens=out_tok,
                cached_tokens=cached_tok,
                thinking_tokens=think_tok,
                cost_usd=cost_usd,
                cost_2027_usd=cost_2027_usd,
                model_id=model_id,
                vision=vision,
                edge_summary=edge_summary,
            )

        # Enforce non-authorizing VLM verdicts across ALL optical modes (Start = AND).
        if vision.decision == DecisionType.WAIT_FOR_STREAM.value:
            return self._zero_command(
                mode=OperatingMode.WAIT_FOR_STREAM.value,
                tier=tier_used,
                latency_ms=total_latency_ms,
                reason=f"VLM requested WAIT_FOR_STREAM: {vision.reasoning_short}",
                vetoes=["VLM_WAIT_FOR_STREAM"],
                input_tokens=in_tok,
                output_tokens=out_tok,
                cached_tokens=cached_tok,
                thinking_tokens=think_tok,
                cost_usd=cost_usd,
                cost_2027_usd=cost_2027_usd,
                model_id=model_id,
                vision=vision,
                edge_summary=edge_summary,
            )
        if vision.decision == DecisionType.ASK_USER_CONFIRM.value and not telemetry.user_confirmed_mode_c:
            return self._zero_command(
                mode=OperatingMode.ASK_USER_CONFIRM.value,
                tier=tier_used,
                latency_ms=total_latency_ms,
                reason=(
                    f"Epistemic confirmation required (0.00 mL blind fire; σ={vision.uncertainty_pct:.1f}%): "
                    f"{vision.reasoning_short}"
                ),
                vetoes=["VLM_ASK_USER_CONFIRM"],
                input_tokens=in_tok,
                output_tokens=out_tok,
                cached_tokens=cached_tok,
                thinking_tokens=think_tok,
                cost_usd=cost_usd,
                cost_2027_usd=cost_2027_usd,
                model_id=model_id,
                vision=vision,
                edge_summary=edge_summary,
            )

        # Determine active operating mode deterministically from physical sensors + VLM cues
        is_mode_b_scale = self._is_mode_b_scale_pour(telemetry)
        is_mode_a_stream = self._is_mode_a_live_stream(telemetry, edge_result, vision)

        # MODE B: Countertop Gravimetric Scale Pour (immune to opacity and ice!)
        if is_mode_b_scale:
            delta_water_g = self._compute_mode_b_water_grams(telemetry)
            if delta_water_g <= 1.0:
                return self._zero_command(
                    mode=OperatingMode.WAIT_FOR_STREAM.value,
                    tier=tier_used,
                    latency_ms=total_latency_ms,
                    reason="Mode B scale tray armed; waiting for positive sparkling water mass increment.",
                    vetoes=["NO_SCALE_DELTA_YET"],
                    input_tokens=in_tok,
                    output_tokens=out_tok,
                    cached_tokens=cached_tok,
                    thinking_tokens=think_tok,
                    cost_usd=cost_usd,
                    cost_2027_usd=cost_2027_usd,
                    model_id=model_id,
                    vision=vision,
                    edge_summary=edge_summary,
                )
            raw_conc_ml = (delta_water_g / telemetry.ratio_water_to_conc) * mix_mult
            target_ml = _clamp_concentrate_ml(raw_conc_ml)
            return DoseCommand(
                channel=channel,
                target_concentrate_ml=target_ml,
                pwm_duty_pct=MODE_A_B_PWM_DUTY_PCT,
                max_duration_ms=_compute_max_duration_ms(target_ml),
                mode=OperatingMode.MODE_B_SCALE.value,
                model_tier_used=tier_used,
                latency_ms=total_latency_ms,
                input_tokens=in_tok,
                output_tokens=out_tok,
                cached_tokens=cached_tok,
                thinking_tokens=think_tok,
                estimated_cost_usd=cost_usd,
                projected_2027_cost_usd=cost_2027_usd,
                model_id_used=model_id,
                estimated_water_ml_final=round(delta_water_g, 2),
                mix_multiplier_applied=mix_mult,
                reason=(
                    f"Mode B gravimetric pour authorized: Δm_water={delta_water_g:.1f} g "
                    f"at 1:{telemetry.ratio_water_to_conc:.1f} × {mix_mult:.2f} → {target_ml:.2f} mL."
                ),
                safety_vetoes=[],
                vision_decision=vision,
                edge_summary=edge_summary,
            )

        # MODE A: Live Co-Dispense beside sparkling tap (foam-immune continuous tracking)
        if is_mode_a_stream:
            eff_duration_s = telemetry.cam2_stream_duration_s
            pull_away_note = ""
            if telemetry.tof_pull_away_detected and telemetry.pull_away_time_s is not None:
                eff_duration_s = min(eff_duration_s, telemetry.pull_away_time_s)
                pull_away_note = f" (clamped to pull-away at t={eff_duration_s:.2f}s; 0 sink drops)"

            if eff_duration_s <= 0.0:
                return self._zero_command(
                    mode=OperatingMode.WAIT_FOR_STREAM.value,
                    tier=tier_used,
                    latency_ms=total_latency_ms,
                    reason="Mode A vessel pre-authorized; waiting for Cam 2 air-gap stream duration.",
                    vetoes=["WAIT_FOR_STREAM_DURATION"],
                    input_tokens=in_tok,
                    output_tokens=out_tok,
                    cached_tokens=cached_tok,
                    thinking_tokens=think_tok,
                    cost_usd=cost_usd,
                    cost_2027_usd=cost_2027_usd,
                    model_id=model_id,
                    vision=vision,
                    edge_summary=edge_summary,
                )

            # Foam-immune physics: Mode A uses calibrated Q_tap * Δt and never truncates on foam head
            water_ml = telemetry.tap_flow_ml_s * eff_duration_s
            raw_conc_ml = (water_ml / telemetry.ratio_water_to_conc) * mix_mult
            target_ml = _clamp_concentrate_ml(raw_conc_ml)
            foam_note = " [foam-head immune]" if vision.foam_head_present else ""
            hand_note = " [hand_holding_vessel OK]" if vision.hand_state == HandState.HAND_HOLDING_VESSEL.value else ""
            return DoseCommand(
                channel=channel,
                target_concentrate_ml=target_ml,
                pwm_duty_pct=MODE_A_B_PWM_DUTY_PCT,
                max_duration_ms=_compute_max_duration_ms(target_ml),
                mode=OperatingMode.MODE_A_LIVE.value,
                model_tier_used=tier_used,
                latency_ms=total_latency_ms,
                input_tokens=in_tok,
                output_tokens=out_tok,
                cached_tokens=cached_tok,
                thinking_tokens=think_tok,
                estimated_cost_usd=cost_usd,
                projected_2027_cost_usd=cost_2027_usd,
                model_id_used=model_id,
                estimated_water_ml_final=round(water_ml, 2),
                mix_multiplier_applied=mix_mult,
                reason=(
                    f"Mode A live co-dispense: Q={telemetry.tap_flow_ml_s:.1f} mL/s × {eff_duration_s:.2f} s "
                    f"= {water_ml:.1f} mL water → {target_ml:.2f} mL{foam_note}{hand_note}{pull_away_note}."
                ),
                safety_vetoes=[],
                vision_decision=vision,
                edge_summary=edge_summary,
            )

        # HARD INVARIANT 4: Zero over-sink Mode C ambush!
        # When tray_attached == False and not user-confirmed, NEVER auto-fire Mode C.
        if not telemetry.tray_attached and not telemetry.user_confirmed_mode_c:
            return self._zero_command(
                mode=OperatingMode.WAIT_FOR_STREAM.value,
                tier=tier_used,
                latency_ms=total_latency_ms,
                reason=(
                    "Over-sink Mode C blocked (tray detached, no active stream, no user confirm); "
                    "armed and waiting for Touch-Flo water stream."
                ),
                vetoes=["NO_MODE_C_OVER_SINK"],
                input_tokens=in_tok,
                output_tokens=out_tok,
                cached_tokens=cached_tok,
                thinking_tokens=think_tok,
                cost_usd=cost_usd,
                cost_2027_usd=cost_2027_usd,
                model_id=model_id,
                vision=vision,
                edge_summary=edge_summary,
            )

        # MODE C: Pre-Filled Tray Magic (or explicit 1-tap screen confirm)
        if vision.decision == DecisionType.WAIT_FOR_STREAM.value:
            return self._zero_command(
                mode=OperatingMode.WAIT_FOR_STREAM.value,
                tier=tier_used,
                latency_ms=total_latency_ms,
                reason=f"VLM requested WAIT_FOR_STREAM: {vision.reasoning_short}",
                vetoes=["VLM_WAIT_FOR_STREAM"],
                input_tokens=in_tok,
                output_tokens=out_tok,
                cached_tokens=cached_tok,
                thinking_tokens=think_tok,
                cost_usd=cost_usd,
                cost_2027_usd=cost_2027_usd,
                model_id=model_id,
                vision=vision,
                edge_summary=edge_summary,
            )

        # Epistemic honesty gate: novel opaque tumbler or uncertainty > 22% -> ASK_USER_CONFIRM (0.00 mL blind fire!)
        is_novel_opaque = (
            vision.vessel_type == VesselType.OPAQUE_TUMBLER.value
            and (matched_profile is None or not telemetry.tray_attached or telemetry.scale_grams is None)
        )
        if not telemetry.user_confirmed_mode_c and (
            vision.decision == DecisionType.ASK_USER_CONFIRM.value
            or is_novel_opaque
            or vision.uncertainty_pct > MODE_C_MAX_UNCERTAINTY_PCT
        ):
            vetoes: List[str] = []
            if vision.decision == DecisionType.ASK_USER_CONFIRM.value:
                vetoes.append("VLM_ASK_USER_CONFIRM")
            if is_novel_opaque:
                vetoes.append("NOVEL_OPAQUE_TUMBLER")
            if vision.uncertainty_pct > MODE_C_MAX_UNCERTAINTY_PCT:
                vetoes.append(f"UNCERTAINTY_GT_{int(MODE_C_MAX_UNCERTAINTY_PCT)}PCT")
            return self._zero_command(
                mode=OperatingMode.ASK_USER_CONFIRM.value,
                tier=tier_used,
                latency_ms=total_latency_ms,
                reason=(
                    f"Epistemic confirmation required (0.00 mL blind fire; σ={vision.uncertainty_pct:.1f}%): "
                    f"{vision.reasoning_short}"
                ),
                vetoes=vetoes,
                input_tokens=in_tok,
                output_tokens=out_tok,
                cached_tokens=cached_tok,
                thinking_tokens=think_tok,
                cost_usd=cost_usd,
                cost_2027_usd=cost_2027_usd,
                model_id=model_id,
                vision=vision,
                edge_summary=edge_summary,
            )

        # Mode C water volume calculation:
        # 1) Known enrolled cup on attached scale -> exact M_gross - M_tare + ice void fraction φ
        # 2) Otherwise -> VLM visual water estimate cross-checked against frustum capacity * fill * φ
        phi = self._resolve_phi(vision)
        scale_fused = False
        if (
            telemetry.tray_attached
            and telemetry.scale_grams is not None
            and matched_profile is not None
            and matched_profile.is_enrolled_tare
        ):
            m_contents = telemetry.scale_grams - matched_profile.tare_grams
            if m_contents <= 15.0:
                return self._zero_command(
                    mode=OperatingMode.VETO.value,
                    tier=tier_used,
                    latency_ms=total_latency_ms,
                    reason=(
                        f"Matched {matched_profile.profile_id} appears empty on scale "
                        f"(M_gross={telemetry.scale_grams:.1f}g vs M_tare={matched_profile.tare_grams:.1f}g)."
                    ),
                    vetoes=["EMPTY_VESSEL_ON_SCALE"],
                    input_tokens=in_tok,
                    output_tokens=out_tok,
                    cached_tokens=cached_tok,
                    thinking_tokens=think_tok,
                    cost_usd=cost_usd,
                    cost_2027_usd=cost_2027_usd,
                    model_id=model_id,
                    vision=vision,
                    edge_summary=edge_summary,
                )
            water_ml = compute_water_ml_from_scale_and_phi(m_contents, phi)
            scale_fused = True
        else:
            water_ml = self._resolve_visual_mode_c_water_ml(vision, phi)

        if water_ml < 15.0:
            return self._zero_command(
                mode=OperatingMode.VETO.value,
                tier=tier_used,
                latency_ms=total_latency_ms,
                reason=f"Insufficient liquid water detected ({water_ml:.1f} mL < 15 mL minimum).",
                vetoes=["INSUFFICIENT_WATER_VOLUME"],
                input_tokens=in_tok,
                output_tokens=out_tok,
                cached_tokens=cached_tok,
                thinking_tokens=think_tok,
                cost_usd=cost_usd,
                cost_2027_usd=cost_2027_usd,
                model_id=model_id,
                vision=vision,
                edge_summary=edge_summary,
            )

        raw_conc_ml = (water_ml / telemetry.ratio_water_to_conc) * mix_mult
        target_ml = _clamp_concentrate_ml(raw_conc_ml)
        fusion_src = (
            f"scale+profile({matched_profile.profile_id}, M_tare={matched_profile.tare_grams:.0f}g, φ={phi:.2f})"
            if scale_fused and matched_profile is not None
            else f"vision(ice={vision.ice_type}, φ={phi:.2f})"
        )
        return DoseCommand(
            channel=channel,
            target_concentrate_ml=target_ml,
            pwm_duty_pct=MODE_C_PWM_DUTY_PCT,
            max_duration_ms=_compute_max_duration_ms(target_ml),
            mode=OperatingMode.MODE_C_PREFILLED.value,
            model_tier_used=tier_used,
            latency_ms=total_latency_ms,
            input_tokens=in_tok,
            output_tokens=out_tok,
            cached_tokens=cached_tok,
            thinking_tokens=think_tok,
            estimated_cost_usd=cost_usd,
            projected_2027_cost_usd=cost_2027_usd,
            model_id_used=model_id,
            estimated_water_ml_final=round(water_ml, 2),
            mix_multiplier_applied=mix_mult,
            reason=(
                f"Mode C pre-filled pour authorized via {fusion_src}: "
                f"V_water={water_ml:.1f} mL × {mix_mult:.2f} → {target_ml:.2f} mL."
            ),
            safety_vetoes=[],
            vision_decision=vision,
            edge_summary=edge_summary,
        )

    @staticmethod
    def _collect_semantic_safety_vetoes(vision: VisionDecision) -> List[str]:
        vetoes: List[str] = []
        if vision.trap_category != TrapCategory.NONE.value:
            vetoes.append(f"TRAP_{vision.trap_category.upper()}")
        if vision.hand_state == HandState.BARE_HAND_ONLY.value:
            vetoes.append("BARE_HAND_ONLY")
        if vision.vessel_type == VesselType.NON_DRINKWARE.value:
            vetoes.append("NON_DRINKWARE_VESSEL")
        if vision.is_drinkware_prob < DRINKWARE_MIN_PROB:
            vetoes.append(f"LOW_DRINKWARE_PROB_{vision.is_drinkware_prob:.2f}")
        if vision.decision == DecisionType.VETO_NON_DRINKWARE.value:
            vetoes.append("VLM_VETO_NON_DRINKWARE")
        elif vision.decision == DecisionType.VETO_ALREADY_FLAVORED.value:
            vetoes.append("VLM_VETO_ALREADY_FLAVORED")
        return vetoes

    @staticmethod
    def _resolve_channel_and_multiplier(
        telemetry: EdgeTelemetry,
        matched_profile: Optional[CupProfile],
    ) -> Tuple[str, float]:
        channel = telemetry.active_channel
        mix_mult = 1.0
        if matched_profile is not None:
            if matched_profile.preferred_channel in ("A", "B"):
                channel = matched_profile.preferred_channel
            mix_mult = matched_profile.strength_mult
        if telemetry.mix_mult_override is not None:
            mix_mult = telemetry.mix_mult_override
        return channel, round(max(0.5, min(1.5, mix_mult)), 3)

    @staticmethod
    def _is_mode_b_scale_pour(telemetry: EdgeTelemetry) -> bool:
        if not telemetry.tray_attached:
            return False
        if telemetry.mode_hint and telemetry.mode_hint.upper().startswith("MODE_B"):
            return True
        if telemetry.scale_delta_water_g is not None and telemetry.scale_delta_water_g > 0.0:
            return True
        if telemetry.scale_rate_g_s >= 5.0:
            return True
        return False

    @staticmethod
    def _compute_mode_b_water_grams(telemetry: EdgeTelemetry) -> float:
        if telemetry.scale_delta_water_g is not None:
            return max(0.0, telemetry.scale_delta_water_g)
        if telemetry.scale_baseline_grams is not None and telemetry.scale_grams is not None:
            gross_delta = telemetry.scale_grams - telemetry.scale_baseline_grams
            conc_mass = telemetry.previous_concentrate_dosed_ml * CONCENTRATE_DENSITY_G_ML
            # Subtract hydrodynamic jet impact reserve while stream is actively pouring
            impact_g = compute_jet_impact_grams(telemetry.scale_rate_g_s) if telemetry.scale_rate_g_s >= 5.0 else 0.0
            return max(0.0, gross_delta - conc_mass - impact_g)
        if telemetry.scale_rate_g_s >= 5.0 and telemetry.cam2_stream_duration_s > 0.0:
            return max(0.0, telemetry.scale_rate_g_s * telemetry.cam2_stream_duration_s)
        return 0.0

    @staticmethod
    def _is_mode_a_live_stream(
        telemetry: EdgeTelemetry,
        edge_result: EdgeAnalysisResult,
        vision: VisionDecision,
    ) -> bool:
        if telemetry.cam2_stream_detected or telemetry.cam2_stream_duration_s > 0.0:
            return True
        if not telemetry.tray_attached and (
            vision.water_stream_visible or edge_result.stream.stream_detected_edge
        ):
            return True
        return False

    @staticmethod
    def _resolve_phi(vision: VisionDecision) -> float:
        if vision.ice_type == IceType.NONE.value:
            return 1.0
        if 0.25 <= vision.liquid_fraction_phi <= 1.0:
            return vision.liquid_fraction_phi
        return DEFAULT_PHI_BY_ICE.get(vision.ice_type, 0.58)

    @staticmethod
    def _resolve_visual_mode_c_water_ml(vision: VisionDecision, phi: float) -> float:
        direct = vision.estimated_water_ml
        geometric = vision.estimated_vessel_capacity_ml * vision.apparent_fill_fraction * phi
        if direct > 0.0 and geometric > 0.0:
            # Cap direct estimate so it never exceeds full apparent fill volume (anti-ice-overdose guard!)
            max_possible = vision.estimated_vessel_capacity_ml * max(0.05, vision.apparent_fill_fraction) * min(1.0, phi + 0.12)
            if direct > max_possible * 1.15:
                return round(0.5 * direct + 0.5 * geometric, 2)
            return round(direct, 2)
        return round(max(direct, geometric), 2)

    @staticmethod
    def _zero_command(
        mode: str,
        tier: str,
        latency_ms: float,
        reason: str,
        vetoes: List[str],
        input_tokens: int = 0,
        output_tokens: int = 0,
        cached_tokens: int = 0,
        thinking_tokens: int = 0,
        cost_usd: float = 0.0,
        cost_2027_usd: float = 0.0,
        model_id: Optional[str] = None,
        vision: Optional[VisionDecision] = None,
        edge_summary: Optional[Dict[str, Any]] = None,
    ) -> DoseCommand:
        return DoseCommand(
            channel="NONE",
            target_concentrate_ml=0.0,
            pwm_duty_pct=0.0,
            max_duration_ms=0,
            mode=mode,
            model_tier_used=tier,
            latency_ms=latency_ms,
            input_tokens=input_tokens,
            output_tokens=output_tokens,
            cached_tokens=cached_tokens,
            thinking_tokens=thinking_tokens,
            estimated_cost_usd=cost_usd,
            projected_2027_cost_usd=cost_2027_usd,
            model_id_used=model_id,
            reason=reason,
            safety_vetoes=list(vetoes),
            vision_decision=vision,
            edge_summary=edge_summary,
        )
