//! Standalone fit coupon for the redesigned Flying-Fish MQ-6 gas sensor card cradle on
//! `enclosure-front-bottom` (`quadrants/floor.rs::west_cradle`, calibrated from Canon C044):
//!
//!   - Aft pier (`+Y`): full-height closed C-channel (1.75 mm grip clearing the offset Ø19 mm
//!     sensor collar, six 6.1 mm back pins, and aft 0805 SMD resistors; 3.0 mm aft end wall).
//!   - Fore pier (`-Y`): lower 4.5 mm full-capture U-slot (`Z3.0..7.5`, 3.0 mm grip clearing
//!     the header shroud, west solder tails, 4 right-angle pins, and blue 3362P trimmer pot)
//!     topped by a 5.0 mm fore end-stop wall ending flush at `X = -81.65` and `Y = 38.05` so
//!     the right-angle 4-pin header exits straight forward (`-Y`) without bending pins.
//!
//! Prints support-free in exact front-bottom floor-down orientation with 100% zig-zag solid
//! infill through both piers and their west-wall/floor roots.
//!
//!     tools/run -- cargo run --release --locked --manifest-path tools/hsm/sandbox/Cargo.toml --example mq6-cradle-fit

use anyhow::{Context, Result};
use hsm_kernel::part::write_printed;
use hsm_kernel::*;
use serde_json::{Map, Value, json};
use sha2::{Digest, Sha256};
use std::path::{Path, PathBuf};

const OUT_DIR: &str = "hardware/print-tests/mq6-cradle-fit/parts";

// Production constants matching `hardware/printed-parts/enclosure/enclosure/quadrants/floor.rs`
// and `hardware/printed-parts/enclosure/enclosure/numbers/shell.rs`.
const MQ6_PCB_X: f64 = 32.0;
const MQ6_PCB_Y: f64 = 20.0;
const MQ6_PCB_T: f64 = 1.6;
const MQ6_RAIL_WALL: f64 = 3.0;
const MQ6_FORE_END_WALL: f64 = 5.0;
const MQ6_AFT_GRIP: f64 = 1.75;
const MQ6_FORE_GRIP: f64 = 3.0;
const MQ6_FORE_LOWER_H: f64 = 4.5;
const RUNNING_FIT: f64 = 0.25;
const LIP_FACE_WEST_X: f64 = -98.5;

fn sha(path: &Path) -> Result<String> {
    let bytes = std::fs::read(path)?;
    Ok(Sha256::digest(&bytes).iter().map(|b| format!("{b:02x}")).collect())
}

fn place_coupon(solid: Solid, mod_world: [[f64; 3]; 2]) -> (Solid, [f64; 6]) {
    let b = solid.bounds();
    let dx = -(b.min.x + b.max.x) / 2.0;
    let dy = -(b.min.y + b.max.y) / 2.0;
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

fn main() -> Result<()> {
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

    let (card_x, card_y, card_z) = (MQ6_PCB_T, MQ6_PCB_X, MQ6_PCB_Y);
    let press = RUNNING_FIT;
    let (gx0, gx1) = (sx - card_x / 2.0 - press, sx + card_x / 2.0 + press);
    let (px0, px1) = (LIP_FACE_WEST_X, gx1 + MQ6_RAIL_WALL);
    let (zb, zt) = (sz - card_z / 2.0, sz + card_z / 2.0);

    let fore_end = sy - card_y / 2.0;
    let fore_pa = fore_end - press - MQ6_FORE_END_WALL;
    let fore_slot_y0 = fore_end - press;
    let fore_pb = fore_end + MQ6_FORE_GRIP;
    let z_step = zb + MQ6_FORE_LOWER_H;

    let aft_end = sy + card_y / 2.0;
    let aft_pa = aft_end - MQ6_AFT_GRIP;
    let aft_pb = aft_end + press + MQ6_RAIL_WALL;

    let wall_x0 = px0 - 6.0;
    let pad_x1 = px1 + 3.0;
    let pad_y0 = fore_pa - 3.0;
    let pad_y1 = aft_pb + 3.0;

    let floor_slab = Solid::cuboid(v3(wall_x0, pad_y0, outer_z0), v3(pad_x1, pad_y1, inner_z0));
    let west_wall = Solid::cuboid(v3(wall_x0, pad_y0, outer_z0), v3(px0, pad_y1, zt));

    let aft_rail = Solid::cuboid(v3(px0 - 0.5, aft_pa, inner_z0 - 0.5), v3(px1, aft_pb, zt));
    let fore_lower = Solid::cuboid(v3(px0 - 0.5, fore_pa, inner_z0 - 0.5), v3(px1, fore_pb, z_step));
    let fore_upper = Solid::cuboid(v3(px0 - 0.5, fore_pa, z_step - 0.1), v3(gx1, fore_slot_y0, zt));

    let mut solid = floor_slab
        .union(&west_wall)?
        .union(&aft_rail)?
        .union(&fore_lower)?
        .union(&fore_upper)?;

    let aft_slot = Solid::cuboid(v3(gx0, aft_pa - 1.0, zb), v3(gx1, aft_end + press, zt + 1.0));
    let fore_slot = Solid::cuboid(v3(gx0, fore_slot_y0, zb), v3(gx1, fore_pb + 1.0, z_step + 0.1));
    solid = solid.cut(&aft_slot)?.cut(&fore_slot)?;

    let mod_world = [
        [wall_x0, fore_pa - 0.5, outer_z0],
        [px1 + 0.5, aft_pb + 0.5, zt + 0.5],
    ];
    let (shifted, m) = place_coupon(solid, mod_world);

    let out = PathBuf::from(OUT_DIR);
    std::fs::create_dir_all(&out)?;
    let colour = [0.16, 0.17, 0.19];
    let name = "mq6-cradle-fit";
    let b = shifted.bounds();
    let said = write_printed(&out, name, &[Body { name, color: Some(colour), solid: &shifted }])?;
    println!("{said}");
    println!(
        "  {name}: size {:.2} x {:.2} x {:.2} mm, solid modifier [{:.2}..{:.2}, {:.2}..{:.2}, {:.2}..{:.2}]",
        b.max.x - b.min.x, b.max.y - b.min.y, b.max.z - b.min.z, m[0], m[1], m[2], m[3], m[4], m[5]
    );

    let mut native_sha = Map::new();
    native_sha.insert(
        name.into(),
        json!({
            ".step": sha(&out.join(format!("{name}.step")))?,
            ".stl": sha(&out.join(format!("{name}.stl")))?,
        }),
    );
    let mut pieces_map = Map::new();
    pieces_map.insert(
        name.into(),
        json!([{
            "name": "MQ-6 gas sensor card cradle piers and west wall/floor root",
            "machine_bounds_mm": m,
            "applied_source_bounds_mm": m,
            "sparse_infill_density": "100%",
            "sparse_infill_pattern": "zig-zag"
        }]),
    );
    let regions = json!({
        "scope": "100% zig-zag solid infill through the redesigned Flying-Fish MQ-6 cradle piers and their west-wall/floor roots.",
        "use": "Fast standalone bench fit coupon matching production enclosure-front-bottom local solid deposition.",
        "producer": "hardware/print-tests/mq6-cradle-fit/coupon.rs",
        "native_artifact_sha256": native_sha,
        "pieces": pieces_map,
    });
    let reg_path = out.join("coupon-solid-regions.json");
    std::fs::write(&reg_path, serde_json::to_string_pretty(&regions)? + "\n")?;
    println!("Wrote {}", reg_path.display());
    Ok(())
}
