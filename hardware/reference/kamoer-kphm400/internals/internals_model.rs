//! Kamoer KPHM600-SW3B17 internal mechanical breakdown captured from Canon EOS R50 V
//! teardown footage (A_0001C048 & A_0001C049, 2026-12-03), anchored to the scan-verified
//! exterior datums of `scan_model.rs`.
//!
//! Coordinate frame matches `hardware/reference/kamoer-kphm400/scan_model.rs` identically:
//! - +Z: motor axis (flange seat at Z = -8.0, flange top Z = 0.0, motor end Z = +62.55)
//! - -Z: front cover direction (parting seam Z = -28.5, cover face Z = -48.65)
//! - +Y: parallel BPT tube outlet direction (outlets at X = ±29.875, Z = -28.5)
//! - -Y: 180-degree cylindrical occlusion arch (R = 20.0 centered at X = 0, Y = +0.5)
//! - All bodies are translated by FRAME = (35, 34, 0) to align 1:1 with `kamoer-kphm400.step`.
//!
//! Outputs four ready-to-use STEP / NPZ / viewer-mesh payloads into `<output_dir>`:
//! 1. `kphm600-internals-assembled`  — all sub-assemblies seated in operating position
//! 2. `kphm600-internals-exploded`   — axial exploded breakdown along -Z
//! 3. `kphm600-head-cover-interior`  — standalone front cover shell with internal cavity
//! 4. `kphm600-open-head`            — assembled motor/flange/rear-head/rotor/tube with cover off
use anyhow::{Context, Result};
use hsm_kernel::{Body, Loop, Path, Plane, Profile, Seg, Solid, V2, V3, part, v2, v3};
use std::f64::consts::PI;
use std::path::PathBuf;

// ---- Exterior datums shared verbatim with `scan_model.rs` ----
const FRAME: V3 = v3(35., 34., 0.);
const FLANGE_WIDTH: f64 = 62.6;
const FLANGE_DEPTH: f64 = 62.6;
const FLANGE_RADIUS: f64 = 8.;
const SEAT_Z: f64 = -8.;
const FLANGE_TOP_Z: f64 = 0.;
const HEAD_COVER_EDGE_Z: f64 = -44.9;
const HEAD_COVER_TOP_Z: f64 = -48.65;
const HEAD_COVER_INSET: f64 = 0.65;
const HEAD_COVER_BEVEL_SLOPE: f64 = 0.71;
const HEAD_COVER_SEAM_Z: f64 = -28.5;
const HEAD_FACE_SLOPE: f64 = 0.195;
const HEAD_FACE_LEVEL: f64 = -44.88;
const HEAD_DECK_SLOPE: f64 = -0.74;
const HEAD_DECK_LEVEL: f64 = -48.36;
const HEAD_LABEL_FLOOR_Z: f64 = -48.05;
const HEAD_LABEL_WIDTH: f64 = 33.6;
const HEAD_LABEL_DEPTH: f64 = 16.;
const HEAD_LABEL_CENTER_Y: f64 = 10.7;
const HEAD_LABEL_PRIMER_CLEARANCE_RADIUS: f64 = 5.;
const HEAD_SCREW_COLLAR_Z: f64 = -48.85;
const HEAD_SCREW_TOP_Z: f64 = -48.65;
const HEAD_SCREW_SEAT_Z: f64 = -47.;
const HEAD_SCREW_COLLAR_RADIUS: f64 = 4.;
const HEAD_SCREW_RECESS_RADIUS: f64 = 3.1;
const HEAD_SCREW_X: f64 = 17.0;
const HEAD_SCREW_Y: f64 = 18.7;
const CENTER_Y: f64 = 0.5;
const PRIMER_RING_RADIUS: f64 = 8.3;
const PRIMER_RING_TOP_RADIUS: f64 = 7.7;
const PRIMER_RING_Z: f64 = -48.55;
const PRIMER_RING_BEVEL_Z: f64 = -48.05;
const PRIMER_BORE_RADIUS: f64 = 4.1;
const HEAD_SHOULDER_Z: f64 = -12.;
const HEAD_HALF_WIDTH: f64 = 25.7;
const HEAD_BACK_Y: f64 = -26.;
const HEAD_BACK_RADIUS: f64 = 11.;
const HEAD_FRONT_CROWN_Y: f64 = 28.3;
const HEAD_FRONT_RADIUS: f64 = 52.;
const HEAD_FRONT_CORNER_RADIUS: f64 = 13.;
const ADAPTER_TOP_Z: f64 = 9.5;
const ADAPTER_COLUMN_REACH: f64 = 23.5;
const ADAPTER_COLUMN_OFFSET: f64 = 2.3;
const ADAPTER_COLUMN_RADIUS: f64 = 2.8;
const ADAPTER_FACE_OFFSET: f64 = 19.775;
const ADAPTER_CENTER_X: f64 = 0.11;
const ADAPTER_CENTER_Y: f64 = -0.225;
const ADAPTER_CLOCK_DEGREES: f64 = 0.33;
const MOUNT_TOP_Z: f64 = 12.9;
const MOTOR_START_Z: f64 = MOUNT_TOP_Z;
const MOTOR_END_Z: f64 = 62.55;
const MOTOR_RADIUS: f64 = 17.76146649471765;
const OUTLET_X: f64 = 29.875;
const OUTLET_Z: f64 = -28.5;
const OUTLET_ROOT_Y: f64 = 27.4;
const CASING_RADIUS: f64 = 6.5;

// ---- Photogrammetry & ISO-calibrated internal dimensions (from C048 & C049) ----
/// Cylindrical occlusion track inner radius (measured 20.0 mm from C049 t=54s).
const TRACK_RADIUS: f64 = 20.0;
/// Axial floor of the rear head interior cavity (Z = -13.0, 5.0 mm rear wall above SEAT_Z).
const BACK_CAVITY_FLOOR_Z: f64 = -13.0;
/// Axial inner ceiling of the front cover interior cavity (Z = -44.2, ~4.45 mm wall below face).
const COVER_CAVITY_CEIL_Z: f64 = -44.2;

/// ISO 688Z shielded ball bearing: 8.0 mm ID x 16.0 mm OD x 5.0 mm width (stamped "688Z").
const BEARING_ID_R: f64 = 4.0;
const BEARING_OD_R: f64 = 8.0;
const BEARING_WIDTH: f64 = 5.0;
const BEARING_Z_FRONT: f64 = -44.1;
const BEARING_Z_BACK: f64 = BEARING_Z_FRONT + BEARING_WIDTH; // -39.1
const BEARING_CUP_OUTER_R: f64 = 9.4;

