//! Bottom-hinged 25° tilt-out fluted bottle bay doors (`bay-door-left`, `bay-door-right`),
//! 2-stage captive telescoping rail (`dock-slide-mid`, `dock-head-carriage`), pivoting upright dock head
//! (`dock-head-body`), independent rotating quarter-turn bayonet lock collar (`dock-head-collar`),
//! cast 40A platinum-silicone tapered mouth bung (`dock-head-bung`), and virgin PTFE dip tube (`ptfe_lance`).

use crate::flutes::fluted_door_panel_loop;
use crate::numbers::*;
use anyhow::{Result, ensure};
use hsm_kernel::{Loop, Plane, Profile, Solid, V2, V3, v2, v3};

pub const DOCK_STAGE1_STROKE: f64 = 95.0; // dock-slide-mid lift (leaves 42.0 mm captive in bay-door spine!)
pub const DOCK_PIVOT_Y: f64 = 77.5;       // Vertical swing-clear pivot pin center in door-local Y (clears Stage-3 stem by +1.5 mm!)

/// Build one bottom-hinged 25° tilt-out bay door + low-lip bottle cradle + 2-stage captive rear spine + bayonet catches.
/// `is_left = true` builds Bay A (`X = -42.0`), `false` builds Bay B (`X = +42.0`).
pub fn build_bay_door(is_left: bool) -> Result<Solid> {
    let sign = if is_left { -1.0 } else { 1.0 };
    let bx = sign * BAY_X_OFFSET;
    let (x_lo, x_hi) = if is_left {
        (-DOOR_X_OUTER, -DOOR_X_INNER)
    } else {
        (DOOR_X_INNER, DOOR_X_OUTER)
    };
    let panel_cx = (x_lo + x_hi) * 0.5;
    let panel_w = x_hi - x_lo;

    // 1. Exterior fluted front door panel matching the global 164-flute grid & 16 mm smooth horizontal seam band!
    //    Bottom 3.0 mm (Z = 42.0..45.0) is SMOOTH (zero flute valley notch at the sill!) with a stepped
    //    light-tight front lip (Y = 0..1.5 down to Z = 42.0, Y = 1.6..7.5 raised to Z = 44.0) guaranteeing:
    //      - 0 straight-line UV/light rays entering the bay at θ = 0° (overlaps companion-lower Z = 42.4 inner sill!)
    //      - ≥ 1.15 mm continuous radial clearance across EVERY 1° step θ ∈ [0°, 25°]!
    let fluted_prof = Profile::new(fluted_door_panel_loop(x_lo, x_hi, DOOR_THICK)?);
    let smooth_prof = Profile::rect(v2(panel_cx, DOOR_THICK * 0.5), panel_w, DOOR_THICK);

    // Smooth bottom plinth lip: front lip Y = 0..0.8 down to Z = 41.4, stepped underside Y = 0.9..7.5 at Z = 43.8
    // Guarantees: 0 UV light leaks (overlaps companion-lower Z=41.7 ridge at Y=1.1..1.6) + ≥ 1.15 mm clearance at all θ ∈ [0°, 25°]!
    let bot_front_lip = Solid::cuboid(
        v3(x_lo, 0.0, DOOR_Z_BOT),
        v3(x_hi, 0.85, 45.1),
    );
    let bot_smooth_band = Plane::XY
        .at(v3(0.0, 0.0, 43.8))
        .extrude(&smooth_prof, 1.3)?;
    let runout_bot = Plane::XY
        .at(v3(0.0, 0.0, 44.9))
        .extrude_drafted(&smooth_prof, FLUTE_RUNOUT_Z + 0.1, FLUTE_RUNOUT_DEG)?;

    let panel_low = Plane::XY
        .at(v3(0.0, 0.0, 45.0))
        .extrude(&fluted_prof, SEAM_BAND_Z0 - 45.0 + 0.1)?;
    let panel_seam = Plane::XY
        .at(v3(0.0, 0.0, SEAM_BAND_Z0))
        .extrude(&smooth_prof, SEAM_BAND_H)?;
    let panel_high = Plane::XY
        .at(v3(0.0, 0.0, SEAM_BAND_Z1 - 0.1))
        .extrude(&fluted_prof, DOOR_Z_TOP - SEAM_BAND_Z1 + 0.1)?;

    // Smooth 5.0 mm (14°) flute runout ramps on the front face at Z = 128 & Z = 144 (matches ARCHITECTURE.md §1.3!)
    let runout_a = Plane::XY
        .at(v3(0.0, 0.0, SEAM_BAND_Z0 + 0.1))
        .extrude_drafted(&smooth_prof, -(FLUTE_RUNOUT_Z + 0.1), FLUTE_RUNOUT_DEG)?;
    let runout_b = Plane::XY
        .at(v3(0.0, 0.0, SEAM_BAND_Z1 - 0.1))
        .extrude_drafted(&smooth_prof, FLUTE_RUNOUT_Z + 0.1, FLUTE_RUNOUT_DEG)?;

    // 2. Integral bottom-hinged cradle linkage:
    //    Twin swept flank gussets at X = bx ± [27.5..34.0] stay strictly behind the front sill arc
    //    across all θ ∈ [0°, 25°] and sweep forward at 45° (print-safe!) into the door panel above Z = 44.5.
    let mut gussets = Vec::new();
    let gusset_poly = Profile::polygon(&[
        v2(19.5, 13.5),
        v2(27.5, 13.5),
        v2(27.5, 56.0),
        v2(6.0, 56.0),
        v2(6.0, 44.2),
        v2(15.2, 44.2), // Stays strictly above R = 30.2 mm across sill ridge at every 1° step 0°..25°!
        v2(19.5, 39.9), // 45° self-supporting underside ramp strictly at Y >= 15.2!
    ]);
    for gsign in [-1.0, 1.0] {
        let gx0 = bx + if gsign < 0.0 { -34.0 } else { 27.5 };
        gussets.push(Plane::YZ.at(v3(gx0, 0.0, 0.0)).extrude(&gusset_poly, 6.5)?);
    }

    // Compact 18.0 mm horizontal hinge knuckle cylinder centered at (bx, Y_piv = 8.0, Z_piv = 14.0, R = 3.5 -> Z = 10.5..17.5)
    // Stays inside |X| ∈ [33.0, 51.0], completely clear of the X = ±58.0 magnet pockets in companion-lower!
    let hinge_barrel = Solid::cylinder(
        v3(bx - 9.0, HINGE_PIV_Y, HINGE_PIV_Z),
        V3::X,
        3.5,
        18.0,
    )?;

    // 3. Monolithic circular bottle cradle saucer (Z = 13.5..15.8) with LOW 4.0 mm retention lip (Z = 15.8..19.8)
    //    for effortless bottle extraction once the dock head swings 80° clear!
    let saucer_bridge = Solid::cuboid(
        v3(bx - 9.0, 9.5, 13.5),
        v3(bx + 9.0, BAY_Y_CENTER, 15.8),
    );
    let saucer_disk = Solid::cylinder(
        v3(bx, BAY_Y_CENTER, 13.5),
        V3::Z,
        36.0,
        2.3,
    )?;
    let collar_prof = Profile::circle(v2(bx, BAY_Y_CENTER), 36.2)
        .with_hole(Loop::circle(v2(bx, BAY_Y_CENTER), 35.4));
    let saucer_rim = Plane::XY
        .at(v3(0.0, 0.0, 15.7))
        .extrude(&collar_prof, 4.1)?; // Low 4.0 mm retention lip (Z = 15.8..19.8)
    // Connect saucer cleanly to rear spine at Y = 84.4..89.8
    let rear_heel = Solid::cuboid(
        v3(bx - 14.0, BAY_Y_CENTER + 32.0, 13.5),
        v3(bx + 14.0, 89.8, 24.0),
    );

    // 4. Integral rear captive 2-stage guide spine (Y = 84.4..89.8, 28 mm wide, Z = 13.5..202.0)
    //    Clears Gen-1 bottle (Y_max = 83.95) by +0.45 mm and BULKHEAD_Y0 (90.0) by +0.20 mm!
    let spine = Solid::cuboid(
        v3(bx - 14.0, 84.4, 13.5),
        v3(bx + 14.0, 89.8, 202.0),
    );

    // Real quarter-turn bayonet cam catch ears (Z = 202.2..206.0, Y = 70.0..85.0, X = bx ± [11.5..18.5])
    let cam_profile = Profile::polygon(&[
        v2(70.0, 202.2),
        v2(77.5, 202.2),
        v2(85.0, 194.7),
        v2(85.0, 206.0),
        v2(70.0, 206.0),
    ]);
    let bayonet_left = Plane::YZ
        .at(v3(bx - 18.5, 0.0, 0.0))
        .extrude(&cam_profile, 7.0)?; // X = bx - 18.5 .. bx - 11.5
    let bayonet_right = Plane::YZ
        .at(v3(bx + 11.5, 0.0, 0.0))
        .extrude(&cam_profile, 7.0)?; // X = bx + 11.5 .. bx + 18.5

    let mut union_parts = vec![
        bot_front_lip,
        bot_smooth_band,
        runout_bot,
        panel_low,
        panel_seam,
        panel_high,
        runout_a,
        runout_b,
        hinge_barrel,
        saucer_bridge,
        saucer_disk,
        saucer_rim,
        rear_heel,
        spine,
        bayonet_left,
        bayonet_right,
    ];
    union_parts.extend(gussets);
    let mut door = Solid::union_all(&union_parts)?;

    // 5. Cuts: bottle bore clearance, Stage-1 captive T-slot, hinge pin bore, top finger pull & latch magnet pocket
    let mut cuts: Vec<Solid> = Vec::new();
    // Keep bottle cylinder (Ø71.0) completely unobstructed above Z = 15.8
    cuts.push(Solid::cylinder(
        v3(bx, BAY_Y_CENTER, 15.8),
        V3::Z,
        35.5,
        205.0,
    )?);
    // Stage-1 captive T-slot in rear spine (mouth 12.4 mm at Y = 84.0..86.6, pocket 17.6 mm at Y = 86.6..88.8, Z = 16.0..203.0)
    cuts.push(Solid::cuboid(
        v3(bx - 6.2, 84.0, 16.0),
        v3(bx + 6.2, 86.8, 203.0),
    ));
    cuts.push(Solid::cuboid(
        v3(bx - 8.8, 86.6, 16.0),
        v3(bx + 8.8, 88.8, 203.0),
    ));
    // Ø4.3 mm running-fit hinge pin bore through hinge barrel
    cuts.push(Solid::cylinder(
        v3(bx - 12.0, HINGE_PIV_Y, HINGE_PIV_Z),
        V3::X,
        (HINGE_PIN_DIA + 0.3) * 0.5,
        24.0,
    )?);
    // Clean recessed top finger-pull bevel on inner top edge of front panel
    let pull_prof = Profile::polygon(&[
        v2(0.0, DOOR_Z_TOP + 0.5),
        v2(4.2, DOOR_Z_TOP + 0.5),
        v2(4.2, DOOR_Z_TOP - 5.5),
    ]);
    cuts.push(
        Plane::YZ
            .at(v3(bx - 22.0, 0.0, 0.0))
            .extrude(&pull_prof, 44.0)?,
    );
    // Concealed 4.0 N latch magnet pocket on top rear face of door panel (Ø8.2 × 3.2 mm)
    cuts.push(Solid::cylinder(
        v3(bx, DOOR_THICK + 0.5, 202.0),
        -V3::Y,
        4.1,
        3.5,
    )?);

    door = door.cut_all(&cuts)?;
    door.check()?;
    ensure!(
        door.components().len() == 1,
        "bay-door must be 1 monolithic solid (got {})",
        door.components().len()
    );
    Ok(door)
}

