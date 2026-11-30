//! Monolithic PET-GF15 front-bay drainage basin and integral leak-stick C-rails for
//! `enclosure-front-bottom` (`HSM-0078`).
//!
//! Four continuous analytical surfaces meet along zero-step miter valleys to drain the entire
//! front bay toward the `14 x 22 mm` (`R4`) central-aisle sump (`Z = -3.18`, keeping `2.82 mm`
//! solid PET-GF15 floor above `Z = -6.00`):
//! - an under-compressor recessed cone (`1.60%`) centered on the sump at `(35.5, 91.0)`,
//! - a west flank ramp (`8.55%`) from `Z = +2.00` (`1.00 mm` clear below the MQ-6 PCB),
//! - an east condenser-bay ramp (`7.91%`) from `Z = +2.05` (coplanar with `core_floor.top`,
//!   `6.95 mm` clear below `condenser+fan`), and
//! - an aft core-front skirt (`21.8%`) meeting `core_floor.top` (`Z = +2.05`) flush at
//!   `Y = 182.60` with full floor stock ahead of the three aft M5 counterbores.
//!
//! Two vertical support-free C-rails rise straight from the sump floor to hold the leak-stick
//! PCBA (`HSM-0589`) on `0.30 mm` stand-off ledges at `Z = -2.88`.
use crate::catalog::running;
use crate::handholds::{band_x, handhold_backing_end, handhold_y};
use crate::plan::{Graph, Op, P2, Shape};
use crate::quadrant::Y;
use crate::shapes::rounded_prism;
use crate::shell;
use crate::spec::Box;
use crate::walls::{corner_column, front_bottom_flank_face};

/// Solid PET-GF15 floor thickness retained beneath the sump well (mm, above `b.outer[4] = -6.00`).
pub const SUMP_FLOOR_THICK: f64 = 2.82;
/// Depth of the central-aisle sump pocket below the sump rim (mm).
pub const SUMP_DEPTH: f64 = 0.80;

/// Central-aisle sump well position and dimensions (world mm).
pub const SUMP_CX: f64 = 35.5;
pub const SUMP_CY: f64 = 91.0;
pub const SUMP_W: f64 = 14.0;
pub const SUMP_D: f64 = 22.0;
pub const SUMP_R: f64 = 4.0;
pub const CONE_R0: f64 = 6.5;

/// Outer radius where the recessed under-compressor cone crosses `b.inner[4] = -0.35` (mm),
/// reaching past the farthest front-bay corner (`(-71.0, 11.0)` at `r = 133.20 mm`).
pub const UNDER_COMP_CONE_R1: f64 = 133.5;

/// Ramp transition datums and crown heights (world mm).
/// The west ramp crosses `b.inner[4]` at `FRIDGE_RELIEFS[0][0]` (`-71.0`), the east ramp starts
/// at the sump east rim (`SUMP_CX + SUMP_W / 2.0 = 42.5`), and the aft skirt crosses `b.inner[4]`
/// clear of the compressor (`Y = 171.6`).
pub const COMP_Y1: f64 = 171.6;
pub const WEST_RAMP_TOP: f64 = 2.00;

/// Leak-stick PCBA (HSM-0589, `hardware/pcb/leak-stick/leak-stick.tsx`) world pose constants:
/// board `(bx, by, bz)` maps to world `(X = 39.25 - bz, Y = 88.40 - bx, Z = STICK_ORIGIN_Z + by)`.
/// Bottom board edge seats on the `0.30 mm` integral PET-GF stand-offs at `Z = -2.88`.
pub const STICK_BACK_X: f64 = 39.25;
pub const STICK_THICK: f64 = 0.80;
pub const STICK_FRONT_X: f64 = STICK_BACK_X - STICK_THICK; // 38.45
pub const STICK_ORIGIN_Y: f64 = 88.40;
pub const STICK_ORIGIN_Z: f64 = 25.12; // -6.00 + 2.82 + 0.30 + 28.00
pub const STICK_SLIP: f64 = 0.15;

/// Top of the solid sump floor (world Z, mm).
pub fn sump_floor_z(b: &Box) -> f64 {
    b.outer[4] + SUMP_FLOOR_THICK
}

