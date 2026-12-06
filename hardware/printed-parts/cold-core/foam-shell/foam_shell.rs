//! The foam shell's files: the PET-GF casing the cold core is potted in, with the reservoirs'
//! lipped stands, the carbonator's support ring, the clamp screws' hosts and bores,
//! and the passages lines leave it by. It writes the STEP, the model and the STL that prints, the
//! payload the page draws, cut from that STL, and the copper feed-throughs the whole-machine
//! program places the evaporator's tails at.
//!
//!     foam-shell [<output directory>]
use anyhow::{Context, Result, anyhow, bail, ensure};
use hsm_carbonator_numbers as carbonator;
use hsm_cold_core_catalog as catalog;
use hsm_cold_core_interface as core;
use hsm_cold_core_layout::{b_fill, cap, routes};
use hsm_foam_shell_numbers as numbers;
use hsm_kernel::math::{TAU, acos, cos, sin, tan};
use hsm_kernel::part::write_printed;
use hsm_kernel::*;
use hsm_print_payload as presentation;
use serde_json::{Value, json};
use sha2::{Digest, Sha256};
use std::path::PathBuf;
#[path = "../nameplate_clearance.rs"]
mod nameplate_clearance;

const NAME: &str = "foam-shell";
const OUTPUT: &str = "hardware/printed-parts/cold-core/foam-shell";

fn main() -> Result<()> {
    let mut args = std::env::args_os().skip(1);
    let out = args.next().map(PathBuf::from).unwrap_or_else(|| PathBuf::from(OUTPUT));
    if args.next().is_some() {
        bail!("usage: foam-shell [<output directory>]");
    }
    hsm_kernel::reads::begin();
    std::fs::create_dir_all(&out)?;
    let shell = build()?;
    let colour = numbers::colour().linear;
    let mut written = write_printed(&out, NAME, &[Body { name: NAME, color: Some(colour), solid: &shell }])?;
    // The payload is cut from the print this run has just written, and names the STEP beside it.
    let own = |file: &str| std::fs::read(out.join(file)).with_context(|| format!("reading back {file}"));
    let payload = payload(&own(&format!("{NAME}.step"))?, &own(&format!("{NAME}.stl"))?, colour)?;
    let files = [(format!("{NAME}.step.mesh"), payload), (format!("{NAME}.numbers.json"), copper_feed_throughs())];
    for (file, bytes) in &files {
        keep(&out.join(file), bytes)?;
        written["files"].as_array_mut().context("the files written")?.push(Value::from(file.as_str()));
    }
    for (name, side) in [("pour-rail-left", 1.), ("pour-rail-right", -1.)] {
        let fits = catalog::fits();
        // The continuous top face goes on the bed. The arms and tapered feet grow upwards.
        let rail = pour_rail(side, &fits)?.translate(v3(0., 0., -core::pour_rail_top(&fits)))
            .rotate(V3::ZERO, V3::X, 180.);
        let part = hsm_kernel::part::write_part(&out, name, &[Body { name, color: Some(colour), solid: &rail }])?;
        written["files"].as_array_mut().context("shell and fixture files")?
            .extend(part["files"].as_array().context("rail files")?.iter().cloned());
    }
    println!("{written}");
    Ok(())
}

/// The payload the page draws: the print's triangles reduced to the viewer's tolerance and creased
/// at its angle, named and coloured as the shell and bound to the STEP whose bytes are `step`.
fn payload(step: &[u8], stl: &[u8], colour: [f64; 3]) -> Result<Vec<u8>> {
    let src = format!("{:x}", Sha256::digest(step));
    let (mesh, _) = presentation::weld(stl)?;
    let cut = presentation::cut(
        &mesh,
        None,
        presentation::Request {
            name: json!(NAME),
            color: json!(colour),
            src: &src,
            crease_deg: presentation::CREASE_DEG,
            deflection_ratio: presentation::LINEAR_DEFLECTION_RATIO,
            preserve: false,
            unknown: false,
            check: false,
        },
    )?;
    Ok(cut.payload)
}

