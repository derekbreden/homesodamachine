//! Four-piece Mark 2 fit and strength coupon plate for the redesigned `foam-cap-lid-top`
//! (`HSM-0020`) features:
//!
//!   1. `f2-flavor-a-corbel`  — 49.1-deg self-supporting V-B wall corbel + single-fixed-jaw 2.00 mm C2 clip (4 mm LLDPE)
//!   2. `f4-flavor-b-plinth`  — 16 mm span, 2.00 mm twin-jaw C2 clip + monolithic west plinth buttress (4 mm LLDPE)
//!   3. `f3a-manifold-cradle` — Stacked round-bundle U-cradle (8.4 mm bore, R4.20 floor, 5.4 mm mouth, 3.0 mm walls, 1.2 mm root feet)
//!   4. `f3b-level-hook`      — Lowered 5-lead level hook (13.30 mm, R1.10 U-floor, +4.5 mm 45-deg east buttress)
//!
//! Every coupon imports its dimensions directly from `hsm_foam_cap_numbers` and emits a matching
//! 100%-solid zig-zag modifier record (`coupon-solid-regions.json`) bound to each piece's STEP and
//! STL SHA-256 so `enclosure-print-prep` slices the exact production deposition on Mark 2.
//!
//!     tools/run -- cargo run --release --locked --manifest-path tools/hsm/sandbox/Cargo.toml --example foam-cap-f2-f4-fit

use anyhow::Result;
use hsm_cold_core_layout::cap::cap_face_z;
use hsm_foam_cap_numbers::{cables, clips, valve};
use hsm_kernel::math::{PI, cos};
use hsm_kernel::part::write_printed;
use hsm_kernel::*;
#[path = "../../printed-parts/cadlib/tube_clip.rs"]
mod tube_clip_profile;
use serde_json::{Map, json};
use sha2::{Digest, Sha256};
use std::path::{Path, PathBuf};
use tube_clip_profile::{Fixed, clip_section};

const OUT_DIR: &str = "hardware/print-tests/foam-cap-f2-f4-fit/parts";
const OVERCUT: f64 = 0.1;
const SEAT_SINK: f64 = 0.1;
const BUTTRESS_TOE: f64 = 0.8;
const LID_THICKNESS: f64 = 7.4;
const ROOT: f64 = 3.0;
const PAD_MARGIN: f64 = 4.0;

fn p3(p: [f64; 3]) -> V3 {
    v3(p[0], p[1], p[2])
}

fn sha(path: &Path) -> Result<String> {
    let bytes = std::fs::read(path)?;
    Ok(Sha256::digest(&bytes).iter().map(|b| format!("{b:02x}")).collect())
}

fn build_flavor_a(c: &clips::Clip, wall: &valve::Wall) -> Result<Solid> {
    let [cx, cy, cz] = c.centre;
    let half = c.span / 2.;
    let x0 = cx - half;
    let wall_aft = wall.bearing[1][1];
    let y_fore_in = cy - (c.radius + c.wing) + OVERCUT;
    let y_aft = cy + clips::FLAVOR_A_FREE_SHIFT + c.radius + c.wing;
    let z_foot = clips::FLAVOR_A_CORBEL_FOOT_Z;
    let z_corbel_top = clips::FLAVOR_A_CORBEL_TOP_Z;
    let nose = c.wing / 2.;
    let z_fore_top = cz - (c.radius + nose) * cos(c.tip_degrees * PI / 180.) + nose;

    let u = p3(c.along).unit();
    let plane = Plane::new(p3(c.centre) - u * half, u.cross(V3::Z), u)?;
    let fixed = Some(Fixed {
        side: 1.0,
        free_wing: c.wing,
        free_shift: clips::FLAVOR_A_FREE_SHIFT,
    });
    let reach = cz - z_foot;
    let clip = plane.extrude(&clip_section(c.radius, c.wing, c.tip_degrees, reach, fixed)?, c.span)?;
    let tie = Plane::YZ.at(v3(x0, 0., 0.)).extrude(
        &Profile::polygon(&[
            v2(wall_aft - OVERCUT, z_foot),
            v2(y_fore_in, z_foot),
            v2(y_fore_in, z_fore_top),
            v2(wall_aft - OVERCUT, z_fore_top),
        ]),
        c.span,
    )?;
    let dy = y_aft - wall_aft;
    let dz = z_corbel_top - z_foot;
    let trim = Plane::YZ.at(v3(x0 - OVERCUT, 0., 0.)).extrude(
        &Profile::polygon(&[
            v2(wall_aft, z_foot),
            v2(y_aft + 1., z_foot + dz * (dy + 1.) / dy),
            v2(y_aft + 1., z_foot - 2.),
            v2(wall_aft - 1., z_foot - 2.),
            v2(wall_aft - 1., z_foot - dz / dy),
        ]),
        c.span + 2. * OVERCUT,
    )?;
    clip.union(&tie)?.cut(&trim)
}