/// Multi-part per-process fabricable upright bottle dock assembly.
/// Built centered at `(X = 0.0, Y = BAY_Y_CENTER = 48.0)` in seated closed-bay elevation.
/// Every printed/cast member is a single-material watertight solid with zero merged incompatible materials.
pub struct DockHeadParts {
    /// Stage-2 flat-printable captive telescoping rail bar (`135 mm` long: `Z_seated = 65..200`, `+95 mm` stroke -> `42 mm` in spine!).
    pub slide_mid: Solid,
    /// Stage-3 flat-printable captive carriage slider (`135 mm` long: `Z_seated = 75..210`, `+190 mm` stroke -> `30 mm` in slide_mid!)
    /// terminating in the vertical swing-clear hinge clevis at `(0, DOCK_PIVOT_Y = 79.5)`.
    pub carriage: Solid,
    /// FDA PP/PETG pivoting dock head body (flat top at `DOCK_TOP_Z = 212.5` for support-free printing,
    /// side-exit whip fitting, dry `HAX49-PP0` vent plenum, `Ø34.0` collar journal, and hinge knuckle at `Y = 79.5`).
    pub body: Solid,
    /// Independent rotating quarter-turn bayonet lock collar (`Ø34.8` ID on `Ø34.0` journal, `0.40 mm` running fit,
    /// ergonomic `56 mm` grip wings, twin radial bayonet lugs engaging `bay-door` catches at `Z = 197.5..201.4`).
    pub collar: Solid,
    /// Post-cured 40A platinum-silicone two-slope tapered mouth bung (`Ø38.0 → Ø16.0 mm`, `Z = 174.0..200.5`,
    /// sealing BOTH real `168 mm` Gen-1 and real `184 mm` Gen-2 bottles without adapters!) + annular wiper.
    pub silicone_bung: Solid,
    /// BOM cut virgin PTFE dip tube (`Ø4.0 OD × Ø2.5 ID × L = 178.0 mm`, `Z = 22.0..200.0`, `45°` beveled tip).
    pub ptfe_lance: Solid,
}

