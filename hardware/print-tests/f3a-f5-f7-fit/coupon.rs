//! Five-piece Mark 2 fit and strength coupon plate covering every remaining unverified geometry
//! update across `foam-cap-lid-top` (F3a stacked PET-sleeved cradle), the enclosure wall cable
//! hooks (F5), and `enclosure-front-bottom`'s MQ-6 sensor cradle (F7):
//!
//!   1. `f3a-manifold-cradle` — Stacked round-bundle U-cradle (8.4 mm bore, R4.20 floor, 5.4 mm
//!                              mouth, 3.0 mm walls, 1.2 mm 45-deg feet) for PET-sleeved J1 + J2 + J2-FAN
//!   2. `f5-hook-dc1-pair`    — Hardened `dc1-west-pair` hook (16 AWG pair, R1.75 U-floor, 4.0 mm arm)
//!   3. `f5-hook-j11-4p`      — Hardened `j11-west-ribbon` 4P hook (22 AWG 4P, R1.10 U-floor, 4.5 mm arm;
//!                              same seat/mouth section as `j5-west-ribbon` and `fan-east-pair`)
//!   4. `f5-hook-vk-single`   — Hardened widened `vk-positive-east` hook (14 mm span, 1.60 mm mouth,
//!                              R1.10 U-floor, 4.5 mm arm)
//!   5. `f7-mq6-cradle`       — Complete two-pier MQ-6 card cradle (5.0 mm fore end wall, flushed fore
//!                              header cutout with zero 0.83 mm stub, full-height closed aft C-channel)
//!
//! Every piece imports its production dimensions directly from `hsm_foam_cap_numbers`,
//! `cable-sites.json`, and `enclosure-box.json`, prints support-free in exact production Z
//! orientation, and emits matching 100%-solid zig-zag modifiers in `coupon-solid-regions.json`.
//!
//!     tools/run -- cargo run --release --locked --manifest-path tools/hsm/sandbox/Cargo.toml --example f3a-f5-f7-fit

use anyhow::{Context, Result};
use hsm_cold_core_layout::cap::cap_face_z;
use hsm_foam_cap_numbers::cables;
use hsm_kernel::part::write_printed;
use hsm_kernel::*;
use serde_json::{Map, Value, json};
use sha2::{Digest, Sha256};
use std::path::{Path, PathBuf};

const OUT_DIR: &str = "hardware/print-tests/f3a-f5-f7-fit/parts";
const SEAT_SINK: f64 = 0.1;
const BUTTRESS_TOE: f64 = 0.8;
const LID_THICKNESS: f64 = 7.4;
const ROOT: f64 = 3.0;
const PAD_MARGIN: f64 = 4.0;
const HOOK_WALL_THICK: f64 = 9.0;
const HOOK_Y_MARGIN: f64 = 4.0;
const HOOK_ROOT_OVERLAP: f64 = 0.5;

// Production MQ-6 cradle constants matching `hardware/printed-parts/enclosure/enclosure/quadrants/floor.rs`
// and `hardware/printed-parts/enclosure/enclosure/numbers/shell.rs`.
const MQ6_PCB_X: f64 = 32.0;
const MQ6_PCB_Y: f64 = 20.0;
const MQ6_PCB_T: f64 = 1.6;
const MQ6_CAN_D: f64 = 19.0;
const MQ6_PIN_SQ: f64 = 0.64;
const MQ6_PIN_PITCH: f64 = 2.54;
const MQ6_PIN_COUNT: f64 = 4.0;
const MQ6_PIN_ROW_INSET: f64 = 3.0;
const MQ6_RAIL_WALL: f64 = 3.0;
const MQ6_FORE_END_WALL: f64 = 5.0;
const MQ6_GRIP: f64 = 5.0;
const MQ6_HEADER_RELIEF: f64 = 2.0;
const RUNNING_FIT: f64 = 0.25;
const LIP_FACE_WEST_X: f64 = -98.5;

fn p3(p: [f64; 3]) -> V3 {
    v3(p[0], p[1], p[2])
}

fn sha(path: &Path) -> Result<String> {
    let bytes = std::fs::read(path)?;
    Ok(Sha256::digest(&bytes).iter().map(|b| format!("{b:02x}")).collect())
}

