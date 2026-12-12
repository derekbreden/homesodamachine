//! Master canonical dimensions, datums, and material colors for Home Soda Machine Companion.
//! Single source of truth matching `companion/ARCHITECTURE.md` (§0–§2) and `DESIGN_DECISIONS.md` (DD-01–DD-06).
//! All linear dimensions in mm, angles in degrees.

#![allow(dead_code)]

use std::f64::consts::PI;

// =============================================================================
// 1. MASTER ENVELOPE & EXTERIOR FLUTING
// =============================================================================
pub const BODY_W: f64 = 180.0;          // X ∈ [-90.0, +90.0]
pub const BODY_D: f64 = 236.0;          // Y ∈ [0.0, +236.0]
pub const BODY_X_HALF: f64 = BODY_W * 0.5;
pub const BODY_Y_FRONT: f64 = 0.0;
pub const BODY_Y_REAR: f64 = BODY_D;
pub const BODY_Y_CENTER: f64 = BODY_D * 0.5;

pub const FOOT_H: f64 = 5.0;            // Cast 40A silicone feet Z = 0..5
pub const BODY_Z_BOT: f64 = FOOT_H;     // Z = 5.0
pub const BODY_Z_TOP: f64 = 260.0;      // Roof surface Z = 260.0
pub const Z_SEAM: f64 = 136.0;          // Horizontal lower/upper split

pub const CORNER_ROUND: f64 = 12.0;     // Smooth vertical corner columns R12.0
pub const SHOW_EDGE_R: f64 = 6.0;       // Top roof edge round R6.0
pub const WALL_OUTER: f64 = 9.0;        // Nominal outer shell wall thickness
pub const WALL_BAY_OUTER: f64 = 10.5;   // Wall backing outside bottle bays

// Vertical fluting — 164 continuous flutes @ 4.9476 mm pitch
pub const FLUTE_COUNT: usize = 164;
pub const PLAN_PERIMETER: f64 =
    2.0 * (BODY_W - 2.0 * CORNER_ROUND)
    + 2.0 * (BODY_D - 2.0 * CORNER_ROUND)
    + 2.0 * PI * CORNER_ROUND; // 811.398223686...
pub const FLUTE_PITCH: f64 = PLAN_PERIMETER / (FLUTE_COUNT as f64); // 4.947550... mm
pub const FLUTE_WIDTH: f64 = 4.00;
pub const FLUTE_DEPTH: f64 = 1.20;
pub const FLUTE_RUNOUT_Z: f64 = 5.00;   // Smooth 14° print-safe ramp matching ARCHITECTURE.md §1.3 (5.0 * tan(14°) = 1.247 > 1.20)
pub const FLUTE_RUNOUT_DEG: f64 = 14.0;

// Horizontal smooth seam band (16 mm tall centered on Z_SEAM = 136.0)
pub const SEAM_BAND_H: f64 = 16.0;
pub const SEAM_BAND_Z0: f64 = Z_SEAM - SEAM_BAND_H * 0.5; // 128.0
pub const SEAM_BAND_Z1: f64 = Z_SEAM + SEAM_BAND_H * 0.5; // 144.0
pub const DRIP_SKIRT_DROP: f64 = 6.0;   // 6.0 mm downward overlap over companion-lower's Z = 136..141.8 rabbet tongue
pub const DRIP_SKIRT_THICK: f64 = 3.0;
pub const CAPILLARY_BREAK: f64 = 0.80;  // Radial air gap between upper drip skirt & lower rabbet
pub const SEAM_Z_CLEAR: f64 = 0.20;     // Recessed internally on rabbet shelf (zero exterior daylight sliver!)

// Bottom plinth & top crown smooth bands
pub const PLINTH_SMOOTH_Z1: f64 = 11.0;
pub const ROOF_SMOOTH_Z0: f64 = 252.0;
pub const ROOF_SLAB_THICK: f64 = 6.5;   // Z = 253.5..260 solid roof slab (stiff, lower CG_Z)

