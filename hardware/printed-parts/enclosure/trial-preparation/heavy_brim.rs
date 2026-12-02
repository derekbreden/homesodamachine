//! Plate-only segmented heavy snap-off perimeter brim derived from a posed part's Z=0 outer outline.
//!
//! Two attachment modes:
//! 1. `separate_object: true` (clean breakaway): emits the brim as a separate 3MF `<object>` with
//!    `elefant_foot_compensation = 0`, so the part ALWAYS prints its own complete, closed Layer 1
//!    and Layer 2 outer perimeter walls (making 45-degree bottom-skin peeling physically impossible).
//!    Tier 1 (`Z = 0..0.22 mm`) shifts inward by `part_elephant_foot_mm` (default `0.15 mm`) so the
//!    actual Layer 1 extruded beads achieve the exact requested `contact_gap_mm` against the part's
//!    elephant-foot-compensated Layer 1 bead. Upper contact layers (`contact_layers` = 1, 2, or 3)
//!    sit at exact `contact_gap_mm`, and the heavy box-beam collar sits at `collar_gap_mm..width_mm`
//!    up to `collar_height_mm`. Optional `tooth_width_mm`/`tooth_pitch_mm` cut discrete snap teeth
//!    along the contact layers.
//! 2. `separate_object: false` (legacy fused Tier 1): emits a sibling `normal_part` inside the
//!    parent object with `overlap_mm` fused on Layer 1.
//!
//! Optional `exterior_only: true` excludes deep concave pockets (convex hull minus Z=0 footprint
//! whose inscribed radius exceeds `cavity_min_radius_mm`, default `3.0 mm`) so U/C-shaped parts keep
//! their open interior cavities and bed-rooted tree supports completely unobstructed. Optional
//! `exclude_boxes_print_mm` (`[[x0, y0, x1, y1], ...]`) opens explicit bare-bed clearance bays
//! (e.g., for external bed-rooted tree supports).

use anyhow::{Context, Result, bail, ensure};
use clipper2_rust::{EndType, FillRule, JoinType, PathD, PathsD, PointD};
use hsm_kernel::{Plane, Profile, Solid, v2, v3};
use serde::Deserialize;
use serde_json::{Value, json};
use std::collections::HashMap;

const PREC: i32 = 4;
const ARC_TOL: f64 = 0.025;

#[derive(Deserialize)]
struct Spec {
    #[serde(default)]
    separate_object: bool,
    #[serde(default = "d_width")]
    width_mm: f64,
    #[serde(default = "d_overlap")]
    overlap_mm: f64,
    #[serde(default = "d_score_gap")]
    score_gap_mm: f64,
    #[serde(default = "d_collar_gap")]
    collar_gap_mm: f64,
    #[serde(default = "d_tier1")]
    tier1_height_mm: f64,
    #[serde(default = "d_tier2")]
    tier2_height_mm: f64,
    #[serde(default = "d_collar_h")]
    collar_height_mm: f64,
    #[serde(default = "d_slot_w")]
    slot_width_mm: f64,
    #[serde(default = "d_max_seg")]
    max_segment_mm: f64,
    #[serde(default = "d_corner_keep")]
    corner_keep_mm: f64,
    // Separate-object breakaway controls:
    #[serde(default = "d_contact_layers")]
    contact_layers: usize,
    #[serde(default = "d_contact_gap")]
    contact_gap_mm: f64,
    #[serde(default = "d_part_efoot")]
    part_elephant_foot_mm: f64,
    #[serde(default)]
    tooth_width_mm: f64,
    #[serde(default)]
    tooth_pitch_mm: f64,
    // Concave-pocket & external support exclusion controls:
    #[serde(default)]
    exterior_only: bool,
    #[serde(default = "d_cavity_min_r")]
    cavity_min_radius_mm: f64,
    #[serde(default)]
    mouth_overhang_mm: Option<f64>,
    #[serde(default)]
    exclude_boxes_print_mm: Vec<[f64; 4]>,
}

