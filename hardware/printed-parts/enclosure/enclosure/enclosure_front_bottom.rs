//! The front-bottom quadrant's files from the declared Box: the front half under the Z joint with
//! its lip, flank skins and the collet plate's feet, the quadrant's features, and its fluted print.
//!
//!     enclosure-front-bottom [--box <declared Box>] [<output directory>]
#[path = "front-bottom/flanks.rs"]
mod flanks;

use anyhow::Result;
use hsm_enclosure_front::front::front_half;
use hsm_enclosure_numbers::field::{Field, Rail};
use hsm_enclosure_numbers::quadrant::Quadrant;
use hsm_enclosure_numbers::{Color, catalog, rear_wall, structure};
use hsm_enclosure_quadrants::handholds::{finish_handholds, handholds};
use hsm_enclosure_quadrants::piece::Build;
use hsm_enclosure_quadrants::rails::z_rail_heads;
use hsm_enclosure_quadrants::seam::seam_fit_reliefs;
use hsm_enclosure_quadrants::shapes::rounded_prism;
use hsm_enclosure_quadrants::vent::{flank_vents, vent_chase};
use hsm_enclosure_quadrants::walls::{front_bottom_flank_face, lip_underwall, y_lip_channel};
use hsm_enclosure_quadrants::ystacks::y_stacks;
use hsm_enclosure_quadrants::{plan, routes, shell, spec, valves, walls};
use hsm_enclosure_solid::pieces::{keep, payload_with_features as payload, shown};
use hsm_enclosure_solid::plan::{Graph, Op, P2, Shape};
use hsm_enclosure_solid::structure::Silhouette;
use hsm_enclosure_solid::{ops, skin};
use spec::Box;
use std::path::Path;

fn main() -> Result<()> {
    let (b, out) = hsm_enclosure_solid::run::arguments("enclosure-front-bottom")?;
    let structure = structure::for_box(&b);
    let silhouette = Silhouette::new(&structure);
    let (field, rail) =
        hsm_enclosure_solid::exterior::presentation(&b, rear_wall::front_plain(&b.outer));
    let rails = [rail];
    let (g, piece) = construction(&b);
    write(
        &out,
        &g,
        piece,
        &silhouette,
        &field,
        &rails,
        catalog::wall_color(),
    )
}

/// Front-bottom's construction: the front half, then its stages in turn.
fn construction(b: &Box) -> (Graph, Shape) {
    let mut g = Graph::new();
    let silhouette = g.silhouette(b.exterior_bounds());
    let half = front_half(&mut g, b, silhouette, Quadrant::FRONT_BOTTOM.z);
    let piece = pipeline(
        &mut g,
        &Build {
            b,
            q: Quadrant::FRONT_BOTTOM,
            silhouette,
            half,
        },
    );
    (g, piece)
}

