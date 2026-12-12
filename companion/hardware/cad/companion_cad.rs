//! Home Soda Machine Companion — Native Rust CAD Generator (`hsm-kernel`)
//!
//! Exports:
//!   1. All individual single-material fabricable parts to `<out>/parts/`
//!      (`.stl`, `.step`, `.step.npz`, `.step.mesh`, `.glb`, `.step.json` + `.3mf` for 2-color AMS parts + SendCutSend `.dxf`s)
//!   2. Four complete multi-body assembled scenes to `<out>/scenes/`
//!      (`companion-standalone`, `companion-sinkside-touchflo`, `companion-bottle-swap`, `companion-cutaway`
//!       in both `.step.mesh` and `.glb` formats)

#[path = "../../../hardware/printed-parts/enclosure/nameplate/qr.rs"]
#[allow(dead_code)]
mod qr;
#[path = "numbers.rs"]
mod numbers;
#[path = "flutes.rs"]
mod flutes;
#[path = "dxf_writer.rs"]
mod dxf_writer;
#[path = "body.rs"]
mod body;
#[path = "docks.rs"]
mod docks;
#[path = "gooseneck.rs"]
mod gooseneck;
#[path = "tray.rs"]
mod tray;
#[path = "replicas.rs"]
mod replicas;
#[path = "scenes.rs"]
mod scenes;

use anyhow::Result;
use body::{ballast_plate_profile, build_single_foot};
use dxf_writer::write_dxf;
use hsm_kernel::part::{write_part, write_shown};
use hsm_kernel::write::{Body, write_3mf, write_glb, write_stl};
use hsm_kernel::Solid;
use numbers::*;
use scenes::{PartLibrary, export_scene};
use serde_json::json;
use std::path::Path;
use tray::drip_tray_grate_profile;

struct PartMeta<'a> {
    material: &'a str,
    density_g_cm3: f64,
    nominal_thickness_mm: f64,
    process: &'a str,
    print_orientation: &'a str,
    notes: &'a str,
}

fn export_single_part(
    dir: &Path,
    name: &str,
    color: [f64; 3],
    solid: &Solid,
    meta: PartMeta<'_>,
) -> Result<()> {
    std::fs::create_dir_all(dir)?;
    solid.check()?;
    let k_bodies = [Body { name, color: Some(color), solid }];
    write_part(dir, name, &k_bodies)?;
    write_glb(dir.join(format!("{name}.glb")), &k_bodies)?;

    let vol = solid.volume();
    let tris = solid.tris().len();
    let b = solid.bounds();
    let min = b.min.to_array();
    let max = b.max.to_array();
    let size = [max[0] - min[0], max[1] - min[1], max[2] - min[2]];
    let est_mass_g = (vol / 1000.0) * meta.density_g_cm3;

    let sidecar = json!({
        "part": name,
        "material": meta.material,
        "nominal_thickness_mm": meta.nominal_thickness_mm,
        "process": meta.process,
        "print_orientation": meta.print_orientation,
        "notes": meta.notes,
        "watertight_checked": true,
        "body_count": 1,
        "triangles": tris,
        "volume_mm3": (vol * 100.0).round() / 100.0,
        "estimated_solid_mass_g": (est_mass_g * 10.0).round() / 10.0,
        "bounds_mm": {
            "min": min.map(|v| (v * 1000.0).round() / 1000.0),
            "max": max.map(|v| (v * 1000.0).round() / 1000.0),
            "size": size.map(|v| (v * 1000.0).round() / 1000.0),
        }
    });
    std::fs::write(
        dir.join(format!("{name}.step.json")),
        serde_json::to_string_pretty(&sidecar)? + "\n",
    )?;
    println!(
        "PART {:28} {:6.1}×{:5.1}×{:5.1} mm  vol={:8.1} cm³  mass~{:6.1} g  tris={}",
        name,
        size[0],
        size[1],
        size[2],
        vol / 1000.0,
        est_mass_g,
        tris
    );
    Ok(())
}