/// The copper feed-throughs by name and axis point, as the whole-machine program reads them.
fn copper_feed_throughs() -> Vec<u8> {
    let stations = numbers::copper_stations();
    let names: Vec<&str> = stations.iter().map(|s| s.name).collect();
    let origins: Vec<[f64; 3]> = stations.iter().map(|s| s.origin).collect();
    let file = json!({"copper_names": names, "copper_origins": origins});
    format!("{file:#}\n").into_bytes()
}

/// `bytes` at `path`, unless the file holds them already; any other lands whole, by a rename.
fn keep(path: &std::path::Path, bytes: &[u8]) -> Result<()> {
    if std::fs::read(path).is_ok_and(|held| held == bytes) {
        return Ok(());
    }
    let file = path.file_name().and_then(|f| f.to_str()).ok_or_else(|| anyhow!("no file name in {}", path.display()))?;
    let tmp = path.with_file_name(format!(".{file}.{}.{file}", std::process::id()));
    std::fs::write(&tmp, bytes).with_context(|| format!("writing {}", tmp.display()))?;
    std::fs::rename(&tmp, path).with_context(|| format!("renaming onto {}", path.display()))
}

fn box3(x: (f64, f64), y: (f64, f64), z: (f64, f64)) -> Solid {
    Solid::cuboid(
        v3(x.0.min(x.1), y.0.min(y.1), z.0.min(z.1)),
        v3(x.0.max(x.1), y.0.max(y.1), z.0.max(z.1)),
    )
}

/// Five supports carry one reservoir by its floor. Their vertical lips locate the
/// flat end, both sides and the curved face, with open foam paths between them.
fn reservoir_stands(fits: &core::Fits) -> Result<Solid> {
    let floor = core::SHELL_FLOOR_Z + core::FLOOR_THICKNESS;
    let seat = core::BAG_POCKET_FLOOR_TOP_Z + fits.running;
    let lip = seat + 4.;
    let far = core::BAG_POCKET_FAR_INNER_X;
    let side = core::BAG_POCKET_Y_INNER_MAX;
    let mut stock = Vec::new();
    for hand in [-1., 1.] {
        // The flat end's stops straddle the reed stick (|Y| <= 42.5) and stop short of the
        // nearest M5 boss cylinder (|Y| >= 50.2) so the locating lips leave zero boss slivers.
        stock.push(box3((117.5, far + 3.2), (hand * 43., hand * 59.), (floor, seat)));
        stock.push(box3((far, far + 3.2), (hand * 43., hand * 49.5), (seat, lip)));
        stock.push(box3((60.8, 82.), (hand * 51.5, hand * (side + 3.2)), (floor, seat)));
        stock.push(box3((64., 82.), (hand * side, hand * (side + 3.2)), (seat, lip)));
    }
    let centre = box3((75.8, 92.), (-13., 13.), (floor, seat));
    let nose = box3((75.8, 92.), (-13., 13.), (seat, lip));
    let arc = Plane::XY.at(v3(0., 0., seat)).cylinder(core::POCKET_CENTERWARD_ARC_OUTER_RADIUS, lip - seat)?;
    stock.push(centre);
    stock.push(nose.intersect(&arc)?);
    Solid::union_all(&stock)
}

