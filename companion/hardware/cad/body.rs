//! Main body shells (`companion-lower`, `companion-upper`), CNC-countersunk laser-cut steel ballast
//! (`ballast-plate-a36`), 2-color inlaid First Edition rear nameplate (`companion-nameplate` with real
//! ISO/IEC 18004 Version 1 `21×21` QR via repo `qr.rs`), and cast 40A silicone feet.

use crate::flutes::{FluteMask, fluted_body_loop, front_rear_flute_xs, smooth_body_loop};
use crate::numbers::*;
use crate::qr;
use anyhow::{Result, ensure};
use hsm_kernel::{Font, HAlign, Kind, Loop, Plane, Profile, Solid, V2, V3, VAlign, v2, v3};

/// Build a smooth 5.0 mm (14°) chamfered transition collar from the smooth `180×236 R12` outer wall into the 1.2 mm flutes.
fn flute_runout_collar(z_smooth: f64, dir_z: f64) -> Result<Solid> {
    let smooth = Profile::new(smooth_body_loop(0.0)?);
    let dist = dir_z * FLUTE_RUNOUT_Z;
    Plane::XY
        .at(v3(0.0, 0.0, z_smooth))
        .extrude_drafted(&smooth, dist, FLUTE_RUNOUT_DEG)
}

