//! Continuous 164-flute vertical reeding profile builder for Home Soda Machine Companion.
//! Matches main enclosure's exact visual language:
//! - 164 perimeter pitches @ 4.9476 mm pitch around 180×236 mm (R12.0 smooth corner columns)
//! - 4.0 mm wide, 1.2 mm deep cylindrical arc grooves, flush with smooth R12.0 corner arcs
//! - Built directly as an exact 2D closed `Loop` for fast, watertight manifold extrusions.

use crate::numbers::*;
use anyhow::Result;
use hsm_kernel::{Loop, Seg, V2, v2};
use std::f64::consts::PI;

/// Radius of the circular arc groove of width `w` and depth `d`.
pub fn groove_arc_radius() -> f64 {
    let half_w = FLUTE_WIDTH * 0.5;
    (half_w * half_w + FLUTE_DEPTH * FLUTE_DEPTH) / (2.0 * FLUTE_DEPTH)
}

/// Returns the sorted X centers of front/rear flutes on the straight span `[-78, +78]`
/// strictly on the 164-flute global perimeter grid (symmetric about X = 0).
pub fn front_rear_flute_xs() -> Vec<f64> {
    let half_straight = BODY_X_HALF - CORNER_ROUND; // 78.0
    let margin = FLUTE_WIDTH * 0.5 + 1.0; // keep ≥1.0 mm smooth shoulder into R12 corner
    let max_k = ((half_straight - margin) / FLUTE_PITCH).floor() as i32;
    (-max_k..=max_k).map(|k| k as f64 * FLUTE_PITCH).collect()
}

/// Returns the sorted Y centers of left/right flutes on the straight span `[12, 224]`
/// strictly on the 164-flute global perimeter grid (symmetric about Y = 118.0).
pub fn side_flute_ys() -> Vec<f64> {
    // Global s = 0 at (0, 0) on front face, walking CCW:
    // Front half = 78.0, corner arc = PI/2 * 12 = 18.849556 -> right straight starts at s = 96.849556 (Y=12)
    // and ends at s = 308.849556 (Y=224). Midpoint is s = 202.849556 = 41 * FLUTE_PITCH!
    let s_start = (BODY_X_HALF - CORNER_ROUND) + 0.5 * PI * CORNER_ROUND;
    let run_y = BODY_D - 2.0 * CORNER_ROUND; // 212.0
    let margin = FLUTE_WIDTH * 0.5 + 1.0;
    let mut ys = Vec::new();
    for i in 0..FLUTE_COUNT {
        let s = i as f64 * FLUTE_PITCH;
        if s >= s_start + margin && s <= s_start + run_y - margin {
            ys.push(CORNER_ROUND + (s - s_start));
        }
    }
    ys
}

/// Smooth outer rounded rectangle `180 × 236` (`R12.0`), centered at `(0, 118)`.
pub fn smooth_body_loop(inset: f64) -> Result<Loop> {
    let w = BODY_W - 2.0 * inset;
    let d = BODY_D - 2.0 * inset;
    let r = (CORNER_ROUND - inset).max(1.0);
    Loop::rounded_rect(v2(0.0, BODY_Y_CENTER), w, d, r)
}

/// Options controlling which straight faces carry flutes (and optional plain-land exclusions).
#[derive(Clone, Copy, Debug)]
pub struct FluteMask {
    pub front: bool,
    pub right: bool,
    pub rear: bool,
    pub left: bool,
    /// Optional X half-width of a plain un-fluted center land on the rear wall (e.g. nameplate).
    pub rear_plain_half_x: Option<f64>,
    /// Optional X half-width of a plain un-fluted center land on the front wall (e.g. pogo).
    pub front_plain_half_x: Option<f64>,
}

impl FluteMask {
    #[allow(dead_code)]
    pub const ALL: FluteMask = FluteMask {
        front: true,
        right: true,
        rear: true,
        left: true,
        rear_plain_half_x: None,
        front_plain_half_x: None,
    };
}

/// Append a straight run from `p0` to `p1` with inward-carved circular flutes centered at `t_centers`
/// (distances from `p0` along unit tangent `u`, with outward normal `n_out`).
/// Winding is CCW so `n_out = (u.y, -u.x)` (right-hand side of `u`).
fn push_fluted_run(segs: &mut Vec<Seg>, p0: V2, p1: V2, t_centers: &[f64]) {
    let dir = p1 - p0;
    let len = dir.norm();
    let u = dir * (1.0 / len);
    // Outward normal for CCW boundary: rotate u by -90° -> (u.y, -u.x)
    let n_out = v2(u.y, -u.x);
    let half_w = FLUTE_WIDTH * 0.5;
    let r_g = groove_arc_radius();
    // Arc center sits outward of the straight line by (r_g - FLUTE_DEPTH)
    let c_out = r_g - FLUTE_DEPTH;

    let mut cur = p0;
    for &tc in t_centers {
        let t0 = tc - half_w;
        let t1 = tc + half_w;
        if t0 < 0.05 || t1 > len - 0.05 {
            continue;
        }
        let a = p0 + u * t0;
        let b = p0 + u * t1;
        if (a - cur).norm() > 1e-6 {
            segs.push(Seg::Line { a: cur, b: a });
        }
        let center = p0 + u * tc + n_out * c_out;
        // Groove dips INWARD (to the left of u), so walking from a -> b around outward center is CW (ccw = false)
        segs.push(Seg::Arc { a, b, c: center, ccw: false });
        cur = b;
    }
    if (p1 - cur).norm() > 1e-6 {
        segs.push(Seg::Line { a: cur, b: p1 });
    }
}