fn d_width() -> f64 { 10.0 }
fn d_overlap() -> f64 { 0.35 }
fn d_score_gap() -> f64 { 0.25 }
fn d_collar_gap() -> f64 { 0.85 }
fn d_tier1() -> f64 { 0.22 }
fn d_tier2() -> f64 { 0.46 }
fn d_collar_h() -> f64 { 3.08 }
fn d_slot_w() -> f64 { 1.4 }
fn d_max_seg() -> f64 { 54.0 }
fn d_corner_keep() -> f64 { 24.0 }
fn d_contact_layers() -> usize { 2 }
fn d_contact_gap() -> f64 { 0.0 }
fn d_part_efoot() -> f64 { 0.15 }
fn d_cavity_min_r() -> f64 { 3.0 }

pub struct BuiltBrim {
    pub solid: Solid,
    pub separate_object: bool,
    pub settings: Vec<(String, String)>,
    pub summary: Value,
}

fn to_path(pts: &[[f64; 2]]) -> PathD {
    pts.iter().map(|&[x, y]| PointD::new(x, y)).collect()
}

fn from_path(path: &PathD) -> Vec<[f64; 2]> {
    let mut out: Vec<[f64; 2]> = Vec::with_capacity(path.len());
    for p in path {
        push_dedup(&mut out, [p.x, p.y]);
    }
    if out.len() >= 2 && (out[0][0] - out.last().unwrap()[0]).hypot(out[0][1] - out.last().unwrap()[1]) < 1e-4 {
        out.pop();
    }
    out
}

fn c_union(a: &PathsD, b: &PathsD) -> PathsD {
    if a.is_empty() { return b.clone(); }
    if b.is_empty() { return a.clone(); }
    clipper2_rust::union_d(a, b, FillRule::NonZero, PREC)
}

fn c_diff(a: &PathsD, b: &PathsD) -> PathsD {
    if a.is_empty() || b.is_empty() { return a.clone(); }
    clipper2_rust::difference_d(a, b, FillRule::NonZero, PREC)
}

fn c_inflate(a: &PathsD, delta: f64) -> PathsD {
    if a.is_empty() { return Vec::new(); }
    if delta.abs() < 1e-6 { return a.clone(); }
    clipper2_rust::inflate_paths_d(a, delta, JoinType::Round, EndType::Polygon, 2.0, PREC, ARC_TOL)
}

fn c_union_subjects(a: &PathsD) -> PathsD {
    if a.is_empty() { return Vec::new(); }
    clipper2_rust::union_subjects_d(a, FillRule::NonZero, PREC)
}