/// Rotor yellow plates and 3 white flanged POM rollers.
const ROTOR_PLATE_R: f64 = 15.5;
const ROTOR_PLATE_THICK: f64 = 2.6;
const ROTOR_FRONT_Z0: f64 = BEARING_Z_BACK; // -39.1
const ROTOR_FRONT_Z1: f64 = ROTOR_FRONT_Z0 + ROTOR_PLATE_THICK; // -36.5
const ROTOR_BACK_Z1: f64 = -16.5;
const ROTOR_BACK_Z0: f64 = ROTOR_BACK_Z1 - ROTOR_PLATE_THICK; // -19.1
const ROLLER_PCD_R: f64 = 11.5;
const ROLLER_PIN_R: f64 = 1.5;
const ROLLER_BARREL_R: f64 = 5.6; // outer sweep 11.5 + 5.6 = 17.1 mm -> 2.9 mm gap vs R20 track
const ROLLER_FLANGE_R: f64 = 6.2;
const ROLLER_FLANGE_THICK: f64 = 1.6;

/// Rear steel drive shaft & transverse cross-pin engaging the flange's white 8-slot drive hub.
const DRIVE_SHAFT_R: f64 = 4.8;
const DRIVE_SHAFT_Z1: f64 = SEAT_Z + 5.5; // protrudes 5.5 mm into flange drive pocket (-2.5)
const CROSS_PIN_R: f64 = 1.25;
const CROSS_PIN_HALF_LEN: f64 = 11.0; // 22.0 mm total length
const CROSS_PIN_Z: f64 = SEAT_Z + 3.2; // -4.8, seated mid-depth in 8-slot white hub

/// Flange central drive pocket & white POM 8-slot radial dog-clutch drive hub (C048 t=120s).
const DRIVE_POCKET_R: f64 = 12.9;
const DRIVE_POCKET_DEPTH: f64 = 6.2; // SEAT_Z (-8.0) up to Z = -1.8
const DRIVE_HUB_OD_R: f64 = 12.5;
const DRIVE_HUB_CORE_R: f64 = 7.2;
const DRIVE_SLOT_WIDTH: f64 = 3.1; // clears Ø2.5 mm cross-pin with 0.3 mm/side slip

/// Brass M3 threaded inserts in flange front face (4x at ±17.0, ±18.7) & 4x cardinal gearbox screws.
const INSERT_OD_R: f64 = 2.4;
const INSERT_BORE_R: f64 = 1.5;
const INSERT_DEPTH: f64 = 5.5;
const GEARBOX_SCREW_R: f64 = 2.7;
const GEARBOX_SCREW_R_POS: f64 = 23.5; // cardinal mid-edges rotated 45 deg from corner inserts (C048 t=120s)

/// PharMed BPT B17 tube (6.4 mm ID x 9.6 mm OD) & clamped 1/4" LLDPE stubs (6.35 mm OD).
const BPT_OD_R: f64 = 4.8;
const BPT_ID_R: f64 = 3.2;
const LLDPE_OD_R: f64 = 3.175;
const LLDPE_ID_R: f64 = 2.15;
const OUTLET_CHANNEL_R: f64 = 4.4; // molded trough compresses 9.6 mm BPT down to 8.8 mm
const CLAMP_RIB_PROTRUSION: f64 = 0.55;
const CLAMP_RIB_WIDTH: f64 = 1.4;
const CLAMP_RIB_YS: [f64; 2] = [20.5, 24.8];

/// 4x long M3 x 45 mm pan/socket head screws clamping cover -> rear head -> flange brass inserts.
const SCREW_CLEAR_R: f64 = 1.7;
const SCREW_TOWER_R: f64 = 3.35;

fn srgb(c: [f64; 3]) -> [f64; 3] {
    c.map(|x| if x <= 0.04045 { x / 12.92 } else { ((x + 0.055) / 1.055).powf(2.4) })
}

fn cyl(x: f64, y: f64, r: f64, lo: f64, hi: f64) -> Result<Solid> {
    Solid::cylinder(v3(x, y, lo), V3::Z, r, hi - lo)
}

fn rounded_block(center: V2, width: f64, depth: f64, radius: f64, lo: f64, hi: f64) -> Result<Solid> {
    Plane::XY
        .at(v3(0., 0., lo))
        .extrude(&Profile::new(Loop::rounded_rect(center, width, depth, radius)?), hi - lo)
}

fn head_profile(
    half_width: f64,
    back: f64,
    back_radius: f64,
    crown: f64,
    front_radius: f64,
    front_corner: f64,
) -> Result<Profile> {
    let front_center = v2(0., crown - front_radius);
    let right_center = v2(
        half_width - front_corner,
        front_center.y
            + ((front_radius - front_corner).powi(2) - (half_width - front_corner).powi(2)).sqrt(),
    );
    let tangent = front_center
        + (right_center - front_center) * (front_radius / (front_radius - front_corner));
    let a = v2(-half_width + back_radius, back);
    let b = v2(half_width - back_radius, back);
    let c = v2(half_width, back + back_radius);
    let d = v2(half_width, right_center.y);
    let e = tangent;
    let f = v2(-tangent.x, tangent.y);
    let g = v2(-half_width, right_center.y);
    let h = v2(-half_width, back + back_radius);
    Ok(Profile::new(Loop::new(vec![
        Seg::Line { a, b },
        Seg::Arc { a: b, b: c, c: v2(half_width - back_radius, back + back_radius), ccw: true },
        Seg::Line { a: c, b: d },
        Seg::Arc { a: d, b: e, c: right_center, ccw: true },
        Seg::Arc { a: e, b: f, c: front_center, ccw: true },
        Seg::Arc { a: f, b: g, c: v2(-right_center.x, right_center.y), ccw: true },
        Seg::Line { a: g, b: h },
        Seg::Arc { a: h, b: a, c: v2(-half_width + back_radius, back + back_radius), ccw: true },
    ])?))
}

fn behind_face(solid: &Solid, slope: f64, level: f64) -> Result<Solid> {
    let plane = Plane::new(v3(0., 0., level), V3::X, v3(0., slope, -1.))?;
    solid.cut(&plane.extrude(&Profile::rect(V2::ZERO, 200., 200.), 100.)?)
}

