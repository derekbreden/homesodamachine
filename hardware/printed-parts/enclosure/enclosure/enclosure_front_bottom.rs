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
use hsm_enclosure_quadrants::basin::{
    self, STICK_BACK_X, STICK_FRONT_X, STICK_ORIGIN_Y, STICK_ORIGIN_Z,
};
use hsm_enclosure_quadrants::piece::Build;
use hsm_enclosure_quadrants::rails::z_rail_heads;
use hsm_enclosure_quadrants::seam::seam_fit_reliefs;
use hsm_enclosure_quadrants::vent::{flank_vents, vent_chase};
use hsm_enclosure_quadrants::walls::{lip_underwall, y_lip_channel};
use hsm_enclosure_quadrants::ystacks::y_stacks;
use hsm_enclosure_quadrants::{plan, routes, shell, spec, valves, walls};
use hsm_enclosure_solid::pieces::{keep, payload_with_features as payload, shown};
use hsm_enclosure_solid::plan::{Graph, Shape};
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
    g.scoped("drainage-basin", "Monolithic PET-GF front-bay drainage basin and leak-stick rails", &["leak-stick"], |g| {
        basin::front_bottom_drainage_basin(g, piece, b)
    })
}

/// Populated leak-stick PCBA (HSM-0589) plan in enclosure world coordinates, matching
/// `hardware/pcb/leak-stick/leak-stick.tsx` and verified EasyEDA 3D OBJ bounds.
fn leak_stick_board() -> (Graph, Shape) {
    let mut g = Graph::new();
    // 7-vertex L-shaped 0.80 mm FR4 substrate (X 38.45..39.25, Y 61.90..96.40, Z -2.88..+53.12).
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