/// Build the segmented heavy snap-off perimeter brim in print coordinates (bed Z=0).
pub fn build(print_vertices: &[[f64; 3]], faces: &[[usize; 3]], spec_val: &Value) -> Result<BuiltBrim> {
    let spec: Spec = serde_json::from_value(spec_val.clone()).context("heavy_perimeter_brim spec")?;
    ensure!(spec.width_mm > spec.collar_gap_mm + 2.0, "heavy brim width must exceed collar gap by >2 mm");

    let outline = extract_bed_outer_loop(print_vertices, faces)?;
    ensure!(outline.len() >= 4, "Z=0 outer loop has fewer than 4 vertices");

    let outline_paths: PathsD = vec![to_path(&outline)];
    let outer_region = c_inflate(&outline_paths, spec.width_mm);
    let collar_core = c_inflate(&outline_paths, spec.collar_gap_mm);
    ensure!(!outer_region.is_empty(), "outer brim offset produced empty region");

    // Optional exclusions: deep concave pockets (for U/C-shaped parts) and explicit print-frame boxes.
    let mut exclusions: PathsD = Vec::new();
    let mut deep_cavities: PathsD = Vec::new();
    if spec.exterior_only {
        let hull = convex_hull(&outline);
        if hull.len() >= 3 {
            let hull_paths = vec![to_path(&hull)];
            let cavities = c_diff(&hull_paths, &outline_paths);
            for ring in &cavities {
                let pts = from_path(ring);
                if pts.len() < 3 || signed_area(&pts) <= 0.0 {
                    continue;
                }
                let single = vec![ring.clone()];
                let eroded = c_inflate(&single, -spec.cavity_min_radius_mm);
                let has_deep_core = eroded.iter().any(|r| signed_area(&from_path(r)) > 0.25);
                if has_deep_core {
                    // Expand slightly (+0.25 mm) into the concave inner walls so no sliver tooth
                    // or collar bead remains inside the cavity.
                    let grown = c_inflate(&single, 0.25);
                    deep_cavities = c_union(&deep_cavities, &grown);
                }
            }
            exclusions = c_union(&exclusions, &deep_cavities);
            // Optional mouth-chord clipping: when an exterior-only brim is wide (e.g. 10 mm)
            // on a narrow U/C-cap, clip the protruding lobes past every deep-cavity hull chord
            // to `mouth_overhang_mm` and open a clean channel between the inner leg faces so
            // opposing collar ears never bridge across the open mouth.
            if let Some(overhang) = spec.mouth_overhang_mm {
                let mut mouth_clips: PathsD = Vec::new();
                let hn = hull.len();
                let far = spec.width_mm + 4.0;
                for i in 0..hn {
                    let a = hull[i];
                    let b = hull[(i + 1) % hn];
                    let dx = b[0] - a[0];
                    let dy = b[1] - a[1];
                    let len = dx.hypot(dy);
                    if len < 6.0 { continue; }
                    let (tx, ty) = (dx / len, dy / len);
                    let (nx, ny) = (ty, -tx); // outward normal of CCW hull edge
                    let mid_in = [(a[0] + b[0]) * 0.5 - nx * 0.35, (a[1] + b[1]) * 0.5 - ny * 0.35];
                    if !point_in_paths(mid_in, &deep_cavities) {
                        continue;
                    }
                    // 1) Clip outward past `overhang` across the full mouth span.
                    let q1 = [
                        [a[0] - tx * far + nx * overhang, a[1] - ty * far + ny * overhang],
                        [b[0] + tx * far + nx * overhang, b[1] + ty * far + ny * overhang],
                        [b[0] + tx * far + nx * far,      b[1] + ty * far + ny * far],
                        [a[0] - tx * far + nx * far,      a[1] - ty * far + ny * far],
                    ];
                    let p1 = if signed_area(&q1) >= 0.0 { q1 } else { [q1[0], q1[3], q1[2], q1[1]] };
                    mouth_clips.push(to_path(&p1));
                    // 2) Open the mouth entrance channel between the two legs (inset 2.2 mm from
                    // each outer tip corner so each leg tip keeps its full outer end-cap while
                    // opposing sides stay completely clear of each other).
                    let inset = 2.2_f64.min(len * 0.25);
                    if len > 2.0 * inset + 2.0 {
                        let c0 = [a[0] + tx * inset, a[1] + ty * inset];
                        let c1 = [b[0] - tx * inset, b[1] - ty * inset];
                        let q2 = [
                            [c0[0] - nx * 0.35, c0[1] - ny * 0.35],
                            [c1[0] - nx * 0.35, c1[1] - ny * 0.35],
                            [c1[0] + nx * far,  c1[1] + ny * far],
                            [c0[0] + nx * far,  c0[1] + ny * far],
                        ];
                        let p2 = if signed_area(&q2) >= 0.0 { q2 } else { [q2[0], q2[3], q2[2], q2[1]] };
                        mouth_clips.push(to_path(&p2));
                    }
                }
                if !mouth_clips.is_empty() {
                    let clip_u = c_union_subjects(&mouth_clips);
                    exclusions = c_union(&exclusions, &clip_u);
                }
            }
        }
    }
    for &[x0, y0, x1, y1] in &spec.exclude_boxes_print_mm {
        let (lx, hx) = if x0 <= x1 { (x0, x1) } else { (x1, x0) };
        let (ly, hy) = if y0 <= y1 { (y0, y1) } else { (y1, y0) };
        let rect = vec![to_path(&[[lx, ly], [hx, ly], [hx, hy], [lx, hy]])];
        exclusions = c_union(&exclusions, &rect);
    }

    let (contact_h, r_l1_inner, r_upper_inner) = if spec.separate_object {
        ensure!(spec.contact_layers >= 1 && spec.contact_layers <= 4, "contact_layers must be 1..4");
        let contact_h = if spec.contact_layers == 1 {
            spec.tier1_height_mm
        } else {
            0.20 + (spec.contact_layers as f64 - 1.0) * 0.24 + 0.02
        };
        ensure!(spec.collar_height_mm > contact_h + 0.4, "collar_height_mm must exceed contact height");
        (contact_h, spec.contact_gap_mm - spec.part_elephant_foot_mm, spec.contact_gap_mm)
    } else {
        ensure!(spec.collar_gap_mm > spec.score_gap_mm && spec.score_gap_mm > 0.0, "require 0 < score_gap < collar_gap");
        ensure!(spec.collar_height_mm > spec.tier2_height_mm && spec.tier2_height_mm > spec.tier1_height_mm,
            "require tier1 < tier2 < collar height");
        (spec.tier1_height_mm, -spec.overlap_mm, spec.score_gap_mm)
    };

    // Full-depth radial relief slots along long straight runs, staying corner_keep_mm clear
    // of corners so corners keep unbroken L-anchors.
    let (slot_paths, slot_centers) = build_relief_slots_2d(&outline, &spec, r_l1_inner, &deep_cavities);
    let full_cuts = c_union(&exclusions, &slot_paths);

    // Tier 3 (upper heavy box-beam collar): collar_gap_mm .. width_mm
    let band_collar = c_diff(&c_diff(&outer_region, &collar_core), &full_cuts);
    ensure!(!band_collar.is_empty(), "heavy brim collar vanished after exclusions/slots");

    // Discrete snap-tooth notches (separate_object mode only).
    let notch_paths = if spec.separate_object && spec.tooth_width_mm > 0.0 && spec.tooth_pitch_mm > spec.tooth_width_mm + 0.5 {
        build_tooth_notches_2d(&outline, &spec, r_l1_inner, &deep_cavities)?
    } else {
        Vec::new()
    };

    // Tier 1 (Layer 1): r_l1_inner .. width_mm, minus notches/exclusions/slots, keeping only pieces connected to collar.
    let l1_core = c_inflate(&outline_paths, r_l1_inner);
    let mut band_l1 = c_diff(&c_diff(&outer_region, &l1_core), &full_cuts);
    if !notch_paths.is_empty() {
        band_l1 = c_diff(&band_l1, &notch_paths);
    }
    band_l1 = keep_connected_to(&band_l1, &band_collar);

    // Tier 2 (Layer 2..contact_layers, or score tier in legacy mode).
    let mut tiers: Vec<Solid> = Vec::new();
    let tier1_top = spec.tier1_height_mm;
    if let Some(s1) = extrude_region(&band_l1, 0.0, tier1_top)? {
        tiers.push(s1);
    }

    let collar_z0 = if spec.separate_object {
        if spec.contact_layers >= 2 {
            let up_core = c_inflate(&outline_paths, r_upper_inner);
            let mut band_l2 = c_diff(&c_diff(&outer_region, &up_core), &full_cuts);
            if !notch_paths.is_empty() {
                band_l2 = c_diff(&band_l2, &notch_paths);
            }
            band_l2 = keep_connected_to(&band_l2, &band_collar);
            if let Some(s2) = extrude_region(&band_l2, (tier1_top - 0.01).max(0.0), contact_h)? {
                tiers.push(s2);
            }
        }
        contact_h
    } else {
        let score_core = c_inflate(&outline_paths, spec.score_gap_mm);
        let band_score = keep_connected_to(&c_diff(&c_diff(&outer_region, &score_core), &full_cuts), &band_collar);
        if let Some(s2) = extrude_region(&band_score, (tier1_top - 0.01).max(0.0), spec.tier2_height_mm)? {
            tiers.push(s2);
        }
        spec.tier2_height_mm
    };

    if let Some(s3) = extrude_region(&band_collar, (collar_z0 - 0.01).max(0.0), spec.collar_height_mm)? {
        tiers.push(s3);
    }
    ensure!(!tiers.is_empty(), "heavy perimeter brim produced no solid geometry");
    let body = Solid::union_all(&tiers)?;

    let collar_segments = band_collar.iter().filter(|r| signed_area(&from_path(r)) > 0.25).count();
    let bounds = body.bounds();
    let mut settings = vec![
        ("wall_loops".into(), "3".into()),
        ("sparse_infill_density".into(), "15%".into()),
        ("sparse_infill_pattern".into(), "gyroid".into()),
        ("top_shell_layers".into(), "3".into()),
        ("bottom_shell_layers".into(), "3".into()),
    ];
    if spec.separate_object {
        settings.push(("elefant_foot_compensation".into(), "0".into()));
        settings.push(("brim_type".into(), "no_brim".into()));
        settings.push(("brim_width".into(), "0".into()));
    }
    let summary = json!({
        "separate_object": spec.separate_object,
        "exterior_only": spec.exterior_only,
        "width_mm": spec.width_mm,
        "contact_layers": spec.contact_layers,
        "contact_height_mm": contact_h,
        "contact_gap_mm": spec.contact_gap_mm,
        "part_elephant_foot_mm": spec.part_elephant_foot_mm,
        "tier1_inner_offset_mm": r_l1_inner,
        "upper_inner_offset_mm": r_upper_inner,
        "collar_gap_mm": spec.collar_gap_mm,
        "collar_height_mm": spec.collar_height_mm,
        "tooth_width_mm": spec.tooth_width_mm,
        "tooth_pitch_mm": spec.tooth_pitch_mm,
        "slot_width_mm": spec.slot_width_mm,
        "relief_slots": slot_centers.len(),
        "segments": collar_segments.max(1),
        "outline_vertices": outline.len(),
        "bounds_print_mm": [bounds.min.to_array(), bounds.max.to_array()],
    });
    Ok(BuiltBrim { solid: body, separate_object: spec.separate_object, settings, summary })
}