fn build_flavor_b(c: &clips::Clip) -> Result<Solid> {
    let [cx, cy, cz] = c.centre;
    let half = c.span / 2.;
    let u = p3(c.along).unit();
    let plane = Plane::new(p3(c.centre) - u * half, u.cross(V3::Z), u)?;
    let clip = plane.extrude(
        &clip_section(c.radius, c.wing, c.tip_degrees, cz - cap_face_z() + OVERCUT, None)?,
        c.span,
    )?;
    let x_west_jaw = cx - (c.radius + c.wing);
    let x_foot = clips::FLAVOR_B_WEST_FOOT_X;
    let z_face = cap_face_z();
    let z_top = clips::FLAVOR_B_PLINTH_TOP_Z;
    let buttress = Plane::XZ.at(v3(0., cy + half, 0.)).extrude(
        &Profile::polygon(&[
            v2(x_foot, z_face - OVERCUT),
            v2(x_west_jaw + OVERCUT, z_face - OVERCUT),
            v2(x_west_jaw + OVERCUT, z_top),
            v2(x_west_jaw, z_top),
            v2(x_foot, z_face + BUTTRESS_TOE),
        ]),
        c.span,
    )?;
    clip.union(&buttress)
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

fn hook_profile(s: &cables::Hook) -> Result<Profile> {
    let (stock, depth, floor, crown, beak) = (s.stock, s.seat_depth, s.floor, s.crown, s.beak);
    let r = depth / 2.;
    let inner = stock + depth;
    let width = 2. * stock + depth;
    let roof = floor + s.seat_height;
    let top = roof + crown + beak;
    let buttress = s.east_buttress;
    let mut pen = Pen::new(v2(0., -SEAT_SINK)).line_to(v2(width + buttress, -SEAT_SINK));
    if buttress > 1e-6 {
        pen = pen
            .line_to(v2(width + buttress, BUTTRESS_TOE))
            .line_to(v2(width, BUTTRESS_TOE + buttress));
    }
    pen = pen
        .line_to(v2(width, top))
        .line_to(v2(inner, top))
        .line_to(v2(inner - beak, top - beak))
        .line_to(v2(inner - beak, roof))
        .line_to(v2(inner, roof))
        .line_to(v2(inner, floor + r))
        .arc_through(v2(stock + r, floor), v2(stock, floor + r))?
        .line_to(v2(stock, top))
        .line_to(v2(0., top));
    Ok(Profile::new(pen.close()?))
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

fn lid_pad(bounds: [[f64; 3]; 2]) -> Solid {
    let z_face = cap_face_z();
    Solid::cuboid(
        v3(bounds[0][0] - PAD_MARGIN, bounds[0][1] - PAD_MARGIN, z_face - LID_THICKNESS),
        v3(bounds[1][0] + PAD_MARGIN, bounds[1][1] + PAD_MARGIN, z_face),
    )
}

fn main() -> Result<()> {
    let out = PathBuf::from(OUT_DIR);
    std::fs::create_dir_all(&out)?;
    let colour = [0.16, 0.17, 0.19];

    // 1. F2: flavor_a corbel on mini solid V-B wall stub (21.0 mm tall matching V-B top Z=299.65).
    let wall = valve::wall();
    let fa_clip = clips::flavor_a();
    let vb_stub_z0 = wall.bearing[1][2] - 21.0;
    let vb_stub = Solid::cuboid(
        v3(wall.bearing[0][0], wall.bearing[1][1] - 11.5, vb_stub_z0),
        v3(wall.bearing[1][0], wall.bearing[1][1], wall.bearing[1][2]),
    );
    let f2_world = vb_stub.union(&build_flavor_a(&fa_clip, &wall)?)?;
    let (f2_solid, f2_mod) = place_coupon(f2_world, clips::flavor_a_stock_bounds(ROOT));

    // 2. F4: flavor_b 16 mm clip + monolithic west plinth on 7.4 mm lid pad.
    let fb_clip = clips::flavor_b();
    let fb_bounds = clips::flavor_b_stock_bounds(ROOT);
    let f4_world = lid_pad(fb_bounds).union(&build_flavor_b(&fb_clip)?)?;
    let (f4_solid, f4_mod) = place_coupon(f4_world, fb_bounds);

    // 3. F3a: stacked round-bundle PET-sleeved U-cradle on 7.4 mm lid pad.
    let bank = cables::manifold_bank();
    let f3a_bounds = bank.stock_bounds(ROOT);
    let f3a_feat = Plane::XZ
        .at(p3(bank.origin) + V3::Y * (bank.span / 2.))
        .extrude(&bank_profile(bank)?, bank.span)?;
    let f3a_world = lid_pad(f3a_bounds).union(&f3a_feat)?;
    let (f3a_solid, f3a_mod) = place_coupon(f3a_world, f3a_bounds);

    // 4. F3b: lowered 5-lead level hook + 4.5 mm east buttress on 7.4 mm lid pad.
    let hook = cables::level_hook();
    let f3b_bounds = hook.stock_bounds(ROOT);
    let f3b_feat = Plane::XZ
        .at(p3(hook.origin) + V3::Y * (hook.span / 2.))
        .extrude(&hook_profile(&hook)?, hook.span)?;
    let f3b_world = lid_pad(f3b_bounds).union(&f3b_feat)?;
    let (f3b_solid, f3b_mod) = place_coupon(f3b_world, f3b_bounds);

    let items = [
        ("f2-flavor-a-corbel", "Flavor A 49.1-deg corbel and V-B wall root", f2_solid, f2_mod),
        ("f4-flavor-b-plinth", "Flavor B 16 mm clip, west plinth and lid root", f4_solid, f4_mod),
        ("f3a-manifold-cradle", "Front manifold stacked sleeved-trunk cradle and lid root", f3a_solid, f3a_mod),
        ("f3b-level-hook", "Rear level-wire hook, 4.5 mm east buttress and lid root", f3b_solid, f3b_mod),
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
        "scope": "100% zig-zag solid infill through each redesigned foam-cap-lid-top feature (F2, F3a stacked sleeved-trunk cradle, F3b, F4) and 3 mm into its wall or lid pad root.",
        "use": "Mark 2 fit and strength coupon plate matching production foam-cap-lid-top local deposition.",
        "producer": "hardware/print-tests/foam-cap-f2-f4-fit/coupon.rs",
        "native_artifact_sha256": native_sha,
        "pieces": pieces_map,
    });
    let reg_path = out.join("coupon-solid-regions.json");
    std::fs::write(&reg_path, serde_json::to_string_pretty(&regions)? + "\n")?;
    println!("Wrote {}", reg_path.display());
    Ok(())
}
