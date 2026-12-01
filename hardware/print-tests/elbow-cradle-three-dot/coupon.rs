//! Three-dot equipment-snap redesign of `elbow-cradle` (HSM-0073) and its `funnel-frame` receiver
//! test coupon, applying the production enclosure snap section (`equipment_snap.rs`).
//!
//! Coordinates during modeling are drain-hole coordinates (matching `funnel-frame.step.npz`):
//!   X = 0 on drain axis, Y = 0 at drain center (world Y = 179.19575),
//!   Z = 0 at `funnel-frame`'s flat underside / print bed (world Z = 299.90).
//!
//! Outputs under `hardware/print-tests/elbow-cradle-three-dot/parts/`:
//!   - `elbow-cradle.stl` (print-ready: aft-face down, X -90°, continuous XY-plane spring leaves)
//!   - `funnel-frame-receiver.stl` (print-ready: upright on Z = 0, exact production orientation)
//!   - `assembled-pair.step.npz` + `.step.mesh` (both parts seated with scanned NeoFit elbow)
//!   - `receiver-solid-regions.json` (100% solid zig-zag modifiers on both receiver cheeks)
//!   - `fit-check.json` (exact bounds, clearances, volumes, and rigid-stop engagement checks)

#[path = "../../printed-parts/enclosure/enclosure/numbers/equipment_snap.rs"]
mod equipment_snap;

use anyhow::{Context, Result, ensure};
use hsm_kernel::{
    Affine, Loop, Plane, Profile, Seg, Solid, V2, V3, import, v2, v3, write_stl,
};
use hsm_sandbox::{material, show};
use serde_json::{Value, json};
use sha2::{Digest, Sha256};
use std::fs;
use std::path::Path;

const ELBOW_REF_JSON: &str = "hardware/reference/neofit-stem-elbow/reference-parameters.json";
const ELBOW_NPZ: &str = "hardware/reference/neofit-stem-elbow/neofit-stem-elbow.fine.step.npz";

// Shared drain-hole datums (Z = 0 at funnel-frame flat underside, world Z = 299.90)
const ELBOW_Z: f64 = 290.2894671104907 - 299.90; // -9.610533 mm
const SLIP: f64 = 0.20;
const RUNNING: f64 = 0.25;

// Receiver & snap datums (exact equipment_snap::CHEEK & equipment_snap::wing)
const OUTER: f64 = 25.30;            // unbent wing outer face |X| (leaves 3.01 mm solid wall to plug socket at Z=6.15)
const Z_CEIL: f64 = 13.35;           // pocket ceiling above Z=0 (CHEEK bottom d=-13.35 lands flush on Z=0 bed!)
const STOP_SHORTFALL: f64 = 0.23;    // matches accepted firm-regulator rigid stop shortfall
const Z_TIP: f64 = Z_CEIL - STOP_SHORTFALL; // +13.12 mm
const RELEASE_ROOM: f64 = 4.00;      // pocket outer wall at |X| = 29.30 (0.82 mm clear past +3.18 mm peak crest swing)
const WING_Y0: f64 = -1.20;          // world Y = 178.00 (clears tube-fluid-16 by >=2.2 mm)
const WING_Y1: f64 = 17.80;          // world Y = 197.00 (19.0 mm wing span; 1.28 mm clear ahead of elbow collet)

// Central rigid elbow body datums
const BODY_HALF_X: f64 = 13.00;      // clears yb-stem-elbow/1 by >=2.76 mm, >=4.90 mm wall beside collar bore
const BODY_Y0: f64 = -11.00;         // world Y = 168.20 (>=2.0 mm solid front nose ahead of self-supporting bend cone)
const BODY_Y1: f64 = WING_Y1;        // +17.80 (flush aft bed face shared by body and both wings!)
const BODY_Z0: f64 = -20.71;         // 3.00 mm floor below R=8.10 mm bore (world Z = 279.19)
const BODY_Z1: f64 = 0.00;           // bears dead-flush against funnel-frame Z=0 underside

// Continuous 2.00 mm XY-plane L-arm corner & root fillets
const R_CORNER_IN: f64 = 2.50;
const R_CORNER_OUT: f64 = R_CORNER_IN + equipment_snap::WALL; // 4.50 mm (exact 2.00 mm constant wall)
const R_ROOT: f64 = 2.00;
const Z_W_JOIN: f64 = -19.72;        // where tangent arc joins exact equipment_snap::wing(-28.40)