// =============================================================================
// 2. STEEL BASE BALLAST & FEET
// =============================================================================
pub const BALLAST_W: f64 = 162.0;       // X ∈ [-81, +81]
pub const BALLAST_D: f64 = 212.0;       // Y ∈ [16.5, 228.5] (clears front hinge well Y <= 13.5 by 3.0 mm!)
pub const BALLAST_Y_CENTER: f64 = 122.5;
pub const BALLAST_T: f64 = 4.76;        // 3/16" SendCutSend A36 steel (~1.28 kg, CNC 90° countersunk M5 FHCS)
pub const BALLAST_R: f64 = 8.0;
pub const BALLAST_Z0: f64 = FOOT_H;     // 5.0
pub const BALLAST_Z1: f64 = BALLAST_Z0 + BALLAST_T; // 9.76
pub const BALLAST_POCKET_CLEAR_XY: f64 = 0.25;
pub const BALLAST_POCKET_Z1: f64 = 9.90;
pub const FLOOR_TOP_Z: f64 = 13.0;      // Internal chassis floor Z = 9.90..13.0 (3.1 mm solid PET-GF)

// 5× M5×12 FHCS ballast mounts seated strictly under solid walls & well clear (≥23 mm) of all 4 silicone feet!
pub const BALLAST_MOUNT_PTS: [(f64, f64); 5] = [
    (0.0, 26.0),
    (-68.0, 90.5),
    (68.0, 90.5),
    (-54.0, 208.0),
    (54.0, 208.0),
];
pub const BODY_FOOT_DIA: f64 = 16.0;
pub const BODY_FOOT_PTS: [(f64, f64); 4] = [
    (-74.0, 20.0),
    (74.0, 20.0),
    (-74.0, 220.0),
    (74.0, 220.0),
];

// 4× vertical M5×100 corner-stack bosses
pub const CORNER_STACK_PTS: [(f64, f64); 4] = [
    (-82.5, 15.0),
    (82.5, 15.0),
    (-81.5, 224.0),
    (81.5, 224.0),
];

// =============================================================================
// 3. UPRIGHT 25° TILT-OUT BOTTLE BAYS, DOORS & DOCK HEAD
// =============================================================================
pub const BAY_X_OFFSET: f64 = 42.0;     // Bay A = -42.0, Bay B = +42.0
pub const BAY_Y_CENTER: f64 = 49.0;     // Clears stepped light-tight front sill across full 0°..25° tilt for Gen-1 & Gen-2!
pub const BAY_BORE_DIA: f64 = 75.0;     // Clear Ø75.0 mm bore for Gen-1 (69.9) & Gen-2 (64.8)
pub const BOTTLE_BASE_Z: f64 = 16.0;    // Resting on 2.0 mm silicone coaster above Z=14
pub const BOTTLE_FULL_Z: f64 = 180.0;   // Full 440 mL concentrate meniscus

// Front bay doorway opening in companion-lower & companion-upper
pub const BAY_OPEN_X_INNER: f64 = 5.5;  // 11.0 mm center mullion X ∈ [-5.5, +5.5]
pub const BAY_OPEN_X_OUTER: f64 = 78.5; // 73.0 mm doorway width per bay
pub const BAY_OPEN_Z_BOT: f64 = 42.0;   // Above 35 mm tray + continuous 0°..25° door sweep clearance
pub const BAY_OPEN_Z_TOP: f64 = 222.5;  // Clears tilted 25° dock-head & Stage-2 raised slide rail cleanly!

// Bay door front panel (with 0.4 mm side reveal, light-tight stepped labyrinth at sill)
pub const DOOR_X_INNER: f64 = 5.9;
pub const DOOR_X_OUTER: f64 = 78.1;
pub const DOOR_Z_BOT: f64 = 41.4;       // Front lip overlaps Z=41.7 inner sill ridge (0 UV leak!) & clears 35 mm tray at 25°!
pub const DOOR_Z_TOP: f64 = 220.8;
pub const DOOR_THICK: f64 = 7.5;        // Y = 0.0..7.5 (6.3 mm solid behind flute valleys)

// Bottom hinge pivot & 25° swap kinematics
pub const HINGE_PIV_Y: f64 = 8.0;
pub const HINGE_PIV_Z: f64 = 14.0;
pub const HINGE_PIN_DIA: f64 = 4.0;
pub const TILT_ANGLE_DEG: f64 = 25.0;
pub const DOCK_RAISE_STROKE: f64 = 190.0; // 2-stage captive telescoping rail (42 mm lower + 30 mm upper engagement)
pub const DOCK_SWING_CLEAR_DEG: f64 = 105.0; // Outward park pivot at top of stroke clearing BOTH Gen-1 & Gen-2 extraction!

