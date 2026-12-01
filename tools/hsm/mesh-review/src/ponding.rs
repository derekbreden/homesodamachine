//! Detect closed depressions on upward-facing surfaces that can trap standing water.
use crate::{Data, Finding, click};
use anyhow::Result;
use hsm_kernel::math::{V3, v3};
use std::{
    cmp::Ordering,
    collections::{BTreeSet, BinaryHeap},
};

const CELL_MM: f64 = 0.5;
const MIN_UP_NZ: f64 = 0.05;
const CELL_DEPTH_MM: f64 = 0.05;
const MIN_BASIN_DEPTH_MM: f64 = 0.25;
const MIN_BASIN_VOLUME_ML: f64 = 0.05;

#[derive(Clone, Copy)]
struct Entry {
    level: f64,
    idx: usize,
}
impl PartialEq for Entry {
    fn eq(&self, other: &Self) -> bool {
        self.idx == other.idx && self.level.to_bits() == other.level.to_bits()
    }
}
impl Eq for Entry {}
impl Ord for Entry {
    fn cmp(&self, other: &Self) -> Ordering {
        other
            .level
            .total_cmp(&self.level)
            .then_with(|| self.idx.cmp(&other.idx))
    }
}
impl PartialOrd for Entry {
    fn partial_cmp(&self, other: &Self) -> Option<Ordering> {
        Some(self.cmp(other))
    }
}