/// Lower fluted PET-GF15 chassis (`180 × 236`, exterior `Z = 5.0..136.0`, inner rabbet tongue `Z = 136.0..141.8`).
pub fn build_companion_lower() -> Result<Solid> {
    let smooth_outer = Profile::new(smooth_body_loop(0.0)?);

    // 1. Exterior shell stack: chamfered plinth -> fluted walls -> smooth lower seam band (Z=128..136) -> inner rabbet tongue (Z=136..141.8)
    let plinth_top = Plane::XY
        .at(v3(0.0, 0.0, 6.5))
        .extrude(&smooth_outer, PLINTH_SMOOTH_Z1 - 6.5 + 0.1)?;
    let plinth_chamfer = Plane::XY
        .at(v3(0.0, 0.0, 6.6))
        .extrude_drafted(&smooth_outer, -1.6, 45.0)?;

    // Smooth front plinth cap at Z = 37.5..43.0 eliminates flute valley notches at the bay door sill (M-04)!
    let mask_low = FluteMask {
        front: true,
        right: true,
        rear: true,
        left: true,
        front_plain_half_x: Some(20.0),
        rear_plain_half_x: Some(25.0),
    };
    let mask_sill_smooth = FluteMask {
        front: false, // Smooth front sill cap Z = 37.5..43.0 for light-tight labyrinth
        right: true,
        rear: true,
        left: true,
        front_plain_half_x: None,
        rear_plain_half_x: Some(25.0),
    };
    let mask_mid = FluteMask {
        front: true,
        right: true,
        rear: true,
        left: true,
        front_plain_half_x: None,
        rear_plain_half_x: None,
    };

    let flute_band_a = Plane::XY
        .at(v3(0.0, 0.0, PLINTH_SMOOTH_Z1 - 0.5))
        .extrude(&Profile::new(fluted_body_loop(mask_low)?), 37.5 - (PLINTH_SMOOTH_Z1 - 0.5) + 0.5)?;
    let flute_band_sill = Plane::XY
        .at(v3(0.0, 0.0, 37.5))
        .extrude(&Profile::new(fluted_body_loop(mask_sill_smooth)?), 43.0 - 37.5 + 0.5)?;
    let flute_band_b1 = Plane::XY
        .at(v3(0.0, 0.0, 43.0))
        .extrude(&Profile::new(fluted_body_loop(mask_low)?), 56.0 - 43.0 + 0.5)?;
    let flute_band_b2 = Plane::XY
        .at(v3(0.0, 0.0, 56.0))
        .extrude(&Profile::new(fluted_body_loop(mask_mid)?), SEAM_BAND_Z0 - 56.0 + 0.5)?;

    // Smooth lower seam band Z = 128.0..136.0 (flush outer horizontal reveal at Z = 136.0 -> ZERO daylight sliver!)
    let seam_lower = Plane::XY
        .at(v3(0.0, 0.0, SEAM_BAND_Z0))
        .extrude(&smooth_outer, Z_SEAM - SEAM_BAND_Z0)?;
    let runout_bot = flute_runout_collar(PLINTH_SMOOTH_Z1, 1.0)?;
    let runout_top = flute_runout_collar(SEAM_BAND_Z0, -1.0)?;

    // Rising inner rabbet tongue Z = 136.0..141.8 (inset 3.8 mm for 3.0 mm upper drip skirt + 0.80 mm capillary break;
    // SEAM_Z_CLEAR = 0.20 mm is recessed internally on top of this tongue so companion-upper sits 100% flat on Z = 136.0!)
    let rabbet_inset = DRIP_SKIRT_THICK + CAPILLARY_BREAK;
    let rabbet_top_z = Z_SEAM + DRIP_SKIRT_DROP - SEAM_Z_CLEAR; // 141.8
    let rabbet = Plane::XY
        .at(v3(0.0, 0.0, Z_SEAM - 0.1))
        .extrude(&Profile::new(smooth_body_loop(rabbet_inset)?), rabbet_top_z - (Z_SEAM - 0.1))?;

    let mut lower = Solid::union_all(&[
        plinth_chamfer,
        plinth_top,
        runout_bot,
        flute_band_a,
        flute_band_sill,
        flute_band_b1,
        flute_band_b2,
        runout_top,
        seam_lower,
        rabbet,
    ])?;

    // 2. Internal cavities & functional pockets
    let mut cuts: Vec<Solid> = Vec::new();
    let z_cut_top = rabbet_top_z + 2.0; // Overshoot rabbet cleanly (143.8) so zero coplanar sliver faces occur!

    // 2a. Underside steel ballast plate recess (Z = 4.0..9.90, Y = 16.25..228.75 -> clears front hinge well Y <= 13.5!)
    let ballast_pocket_loop = Loop::rounded_rect(
        v2(0.0, BALLAST_Y_CENTER),
        BALLAST_W + 2.0 * BALLAST_POCKET_CLEAR_XY,
        BALLAST_D + 2.0 * BALLAST_POCKET_CLEAR_XY,
        BALLAST_R + BALLAST_POCKET_CLEAR_XY,
    )?;
    cuts.push(
        Plane::XY
            .at(v3(0.0, 0.0, BODY_Z_BOT - 1.0))
            .extrude(&Profile::new(ballast_pocket_loop), BALLAST_POCKET_Z1 - (BODY_Z_BOT - 1.0))?,
    );

    // 2b. Left & Right upright bottle bay bores (Ø75.0), front doorways, continuous-clearance stepped sill & compact hinge wells
    for sign in [-1.0, 1.0] {
        let bx = sign * BAY_X_OFFSET;
        let (x_lo, x_hi) = if sign < 0.0 {
            (-BAY_OPEN_X_OUTER, -BAY_OPEN_X_INNER)
        } else {
            (BAY_OPEN_X_INNER, BAY_OPEN_X_OUTER)
        };

        // Main circular bottle bore Z = 13.0..143.8
        cuts.push(Solid::cylinder(
            v3(bx, BAY_Y_CENTER, FLOOR_TOP_Z),
            V3::Z,
            BAY_BORE_DIA * 0.5,
            z_cut_top - FLOOR_TOP_Z,
        )?);
        // Front doorway opening Z = 42.4..143.8, Y = -2.0..48.0 (cuts cleanly through rabbet tongue too!)
        cuts.push(Solid::cuboid(
            v3(x_lo, -2.0, 42.4),
            v3(x_hi, BAY_Y_CENTER, z_cut_top),
        ));
        // Stepped light-tight & continuous 0°..25° sweep-clearance sill (C-03 + M-04):
        //   - Outer lip Y = 0.0..1.0 drops to Z = 40.0 (≥ 1.15 mm clear below door outer lip at ALL θ ∈ [0°, 25°]!)
        //   - Inner light-trap ridge Y = 1.1..1.6 rises to Z = 41.7 (+0.3 mm vertical overlap with closed door Z=41.4 -> 0 UV leaks!)
        //   - Immediately behind Y = 1.6 drops cleanly along the 25° tilted bottle tangent line ((1.6, 41.7) -> (4.8, 34.5) -> (11.0, 21.0))
        //     so BOTH bay-door AND Gen-1/Gen-2 bottles clear companion-lower across EVERY 1° step θ ∈ [0°, 25°]!
        let sill_cut = Profile::polygon(&[
            v2(-2.0, 40.0),
            v2(1.0, 40.0),
            v2(1.15, 41.7),
            v2(1.6, 41.7),
            v2(4.8, 34.5),
            v2(10.5, 22.0),
            v2(15.0, 22.0),
            v2(15.0, 45.0),
            v2(-2.0, 45.0),
        ]);
        cuts.push(
            Plane::YZ
                .at(v3(x_lo, 0.0, 0.0))
                .extrude(&sill_cut, x_hi - x_lo)?,
        );

        // Compact hinge knuckle well strictly around the 18.0 mm hinge barrel (|X| ∈ [31.5, 52.5], Y = 3.0..13.5, Z = 9.2..43.0)
        // Leaves |X| = 52.5..64.0 100% SOLID from Y = 0..12.0 for full-depth concealed magnet pockets!
        let (hx_lo, hx_hi) = if sign < 0.0 { (-52.5, -31.5) } else { (31.5, 52.5) };
        cuts.push(Solid::cuboid(
            v3(hx_lo, 3.0, 9.2),
            v3(hx_hi, 13.5, 43.0),
        ));
        // Main lower bay floor & gusset/saucer clearance behind front plinth & magnets (Y = 10.5..49.0 -> clears saucer Y >= 13.0 by +2.5 mm!)
        cuts.push(Solid::cuboid(
            v3(x_lo, 10.5, FLOOR_TOP_Z),
            v3(x_hi, BAY_Y_CENTER + 2.0, 43.0),
        ));
        // Rear guide-rail spine channel behind bottle up to Y = 90.0 bulkhead
        cuts.push(Solid::cuboid(
            v3(bx - 19.5, BAY_Y_CENTER, FLOOR_TOP_Z),
            v3(bx + 19.5, BULKHEAD_Y0, z_cut_top),
        ));
        // Ø4.2 mm hinge pin bore along X at (Y_piv = 8.0, Z_piv = 14.0)
        let pin_x0 = if sign < 0.0 { -56.0 } else { 28.0 };
        cuts.push(Solid::cylinder(
            v3(pin_x0, HINGE_PIV_Y, HINGE_PIV_Z),
            V3::X,
            (HINGE_PIN_DIA + 0.2) * 0.5,
            28.0,
        )?);
        // Hall-sensor wire pass-through bore through Y = 90..95 bulkhead (C-08, high & outboard of pumps!)
        cuts.push(Solid::cylinder(
            v3(sign * 72.0, BULKHEAD_Y0 - 2.0, 122.0),
            V3::Y,
            2.6,
            9.0,
        )?);
    }

    // 2c. Integral Kamoer KPHM600 pump bay & flange cradle deck (Y = 95.0..172.0)
    cuts.push(Solid::cuboid(
        v3(-(BODY_X_HALF - WALL_OUTER), BULKHEAD_Y1, PUMP_LEDGE_Z),
        v3(BODY_X_HALF - WALL_OUTER, 172.0, z_cut_top),
    ));
    for sign in [-1.0, 1.0] {
        let (x0, x1) = if sign < 0.0 { (-80.0, -2.5) } else { (2.5, 80.0) };
        cuts.push(Solid::cuboid(
            v3(x0, BULKHEAD_Y1, FLOOR_TOP_Z),
            v3(x1, 168.0, PUMP_LEDGE_Z - 6.0),
        ));
        let px = sign * PUMP_X_OFFSET;
        let head_cut = Loop::rounded_rect(v2(px, PUMP_Y_CENTER + 0.6), 53.6, 56.8, 14.5)?;
        cuts.push(
            Plane::XY
                .at(v3(0.0, 0.0, PUMP_LEDGE_Z - 7.0))
                .extrude(&Profile::new(head_cut), 8.0)?,
        );
        for &dx in &[-25.2, 25.2] {
            for &dy in &[-25.2, 25.2] {
                cuts.push(Solid::cylinder(
                    v3(px + dx, PUMP_Y_CENTER - 0.2 + dy, PUMP_LEDGE_Z - 6.5),
                    V3::Z,
                    2.0,
                    7.5,
                )?);
            }
        }
    }

    // 2d. Dry rear electronics vault behind divider wall Y = 176.0..227.0, Z = 56.0..143.8
    cuts.push(Solid::cuboid(
        v3(-(BODY_X_HALF - WALL_OUTER), 176.0, PUMP_LEDGE_Z),
        v3(BODY_X_HALF - WALL_OUTER, BODY_Y_REAR - WALL_OUTER, z_cut_top),
    ));
    // High baffled wire pass-through slot in top of dry divider wall (Z = 124..134, X ∈ [-16, +16], well above pump heads!)
    cuts.push(Solid::cuboid(
        v3(-16.0, 171.0, 124.0),
        v3(16.0, 177.0, 134.0),
    ));
    // Lower internal service & weight-relief cavity below vault Z = 13.0..56.0 (Y = 176..196, |X| <= 79, clears rear ballast bosses Y=208 & DC pocket Y=208..236!)
    cuts.push(Solid::cuboid(
        v3(-79.0, 176.0, FLOOR_TOP_Z),
        v3(79.0, 196.0, PUMP_LEDGE_Z + 1.0),
    ));
    // Narrow center bridge service pass to DC pocket bulkhead (Y = 195..204, |X| <= 36 -> clears ±54, 208 ballast bosses!)
    cuts.push(Solid::cuboid(
        v3(-36.0, 195.0, FLOOR_TOP_Z),
        v3(36.0, 204.0, PUMP_LEDGE_Z + 1.0),
    ));

    // 2e. Rear DC Power Pocket (Z = 18..52, 28 mm deep Y = 208..236) + PJ-063AH bore + bottom cord notch
    let dc_x_half = DC_POCKET_W * 0.5;
    cuts.push(Solid::cuboid(
        v3(-dc_x_half, BODY_Y_REAR - DC_POCKET_DEPTH, DC_POCKET_Z0),
        v3(dc_x_half, BODY_Y_REAR + 2.0, DC_POCKET_Z1),
    ));
    cuts.push(Solid::cylinder(
        v3(0.0, BODY_Y_REAR - DC_POCKET_DEPTH - 6.0, DC_JACK_Z),
        V3::Y,
        5.8,
        8.0,
    )?);
    cuts.push(Solid::cuboid(
        v3(-3.8, BODY_Y_REAR - 16.0, BODY_Z_BOT - 1.0),
        v3(3.8, BODY_Y_REAR + 2.0, DC_POCKET_Z0 + 0.5),
    ));

    // 2f. Flush Recessed Female Pogo Bay under 4.0 mm drip brow + positive ear-plate retention shoulder (M-08)!
    cuts.push(Solid::cuboid(
        v3(-15.5, -1.0, 11.5),
        v3(15.5, POGO_FEMALE_FACE_Y, 20.5),
    ));
    let drain_profile = Profile::polygon(&[
        v2(-1.0, 9.5),
        v2(POGO_FEMALE_FACE_Y, 11.5),
        v2(-1.0, 11.5),
    ]);
    cuts.push(
        Plane::YZ
            .at(v3(-15.5, 0.0, 0.0))
            .extrude(&drain_profile, 31.0)?,
    );
    // Stepped pogo-female retention seat:
    //   - Front stadium nose window (Y = 3.8..5.85, X ∈ [-8.97, +8.97]) forms a 1.85 mm solid retention shoulder!
    //   - Rear ear-plate pocket (Y = 5.85..13.5, X ∈ [-11.9, +11.9]) loads pogo from inside + 2× Ø1.4 screw pilots at X = ±10.22!
    cuts.push(Solid::cuboid(
        v3(-8.97, POGO_FEMALE_FACE_Y - 0.2, POGO_Z - 2.2),
        v3(8.97, POGO_FEMALE_FACE_Y + 2.0, POGO_Z + 2.2),
    ));
    cuts.push(Solid::cuboid(
        v3(-11.9, POGO_FEMALE_FACE_Y + 1.85, POGO_Z - 2.2),
        v3(11.9, 13.5, POGO_Z + 2.2),
    ));
    for sign in [-1.0, 1.0] {
        cuts.push(Solid::cylinder(
            v3(sign * 10.22, POGO_FEMALE_FACE_Y + 0.2, POGO_Z),
            V3::Y,
            0.70,
            2.2,
        )?);
    }

    // Tightened 45° female centering cones (X = ±70, Y = -0.2..+2.6, R = 4.48 -> 1.68 -> exact 0.18 mm radial clearance, m-08!)
    // + Full-depth underside-loading concealed magnet pockets (X = ±58, Y = 1.5..4.8 -> 3.3 mm depth, 100% assemblable, M-01!)
    for sign in [-1.0, 1.0] {
        cuts.push(Solid::cone(
            v3(sign * POGO_CONE_X, -0.2, POGO_Z),
            V3::Y,
            4.48,
            1.68,
            2.8,
        )?);
        let mx = sign * POGO_MAGNET_X;
        // Semicircular upper seat at Z = POGO_Z + vertical bottom-loading insertion chute from Z = 4.5..POGO_Z (strictly 1 shell!)
        cuts.push(Solid::cylinder(v3(mx, 1.5, POGO_Z), V3::Y, 5.15, 3.3)?);
        cuts.push(Solid::cuboid(
            v3(mx - 5.15, 1.5, BODY_Z_BOT - 0.5),
            v3(mx + 5.15, 4.8, POGO_Z),
        ));
    }

    // 2g. 4× M5×100 corner-stack pass-through bores & 5× decoupled ballast M5×9.5 insert pilots (M-02!)
    for &(cx, cy) in &CORNER_STACK_PTS {
        cuts.push(Solid::cylinder(
            v3(cx, cy, BALLAST_POCKET_Z1 - 0.5),
            V3::Z,
            2.75,
            z_cut_top - BALLAST_POCKET_Z1 + 1.0,
        )?);
    }
    for &(bx, by) in &BALLAST_MOUNT_PTS {
        cuts.push(Solid::cylinder(
            v3(bx, by, BALLAST_POCKET_Z1 - 0.5),
            V3::Z,
            3.2,
            10.5,
        )?);
    }

    // 2h. Rear bottom pierced-flute convective chimney intake louvers (Z = 64..120, |X| ∈ [45, 74])
    for &fx in &front_rear_flute_xs() {
        if fx.abs() >= 44.0 && fx.abs() <= 75.0 {
            cuts.push(Solid::cuboid(
                v3(fx - LOUVER_SLOT_W * 0.5, BODY_Y_REAR - WALL_OUTER - 1.5, 64.0),
                v3(fx + LOUVER_SLOT_W * 0.5, BODY_Y_REAR + 1.5, 120.0),
            ));
        }
    }

    lower = lower.cut_all(&cuts)?;

    // 3. Add integral molded features inside lower chassis:
    //    - 4× companion-mainboard vertical mounting standoffs on dry divider (Y = 175.5..183.8)
    //    - Splash hood lip over divider wire pass-through (pump side Y = 169..172.5, Z = 130..135)
    //    - Rear DC pocket downward drip-loop clip
    let mut adds: Vec<Solid> = Vec::new();
    // 4× companion-mainboard vertical mounting standoffs matching MH1..MH4 (±39.0 × ±29.0 mm, M3)
    for &dx in &[-39.0, 39.0] {
        for &dz in &[-29.0, 29.0] {
            adds.push(Solid::cylinder(
                v3(dx, 175.5, MAINBOARD_Z_CENTER + dz),
                V3::Y,
                4.0,
                MAINBOARD_Y - 175.6,
            )?);
        }
    }
    adds.push(Solid::cuboid(
        v3(-18.0, 169.0, 131.0),
        v3(18.0, 172.5, 135.5),
    ));
    adds.push(Solid::cuboid(
        v3(-6.0, BODY_Y_REAR - DC_POCKET_DEPTH - 0.5, DC_POCKET_Z0 + 3.0),
        v3(6.0, BODY_Y_REAR - DC_POCKET_DEPTH + 10.0, DC_POCKET_Z0 + 6.5),
    ));
    adds.push(Solid::cuboid(
        v3(-6.0, BODY_Y_REAR - DC_POCKET_DEPTH + 6.5, DC_POCKET_Z0 - 0.5),
        v3(6.0, BODY_Y_REAR - DC_POCKET_DEPTH + 10.0, DC_POCKET_Z0 + 6.5),
    ));

    lower = lower.union(&Solid::union_all(&adds)?)?;

    // Cut Ø4.0 mm (R = 2.0 mm) ruthex RX-M3 × 5.7 insert pilots in mainboard standoffs (±39.0 × ±29.0 mm)
    let mut mb_holes = Vec::new();
    for &dx in &[-39.0, 39.0] {
        for &dz in &[-29.0, 29.0] {
            mb_holes.push(Solid::cylinder(
                v3(dx, MAINBOARD_Y - 6.0, MAINBOARD_Z_CENTER + dz),
                V3::Y,
                2.0,
                6.5,
            )?);
        }
    }
    lower = lower.cut_all(&mb_holes)?;

    lower.check()?;
    let comps = lower.components();
    ensure!(
        comps.len() == 1,
        "companion-lower must be 1 monolithic solid (got {})",
        comps.len()
    );
    Ok(lower)
}

