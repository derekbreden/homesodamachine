//! The foam cap's files: the equipment lid on the cold core's crown with the mounts it carries for
//! the parts above the core, the R14 holder reservoir B's
//! fill tube turns in, and the pump's snap cap. Each prints: its STEP, its fine model, the STL the
//! slicer reads and the payload the page draws, cut from that STL. Beside them, the numbers the
//! machine places the pump's cap, the wiring's wells and the cable conduits
//! from.
//!
//!     foam-cap [<output directory>]
use anyhow::{Context, Result, bail};
use hsm_cold_core_interface as core;
use hsm_cold_core_layout::b_fill as tube;
use hsm_cold_core_layout::cap::cap_face_z;
use hsm_foam_cap_numbers as cap;
use hsm_enclosure_numbers::equipment_snap;
use hsm_foam_cap_numbers::pump::{self, Cradle};
use hsm_foam_cap_numbers::reservoir_a;
use hsm_kernel::math::{PI, TAU, cos, sin};
use hsm_kernel::part::write_printed;
use hsm_kernel::*;
#[path = "../../cadlib/tube_clip.rs"]
mod tube_clip_profile;
use tube_clip_profile::{clip_section, Fixed};
use hsm_print_payload as presentation;
use serde::Serialize;
use serde_json::{Value, json};
use sha2::{Digest, Sha256};
use std::path::PathBuf;
#[path = "../nameplate_clearance.rs"]
#[allow(dead_code)]
mod nameplate_clearance;

const OUTPUT: &str = "hardware/printed-parts/cold-core/foam-cap";
/// How far a cutter runs past the face it opens, and a stock block into the face it joins.
const OVERCUT: f64 = 0.1;

fn main() -> Result<()> {
    let mut args = std::env::args_os().skip(1);
    let out = args.next().map(PathBuf::from).unwrap_or_else(|| PathBuf::from(OUTPUT));
    if args.next().is_some() {
        bail!("usage: foam-cap [<output directory>]");
    }
    hsm_kernel::reads::begin();
    std::fs::create_dir_all(&out)?;
    let colour = cap::colour().linear;
    let pieces = [
        ("foam-cap-lid-top", top_lid()?),
        ("reservoir-b-fill-guide", b_holder()?),
        ("pump-snap-cap", pump_snap()?),
    ];
    for (name, solid) in &pieces {
        let mut said = write_printed(&out, name, &[Body { name, color: Some(colour), solid }])?;
        // The pump's cap keeps every printed triangle; the others are drawn at the viewer's
        // tolerance.
        payload(&out, name, colour, *name == "pump-snap-cap")?;
        said["files"].as_array_mut().context("the files written")?.push(json!(format!("{name}.step.mesh")));
        println!("{said}");
    }
    machine_numbers(&out)
}

/// The payload of `name`'s printed triangles, bound to its STEP.
fn payload(dir: &std::path::Path, name: &str, colour: [f64; 3], preserve: bool) -> Result<()> {
    let read = |file: String| std::fs::read(dir.join(&file)).with_context(|| format!("reading {file}"));
    let step = read(format!("{name}.step"))?;
    let stl = read(format!("{name}.stl"))?;
    let src: String = Sha256::digest(&step).iter().map(|b| format!("{b:02x}")).collect();
    let (mesh, _) = presentation::weld(&stl)?;
    let cut = presentation::cut(
        &mesh,
        None,
        presentation::Request {
            name: json!(name),
            color: json!(colour),
            src: &src,
            crease_deg: presentation::CREASE_DEG,
            deflection_ratio: presentation::LINEAR_DEFLECTION_RATIO,
            preserve,
            unknown: false,
            check: false,
        },
    )?;
    presentation::printed::keep(&dir.join(format!("{name}.step.mesh")), &cut.payload)
}

// --- Frames and shapes ---------------------------------------------------------------------------

fn p3(p: [f64; 3]) -> V3 {
    v3(p[0], p[1], p[2])
}

fn box3(x0: f64, x1: f64, y0: f64, y1: f64, z0: f64, z1: f64) -> Solid {
    Solid::cuboid(v3(x0.min(x1), y0.min(y1), z0.min(z1)), v3(x0.max(x1), y0.max(y1), z0.max(z1)))
}

fn cuboid(b: [[f64; 3]; 2]) -> Solid {
    Solid::cuboid(p3(b[0]), p3(b[1]))
}

/// A placement from a pose's rotation rows and translation.
fn placement(rotation: [[f64; 3]; 3], translation: [f64; 3]) -> Affine {
    let column = |i: usize| v3(rotation[0][i], rotation[1][i], rotation[2][i]);
    Affine::from_columns(column(0), column(1), column(2), p3(translation))
}

/// The enclosure carried into the cap's own frame.
fn world_to_cap() -> Affine {
    let (origin, axes) = cap::world_to_cap();
    Affine::from_columns(p3(axes[0]), p3(axes[1]), p3(axes[2]), p3(origin))
}

/// The casing's rounded outline, inset by `inset`, from `z0` to `z1`.
fn outline(z0: f64, z1: f64, inset: f64) -> Result<Solid> {
    Plane::XY.offset(z0).extrude(
        &Profile::new(Loop::rounded_rect(
            v2(0., 0.),
            core::OUTER_SHELL_X_LENGTH - 2. * inset,
            core::OUTER_SHELL_Y_LENGTH - 2. * inset,
            core::CORNER_ROUND_RADIUS - inset,
        )?),
        z1 - z0,
    )
}

fn cylinder(xy: V2, z0: f64, z1: f64, radius: f64) -> Result<Solid> {
    Solid::cylinder(v3(xy.x, xy.y, z0), V3::Z, radius, z1 - z0)
}

fn xy(p: [f64; 2]) -> V2 {
    v2(p[0], p[1])
}

// --- The clamp stack -----------------------------------------------------------------------------

/// How far a head pocket's outward slot runs past the casing's outside.
const SLOT_OVERRUN: f64 = 1.;

/// The clamp screws' head pockets, open to the outside so no thin counterbore rim is left at the
/// casing's edge; a corner's slot meets the round normally.
fn head_pockets(z: f64, depth: f64) -> Result<Solid> {
    let r = core::HEAD_CBORE_RADIUS;
    let (width, depth_y, corner) = (core::OUTER_SHELL_X_LENGTH, core::OUTER_SHELL_Y_LENGTH, core::CORNER_ROUND_RADIUS);
    let stations = core::lid_attachment_stations();
    let mut cuts = vec![];
    for (station, wall) in stations {
        let p = xy(station);
        cuts.push(cylinder(p, z, z + depth, r)?);
        match wall {
            "corner" => {
                let ox = p.x - p.x.signum() * (width / 2. - corner);
                let oy = p.y - p.y.signum() * (depth_y / 2. - corner);
                let angle = hsm_kernel::math::atan2(oy, ox) * 180. / PI - 90.;
                cuts.push(
                    box3(-r, r, 0., 2. * corner + 2. * SLOT_OVERRUN, 0., depth)
                        .rotate(V3::ZERO, V3::Z, angle)
                        .translate(v3(p.x, p.y, z)),
                );
            }
            "x" => cuts.push(box3(p.x, p.x.signum() * (width / 2. + SLOT_OVERRUN), p.y - r, p.y + r, z, z + depth)),
            _ => cuts.push(box3(p.x - r, p.x + r, p.y, p.y.signum() * (depth_y / 2. + SLOT_OVERRUN), z, z + depth)),
        }
    }
    Solid::union_all(&cuts)
}

/// The rear nameplate's insert hosts dip into the lid's edge. The plate is solid there, so each
/// host takes its plain recess. A recess nearer than a wall to a head pocket's slot opens into
/// it: one pocket on the head's floor, in as far as the screw's axis, where its wall meets the
/// pocket's round square.
fn host_recesses(envelope: &Solid, z: f64, depth: f64) -> Result<Vec<Solid>> {
    let r = core::HEAD_CBORE_RADIUS;
    let reach = core::BOSS_WALL_X;
    let mut cuts = vec![];
    for host in nameplate_clearance::clearances(envelope, hsm_cold_core_layout::cap::world_to_cap, 0.0)? {
        let b = host.pocket.bounds();
        for (station, wall) in core::lid_attachment_stations() {
            let p = xy(station);
            if wall != "x" || p.x * (b.min.x + b.max.x) <= 0. {
                continue;
            }
            let gap = (b.min.y - (p.y + r)).max(p.y - r - b.max.y);
            if (0. ..core::OUTER_SHELL_WALL).contains(&gap) {
                cuts.push(box3(b.min.x.min(reach), b.max.x.max(-reach), b.min.y.min(p.y), b.max.y.max(p.y), z, z + depth));
            }
        }
        cuts.push(host.pocket);
    }
    Ok(cuts)
}

// --- Reservoir B's fill tube -----------------------------------------------------------------------

/// The channel's round section with a pointed roof, so it prints without support.
fn teardrop(radius: f64) -> Result<Profile> {
    let (x, z) = (tube::BEND_RADIUS, tube::CHANNEL_CENTRE);
    let k = radius / 2_f64.sqrt();
    Ok(Profile::new(
        Pen::new(v2(x + k, z + k))
            .line_to(v2(x, z + 2_f64.sqrt() * radius))
            .line_to(v2(x - k, z + k))
            .arc_through(v2(x, z - radius), v2(x + k, z + k))?
            .close()?,
    ))
}

/// The holder's section: flat on its back, domed over the channel.
fn b_body() -> Result<Profile> {
    let (bend, outer, z) = (tube::BEND_RADIUS, cap::b_fill::outer(), tube::CHANNEL_CENTRE + tube::DOME_LIFT);
    Ok(Profile::new(
        Pen::new(v2(bend - outer, 0.))
            .line_to(v2(bend + outer, 0.))
            .line_to(v2(bend + outer, z))
            .arc_through(v2(bend, z + outer), v2(bend - outer, z))?
            .close()?,
    ))
}

