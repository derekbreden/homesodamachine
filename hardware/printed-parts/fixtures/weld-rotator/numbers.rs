//! The cap-weld tube rotator's numbers, in millimetres and degrees. The PET-GF fixture stands the
//! carbonator's stainless tube upright in a nest on a ball-race turntable and turns it under the
//! hand-held laser-weld head. A stepper on a sliding carriage drives the turntable's printed
//! pulley through a bought HTD-5M belt, and a copper shoe in a spring-loaded guided brush
//! carriage carries the welder's continuity path to the tube.
//!
//! World frame: Z is the rotary axis, up through the tube; X points from the tube's axis toward
//! the motor; Z = 0 is the base's bottom face. The feet, the nest and the clamp pads are cut in
//! frames of their own and placed in this one.
use hsm_catalog::fits;
#[path = "../../../fasteners.rs"]
pub mod fasteners;

const INCH: f64 = 25.4;

/// The closure bench sheet's recipe settings; the operator controls the lap and overlap.
pub mod recipe {
    /// The endcap's outer face below the tube rim.
    pub const ENDCAP_RECESS: f64 = 0.25 * super::INCH;
    /// The starting bead travel, in millimetres per second.
    pub const TRAVEL_NOMINAL: f64 = 8.;
    /// The bead's travel beyond its starting tack, in degrees.
    pub const OVERLAP_DEGREES: f64 = 20.;
}

/// The clear passage down through the nest, the turntable, the spool and the base, for the purge
/// hose to the welded end's lower port.
pub const SERVICE_BORE_D: f64 = 90.;

/// The stainless tube the rotator turns, as bought.
pub mod tube {
    use super::INCH;

    /// The tube's outside.
    pub const OD: f64 = 5. * INCH;
    /// The tube's wall.
    pub const WALL: f64 = 0.065 * INCH;
    /// The tube's bore.
    pub const ID: f64 = OD - 2. * WALL;
    /// The tube's length.
    pub const LENGTH: f64 = 6. * INCH;
}

/// The bought HTD-5M belt, and the two pulleys it runs on: the turntable's printed one and the
/// bought one on the motor's shaft.
pub mod belt {
    use std::f64::consts::PI;

    /// The tooth pitch along the pitch line.
    pub const PITCH: f64 = 5.;
    /// The closed belt's length along its pitch line.
    pub const PITCH_LENGTH: f64 = 550.;
    /// The belt's width.
    pub const WIDTH: f64 = 15.;
    /// How far the pitch line runs outside a pulley's tip circle.
    pub const PITCH_LINE_OFFSET: f64 = 0.5715;
    /// How far each tooth stands in from the land that rides the tip circle.
    pub const TOOTH_HEIGHT: f64 = 2.06;
    /// The belt's thickness, from its teeth's tips to its back.
    pub const THICKNESS: f64 = 3.81;
    /// The teeth of the turntable's printed pulley.
    pub const TABLE_TEETH: u32 = 90;
    /// The teeth of the bought pulley on the motor's shaft.
    pub const MOTOR_TEETH: u32 = 20;
    /// The teeth's tips, in from the pitch line.
    pub const INNER: f64 = TOOTH_HEIGHT + PITCH_LINE_OFFSET;
    /// The belt's back, out from the pitch line.
    pub const OUTER: f64 = THICKNESS - TOOTH_HEIGHT - PITCH_LINE_OFFSET;

    /// A pulley's pitch diameter, from its teeth.
    pub const fn pitch_diameter(teeth: u32) -> f64 {
        teeth as f64 * PITCH / PI
    }

    /// The turntable pulley's pitch radius.
    pub const TABLE_PITCH_R: f64 = pitch_diameter(TABLE_TEETH) / 2.;
    /// The motor pulley's pitch radius.
    pub const MOTOR_PITCH_R: f64 = pitch_diameter(MOTOR_TEETH) / 2.;

    /// The shafts' centre distance the belt's length sets: the larger root of the open-belt
    /// length equation.
    pub fn center_distance() -> f64 {
        let (large, small) = (pitch_diameter(TABLE_TEETH), pitch_diameter(MOTOR_TEETH));
        let b = PI * (large + small) / 2. - PITCH_LENGTH;
        let d = large - small;
        let c = d * d / 4.;
        (-b + (b * b - 8. * c).sqrt()) / 4.
    }

    /// The angle, in radians from the line of centres, of the radius to each span's tangent
    /// point for shafts `center` apart. One angle serves both pulleys of an open drive.
    pub fn tangent_angle(center: f64) -> f64 {
        ((TABLE_PITCH_R - MOTOR_PITCH_R) / center).acos()
    }
}

/// The bought motor pulley: a uxcell pulley for the belt, flanged at both ends, bored for the
/// motor's shaft.
pub mod motor_pulley {
    /// Its overall length.
    pub const LENGTH: f64 = 20.;
    /// Each flange's diameter.
    pub const FLANGE_DIAMETER: f64 = 35.;
    /// Each flange's length along the shaft.
    pub const FLANGE_LENGTH: f64 = 2.;
}