/// Elevation of the sump rim and coaxial cone origin (world Z, mm).
pub fn sump_rim_z(b: &Box) -> f64 {
    sump_floor_z(b) + SUMP_DEPTH
}

fn zcone(g: &mut Graph, x: f64, y: f64, radii: P2, z0: f64, height: f64) -> Shape {
    let r = radii[0].max(radii[1]);
    g.add(
        Op::Cone {
            axis: 2,
            centre: [x, y],
            radii,
            span: [z0, z0 + height],
        },
        vec![],
        Some([x - r, x + r, y - r, y + r, z0, z0 + height]),
    )
}

/// Shared keep-outs for the recessed basin cut below `b.inner[4]`: every standing wall, pillar,
/// handhold, core stop, condenser mount, lower condenser cradle, and Ø12 mm compressor post stays
/// fully rooted to the floor slab with zero undercut.
fn bay_cut_mask(g: &mut Graph, b: &Box, z0: f64, z1: f64) -> Shape {
    let [fx0, fx1] = front_bottom_flank_face();
    let front_y = b.inner[2];
    let core_y0 = b.pack.core_floor.bounds[2];
    let fridge_x0 = shell::FRIDGE_RELIEFS[0][0];
    let fridge_x1 = shell::FRIDGE_RELIEFS[0][1];
    let fridge_y0 = shell::FRIDGE_RELIEFS[0][4];

    let bay_main = g.box_([fx0, fx1, front_y, core_y0, z0, z1]);
    let bay_fridge = g.box_([fridge_x0, fridge_x1, fridge_y0, front_y + 1.0, z0, z1]);
    let bay = g.union(bay_main, &[bay_fridge]);

    let cz = [z0 - 1.0, z1 + 1.0];
    let press = running();
    let hand_y0 = handhold_y()[0] - shell::HANDHOLD_WALL;
    let west_hand_cap = band_x(b.inner[0] - shell::WALL, 1.0)[1];
    let east_hand_cap = band_x(b.inner[1] + shell::WALL, -1.0)[1];

    let mut keep_parts = vec![
        corner_column(g, &b.inner, -1.0, -1.0, shell::WALL, cz),
        corner_column(g, &b.inner, 1.0, -1.0, shell::WALL, cz),
        g.box_([fx0 - 1.0, west_hand_cap, hand_y0, core_y0 + 1.0, cz[0], cz[1]]),
        g.box_([east_hand_cap, fx1 + 1.0, hand_y0, core_y0 + 1.0, cz[0], cz[1]]),
    ];

    for &[cx, cy, r] in &b.pack.core_stops {
        let face = cy - r - press;
        let side = if cx > 0.0 { 1.0 } else { -1.0 };
        let lap = cx - side * r;
        let (x0, x1) = if side > 0.0 { (lap, fx1 + 1.0) } else { (fx0 - 1.0, lap) };
        keep_parts.push(g.box_([x0, x1, face - shell::CORE_STOP_WEB, core_y0 + 1.0, cz[0], cz[1]]));
    }

    let (_, cm_y0, cm_y1, ref cm_bosses) = b.pack.cond_mount;
    let cm_x0 = cm_bosses
        .iter()
        .map(|m| m[0])
        .fold(f64::INFINITY, f64::min)
        - shell::MOUNT_BOSS_DIA;
    keep_parts.push(g.box_([cm_x0, fx1 + 1.0, cm_y0, cm_y1, cz[0], cz[1]]));

    for &[face, cx0, cx1, fz0, fz1, declared_root] in &b.pack.cond_cradle {
        let mid_z = (fz0 + fz1) / 2.0;
        if declared_root < b.inner[4] + shell::COND_RAIL_WALL && mid_z < 30.0 {
            let free_y = face + shell::COND_SLOT_GRIP;
            keep_parts.push(g.box_([cx0, cx1.max(fx1) + 1.0, front_y - 1.0, free_y, cz[0], cz[1]]));
        }
    }

    for &[px, py, _tip, dia] in &b.pack.floor_bosses {
        keep_parts.push(g.zcyl(dia / 2.0, px, py, cz[0], cz[1]));
    }

    let keep_out = g.union(keep_parts[0], &keep_parts[1..]);
    g.cut(bay, &[keep_out])
}

