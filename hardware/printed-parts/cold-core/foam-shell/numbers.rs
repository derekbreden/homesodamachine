//! Dimensions in the cold-core frame for the carbonator support, the reservoir B
//! cable exit and the tubing that penetrates the shell. The front wall is at −X.
use hsm_cold_core_catalog as catalog;
use hsm_cold_core_interface as core;

// --- The carbonator's support ring -------------------------------------------------------------

/// The ring the carbonator stands on: its outer face on the carbonator and coil envelope, its
/// inner face a ring's width in, its foot on the floor and its top under the carbonator's rim.
pub const SUPPORT_RING_OUTER_RADIUS: f64 = core::CARBONATOR_COIL_ENVELOPE_RADIUS;
pub const SUPPORT_RING_INNER_RADIUS: f64 = SUPPORT_RING_OUTER_RADIUS - core::SUPPORT_RING_RADIAL_WIDTH;
pub const SUPPORT_RING_BOTTOM_Z: f64 = core::SHELL_FLOOR_Z + core::FLOOR_THICKNESS;
pub const SUPPORT_RING_TOP_Z: f64 = core::FLOOR_THICKNESS + core::CARBONATOR_SUPPORT_RING_HEIGHT;
/// The slots the pour reaches the floor under the carbonator through, and each one's width in
/// degrees.
pub const SLOT_COUNT: usize = 4;
pub const SLOT_ANGULAR_WIDTH: f64 = 30.;
/// The slots stand between the diagonals, clocked off them by this many degrees, so the two lines
/// that cross the ring under the carbonator each cross inside one: the CO2's lean in from the
/// port lane, and the carbonated water's climb out.
pub const SLOT_CLOCK: f64 = -8.;
/// How far a slot's cutter overruns each of the ring's faces.
pub const SLOT_RADIAL_MARGIN: f64 = 1.;

/// Each slot's start and end, in degrees about +Z from +X.
pub fn slot_spans() -> [[f64; 2]; SLOT_COUNT] {
    std::array::from_fn(|i| {
        let centre = 360. / SLOT_COUNT as f64 * (i as f64 + 0.5) + SLOT_CLOCK;
        [centre - SLOT_ANGULAR_WIDTH / 2., centre + SLOT_ANGULAR_WIDTH / 2.]
    })
}

// --- Reservoir B's reed cable outlet -----------------------------------------------------------

/// The five reservoir B leads leave the poured core through a flush-front dovetailed silicone
/// potting boss on the front wall, sized around the Ø5.0 mm bundle and packed with clear silicone
/// before the pour. The boss projects inward clear of the reservoir's foiled reed pad during
/// vertical drop-in, keeping the shell's outer front face flat and within its casing envelope.
pub const REED_B_OUTLET_AXIS: [f64; 2] = [-core::REED_COLUMN_AXIS_X, core::LEVEL_ROD_Y];
/// Inward boss projection past the front wall's inside face (clears reed-stick-b J1 by 0.62 mm).
pub const REED_B_BOSS_INWARD: f64 = 1.8;
/// Solid wall around the widest internal dovetail chamber and perpendicular roof thickness.
pub const REED_B_COLLAR_WALL: f64 = 2.4;
/// Straight outer and inner mouth cheeks (square 90-degree ends eliminate acute knife-edges).
pub const REED_B_OUTLET_MOUTH_CHEEK: f64 = 0.8;
pub const REED_B_OUTLET_INNER_CHEEK: f64 = 0.6;
/// Half-widths of the outer mouth, internal dovetail chamber, and inner wall throat.
pub const REED_B_OUTLET_MOUTH_HALF_W: f64 = 3.3;
pub const REED_B_OUTLET_CHAMBER_HALF_W: f64 = 4.2;
pub const REED_B_OUTLET_INNER_HALF_W: f64 = 3.6;
/// Axial run of the outer dovetail flare and inner retention pinch.
pub const REED_B_OUTLET_OUTER_FLARE: f64 = REED_B_OUTLET_CHAMBER_HALF_W - REED_B_OUTLET_MOUTH_HALF_W;
pub const REED_B_OUTLET_INNER_PINCH: f64 = REED_B_OUTLET_CHAMBER_HALF_W - REED_B_OUTLET_INNER_HALF_W;
/// 0.5:1 (63.4 deg) PET-GF roof/corbel slope and pointed gable peak (zero flat ceiling ledge).
pub const REED_B_OVERHANG_SLOPE: f64 = 2.0;
pub const REED_B_OUTLET_PEAK_Z: f64 = 221.6;
/// Vertical datums of the mouth sill, recessed chamber floor, inner sill, and 2:1 gable shoulders.
pub const REED_B_OUTLET_MOUTH_BOTTOM_Z: f64 = 211.6;
pub const REED_B_OUTLET_CHAMBER_BOTTOM_Z: f64 = 210.6;
pub const REED_B_OUTLET_INNER_BOTTOM_Z: f64 = 211.4;
pub const REED_B_OUTLET_MOUTH_SHOULDER_Z: f64 =
    REED_B_OUTLET_PEAK_Z - REED_B_OVERHANG_SLOPE * REED_B_OUTLET_MOUTH_HALF_W;