/// A mouth's insertion lead-in: a cone from outside the face down into the bore.
fn b_mouth(tear: bool) -> Result<Solid> {
    let mut sections = vec![];
    for (y, r) in [
        (-tube::MOUTH_OVERRUN, tube::CHANNEL_RADIUS + tube::MOUTH + tube::MOUTH_OVERRUN),
        (tube::MOUTH + tube::MOUTH_MERGE, tube::CHANNEL_RADIUS - tube::MOUTH_MERGE),
    ] {
        let profile = if tear { teardrop(r)? } else { Profile::circle(v2(tube::BEND_RADIUS, tube::CHANNEL_CENTRE), r) };
        sections.push(profile.place(&Plane::XZ.at(v3(0., y, 0.))));
    }
    Solid::loft(&sections)
}

/// The tube's top-open U-groove through the lid: rounded floor sitting `CHANNEL_FLOOR_STOCK`
/// (1.64 mm = 7 solid unbroken bed layers) above the print bed, vertical side walls up to the
/// lid face with 0.6 mm 45-degree top-edge lead-in chamfers, and a 0.5 mm flared front entry.
/// Eliminates the bottom-face split, the horizontal bridge roof, and the lid's sole support tree.
fn b_channel() -> Result<Solid> {
    let passage = tube::passage();
    let x = passage.entry[0];
    let y0 = passage.entry[1];
    let y1 = passage.bend_end[1] - tube::BEND_RADIUS;
    let zc = passage.entry[2];
    let r = tube::CHANNEL_RADIUS;
    let z_face = passage.lid_face_z;
    let z_top = z_face + 1.0;
    let rim_ch = 0.60;

    // U-groove section in world XZ (extruded along +Y from y0 - 1.0 to y1 + 1.0):
    // semicircular floor at (x, zc), vertical walls to z_face - rim_ch, 45-deg top lead-in.
    let u_profile = |extra: f64| -> Result<Profile> {
        let re = r + extra;
        let z_ch = z_face - rim_ch;
        let top_half = re + (z_top - z_ch);
        Ok(Profile::new(
            Pen::new(v2(x - re, zc))
                .arc_through(v2(x, zc - re), v2(x + re, zc))?
                .line_to(v2(x + re, z_ch))
                .line_to(v2(x + top_half, z_top))
                .line_to(v2(x - top_half, z_top))
                .line_to(v2(x - re, z_ch))
                .close()?,
        ))
    };

    // Plane::XZ extrudes along -Y, so place at y1 + 1.0 and extrude by (y1 - y0 + 2.0).
    let groove = Plane::XZ
        .at(v3(0., y1 + 1.0, 0.))
        .extrude(&u_profile(0.0)?, (y1 - y0) + 2.0)?;

    // Front entry 45-degree flared lead-in at y = y0.
    let mouth_front = Solid::loft(&[
        u_profile(tube::MOUTH + tube::MOUTH_OVERRUN)?.place(&Plane::XZ.at(v3(0., y0 - tube::MOUTH_OVERRUN, 0.))),
        u_profile(-tube::MOUTH_MERGE)?.place(&Plane::XZ.at(v3(0., y0 + tube::MOUTH + tube::MOUTH_MERGE, 0.))),
    ])?;

    Ok(groove.union(&mouth_front)?.transformed(&world_to_cap()))
}

/// A section whose arcs are halved so a turn swept through it keeps the combined chord error of
/// section and turn inside the fabrication rule.
fn fine_section(profile: Profile) -> Result<Profile> {
    let mut segments = vec![];
    for segment in profile.outer.segs {
        if let Seg::Arc { a, b, c, ccw } = segment {
            let v = a - c;
            let mut turn = (b - c).angle() - v.angle();
            if ccw {
                while turn <= 0. {
                    turn += TAU;
                }
            } else {
                while turn >= 0. {
                    turn -= TAU;
                }
            }
            let count =
                2 * ((hsm_kernel::rule::ring_count(v.norm()) as f64 * turn.abs() / TAU - 1e-9).ceil() as usize).max(1);
            let mut start = a;
            for i in 1..=count {
                let angle = turn * i as f64 / count as f64;
                let end = if i == count {
                    b
                } else {
                    c + v2(v.x * cos(angle) - v.y * sin(angle), v.x * sin(angle) + v.y * cos(angle))
                };
                segments.push(Seg::Arc { a: start, b: end, c, ccw });
                start = end;
            }
        } else {
            segments.push(segment);
        }
    }
    Ok(Profile::new(Loop::new(segments)?))
}

/// The R14 holder prints on its flat back. Its lower skirt reaches Reservoir B's cap clearance
/// plane and its stepped top fills the lid's window while clearing both the flat Z=257.0 PCB
/// (Y < 226.2) and the Z=255.0 through-hole pin-tail envelope (Y >= 226.2).
fn b_holder() -> Result<Solid> {
    let p = tube::passage();
    let bend_z = p.bend_end[2];
    let skirt = cap::b_fill::exit_skirt();
    let depth = cap::b_fill::holder_depth();
    let y_max = tube::BEND_RADIUS + cap::b_fill::outer();

    let sec_body = fine_section(b_body()?)?;
    let mut body = Plane::XZ.revolve(&sec_body, 90., v2(0., 0.), v2(0., 1.))?;
    if skirt > 1e-6 {
        let skirt_body = Plane::XZ.extrude(&sec_body, skirt)?.mirror(V3::ZERO, v3(1., -1., 0.));
        body = body.union(&skirt_body)?;
    }

    // Single-ramp upper crown profile in holder XY (local X = Z_world - bend_z, local Y = Y_world - 219.3):
    //   ly 0..3.80 (Y 219.3..223.1): Z = 255.84 (1.40 mm roof, 1.16 mm clear of flat Z=257.0 PCB)
    //   ly 3.80..9.20:               single 5.93 mm bevel to flush lid deck Z = 253.40
    //                                (>= 1.42 mm roof wall throughout; Z = 254.44 at Y = 226.2 pin box, 0.56 mm clear)
    //   ly 9.20..19.40:              flush lid deck Z = 253.40 (1.60 mm clear of Z=255.0 pins)
    let lx_bot = p.lid_bottom_z - bend_z;
    let lx_deck = p.lid_face_z - bend_z;
    let lx_crown = tube::HOLDER_CROWN_Z - bend_z;
    let crown_profile = |x_lo: f64| -> Result<Profile> {
        Ok(Profile::new(
            Pen::new(v2(x_lo, 0.))
                .line_to(v2(lx_crown, 0.))
                .line_to(v2(lx_crown, 3.80))
                .line_to(v2(lx_deck, 9.20))
                .line_to(v2(lx_deck, y_max))
                .line_to(v2(x_lo, y_max))
                .close()?,
        ))
    };
    let lid_fill = Plane::XY.extrude(&crown_profile(lx_bot)?, depth)?;
    let env_clip = Plane::XY
        .at(v3(0., 0., -1.))
        .extrude(&crown_profile(-skirt - 1.0)?, depth + 2.0)?;
    body = body.union(&lid_fill)?.intersect(&env_clip)?;

    let sec_air = fine_section(teardrop(tube::CHANNEL_RADIUS)?)?;
    let mut air = Plane::XZ.revolve(&sec_air, 90., v2(0., 0.), v2(0., 1.))?;
    if skirt > 1e-6 {
        let skirt_air = Plane::XZ.extrude(&sec_air, skirt + 0.5)?.mirror(V3::ZERO, v3(1., -1., 0.));
        air = air.union(&skirt_air)?;
    }
    let mouth = b_mouth(true)?;
    let exit_mouth = mouth.translate(v3(0., -skirt, 0.)).mirror(V3::ZERO, v3(1., -1., 0.));
    body.cut(&air)?.cut(&mouth)?.cut(&exit_mouth)
}

// --- The pump --------------------------------------------------------------------------------------

/// How far the motor's room runs past each end of its band.
const ROOM_OVERRUN: f64 = 1.;
/// The rails' rooms rise to this height in the pump's frame, past everything above them.
const RAIL_ROOM_TOP: f64 = 100.;

/// The motor's room in the snap cap: a cylinder on the can's axis through the band and past it.
fn pump_room(c: &Cradle) -> Result<Solid> {
    let axis = p3(c.can.axis_direction);
    let origin = p3(c.can.axis_point_mm);
    let [first, last] = c.band;
    let x = first - ROOM_OVERRUN;
    let start = v3(x, origin.y, origin.z + axis.z * (x - origin.x) / axis.x - pump::wing::SADDLE_DROP);
    let t = placement(c.frame.rotation, c.frame.translation_mm);
    Solid::cylinder(t.point(start), t.vector(axis), c.bore_radius, (last - first + 2. * ROOM_OVERRUN) / axis.x)
}

/// The shared downward half pipe turned up over the motor: the pump's removable cap.
fn pump_cap_world(shape: &Solid, c: &Cradle) -> Solid {
    shape.rotate(v3(c.centre[0], 0., 0.), V3::Y, 180.).translate(V3::Z * c.centre[2])
}