/// Mask for the additive basin ramps above `b.inner[4]`: laps into the solid perimeter walls and
/// `core_floor` for clean boolean fusion while staying clear of handhold cavities, `core_stops`
/// slots, and the `cond_mount` M3 heat-set bore.
fn bay_add_mask(g: &mut Graph, b: &Box, z0: f64, z1: f64) -> Shape {
    let [fx0, fx1] = front_bottom_flank_face();
    let front_y = b.inner[2];
    let core_y0 = b.pack.core_floor.bounds[2];
    let bay = g.box_([fx0 - 1.0, fx1 + 1.0, front_y - 0.5, core_y0 + 1.0, z0, z1]);

    let cz = [z0 - 1.0, z1 + 1.0];
    let press = running();
    let hand_y0 = handhold_y()[0] - shell::HANDHOLD_WALL;
    let west_hand_cap = band_x(b.inner[0] - shell::WALL, 1.0)[1];
    let east_hand_cap = band_x(b.inner[1] + shell::WALL, -1.0)[1];

    // Lap 0.5 mm into the 3.0 mm solid handhold walls (staying 2.5 mm off the cavities).
    let mut keep_parts = vec![
        g.box_([fx0 - 2.0, west_hand_cap - 0.5, hand_y0 + 0.5, core_y0 + 2.0, cz[0], cz[1]]),
        g.box_([east_hand_cap + 0.5, fx1 + 2.0, hand_y0 + 0.5, core_y0 + 2.0, cz[0], cz[1]]),
    ];

    // Stop flush with the core-stop inboard edge (`|X| = 66.5`) and fore web (`Y = 176.05`) so
    // the aft skirt never intrudes into the core-stop slots behind `Y = 182.05`.
    for &[cx, cy, r] in &b.pack.core_stops {
        let face = cy - r - press;
        let side = if cx > 0.0 { 1.0 } else { -1.0 };
        let lap = cx - side * r;
        let (x0, x1) = if side > 0.0 { (lap, fx1 + 2.0) } else { (fx0 - 2.0, lap) };
        keep_parts.push(g.box_([x0, x1, face - shell::CORE_STOP_WEB, core_y0 + 2.0, cz[0], cz[1]]));
    }

    // Lap 0.5 mm into solid `cond_mount` exterior faces while staying clear of the M3 bore.
    let (_, cm_y0, cm_y1, ref cm_bosses) = b.pack.cond_mount;
    let cm_x0 = cm_bosses
        .iter()
        .map(|m| m[0])
        .fold(f64::INFINITY, f64::min)
        - shell::MOUNT_BOSS_DIA;
    keep_parts.push(g.box_([cm_x0 + 0.5, fx1 + 2.0, cm_y0 + 0.5, cm_y1 - 0.5, cz[0], cz[1]]));

    let keep_out = g.union(keep_parts[0], &keep_parts[1..]);
    g.cut(bay, &[keep_out])
}

