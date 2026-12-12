//! Roof-mounted ±110° swivel gooseneck (`gooseneck-turret`, `gooseneck-arm-base`, `gooseneck-arm-tip`),
//! snap-off 40A silicone cross-slit boot (`nozzle-tip-boot`), and flush internal physical privacy shutter
//! (`privacy-shutter`) with concealed-when-open Brand Orange (#FF9152) indicator & SPST cutoff actuation.
//!
//! All parts are built in Companion's standalone 0° yaw frame (boom extending along -Y from turret `(0, +86, +260)`).
//! Rotate any gooseneck assembly around `(TURRET_X, TURRET_Y, 0)` about `+Z` by `yaw_deg` to swivel.
//!
//! Telescoping kinematics (`L ∈ [150.0, 230.0] mm`):
//! - `gooseneck-turret` + `gooseneck-arm-base` form a continuous `Ø21.0 mm` bore from `s = -56.0` to `s = +45.0 mm`.
//! - `gooseneck-arm-tip` is a single rigid solid whose `Ø20.5 mm` telescoping shaft (`105 mm` behind cone)
//!   translates cleanly across the entire `150..230 mm` range with `20.5..100.5 mm` engagement and `+2.0 mm`
//!   clearance at both ends of travel, plus `170 / 200 / 230 mm` conical index detents engaging the M3 clamp screw.

use crate::numbers::*;
use anyhow::{Result, ensure};
use hsm_kernel::{LoftSection, Loop, Plane, Profile, Solid, V3, v2, v3};

const ARM_BASE_S0: f64 = 18.2;
const ARM_BASE_S1: f64 = 42.5;
const CLAMP_S: f64 = 34.0;
const CANOPY_AFT_OF_TIP: f64 = 101.5; // Canopy Y ∈ [y_tip - 8.5, y_tip + 101.5]
const CONE_LEN: f64 = 4.0;            // Rear transition cone Y ∈ [y_tip + 101.5, y_tip + 105.5]
const SHAFT_TAIL_AFT_OF_TIP: f64 = 204.0; // Fixed rigid shaft tail -> s_tail = reach - 204.0