/// The bought stepper, a STEPPERONLINE 23HS30-2804S, hung face-down on the carriage.
pub mod motor {
    /// The square frame's side.
    pub const FRAME: f64 = 57.3;
    /// The body's length behind the face.
    pub const BODY_LENGTH: f64 = 76.5;
    /// The shaft's diameter.
    pub const SHAFT_DIAMETER: f64 = 6.35;
    /// The shaft's length past the face.
    pub const SHAFT_LENGTH: f64 = 21.;
    /// The pilot boss on the face.
    pub const PILOT_DIAMETER: f64 = 38.1;
    /// How far the pilot stands proud of the face.
    pub const PILOT_LENGTH: f64 = 1.6;
    /// The side of the square the flange holes lie on.
    pub const MOUNT_SQUARE: f64 = 47.14;
}

/// The M3 screws' bores.
pub mod m3 {
    pub const INSERT_LENGTH: f64 = super::fasteners::M3_INSERT_LENGTH;
    pub const INSERT_DEPTH: f64 = INSERT_LENGTH + super::fasteners::INSERT_RELIEF;
    /// The clearance a screw passes through to a head seated in a recess.
    pub const SHANK_D: f64 = 3.5;
    /// The bore an adjusting screw runs in.
    pub const ADJUSTER_SHANK_D: f64 = 3.4;
    /// A head's recess.
    pub const HEAD_D: f64 = 6.2;
    /// A head's recess depth.
    pub const HEAD_DEPTH: f64 = 3.2;
    /// The bore a heat-set insert is pressed into; every M3 station takes the same insert.
    pub const INSERT_D: f64 = super::fasteners::M3_PILOT_DIAMETER;
}

/// The M5 screws: the towers' screws down into the base's heat-set inserts, and the motor's
/// flange screws.
pub mod m5 {
    /// The printed passage an M5 thread passes: the shared fit.
    pub fn shank_d() -> f64 {
        super::fits().m5_thread_pass_dia
    }

    /// A tower screw's head seat.
    pub const HEAD_D: f64 = 9.;
    /// How far a tower screw's head seat sits below the top of the foot it is sunk into.
    pub const HEAD_DEPTH: f64 = 4.5;
    /// The base's insert bore.
    pub const INSERT_D: f64 = 7.;
    /// The base's insert depth below its top face.
    pub const INSERT_DEPTH: f64 = 9.7;
}

/// The stationary base: one bed-sized print carrying the lower race, the bench-clamp holes and
/// the towers' inserts, so the race and the motor's stations read one bed plane.
pub mod base {
    /// Its length along X.
    pub const X: f64 = 300.;
    /// Its width along Y.
    pub const Y: f64 = 250.;
    /// Its thickness, which is its top face's height.
    pub const Z: f64 = 12.;
    /// Its centre along X: off the tube's axis toward the motor, so the motor's tower stands on it.
    pub const CENTER_X: f64 = 30.;
    /// The round on its vertical corners.
    pub const CORNER_R: f64 = 12.;
    /// Its −X edge.
    pub const X_MIN: f64 = CENTER_X - X / 2.;
    /// Its +X edge, beyond the motor.
    pub const X_MAX: f64 = CENTER_X + X / 2.;
    /// Its edge along −Y.
    pub const Y_MIN: f64 = -Y / 2.;
    /// Its edge along +Y.
    pub const Y_MAX: f64 = Y / 2.;
    /// The bench-clamp holes through its corners.
    pub const BENCH_HOLE_D: f64 = 10.;
    /// How far each bench-clamp hole stands in from both edges at its corner.
    pub const BENCH_HOLE_MARGIN: f64 = 18.;

    /// The bench-clamp holes' centres.
    pub const fn bench_holes() -> [[f64; 2]; 4] {
        let (x0, x1) = (X_MIN + BENCH_HOLE_MARGIN, X_MAX - BENCH_HOLE_MARGIN);
        let (y0, y1) = (Y_MIN + BENCH_HOLE_MARGIN, Y_MAX - BENCH_HOLE_MARGIN);
        [[x0, y0], [x0, y1], [x1, y0], [x1, y1]]
    }
}

/// The four riser feet under the base, each held by two screws down through the base into its
/// inserts. Their frame: standing on Z = 0, centred on their own vertical axis.
pub mod foot {
    /// A foot's length along X.
    pub const X: f64 = 44.;
    /// A foot's width along Y.
    pub const Y: f64 = 32.;
    /// The feet's height: the clear room below the base the lower ports are reached through.
    pub const H: f64 = 24.;
    /// The round on a foot's vertical corners.
    pub const CORNER_R: f64 = 4.;
    /// Where the feet stand under the base.
    pub const CENTERS: [[f64; 2]; 4] = [[-75., -100.], [-75., 100.], [135., -100.], [135., 100.]];
    /// Each foot's two screws, this far either side of its centre along X.
    pub const SCREW_X: f64 = 10.;
    /// The depth of the insert at the top of each foot's screw holes.
    pub const INSERT_DEPTH: f64 = super::m3::INSERT_DEPTH;
}

/// The ball race between the base and the turntable: stock polypropylene balls spaced by a
/// printed cage, running in a groove in the base's top face and one in the race ring, both
/// printed as top faces.
pub mod bearing {
    use super::{base, race_ring};