/// Sculpts the monolithic PET-GF15 compound-slope watershed basin, central-aisle sump well, and
/// integral support-free leak-stick C-rails directly onto `enclosure-front-bottom`.
pub fn front_bottom_drainage_basin(g: &mut Graph, mut piece: Shape, b: &Box) -> Shape {
    let [fx0, fx1] = front_bottom_flank_face();
    let sump_z = sump_floor_z(b);
    let rim_z = sump_rim_z(b);
    let floor_top = b.inner[4];
    let core_y0 = b.pack.core_floor.bounds[2];
    let core_top = b.pack.core_floor.top;
    let fridge_x0 = shell::FRIDGE_RELIEFS[0][0];
    let fridge_y0 = shell::FRIDGE_RELIEFS[0][4];

    // Slope equations for the four continuous surfaces:
    // 1. Under-compressor cone: (r = 6.5, rim_z = -2.38) -> (r = 133.5, floor_top = -0.35), 1.60%.
    let inner_slope = (floor_top - rim_z) / (UNDER_COMP_CONE_R1 - CONE_R0);
    // 2. West flank ramp: (fx0 = -98.5, +2.00) -> (fridge_x0 = -71.0, -0.35), 8.55%.
    let west_slope = (WEST_RAMP_TOP - floor_top) / (fridge_x0 - fx0);
    // 3. East condenser-bay ramp: (sump east rim = 42.5, -2.38) -> (fx1 = +98.5, +2.05), 7.91%.
    let east_rim_x = SUMP_CX + SUMP_W / 2.0;
    let east_slope = (core_top - rim_z) / (fx1 - east_rim_x);
    let east_floor_x = east_rim_x + (floor_top - rim_z) / east_slope;
    // 4. Aft core-front skirt: (COMP_Y1 = 171.6, -0.35) -> (core_y0 = 182.6, +2.05), 21.82%.
    let aft_slope = (core_top - floor_top) / (core_y0 - COMP_Y1);

    // Stage 1: Cut the exact recessed surface `Z = max(inner_cone, west_ramp, east_ramp, aft_skirt)`
    // wherever it lies below `floor_top = -0.35`. Intersecting the four open-air half-spaces gives
    // smooth, zero-cliff miter valleys everywhere in the front bay.
    let air_bot = sump_z - 2.0;
    let air_top = core_top + 4.0;
    let inner_cone_air = zcone(
        g,
        SUMP_CX,
        SUMP_CY,
        [CONE_R0, CONE_R0 + (air_top - rim_z) / inner_slope],
        rim_z,
        air_top - rim_z,
    );
    let west_x_bot = fridge_x0 + (floor_top - air_bot) / west_slope;
    let west_ramp_air = g.xz_prism(
        fridge_y0 - 2.0,
        core_y0 + 2.0,
        vec![
            [fx0 - 2.0, WEST_RAMP_TOP + 2.0 * west_slope],
            [west_x_bot, air_bot],
            [fx1 + 2.0, air_bot],
            [fx1 + 2.0, air_top],
            [fx0 - 2.0, air_top],
        ],
    );
    let east_x_bot = east_rim_x - (rim_z - air_bot) / east_slope;
    let east_ramp_air = g.xz_prism(
        fridge_y0 - 2.0,
        core_y0 + 2.0,
        vec![
            [fx0 - 2.0, air_bot],
            [east_x_bot, air_bot],
            [fx1 + 2.0, core_top + 2.0 * east_slope],
            [fx1 + 2.0, air_top],
            [fx0 - 2.0, air_top],
        ],
    );
    let aft_y_bot = COMP_Y1 - (floor_top - air_bot) / aft_slope;
    let aft_skirt_air = g.yz_prism(
        fx0 - 2.0,
        fx1 + 2.0,
        vec![
            [fridge_y0 - 2.0, air_bot],
            [aft_y_bot, air_bot],
            [core_y0, core_top],
            [core_y0 + 2.0, core_top],
            [core_y0 + 2.0, air_top],
            [fridge_y0 - 2.0, air_top],
        ],
    );
    let basin_air = g.intersect(inner_cone_air, &[west_ramp_air, east_ramp_air, aft_skirt_air]);
    // Cap the cut mask at `floor_top + 0.25` (-0.10): cleanly clears the flat floor without a
    // coplanar face cut while remaining below `west_ramp` under the MQ-6 rails (`Z >= +0.30`).
    let cut_mask = bay_cut_mask(g, b, sump_z - 1.0, floor_top + 0.25);
    let basin_cut = g.intersect(basin_air, &[cut_mask]);
    piece = g.cut(piece, &[basin_cut]);

    // Stage 2: Add the three ramps where they rise above `floor_top = -0.35`. Each wedge anchors
    // 0.50 mm into untouched solid floor and meets its recessed continuation exactly on `floor_top`.
    let anchor_z = floor_top - 0.5;
    let west_ramp_add = g.xz_prism(
        b.inner[2] - 0.5,
        core_y0 + 1.0,
        vec![
            [fx0 - 1.0, WEST_RAMP_TOP],
            [fx0, WEST_RAMP_TOP],
            [fridge_x0, floor_top],
            [fridge_x0 - 0.5, anchor_z],
            [fx0 - 1.0, anchor_z],
        ],
    );
    let east_ramp_add = g.xz_prism(
        b.inner[2] - 0.5,
        core_y0 + 1.0,
        vec![
            [east_floor_x, floor_top],
            [fx1, core_top],
            [fx1 + 1.0, core_top],
            [fx1 + 1.0, anchor_z],
            [east_floor_x + 0.5, anchor_z],
        ],
    );
    let aft_skirt_add = g.yz_prism(
        fx0 - 1.0,
        fx1 + 1.0,
        vec![
            [COMP_Y1, floor_top],
            [core_y0, core_top],
            [core_y0 + 1.0, core_top],
            [core_y0 + 1.0, anchor_z],
            [COMP_Y1 + 0.5, anchor_z],
        ],
    );
    let ramps_raw = g.union(west_ramp_add, &[east_ramp_add, aft_skirt_add]);
    let add_mask = bay_add_mask(g, b, anchor_z - 0.5, core_top + 0.5);
    let ramps = g.intersect(ramps_raw, &[add_mask]);
    piece = g.union(piece, &[ramps]);

    // Raise the 0.55 mm moat between each `core_stops` pocket wall, the handhold inner wall
    // (`|X| = 90.75`), and `core_floor` (`|X| = 90.20`) flush to `core_floor.top` (+2.05, still
    // 0.35 mm below `foam-shell` at Z +2.40) all the way to `handhold_backing_end` (Y 214.55) so
    // no hairline 0.55 mm slot traps runoff or breaks the Y-seam deck.
    let press = running();
    let tongue_end_y = handhold_backing_end(b.y_joint, Y::Front);
    let west_hand_cap = band_x(b.inner[0] - shell::WALL, 1.0)[1];
    let east_hand_cap = band_x(b.inner[1] + shell::WALL, -1.0)[1];
    let mut stop_pads = Vec::new();
    for &[cx, cy, r] in &b.pack.core_stops {
        let face = cy - r - press;
        let side = if cx > 0.0 { 1.0 } else { -1.0 };
        let lap = cx - side * r;
        let slot_pad = g.box_([lap.min(cx), lap.max(cx), face - 0.5, cy, anchor_z, core_top]);
        let post_pad = g.zcyl(r + press, cx, cy, anchor_z, core_top);
        let clip_y = g.box_([
            (cx - r - press - 1.0).max(fx0),
            (cx + r + press + 1.0).min(fx1),
            face - 0.5,
            cy,
            anchor_z - 0.5,
            core_top + 0.5,
        ]);
        let post_pad = g.intersect(post_pad, &[clip_y]);
        let (tx0, tx1) = if side > 0.0 {
            (b.pack.core_floor.bounds[1] - 0.5, east_hand_cap + 0.5)
        } else {
            (west_hand_cap - 0.5, b.pack.core_floor.bounds[0] + 0.5)
        };
        let seam_pad = g.box_([tx0, tx1, cy - 1.0, tongue_end_y, anchor_z, core_top]);
        stop_pads.push(g.union(slot_pad, &[post_pad, seam_pad]));
    }
    if !stop_pads.is_empty() {
        let pads = g.union(stop_pads[0], &stop_pads[1..]);
        piece = g.union(piece, &[pads]);
    }

    // Stage 3: Cut the 14 x 22 mm (R4) sump well down to Z -3.18 (keeping 2.82 mm solid PET-GF).
    let sump_well = rounded_prism(g, SUMP_W, SUMP_D, SUMP_R, sump_z, sump_z + 8.0, SUMP_CX, SUMP_CY);
    piece = g.cut(piece, &[sump_well]);

    // Stage 4: Fuse integral support-free PET-GF leak-stick C-rails straight onto the sump floor.
    let rails = leak_stick_rails(g, sump_z);
    g.union(piece, &[rails])
}