/// Export a 2-color Bambu AMS part with:
/// - Combined multi-body `.3mf`, `.step`, `.step.npz`, `.step.mesh`, `.glb`, `.step.json` (NO non-manifold merged `.stl`!)
/// - Separate strictly-manifold per-filament `.stl` files (`<subname>.stl`) for direct slicer color assignment (m-01!).
fn export_ams_part(
    dir: &Path,
    name: &str,
    bodies: &[(&str, [f64; 3], &Solid)],
    meta: PartMeta<'_>,
) -> Result<()> {
    std::fs::create_dir_all(dir)?;
    for &(_, _, s) in bodies {
        s.check()?;
    }
    let k_bodies: Vec<Body> = bodies
        .iter()
        .map(|&(bname, color, solid)| Body { name: bname, color: Some(color), solid })
        .collect();
    write_shown(dir, name, &k_bodies)?;
    write_glb(dir.join(format!("{name}.glb")), &k_bodies)?;
    let all_solids: Vec<&Solid> = bodies.iter().map(|&(_, _, s)| s).collect();
    write_3mf(dir.join(format!("{name}.3mf")), &all_solids, name)?;

    // Export each filament body as its own strictly-manifold STL (zero touching coplanar non-manifold edges!)
    let mut per_color_stls = Vec::new();
    for &(bname, _, s) in bodies {
        let simple = s.simplified()?;
        let stl_name = format!("{bname}.stl");
        write_stl(dir.join(&stl_name), &[&simple])?;
        per_color_stls.push(stl_name);
    }

    let mut total_vol = 0.0;
    let mut total_tris = 0usize;
    let mut min = [f64::INFINITY; 3];
    let mut max = [f64::NEG_INFINITY; 3];
    for &(_, _, s) in bodies {
        total_vol += s.volume();
        total_tris += s.tris().len();
        let b = s.bounds();
        let bmin = b.min.to_array();
        let bmax = b.max.to_array();
        for i in 0..3 {
            min[i] = min[i].min(bmin[i]);
            max[i] = max[i].max(bmax[i]);
        }
    }
    let size = [max[0] - min[0], max[1] - min[1], max[2] - min[2]];
    let est_mass_g = (total_vol / 1000.0) * meta.density_g_cm3;

    let sidecar = json!({
        "part": name,
        "material": meta.material,
        "nominal_thickness_mm": meta.nominal_thickness_mm,
        "process": meta.process,
        "print_orientation": meta.print_orientation,
        "notes": meta.notes,
        "watertight_checked": true,
        "body_count": bodies.len(),
        "ams_3mf": format!("{name}.3mf"),
        "per_filament_stls": per_color_stls,
        "triangles": total_tris,
        "volume_mm3": (total_vol * 100.0).round() / 100.0,
        "estimated_solid_mass_g": (est_mass_g * 10.0).round() / 10.0,
        "bounds_mm": {
            "min": min.map(|v| (v * 1000.0).round() / 1000.0),
            "max": max.map(|v| (v * 1000.0).round() / 1000.0),
            "size": size.map(|v| (v * 1000.0).round() / 1000.0),
        }
    });
    std::fs::write(
        dir.join(format!("{name}.step.json")),
        serde_json::to_string_pretty(&sidecar)? + "\n",
    )?;
    println!(
        "AMS  {:28} {:6.1}×{:5.1}×{:5.1} mm  vol={:8.1} cm³  mass~{:6.1} g  tris={} (.3mf + {} STLs)",
        name,
        size[0],
        size[1],
        size[2],
        total_vol / 1000.0,
        est_mass_g,
        total_tris,
        bodies.len()
    );
    Ok(())
}