/// Drop any detached outer micro-islands in `band` that do not overlap `anchor` (the heavy collar).
fn keep_connected_to(band: &PathsD, anchor: &PathsD) -> PathsD {
    let mut out = Vec::new();
    let mut kept_outers: Vec<PathD> = Vec::new();
    let mut holes: Vec<PathD> = Vec::new();
    for ring in band {
        let pts = from_path(ring);
        if pts.len() < 3 { continue; }
        let area = signed_area(&pts);
        if area > 0.15 {
            let single = vec![ring.clone()];
            let hit = clipper2_rust::intersect_d(&single, anchor, FillRule::NonZero, PREC);
            if hit.iter().any(|h| signed_area(&from_path(h)) > 0.1) {
                kept_outers.push(ring.clone());
            }
        } else if area < -0.15 {
            holes.push(ring.clone());
        }
    }
    out.extend(kept_outers);
    out.extend(holes);
    out
}

/// Extrude a 2D Clipper2 region (CCW outer rings, CW hole rings) from `z0` to `z1`.
fn extrude_region(paths: &PathsD, z0: f64, z1: f64) -> Result<Option<Solid>> {
    let height = z1 - z0;
    ensure!(height > 1e-4, "extrude height must be positive");
    let simplified = clipper2_rust::simplify_paths(paths, 0.005, true);
    let mut outers = Vec::new();
    let mut holes = Vec::new();
    for ring in &simplified {
        let pts = from_path(ring);
        if pts.len() < 3 { continue; }
        let area = signed_area(&pts);
        if area > 0.15 {
            let v: Vec<_> = pts.iter().map(|&[x, y]| v2(x, y)).collect();
            outers.push(Plane::XY.at(v3(0.0, 0.0, z0)).extrude(&Profile::polygon(&v), height)?);
        } else if area < -0.15 {
            let mut rev = pts;
            rev.reverse();
            let v: Vec<_> = rev.iter().map(|&[x, y]| v2(x, y)).collect();
            holes.push(Plane::XY.at(v3(0.0, 0.0, z0 - 0.5)).extrude(&Profile::polygon(&v), height + 1.0)?);
        }
    }
    if outers.is_empty() {
        return Ok(None);
    }
    let mut solid = Solid::union_all(&outers)?;
    if !holes.is_empty() {
        let hole_union = Solid::union_all(&holes)?;
        solid = solid.cut(&hole_union)?;
    }
    Ok(Some(solid))
}

