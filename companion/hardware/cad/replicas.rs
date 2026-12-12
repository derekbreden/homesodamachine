//! Imported real repository hardware models (Kamoer KPHM600, YYFKGCP magnetic pogo pair, Touch-Flo faucet)
//! and clean analytic replicas per `Glossary.md` ("Replica detail") for all off-the-shelf components & vessels.

use crate::numbers::*;
use anyhow::{Context, Result};
use hsm_kernel::import::{Imported, model, payload};
use hsm_kernel::{Loop, Pen, Plane, Profile, Solid, V2, V3, v2, v3};
use std::path::{Path, PathBuf};

fn repo_root() -> PathBuf {
    Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("../../..")
        .canonicalize()
        .unwrap_or_else(|_| Path::new(env!("CARGO_MANIFEST_DIR")).join("../../.."))
}

// =============================================================================
// 1. REAL REPOSITORY GEOMETRY IMPORTS
// =============================================================================

/// Import real `hardware/reference/kamoer-kphm400/kamoer-kphm400.step.npz`, shifted from its 70×70 case frame
/// (`FRAME = (35.0, 34.0, 0.0)`) so its rotor axis sits at `(x, y)` and flange top at `z_flange_top`.
pub fn import_kamoer_pump(x: f64, y: f64, z_flange_top: f64) -> Result<Vec<(String, [f64; 3], Solid)>> {
    let path = repo_root().join("hardware/reference/kamoer-kphm400/kamoer-kphm400.step.npz");
    let bodies: Vec<Imported> = model(&path)
        .with_context(|| format!("importing Kamoer pump from {}", path.display()))?;
    let shift = v3(x - 35.0, y - 34.0, z_flange_top);
    let mut out = Vec::with_capacity(bodies.len());
    for b in bodies {
        let col = b.color.unwrap_or_else(col_petg_black);
        out.push((b.name, col, b.solid.translate(shift)));
    }
    Ok(out)
}

/// Import real `pogo-4p-female.step.mesh`, oriented with flush gold pads at `Y = POGO_FEMALE_FACE_Y` facing `-Y`.
pub fn import_pogo_female() -> Result<Solid> {
    let path = repo_root().join("hardware/reference/yyfkgcp-pogo-4p/pogo-4p-female.step.mesh");
    let bodies = payload(&path).with_context(|| format!("importing {}", path.display()))?;
    let raw = Solid::compose(&bodies.into_iter().map(|b| b.solid).collect::<Vec<_>>());
    let placed = raw
        .rotate(V3::ZERO, V3::X, 90.0)
        .translate(v3(0.0, POGO_FEMALE_FACE_Y, POGO_Z));
    Ok(placed)
}

/// Import real `pogo-4p-male.step.mesh`, trimming spring pins to exact `0.60 mm` compressed working height (`Z <= 0.39 mm`).
pub fn import_pogo_male() -> Result<Solid> {
    let path = repo_root().join("hardware/reference/yyfkgcp-pogo-4p/pogo-4p-male.step.mesh");
    let bodies = payload(&path).with_context(|| format!("importing {}", path.display()))?;
    let raw = Solid::compose(&bodies.into_iter().map(|b| b.solid).collect::<Vec<_>>());
    let trim_box = Solid::cuboid(v3(-20.0, -10.0, -10.0), v3(20.0, 10.0, 0.39));
    let compressed = raw.intersect(&trim_box)?;
    let placed = compressed
        .rotate(V3::ZERO, V3::X, -90.0)
        .translate(v3(0.0, POGO_MALE_FACE_Y, POGO_Z));
    Ok(placed)
}

/// Import Derek's real Touch-Flo faucet shifted `+8.0 mm` in Z so countertop sits at `Z = 0.0`.
pub fn import_touchflo_faucet() -> Result<Vec<(String, [f64; 3], Solid)>> {
    let root = repo_root();
    let shift = v3(0.0, 0.0, FAUCET_COUNTER_Z_SHIFT);
    let mut out = Vec::new();

    for (rel, prefix) in [
        ("hardware/printed-parts/faucet/faucet-shell/faucet-shell.step.mesh", "touchflo"),
        ("hardware/printed-parts/faucet/above-counter-plate/above-counter-plate.step.mesh", "touchflo"),
        ("hardware/printed-parts/faucet/faucet-display-cover/faucet-display-cover-seated.step.mesh", "touchflo"),
    ] {
        let path = root.join(rel);
        let bodies = payload(&path).with_context(|| format!("importing {}", path.display()))?;
        for b in bodies {
            let col = b.color.unwrap_or_else(col_petgf_black);
            out.push((format!("{prefix}-{}", b.name), col, b.solid.translate(shift)));
        }
    }

    let gasket = Solid::cylinder(V3::ZERO, V3::Z, 28.5, 2.0)?;
    out.push(("touchflo-gasket".to_string(), col_silicone_dark(), gasket));
    Ok(out)
}

