//! Detachable 35.0 mm magnetic scale drip tray stack (DD-06):
//! - `drip-tray-base` (Z=5..9 floor + load-cell fixed mount + overload stops + retained male pogo snout + 45° cones + open magnet slots)
//! - `drip-tray-frame` (Z=23.2..27.7 floating weighing platform on TAL220B)
//! - `drip-tray-silicone-basin` (115+ mL cast 40A silicone lift-out basin w/ true Z = 19.0 overlapping mushroom-cap splash labyrinth!)
//! - `drip-tray-grate-316l` (1.5 mm brushed 316L SS harmonic-slotted grate Z=33.5..35.0 + SendCutSend DXF)

use crate::numbers::*;
use anyhow::{Result, ensure};
use hsm_kernel::{Loop, Plane, Profile, Solid, V3, v2, v3};

/// Helper: rounded rectangle with larger front corner radius (`r_front` at `-Y`) and tighter rear corner radius (`r_rear` at `+Y`).
fn tray_plan_loop(x_half: f64, y_front: f64, y_rear: f64, r_front: f64, r_rear: f64) -> Result<Loop> {
    let mut pen = hsm_kernel::Pen::new(v2(-x_half + r_front, y_front));
    pen = pen
        .line_to(v2(x_half - r_front, y_front))
        .arc_center(v2(x_half - r_front, y_front + r_front), v2(x_half, y_front + r_front), true)
        .line_to(v2(x_half, y_rear - r_rear))
        .arc_center(v2(x_half - r_rear, y_rear - r_rear), v2(x_half - r_rear, y_rear), true)
        .line_to(v2(-x_half + r_rear, y_rear))
        .arc_center(v2(-x_half + r_rear, y_rear - r_rear), v2(-x_half, y_rear - r_rear), true)
        .line_to(v2(-x_half, y_front + r_front))
        .arc_center(v2(-x_half + r_front, y_front + r_front), v2(-x_half + r_front, y_front), true);
    pen.close()
}