    /// The balls' diameter.
    pub const BALL_D: f64 = 10.;
    /// How many balls the cage spaces.
    pub const BALL_COUNT: usize = 36;
    /// The balls' circle.
    pub const RACE_R: f64 = 82.5;
    /// The balls' centres, above the base's top face.
    pub const BALL_Z: f64 = base::Z + 3.;
    /// What each groove's section radius adds to the ball's.
    pub const CLEARANCE: f64 = 0.15;
    /// Each groove's section radius.
    pub const GROOVE_R: f64 = BALL_D / 2. + CLEARANCE;
    /// The cage's thickness.
    pub const CAGE_H: f64 = 2.;
    /// The cage's bore, inside the balls' circle.
    pub const CAGE_INNER_R: f64 = RACE_R - 7.5;
    /// The cage's outside, beyond the balls' circle.
    pub const CAGE_OUTER_R: f64 = RACE_R + 7.5;
    /// Each ball's pocket in the cage.
    pub const CAGE_POCKET_D: f64 = BALL_D + 0.55;
    /// The cage's foot: the cage centred between the base's race face and the ring's.
    pub const CAGE_Z: f64 = (base::Z + race_ring::Z0) / 2. - CAGE_H / 2.;
}

/// The upper race ring: printed groove-up, then screwed groove-down to the platter's flat
/// underside with flush screws up into the platter's inserts.
pub mod race_ring {
    use super::base;

    /// Its groove face, above the base's.
    pub const Z0: f64 = base::Z + 5.;
    /// Its thickness.
    pub const H: f64 = 6.;
    /// Its top face, on the platter's underside.
    pub const Z1: f64 = Z0 + H;
    /// Its bore.
    pub const INNER_R: f64 = 68.;
    /// Its outside.
    pub const OUTER_R: f64 = 92.;
    /// Its screws' circle.
    pub const SCREW_R: f64 = 72.5;
    /// Its screws' angles about the axis.
    pub const SCREW_ANGLES: [f64; 3] = [30., 150., 270.];
    /// The depth of the platter's inserts its screws take.
    pub const INSERT_DEPTH: f64 = super::m3::INSERT_DEPTH;
}

/// The turntable: the platter, the pedestal that carries the nest above the belt, the printed
/// pulley and the register ring the nest centres on, in one piece.
pub mod turntable {
    use super::{pulley, race_ring};

    /// The platter's radius.
    pub const PLATTER_R: f64 = 94.;
    /// The platter's flat underside, the face the race ring and the spool screw up into.
    pub const PLATTER_Z0: f64 = race_ring::Z1;
    /// The platter's top face, the pulley's foot.
    pub const PLATTER_Z1: f64 = 32.;
    /// The pedestal's radius: just past the pulley's bore, so the two join.
    pub const PEDESTAL_R: f64 = pulley::INNER_R + 1.5;
}

/// The turntable's printed pulley: the belt's grooves cut on its exact pitch as clearance
/// trapezoids, between two flanges.
pub mod pulley {
    use super::{belt, turntable};

    /// The tip circle: the pitch line's offset inside the pitch circle.
    pub const TIP_R: f64 = belt::TABLE_PITCH_R - belt::PITCH_LINE_OFFSET;
    /// How deep each groove runs in from the tip circle.
    pub const GROOVE_DEPTH: f64 = 2.15;
    /// The grooves' root circle.
    pub const ROOT_R: f64 = TIP_R - GROOVE_DEPTH;
    /// The ring's bore.
    pub const INNER_R: f64 = 64.5;
    /// The ring's foot, on the platter's top face.
    pub const Z0: f64 = turntable::PLATTER_Z1;
    /// The flanges' thickness, below and above the tooth zone.
    pub const FLANGE_H: f64 = 1.;
    /// The tooth zone's foot, on the lower flange.
    pub const TOOTH_Z0: f64 = Z0 + FLANGE_H;
    /// The tooth zone's height: the belt's width and room either side.
    pub const TOOTH_H: f64 = 17.;
    /// The ring's top, over the upper flange.
    pub const Z1: f64 = TOOTH_Z0 + TOOTH_H + FLANGE_H;
    /// The flanges' radius, past the tip circle to keep the belt on.
    pub const FLANGE_R: f64 = TIP_R + 3.;
    /// A groove's half-width at the tip circle: room for the belt's tooth and the pitch error a
    /// printed pulley gathers over its engaged teeth.
    pub const GROOVE_TIP_HALF_W: f64 = 1.8;
    /// A groove's half-width at the root circle.
    pub const GROOVE_ROOT_HALF_W: f64 = 1.3;
    /// How far each groove's cutter runs out past the tip circle.
    pub const GROOVE_OVERCUT: f64 = 1.;
    /// How far each groove's cutter runs in past the root circle.
    pub const GROOVE_UNDERCUT: f64 = 0.15;
    /// A groove's half-width at `radius`: its flank line, carried straight past the tip and the
    /// root so the overcut does not pinch the opening.
    pub fn groove_half_width(radius: f64) -> f64 {
        GROOVE_ROOT_HALF_W + (GROOVE_TIP_HALF_W - GROOVE_ROOT_HALF_W) * (radius - ROOT_R) / GROOVE_DEPTH
    }
}