fn point_in_paths(p: [f64; 2], paths: &PathsD) -> bool {
    if paths.is_empty() { return false; }
    let mut inside = false;
    for ring in paths {
        let n = ring.len();
        if n < 3 { continue; }
        let mut j = n - 1;
        for i in 0..n {
            let (xi, yi) = (ring[i].x, ring[i].y);
            let (xj, yj) = (ring[j].x, ring[j].y);
            if ((yi > p[1]) != (yj > p[1])) && (p[0] < (xj - xi) * (p[1] - yi) / (yj - yi) + xi) {
                inside = !inside;
            }
            j = i;
        }
    }
    inside
}

/// Radial relief slot 2D quads along long straight runs.
fn build_relief_slots_2d(
    outline: &[[f64; 2]],
    spec: &Spec,
    r_l1_inner: f64,
    deep_cavities: &PathsD,
) -> (PathsD, Vec<[f64; 2]>) {
    let mut raw_slots: PathsD = Vec::new();
    let mut centers = Vec::new();
    let n = outline.len();
    let half_w = spec.slot_width_mm / 2.0;
    let r_in = r_l1_inner - 0.25;
    let r_out = spec.width_mm + 2.0;
    for i in 0..n {
        let p0 = outline[i];
        let p1 = outline[(i + 1) % n];
        let dx = p1[0] - p0[0];
        let dy = p1[1] - p0[1];
        let len = dx.hypot(dy);
        if len < 2.0 * spec.corner_keep_mm + 6.0 || len <= spec.max_segment_mm {
            continue;
        }
        let segs = (len / spec.max_segment_mm).ceil() as usize;
        if segs < 2 {
            continue;
        }
        let tx = dx / len;
        let ty = dy / len;
        let nx = ty;
        let ny = -tx;
        for k in 1..segs {
            let s = len * (k as f64) / (segs as f64);
            if s < spec.corner_keep_mm || len - s < spec.corner_keep_mm {
                continue;
            }
            let cx = p0[0] + tx * s;
            let cy = p0[1] + ty * s;
            // Skip interior cavity edges when exterior_only is active so an interior edge
            // never cuts across a thin leg into the exterior collar.
            if !deep_cavities.is_empty() && point_in_paths([cx + nx * 0.15, cy + ny * 0.15], deep_cavities) {
                continue;
            }
            let quad = [
                [cx - tx * half_w + nx * r_in, cy - ty * half_w + ny * r_in],
                [cx + tx * half_w + nx * r_in, cy + ty * half_w + ny * r_in],
                [cx + tx * half_w + nx * r_out, cy + ty * half_w + ny * r_out],
                [cx - tx * half_w + nx * r_out, cy - ty * half_w + ny * r_out],
            ];
            let poly = if signed_area(&quad) >= 0.0 { quad } else { [quad[0], quad[3], quad[2], quad[1]] };
            raw_slots.push(to_path(&poly));
            centers.push([cx, cy]);
        }
    }
    (c_union_subjects(&raw_slots), centers)
}

