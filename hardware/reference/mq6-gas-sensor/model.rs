//! Received ACEIRMC / Flying-Fish MQ-6 gas sensor module (HSM-0039, B0978JSCZ8).
//!
//! Dimensions are calibrated from Canon R50 V video C044 (2026-12-02) orthographic stills
//! against the 7.62 mm 4-pin header pitch (24.74 px/mm) and the adjacent printed 22.00 mm
//! cradle gap (24.70 px/mm).
//!
//! Local frame (before `machine_layout.rs` `sensor_turn = rot_x(-90 deg) then rot_z(+90 deg)`):
//! - `+X` -> World `+Y` (aft, non-header end); `-X` -> World `-Y` (fore, header exit)
//! - `+Y` -> World `-Z` (down, VCC / 3362P pot side); `-Y` -> World `+Z` (up, AO / LM393 side)
//! - `+Z` -> World `-X` (west, sensor mesh facing vent); `-Z` -> World `+X` (east, back components)
use anyhow::Result;
use hsm_kernel::{Solid, V3, v3};
use hsm_sandbox::{material, out, show};

const PCB_X: f64 = 32.0;
const PCB_Y: f64 = 20.0;
const PCB_T: f64 = 1.6;
const HOLE_D: f64 = 3.0;
const HOLE_INSET: f64 = 2.5;

// Back-side (-Z) 6 unclipped steel sensor pins protrude 6.1 mm from the PCB back face (Z=0..6.1).
const BACK_PIN_LEN: f64 = 6.1;
const BACK_PIN_D: f64 = 1.0;
const BACK_PIN_CIRCLE_R: f64 = 4.75;

// Sensor can sits offset toward the non-header (+X) end: 12.8 mm from +X edge, 19.2 mm from -X edge.
const CAN_X: f64 = 3.2;
const CAN_D: f64 = 19.0;
const CAN_H: f64 = 14.0;
const CAN_BASE_HEIGHT_FRACTION: f64 = 0.32;
const CAN_SHOULDER_HEIGHT_FRACTION: f64 = 0.10;
const CAN_SHOULDER_DIAMETER_FRACTION: f64 = 0.89;
const CAP_BOTTOM_DIAMETER_FRACTION: f64 = 0.84;
const CAP_TOP_DIAMETER_FRACTION: f64 = 0.66;

// Right-angle 4-pin 2.54 mm male header (AO, DO, GND, VCC from -Y to +Y), centered at Y=-0.66 mm
// so VCC clears the (-X, +Y) corner mounting hole. Pins bend 90 deg at 4.5 mm off the PCB back
// (Z=1.6) and extend 6.0 mm straight past the -X PCB edge to X=-22.0; solder tails protrude 1.6 mm
// on the sensor (+Z) side at X=-14.7.
const PIN_SQ: f64 = 0.64;
const PIN_PITCH: f64 = 2.54;
const PIN_ROW_CENTER_Y: f64 = -0.66;
const HEADER_PIN_X: f64 = -PCB_X / 2.0 + 1.3;
const HEADER_PIN_TIP_X: f64 = -PCB_X / 2.0 - 6.0;
const HEADER_PIN_BEND_Z: f64 = BACK_PIN_LEN - 4.5;
const HEADER_TAIL_PROTRUSION: f64 = 1.6;
const SHROUD_X0: f64 = -PCB_X / 2.0;
const SHROUD_X1: f64 = -PCB_X / 2.0 + 2.54;
const SHROUD_Z0: f64 = BACK_PIN_LEN - 3.4;

// Blue 3362P trimmer potentiometer (6.8 x 6.8 x 5.9 mm tall) on back (-Z) beside VCC (+Y).
const POT_X0: f64 = -PCB_X / 2.0 + 4.5;
const POT_X1: f64 = POT_X0 + 6.8;
const POT_Y0: f64 = 2.0;
const POT_Y1: f64 = POT_Y0 + 6.8;
const POT_H: f64 = 5.9;

// LM393 SOIC-8 comparator (5.0 x 6.0 x 1.8 mm tall) on back (-Z) beside AO (-Y).
const IC_X0: f64 = -PCB_X / 2.0 + 5.5;
const IC_X1: f64 = IC_X0 + 5.0;
const IC_Y0: f64 = -7.5;
const IC_Y1: f64 = -1.5;
const IC_H: f64 = 1.8;

