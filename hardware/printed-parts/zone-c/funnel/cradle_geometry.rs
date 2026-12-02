//! The three-dot PET-GF cradle's central elbow saddle and continuous 2.00 mm XY-plane L-arm
//! snap wings in the drain hole's frame, importing `equipment_snap::wing` directly.
use anyhow::{Result, ensure};
use hsm_enclosure_numbers::equipment_snap;
use hsm_kernel::{Loop, Plane, Profile, Seg, Solid, V2, V3, v2, v3};
use hsm_zone_c_numbers::cradle::{
    BODY_HALF_X, BODY_Y0, BODY_Y1, BODY_Z0, BODY_Z1, Cradle, R_CORNER_IN, R_CORNER_OUT, R_ROOT,
    SNAP_JOIN, SNAP_OUTER, SNAP_Z_TIP, SNAP_Z_W_JOIN, STEM_SLOT_HALF_X, WING_Y0, WING_Y1,
};

/// Evaluate the exact `equipment_snap` beam bend at vertical coordinate `z_w` for `SNAP_JOIN`.
fn snap_beam_point(r: f64, z_w: f64) -> (V2, f64) {
    const LIP: f64 = -10.75;
    const FREE_BIAS: f64 = 0.80;
    let load_span = LIP - SNAP_JOIN;
    let tip_def = (3.0 * -SNAP_JOIN / load_span - 1.0) / 2.0;
    let t = ((z_w - SNAP_JOIN) / load_span).max(0.0);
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
    (v2(SNAP_OUTER + rad, SNAP_Z_TIP + z), ang)
}

/// Build one continuous 2.00 mm XY-plane three-dot L-arm + wing on the `+X` side,
/// overlapping 1.5 mm into the central rigid body for a clean manifold union.
fn build_positive_wing() -> Result<Solid> {
    let raw = equipment_snap::wing(SNAP_JOIN);
    let (p_out0, ang0) = snap_beam_point(0.0, SNAP_Z_W_JOIN);
    let (p_in0, _) = snap_beam_point(-equipment_snap::WALL, SNAP_Z_W_JOIN);

    let cx = p_in0.x - R_CORNER_IN * ang0.cos();
    let cz = p_in0.y - R_CORNER_IN * ang0.sin();
    let z_arm_bot = cz - R_CORNER_OUT;
    let z_arm_top = cz - R_CORNER_IN;
    ensure!(
        (z_arm_top - z_arm_bot - equipment_snap::WALL).abs() < 1e-9,
        "L-arm wall must match equipment_snap::WALL (2.00 mm)"
    );

    let mut upper_pts: Vec<V2> = raw
        .iter()
        .filter(|&&[_, zw]| zw > SNAP_Z_W_JOIN + 0.15)
        .map(|&[r, zw]| v2(SNAP_OUTER + r, SNAP_Z_TIP + zw))
        .collect();
    upper_pts.dedup_by(|a, b| (*a - *b).norm() < 1e-6);

    let x_ov = BODY_HALF_X - 1.5;
    let mut segs: Vec<Seg> = Vec::new();
    let mut at = v2(x_ov, z_arm_bot - R_ROOT);
    fn push_line(segs: &mut Vec<Seg>, at: &mut V2, b: V2) {
        if (b - *at).norm() > 1e-7 {
            segs.push(Seg::Line { a: *at, b });
            *at = b;
        }
    }

    push_line(&mut segs, &mut at, v2(BODY_HALF_X, z_arm_bot - R_ROOT));
    let p_bot_fillet_end = v2(BODY_HALF_X + R_ROOT, z_arm_bot);
    segs.push(Seg::Arc {
        a: at,
        b: p_bot_fillet_end,
        c: v2(BODY_HALF_X + R_ROOT, z_arm_bot - R_ROOT),
        ccw: false,
    });
    at = p_bot_fillet_end;

    push_line(&mut segs, &mut at, v2(cx, z_arm_bot));
    segs.push(Seg::Arc {
        a: at,
        b: p_out0,
        c: v2(cx, cz),
        ccw: true,
    });
    at = p_out0;

    for &p in &upper_pts {
        push_line(&mut segs, &mut at, p);
    }
    push_line(&mut segs, &mut at, p_in0);

    let p_in_arc_end = v2(cx, z_arm_top);
    segs.push(Seg::Arc {
        a: at,
        b: p_in_arc_end,
        c: v2(cx, cz),
        ccw: false,
    });
    at = p_in_arc_end;

    push_line(&mut segs, &mut at, v2(BODY_HALF_X + R_ROOT, z_arm_top));
    let p_top_fillet_end = v2(BODY_HALF_X, z_arm_top + R_ROOT);
    segs.push(Seg::Arc {
        a: at,
        b: p_top_fillet_end,
        c: v2(BODY_HALF_X + R_ROOT, z_arm_top + R_ROOT),
        ccw: false,
    });
    at = p_top_fillet_end;

    push_line(&mut segs, &mut at, v2(x_ov, z_arm_top + R_ROOT));
    push_line(&mut segs, &mut at, v2(x_ov, z_arm_bot - R_ROOT));

    let profile = Profile::new(Loop::new(segs)?);
    Plane::XZ
        .at(v3(0.0, WING_Y0, 0.0))
        .extrude(&profile, -(WING_Y1 - WING_Y0))
}

