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

use anyhow::{Context, Result, bail, ensure};
use hsm_kernel::{Plane, Profile, Solid, v2, v3};
use serde::Deserialize;
use serde_json::{Value, json};
use std::collections::HashMap;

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

pub struct BuiltBrim {
    pub solid: Solid,
    pub separate_object: bool,
    pub settings: Vec<(String, String)>,
    pub summary: Value,
}

/// Build the segmented heavy snap-off perimeter brim in print coordinates (bed Z=0).
pub fn build(print_vertices: &[[f64; 3]], faces: &[[usize; 3]], spec_val: &Value) -> Result<BuiltBrim> {
    let spec: Spec = serde_json::from_value(spec_val.clone()).context("heavy_perimeter_brim spec")?;
    ensure!(spec.width_mm > spec.collar_gap_mm + 2.0, "heavy brim width must exceed collar gap by >2 mm");

    let outline = extract_bed_outer_loop(print_vertices, faces)?;
    ensure!(outline.len() >= 4, "Z=0 outer loop has fewer than 4 vertices");

    let to_profile = |pts: &[[f64; 2]]| -> Profile {
        let v: Vec<_> = pts.iter().map(|&[x, y]| v2(x, y)).collect();
        Profile::polygon(&v)
    };

    let outer_pts = offset_ccw_polygon(&outline, spec.width_mm)?;
    let collar_pts = offset_ccw_polygon(&outline, spec.collar_gap_mm)?;

    let mut body = Plane::XY.extrude(&to_profile(&outer_pts), spec.collar_height_mm)?;

    let (contact_h, r_l1_inner, r_upper_inner) = if spec.separate_object {
        ensure!(spec.contact_layers >= 1 && spec.contact_layers <= 4, "contact_layers must be 1..4");
        let contact_h = if spec.contact_layers == 1 {
            spec.tier1_height_mm
        } else {
            0.20 + (spec.contact_layers as f64 - 1.0) * 0.24 + 0.02
        };
        ensure!(spec.collar_height_mm > contact_h + 0.4, "collar_height_mm must exceed contact height");
        let r_l1 = spec.contact_gap_mm - spec.part_elephant_foot_mm;
        let r_up = spec.contact_gap_mm;

        let l1_pts = offset_ccw_polygon(&outline, r_l1)?;
        let core_cut = Plane::XY
            .at(v3(0.0, 0.0, -1.0))
            .extrude(&to_profile(&l1_pts), spec.collar_height_mm + 2.0)?;
        body = body.cut(&core_cut)?;

        if spec.contact_layers >= 2 {
            // Above Layer 1 (Z >= tier1_height_mm), step inner wall back to exact r_up (no elephant foot).
            if (r_up - r_l1).abs() > 1e-4 {
                let up_pts = offset_ccw_polygon(&outline, r_up)?;
                let up_cut = Plane::XY
                    .at(v3(0.0, 0.0, spec.tier1_height_mm))
                    .extrude(&to_profile(&up_pts), spec.collar_height_mm - spec.tier1_height_mm + 1.0)?;
                body = body.cut(&up_cut)?;
            }
        }
        // Above contact_h, step back to collar_gap_mm (open vertical clearance trench).
        let collar_cut = Plane::XY
            .at(v3(0.0, 0.0, contact_h))
            .extrude(&to_profile(&collar_pts), spec.collar_height_mm - contact_h + 1.0)?;
        body = body.cut(&collar_cut)?;

        // Optional discrete snap teeth along the contact zone (cut notches between teeth from r_l1..collar_gap).
        if spec.tooth_width_mm > 0.0 && spec.tooth_pitch_mm > spec.tooth_width_mm + 0.5 {
            let notch_solids = build_tooth_notches(&outline, &spec, r_l1, contact_h)?;
            if !notch_solids.is_empty() {
                let all_notches = Solid::union_all(&notch_solids)?;
                body = body.cut(&all_notches)?;
            }
        }
        (contact_h, r_l1, r_up)
    } else {
        ensure!(spec.collar_gap_mm > spec.score_gap_mm && spec.score_gap_mm > 0.0, "require 0 < score_gap < collar_gap");
        ensure!(spec.collar_height_mm > spec.tier2_height_mm && spec.tier2_height_mm > spec.tier1_height_mm,
            "require tier1 < tier2 < collar height");
        let score_pts = offset_ccw_polygon(&outline, spec.score_gap_mm)?;
        let inner_pts = offset_ccw_polygon(&outline, -spec.overlap_mm)?;

        let core_cut = Plane::XY
            .at(v3(0.0, 0.0, -1.0))
            .extrude(&to_profile(&inner_pts), spec.collar_height_mm + 2.0)?;
        body = body.cut(&core_cut)?;

        let score_cut = Plane::XY
            .at(v3(0.0, 0.0, spec.tier1_height_mm))
            .extrude(&to_profile(&score_pts), spec.collar_height_mm - spec.tier1_height_mm + 1.0)?;
        body = body.cut(&score_cut)?;

        let collar_cut = Plane::XY
            .at(v3(0.0, 0.0, spec.tier2_height_mm))
            .extrude(&to_profile(&collar_pts), spec.collar_height_mm - spec.tier2_height_mm + 1.0)?;
        body = body.cut(&collar_cut)?;
        (spec.tier1_height_mm, -spec.overlap_mm, spec.score_gap_mm)
    };

    // Place full-depth radial relief slots along long straight runs, staying corner_keep_mm clear
    // of every corner and bevel so each corner retains an unbroken L-shaped anchor.
    let mut slot_solids = Vec::new();
    let mut slot_centers = Vec::new();
    let n = outline.len();
    let half_w = spec.slot_width_mm / 2.0;
    let r_in = r_l1_inner.min(-spec.overlap_mm) - 1.0;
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
            let quad = [
                v2(cx - tx * half_w + nx * r_in, cy - ty * half_w + ny * r_in),
                v2(cx + tx * half_w + nx * r_in, cy + ty * half_w + ny * r_in),
                v2(cx + tx * half_w + nx * r_out, cy + ty * half_w + ny * r_out),
                v2(cx - tx * half_w + nx * r_out, cy - ty * half_w + ny * r_out),
            ];
            let area = signed_area(&quad.map(|p| [p.x, p.y]));
            let poly = if area >= 0.0 { quad } else { [quad[0], quad[3], quad[2], quad[1]] };
            let slot = Plane::XY
                .at(v3(0.0, 0.0, -1.0))
                .extrude(&Profile::polygon(&poly), spec.collar_height_mm + 2.0)?;
            slot_solids.push(slot);
            slot_centers.push([cx, cy]);
        }
    }
    if !slot_solids.is_empty() {
        let all_slots = Solid::union_all(&slot_solids)?;
        body = body.cut(&all_slots)?;
    }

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
        "segments": slot_centers.len().max(1),
        "outline_vertices": outline.len(),
        "bounds_print_mm": [bounds.min.to_array(), bounds.max.to_array()],
    });
    Ok(BuiltBrim { solid: body, separate_object: spec.separate_object, settings, summary })
}