/// One removable wall-mounted rail. Four screws bear on the wall bosses.
/// Two fingers at each end reach across the cap skirt directly above the floor stands.
fn pour_rail(side: f64, fits: &core::Fits) -> Result<Solid> {
    let wall = core::foam_shell_rim_z(fits);
    let top = core::pour_rail_top(fits);
    let arm = wall + 3.4;
    let cap = core::BAG_POCKET_WALLS_TOP_Z - fits.running;
    let spine = 87.9;
    let mut stock = vec![box3((-core::BOSS_WALL_X, core::BOSS_WALL_X),
                              (side * 83.55, side * 92.25), (wall, top))];
    let mut holes = Vec::new();
    for ([x, y], face) in core::attachment_stations() {
        if y * side <= 0. { continue; }
        let at = Plane::XY.at(v3(x, y, wall));
        stock.push(at.cylinder(core::SCREW_GUARD_DIAMETER / 2., top - wall)?);
        holes.push(at.cylinder(core::screw_clearance_radius(fits), top - wall)?);
        if face == "x" {
            stock.push(box3((x - 5.7, x + 5.7), (y, side * spine), (wall, top)));
            stock.push(Plane::XY.at(v3(x, side * spine, wall)).cylinder(5.7, top - wall)?);
        }
    }
    for x in [-126.2, -63.591, 63.591, 126.2] {
        let y = 54.5 * side;
        stock.push(box3((x - 4.1, x + 4.1), (y, side * spine), (arm, top)));
        stock.push(Plane::XY.at(v3(x, y, arm)).cylinder(4.1, top - arm)?);
        // The offset rear M5 boss passes beside this stem below the rim.
        stock.push(Solid::cone(v3(x, y, cap), V3::Z, 2.45, 3.0, wall - cap)?);
        stock.push(Solid::cone(v3(x, y, wall), V3::Z, 3.0, 4.1, arm - wall)?);
    }
    let endcap_top = carbonator::TOP_PLATE_Z[1];
    let arm_r = numbers::CARBONATOR_HOLD_DOWN_TOP_RADIUS;
    let tip_r = numbers::CARBONATOR_HOLD_DOWN_TIP_RADIUS;
    for [x, y] in numbers::CARBONATOR_HOLD_DOWN_STATIONS {
        if y * side <= 0. { continue; }
        stock.push(box3((x - arm_r, x + arm_r), (y, side * spine), (wall, top)));
        stock.push(Plane::XY.at(v3(x, y, wall)).cylinder(arm_r, top - wall)?);
        stock.push(Solid::cone(v3(x, y, endcap_top), V3::Z, tip_r, arm_r, wall - endcap_top)?);
    }
    if side > 0. {
        // Carry material around the water inlet where it passes the left rail.
        let course = [v2(81.5, 92.25), v2(89.5, 98.1), v2(102.8, 98.1),
                      v2(110.6, 92.25), v2(110.6, spine), v2(81.5, spine)];
        stock.push(Plane::XY.at(v3(0., 0., wall)).extrude(&Profile::polygon(&course), top - wall)?);
        holes.push(Plane::XY.at(v3(96.2, 82.48, wall)).cylinder(7., top - wall)?);
    }
    Solid::union_all(&stock)?.cut_all(&holes)
}

/// The ring the carbonator stands on, with its pour slots cut through it; each slot's sides lie on
/// the ring's own radii.
fn support_ring() -> Result<Solid> {
    let (inner, outer) = (numbers::SUPPORT_RING_INNER_RADIUS, numbers::SUPPORT_RING_OUTER_RADIUS);
    let (z0, z1) = (numbers::SUPPORT_RING_BOTTOM_Z, numbers::SUPPORT_RING_TOP_Z);
    let section = |a, b| Profile::polygon(&[v2(a, z0), v2(b, z0), v2(b, z1), v2(a, z1)]);
    let mut ring = Plane::XZ.revolve(&section(inner, outer), 360.0, v2(0.0, 0.0), v2(0.0, 1.0))?;
    let margin = numbers::SLOT_RADIAL_MARGIN;
    let slot = Plane::XZ.revolve(
        &section(inner - margin, outer + margin),
        numbers::SLOT_ANGULAR_WIDTH,
        v2(0.0, 0.0),
        v2(0.0, 1.0),
    )?;
    for [start, _] in numbers::slot_spans() {
        ring = ring.cut(&slot.rotate(V3::ZERO, v3(0.0, 0.0, 1.0), start))?;
    }
    Ok(ring)
}