pub const REED_B_OUTLET_CHAMBER_SHOULDER_Z: f64 =
    REED_B_OUTLET_PEAK_Z - REED_B_OVERHANG_SLOPE * REED_B_OUTLET_CHAMBER_HALF_W;
pub const REED_B_OUTLET_INNER_SHOULDER_Z: f64 =
    REED_B_OUTLET_PEAK_Z - REED_B_OVERHANG_SLOPE * REED_B_OUTLET_INNER_HALF_W;
/// The cutter extends this far past the front face and the boss's inner face.
pub const REED_B_OUTLET_OVERCUT: f64 = 1.;

// --- The ports ---------------------------------------------------------------------------------

/// The round bore each evaporator copper tail passes the front wall through.
pub const COPPER_HOLE_RADIUS: f64 = 3.75;

/// A copper feed-through: the tail's name, where its axis crosses the front wall's datum, and the
/// way it points out of the shell.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct CopperStation {
    pub name: &'static str,
    pub origin: [f64; 3],
    pub outward: [f64; 3],
}

/// The evaporator's two tails, straight out through the front wall: the inlet on the port lane,
/// the outlet on the west lane.
pub fn copper_stations() -> [CopperStation; 2] {
    let outward = [-1., 0., 0.];
    [
        CopperStation {
            name: "evap-inlet",
            origin: [core::FRONT_WALL_X, core::PORT_LANE_MID_Y, core::EVAP_CROSS_Z],
            outward,
        },
        CopperStation {
            name: "evap-outlet",
            origin: [core::FRONT_WALL_X, core::WEST_LANE_MID_Y, core::EVAP_CROSS_Z],
            outward,
        },
    ]
}

/// How far below the carbonator tube's bottom end the bottom plate's lines leave: the socket
/// axis of the push-fit male elbow each bottom port carries, its reach off the plate less the
/// plate's recess into the tube.
pub const BOTTOM_PORT_DROP: f64 = 11.2;
/// The height the bottom plate's two lines leave their elbows at, the carbonated water's outlet
/// and the CO2's inlet, one either side of the plate's axis in Y.
pub const FRONT_FACE_PORT_Z: f64 =
    core::WALL_AND_FLOOR_THICKNESS + core::CARBONATOR_SUPPORT_RING_HEIGHT - BOTTOM_PORT_DROP;
/// The CO2 inlet's reach: straight in from the port lane, where the line's fall lands, to the
/// bottom plate's lane-side port. It leans, so its lane end lands under the CO2's cap conduit
/// rather than on the shell's centreline, and crosses the support ring inside one slot.
pub const CO2_INLET_XYZ: [f64; 3] = [0., core::CO2_INLET_Y, FRONT_FACE_PORT_Z];
/// The reach's lane end, where the lean starts: on the CO2's column, this far inboard of the
/// copper lane's middle, clear of the clamp screws' hosts.
pub const CO2_LANE_INBOARD: f64 = 2.5;
pub const CO2_INLET_LANE_XYZ: [f64; 3] =
    [core::CO2_LANE_X, core::PORT_LANE_MID_Y + CO2_LANE_INBOARD, FRONT_FACE_PORT_Z];

// --- Carbonator pour hold-down legs ------------------------------------------------------------

/// Four tapered legs extending from `pour-rail-left` (`y > 0`) and `pour-rail-right` (`y < 0`)
/// down onto the carbonator's recessed top plate (`TOP_PLATE_Z[1]`) to restrain the empty vessel
/// against foam uplift while clearing the elbows, PRV shroud, earth bond, fluid lines, and sensor
/// loom.
pub const CARBONATOR_HOLD_DOWN_STATIONS: [[f64; 2]; 4] = [
    [31.0, 30.0],
    [-25.0, 38.0],
    [-30.0, -36.0],
    [12.0, -45.0],
];
/// Post radius where the tapered leg joins the full-depth rail arm at the shell rim (`wall`).
pub const CARBONATOR_HOLD_DOWN_TOP_RADIUS: f64 = 5.5;
/// Post radius at the carbonator top-plate contact face (`2.7°` draft for upward pull-out).
pub const CARBONATOR_HOLD_DOWN_TIP_RADIUS: f64 = 3.25;

/// The shell prints in black glass-filled PETG.
pub fn colour() -> catalog::Colour {
    catalog::petgf_black()
}