/// Upper fluted PET-GF15 monolithic hood (`Z = 136.0 .. 260.0 mm`, 100% flat mouth-down bed contact on `Z = 136.0`!).
pub fn build_companion_upper() -> Result<Solid> {
    let smooth_outer = Profile::new(smooth_body_loop(0.0)?);

    // 1. Exterior monolithic stack — starts DEAD FLAT on Z = Z_SEAM = 136.0 mm (M-06 printability + m-06 zero daylight sliver!)
    let seam_upper = Plane::XY
        .at(v3(0.0, 0.0, Z_SEAM))
        .extrude(&smooth_outer, SEAM_BAND_Z1 - Z_SEAM + 0.1)?;
    let runout_seam = flute_runout_collar(SEAM_BAND_Z1, 1.0)?;

    // Fluted upper walls Z = 144.0..252.0 (smooth rear nameplate land |X| <= 43.5; smooth front above BROW_Z0 = 221.5)
    let mask_upper_low = FluteMask {
        front: true,
        right: true,
        rear: true,
        left: true,
        front_plain_half_x: None,
        rear_plain_half_x: Some(43.5),
    };
    let mask_upper_brow = FluteMask {
        front: false,
        right: true,
        rear: true,
        left: true,
        front_plain_half_x: None,
        rear_plain_half_x: Some(43.5),
    };
    // Smooth front face starts 1.0 mm below BROW_Z0 (220.5) so the 15° brow cut at Z = 221.5 slices a clean flat plane (0 degenerate tris!)
    let flutes_low = Plane::XY
        .at(v3(0.0, 0.0, SEAM_BAND_Z1 - 0.5))
        .extrude(&Profile::new(fluted_body_loop(mask_upper_low)?), (BROW_Z0 - 1.0) - (SEAM_BAND_Z1 - 0.5))?;
    let flutes_brow = Plane::XY
        .at(v3(0.0, 0.0, BROW_Z0 - 1.0))
        .extrude(&Profile::new(fluted_body_loop(mask_upper_brow)?), ROOF_SMOOTH_Z0 - (BROW_Z0 - 1.0) + 0.5)?;
    let runout_roof = flute_runout_collar(ROOF_SMOOTH_Z0, -1.0)?;

    // Continuous seamless top roof crown Z = 252.0..260.0 with SHOW_EDGE_R = 6.0 mm round
    let roof_raw = Plane::XY
        .at(v3(0.0, 0.0, ROOF_SMOOTH_Z0))
        .extrude(&smooth_outer, BODY_Z_TOP - ROOF_SMOOTH_Z0)?;
    let top_edges = roof_raw.edges(">Z")?;
    let roof_crowned = roof_raw.fillet(&top_edges, SHOW_EDGE_R)?;

    let mut upper = Solid::union_all(&[
        seam_upper,
        runout_seam,
        flutes_low,
        flutes_brow,
        runout_roof,
        roof_crowned,
    ])?;

    // 2. Internal & exterior cuts
    let mut cuts: Vec<Solid> = Vec::new();
    let roof_inner_z = BODY_Z_TOP - ROOF_SLAB_THICK; // 253.5 mm

    // 2a. Internal 6.0 mm drip-skirt rabbet receiver pocket at Z = 135.5..142.0 (inset 3.0 mm -> 3.0 mm downward drip skirt
    //     with 0.80 mm capillary break around companion-lower's 3.8 mm inset rabbet tongue!)
    let rabbet_recv = Profile::new(smooth_body_loop(DRIP_SKIRT_THICK)?);
    cuts.push(
        Plane::XY
            .at(v3(0.0, 0.0, Z_SEAM - 0.5))
            .extrude(&rabbet_recv, DRIP_SKIRT_DROP + 0.5)?,
    );

    // 2b. 15° tilted front brow plane starting at (Y = 0.0, Z = BROW_Z0 = 221.5)
    let pitch_rad = BROW_PITCH_DEG.to_radians();
    let brow_n = v3(0.0, -pitch_rad.cos(), pitch_rad.sin());
    let brow_origin = v3(0.0, 0.0, BROW_Z0);
    let brow_plane = Plane::new(brow_origin, V3::X, brow_n)?;
    let brow_cut_box = brow_plane
        .shifted(v2(0.0, 26.0))
        .extrude(&Profile::rect(V2::ZERO, BODY_W + 4.0, 56.0), 25.0)?;
    cuts.push(brow_cut_box);

    // 2c. Front brow UI features (Waveshare 1.47" offset to DISPLAY_X = -35.0 clearing 0° snout sightline, M-05!)
    let s_brow_mid = (BROW_CENTER_Z - BROW_Z0) / pitch_rad.cos();
    let brow_mid = brow_plane.shifted(v2(0.0, s_brow_mid));
    let disp_mid = brow_plane.shifted(v2(DISPLAY_X, s_brow_mid));

    let win_loop = Loop::rounded_rect(V2::ZERO, 40.5, 20.5, 3.75)?;
    cuts.push(disp_mid.offset(2.0).extrude(&Profile::new(win_loop), -5.0)?);
    let disp_pocket = Loop::rounded_rect(V2::ZERO, DISPLAY_W + 0.7, DISPLAY_H + 0.7, 5.9)?;
    cuts.push(disp_mid.offset(-1.6).extrude(&Profile::new(disp_pocket), -14.0)?);

    // Left (X = -68): Recessed shadow-hidden blue ON LED (Ø1.5 mm bore 4.0 mm deep -> Ø5.4 mm LED pocket)
    let led_pt = brow_mid.point(v2(ON_LED_X, 0.0));
    cuts.push(Solid::cylinder(led_pt + brow_n * 2.0, -brow_n, ON_LED_BORE_DIA * 0.5, 7.0)?);
    cuts.push(Solid::cylinder(led_pt - brow_n * 4.0, -brow_n, 2.7, 14.0)?);

    // Right-center (X = +32): Dedicated front-brow amber Privacy Activity LED (Kingbright WP7113SYC, Ø5.1 mm bore + rear pocket)
    let amber_pt = brow_mid.point(v2(AMBER_LED_X, 0.0));
    cuts.push(Solid::cylinder(amber_pt + brow_n * 2.0, -brow_n, AMBER_LED_BORE_DIA * 0.5, 7.5)?);
    cuts.push(Solid::cylinder(amber_pt - brow_n * 3.0, -brow_n, 3.25, 15.0)?);

    // Right (X = +56): Sealed E-Switch PV5S64011 tactile pushbutton (Ø12.2 mm bore + Ø15.4×1.8 mm bezel land)
    let btn_pt = brow_mid.point(v2(BUTTON_X, 0.0));
    cuts.push(Solid::cylinder(btn_pt + brow_n * 2.0, -brow_n, BUTTON_BORE_DIA * 0.5, 18.0)?);
    cuts.push(Solid::cylinder(btn_pt + brow_n * 2.0, -brow_n, 7.7, 3.8)?);

    // 2d. Front bottle bay upper cavities (headroom Z = 226.5 for real 184 mm Gen-2 + tilted dock head),
    //     front doorways (Z = 135.5..BAY_OPEN_Z_TOP = 221.5), rear spine slots, and bulkhead whip pass-throughs (C-08)!
    for sign in [-1.0, 1.0] {
        let bx = sign * BAY_X_OFFSET;
        cuts.push(Solid::cylinder(
            v3(bx, BAY_Y_CENTER, Z_SEAM - 1.0),
            V3::Z,
            BAY_BORE_DIA * 0.5,
            226.5 - (Z_SEAM - 1.0),
        )?);
        let (x_lo, x_hi) = if sign < 0.0 {
            (-BAY_OPEN_X_OUTER, -BAY_OPEN_X_INNER)
        } else {
            (BAY_OPEN_X_INNER, BAY_OPEN_X_OUTER)
        };
        cuts.push(Solid::cuboid(
            v3(x_lo, -2.0, Z_SEAM - 1.0),
            v3(x_hi, BAY_Y_CENTER, BAY_OPEN_Z_TOP),
        ));
        cuts.push(Solid::cuboid(
            v3(bx - 19.5, BAY_Y_CENTER, Z_SEAM - 1.0),
            v3(bx + 19.5, BULKHEAD_Y0, 226.5),
        ));
        // High-elevation grommeted fluid-whip pass-through port through Y = 90..95 bulkhead (C-08!)
        let whip_slot = Loop::rounded_rect(v2(bx, 213.0), 14.0, 16.0, 5.0)?;
        cuts.push(
            Plane::XZ
                .at(v3(0.0, BULKHEAD_Y1 + 2.0, 0.0))
                .extrude(&Profile::new(whip_slot), 9.0)?,
        );
        // Smooth weight-relief pockets in unused dead solid corners beside rear of bottle bays (preserves ≥ 9.0 mm outer walls, M-09!)
        let (rx0, rx1) = if sign < 0.0 { (-80.5, -63.0) } else { (63.0, 80.5) };
        cuts.push(Solid::cuboid(
            v3(rx0, 62.0, Z_SEAM - 1.0),
            v3(rx1, BULKHEAD_Y0 - 2.0, 226.5),
        ));
    }

    // 2e. SEPARATED Wet Pump/Umbilical Chamber (Y = 95..172) & Dry Rear CM4 Convective Chimney (Y = 176..227) (M-07!)
    //     Integral full-height vertical wet/dry splash divider wall stays SOLID at Y = 172.0..176.0 from Z = 136..253.5!
    cuts.push(Solid::cuboid(
        v3(-(BODY_X_HALF - WALL_OUTER), BULKHEAD_Y1, Z_SEAM - 1.0),
        v3(BODY_X_HALF - WALL_OUTER, 172.0, roof_inner_z),
    ));
    cuts.push(Solid::cuboid(
        v3(-(BODY_X_HALF - WALL_OUTER), 176.0, Z_SEAM - 1.0),
        v3(BODY_X_HALF - WALL_OUTER, BODY_Y_REAR - WALL_OUTER, roof_inner_z),
    ));
    // Single high-elevation baffled harness pass-through port through Y = 172..176 divider wall (hidden behind solid nameplate!)
    cuts.push(Solid::cuboid(
        v3(-12.0, 171.0, 240.0),
        v3(12.0, 177.0, 250.0),
    ));
    // Weight-relieved open cable vault behind front brow UI (Z = 228.5..252.0, Y = 22..96, X ∈ [-78, +78], M-09!)
    cuts.push(Solid::cuboid(
        v3(-78.0, 22.0, 228.5),
        v3(78.0, BULKHEAD_Y1 + 2.0, 252.0),
    ));

    // 2f. Rear First Edition Nameplate recess (80.6 × 91.5 × 2.8 mm, R5.3) + 4× M3 insert pilots
    let np_pocket = Loop::rounded_rect(v2(0.0, NAMEPLATE_Z_CENTER), NAMEPLATE_W + 0.6, NAMEPLATE_H + 0.6, NAMEPLATE_R + 0.3)?;
    cuts.push(
        Plane::XZ
            .at(v3(0.0, BODY_Y_REAR + 1.0, 0.0))
            .extrude(&Profile::new(np_pocket), NAMEPLATE_RECESS_DEPTH + 1.0)?,
    );
    let np_sx = NAMEPLATE_W * 0.5 - NAMEPLATE_SCREW_INSET;
    let np_sz = NAMEPLATE_H * 0.5 - NAMEPLATE_SCREW_INSET;
    for &sx in &[-np_sx, np_sx] {
        for &sz in &[-np_sz, np_sz] {
            cuts.push(Solid::cylinder(
                v3(sx, BODY_Y_REAR - NAMEPLATE_RECESS_DEPTH + 0.5, NAMEPLATE_Z_CENTER + sz),
                -V3::Y,
                2.0,
                6.0,
            )?);
        }
    }

    // 2g. Pierced-flute chimney exhaust louvers (3.1 mm slots aligned strictly to rear flute valleys!)
    for &fx in &front_rear_flute_xs() {
        if fx.abs() >= 44.5 && fx.abs() <= 76.0 {
            cuts.push(Solid::cuboid(
                v3(fx - LOUVER_SLOT_W * 0.5, BODY_Y_REAR - WALL_OUTER - 1.5, LOUVER_SIDE_Z0),
                v3(fx + LOUVER_SLOT_W * 0.5, BODY_Y_REAR + 1.5, 219.0),
            ));
            cuts.push(Solid::cuboid(
                v3(fx - LOUVER_SLOT_W * 0.5, BODY_Y_REAR - WALL_OUTER - 1.5, 223.0),
                v3(fx + LOUVER_SLOT_W * 0.5, BODY_Y_REAR + 1.5, LOUVER_SIDE_Z1),
            ));
        }
        if fx.abs() <= 42.0 {
            cuts.push(Solid::cuboid(
                v3(fx - LOUVER_SLOT_W * 0.5, BODY_Y_REAR - WALL_OUTER - 1.5, LOUVER_TOP_Z0),
                v3(fx + LOUVER_SLOT_W * 0.5, BODY_Y_REAR + 1.5, LOUVER_TOP_Z1),
            ));
        }
    }

    // 2h. 4× Corner-stack M5×9.5 blind insert pilots (Z = 135.5..147.0, seated inside solid corner columns!)
    for &(cx, cy) in &CORNER_STACK_PTS {
        cuts.push(Solid::cylinder(
            v3(cx, cy, Z_SEAM - 0.5),
            V3::Z,
            3.2,
            11.5,
        )?);
    }

    upper = upper.cut_all(&cuts)?;

    // 3. Add integral monolithic internal features:
    //    - Roof turret boss (Z = 242.0..255.0, flat retention shoulder at Z = 242.0 for turret C-clip!)
    //    - 4× integral vertical CM4-IO-BASE-A mounting standoffs on Y = 176 divider wall with 45° corbels (NO 162 mm bridges, M-06!)
    //    - 2× matte-black chimney side cheek baffles hiding raw green CM4 PCB edge from rear side louvers (M-07!)
    //    - Baffle hood lip over harness port on pump side
    let mut adds: Vec<Solid> = Vec::new();
    adds.push(Solid::cylinder(
        v3(TURRET_X, TURRET_Y, 242.0),
        V3::Z,
        27.0,
        13.0,
    )?);
    // 4× vertical CM4 standoffs anchored solidly to Y = 176.0 divider wall (Y = 175.5..179.8) w/ 45° print-safe top/bottom gussets
    for &dx in &[-38.5, 38.5] {
        for &dz in &[-24.0, 24.0] {
            let sz = CM4_BASE_Z_CENTER + dz;
            adds.push(Solid::cylinder(v3(dx, 175.5, sz), V3::Y, 3.8, CM4_BASE_Y - 175.7)?);
            // 45° print-safe corbel above standoff (remember mouth-down print flips +Z to down!)
            let corbel = Profile::polygon(&[
                v2(175.5, sz + 3.0),
                v2(CM4_BASE_Y - 0.2, sz + 3.0),
                v2(175.5, sz + 3.0 + (CM4_BASE_Y - 175.7)),
            ]);
            adds.push(Plane::YZ.at(v3(dx - 2.5, 0.0, 0.0)).extrude(&corbel, 5.0)?);
        }
    }
    // Matte-black louver visual cheek baffles (X = ±43.2, Y = 196..227.5, Z = 190..253.5 -> blocks oblique sightlines to green CM4 PCB!)
    // + top exhaust visual screen (X = -43.5..+43.5, Y = 219..220.8, Z = 222..254 -> 6.2 mm rear chimney duct, 0 green PCB visible from any angle!)
    for sign in [-1.0, 1.0] {
        let (x0, x1) = if sign < 0.0 { (-44.4, -42.6) } else { (42.6, 44.4) };
        adds.push(Solid::cuboid(v3(x0, 196.0, 190.0), v3(x1, BODY_Y_REAR - WALL_OUTER + 0.5, roof_inner_z + 0.5)));
    }
    adds.push(Solid::cuboid(v3(-43.5, 219.0, 222.0), v3(43.5, 220.8, roof_inner_z + 0.5)));
    // Downward baffle lip over harness port on wet pump side
    adds.push(Solid::cuboid(v3(-14.0, 169.0, 246.0), v3(14.0, 172.5, 251.5)));

    upper = upper.union(&Solid::union_all(&adds)?)?;

    // 4. Bore turret bearing journal (Ø36.4, Z = 241.5..261.0) + true 235° stop-lug arc pocket (Z = 241.5..248.5, R = 22.4)
    //    leaving a SOLID 125° integral stop boss sector (R = 18.2..27.0) enforcing hard ±110.0° yaw stops (C-09!)
    //    + 0° tactile detent pocket + 4× CM4 M2.5 insert pilots!
    let mut turret_cuts = vec![
        // Full-height Ø36.4 bearing journal bore (Z = 241.5..261.0)
        Solid::cylinder(v3(TURRET_X, TURRET_Y, 241.5), V3::Z, (TURRET_JOURNAL_DIA + 0.4) * 0.5, 20.0)?,
        // 235° hard-stop lug pocket centered on +Y ([-27.5°, +207.5°], R = 22.4, Z = 241.5..248.5):
        // Leaves a 125° solid stop boss sector spanning [207.5°, 332.5°] (R = 18.2..27.0)!
        Solid::cylinder_sector(v3(TURRET_X, TURRET_Y, 241.5), V3::Z, 22.4, 7.0, 235.0)?
            .rotate(v3(TURRET_X, TURRET_Y, 0.0), V3::Z, -27.5),
        // 0° tactile spring-detent pocket at (TX, TY + 18.2, 254.0)
        Solid::cylinder(v3(TURRET_X, TURRET_Y + 17.5, 254.0), V3::Y, 1.6, 5.0)?,
    ];
    for &dx in &[-38.5, 38.5] {
        for &dz in &[-24.0, 24.0] {
            turret_cuts.push(Solid::cylinder(
                v3(dx, 175.0, CM4_BASE_Z_CENTER + dz),
                V3::Y,
                1.5,
                5.5,
            )?);
        }
    }
    upper = upper.cut_all(&turret_cuts)?;

    upper.check()?;
    ensure!(
        upper.components().len() == 1,
        "companion-upper must be 1 monolithic solid (got {})",
        upper.components().len()
    );
    Ok(upper)
}