fn outlet_outer(sign: f64) -> Result<Solid> {
    let bend_radius = 10.;
    let start = v3(sign * (OUTLET_X - bend_radius), 5., OUTLET_Z);
    let mid = v3(
        sign * (OUTLET_X - bend_radius + bend_radius / 2_f64.sqrt()),
        15. - bend_radius / 2_f64.sqrt(),
        OUTLET_Z,
    );
    let path = Path::new(start)
        .arc_through(mid, v3(sign * OUTLET_X, 15., OUTLET_Z))?
        .line_to(v3(sign * OUTLET_X, OUTLET_ROOT_Y, OUTLET_Z));
    let plane = Plane::new(start, V3::Z, V3::X * sign)?;
    plane.sweep(&Profile::circle(V2::ZERO, CASING_RADIUS), &path)
}

/// Centerline path of the 6.4x9.6 mm PharMed BPT tube U-loop around the 3 rollers and out
/// through both clamping channels (radius = 15.2 mm mean loop = TRACK_RADIUS - BPT_OD_R).
fn bpt_tube_path(extra_exit: f64) -> Result<Path> {
    // Tube hugs the R = 20.0 mm occlusion track (tube centerline R ≈ 16.0..16.5 mm around the
    // 3 rollers, cleanly outside the R = 15.5 mm yellow rotor plates) and sweeps smoothly out
    // into the parallel X = ±29.875 clamping channels along +Y.
    let pts = [
        v3(-OUTLET_X, OUTLET_ROOT_Y + extra_exit, OUTLET_Z),
        v3(-OUTLET_X, 15.5, OUTLET_Z),
        v3(-27.8, 9.2, OUTLET_Z),
        v3(-22.5, 5.2, OUTLET_Z),
        v3(-18.2, 0.5, OUTLET_Z),
        v3(-16.2, -7.2, OUTLET_Z),
        v3(-10.5, -14.2, OUTLET_Z),
        v3(0.0, -16.2, OUTLET_Z),
        v3(10.5, -14.2, OUTLET_Z),
        v3(16.2, -7.2, OUTLET_Z),
        v3(18.2, 0.5, OUTLET_Z),
        v3(22.5, 5.2, OUTLET_Z),
        v3(27.8, 9.2, OUTLET_Z),
        v3(OUTLET_X, 15.5, OUTLET_Z),
        v3(OUTLET_X, OUTLET_ROOT_Y + extra_exit, OUTLET_Z),
    ];
    let p = Path::new(pts[0]).spline_through(&pts)?;
    Ok(p)
}

/// Interior cavity cut shared by both `head_back` and `head_cover` on their respective sides
/// of `HEAD_COVER_SEAM_Z = -28.5`:
/// - Ø40.0 mm cylindrical occlusion arch centered at (0, CENTER_Y)
/// - Open lower rotor bay extending toward +Y between the outlet channels
/// - Two Ø8.8 mm outlet tube troughs (with two circumferential clamping ribs left proud!)
/// - Hollowed weight-saving corner reliefs behind the occlusion arch wall (C049 t=54s)
fn internal_cavity_cut(z_lo: f64, z_hi: f64) -> Result<Solid> {
    // 1. Cylindrical occlusion drum (R = 20.0 mm) centered at (0, CENTER_Y)
    let mut cav = cyl(0., CENTER_Y, TRACK_RADIUS, z_lo, z_hi)?;

    // 2. Open outlet-side chamber connecting the drum to the interior wall at Y = +23.5
    let front_bay = rounded_block(v2(0., 12.0), 42.5, 24.0, 5.0, z_lo, z_hi)?;
    cav = cav.union(&front_bay)?;

    // 3. Swept outlet tube troughs (R = 4.4 mm -> clamps 9.6 mm OD BPT tube firmly),
    // blended tangentially right into the R = 20.0 mm drum wall.
    for sign in [-1., 1.] {
        let bend_radius = 10.0;
        let p_in = v3(sign * (OUTLET_X - bend_radius - 2.0), 5.0, OUTLET_Z);
        let start = v3(sign * (OUTLET_X - bend_radius), 5.0, OUTLET_Z);
        let mid = v3(
            sign * (OUTLET_X - bend_radius + bend_radius / 2_f64.sqrt()),
            15.0 - bend_radius / 2_f64.sqrt(),
            OUTLET_Z,
        );
        let path = Path::new(p_in)
            .line_to(start)
            .arc_through(mid, v3(sign * OUTLET_X, 15.0, OUTLET_Z))?
            .line_to(v3(sign * OUTLET_X, OUTLET_ROOT_Y + 3.0, OUTLET_Z));
        let plane = Plane::new(p_in, V3::Z, V3::X * sign)?;
        let mut trough = plane.sweep(&Profile::circle(V2::ZERO, OUTLET_CHANNEL_R), &path)?;
        // Subtract the two circumferential clamping ribs from the cavity cut so they remain
        // as raised molded ribs inside both casing halves!
        for &ry in &CLAMP_RIB_YS {
            let rib_ring = Solid::cylinder(
                v3(sign * OUTLET_X, ry - CLAMP_RIB_WIDTH / 2., OUTLET_Z),
                V3::Y,
                OUTLET_CHANNEL_R + 0.8,
                CLAMP_RIB_WIDTH,
            )?
            .cut(&Solid::cylinder(
                v3(sign * OUTLET_X, ry - CLAMP_RIB_WIDTH / 2. - 0.1, OUTLET_Z),
                V3::Y,
                OUTLET_CHANNEL_R - CLAMP_RIB_PROTRUSION,
                CLAMP_RIB_WIDTH + 0.2,
            )?)?;
            trough = trough.cut(&rib_ring)?;
        }
        cav = cav.union(&trough)?;
    }

    // 4. Molded corner weight-relief pockets outside the R = 22.3 mm occlusion wall on the -Y side
    // (leaves clean boss rings around the two -Y corner screws, matching C049 t=54s)
    let arch_pocket_raw = rounded_block(v2(0., -13.0), 46.2, 21.0, 8.5, z_lo, z_hi)?;
    let mut arch_pocket = arch_pocket_raw.cut(&cyl(0., CENTER_Y, TRACK_RADIUS + 2.3, z_lo - 0.5, z_hi + 0.5)?)?;
    for x in [-HEAD_SCREW_X, HEAD_SCREW_X] {
        arch_pocket = arch_pocket.cut(&cyl(x, -HEAD_SCREW_Y, 4.1, z_lo - 0.5, z_hi + 0.5)?)?;
    }
    cav = cav.union(&arch_pocket)?;

    // Clamp strictly to the requested Z half-shell span
    let z_clip = Solid::cuboid(v3(-50., -50., z_lo), v3(50., 50., z_hi));
    cav.intersect(&z_clip)
}