/// The cradle: one broad lid-rooted block with a straight channel, stops on both rails, the rails'
/// rooms, the head's clearance ramp, the snap cap's pockets and the airline's corner opening.
fn pump_cradle() -> Result<Solid> {
    let c = pump::cradle();
    let running = cap::fits().running;
    let [cx, _, cz] = c.centre;
    let first = c.band[0];
    let fy = c.frame.translation_mm[1];
    let face = cap_face_z();
    let wide = c.stock_half_width + pump::FLANK_STOCK;
    let half = pump::CHANNEL_HALF_WIDTH;
    let [[fore0, fore1], [rear0, rear1]] = c.selected.rail_stop_native_x_mm;
    let mut body = box3(cx - wide, cx + wide, fy + fore0, fy + rear1, face - OVERCUT, cz);
    body = body.cut(&box3(cx - half, cx + half, fy + fore0 - OVERCUT, fy + rear1 + OVERCUT, face, cz + 1.))?;
    let frame = placement(c.frame.rotation, c.frame.translation_mm);
    for rail in &c.rails {
        let [a, b, k] = rail.floor_planes[0];
        let k = k - running * (1. + a * a + b * b).sqrt();
        let outer = rail.outer_y;
        let near = rail.side as f64 * half;
        let mut profiles = vec![];
        for x in [fore1, rear0] {
            profiles.push(Region::polygon(vec![
                v3(x, outer, a * x + b * outer + k),
                v3(x, near, a * x + b * near + k),
                v3(x, near, RAIL_ROOM_TOP),
                v3(x, outer, RAIL_ROOM_TOP),
            ]));
        }
        body = body.cut(&Solid::loft(&profiles)?.transformed(&frame))?;
    }
    // The end stop keeps one flat roof through its whole contact depth; the head's clearance ramp
    // begins at the stop's rear bearing plane.
    let tz = c.frame.translation_mm[2];
    let head = c.selected.rail_stop_native_z_mm;
    let slope = (cz - tz - head) / first;
    for (xa, xb) in [(fore0 - OVERCUT, fore1), (fore1, first)] {
        let mut profiles = vec![];
        for x in [xa, xb] {
            let (z, y) = (tz + head + slope * x.max(fore1), fy + x);
            profiles.push(Region::polygon(vec![
                v3(cx - wide - OVERCUT, y, z),
                v3(cx + wide + OVERCUT, y, z),
                v3(cx + wide + OVERCUT, y, cz + 1.),
                v3(cx - wide - OVERCUT, y, cz + 1.),
            ]));
        }
        body = body.cut(&Solid::loft(&profiles)?)?;
    }
    // The air passage opens through this outside corner behind the cap; the whole bearing lands
    // stay inboard of the spring's outer face.
    let (east, aft) = (cx + wide, fy + rear1);
    let cap_end = c.station.y1 + running;
    let clearance = box3(cx + c.stock_half_width, east + OVERCUT, cap_end, aft + OVERCUT, face - 2. * OVERCUT, cz + 2. * OVERCUT);
    Ok(body.cut(&clearance)?.transformed(&world_to_cap()))
}

/// The snap cap: a filled box half pipe with a thick crown and two independent spring wings,
/// standing on one axial end so its body, wings and hooks grow as vertical walls.
fn pump_snap() -> Result<Solid> {
    let c = pump::cradle();
    let s = &c.station;
    let (x, w) = (s.axis_x, s.outer);
    let wi = w - equipment_snap::WALL;
    let base = pump::SPLIT - cap::fits().slip;
    let root = pump::wing::ROOT_RADIUS;
    let k = root / 2_f64.sqrt();
    let r = c.bore_radius + c.selected.cap_arch_wall_mm;
    let mut west = vec![v2(x - w, pump::SPLIT)];
    west.extend(s.wing().iter().map(|[radial, depth]| v2(x - radial, *depth)));
    west.push(v2(x - wi, base + root));
    let mut pen = Pen::new(west[0]);
    for &p in &west[1..] {
        pen = pen.line_to(p);
    }
    pen = pen
        .arc_through(v2(x - wi + root - k, base + root - k), v2(x - wi + root, base))?
        .line_to(v2(x + wi - root, base))
        .arc_through(v2(x + wi - root + k, base + root - k), v2(x + wi, base + root))?;
    for p in west.iter().rev().skip(1) {
        pen = pen.line_to(v2(2. * x - p.x, p.y));
    }
    pen = pen.line_to(v2(x + w, -r)).line_to(v2(x - c.selected.cap_east_roof_half_width_mm, -r));
    let blank = Plane::XZ.at(v3(0., s.y1, 0.)).extrude(&Profile::new(pen.close()?), s.y1 - s.y0)?;
    let snap = pump_cap_world(&blank, c).cut(&pump_room(c)?)?.rotate(V3::ZERO, V3::X, 90.);
    let b = snap.bounds();
    Ok(snap.translate(v3(-(b.min.x + b.max.x) / 2., -(b.min.y + b.max.y) / 2., -b.min.z)))
}

// --- V-B's wall and the wells --------------------------------------------------------------------

/// V-B's four blind sockets retain the round post fit under the front tray's tangent roof.
fn valve_wall() -> Result<Solid> {
    use hsm_valve_seat_numbers as seat;
    let w = cap::valve::wall();
    let body = cuboid(w.bearing).union(&cuboid(w.root))?;
    let pose = cap::valve::pose();
    let t = placement(pose.rotation, pose.translation);
    let mut cuts = vec![];
    let r = seat::SOCKET_RADIUS;
    let angle = hsm_enclosure_numbers::shell::shell().teardrop_roof_angle.to_radians();
    let tangent = v2(r * sin(angle), r * cos(angle));
    let socket = Profile::new(Pen::new(tangent)
        .line_to(v2(0., r / cos(angle))).line_to(v2(-tangent.x, tangent.y))
        .arc_through(v2(0., -r), tangent)?.close()?);
    let axis = p3(pose.vector([0., 0., 1.]));
    for floor in cap::valve::socket_floors() {
        let plane = Plane::new(p3(floor), V3::Z.cross(axis), axis)?;
        cuts.push(plane.extrude(&socket, seat::SOCKET_DEPTH + 1.)?);
    }
    let length = 2. * seat::half_y(cap::fits().slip) + 2.;
    cuts.push(
        Solid::cylinder(
            v3(0., -length / 2., seat::valve::PORT_CENTER_Z),
            V3::Y,
            seat::valve::PORT_RADIUS + seat::PORT_AIR,
            length,
        )?
        .transformed(&t),
    );
    Ok(body.cut(&Solid::union_all(&cuts)?)?.transformed(&world_to_cap()))
}

/// The wiring's wells, their stock and their pockets, in the cap's frame.
fn wells() -> Result<(Solid, Solid)> {
    use cap::wells::{POCKET_OVERRUN, WALL};
    let fit = cap::wells::fit();
    let (mut stock, mut cuts) = (vec![], vec![]);
    let t = world_to_cap();
    for well in cap::wells::wells() {
        let (width, depth, height) = (well.wago.width, well.wago.depth, well.wago.height);
        let at = placement(well.rotation, well.translation);
        stock.push(
            box3(-width / 2. - fit - WALL, width / 2. + fit + WALL,
                 -depth / 2. - fit - WALL - OVERCUT, 0., -fit - WALL, height + fit + WALL)
                .transformed(&at)
                .transformed(&t),
        );
        let [x0, x1, y0, y1, z0, z1] = well.wago.well_cut(fit, POCKET_OVERRUN, 0.);
        cuts.push(
            box3(x0, x1, y0, y1, z0, z1)
                .transformed(&at)
                .transformed(&t),
        );
    }
    Ok((Solid::union_all(&stock)?, Solid::union_all(&cuts)?))
}

// --- Clips and cable seats -----------------------------------------------------------------------

/// A C2 tube clip in the enclosure: the filled root down to the lid's face and the two free jaws,
/// traced as one section and extruded along the tube.
fn tube_clip(c: &cap::clips::Clip) -> Result<Solid> {
    let centre = p3(c.centre);
    let u = p3(c.along).unit();
    let plane = Plane::new(centre - u * (c.span / 2.), u.cross(V3::Z), u)?;
    plane.extrude(&clip_section(c.radius, c.wing, c.tip_degrees, centre.z - cap_face_z() + OVERCUT, None)?, c.span)
}

/// Sweeps the lid's C2 section from its first tangent around a level tube bend.
fn curved_clip(centre: V3, start: V3, end: V3, degrees: f64, fixed: Option<Fixed>) -> Result<Solid> {
    use reservoir_a::pair;
    let out = (start - centre).unit();
    let plane = Plane::new(start, out, V3::Z.cross(out))?;
    let section = clip_section(pair::BORE / 2., pair::WING, pair::TIP_DEGREES, start.z - cap_face_z() + OVERCUT, fixed)?;
    let upward = (start - centre).cross(end - centre).z > 0.;
    let radius = (start.x - centre.x).hypot(start.y - centre.y);
    plane.revolve(&section, degrees, v2(-radius, 0.), v2(-radius, if upward { -1. } else { 1. }))
}

fn turned_clip(seat: &reservoir_a::AftSeat) -> Result<Solid> {
    let fixed = seat.shoulder_outward.map(|outward| Fixed {
        side: if outward { 1. } else { -1. },
        free_wing: reservoir_a::aft::FREE_WING,
        free_shift: reservoir_a::aft::FREE_SHIFT,
    });
    curved_clip(p3(seat.centre), p3(seat.start), p3(seat.end), seat.degrees, fixed)
}

/// The discharge seat follows the crown of the vertical tube bend. Parallel end faces give
/// both jaws the same span, and the flat foot joins the lid below the curved bore.
fn pump_discharge_clip() -> Result<Solid> {
    use reservoir_a::pair;
    let bend = cap::clips::pump_discharge()?;
    let half = cap::clips::DISCHARGE_SPAN / 2.;
    let bore = pair::BORE / 2.;
    let width = bore + pair::WING;
    let skirt = width + 0.3;
    let section = clip_section(bore, pair::WING, cap::clips::TIP_DEGREES, skirt, None)?;
    let plane = Plane::new(V3::Z * bend.radius, V3::X, V3::Y)?;
    let sweep = ((half + OVERCUT) / (bend.radius - skirt)).asin().to_degrees();
    let crown = plane.revolve(&section, 2. * sweep, v2(0., bend.radius), v2(-1., bend.radius))?
        .rotate(V3::ZERO, -V3::X, -sweep);
    let floor = cap_face_z() - bend.centre[2] - OVERCUT;
    let ends = Solid::cuboid(v3(-width - OVERCUT, -half, floor), v3(width + OVERCUT, half, bend.radius + width));
    let foot = Solid::cuboid(v3(-width, -half, floor), v3(width, half, bend.radius - skirt + OVERCUT));
    let yaw = (-bend.axis[1]).atan2(-bend.axis[0]).to_degrees();
    Ok(crown.intersect(&ends)?.union(&foot)?.rotate(V3::ZERO, V3::Z, yaw).translate(p3(bend.centre)))
}