/// Fixed lower magnetic scale tray chassis (`180 × 171.8 mm`, `Z = 5.0 .. 22.5 mm`).
pub fn build_drip_tray_base() -> Result<Solid> {
    // 1. Floor slab Z = 5.0..9.0 (full 180 × 171.8 footprint, R12 front, R3 rear)
    let floor_loop = tray_plan_loop(TRAY_W * 0.5, TRAY_Y_FRONT, TRAY_Y_REAR, CORNER_ROUND, 3.0)?;
    let floor = Plane::XY
        .at(v3(0.0, 0.0, TRAY_BASE_Z0))
        .extrude(&Profile::new(floor_loop), TRAY_BASE_Z1 - TRAY_BASE_Z0)?;

    // 2. Inset perimeter plinth wall (inset 4.5 mm -> 171.0 × 162.8 mm, Z = 9.0..22.0)
    //    So the cast silicone basin's Z = 19.0 overhanging mushroom-cap eave overlaps 3.0 mm OUTSIDE with 2.0 mm radial air gap!
    let plinth_out = tray_plan_loop(85.5, TRAY_Y_FRONT + 4.5, TRAY_Y_REAR, 8.5, 2.5)?;
    let plinth_in = tray_plan_loop(82.5, TRAY_Y_FRONT + 7.5, TRAY_Y_REAR - 3.0, 6.0, 1.5)?;
    let plinth_wall = Plane::XY
        .at(v3(0.0, 0.0, TRAY_BASE_Z1 - 0.1))
        .extrude(&Profile::new(plinth_out).with_hole(plinth_in), 22.0 - TRAY_BASE_Z1 + 0.1)?;

    // 3. Dry rear connector & NAU7802SGI scale-PCB housing (Y = -36.0..-0.2, Z = 9.0..22.5)
    let rear_bay = Solid::cuboid(
        v3(-85.5, -36.0, TRAY_BASE_Z1 - 0.1),
        v3(85.5, TRAY_Y_REAR, 22.5),
    );

    // 4. Integral 1.5 mm TAL220B fixed-end load-cell mounting pad (Z = 9.0..10.5, Y = -68..-42)
    let lc_pad = Solid::cuboid(
        v3(-10.0, -68.0, TRAY_BASE_Z1 - 0.1),
        v3(10.0, -42.0, TRAY_FIXED_PAD_Z1),
    );

    // 5. 4× integral corner overload stops rising to Z = 23.9 (0.8 mm air gap under floating frame Z = 24.7)
    let mut stops = Vec::new();
    for &(sx, sy) in &[(-74.0, -44.0), (74.0, -44.0), (-74.0, -154.0), (74.0, -154.0)] {
        stops.push(Solid::cylinder(v3(sx, sy, TRAY_BASE_Z1 - 0.1), V3::Z, 5.0, 23.9 - TRAY_BASE_Z1 + 0.1)?);
    }

    // 6. Male pogo connector snout extending cleanly into companion-lower's recessed 4.0 mm drip alcove (Y = -1.0..+3.60)
    let pogo_snout = Solid::cuboid(
        v3(-12.6, -1.0, POGO_Z - 3.6),
        v3(12.6, POGO_MALE_FACE_Y, POGO_Z + 3.6),
    );

    // 7. 2× exact 45° male alignment centering cones at (X = ±70.0, Y = -0.7..+2.3, R = 4.80 -> 1.80, m-08!)
    //    Matches companion-lower female cone (R = 4.48 -> 1.68 over Y = -0.2..+2.6) with 0.18 mm uniform radial clearance!
    let cone_l = Solid::cone(v3(-POGO_CONE_X, TRAY_Y_REAR - 0.5, POGO_Z), V3::Y, 4.80, 1.80, 3.0)?;
    let cone_r = Solid::cone(v3(POGO_CONE_X, TRAY_Y_REAR - 0.5, POGO_Z), V3::Y, 4.80, 1.80, 3.0)?;

    let mut all_parts = vec![floor, plinth_wall, rear_bay, lc_pad, pogo_snout, cone_l, cone_r];
    all_parts.extend(stops);
    let mut base = Solid::union_all(&all_parts)?;

    // 8. Cuts: rear potted NAU7802SGI PCB cavity, stepped retained male pogo socket, top-loading magnet slots, M5 countersinks
    let mut cuts: Vec<Solid> = Vec::new();
    // Dry PCB bay inside rear housing (Y = -32..-6, X ∈ [-30, +30], Z = 10.5..24.5)
    cuts.push(Solid::cuboid(
        v3(-30.0, -32.0, 10.5),
        v3(30.0, -6.0, 24.5),
    ));
    // Stepped male pogo retention seat (M-08!):
    //   - Front nose opening (Y = 1.75..3.8, X ∈ [-8.97, +8.97]) creates a 1.85 mm solid front retention shoulder!
    //   - Rear ear-plate channel (Y = -6.5..1.75, X ∈ [-11.9, +11.9]) loads pogo from inside PCB bay + 2× Ø1.4 screw pilots at X = ±10.22!
    cuts.push(Solid::cuboid(
        v3(-8.97, POGO_MALE_FACE_Y - 1.95, POGO_Z - 2.2),
        v3(8.97, POGO_MALE_FACE_Y + 0.5, POGO_Z + 2.2),
    ));
    cuts.push(Solid::cuboid(
        v3(-11.9, -6.5, POGO_Z - 2.2),
        v3(11.9, POGO_MALE_FACE_Y - 1.85, POGO_Z + 2.2),
    ));
    for sign in [-1.0, 1.0] {
        cuts.push(Solid::cylinder(
            v3(sign * 10.22, POGO_MALE_FACE_Y - 2.0, POGO_Z),
            V3::Y,
            0.70,
            2.2,
        )?);
    }

    // 2× Top-loading concealed N52 magnet pockets behind 1.4 mm rear skin (X = ±58, Y = -4.9..-1.6, M-01!)
    // Opens cleanly from top of rear_bay (Z = 22.5, fully hidden under silicone basin eave) -> strictly 1 mesh shell!
    for sign in [-1.0, 1.0] {
        let mx = sign * POGO_MAGNET_X;
        cuts.push(Solid::cylinder(v3(mx, -4.9, POGO_Z), V3::Y, 5.15, 3.3)?);
        cuts.push(Solid::cuboid(
            v3(mx - 5.15, -4.9, POGO_Z),
            v3(mx + 5.15, -1.6, 23.5),
        ));
    }

    // 2× countersunk M5×12 FHCS holes into TAL220B fixed end (Y = -49.0, -64.0)
    for &my in &[-49.0, -64.0] {
        cuts.push(Solid::cylinder(v3(0.0, my, TRAY_BASE_Z0 - 1.0), V3::Z, 2.75, 7.5)?);
        cuts.push(Solid::cone(v3(0.0, my, TRAY_BASE_Z0 - 0.1), V3::Z, 5.1, 2.75, 2.7)?);
    }

    base = base.cut_all(&cuts)?;
    base.check()?;
    ensure!(base.components().len() == 1, "drip-tray-base must be 1 solid");
    Ok(base)
}