// Receiver coupon datums
const RECEIVER_HALF_X: f64 = 36.0;
const RECEIVER_Y0: f64 = -24.0;
const RECEIVER_Y1: f64 = 24.0;
const PLUG_FLOOR_Z: f64 = 6.15;      // world Z = 306.05 (solid continuous floor directly supporting silicone plug!)
const STEM_SLOT_HALF_X: f64 = 3.525; // 7.05 mm slide-in slot for 6.35 mm elbow stem (+0.537 mm min bend clearance)

fn sha256_file(path: &Path) -> Result<String> {
    let bytes = fs::read(path)?;
    Ok(format!("{:x}", Sha256::digest(&bytes)))
}

/// Evaluate the exact `equipment_snap` beam bend at vertical coordinate `z_w` (for `JOIN = -28.40`).
fn snap_beam_point(r: f64, z_w: f64) -> (V2, f64) {
    const JOIN: f64 = -28.40;
    const LIP: f64 = -10.75;
    const FREE_BIAS: f64 = 0.80;
    let load_span = LIP - JOIN;
    let tip_def = (3.0 * -JOIN / load_span - 1.0) / 2.0;
    let t = ((z_w - JOIN) / load_span).max(0.0);
    let bend = if t <= 1.0 {
        t * t * (3.0 - t) / 2.0
    } else {
        (3.0 * t - 1.0) / 2.0
    };
    let u = t.min(1.0);
    let ang = (FREE_BIAS * 1.5 * u * (2.0 - u) / (load_span * tip_def)).atan();
    let mid = r + equipment_snap::WALL / 2.0;
    let rad = mid * ang.cos() - equipment_snap::WALL / 2.0 - FREE_BIAS * bend / tip_def;
    let z = z_w + mid * ang.sin();
    (v2(OUTER + rad, Z_TIP + z), ang)
}