/// Both lips open independently on either side of the radial slot. Its rounded end meets the
/// bore floor so the tube is supported through the split.
fn split_clip(bend: &cap::clips::SplitBend, straight_end: Option<V3>) -> Result<Solid> {
    use reservoir_a::pair;
    let centre = p3(bend.centre);
    let middle = p3(bend.slot);
    let bore = pair::BORE / 2.;
    let start = p3(bend.start);
    let end = p3(bend.end);
    let seat = match straight_end {
        Some(exit) => {
            let radial = (start - centre).unit();
            let plane = Plane::new(start, radial, V3::Z.cross(radial))?;
            let section = clip_section(bore, pair::WING, pair::TIP_DEGREES, start.z - cap_face_z() + OVERCUT, None)?;
            let path = Path::new(start).arc_center(centre, end, V3::Z)?.line_to(exit);
            plane.sweep(&section, &path)?
        }
        None => curved_clip(centre, start, end, bend.degrees, None)?,
    };
    let radial = (middle - centre).unit();
    let reach = bore + pair::WING + OVERCUT;
    let r = cap::clips::WING_SLOT_WIDTH / 2.;
    let side = -bore + r;
    let slot = Pen::new(v2(-r, reach))
        .line_to(v2(-r, side)).arc_through(v2(0., -bore), v2(r, side))?
        .line_to(v2(r, reach)).close()?;
    let plane = Plane::new(middle - radial * reach, V3::Z.cross(radial), radial)?;
    seat.cut(&plane.extrude(&Profile::new(slot), 2. * reach)?)
}

/// The crossover's clip: flush with V-B's west face (X = 24.7..32.7), fore jaw fused square into
/// V-B's back wall, 2.00 mm aft free jaw (+0.15 mm single-fixed-jaw stand-out), carried by a
/// continuous 49.1-degree self-supporting corbel off V-B's wall with zero freestanding spire.
fn flavor_a_clip(c: &cap::clips::Clip, wall: &cap::valve::Wall) -> Result<Solid> {
    let [cx, cy, cz] = c.centre;
    let half = c.span / 2.;
    let x0 = cx - half;
    let wall_aft = wall.bearing[1][1];
    let y_fore_in = cy - (c.radius + c.wing) + OVERCUT;
    let y_aft = cy + cap::clips::FLAVOR_A_FREE_SHIFT + c.radius + c.wing;
    let z_foot = cap::clips::FLAVOR_A_CORBEL_FOOT_Z;
    let z_corbel_top = cap::clips::FLAVOR_A_CORBEL_TOP_Z;
    let nose = c.wing / 2.;
    let z_fore_top = cz - (c.radius + nose) * cos(c.tip_degrees * PI / 180.) + nose;

    let u = p3(c.along).unit();
    let plane = Plane::new(p3(c.centre) - u * half, u.cross(V3::Z), u)?;
    let fixed = Some(Fixed {
        side: 1.0,
        free_wing: c.wing,
        free_shift: cap::clips::FLAVOR_A_FREE_SHIFT,
    });
    let reach = cz - z_foot;
    let clip = plane.extrude(&clip_section(c.radius, c.wing, c.tip_degrees, reach, fixed)?, c.span)?;
    // Fuse the fore fixed jaw flush into V-B's back wall with zero cleft.
    let tie = Plane::YZ.at(v3(x0, 0., 0.)).extrude(
        &Profile::polygon(&[
            v2(wall_aft - OVERCUT, z_foot),
            v2(y_fore_in, z_foot),
            v2(y_fore_in, z_fore_top),
            v2(wall_aft - OVERCUT, z_fore_top),
        ]),
        c.span,
    )?;
    // Trim the lower-aft wedge along one continuous 49.1-degree self-supporting corbel plane.
    let dy = y_aft - wall_aft;
    let dz = z_corbel_top - z_foot;
    let trim = Plane::YZ.at(v3(x0 - OVERCUT, 0., 0.)).extrude(
        &Profile::polygon(&[
            v2(wall_aft, z_foot),
            v2(y_aft + 1., z_foot + dz * (dy + 1.) / dy),
            v2(y_aft + 1., z_foot - 2.),
            v2(wall_aft - 1., z_foot - 2.),
            v2(wall_aft - 1., z_foot - dz / dy),
        ]),
        c.span + 2. * OVERCUT,
    )?;
    clip.union(&tie)?.cut(&trim)
}

/// The aft flavor line's clip: 16 mm span with 2.00 mm twin jaws and a monolithic west plinth
/// buttress (+1.60 mm clear of the pump east catch pocket, zero extra fore/aft edges).
fn flavor_b_clip(c: &cap::clips::Clip) -> Result<Solid> {
    let [cx, cy, _] = c.centre;
    let half = c.span / 2.;
    let x_west_jaw = cx - (c.radius + c.wing);
    let x_foot = cap::clips::FLAVOR_B_WEST_FOOT_X;
    let z_face = cap_face_z();
    let z_top = cap::clips::FLAVOR_B_PLINTH_TOP_Z;
    let buttress = Plane::XZ.at(v3(0., cy + half, 0.)).extrude(
        &Profile::polygon(&[
            v2(x_foot, z_face - OVERCUT),
            v2(x_west_jaw + OVERCUT, z_face - OVERCUT),
            v2(x_west_jaw + OVERCUT, z_top),
            v2(x_west_jaw, z_top),
            v2(x_foot, z_face + 0.8),
        ]),
        c.span,
    )?;
    tube_clip(c)?.union(&buttress)
}

/// How far a cable seat's section runs down into the lid's face.
const SEAT_SINK: f64 = 0.1;
/// Toe height on a 45-degree cable-hook buttress so no knife-edge forms on the lid deck.
const BUTTRESS_TOE: f64 = 0.8;

/// The manifold bank's section: one stacked round-bundle U-cradle with analytic semicircular
/// floor, opposed 45-degree support-free snap beaks, and 45-degree exterior root feet.
fn bank_profile(s: &cap::cables::Bank) -> Result<Profile> {
    let (stock, bore, floor, beak, land) = (s.stock, s.bore_width, s.floor, s.beak, s.beak_land);
    let r = bore / 2.;
    let xl = stock;
    let xr = stock + bore;
    let width = s.width();
    let roof = floor + s.seat_height;
    let nose_lo = roof + beak;
    let nose_hi = nose_lo + land;
    let top = nose_hi + beak;

    let mut pen = Pen::new(v2(-s.west_foot, -SEAT_SINK))
        .line_to(v2(width + s.east_foot, -SEAT_SINK));
    if s.east_foot > 1e-6 {
        pen = pen
            .line_to(v2(width + s.east_foot, BUTTRESS_TOE))
            .line_to(v2(width, BUTTRESS_TOE + s.east_foot));
    }
    pen = pen
        .line_to(v2(width, top))
        .line_to(v2(xr, top))
        .line_to(v2(xr - beak, nose_hi))
        .line_to(v2(xr - beak, nose_lo))
        .line_to(v2(xr, roof))
        .line_to(v2(xr, floor + r))
        .arc_through(v2(xl + r, floor), v2(xl, floor + r))?
        .line_to(v2(xl, roof))
        .line_to(v2(xl + beak, nose_lo))
        .line_to(v2(xl + beak, nose_hi))
        .line_to(v2(xl, top))
        .line_to(v2(0., top));
    if s.west_foot > 1e-6 {
        pen = pen
            .line_to(v2(0., BUTTRESS_TOE + s.west_foot))
            .line_to(v2(-s.west_foot, BUTTRESS_TOE));
    }
    Ok(Profile::new(pen.close()?))
}

/// The level hook's section: one lowered U-floored seat with an analytic R1.10 semicircular root,
/// retaining lip, and a full-span 45-degree east buttress.
fn hook_profile(s: &cap::cables::Hook) -> Result<Profile> {
    let (stock, depth, floor, crown, beak) = (s.stock, s.seat_depth, s.floor, s.crown, s.beak);
    let r = depth / 2.;
    let inner = stock + depth;
    let width = 2. * stock + depth;
    let roof = floor + s.seat_height;
    let top = roof + crown + beak;
    let buttress = s.east_buttress;
    let mut pen = Pen::new(v2(0., -SEAT_SINK)).line_to(v2(width + buttress, -SEAT_SINK));
    if buttress > 1e-6 {
        pen = pen
            .line_to(v2(width + buttress, BUTTRESS_TOE))
            .line_to(v2(width, BUTTRESS_TOE + buttress));
    }
    pen = pen
        .line_to(v2(width, top))
        .line_to(v2(inner, top))
        .line_to(v2(inner - beak, top - beak))
        .line_to(v2(inner - beak, roof))
        .line_to(v2(inner, roof))
        .line_to(v2(inner, floor + r))
        .arc_through(v2(stock + r, floor), v2(stock, floor + r))?
        .line_to(v2(stock, top))
        .line_to(v2(0., top));
    Ok(Profile::new(pen.close()?))
}

/// A cable seat's section in the enclosure's XZ plane at `origin`, extruded along Y over `span`.
fn cable_seat(profile: &Profile, origin: [f64; 3], span: f64) -> Result<Solid> {
    let origin = p3(origin) + V3::Y * (span / 2.);
    Ok(Plane::XZ.at(origin).extrude(profile, span)?.transformed(&world_to_cap()))
}

// --- Reservoir A's anchors -------------------------------------------------------------------------