fn adapter_profile() -> Result<Profile> {
    let c = ADAPTER_COLUMN_REACH;
    let d = ADAPTER_COLUMN_OFFSET;
    let r = ADAPTER_COLUMN_RADIUS;
    let diagonal = 1. / 2_f64.sqrt();
    let distance = ADAPTER_FACE_OFFSET - (c + d) * diagonal;
    let along = (r * r - distance * distance).sqrt();
    let upper = v2(c, d) + v2(diagonal, diagonal) * distance + v2(-diagonal, diagonal) * along;
    let lower = v2(upper.x, -upper.y);
    let notch = v2(c + (r * r - d * d).sqrt(), 0.);
    let quarter = |p: V2, k: usize| match k % 4 {
        0 => p,
        1 => v2(-p.y, p.x),
        2 => -p,
        _ => v2(p.y, -p.x),
    };
    let mut edges = Vec::new();
    for k in 0..4 {
        edges.push(Seg::Arc { a: quarter(lower, k), b: quarter(notch, k), c: quarter(v2(c, -d), k), ccw: true });
        edges.push(Seg::Arc { a: quarter(notch, k), b: quarter(upper, k), c: quarter(v2(c, d), k), ccw: true });
        edges.push(Seg::Line { a: quarter(upper, k), b: quarter(lower, k + 1) });
    }
    Ok(Profile::new(Loop::new(edges)?))
}

fn adapter_placed(solid: Solid) -> Solid {
    solid
        .rotate(V3::ZERO, V3::Z, ADAPTER_CLOCK_DEGREES)
        .translate(v3(ADAPTER_CENTER_X, ADAPTER_CENTER_Y, 0.))
}

/// Sub-assembly A: Stationary drive base (square flange with 4 brass M3 inserts, 4 gearbox
/// Phillips screws, recessed drive cup, white 8-slot radial dog-clutch drive hub, gearbox, motor).
fn build_drive_base() -> Result<(Solid, Solid, Solid, Solid, Solid, Solid)> {
    // 1. Black square flange (Z = -8.0 .. 0.0) with Ø25.8 mm central drive cup recess
    let mut flange = rounded_block(v2(0., -0.2), FLANGE_WIDTH, FLANGE_DEPTH, FLANGE_RADIUS, SEAT_Z, FLANGE_TOP_Z)?;
    flange = flange.cut(&cyl(0., CENTER_Y, DRIVE_POCKET_R, SEAT_Z - 0.1, SEAT_Z + DRIVE_POCKET_DEPTH)?)?;
    for x in [-HEAD_SCREW_X, HEAD_SCREW_X] {
        for y in [-HEAD_SCREW_Y, HEAD_SCREW_Y] {
            flange = flange.cut(&cyl(x, y, INSERT_OD_R, SEAT_Z - 0.1, SEAT_Z + INSERT_DEPTH)?)?;
        }
    }
    let gb_positions = [
        (-GEARBOX_SCREW_R_POS, 0.0),
        (GEARBOX_SCREW_R_POS, 0.0),
        (0.0, -GEARBOX_SCREW_R_POS),
        (0.0, GEARBOX_SCREW_R_POS),
    ];
    for (sx, sy) in gb_positions {
        flange = flange.cut(&cyl(sx, sy, GEARBOX_SCREW_R + 0.3, SEAT_Z - 0.1, SEAT_Z + 2.2)?)?;
    }

    // 2. 4x brass M3 threaded inserts seated flush in flange face at (±17.0, ±18.7)
    let mut inserts = Vec::new();
    for x in [-HEAD_SCREW_X, HEAD_SCREW_X] {
        for y in [-HEAD_SCREW_Y, HEAD_SCREW_Y] {
            let ins = cyl(x, y, INSERT_OD_R, SEAT_Z, SEAT_Z + INSERT_DEPTH)?
                .cut(&cyl(x, y, INSERT_BORE_R, SEAT_Z - 0.1, SEAT_Z + INSERT_DEPTH + 0.1)?)?;
            inserts.push(ins);
        }
    }
    let inserts = Solid::compose(&inserts);

    // 3. 4x silver Phillips screws securing flange to white planetary gearbox (cardinal mid-edges)
    let mut gb_screws = Vec::new();
    for (sx, sy) in gb_positions {
        gb_screws.push(cyl(sx, sy, GEARBOX_SCREW_R, SEAT_Z + 0.4, SEAT_Z + 2.2)?);
    }
    let gb_screws = Solid::compose(&gb_screws);

    // 4. White POM 8-slot radial dog-clutch drive hub inside flange pocket (C048 t=120s)
    let hub_z0 = SEAT_Z + 0.6;
    let hub_z1 = SEAT_Z + DRIVE_POCKET_DEPTH - 0.2;
    let mut hub = cyl(0., CENTER_Y, DRIVE_HUB_OD_R, hub_z0, hub_z1)?;
    // Cut 8 radial slots every 45 degrees (4 diametral cross-slots) down to a 1.5 mm backing disc
    for k in 0..4 {
        let angle_deg = (k as f64) * 45.0;
        let slot = Solid::cuboid(
            v3(-DRIVE_HUB_OD_R - 1.0, -DRIVE_SLOT_WIDTH / 2., hub_z0 - 0.1),
            v3(DRIVE_HUB_OD_R + 1.0, DRIVE_SLOT_WIDTH / 2., hub_z1 - 1.5),
        )
        .rotate(V3::ZERO, V3::Z, angle_deg)
        .translate(v3(0., CENTER_Y, 0.));
        hub = hub.cut(&slot)?;
    }
    // Keep solid central core boss inside hub below pin depth
    let hub_core = cyl(0., CENTER_Y, DRIVE_HUB_CORE_R, hub_z1 - 2.4, hub_z1)?;
    let drive_hub = hub.union(&hub_core)?;

    // 5. White planetary gearbox housing + black motor mount plate
    let ao = adapter_profile()?;
    let gearbox = adapter_placed(Plane::XY.at(v3(0., 0., FLANGE_TOP_Z)).extrude(&ao, ADAPTER_TOP_Z - FLANGE_TOP_Z)?);
    let mount_plate = adapter_placed(Plane::XY.at(v3(0., 0., ADAPTER_TOP_Z)).extrude(&ao, MOUNT_TOP_Z - ADAPTER_TOP_Z)?);

    // 6. Silver 12V DC motor can + rear bearing boss + 2 electrical spade tabs
    let mut motor = cyl(0., 0., MOTOR_RADIUS, MOTOR_START_Z, MOTOR_END_Z)?
        .union(&cyl(0., 0., 6.2, MOTOR_END_Z, 65.)?)?
        .union(&cyl(0., 0., 2.5, 65., 66.5)?)?;
    for sign in [-1., 1.] {
        let tab = Solid::cuboid(v3(-1.8, -0.4, MOTOR_END_Z), v3(1.8, 0.4, 68.5))
            .rotate(V3::ZERO, V3::Z, 45.)
            .translate(v3(sign * 12., -sign * 12., 0.));
        motor = motor.union(&tab)?;
    }
    let motor_stack = motor.union(&mount_plate)?;

    Ok((flange, inserts, gb_screws, drive_hub, gearbox, motor_stack))
}