/// A route's corners joined by straight legs and arcs of radius `bend` at each corner, each arc
/// shrunk where two corners' arcs would overlap on the leg between them.
fn rounded_path(points: &[V3], bend: f64) -> Result<Path> {
    ensure!(points.len() >= 2, "a route has at least two points");
    let mut v = vec![points[0]];
    for &p in &points[1..] {
        if (p - v[v.len() - 1]).norm() < 1e-9 {
            continue;
        }
        if v.len() >= 2 {
            let (a, b) = (v[v.len() - 2], v[v.len() - 1]);
            if (b - a).unit().cross((p - b).unit()).norm() < 1e-9 {
                *v.last_mut().unwrap() = p;
                continue;
            }
        }
        v.push(p);
    }
    let count = v.len();
    let mut half = vec![0.0; count];
    let mut radii = vec![0.0; count];
    for i in 1..count - 1 {
        half[i] = acos((v[i - 1] - v[i]).unit().dot((v[i + 1] - v[i]).unit()).clamp(-1.0, 1.0)) / 2.0;
        radii[i] = bend;
    }
    for _ in 0..64 {
        let setback: Vec<f64> =
            (0..count).map(|i| if half[i] > 1e-9 { radii[i] / tan(half[i]) } else { 0.0 }).collect();
        let mut worst: f64 = 1.0;
        for i in 0..count - 1 {
            let (leg, want) = ((v[i + 1] - v[i]).norm(), setback[i] + setback[i + 1]);
            if want > leg {
                worst = worst.min(leg / want);
            }
        }
        if worst >= 1.0 - 1e-12 {
            break;
        }
        for r in &mut radii[1..count - 1] {
            *r *= worst * 0.999;
        }
    }
    let mut path = Path::new(v[0]);
    let mut tail = v[0];
    for i in 1..count - 1 {
        let (u, w) = ((v[i - 1] - v[i]).unit(), (v[i + 1] - v[i]).unit());
        let setback = radii[i] / tan(half[i]);
        let (enter, leave) = (v[i] + u * setback, v[i] + w * setback);
        let centre = v[i] + (u + w).unit() * (radii[i] / sin(half[i]));
        let mid = centre + (v[i] - centre).unit() * radii[i];
        if (enter - tail).norm() > 1e-7 {
            path = path.line_to(enter);
        }
        path = path.arc_through(mid, leave)?;
        tail = leave;
    }
    if (v[count - 1] - tail).norm() > 1e-7 {
        path = path.line_to(v[count - 1]);
    }
    Ok(path)
}

/// The PRV vent's corridor: the line's clearance bore swept along its route, out of the shroud,
/// down the west lane and out through the +Y flank.
fn vent() -> Result<Solid> {
    let points: Vec<V3> = routes::prv_vent().into_iter().map(V3::from).collect();
    let path = rounded_path(&points, routes::bend_radius())?;
    let radius = core::PORT_HOLE_RADIUS;
    // The swept bend combines the path's and section's chord errors. Bisect each path
    // interval on the same circular arc so their combined error stays within LINEAR.
    let mut fine = Path::new(points[0]);
    for leg in &path.legs {
        match *leg {
            Leg::Line { b, .. } => fine = fine.line_to(b),
            Leg::Arc { a, b, c, d, turn } => {
                let count = 2
                    * ((hsm_kernel::rule::ring_count((a - c).norm() + radius) as f64 * turn / TAU - 1e-9).ceil()
                        as usize)
                        .max(1);
                let v = a - c;
                for i in 1..=count {
                    let angle = turn * i as f64 / count as f64;
                    let end = if i == count {
                        b
                    } else {
                        c + v * cos(angle) + d.cross(v) * sin(angle) + d * (d.dot(v) * (1.0 - cos(angle)))
                    };
                    fine = fine.arc_center(c, end, d)?;
                }
            }
            Leg::Curve { .. } => bail!("the vent's route runs in straight and circular legs"),
        }
    }
    let normal = match path.legs.first().context("the vent's route has a leg")? {
        Leg::Line { a, b } => (*b - *a).unit(),
        Leg::Arc { a, c, d, .. } => d.cross(*a - *c).unit(),
        Leg::Curve { .. } => bail!("the vent's route runs in straight and circular legs"),
    };
    let (_, x, _) = hsm_kernel::rule::plane_frame(normal);
    Plane::new(points[0], x, normal)?.sweep(&Profile::circle(v2(0.0, 0.0), radius), &fine)
}