/// Reservoir A's anchors, in the cap's frame: the aft pair's two turned clips, joined where the
/// lower one's shoulder meets the higher one's root, and the fore pair's base with both bores.
fn a_seats() -> Result<Solid> {
    let t = world_to_cap();
    let [west, east] = reservoir_a::aft_seats();
    let aft = turned_clip(&west)?.union(&turned_clip(&east)?)?;
    // The fore pair's bores cut the broad common base across its whole span; its clips join the
    // other C2 seats.
    let pair = reservoir_a::pair();
    let mut base = cuboid(pair.base);
    let span = reservoir_a::pair::SPAN;
    for centre in pair.tube_centres {
        base = base.cut(&Solid::cylinder(p3(centre) - V3::Y * (span / 2. + OVERCUT), V3::Y, pair.seat_radius, span + 2. * OVERCUT)?)?;
    }
    Ok(Solid::union_all(&[aft.transformed(&t), base.transformed(&t)])?)
}

// --- Watershed eaves, cofferdam and gravity drainage channels ------------------------------------

/// Sloped cutter whose floor rises linearly along X from `(x0, z0)` to `(x1, z1)`, up to `z_top`.
/// `Plane::XZ` normal is `-Y`, so extrude from `y[1]` in `-Y` to cover `[y[0], y[1]]`.
fn slope_x(y: [f64; 2], x0: f64, z0: f64, x1: f64, z1: f64, z_top: f64) -> Result<Solid> {
    let s = Plane::XZ.at(v3(0., y[1], 0.)).extrude(
        &Profile::polygon(&[v2(x0, z0), v2(x1, z1), v2(x1, z_top), v2(x0, z_top)]),
        y[1] - y[0],
    )?;
    let b = s.bounds();
    if (b.min.x - x0).abs() > 0.01 || (b.max.x - x1).abs() > 0.01
        || (b.min.y - y[0]).abs() > 0.01 || (b.max.y - y[1]).abs() > 0.01
    {
        bail!("slope_x bounds mismatch: got {:?}, expected X=[{x0},{x1}] Y={y:?}", b);
    }
    Ok(s)
}

/// Wet-deck apron cutter along X with optional 45° fore/aft planar ramps back up to `z_deck`
/// so no abrupt 90° vertical step interrupts the deck or adjacent side troughs.
fn beveled_slope_x(
    y: [f64; 2],
    bevel_fore: bool,
    bevel_aft: bool,
    x0: f64,
    z0: f64,
    x1: f64,
    z1: f64,
    z_deck: f64,
    z_bot: f64,
    z_cut_top: f64,
) -> Result<Solid> {
    let mut s = slope_x(y, x0, z0, x1, z1, z_cut_top)?;
    let z_min = z0.min(z1);
    let drop = z_deck - z_min;
    let x_span = [x0.min(x1) - 1.0, x0.max(x1) + 1.0];
    if bevel_fore {
        let stop = plane_stop_y(x_span, y[0] - 3.0, y[0] + drop, z_min, y[0], z_deck, z_bot - 1.0, z_cut_top + 1.0)?;
        s = s.cut(&stop)?;
    }
    if bevel_aft {
        let stop = plane_stop_y(x_span, y[1] + 3.0, y[1] - drop, z_min, y[1], z_deck, z_bot - 1.0, z_cut_top + 1.0)?;
        s = s.cut(&stop)?;
    }
    Ok(s)
}

/// Lofted trapezoidal drainage cutter running along Y from `(y0, z0)` to `(y1, z1)`.
/// Walls slope from `x_bot` at the floor to `x_deck` at `z_deck`, then rise vertically to
/// `z_cut_top` so the cutter never widens above the deck or undercuts adjacent standing features.
fn trough_y(
    y0: f64,
    z0: f64,
    y1: f64,
    z1: f64,
    x_bot: [f64; 2],
    x_deck: [f64; 2],
    z_deck: f64,
    z_cut_top: f64,
) -> Result<Solid> {
    let sec = |y: f64, zf: f64| {
        Profile::polygon(&[
            v2(x_bot[0], zf),
            v2(x_bot[1], zf),
            v2(x_deck[1], z_deck),
            v2(x_deck[1], z_cut_top),
            v2(x_deck[0], z_cut_top),
            v2(x_deck[0], z_deck),
        ])
        .place(&Plane::XZ.at(v3(0., y, 0.)))
    };
    let s = Solid::loft(&[sec(y0, z0), sec(y1, z1)])?;
    let b = s.bounds();
    if (b.min.y - y0.min(y1)).abs() > 0.02 || (b.max.y - y0.max(y1)).abs() > 0.02 {
        bail!("trough_y bounds mismatch: got {:?}, expected Y=[{y0},{y1}]", b);
    }
    Ok(s)
}

/// Multi-station lofted trapezoidal drainage cutter running along X through `(x, z_floor)` stations.
/// Walls slope from `y_bot` at the floor to `y_deck` at `z_deck`, then rise vertically to
/// `z_cut_top` so the cutter never widens above the deck or undercuts adjacent standing features.
fn trough_x_stations(
    stations: &[(f64, f64)],
    y_bot: [f64; 2],
    y_deck: [f64; 2],
    z_deck: f64,
    z_cut_top: f64,
) -> Result<Solid> {
    let secs: Vec<_> = stations
        .iter()
        .map(|&(x, zf)| {
            Profile::polygon(&[
                v2(y_bot[0], zf),
                v2(y_bot[1], zf),
                v2(y_deck[1], z_deck),
                v2(y_deck[1], z_cut_top),
                v2(y_deck[0], z_cut_top),
                v2(y_deck[0], z_deck),
            ])
            .place(&Plane::YZ.at(v3(x, 0., 0.)))
        })
        .collect();
    Solid::loft(&secs)
}

/// Lofted trapezoidal drainage cutter running along X from `(x0, z0)` to `(x1, z1)`.
fn trough_x(
    x0: f64,
    z0: f64,
    x1: f64,
    z1: f64,
    y_bot: [f64; 2],
    y_deck: [f64; 2],
    z_deck: f64,
    z_cut_top: f64,
) -> Result<Solid> {
    trough_x_stations(&[(x0, z0), (x1, z1)], y_bot, y_deck, z_deck, z_cut_top)
}

/// Lofted trapezoidal cutter for an outboard eave ramp along Y:
/// flat bottom `x_bot`, outer solid inward-sloping planar ramp passing cleanly through
/// `(x_crest, z_crest)` and rising vertically past `z_crest` to `z_cut_top`, and inner 45° chamfer
/// hitting `z_deck` then rising vertically to `z_cut_top` so standing clips/hooks above `z_deck`
/// are never undercut.
fn wing_trough_stations(
    stations: &[(f64, f64)],
    x_bot: [f64; 2],
    x_crest: f64,
    z_crest: f64,
    outer_positive: bool,
    inner_flare: f64,
    z_deck: f64,
    z_cut_top: f64,
) -> Result<Solid> {
    let mut secs = Vec::with_capacity(stations.len());
    for &(y, zf) in stations {
        let dz_deck = z_deck - zf;
        let pts = if outer_positive {
            let x_in = x_bot[0] - inner_flare * dz_deck;
            vec![
                v2(x_bot[0], zf),
                v2(x_bot[1], zf),
                v2(x_crest, z_crest),
                v2(x_crest, z_cut_top),
                v2(x_in, z_cut_top),
                v2(x_in, z_deck),
            ]
        } else {
            let x_in = x_bot[1] + inner_flare * dz_deck;
            vec![
                v2(x_bot[0], zf),
                v2(x_bot[1], zf),
                v2(x_in, z_deck),
                v2(x_in, z_cut_top),
                v2(x_crest, z_cut_top),
                v2(x_crest, z_crest),
            ]
        };
        secs.push(Profile::polygon(&pts).place(&Plane::XZ.at(v3(0., y, 0.))));
    }
    Solid::loft(&secs)
}

/// Planar Y-end stopper used to clip an extended wing trough cutter along a flat ramp plane passing
/// through `(y_bot, z_bot) -> (y_top, z_top)`. The plane continues straight down to `z_floor` below
/// the trough so the cut intersects the trough floor cleanly without grazing vertices, producing
/// crisp planar-to-planar miter lines at the outer eave ramp with zero twisted quads.
fn plane_stop_y(
    x_span: [f64; 2],
    y_far: f64,
    y_bot: f64,
    z_bot: f64,
    y_top: f64,
    z_top: f64,
    z_floor: f64,
    z_ceil: f64,
) -> Result<Solid> {
    let slope_y = (y_top - y_bot) / (z_top - z_bot);
    let y_at_floor = y_bot + slope_y * (z_floor - z_bot);
    Plane::YZ.at(v3(x_span[0], 0., 0.)).extrude(
        &Profile::polygon(&[
            v2(y_far, z_floor),
            v2(y_at_floor, z_floor),
            v2(y_top, z_top),
            v2(y_top, z_ceil),
            v2(y_far, z_ceil),
        ]),
        x_span[1] - x_span[0],
    )
}

/// Planar X-end stopper mirroring `plane_stop_y`, used to clip an X-running trough cutter along
/// a flat ramp plane passing through `(x_bot, z_bot) -> (x_top, z_top)`.
fn plane_stop_x(
    y_span: [f64; 2],
    x_far: f64,
    x_bot: f64,
    z_bot: f64,
    x_top: f64,
    z_top: f64,
    z_floor: f64,
    z_ceil: f64,
) -> Result<Solid> {
    let slope_x = (x_top - x_bot) / (z_top - z_bot);
    let x_at_floor = x_bot + slope_x * (z_floor - z_bot);
    Plane::XZ.at(v3(0., y_span[1], 0.)).extrude(
        &Profile::polygon(&[
            v2(x_far, z_floor),
            v2(x_at_floor, z_floor),
            v2(x_top, z_top),
            v2(x_top, z_ceil),
            v2(x_far, z_ceil),
        ]),
        y_span[1] - y_span[0],
    )
}

