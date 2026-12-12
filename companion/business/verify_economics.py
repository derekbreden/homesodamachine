#!/usr/bin/env python3
"""Executable financial model and reconciliation audit for Home Soda Machine Companion.

Computes and verifies hardware BOM/COGS/margins, immediate cost-down levers,
monthly/annual Magic subscription profitability across four live/budget inference
regimes, Apple SBP 15% IAP sensitivity, 3-year replacement coverage reserve,
hardware payback months, household savings vs. cans, and solo-shop capacity.
All currency arithmetic uses Decimal rounded to $0.01 (ROUND_HALF_UP).
"""

from __future__ import annotations

import math
import sys
from dataclasses import dataclass
from decimal import Decimal, ROUND_HALF_UP
from typing import Sequence

CENT = Decimal("0.01")
TENTH = Decimal("0.1")


def d(val: str | int | float | Decimal) -> Decimal:
    return Decimal(str(val))


def r2(val: Decimal) -> Decimal:
    return val.quantize(CENT, rounding=ROUND_HALF_UP)


def r1(val: Decimal) -> Decimal:
    return val.quantize(TENTH, rounding=ROUND_HALF_UP)


def money(val: Decimal, signed: bool = False) -> str:
    q = r2(val)
    if signed:
        sign = "+" if q >= 0 else "-"
        return f"{sign}${abs(q):,.2f}"
    if q < 0:
        return f"-${abs(q):,.2f}"
    return f"${q:,.2f}"


def pct(val: Decimal, signed: bool = False) -> str:
    q = r1(val)
    if signed:
        sign = "+" if q >= 0 else "-"
        return f"{sign}{abs(q):.1f}%"
    return f"{q:.1f}%"


# ---------------------------------------------------------------------------
# 1. Ground-Truth BOM Inputs (companion/hardware/bom.md — Live Dec 12, 2026)
# ---------------------------------------------------------------------------

BOM_SECTIONS: tuple[tuple[str, Decimal, Decimal, Decimal], ...] = (
    ("1. Fluidics & Bottle Docks", d("105.29"), d("80.54"), d("53.11")),
    ("2. Compute, Cameras & Optics", d("210.00"), d("185.49"), d("157.75")),
    ("3. Custom PCBAs (2 JLCPCB Orders)", d("91.50"), d("49.50"), d("28.50")),
    ("4. Scale Tray, Pogo & UI Controls", d("40.50"), d("33.98"), d("18.21")),
    ("5. Display & Class-II Power", d("54.77"), d("47.41"), d("37.87")),
    ("6. Printed Parts, Metals, Cast Silicone & Fasteners", d("105.47"), d("82.54"), d("58.62")),
    ("7. Packaging, Quick-Start Print & Consumables", d("27.91"), d("16.00"), d("9.30")),
)

BOM_EXPECTED = {
    10: d("635.44"),
    50: d("495.46"),
    500: d("363.36"),
}

# Immediate zero-compromise cost-down levers (bom.md §Executive Summary item 3):
#   - Adafruit 4541 5 kg load cell (1528-4541-ND, 75 mm, 5 mm CAD boss shift):
#       Q10: $4.24 vs $17.10 (-$12.86); Q50: $3.95 vs $15.20 (-$11.25); Q500: $0.00 (already $5.50 OEM)
#   - Single combined JLCPCB checkout (Orders 1 & 2 bundled):
#       Q10: -$4.00; Q50/Q500: already amortized
COST_DOWN_LEVERS = {
    "adafruit_4541": {10: d("-12.86"), 50: d("-11.25"), 500: d("0.00")},
    "jlcpcb_single_cart": {10: d("-4.00"), 50: d("0.00"), 500: d("0.00")},
}

# ---------------------------------------------------------------------------
# 2. Production & Labor Inputs (companion/hardware/labor-and-machine-time.md)
# ---------------------------------------------------------------------------

PRINTER_HOURS_PER_UNIT = d("53.4")
PRINTER_COUNT_BASE = 2
PRINTER_COUNT_SCALE = 3
SHOP_DUTY_FACTOR = d("0.65")
HOURS_PER_YEAR = d("8760")

LABOR_BY_QTY = {
    10: {"minutes": 210, "rate_per_hr": d("100.00")},
    50: {"minutes": 180, "rate_per_hr": d("100.00")},
    500: {"minutes": 130, "rate_per_hr": d("45.00")},
}

# ---------------------------------------------------------------------------
# 3. Hardware Tier Specifications (ARCHITECTURE.md §0 & §6.3, bom.md)
# ---------------------------------------------------------------------------


@dataclass(frozen=True)
class HardwareTier:
    code: str
    name: str
    serial_range: str
    qty_tier: int
    retail_price: Decimal
    bundled_magic_months: int
    outbound_ship_doa: Decimal
    return_reserve_7pct: Decimal
    bundled_magic_allowance_per_mo: Decimal = d("7.50")


HARDWARE_TIERS: tuple[HardwareTier, ...] = (
    HardwareTier(
        code="ring1",
        name="Ring 1 Beta",
        serial_range="C001-C010",
        qty_tier=10,
        retail_price=d("699.00"),
        bundled_magic_months=3,
        outbound_ship_doa=d("49.00"),
        return_reserve_7pct=d("25.00"),
    ),
    HardwareTier(
        code="founder",
        name="Founder Edition",
        serial_range="C011-C060",
        qty_tier=50,
        retail_price=d("949.00"),
        bundled_magic_months=3,
        outbound_ship_doa=d("45.00"),
        return_reserve_7pct=d("25.00"),
    ),
    HardwareTier(
        code="early_std",
        name="Early Standard",
        serial_range="C061-C200",
        qty_tier=50,
        retail_price=d("749.00"),
        bundled_magic_months=1,
        outbound_ship_doa=d("45.00"),
        return_reserve_7pct=d("25.00"),
    ),
    HardwareTier(
        code="scale_std",
        name="Scale Standard",
        serial_range="C201+",
        qty_tier=500,
        retail_price=d("699.00"),
        bundled_magic_months=1,
        outbound_ship_doa=d("37.00"),
        return_reserve_7pct=d("14.00"),
    ),
)

RING1_ALT_749 = HardwareTier(
    code="ring1_749",
    name="Ring 1 Beta ($749 Alt)",
    serial_range="C001-C010",
    qty_tier=10,
    retail_price=d("749.00"),
    bundled_magic_months=3,
    outbound_ship_doa=d("49.00"),
    return_reserve_7pct=d("25.00"),
)