/// The enclosure's frame carried into the shell's, from the cap lid's pose.
fn world_to_shell() -> Affine {
    let origin = cap::world_to_shell([0.; 3]);
    let axis = |a: [f64; 3]| {
        let p = cap::world_to_shell(a);
        v3(p[0] - origin[0], p[1] - origin[1], p[2] - origin[2])
    };
    Affine::from_columns(axis([1., 0., 0.]), axis([0., 1., 0.]), axis([0., 0., 1.]), V3::from(origin))
}

/// Reservoir B's fill tube's channel air where the top cap's cup meets the shell: the cap's
/// channel, run in level from the cap's front face and turned down on its bend, with the lead-in
/// at each mouth and its roof's print allowance, carried into the shell's frame.
fn b_fill_air() -> Result<Solid> {
    let passage = b_fill::passage();
    let (bend, centre, radius) = (b_fill::BEND_RADIUS, b_fill::CHANNEL_CENTRE, b_fill::CHANNEL_RADIUS);
    let inlet = passage.inlet_leg();
    let section = Profile::circle(v2(bend, centre), radius);
    let turn = Plane::XZ.revolve(&section, 90.0, v2(0.0, 0.0), v2(0.0, 1.0))?;
    let mut channel = turn.union(&Plane::XZ.extrude(&section, inlet)?)?;
    let (start_y, end_y) = (-b_fill::MOUTH_OVERRUN, b_fill::MOUTH + b_fill::MOUTH_MERGE);
    let mouth = Solid::cone(
        v3(bend, start_y, centre),
        V3::Y,
        radius + b_fill::MOUTH + b_fill::MOUTH_OVERRUN,
        radius - b_fill::MOUTH_MERGE,
        end_y - start_y,
    )?;
    channel = channel.union(&mouth.translate(v3(0.0, -inlet, 0.0)))?.union(&mouth.mirror(V3::ZERO, v3(1.0, -1.0, 0.0)))?;
    let end = passage.bend_end;
    channel = channel.rotate(V3::ZERO, V3::Y, -90.0).translate(v3(end[0] + centre, end[1] - bend, end[2]));
    channel = channel.union(&channel.translate(v3(0.0, 0.0, passage.roof_allowance)))?;
    Ok(channel.transformed(&world_to_shell()))
}

/// The clamp screws' hosts: a column round each station, webbed to the outer wall it stands on,
/// trimmed to the casing's footprint.
fn attachment_hosts(height: f64, radius: f64) -> Result<Solid> {
    let (width, depth) = (core::OUTER_SHELL_X_LENGTH, core::OUTER_SHELL_Y_LENGTH);
    let footprint = Plane::XY.extrude(
        &Profile::new(Loop::rounded_rect(v2(0.0, 0.0), width, depth, core::CORNER_ROUND_RADIUS)?),
        height,
    )?;
    let stations = core::attachment_stations();
    let mut hosts = vec![];
    for ([x, y], _) in &stations {
        hosts.push(Plane::XY.at(v3(*x, *y, 0.0)).cylinder(radius, height)?);
    }
    for &([x, y], wall) in &stations {
        hosts.push(match wall {
            "y" => box3((x - radius, x + radius), (y, y.signum() * depth / 2.0), (0.0, height)),
            "x" => box3((x, x.signum() * width / 2.0), (y - radius, y + radius), (0.0, height)),
            other => bail!("a clamp station stands on the x or the y wall, not {other:?}"),
        });
    }
    Solid::union_all(&hosts)?.intersect(&footprint)
}

/// A cutter at every clamp station, made by `cutter` at the station's plan point.
fn at_stations(cutter: impl Fn(f64, f64) -> Result<Solid>) -> Result<Vec<Solid>> {
    core::attachment_stations().iter().map(|([x, y], _)| cutter(*x, *y)).collect()
}