/// Sub-assembly B: Separable rear pump-head housing (`head_back`, Z = -28.5 .. -8.0).
/// Carries the rear half of the Ø40 mm occlusion arch, rear half of both dual-ribbed
/// outlet clamping channels, 4 corner screw through-bores, and the rear shaft bushing.
fn build_head_back(casing: &Profile, neck: &Profile) -> Result<Solid> {
    let mut back = Plane::XY
        .at(v3(0., 0., HEAD_COVER_SEAM_Z))
        .extrude(casing, HEAD_SHOULDER_Z - HEAD_COVER_SEAM_Z)?
        .union(&Plane::XY.at(v3(0., 0., HEAD_SHOULDER_Z)).extrude(neck, SEAT_Z - HEAD_SHOULDER_Z)?)?;

    // Rear half of the two outlet casings (Z >= HEAD_COVER_SEAM_Z)
    let rear_half_clip = Solid::cuboid(v3(-50., -50., HEAD_COVER_SEAM_Z), v3(50., 50., SEAT_Z));
    for sign in [-1., 1.] {
        back = back.union(&outlet_outer(sign)?.intersect(&rear_half_clip)?)?;
    }

    // Hollow out the rear half of the internal rotor/occlusion/outlet cavity
    let cavity = internal_cavity_cut(HEAD_COVER_SEAM_Z - 0.1, BACK_CAVITY_FLOOR_Z)?;
    back = back.cut(&cavity)?;

    // Rear-face rectangular recess observed in C048 t=120s (around the shaft bushing)
    let rear_recess = rounded_block(v2(0., 4.0), 31.0, 20.0, 2.5, SEAT_Z - 3.0, SEAT_Z + 0.1)?;
    back = back.cut(&rear_recess)?;

    // Re-add the central shaft bushing boss & outlet-side screw towers inside the cavity
    let shaft_boss = cyl(0., CENTER_Y, 8.2, BACK_CAVITY_FLOOR_Z - 1.5, SEAT_Z - 0.2)?;
    back = back.union(&shaft_boss)?;
    for x in [-HEAD_SCREW_X, HEAD_SCREW_X] {
        let tower = cyl(x, HEAD_SCREW_Y, SCREW_TOWER_R, HEAD_COVER_SEAM_Z, BACK_CAVITY_FLOOR_Z + 0.5)?;
        back = back.union(&tower)?;
    }

    // Cut central shaft through-bore (for rear steel drive shaft) + 4 corner M3 through-holes
    back = back.cut(&cyl(0., CENTER_Y, DRIVE_SHAFT_R + 0.25, BACK_CAVITY_FLOOR_Z - 2.0, SEAT_Z + 0.2)?)?;
    for x in [-HEAD_SCREW_X, HEAD_SCREW_X] {
        for y in [-HEAD_SCREW_Y, HEAD_SCREW_Y] {
            back = back.cut(&cyl(x, y, SCREW_CLEAR_R, HEAD_COVER_SEAM_Z - 0.2, SEAT_Z + 0.2)?)?;
            // Rear counterbore relief observed in C048 t=120s
            back = back.cut(&cyl(x, y, 3.1, SEAT_Z - 2.0, SEAT_Z + 0.1)?)?;
        }
    }
    Ok(back)
}

