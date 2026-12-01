//! Compact (~2 hr) lid-corner & straight-edge coupons (1..8) for comparing separate-object heavy
//! snap-off brim breakaway seams on bare Textured PEI without glue.
use anyhow::{Result, ensure};
use hsm_kernel::{Pen, Plane, Profile, Solid, V3, v2, v3, write_stl};
use std::path::Path;

const LEN: f64 = 58.0;
const WID: f64 = 24.0;
const THICK: f64 = 5.48; // 23 layers (2.40 mm exposed grip above 3.08 mm heavy brim)
const R_LID: f64 = 11.7; // Exact foam-cap-lid-top corner radius at (+X, +Y)
const R_TIGHT: f64 = 3.0; // Tighter corner radius at the other three corners

/// Build the 58 x 24 mm rounded plate profile with R11.7 at (LEN, WID) and R3.0 at the other three corners.
fn base_plate() -> Result<Solid> {
    let k = |r: f64| r * (1.0 - std::f64::consts::FRAC_1_SQRT_2);
    let pen = Pen::new(v2(R_TIGHT, 0.0))
        .line_to(v2(LEN - R_TIGHT, 0.0))
        .arc_through(v2(LEN - k(R_TIGHT), k(R_TIGHT)), v2(LEN, R_TIGHT))?
        .line_to(v2(LEN, WID - R_LID))
        .arc_through(v2(LEN - k(R_LID), WID - k(R_LID)), v2(LEN - R_LID, WID))?
        .line_to(v2(R_TIGHT, WID))
        .arc_through(v2(k(R_TIGHT), WID - k(R_TIGHT)), v2(0.0, WID - R_TIGHT))?
        .line_to(v2(0.0, R_TIGHT))
        .arc_through(v2(k(R_TIGHT), k(R_TIGHT)), v2(R_TIGHT, 0.0))?
        .close()?;
    Plane::XY.extrude(&Profile::new(pen), THICK)
}

/// Recessed 7-segment numeral (1..8) cut 0.72 mm (3 layers) into the top deck at center (cx, cy).
fn digit_cuts(digit: usize, cx: f64, cy: f64) -> Vec<Solid> {
    let mask = match digit {
        1 => [false, false, true,  false, false, true,  false],
        2 => [true,  false, true,  true,  true,  false, true],
        3 => [true,  false, true,  true,  false, true,  true],
        4 => [false, true,  true,  true,  false, true,  false],
        5 => [true,  true,  false, true,  false, true,  true],
        6 => [true,  true,  false, true,  true,  true,  true],
        7 => [true,  false, true,  false, false, true,  false],
        8 => [true,  true,  true,  true,  true,  true,  true],
        _ => [false; 7],
    };
    let w = 7.0;  // numeral width along X
    let h = 11.5; // numeral height along Y
    let t = 1.8;  // stroke thickness
    let z0 = THICK - 0.72;
    let z1 = THICK + 0.5;
    let x0 = cx - w / 2.0;
    let x1 = cx + w / 2.0;
    let y0 = cy - h / 2.0;
    let y1 = cy + h / 2.0;
    let ym = cy;
    let boxes = [
        ([x0, y1 - t],           [x1, y1]),           // 0: top
        ([x0, ym - t / 2.0],     [x0 + t, y1]),       // 1: top_left
        ([x1 - t, ym - t / 2.0], [x1, y1]),           // 2: top_right
        ([x0, ym - t / 2.0],     [x1, ym + t / 2.0]), // 3: mid
        ([x0, y0],               [x0 + t, ym + t / 2.0]), // 4: bot_left
        ([x1 - t, y0],           [x1, ym + t / 2.0]), // 5: bot_right
        ([x0, y0],               [x1, y0 + t]),       // 6: bot
    ];
    let mut out = Vec::new();
    for (on, (a, b)) in mask.into_iter().zip(boxes) {
        if on {
            out.push(Solid::cuboid(v3(a[0], a[1], z0), v3(b[0], b[1], z1)));
        }
    }
    // Baseline bar under every numeral so orientation is unmistakable.
    out.push(Solid::cuboid(v3(x0, y0 - 2.6, z0), v3(x1, y0 - 1.3, z1)));
    out
}

fn make_coupon(dir: &Path, id: usize) -> Result<()> {
    let mut body = base_plate()?;
    let mut cuts = Vec::new();
    // Lid-representative M5 counterbore pocket near the R11.7 corner (Ø5.4 through + Ø9.0 bore from Z2.25).
    let (mx, my) = (LEN - 13.0, WID / 2.0);
    cuts.push(Solid::cylinder(v3(mx, my, -0.5), V3::Z, 2.7, THICK + 1.0)?);
    cuts.push(Solid::cylinder(v3(mx, my, 2.25), V3::Z, 4.5, THICK - 2.25 + 0.5)?);
    cuts.extend(digit_cuts(id, 20.0, WID / 2.0 + 1.0));
    body = body.cut_all(&cuts)?.simplified()?;
    body.check()?;
    ensure!(body.components().len() == 1, "coupon-{id} must be a single manifold solid");
    let stl = dir.join(format!("coupon-{id}.stl"));
    write_stl(&stl, &[&body])?;
    println!("wrote {} ({} tris)", stl.display(), body.tris().len());
    Ok(())
}

fn main() -> Result<()> {
    let dir = Path::new("hardware/print-tests/heavy-brim-breakaway/parts");
    std::fs::create_dir_all(dir)?;
    for id in 1..=8 {
        make_coupon(dir, id)?;
    }
    Ok(())
}