// =============================================================================
// 2. CLEAN ANALYTIC ELECTRONICS & OPTICS REPLICAS
// =============================================================================

/// `Raspberry Pi CM4102000` + `Waveshare CM4-IO-BASE-A` (`85×56 mm`) + `40×40×12 mm` vertical finned black heatsink.
pub fn build_cm4_chimney_assembly() -> Result<Vec<(String, [f64; 3], Solid)>> {
    let y0 = CM4_BASE_Y;
    let cz = CM4_BASE_Z_CENTER;

    let carrier = Solid::cuboid(
        v3(-CM4_BASE_W * 0.5, y0, cz - CM4_BASE_H * 0.5),
        v3(CM4_BASE_W * 0.5, y0 + CM4_BASE_T, cz + CM4_BASE_H * 0.5),
    );
    let cm4_y0 = y0 + CM4_BASE_T + 1.5;
    let cm4 = Solid::cuboid(
        v3(-27.5, cm4_y0, cz - 20.0),
        v3(27.5, cm4_y0 + 4.7, cz + 20.0),
    );
    let hs_y0 = cm4_y0 + 4.8;
    let hs_base = Solid::cuboid(
        v3(-HEATSINK_SIZE * 0.5, hs_y0, cz - HEATSINK_SIZE * 0.5),
        v3(HEATSINK_SIZE * 0.5, hs_y0 + 2.5, cz + HEATSINK_SIZE * 0.5),
    );
    let mut hs_parts = vec![hs_base];
    for i in 0..7 {
        let fx = -18.0 + (i as f64) * 6.0;
        hs_parts.push(Solid::cuboid(
            v3(fx - 1.0, hs_y0 + 2.3, cz - HEATSINK_SIZE * 0.5),
            v3(fx + 1.0, hs_y0 + HEATSINK_DEPTH, cz + HEATSINK_SIZE * 0.5),
        ));
    }
    let heatsink = Solid::union_all(&hs_parts)?;
    heatsink.check()?;

    let io_blocks = Solid::union_all(&[
        Solid::cuboid(v3(-36.0, y0 + CM4_BASE_T, cz - 26.0), v3(-29.0, y0 + 9.0, cz - 14.0)),
        Solid::cuboid(v3(29.0, y0 + CM4_BASE_T, cz - 20.0), v3(40.0, y0 + 11.0, cz + 12.0)),
    ])?;

    Ok(vec![
        ("cm4-io-base-a".into(), col_pcb_green(), carrier),
        ("cm4-module".into(), col_pcb_black(), cm4),
        ("cm4-heatsink".into(), col_steel_a36(), heatsink),
        ("cm4-io-headers".into(), col_stainless_316l(), io_blocks),
    ])
}

/// Custom 4-layer `companion-mainboard` (`85 × 65 × 1.6 mm`) mounted vertically in the dry lower rear vault.
pub fn build_companion_mainboard() -> Result<Vec<(String, [f64; 3], Solid)>> {
    let y0 = MAINBOARD_Y;
    let cz = MAINBOARD_Z_CENTER;
    let pcb = Solid::cuboid(
        v3(-MAINBOARD_W * 0.5, y0, cz - MAINBOARD_H * 0.5),
        v3(MAINBOARD_W * 0.5, y0 + MAINBOARD_T, cz + MAINBOARD_H * 0.5),
    );
    let esp32 = Solid::cuboid(
        v3(-32.0, y0 + MAINBOARD_T, cz + 4.0),
        v3(-14.0, y0 + MAINBOARD_T + 3.2, cz + 29.5),
    );
    let cap1 = Solid::cylinder(v3(26.0, y0 + MAINBOARD_T, cz - 14.0), V3::Y, 5.0, 10.5)?;
    let cap2 = Solid::cylinder(v3(26.0, y0 + MAINBOARD_T, cz - 1.0), V3::Y, 5.0, 10.5)?;
    let ind1 = Solid::cuboid(v3(6.0, y0 + MAINBOARD_T, cz + 8.0), v3(13.0, y0 + MAINBOARD_T + 4.0, cz + 15.0));
    let ind2 = Solid::cuboid(v3(6.0, y0 + MAINBOARD_T, cz - 4.0), v3(13.0, y0 + MAINBOARD_T + 4.0, cz + 3.0));
    let term = Solid::cuboid(v3(-10.0, y0 + MAINBOARD_T, cz - 28.0), v3(10.0, y0 + MAINBOARD_T + 10.0, cz - 18.0));
    let comps = Solid::union_all(&[cap1, cap2, ind1, ind2, term])?;

    Ok(vec![
        ("companion-mainboard-pcb".into(), col_pcb_black(), pcb),
        ("companion-mainboard-esp32".into(), col_stainless_316l(), esp32),
        ("companion-mainboard-comps".into(), col_steel_a36(), comps),
    ])
}