/// The front half under the Z joint with its lip ring, flank skins and the collet plate's feet,
/// less the lip it gives up across the pump bay; then the shared stages, the Y telescope's
/// channel, the handholds, the route snaps, the Y stacks and the seam reliefs.
fn pipeline(g: &mut Graph, k: &Build) -> Shape {
    let (b, q) = (k.b, k.q);
    let (inner, outer, y_joint) = (&b.inner, &b.outer, b.y_joint);
    let [ox0, ox1, oy0, oy1, oz0, oz1] = b.exterior_bounds();
    let (zj, up) = (q.zj(b), q.up());
    let pack = &b.pack;
    let lower = g.box_([ox0 - 1.0, ox1 + 1.0, oy0 - 1.0, oy1 + 1.0, oz0 - 1.0, zj]);
    let mut piece = g.intersect(k.half, &[lower]);
    let col = g.box_([
        ox0 - 1.0,
        ox1 + 1.0,
        oy0 - 1.0,
        y_joint,
        oz0 - 1.0,
        oz1 + 1.0,
    ]);
    let lip = lip_underwall(g, inner, y_joint, zj);
    let lip = g.intersect(lip, &[col]);
    piece = g.union(piece, &[lip]);
    let skin = flanks::front_bottom_flank_skin(g, inner, y_joint, zj);
    let skin = g.intersect(skin, &[col]);
    piece = g.union(piece, &[skin]);
    let foot = g.scoped("collet-plate-lands", "Collet plate lands", &[], |g| {
        flanks::plate_foot(g, &pack.collet_plate, zj)
    });
    let foot = g.intersect(foot, &[col]);
    piece = g.union(piece, &[foot]);
    let flat = flanks::front_flat_lip_drop(g, inner, zj);
    piece = g.cut(piece, &[flat]);
    let drop = flanks::flank_lip_drop(g, inner, &pack.collet_plate, zj);
    piece = g.cut(piece, &[drop]);
    let heads = g.scoped("z-rails", "Sliding joint rails", &[], |g| z_rail_heads(g, inner, y_joint, zj, q.y));
    piece = g.union(piece, &[heads]);
    piece = g.intersect(piece, &[k.silhouette]);
    piece = g.scoped("seam-band", "Seam band", &[], |g| k.exterior(g, piece));
    piece = g.scoped("equipment-clearances", "Equipment clearance reliefs", &[], |g| k.rises(g, piece));
    let bands = q.bands(b);
    piece = k.floor(g, piece, None);
    piece = g.scoped("vent-chase", "Pressure relief vent chase", &[], |g| vent_chase(g, piece, inner, outer, &b.exterior_bounds(), &pack.vent_chase, bands, up));
    piece = g.scoped("valve-mounts", "Valve mounting trays", &[], |g| valves::valve_trays(g, piece, b, q, bands));
    piece = g.scoped("equipment-clearances", "Equipment clearance reliefs", &[], |g| k.reliefs(g, piece));
    if k.airway_in() {
        piece = g.scoped("condenser-vents", "Condenser ventilation openings", &["condenser+fan"], |g| flank_vents(g, piece, outer, &pack.cond_airway));
    }
    let channel = g.scoped("y-telescope", "Front-back telescope channel", &[], |g| y_lip_channel(g, inner, y_joint));
    piece = g.cut(piece, &[channel]);
    piece = g.scoped("handholds", "Lifting handholds", &[], |g| handholds(g, piece, inner, y_joint, q.y));
    piece = g.scoped("route-snaps", "Tube and cable retaining snaps", &[], |g| routes::apply(g, piece, q));
    piece = g.scoped("y-joint-fasteners", "Front-back joint screw stations", &[], |g| y_stacks(g, piece, inner, k.silhouette, y_joint, q, None));
    piece = g.scoped("handholds", "Lifting handholds", &[], |g| finish_handholds(g, piece, inner));
    piece = g.scoped("joint-fit-reliefs", "Joint fit reliefs", &[], |g| seam_fit_reliefs(g, piece, b, q, &[]));
    piece = g.scoped("drainage-basin", "Front-bay drainage basin and sump", &[], |g| drainage_basin(g, piece, b));
    g.scoped("leak-stick-rails", "Front-bay leak-stick slide-in C-rails", &[], |g| leak_stick_rails(g, piece, b))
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

/// Compound-slope watershed basin in the front bay draining into one plain central-aisle sump well:
/// a 14 x 22 mm (R4) pocket at (X +35.5, Y 91.0, floor Z -4.20, 1.80 mm solid floor above Z -6.00)
/// fed by a 2.44% under-compressor recessed cone, a 5.4% coaxial east/aisle cone, an 8.2% west
/// flank ramp (1.0 mm clear under MQ-6) and a 19.1% aft core-front skirt (0.30 mm below the core seat).
fn drainage_basin(g: &mut Graph, piece: Shape, b: &Box) -> Shape {
    let [fx0, fx1] = front_bottom_flank_face();
    let floor_top = b.inner[4];
    let outer_bot = b.outer[4];
    let front_y = b.inner[2];
    let core_y0 = b.pack.core_floor.bounds[2];
    let fridge_y0 = shell::FRIDGE_RELIEFS[0][4];
    let fridge_x0 = shell::FRIDGE_RELIEFS[0][0];
    let fridge_x1 = shell::FRIDGE_RELIEFS[0][1];

    let sump_cx = 35.5;
    let sump_cy = 91.0;
    let sump_w = 14.0;
    let sump_d = 22.0;
    let sump_r = 4.0;
    let sump_z = outer_bot + 1.80;
    let rim_z = -3.40;
    let cone_r0 = 6.5;

    let comp_x0 = -70.0;
    let comp_x1 = 27.5;
    let comp_y1 = 171.6;
    let west_ramp_top = 2.00;
    let aft_skirt_top = b.pack.core_floor.top - 0.30;

    // Front-bay interior mask, clear of the outer walls, handhold pockets and the cold-core seat.
    let hh_w = g.box_([fx0 - 1.0, fx0 + 4.9, 173.8, core_y0 + 1.0, outer_bot - 0.5, 25.0]);
    let hh_e = g.box_([fx1 - 4.9, fx1 + 1.0, 173.8, core_y0 + 1.0, outer_bot - 0.5, 25.0]);
    let handholds = g.union(hh_w, &[hh_e]);
    let bay_main = g.box_([fx0 + 0.05, fx1 - 0.05, front_y, core_y0 - 0.05, outer_bot + 0.2, 5.0]);
    let bay_fridge = g.box_([fridge_x0 + 0.05, fridge_x1 - 0.05, fridge_y0, front_y + 1.0, outer_bot + 0.2, 5.0]);
    let bay_box = g.union(bay_main, &[bay_fridge]);
    let bay_mask = g.cut(bay_box, &[handholds]);

    // Existing floor mounts and elevated slots preserved untouched.
    let (_, cm_y0, cm_y1, ref cm_bosses) = b.pack.cond_mount;
    let cm_x0 = cm_bosses
        .iter()
        .map(|m| m[0])
        .fold(f64::INFINITY, f64::min)
        - shell::MOUNT_BOSS_DIA;
    let mut keep_parts = vec![
        g.box_([cm_x0, fx1 + 0.5, cm_y0, cm_y1, outer_bot, 12.0]),
        g.box_([fx0 - 0.5, -78.0, 172.0, core_y0 + 1.0, outer_bot, 25.0]),
        g.box_([78.0, fx1 + 0.5, 172.0, core_y0 + 1.0, outer_bot, 25.0]),
        g.box_([40.0, fx1 + 0.5, front_y - 0.5, front_y + 8.0, 2.0, 18.0]),
        g.box_([89.5, fx1 + 0.5, front_y - 0.5, 28.0, 2.0, 14.0]),
        g.box_([fx0 - 0.5, -78.0, 34.5, 74.0, west_ramp_top + 0.1, 25.0]),
        g.box_([fx0 - 0.5, fx0 + 4.5, 80.0, 100.0, 2.5, 18.0]),
    ];
    for &[px, py, tip, dia] in &b.pack.floor_bosses {
        let collar_r = (dia / 2.0 + 2.0).max(8.0);
        keep_parts.push(g.zcyl(collar_r, px, py, outer_bot, tip + 1.4));
    }
    let keep_out = g.union(keep_parts[0], &keep_parts[1..]);

    // 1. Under-compressor recessed cone (2.44% / 1.40 deg) from Z -3.40 at r = 6.5 mm to Z -0.35 at r = 131.7 mm.
    let inner_slope = (floor_top - rim_z) / (131.7 - cone_r0);
    let inner_cone_air = zcone(g, sump_cx, sump_cy, [cone_r0, cone_r0 + 5.0 / inner_slope], rim_z, 5.0);

    // 2. East & aisle coaxial cone (5.40% / 3.09 deg) from Z -3.40 at r = 6.5 mm across X >= 27.5.
    let outer_slope = 0.054;
    let outer_cone_air = zcone(g, sump_cx, sump_cy, [cone_r0, cone_r0 + 9.0 / outer_slope], rim_z, 9.0);

    let east_box = g.box_([comp_x1, fx1 - 0.05, front_y, core_y0 - 0.05, -4.5, 4.0]);
    let east_in = g.intersect(east_box, &[bay_mask]);
    let east_zone = g.cut(east_in, &[keep_out]);

    let east_hi_box = g.box_([comp_x1, fx1 - 0.05, front_y, core_y0 - 0.05, floor_top - 0.25, 4.0]);
    let east_hi = g.intersect(east_zone, &[east_hi_box]);
    let east_add = g.cut(east_hi, &[outer_cone_air]);

    let east_lo_box = g.box_([comp_x1, fx1 - 0.05, front_y, core_y0 - 0.05, -4.5, floor_top + 0.05]);
    let east_lo = g.intersect(east_zone, &[east_lo_box]);
    let east_cut = g.intersect(east_lo, &[outer_cone_air]);

    let west_box = g.box_([comp_x0, comp_x1, fridge_y0, comp_y1, -4.5, floor_top + 0.05]);
    let west_in = g.intersect(west_box, &[bay_mask]);
    let west_clear = g.cut(west_in, &[keep_out]);
    let west_cut = g.intersect(west_clear, &[inner_cone_air]);

    // 3. West flank ramp (8.2% east) and aft core-front skirt (19.1% fore), solid down to Z -6.00.
    let west_prism = g.xz_prism(
        front_y,
        172.0,
        vec![
            [fx0 + 0.05, west_ramp_top],
            [comp_x0, floor_top],
            [comp_x0, floor_top - 0.25],
            [fx0 + 0.05, floor_top - 0.25],
        ],
    );
    let west_ramp_in = g.intersect(west_prism, &[bay_mask]);
    let west_ramp = g.cut(west_ramp_in, &[keep_out]);

    let aft_prism = g.yz_prism(
        -78.0,
        comp_x1,
        vec![
            [comp_y1, floor_top],
            [core_y0 - 0.05, aft_skirt_top],
            [core_y0 - 0.05, floor_top - 0.25],
            [comp_y1, floor_top - 0.25],
        ],
    );
    let aft_skirt_in = g.intersect(aft_prism, &[bay_mask]);
    let aft_skirt = g.cut(aft_skirt_in, &[keep_out]);

    // 4. Plain central-aisle sump pocket (14 x 22 mm, R4, floor Z -4.20).
    let sump_well = rounded_prism(g, sump_w, sump_d, sump_r, sump_z, sump_z + 8.0, sump_cx, sump_cy);

    let adds_raw = g.union(east_add, &[west_ramp, aft_skirt]);
    let adds = g.cut(adds_raw, &[sump_well]);
    let piece = g.union(piece, &[adds]);
    g.cut(piece, &[west_cut, east_cut, sump_well])
}

/// Leak-stick PCBA (HSM-0589, `hardware/pcb/leak-stick/leak-stick.tsx`) world pose constants:
/// board (bx, by, bz) maps to world (X = 38.50 - bz, Y = 88.40 - bx, Z = 24.10 + by).
const STICK_BACK_X: f64 = 38.50;
const STICK_THICK: f64 = 0.80;
const STICK_FRONT_X: f64 = STICK_BACK_X - STICK_THICK; // 37.70 (component face points -X west)
const STICK_ORIGIN_Y: f64 = 88.40;
const STICK_ORIGIN_Z: f64 = 24.10;
const STICK_SLIP: f64 = 0.15;

/// Integral support-free PET-GF C-rails rising vertically from the sump floor/rim (`Z -4.20..+26.00`)
/// to capture the leak-stick PCBA (`X 37.70..38.50, Y 80.40..96.40, Z -3.90..+52.10`) with a
/// 0.15 mm uniform slip fit, 13.80 mm open central comb window, 0.30 mm bottom stand-off ledges
/// at Z -3.90, and 45-degree top lead-in bevels. Zero overhangs and zero added print supports.
fn leak_stick_rails(g: &mut Graph, piece: Shape, b: &Box) -> Shape {
    let sump_z = b.outer[4] + 1.80; // -4.20
    let rail_z0 = sump_z - 0.30;    // fuses cleanly into solid floor under sump
    let stop_z = sump_z + 0.30;     // -3.90 (bottom stop shelf for board edge)
    let rail_z1 = 26.00;            // clears R1/R2 (Z 30.7) by 4.7 mm and tab step (Z 32.6) by 6.6 mm

    let blade_y0 = STICK_ORIGIN_Y - 8.0; // 80.40
    let blade_y1 = STICK_ORIGIN_Y + 8.0; // 96.40

    let slot_x0 = STICK_FRONT_X - STICK_SLIP; // 37.55
    let slot_x1 = STICK_BACK_X + STICK_SLIP;  // 38.65
    let slot_y0 = blade_y0 - STICK_SLIP;      // 80.25
    let slot_y1 = blade_y1 + STICK_SLIP;      // 96.55

    let wall = 1.50;                          // 4 nozzle perimeters (0.4 mm nozzle)
    let lip = 1.25;                           // overlaps board edge by 1.10 mm; window Y 81.50..95.30 (13.80 mm)
    let outer_x0 = slot_x0 - wall;            // 36.05 (clears compressor X 33.8 by 2.25 mm)
    let outer_x1 = slot_x1 + wall;            // 40.15 (clears condenser X 41.50 by 1.35 mm)
    let outer_y0 = slot_y0 - wall;            // 78.75 (fuses into fore sump rim wall)
    let outer_y1 = slot_y1 + wall;            // 98.05 (leaves 7.55 mm west & 2.35 mm east sump drain lanes)
    let win_y0 = slot_y0 + lip;               // 81.50 (clears C_sense/C_ref Y 83.20 by 1.70 mm)
    let win_y1 = slot_y1 - lip;               // 95.30 (clears C_sense/C_ref Y 93.20 by 1.70 mm)

    // Fore C-rail (wraps Y 80.25 edge) + aft C-rail (wraps Y 96.55 edge) — pure vertical extrusion.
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

    // 45-degree top lead-in bevels (Z 24.8..26.0) flaring both slot faces outward for blind drop-in.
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
    let rails = g.cut(rails_raw, &[x_lead, y_lead]);
    g.union(piece, &[rails])
}

/// Populated leak-stick PCBA (HSM-0589) plan in enclosure world coordinates, matching
/// `hardware/pcb/leak-stick/leak-stick.tsx` and verified EasyEDA 3D OBJ bounds.
fn leak_stick_board() -> (Graph, Shape) {
    let mut g = Graph::new();
    // 7-vertex L-shaped 0.80 mm FR4 substrate (X 37.70..38.50, Y 61.90..96.40, Z -3.90..+52.10).
    let fr4 = g.yz_prism(
        STICK_FRONT_X,
        STICK_BACK_X,
        vec![
            [STICK_ORIGIN_Y + 8.0, STICK_ORIGIN_Z - 28.0],
            [STICK_ORIGIN_Y - 8.0, STICK_ORIGIN_Z - 28.0],
            [STICK_ORIGIN_Y - 8.0, STICK_ORIGIN_Z + 8.5],
            [STICK_ORIGIN_Y - 11.0, STICK_ORIGIN_Z + 11.5],
            [STICK_ORIGIN_Y - 26.5, STICK_ORIGIN_Z + 11.5],
            [STICK_ORIGIN_Y - 26.5, STICK_ORIGIN_Z + 28.0],
            [STICK_ORIGIN_Y + 8.0, STICK_ORIGIN_Z + 28.0],
        ],
    );
    // U1 (Nexperia 74HC132D, C5601): 8.60 x 6.01 x 2.00 mm at bx=+0.5, by=+13.5.
    let u1_y = STICK_ORIGIN_Y - 0.5;
    let u1_z = STICK_ORIGIN_Z + 13.5;
    let u1 = g.box_([
        STICK_FRONT_X - 2.00,
        STICK_FRONT_X + 0.05,
        u1_y - 4.30,
        u1_y + 4.30,
        u1_z - 3.00,
        u1_z + 3.00,
    ]);
    // J1 (Megastar ZX-XH2.54-4PWT, C7429673): 15.00 x 10.50 x 6.20 mm at bx=+17.5, by=+21.0.
    let j1_y = STICK_ORIGIN_Y - 17.5;
    let j1_z = STICK_ORIGIN_Z + 21.0;
    let j1 = g.box_([
        STICK_FRONT_X - 6.20,
        STICK_FRONT_X + 0.05,
        j1_y - 7.50,
        j1_y + 7.50,
        j1_z - 5.25,
        j1_z + 5.25,
    ]);
    // 0603 passives (R1..R6, C1: 1.60 x 0.80 x 0.55 mm) & SOD-923 TVS (D1, D2: 1.00 x 0.60 x 0.42 mm).
    let mut parts = vec![u1, j1];
    for &(bx, by, h) in &[
        (-1.8, 6.6, 0.55),
        (2.4, 6.6, 0.55),
        (-3.3, 20.2, 0.85),
        (2.8, 19.8, 0.55),
        (6.8, 18.8, 0.55),
        (6.8, 22.2, 0.55),
        (6.8, 25.4, 0.55),
    ] {
        let py = STICK_ORIGIN_Y - bx;
        let pz = STICK_ORIGIN_Z + by;
        parts.push(g.box_([STICK_FRONT_X - h, STICK_FRONT_X + 0.05, py - 0.80, py + 0.80, pz - 0.40, pz + 0.40]));
    }
    for &(bx, by) in &[(13.75, 13.4), (16.25, 13.4)] {
        let py = STICK_ORIGIN_Y - bx;
        let pz = STICK_ORIGIN_Z + by;
        parts.push(g.box_([STICK_FRONT_X - 0.42, STICK_FRONT_X + 0.05, py - 0.50, py + 0.50, pz - 0.30, pz + 0.30]));
    }
    let board = g.union(fr4, &parts);
    (g, board)
}

/// The quadrant's STEP and fine model, its fluted print, and the companion leak-stick PCBA model.
fn write(
    dir: &Path,
    g: &Graph,
    result: Shape,
    silhouette: &Silhouette,
    field: &Field,
    rails: &[Rail],
    color: Color,
) -> Result<()> {
    let name = "enclosure-front-bottom";
    let (solid, core, band) = hsm_enclosure_solid::pieces::separated(g, result, silhouette)?;
    let (step, _) = shown(dir, name, &solid, color)?;
    let printed_core = hsm_enclosure_solid::cache::retained(
        "front-bottom print surface",
        include_bytes!("enclosure_front_bottom.rs"),
        &core,
        &(field, rails),
        || ops::print_solid(&skin::flute_solid(&core.simplified()?, field, rails, &[])?),
    )?;
    let printed = hsm_enclosure_solid::pieces::join_band(&ops::manifold(&printed_core)?, &band)?;
    let (stl, identities) = ops::print_stl_with_features(&printed);
    keep(&dir.join(format!("{name}.stl")), &stl)?;
    payload(dir, name, color, &stl, &step, None, Some(identities))?;

    // Companion populated leak-stick PCBA solid (HSM-0589) in enclosure world coordinates.
    let stick_color: Color = [0.11, 0.11, 0.12];
    let (stick_g, stick_shape) = leak_stick_board();
    let [stick] = hsm_enclosure_solid::pieces::solids(&stick_g, [stick_shape], None)?;
    hsm_kernel::part::write_shown(
        dir,
        "leak-stick-board",
        &[hsm_kernel::Body {
            name: "leak-stick-board",
            color: Some(stick_color),
            solid: &stick,
        }],
    )?;
    Ok(())
}