# Stripe Standard Card Checkout for Hardware (2.9% + $0.30)
STRIPE_HW_RATE = d("0.029")
STRIPE_HW_FIXED = d("0.30")

# ---------------------------------------------------------------------------
# 4. Subscription & Live Inference Regimes (benchmark_report.md, ARCHITECTURE.md §6.3)
# ---------------------------------------------------------------------------

MAGIC_MONTHLY_PRICE = d("15.00")
MAGIC_ANNUAL_PRICE = d("150.00")

# Stripe Billing recurring web checkout (2.9% card + 0.7% Stripe Billing = 3.6% + $0.30)
STRIPE_SUB_RATE = d("0.036")
STRIPE_SUB_FIXED = d("0.30")
APPLE_SBP_RATE = d("0.15")

# Non-AI recurring cost stack per active subscriber-month (ARCHITECTURE.md §6.3)
INFRA_FIXED_PER_MO = d("0.35")        # 0 B ZDR Render relay / telemetry / push
INFRA_PER_POUR = d("0.0005")          # Telemetry + bandwidth per pour
SUPPORT_PER_MO = d("1.00")            # Remote diagnostics, tuning, support emails
WARRANTY_3YR_RESERVE_PER_MO = d("1.40")  # Actuarial reserve for 3-Year Full Replacement Coverage

# Actuarial breakdown backing $1.40/mo (Years 1-3 active subscriber swap pool):
# 5.25% annualized swap incidence across Years 1-3 (4% Yr1, 5.25% Yr2, 6.5% Yr3)
# x $320.00 labor-inclusive refurb/swap cash cost = $16.80/yr = $1.40/mo.
WARRANTY_3YR_ANNUAL_SWAP_RATE = d("0.0525")
WARRANTY_SWAP_UNIT_COST = d("320.00")
WARRANTY_YRS4_10_FLAT_FEE = d("129.00")
WARRANTY_NON_SUB_SWAP_FEE = d("149.00")
REJECTED_10YR_SWAP_RATE = d("0.12")   # 12%/yr brushed-motor wearout wave (r2 red-team)


@dataclass(frozen=True)
class InferenceRegime:
    key: str
    label: str
    cost_per_pour: Decimal
    source_note: str


INFERENCE_REGIMES: tuple[InferenceRegime, ...] = (
    InferenceRegime(
        key="live_gemini_2026",
        label="Live Measured Gemini 2026",
        cost_per_pour=d("0.00312"),
        source_note="60 live runs (Dec 12 2026): gemini-3.5-flash-lite + gemini-3.1-flash-lite, 35% esc, 0.0% FPR (0/21)",
    ),
    InferenceRegime(
        key="live_openai_2026",
        label="Live Measured OpenAI 2026/27",
        cost_per_pour=d("0.01402"),
        source_note="20 live runs (Dec 12 2026): gpt-5.4-mini + gpt-5.4, 45% esc, 0.0% FPR (0/7); 2027-proj rate ($0.00991 @ 2026 pub)",
    ),
    InferenceRegime(
        key="budget_2027",
        label="Conservative 2027 Budget",
        cost_per_pour=d("0.01850"),
        source_note="ARCHITECTURE.md §6.3 locked planning baseline (2-cam HDR streaming mix)",
    ),
    InferenceRegime(
        key="frontier_stress",
        label="Frontier Stress",
        cost_per_pour=d("0.03000"),
        source_note="Worst-case 100% frontier video pricing stress test",
    ),
)

LIVE_OPENAI_2026_PUBLISHED = InferenceRegime(
    key="live_openai_2026_pub",
    label="Live Measured OpenAI (2026 Pub)",
    cost_per_pour=d("0.00991"),
    source_note="20 live runs @ Dec 2026 published OpenAI API rates",
)

MATURE_2028_REF = InferenceRegime(
    key="mature_2028",
    label="2028 Mature Optimization (Ref)",
    cost_per_pour=d("0.00850"),
    source_note="ARCHITECTURE.md §6.3 2028 reference row",
)

POUR_TIERS: tuple[int, ...] = (100, 180, 300, 400)
BASELINE_POURS = 180

# ---------------------------------------------------------------------------
# 5. Household vs. Cans Comparison Inputs (target-market.md, ARCHITECTURE.md §6.3)
# ---------------------------------------------------------------------------

CAN_PRICE = d("0.70")                         # Target 12-pk $8.39 (~$0.70/can)
CONCENTRATE_BOTTLE_PRICE = d("7.99")          # 440 mL PepsiCo SodaStream bottle
CONCENTRATE_SERVINGS_PER_BOTTLE = d("24")     # ~24 x 12 oz servings ($0.3329/serving)
CO2_COST_AT_180_POURS = d("5.20")             # ~$25 / 5 lb refill amortized across ~865 pours

TURNKEY_LILLIUM_PRICE = d("1129.00")
TURNKEY_CO2_TANK_PRICE = d("120.00")


# ---------------------------------------------------------------------------
# Core Computation Functions
# ---------------------------------------------------------------------------


def compute_bom_totals() -> dict[int, Decimal]:
    return {
        10: sum((s[1] for s in BOM_SECTIONS), d("0.00")),
        50: sum((s[2] for s in BOM_SECTIONS), d("0.00")),
        500: sum((s[3] for s in BOM_SECTIONS), d("0.00")),
    }


def compute_costdown_bom(base_bom: dict[int, Decimal]) -> dict[int, Decimal]:
    out: dict[int, Decimal] = {}
    for qty, base in base_bom.items():
        delta = sum((lever[qty] for lever in COST_DOWN_LEVERS.values()), d("0.00"))
        out[qty] = r2(base + delta)
    return out


def compute_labor_cost(qty_tier: int) -> Decimal:
    spec = LABOR_BY_QTY[qty_tier]
    return r2(Decimal(spec["minutes"]) / Decimal("60") * spec["rate_per_hr"])