/// Rear DC barrel inlet jack (`Same Sky PJ-063AH`) seated in the rear DC pocket bulkhead.
pub fn build_dc_barrel_jack() -> Result<Solid> {
    let body = Solid::cylinder(v3(0.0, BODY_Y_REAR - DC_POCKET_DEPTH - 5.0, DC_JACK_Z), V3::Y, 5.5, 14.0)?;
    let bore = Solid::cylinder(v3(0.0, BODY_Y_REAR - DC_POCKET_DEPTH + 1.0, DC_JACK_Z), V3::Y, 2.8, 9.0)?;
    let pin = Solid::cylinder(v3(0.0, BODY_Y_REAR - DC_POCKET_DEPTH + 1.0, DC_JACK_Z), V3::Y, 1.05, 7.5)?;
    let jack = body.cut(&bore)?.union(&pin)?;
    jack.check()?;
    Ok(jack)
}

/// `TAL220B` 5 kg aluminum shear-beam load cell (`80.0 × 12.7 × 12.7 mm`).
pub fn build_tal220b_load_cell() -> Result<Solid> {
    let beam = Solid::cuboid(
        v3(-LOADCELL_W * 0.5, LOADCELL_Y_FRONT, LOADCELL_Z0),
        v3(LOADCELL_W * 0.5, LOADCELL_Y_REAR, LOADCELL_Z1),
    );
    let yc = (LOADCELL_Y_FRONT + LOADCELL_Y_REAR) * 0.5;
    let zc = (LOADCELL_Z0 + LOADCELL_Z1) * 0.5;
    let c1 = Solid::cylinder(v3(-8.0, yc - 7.5, zc), V3::X, 4.2, 16.0)?;
    let c2 = Solid::cylinder(v3(-8.0, yc + 7.5, zc), V3::X, 4.2, 16.0)?;
    let slot = Solid::cuboid(v3(-8.0, yc - 7.5, zc - 2.0), v3(8.0, yc + 7.5, zc + 2.0));
    let mut cuts = vec![c1, c2, slot];
    for &my in &[-49.0, -64.0] {
        cuts.push(Solid::cylinder(v3(0.0, my, LOADCELL_Z0 - 1.0), V3::Z, 2.5, 15.0)?);
    }
    for &my in &[-104.0, -119.0] {
        cuts.push(Solid::cylinder(v3(0.0, my, LOADCELL_Z0 - 1.0), V3::Z, 2.0, 15.0)?);
    }
    let lc = beam.cut_all(&cuts)?;
    lc.check()?;
    Ok(lc)
}

/// Potted `companion-tray-scale` PCB (`NAU7802SGI`, `34 × 24 × 1.6 mm`).
pub fn build_tray_scale_pcb() -> Result<Solid> {
    let pcb = Solid::cuboid(v3(-17.0, -29.0, 13.0), v3(17.0, -9.0, 15.6));
    let ic = Solid::cuboid(v3(-6.0, -23.0, 15.5), v3(6.0, -15.0, 17.5));
    let s = pcb.union(&ic)?;
    s.check()?;
    Ok(s)
}

