//! The lifting handholds under each flank of back-bottom, aft of the Y joint.
use crate::catalog::{running, supported};
use crate::plan::{Bounds, Graph, HandholdAir, Op, Shape};
use crate::quadrant::{Y, sorted};
use crate::shell::*;

/// The handhold's bed, its lifting roof and the crown over it.
pub fn handhold_levels(inner: &Bounds) -> [f64; 3] {
    let bed = inner[4] - slab_t();
    let roof = bed + HANDHOLD_HEIGHT + supported();
    [bed, roof, roof + HANDHOLD_ROOF]
}

/// The flank's grown face and the side band's cap, from the exterior face inward.
pub fn band_x(x_ext: f64, sx: f64) -> [f64; 2] {
    [x_ext + sx * BACK_BOTTOM_FLANK_T, x_ext + sx * (WALL + y_stack_low_depth())]
}

pub fn handhold_y() -> [f64; 2] {
    [HANDHOLD_Y - HANDHOLD_LENGTH / 2.0, HANDHOLD_Y + HANDHOLD_LENGTH / 2.0]
}

/// Where the floor tongue ends at the Y joint.
pub fn handhold_backing_end(y_joint: f64, side: Y) -> f64 {
    y_joint + LIP_LEN - HANDHOLD_WALL - if side == Y::Front { running() } else { 0.0 }
}

/// The monolithic handhold stock in back-bottom's side band, flush with the lower Y-joint knuckle.
pub fn handhold_frame(g: &mut Graph, inner: &Bounds, y_joint: f64, x_ext: f64, sx: f64) -> Shape {
    let [bed, _, crown] = handhold_levels(inner);
    let [y0, y1] = handhold_y();
    let [_, cap] = band_x(x_ext, sx);
    let (xa, xb) = sorted(x_ext, cap);
    let start = (y_joint + LIP_LEN).min(y0 - HANDHOLD_WALL);
    g.box_([xa, xb, start, y1 + HANDHOLD_WALL, bed, crown])
}

/// The 45-degree mitered handhold cavity placed on a flank.
pub fn handhold_cutter(g: &mut Graph, inner: &Bounds, x_ext: f64, sx: f64) -> Shape {
    let air = handhold_finish_air(g, inner);
    let air = if sx > 0.0 { air } else { g.mirror(air, 0) };
    g.translate(air, [x_ext, 0.0, 0.0])
}

pub fn handholds(g: &mut Graph, mut solid: Shape, inner: &Bounds, y_joint: f64, side: Y) -> Shape {
    if side != Y::Back {
        return solid;
    }
    for (x_in, sx) in [(inner[0], 1.0), (inner[1], -1.0)] {
        let x_ext = x_in - sx * WALL;
        let frame = handhold_frame(g, inner, y_joint, x_ext, sx);
        let name = if sx > 0.0 { "west" } else { "east" };
        let frame = g.feature(frame, format!("{name}-handhold"), format!("{name} lifting handhold"), &[]);
        solid = g.union(solid, &[frame]);
        let cutter = handhold_cutter(g, inner, x_ext, sx);
        let cutter = g.feature(cutter, format!("{name}-handhold"), format!("{name} lifting handhold"), &[]);
        solid = g.cut(solid, &[cutter]);
    }
    solid
}

/// The integral 45-degree mitered corbel and end bevels, in the west handhold's frame.
pub fn handhold_finish_air(g: &mut Graph, inner: &Bounds) -> Shape {
    let [bed, roof, crown] = handhold_levels(inner);
    let [y0, y1] = handhold_y();
    let depth = WALL + y_stack_low_depth();
    let end = HANDHOLD_CORNER_R + HANDHOLD_EDGE_R + HANDHOLD_WALL;
    let air = HandholdAir {
        bed,
        roof,
        crown,
        y: [y0, y1],
        depth,
        corner: HANDHOLD_CORNER_R,
        radius: HANDHOLD_EDGE_R,
        end_stock: end,
        cutter_depth: depth - HANDHOLD_WALL,
        slope: 1.0,
    };
    g.add(Op::HandholdFinishAir(air), vec![], Some([-1.0, depth, y0 - end, y1 + end, bed - 1.0, crown]))
}

pub fn finish_handholds(g: &mut Graph, mut solid: Shape, inner: &Bounds) -> Shape {
    let air = handhold_finish_air(g, inner);
    for (x_in, sx) in [(inner[0], 1.0), (inner[1], -1.0)] {
        let placed = if sx > 0.0 { air } else { g.mirror(air, 0) };
        let placed = g.translate(placed, [x_in - sx * WALL, 0.0, 0.0]);
        let name = if sx > 0.0 { "west" } else { "east" };
        let placed = g.feature(placed, format!("{name}-handhold"), format!("{name} lifting handhold"), &[]);
        solid = g.cut(solid, &[placed]);
    }
    solid
}