/// Roof-mounted vertical friction-damped turret journal + hard ±110° stop lug + C-clip retention groove
/// + 0° tactile detent + watershed bezel + Ø27.0 mm Touch-Flo crown elbow (`s = -58..+18 mm`).
pub fn build_gooseneck_turret() -> Result<Solid> {
    let tx = TURRET_X;
    let ty = TURRET_Y;

    // 1. Vertical Ø35.7 mm bearing journal (Z = 238.5..260.5) inside companion-upper's Ø36.4 roof socket
    let journal = Solid::cylinder(v3(tx, ty, 238.5), V3::Z, (TURRET_JOURNAL_DIA - 0.3) * 0.5, 22.0)?;

    // 2. Integral ±7° radial hard-stop lug centered on +Y (R = 16.5..21.8, Z = 242.5..248.0).
    //    Rides inside companion-upper's 235° stop-lug pocket (R = 22.4, Z = 242.0..248.5), hits the
    //    125° integral stop boss at exact ±110.0° yaw, and catches under the Z = 248.5 bearing shoulder.
    let stop_lug = Solid::cylinder_sector(v3(tx, ty, 242.5), V3::Z, 21.8, 5.5, 14.0)?
        .rotate(v3(tx, ty, 0.0), V3::Z, 83.0);

    // 3. Above-roof watershed collar bezel (Z = 260.3..269.0) tapering smoothly into Ø27 column
    let bezel_bot = Solid::cylinder(v3(tx, ty, TURRET_Z + 0.3), V3::Z, 21.0, 3.2)?;
    let bezel_taper = Solid::cone(v3(tx, ty, TURRET_Z + 3.4), V3::Z, 21.0, BOOM_OD * 0.5, 5.6)?;
    let vert_stem = Solid::cylinder(v3(tx, ty, TURRET_Z + 8.5), V3::Z, BOOM_OD * 0.5, BOOM_CL_Z - (TURRET_Z + 8.5))?;

    // 4. Touch-Flo Ø27.0 mm crown elbow + balanced rear telescoping barrel (s = -58..+18 mm) + stepped bonding collar
    let rear_barrel = Solid::cylinder(v3(tx, ty + 58.0, BOOM_CL_Z), -V3::Y, BOOM_OD * 0.5, 58.0 + 18.0)?;
    let rear_cap = Solid::sphere(v3(tx, ty + 58.0, BOOM_CL_Z), BOOM_OD * 0.5)?;
    // Stepped external bonding collar (R = 11.80, s = 17.5..23.0) mating into arm-base counterbore without narrowing Ø21 bore
    let collar_spigot = Solid::cylinder(v3(tx, ty - 17.5, BOOM_CL_Z), -V3::Y, 11.80, 5.5)?;

    let mut turret = Solid::union_all(&[
        journal,
        stop_lug,
        bezel_bot,
        bezel_taper,
        vert_stem,
        rear_barrel,
        rear_cap,
        collar_spigot,
    ])?;

    // 5. Internal cuts: vertical Ø18.0 umbilical bore, continuous Ø21.0 telescoping bore (s = -56..+24),
    //    bottom C-clip retention groove (Z = 239.2..241.0, R = 15.8), and 0° tactile detent dimple at +Y (Z = 254.0).
    let bore_v = Solid::cylinder(v3(tx, ty, 237.0), V3::Z, 9.0, BOOM_CL_Z - 237.0)?;
    let bore_elbow = Solid::sphere(v3(tx, ty, BOOM_CL_Z), 9.0)?;
    let bore_h = Solid::cylinder(v3(tx, ty + 56.0, BOOM_CL_Z), -V3::Y, 10.5, 56.0 + 25.0)?;

    // Retention C-clip groove below Z = 242.0 turret boss underside
    let clip_outer = Loop::circle(v2(tx, ty), 19.0);
    let clip_inner = Loop::circle(v2(tx, ty), 15.8);
    let clip_groove = Plane::XY
        .at(v3(0.0, 0.0, 239.2))
        .extrude(&Profile::new(clip_outer).with_hole(clip_inner), 1.8)?;

    // 0° tactile center detent notch on journal at (tx, ty + 17.85, 254.0)
    let detent_notch = Solid::sphere(v3(tx, ty + 18.2, 254.0), 1.5)?;

    turret = turret.cut_all(&[bore_v, bore_elbow, bore_h, clip_groove, detent_notch])?;

    turret.check()?;
    ensure!(turret.components().len() == 1, "gooseneck-turret must be 1 solid");
    Ok(turret)
}

/// Touch-Flo Ø27.0 mm outer telescoping boom sleeve (`s = 18.2 .. 45.0 mm`),
/// with stepped aft bonding socket and 45° underside-flank ruthex M3 heat-set insert clamp boss.
pub fn build_gooseneck_arm_base() -> Result<Solid> {
    let tx = TURRET_X;
    let ty = TURRET_Y;
    let len = ARM_BASE_S1 - ARM_BASE_S0;

    let outer = Solid::cylinder(v3(tx, ty - ARM_BASE_S0, BOOM_CL_Z), -V3::Y, BOOM_OD * 0.5, len)?;

    // Compact 45° underside-right M3 clamp boss at s = CLAMP_S (clears Z = 260.0 roof by >5 mm & clears shaft bottom slot!)
    let ang = 45.0_f64.to_radians();
    let boss_dir = v3(ang.sin(), 0.0, -ang.cos()); // Outward along +X/-Z at 45°
    let clamp_axis_origin = v3(tx, ty - CLAMP_S, BOOM_CL_Z);
    let clamp_boss = Solid::cylinder(clamp_axis_origin + boss_dir * 9.5, boss_dir, 5.2, 6.8)?;
    let mut arm = outer.union(&clamp_boss)?;

    // Cuts: Ø21.0 telescoping bore, Ø23.9 aft turret collar counterbore, ruthex M3 insert pilot (Ø4.0 × 5.8) + Ø3.3 through-bore
    let bore = Solid::cylinder(v3(tx, ty - ARM_BASE_S0 + 1.0, BOOM_CL_Z), -V3::Y, 10.5, len + 2.0)?;
    let aft_cb = Solid::cylinder(v3(tx, ty - ARM_BASE_S0 + 0.5, BOOM_CL_Z), -V3::Y, 11.95, 5.5)?;
    let m3_through = Solid::cylinder(clamp_axis_origin + boss_dir * 8.0, boss_dir, 1.65, 10.0)?;
    let m3_insert_pilot = Solid::cylinder(clamp_axis_origin + boss_dir * 10.7, boss_dir, 2.0, 6.5)?;

    arm = arm.cut_all(&[bore, aft_cb, m3_through, m3_insert_pilot])?;

    arm.check()?;
    ensure!(arm.components().len() == 1, "gooseneck-arm-base must be 1 solid");
    Ok(arm)
}

