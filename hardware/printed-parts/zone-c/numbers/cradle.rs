//! The PET-GF three-dot cradle that holds the funnel's drain elbow under the frame, in the drain
//! hole's frame: the origin on the hole's axis in the frame's flat underside, +Z up and +Y aft.
//! Continuous 2.00 mm XY-plane L-arm wings carry the shared `equipment_snap` three-dot profile
//! outboard of the silicone funnel socket, seating the central elbow block flush on Z = 0.
use crate::{Color, catalog, funnel};
use hsm_enclosure_interface::fits;
use hsm_enclosure_numbers::equipment_snap;
use serde::Deserialize;
use std::sync::OnceLock;

/// The frame's lower web datum below the silicone plug lift (`Z_world = 299.90..302.90`).
pub const WEB: f64 = 3.0;
/// The solid drain floor under the silicone plug (`Z_drain = 6.15`, `Z_world = 306.05`).
pub const PLUG_FLOOR_Z: f64 = WEB + funnel::PLUG_LIFT;
/// The silicone plug socket's half width across X and its corner radius (shared with `funnel`).
pub const SOCKET_HALF: f64 = 18.3;
pub const SOCKET_CORNER: f64 = 0.25;
/// Retained socket length datums shared with the cast silicone funnel plug (`funnel::plug_half_length`).
pub const SLOT_FORE: f64 = -11.24;
pub const SLOT_AFT: f64 = 20.56239;
pub const END_SLIP: f64 = 0.25;

/// Outboard three-dot snap catch datums (bench-accepted on Mark2 task 1512004271).
pub const SNAP_OUTER: f64 = 25.30;
pub const SNAP_Z_CEIL: f64 = 13.35;
pub const SNAP_STOP_SHORTFALL: f64 = 0.23;
pub const SNAP_Z_TIP: f64 = SNAP_Z_CEIL - SNAP_STOP_SHORTFALL;
pub const SNAP_RELEASE_ROOM: f64 = 4.00;
pub const SNAP_JOIN: f64 = -28.40;
pub const SNAP_Z_W_JOIN: f64 = -19.72;
pub const WING_Y0: f64 = -1.20;
pub const WING_Y1: f64 = 17.80;

/// Central rigid elbow saddle block datums (flush against `funnel-frame` underside at Z = 0).
pub const BODY_HALF_X: f64 = 13.00;
pub const BODY_Y0: f64 = -11.00;
pub const BODY_Y1: f64 = WING_Y1;
pub const BODY_Z0: f64 = -20.71;
pub const BODY_Z1: f64 = 0.00;

/// Continuous 2.00 mm XY-plane L-arm corner and root fillets.
pub const R_CORNER_IN: f64 = 2.50;
pub const R_CORNER_OUT: f64 = R_CORNER_IN + equipment_snap::WALL;
pub const R_ROOT: f64 = 2.00;

/// Top stem slide-in slot half-width (`7.05 mm` slot for the `6.35 mm` elbow stem).
pub const STEM_SLOT_HALF_X: f64 = 3.525;

/// The socket's half length along Y (retained for the unchanged cast silicone funnel plug).
pub fn socket_half_length() -> f64 {
    (SLOT_AFT + END_SLIP).max(-(SLOT_FORE - END_SLIP))
}

/// The three-dot cradle seats dead-flush against the frame's flat underside (`Z = 0`).
pub fn catch_gap() -> f64 {
    0.0
}

#[derive(Deserialize)]
struct Profiles {
    fixed_body_y: Vec<[f64; 2]>,
}

/// The NeoFit stem elbow's measured reference: its bend radius, stem OD, stem tip and body profile.
#[derive(Deserialize)]
struct Elbow {
    bend_radius_mm: f64,
    stem_od_mm: f64,
    stem_tip_x_mm: f64,
    profiles: Profiles,
}

fn elbow() -> &'static Elbow {
    static ELBOW: OnceLock<Elbow> = OnceLock::new();
    ELBOW.get_or_init(|| {
        serde_json::from_str(include_str!("../../../reference/neofit-stem-elbow/reference-parameters.json"))
            .expect("the stem elbow's reference parses")
    })
}

/// The frame guides the bought stem with the machine's radial sliding clearance.
pub fn stem_passage_radius() -> f64 {
    elbow().stem_od_mm / 2.0 + fits::slip()
}

/// The elbow's bend centre's height in drain-hole coordinates (`Z_world = 290.2895`, `Z_drain = -9.6105`).
pub fn elbow_z() -> f64 {
    WEB + catch_gap() + funnel::PLUG_LIFT + funnel::STEM_ENGAGEMENT + elbow().stem_tip_x_mm
}

/// The block: its half width, its fore and aft ends, its bottom and its top.
pub fn block() -> [f64; 5] {
    [BODY_HALF_X, BODY_Y0, BODY_Y1, BODY_Z0, BODY_Z1]
}

/// The cradle's numbers, as its geometry draws it.
pub struct Cradle {
    pub block: [f64; 5],
    pub elbow_z: f64,
    pub r_collar_max: f64,
    pub r_bend: f64,
    pub slip: f64,
    pub catch_gap: f64,
    pub color: Color,
}

/// The three-dot cradle's geometry parameters.
pub fn cradle() -> Cradle {
    let e = elbow();
    let r_collar_max = e
        .profiles
        .fixed_body_y
        .iter()
        .map(|p| p[1])
        .fold(f64::NEG_INFINITY, f64::max);
    Cradle {
        block: block(),
        elbow_z: elbow_z(),
        r_collar_max,
        r_bend: e.bend_radius_mm,
        slip: fits::slip(),
        catch_gap: catch_gap(),
        color: catalog::petgf_black(),
    }
}