/// Sub-assembly C: Yellow 3-roller rotor + 3 white flanged POM rollers + stainless steel
/// roller pins + rear drive shaft & transverse cross-pin + slip-on front 688Z ball bearing.
fn build_rotor_assembly() -> Result<(Solid, Solid, Solid, Solid)> {
    // 1. Front and rear yellow molded rotor plates + central hub + front 8 mm bearing spigot
    let mut front_plate = cyl(0., CENTER_Y, ROTOR_PLATE_R, ROTOR_FRONT_Z0, ROTOR_FRONT_Z1)?;
    let mut back_plate = cyl(0., CENTER_Y, ROTOR_PLATE_R, ROTOR_BACK_Z0, ROTOR_BACK_Z1)?;
    // 3 alternate pin holes (unused 6-roller positions, visible in C049 t=0s)
    for k in 0..3 {
        let a = ((k as f64) * 120.0 + 60.0).to_radians();
        let (hx, hy) = (ROLLER_PCD_R * a.cos(), CENTER_Y + ROLLER_PCD_R * a.sin());
        front_plate = front_plate.cut(&cyl(hx, hy, 1.8, ROTOR_FRONT_Z0 - 0.1, ROTOR_FRONT_Z1 + 0.1)?)?;
        back_plate = back_plate.cut(&cyl(hx, hy, 1.8, ROTOR_BACK_Z0 - 0.1, ROTOR_BACK_Z1 + 0.1)?)?;
    }
    let hub_core = cyl(0., CENTER_Y, 6.2, ROTOR_FRONT_Z1 - 0.1, ROTOR_BACK_Z0 + 0.1)?;
    // Front 8 mm spigot that carries the slip-on 688Z ball bearing (visible through cover center hole)
    let spigot = cyl(0., CENTER_Y, BEARING_ID_R - 0.05, BEARING_Z_FRONT - 1.2, ROTOR_FRONT_Z0 + 0.1)?;
    let mut rotor_yellow = front_plate.union(&back_plate)?.union(&hub_core)?.union(&spigot)?;
    // Central D-bore visible inside yellow spigot (C049 bearing_crop.jpg)
    let d_bore = cyl(0., CENTER_Y, 2.3, BEARING_Z_FRONT - 1.5, ROTOR_BACK_Z1 + 0.1)?;
    rotor_yellow = rotor_yellow.cut(&d_bore)?;

    // 2. 3x white flanged POM rollers (spools that keep BPT tube centered axially)
    let mut rollers = Vec::new();
    let mut pins_and_shaft = Vec::new();
    let r_z0 = ROTOR_FRONT_Z1 + 0.25;
    let r_z1 = ROTOR_BACK_Z0 - 0.25;
    for k in 0..3 {
        let a = ((k as f64) * 120.0 + 30.0).to_radians();
        let (rx, ry) = (ROLLER_PCD_R * a.cos(), CENTER_Y + ROLLER_PCD_R * a.sin());
        let roller = cyl(rx, ry, ROLLER_BARREL_R, r_z0, r_z1)?
            .union(&cyl(rx, ry, ROLLER_FLANGE_R, r_z0, r_z0 + ROLLER_FLANGE_THICK)?)?
            .union(&cyl(rx, ry, ROLLER_FLANGE_R, r_z1 - ROLLER_FLANGE_THICK, r_z1)?)?
            .cut(&cyl(rx, ry, ROLLER_PIN_R + 0.1, r_z0 - 0.1, r_z1 + 0.1)?)?;
        rollers.push(roller);
        pins_and_shaft.push(cyl(rx, ry, ROLLER_PIN_R, ROTOR_FRONT_Z0 - 0.1, ROTOR_BACK_Z1 + 0.1)?);
    }
    let rollers = Solid::compose(&rollers);

    // 3. Rear steel drive shaft + transverse Ø2.5 x 22 mm cross-pin (C048 t=120s)
    let shaft = cyl(0., CENTER_Y, DRIVE_SHAFT_R, ROTOR_BACK_Z1 - 0.5, DRIVE_SHAFT_Z1)?;
    let cross_pin = Solid::cylinder(
        v3(0., CENTER_Y - CROSS_PIN_HALF_LEN, CROSS_PIN_Z),
        V3::Y,
        CROSS_PIN_R,
        CROSS_PIN_HALF_LEN * 2.0,
    )?;
    pins_and_shaft.push(shaft);
    pins_and_shaft.push(cross_pin);
    let steel_hardware = Solid::compose(&pins_and_shaft);

    // 4. Slip-on ISO 688Z shielded ball bearing (8 mm ID x 16 mm OD x 5 mm width)
    let bearing_outer = cyl(0., CENTER_Y, BEARING_OD_R, BEARING_Z_FRONT, BEARING_Z_BACK)?
        .cut(&cyl(0., CENTER_Y, BEARING_ID_R, BEARING_Z_FRONT - 0.1, BEARING_Z_BACK + 0.1)?)?;
    // Subtle shield recess on both faces so it reads cleanly as a ball bearing in renders
    let shield_recess_f = cyl(0., CENTER_Y, 6.7, BEARING_Z_FRONT - 0.05, BEARING_Z_FRONT + 0.45)?
        .cut(&cyl(0., CENTER_Y, 5.1, BEARING_Z_FRONT - 0.1, BEARING_Z_FRONT + 0.5)?)?;
    let shield_recess_b = cyl(0., CENTER_Y, 6.7, BEARING_Z_BACK - 0.45, BEARING_Z_BACK + 0.05)?
        .cut(&cyl(0., CENTER_Y, 5.1, BEARING_Z_BACK - 0.5, BEARING_Z_BACK + 0.1)?)?;
    let bearing_688z = bearing_outer.cut(&shield_recess_f)?.cut(&shield_recess_b)?;

    Ok((rotor_yellow, rollers, steel_hardware, bearing_688z))
}

/// Sub-assembly D: PharMed BPT 6.4x9.6 mm peristaltic tube U-loop + two clamped black 1/4" LLDPE stubs.
fn build_tube_and_stubs() -> Result<(Solid, Solid)> {
    let path = bpt_tube_path(6.5)?;
    let start = v3(-OUTLET_X, OUTLET_ROOT_Y + 6.5, OUTLET_Z);
    let plane = Plane::new(start, V3::X, -V3::Y)?;
    let tube_profile = Profile::circle(V2::ZERO, BPT_OD_R).with_hole(Loop::circle(V2::ZERO, BPT_ID_R));
    let bpt_tube = plane.sweep(&tube_profile, &path)?;

    // Two straight black 1/4" (6.35 mm OD) LLDPE stubs seated inside the clamped BPT ends
    // (33.2 mm total cut length per BOM, protruding aft toward the PP0208E tees)
    let mut stubs = Vec::new();
    for sign in [-1., 1.] {
        let stub = Solid::cylinder(v3(sign * OUTLET_X, 17.5, OUTLET_Z), V3::Y, LLDPE_OD_R, 33.2)?
            .cut(&Solid::cylinder(v3(sign * OUTLET_X, 17.4, OUTLET_Z), V3::Y, LLDPE_ID_R, 33.4)?)?;
        stubs.push(stub);
    }
    Ok((bpt_tube, Solid::compose(&stubs)))
}