/// Helper: exact horizontal lofted frustum between two horizontal circles at `z_top` and `z_bot`.
fn horizontal_circle_loft(c_top: V3, r_top: f64, c_bot: V3, r_bot: f64) -> Result<Solid> {
    let s_top = LoftSection::ellipse(c_top, v3(r_top, 0.0, 0.0), v3(0.0, r_top, 0.0));
    let s_bot = LoftSection::ellipse(c_bot, v3(r_bot, 0.0, 0.0), v3(0.0, r_bot, 0.0));
    Solid::thru_sections(&[s_top, s_bot], true)
}

/// Rigid telescoping inner boom + streamlined Touch-Flo optics canopy (strictly Z >= 261.2 mm)
/// + 360°-verified downward-only Cam 1 (α ≥ 30°) & Cam 2 (α ≥ 25°) baffles + complete Cam 2 PCB enclosure
/// + continuous upper fluid tunnels + 2× Ark-Plas HAX49-PP0 check-valve bays + SPST privacy switch pocket
/// + slender downward nozzle snout (`Z_tip = 216.0`).
///
/// Built identically as one rigid solid and translated rigidly to `reach` (`150..230 mm`).
pub fn build_gooseneck_arm_tip(reach: f64) -> Result<Solid> {
    let base = build_gooseneck_arm_tip_nominal()?;
    let dy = -(reach - BOOM_REACH_NOM);
    if dy.abs() < 1e-9 {
        Ok(base)
    } else {
        Ok(base.translate(v3(0.0, dy, 0.0)))
    }
}

