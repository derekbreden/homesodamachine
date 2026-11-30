//! The reliefs a declared body takes through a corner column, and the printable rise over them.
use crate::catalog::running;
use crate::plan::{Bounds, Graph, Shape};
use crate::shell::{COND_SLOT_GRIP, WALL, Z_RISE};
use crate::walls::{corner_column, front_bottom_flank_face};

/// A condenser slot's half allowance: the sheet presses in at the running fit.
pub fn cond_slot_half(_sheet: f64) -> f64 {
    running()
}

/// The slot's mouth: the grip's depth and a millimetre beyond the sheet's face.
pub fn cond_slot_mouth(face: f64) -> f64 {
    face + COND_SLOT_GRIP + 1.0
}

/// The condenser cradle station a relief crosses at its fore face, if any.
fn crossed(room: &Bounds, cradle: &[[f64; 6]]) -> Option<[f64; 6]> {
    let [x0, x1, y0, _, z0, z1] = *room;
    cradle.iter().copied().find(|s| (s[0] - y0).abs() < 1e-6 && z0 < s[3] && s[4] < z1 && s[1] < x1 && x0 < s[2])
}

/// The relief's X span carried flush to the flank inner face so no narrow lip remains beside the wall.
fn relief_x(room: &Bounds, sx: f64) -> (f64, f64) {
    let [fx0, fx1] = front_bottom_flank_face();
    if sx > 0.0 {
        (room[0], room[1].max(fx1))
    } else {
        (room[0].min(fx0), room[1])
    }
}

/// The cavity envelope around one corner column: oversized 1 mm past the pillar's cylinder into open
/// air so cuts never graze the cylinder coplanarly, while stopping flush on the flank and front walls.
fn column_cut_envelope(g: &mut Graph, inner: &Bounds, sx: f64, sy: f64, zj: f64) -> Shape {
    let [fx0, fx1] = front_bottom_flank_face();
    let z = [inner[4] - 1.0, zj + Z_RISE + 1.0];
    let outer = corner_column(g, inner, sx, sy, WALL + 1.0, z);
    let cavity = g.box_([fx0, fx1, inner[2], inner[3], z[0], z[1]]);
    g.intersect(outer, &[cavity])
}

/// The height where a cradle slot's 45-degree roof meets its mouth.
fn cradle_slot_top(station: &[f64; 6]) -> (f64, f64, f64) {
    let [face, _, _, _, fz1, _] = *station;
    let roof = fz1 + cond_slot_half(fz1 - station[3]);
    let mouth = cond_slot_mouth(face);
    (mouth, roof, roof + (mouth - face))
}

/// A relief that keeps the cradle's slot grip and matches its 45-degree slot roof flush to the wall.
pub fn cradle_relief(g: &mut Graph, room: &Bounds, sx: f64, station: &[f64; 6]) -> Shape {
    let [_, _, y0, y1, z0, z1] = *room;
    let (x0, x1) = relief_x(room, sx);
    let [_, _, _, fz0, fz1, _] = *station;
    let half = cond_slot_half(fz1 - fz0);
    let grip = fz0 - half;
    let (mouth, roof, top) = cradle_slot_top(station);
    let top = top.max(z1);
    g.yz_prism(x0, x1, vec![[y0, grip], [mouth, grip], [mouth + (grip - z0), z0], [y1, z0], [y1, top],
                            [mouth, top], [y0, roof]])
}

pub fn column_relief(g: &mut Graph, inner: &Bounds, sx: f64, sy: f64, room: &Bounds, zj: f64,
                     cradle: &[[f64; 6]]) -> Shape {
    let body = match crossed(room, cradle) {
        Some(station) => cradle_relief(g, room, sx, &station),
        None => {
            let (x0, x1) = relief_x(room, sx);
            g.box_([x0, x1, room[2], room[3], room[4], room[5]])
        }
    };
    let envelope = column_cut_envelope(g, inner, sx, sy, zj);
    g.intersect(body, &[envelope])
}

/// The wedge over a relief's lid that lets the column print without a bridge, mitered flush to the
/// flank face and coplanar with any crossed condenser slot roof.
#[allow(clippy::too_many_arguments)]
pub fn column_relief_rise(g: &mut Graph, inner: &Bounds, sx: f64, sy: f64, room: &Bounds, zj: f64, up: f64,
                          cradle: &[[f64; 6]]) -> Shape {
    let [_, _, y0, y1, z0, z1] = *room;
    let (x0, x1) = relief_x(room, sx);
    let (held_x, free_x) = if sx > 0.0 { (x1, x0) } else { (x0, x1) };
    let (held_y, free_y) = if sy > 0.0 { (y1, y0) } else { (y0, y1) };
    let mut lid = if up > 0.0 { z1 } else { z0 };
    let mut y_lid = lid;
    if up > 0.0 {
        if let Some(station) = crossed(room, cradle) {
            let (_, roof, top) = cradle_slot_top(&station);
            lid = lid.max(top);
            y_lid = roof;
        }
    }
    let (wx, wy) = (up * (x1 - x0).abs(), up * (y1 - y0).abs());
    let across = g.xz_prism(y0, y1, vec![[free_x, lid], [held_x, lid], [free_x, lid + wx]]);
    let along = g.yz_prism(x0, x1, vec![[free_y, y_lid], [held_y, y_lid], [free_y, y_lid + wy]]);
    let both = g.intersect(across, &[along]);
    let envelope = column_cut_envelope(g, inner, sx, sy, zj);
    g.intersect(both, &[envelope])
}