/// Three-side beveled truncated pyramid for a side M5 counterbore dam:
/// flat crown `sy ± half_top` out to `x_out_top` at `z_top`, ramping smoothly down at 45° fore and
/// aft AND sloping smoothly outboard to `x_out_bot` at `z_ramp_bot` (below the trough floor), with
/// zero 90° vertical faces on any exposed side.
fn m5_dam_frustum(
    x_in: f64,
    x_out_top: f64,
    x_out_bot: f64,
    sy: f64,
    half_top: f64,
    z_bot: f64,
    z_ramp_bot: f64,
    z_top: f64,
    z_cap: f64,
) -> Result<Solid> {
    let ramp = z_top - z_ramp_bot;
    let rect = |xa: f64, xb: f64, y0: f64, y1: f64| {
        let (x0, x1) = (xa.min(xb), xa.max(xb));
        Profile::polygon(&[v2(x0, y0), v2(x1, y0), v2(x1, y1), v2(x0, y1)])
    };
    let base_prof = rect(x_in, x_out_bot, sy - half_top - ramp, sy + half_top + ramp);
    let top_prof = rect(x_in, x_out_top, sy - half_top, sy + half_top);
    let foot = Plane::XY.at(v3(0., 0., z_bot)).extrude(&base_prof, z_ramp_bot - z_bot)?;
    let mid = Solid::loft(&[
        base_prof.place(&Plane::XY.at(v3(0., 0., z_ramp_bot))),
        top_prof.place(&Plane::XY.at(v3(0., 0., z_top))),
    ])?;
    let mut s = foot.union(&mid)?;
    if z_cap > z_top {
        let cap = Plane::XY.at(v3(0., 0., z_top)).extrude(&top_prof, z_cap - z_top)?;
        s = s.union(&cap)?;
    }
    Ok(s)
}

/// 45°-chamfered circular dry island protecting a conduit bore on a sloped wet-deck apron without
/// leaving an abrupt 90° cylindrical wall.
fn conduit_island(
    center: V2,
    r_top: f64,
    flare: f64,
    z_bot: f64,
    z_top: f64,
    z_cap: f64,
) -> Result<Solid> {
    let z_mid = z_top - flare;
    let lower = cylinder(center, z_bot, z_mid, r_top + flare)?;
    let bevel = Solid::cone(v3(center.x, center.y, z_mid), V3::Z, r_top + flare, r_top, flare)?;
    let upper = cylinder(center, z_top, z_cap, r_top)?;
    Solid::union_all(&[lower, bevel, upper])
}