// Bulkhead separating bottle bays (Y ≤ 90) from Kamoer pumps (Y ≥ 95)
pub const BULKHEAD_Y0: f64 = 90.0;
pub const BULKHEAD_Y1: f64 = 95.0;

// Bottle dimensions (440 mL SodaStream retail)
pub const GEN1_DIA: f64 = 69.9;
pub const GEN1_H_UNCAPPED: f64 = 168.0; // Z = 16..184 (193 capped)
pub const GEN1_NECK_DIA: f64 = 32.0;
pub const GEN2_DIA: f64 = 64.8;
pub const GEN2_H_UNCAPPED: f64 = 184.0; // Z = 16..200 (197.6 capped — true un-shrunk height!)
pub const GEN2_NECK_DIA: f64 = 30.0;

// Dock head & dip tube (2-piece sliding carriage + rotating quarter-turn bayonet collar)
pub const DOCK_SEAT_Z: f64 = 200.5;     // Clears real 184.0 mm Gen-2 bottle rim (Z = 200.0) cleanly!
pub const DOCK_TOP_Z: f64 = 213.5;      // Flat top for print-on-bed carriage; side-exit whip fitting above rotating collar
pub const DIP_TUBE_OD: f64 = 4.0;
pub const DIP_TUBE_ID: f64 = 2.5;
pub const DIP_TUBE_LEN: f64 = 178.0;    // Z = 22..200 (clears rPET punt + lifts to Z_local = 212 = +12 mm above Gen-2 rim!)
pub const DIP_TUBE_OFFSET_X: f64 = 6.0; // Clears rPET base punt

// =============================================================================
// 4. INTERNAL PUMPS, COMPUTE CHIMNEY, MAINBOARD & FRONT BROW
// =============================================================================
pub const PUMP_X_OFFSET: f64 = 41.0;
pub const PUMP_Y_CENTER: f64 = 128.0;   // Outlets (+Y) end at 160.0; front clears Y=95 bulkhead
pub const PUMP_FLANGE_TOP_Z: f64 = 65.5;// Head bottom 16.65 (+2.65 clear floor); spade tips 134.0
pub const PUMP_GASKET_T: f64 = 1.5;
pub const PUMP_LEDGE_Z: f64 = PUMP_FLANGE_TOP_Z - 8.0 - PUMP_GASKET_T; // 56.0

// Rear DC power pocket (Same Sky PJ-063AH)
pub const DC_POCKET_W: f64 = 44.0;
pub const DC_POCKET_Z0: f64 = 18.0;
pub const DC_POCKET_Z1: f64 = 52.0;
pub const DC_POCKET_DEPTH: f64 = 28.0;  // Y = 208..236
pub const DC_JACK_Z: f64 = 35.0;

// Custom companion-mainboard (85×65 mm, dry lower rear vault)
pub const MAINBOARD_W: f64 = 85.0;
pub const MAINBOARD_H: f64 = 65.0;
pub const MAINBOARD_T: f64 = 1.6;
pub const MAINBOARD_Y: f64 = 184.0;
pub const MAINBOARD_Z_CENTER: f64 = 98.5; // Z = 66.0..131.0

// Upper-rear pierced-flute convective chimney (CM4102000 + CM4-IO-BASE-A + heatsink)
pub const CM4_BASE_W: f64 = 85.0;
pub const CM4_BASE_H: f64 = 56.0;
pub const CM4_BASE_T: f64 = 1.6;
pub const CM4_BASE_Y: f64 = 180.0;
pub const CM4_BASE_Z_CENTER: f64 = 208.0; // Z = 180..236
pub const HEATSINK_SIZE: f64 = 40.0;
pub const HEATSINK_DEPTH: f64 = 12.0;

// Pierced-flute exhaust louvers on companion-upper rear wall
pub const LOUVER_SLOT_W: f64 = 3.1;
pub const LOUVER_SIDE_Z0: f64 = 195.0;
pub const LOUVER_SIDE_Z1: f64 = 248.0;
pub const LOUVER_TOP_Z0: f64 = 240.5;
pub const LOUVER_TOP_Z1: f64 = 249.5;