/// The spool: the hub and the lift-catch flange in one piece, put up through the base and screwed
/// into the platter. The flange rides in the base's pocket, clear of the shoulder above it, so it
/// catches lift without carrying running load.
pub mod spool {
    /// The hub's outside.
    pub const HUB_OD: f64 = 112.;
    /// The base's bore the hub passes.
    pub const CLEARANCE_D: f64 = 114.;
    /// The flange's outside.
    pub const FLANGE_OD: f64 = 124.;
    /// The pocket in the base's underside the flange rides in.
    pub const POCKET_D: f64 = 126.;
    /// The pocket's depth.
    pub const POCKET_H: f64 = 6.;
    /// The flange's underside.
    pub const FLANGE_Z0: f64 = 1.;
    /// The flange's thickness.
    pub const FLANGE_H: f64 = 4.;
    /// The hub's foot, on the flange.
    pub const HUB_Z0: f64 = FLANGE_Z0 + FLANGE_H;
    /// Its screws' circle.
    pub const SCREW_R: f64 = 51.;
    /// Its screws' angles about the axis.
    pub const SCREW_ANGLES: [f64; 3] = [60., 180., 300.];
    /// The depth of the platter's inserts its screws take.
    pub const INSERT_DEPTH: f64 = 7.2;
}

/// The tube nest: the replaceable register the tube's end lands in, with an ID pilot inside the
/// tube and an outer guide round it, three radial adjusters through its collar bearing on the
/// tube's outside, centred on the turntable's register ring and held by three retainers driven
/// from above. Its frame: its seat face on Z = 0.
pub mod nest {
    use super::{SERVICE_BORE_D, m3};

    /// The seat on the pedestal's top the nest lands on.
    pub const SEAT_Z: f64 = 52.;
    /// The nest's outside.
    pub const OD: f64 = 150.;
    /// The base plate's thickness, under the pilot and the collar.
    pub const BASE_H: f64 = 10.;
    /// The bore through the base plate: the service passage.
    pub const CENTER_BORE_D: f64 = SERVICE_BORE_D;
    /// The ID pilot's outside, inside the tube's bore.
    pub const PILOT_OD: f64 = 123.3;
    /// The ID pilot's bore.
    pub const PILOT_ID: f64 = 100.;
    /// The ID pilot's height: short of a welded plate's recess, so it takes a welded end too.
    pub const PILOT_H: f64 = 4.5;
    /// The outer guide's bore, round the tube's outside.
    pub const OUTER_BORE_D: f64 = 127.8;
    /// The collar round the outer guide.
    pub const OUTER_COLLAR_OD: f64 = OD;
    /// The collar's height above the base plate.
    pub const OUTER_H: f64 = 10.;
    /// The register ring on the turntable's seat the nest centres on.
    pub const REGISTER_OD: f64 = 112.;
    /// The register ring's height.
    pub const REGISTER_H: f64 = 3.;
    /// What the nest's register socket adds to the ring's diameter.
    pub const REGISTER_SLIP: f64 = 0.25;
    /// The socket's straight depth, past the ring's top.
    pub const REGISTER_SOCKET_DEPTH: f64 = REGISTER_H + 0.2;
    /// The ridge of the socket's roof above its straight depth: half the socket's width, so each
    /// roof face rises as far as it runs.
    pub const REGISTER_ROOF_H: f64 = (REGISTER_OD + REGISTER_SLIP - SERVICE_BORE_D) / 4.;
    /// The retainers' circle.
    pub const SCREW_R: f64 = 61.;
    /// The retainers' angles about the axis.
    pub const RETAINER_ANGLES: [f64; 3] = [0., 120., 240.];
    /// The straight well from above to a retainer's head, through the pilot.
    pub const RETAINER_ACCESS_D: f64 = m3::HEAD_D;
    /// The depth, below the seat, of the turntable's inserts the retainers screw into.
    pub const INSERT_DEPTH: f64 = m3::INSERT_DEPTH;
    /// The tube adjusters' angles, between the retainers.
    pub const ADJUSTER_ANGLES: [f64; 3] = [60., 180., 300.];
    /// The depth of an adjuster's insert in the collar's outside face.
    pub const ADJUSTER_INSERT_DEPTH: f64 = m3::INSERT_DEPTH;
    /// The adjusters' axis: its bore's crown at the pilot's top, so the tips bear on the tube
    /// over the pilot.
    pub const ADJUSTER_Z: f64 = BASE_H + PILOT_H - m3::ADJUSTER_SHANK_D / 2.;
}

/// The drive: where the bought belt puts the motor's shaft, how far the carriage slides to
/// tension it, and the belt plane the motor pulley's land sets.
pub mod drive {
    use super::{belt, motor, motor_pulley, pulley};

    /// The motor shaft's distance from the turntable's axis that the belt sets, where the belt is
    /// put on.
    pub fn center_nominal() -> f64 {
        belt::center_distance()
    }