fn bank_profile(s: &cables::Bank) -> Result<Profile> {
    let (stock, bore, floor, beak, land) = (s.stock, s.bore_width, s.floor, s.beak, s.beak_land);
    let r = bore / 2.;
    let xl = stock;
    let xr = stock + bore;
    let width = s.width();
    let roof = floor + s.seat_height;
    let nose_lo = roof + beak;
    let nose_hi = nose_lo + land;
    let top = nose_hi + beak;

    let mut pen = Pen::new(v2(-s.west_foot, -SEAT_SINK))
        .line_to(v2(width + s.east_foot, -SEAT_SINK));
    if s.east_foot > 1e-6 {
        pen = pen
            .line_to(v2(width + s.east_foot, BUTTRESS_TOE))
            .line_to(v2(width, BUTTRESS_TOE + s.east_foot));
    }
    pen = pen
        .line_to(v2(width, top))
        .line_to(v2(xr, top))
        .line_to(v2(xr - beak, nose_hi))
        .line_to(v2(xr - beak, nose_lo))
        .line_to(v2(xr, roof))
        .line_to(v2(xr, floor + r))
        .arc_through(v2(xl + r, floor), v2(xl, floor + r))?
        .line_to(v2(xl, roof))
        .line_to(v2(xl + beak, nose_lo))
        .line_to(v2(xl + beak, nose_hi))
        .line_to(v2(xl, top))
        .line_to(v2(0., top));
    if s.west_foot > 1e-6 {
        pen = pen
            .line_to(v2(0., BUTTRESS_TOE + s.west_foot))
            .line_to(v2(-s.west_foot, BUTTRESS_TOE));
    }
    Ok(Profile::new(pen.close()?))
}

fn lid_pad(bounds: [[f64; 3]; 2]) -> Solid {
    let z_face = cap_face_z();
    Solid::cuboid(
        v3(bounds[0][0] - PAD_MARGIN, bounds[0][1] - PAD_MARGIN, z_face - LID_THICKNESS),
        v3(bounds[1][0] + PAD_MARGIN, bounds[1][1] + PAD_MARGIN, z_face),
    )
}

/// Shift a world-frame solid to bed Z=0 centered in XY, returning both the shifted solid and its
/// shifted 100%-solid modifier box clipped to the solid's bounding box.
fn place_coupon(solid: Solid, mod_world: [[f64; 3]; 2]) -> (Solid, [f64; 6]) {
    let b = solid.bounds();
    let dx = -(b.min.x + b.max.x) / 2.;
    let dy = -(b.min.y + b.max.y) / 2.;
    let dz = -b.min.z;
    let shifted = solid.translate(v3(dx, dy, dz));
    let sb = shifted.bounds();
    let m = [
        (mod_world[0][0] + dx).max(sb.min.x),
        (mod_world[1][0] + dx).min(sb.max.x),
        (mod_world[0][1] + dy).max(sb.min.y),
        (mod_world[1][1] + dy).min(sb.max.y),
        (mod_world[0][2] + dz).max(sb.min.z),
        (mod_world[1][2] + dz).min(sb.max.z),
    ];
    (shifted, m)
}

/// Build an exact production `routes.rs::cable_hook` coupon standing in its true print-up
/// orientation (`profile_up = +Z`) on a 9 mm enclosure flank wall block.
fn build_cable_hook_coupon(site: &Value) -> Result<(Solid, [f64; 6])> {
    let d = site["seat_depth"].as_f64().context("seat_depth")?;
    let h = site["seat_height"].as_f64().context("seat_height")?;
    let span = site["span"].as_f64().context("span")?;
    let stock = site["stock"].as_f64().context("stock")?;
    let arm_stock = site["arm_stock"].as_f64().unwrap_or(stock);
    let beak = site["beak"].as_f64().context("beak")?;

    let floor = d + 2.0 * stock;
    let proj = d + arm_stock;
    let r = d / 2.0;
    let roof = floor + h;
    let top = roof + beak + stock;
    let mouth = d - beak;
    let ro = HOOK_ROOT_OVERLAP;

    let profile = Profile::new(
        Pen::new(v2(-ro, 0.0))
            .line_to(v2(0.0, 0.0))
            .line_to(v2(proj, proj))
            .line_to(v2(proj, top))
            .line_to(v2(d, top))
            .line_to(v2(mouth, top - beak))
            .line_to(v2(mouth, roof))
            .line_to(v2(d, roof))
            .line_to(v2(d, floor + r))
            .arc_through(v2(r, floor), v2(0.0, floor + r))?
            .line_to(v2(-ro, floor + r))
            .close()?,
    );
    let hook = Plane::XZ.at(v3(0.0, span, 0.0)).extrude(&profile, span)?;
    let wall = Solid::cuboid(
        v3(-HOOK_WALL_THICK, -HOOK_Y_MARGIN, 0.0),
        v3(0.0, span + HOOK_Y_MARGIN, top),
    );
    let solid = wall.union(&hook)?;
    let mod_world = [
        [-HOOK_WALL_THICK, -0.5, 0.0],
        [proj + 0.5, span + 0.5, top + 0.5],
    ];
    Ok(place_coupon(solid, mod_world))
}