/// Integral above-core watershed drainage in appliance world coordinates, transformed into the
/// cap's native frame: solid inward-sloping outboard east/west eave ramps (`|X| = 90.2 -> 97.8`,
/// flat on `Z246.0`, tapered 45° at both ends, no thin vertical outer lip), side M5 counterbore
/// dams, a mitered chamfered 1.6 mm PCB cofferdam berm flush with the west edge and transverse
/// trough lip, and monotonically sloped 45°-chamfered drainage channels preserving ≥ 2.4–5.6 mm
/// plate floor and leaving every conduit bore on a dry `Z253.4` island, discharging through one
/// front scupper (`X47.25..52.25, Y182.6, Z248.4`) onto the front-bottom watershed basin.
fn apply_watershed(body: Solid, h: f64) -> Result<Solid> {
    let t = world_to_cap();
    let z_top = cap_face_z();
    let z_bot = z_top - h;
    let z_cut_top = z_top + 0.5;

    // 1. Outboard east & west solid eave wings (flat print underside at Z = 246.0, 0.7 mm inside
    //    enclosure-back-top's ±98.5 mm walls). Both fore and aft ends taper smoothly into the main
    //    lid outline with obtuse bevels (clearing enclosure-front-top at Y<=217.8 and fusing cleanly
    //    into the lid's R11.7 rear corners with zero cleft or protruding step).
    let east_wing = Plane::XY.at(v3(0., 0., z_bot)).extrude(
        &Profile::polygon(&[
            v2(88.9, 219.0),
            v2(90.2, 219.0),
            v2(97.8, 223.0),
            v2(97.8, 456.0),
            v2(84.0, 461.5),
            v2(88.9, 452.0),
        ]),
        252.0 - z_bot,
    )?;
    let west_wing = Plane::XY.at(v3(0., 0., z_bot)).extrude(
        &Profile::polygon(&[
            v2(-97.8, 287.7),
            v2(-90.2, 282.6),
            v2(-88.9, 282.6),
            v2(-88.9, 452.0),
            v2(-84.0, 461.5),
            v2(-97.8, 456.0),
        ]),
        250.0 - z_bot,
    )?;

    // Seal the open outward slots of the four side M5 head pockets with >=2.0 mm top / 3.4 mm base
    // solid walls while preserving full Ø9.0 mm counterbores and vertical driver paths, sloping all
    // three exposed faces (fore 45°, aft 45°, outboard 71.6°) smoothly into the side troughs.
    let cbore_r = core::HEAD_CBORE_RADIUS;
    let dam_ramp_bot = 248.6;
    let dam_out_top = 90.9;
    let dam_out_bot = 92.5;
    let mut additions = vec![east_wing, west_wing];
    for sy in [368.8_f64, 433.8] {
        additions.push(
            m5_dam_frustum(88.5, dam_out_top, dam_out_bot, sy, 6.0, z_bot, dam_ramp_bot, z_top, z_top)?
                .cut(&cylinder(v2(84.4, sy), z_bot - 1., z_top + 1., cbore_r)?)?,
        );
        additions.push(
            m5_dam_frustum(-88.5, -dam_out_top, -dam_out_bot, sy, 6.0, z_bot, dam_ramp_bot, z_top, z_top)?
                .cut(&cylinder(v2(-84.4, sy), z_bot - 1., z_top + 1., cbore_r)?)?,
        );
    }

    // 2. Integral mitered chamfered 1.6 mm PCB cofferdam berm shielding the controller PCB and
    //    front-west WAGO wells. Its aft toe lands at exactly Y=286.0 on Z=z_top (flush with the
    //    transverse trough lip) and its west end sits flush with the lid's X=-90.2 edge.
    let berm_base = [
        v2(-90.2, 282.6),
        v2(18.4, 282.6),
        v2(18.4, 215.0),
        v2(21.8, 215.0),
        v2(21.8, 286.0),
        v2(-90.2, 286.0),
    ];
    let berm_crest = [
        v2(-90.2, 283.8),
        v2(19.6, 283.8),
        v2(19.6, 216.2),
        v2(20.6, 216.2),
        v2(20.6, 284.8),
        v2(-90.2, 284.8),
    ];
    let berm_root = Plane::XY.at(v3(0., 0., z_top - 0.3)).extrude(&Profile::polygon(&berm_base), 0.3)?;
    let berm_top = Solid::loft(&[
        Profile::polygon(&berm_base).place(&Plane::XY.at(v3(0., 0., z_top))),
        Profile::polygon(&berm_crest).place(&Plane::XY.at(v3(0., 0., z_top + 1.6))),
    ])?;
    additions.push(berm_root.union(&berm_top)?);

    let added = Solid::union_all(&additions)?.transformed(&t);
    let body = body.union(&added)?;

    // Dry islands keeping all six conduit bores (45°-beveled conical collars) and the four
    // three-side beveled side M5 counterbore dams proud at Z253.4 with zero abrupt vertical walls.
    let dry_islands = Solid::union_all(&[
        conduit_island(v2(59.10, 354.66), 6.5, 1.5, z_bot, z_top, z_cut_top + 1.0)?,  // co2-in
        conduit_island(v2(77.50, 359.51), 6.5, 1.5, z_bot, z_top, z_cut_top + 1.0)?,  // soda-out
        conduit_island(v2(45.00, 408.00), 7.0, 1.5, z_bot, z_top, z_cut_top + 1.0)?,  // reservoir-a draw
        conduit_island(v2(56.00, 426.30), 7.0, 1.5, z_bot, z_top, z_cut_top + 1.0)?,  // reservoir-a fill
        conduit_island(v2(-78.00, 320.00), 6.5, 1.5, z_bot, z_top, z_cut_top + 1.0)?, // sensor-cable
        conduit_island(v2(-81.64, 420.00), 5.6, 0.5, z_bot, z_top, z_cut_top + 1.0)?, // water-in guide collar
        m5_dam_frustum(63.0, dam_out_top, dam_out_bot, 368.8, 6.0, z_bot, dam_ramp_bot, z_top, z_cut_top + 1.0)?,   // east fore M5 dam
        m5_dam_frustum(63.0, dam_out_top, dam_out_bot, 433.8, 6.0, z_bot, dam_ramp_bot, z_top, z_cut_top + 1.0)?,   // east aft M5 dam
        m5_dam_frustum(-54.0, -dam_out_top, -dam_out_bot, 368.8, 6.0, z_bot, dam_ramp_bot, z_top, z_cut_top + 1.0)?, // west fore M5 dam
        m5_dam_frustum(-77.0, -dam_out_top, -dam_out_bot, 433.8, 6.0, z_bot, dam_ramp_bot, z_top, z_cut_top + 1.0)?, // west aft M5 dam
    ])?;

    // 3. Monotonically gravity-sloped 45°-chamfered drainage channels (Z251.6 -> Z248.4 at front
    //    scupper) with solid inward-sloping planar outer eave ramps (1.0 mm outer crest at
    //    |X|=96.8..97.8, no freestanding thin vertical lip), 45° inner chamfers onto the main deck,
    //    and pure planar end miters coplanar with the intersecting cross-troughs (zero vertical
    //    cliffs, zero twisted quads).
    let fore_stop_east = plane_stop_y([80.0, 99.0], 216.0, 225.4, 248.65, 223.4, z_top, z_bot - 1.0, z_cut_top + 1.0)?;
    let rear_stop_east = plane_stop_y([80.0, 99.0], 462.0, 452.0, 250.60, 452.8, z_top, z_bot - 1.0, z_cut_top + 1.0)?;
    let east_trough = wing_trough_stations(
        &[
            (220.0, 248.6333), // linear extension: exact Z=248.6500 at Y=225.40
            (290.2, 248.85),
            (458.0, 250.6649), // linear extension: exact Z=250.6000 at Y=452.00
        ],
        [91.2, 92.6],
        96.8,
        252.0,
        true,
        1.0,
        z_top,
        z_cut_top,
    )?
    .cut(&fore_stop_east)?
    .cut(&rear_stop_east)?
    .cut(&dry_islands)?;

    // West trough bottom runs X=-92.6..-90.2 (starting its inner chamfer right under the main lid's
    // X=-90.2 edge so no tapered Z=250.0 wing sliver can form), with a ~60° inner chamfer hitting
    // Z253.4 at X=-87.8..−87.9 (outboard of pump_discharge_clip at X=-87.43 and water-in at X=-87.24).
    let fore_stop_west = plane_stop_y([-99.0, -80.0], 280.0, 289.45, 249.05, 286.0, z_top, z_bot - 1.0, z_cut_top + 1.0)?;
    let rear_stop_west = plane_stop_y([-99.0, -80.0], 462.0, 452.0, 249.30, 456.1, z_top, z_bot - 1.0, z_cut_top + 1.0)?;
    let west_trough_stations = [
        (285.0, 249.0432), // linear extension: exact Z=249.0500 at Y=289.45
        (458.0, 249.3092), // linear extension: exact Z=249.3000 at Y=452.00
    ];
    let west_trough_x_bot = [-92.6, -90.2];
    let west_trough_floor_z = |y: f64| -> f64 {
        let [(y0, z0), (y1, z1)] = west_trough_stations;
        z0 + (z1 - z0) * (y - y0) / (y1 - y0)
    };
    let west_trough = wing_trough_stations(
        &west_trough_stations,
        west_trough_x_bot,
        -96.8,
        250.0,
        false,
        0.56,
        z_top,
        z_cut_top,
    )?
    .cut(&fore_stop_west)?
    .cut(&rear_stop_west)?
    .cut(&dry_islands)?;

    // Narrow-apex V-chamfered transverse interceptor trench (1.5 mm flat bottom, ~50° sloped walls)
    // spanning exactly X=-92.6..+92.6 to match both wing trough outer floor edges with zero step,
    // and meeting pcb_back_curb's aft toe at Y=286.000 on Z=z_top.
    let transverse = trough_x(
        -92.6,
        249.05,
        92.6,
        248.85,
        [289.45, 290.95],
        [286.0, 294.4],
        z_top,
        z_cut_top,
    )?;

    // Coplanar at X=-15 with transverse's floor (248.966) and flush at Y=348.5 with the pump cover
    // recess floor (z_top - cover_channel_recess_mm = 250.05) so zero step dams the pump bay.
    let pump_c = pump::cradle();
    let pump_recess_z = z_top - pump_c.selected.cover_channel_recess_mm;
    let pump_drain = trough_y(
        290.2,
        248.966,
        348.5,
        pump_recess_z,
        [-16.0, -14.0],
        [-18.5, -11.5],
        z_top,
        z_cut_top,
    )?;

    // Chamfered lateral drain from the pump west snap-cap wing pocket into west_trough.
    // Its south deck edge sits flush with the pocket's fore wall so no lip forms at the corner,
    // staying clear of west_m5_fore's dam and pump_discharge_clip's root while falling ~3.4%
    // from the pocket floor onto west_trough's flat bottom without undercutting it.
    let pump_s = &pump_c.station;
    let y_pocket_fore = pump_s.y0 - cap::fits().running;
    let x_pocket_west = pump_s.axis_x - (pump_s.outer + pump::wing::TIP_RELEASE_ROOM);
    let z_pocket_floor = pump_c.centre[2] - pump_s.ceiling;
    let pump_west_drain_y_deck = [y_pocket_fore, y_pocket_fore + 9.0];
    let pump_west_drain_y_bot = [y_pocket_fore + 3.5, y_pocket_fore + 5.5];
    let x_west_mid = 0.5 * (west_trough_x_bot[0] + west_trough_x_bot[1]);
    let z_west_join = west_trough_floor_z(pump_west_drain_y_bot[1]);
    let pump_west_drain = trough_x_stations(
        &[
            (x_west_mid, z_west_join),
            (west_trough_x_bot[1], z_west_join),
            (x_pocket_west, z_pocket_floor),
            (x_pocket_west + 0.5, z_pocket_floor),
        ],
        pump_west_drain_y_bot,
        pump_west_drain_y_deck,
        z_top,
        z_cut_top,
    )?;

    // Rear collector clears the pump cradle (X21.40) with a 45° west end ramp (X24.8 -> 23.0),
    // clears Res-A air hole (Y446.4), leaves 1.90 mm ahead of rear M5 #4, and reaches X=92.6 flush.
    let rear_west_stop = plane_stop_x([448.0, 454.5], 19.0, 24.8, 251.574, 23.0, z_top, z_bot - 1.0, z_cut_top + 1.0)?;
    let rear_trench = trough_x(
        21.0,
        251.629,
        92.6,
        250.60,
        [450.7, 452.0],
        [449.5, 452.8],
        z_top,
        z_cut_top,
    )?
    .cut(&rear_west_stop)?;

    // Coplanar aft wall (Y226.5..229.0) and flat Z248.50 entry into collector_basin (X83.0..85.5).
    let east_turn = trough_x_stations(
        &[(83.0, 248.50), (85.5, 248.50), (92.6, 248.65)],
        [225.4, 226.5],
        [223.4, 229.0],
        z_top,
        z_cut_top,
    )?;

    // Chamfered front-east collector basin (stays strictly inside X74..88, Y201.4..229 above Z=z_top
    // so the J1/J2 cable bank at Y<=200.6 is never undercut).
    let basin_deck = [
        v2(74.0, 201.4),
        v2(88.0, 201.4),
        v2(88.0, 229.0),
        v2(74.0, 229.0),
    ];
    let basin_lower = Solid::loft(&[
        Profile::polygon(&[
            v2(76.5, 203.9),
            v2(85.5, 203.9),
            v2(85.5, 226.5),
            v2(76.5, 226.5),
        ])
        .place(&Plane::XY.at(v3(0., 0., 248.50))),
        Profile::polygon(&basin_deck).place(&Plane::XY.at(v3(0., 0., z_top))),
    ])?;
    let basin_cap = Plane::XY.at(v3(0., 0., z_top)).extrude(&Profile::polygon(&basin_deck), z_cut_top - z_top)?;
    let collector_basin = basin_lower.union(&basin_cap)?;

    // Clears Reservoir A fore C2 clip root (Y>=205.75), enters collector_basin flat at Z248.50, and
    // miters cleanly at X48.65..47.25 coplanar with front_scupper's west sloped wall.
    let cross_west_stop = plane_stop_x([200.0, 207.0], 43.0, 48.65, 248.45, 47.25, z_top, z_bot - 1.0, z_cut_top + 1.0)?;
    let front_cross = trough_x_stations(
        &[(45.0, 248.4434), (76.5, 248.50), (78.5, 248.50)],
        [202.8, 204.2],
        [201.4, 205.5],
        z_top,
        z_cut_top,
    )?
    .cut(&cross_west_stop)?;

    // Front scupper centered between wago-sensors (X44.05) and M5 #1 (X55.50), keeping >=3.2 mm
    // solid wall on both sides while mitering cleanly at Y204.2..205.5 coplanar with front_cross.
    let scupper_aft_stop = plane_stop_y([46.0, 54.0], 210.0, 204.2, 248.45, 205.5, z_top, z_bot - 1.0, z_cut_top + 1.0)?;
    let front_scupper = trough_y(
        182.0,
        248.40,
        207.0,
        248.4563,
        [48.65, 50.85],
        [47.25, 52.25],
        z_top,
        z_cut_top,
    )?
    .cut(&scupper_aft_stop)?;

    // 4. Shallow sloped wet-deck aprons with 45°-beveled non-trough ends and 45°-chamfered dry
    //    islands so zero abrupt vertical steps interrupt the deck or side troughs.
    let apron_east_mid = beveled_slope_x([292.0, 350.0], false, true, 26.0, z_top, 90.0, 252.2, z_top, z_bot, z_cut_top)?.cut(&dry_islands)?;
    let apron_east_aft = slope_x([372.0, 451.0], 64.0, z_top, 90.0, 252.2, z_cut_top)?.cut(&dry_islands)?;
    let apron_west_mid = slope_x([292.0, 364.0], -90.0, 252.2, -55.0, z_top, z_cut_top)?.cut(&dry_islands)?;
    let apron_vb = beveled_slope_x([231.5, 261.0], true, true, 62.0, z_top, 90.0, 252.2, z_top, z_bot, z_cut_top)?;

    let cuts = Solid::union_all(&[
        east_trough,
        west_trough,
        transverse,
        pump_drain,
        pump_west_drain,
        rear_trench,
        east_turn,
        collector_basin,
        front_cross,
        front_scupper,
        apron_east_mid,
        apron_east_aft,
        apron_west_mid,
        apron_vb,
    ])?
    .transformed(&t);

    body.cut(&cuts)
}

// --- The lid -------------------------------------------------------------------------------------