    /// How far in from there the carriage's slots let the motor go.
    pub const TRAVEL_IN: f64 = 1.;
    /// How far out from there the carriage's slots let the motor go, to tension the belt.
    pub const TRAVEL_OUT: f64 = 7.;

    /// The motor shaft's least distance from the turntable's axis.
    pub fn center_min() -> f64 {
        center_nominal() - TRAVEL_IN
    }

    /// The motor shaft's greatest distance from the turntable's axis.
    pub fn center_max() -> f64 {
        center_nominal() + TRAVEL_OUT
    }

    /// The running gap from the motor pulley's flange up to the motor's face pilot.
    pub const PILOT_GAP: f64 = 0.25;
    /// The motor pulley's lower face: its land centred in the printed pulley's tooth zone.
    pub const MOTOR_PULLEY_Z0: f64 = pulley::TOOTH_Z0 + pulley::TOOTH_H / 2. - motor_pulley::LENGTH / 2.;
    /// The motor pulley's upper face.
    pub const MOTOR_PULLEY_Z1: f64 = MOTOR_PULLEY_Z0 + motor_pulley::LENGTH;
    /// The motor's face, hung down over its pulley past the pilot and the running gap.
    pub const FACE_Z: f64 = MOTOR_PULLEY_Z1 + motor::PILOT_LENGTH + PILOT_GAP;
    /// The foot of the motor pulley's land, between its flanges: the belt's band.
    pub const LAND_Z0: f64 = MOTOR_PULLEY_Z0 + motor_pulley::FLANGE_LENGTH;
    /// The top of the motor pulley's land.
    pub const LAND_Z1: f64 = MOTOR_PULLEY_Z1 - motor_pulley::FLANGE_LENGTH;
    /// The motor pulley's tip circle, the diameter its land is drawn at.
    pub const MOTOR_PULLEY_CORE_D: f64 = 2. * (belt::MOTOR_PITCH_R - belt::PITCH_LINE_OFFSET);
}

/// The motor tower: two rails outside the belt's spans, tied by a rear wall behind the motor
/// pulley's wrap, on the base's four M5 stations. Each rail stands on a wider foot that seats the
/// M5 heads; the carriage seats on the rails' tops.
pub mod tower {
    use super::{base, drive};

    /// The rails' end toward the turntable.
    pub const X0: f64 = 110.;
    /// The rails' far end, and the rear wall's back face.
    pub const X1: f64 = 178.;
    /// The rails' outer faces, either side of the line of centres.
    pub const Y_HALF: f64 = 51.;
    /// The feet's inner faces.
    pub const FOOT_Y0: f64 = 30.;
    /// The rails' inner faces above the feet, clear of the belt's spans.
    pub const RAIL_Y0: f64 = 33.;
    /// The tower's foot, on the base's top face.
    pub const Z0: f64 = base::Z;
    /// The feet's top.
    pub const FOOT_Z1: f64 = base::Z + 8.;
    /// The rails' top, the carriage's seat: the carriage's depth below the motor's face.
    pub const Z1: f64 = drive::FACE_Z - 8.;
    /// The rear wall's front face.
    pub const REAR_X0: f64 = 151.;
    /// The M5 stations down into the base.
    pub const MOUNT_POINTS: [[f64; 2]; 4] = [[116., -36.], [116., 36.], [164., -36.], [164., 36.]];
    /// The carriage screws' inserts in the rails' tops, along X.
    pub const RAIL_INSERT_X: [f64; 2] = [130., 150.];
    /// Those inserts, either side of the line of centres.
    pub const RAIL_INSERT_Y: f64 = 47.;
    /// Those inserts' depth.
    pub const RAIL_INSERT_DEPTH: f64 = 8.2;
}

/// The motor carriage: a thin pilot skin under the motor's face, arms that follow the belt's swept
/// path with clearance, slotted screws into the rails' tops, and two side walls whose screws push
/// the clamp pads onto the motor's frame. The face pilot in the skin takes the belt's tension.
pub mod carriage {
    use super::{drive, m5, motor, tower};

    /// Its end toward the turntable.
    pub const X0: f64 = 94.;
    /// Its far end.
    pub const X1: f64 = 165.;
    /// Its sides, either side of the line of centres.
    pub const Y_HALF: f64 = tower::Y_HALF;
    /// The arms' underside, on the rails' tops.
    pub const ARM_Z0: f64 = tower::Z1;
    /// The skin's thickness under the motor's face.
    pub const SKIN_H: f64 = 2.;
    /// The skin's underside.
    pub const SKIN_Z0: f64 = drive::FACE_Z - SKIN_H;
    /// The hole that registers the motor's face pilot and passes the pulley's flanges.
    pub const PILOT_D: f64 = 38.6;
    /// The arms' clearance round the belt's swept path.
    pub const BELT_MARGIN: f64 = 2.;
    /// The side walls' inner faces.
    pub const WALL_Y0: f64 = 32.;
    /// The side walls' outer faces.
    pub const WALL_Y1: f64 = 41.5;
    /// The side walls' half-length along X: the motor's frame and room either end.
    pub const WALL_X_HALF: f64 = motor::FRAME / 2. + 0.35;
    /// The side walls' height above the motor's face.
    pub const WALL_H: f64 = 16.;
    /// The half-width of the slots its screws slide in.
    pub const SLOT_R: f64 = 1.8;
    /// The motor's two rear flange holes, either side of the line of centres; the front pair
    /// falls in the belt's swept path and stays open.
    pub const MOUNT_Y: f64 = motor::MOUNT_SQUARE / 2.;
    /// A flange screw's countersunk head.
    pub const MOUNT_HEAD_D: f64 = 9.8;
    /// What the countersink adds to the head.
    pub const MOUNT_HEAD_CLEARANCE: f64 = 0.4;
    /// The countersink's mouth in the arms' underside.
    pub const MOUNT_CSK_D: f64 = MOUNT_HEAD_D + MOUNT_HEAD_CLEARANCE;