/// Build the exact two-pier MQ-6 card cradle from `floor.rs::west_cradle` on a 6 mm floor slab
/// and 6 mm west flank wall backing in front-bottom's exact floor-down orientation.
fn build_mq6_cradle_coupon() -> Result<(Solid, [f64; 6])> {
    let box_json: Value = serde_json::from_str(&std::fs::read_to_string(
        "hardware/manifold-layout/enclosure-box.json",
    )?)?;
    let fields = box_json["box"]["pack"]["fields"].as_array().context("pack.fields")?;
    let values = box_json["box"]["pack"]["values"].as_array().context("pack.values")?;
    let wc_idx = fields
        .iter()
        .position(|v| v.as_str() == Some("west_cradle"))
        .context("west_cradle index")?;
    let st = values[wc_idx][0].as_array().context("west_cradle[0]")?;
    let (sx, sy, sz) = (
        st[0].as_f64().context("sx")?,
        st[1].as_f64().context("sy")?,
        st[2].as_f64().context("sz")?,
    );
    let inner_z0 = box_json["box"]["inner"][4].as_f64().context("inner[4]")?;
    let outer_z0 = box_json["box"]["outer"][4].as_f64().context("outer[4]")?;

    let span = (MQ6_PIN_COUNT - 1.0) * MQ6_PIN_PITCH / 2.0 + MQ6_PIN_SQ / 2.0;
    let off = MQ6_PCB_X / 2.0 - MQ6_PIN_ROW_INSET;
    let across = MQ6_PIN_SQ / 2.0 + MQ6_HEADER_RELIEF;
    let (card_x, card_y, card_z) = (MQ6_PCB_T, MQ6_PCB_X, MQ6_PCB_Y);
    let press = RUNNING_FIT;
    let grip = MQ6_GRIP.min((card_y - MQ6_CAN_D) / 2.0);

    let (gx0, gx1) = (sx - card_x / 2.0 - press, sx + card_x / 2.0 + press);
    let (px0, px1) = (LIP_FACE_WEST_X, gx1 + MQ6_RAIL_WALL);
    let (zb, zt) = (sz - card_z / 2.0, sz + card_z / 2.0);

    let y_fore_outer = sy - card_y / 2.0 - (press + MQ6_FORE_END_WALL);
    let y_aft_outer = sy + card_y / 2.0 + (press + MQ6_RAIL_WALL);
    let wall_x0 = px0 - 6.0;
    let pad_x1 = px1 + 3.0;
    let pad_y0 = y_fore_outer - 3.0;
    let pad_y1 = y_aft_outer + 3.0;

    let floor_slab = Solid::cuboid(v3(wall_x0, pad_y0, outer_z0), v3(pad_x1, pad_y1, inner_z0));
    let west_wall = Solid::cuboid(v3(wall_x0, pad_y0, outer_z0), v3(px0, pad_y1, zt));
    let mut solid = floor_slab.union(&west_wall)?;

    for into in [1.0_f64, -1.0_f64] {
        let end = sy - into * card_y / 2.0;
        let end_wall = if into > 0.0 { MQ6_FORE_END_WALL } else { MQ6_RAIL_WALL };
        let a = end - into * (press + end_wall);
        let b = end + into * grip;
        let (pa, pb) = (a.min(b), a.max(b));
        let rail = Solid::cuboid(v3(px0 - 0.5, pa, inner_z0 - 0.5), v3(px1, pb, zt));
        solid = solid.union(&rail)?;

        let sa = end - into * press;
        let sb = end + into * (grip + 1.0);
        let (ga, gb) = (sa.min(sb), sa.max(sb));
        let slot = Solid::cuboid(v3(gx0, ga, zb), v3(gx1, gb, zt + 1.0));
        solid = solid.cut(&slot)?;

        if into > 0.0 {
            let hb = (end + (card_y / 2.0 - off + across)).max(gb);
            let header = Solid::cuboid(
                v3(gx1 - 0.1, ga, sz - span - MQ6_HEADER_RELIEF),
                v3(px1 + 1.0, hb, zt + 1.0),
            );
            solid = solid.cut(&header)?;
        }
    }

    let mod_world = [
        [wall_x0, y_fore_outer - 0.5, outer_z0],
        [px1 + 0.5, y_aft_outer + 0.5, zt + 0.5],
    ];
    Ok(place_coupon(solid, mod_world))
}