/// The equipment lid: one uniform plate on its flat underside, the clamp screws' recessed heads,
/// the conduits' bores and countersinks, reservoir B's fill channel and its holder's window, the
/// straight guides, the board's deck columns, and the mounts the crown's parts stand in.
fn top_lid() -> Result<Solid> {
    let fits = cap::fits();
    let h = core::foam_cap_lid_height(&fits);
    let floor = core::WALL_AND_FLOOR_THICKNESS;
    let through = cap::lid_cut_through_depth();
    let bore = core::CAP_CONDUIT_BORE_RADIUS;
    let t = world_to_cap();
    let head_depth = core::head_cbore_depth(&fits);
    let mut body = outline(0., h, 0.)?.cut(&head_pockets(h - head_depth, head_depth)?)?;
    let mut cuts = vec![];
    for (station, _) in core::lid_attachment_stations() {
        cuts.push(cylinder(xy(station), 0., through, core::screw_clearance_radius(&fits))?);
    }
    for conduit in cap::conduits::lid_bores() {
        cuts.push(cylinder(xy(conduit.xy), 0., through, cap::conduits::bore_radius(conduit.name))?);
    }
    for conduit in cap::conduits::reliefs() {
        let p = xy(conduit.xy);
        cuts.push(Solid::cone(v3(p.x, p.y, h - floor), V3::Z, bore, core::cap_conduit_entry_relief_radius(), floor)?);
    }
    cuts.push(b_channel()?);
    let guides = cap::conduits::straight_guides();
    for g in &guides {
        let p = p3(g.point);
        cuts.push(Solid::cylinder(v3(p.x, p.y, g.floor - 1.), V3::Z, bore, p.z + 2. - g.floor)?.transformed(&t));
    }
    body = body.cut(&Solid::union_all(&cuts)?)?;
    for g in &guides {
        let p = t.point(p3(g.point));
        let guide = cylinder(v2(p.x, p.y), 0., p.z, bore + cap::conduits::GUIDE_WALL)?
            .cut(&cylinder(v2(p.x, p.y), -OVERCUT, p.z + 1., bore)?)?;
        body = body.union(&guide)?;
    }
    // The window slides over the holder's flat top as the lid seats.
    let [lo, hi] = cap::b_fill::holder_bounds();
    let gap = cap::b_fill::WINDOW_CLEARANCE;
    body = body.cut(&box3(lo[0] - gap, hi[0] + gap, lo[1] - gap, hi[1] + gap, -OVERCUT, h + OVERCUT))?;
    let bore_depth = cap::deck::bore_depth();
    for column in cap::deck::columns() {
        let p = xy(column.xy);
        body = body
            .union(&cylinder(p, h - OVERCUT, column.top, core::DECK_MOUNT_BOSS_RADIUS)?)?
            .cut(&cylinder(p, column.top - bore_depth, column.top + OVERCUT, core::DECK_MOUNT_BORE_RADIUS)?)?;
    }
    body = body.union(&pump_cradle()?)?.union(&valve_wall()?)?;
    body = body.union(&split_clip(&cap::clips::vb_return_bend()?, None)?.transformed(&t))?;
    let (stock, pockets) = wells()?;
    body = body.union(&stock.intersect(&outline(-1., stock.bounds().max.z + 1., 0.)?)?)?.cut(&pockets)?;
    body = body.union(&a_seats()?)?;
    let wall = cap::valve::wall();
    let feed = cap::clips::va_feed()?;
    body = body.union(&split_clip(&feed.bend, Some(p3(feed.exit)))?.transformed(&t))?;
    body = body.union(&pump_discharge_clip()?.transformed(&t))?;
    body = body.union(&flavor_a_clip(&cap::clips::flavor_a(), &wall)?.transformed(&t))?;
    body = body.union(&flavor_b_clip(&cap::clips::flavor_b())?.transformed(&t))?;
    for clip in cap::clips::straight_clips() {
        body = body.union(&tube_clip(&clip)?.transformed(&t))?;
    }
    let bank = cap::cables::manifold_bank();
    let hook = cap::cables::level_hook();
    body = body
        .union(&cable_seat(&bank_profile(bank)?, bank.origin, bank.span)?)?
        .union(&cable_seat(&hook_profile(&hook)?, hook.origin, hook.span)?)?;
    let air_top = body.bounds().max.z + OVERCUT;
    let mut air = vec![];
    for hole in cap::air_holes() {
        air.push(cylinder(xy(hole.xy), -OVERCUT, air_top, hole.radius)?);
    }
    // One straight shallow recess clears the pump's molded cover and its forward head.
    let c = pump::cradle();
    let cx = c.centre[0];
    let fy = c.frame.translation_mm[1];
    let fore = c.selected.cover_channel_fore_native_x_mm;
    let aft = c.selected.rail_stop_native_x_mm[1][1];
    let face = cap_face_z();
    let half = pump::CHANNEL_HALF_WIDTH;
    let recess = box3(cx - half, cx + half, fy + fore - OVERCUT, fy + aft + OVERCUT, face - c.selected.cover_channel_recess_mm, face + OVERCUT)
        .transformed(&t);
    // Each continuous cut reaches from the motor cradle into the plate, leaving solid stock
    // behind the guide, the 45-degree retaining shoulder and the lead-in at either end.
    let s = &c.station;
    let (y0, y1) = (s.y0 - fits.running, s.y1 + fits.running);
    let cheek = s.cheek();
    let pilot = cheek.last().unwrap()[0];
    let inner = s.outer - equipment_snap::WALL;
    let base = pump::SPLIT - fits.slip;
    let shoulder = base + pump::wing::SHOULDER_STOP_TRAVEL;
    let mut tips = vec![];
    for side in [-1., 1.] {
        let at = |r, d| v2(s.axis_x + side * r, d);
        let far = s.outer + pump::wing::TIP_RELEASE_ROOM;
        let mut profile = vec![at(half, pump::SPLIT - 1.), at(far, pump::SPLIT - 1.), at(far, s.ceiling)];
        profile.extend(cheek.iter().map(|[r, d]| at(*r, *d)));
        profile.extend([at(pilot, pump::wing::ROOT_RADIUS + fits.running),
                        at(inner - pump::wing::ROOT_RADIUS - fits.running, shoulder), at(half, shoulder)]);
        let pocket = Plane::XZ.at(v3(0., y1, 0.)).extrude(&Profile::polygon(&profile), y1 - y0)?;
        tips.push(pump_cap_world(&pocket, c).transformed(&t));
    }
    // An air tube's passage nearer than a wall to the east pocket's aft corner opens into it: the
    // pocket's floor runs out to the tube's axis and, behind the cap, aft to it, so both of its
    // walls end square on the passage.
    let east = s.axis_x + s.outer;
    for hole in cap::air_holes() {
        let p = hsm_cold_core_layout::cap::cap_to_world([hole.xy[0], hole.xy[1], 0.]);
        if (p[0] - east - pump::wing::TIP_RELEASE_ROOM).hypot(p[1] - y1) - hole.radius < core::OUTER_SHELL_WALL {
            tips.push(box3(east, p[0], y0, p[1], c.centre[2] - s.ceiling, face + OVERCUT).transformed(&t));
        }
    }
    let body = body.cut(&Solid::union_all(&air)?)?.cut(&recess)?.cut_all(&tips)?;
    let body = body.cut_all(&host_recesses(&outline(0., h, 0.)?, h - head_depth, head_depth)?)?;
    apply_watershed(body, h)
}

// --- The numbers the machine reads -------------------------------------------------------------------

/// `foam-cap.numbers.json`: the pump's mount, the wiring's wells and the
/// conduits the wiring's cables pass, as the whole machine reads them.
fn machine_numbers(dir: &std::path::Path) -> Result<()> {
    let c = pump::cradle();
    let s = &c.station;
    let free_tip = s.wing().iter().map(|p| p[1]).fold(f64::NEG_INFINITY, f64::max);
    let station = json!({
        "axis_x": s.axis_x, "y0": s.y0, "y1": s.y1, "split": pump::SPLIT,
        "inner": s.outer - equipment_snap::WALL, "outer": s.outer, "tip": free_tip, "ceiling": s.ceiling,
        "straight_foot_mm": pump::wing::STRAIGHT_FOOT, "spring_join_mm": s.join,
        "fixed_guide_radius_and_depth_mm": s.cheek(), "root_radius": pump::wing::ROOT_RADIUS,
        "saddle_drop_mm": pump::wing::SADDLE_DROP, "tool_angle_degrees": pump::TOOL_ANGLE_DEGREES,
        "tool_end_stock": pump::TOOL_END_STOCK, "tool_outer_edges": [s.axis_x - s.outer, Value::Null], "tool_ports": [],
    });
    let rails: Vec<Value> = c
        .rails
        .iter()
        .map(|r| json!({"side": r.side, "outer_y_mm": r.outer_y, "floor_planes": r.floor_planes}))
        .collect();
    let mut cap_datum = json!({
        "band_native_x_mm": c.band, "can": c.can, "centre_world_mm": c.centre,
        "cover_room_native_y_mm": c.cover_room,
        "frame": {"reference": c.frame.reference, "rotation": c.frame.rotation, "translation_mm": c.frame.translation_mm},
        "rail_rooms": rails, "seat_bore_radius_mm": c.seat_bore_radius, "selected": c.selected,
        "bore_radius_mm": c.bore_radius, "snap_station": station, "cap_band_native_x_mm": c.cap_band,
        "pocket_band_native_x_mm": c.pocket_band, "stock_half_width_mm": c.stock_half_width,
    });
    let mut datum = cap_datum.clone();
    datum["caps"] = json!([cap_datum.take()]);
    datum["end_stock_mm"] = json!(c.end_stock);

    let wells: Vec<Value> = cap::wells::wells()
        .iter()
        .map(|w| {
            json!({"name": w.name, "pose": {"parent": cap::wells::HOST, "rotation": w.rotation,
                   "size": w.wago.size, "translation_mm": w.translation}})
        })
        .collect();

    let conduits: serde_json::Map<String, Value> =
        cap::conduits::lid_bores().iter().map(|c| (c.name.to_owned(), json!(c.xy))).collect();

    let numbers = json!({
        "pump": datum, "wells": wells, "conduits": conduits,
    });
    let mut text = Vec::new();
    let mut writer = serde_json::Serializer::with_formatter(&mut text, serde_json::ser::PrettyFormatter::with_indent(b" "));
    numbers.serialize(&mut writer)?;
    text.push(b'\n');
    presentation::printed::keep(&dir.join("foam-cap.numbers.json"), &text)
}