/// Rasterize the highest upward-facing surface on a 0.5 mm grid and run 4-neighbor Barnes
/// priority-flood from the footprint perimeter and through-openings to find closed water traps.
pub(crate) fn find(d: &Data, up: f64) -> Result<Vec<Finding>> {
    let (mut min_x, mut max_x) = (f64::INFINITY, f64::NEG_INFINITY);
    let (mut min_y, mut max_y) = (f64::INFINITY, f64::NEG_INFINITY);
    let mut up_tris = Vec::new();
    for (fi, (tri, n)) in d.tri.iter().zip(&d.n).enumerate() {
        if n.z * up <= MIN_UP_NZ {
            continue;
        }
        up_tris.push(fi);
        for p in tri {
            min_x = min_x.min(p.x);
            max_x = max_x.max(p.x);
            min_y = min_y.min(p.y);
            max_y = max_y.max(p.y);
        }
    }
    if up_tris.is_empty() || !min_x.is_finite() {
        return Ok(Vec::new());
    }

    // Pad by 1 empty cell on all 4 sides so every outer perimeter cell drains cleanly.
    let x0 = min_x - CELL_MM;
    let y0 = min_y - CELL_MM;
    let nx = (((max_x - min_x) / CELL_MM).ceil() as usize) + 3;
    let ny = (((max_y - min_y) / CELL_MM).ceil() as usize) + 3;
    let total = nx * ny;

    let mut z_bed = vec![f64::NEG_INFINITY; total];
    let mut owner = vec![usize::MAX; total];

    for fi in up_tris {
        let [a, b, c] = d.tri[fi];
        let (ax, ay, az) = (a.x, a.y, a.z * up);
        let (bx, by, bz) = (b.x, b.y, b.z * up);
        let (cx, cy, cz) = (c.x, c.y, c.z * up);
        let det = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
        if det.abs() <= 1e-12 {
            continue;
        }
        let inv = 1.0 / det;
        let t_min_x = ax.min(bx).min(cx);
        let t_max_x = ax.max(bx).max(cx);
        let t_min_y = ay.min(by).min(cy);
        let t_max_y = ay.max(by).max(cy);
        let gx0 = (((t_min_x - x0) / CELL_MM - 0.5).floor().max(1.0) as usize).min(nx - 2);
        let gx1 = (((t_max_x - x0) / CELL_MM - 0.5).ceil().max(1.0) as usize).min(nx - 2);
        let gy0 = (((t_min_y - y0) / CELL_MM - 0.5).floor().max(1.0) as usize).min(ny - 2);
        let gy1 = (((t_max_y - y0) / CELL_MM - 0.5).ceil().max(1.0) as usize).min(ny - 2);
        for gy in gy0..=gy1 {
            let py = y0 + (gy as f64 + 0.5) * CELL_MM;
            let row = gy * nx;
            for gx in gx0..=gx1 {
                let px = x0 + (gx as f64 + 0.5) * CELL_MM;
                let u = ((px - ax) * (cy - ay) - (py - ay) * (cx - ax)) * inv;
                let v = ((bx - ax) * (py - ay) - (by - ay) * (px - ax)) * inv;
                let w = 1.0 - u - v;
                if u >= -1e-9 && v >= -1e-9 && w >= -1e-9 {
                    let z = w * az + u * bz + v * cz;
                    let idx = row + gx;
                    if z > z_bed[idx] {
                        z_bed[idx] = z;
                        owner[idx] = fi;
                    }
                }
            }
        }
    }

    // Priority-flood from every solid cell touching an empty cell (outer edge or through-opening).
    let mut visited = vec![false; total];
    let mut fill_z = vec![f64::INFINITY; total];
    let mut heap = BinaryHeap::new();
    for gy in 1..ny - 1 {
        let row = gy * nx;
        for gx in 1..nx - 1 {
            let idx = row + gx;
            if !z_bed[idx].is_finite() {
                continue;
            }
            let touches_open = !z_bed[idx - 1].is_finite()
                || !z_bed[idx + 1].is_finite()
                || !z_bed[idx - nx].is_finite()
                || !z_bed[idx + nx].is_finite();
            if touches_open {
                visited[idx] = true;
                fill_z[idx] = z_bed[idx];
                heap.push(Entry {
                    level: z_bed[idx],
                    idx,
                });
            }
        }
    }

    while let Some(Entry { level, idx }) = heap.pop() {
        for nb in [idx - 1, idx + 1, idx - nx, idx + nx] {
            if visited[nb] || !z_bed[nb].is_finite() {
                continue;
            }
            visited[nb] = true;
            let next_level = level.max(z_bed[nb]);
            fill_z[nb] = next_level;
            heap.push(Entry {
                level: next_level,
                idx: nb,
            });
        }
    }

    // Cluster connected depressed cells into closed basins.
    let mut seen = vec![false; total];
    let mut stack = Vec::new();
    let mut findings = Vec::new();
    let cell_area = CELL_MM * CELL_MM;

    for start in 0..total {
        if seen[start] || !z_bed[start].is_finite() || !fill_z[start].is_finite() {
            continue;
        }
        if fill_z[start] - z_bed[start] <= CELL_DEPTH_MM {
            continue;
        }
        seen[start] = true;
        stack.push(start);

        let mut count = 0usize;
        let mut vol_mm3 = 0.0f64;
        let mut max_depth = 0.0f64;
        let mut floor_eff = f64::INFINITY;
        let mut spill_eff = f64::NEG_INFINITY;
        let mut deep_idx = start;
        let (mut bx0, mut bx1) = (f64::INFINITY, f64::NEG_INFINITY);
        let (mut by0, mut by1) = (f64::INFINITY, f64::NEG_INFINITY);
        let mut facets = BTreeSet::new();

        while let Some(idx) = stack.pop() {
            let depth = fill_z[idx] - z_bed[idx];
            count += 1;
            vol_mm3 += depth * cell_area;
            let gx = idx % nx;
            let gy = idx / nx;
            let px = x0 + (gx as f64 + 0.5) * CELL_MM;
            let py = y0 + (gy as f64 + 0.5) * CELL_MM;
            bx0 = bx0.min(px - 0.5 * CELL_MM);
            bx1 = bx1.max(px + 0.5 * CELL_MM);
            by0 = by0.min(py - 0.5 * CELL_MM);
            by1 = by1.max(py + 0.5 * CELL_MM);
            if depth > max_depth {
                max_depth = depth;
                deep_idx = idx;
                spill_eff = fill_z[idx];
            }
            if z_bed[idx] < floor_eff {
                floor_eff = z_bed[idx];
            }
            if owner[idx] != usize::MAX && facets.len() < 256 {
                facets.insert(owner[idx]);
            }
            for nb in [idx - 1, idx + 1, idx - nx, idx + nx] {
                if !seen[nb]
                    && z_bed[nb].is_finite()
                    && fill_z[nb].is_finite()
                    && fill_z[nb] - z_bed[nb] > CELL_DEPTH_MM
                {
                    seen[nb] = true;
                    stack.push(nb);
                }
            }
        }

        let volume_ml = vol_mm3 * 1e-3;
        if max_depth < MIN_BASIN_DEPTH_MM || volume_ml < MIN_BASIN_VOLUME_ML {
            continue;
        }
        let area_mm2 = count as f64 * cell_area;
        let gx = deep_idx % nx;
        let gy = deep_idx / nx;
        let deep_pt: V3 = v3(
            x0 + (gx as f64 + 0.5) * CELL_MM,
            y0 + (gy as f64 + 0.5) * CELL_MM,
            z_bed[deep_idx] * up,
        );
        let line = format!(
            "{volume_ml:.2} mL closed pocket · {max_depth:.2} mm deep · {area_mm2:.1} mm² · span {:.1} × {:.1} mm · floor z={:.2} → spill z={:.2}",
            bx1 - bx0,
            by1 - by0,
            floor_eff * up,
            spill_eff * up,
        );
        findings.push(Finding::new(
            "ponding",
            volume_ml,
            line,
            vec![click(deep_pt)],
            facets.into_iter().collect(),
        ));
    }

    findings.sort_by(|a, b| b.score.total_cmp(&a.score));
    Ok(findings)
}
