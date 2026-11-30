//! Shared front-bay TPU floor-liner pocket, watershed basin, and leak-stick mounting geometry.
//!
//! `enclosure-front-bottom` cuts a single uniform flat recessed pocket (`Z = -4.20`, leaving
//! `1.80 mm` solid PET-GF15 above `Z = -6.00`) while keeping every perimeter wall, front corner
//! pillar, core stop, condenser mount/cradle, MQ-6 rail plinth, and the four `Ø12 mm` compressor
//! posts. `enclosure-floor-liner` (`HSM-0590`, 100%-solid Bambu TPU 90A) drops flat into that
//! pocket with `0.30 mm` perimeter clearance, four integral post-sealing collars (`R 8.15 / ID 12.30`),
//! a watertight compound-slope watershed top surface draining to the central-aisle sump
//! (`Z = -3.18`, `1.02 mm` / 5 solid TPU layers), and monolithic support-free leak-stick C-rails.
use crate::catalog::running;
use crate::floor::mq6;
use crate::handholds::{band_x, handhold_y};
use crate::plan::{Graph, Op, P2, Shape};
use crate::shapes::rounded_prism;
use crate::shell;
use crate::spec::Box;
use crate::walls::{corner_column, front_bottom_flank_face};

/// Solid PET-GF15 floor thickness kept under the recessed front-bay liner pocket (mm).
pub const POCKET_FLOOR_THICK: f64 = 1.80;
/// Uniform lateral drop-in slip clearance between the TPU liner and PET-GF pocket walls (mm).
pub const LINER_CLEARANCE: f64 = 0.30;
/// Radial drop-in slip clearance around each Ø12 mm compressor post (mm).
pub const POST_SLIP: f64 = 0.15;
/// Solid wall thickness of each integral TPU post-sealing collar (mm).
pub const POST_COLLAR_WALL: f64 = 2.00;
/// Solid TPU thickness under the sump well: 5 exact layers (0.30 + 4 x 0.18 mm) on Mark2 0.6 nozzle.
pub const SUMP_FLOOR_THICK: f64 = 1.02;
/// Depth of the central-aisle sump pocket below the sump rim (mm).
pub const SUMP_DEPTH: f64 = 0.80;

/// Central-aisle sump well position and dimensions (world mm).
pub const SUMP_CX: f64 = 35.5;
pub const SUMP_CY: f64 = 91.0;
pub const SUMP_W: f64 = 14.0;
pub const SUMP_D: f64 = 22.0;
pub const SUMP_R: f64 = 4.0;
pub const CONE_R0: f64 = 6.5;

/// Zone split boundaries and outer ramp heights (world mm).
pub const COMP_X0: f64 = -70.0;
pub const COMP_X1: f64 = 27.5;
pub const COMP_Y1: f64 = 171.6;
pub const WEST_RAMP_TOP: f64 = 2.00;
pub const EAST_CONE_CAP: f64 = 2.00;
pub const EAST_CONE_SLOPE: f64 = 0.054;
pub const UNDER_COMP_CONE_R1: f64 = 131.7;

/// Leak-stick PCBA (HSM-0589, `hardware/pcb/leak-stick/leak-stick.tsx`) world pose constants:
/// board `(bx, by, bz)` maps to world `(X = 39.25 - bz, Y = 88.40 - bx, Z = STICK_ORIGIN_Z + by)`.
/// Shifted +0.75 mm east toward the stationary condenser so the upper tab clears the vibrating
/// compressor bell by ~2.00 mm while staying ~2.25 mm clear of the condenser.
/// Bottom board edge sits on the `0.30 mm` TPU stand-offs at `Z = pocket_z + 1.02 + 0.30 = -2.88`.
pub const STICK_BACK_X: f64 = 39.25;
pub const STICK_THICK: f64 = 0.80;
pub const STICK_FRONT_X: f64 = STICK_BACK_X - STICK_THICK; // 38.45
pub const STICK_ORIGIN_Y: f64 = 88.40;
pub const STICK_ORIGIN_Z: f64 = 25.12; // -6.00 + 1.80 + 1.02 + 0.30 + 28.00
pub const STICK_SLIP: f64 = 0.15;