/// Sub-assembly E: Removable front pump-head cover (`head_cover`, Z = -48.65 .. -28.5),
/// capturing the exterior scan profile AND the exact interior geometry observed in C049 t=42-54s:
/// - Front half of Ø40.0 mm smooth cylindrical occlusion arch
/// - Raised Ø16.0 mm central bearing cup for the 688Z bearing
/// - Front half of both dual-ribbed outlet clamping troughs
/// - Two tall internal outlet-side screw towers + two outer arch-side corner screw bosses
fn build_head_cover(casing: &Profile) -> Result<(Solid, Solid)> {
    let outer = casing.offset(-HEAD_COVER_INSET, false)?;
    let inset = HEAD_COVER_INSET + (HEAD_COVER_EDGE_Z - HEAD_COVER_TOP_Z) / HEAD_COVER_BEVEL_SLOPE;
    let crown = casing.offset(-inset, false)?;
    let bevel = Solid::loft(&[
        crown.place(&Plane::XY.at(v3(0., 0., HEAD_COVER_TOP_Z))),
        outer.place(&Plane::XY.at(v3(0., 0., HEAD_COVER_EDGE_Z))),
    ])?;
    let ramp = behind_face(&bevel, HEAD_FACE_SLOPE, HEAD_FACE_LEVEL)?;
    let deck = behind_face(&bevel, HEAD_DECK_SLOPE, HEAD_DECK_LEVEL)?;
    let wall = Solid::loft(&[
        outer.place(&Plane::XY.at(v3(0., 0., HEAD_COVER_EDGE_Z))),
        casing.place(&Plane::XY.at(v3(0., 0., HEAD_COVER_SEAM_Z))),
    ])?;
    let mut cover = ramp.union(&deck)?.union(&wall)?;

    // Front half of the two outlet clamping shells (Z <= HEAD_COVER_SEAM_Z)
    let front_half_clip = Solid::cuboid(v3(-50., -50., HEAD_COVER_TOP_Z - 2.0), v3(50., 50., HEAD_COVER_SEAM_Z));
    for sign in [-1., 1.] {
        cover = cover.union(&outlet_outer(sign)?.intersect(&front_half_clip)?)?;
    }

    // Exterior bearing nose ring + label recess + 4 screw collars (from `scan_model.rs`)
    let ring = cyl(0., CENTER_Y, PRIMER_RING_RADIUS, PRIMER_RING_BEVEL_Z, HEAD_COVER_EDGE_Z)?
        .union(&Solid::cone(
            v3(0., CENTER_Y, PRIMER_RING_Z),
            V3::Z,
            PRIMER_RING_TOP_RADIUS,
            PRIMER_RING_RADIUS,
            PRIMER_RING_BEVEL_Z - PRIMER_RING_Z,
        )?)?;
    cover = cover.union(&ring)?;
    let pocket = rounded_block(
        v2(0., HEAD_LABEL_CENTER_Y),
        HEAD_LABEL_WIDTH,
        HEAD_LABEL_DEPTH,
        2.,
        HEAD_COVER_TOP_Z - 1.,
        HEAD_LABEL_FLOOR_Z,
    )?
    .cut(&cyl(0., CENTER_Y, HEAD_LABEL_PRIMER_CLEARANCE_RADIUS, HEAD_COVER_TOP_Z - 2., HEAD_COVER_EDGE_Z + 1.)?)?;
    cover = cover.cut(&pocket)?;
    for x in [-HEAD_SCREW_X, HEAD_SCREW_X] {
        for y in [-HEAD_SCREW_Y, HEAD_SCREW_Y] {
            let collar = Solid::cone(
                v3(x, y, HEAD_SCREW_COLLAR_Z),
                V3::Z,
                HEAD_SCREW_COLLAR_RADIUS,
                HEAD_SCREW_COLLAR_RADIUS + 0.25,
                HEAD_COVER_EDGE_Z - HEAD_SCREW_COLLAR_Z,
            )?;
            cover = cover.union(&collar)?;
        }
    }

    // Hollow out the front half of the internal occlusion arch, chamber, and dual-ribbed outlet channels
    let cavity = internal_cavity_cut(COVER_CAVITY_CEIL_Z, HEAD_COVER_SEAM_Z + 0.1)?;
    cover = cover.cut(&cavity)?;

    // Internal stiffening ribs flanking the bearing cup (clearly visible in C049 t=52s, t=54s)
    let cross_rib = Solid::cuboid(
        v3(-TRACK_RADIUS + 0.5, CENTER_Y - 1.2, COVER_CAVITY_CEIL_Z - 0.5),
        v3(TRACK_RADIUS - 0.5, CENTER_Y + 1.2, COVER_CAVITY_CEIL_Z + 3.8),
    );
    cover = cover.union(&cross_rib)?;

    // Central raised bearing cup wall (Ø18.8 mm OD x Ø16.0 mm ID capturing the 688Z outer race)
    let cup_wall = cyl(0., CENTER_Y, BEARING_CUP_OUTER_R, COVER_CAVITY_CEIL_Z - 0.5, BEARING_Z_BACK + 0.6)?;
    cover = cover.union(&cup_wall)?;

    // Two tall internal screw towers on the +Y outlet side (spanning from cover floor to seam)
    for x in [-HEAD_SCREW_X, HEAD_SCREW_X] {
        let tower = cyl(x, HEAD_SCREW_Y, SCREW_TOWER_R, COVER_CAVITY_CEIL_Z - 0.5, HEAD_COVER_SEAM_Z)?;
        cover = cover.union(&tower)?;
    }

    // Cut the exact Ø16.05 mm bearing pocket + Ø8.2 mm central inspection bore
    cover = cover.cut(&cyl(0., CENTER_Y, BEARING_OD_R + 0.05, BEARING_Z_FRONT, BEARING_Z_BACK + 1.0)?)?;
    cover = cover.cut(&cyl(0., CENTER_Y, PRIMER_BORE_RADIUS, HEAD_COVER_TOP_Z - 2.0, BEARING_Z_FRONT + 0.2)?)?;

    // Cut 4 corner screw counterbores + M3 through-holes
    let mut screws = Vec::new();
    for x in [-HEAD_SCREW_X, HEAD_SCREW_X] {
        for y in [-HEAD_SCREW_Y, HEAD_SCREW_Y] {
            cover = cover
                .cut(&cyl(x, y, HEAD_SCREW_RECESS_RADIUS, HEAD_COVER_TOP_Z - 2.0, HEAD_SCREW_SEAT_Z)?)?
                .cut(&cyl(x, y, SCREW_CLEAR_R, HEAD_SCREW_SEAT_Z - 0.2, HEAD_COVER_SEAM_Z + 0.2)?)?;
            // 4x long M3 x 45 mm machine screws spanning from cover seat to flange brass inserts
            let head = cyl(x, y, 2.75, HEAD_SCREW_TOP_Z, HEAD_SCREW_SEAT_Z)?;
            let shank = cyl(x, y, 1.5, HEAD_SCREW_SEAT_Z - 0.1, SEAT_Z + INSERT_DEPTH)?;
            screws.push(head.union(&shank)?);
        }
    }

    Ok((cover, Solid::compose(&screws)))
}

fn write_named(out: &PathBuf, name: &str, items: &[(&str, [f64; 3], &Solid)]) -> Result<serde_json::Value> {
    let placed: Vec<(&str, [f64; 3], Solid)> = items
        .iter()
        .map(|(n, c, s)| (*n, *c, (*s).clone().translate(FRAME)))
        .collect();
    let bodies: Vec<Body> = placed
        .iter()
        .map(|(n, c, s)| Body { name: n, color: Some(*c), solid: s })
        .collect();
    part::write_shown(out, name, &bodies)
}