def compute_hardware_row(tier: HardwareTier, bom_cost: Decimal) -> dict[str, Decimal | int | str]:
    stripe_fee = r2(tier.retail_price * STRIPE_HW_RATE + STRIPE_HW_FIXED)
    bundled_magic = r2(Decimal(tier.bundled_magic_months) * tier.bundled_magic_allowance_per_mo)
    non_bom_cash = r2(tier.outbound_ship_doa + tier.return_reserve_7pct + stripe_fee + bundled_magic)
    cash_cogs = r2(bom_cost + non_bom_cash)
    cash_profit = r2(tier.retail_price - cash_cogs)
    cash_margin_pct = r1(cash_profit / tier.retail_price * d("100"))

    labor = compute_labor_cost(tier.qty_tier)
    full_cogs = r2(cash_cogs + labor)
    full_profit = r2(tier.retail_price - full_cogs)
    full_margin_pct = r1(full_profit / tier.retail_price * d("100"))

    return {
        "code": tier.code,
        "name": tier.name,
        "serial_range": tier.serial_range,
        "qty_tier": tier.qty_tier,
        "retail": tier.retail_price,
        "bom": bom_cost,
        "ship_doa": tier.outbound_ship_doa,
        "return_res": tier.return_reserve_7pct,
        "stripe_fee": stripe_fee,
        "bundled_magic": bundled_magic,
        "bundled_months": tier.bundled_magic_months,
        "non_bom_cash": non_bom_cash,
        "cash_cogs": cash_cogs,
        "cash_profit": cash_profit,
        "cash_margin_pct": cash_margin_pct,
        "labor": labor,
        "full_cogs": full_cogs,
        "full_profit": full_profit,
        "full_margin_pct": full_margin_pct,
    }


def compute_subscription_cell(
    *,
    is_annual: bool,
    rail: str,
    ai_per_pour: Decimal,
    pours_mo: int,
) -> dict[str, Decimal]:
    if is_annual:
        rev_mo = r2(MAGIC_ANNUAL_PRICE / d("12"))
        if rail == "stripe":
            fee_mo = r2((MAGIC_ANNUAL_PRICE * STRIPE_SUB_RATE + STRIPE_SUB_FIXED) / d("12"))
        elif rail == "apple_sbp":
            fee_mo = r2((MAGIC_ANNUAL_PRICE * APPLE_SBP_RATE) / d("12"))
        else:
            raise ValueError(f"Unknown payment rail: {rail}")
    else:
        rev_mo = MAGIC_MONTHLY_PRICE
        if rail == "stripe":
            fee_mo = r2(MAGIC_MONTHLY_PRICE * STRIPE_SUB_RATE + STRIPE_SUB_FIXED)
        elif rail == "apple_sbp":
            fee_mo = r2(MAGIC_MONTHLY_PRICE * APPLE_SBP_RATE)
        else:
            raise ValueError(f"Unknown payment rail: {rail}")

    infra_mo = r2(INFRA_FIXED_PER_MO + INFRA_PER_POUR * Decimal(pours_mo))
    support_mo = SUPPORT_PER_MO
    warranty_mo = WARRANTY_3YR_RESERVE_PER_MO
    ai_mo = r2(ai_per_pour * Decimal(pours_mo))
    total_cost_mo = r2(fee_mo + infra_mo + support_mo + warranty_mo + ai_mo)
    net_mo = r2(rev_mo - total_cost_mo)
    gm_pct = r1(net_mo / rev_mo * d("100"))

    return {
        "rev_mo": rev_mo,
        "fee_mo": fee_mo,
        "infra_mo": infra_mo,
        "support_mo": support_mo,
        "warranty_mo": warranty_mo,
        "ai_mo": ai_mo,
        "non_stripe_cost_mo": r2(infra_mo + support_mo + warranty_mo + ai_mo),
        "total_cost_mo": total_cost_mo,
        "net_mo": net_mo,
        "gm_pct": gm_pct,
    }


def compute_payback_month(initial_profit: Decimal, bundled_months: int, monthly_sub_net: Decimal) -> str:
    """Return customer lifecycle month when cumulative profit turns >= $0.00.

    Day 0 = immediate hardware profit >= $0. Otherwise, paid billing begins in
    Month (bundled_months + 1), so payback occurs at bundled_months + ceil(deficit / net).
    """
    if initial_profit >= d("0.00"):
        return "Day 0"
    if monthly_sub_net <= d("0.00"):
        return "Never"
    deficit = -initial_profit
    paid_months_needed = math.ceil(float(deficit / monthly_sub_net))
    return f"Month {bundled_months + paid_months_needed}"


def compute_household_savings(daily_drinks: int, pours_mo: int) -> dict[str, Decimal | int]:
    cans_mo = r2(CAN_PRICE * Decimal(pours_mo))
    cans_yr = r2(cans_mo * d("12"))
    conc_mo = r2(CONCENTRATE_BOTTLE_PRICE / CONCENTRATE_SERVINGS_PER_BOTTLE * Decimal(pours_mo))
    co2_mo = r2(CO2_COST_AT_180_POURS * Decimal(pours_mo) / d("180"))

    comp_monthly_mo = r2(conc_mo + co2_mo + MAGIC_MONTHLY_PRICE)
    save_monthly_mo = r2(cans_mo - comp_monthly_mo)
    save_monthly_yr = r2(save_monthly_mo * d("12"))

    magic_annual_equiv = r2(MAGIC_ANNUAL_PRICE / d("12"))
    comp_annual_mo = r2(conc_mo + co2_mo + magic_annual_equiv)
    save_annual_mo = r2(cans_mo - comp_annual_mo)
    save_annual_yr = r2(save_annual_mo * d("12"))

    comp_offline_mo = r2(conc_mo + co2_mo)
    save_offline_mo = r2(cans_mo - comp_offline_mo)
    save_offline_yr = r2(save_offline_mo * d("12"))

    return {
        "daily": daily_drinks,
        "pours_mo": pours_mo,
        "cans_mo": cans_mo,
        "cans_yr": cans_yr,
        "conc_mo": conc_mo,
        "co2_mo": co2_mo,
        "comp_monthly_mo": comp_monthly_mo,
        "save_monthly_mo": save_monthly_mo,
        "save_monthly_yr": save_monthly_yr,
        "comp_annual_mo": comp_annual_mo,
        "save_annual_mo": save_annual_mo,
        "save_annual_yr": save_annual_yr,
        "comp_offline_mo": comp_offline_mo,
        "save_offline_mo": save_offline_mo,
        "save_offline_yr": save_offline_yr,
    }