/// Recessed flat pocket floor elevation in `enclosure-front-bottom` (world Z, mm).
pub fn pocket_z(b: &Box) -> f64 {
    b.outer[4] + POCKET_FLOOR_THICK
}

/// Top of the solid watertight TPU sump floor (world Z, mm).
pub fn sump_floor_z(b: &Box) -> f64 {
    pocket_z(b) + SUMP_FLOOR_THICK
}

/// Elevation of the sump rim / coaxial cone origin (world Z, mm).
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

/// Exact front-bay footprint between `z0` and `z1`, inset uniformly by `inset` from every
/// perimeter wall, front corner pillar, core corner stop, handhold, condenser aft mount,
/// condenser front slot cradle, and MQ-6 west cradle rail plinth.
pub fn bay_footprint(g: &mut Graph, b: &Box, z0: f64, z1: f64, inset: f64) -> Shape {
    let [fx0, fx1] = front_bottom_flank_face();
    let front_y = b.inner[2];
    let core_y0 = b.pack.core_floor.bounds[2];
    let fridge_x0 = shell::FRIDGE_RELIEFS[0][0];
    let fridge_x1 = shell::FRIDGE_RELIEFS[0][1];
    let fridge_y0 = shell::FRIDGE_RELIEFS[0][4];

    let bay_main = g.box_([fx0 + inset, fx1 - inset, front_y + inset, core_y0 - inset, z0, z1]);
    let bay_fridge = g.box_([
        fridge_x0 + inset,
        fridge_x1 - inset,
        fridge_y0 + inset,
        front_y + inset + 1.0,
        z0,
        z1,
    ]);
    let bay = g.union(bay_main, &[bay_fridge]);

    let cz = [z0 - 1.0, z1 + 1.0];
    let press = running();
    let hand_y0 = handhold_y()[0] - shell::HANDHOLD_WALL;
    let west_hand_cap = band_x(b.inner[0] - shell::WALL, 1.0)[1];
    let east_hand_cap = band_x(b.inner[1] + shell::WALL, -1.0)[1];
    let mut keep_parts = vec![
        // Front-west and front-east corner pillars (with their WALL wrap) plus uniform inset.
        corner_column(g, &b.inner, -1.0, -1.0, shell::WALL + inset, cz),
        corner_column(g, &b.inner, 1.0, -1.0, shell::WALL + inset, cz),
        // Aft handhold walls derived from handhold_frame's exact inner cap and fore face.
        g.box_([fx0 - 1.0, west_hand_cap + inset, hand_y0 - inset, core_y0 + 1.0, cz[0], cz[1]]),
        g.box_([east_hand_cap - inset, fx1 + 1.0, hand_y0 - inset, core_y0 + 1.0, cz[0], cz[1]]),
    ];

    // Core front stop webs (`floor::core_stops`, reaching inboard to |X| = 66.50 at Y = 176.05..182.60).
    for &[cx, cy, r] in &b.pack.core_stops {
        let face = cy - r - press;
        let side = if cx > 0.0 { 1.0 } else { -1.0 };
        let lap = cx - side * r;
        let (x0, x1) = if side > 0.0 { (lap - inset, fx1 + 1.0) } else { (fx0 - 1.0, lap + inset) };
        keep_parts.push(g.box_([x0, x1, face - shell::CORE_STOP_WEB - inset, core_y0 + 1.0, cz[0], cz[1]]));
    }

    // Condenser aft east mount block.
    let (_, cm_y0, cm_y1, ref cm_bosses) = b.pack.cond_mount;
    let cm_x0 = cm_bosses
        .iter()
        .map(|m| m[0])
        .fold(f64::INFINITY, f64::min)
        - shell::MOUNT_BOSS_DIA;
    keep_parts.push(g.box_([cm_x0 - inset, fx1 + 1.0, cm_y0 - inset, cm_y1 + inset, cz[0], cz[1]]));

    // Condenser lower front slot cradle (`cond_cradle` root at floor), carried flush to the east flank.
    for &[face, cx0, cx1, fz0, fz1, declared_root] in &b.pack.cond_cradle {
        let mid_z = (fz0 + fz1) / 2.0;
        if declared_root < b.inner[4] + shell::COND_RAIL_WALL && mid_z < 30.0 {
            let free_y = face + shell::COND_SLOT_GRIP;
            keep_parts.push(g.box_([cx0 - inset, cx1.max(fx1) + inset, front_y - 1.0, free_y + inset, cz[0], cz[1]]));
        }
    }

    // MQ-6 west cradle plinth: one continuous rectangular base spanning both rails so no dead-end
    // alcove cuts between them.
    let mq6_half_y = mq6::PCB_X / 2.0 + press + shell::MQ6_RAIL_WALL;
    for &[sx, sy, _sz] in &b.pack.west_cradle {
        let px1 = sx + mq6::PCB_T / 2.0 + press + shell::MQ6_RAIL_WALL;
        keep_parts.push(g.box_([
            fx0 - 1.0,
            px1 + inset,
            sy - mq6_half_y - inset,
            sy + mq6_half_y + inset,
            cz[0],
            cz[1],
        ]));
    }

    let keep_out = g.union(keep_parts[0], &keep_parts[1..]);
    g.cut(bay, &[keep_out])
}