// Rear First Edition Nameplate (80.0 × 90.91 × 3.36 mm on companion-upper)
pub const NAMEPLATE_W: f64 = 80.0;
pub const NAMEPLATE_H: f64 = 90.91;
pub const NAMEPLATE_T: f64 = 3.36;
pub const NAMEPLATE_R: f64 = 5.0;
pub const NAMEPLATE_Z_CENTER: f64 = 191.5; // Z = 146.05..236.95 (100% inside companion-upper!)
pub const NAMEPLATE_RECESS_DEPTH: f64 = 2.80; // Stands 0.56 mm proud + 0.48 mm white inlay
pub const NAMEPLATE_SCREW_INSET: f64 = 11.0;

// Front Brow (Z = 223.2..254.5, pitched 15° upward; 0.7 mm clean eyebrow above BAY_OPEN_Z_TOP; display at X = -35 clear of 0° snout!)
pub const BROW_Z0: f64 = 223.2;
pub const BROW_Z1: f64 = 254.5;
pub const BROW_PITCH_DEG: f64 = 15.0;
pub const BROW_CENTER_Z: f64 = 239.2;
pub const DISPLAY_X: f64 = -35.0;       // Clear of X = 0 gooseneck snout across all standing & level sightlines (M-05)
pub const DISPLAY_W: f64 = 44.5;        // Waveshare 1.47" mounted landscape
pub const DISPLAY_H: f64 = 24.5;
pub const DISPLAY_D: f64 = 10.35;
pub const ON_LED_X: f64 = -68.0;
pub const ON_LED_BORE_DIA: f64 = 1.5;
pub const AMBER_LED_X: f64 = 32.0;      // Kingbright WP7113SYC 5 mm amber Privacy Activity LED (clear of LCD & button)
pub const AMBER_LED_BORE_DIA: f64 = 5.1;
pub const BUTTON_X: f64 = 56.0;
pub const BUTTON_BORE_DIA: f64 = 12.2;  // E-Switch PV5S64011 IP65 (12.0 mm panel cutout + 0.2 mm PET-GF15 clearance)

// =============================================================================
// 5. ROOF SWIVEL GOOSENECK & OPTICALLY BAFFLED DUAL-CAMERA HOOD
// =============================================================================
pub const TURRET_X: f64 = 0.0;
pub const TURRET_Y: f64 = 86.0;
pub const TURRET_Z: f64 = BODY_Z_TOP;   // 260.0
pub const TURRET_JOURNAL_DIA: f64 = 36.0;
pub const TURRET_YAW_LIMIT_DEG: f64 = 110.0;

pub const BOOM_OD: f64 = 27.0;          // Exact Touch-Flo Ø27.0 mm aesthetic
pub const BOOM_CL_Z: f64 = 280.0;       // Crown Z = 280.0 + 13.5 = 293.5 mm!
pub const BOOM_CROWN_Z: f64 = BOOM_CL_Z + BOOM_OD * 0.5; // 293.5
pub const BOOM_REACH_MIN: f64 = 150.0;
pub const BOOM_REACH_NOM: f64 = 200.0;  // Standalone countertop reach
pub const BOOM_REACH_MAX: f64 = 230.0;

pub const NOZZLE_TIP_Z: f64 = 216.0;    // +36 mm anti-siphon over Z=180; 181 mm clear over 35 mm tray
pub const NOZZLE_SNOUT_W: f64 = 12.0;
pub const NOZZLE_SNOUT_D: f64 = 14.0;
pub const NOZZLE_EXIT_TILT_DEG: f64 = 8.0;

// Dual Pi Camera Module 3 Wide (SC1224, IMX708, 25×24×12.4 mm)
pub const CAM_PCB_W: f64 = 25.0;
pub const CAM_PCB_H: f64 = 24.0;
pub const CAM_DEPTH: f64 = 12.4;

pub const CAM1_AFT_OF_TIP: f64 = 18.0;  // Overhead canopy: 18 mm aft of nozzle
pub const CAM1_PUPIL_Z: f64 = 272.0;
pub const CAM1_PITCH_FWD_DEG: f64 = 14.0;
pub const CAM1_BAFFLE_MIN_DOWN_DEG: f64 = 30.0;