/// The walls that close the rear nameplate's insert recesses off from the foam. One that ends
/// beside a clamp host, nearer than a wall and with its inner corner outside the host, runs on to
/// the host's axis, so its end is inside the host.
fn closing_walls(recesses: &[nameplate_clearance::Clearance], host_radius: f64) -> Vec<Solid> {
    let mut walls = vec![];
    for recess in recesses {
        let b = recess.stock.bounds();
        for ([x, y], wall) in core::attachment_stations() {
            if wall != "x" || x * (b.min.x + b.max.x) <= 0. || (b.min.y..=b.max.y).contains(&y) {
                continue;
            }
            let end = if y < b.min.y { b.min.y } else { b.max.y };
            let corner = if x > 0. { b.min.x } else { b.max.x };
            let reach = (end - y).abs();
            if reach < host_radius + core::OUTER_SHELL_WALL && (corner - x).hypot(reach) > host_radius {
                walls.push(recess.stock.translate(v3(0., y - end, 0.)));
            }
        }
        walls.push(recess.stock.clone());
    }
    walls
}

fn build() -> Result<Solid> {
    let fits = catalog::fits();
    let height = core::foam_shell_rim_z(&fits);
    let bottom = core::SHELL_FLOOR_Z;
    let floor = bottom + core::FLOOR_THICKNESS;
    let outer_wall = core::OUTER_SHELL_WALL;
    let (width, depth, corner) = (core::OUTER_SHELL_X_LENGTH, core::OUTER_SHELL_Y_LENGTH, core::CORNER_ROUND_RADIUS);
    let supported = fits.supported_surface;

    // The outer shell: a rounded box open at the top on its floor, with the clamp hosts and the
    // closing walls of the rear nameplate's recesses. They go in ahead of every passage, so a wall
    // fills none.
    let footprint = Loop::rounded_rect(v2(0.0, 0.0), width, depth, corner)?;
    let outside = Plane::XY.at(v3(0., 0., bottom)).extrude(&Profile::new(footprint), height - bottom)?;
    let inside = Plane::XY.at(v3(0.0, 0.0, floor)).extrude(
        &Profile::new(Loop::rounded_rect(
            v2(0.0, 0.0),
            width - 2.0 * outer_wall,
            depth - 2.0 * outer_wall,
            corner - outer_wall,
        )?),
        height - floor,
    )?;
    let host_radius = core::SCREW_GUARD_DIAMETER / 2.0;
    let hosts = attachment_hosts(height - bottom, host_radius)?.translate(v3(0., 0., bottom));
    let recesses = nameplate_clearance::clearances(&outside, cap::world_to_shell, core::CASING_FOIL_ALLOWANCE)?;
    let mut outer = outside.cut(&inside)?.union(&hosts)?;
    for wall in closing_walls(&recesses, host_radius) {
        outer = outer.union(&wall)?;
    }
    // The seam channel down the +Y face, with the wall folded in behind it.
    let (face, seam_floor, half) =
        (depth / 2.0, depth / 2.0 - core::SEAM_CHANNEL_DEPTH, core::SEAM_CHANNEL_WIDTH / 2.0);
    outer = outer
        .union(&box3((-half - outer_wall, half + outer_wall), (seam_floor - outer_wall, seam_floor), (bottom, height)))?
        .cut(&box3((-half, half), (seam_floor, face + 1.0), (bottom - 1., height + 1.0)))?;

    let stands = reservoir_stands(&fits)?;
    let mut shell = outer.union(&support_ring()?)?.union(&stands)?
        .union(&stands.mirror(V3::ZERO, V3::X))?;

    // The clamp stack's bores: the heat-set inserts' pockets, the bottom one deeper by the
    // allowance of the face it prints over; the bottom bores' blind ends, which narrow as fast as
    // they rise to print without support; and the screws' passages beyond the inserts.
    let (insert_radius, insert_depth) = (core::INSERT_POCKET_RADIUS, core::INSERT_POCKET_DEPTH);
    let tail_radius = core::screw_clearance_radius(&fits);
    let (bottom_tail, top_tail) = (core::bottom_screw_bore_depth(&fits), core::top_screw_bore_depth(&fits));
    for (bottom, length) in [(bottom, insert_depth + supported), (height - insert_depth, insert_depth)] {
        shell = shell.cut_all(&at_stations(|x, y| Plane::XY.at(v3(x, y, bottom)).cylinder(insert_radius, length))?)?;
    }
    for (bottom, lower, upper) in
        [(bottom + insert_depth + supported, insert_radius, tail_radius), (bottom + bottom_tail, tail_radius, 0.0)]
    {
        shell = shell.cut_all(&at_stations(|x, y| Solid::cone(v3(x, y, bottom), V3::Z, lower, upper, 2.0 * (lower - upper)))?)?;
    }
    for (bottom, length) in [(bottom, bottom_tail), (height - top_tail, top_tail)] {
        shell = shell.cut_all(&at_stations(|x, y| Plane::XY.at(v3(x, y, bottom)).cylinder(tail_radius, length))?)?;
    }

    // The PRV vent's corridor, its roof raised by the supported-surface allowance.
    let corridor = vent()?;
    shell = shell.cut(&corridor)?.cut(&corridor.translate(v3(0.0, 0.0, supported)))?;

    // The copper feed-throughs, through the front wall and past both its faces.
    for station in numbers::copper_stations() {
        let p = V3::from(station.origin);
        shell = shell.cut(&Solid::cylinder(
            p - v3(2.0, 0.0, 0.0),
            v3(1.0, 0.0, 0.0),
            numbers::COPPER_HOLE_RADIUS,
            outer_wall + 4.0,
        )?)?;
    }

    shell = shell.cut(&b_fill_air()?)?;

    // Reservoir B's front-wall dovetailed potting collar and cable passage.
    let (collar, passage) = reed_b_potting_outlet(height)?;
    shell = shell.union(&collar)?.cut(&passage)?;

    // The rear nameplate's insert recesses, inside their closing walls.
    for recess in &recesses {
        shell = shell.cut(&recess.pocket)?;
    }
    Ok(shell)
}

