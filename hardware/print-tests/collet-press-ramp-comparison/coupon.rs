//! Three-way collet-press ramp-overhang comparison coupon: exports the 63.435 deg
//! (exact 0.5:1 horizontal-to-vertical PET-GF chamfer rule from Printing the Machine Ch. 19)
//! variant alongside production `collet-press.stl` so Derek can test all three fixes
//! side-by-side on one Mark2 plate without altering production CAD.
//!
//!     tools/run -- cargo run --release --manifest-path tools/hsm/Cargo.toml \
//!       -p hsm-sandbox --example collet-press-ramp-comparison

use anyhow::{Result, ensure};
use hsm_kernel::part::write_part;
use hsm_kernel::{Affine, Body, Loop, Pen, Plane, Profile, Solid, V3, v2, v3};
use std::path::PathBuf;

const OUTPUT: &str = "hardware/print-tests/collet-press-ramp-comparison/parts";
const NAME: &str = "collet-press-63deg";

const PORT_DIAMETER: f64 = 6.35;
const COLLET_DIAMETER: f64 = 9.57;
const COLLET_WALL: f64 = 1.44;
const JAW_GAP: f64 = 6.55;
const JAW_ROOT: f64 = 0.0;
const HEAD_THICKNESS: f64 = 6.0;
const HEAD_WIDTH: f64 = 20.0;
const TIP_RADIUS: f64 = 2.0;
const HANDLE_LENGTH: f64 = 88.0;
const HANDLE_REACH: f64 = 2.0;
const CLIP_Z_OVERRUN: f64 = 1.0;
const CLIP_REAR_OVERRUN: f64 = 2.0;

/// Exact 0.5 mm outward per 1.0 mm vertical rise (atan(2) = 63.4349488 deg):
/// drops 0.24 mm-layer outer-wall overhang step-out from 57.1% (45 deg) to 28.6%.
fn head_angle_deg() -> f64 {
    2.0_f64.atan().to_degrees()
}

fn collet_bore() -> f64 {
    COLLET_DIAMETER - 2.0 * COLLET_WALL
}

fn head_back() -> f64 {
    let arm = (HEAD_WIDTH - JAW_GAP) / 2.0;
    JAW_ROOT - JAW_GAP / 2.0 - arm
}

fn head_front() -> f64 {
    COLLET_DIAMETER / 2.0 + TIP_RADIUS
}

fn head_z_shift() -> f64 {
    let angle = head_angle_deg().to_radians();
    let lower = HEAD_THICKNESS - HEAD_THICKNESS * angle.cos();
    lower - head_back() * angle.sin()
}

fn head_underside_x(z: f64) -> f64 {
    (z - head_z_shift()) / head_angle_deg().to_radians().tan()
}

fn handle_x() -> [f64; 2] {
    let rear = head_underside_x(0.0) - HANDLE_LENGTH;
    [rear, head_underside_x(HEAD_THICKNESS) + HANDLE_REACH]
}

fn handle_clip() -> [[f64; 2]; 4] {
    let (z0, z1) = (-CLIP_Z_OVERRUN, HEAD_THICKNESS + CLIP_Z_OVERRUN);
    let rear = handle_x()[0] - CLIP_REAR_OVERRUN;
    [[rear, z0], [head_underside_x(z0), z0], [head_underside_x(z1), z1], [rear, z1]]
}

fn posed(solid: &Solid) -> Solid {
    solid
        .transformed(&Affine::rotation(V3::ZERO, V3::Y, -head_angle_deg()))
        .transformed(&Affine::translation(v3(0.0, 0.0, head_z_shift())))
}

fn build() -> Result<Solid> {
    let (back, front) = (head_back(), head_front());
    let half = HEAD_WIDTH / 2.0;
    let gap = JAW_GAP / 2.0;
    let radius = TIP_RADIUS;
    let root = JAW_ROOT;

    let head = Profile::new(
        Pen::new(v2(back, -half))
            .line_to(v2(front - radius, -half))
            .arc_center(v2(front - radius, -half + radius), v2(front, -half + radius), true)
            .line_to(v2(front, -gap - radius))
            .arc_center(v2(front - radius, -gap - radius), v2(front - radius, -gap), true)
            .line_to(v2(root, -gap))
            .arc_center(v2(root, 0.0), v2(root, gap), false)
            .line_to(v2(front - radius, gap))
            .arc_center(v2(front - radius, gap + radius), v2(front, gap + radius), true)
            .line_to(v2(front, half - radius))
            .arc_center(v2(front - radius, half - radius), v2(front - radius, half), true)
            .line_to(v2(back, half))
            .close()?,
    );
    let head = posed(&Plane::XY.extrude(&head, HEAD_THICKNESS)?);

    let [rear, reach] = handle_x();
    let width = HEAD_WIDTH;
    let handle = Plane::XY.extrude(
        &Profile::new(Loop::rounded_rect(v2((rear + reach) / 2.0, 0.0), reach - rear, width, radius)?),
        HEAD_THICKNESS,
    )?;
    let clip: Vec<_> = handle_clip().iter().map(|&[x, z]| v2(x, z)).collect();
    let clip = Plane::XZ.at(v3(0.0, width, 0.0)).extrude(&Profile::new(Loop::polygon(&clip)), 2.0 * width)?;
    let tool = handle.intersect(&clip)?.union(&head)?;
    tool.check()?;
    ensure!(tool.components().len() == 1, "collet-press-63deg must be one closed printable body");

    let tube = PORT_DIAMETER;
    ensure!(
        tube < JAW_GAP && JAW_GAP < collet_bore(),
        "jaw passes the 1/4-inch tube and stays inside the release sleeve bore"
    );
    let path = Solid::cylinder(v3(root, 0.0, -2.0), V3::Z, tube / 2.0, HEAD_THICKNESS + 4.0)?;
    let interference = tool.shared_volume(&posed(&path))?;
    ensure!(interference <= 1e-6, "tube path through the slot must be clear");
    Ok(tool)
}

fn main() -> Result<()> {
    hsm_kernel::reads::begin();
    let out = PathBuf::from(OUTPUT);
    std::fs::create_dir_all(&out)?;
    let solid = build()?;
    let bb = solid.bounds();
    eprintln!(
        "collet-press-63deg ({:.3} deg): bounds X={:.3}..{:.3}, Y={:.3}..{:.3}, Z={:.3}..{:.3}, ramp_x0={:.3}",
        head_angle_deg(),
        bb.min.x, bb.max.x, bb.min.y, bb.max.y, bb.min.z, bb.max.z,
        head_underside_x(0.0)
    );
    let bodies = [Body { name: NAME, color: Some([0.16, 0.17, 0.19]), solid: &solid }];
    println!("{}", write_part(&out, NAME, &bodies)?);
    Ok(())
}