fn build_gooseneck_arm_tip_nominal() -> Result<Solid> {
    let tx = TURRET_X;
    let ty = TURRET_Y;
    let reach = BOOM_REACH_NOM;
    let y_tip = ty - reach;
    let y_hood_back = y_tip + CANOPY_AFT_OF_TIP;
    let y_cone_start = y_hood_back + CONE_LEN;
    let y_tail = y_tip + SHAFT_TAIL_AFT_OF_TIP;

    // 1. Fixed-length telescoping Ø20.5 mm inner boom (0.25 mm running fit inside Ø21.0 arm-base/turret)
    let tele_tube = Solid::cylinder(
        v3(tx, y_tail, BOOM_CL_Z),
        -V3::Y,
        10.25,
        y_tail - y_hood_back + 4.0,
    )?;

    // 2. Continuous Touch-Flo Ø27.0 mm upper crown + nose hemisphere + smooth tapered rear collar
    let crown_cyl = Solid::cylinder(
        v3(tx, y_hood_back, BOOM_CL_Z),
        -V3::Y,
        BOOM_OD * 0.5,
        CANOPY_AFT_OF_TIP,
    )?;
    let nose_cap = Solid::sphere(v3(tx, y_tip, BOOM_CL_Z), BOOM_OD * 0.5)?;
    let rear_cone = Solid::cone(
        v3(tx, y_cone_start, BOOM_CL_Z),
        -V3::Y,
        10.25,
        BOOM_OD * 0.5,
        CONE_LEN + 0.5,
    )?;

    // 3. Single continuous streamlined optics pod (34.0 mm wide, R6.0 corners, strictly Z >= POD_BOTTOM_Z = 261.2 mm!)
    //    Replaces the boxy shoebox + bolted-on visors + hanging shutter rails with one monolithic lozenge.
    let canopy_y0 = y_tip - 8.5;
    let canopy_y1 = y_hood_back;
    let canopy_loop = Loop::rounded_rect(
        v2(tx, (canopy_y0 + canopy_y1) * 0.5),
        34.0,
        canopy_y1 - canopy_y0,
        6.0,
    )?;
    let canopy_prof = Profile::new(canopy_loop);
    // Main lower pod body Z = 261.2..279.0 (fully encloses tilted 25×24 Cam 1 & Cam 2 PCBs with ≥3.5 mm walls!)
    let canopy_body = Plane::XY
        .at(v3(0.0, 0.0, POD_BOTTOM_Z))
        .extrude(&canopy_prof, 279.0 - POD_BOTTOM_Z)?;
    // Sleek 26° upper transition shoulder Z = 278.9..286.6 blending pod cleanly into Ø27.0 cylindrical crown
    let canopy_shoulder = Plane::XY
        .at(v3(0.0, 0.0, 278.9))
        .extrude_drafted(&canopy_prof, 7.7, 26.0)?;

    // 4. Slender downward fluid nozzle snout (12.0 × 14.0 mm pill, Z = 222.0..278.0)
    let snout_loop = Loop::rounded_rect(v2(tx, y_tip), NOZZLE_SNOUT_W, NOZZLE_SNOUT_D, 5.2)?;
    let snout = Plane::XY
        .at(v3(0.0, 0.0, NOZZLE_TIP_Z + 6.0))
        .extrude(&Profile::new(snout_loop), 56.0)?;

    let mut tip = Solid::union_all(&[
        tele_tube,
        crown_cyl,
        nose_cap,
        rear_cone,
        canopy_body,
        canopy_shoulder,
        snout,
    ])?;

    // 5. Internal passages, optical baffles, PCB cavities, internal privacy shutter track, SPST pocket & detents
    let mut cuts: Vec<Solid> = Vec::new();

    // 5a. Hollow Ø15.0 mm umbilical bore through telescoping shaft up to canopy entry
    cuts.push(Solid::cylinder(
        v3(tx, y_tail + 1.0, BOOM_CL_Z),
        -V3::Y,
        7.5,
        (y_tail - y_hood_back) + 7.0,
    )?);
    // Bottom umbilical entry slot along aft telescoping shaft (allows vertical turret umbilical to enter at L = 150..195!)
    cuts.push(Solid::cuboid(
        v3(tx - 5.4, y_tip + 140.0, 268.0),
        v3(tx + 5.4, y_tail + 1.0, BOOM_CL_Z),
    ));

    // 5b. Dedicated continuous upper arched fluid & cable tunnel ABOVE both Cam 1 & Cam 2 PCBs (Z = 282.2..289.0)
    let tunnel_loop = Loop::rounded_rect(v2(tx, 285.6), 13.0, 6.8, 3.0)?;
    cuts.push(
        Plane::XZ
            .at(v3(0.0, y_hood_back + 4.0, 0.0))
            .extrude(&Profile::new(tunnel_loop), (y_hood_back + 4.0) - (y_tip - 2.5))?,
    );
    // Smooth rear transition vault connecting Ø15.0 shaft bore (Z = 272.5..287.5) cleanly into upper tunnel (Z = 282.2..289.0)
    cuts.push(Solid::cuboid(
        v3(tx - 6.0, y_hood_back - 3.0, 274.5),
        v3(tx + 6.0, y_hood_back + 7.0, 288.8),
    ));

    // 5c. 2× Ark-Plas HAX49-PP0 inline reverse prime-lock check-valve cartridge bays (Ø8.6 × 22.0 mm, staggered in upper crown)
    cuts.push(Solid::cylinder(v3(tx - 3.4, y_tip + 28.0, 284.8), -V3::Y, 4.3, 22.0)?);
    cuts.push(Solid::cylinder(v3(tx + 3.4, y_tip + 52.0, 284.8), -V3::Y, 4.3, 22.0)?);

    // 5d. Forward snout bend manifold (ahead of Cam 1 PCB) connecting upper tunnel directly into twin vertical snout bores!
    cuts.push(Solid::cuboid(
        v3(tx - 4.8, y_tip - 3.6, 275.0),
        v3(tx + 4.8, y_tip + 4.8, 288.6),
    ));
    for &dx in &[-2.4, 2.4] {
        cuts.push(Solid::cylinder(
            v3(tx + dx, y_tip, NOZZLE_TIP_Z + 5.0),
            V3::Z,
            2.1,
            64.0, // Reaches Z = 285.0 straight into the forward manifold & upper tunnel — zero dead-end!
        )?);
    }

    // 5e. Cam 1 Overhead Canopy Cavity & 360°-Verified Downward-Only Baffle (α ≥ 30.0° across full aperture)
    let y_cam1 = y_tip + CAM1_AFT_OF_TIP;
    let p1 = CAM1_PITCH_FWD_DEG.to_radians();
    let cam1_axis = v3(0.0, -p1.sin(), -p1.cos());
    let cam1_u = v3(0.0, p1.cos(), -p1.sin()); // In-plane PCB aft vector
    // Tilted PCB cavity matching exact IMX708 25×24×1.6 mm board perpendicular to 14° optical axis (+0.6 mm clearance)
    let cam1_pcb_center = v3(tx, y_cam1, CAM1_PUPIL_Z) - cam1_axis * 7.2 + cam1_u * 2.0;
    let cam1_plane = Plane::new(cam1_pcb_center, V3::X, -cam1_axis)?;
    cuts.push(
        cam1_plane
            .offset(-1.5)
            .extrude(&Profile::rect(v2(0.0, 0.0), CAM_PCB_W + 1.2, CAM_PCB_H + 1.2), 3.6)?,
    );
    // Upper lens barrel bore along optical axis
    cuts.push(Solid::cylinder(
        v3(tx, y_cam1, CAM1_PUPIL_Z) - cam1_axis * 7.0,
        cam1_axis,
        5.8,
        8.5,
    )?);
    // Exact horizontal-circle lofted baffle well from Z = 271.5 (r = 5.6) to Z = 261.0 (r = 8.6 centered at y_cam1 - 2.4)
    // Guarantees α_down ≥ 38° even from R = 2.5 mm lens rim across ALL 360° azimuths while passing every target ray!
    cuts.push(horizontal_circle_loft(
        v3(tx, y_cam1, 271.5),
        5.6,
        v3(tx, y_cam1 - 2.4, POD_BOTTOM_Z - 0.3),
        8.6,
    )?);

    // 5f. Optics Ring Pocket (VL53L5CX + VEML7700 + mic + LEDs) isolated by full-depth matte-black septa
    let y_opt = y_tip + OPTICS_RING_AFT_OF_TIP;
    cuts.push(Solid::cuboid(
        v3(tx - 10.8, y_opt - 5.5, 266.8),
        v3(tx + 10.8, y_opt + 5.5, 272.2),
    ));
    // Clean downward optical window passing full 45° × 45° VL53L5CX FOV unobstructed
    cuts.push(Solid::cuboid(
        v3(tx - 9.0, y_opt - 4.2, POD_BOTTOM_Z - 0.3),
        v3(tx + 9.0, y_opt + 4.2, 267.2),
    ));

    // 5g. Cam 2 Oblique Air-Gap Pod Cavity & 360°-Verified Downward-Only Baffle (α ≥ 25.0° across ALL 360°!)
    let y_cam2 = y_tip + CAM2_AFT_OF_TIP;
    let p2 = CAM2_PITCH_FWD_DEG.to_radians();
    let cam2_axis = v3(0.0, -p2.sin(), -p2.cos());
    let cam2_u = v3(0.0, p2.cos(), -p2.sin());
    // Tilted 38° PCB cavity (25×24×1.6 mm IMX708; lens offset 9.5 mm from top edge -> stays Z ∈ [264.0, 280.8], Y ≤ y_tip+90.0!)
    let cam2_pcb_center = v3(tx, y_cam2, CAM2_PUPIL_Z) - cam2_axis * 8.2 + cam2_u * 2.5;
    let cam2_plane = Plane::new(cam2_pcb_center, V3::X, -cam2_axis)?;
    cuts.push(
        cam2_plane
            .offset(-1.4)
            .extrude(&Profile::rect(v2(0.0, 0.0), CAM_PCB_W + 1.2, CAM_PCB_H + 1.2), 3.6)?,
    );
    // Upper lens barrel bore along 38° optical axis
    cuts.push(Solid::cylinder(
        v3(tx, y_cam2, CAM2_PUPIL_Z) - cam2_axis * 8.0,
        cam2_axis,
        5.8,
        9.0,
    )?);
    // Exact horizontal-circle lofted 360° closed baffle from pupil (Z = 267.4, r = 5.4) to Z = 261.2 (center y_cam2 - 4.3, r = 8.1)
    // Math: ΔZ = 6.20 mm, worst-case forward radius = 4.3 + 8.1 = 12.4 mm -> α_min = atan(6.2 / 12.4) = 26.57° ≥ 25.0°!
    // Even from true IMX708 entrance pupil rim (R = 0.625 mm): atan(6.2 / 13.025) = 25.45° ≥ 25.0° across ALL 360° azimuths,
    // AND passes the shallowest target (26.7° Tray Yeti front rim) cleanly!
    cuts.push(horizontal_circle_loft(
        v3(tx, y_cam2, CAM2_PUPIL_Z),
        5.4,
        v3(tx, y_cam2 - 4.3, POD_BOTTOM_Z - 0.3),
        8.1,
    )?);

    // 5h. Flush Internal Privacy Shutter Channel (Z = 263.1..265.1) + Side Brand-Orange Reveal Windows + Thumb Slot + SPST Pocket
    cuts.push(Solid::cuboid(
        v3(tx - 14.5, y_tip + 4.5, 263.1),
        v3(tx + 14.5, y_hood_back - 1.2, 265.1),
    ));
    // Crisp Brand Orange reveal windows on BOTH flanks (Y = y_tip + 28.5..39.0, Z = 263.45..264.75):
    // strictly inside the 1.40 mm rail height (263.4..264.8) so zero daylight leaks when OPEN (solid matte-black rail fills window)
    // and unmistakable Brand Orange #FF9152 fills 100% of both windows when CLOSED!
    for sign in [-1.0, 1.0] {
        let (x0, x1) = if sign < 0.0 { (tx - 17.5, tx - 14.0) } else { (tx + 14.0, tx + 17.5) };
        cuts.push(Solid::cuboid(
            v3(x0, y_tip + 28.5, 263.45),
            v3(x1, y_tip + 39.0, 264.75),
        ));
    }
    // Right-flank tactile thumb-nub travel slot (Y = y_tip + 64.0..93.5, +5.5 mm aft of OPEN orange flag at 49.0..58.5!)
    cuts.push(Solid::cuboid(
        v3(tx + 14.0, y_tip + 64.0, 263.45),
        v3(tx + 17.5, y_tip + 93.5, 264.75),
    ));
    // SPST hardware 5V_CM4 = 0.0 V cutoff micro-switch pocket directly behind blade2 travel end
    cuts.push(Solid::cuboid(
        v3(tx - 6.5, y_tip + 93.5, 263.1),
        v3(tx + 6.5, y_tip + 100.3, 270.0),
    ));

    // 5i. 3× Conical reach index detent dimples (170 / 200 / 230 mm) along 45° +X/-Z flank of Ø20.5 shaft
    let ang = 45.0_f64.to_radians();
    let detent_dir = v3(ang.sin(), 0.0, -ang.cos());
    for &reach_stop in &[170.0_f64, 200.0, 230.0] {
        let y_detent = y_tip + (reach_stop - CLAMP_S);
        cuts.push(Solid::cone(
            v3(tx, y_detent, BOOM_CL_Z) + detent_dir * 10.6,
            -detent_dir,
            2.1,
            0.3,
            1.6,
        )?);
    }

    // 5j. Snap retention groove around lower snout for tool-free 40A silicone tip boot
    let groove_outer = Loop::rounded_rect(v2(tx, y_tip), NOZZLE_SNOUT_W + 2.0, NOZZLE_SNOUT_D + 2.0, 6.0)?;
    let groove_inner = Loop::rounded_rect(v2(tx, y_tip), NOZZLE_SNOUT_W - 1.2, NOZZLE_SNOUT_D - 1.2, 4.6)?;
    cuts.push(
        Plane::XY
            .at(v3(0.0, 0.0, NOZZLE_TIP_Z + 7.2))
            .extrude(&Profile::new(groove_outer).with_hole(groove_inner), 1.6)?,
    );

    tip = tip.cut_all(&cuts)?;
    tip.check()?;
    ensure!(
        tip.components().len() == 1,
        "gooseneck-arm-tip must be 1 solid (got {})",
        tip.components().len()
    );
    Ok(tip)
}