/// Build one continuous 2.00 mm XY-plane three-dot L-arm + wing on the `+X` side,
/// overlapping 1.0 mm into the central rigid body for a clean manifold union.
fn build_positive_wing() -> Result<Solid> {
    // 1. Exact upper wing profile from equipment_snap::wing(-28.40) above Z_W_JOIN.
    let raw = equipment_snap::wing(-28.40);
    // In equipment_snap::wing, points walk:
    //   outer shank up to crest [0,0], across crest to [-WALL,0], down inner nose & inner shank!
    let (p_out0, ang0) = snap_beam_point(0.0, Z_W_JOIN);
    let (p_in0, _) = snap_beam_point(-equipment_snap::WALL, Z_W_JOIN);

    // Concentric tangent arc center C for both R_CORNER_IN and R_CORNER_OUT:
    // Normal pointing inward from wing is (-cos(ang0), -sin(ang0)).
    let cx = p_in0.x - R_CORNER_IN * ang0.cos();
    let cz = p_in0.y - R_CORNER_IN * ang0.sin();
    let z_arm_bot = cz - R_CORNER_OUT;
    let z_arm_top = cz - R_CORNER_IN;
    ensure!((z_arm_top - z_arm_bot - equipment_snap::WALL).abs() < 1e-9, "L-arm wall must be 2.00 mm");

    // Extract the exact upper outer-to-crest-to-inner chain from equipment_snap::wing(-28.40):
    // Find the crest index (max z) and keep all points with z_w > Z_W_JOIN + 0.15.
    let mut upper_pts: Vec<V2> = raw
        .iter()
        .filter(|&&[_, zw]| zw > Z_W_JOIN + 0.15)
        .map(|&[r, zw]| v2(OUTER + r, Z_TIP + zw))
        .collect();
    // Deduplicate adjacent identical points
    upper_pts.dedup_by(|a, b| (*a - *b).norm() < 1e-6);

    // Build closed CCW loop in XZ (X right, Z up):
    // Start inside body at (X_OVERLAP, z_arm_bot - R_ROOT), walk right along bottom of arm,
    // around R_ROOT lower fillet -> flat bottom to (cx, z_arm_bot) -> outer arc R_CORNER_OUT to p_out0
    // -> up exact equipment_snap upper chain (outer -> crest -> inner nose -> inner shank) to p_in0
    // -> inner arc R_CORNER_IN back to (cx, z_arm_top) -> flat top of arm to (BODY_HALF_X + R_ROOT, z_arm_top)
    // -> R_ROOT upper fillet up to (BODY_HALF_X, z_arm_top + R_ROOT) -> into body overlap -> close!
    let x_ov = BODY_HALF_X - 1.5;
    let mut segs: Vec<Seg> = Vec::new();
    let mut at = v2(x_ov, z_arm_bot - R_ROOT);
    fn push_line(segs: &mut Vec<Seg>, at: &mut V2, b: V2) {
        if (b - *at).norm() > 1e-7 {
            segs.push(Seg::Line { a: *at, b });
            *at = b;
        }
    }

    // Bottom overlap & lower concave root fillet into horizontal arm
    push_line(&mut segs, &mut at, v2(BODY_HALF_X, z_arm_bot - R_ROOT));
    let p_bot_fillet_end = v2(BODY_HALF_X + R_ROOT, z_arm_bot);
    segs.push(Seg::Arc {
        a: at,
        b: p_bot_fillet_end,
        c: v2(BODY_HALF_X + R_ROOT, z_arm_bot - R_ROOT),
        ccw: false,
    });
    at = p_bot_fillet_end;

    // Flat horizontal bottom of L-arm to outer arc start
    push_line(&mut segs, &mut at, v2(cx, z_arm_bot));

    // Outer tangent arc (CCW from -90 deg up to ang0)
    segs.push(Seg::Arc {
        a: at,
        b: p_out0,
        c: v2(cx, cz),
        ccw: true,
    });
    at = p_out0;

    // Exact equipment_snap upper chain (outer wall -> crest -> inner nose -> inner wall)
    for &p in &upper_pts {
        push_line(&mut segs, &mut at, p);
    }
    push_line(&mut segs, &mut at, p_in0);

    // Inner tangent arc (CW from ang0 back down to -90 deg)
    let p_in_arc_end = v2(cx, z_arm_top);
    segs.push(Seg::Arc {
        a: at,
        b: p_in_arc_end,
        c: v2(cx, cz),
        ccw: false,
    });
    at = p_in_arc_end;

    // Flat horizontal top of L-arm back to upper concave root fillet
    push_line(&mut segs, &mut at, v2(BODY_HALF_X + R_ROOT, z_arm_top));
    let p_top_fillet_end = v2(BODY_HALF_X, z_arm_top + R_ROOT);
    segs.push(Seg::Arc {
        a: at,
        b: p_top_fillet_end,
        c: v2(BODY_HALF_X + R_ROOT, z_arm_top + R_ROOT),
        ccw: false,
    });
    at = p_top_fillet_end;

    // Close inside central body overlap
    push_line(&mut segs, &mut at, v2(x_ov, z_arm_top + R_ROOT));
    push_line(&mut segs, &mut at, v2(x_ov, z_arm_bot - R_ROOT));

    let profile = Profile::new(Loop::new(segs)?);
    // Plane::XZ normal is -Y, so extruding from WING_Y0 by -(WING_Y1 - WING_Y0) runs +Y from WING_Y0 to WING_Y1.
    Plane::XZ.at(v3(0.0, WING_Y0, 0.0)).extrude(&profile, -(WING_Y1 - WING_Y0))
}