    /// The rear flange holes along X.
    pub fn mount_x() -> f64 {
        drive::center_nominal() + motor::MOUNT_SQUARE / 2.
    }

    /// The countersink's depth: its mouth down to the shank's passage at a right-angled cone.
    pub fn mount_csk_depth() -> f64 {
        (MOUNT_CSK_D - m5::shank_d()) / 2.
    }
}

/// The motor's clamp: two printed pads either side of its frame, pushed on by screws through the
/// carriage's side walls. The pads hold the motor down and square. Their frame: centred on their
/// own axis, their foot on Z = 0, their screws' sockets on −Y.
pub mod clamp {
    use super::{drive, motor};

    /// A pad's length along X.
    pub const PAD_X: f64 = 48.;
    /// A pad's thickness, between the wall and the motor's frame.
    pub const PAD_Y: f64 = 3.;
    /// A pad's height.
    pub const PAD_Z: f64 = 12.;
    /// Each wall's two screws, this far either side of the motor's centre along X.
    pub const SCREW_X: f64 = 18.;
    /// The screws' height.
    pub const SCREW_Z: f64 = drive::FACE_Z + 8.;
    /// The inserts' depth in the walls' outer faces.
    pub const INSERT_DEPTH: f64 = super::m3::INSERT_DEPTH;
    /// The socket in a pad that takes a screw's tip.
    pub const SOCKET_D: f64 = 2.85;
    /// The socket's depth.
    pub const SOCKET_DEPTH: f64 = 2.2;
    /// The pads' centres either side of the line of centres, against the motor's frame.
    pub const PAD_Y_CENTER: f64 = motor::FRAME / 2. + PAD_Y / 2.;
    /// The pads' foot: centred on their screws.
    pub const PAD_Z0: f64 = SCREW_Z - PAD_Z / 2.;
}

/// The continuity path: a stationary C110 shoe cut from flat bar and stood with its mill width
/// vertical, pressed squarely against the tube by a rigid dovetail-guided brush carriage backed by
/// two 6 × 30 mm stainless compression springs on a bolt-on tower. A rear M3 × 20 screw captures
/// the carriage and retracts it clear of the tube during loading and indicating, and a stationary
/// copper clamp tab behind the tower takes the welder's work lead so clamp weight and cable pull
/// never reach the sliding shoe.
///
/// The tower and carriage share a radial local frame `(r, t, z)` rotated about the tube's axis by
/// `axis_angle_deg()` through the midpoint of the base's two existing M5 stations: `r` runs
/// radially outward from the tube axis, `t` runs tangentially (+90° CCW), and `z` is world Z.
pub mod ground {
    use super::{base, m3, m5, tube};
    use std::f64::consts::SQRT_2;

    /// The tower's M5 stations down into the stationary base (world XY, unchanged so a new tower
    /// bolts directly onto an existing printed base).
    pub const BASE_POINTS: [[f64; 2]; 2] = [[-99.5, -60.], [-99.5, -40.]];
    /// Midpoint of the base's two M5 stations, setting the brush axis's azimuth.
    pub const AXIS_REF_X: f64 = -99.5;
    pub const AXIS_REF_Y: f64 = -50.;

    /// Azimuth of the outward radial axis `+r` from the tube centre, in degrees.
    pub fn axis_angle_deg() -> f64 {
        AXIS_REF_Y.atan2(AXIS_REF_X).to_degrees()
    }

    /// Convert a world XY point into the brush frame's `(r, t)` coordinates.
    pub fn world_to_local(x: f64, y: f64) -> [f64; 2] {
        let a = axis_angle_deg().to_radians();
        let (s, c) = a.sin_cos();
        [x * c + y * s, -x * s + y * c]
    }

    /// The base's two M5 stations in local `(r, t)`.
    pub fn base_points_local() -> [[f64; 2]; 2] {
        [world_to_local(BASE_POINTS[0][0], BASE_POINTS[0][1]), world_to_local(BASE_POINTS[1][0], BASE_POINTS[1][1])]
    }