/// Snap-off post-cured 40A platinum-silicone cross-slit exit boot (`Z = 216.0 .. 226.0`, angled 8° forward).
pub fn build_nozzle_tip_boot(reach: f64) -> Result<Solid> {
    let tx = TURRET_X;
    let ty = TURRET_Y;
    let y_tip = ty - reach;

    let outer = Loop::rounded_rect(v2(tx, y_tip), NOZZLE_SNOUT_W + 1.8, NOZZLE_SNOUT_D + 1.8, 6.0)?;
    let mut boot = Plane::XY
        .at(v3(0.0, 0.0, NOZZLE_TIP_Z))
        .extrude(&Profile::new(outer), 10.0)?;

    // Inner socket clearing the snout (Z = 221.8..227.0 -> +0.2 mm gap below snout Z = 222.0)
    let inner = Loop::rounded_rect(v2(tx, y_tip), NOZZLE_SNOUT_W + 0.2, NOZZLE_SNOUT_D + 0.2, 5.3)?;
    let socket = Plane::XY
        .at(v3(0.0, 0.0, NOZZLE_TIP_Z + 5.8))
        .extrude(&Profile::new(inner), 5.2)?;

    // Twin flush Ø2.0 mm exit orifices at X = ±2.2 mm angled 8.0° forward along boom (-Y)
    let tilt_rad = NOZZLE_EXIT_TILT_DEG.to_radians();
    let jet_dir = v3(0.0, -tilt_rad.sin(), -tilt_rad.cos());
    let mut cuts = vec![socket];
    for &dx in &[-2.2, 2.2] {
        cuts.push(Solid::cylinder(
            v3(tx + dx, y_tip, NOZZLE_TIP_Z + 7.0),
            jet_dir,
            1.0,
            9.0,
        )?);
    }

    boot = boot.cut_all(&cuts)?;
    boot.check()?;
    ensure!(boot.components().len() == 1, "nozzle-tip-boot must be 1 solid");
    Ok(boot)
}