fn main() -> Result<()> {
    let dir = out()?;
    let pcb_z0 = BACK_PIN_LEN;
    let pcb_z1 = pcb_z0 + PCB_T;

    let mut pcb = Solid::cuboid(
        v3(-PCB_X / 2.0, -PCB_Y / 2.0, pcb_z0),
        v3(PCB_X / 2.0, PCB_Y / 2.0, pcb_z1),
    );
    for sx in [-1.0, 1.0] {
        for sy in [-1.0, 1.0] {
            let hx = sx * (PCB_X / 2.0 - HOLE_INSET);
            let hy = sy * (PCB_Y / 2.0 - HOLE_INSET);
            pcb = pcb.cut(&Solid::cylinder(
                v3(hx, hy, pcb_z0 - 0.5),
                V3::Z,
                HOLE_D / 2.0,
                PCB_T + 1.0,
            )?)?;
        }
    }

    let radius = CAN_D / 2.0;
    let base_height = CAN_H * CAN_BASE_HEIGHT_FRACTION;
    let shoulder_height = CAN_H * CAN_SHOULDER_HEIGHT_FRACTION;
    let cap_z = pcb_z1 + base_height + shoulder_height;
    let base = Solid::cylinder(v3(CAN_X, 0.0, pcb_z1), V3::Z, radius, base_height)?
        .union(&Solid::cone(
            v3(CAN_X, 0.0, pcb_z1 + base_height),
            V3::Z,
            radius * CAN_SHOULDER_DIAMETER_FRACTION,
            radius * CAP_BOTTOM_DIAMETER_FRACTION,
            shoulder_height,
        )?)?;
    let cap = Solid::cone(
        v3(CAN_X, 0.0, cap_z),
        V3::Z,
        radius * CAP_BOTTOM_DIAMETER_FRACTION,
        radius * CAP_TOP_DIAMETER_FRACTION,
        pcb_z1 + CAN_H - cap_z,
    )?;

    // Metal pins: 4 right-angle header pins (including +Z solder tails) + 6 back sensor pins.
    let mut metal_pins: Vec<Solid> = Vec::with_capacity(14);
    for index in 0..4 {
        let y = PIN_ROW_CENTER_Y + (index as f64 - 1.5) * PIN_PITCH;
        let v_leg = Solid::cuboid(
            v3(HEADER_PIN_X - PIN_SQ / 2.0, y - PIN_SQ / 2.0, HEADER_PIN_BEND_Z - PIN_SQ / 2.0),
            v3(HEADER_PIN_X + PIN_SQ / 2.0, y + PIN_SQ / 2.0, pcb_z1 + HEADER_TAIL_PROTRUSION),
        );
        let h_leg = Solid::cuboid(
            v3(HEADER_PIN_TIP_X, y - PIN_SQ / 2.0, HEADER_PIN_BEND_Z - PIN_SQ / 2.0),
            v3(HEADER_PIN_X + PIN_SQ / 2.0, y + PIN_SQ / 2.0, HEADER_PIN_BEND_Z + PIN_SQ / 2.0),
        );
        metal_pins.push(v_leg.union(&h_leg)?);
    }
    for deg in [30.0_f64, 90.0, 150.0, -30.0, -90.0, -150.0] {
        let rad = deg.to_radians();
        let px = CAN_X + BACK_PIN_CIRCLE_R * rad.cos();
        let py = BACK_PIN_CIRCLE_R * rad.sin();
        metal_pins.push(Solid::cylinder(v3(px, py, 0.0), V3::Z, BACK_PIN_D / 2.0, pcb_z0)?);
    }
    let pins = Solid::compose(&metal_pins);

    // Dark polymer parts on back face: right-angle header shroud + LM393 comparator body.
    let shroud = Solid::cuboid(
        v3(SHROUD_X0, PIN_ROW_CENTER_Y - 2.0 * PIN_PITCH, SHROUD_Z0),
        v3(SHROUD_X1, PIN_ROW_CENTER_Y + 2.0 * PIN_PITCH, pcb_z0),
    );
    let ic = Solid::cuboid(
        v3(IC_X0, IC_Y0, pcb_z0 - IC_H),
        v3(IC_X1, IC_Y1, pcb_z0),
    );
    let dark_parts = Solid::compose(&[shroud, ic]);

    // Blue 3362P trimmer potentiometer on back face.
    let pot = Solid::cuboid(
        v3(POT_X0, POT_Y0, pcb_z0 - POT_H),
        v3(POT_X1, POT_Y1, pcb_z0),
    );

    let mesh_color = material("M_STAINLESS")?.map(|channel| channel * 0.55);
    let dark_color = [0.03, 0.03, 0.035];
    let pot_blue = [0.06, 0.28, 0.72];
    show(&dir, "mq6-gas-sensor", &[
        ("mq6-gas-sensor", material("C_MQ6")?, &pcb),
        ("sensor-base", material("M_STAINLESS")?, &base),
        ("sensor-cap", mesh_color, &cap),
        ("header-pins", material("M_ZINC_PLATED_STEEL")?, &pins),
        ("header-shroud", dark_color, &dark_parts),
        ("trimmer-pot", pot_blue, &pot),
    ])
}