fn main() -> Result<()> {
    let out = PathBuf::from(OUT_DIR);
    std::fs::create_dir_all(&out)?;
    let colour = [0.16, 0.17, 0.19];

    // 1. F3a: stacked PET-sleeved J1/J2 manifold cradle on 7.4 mm lid pad.
    let bank = cables::manifold_bank();
    let f3a_bounds = bank.stock_bounds(ROOT);
    let f3a_feat = Plane::XZ
        .at(p3(bank.origin) + V3::Y * (bank.span / 2.))
        .extrude(&bank_profile(bank)?, bank.span)?;
    let f3a_world = lid_pad(f3a_bounds).union(&f3a_feat)?;
    let (f3a_solid, f3a_mod) = place_coupon(f3a_world, f3a_bounds);

    // 2-4. F5: three distinct hardened wall cable hook profiles from `cable-sites.json`.
    let sites: Vec<Value> = serde_json::from_str(&std::fs::read_to_string(
        "tools/hsm/assembly-docs/src/wiring/cable-sites.json",
    )?)?;
    let find_site = |id: &str| -> Result<&Value> {
        sites
            .iter()
            .find(|s| s["id"].as_str() == Some(id))
            .with_context(|| format!("missing cable site {id}"))
    };
    let (dc1_solid, dc1_mod) = build_cable_hook_coupon(find_site("dc1-west-pair")?)?;
    let (j11_solid, j11_mod) = build_cable_hook_coupon(find_site("j11-west-ribbon")?)?;
    let (vk_solid, vk_mod) = build_cable_hook_coupon(find_site("vk-positive-east")?)?;

    // 5. F7: complete two-pier MQ-6 gas sensor card cradle.
    let (mq6_solid, mq6_mod) = build_mq6_cradle_coupon()?;

    let items = [
        (
            "f3a-manifold-cradle",
            "Front manifold stacked sleeved-trunk cradle and lid root",
            f3a_solid,
            f3a_mod,
        ),
        (
            "f5-hook-dc1-pair",
            "Cable hook dc1-west-pair (16 AWG pair, 4.0 mm arm) and wall root",
            dc1_solid,
            dc1_mod,
        ),
        (
            "f5-hook-j11-4p",
            "Cable hook j11-west-ribbon (4P 22 AWG, 4.5 mm arm) and wall root",
            j11_solid,
            j11_mod,
        ),
        (
            "f5-hook-vk-single",
            "Cable hook vk-positive-east (14 mm span, 1.60 mm mouth, 4.5 mm arm) and wall root",
            vk_solid,
            vk_mod,
        ),
        (
            "f7-mq6-cradle",
            "MQ-6 gas sensor card cradle piers and west wall/floor root",
            mq6_solid,
            mq6_mod,
        ),
    ];

    let mut native_sha = Map::new();
    let mut pieces_map = Map::new();
    for (name, mod_name, solid, m) in &items {
        let b = solid.bounds();
        let said = write_printed(&out, name, &[Body { name, color: Some(colour), solid }])?;
        println!("{said}");
        println!(
            "  {name}: size {:.2} x {:.2} x {:.2} mm, solid modifier [{:.2}..{:.2}, {:.2}..{:.2}, {:.2}..{:.2}]",
            b.max.x - b.min.x, b.max.y - b.min.y, b.max.z - b.min.z, m[0], m[1], m[2], m[3], m[4], m[5]
        );
        native_sha.insert(
            (*name).into(),
            json!({
                ".step": sha(&out.join(format!("{name}.step")))?,
                ".stl": sha(&out.join(format!("{name}.stl")))?,
            }),
        );
        pieces_map.insert(
            (*name).into(),
            json!([{
                "name": mod_name,
                "machine_bounds_mm": m,
                "applied_source_bounds_mm": m,
                "sparse_infill_density": "100%",
                "sparse_infill_pattern": "zig-zag"
            }]),
        );
    }

    let regions = json!({
        "scope": "100% zig-zag solid infill through every unverified F3a/F5/F7 feature (stacked sleeved-trunk lid cradle, hardened enclosure wall cable hooks, and two-pier MQ-6 card cradle) and its host wall/lid root.",
        "use": "Mark 2 fit and strength coupon plate matching production local solid deposition.",
        "producer": "hardware/print-tests/f3a-f5-f7-fit/coupon.rs",
        "native_artifact_sha256": native_sha,
        "pieces": pieces_map,
    });
    let reg_path = out.join("coupon-solid-regions.json");
    std::fs::write(&reg_path, serde_json::to_string_pretty(&regions)? + "\n")?;
    println!("Wrote {}", reg_path.display());
    Ok(())
}