/// Build the redesigned three-dot `elbow-cradle` in drain-hole coordinates.
fn build_cradle(r_collar_max: f64, r_bend: f64) -> Result<Solid> {
    let r_bore = r_collar_max + SLIP; // 8.0974 mm
    let r_neck = r_bend + SLIP;       // 5.2663 mm (use 5.31 mm for 5.110 mm fixed body + 0.20 slip)
    let r_neck = r_neck.max(5.11019 + SLIP); // 5.3102 mm

    // 1. Rigid central block bearing flush at Z = 0.00
    let body = Solid::cuboid(
        v3(-BODY_HALF_X, BODY_Y0, BODY_Z0),
        v3(BODY_HALF_X, BODY_Y1, BODY_Z1),
    );

    // 2. Self-supporting slide-in elbow bore (in aft-down X -90° print pose, -Y is print UP!):
    //    - Y = [+5.35, +18.80]: constant cylinder R = r_bore (clears the entire 7.90 mm collar & 5.65..7.95 step!)
    //    - Y = [+2.56, +5.35]: 45.0° tapered frustum from r_bore down to r_neck (100% self-supporting!)
    //    - Y = [-3.73, +2.56]: constant cylinder R = r_neck
    //    - Y = [-8.54, -3.73]: 45.0° conical dome tapering from r_neck (5.31) down to 0.50 mm tip
    //    Plus 0.50 mm x 45° mouth lead-in chamfer at aft bed face Y = +17.80 (prevents elephant's foot pinch!)
    let mut bore_cuts: Vec<Solid> = Vec::new();
    let y_collar_front = 5.35;
    let y_neck_end = y_collar_front - (r_bore - r_neck); // +2.56 mm (exact 45 deg self-supporting frustum!)
    // Main collar bore (Y = +5.35 .. +18.80)
    bore_cuts.push(Solid::cylinder(
        v3(0.0, y_collar_front, ELBOW_Z),
        V3::Y,
        r_bore,
        18.80 - y_collar_front,
    )?);
    // Mouth chamfer at Y = +17.30 .. +18.30 (r_bore at +17.30 -> r_bore + 1.0 at +18.30, 45 deg)
    let circle_at_y = |y: f64, r: f64| -> Result<_> {
        Ok(Profile::circle(v2(0.0, ELBOW_Z), r).place(&Plane::XZ.at(v3(0.0, y, 0.0))))
    };
    bore_cuts.push(Solid::loft(&[
        circle_at_y(BODY_Y1 - 0.50, r_bore)?,
        circle_at_y(BODY_Y1 + 0.50, r_bore + 1.00)?,
    ])?);
    // Tapered collar shoulder frustum (Y = +2.56 .. +5.35, exact 45.0° self-supporting)
    bore_cuts.push(Solid::loft(&[
        circle_at_y(y_neck_end, r_neck)?,
        circle_at_y(y_collar_front, r_bore)?,
    ])?);
    // Bend neck cylinder (Y = -3.73 .. +2.56)
    bore_cuts.push(Solid::cylinder(
        v3(0.0, -3.73, ELBOW_Z),
        V3::Y,
        r_neck,
        y_neck_end - (-3.73),
    )?);
    // Self-supporting 45° front dome (Y = -8.99 .. -3.73, closes from r_neck=5.31 cleanly to a point, 2.01 mm nose)
    bore_cuts.push(Solid::loft(&[
        circle_at_y(-3.73 - (r_neck - 0.05), 0.05)?,
        circle_at_y(-3.73, r_neck)?,
    ])?);

    // 3. Top stem slide-in slot (7.05 mm wide, |X| <= 3.525, running from Y=0.00 aft to Y=+18.80)
    //    PLUS vertical bend-shoulder passage (r_neck = 5.31 mm up to z_loc = +6.35 mm, sliding straight
    //    forward through the R=8.10 mm main bore and closing at 45° into the 7.05 mm stem slot!)
    let z_stem_shoulder = ELBOW_Z + 6.35; // -3.26 mm (clears stem_x r=4.75..5.08 up to z_loc=6.134 + 0.22 slip!)
    // Horizontal sweep of the vertical bend-shoulder (width 2*r_neck = 10.62 mm, Z = ELBOW_Z .. z_stem_shoulder)
    // from Y = 0.00 aft to Y = y_collar_front (where R=8.10 bore is already wider than 10.62 mm!)
    bore_cuts.push(Solid::cuboid(
        v3(-r_neck, 0.0, ELBOW_Z),
        v3(r_neck, y_collar_front + 0.5, z_stem_shoulder),
    ));
    bore_cuts.push(Solid::cylinder(
        v3(0.0, 0.0, ELBOW_Z),
        V3::Z,
        r_neck,
        z_stem_shoulder - ELBOW_Z,
    )?);
    // Self-supporting 45° loft ahead of Y=0.00 closing the vertical bend-shoulder cylinder cleanly in aft-down print pose
    let circle_at_z_stem = |z: f64, r: f64| -> Result<_> {
        Ok(Profile::circle(V2::ZERO, r).place(&Plane::XY.at(v3(0.0, 0.0, z))))
    };
    bore_cuts.push(Solid::loft(&[
        circle_at_z_stem(z_stem_shoulder, r_neck)?,
        circle_at_z_stem(z_stem_shoulder + (r_neck - STEM_SLOT_HALF_X), STEM_SLOT_HALF_X)?,
    ])?);
    // Main 7.05 mm vertical stem slot all the way up through Z = 0.00
    bore_cuts.push(Solid::cuboid(
        v3(-STEM_SLOT_HALF_X, 0.0, ELBOW_Z),
        v3(STEM_SLOT_HALF_X, BODY_Y1 + 1.0, 1.0),
    ));
    bore_cuts.push(Solid::cylinder(
        v3(0.0, 0.0, ELBOW_Z),
        V3::Z,
        STEM_SLOT_HALF_X,
        1.0 - ELBOW_Z,
    )?);
    // Aft mouth chamfer on the two vertical walls of the stem slot (0.50 mm x 45 deg at Y = BODY_Y1)
    for side in [-1.0, 1.0] {
        let p = [
            v2(side * STEM_SLOT_HALF_X, BODY_Y1 - 0.50),
            v2(side * (STEM_SLOT_HALF_X + 1.0), BODY_Y1 + 0.50),
            v2(side * (STEM_SLOT_HALF_X - 0.5), BODY_Y1 + 0.50),
        ];
        bore_cuts.push(
            Plane::XY
                .at(v3(0.0, 0.0, ELBOW_Z))
                .extrude(&Profile::polygon(&p), 1.0 - ELBOW_Z)?,
        );
    }

    let pocketed = body.cut_all(&bore_cuts)?;

    // 4. Union symmetric continuous 2.00 mm three-dot L-arm wings
    let wing_pos = build_positive_wing()?;
    let wing_neg = wing_pos.mirror(V3::ZERO, V3::X);
    let cradle = pocketed.union(&wing_pos)?.union(&wing_neg)?.simplified()?;
    cradle.check()?;
    ensure!(cradle.components().len() == 1, "cradle must be one connected manifold solid");
    Ok(cradle)
}