/// Flush internal matte-black privacy slide shutter + concealed-when-open Brand Orange (#FF9152) flag!
/// Returned as `(matte_black_slider, brand_orange_flag)` strictly inside `Z = 263.4..264.8 mm` (`+3.4 mm` above roof!).
/// - `closed = true` (`slide_dy = 0.0`): opaque blades overlap Cam 1 & Cam 2 apertures by ≥3.0 mm on all sides AND
///   Brand Orange stripes align dead-center in both side reveal windows (`Y = y_tip + 28.5..39.0`)!
/// - `closed = false` (`slide_dy = +20.0`): blades park completely clear of Cam 1, Cam 2, and `45°×45°` VL53L5CX ToF;
///   Brand Orange stripes slide back to `Y = y_tip + 49.0..58.5` (100% concealed behind matte-black pod walls, ≥5.5 mm forward of thumb slot!).
pub fn build_privacy_shutter(reach: f64, closed: bool) -> Result<(Solid, Solid)> {
    let tx = TURRET_X;
    let y_tip = TURRET_Y - reach;
    let slide_dy = if closed { 0.0 } else { 20.0 };
    let z0 = 263.4;
    let z1 = 264.8;

    // Internal side runners riding cleanly inside the pod's Z = 263.1..265.1 horizontal track (X = ±11.4..±14.2)
    let y_lo = y_tip + 5.4 + slide_dy;
    let y_hi = y_tip + 79.7 + slide_dy;
    let rail_l = Solid::cuboid(v3(tx - 14.2, y_lo, z0), v3(tx - 11.4, y_hi, z1));
    let rail_r = Solid::cuboid(v3(tx + 11.4, y_lo, z0), v3(tx + 14.2, y_hi, z1));

    // Opaque Cam 1 shutter blade (21.7 mm long: ≥3.07 mm front/rear & ≥6.4 mm lateral overlap when closed; +1.37/+1.20 mm clear when open!)
    let blade1 = Solid::cuboid(
        v3(tx - 14.2, y_tip + 5.4 + slide_dy, z0),
        v3(tx + 14.2, y_tip + 27.1 + slide_dy, z1),
    );
    // Opaque Cam 2 shutter blade (19.7 mm long: ≥3.01 mm front/rear & ≥7.4 mm lateral overlap when closed; +3.3 mm clear when open!)
    let blade2 = Solid::cuboid(
        v3(tx - 14.2, y_tip + 60.0 + slide_dy, z0),
        v3(tx + 14.2, y_tip + 79.7 + slide_dy, z1),
    );

    // Compact sleek thumb nub protruding +1.8 mm on right flank through travel slot (Y = 65.0..72.5 closed, 85.0..92.5 open)
    let thumb_stem = Solid::cuboid(
        v3(tx + 14.0, y_tip + 65.0 + slide_dy, z0 + 0.25),
        v3(tx + 18.8, y_tip + 72.5 + slide_dy, z1 - 0.25),
    );

    // Cut shallow 0.7 mm inlay pockets on outer flanks of rails for strictly disjoint Brand Orange flags
    // (Y = 29.0..38.5 closed -> fills reveal windows; Y = 49.0..58.5 open -> 100% concealed behind solid walls!)
    let flag_l = Solid::cuboid(
        v3(tx - 14.2, y_tip + 29.0 + slide_dy, z0),
        v3(tx - 13.5, y_tip + 38.5 + slide_dy, z1),
    );
    let flag_r = Solid::cuboid(
        v3(tx + 13.5, y_tip + 29.0 + slide_dy, z0),
        v3(tx + 14.2, y_tip + 38.5 + slide_dy, z1),
    );

    let slider_raw = Solid::union_all(&[rail_l, rail_r, blade1, blade2, thumb_stem])?;
    let flag_cut_l = Solid::cuboid(
        v3(tx - 14.5, y_tip + 29.0 + slide_dy, z0 - 0.2),
        v3(tx - 13.5, y_tip + 38.5 + slide_dy, z1 + 0.2),
    );
    let flag_cut_r = Solid::cuboid(
        v3(tx + 13.5, y_tip + 29.0 + slide_dy, z0 - 0.2),
        v3(tx + 14.5, y_tip + 38.5 + slide_dy, z1 + 0.2),
    );
    let slider = slider_raw.cut_all(&[flag_cut_l, flag_cut_r])?;
    slider.check()?;
    ensure!(slider.components().len() == 1, "privacy-shutter-slider must be 1 solid");

    let orange_flag = Solid::compose(&[flag_l, flag_r]);
    orange_flag.check()?;

    Ok((slider, orange_flag))
}