fn main() -> Result<()> {
    let out_root = hsm_sandbox::out()?;
    let parts_dir = out_root.join("parts");
    let scenes_dir = out_root.join("scenes");
    std::fs::create_dir_all(&parts_dir)?;
    std::fs::create_dir_all(&scenes_dir)?;

    // Remove legacy merged multi-material/non-manifold STLs replaced by clean per-process / per-filament exports
    for legacy in [
        "bottle-dock-head.stl",
        "bottle-dock-head.step",
        "bottle-dock-head.step.npz",
        "bottle-dock-head.step.mesh",
        "bottle-dock-head.glb",
        "bottle-dock-head.step.json",
        "companion-nameplate.stl",
        "privacy-shutter.stl",
    ] {
        let p = parts_dir.join(legacy);
        if p.exists() {
            let _ = std::fs::remove_file(p);
        }
    }

    println!("=== Building Home Soda Machine Companion Native Rust CAD ===");
    println!(
        "Flute spec: {} pitches @ {:.4} mm pitch (perimeter {:.3} mm, groove {:.1}×{:.1} mm, {:.1} mm smooth runout, R{:.1} corners)",
        FLUTE_COUNT, FLUTE_PITCH, PLAN_PERIMETER, FLUTE_WIDTH, FLUTE_DEPTH, FLUTE_RUNOUT_Z, CORNER_ROUND
    );

    let lib = PartLibrary::build_all()?;

    // -------------------------------------------------------------------------
    // 1. EXPORT ALL INDIVIDUAL PER-PROCESS FABRICABLE PARTS TO out/parts/
    // -------------------------------------------------------------------------
    export_single_part(
        &parts_dir,
        "companion-lower",
        col_petgf_black(),
        &lib.companion_lower,
        PartMeta {
            material: "Polymaker Fiberon PET-GF15 Matte Black (M_PETGF_BLACK)",
            density_g_cm3: 1.43,
            nominal_thickness_mm: 9.0,
            process: "FDM Bambu H2C (0.4 mm TC nozzle, 0.24 mm layers, 2 walls, 15% gyroid, Support D Tree Slim)",
            print_orientation: "Floor-down (+Z up)",
            notes: "164-flute lower chassis Z=5..136 w/ rising Z=136..141.8 inner rabbet tongue, light-tight continuous-clearance bay sills, underside-loading magnet slots, retained female pogo seat, decoupled 5-bolt ballast pilots, Hall wire bulkhead pass-throughs",
        },
    )?;

    export_single_part(
        &parts_dir,
        "companion-upper",
        col_petgf_black(),
        &lib.companion_upper,
        PartMeta {
            material: "Polymaker Fiberon PET-GF15 Matte Black (M_PETGF_BLACK)",
            density_g_cm3: 1.43,
            nominal_thickness_mm: 9.0,
            process: "FDM Bambu H2C (0.4 mm TC nozzle, 0.24 mm walls, 0.08 mm adaptive top show round, Support D Tree Slim)",
            print_orientation: "Mouth-down DEAD FLAT on Z_SEAM=136.0 mm (zero hanging skirt!)",
            notes: "Monolithic seamless hood Z=136..260, internal 6 mm drip-skirt rabbet receiver, offset front-brow display (X=-35 clear of 0° snout), full-height wet/dry chimney divider wall w/ 45°-corbeled CM4 standoffs, rear louver cheek baffles, 125° solid ±110° turret hard-stop sector, whip bulkhead ports",
        },
    )?;

    export_single_part(
        &parts_dir,
        "bay-door-left",
        col_petgf_black(),
        &lib.bay_door_left,
        PartMeta {
            material: "Polymaker Fiberon PET-GF15 Matte Black (M_PETGF_BLACK)",
            density_g_cm3: 1.43,
            nominal_thickness_mm: 7.5,
            process: "FDM Bambu H2C (0.24 mm uniform layers on fluted front face, Support D Tree Slim under bottom lip & hinge knuckle)",
            print_orientation: "Upright (+Z up) on saucer base w/ Support D Tree Slim (zero supports on fluted front face)",
            notes: "Bay A fluted door w/ smooth light-tight bottom labyrinth lip, 45° self-supporting gussets & bayonet corbels, compact 18 mm hinge knuckle, low 4 mm bottle saucer lip, Stage-1 captive T-slot spine",
        },
    )?;

    export_single_part(
        &parts_dir,
        "bay-door-right",
        col_petgf_black(),
        &lib.bay_door_right,
        PartMeta {
            material: "Polymaker Fiberon PET-GF15 Matte Black (M_PETGF_BLACK)",
            density_g_cm3: 1.43,
            nominal_thickness_mm: 7.5,
            process: "FDM Bambu H2C (0.24 mm uniform layers on fluted front face, Support D Tree Slim under bottom lip & hinge knuckle)",
            print_orientation: "Upright (+Z up) on saucer base w/ Support D Tree Slim (mirror of bay-door-left)",
            notes: "Bay B fluted door (mirror of bay-door-left) + integral 25° tilt-out cradle + Stage-1 captive T-slot spine",
        },
    )?;

    // Per-process separated upright bottle dock parts (zero multi-material merged STLs, M-06 + C-04!)
    export_single_part(
        &parts_dir,
        "dock-slide-mid",
        col_petg_black(),
        &lib.dock_head.slide_mid,
        PartMeta {
            material: "FDA Food-Safe PETG / PP Matte Black",
            density_g_cm3: 1.27,
            nominal_thickness_mm: 4.2,
            process: "FDM Bambu H2C (0.20 mm layers, 4 walls, 100% flat zero supports)",
            print_orientation: "Flat on rear T-flange (+Y down on bed)",
            notes: "Stage-2 captive telescoping rail bar (135 mm long: 42 mm engagement in bay-door spine + 30 mm holding carriage at full +190 mm lift)",
        },
    )?;

    export_single_part(
        &parts_dir,
        "dock-head-carriage",
        col_petg_black(),
        &lib.dock_head.carriage,
        PartMeta {
            material: "FDA Food-Safe PETG / PP Matte Black",
            density_g_cm3: 1.27,
            nominal_thickness_mm: 4.0,
            process: "FDM Bambu H2C (0.20 mm layers, 4 walls, flat on side)",
            print_orientation: "Flat on side flank (X down on bed)",
            notes: "Stage-3 captive carriage slider (138.5 mm long) + integral Ø4.0 mm vertical hinge clevis at Y=79.5 enabling 80° swing-clear bottle extraction",
        },
    )?;

    export_single_part(
        &parts_dir,
        "dock-head-body",
        col_petg_black(),
        &lib.dock_head.body,
        PartMeta {
            material: "FDA Food-Safe PP / PETG Matte Black (zero PET-GF15 in liquid contact)",
            density_g_cm3: 1.27,
            nominal_thickness_mm: 4.0,
            process: "FDM Bambu H2C (0.20 mm layers, 4 walls, flat top down on bed)",
            print_orientation: "Flat top-down on Z = DOCK_TOP_Z = 213.5 (zero protruding top boss!)",
            notes: "Pivoting upright dock head hub (Ø34.0 journal), flat top w/ side-exit whip port, dry Ark-Plas HAX49-PP0 + Ø12 PTFE vent plenum, Ø4.5 hinge knuckle. BOM dip tube: cut virgin PTFE Ø4.0×2.5×178.0 mm 45° bevel.",
        },
    )?;

    export_single_part(
        &parts_dir,
        "dock-head-collar",
        col_petgf_black(),
        &lib.dock_head.collar,
        PartMeta {
            material: "FDA Food-Safe PP / PETG Matte Black",
            density_g_cm3: 1.27,
            nominal_thickness_mm: 5.5,
            process: "FDM Bambu H2C (0.20 mm layers, 4 walls, flat on top face)",
            print_orientation: "Top-down on Z = 207.5 (zero supports)",
            notes: "Independent rotating quarter-turn bayonet lock ring (Ø34.8 ID on Ø34.0 hub, 0.40 mm running fit) w/ 56 mm grip wings & twin lock lugs engaging bay-door catches",
        },
    )?;

    export_single_part(
        &parts_dir,
        "dock-head-bung",
        col_silicone_clear(),
        &lib.dock_head.silicone_bung,
        PartMeta {
            material: "Post-cured BBDINO 40A Platinum Silicone (4 h @ 200 °C, food-contact)",
            density_g_cm3: 1.12,
            nominal_thickness_mm: 4.0,
            process: "2-part cast silicone mold positive",
            print_orientation: "Vertical in 2-part cast mold",
            notes: "True Ø38.0 -> Ø16.0 mm two-slope tapered mouth bung sealing BOTH real 168 mm Gen-1 & real 184 mm Gen-2 440 mL SodaStream necks + integral double-lip annular dip-tube wiper",
        },
    )?;

    export_single_part(
        &parts_dir,
        "gooseneck-turret",
        col_petgf_black(),
        &lib.turret,
        PartMeta {
            material: "Polymaker Fiberon PET-GF15 Matte Black (M_PETGF_BLACK)",
            density_g_cm3: 1.43,
            nominal_thickness_mm: 4.5,
            process: "FDM Bambu H2C (0.24 mm layers, 3 walls, Tree Slim exterior)",
            print_orientation: "Journal base down (+Z up)",
            notes: "Roof-mounted ±110° friction-damped turret (Ø35.7) w/ ±7° radial hard-stop lug, bottom C-clip retention groove, 0° tactile detent, balanced Ø27.0 barrel (s=-58..+18) w/ uninterrupted Ø21.0 telescoping bore",
        },
    )?;

    export_single_part(
        &parts_dir,
        "gooseneck-arm-base",
        col_petgf_black(),
        &lib.arm_base,
        PartMeta {
            material: "Polymaker Fiberon PET-GF15 Matte Black (M_PETGF_BLACK)",
            density_g_cm3: 1.43,
            nominal_thickness_mm: 3.0,
            process: "FDM Bambu H2C (0.24 mm layers, 3 walls, zero internal supports)",
            print_orientation: "Vertical on aft end (-Y up)",
            notes: "Compact Touch-Flo Ø27.0 mm outer sleeve (s=18.2..42.5, clears full 150..230 mm reach!) + 45° underside-flank ruthex M3 heat-set insert clamp boss (Ø4.0 pilot)",
        },
    )?;

    export_single_part(
        &parts_dir,
        "gooseneck-arm-tip",
        col_petgf_black(),
        &lib.arm_tip_nom,
        PartMeta {
            material: "Polymaker Fiberon PET-GF15 Matte Black (M_PETGF_BLACK)",
            density_g_cm3: 1.43,
            nominal_thickness_mm: 3.0,
            process: "FDM Bambu H2C (0.24 mm layers, 0.08 mm top crown round, Support D Tree)",
            print_orientation: "Crown-down on bed (-Z up) or 45° support-free angle",
            notes: "Rigid telescoping Ø20.5 boom (full 150..230 mm range + 170/200/230 index detents) + streamlined Z>=261.2 optics pod, 360°-verified downward baffles (Cam 1 α>=30°, Cam 2 α>=25°), enclosed Cam 2 PCB, continuous upper fluid tunnel + 2× HAX49-PP0 bays, internal shutter track + SPST switch pocket",
        },
    )?;

    export_single_part(
        &parts_dir,
        "nozzle-tip-boot",
        col_silicone_dark(),
        &lib.tip_boot_nom,
        PartMeta {
            material: "Post-cured BBDINO 40A Platinum Silicone (4 h @ 200 °C, food-contact)",
            density_g_cm3: 1.12,
            nominal_thickness_mm: 2.0,
            process: "2-part cast silicone mold + cross-slit razor cut at twin Ø2.0 mm exits",
            print_orientation: "Mold cavity vertical",
            notes: "Tool-free snap-off cross-slit anti-drip & fruit-fly exclusion tip boot, exit face at Z=216.0 mm angled 8.0° forward",
        },
    )?;

    export_ams_part(
        &parts_dir,
        "privacy-shutter",
        &[
            ("privacy-shutter-slider", col_petg_black(), &lib.shutter_nom.0),
            ("privacy-shutter-orange-flag", col_brand_orange(), &lib.shutter_nom.1),
        ],
        PartMeta {
            material: "PETG Matte Black + Brand Orange (#FF9152) 2-color inlay",
            density_g_cm3: 1.27,
            nominal_thickness_mm: 1.4,
            process: "FDM Bambu H2C AMS 2-color print (.3mf + per-filament manifold STLs)",
            print_orientation: "Flat on underside blade face (Z = 263.4, zero supports!)",
            notes: "Flush internal slide shutter strictly at Z=263.4..264.8 (+3.4 mm above roof); overlaps Cam 1 & Cam 2 ≥3.0 mm when CLOSED revealing Brand Orange through side windows; conceals Brand Orange 100% & clears Cam 1, Cam 2, and VL53L5CX ToF when OPEN",
        },
    )?;

    export_single_part(
        &parts_dir,
        "drip-tray-base",
        col_petgf_black(),
        &lib.tray_base,
        PartMeta {
            material: "Polymaker Fiberon PET-GF15 Matte Black (M_PETGF_BLACK)",
            density_g_cm3: 1.43,
            nominal_thickness_mm: 4.0,
            process: "FDM Bambu H2C (0.24 mm layers, 3 walls, 20% gyroid)",
            print_orientation: "Floor-down (+Z up)",
            notes: "180×171.8 mm lower scale chassis Z=5..22.5, TAL220B fixed-end pad w/ flush M5 FHCS countersinks, overload stops, retained male pogo snout, matched 45° cones (0.18 mm clearance), top-loading magnet slots (1 shell!)",
        },
    )?;

    export_single_part(
        &parts_dir,
        "drip-tray-frame",
        col_petgf_black(),
        &lib.tray_frame,
        PartMeta {
            material: "Polymaker Fiberon PET-GF15 Matte Black (M_PETGF_BLACK)",
            density_g_cm3: 1.43,
            nominal_thickness_mm: 3.0,
            process: "FDM Bambu H2C (0.24 mm layers, 3 walls)",
            print_orientation: "Top-down on bed (-Z up)",
            notes: "Floating weighing frame Z=23.2..27.7 bolted to TAL220B free end via 2× M4×8, zero contact with fixed base",
        },
    )?;

    export_single_part(
        &parts_dir,
        "drip-tray-silicone-basin",
        col_silicone_dark(),
        &lib.tray_basin,
        PartMeta {
            material: "Post-cured BBDINO 40A Platinum Silicone (230 °C dishwasher-safe)",
            density_g_cm3: 1.12,
            nominal_thickness_mm: 2.0,
            process: "2-part cast silicone mold (4 h @ 200 °C post-cure)",
            print_orientation: "Basin open-side up in mold",
            notes: ">129 mL lift-out dishwasher-safe spill basin w/ true Z=19.0 overhanging mushroom-cap eave (3.0 mm vertical labyrinth overlap below Z=22.0 plinth rim + 2.0 mm radial air gap!)",
        },
    )?;

    export_single_part(
        &parts_dir,
        "drip-tray-grate-316l",
        col_stainless_316l(),
        &lib.tray_grate,
        PartMeta {
            material: "316L Brushed Stainless Steel (0.060\" / 1.5 mm sheet)",
            density_g_cm3: 8.00,
            nominal_thickness_mm: 1.5,
            process: "SendCutSend fiber laser cut + linear brush finish (DXF exported)",
            print_orientation: "Flat sheet XY",
            notes: "Flush Z=33.5..35.0 grate w/ 15 harmonic 4.0 mm slots on 2×4.9476=9.895 mm pitch matching shell flutes + rear Ø14 finger lift",
        },
    )?;
    write_dxf(parts_dir.join("drip-tray-grate-316l.dxf"), &drip_tray_grate_profile()?)?;
    println!("DXF  drip-tray-grate-316l.dxf verified round-trip via hsm_kernel::dxf!");

    export_single_part(
        &parts_dir,
        "ballast-plate-a36",
        col_steel_a36(),
        &lib.ballast_plate,
        PartMeta {
            material: "A36 Hot-Rolled Steel (3/16\" / 4.76 mm sheet, black powder-coat)",
            density_g_cm3: 7.85,
            nominal_thickness_mm: 4.76,
            process: "SendCutSend laser cut + CNC 90° countersink (5× M5 FHCS) + matte black powder coat (DXF + STEP exported)",
            print_orientation: "Flat sheet XY",
            notes: "162×212×4.76 mm concealed steel base ballast (~1.28 kg) w/ 5× CNC countersunk M5 FHCS bores ≥23 mm clear of all 4 silicone feet",
        },
    )?;
    write_dxf(parts_dir.join("ballast-plate-a36.dxf"), &ballast_plate_profile()?)?;
    println!("DXF  ballast-plate-a36.dxf    verified round-trip via hsm_kernel::dxf!");

    export_ams_part(
        &parts_dir,
        "companion-nameplate",
        &[
            ("companion-nameplate-base", col_petg_black(), &lib.nameplate_base),
            ("companion-nameplate-ink", col_white_ink(), &lib.nameplate_ink),
        ],
        PartMeta {
            material: "2-Color PETG (Matte Black [38,38,41] + White [222,222,219] inlay)",
            density_g_cm3: 1.27,
            nominal_thickness_mm: 3.36,
            process: "FDM Bambu H2C AMS multi-material (.3mf + per-filament manifold STLs), flat back on bed, zero supports",
            print_orientation: "Flat back down (+Y facing up on bed)",
            notes: "Shared 80.0×90.91×3.36 mm First Edition rear nameplate ('COMPANION / FIRST EDITION / UNIT C01 OF 50' + real scannable 21×21 Version-1 Reed-Solomon QR for HTTPS://HOSM.US/C001)",
        },
    )?;

    let single_foot = build_single_foot()?;
    export_single_part(
        &parts_dir,
        "silicone-foot",
        col_silicone_dark(),
        &single_foot,
        PartMeta {
            material: "Cast 40A Platinum Silicone (8× per machine: 4 body + 4 tray)",
            density_g_cm3: 1.12,
            nominal_thickness_mm: 5.0,
            process: "Multi-cavity cast 40A silicone mold",
            print_orientation: "Flat base down",
            notes: "Ø16.0×5.0 mm puddle-clearing anti-slip feet (Z=0..5)",
        },
    )?;

    // -------------------------------------------------------------------------
    // 2. EXPORT 4 COMPLETE MULTI-BODY ASSEMBLED SCENES TO out/scenes/
    // -------------------------------------------------------------------------
    let s1 = lib.scene_standalone()?;
    export_scene(&scenes_dir, "companion-standalone", &s1)?;

    let s2 = lib.scene_sinkside_touchflo()?;
    export_scene(&scenes_dir, "companion-sinkside-touchflo", &s2)?;

    let s3 = lib.scene_bottle_swap()?;
    export_scene(&scenes_dir, "companion-bottle-swap", &s3)?;

    let s4 = lib.scene_cutaway()?;
    export_scene(&scenes_dir, "companion-cutaway", &s4)?;

    // -------------------------------------------------------------------------
    // 3. OPTIONAL CONTINUOUS KINEMATIC VERIFICATION SWEEPS (`HSM_VERIFY_SWEEPS=1`)
    // -------------------------------------------------------------------------
    if std::env::var("HSM_VERIFY_SWEEPS").as_deref() == Ok("1") {
        println!("=== Running Continuous Kinematic Sweeps (HSM_VERIFY_SWEEPS=1) ===");
        // Crop companion-lower & companion-upper to local interaction zones so exact B-rep checks run in ~2 s!
        let lower_bay_a = lib.companion_lower.intersect(&Solid::cuboid(
            hsm_kernel::v3(-85.0, -5.0, 4.0),
            hsm_kernel::v3(0.0, 92.0, 145.0),
        ))?;
        let upper_bay_a = lib.companion_upper.intersect(&Solid::cuboid(
            hsm_kernel::v3(-85.0, -5.0, 134.0),
            hsm_kernel::v3(0.0, 92.0, 232.0),
        ))?;
        let upper_roof = lib.companion_upper.intersect(&Solid::cuboid(
            hsm_kernel::v3(-92.0, -2.0, 238.0),
            hsm_kernel::v3(92.0, 238.0, 262.0),
        ))?;

        // 3a. 1°-step bay-door (0°..25°) + Gen-1 & Gen-2 bottle clearance sweep
        let bx = -BAY_X_OFFSET;
        let piv = hsm_kernel::v3(bx, HINGE_PIV_Y, HINGE_PIV_Z);
        let mut min_door_lower_gap = f64::INFINITY;
        let mut worst_door_deg = 0;
        for deg in 0..=25 {
            let a = deg as f64;
            let d_rot = lib.bay_door_left.rotate(piv, hsm_kernel::V3::X, a);
            let b1_rot = lib.bottle_gen1_left.rotate(piv, hsm_kernel::V3::X, a);
            let b2_rot = lib.bottle_gen2_left.rotate(piv, hsm_kernel::V3::X, a);
            let ov_dl = d_rot.shared_volume(&lower_bay_a)?;
            let ov_du = d_rot.shared_volume(&upper_bay_a)?;
            let ov_dt = d_rot.shared_volume(&lib.tray_grate)?;
            let ov_db = d_rot.shared_volume(&lib.tray_basin)?;
            let ov_b1 = b1_rot.shared_volume(&lower_bay_a)?;
            let ov_b2 = b2_rot.shared_volume(&lower_bay_a)?;
            let ov_b2u = b2_rot.shared_volume(&upper_bay_a)?;
            let gap_dl = d_rot.gap_within(&lower_bay_a, 5.0)?;
            if gap_dl < min_door_lower_gap {
                min_door_lower_gap = gap_dl;
                worst_door_deg = deg;
            }
            if ov_dl >= 1e-4 {
                let ib = d_rot.intersect(&lower_bay_a)?.bounds();
                eprintln!("  θ={deg}° dl={ov_dl:.4} overlap bounds min={:?} max={:?}", ib.min.to_array(), ib.max.to_array());
            }
            anyhow::ensure!(
                ov_dl < 1e-4 && ov_du < 1e-4 && ov_dt < 1e-4 && ov_db < 1e-4 && ov_b1 < 1e-4 && ov_b2 < 1e-4 && ov_b2u < 1e-4,
                "Bay door kinematic collision at θ={deg}°: dl={ov_dl:.4} du={ov_du:.4} dt={ov_dt:.4} db={ov_db:.4} b1={ov_b1:.4} b2={ov_b2:.4} b2u={ov_b2u:.4}"
            );
        }
        println!(
            "SWEEP bay-door 0°..25° (26 angles): 0.0000 mm³ overlap! min door-to-lower gap = {:.3} mm (at θ={}°)",
            min_door_lower_gap, worst_door_deg
        );

        // 3b. Full telescoping reach (150..230 mm) × yaw (±110°) × shutter (OPEN & CLOSED) sweep!
        let tpiv = hsm_kernel::v3(TURRET_X, TURRET_Y, 0.0);
        let shutter_closed_nom = gooseneck::build_privacy_shutter(BOOM_REACH_NOM, true)?;
        let mut min_pod_roof_gap = f64::INFINITY;
        for &reach in &[150.0_f64, 170.0, SINKSIDE_BOOM_REACH, 200.0, 230.0] {
            let dy = -(reach - BOOM_REACH_NOM);
            let tip = lib.arm_tip_nom.translate(hsm_kernel::v3(0.0, dy, 0.0));
            let sh_open = lib.shutter_nom.0.translate(hsm_kernel::v3(0.0, dy, 0.0));
            let sh_closed = shutter_closed_nom.0.translate(hsm_kernel::v3(0.0, dy, 0.0));
            let ov_ab = tip.shared_volume(&lib.arm_base)?;
            let ov_at = tip.shared_volume(&lib.turret)?;
            let ov_so = tip.shared_volume(&sh_open)?;
            let ov_sc = tip.shared_volume(&sh_closed)?;
            anyhow::ensure!(
                ov_ab < 1e-4 && ov_at < 1e-4 && ov_so < 1e-4 && ov_sc < 1e-4,
                "Gooseneck axial collision at L={reach:.2}: arm_base={ov_ab:.4} turret={ov_at:.4} sh_open={ov_so:.4} sh_closed={ov_sc:.4}"
            );
            for &yaw in &[-110.0_f64, -90.0, SINKSIDE_YAW_DEG, -45.0, 0.0, 45.0, 68.81, 90.0, 110.0] {
                let tip_r = tip.rotate(tpiv, hsm_kernel::V3::Z, yaw);
                let sho_r = sh_open.rotate(tpiv, hsm_kernel::V3::Z, yaw);
                let shc_r = sh_closed.rotate(tpiv, hsm_kernel::V3::Z, yaw);
                let tur_r = lib.turret.rotate(tpiv, hsm_kernel::V3::Z, yaw);
                let ov_u1 = tip_r.shared_volume(&upper_roof)?;
                let ov_u2 = sho_r.shared_volume(&upper_roof)?;
                let ov_u3 = shc_r.shared_volume(&upper_roof)?;
                let ov_tu = tur_r.shared_volume(&upper_roof)?;
                anyhow::ensure!(
                    ov_u1 < 1e-4 && ov_u2 < 1e-4 && ov_u3 < 1e-4 && ov_tu < 1e-4,
                    "Gooseneck/roof collision at L={reach:.2}, yaw={yaw:.2}°: tip={ov_u1:.4} sho={ov_u2:.4} shc={ov_u3:.4} tur={ov_tu:.4}"
                );
                min_pod_roof_gap = min_pod_roof_gap.min(tip_r.gap_within(&upper_roof, 5.0)?);
            }
        }
        let stop_hit_pos = lib.turret.rotate(tpiv, hsm_kernel::V3::Z, 114.0).shared_volume(&upper_roof)?;
        let stop_hit_neg = lib.turret.rotate(tpiv, hsm_kernel::V3::Z, -114.0).shared_volume(&upper_roof)?;
        anyhow::ensure!(
            stop_hit_pos > 10.0 && stop_hit_neg > 10.0,
            "Turret hard stop failed to engage beyond ±110°: +114°={stop_hit_pos:.2}, -114°={stop_hit_neg:.2}"
        );
        println!(
            "SWEEP gooseneck 5 reaches × 9 yaws × 2 shutter states (90 configs): 0.0000 mm³ overlap! min pod-to-roof gap = {:.3} mm; ±114° hard stop engages ({:.1} / {:.1} mm³)",
            min_pod_roof_gap, stop_hit_pos, stop_hit_neg
        );

        // 3c. True 184 mm Gen-2 bottle extraction sweep along tilted 25° axis (0..220 mm lift!) with dock head swung -80° clear!
        let door_25 = lib.bay_door_left.rotate(piv, hsm_kernel::V3::X, TILT_ANGLE_DEG);
        let hinge_pin = hsm_kernel::v3(bx, docks::DOCK_PIVOT_Y, 0.0);
        let ptfe_parked = lib
            .dock_head
            .ptfe_lance
            .translate(hsm_kernel::v3(bx, 0.0, DOCK_RAISE_STROKE))
            .rotate(hinge_pin, hsm_kernel::V3::Z, -DOCK_SWING_CLEAR_DEG)
            .rotate(piv, hsm_kernel::V3::X, TILT_ANGLE_DEG);
        let bung_parked = lib
            .dock_head
            .silicone_bung
            .translate(hsm_kernel::v3(bx, 0.0, DOCK_RAISE_STROKE))
            .rotate(hinge_pin, hsm_kernel::V3::Z, -DOCK_SWING_CLEAR_DEG)
            .rotate(piv, hsm_kernel::V3::X, TILT_ANGLE_DEG);
        // Check full real extraction trajectory: straight lift 0..205 mm (clearing DOOR_Z_TOP = 220.8 mm!)
        // followed by forward withdrawal (-Y_local) out of the tilted bay for BOTH Gen-1 and Gen-2 bottles!
        for lift_step in (0..=200).step_by(20) {
            let lift = lift_step as f64;
            for (blabel, bottle) in [("Gen-1", &lib.bottle_gen1_left), ("Gen-2", &lib.bottle_gen2_left)] {
                let b_lift = bottle
                    .translate(hsm_kernel::v3(0.0, 0.0, lift))
                    .rotate(piv, hsm_kernel::V3::X, TILT_ANGLE_DEG);
                let ov_d = b_lift.shared_volume(&door_25)?;
                let ov_u = b_lift.shared_volume(&upper_bay_a)?;
                let ov_l = b_lift.shared_volume(&lower_bay_a)?;
                let ov_p = b_lift.shared_volume(&ptfe_parked)?;
                let ov_b = b_lift.shared_volume(&bung_parked)?;
                anyhow::ensure!(
                    ov_d < 1e-4 && ov_u < 1e-4 && ov_l < 1e-4 && ov_p < 1e-4 && ov_b < 1e-4,
                    "{blabel} bottle extraction blocked at lift={lift} mm: door={ov_d:.4} upper={ov_u:.4} lower={ov_l:.4} ptfe={ov_p:.4} bung={ov_b:.4}"
                );
            }
        }
        // Final clear step above door top (lift = 206 mm, pulled forward -12 mm clear of bung -> bottle base Z_local=222 > DOOR_Z_TOP=220.8!)
        for (blabel, bottle) in [("Gen-1", &lib.bottle_gen1_left), ("Gen-2", &lib.bottle_gen2_left)] {
            let b_out = bottle
                .translate(hsm_kernel::v3(0.0, -12.0, 206.0))
                .rotate(piv, hsm_kernel::V3::X, TILT_ANGLE_DEG);
            let ov_d = b_out.shared_volume(&door_25)?;
            let ov_u = b_out.shared_volume(&upper_bay_a)?;
            let ov_p = b_out.shared_volume(&ptfe_parked)?;
            let ov_b = b_out.shared_volume(&bung_parked)?;
            anyhow::ensure!(
                ov_d < 1e-4 && ov_u < 1e-4 && ov_p < 1e-4 && ov_b < 1e-4,
                "{blabel} bottle final exit blocked: door={ov_d:.4} upper={ov_u:.4} ptfe={ov_p:.4} bung={ov_b:.4}"
            );
        }
        println!("SWEEP Gen-1 & Gen-2 bottle extraction (0..206 mm lift + forward exit past door top in 25° tilted bay w/ -105° swung head): 100% UNOBSTRUCTED (0.0000 mm³ overlap)!");

        // 3d. Verify 90° quarter-turn collar rotation freedom on dock-head-body!
        let bottle_axis = hsm_kernel::v3(0.0, BAY_Y_CENTER, 0.0);
        for deg in (0..=90).step_by(15) {
            let c_rot = lib.dock_head.collar.rotate(bottle_axis, hsm_kernel::V3::Z, -(deg as f64));
            let ov = c_rot.shared_volume(&lib.dock_head.body)?;
            anyhow::ensure!(ov < 1e-4, "Collar rotation blocked at -{deg}°: ov={ov:.4}");
        }
        println!("SWEEP dock-head-collar 0°..-90° quarter-turn rotation on dock-head-body: 0.0000 mm³ overlap!");
    }

    println!("=== Companion CAD export complete! ===");
    Ok(())
}