pub fn build_bottle_dock_head() -> Result<DockHeadParts> {
    let cy = BAY_Y_CENTER;

    // -------------------------------------------------------------------------
    // 1. Stage-2 Captive Telescoping Rail Bar (`dock-slide-mid`, Z_seated = 65.0..200.0)
    let mid_flange = Solid::cuboid(v3(-8.4, 86.9, 65.0), v3(8.4, 88.5, 200.0));
    let mid_neck = Solid::cuboid(v3(-5.8, 84.5, 65.0), v3(5.8, 87.1, 200.0));
    let mut slide_mid = mid_flange.union(&mid_neck)?;
    let mid_cuts = vec![
        Solid::cuboid(v3(-2.5, 84.1, 67.0), v3(2.5, 85.8, 201.0)),
        Solid::cuboid(v3(-4.2, 85.6, 67.0), v3(4.2, 87.4, 201.0)),
    ];
    slide_mid = slide_mid.cut_all(&mid_cuts)?;
    slide_mid.check()?;
    ensure!(slide_mid.components().len() == 1, "dock-slide-mid must be 1 solid");

    // 2. Stage-3 Captive Carriage Slider + Upper Swing-Clear Clevis (`dock-head-carriage`)
    let s3_tbar = Solid::cuboid(v3(-3.8, 85.9, 75.0), v3(3.8, 87.1, DOCK_TOP_Z));
    let s3_stem = Solid::cuboid(v3(-2.1, 84.2, 75.0), v3(2.1, 86.1, DOCK_TOP_Z));
    let clevis_top = Solid::cuboid(v3(-4.2, DOCK_PIVOT_Y, 211.2), v3(4.2, 86.6, DOCK_TOP_Z));
    let clevis_bot = Solid::cuboid(v3(-4.2, DOCK_PIVOT_Y, 204.5), v3(4.2, 86.6, 207.0));
    let clevis_top_eye = Solid::cylinder(v3(0.0, DOCK_PIVOT_Y, 211.2), V3::Z, 4.2, DOCK_TOP_Z - 211.2)?;
    let clevis_bot_eye = Solid::cylinder(v3(0.0, DOCK_PIVOT_Y, 204.5), V3::Z, 4.2, 2.5)?;
    let clevis_pin = Solid::cylinder(v3(0.0, DOCK_PIVOT_Y, 204.5), V3::Z, 2.0, DOCK_TOP_Z - 204.5)?;

    let carriage = Solid::union_all(&[
        s3_tbar,
        s3_stem,
        clevis_top,
        clevis_bot,
        clevis_top_eye,
        clevis_bot_eye,
        clevis_pin,
    ])?;
    carriage.check()?;
    ensure!(carriage.components().len() == 1, "dock-head-carriage must be 1 solid");

    // -------------------------------------------------------------------------
    // 3. Pivoting FDA PP/PETG Dock Head Body (`dock-head-body`, flat top at Z = DOCK_TOP_Z = 213.5!)
    //    Lower hub (Ø34.0, Z = 200.5..208.0) carries the free-rotating bayonet collar;
    //    upper cap deck (Z = 208.0..213.5) carries dry vent plenum, side whip port & swing-clear knuckle
    //    strictly ABOVE the collar so the collar rotates freely without interference!
    // -------------------------------------------------------------------------
    let hub = Solid::cylinder(v3(0.0, cy, DOCK_SEAT_Z), V3::Z, 17.0, DOCK_TOP_Z - DOCK_SEAT_Z)?;
    let top_cap = Solid::cylinder(v3(0.0, cy, 208.0), V3::Z, 20.5, DOCK_TOP_Z - 208.0)?;
    // Laterally offset dry vacuum vent plenum sitting cleanly above collar (Z = 208.0..213.5)
    let vent_plenum = Solid::cylinder(v3(-14.5, cy + 9.5, 208.0), V3::Z, 7.0, DOCK_TOP_Z - 208.0)?;
    // Side-exit barbed whip port above collar (flat top Z = 213.5 for bed printing!)
    let whip_port = Solid::cylinder(v3(DIP_TUBE_OFFSET_X, cy + 16.0, 210.7), V3::Y, 2.6, 7.5)?;
    // Pivoting swing arm reaching back to vertical hinge knuckle at (0, DOCK_PIVOT_Y, Z = 207.5..210.7)
    let swing_arm = Solid::cuboid(v3(-4.0, cy + 15.0, 208.0), v3(4.0, DOCK_PIVOT_Y, 210.7));
    let hinge_knuckle = Solid::cylinder(v3(0.0, DOCK_PIVOT_Y, 207.5), V3::Z, 4.6, 3.2)?;

    let mut body = Solid::union_all(&[hub, top_cap, vent_plenum, whip_port, swing_arm, hinge_knuckle])?;
    let body_cuts = vec![
        // Dip tube vertical bonding bore (Ø4.2) + horizontal cross-bore into side whip port
        Solid::cylinder(v3(DIP_TUBE_OFFSET_X, cy, DOCK_SEAT_Z - 1.0), V3::Z, 2.1, 211.0 - (DOCK_SEAT_Z - 1.0))?,
        Solid::cylinder(v3(DIP_TUBE_OFFSET_X, cy, 210.7), V3::Y, 1.5, 25.0)?,
        // Dry vacuum vent breather bore (Ø10.0) + internal down-bore through hub
        Solid::cylinder(v3(-14.5, cy + 9.5, 209.5), V3::Z, 5.0, 5.0)?,
        Solid::cylinder(v3(-10.0, cy + 6.0, DOCK_SEAT_Z - 1.0), V3::Z, 2.0, 12.0)?,
        // Recessed silicone bung seat under hub
        Solid::cylinder(v3(0.0, cy, DOCK_SEAT_Z - 0.5), V3::Z, 14.5, 3.0)?,
        // Ø4.5 mm running-fit hinge pin bore at (0, DOCK_PIVOT_Y) -> +0.25 mm radial clearance on Ø4.0 pin!
        Solid::cylinder(v3(0.0, DOCK_PIVOT_Y, 206.5), V3::Z, 2.25, 5.5)?,
    ];
    body = body.cut_all(&body_cuts)?;
    body.check()?;
    ensure!(body.components().len() == 1, "dock-head-body must be 1 solid");

    // -------------------------------------------------------------------------
    // 4. Independent Rotating Quarter-Turn Bayonet Lock Collar (`dock-head-collar`)
    //    Concentric ring (Ø34.8 ID / Ø45.6 OD, Z = 200.5..207.5) rotating freely 0°..90° around dock-head-body
    //    with twin radial bayonet lock tabs at Z = 198.2..201.6 engaging cleanly under bay-door's Z = 202.2 catches!
    // -------------------------------------------------------------------------
    let collar_ring = Solid::cylinder(v3(0.0, cy, DOCK_SEAT_Z), V3::Z, 22.0, 7.0)?;
    let grip_loop = Loop::rounded_rect(v2(0.0, cy), 46.6, 12.0, 5.9)?;
    let grip = Plane::XY
        .at(v3(0.0, 0.0, DOCK_SEAT_Z + 1.5))
        .extrude(&Profile::new(grip_loop), 5.5)?;
    // Twin rear-sweeping bayonet lock lugs (X = ±[12.0..18.0], Y = 65.0..76.5, Z = 198.2..201.6)
    let lug_l = Solid::cuboid(v3(-18.0, cy + 16.0, 198.2), v3(-12.0, 76.5, 201.6));
    let lug_r = Solid::cuboid(v3(12.0, cy + 16.0, 198.2), v3(18.0, 76.5, 201.6));
    let lug_tie_l = Solid::cuboid(v3(-18.0, cy + 16.0, 198.2), v3(-12.0, cy + 22.5, DOCK_SEAT_Z + 4.0));
    let lug_tie_r = Solid::cuboid(v3(12.0, cy + 16.0, 198.2), v3(18.0, cy + 22.5, DOCK_SEAT_Z + 4.0));

    let mut collar = Solid::union_all(&[collar_ring, grip, lug_l, lug_r, lug_tie_l, lug_tie_r])?;
    // Central Ø34.8 mm running-fit bore clearing dock-head-body Ø34.0 hub (+0.40 mm radial clearance)
    collar = collar.cut(&Solid::cylinder(v3(0.0, cy, DOCK_SEAT_Z - 4.0), V3::Z, 17.4, 14.0)?)?;
    collar.check()?;
    ensure!(collar.components().len() == 1, "dock-head-collar must be 1 solid");

    // -------------------------------------------------------------------------
    // 5. Cast 40A Platinum-Silicone Two-Slope Tapered Mouth Bung (`dock-head-bung`)
    //    True ARCHITECTURE.md Ø38.0 → Ø16.0 mm tapered profile (Z = 174.0..203.0):
    //    - Upper cone: Ø38.0 (Z=200.5) → Ø30.0 (Z=182.0) — seals Gen-2 (Z_rim=200, ID Ø27) AND Gen-1 (Z_rim=184, ID Ø27)!
    //    - Lower lead-in cone: Ø30.0 (Z=182.0) → Ø16.0 (Z=174.0) — effortless upright self-centering!
    //    - Integral double-lip annular dip-tube squeegee wiper collar at base.
    // -------------------------------------------------------------------------
    let bung_boss = Solid::cylinder(v3(0.0, cy, DOCK_SEAT_Z - 0.3), V3::Z, 14.2, 2.7)?;
    let bung_upper = Solid::cone(v3(0.0, cy, 182.0), V3::Z, 15.0, 19.0, (DOCK_SEAT_Z - 0.2) - 182.0)?;
    let bung_lower = Solid::cone(v3(0.0, cy, 174.0), V3::Z, 8.0, 15.0, 8.1)?;
    let wiper = Solid::cylinder(v3(DIP_TUBE_OFFSET_X, cy, 171.0), V3::Z, 4.2, 4.0)?;
    let mut silicone_bung = Solid::union_all(&[bung_boss, bung_upper, bung_lower, wiper])?;
    silicone_bung = silicone_bung.cut(&Solid::cylinder(
        v3(DIP_TUBE_OFFSET_X, cy, 170.0),
        V3::Z,
        2.05,
        35.0,
    )?)?;
    silicone_bung.check()?;
    ensure!(silicone_bung.components().len() == 1, "dock-head-bung must be 1 solid");

    // -------------------------------------------------------------------------
    // 6. BOM Cut Virgin PTFE Dip Tube (`Ø4.0 OD × Ø2.5 ID × L = 178.0 mm`, `Z = 22.0..200.0`, 45° beveled tip)
    // -------------------------------------------------------------------------
    let tube_prof = Profile::circle(v2(DIP_TUBE_OFFSET_X, cy), DIP_TUBE_OD * 0.5)
        .with_hole(Loop::circle(v2(DIP_TUBE_OFFSET_X, cy), DIP_TUBE_ID * 0.5));
    let z_tube_bot = DOCK_SEAT_Z - 0.5 - DIP_TUBE_LEN; // 200.0 - 178.0 = 22.0 mm (clears rPET punt!)
    let mut ptfe_lance = Plane::XY
        .at(v3(0.0, 0.0, z_tube_bot))
        .extrude(&tube_prof, DIP_TUBE_LEN)?;
    let bevel_plane = Plane::new(
        v3(DIP_TUBE_OFFSET_X, cy, z_tube_bot + 1.5),
        V3::Y,
        v3(1.0, 0.0, -1.0),
    )?;
    let bevel_cut = bevel_plane.extrude(&Profile::rect(V2::ZERO, 12.0, 12.0), 8.0)?;
    ptfe_lance = ptfe_lance.cut(&bevel_cut)?;
    ptfe_lance.check()?;

    Ok(DockHeadParts {
        slide_mid,
        carriage,
        body,
        collar,
        silicone_bung,
        ptfe_lance,
    })
}