/// Front brow UI assembly mounted normal to the 15° brow face:
/// - `Waveshare 1.47"` display offset to `DISPLAY_X = -35.0` (100% clear of 0° nozzle snout sightlines, M-05!)
/// - Non-overlapping `disp_glass` & `disp_screen` (`0.0000 mm³` overlap, m-03!)
/// - Clean revolved `front-on-led` (`X = -68.0`) & `front-amber-led` (`Kingbright WP7113SYC`, `X = +32.0`)
/// - Sealed `E-Switch PV5S64011` IP65 tactile pushbutton (`12 mm` cutout) at `BUTTON_X = +56.0`
pub fn build_front_brow_ui() -> Result<Vec<(String, [f64; 3], Solid)>> {
    let pitch_rad = BROW_PITCH_DEG.to_radians();
    let brow_n = v3(0.0, -pitch_rad.cos(), pitch_rad.sin());
    let brow_plane = Plane::new(v3(0.0, 0.0, BROW_Z0), V3::X, brow_n)?;
    let s_mid = (BROW_CENTER_Z - BROW_Z0) / pitch_rad.cos();
    let mid = brow_plane.shifted(v2(0.0, s_mid));
    let disp_mid = brow_plane.shifted(v2(DISPLAY_X, s_mid));

    // 1. Waveshare 1.47" housing + strictly disjoint glass & active IPS screen (zero overlap / Z-fighting, m-03!)
    let disp_housing = disp_mid
        .offset(-1.82)
        .extrude(&Profile::new(Loop::rounded_rect(V2::ZERO, DISPLAY_W, DISPLAY_H, 5.75)?), -DISPLAY_D)?;
    let disp_glass = disp_mid
        .offset(-1.42)
        .extrude(&Profile::new(Loop::rounded_rect(V2::ZERO, 39.8, 19.8, 3.4)?), -0.36)?;
    let disp_screen = disp_mid
        .offset(-1.20)
        .extrude(&Profile::new(Loop::rounded_rect(V2::ZERO, 32.9, 17.7, 2.0)?), -0.18)?;

    // 2. Shadow-hidden blue ON LED at X = ON_LED_X (-68.0) built via clean single revolve (0 boolean seams, 0 non-manifold edges, m-02!)
    //    Profile in 2D (r, z): axis along +Y (z from 0 at dome apex back to 9.45 at rear base), revolved 360° around r = 0!
    let r_led = 2.45;
    let led_loop = Pen::new(v2(0.0, 0.0))
        .arc_center(v2(0.0, r_led), v2(r_led, r_led), true)
        .line_to(v2(r_led, r_led + 7.0))
        .line_to(v2(0.0, r_led + 7.0))
        .close()?;
    let led_prof = Profile::new(led_loop);
    let led_pt = mid.point(v2(ON_LED_X, 0.0)) - brow_n * 4.35; // Dome tip inset 4.35 mm behind Ø1.5 mm bore!
    // Build revolve plane whose local +y points along -brow_n (inward) and local +x points along +X
    let led_plane = Plane::new(led_pt, V3::X, V3::X.cross(-brow_n).unit())?;
    let on_led = led_plane.revolve(&led_prof, 360.0, v2(0.0, 0.0), v2(0.0, 1.0))?;
    on_led.check()?;

    // 3. Front-brow amber Privacy Activity LED (Kingbright WP7113SYC, Ø5.0 mm) at X = AMBER_LED_X (+32.0)
    let amber_pt = mid.point(v2(AMBER_LED_X, 0.0)) - brow_n * 0.25;
    let amber_plane = Plane::new(amber_pt, V3::X, V3::X.cross(-brow_n).unit())?;
    let amber_led = amber_plane.revolve(&led_prof, 360.0, v2(0.0, 0.0), v2(0.0, 1.0))?;
    amber_led.check()?;

    // 4. E-Switch PV5S64011 IP65 matte-black sealed momentary pushbutton (12.0 mm cutout, Ø15.0 mm flange) at X = BUTTON_X (+56.0)
    let btn_pt = mid.point(v2(BUTTON_X, 0.0));
    let btn_bezel = Solid::cylinder(btn_pt + brow_n * 0.4, -brow_n, 7.5, 2.0)?;
    let btn_cap = Solid::cylinder(btn_pt + brow_n * 1.6, -brow_n, 4.6, 2.0)?;
    let btn_body = Solid::cylinder(btn_pt - brow_n * 1.4, -brow_n, 5.9, 12.0)?;
    let tactile_btn = Solid::union_all(&[btn_bezel, btn_cap, btn_body])?;

    Ok(vec![
        ("waveshare-147-body".into(), col_petg_black(), disp_housing),
        ("waveshare-147-glass".into(), col_glass_dark(), disp_glass),
        ("waveshare-147-screen".into(), col_brand_cobalt(), disp_screen),
        ("front-on-led".into(), col_led_blue(), on_led),
        ("front-amber-led".into(), col_led_amber(), amber_led),
        ("front-tactile-button".into(), col_silicone_dark(), tactile_btn),
    ])
}

