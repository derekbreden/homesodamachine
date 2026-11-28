//! The lid's four 221-413 wells. The printed sockets, installed housings and conductor
//! mouths use these same poses. The blank half of each connector seats down into the lid.
use crate::P3;
use hsm_cold_core_layout::cap::cap_face_z;
use hsm_enclosure_numbers::junctions::{WAGO_413, Wago};
use hsm_enclosure_numbers::shell::WAGO_WELL_WALL;

/// The host the wiring model names for the lid's junctions.
pub const HOST: &str = "cold-core";

/// Side and floor stock around a seated connector.
pub const WALL: f64 = WAGO_WELL_WALL;

/// Clearance at the blind stop. The connector family owns its coupon-fitted opening.
pub fn fit() -> f64 {
    crate::fits().slip
}

/// How far the opening cutter runs above the rim.
pub const POCKET_OVERRUN: f64 = 1.;

/// A well and its installed connector, in enclosure coordinates.
#[derive(Clone, Copy)]
pub struct Well {
    pub name: &'static str,
    pub wago: Wago,
    pub rotation: [P3; 3],
    pub translation: P3,
}

/// The centre of the mouth on the deck and the direction its lever faces.
/// The connector's local +Y is up. Its origin lies on its flat back, half a body height
/// off the centre of the mouth along the lever axis.
fn upright(name: &'static str, centre: [f64; 2], lever: [f64; 2]) -> Well {
    let wago = WAGO_413;
    let [lx, ly] = lever;
    let mouth_z = cap_face_z() + WALL + fit() + wago.depth / 2.;
    Well {
        name,
        wago,
        rotation: [[-ly, 0., lx], [lx, 0., ly], [0., 1., 0.]],
        translation: [centre[0] - lx * wago.height / 2., centre[1] - ly * wago.height / 2., mouth_z],
    }
}

/// The four stations in wiring inventory order.
pub fn wells() -> [Well; 4] {
    [
        upright("wago-sensors", [37.5, 193.], [0., -1.]),
        upright("wago-v12", [8., 229.5], [-1., 0.]),
        upright("wago-gnd", [8., 251.5], [-1., 0.]),
        upright("wago-reeds-b", [68.5, 271.], [0., 1.]),
    ]
}