    /// Tower width bounds along `t` (`40 mm` total width; the flat `T_NEG` face lies on the print
    /// bed and stays inside the base's −X edge, while `T_POS` gives full solid wall above the rear
    /// copper clamp tab's 45° V-roof and M3 heat-set insert).
    pub const T_NEG: f64 = -19.;
    pub const T_POS: f64 = 21.;
    /// The tower's foot underside, on the base's top face.
    pub const FOOT_Z0: f64 = base::Z;
    /// The M5 head seat height inside the tower column for two in-stock M5 × 60 SHCS: 52.5 mm of
    /// clamped PET-GF column above the base top face, giving 7.5 mm of thread engagement into the
    /// base's 9.5 mm brass inserts (+2.2 mm above the Z = 2.3 mm floor) while keeping the heads
    /// only 18.5 mm below `DECK_Z` for a 2-inch 4 mm hex bit.
    pub const M5_SEAT_Z: f64 = 64.5;
    /// The vertical driver access well for the two M5 base screws.
    pub const M5_WELL_D: f64 = m5::HEAD_D + 0.2;
    /// The lower column's front face along `r`, clearing the R = 94 platter and backed-out R ≤ 93
    /// rotating M3 tube adjusters.
    pub const COL_R0: f64 = 96.5;
    /// The lower column's rear face along `r`, staying inside the base's −X edge.
    pub const COL_R1: f64 = 123.5;
    /// Elevation where the front column breaks inward at 45° above the rotating M3 tube adjusters
    /// into the underside of the brush box.
    pub const GUSSET_Z0: f64 = 68.5;
    /// The open top deck of the lower column above the two M5 stations: overlaps 14 mm vertically
    /// with the brush box so the tower has no pinch neck while leaving 11 mm of clear room below
    /// the rear M3 retract screw.
    pub const DECK_Z: f64 = 88.;

    /// The brush box's front face along `r`, leaving retract clearance behind the shoe holder.
    pub const BOX_R0: f64 = 77.;
    /// The brush box's rear outer face along `r`, clear in front of the inner M5 driver well while
    /// keeping a 3.0 mm solid wall behind the 2.0 mm rear spring sockets.
    pub const BOX_R1: f64 = 101.;
    /// The brush box's bottom face, clearing the Z = 72 tube-nest collar and rotating adjusters.
    pub const BOX_Z0: f64 = 74.;
    /// The brush box's top face.
    pub const BOX_Z1: f64 = BOX_Z0 + 50.;

    /// The dovetail guide channel's walls and open `+t` retention slot inside the brush box.
    pub const CH_WALL_Z: f64 = 5.;
    pub const CH_Z0: f64 = BOX_Z0 + CH_WALL_Z;
    pub const CH_Z1: f64 = BOX_Z1 - CH_WALL_Z;
    /// Channel mid-height along Z, shared by the retract screw and the shoe clamp screw.
    pub const CH_MID_Z: f64 = (CH_Z0 + CH_Z1) / 2.;
    /// The channel's floor on the `-t` side (printed flat on the bed).
    pub const CH_T0: f64 = -12.5;
    /// Where the channel's 45° inward dovetail lips begin along `t`.
    pub const DOVETAIL_T0: f64 = 2.5;
    /// Run and rise of each 45° dovetail lip.
    pub const DOVETAIL_BEVEL: f64 = 7.;
    /// Where the dovetail lips finish narrowing into the open `+t` window.
    pub const DOVETAIL_T1: f64 = DOVETAIL_T0 + DOVETAIL_BEVEL;
    /// The channel's rear stop wall inner face along `r`.
    pub const CH_R1: f64 = 96.;

    /// Running clearance on every mating face of the printed PET-GF dovetail slide.
    pub const SLIDE_CLEARANCE: f64 = 0.3;
    /// The slider carriage's bottom and top faces along `z` (bottom face prints flat on the bed).
    pub const SLIDER_Z0: f64 = CH_Z0 + SLIDE_CLEARANCE;
    pub const SLIDER_Z1: f64 = CH_Z1 - SLIDE_CLEARANCE;
    /// The slider's `-t` face and dovetail shoulder along `t`.
    pub const SLIDER_T0: f64 = CH_T0 + SLIDE_CLEARANCE;
    pub const SLIDER_DOVETAIL_T0: f64 = DOVETAIL_T0 + SLIDE_CLEARANCE - SLIDE_CLEARANCE * SQRT_2;
    pub const SLIDER_DOVETAIL_T1: f64 = SLIDER_DOVETAIL_T0 + DOVETAIL_BEVEL;
    /// The slider's rear face along `r` at nominal working contact (leaving 4.5 mm retract stroke
    /// to `CH_R1`).
    pub const SLIDER_R1: f64 = 91.5;

    /// The two uxcell 6 mm OD × 30 mm free-length stainless compression springs, stacked vertically
    /// inside the slider and backed by the tower's rear spring-stop wall.
    pub const SPRING_OD: f64 = 6.;
    pub const SPRING_BORE_D: f64 = 7.;
    pub const SPRING_T: f64 = -4.;
    pub const SPRING_Z_OFFSETS: [f64; 2] = [-11., 11.];
    /// Front spring seat inside the slider body (`21.0 mm` nominal working length = `9.0 mm`
    /// preload compression from the 30 mm free length).
    pub const SPRING_FRONT_R: f64 = 77.;
    /// Rear spring locating pocket depth into the tower's rear wall.
    pub const SPRING_REAR_SOCKET_DEPTH: f64 = 2.;
    pub const SPRING_REAR_R: f64 = CH_R1 + SPRING_REAR_SOCKET_DEPTH;