/// The three-dot cradle in the drain hole's frame.
pub fn cradle(n: &Cradle) -> Result<Solid> {
    let r_bore = n.r_collar_max + n.slip;
    let r_neck = (n.r_bend + n.slip).max(5.11019 + n.slip);
    let elbow_z = n.elbow_z;

    let body = Solid::cuboid(
        v3(-BODY_HALF_X, BODY_Y0, BODY_Z0),
        v3(BODY_HALF_X, BODY_Y1, BODY_Z1),
    );

    let mut bore_cuts: Vec<Solid> = Vec::new();
    let y_collar_front = 5.35;
    let y_neck_end = y_collar_front - (r_bore - r_neck);

    bore_cuts.push(Solid::cylinder(
        v3(0.0, y_collar_front, elbow_z),
        V3::Y,
        r_bore,
        18.80 - y_collar_front,
    )?);

    let circle_at_y = |y: f64, r: f64| -> Result<_> {
        Ok(Profile::circle(v2(0.0, elbow_z), r).place(&Plane::XZ.at(v3(0.0, y, 0.0))))
    };
    bore_cuts.push(Solid::loft(&[
        circle_at_y(BODY_Y1 - 0.50, r_bore)?,
        circle_at_y(BODY_Y1 + 0.50, r_bore + 1.00)?,
    ])?);
    bore_cuts.push(Solid::loft(&[
        circle_at_y(y_neck_end, r_neck)?,
        circle_at_y(y_collar_front, r_bore)?,
    ])?);
    bore_cuts.push(Solid::cylinder(
        v3(0.0, -3.73, elbow_z),
        V3::Y,
        r_neck,
        y_neck_end - (-3.73),
    )?);
    bore_cuts.push(Solid::loft(&[
        circle_at_y(-3.73 - (r_neck - 0.05), 0.05)?,
        circle_at_y(-3.73, r_neck)?,
    ])?);

    let z_stem_shoulder = elbow_z + 6.35;
    bore_cuts.push(Solid::cuboid(
        v3(-r_neck, 0.0, elbow_z),
        v3(r_neck, y_collar_front + 0.5, z_stem_shoulder),
    ));
    bore_cuts.push(Solid::cylinder(
        v3(0.0, 0.0, elbow_z),
        V3::Z,
        r_neck,
        z_stem_shoulder - elbow_z,
    )?);
    let circle_at_z_stem = |z: f64, r: f64| -> Result<_> {
        Ok(Profile::circle(V2::ZERO, r).place(&Plane::XY.at(v3(0.0, 0.0, z))))
    };
    bore_cuts.push(Solid::loft(&[
        circle_at_z_stem(z_stem_shoulder, r_neck)?,
        circle_at_z_stem(z_stem_shoulder + (r_neck - STEM_SLOT_HALF_X), STEM_SLOT_HALF_X)?,
    ])?);
    bore_cuts.push(Solid::cuboid(
        v3(-STEM_SLOT_HALF_X, 0.0, elbow_z),
        v3(STEM_SLOT_HALF_X, BODY_Y1 + 1.0, 1.0),
    ));
    bore_cuts.push(Solid::cylinder(
        v3(0.0, 0.0, elbow_z),
        V3::Z,
        STEM_SLOT_HALF_X,
        1.0 - elbow_z,
    )?);
    for side in [-1.0, 1.0] {
        let p = [
            v2(side * STEM_SLOT_HALF_X, BODY_Y1 - 0.50),
            v2(side * (STEM_SLOT_HALF_X + 1.0), BODY_Y1 + 0.50),
            v2(side * (STEM_SLOT_HALF_X - 0.5), BODY_Y1 + 0.50),
        ];
        bore_cuts.push(
            Plane::XY
                .at(v3(0.0, 0.0, elbow_z))
                .extrude(&Profile::polygon(&p), 1.0 - elbow_z)?,
        );
    }

    let pocketed = body.cut_all(&bore_cuts)?;
    let wing_pos = build_positive_wing()?;
    let wing_neg = wing_pos.mirror(V3::ZERO, V3::X);
    let solid = pocketed.union(&wing_pos)?.union(&wing_neg)?.simplified()?;
    solid.check()?;
    ensure!(
        solid.components().len() == 1,
        "elbow-cradle must be one connected manifold solid"
    );
    Ok(solid)
}