/// Simplifies `enclosure-front-bottom`'s front bay into one uniform flat recessed pocket at
/// `Z = -4.20` (`1.80 mm` solid PET-GF15 floor above `Z = -6.00`), preserving every wall, corner
/// pillar, core stop, condenser mount/cradle, MQ-6 rail plinth, and the four Ø12 mm compressor posts.
pub fn front_bottom_liner_pocket(g: &mut Graph, piece: Shape, b: &Box) -> Shape {
    let pz = pocket_z(b);
    let pocket_raw = bay_footprint(g, b, pz, b.inner[4] + 0.05, 0.0);
    let mut posts = Vec::new();
    for &[px, py, tip, dia] in &b.pack.floor_bosses {
        posts.push(g.zcyl(dia / 2.0, px, py, b.outer[4], tip + 1.0));
    }
    let pocket = if posts.is_empty() {
        pocket_raw
    } else {
        let post_union = g.union(posts[0], &posts[1..]);
        g.cut(pocket_raw, &[post_union])
    };
    g.cut(piece, &[pocket])
}

/// Monolithic 100%-solid Bambu TPU 90A drop-in front-bay floor basin liner (`HSM-0590`) in world
/// coordinates: flat underside at `Z = -4.20` (zero overhangs, zero supports), compound-slope
/// watershed top draining to the `14 x 22 mm` (`R4`) central-aisle sump (`Z = -3.18`, `1.02 mm`
/// / 5 solid TPU layers), four raised post-sealing collars (`R 8.15 / ID 12.30`), and integral
/// support-free leak-stick C-rails (`Z = -3.18..+26.00`).
pub fn floor_liner(g: &mut Graph, b: &Box) -> Shape {
    let [fx0, fx1] = front_bottom_flank_face();
    let pz = pocket_z(b);
    let sump_z = sump_floor_z(b);
    let rim_z = sump_rim_z(b);
    let floor_top = b.inner[4];
    let front_y = b.inner[2];
    let core_y0 = b.pack.core_floor.bounds[2];
    let fridge_x0 = shell::FRIDGE_RELIEFS[0][0];
    let fridge_x1 = shell::FRIDGE_RELIEFS[0][1];
    let fridge_y0 = shell::FRIDGE_RELIEFS[0][4];
    let aft_skirt_top = b.pack.core_floor.top - 0.30;

    let mask = bay_footprint(g, b, pz, 5.0, LINER_CLEARANCE);

    // 1. Under-compressor recessed cone: rises from Z -2.38 at r = 6.5 mm to Z -0.35 at r = 131.7 mm (1.62%).
    // Carry the flat-height recessed cone smoothly across the full front fridge-relief tongue so no thin
    // teeth appear where COMP_X0/COMP_X1 meet FRIDGE_RELIEFS[0].
    let inner_slope = (floor_top - rim_z) / (UNDER_COMP_CONE_R1 - CONE_R0);
    let inner_cone_air = zcone(g, SUMP_CX, SUMP_CY, [CONE_R0, CONE_R0 + 5.0 / inner_slope], rim_z, 5.0);
    let comp_main = g.box_([COMP_X0, COMP_X1, front_y, COMP_Y1, pz, floor_top]);
    let comp_fridge = g.box_([fridge_x0, fridge_x1, fridge_y0, front_y + 1.0, pz, floor_top]);
    let comp_slab = g.union(comp_main, &[comp_fridge]);
    let comp_zone = g.cut(comp_slab, &[inner_cone_air]);

    // 2. East & aisle coaxial cone (5.40% slope) across X >= 27.5, capped at Z +2.00 (>= 7.0 mm under condenser).
    let outer_cone_air = zcone(g, SUMP_CX, SUMP_CY, [CONE_R0, CONE_R0 + 9.0 / EAST_CONE_SLOPE], rim_z, 9.0);
    let east_slab = g.box_([COMP_X1, fx1, front_y, core_y0, pz, EAST_CONE_CAP]);
    let east_zone = g.cut(east_slab, &[outer_cone_air]);

    // 3. West flank ramp (8.2% east) from Z +2.00 at X -98.20 down to Z -0.35 at X -70.0 (1.0 mm under MQ-6),
    //    carried cleanly aft to `core_y0` so it miters into `aft_skirt` with a single valley crease.
    let west_ramp = g.xz_prism(
        front_y,
        core_y0,
        vec![
            [fx0 + LINER_CLEARANCE, WEST_RAMP_TOP],
            [COMP_X0, floor_top],
            [COMP_X0, pz],
            [fx0 + LINER_CLEARANCE, pz],
        ],
    );

    // 4. Aft core-front skirt (19.1% fore) from Z +1.75 at Y 182.30 down to Z -0.35 at Y 171.6,
    //    spanning clear to the west flank so it meets `west_ramp` cleanly in the aft-west corner.
    let aft_skirt = g.yz_prism(
        fx0,
        COMP_X1,
        vec![
            [COMP_Y1, floor_top],
            [core_y0 - LINER_CLEARANCE, aft_skirt_top],
            [core_y0 - LINER_CLEARANCE, pz],
            [COMP_Y1, pz],
        ],
    );

    let raw_basin = g.union(comp_zone, &[east_zone, west_ramp, aft_skirt]);
    let mut liner = g.intersect(raw_basin, &[mask]);

    // 5. Cut the 14 x 22 mm (R4) sump well down to Z -3.18 (retaining 1.02 mm solid TPU sump floor).
    let sump_well = rounded_prism(g, SUMP_W, SUMP_D, SUMP_R, sump_z, sump_z + 8.0, SUMP_CX, SUMP_CY);
    liner = g.cut(liner, &[sump_well]);

    // 6. Four integral raised post-sealing collars (R 8.15 OD, R 6.15 through-bore, Z -4.20..-0.35).
    let mut collars = Vec::new();
    let mut bores = Vec::new();
    for &[px, py, _tip, dia] in &b.pack.floor_bosses {
        let bore_r = dia / 2.0 + POST_SLIP;
        let collar_r = bore_r + POST_COLLAR_WALL;
        collars.push(g.zcyl(collar_r, px, py, pz, floor_top));
        bores.push(g.zcyl(bore_r, px, py, pz - 1.0, floor_top + 5.0));
    }
    if !collars.is_empty() {
        let collar_u = g.union(collars[0], &collars[1..]);
        let bore_u = g.union(bores[0], &bores[1..]);
        liner = g.union(liner, &[collar_u]);
        liner = g.cut(liner, &[bore_u]);
    }

    // 7. Integral 45-degree self-supporting flexible TPU aft wiper lip across the clear cold-core
    //    front span (`X -65.5..+65.5`, clearing `core_stops` at `|X| = 66.5` by 1.0 mm). Above
    //    `core_floor.top` (`Z +2.05`) it steps aft from `Y 182.30` to `Y 182.58` (`0.02 mm` nominal
    //    CAD clearance to `foam-shell`, yielding ~0.09 mm soft compression against the 0.11 mm
    //    3M 3340 foil tape) so cold-core front-face runoff from the lid scupper rides onto the
    //    TPU basin rather than slipping into the 0.30 mm drop-in pocket clearance.
    let core_top = b.pack.core_floor.top; // 2.05
    let lip_y0 = core_y0 - LINER_CLEARANCE; // 182.30
    let lip_y1 = core_y0 - 0.02;            // 182.58
    let step_z0 = core_top + 0.10;          // 2.15
    let step_z1 = step_z0 + (lip_y1 - lip_y0); // 2.43 (exact 45-degree self-supporting overhang)
    let lip_top = 5.50;
    let aft_wiper = g.yz_prism(
        -65.5,
        65.5,
        vec![
            [lip_y0 - 1.50, 0.80],
            [lip_y0, 0.80],
            [lip_y0, step_z0],
            [lip_y1, step_z1],
            [lip_y1, lip_top],
            [lip_y1 - 0.60, lip_top],
            [lip_y1 - 1.20, lip_top - 0.60],
            [lip_y1 - 1.20, step_z0],
        ],
    );

    // 8. Monolithic support-free TPU 90A leak-stick C-rails rising from the solid sump floor.
    let rails = leak_stick_rails(g, pz, sump_z);
    g.union(liner, &[aft_wiper, rails])
}