/// Floating PET-GF15 weighing frame (`Z = 23.2 .. 27.7 mm`), supported strictly by the TAL220B free end.
pub fn build_drip_tray_frame() -> Result<Solid> {
    let upper_boss = Solid::cuboid(
        v3(-10.0, -126.0, LOADCELL_Z1),
        v3(10.0, -100.0, TRAY_UPPER_BOSS_Z1 + 0.1),
    );
    let deck_loop = tray_plan_loop(86.0, TRAY_Y_FRONT + 4.0, -5.0, 10.0, 3.0)?;
    let deck = Plane::XY
        .at(v3(0.0, 0.0, TRAY_UPPER_BOSS_Z1))
        .extrude(&Profile::new(deck_loop), TRAY_FRAME_Z1 - TRAY_UPPER_BOSS_Z1)?;

    let mut frame = upper_boss.union(&deck)?;

    let mut cuts: Vec<Solid> = Vec::new();
    for &my in &[-104.0, -119.0] {
        cuts.push(Solid::cylinder(v3(0.0, my, LOADCELL_Z1 - 0.5), V3::Z, 2.2, 6.0)?);
        cuts.push(Solid::cylinder(v3(0.0, my, TRAY_FRAME_Z1 - 2.0), V3::Z, 4.0, 2.5)?);
    }
    for sign in [-1.0, 1.0] {
        let (x0, x1) = if sign < 0.0 { (-76.0, -14.0) } else { (14.0, 76.0) };
        let relief = Loop::rounded_rect(v2((x0 + x1) * 0.5, -86.5), x1 - x0, 142.0, 5.0)?;
        cuts.push(
            Plane::XY
                .at(v3(0.0, 0.0, TRAY_FRAME_Z1 - 1.9))
                .extrude(&Profile::new(relief), 2.5)?,
        );
    }

    frame = frame.cut_all(&cuts)?;
    frame.check()?;
    ensure!(frame.components().len() == 1, "drip-tray-frame must be 1 solid");
    Ok(frame)
}

/// Lift-out dishwasher-safe cast 40A platinum-silicone spill basin (`115+ mL`) with **`3.0 mm` overhanging mushroom-cap eave**
/// dropping to **`Z = 19.0 mm`** (`3.0 mm` vertical splash-labyrinth overlap below the `Z = 22.0 mm` base plinth rim, M-03!).
pub fn build_drip_tray_silicone_basin() -> Result<Solid> {
    // 1. Outer mushroom-cap body extending to full 180.0 × 171.6 mm (X ∈ [-90, +90], Y ∈ [-172.0, -0.4], Z = 27.7..35.0)
    let outer_loop = tray_plan_loop(TRAY_W * 0.5, TRAY_Y_FRONT, -0.4, CORNER_ROUND, 3.0)?;
    let main_body = Plane::XY
        .at(v3(0.0, 0.0, TRAY_FRAME_Z1))
        .extrude(&Profile::new(outer_loop.clone()), TRAY_Z_TOP - TRAY_FRAME_Z1)?;

    // 2. True vertical splash-labyrinth overhanging mushroom-cap eave (M-03!):
    //    - Full perimeter upper skirt Z = 23.6..27.9 (clears rear_bay Z = 22.5 by +1.1 mm)
    //    - Left, Front & Right full-drop labyrinth skirt Z = 19.0..23.8 (overlaps 3.0 mm BELOW the Z = 22.0 plinth rim
    //      with 2.0 mm horizontal radial air gap X = ±87.5 vs ±85.5 and Y_front = -169.5 vs -167.5 — hides load cell 100%!)
    let eave_inner = tray_plan_loop(87.5, TRAY_Y_FRONT + 2.5, -2.9, 9.8, 2.0)?;
    let eave_full = Plane::XY
        .at(v3(0.0, 0.0, 19.0))
        .extrude(&Profile::new(outer_loop).with_hole(eave_inner), TRAY_FRAME_Z1 - 19.0 + 0.2)?;
    // Trim only the rear center strip (X ∈ [-86.8, +86.8], Y = -4.0..+1.0) below Z = 23.6 so it clears rear_bay (X ∈ [-85.5, +85.5], Z ≤ 22.5)!
    let rear_bay_relief = Solid::cuboid(v3(-86.8, -4.0, 18.0), v3(86.8, 1.0, 23.6));
    let eave_skirt = eave_full.cut(&rear_bay_relief)?;

    // 3. Twin recessed bottom sump lobes nesting cleanly into drip-tray-frame's reliefs (Z = 25.9..27.8) for >120 mL wet volume!
    let mut parts = vec![main_body, eave_skirt];
    for sign in [-1.0, 1.0] {
        let cx = sign * 45.0;
        let lobe = Loop::rounded_rect(v2(cx, -86.5), 61.0, 141.0, 4.5)?;
        parts.push(
            Plane::XY
                .at(v3(0.0, 0.0, TRAY_FRAME_Z1 - 1.8))
                .extrude(&Profile::new(lobe), 2.0)?,
        );
    }
    let mut basin = Solid::union_all(&parts)?;

    // 4. Cuts: flush stainless grate shelf (Z = 33.5..35.5) + main spill cavity (Z = 29.2..34.0) + twin sump wells (Z = 27.4..29.5)
    let grate_shelf = tray_plan_loop(83.3, -164.3, -7.7, 9.3, 5.3)?;
    let main_well = tray_plan_loop(79.5, -160.5, -11.5, 7.0, 4.0)?;
    let mut cuts = vec![
        Plane::XY
            .at(v3(0.0, 0.0, TRAY_BASIN_Z1))
            .extrude(&Profile::new(grate_shelf), 3.0)?,
        Plane::XY
            .at(v3(0.0, 0.0, TRAY_FRAME_Z1 + 1.5))
            .extrude(&Profile::new(main_well), TRAY_BASIN_Z1 - (TRAY_FRAME_Z1 + 1.5) + 0.5)?,
    ];
    for sign in [-1.0, 1.0] {
        let cx = sign * 45.0;
        let sump_well = Loop::rounded_rect(v2(cx, -86.5), 57.0, 137.0, 3.5)?;
        cuts.push(
            Plane::XY
                .at(v3(0.0, 0.0, TRAY_FRAME_Z1 - 0.3))
                .extrude(&Profile::new(sump_well), 2.5)?,
        );
    }

    basin = basin.cut_all(&cuts)?;
    basin.check()?;
    ensure!(basin.components().len() == 1, "drip-tray-silicone-basin must be 1 solid");
    Ok(basin)
}