/// 2D laser-cut profile for SendCutSend `ballast-plate-a36` (`162 × 212 mm`, `R8.0`, 5× Ø5.5 mm decoupled from feet).
pub fn ballast_plate_profile() -> Result<Profile> {
    let outer = Loop::rounded_rect(v2(0.0, BALLAST_Y_CENTER), BALLAST_W, BALLAST_D, BALLAST_R)?;
    let mut prof = Profile::new(outer);
    for &(bx, by) in &BALLAST_MOUNT_PTS {
        prof = prof.with_hole(Loop::circle(v2(bx, by), 2.75));
    }
    Ok(prof)
}

/// `4.76 mm` (`3/16"`) SendCutSend A36 laser-cut steel ballast plate (~`1.28 kg`) with true 90° CNC countersinks
/// (`Ø10.4 → Ø5.5 mm`, `2.5 mm` deep on underside `Z = 5.0`) so M5×12 FHCS sit 100% flush (M-02!).
pub fn build_ballast_plate() -> Result<Solid> {
    let prof = ballast_plate_profile()?;
    let mut plate = Plane::XY.at(v3(0.0, 0.0, BALLAST_Z0)).extrude(&prof, BALLAST_T)?;
    let mut csks = Vec::new();
    for &(bx, by) in &BALLAST_MOUNT_PTS {
        csks.push(Solid::cone(
            v3(bx, by, BALLAST_Z0 - 0.1),
            V3::Z,
            5.25, // Ø10.5 mm top of 90° countersink at Z = 5.0
            2.75, // Meets Ø5.5 mm through bore cleanly at Z = 7.4
            2.5,
        )?);
    }
    plate = plate.cut_all(&csks)?;
    plate.check()?;
    ensure!(plate.components().len() == 1, "ballast-plate-a36 must be 1 solid");
    Ok(plate)
}