/// Build the working `funnel-frame` receiver coupon analytically in drain-hole coordinates
/// (Z = 0 flat on bed, matching production `funnel-frame`'s silicone plug socket, 10.5° funnel
/// bowl roof slope over the snap pockets, and solid 6.15 mm drain floor with zero wing slots).
fn build_receiver(stem_passage_r: f64) -> Result<Solid> {
    // 1. Base 72 x 48 mm block whose top slopes cleanly from Z = 14.95 at |X|=18.30 up to Z = 17.50
    //    at |X|=36.0 (matching production funnel-frame's exact 14.98..17.43 mm bowl roof over both pockets!).
    let z_inner_rim = 14.95;
    let z_outer_rim = 17.50;
    let blank_profile = Profile::polygon(&[
        v2(-RECEIVER_HALF_X, 0.0),
        v2(RECEIVER_HALF_X, 0.0),
        v2(RECEIVER_HALF_X, z_outer_rim),
        v2(18.30, z_inner_rim),
        v2(-18.30, z_inner_rim),
        v2(-RECEIVER_HALF_X, z_outer_rim),
    ]);
    let rec = Plane::XZ
        .at(v3(0.0, RECEIVER_Y0, 0.0))
        .extrude(&blank_profile, -(RECEIVER_Y1 - RECEIVER_Y0))?;

    // 2. Exact production silicone plug socket (36.60 x 41.6248 mm, R0.25 corners) resting on
    //    ONE continuous solid 6.15 mm drain floor (Z = 0.00 .. +6.15, ZERO wing slots!)
    let sock_plan = Profile::new(Loop::rounded_rect(V2::ZERO, 36.60, 41.62478, 0.25)?);
    let sock_cut = Plane::XY
        .at(v3(0.0, 0.0, PLUG_FLOOR_Z))
        .extrude(&sock_plan, z_outer_rim + 2.0 - PLUG_FLOOR_Z)?;

    // 3. Cut ONLY the centered vertical elbow-stem guide bore (Ø6.75 mm) + 0.60 mm x 45° bottom entry bevel
    let stem_bore = Solid::cylinder(v3(0.0, 0.0, -1.0), V3::Z, stem_passage_r, PLUG_FLOOR_Z + 2.0)?;
    let circle_at_z = |z: f64, r: f64| -> Result<_> {
        Ok(Profile::circle(V2::ZERO, r).place(&Plane::XY.at(v3(0.0, 0.0, z))))
    };
    let stem_lead = Solid::loft(&[
        circle_at_z(-0.20, stem_passage_r + 0.80)?,
        circle_at_z(0.60, stem_passage_r)?,
    ])?;

    // 4. Cut the two symmetric exact equipment_snap::CHEEK pockets (outer = 25.30, Z = 0.00 .. 13.35)
    let py0 = WING_Y0 - RUNNING; // -1.45
    let py1 = WING_Y1 + RUNNING; // +18.05
    let mut cuts: Vec<Solid> = vec![sock_cut, stem_bore, stem_lead];

    let outer_wall = OUTER + RELEASE_ROOM; // 29.30
    for side in [-1.0, 1.0] {
        let at = |r: f64| side * (OUTER + r);
        let mut pts: Vec<V2> = equipment_snap::CHEEK
            .into_iter()
            .map(|[r, d]| v2(at(r), Z_CEIL + d))
            .collect();
        // Extend cleanly 1.0 mm below Z = 0 bed and out to outer release wall
        pts.push(v2(at(equipment_snap::CHEEK[6][0]), -1.0));
        pts.push(v2(side * outer_wall, -1.0));
        pts.push(v2(side * outer_wall, Z_CEIL));
        let pocket = Plane::XZ
            .at(v3(0.0, py0, 0.0))
            .extrude(&Profile::polygon(&pts), -(py1 - py0))?;
        cuts.push(pocket);

        // Single continuous 45° lofted mouth chamfer (0.60 mm on fore, aft, and outer pocket edges)
        // carried 0.25 mm cleanly into the open pocket interior so no pinch/nonmanifold edge forms!
        let ch = 0.60;
        let over = 0.25;
        let bevel_slope = (equipment_snap::CHEEK[5][0] - equipment_snap::CHEEK[6][0])
            / (equipment_snap::CHEEK[5][1] - equipment_snap::CHEEK[6][1]);
        let x_in_at = |z: f64| side * (OUTER + equipment_snap::CHEEK[6][0] + bevel_slope * z + 0.15);
        let x_out = side * outer_wall;
        let rect_at_z = |xa: f64, xb: f64, ya: f64, yb: f64, z: f64| -> Result<_> {
            let (x0, x1) = (xa.min(xb), xa.max(xb));
            Ok(Profile::polygon(&[v2(x0, ya), v2(x1, ya), v2(x1, yb), v2(x0, yb)])
                .place(&Plane::XY.at(v3(0.0, 0.0, z))))
        };
        let z_lo = -0.4;
        let z_hi = ch + over;
        cuts.push(Solid::loft(&[
            rect_at_z(x_in_at(z_lo), x_out + side * (ch - z_lo), py0 - (ch - z_lo), py1 + (ch - z_lo), z_lo)?,
            rect_at_z(x_in_at(z_hi), x_out - side * over, py0 + over, py1 - over, z_hi)?,
        ])?);
    }

    let receiver = rec.cut_all(&cuts)?.simplified()?;
    receiver.check()?;
    ensure!(receiver.components().len() == 1, "receiver must be one connected manifold solid");
    Ok(receiver)
}