/// Exact closed CCW 2D loop of the fluted `180 × 236` (`R12.0`) Companion exterior.
pub fn fluted_body_loop(mask: FluteMask) -> Result<Loop> {
    let x0 = -BODY_X_HALF;
    let x1 = BODY_X_HALF;
    let y0 = BODY_Y_FRONT;
    let y1 = BODY_Y_REAR;
    let r = CORNER_ROUND;

    let fr_xs = front_rear_flute_xs();
    let side_ys = side_flute_ys();

    let mut segs: Vec<Seg> = Vec::with_capacity(512);

    // 1. Front edge: (x0 + r, y0) -> (x1 - r, y0), u = +X
    let front_ts: Vec<f64> = if mask.front {
        fr_xs
            .iter()
            .filter(|&&x| mask.front_plain_half_x.is_none_or(|hx| x.abs() > hx))
            .map(|&x| x - (x0 + r))
            .collect()
    } else {
        vec![]
    };
    push_fluted_run(&mut segs, v2(x0 + r, y0), v2(x1 - r, y0), &front_ts);

    // 2. Front-right R12 smooth corner: (x1 - r, y0) -> (x1, y0 + r)
    segs.push(Seg::Arc {
        a: v2(x1 - r, y0),
        b: v2(x1, y0 + r),
        c: v2(x1 - r, y0 + r),
        ccw: true,
    });

    // 3. Right edge: (x1, y0 + r) -> (x1, y1 - r), u = +Y
    let right_ts: Vec<f64> = if mask.right {
        side_ys.iter().map(|&y| y - (y0 + r)).collect()
    } else {
        vec![]
    };
    push_fluted_run(&mut segs, v2(x1, y0 + r), v2(x1, y1 - r), &right_ts);

    // 4. Rear-right R12 smooth corner: (x1, y1 - r) -> (x1 - r, y1)
    segs.push(Seg::Arc {
        a: v2(x1, y1 - r),
        b: v2(x1 - r, y1),
        c: v2(x1 - r, y1 - r),
        ccw: true,
    });

    // 5. Rear edge: (x1 - r, y1) -> (x0 + r, y1), u = -X
    let rear_ts: Vec<f64> = if mask.rear {
        fr_xs
            .iter()
            .rev()
            .filter(|&&x| mask.rear_plain_half_x.is_none_or(|hx| x.abs() > hx))
            .map(|&x| (x1 - r) - x)
            .collect()
    } else {
        vec![]
    };
    push_fluted_run(&mut segs, v2(x1 - r, y1), v2(x0 + r, y1), &rear_ts);

    // 6. Rear-left R12 smooth corner: (x0 + r, y1) -> (x0, y1 - r)
    segs.push(Seg::Arc {
        a: v2(x0 + r, y1),
        b: v2(x0, y1 - r),
        c: v2(x0 + r, y1 - r),
        ccw: true,
    });

    // 7. Left edge: (x0, y1 - r) -> (x0, y0 + r), u = -Y
    let left_ts: Vec<f64> = if mask.left {
        side_ys.iter().rev().map(|&y| (y1 - r) - y).collect()
    } else {
        vec![]
    };
    push_fluted_run(&mut segs, v2(x0, y1 - r), v2(x0, y0 + r), &left_ts);

    // 8. Front-left R12 smooth corner: (x0, y0 + r) -> (x0 + r, y0)
    segs.push(Seg::Arc {
        a: v2(x0, y0 + r),
        b: v2(x0 + r, y0),
        c: v2(x0 + r, y0 + r),
        ccw: true,
    });

    Loop::new(segs)
}

/// Exact 2D CCW loop for a fluted front bay door panel (`x_lo..x_hi`, `y = 0..DOOR_THICK`),
/// carrying the exact global 164-flute grid on its front face (`y = 0`).
pub fn fluted_door_panel_loop(x_lo: f64, x_hi: f64, thick: f64) -> Result<Loop> {
    let fr_xs = front_rear_flute_xs();
    let half_w = FLUTE_WIDTH * 0.5;
    let margin = half_w + 0.8;
    let front_ts: Vec<f64> = fr_xs
        .iter()
        .filter(|&&x| x >= x_lo + margin && x <= x_hi - margin)
        .map(|&x| x - x_lo)
        .collect();

    let mut segs = Vec::with_capacity(64);
    push_fluted_run(&mut segs, v2(x_lo, 0.0), v2(x_hi, 0.0), &front_ts);
    segs.push(Seg::Line { a: v2(x_hi, 0.0), b: v2(x_hi, thick) });
    segs.push(Seg::Line { a: v2(x_hi, thick), b: v2(x_lo, thick) });
    segs.push(Seg::Line { a: v2(x_lo, thick), b: v2(x_lo, 0.0) });
    Loop::new(segs)
}