/// Cut periodic air gaps between discrete snap teeth along every edge & curve of `outline` in 2D.
fn build_tooth_notches_2d(
    outline: &[[f64; 2]],
    spec: &Spec,
    r_l1: f64,
    deep_cavities: &PathsD,
) -> Result<PathsD> {
    let n = outline.len();
    let mut cum = Vec::with_capacity(n + 1);
    cum.push(0.0f64);
    for i in 0..n {
        let a = outline[i];
        let b = outline[(i + 1) % n];
        cum.push(cum[i] + (b[0] - a[0]).hypot(b[1] - a[1]));
    }
    let total = *cum.last().unwrap();
    let count = (total / spec.tooth_pitch_mm).round().max(4.0) as usize;
    let pitch = total / count as f64;
    let gap_len = pitch - spec.tooth_width_mm;
    ensure!(gap_len > 0.5, "tooth gap too narrow");

    let sample_at = |s_in: f64| -> ([f64; 2], [f64; 2], [f64; 2]) {
        let s = s_in.rem_euclid(total);
        let idx = match cum.binary_search_by(|v| v.total_cmp(&s)) {
            Ok(i) => i.min(n - 1),
            Err(i) => i.saturating_sub(1).min(n - 1),
        };
        let a = outline[idx];
        let b = outline[(idx + 1) % n];
        let l = (cum[idx + 1] - cum[idx]).max(1e-9);
        let t = (s - cum[idx]) / l;
        let p = [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t];
        let tx = (b[0] - a[0]) / l;
        let ty = (b[1] - a[1]) / l;
        (p, [tx, ty], [ty, -tx])
    };

    let r_in = r_l1 - 0.25;
    let r_out = spec.collar_gap_mm + 0.01;
    let mut raw: PathsD = Vec::with_capacity(count * 3);
    for k in 0..count {
        let s0 = k as f64 * pitch + spec.tooth_width_mm;
        let steps = ((gap_len / 0.7).ceil() as usize).max(2);
        let ds = gap_len / steps as f64;
        for j in 0..steps {
            let s_mid = s0 + (j as f64 + 0.5) * ds;
            let (p, tang, norm) = sample_at(s_mid);
            if !deep_cavities.is_empty() && point_in_paths([p[0] + norm[0] * 0.15, p[1] + norm[1] * 0.15], deep_cavities) {
                continue;
            }
            let pad_lo = if j == 0 { 0.0 } else { 0.08 };
            let pad_hi = if j + 1 == steps { 0.0 } else { 0.08 };
            let a = -(ds * 0.5 + pad_lo);
            let b = ds * 0.5 + pad_hi;
            let quad = [
                [p[0] + tang[0] * a + norm[0] * r_in,  p[1] + tang[1] * a + norm[1] * r_in],
                [p[0] + tang[0] * b + norm[0] * r_in,  p[1] + tang[1] * b + norm[1] * r_in],
                [p[0] + tang[0] * b + norm[0] * r_out, p[1] + tang[1] * b + norm[1] * r_out],
                [p[0] + tang[0] * a + norm[0] * r_out, p[1] + tang[1] * a + norm[1] * r_out],
            ];
            let poly = if signed_area(&quad) >= 0.0 { quad } else { [quad[0], quad[3], quad[2], quad[1]] };
            raw.push(to_path(&poly));
        }
    }
    Ok(c_union_subjects(&raw))
}