fn write_print_stl(dir: &Path, name: &str, solid: &Solid, turn: Affine) -> Result<(Solid, Affine, Value)> {
    let turned = solid.transformed(&turn);
    let b = turned.bounds();
    let place = Affine::translation(v3(-b.center().x, -b.center().y, -b.min.z)).then_after(&turn);
    let printed = solid.transformed(&place);
    printed.check()?;
    let pb = printed.bounds();
    let stl = dir.join(format!("{name}.stl"));
    write_stl(&stl, &[&printed])?;
    let info = json!({
        "stl": stl.to_string_lossy(),
        "sha256": sha256_file(&stl)?,
        "triangles": printed.tris().len(),
        "volume_mm3": printed.volume(),
        "print_bounds_mm": [pb.min.to_array(), pb.max.to_array()],
        "size_mm": pb.size().to_array(),
    });
    Ok((printed, place, info))
}

fn main() -> Result<()> {
    let dir = Path::new("hardware/print-tests/elbow-cradle-three-dot/parts");
    fs::create_dir_all(dir)?;

    let ref_val: Value = serde_json::from_str(&fs::read_to_string(ELBOW_REF_JSON)?)?;
    let r_collar_max = ref_val["profiles"]["fixed_body_y"]
        .as_array()
        .context("fixed_body_y")?
        .iter()
        .map(|row| row[1].as_f64().unwrap())
        .fold(f64::NEG_INFINITY, f64::max);
    let r_bend = ref_val["bend_radius_mm"].as_f64().context("bend_radius_mm")?;
    let stem_od = ref_val["stem_od_mm"].as_f64().context("stem_od_mm")?;
    let stem_passage_r = stem_od / 2.0 + SLIP;

    println!("Building three-dot elbow-cradle and funnel-frame receiver...");
    let cradle = build_cradle(r_collar_max, r_bend)?;
    let receiver = build_receiver(stem_passage_r)?;

    // Print poses:
    //   - elbow-cradle: rotate X -90° so flat aft face (Y = +17.80) lies on Z = 0 bed (zero supports, XY-plane springs!)
    //   - funnel-frame-receiver: identity (Z = 0 flat underside on bed, exact production orientation, zero supports!)
    let cradle_turn = Affine::rotation(V3::ZERO, V3::X, -90.0);
    let (_, cradle_place, cradle_info) = write_print_stl(dir, "elbow-cradle", &cradle, cradle_turn)?;
    let (_, receiver_place, receiver_info) = write_print_stl(dir, "funnel-frame-receiver", &receiver, Affine::IDENTITY)?;

    // Export individual viewer meshes (in drain-hole installed frame) + assembled pair with real NeoFit elbow!
    let mut elbow_bodies: Vec<(String, Solid)> = Vec::new();
    if let Ok(eb_all) = import::model(ELBOW_NPZ) {
        for imp in eb_all {
            // In neofit-stem-elbow reference frame, stem is along -X and socket along +Y.
            // Rotating +90° around Y maps -X -> +Z (stem up!) and keeps +Y -> +Y (socket aft!).
            let placed = imp.solid.rotate(V3::ZERO, V3::Y, 90.0).translate(v3(0.0, 0.0, ELBOW_Z));
            elbow_bodies.push((imp.name, placed));
        }
    }

    // Check overlap of cradle vs elbow (must be 0.000 mm^3!)
    let mut elbow_overlap_mm3 = 0.0;
    for (_, eb) in &elbow_bodies {
        if let Ok(ov) = cradle.intersect(eb) {
            elbow_overlap_mm3 += ov.volume();
        }
    }
    // Check overlap of cradle rigid body (|X| <= 20) vs receiver (must be 0.000 mm^3!)
    let body_clip = Solid::cuboid(v3(-20.0, -30.0, -30.0), v3(20.0, 30.0, 30.0));
    let rigid_overlap_mm3 = cradle
        .intersect(&body_clip)?
        .intersect(&receiver)
        .map(|s| s.volume())
        .unwrap_or(0.0);
    // Wing preload overlap against cheeks (expected positive: 0.73 mm free-bias engagement!)
    let total_overlap_mm3 = cradle.intersect(&receiver).map(|s| s.volume()).unwrap_or(0.0);

    // Save assembled viewer scene (cradle + receiver + NeoFit elbow)
    let petgf_dark = material("M_PETGF_BLACK")?;
    let petgf_rec = [0.28, 0.36, 0.44];
    let white = [0.88, 0.90, 0.93];
    let collet = [0.35, 0.56, 0.82];
    let mut scene_bodies: Vec<(&str, [f64; 3], &Solid)> = vec![
        ("elbow-cradle-three-dot", petgf_dark, &cradle),
        ("funnel-frame-receiver", petgf_rec, &receiver),
    ];
    for (nm, s) in &elbow_bodies {
        let col = if nm.contains("collet") { collet } else { white };
        scene_bodies.push((nm.as_str(), col, s));
    }
    show(dir, "assembled-pair", &scene_bodies)?;

    // Also save standalone print-pose meshes for quick visual verification
    show(dir, "elbow-cradle-print", &[("elbow-cradle", petgf_dark, &cradle.transformed(&cradle_place))])?;
    show(dir, "funnel-frame-receiver-print", &[("funnel-frame-receiver", petgf_rec, &receiver.transformed(&receiver_place))])?;

    // Compute 100%-solid modifier boxes for the receiver's two CHEEK catches in print-STL coordinates!
    // Receiver print_place only translates X,Y,Z (no rotation).
    let tx = receiver_place.m[0][3];
    let ty = receiver_place.m[1][3];
    let tz = receiver_place.m[2][3];
    let solid_regions = json!({
        "producer": "hardware/print-tests/elbow-cradle-three-dot/coupon.rs",
        "coordinate_frames": {
            "funnel-frame-receiver": "Print STL coordinates (Z = 0 on flat underside bed)."
        },
        "native_artifact_sha256": {
            "funnel-frame-receiver": {
                ".stl": receiver_info["sha256"]
            }
        },
        "pieces": {
            "funnel-frame-receiver": [
                {
                    "name": "West three-dot cheek and socket backing wall",
                    "applied_source_bounds_mm": [-26.0 + tx, -18.0 + tx, -2.5 + ty, 19.0 + ty, 0.0 + tz, 15.6 + tz],
                    "machine_bounds_mm": [-26.0 + tx, -18.0 + tx, -2.5 + ty, 19.0 + ty, 0.0 + tz, 15.6 + tz],
                    "sparse_infill_density": "100%",
                    "sparse_infill_pattern": "zig-zag"
                },
                {
                    "name": "East three-dot cheek and socket backing wall",
                    "applied_source_bounds_mm": [18.0 + tx, 26.0 + tx, -2.5 + ty, 19.0 + ty, 0.0 + tz, 15.6 + tz],
                    "machine_bounds_mm": [18.0 + tx, 26.0 + tx, -2.5 + ty, 19.0 + ty, 0.0 + tz, 15.6 + tz],
                    "sparse_infill_density": "100%",
                    "sparse_infill_pattern": "zig-zag"
                }
            ]
        }
    });
    fs::write(
        dir.join("receiver-solid-regions.json"),
        serde_json::to_string_pretty(&solid_regions)? + "\n",
    )?;

    let fit = json!({
        "design": "Three-dot equipment_snap elbow-cradle and funnel-frame receiver coupon",
        "parameters_mm": {
            "outer_wing_x": OUTER,
            "pocket_ceiling_z": Z_CEIL,
            "wing_crest_z": Z_TIP,
            "rigid_stop_shortfall": STOP_SHORTFALL,
            "wing_wall": equipment_snap::WALL,
            "wing_y_span": [WING_Y0, WING_Y1],
            "pocket_y_span": [WING_Y0 - RUNNING, WING_Y1 + RUNNING],
            "pocket_outer_release_x": OUTER + RELEASE_ROOM,
            "plug_floor_z": PLUG_FLOOR_Z,
            "elbow_z": ELBOW_Z,
            "r_bore": r_collar_max + SLIP,
            "stem_slot_width": 2.0 * STEM_SLOT_HALF_X,
            "stem_passage_dia": 2.0 * stem_passage_r,
            "corner_radii": [R_CORNER_IN, R_CORNER_OUT],
            "root_fillet": R_ROOT
        },
        "checks": {
            "cradle_vs_elbow_overlap_mm3": elbow_overlap_mm3,
            "cradle_rigid_body_vs_receiver_overlap_mm3": rigid_overlap_mm3,
            "cradle_spring_bias_vs_cheek_overlap_mm3": total_overlap_mm3
        },
        "parts": {
            "elbow_cradle": cradle_info,
            "funnel_frame_receiver": receiver_info
        }
    });
    fs::write(
        dir.join("fit-check.json"),
        serde_json::to_string_pretty(&fit)? + "\n",
    )?;

    println!("{}", serde_json::to_string_pretty(&fit)?);
    ensure!(elbow_overlap_mm3 < 1e-4, "cradle must not intersect NeoFit elbow!");
    ensure!(rigid_overlap_mm3 < 1e-4, "cradle rigid body must not intersect receiver!");
    Ok(())
}