/// 2D laser-cut SendCutSend profile for `drip-tray-grate-316l` (`166 × 156 × 1.5 mm` brushed 316L SS).
pub fn drip_tray_grate_profile() -> Result<Profile> {
    let outer = tray_plan_loop(83.0, -164.0, -8.0, 9.0, 5.0)?;
    let mut prof = Profile::new(outer);

    let slot_pitch = 2.0 * FLUTE_PITCH;
    let slot_w = FLUTE_WIDTH; // 4.00 mm
    for k in -7..=7 {
        let sx = k as f64 * slot_pitch;
        prof = prof.with_hole(Loop::slot(v2(sx, -121.0), 62.0, slot_w, 90.0));
        if k == 0 {
            prof = prof.with_hole(Loop::slot(v2(sx, -56.0), 50.0, slot_w, 90.0));
        } else {
            prof = prof.with_hole(Loop::slot(v2(sx, -53.0), 58.0, slot_w, 90.0));
        }
    }
    prof = prof.with_hole(Loop::circle(v2(0.0, -17.0), 7.0));
    Ok(prof)
}

/// Brushed `1.5 mm` 316L stainless steel slotted grate seated flush at `Z = 33.5 .. 35.0 mm`.
pub fn build_drip_tray_grate() -> Result<Solid> {
    let prof = drip_tray_grate_profile()?;
    let grate = Plane::XY
        .at(v3(0.0, 0.0, TRAY_BASIN_Z1))
        .extrude(&prof, TRAY_GRATE_T)?;
    grate.check()?;
    ensure!(grate.components().len() == 1, "drip-tray-grate-316l must be 1 solid");
    Ok(grate)
}

/// 4× cast 40A platinum-silicone feet under the detachable scale tray (`Z = 0.0 .. 5.0`).
pub fn build_tray_feet() -> Result<Solid> {
    let one = Solid::cone(V3::ZERO, V3::Z, BODY_FOOT_DIA * 0.5, BODY_FOOT_DIA * 0.5 - 0.8, FOOT_H)?;
    let all: Vec<Solid> = TRAY_FOOT_PTS
        .iter()
        .map(|&(x, y)| one.translate(v3(x, y, 0.0)))
        .collect();
    Ok(Solid::compose(&all))
}