/// Reservoir B's flush-front silicone potting boss and its self-energizing dovetailed cable
/// passage: a 63.4-degree (0.5:1) lower corbel and pointed-gable passage projecting 1.8 mm inward
/// from the front wall (clearing reed-stick-b J1 by 0.62 mm on vertical drop-in), with straight
/// front and inner cheeks flanking a wider internal chamber so cured silicone locks against foam
/// pour pressure and cable pull with zero knife-edges, zero flat ceiling ledges, and zero >0.5:1 overhangs.
fn reed_b_potting_outlet(rim_z: f64) -> Result<(Solid, Solid)> {
    let front_x = -core::OUTER_SHELL_X_LENGTH / 2.0;
    let wall_in_x = front_x + core::OUTER_SHELL_WALL;
    let inward = numbers::REED_B_BOSS_INWARD;
    let boss_in_x = wall_in_x + inward;
    let yc = numbers::REED_B_OUTLET_AXIS[1];
    let wall = numbers::REED_B_COLLAR_WALL;
    let slope = numbers::REED_B_OVERHANG_SLOPE;
    let overcut = numbers::REED_B_OUTLET_OVERCUT;

    let pentagon = |half_w: f64, bot: f64, shoulder: f64, peak: f64| {
        Profile::polygon(&[
            v2(yc - half_w, bot),
            v2(yc + half_w, bot),
            v2(yc + half_w, shoulder),
            v2(yc, peak),
            v2(yc - half_w, shoulder),
        ])
    };
    let yz = |x: f64| Plane::new(v3(x, 0.0, 0.0), V3::Y, V3::X);

    // Inward potting boss rooted halfway into the front wall and carried flush to the shell rim,
    // with a 0.5:1 (63.4 deg) support-free lower corbel growing inward from the inside wall face.
    let outer_hw = numbers::REED_B_OUTLET_CHAMBER_HALF_W + wall;
    let outer_bot_face = numbers::REED_B_OUTLET_CHAMBER_BOTTOM_Z - wall;
    let outer_corbel_z = outer_bot_face - slope * inward;
    let root_x = front_x + core::OUTER_SHELL_WALL / 2.0;
    let boss_block = yz(root_x)?.extrude(
        &Profile::polygon(&[
            v2(yc - outer_hw, outer_corbel_z),
            v2(yc + outer_hw, outer_corbel_z),
            v2(yc + outer_hw, rim_z),
            v2(yc - outer_hw, rim_z),
        ]),
        boss_in_x - root_x,
    )?;
    let lower_corbel_cut = Plane::XZ.at(v3(0.0, yc + outer_hw + 1.0, 0.0)).extrude(
        &Profile::polygon(&[
            v2(wall_in_x, outer_corbel_z - 1.0),
            v2(boss_in_x + 1.0, outer_corbel_z - 1.0),
            v2(boss_in_x + 1.0, outer_bot_face),
            v2(boss_in_x, outer_bot_face),
            v2(wall_in_x, outer_corbel_z),
        ]),
        2.0 * outer_hw + 2.0,
    )?;
    let boss = boss_block.cut(&lower_corbel_cut)?;

    // Internal dovetailed passage: flush mouth cheek -> outward flare -> chamber ->
    // inward pinch -> straight inner cheek. Shared pointed 2:1 peak eliminates flat ceiling ledges
    // and keeps every roof facet >= 63.4 deg, while the square inner cheek eliminates knife-edges.
    let cheek_x = front_x + numbers::REED_B_OUTLET_MOUTH_CHEEK;
    let flare_x = cheek_x + numbers::REED_B_OUTLET_OUTER_FLARE;
    let inner_cheek_x = boss_in_x - numbers::REED_B_OUTLET_INNER_CHEEK;
    let pinch_x = inner_cheek_x - numbers::REED_B_OUTLET_INNER_PINCH;

    let mouth_prof = pentagon(
        numbers::REED_B_OUTLET_MOUTH_HALF_W,
        numbers::REED_B_OUTLET_MOUTH_BOTTOM_Z,
        numbers::REED_B_OUTLET_MOUTH_SHOULDER_Z,
        numbers::REED_B_OUTLET_PEAK_Z,
    );
    let chamb_prof = pentagon(
        numbers::REED_B_OUTLET_CHAMBER_HALF_W,
        numbers::REED_B_OUTLET_CHAMBER_BOTTOM_Z,
        numbers::REED_B_OUTLET_CHAMBER_SHOULDER_Z,
        numbers::REED_B_OUTLET_PEAK_Z,
    );
    let inner_prof = pentagon(
        numbers::REED_B_OUTLET_INNER_HALF_W,
        numbers::REED_B_OUTLET_INNER_BOTTOM_Z,
        numbers::REED_B_OUTLET_INNER_SHOULDER_Z,
        numbers::REED_B_OUTLET_PEAK_Z,
    );

    let mouth = yz(front_x - overcut)?.extrude(&mouth_prof, cheek_x - (front_x - overcut))?;
    let outer_flare = Solid::loft(&[mouth_prof.place(&yz(cheek_x)?), chamb_prof.place(&yz(flare_x)?)])?;
    let chamber = yz(flare_x)?.extrude(&chamb_prof, pinch_x - flare_x)?;
    let inner_pinch = Solid::loft(&[chamb_prof.place(&yz(pinch_x)?), inner_prof.place(&yz(inner_cheek_x)?)])?;
    let inner_exit = yz(inner_cheek_x)?.extrude(&inner_prof, (boss_in_x - inner_cheek_x) + overcut)?;
    let passage = Solid::union_all(&[mouth, outer_flare, chamber, inner_pinch, inner_exit])?;

    Ok((boss, passage))
}