/// Andrew's monotone chain 2D convex hull (CCW).
fn convex_hull(pts: &[[f64; 2]]) -> Vec<[f64; 2]> {
    let mut sorted: Vec<[f64; 2]> = pts.to_vec();
    sorted.sort_by(|a, b| a[0].total_cmp(&b[0]).then(a[1].total_cmp(&b[1])));
    sorted.dedup_by(|a, b| (a[0] - b[0]).hypot(a[1] - b[1]) < 1e-6);
    if sorted.len() < 3 {
        return sorted;
    }
    let cross = |o: [f64; 2], a: [f64; 2], b: [f64; 2]| -> f64 {
        (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    };
    let mut lower: Vec<[f64; 2]> = Vec::new();
    for &p in &sorted {
        while lower.len() >= 2 && cross(lower[lower.len() - 2], lower[lower.len() - 1], p) <= 0.0 {
            lower.pop();
        }
        lower.push(p);
    }
    let mut upper: Vec<[f64; 2]> = Vec::new();
    for &p in sorted.iter().rev() {
        while upper.len() >= 2 && cross(upper[upper.len() - 2], upper[upper.len() - 1], p) <= 0.0 {
            upper.pop();
        }
        upper.push(p);
    }
    lower.pop();
    upper.pop();
    lower.extend(upper);
    lower
}

fn signed_area(pts: &[[f64; 2]]) -> f64 {
    let n = pts.len();
    let mut a = 0.0;
    for i in 0..n {
        let p = pts[i];
        let q = pts[(i + 1) % n];
        a += p[0] * q[1] - q[0] * p[1];
    }
    0.5 * a
}

fn extract_bed_outer_loop(verts: &[[f64; 3]], faces: &[[usize; 3]]) -> Result<Vec<[f64; 2]>> {
    let key = |p: [f64; 3]| -> (i64, i64) { ((p[0] * 1000.0).round() as i64, (p[1] * 1000.0).round() as i64) };
    let mut counts: HashMap<((i64, i64), (i64, i64)), usize> = HashMap::new();
    let mut directed: HashMap<((i64, i64), (i64, i64)), ((i64, i64), (i64, i64))> = HashMap::new();
    let mut coords: HashMap<(i64, i64), [f64; 2]> = HashMap::new();
    for &[a, b, c] in faces {
        let (pa, pb, pc) = (verts[a], verts[b], verts[c]);
        if pa[2] <= 0.02 && pb[2] <= 0.02 && pc[2] <= 0.02 {
            let ks = [key(pa), key(pb), key(pc)];
            let ps = [[pa[0], pa[1]], [pb[0], pb[1]], [pc[0], pc[1]]];
            for i in 0..3 {
                coords.entry(ks[i]).or_insert(ps[i]);
                let (u, v) = (ks[i], ks[(i + 1) % 3]);
                if u == v { continue; }
                let e = if u < v { (u, v) } else { (v, u) };
                *counts.entry(e).or_insert(0) += 1;
                directed.insert(e, (u, v));
            }
        }
    }
    let mut adj: HashMap<(i64, i64), Vec<(i64, i64)>> = HashMap::new();
    for (e, &cnt) in &counts {
        if cnt == 1 {
            let (u, v) = directed[e];
            adj.entry(u).or_default().push(v);
            adj.entry(v).or_default().push(u);
        }
    }
    if adj.is_empty() {
        bail!("mesh has no Z=0 bed contact boundary");
    }
    let mut visited: HashMap<(i64, i64), bool> = HashMap::new();
    let mut best_loop: Vec<[f64; 2]> = Vec::new();
    let mut best_area = 0.0f64;
    let keys: Vec<_> = adj.keys().copied().collect();
    for start in keys {
        if *visited.get(&start).unwrap_or(&false) { continue; }
        let mut chain = vec![start];
        visited.insert(start, true);
        let mut cur = start;
        loop {
            let next = adj.get(&cur).and_then(|ns| ns.iter().copied().find(|n| !*visited.get(n).unwrap_or(&false)));
            match next {
                Some(nx) => {
                    visited.insert(nx, true);
                    chain.push(nx);
                    cur = nx;
                }
                None => break,
            }
        }
        if chain.len() < 3 { continue; }
        let pts: Vec<[f64; 2]> = chain.iter().map(|k| coords[k]).collect();
        let a = signed_area(&pts).abs();
        if a > best_area {
            best_area = a;
            best_loop = pts;
        }
    }
    ensure!(best_loop.len() >= 3, "could not trace closed Z=0 outer loop");
    if signed_area(&best_loop) < 0.0 {
        best_loop.reverse();
    }
    let mut clean = Vec::with_capacity(best_loop.len());
    let m = best_loop.len();
    for i in 0..m {
        let p0 = best_loop[(i + m - 1) % m];
        let p1 = best_loop[i];
        let p2 = best_loop[(i + 1) % m];
        let v1 = [p1[0] - p0[0], p1[1] - p0[1]];
        let v2 = [p2[0] - p1[0], p2[1] - p1[1]];
        let l1 = v1[0].hypot(v1[1]);
        let l2 = v2[0].hypot(v2[1]);
        if l1 < 1e-5 || l2 < 1e-5 { continue; }
        let cross = (v1[0] * v2[1] - v1[1] * v2[0]) / (l1 * l2);
        let dot = (v1[0] * v2[0] + v1[1] * v2[1]) / (l1 * l2);
        if cross.abs() > 1e-4 || dot < 0.0 {
            clean.push(p1);
        }
    }
    Ok(clean)
}

fn push_dedup(out: &mut Vec<[f64; 2]>, p: [f64; 2]) {
    if let Some(&last) = out.last() {
        if (p[0] - last[0]).hypot(p[1] - last[1]) < 1e-4 {
            return;
        }
    }
    out.push(p);
}