/// Monolithic support-free PET-GF15 C-rails rising vertically from the sump floor (`Z -3.18..+30.00`)
/// to capture the leak-stick PCBA (`X 38.45..39.25, Y 80.40..96.40, Z -2.88..+53.12`) with a
/// `0.15 mm` slip fit, `13.70 mm` open comb window, `0.30 mm` bottom stand-off ledges at `Z -2.88`,
/// and `45`-degree top lead-in bevels. Zero sump-floor penetrations, zero overhangs, zero supports.
fn leak_stick_rails(g: &mut Graph, sump_z: f64) -> Shape {
    let rail_z0 = sump_z - 0.50; // embedded 0.50 mm into the 2.82 mm sump floor for clean union
    let stop_z = sump_z + 0.30;  // -2.88
    let rail_z1 = 30.00;         // clears R1/R2 (Z 31.7) by 1.7 mm and tab step (Z 33.6) by 3.6 mm

    let blade_y0 = STICK_ORIGIN_Y - 8.0; // 80.40
    let blade_y1 = STICK_ORIGIN_Y + 8.0; // 96.40

    let slot_x0 = STICK_FRONT_X - STICK_SLIP; // 38.30
    let slot_x1 = STICK_BACK_X + STICK_SLIP;  // 39.40
    let slot_y0 = blade_y0 - STICK_SLIP;      // 80.25
    let slot_y1 = blade_y1 + STICK_SLIP;      // 96.55

    let west_wall = 1.80; // 4 perimeters (0.4 mm nozzle) facing the compressor
    let east_wall = 1.20; // 3 perimeters facing the stationary condenser
    let y_wall = 1.80;    // 4 perimeters for fore/aft stiffness
    let lip = 1.30;       // open comb window Y 81.55..95.25 (13.70 mm, 1.65 mm clear of comb)
    let outer_x0 = slot_x0 - west_wall; // 36.50 (clears compressor X 33.9 by 2.60 mm)
    let outer_x1 = slot_x1 + east_wall; // 40.60 (clears condenser X 41.50 by 0.90 mm)
    let outer_y0 = slot_y0 - y_wall;    // 78.45
    let outer_y1 = slot_y1 + y_wall;    // 98.35
    let win_y0 = slot_y0 + lip;         // 81.55
    let win_y1 = slot_y1 - lip;         // 95.25

    let fore_back = g.box_([outer_x0, outer_x1, outer_y0, slot_y0, rail_z0, rail_z1]);
    let fore_east = g.box_([slot_x1, outer_x1, slot_y0, win_y0, rail_z0, rail_z1]);
    let fore_west = g.box_([outer_x0, slot_x0, slot_y0, win_y0, rail_z0, rail_z1]);
    let fore_stop = g.box_([slot_x0, slot_x1, slot_y0, win_y0, rail_z0, stop_z]);

    let aft_back = g.box_([outer_x0, outer_x1, slot_y1, outer_y1, rail_z0, rail_z1]);
    let aft_east = g.box_([slot_x1, outer_x1, win_y1, slot_y1, rail_z0, rail_z1]);
    let aft_west = g.box_([outer_x0, slot_x0, win_y1, slot_y1, rail_z0, rail_z1]);
    let aft_stop = g.box_([slot_x0, slot_x1, win_y1, slot_y1, rail_z0, stop_z]);

    let rails_raw = g.union(
        fore_back,
        &[fore_east, fore_west, fore_stop, aft_back, aft_east, aft_west, aft_stop],
    );

    // 0.60 mm x 45-degree lead-in chamfers widen the 1.10 x 16.30 mm slot mouth to 2.30 x 17.50 mm
    // while leaving a flat >= 0.60 mm top land on the 1.20 mm east wall (no knife-edge tip).
    let bev_h = 0.60;
    let bev_z0 = rail_z1 - bev_h;
    let x_lead = g.xz_prism(
        outer_y0 - 0.1,
        outer_y1 + 0.1,
        vec![
            [slot_x0, bev_z0],
            [slot_x1, bev_z0],
            [slot_x1 + bev_h, rail_z1 + 0.2],
            [slot_x0 - bev_h, rail_z1 + 0.2],
        ],
    );
    let y_lead = g.yz_prism(
        outer_x0 - 0.1,
        outer_x1 + 0.1,
        vec![
            [slot_y0, bev_z0],
            [slot_y1, bev_z0],
            [slot_y1 + bev_h, rail_z1 + 0.2],
            [slot_y0 - bev_h, rail_z1 + 0.2],
        ],
    );
    g.cut(rails_raw, &[x_lead, y_lead])
}