pub const CAM2_AFT_OF_TIP: f64 = 72.0;  // Oblique air-gap pod: 72 mm aft of nozzle
pub const CAM2_PUPIL_Z: f64 = 267.4;    // Keeps all rotating baffle & shutter geometry strictly Z >= 261.2 (+1.2 mm over roof!)
pub const CAM2_PITCH_FWD_DEG: f64 = 38.0;
pub const CAM2_BAFFLE_MIN_DOWN_DEG: f64 = 25.0;
pub const OPTICS_RING_AFT_OF_TIP: f64 = 52.5; // VL53L5CX + VEML7700 + mic + LEDs clear of open shutter blade!
pub const POD_BOTTOM_Z: f64 = 261.2;    // Strict lower envelope for all rotating gooseneck/shutter geometry (+1.2 mm > Z=260 roof)

// =============================================================================
// 6. DETACHABLE 35.0 mm MAGNETIC SCALE DRIP TRAY & POGO INTERFACE
// =============================================================================
pub const TRAY_W: f64 = 180.0;          // X ∈ [-90, +90]
pub const TRAY_D: f64 = 172.0;          // Y ∈ [-172.0, 0.0]
pub const TRAY_GAP_Y: f64 = 0.20;       // Clean mating gap to base Y = 0.0
pub const TRAY_Y_FRONT: f64 = -TRAY_D;  // -172.0
pub const TRAY_Y_REAR: f64 = -TRAY_GAP_Y; // -0.20
pub const TRAY_Z_TOP: f64 = 35.0;

// Vertical millimeter stack (DD-06)
pub const TRAY_BASE_Z0: f64 = 5.0;
pub const TRAY_BASE_Z1: f64 = 9.0;      // 4.0 mm PET-GF15 base floor
pub const TRAY_FIXED_PAD_Z1: f64 = 10.5;// 1.5 mm load-cell fixed boss
pub const LOADCELL_Z0: f64 = 10.5;
pub const LOADCELL_Z1: f64 = 23.2;      // 12.7 mm TAL220B
pub const LOADCELL_LEN: f64 = 80.0;     // Y = -124.0 .. -44.0
pub const LOADCELL_W: f64 = 12.7;
pub const LOADCELL_Y_REAR: f64 = -44.0;
pub const LOADCELL_Y_FRONT: f64 = -124.0;
pub const TRAY_UPPER_BOSS_Z1: f64 = 24.7; // 1.5 mm upper boss
pub const TRAY_FRAME_Z1: f64 = 27.7;    // 3.0 mm floating weighing frame
pub const TRAY_BASIN_Z1: f64 = 33.5;    // Silicone basin grate shelf
pub const TRAY_GRATE_T: f64 = 1.5;      // 1.5 mm 316L SS grate Z = 33.5..35.0
pub const TRAY_EAVE_OVERHANG: f64 = 3.0;// Overhanging mushroom-cap perimeter eave

pub const TRAY_FOOT_PTS: [(f64, f64); 4] = [
    (-72.0, -18.0),
    (72.0, -18.0),
    (-72.0, -154.0),
    (72.0, -154.0),
];

// Magnetic pogo interface (YYFKGCP 4P, flush female recessed on base under 4 mm drip brow)
pub const POGO_Z: f64 = 16.0;
pub const POGO_FEMALE_FACE_Y: f64 = 4.0; // Flush pads recessed 4.0 mm under flush Y=0 drip brow
pub const POGO_MALE_FACE_Y: f64 = 3.60;  // 0.40 mm mating gap → 0.60 mm pin compression!
pub const POGO_MAGNET_X: f64 = 58.0;
pub const POGO_CONE_X: f64 = 70.0;

// =============================================================================
// 7. SINK-SIDE TOUCH-FLO ALIGNMENT & VESSELS
// =============================================================================
pub const FAUCET_COUNTER_Z_SHIFT: f64 = 8.0; // Shifts Touch-Flo counter from Z=-8 to Z=0
pub const SINKSIDE_COMP_X: f64 = 200.0;      // Standard 105 mm sink wing (right of Touch-Flo)
pub const SINKSIDE_COMP_Y_REAR: f64 = 57.0;  // 5 mm clear of backsplash at Y_tf = +62
pub const SINKSIDE_COMP_Y_FRONT: f64 = SINKSIDE_COMP_Y_REAR - BODY_D; // -179.0
pub const SINKSIDE_TARGET_X: f64 = 22.0;
pub const SINKSIDE_TARGET_Y: f64 = -162.0;
// Exact turret-to-target vector: (-178.0, -69.0) -> L = 190.9057 mm, yaw = -68.810°
pub const SINKSIDE_BOOM_REACH: f64 = 190.9057359;
pub const SINKSIDE_YAW_DEG: f64 = -68.81014;