def compute_3yr_ltv_net(
    hw_full_profit: Decimal,
    bundled_months: int,
    monthly_sub_net: Decimal,
) -> Decimal:
    """Conservative 36-month net contribution assuming 95% Yr1 / 85% Yr2 / 75% Yr3 retention."""
    yr1_paid = Decimal(12 - bundled_months) * d("0.95")
    yr2_paid = d("12") * d("0.85")
    yr3_paid = d("12") * d("0.75")
    expected_paid_months = yr1_paid + yr2_paid + yr3_paid
    return r2(hw_full_profit + expected_paid_months * monthly_sub_net)


# ---------------------------------------------------------------------------
# Strict Reconciliation Assertions
# ---------------------------------------------------------------------------


def run_assertions(base_bom: dict[int, Decimal], costdown_bom: dict[int, Decimal]) -> None:
    # 1. Exact BOM reconciliation against bom.md
    for qty, expected in BOM_EXPECTED.items():
        assert base_bom[qty] == expected, f"BOM Q{qty} mismatch: {base_bom[qty]} != {expected}"

    assert costdown_bom[10] == d("618.58"), f"Cost-down Q10 mismatch: {costdown_bom[10]}"
    assert costdown_bom[50] == d("484.21"), f"Cost-down Q50 mismatch: {costdown_bom[50]}"
    assert costdown_bom[500] == d("363.36"), f"Cost-down Q500 mismatch: {costdown_bom[500]}"

    # 2. Exact Labor reconciliation against labor-and-machine-time.md
    assert compute_labor_cost(10) == d("350.00")
    assert compute_labor_cost(50) == d("300.00")
    assert compute_labor_cost(500) == d("97.50")

    # 3. Exact Hardware COGS / Profit reconciliation against ARCHITECTURE.md §6.3 & bom.md
    hw_expected = {
        "ring1": (d("117.07"), d("752.51"), d("-53.51"), d("1102.51"), d("-403.51")),
        "founder": (d("120.32"), d("615.78"), d("333.22"), d("915.78"), d("33.22")),
        "early_std": (d("99.52"), d("594.98"), d("154.02"), d("894.98"), d("-145.98")),
        "scale_std": (d("79.07"), d("442.43"), d("256.57"), d("539.93"), d("159.07")),
    }
    for tier in HARDWARE_TIERS:
        row = compute_hardware_row(tier, base_bom[tier.qty_tier])
        exp_nonbom, exp_ccogs, exp_cprof, exp_fcogs, exp_fprof = hw_expected[tier.code]
        assert row["non_bom_cash"] == exp_nonbom, f"{tier.code} non_bom: {row['non_bom_cash']} != {exp_nonbom}"
        assert row["cash_cogs"] == exp_ccogs, f"{tier.code} cash_cogs: {row['cash_cogs']} != {exp_ccogs}"
        assert row["cash_profit"] == exp_cprof, f"{tier.code} cash_profit: {row['cash_profit']} != {exp_cprof}"
        assert row["full_cogs"] == exp_fcogs, f"{tier.code} full_cogs: {row['full_cogs']} != {exp_fcogs}"
        assert row["full_profit"] == exp_fprof, f"{tier.code} full_profit: {row['full_profit']} != {exp_fprof}"

    # Verify Ring 1 cost-down lever exact numbers from bom.md
    r1_cd_699 = compute_hardware_row(HARDWARE_TIERS[0], costdown_bom[10])
    assert r1_cd_699["cash_profit"] == d("-36.65"), f"Ring1 CD @ $699: {r1_cd_699['cash_profit']}"
    r1_cd_749 = compute_hardware_row(RING1_ALT_749, costdown_bom[10])
    # Note: $749 adds $50 revenue and $1.45 incremental Stripe fee -> -$36.65 + $50.00 - $1.45 = +$11.90
    assert r1_cd_749["cash_profit"] == d("11.90"), f"Ring1 CD @ $749: {r1_cd_749['cash_profit']}"

    # 4. Exact Subscription reconciliation against ARCHITECTURE.md §6.3 & benchmark_report.md
    # 2027 Budget ($0.0185/p) Stripe $15/mo
    expected_2027_stripe = {
        100: (d("9.51"), d("63.4")),
        180: (d("7.99"), d("53.3")),
        300: (d("5.71"), d("38.1")),
        400: (d("3.81"), d("25.4")),
    }
    for p, (exp_net, exp_gm) in expected_2027_stripe.items():
        c = compute_subscription_cell(is_annual=False, rail="stripe", ai_per_pour=d("0.01850"), pours_mo=p)
        assert c["net_mo"] == exp_net and c["gm_pct"] == exp_gm, f"2027 {p}p mismatch: {c}"

    # Frontier Stress ($0.0300/p) Stripe $15/mo
    expected_stress = {
        100: (d("8.36"), d("55.7")),
        180: (d("5.92"), d("39.5")),
        300: (d("2.26"), d("15.1")),
        400: (d("-0.79"), d("-5.3")),
    }
    for p, (exp_net, exp_gm) in expected_stress.items():
        c = compute_subscription_cell(is_annual=False, rail="stripe", ai_per_pour=d("0.03000"), pours_mo=p)
        assert c["net_mo"] == exp_net and c["gm_pct"] == exp_gm, f"Stress {p}p mismatch: {c}"

    # Apple SBP 15% IAP on 2027 Budget ($0.0185/p)
    expected_apple = {
        100: (d("8.10"), d("54.0")),
        180: (d("6.58"), d("43.9")),
        300: (d("4.30"), d("28.7")),
        400: (d("2.40"), d("16.0")),
    }
    for p, (exp_net, exp_gm) in expected_apple.items():
        c = compute_subscription_cell(is_annual=False, rail="apple_sbp", ai_per_pour=d("0.01850"), pours_mo=p)
        assert c["net_mo"] == exp_net and c["gm_pct"] == exp_gm, f"Apple {p}p mismatch: {c}"

    # Live Measured Gemini ($0.00312/p) & OpenAI ($0.01402/p) @ 180p/mo
    c_gem = compute_subscription_cell(is_annual=False, rail="stripe", ai_per_pour=d("0.00312"), pours_mo=180)
    assert c_gem["ai_mo"] == d("0.56") and c_gem["net_mo"] == d("10.76") and c_gem["gm_pct"] == d("71.7")

    c_oai = compute_subscription_cell(is_annual=False, rail="stripe", ai_per_pour=d("0.01402"), pours_mo=180)
    assert c_oai["ai_mo"] == d("2.52") and c_oai["net_mo"] == d("8.80") and c_oai["gm_pct"] == d("58.7")

    # 5. Actuarial 3-Year Replacement Coverage check
    actuarial_mo = r2(WARRANTY_3YR_ANNUAL_SWAP_RATE * WARRANTY_SWAP_UNIT_COST / d("12"))
    assert actuarial_mo == WARRANTY_3YR_RESERVE_PER_MO == d("1.40")
    rejected_10yr_mo = r2(REJECTED_10YR_SWAP_RATE * WARRANTY_SWAP_UNIT_COST / d("12"))
    assert rejected_10yr_mo == d("3.20")

    # 6. Household savings reconciliation against ARCHITECTURE.md §6.3
    hh_3 = compute_household_savings(3, 90)
    hh_6 = compute_household_savings(6, 180)
    assert hh_3["save_monthly_mo"] == d("15.44") and hh_3["save_monthly_yr"] == d("185.28")
    assert hh_6["save_monthly_mo"] == d("45.87") and hh_6["save_monthly_yr"] == d("550.44")