/// Cast 40A platinum-silicone foot (`Ø16.0 × 5.0 mm`, single printable/moldable solid).
pub fn build_single_foot() -> Result<Solid> {
    let foot = Solid::cone(V3::ZERO, V3::Z, BODY_FOOT_DIA * 0.5, BODY_FOOT_DIA * 0.5 - 0.8, FOOT_H)?;
    foot.check()?;
    Ok(foot)
}

/// 4× cast 40A silicone feet positioned under the main body (`Z = 0.0 .. 5.0`).
pub fn build_body_feet() -> Result<Solid> {
    let one = build_single_foot()?;
    let all: Vec<Solid> = BODY_FOOT_PTS
        .iter()
        .map(|&(x, y)| one.translate(v3(x, y, 0.0)))
        .collect();
    Ok(Solid::compose(&all))
}

/// 2-color inlaid First Edition rear nameplate (`80.0 × 90.91 × 3.36 mm`, strictly disjoint black base & white artwork)
/// carrying a real ISO/IEC 18004 Version 1 scannable `21×21` Reed-Solomon QR code (`HTTPS://HOSM.US/C001`) via repo `qr.rs` (m-04!).
pub fn build_nameplate() -> Result<(Solid, Solid)> {
    let outer = Loop::rounded_rect(V2::ZERO, NAMEPLATE_W, NAMEPLATE_H, NAMEPLATE_R)?;
    let mut base_prof = Profile::new(outer);
    let sx = NAMEPLATE_W * 0.5 - NAMEPLATE_SCREW_INSET;
    let sz = NAMEPLATE_H * 0.5 - NAMEPLATE_SCREW_INSET;
    for &x in &[-sx, sx] {
        for &z in &[-sz, sz] {
            base_prof = base_prof.with_hole(Loop::circle(v2(x, z), 1.7)); // Ø3.4 M3 pass
        }
    }

    // Extrude black PETG plate along +Y (Plane::XZ normal is -Y, so extrude by -NAMEPLATE_T -> Y = 0..3.36)
    let mut plate = Plane::XZ.at(v3(0.0, 0.0, 0.0)).extrude(&base_prof, -NAMEPLATE_T)?;
    let mut cb_cuts = Vec::new();
    for &x in &[-sx, sx] {
        for &z in &[-sz, sz] {
            cb_cuts.push(Solid::cylinder(
                v3(x, NAMEPLATE_T - 1.0, z),
                V3::Y,
                3.1,
                2.0,
            )?);
        }
    }
    plate = plate.cut_all(&cb_cuts)?;

    // Build crisp white inlaid & raised artwork (0.72 mm inlay + 0.48 mm proud = 1.20 mm total thickness)
    let ink_depth = 0.72;
    let ink_rise = 0.48;
    let ink_y0 = NAMEPLATE_T - ink_depth;
    let ink_thick = ink_depth + ink_rise;
    // Face plane facing +Y with +x = -X (so text & QR read left-to-right when viewed from rear looking -Y!)
    let art_plane = Plane::new(v3(0.0, ink_y0, 0.0), -V3::X, V3::Y)?;

    let mut ink_parts: Vec<Solid> = Vec::new();

    // 1. Crisp outer border frame (0.8 mm stroke, inset 3.5 mm)
    let border_out = Loop::rounded_rect(V2::ZERO, NAMEPLATE_W - 7.0, NAMEPLATE_H - 7.0, 3.0)?;
    let border_in = Loop::rounded_rect(V2::ZERO, NAMEPLATE_W - 8.6, NAMEPLATE_H - 8.6, 2.2)?;
    ink_parts.push(art_plane.extrude(&Profile::new(border_out).with_hole(border_in), ink_thick)?);

    // 2. Geometric faucet-and-drop brand mark at top (Z = +31 mm)
    let mark_neck = Profile::new(Loop::rounded_rect(v2(0.0, 32.5), 11.0, 2.6, 1.3)?);
    let mark_stem = Profile::new(Loop::rounded_rect(v2(-4.2, 29.0), 2.6, 8.5, 1.2)?);
    let mark_drop = Profile::circle(v2(4.2, 27.5), 2.0);
    let mark = Solid::union_all(&[
        art_plane.extrude(&mark_neck, ink_thick)?,
        art_plane.extrude(&mark_stem, ink_thick)?,
        art_plane.extrude(&mark_drop, ink_thick)?,
    ])?;
    ink_parts.push(mark);

    // 3. Typography ("COMPANION", "FIRST EDITION", "UNIT C01 OF 50") + divider rule
    let font_bold = Font::find("Helvetica Neue", Kind::Bold)
        .or_else(|_| Font::find("Helvetica", Kind::Bold))
        .or_else(|_| Font::find("Arial", Kind::Bold))?;
    let font_reg = Font::find("Helvetica Neue", Kind::Regular)
        .or_else(|_| Font::find("Helvetica", Kind::Regular))
        .or_else(|_| Font::find("Arial", Kind::Regular))?;

    ink_parts.push(
        art_plane
            .shifted(v2(0.0, 17.5))
            .text(&font_bold, "COMPANION", 7.8, ink_thick, HAlign::Center, VAlign::Center)?,
    );
    ink_parts.push(
        art_plane
            .shifted(v2(0.0, 10.5))
            .extrude(&Profile::rect(V2::ZERO, 48.0, 0.8), ink_thick)?,
    );
    ink_parts.push(
        art_plane
            .shifted(v2(0.0, 4.5))
            .text(&font_reg, "FIRST EDITION", 5.2, ink_thick, HAlign::Center, VAlign::Center)?,
    );
    ink_parts.push(
        art_plane
            .shifted(v2(0.0, -2.5))
            .text(&font_reg, "UNIT C01 OF 50", 4.6, ink_thick, HAlign::Center, VAlign::Center)?,
    );

    // 4. Real ISO/IEC 18004 Version 1 (21×21, M-level Reed-Solomon) scannable QR code for HTTPS://HOSM.US/C001 (m-04!)
    let qr_matrix = qr::matrix("HTTPS://HOSM.US/C001")?;
    let qr_pitch_um: i64 = 1050; // 1.05 mm module pitch -> 22.05 × 22.05 mm crisp scannable badge
    let qr_joint_um: i64 = 20;
    let qr_size_mm = qr::SIZE as f64 * (qr_pitch_um as f64) * 0.001;
    let qr_cz = -23.5;
    let qr_polys = qr::polygons(&qr_matrix, qr_pitch_um, qr_joint_um);
    for rings in &qr_polys {
        let to_v2 = |ring: &[[i64; 2]]| -> Vec<V2> {
            // Note: art_plane has +x = -X (left-to-right from rear) and +y = +Z (up),
            // while qr::polygons has x left-to-right and y top-to-bottom. Reversing y flips winding,
            // so we reverse the ring point order to preserve CCW outer / CW hole!
            ring.iter()
                .rev()
                .map(|&[px, py]| {
                    let lx = (px as f64) * 0.001 - qr_size_mm * 0.5;
                    let ly = qr_cz + qr_size_mm * 0.5 - (py as f64) * 0.001;
                    v2(lx, ly)
                })
                .collect()
        };
        let mut prof = Profile::polygon(&to_v2(&rings[0]));
        for hole in &rings[1..] {
            prof.holes.push(Loop::polygon(&to_v2(hole)));
        }
        ink_parts.push(art_plane.extrude(&prof, ink_thick)?);
    }

    let ink = Solid::compose(&ink_parts);
    // Cut inlay pocket cleanly out of black plate so base & white ink are 100% disjoint!
    let ink_cut = art_plane
        .offset(-0.05)
        .extrude(&Profile::rect(V2::ZERO, NAMEPLATE_W, NAMEPLATE_H), ink_depth + 0.1)?;
    let inlay_only = ink.intersect(&ink_cut)?;
    let plate_cut = plate.cut(&inlay_only)?;

    plate_cut.check()?;
    ink.check()?;
    Ok((plate_cut, ink))
}