/// 2× identical `Raspberry Pi Camera Module 3 Wide` (`25 × 24 × 1.6 mm` tilted PCBs perpendicular to optical axes!)
/// + `companion-optics-ring` seated strictly inside `gooseneck-arm-tip` (zero exposure, zero overlap).
pub fn build_boom_cameras_and_optics(reach: f64) -> Result<Vec<(String, [f64; 3], Solid)>> {
    let tx = TURRET_X;
    let y_tip = TURRET_Y - reach;

    // Cam 1: Overhead canopy (18 mm aft of nozzle, Z_pupil = 272.0, pitched 14° forward)
    let y_cam1 = y_tip + CAM1_AFT_OF_TIP;
    let p1 = CAM1_PITCH_FWD_DEG.to_radians();
    let cam1_axis = v3(0.0, -p1.sin(), -p1.cos());
    let cam1_u = v3(0.0, p1.cos(), -p1.sin());
    let cam1_pcb_center = v3(tx, y_cam1, CAM1_PUPIL_Z) - cam1_axis * 7.2 + cam1_u * 2.0;
    let cam1_plane = Plane::new(cam1_pcb_center, V3::X, -cam1_axis)?;
    let cam1_pcb = cam1_plane.extrude(&Profile::rect(V2::ZERO, CAM_PCB_W, CAM_PCB_H), 1.6)?;
    let cam1_lens = Solid::cylinder(v3(tx, y_cam1, CAM1_PUPIL_Z) - cam1_axis * 7.4, cam1_axis, 5.2, 7.2)?;
    let cam1 = cam1_pcb.union(&cam1_lens)?;

    // Cam 2: Oblique air-gap pod (72 mm aft of nozzle, Z_pupil = 267.4, pitched 38° forward, 100% enclosed!)
    let y_cam2 = y_tip + CAM2_AFT_OF_TIP;
    let p2 = CAM2_PITCH_FWD_DEG.to_radians();
    let cam2_axis = v3(0.0, -p2.sin(), -p2.cos());
    let cam2_u = v3(0.0, p2.cos(), -p2.sin());
    let cam2_pcb_center = v3(tx, y_cam2, CAM2_PUPIL_Z) - cam2_axis * 8.2 + cam2_u * 2.5;
    let cam2_plane = Plane::new(cam2_pcb_center, V3::X, -cam2_axis)?;
    let cam2_pcb = cam2_plane.extrude(&Profile::rect(V2::ZERO, CAM_PCB_W, CAM_PCB_H), 1.6)?;
    let cam2_lens = Solid::cylinder(v3(tx, y_cam2, CAM2_PUPIL_Z) - cam2_axis * 8.4, cam2_axis, 5.2, 8.2)?;
    let cam2 = cam2_pcb.union(&cam2_lens)?;

    // companion-optics-ring (VL53L5CX ToF + VEML7700 + MSM261 mic + 6× 2835 fill LEDs)
    let y_opt = y_tip + OPTICS_RING_AFT_OF_TIP;
    let optics_pcb = Solid::cuboid(
        v3(tx - 10.0, y_opt - 4.8, 267.5),
        v3(tx + 10.0, y_opt + 4.8, 269.5),
    );

    Ok(vec![
        ("cam1-imx708".into(), col_pcb_green(), cam1),
        ("cam2-imx708".into(), col_pcb_green(), cam2),
        ("companion-optics-ring".into(), col_brand_ice(), optics_pcb),
    ])
}

// =============================================================================
// 3. RETAIL 440 mL SODASTREAM BOTTLES & DRINKWARE VESSELS
// =============================================================================