/// Cut periodic air gaps between discrete snap teeth along every edge & curve of `outline`.
fn build_tooth_notches(outline: &[[f64; 2]], spec: &Spec, r_l1: f64, contact_h: f64) -> Result<Vec<Solid>> {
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

    let r_in = r_l1 - 0.8;
    let r_out = spec.collar_gap_mm + 0.01;
    let mut notches = Vec::with_capacity(count * 3);
    for k in 0..count {
        let s0 = k as f64 * pitch + spec.tooth_width_mm;
        // Split each notch into small oriented rectangles along the outline so notches conform
        // cleanly around both convex arcs (R11.7 corners) and sharp concave corners (rear wing
        // flares) without ever producing self-crossing offset polygons.
        let steps = ((gap_len / 0.7).ceil() as usize).max(2);
        let ds = gap_len / steps as f64;
        for j in 0..steps {
            let s_mid = s0 + (j as f64 + 0.5) * ds;
            let (p, tang, norm) = sample_at(s_mid);
            let pad_lo = if j == 0 { 0.0 } else { 0.08 };
            let pad_hi = if j + 1 == steps { 0.0 } else { 0.08 };
            let a = -(ds * 0.5 + pad_lo);
            let b = ds * 0.5 + pad_hi;
            let quad = [
                v2(p[0] + tang[0] * a + norm[0] * r_in,  p[1] + tang[1] * a + norm[1] * r_in),
                v2(p[0] + tang[0] * b + norm[0] * r_in,  p[1] + tang[1] * b + norm[1] * r_in),
                v2(p[0] + tang[0] * b + norm[0] * r_out, p[1] + tang[1] * b + norm[1] * r_out),
                v2(p[0] + tang[0] * a + norm[0] * r_out, p[1] + tang[1] * a + norm[1] * r_out),
            ];
            let pts2 = quad.map(|v| [v.x, v.y]);
            let poly = if signed_area(&pts2) >= 0.0 { quad } else { [quad[0], quad[3], quad[2], quad[1]] };
            let solid = Plane::XY
                .at(v3(0.0, 0.0, -0.5))
                .extrude(&Profile::polygon(&poly), contact_h + 0.55)?;
            notches.push(solid);
        }
    }
    Ok(notches)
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

/// Outward offset (`d > 0`) or inward offset (`d < 0`) of a CCW simple polygon.
/// Uses exact circular arcs on convex corners and trims local concave self-intersections
/// (including straight-to-arc concave junctions like the rear eave wing flares).
fn offset_ccw_polygon(pts: &[[f64; 2]], d: f64) -> Result<Vec<[f64; 2]>> {
    if d.abs() < 1e-6 {
        return Ok(pts.to_vec());
    }
    let n = pts.len();
    let mut tangents = Vec::with_capacity(n);
    let mut normals = Vec::with_capacity(n);
    for i in 0..n {
        let a = pts[i];
        let b = pts[(i + 1) % n];
        let dx = b[0] - a[0];
        let dy = b[1] - a[1];
        let l = dx.hypot(dy);
        ensure!(l > 1e-6, "degenerate edge in Z=0 loop");
        let (tx, ty) = (dx / l, dy / l);
        tangents.push([tx, ty]);
        normals.push([ty, -tx]);
    }
    let mut raw: Vec<[f64; 2]> = Vec::with_capacity(n * 3);
    for i in 0..n {
        let prev = (i + n - 1) % n;
        let p = pts[i];
        let (t0, t1) = (tangents[prev], tangents[i]);
        let (n0, n1) = (normals[prev], normals[i]);
        let cross = t0[0] * t1[1] - t0[1] * t1[0];
        let dot = (t0[0] * t1[0] + t0[1] * t1[1]).clamp(-1.0, 1.0);
        let angle = cross.atan2(dot); // >0 CCW convex, <0 CW concave
        let is_convex = (d > 0.0 && angle > 0.0) || (d < 0.0 && angle < 0.0);
        if is_convex && angle.abs() > 6.0_f64.to_radians() {
            let a0 = (n0[1] * d.signum()).atan2(n0[0] * d.signum());
            let steps = (angle.abs() / 6.0_f64.to_radians()).ceil().max(2.0) as usize;
            let r = d.abs();
            for s in 0..=steps {
                let a = a0 + angle * (s as f64) / (steps as f64);
                push_dedup(&mut raw, [p[0] + r * a.cos(), p[1] + r * a.sin()]);
            }
        } else if is_convex {
            let denom = 1.0 + (n0[0] * n1[0] + n0[1] * n1[1]);
            ensure!(denom > 1e-3, "180-degree spike in Z=0 loop");
            let mx = (n0[0] + n1[0]) / denom;
            let my = (n0[1] + n1[1]) / denom;
            push_dedup(&mut raw, [p[0] + d * mx, p[1] + d * my]);
        } else {
            push_dedup(&mut raw, [p[0] + d * n0[0], p[1] + d * n0[1]]);
            push_dedup(&mut raw, [p[0] + d * n1[0], p[1] + d * n1[1]]);
        }
    }
    if raw.len() >= 2 {
        let first = raw[0];
        let last = *raw.last().unwrap();
        if (first[0] - last[0]).hypot(first[1] - last[1]) < 1e-4 {
            raw.pop();
        }
    }
    let out = trim_local_self_intersections(raw);
    ensure!(out.len() >= 3 && signed_area(&out) > 0.0, "offset polygon collapsed or inverted at d={d}");
    Ok(out)
}

fn seg_intersect(a: [f64; 2], b: [f64; 2], c: [f64; 2], d: [f64; 2]) -> Option<[f64; 2]> {
    let r = [b[0] - a[0], b[1] - a[1]];
    let s = [d[0] - c[0], d[1] - c[1]];
    let denom = r[0] * s[1] - r[1] * s[0];
    if denom.abs() < 1e-10 { return None; }
    let qp = [c[0] - a[0], c[1] - a[1]];
    let t = (qp[0] * s[1] - qp[1] * s[0]) / denom;
    let u = (qp[0] * r[1] - qp[1] * r[0]) / denom;
    if t >= -1e-7 && t <= 1.0 + 1e-7 && u >= -1e-7 && u <= 1.0 + 1e-7 {
        Some([a[0] + t * r[0], a[1] + t * r[1]])
    } else {
        None
    }
}

fn trim_local_self_intersections(mut poly: Vec<[f64; 2]>) -> Vec<[f64; 2]> {
    let max_window = 40usize;
    loop {
        let n = poly.len();
        if n < 5 { break; }
        let mut cut: Option<(usize, usize, [f64; 2])> = None;
        'outer: for i in 0..n {
            let a = poly[i];
            let b = poly[(i + 1) % n];
            let w = max_window.min(n.saturating_sub(3));
            for off in (2..=w).rev() {
                let j = (i + off) % n;
                let c = poly[j];
                let d = poly[(j + 1) % n];
                if let Some(ip) = seg_intersect(a, b, c, d) {
                    cut = Some((i, j, ip));
                    break 'outer;
                }
            }
        }
        let Some((i, j, ip)) = cut else { break };
        let mut next = Vec::with_capacity(n);
        let mut k = (j + 1) % n;
        loop {
            push_dedup(&mut next, poly[k]);
            if k == i { break; }
            k = (k + 1) % n;
        }
        push_dedup(&mut next, ip);
        if next.len() >= 2 && (next[0][0] - next.last().unwrap()[0]).hypot(next[0][1] - next.last().unwrap()[1]) < 1e-4 {
            next.pop();
        }
        poly = next;
    }
    poly
}

fn push_dedup(out: &mut Vec<[f64; 2]>, p: [f64; 2]) {
    if let Some(&last) = out.last() {
        if (p[0] - last[0]).hypot(p[1] - last[1]) < 1e-4 {
            return;
        }
    }
    out.push(p);
}