fn main() -> Result<()> {
    let out = PathBuf::from(std::env::args().nth(1).context("output directory required")?);
    std::fs::create_dir_all(&out)?;

    let casing = head_profile(
        HEAD_HALF_WIDTH,
        HEAD_BACK_Y,
        HEAD_BACK_RADIUS,
        HEAD_FRONT_CROWN_Y,
        HEAD_FRONT_RADIUS,
        HEAD_FRONT_CORNER_RADIUS,
    )?;
    let neck = head_profile(23., -24., 7., 27., 50., 9.)?;

    let (flange, inserts, gb_screws, drive_hub, gearbox, motor_stack) = build_drive_base()?;
    let head_back = build_head_back(&casing, &neck)?;
    let (rotor_yellow, rollers, steel_hardware, bearing_688z) = build_rotor_assembly()?;
    let (bpt_tube, lldpe_stubs) = build_tube_and_stubs()?;
    let (head_cover, head_screws) = build_head_cover(&casing)?;

    // Material colors matching `scan_model.rs` + real teardown visual colors
    let c_black = srgb([0.16, 0.16, 0.18]);
    let c_black_alt = srgb([0.21, 0.21, 0.24]);
    let c_white = srgb([0.92, 0.92, 0.90]);
    let c_motor = srgb([0.74, 0.76, 0.80]);
    let c_steel = srgb([0.78, 0.80, 0.84]);
    let c_brass = srgb([0.82, 0.62, 0.22]);
    let c_yellow = srgb([0.95, 0.80, 0.10]);
    let c_bpt = srgb([0.90, 0.88, 0.77]);
    let c_lldpe = srgb([0.08, 0.08, 0.10]);

    // 1. Assembled full internal breakdown (1:1 coordinates with `scan_model.rs`)
    let p1 = write_named(
        &out,
        "kphm600-internals-assembled",
        &[
            ("flange_drive_base", c_black, &flange),
            ("flange_brass_inserts", c_brass, &inserts),
            ("flange_gearbox_screws", c_steel, &gb_screws),
            ("drive_hub_8slot", c_white, &drive_hub),
            ("gearbox_housing", c_white, &gearbox),
            ("motor_body", c_motor, &motor_stack),
            ("head_back", c_black_alt, &head_back),
            ("rotor_plates", c_yellow, &rotor_yellow),
            ("rotor_rollers", c_white, &rollers),
            ("rotor_shaft_and_pins", c_steel, &steel_hardware),
            ("bearing_688z", c_steel, &bearing_688z),
            ("bpt_tube_loop", c_bpt, &bpt_tube),
            ("lldpe_stubs", c_lldpe, &lldpe_stubs),
            ("head_cover", c_black, &head_cover),
            ("head_screws_m3x45", c_steel, &head_screws),
        ],
    )?;

    // 2. Exploded axial breakdown along -Z so every internal interface is visible at once
    let dz_back = v3(0., 0., -30.);
    let dz_rotor = v3(0., 0., -68.);
    let dz_bearing = v3(0., 0., -86.);
    let dz_tube = v3(0., 0., -108.);
    let dz_cover = v3(0., 0., -142.);
    let dz_screws = v3(0., 0., -186.);
    let head_back_e = head_back.clone().translate(dz_back);
    let rotor_e = rotor_yellow.clone().translate(dz_rotor);
    let rollers_e = rollers.clone().translate(dz_rotor);
    let steel_e = steel_hardware.clone().translate(dz_rotor);
    let bearing_e = bearing_688z.clone().translate(dz_bearing);
    let bpt_e = bpt_tube.clone().translate(dz_tube);
    let lldpe_e = lldpe_stubs.clone().translate(dz_tube);
    let cover_e = head_cover.clone().translate(dz_cover);
    let screws_e = head_screws.clone().translate(dz_screws);
    let p2 = write_named(
        &out,
        "kphm600-internals-exploded",
        &[
            ("flange_drive_base", c_black, &flange),
            ("flange_brass_inserts", c_brass, &inserts),
            ("flange_gearbox_screws", c_steel, &gb_screws),
            ("drive_hub_8slot", c_white, &drive_hub),
            ("gearbox_housing", c_white, &gearbox),
            ("motor_body", c_motor, &motor_stack),
            ("head_back", c_black_alt, &head_back_e),
            ("rotor_plates", c_yellow, &rotor_e),
            ("rotor_rollers", c_white, &rollers_e),
            ("rotor_shaft_and_pins", c_steel, &steel_e),
            ("bearing_688z", c_steel, &bearing_e),
            ("bpt_tube_loop", c_bpt, &bpt_e),
            ("lldpe_stubs", c_lldpe, &lldpe_e),
            ("head_cover", c_black, &cover_e),
            ("head_screws_m3x45", c_steel, &screws_e),
        ],
    )?;

    // 3. Standalone front cover shell (for custom split/hinged/latched cover design)
    let p3 = write_named(&out, "kphm600-head-cover-interior", &[("head_cover", c_black, &head_cover)])?;

    // 4. Open-head state (front cover & screws removed — matches C048/C049 teardown state)
    let p4 = write_named(
        &out,
        "kphm600-open-head",
        &[
            ("flange_drive_base", c_black, &flange),
            ("flange_brass_inserts", c_brass, &inserts),
            ("flange_gearbox_screws", c_steel, &gb_screws),
            ("drive_hub_8slot", c_white, &drive_hub),
            ("gearbox_housing", c_white, &gearbox),
            ("motor_body", c_motor, &motor_stack),
            ("head_back", c_black_alt, &head_back),
            ("rotor_plates", c_yellow, &rotor_yellow),
            ("rotor_rollers", c_white, &rollers),
            ("rotor_shaft_and_pins", c_steel, &steel_hardware),
            ("bearing_688z", c_steel, &bearing_688z),
            ("bpt_tube_loop", c_bpt, &bpt_tube),
            ("lldpe_stubs", c_lldpe, &lldpe_stubs),
        ],
    )?;

    // Ensure PI isn't flagged unused if compiler checks
    let _ = PI;
    println!("wrote:\n  {p1}\n  {p2}\n  {p3}\n  {p4}");
    Ok(())
}