    /// The rear M3 × 20 captive stop and retract screw passing through the tower's back wall into
    /// an M3 heat-set insert centred between the two springs on the slider's back face.
    pub const RETRACT_BORE_D: f64 = 3.6;
    pub const RETRACT_INSERT_DEPTH: f64 = m3::INSERT_DEPTH;
    /// Deep clearance bore past the slider's M3 insert (2.8 mm solid wall behind the shoe) so
    /// tightening an M3 × 20 pulls the shoe a full 4.5 mm clear of the tube without bottoming.
    pub const RETRACT_CLEARANCE_END_R: f64 = 72.3;

    /// The existing 6 × 25 × 50 mm C110 copper shoe, seated in the slider's front pocket with its
    /// broad factory face tangent to the 5-inch tube at nominal working position.
    pub const SHOE_FRONT_R: f64 = tube::OD / 2.;
    pub const SHOE_T: f64 = 6.;
    pub const SHOE_BACK_R: f64 = SHOE_FRONT_R + SHOE_T;
    pub const SHOE_WIDTH: f64 = 25.;
    pub const SHOE_Z: f64 = 50.;
    pub const SHOE_SIDE_CLEARANCE: f64 = 0.4;
    /// The shoe shelf's thickness above the slider's bottom bed face.
    pub const SHOE_SHELF_H: f64 = 3.;
    pub const SHOE_Z0: f64 = SLIDER_Z0 + SHOE_SHELF_H;
    /// Front edge of the shoe shelf and fixed `-t` jaw, clearing the rotating tube by 2.0 mm.
    pub const SHOE_SHELF_FRONT_R: f64 = SHOE_FRONT_R + 2.;
    /// Rear face of the wide shoe-holder head, leaving 4.5 mm retract stroke to `BOX_R0`.
    pub const HEAD_R1: f64 = 72.5;
    /// Fixed `-t` jaw bounds.
    pub const FIXED_JAW_T1: f64 = -(SHOE_WIDTH / 2. + SHOE_SIDE_CLEARANCE);
    pub const FIXED_JAW_T0: f64 = FIXED_JAW_T1 - 4.;
    /// Clamping `+t` jaw bounds, taking one regular M3 insert and an M3 × 12 clamp screw that
    /// locks the copper shoe and pinches the stripped 18 AWG silicone jumper wire against it.
    pub const CLAMP_JAW_T0: f64 = SHOE_WIDTH / 2. + SHOE_SIDE_CLEARANCE;
    pub const CLAMP_JAW_T1: f64 = CLAMP_JAW_T0 + 9.5;
    /// Front face of the `+t` clamp jaw: clears the curved tube OD by 0.82 mm at `CLAMP_JAW_T0`
    /// while preserving a 2.6 mm solid wall in front of the M3 insert pilot.
    pub const CLAMP_JAW_FRONT_R: f64 = SHOE_FRONT_R - 0.5;
    pub const SHOE_CLAMP_R: f64 = 67.6;
    pub const SHOE_CLAMP_Z: f64 = CH_MID_Z;
    pub const SHOE_CLAMP_SHANK_D: f64 = 3.4;
    pub const SHOE_CLAMP_INSERT_DEPTH: f64 = m3::INSERT_DEPTH;

    /// Stationary rear copper clamp tab pocket behind the tower column, where the X1 Pro red
    /// alligator work clamp bites far away from the tube and puts zero load on the sliding brush.
    /// The pocket is topped with a 45° V-roof along `+t` so it prints support-free with zero flat
    /// ceiling; an M3 × 20 clamp screw locks the copper tab and jumper against the `-t` wall.
    pub const TAB_LUG_R1: f64 = 135.;
    pub const TAB_LUG_Z0: f64 = 36.;
    pub const TAB_LUG_Z1: f64 = 58.;
    pub const TAB_POCKET_R0: f64 = 125.;
    pub const TAB_POCKET_R1: f64 = 131.6;
    pub const TAB_POCKET_T0: f64 = -16.2;
    pub const TAB_POCKET_T1: f64 = TAB_POCKET_T0 + SHOE_WIDTH + 2. * SHOE_SIDE_CLEARANCE;
    pub const TAB_POCKET_ROOF_H: f64 = (TAB_POCKET_R1 - TAB_POCKET_R0) / 2.;
    pub const TAB_POCKET_Z0: f64 = 40.;
    pub const TAB_CLAMP_R: f64 = (TAB_POCKET_R0 + TAB_POCKET_R1) / 2.;
    pub const TAB_CLAMP_Z: f64 = (TAB_POCKET_Z0 + TAB_LUG_Z1) / 2.;
    /// Proxy C110 copper tab shown seated in the rear clamp pocket in the assembly model (top stays
    /// 14 mm below the rear M3 retract screw for straight horizontal driver access).
    pub const TAB_STOCK_H: f64 = 45.;

    /// Steep 54° from-horizontal (36° from-vertical) roof angle for horizontal support-free
    /// teardrop bores.
    pub const TEARDROP_ROOF_ANGLE: f64 = 54.;
}