pub const YETI_H: f64 = 174.0;
pub const YETI_TOP_DIA: f64 = 88.0;
pub const YETI_BOT_DIA: f64 = 70.0;
pub const PINT_H: f64 = 140.0;
pub const PINT_TOP_DIA: f64 = 84.0;
pub const PINT_BOT_DIA: f64 = 62.0;

// =============================================================================
// 8. LINEAR RGB MATERIAL COLORS (for .step.mesh & .glb)
// =============================================================================
pub fn srgb_to_linear(r: f64, g: f64, b: f64) -> [f64; 3] {
    let conv = |c: f64| {
        if c <= 0.04045 { c / 12.92 } else { ((c + 0.055) / 1.055).powf(2.4) }
    };
    [conv(r), conv(g), conv(b)]
}

pub fn hex_linear(hex: u32) -> [f64; 3] {
    let r = ((hex >> 16) & 0xFF) as f64 / 255.0;
    let g = ((hex >> 8) & 0xFF) as f64 / 255.0;
    let b = (hex & 0xFF) as f64 / 255.0;
    srgb_to_linear(r, g, b)
}

pub fn col_petgf_black() -> [f64; 3] { srgb_to_linear(0.20, 0.20, 0.21) }
pub fn col_petg_black() -> [f64; 3] { srgb_to_linear(38.0 / 255.0, 38.0 / 255.0, 41.0 / 255.0) }
pub fn col_white_ink() -> [f64; 3] { srgb_to_linear(222.0 / 255.0, 222.0 / 255.0, 219.0 / 255.0) }
pub fn col_silicone_dark() -> [f64; 3] { srgb_to_linear(0.11, 0.11, 0.12) }
pub fn col_silicone_clear() -> [f64; 3] { srgb_to_linear(0.84, 0.86, 0.87) }
pub fn col_ptfe_white() -> [f64; 3] { srgb_to_linear(0.93, 0.93, 0.92) }
pub fn col_stainless_316l() -> [f64; 3] { srgb_to_linear(0.72, 0.73, 0.76) }
pub fn col_steel_a36() -> [f64; 3] { srgb_to_linear(0.28, 0.30, 0.33) }
pub fn col_aluminum() -> [f64; 3] { srgb_to_linear(0.78, 0.80, 0.83) }
pub fn col_brand_cobalt() -> [f64; 3] { hex_linear(0x1749D1) }
pub fn col_brand_navy() -> [f64; 3] { hex_linear(0x10319C) }
pub fn col_brand_orange() -> [f64; 3] { hex_linear(0xFF9152) }
pub fn col_brand_ice() -> [f64; 3] { hex_linear(0xDCE6FF) }
pub fn col_pcb_green() -> [f64; 3] { srgb_to_linear(0.08, 0.34, 0.17) }
pub fn col_pcb_black() -> [f64; 3] { srgb_to_linear(0.09, 0.10, 0.12) }
pub fn col_glass_dark() -> [f64; 3] { srgb_to_linear(0.07, 0.08, 0.11) }
pub fn col_glass_clear() -> [f64; 3] { srgb_to_linear(0.76, 0.86, 0.91) }
pub fn col_bottle_mtn_dew() -> [f64; 3] { srgb_to_linear(0.16, 0.62, 0.22) }
pub fn col_bottle_cola() -> [f64; 3] { srgb_to_linear(0.14, 0.26, 0.56) }
pub fn col_water_jet() -> [f64; 3] { srgb_to_linear(0.45, 0.82, 0.98) }
pub fn col_flavor_jet() -> [f64; 3] { srgb_to_linear(0.86, 0.52, 0.12) }
pub fn col_gold() -> [f64; 3] { srgb_to_linear(0.86, 0.70, 0.28) }
pub fn col_led_blue() -> [f64; 3] { srgb_to_linear(0.12, 0.48, 1.00) }
pub fn col_led_amber() -> [f64; 3] { hex_linear(0xF0A83C) }