/// Hollow 440 mL SodaStream retail bottle replica (base at `Z = BOTTLE_BASE_Z = 16.0`, centered at `(bx, BAY_Y_CENTER)`).
/// - `is_gen2 = false`: Gen-1 Traditional (`Ø69.9 × 168.0` uncapped, Z = 16.0..184.0)
/// - `is_gen2 = true`:  Gen-2 Clear rPET (`Ø64.8 × 184.0` true un-shrunk height, Z = 16.0..200.0, C-04!)
pub fn build_sodastream_bottle(bx: f64, is_gen2: bool) -> Result<Solid> {
    let cy = BAY_Y_CENTER;
    let z0 = BOTTLE_BASE_Z;
    let (r_body, h_body, h_shoulder, h_total, r_neck_out) = if is_gen2 {
        (GEN2_DIA * 0.5, 134.0, 28.0, GEN2_H_UNCAPPED, GEN2_NECK_DIA * 0.5)
    } else {
        (GEN1_DIA * 0.5, 118.0, 30.0, GEN1_H_UNCAPPED, GEN1_NECK_DIA * 0.5)
    };
    let r_neck_in = 13.5; // Ø27.0 mm neck ID (elastically sealed by Ø38→Ø16 mm 40A silicone bung!)

    let body = Solid::cylinder(v3(bx, cy, z0), V3::Z, r_body, h_body)?;
    let shoulder = Solid::cone(v3(bx, cy, z0 + h_body - 0.1), V3::Z, r_body, r_neck_out, h_shoulder + 0.1)?;
    let neck = Solid::cylinder(
        v3(bx, cy, z0 + h_body + h_shoulder - 0.1),
        V3::Z,
        r_neck_out,
        h_total - (h_body + h_shoulder) + 0.1,
    )?;
    let outer = Solid::union_all(&[body, shoulder, neck])?;

    let inner_body = Solid::cylinder(v3(bx, cy, z0 + 2.0), V3::Z, r_body - 2.0, h_body - 2.0)?;
    let inner_shoulder = Solid::cone(
        v3(bx, cy, z0 + h_body - 0.1),
        V3::Z,
        r_body - 2.0,
        r_neck_in,
        h_shoulder + 0.1,
    )?;
    let inner_neck = Solid::cylinder(
        v3(bx, cy, z0 + h_body + h_shoulder - 0.2),
        V3::Z,
        r_neck_in,
        h_total - (h_body + h_shoulder) + 5.0,
    )?;
    let cavity = Solid::union_all(&[inner_body, inner_shoulder, inner_neck])?;
    let bottle = outer.cut(&cavity)?;
    bottle.check()?;
    Ok(bottle)
}

/// 20 oz Yeti Rambler tumbler (`H = 174.0 mm`, `Ø70` base -> `Ø88` rim) resting on `Z_base` at `(cx, cy)`.
pub fn build_yeti_tumbler(cx: f64, cy: f64, z_base: f64) -> Result<(Solid, Solid)> {
    let lower = Solid::cone(v3(cx, cy, z_base), V3::Z, YETI_BOT_DIA * 0.5, 37.5, 62.0)?;
    let step = Solid::cone(v3(cx, cy, z_base + 61.9), V3::Z, 37.5, 42.5, 16.0)?;
    let upper = Solid::cone(v3(cx, cy, z_base + 77.8), V3::Z, 42.5, YETI_TOP_DIA * 0.5, YETI_H - 86.0)?;
    let body_outer = Solid::union_all(&[lower, step, upper])?;
    let cavity = Solid::cone(v3(cx, cy, z_base + 12.0), V3::Z, 31.0, YETI_TOP_DIA * 0.5 - 3.5, YETI_H)?;
    let body = body_outer.cut(&cavity)?;
    body.check()?;

    let rim_out = Solid::cylinder(v3(cx, cy, z_base + YETI_H - 8.2), V3::Z, YETI_TOP_DIA * 0.5, 8.2)?;
    let rim_in = Solid::cylinder(v3(cx, cy, z_base + YETI_H - 9.0), V3::Z, YETI_TOP_DIA * 0.5 - 3.5, 10.0)?;
    let rim = rim_out.cut(&rim_in)?;
    rim.check()?;
    Ok((body, rim))
}

/// 16 oz Pint Glass (`H = 140.0 mm`, `Ø62` base -> `Ø84` rim) resting on `Z_base` at `(cx, cy)`.
pub fn build_pint_glass(cx: f64, cy: f64, z_base: f64) -> Result<Solid> {
    let outer = Solid::cone(v3(cx, cy, z_base), V3::Z, PINT_BOT_DIA * 0.5, PINT_TOP_DIA * 0.5, PINT_H)?;
    let inner = Solid::cone(
        v3(cx, cy, z_base + 10.0),
        V3::Z,
        PINT_BOT_DIA * 0.5 - 3.0,
        PINT_TOP_DIA * 0.5 - 3.0,
        PINT_H,
    )?;
    let glass = outer.cut(&inner)?;
    glass.check()?;
    Ok(glass)
}