/// Monolithic support-free TPU 90A C-rails rising vertically from the liner base (`Z -4.20..+30.00`)
/// to capture the leak-stick PCBA (`X 38.45..39.25, Y 80.40..96.40, Z -2.88..+53.12`) with a
/// 0.15 mm slip fit, 13.70 mm open comb window, 0.30 mm bottom stand-off ledges at `Z -2.88`,
/// fore/aft base buttresses, and 45-degree top lead-in bevels. Zero sump-floor penetrations,
/// zero overhangs, zero supports.
fn leak_stick_rails(g: &mut Graph, rail_z0: f64, sump_z: f64) -> Shape {
    let stop_z = sump_z + 0.30; // -2.88
    let rail_z1 = 30.00;        // clears R1/R2 (Z 31.7) by 1.7 mm and tab step (Z 33.6) by 3.6 mm

    let blade_y0 = STICK_ORIGIN_Y - 8.0; // 80.40
    let blade_y1 = STICK_ORIGIN_Y + 8.0; // 96.40

    let slot_x0 = STICK_FRONT_X - STICK_SLIP; // 38.30
    let slot_x1 = STICK_BACK_X + STICK_SLIP;  // 39.40
    let slot_y0 = blade_y0 - STICK_SLIP;      // 80.25
    let slot_y1 = blade_y1 + STICK_SLIP;      // 96.55

    let west_wall = 1.80; // 3 fused 0.6 mm nozzle walls facing the compressor
    let east_wall = 1.20; // 2 fused 0.6 mm nozzle walls facing the stationary condenser
    let y_wall = 1.80;    // 3 fused 0.6 mm nozzle walls for fore/aft bending stiffness
    let lip = 1.30;       // 2 clean 0.6 mm nozzle walls; window Y 81.55..95.25 (13.70 mm, 1.65 mm clear of comb)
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

    // Fore and aft base buttresses along the open Y aisle to stiffen Shore 90A rail roots.
    let butt_len = 4.00;
    let butt_z1 = 10.00;
    let butt_toe_z = sump_z + 1.00;
    let fore_butt = g.yz_prism(
        outer_x0,
        outer_x1,
        vec![
            [outer_y0 - butt_len, rail_z0],
            [outer_y0, rail_z0],
            [outer_y0, butt_z1],
            [outer_y0 - butt_len, butt_toe_z],
        ],
    );
    let aft_butt = g.yz_prism(
        outer_x0,
        outer_x1,
        vec![
            [outer_y1, rail_z0],
            [outer_y1 + butt_len, rail_z0],
            [outer_y1 + butt_len, butt_toe_z],
            [outer_y1, butt_z1],
        ],
    );

    let rails_raw = g.union(
        fore_back,
        &[
            fore_east, fore_west, fore_stop, aft_back, aft_east, aft_west, aft_stop, fore_butt,
            aft_butt,
        ],
    );

    let bev_h = 1.20;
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