# ---------------------------------------------------------------------------
# Formatted Audit Output
# ---------------------------------------------------------------------------


def print_banner(title: str) -> None:
    print()
    print("=" * 108)
    print(title)
    print("=" * 108)


def print_table(headers: Sequence[str], rows: Sequence[Sequence[str]], right_align: set[int]) -> None:
    widths = [len(h) for h in headers]
    for row in rows:
        for idx, cell in enumerate(row):
            widths[idx] = max(widths[idx], len(cell))

    def fmt_row(r: Sequence[str]) -> str:
        parts = []
        for idx, cell in enumerate(r):
            parts.append(cell.rjust(widths[idx]) if idx in right_align else cell.ljust(widths[idx]))
        return " | ".join(parts)

    print(fmt_row(headers))
    print("-+-".join("-" * w for w in widths))
    for row in rows:
        print(fmt_row(row))


def main() -> int:
    base_bom = compute_bom_totals()
    costdown_bom = compute_costdown_bom(base_bom)
    run_assertions(base_bom, costdown_bom)

    print("HOME SODA MACHINE COMPANION — EXECUTABLE UNIT ECONOMICS & RECONCILIATION AUDIT")
    print("Verification Date: 2026-12-12 | Precision: $0.01 (Decimal ROUND_HALF_UP) | All Assertions: PASS")

    # Table 1: BOM Reconciliation & Cost-Down Lever
    print_banner("1. DELIVERED BOM RECONCILIATION (bom.md Live Dec 2026) & IMMEDIATE COST-DOWN LEVER")
    bom_rows = [
        [name, money(q10), money(q50), money(q500)]
        for name, q10, q50, q500 in BOM_SECTIONS
    ]
    bom_rows.append(["LIVE VERIFIED DELIVERED BOM", money(base_bom[10]), money(base_bom[50]), money(base_bom[500])])
    bom_rows.append([
        "  Lever A: Adafruit 4541 Load Cell (5 mm boss shift)",
        money(COST_DOWN_LEVERS["adafruit_4541"][10], signed=True),
        money(COST_DOWN_LEVERS["adafruit_4541"][50], signed=True),
        money(COST_DOWN_LEVERS["adafruit_4541"][500], signed=True),
    ])
    bom_rows.append([
        "  Lever B: Combined Single-Cart JLCPCB Checkout",
        money(COST_DOWN_LEVERS["jlcpcb_single_cart"][10], signed=True),
        money(COST_DOWN_LEVERS["jlcpcb_single_cart"][50], signed=True),
        money(COST_DOWN_LEVERS["jlcpcb_single_cart"][500], signed=True),
    ])
    bom_rows.append([
        "COST-DOWN DELIVERED BOM (Immediate Levers Applied)",
        money(costdown_bom[10]),
        money(costdown_bom[50]),
        money(costdown_bom[500]),
    ])
    print_table(
        ["BOM Section / Cost-Down Lever", "Qty 10 (Ring 1)", "Qty 50 (FE/Early)", "Qty 500 (Scale)"],
        bom_rows,
        {1, 2, 3},
    )

    # Table 2: Shop Capacity & Attended Labor
    print_banner("2. SOLO-SHOP MACHINE CAPACITY & ATTENDED LABOR (labor-and-machine-time.md)")
    wall_2 = r1(PRINTER_HOURS_PER_UNIT / Decimal(PRINTER_COUNT_BASE))
    cap_2_100 = int((HOURS_PER_YEAR / (PRINTER_HOURS_PER_UNIT / Decimal(PRINTER_COUNT_BASE))).to_integral_value(rounding=ROUND_HALF_UP))
    cap_2_65 = int((HOURS_PER_YEAR / (PRINTER_HOURS_PER_UNIT / Decimal(PRINTER_COUNT_BASE)) * SHOP_DUTY_FACTOR).to_integral_value(rounding=ROUND_HALF_UP))
    cap_3_65 = int((HOURS_PER_YEAR / (PRINTER_HOURS_PER_UNIT / Decimal(PRINTER_COUNT_SCALE)) * SHOP_DUTY_FACTOR).to_integral_value(rounding=ROUND_HALF_UP))
    cap_rows = [
        ["H2C Printer-Hours / Unit (1,690 g total filament)", f"{PRINTER_HOURS_PER_UNIT} h", f"{PRINTER_HOURS_PER_UNIT} h", f"{PRINTER_HOURS_PER_UNIT} h"],
        ["Wall-Clock Print Time (2x H2C Steady-State)", f"{wall_2} h", f"{wall_2} h", f"{wall_2} h"],
        ["Annual Ceiling: 2x H2C @ 65% Duty (100% Duty)", f"{cap_2_65}/yr ({cap_2_100})", f"{cap_2_65}/yr ({cap_2_100})", f"{cap_2_65}/yr ({cap_2_100})"],
        ["Annual Ceiling: 3x H2C @ 65% Duty", f"{cap_3_65}/yr", f"{cap_3_65}/yr", f"{cap_3_65}/yr"],
        [
            "Attended Shop Labor (Minutes / Rate / Cost)",
            f"{LABOR_BY_QTY[10]['minutes']}m @ {money(LABOR_BY_QTY[10]['rate_per_hr'])}/h = {money(compute_labor_cost(10))}",
            f"{LABOR_BY_QTY[50]['minutes']}m @ {money(LABOR_BY_QTY[50]['rate_per_hr'])}/h = {money(compute_labor_cost(50))}",
            f"{LABOR_BY_QTY[500]['minutes']}m @ {money(LABOR_BY_QTY[500]['rate_per_hr'])}/h = {money(compute_labor_cost(500))}",
        ],
    ]
    print_table(["Production Metric", "Qty 10", "Qty 50", "Qty 500"], cap_rows, {1, 2, 3})

    # Precompute 180p/mo monthly nets across all 4 regimes for payback calculations
    net_180 = {
        r.key: compute_subscription_cell(is_annual=False, rail="stripe", ai_per_pour=r.cost_per_pour, pours_mo=BASELINE_POURS)["net_mo"]
        for r in INFERENCE_REGIMES
    }

    # Table 3: Hardware Unit Economics — Live Verified BOM + Payback Months
    print_banner("3. HARDWARE UNIT ECONOMICS — LIVE VERIFIED BOM ($635.44 / $495.46 / $363.36)")
    hw_rows_live = []
    hw_detail_rows = []
    for tier in HARDWARE_TIERS:
        row = compute_hardware_row(tier, base_bom[tier.qty_tier])
        hw_rows_live.append([
            f"{row['name']} ({row['serial_range']}, Q{row['qty_tier']})",
            money(row["retail"]),
            money(row["bom"]),
            money(row["non_bom_cash"]),
            money(row["cash_cogs"]),
            f"{money(row['cash_profit'], signed=True)} ({pct(row['cash_margin_pct'], signed=True)})",
            money(row["labor"]),
            money(row["full_cogs"]),
            f"{money(row['full_profit'], signed=True)} ({pct(row['full_margin_pct'], signed=True)})",
        ])
        hw_detail_rows.append([
            f"{row['name']} ({row['serial_range']})",
            money(row["ship_doa"]),
            money(row["return_res"]),
            money(row["stripe_fee"]),
            f"{money(row['bundled_magic'])} ({row['bundled_months']}m)",
            money(row["non_bom_cash"]),
            compute_payback_month(row["cash_profit"], row["bundled_months"], net_180["live_gemini_2026"]),
            compute_payback_month(row["full_profit"], row["bundled_months"], net_180["live_gemini_2026"]),
            compute_payback_month(row["full_profit"], row["bundled_months"], net_180["live_openai_2026"]),
            compute_payback_month(row["full_profit"], row["bundled_months"], net_180["budget_2027"]),
        ])
    print_table(
        ["Tier", "Retail", "BOM", "Non-BOM", "Cash COGS", "Cash Margin", "Labor", "Full COGS", "Full Profit"],
        hw_rows_live,
        {1, 2, 3, 4, 5, 6, 7, 8},
    )
    print()
    print("Non-BOM Cash Breakdown & Payback Month (180 pours/mo Magic @ $15/mo Stripe, incl. bundled months):")
    print_table(
        ["Tier", "Ship/DOA", "7% Ret.", "Stripe HW", "Bundled Magic", "Non-BOM Sum", "Cash PB (Gem)", "Full PB (Gem)", "Full PB (OAI)", "Full PB (2027)"],
        hw_detail_rows,
        {1, 2, 3, 4, 5, 6, 7, 8, 9},
    )

    # Table 4: Hardware Sensitivity with Immediate Cost-Down Lever (-$16.86 Q10 / -$11.25 Q50)
    print_banner("4. HARDWARE SENSITIVITY — IMMEDIATE COST-DOWN LEVER (Adafruit 4541 + Single-Cart JLCPCB)")
    cd_tiers = (HARDWARE_TIERS[0], RING1_ALT_749, HARDWARE_TIERS[1], HARDWARE_TIERS[2], HARDWARE_TIERS[3])
    cd_rows = []
    for tier in cd_tiers:
        row = compute_hardware_row(tier, costdown_bom[tier.qty_tier])
        cd_rows.append([
            f"{row['name']} (Q{row['qty_tier']})",
            money(row["retail"]),
            money(row["bom"]),
            money(row["cash_cogs"]),
            f"{money(row['cash_profit'], signed=True)} ({pct(row['cash_margin_pct'], signed=True)})",
            money(row["full_cogs"]),
            f"{money(row['full_profit'], signed=True)} ({pct(row['full_margin_pct'], signed=True)})",
            compute_payback_month(row["full_profit"], row["bundled_months"], net_180["live_gemini_2026"]),
            compute_payback_month(row["full_profit"], row["bundled_months"], net_180["budget_2027"]),
        ])
    print_table(
        ["Tier (Cost-Down BOM)", "Retail", "CD BOM", "Cash COGS", "Cash Margin", "Full COGS", "Full Profit", "Full PB (Gem)", "Full PB (2027)"],
        cd_rows,
        {1, 2, 3, 4, 5, 6, 7, 8},
    )

    # Table 5: Monthly Magic ($15/mo) Stripe Web Checkout Across All 4 Regimes + Ref Rows
    print_banner("5. MAGIC SUBSCRIPTION — $15.00/MO STRIPE WEB CHECKOUT (3.6%+$0.30 = $0.84, 0 B ZDR, $1.40 3-Yr Cov)")
    sub_regimes_all = (*INFERENCE_REGIMES, LIVE_OPENAI_2026_PUBLISHED, MATURE_2028_REF)
    rows_m15 = []
    for reg in sub_regimes_all:
        cells = [compute_subscription_cell(is_annual=False, rail="stripe", ai_per_pour=reg.cost_per_pour, pours_mo=p) for p in POUR_TIERS]
        rows_m15.append([
            f"{reg.label} (${reg.cost_per_pour:.5f}/p)",
            money(cells[1]["ai_mo"]),
            f"{money(cells[0]['net_mo'], signed=True)} ({pct(cells[0]['gm_pct'])})",
            f"{money(cells[1]['net_mo'], signed=True)} ({pct(cells[1]['gm_pct'])})",
            f"{money(cells[2]['net_mo'], signed=True)} ({pct(cells[2]['gm_pct'])})",
            f"{money(cells[3]['net_mo'], signed=True)} ({pct(cells[3]['gm_pct'])})",
        ])
    print_table(
        ["Inference Regime", "AI @ 180p", "100 pours/mo", "180 pours/mo (Base)", "300 pours/mo", "400 pours/mo"],
        rows_m15,
        {1, 2, 3, 4, 5},
    )

    # Cost Stack Detail at 180 pours/mo ($15/mo Stripe)
    print()
    print("Monthly Recurring Cost Stack Breakdown @ 180 pours/mo ($15.00/mo Stripe Web Billing):")
    stack_rows = []
    for reg in INFERENCE_REGIMES:
        c = compute_subscription_cell(is_annual=False, rail="stripe", ai_per_pour=reg.cost_per_pour, pours_mo=180)
        stack_rows.append([
            reg.label,
            money(c["rev_mo"]),
            money(c["fee_mo"]),
            money(c["infra_mo"]),
            money(c["support_mo"]),
            money(c["warranty_mo"]),
            money(c["ai_mo"]),
            money(c["total_cost_mo"]),
            money(c["net_mo"], signed=True),
            pct(c["gm_pct"]),
        ])
    print_table(
        ["Regime", "Rev", "Stripe", "0B Infra", "Support", "3Yr Cov", "AI (180p)", "Total Cost", "Net/Mo", "GM%"],
        stack_rows,
        {1, 2, 3, 4, 5, 6, 7, 8, 9},
    )

    # Table 6: Annual Magic ($150/yr = $12.50/mo) Stripe Web Checkout
    print_banner("6. MAGIC ANNUAL PLAN — $150.00/YR ($12.50/MO EQUIV., STRIPE FEE $0.48/MO)")
    rows_a150 = []
    for reg in INFERENCE_REGIMES:
        cells = [compute_subscription_cell(is_annual=True, rail="stripe", ai_per_pour=reg.cost_per_pour, pours_mo=p) for p in POUR_TIERS]
        rows_a150.append([
            f"{reg.label} (${reg.cost_per_pour:.5f}/p)",
            money(cells[1]["fee_mo"]),
            f"{money(cells[0]['net_mo'], signed=True)} ({pct(cells[0]['gm_pct'])})",
            f"{money(cells[1]['net_mo'], signed=True)} ({pct(cells[1]['gm_pct'])})",
            f"{money(cells[2]['net_mo'], signed=True)} ({pct(cells[2]['gm_pct'])})",
            f"{money(cells[3]['net_mo'], signed=True)} ({pct(cells[3]['gm_pct'])})",
        ])
    print_table(
        ["Inference Regime", "Fee/Mo", "100 pours/mo", "180 pours/mo (Base)", "300 pours/mo", "400 pours/mo"],
        rows_a150,
        {1, 2, 3, 4, 5},
    )

    # Table 7: Apple SBP 15% IAP Sensitivity ($15/mo & $150/yr)
    print_banner("7. PAYMENT RAIL SENSITIVITY — APPLE SMALL BUSINESS PROGRAM 15% IAP ($2.25/MO VS. $0.84 STRIPE)")
    rows_apple = []
    for is_ann, plan_lbl in ((False, "$15/mo Apple 15%"), (True, "$150/yr Apple 15%")):
        for reg in INFERENCE_REGIMES:
            cells = [compute_subscription_cell(is_annual=is_ann, rail="apple_sbp", ai_per_pour=reg.cost_per_pour, pours_mo=p) for p in POUR_TIERS]
            stripe_180 = compute_subscription_cell(is_annual=is_ann, rail="stripe", ai_per_pour=reg.cost_per_pour, pours_mo=180)
            delta_vs_stripe = r2(cells[1]["net_mo"] - stripe_180["net_mo"])
            rows_apple.append([
                f"{plan_lbl} | {reg.label}",
                money(cells[1]["fee_mo"]),
                money(delta_vs_stripe, signed=True),
                f"{money(cells[0]['net_mo'], signed=True)} ({pct(cells[0]['gm_pct'])})",
                f"{money(cells[1]['net_mo'], signed=True)} ({pct(cells[1]['gm_pct'])})",
                f"{money(cells[2]['net_mo'], signed=True)} ({pct(cells[2]['gm_pct'])})",
                f"{money(cells[3]['net_mo'], signed=True)} ({pct(cells[3]['gm_pct'])})",
            ])
    print_table(
        ["Plan & Inference Regime", "IAP Fee", "vs Stripe", "100 pours/mo", "180 pours/mo", "300 pours/mo", "400 pours/mo"],
        rows_apple,
        {1, 2, 3, 4, 5, 6},
    )

    # Table 8: 3-Year Replacement Coverage Actuarial Reserve & Years 4-10 Swap
    print_banner("8. 3-YEAR REPLACEMENT COVERAGE ACTUARIAL RESERVE ($1.40/MO) & YEARS 4-10 FLAT SWAP")
    cov_rows = [
        [
            "Locked Policy: 3-Yr Replacement Coverage (Active Magic)",
            f"{WARRANTY_3YR_ANNUAL_SWAP_RATE * d('100'):.2f}%/yr",
            money(WARRANTY_SWAP_UNIT_COST),
            money(r2(WARRANTY_3YR_ANNUAL_SWAP_RATE * WARRANTY_SWAP_UNIT_COST)),
            money(WARRANTY_3YR_RESERVE_PER_MO),
            "Funded inside $15/mo; Years 4-10 capped at $129 swap",
        ],
        [
            "Rejected R1 Policy: Uncapped 10-Yr Free Swap",
            f"{REJECTED_10YR_SWAP_RATE * d('100'):.2f}%/yr",
            money(WARRANTY_SWAP_UNIT_COST),
            money(r2(REJECTED_10YR_SWAP_RATE * WARRANTY_SWAP_UNIT_COST)),
            money(r2(REJECTED_10YR_SWAP_RATE * WARRANTY_SWAP_UNIT_COST / d("12"))),
            "Eliminated in DD-11 (unbounded Yr 4-10 brushed-motor liability)",
        ],
        [
            "Years 4-10 Active Subscriber Factory Swap",
            "On demand",
            f"{money(WARRANTY_YRS4_10_FLAT_FEE)} fee",
            f"{money(d('145.00'))} refurb COGS*",
            "Self-funding",
            "*Refurbishes chassis/CM4/optics; replaces pumps/silicone/wear parts",
        ],
        [
            "Non-Subscriber (Offline Forever) Hardware Terms",
            "2-yr defect",
            f"{money(WARRANTY_NON_SUB_SWAP_FEE)} Yr 3+ swap",
            "Covered in DOA",
            "$0.00/mo",
            "2-year standard defect warranty + $149 out-of-warranty exchange",
        ],
    ]
    print_table(
        ["Coverage Policy", "Annual Rate", "Unit Basis", "Annual Cost", "Monthly Reserve", "Risk & Operational Note"],
        cov_rows,
        {1, 2, 3, 4},
    )

    # Table 9: Household vs. Cans Economics (3/day & 6/day Drinkers)
    print_banner("9. HOUSEHOLD ECONOMICS VS. CANS ($0.70/CAN TARGET 12-PK, $7.99/24 CONC., $25/5 LB CO2)")
    hh_rows = []
    hh_list = [compute_household_savings(3, 90), compute_household_savings(6, 180)]
    for h in hh_list:
        hh_rows.append([
            f"{h['daily']}/day ({h['pours_mo']}/mo)",
            f"{money(h['cans_mo'])} ({money(h['cans_yr'])}/yr)",
            money(h["conc_mo"]),
            money(h["co2_mo"]),
            money(h["comp_monthly_mo"]),
            f"{money(h['save_monthly_mo'], signed=True)}/mo ({money(h['save_monthly_yr'], signed=True)}/yr)",
            f"{money(h['save_annual_mo'], signed=True)}/mo ({money(h['save_annual_yr'], signed=True)}/yr)",
            f"{money(h['save_offline_mo'], signed=True)}/mo",
        ])
    print_table(
        ["Household Load", "Cans Spend", "Conc.", "CO2", "Total ($15)", "Net Savings ($15/mo)", "Net Savings ($150/yr)", "Offline ($0/mo)"],
        hh_rows,
        {1, 2, 3, 4, 5, 6, 7},
    )

    # Customer Hardware Payback Table (6/day Household @ $45.87/mo or $48.37/mo annual Magic savings)
    print()
    print("Customer Hardware Payback vs. Cans (6/day Household — $45.87/mo w/ $15/mo Magic | $48.37/mo w/ $150/yr):")
    hh6_save_mo = hh_list[1]["save_monthly_mo"]
    hh6_save_ann = hh_list[1]["save_annual_mo"]
    turnkey_scale = r2(TURNKEY_LILLIUM_PRICE + TURNKEY_CO2_TANK_PRICE + d("699.00"))
    turnkey_early = r2(TURNKEY_LILLIUM_PRICE + TURNKEY_CO2_TANK_PRICE + d("749.00"))
    turnkey_fe = r2(TURNKEY_LILLIUM_PRICE + TURNKEY_CO2_TANK_PRICE + d("949.00"))
    cust_pb_rows = []
    for label, upfront in (
        ("Existing Sparkling Tap + Companion Scale Std ($699)", d("699.00")),
        ("Existing Sparkling Tap + Companion Early Std ($749)", d("749.00")),
        ("Existing Sparkling Tap + Companion Founder Ed. ($949)", d("949.00")),
        ("Turnkey Recipe: Lillium ($1,129) + CO2 ($120) + Scale Std ($699)", turnkey_scale),
        ("Turnkey Recipe: Lillium ($1,129) + CO2 ($120) + Early Std ($749)", turnkey_early),
        ("Turnkey Recipe: Lillium ($1,129) + CO2 ($120) + Founder ($949)", turnkey_fe),
    ):
        mo_m15 = r1(upfront / hh6_save_mo)
        yr_m15 = r1(upfront / (hh6_save_mo * d("12")))
        mo_a150 = r1(upfront / hh6_save_ann)
        yr_a150 = r1(upfront / (hh6_save_ann * d("12")))
        cust_pb_rows.append([
            label,
            money(upfront),
            f"{mo_m15} mo ({yr_m15} yr)",
            f"{mo_a150} mo ({yr_a150} yr)",
        ])
    print_table(
        ["Customer Purchase Path", "Upfront", "Payback ($15/mo)", "Payback ($150/yr)"],
        cust_pb_rows,
        {1, 2, 3},
    )

    # Table 10: 3-Year Unit LTV & Solo-Founder Recurring Independence Milestone ($150K/yr)
    print_banner("10. 3-YEAR UNIT LTV (95%/85%/75% RETENTION) & SOLO-FOUNDER $150K/YR RECURRING MILESTONE")
    ltv_rows = []
    for tier in HARDWARE_TIERS:
        hw = compute_hardware_row(tier, base_bom[tier.qty_tier])
        ltv_rows.append([
            f"{tier.name} ({money(tier.retail_price)})",
            money(hw["full_profit"], signed=True),
            money(compute_3yr_ltv_net(hw["full_profit"], tier.bundled_magic_months, net_180["live_gemini_2026"]), signed=True),
            money(compute_3yr_ltv_net(hw["full_profit"], tier.bundled_magic_months, net_180["live_openai_2026"]), signed=True),
            money(compute_3yr_ltv_net(hw["full_profit"], tier.bundled_magic_months, net_180["budget_2027"]), signed=True),
            money(compute_3yr_ltv_net(hw["full_profit"], tier.bundled_magic_months, net_180["frontier_stress"]), signed=True),
        ])
    print_table(
        ["Hardware Tier (Live BOM)", "Day-0 Full Profit", "3-Yr LTV (Gemini)", "3-Yr LTV (OpenAI)", "3-Yr LTV (2027)", "3-Yr LTV (Stress)"],
        ltv_rows,
        {1, 2, 3, 4, 5},
    )

    print()
    print("Active Magic Subscribers Required for $150,000/yr Recurring Gross Profit (180 pours/mo, $15/mo Stripe):")
    indep_rows = []
    target_gp = d("150000.00")
    for reg in INFERENCE_REGIMES:
        net_m = net_180[reg.key]
        net_y = r2(net_m * d("12"))
        subs_needed = math.ceil(float(target_gp / net_y))
        mrr = r2(Decimal(subs_needed) * MAGIC_MONTHLY_PRICE)
        arr = r2(mrr * d("12"))
        indep_rows.append([
            f"{reg.label} (${reg.cost_per_pour:.5f}/p)",
            money(net_m),
            money(net_y),
            f"{subs_needed:,} subs",
            money(mrr),
            money(arr),
        ])
    print_table(
        ["Inference Regime", "Net GP/Sub/Mo", "Net GP/Sub/Yr", "Subs for $150K GP", "MRR", "ARR"],
        indep_rows,
        {1, 2, 3, 4, 5},
    )

    # Machine-readable audit footer
    print_banner("AUDIT VERDICT: EXIT 0 — ALL TABLES RECONCILED TO $0.01 PRECISION")
    return 0


if __name__ == "__main__":
    sys.exit(main())
