use super::*;
use model::{Body, Colour, Segment, V, add, mul, sub};
use wire_request::{Cylinder, Shape};
use hsm_enclosure_numbers::junctions::final_join_id;
const RING_BORE: f64 = 3.2;
fn cylinder(radius: f64, height: f64, base: V, axis: V) -> Cylinder {
    Cylinder {
        radius_mm: radius,
        height_mm: height,
        base_mm: base,
        axis,
    }
}

/// The carbonator's earth ring on its bond's contact plane, with the bond it lands on.
fn ring(src: &sources::Sources) -> Result<(Shape, sources::Bond)> {
    let d = terminals::bond(src)?;
    let t = d.ring_tongue_thickness_mm;
    let eye = d.ring_eye_diameter_mm;
    let barrel = d.ring_barrel_diameter_mm;
    let reach = d.ring_barrel_length_mm;
    Ok((
        Shape::Ring {
            eye: cylinder(eye / 2., t, [0.; 3], [0., 0., 1.]),
            bore: cylinder(RING_BORE / 2., t + 2., [0., 0., -1.], [0., 0., 1.]),
            barrel: cylinder(barrel / 2., reach, [eye / 2. - 1., 0., barrel / 2.], [1., 0., 0.]),
            origin_mm: d.contact_point_mm,
            x_dir: d.wire_outward,
            normal: d.contact_outward,
        },
        d,
    ))
}

/// The final joins, the earth ring, the connector housings and the fuse leads and splices as
/// bodies to cut, and each as the review lists it.
pub fn inputs(
    src: &sources::Sources,
    at: &terminals::State,
    connections: &[graph::Connection],
) -> Result<(Vec<Body>, BTreeMap<String, Value>)> {
    let mut records = BTreeMap::new();
    let mut bodies = Vec::new();
    let terminals = &at.terminals;
    for (name, row) in src.placements()? {
        let Some(id) = final_join_id(&name) else { continue };
        let mut used = BTreeSet::new();
        for connection in connections {
            for terminal in [&connection.start, &connection.end] {
                if terminal.starts_with(&format!("join-{id}.")) {
                    used.insert(terminal.to_owned());
                }
            }
        }
        let unused = (1..=3)
            .filter(|i| !used.contains(&format!("join-{id}.{i}")))
            .collect::<Vec<_>>();
        records.insert(name, json!({"kind":"WAGO 221-413 final connection","size":"413","parent":row.parent,"translation_mm":row.pose.translation_mm,"rotation":row.pose.rotation,"terminal_ids":used,"unused_ports":unused,"mount":"Blind insertion well in the seam-to-roof bank on the west wall","assembly":"Close the quadrants, terminate through the funnel opening, and seat the connectors before fitting the frame."}));
    }
    let name = "terminal-carbonator-pe";
    let (ring, bond) = ring(src)?;
    bodies.push(Body {
        name: name.into(),
        shape: ring,
        colour: Colour::Srgb([0.32, 0.55, 0.30]),
    });
    records.insert(name.into(), json!({"kind":"M3 closed-ring earth terminal for solid 16 AWG","terminal_ids":["carbonator.PE"],"attachment":"cold-core/carbonator-tube","status":"Nominal ring envelope and rim clamp datums; terminal selection and physical fit pending","tongue_thickness_mm":bond.ring_tongue_thickness_mm,"barrel_diameter_mm":bond.ring_barrel_diameter_mm,"barrel_length_mm":bond.ring_barrel_length_mm}));
    let mut xh_headers: BTreeMap<String, Vec<&terminals::Terminal>> = BTreeMap::new();
    for (id, terminal) in terminals {
        if terminal.kind != "JST-XH" {
            continue;
        }
        let header = id
            .split_once('.')
            .with_context(|| format!("JST-XH terminal id missing header prefix: {id}"))?
            .0;
        xh_headers
            .entry(header.to_owned())
            .or_default()
            .push(terminal);
    }
    let mut xh_headers = xh_headers.into_iter().collect::<Vec<_>>();
    xh_headers.sort_by(|(a, _), (b, _)| {
        let board_num = |h: &str| h.strip_prefix('J').and_then(|s| s.parse::<u32>().ok());
        match (board_num(a), board_num(b)) {
            (Some(na), Some(nb)) => na.cmp(&nb),
            (Some(_), None) => std::cmp::Ordering::Less,
            (None, Some(_)) => std::cmp::Ordering::Greater,
            (None, None) => a.cmp(b),
        }
    });
    for (header, mut pins) in xh_headers {
        ensure!(
            pins.len() >= 2,
            "JST-XH header {header} has fewer than 2 pins ({})",
            pins.len()
        );
        pins.sort_by_key(|p| p.pin.parse::<i64>().unwrap());
        let first = pins.first().context("connector pins")?;
        let last = pins.last().unwrap();
        let a = first.point;
        let b = last.point;
        let centre = mul(add(a, b), 0.5);
        let row = sub(b, a);
        let axis = first.outward;
        let floor = sub(centre, mul(axis, 7.5));
        let width = (pins.len() as f64 - 1.) * 2.5 + 4.8;
        let name = format!("terminal-{header}");
        let bores = pins
            .iter()
            .map(|p| cylinder(0.98, 7.7, sub(p.point, mul(axis, 7.6)), axis))
            .collect::<Vec<_>>();
        bodies.push(Body {
            name: name.clone(),
            shape: Shape::Housing {
                origin_mm: floor,
                x_dir: row,
                normal: axis,
                dimensions_mm: [width, 5.7, 7.5],
                bores,
            },
            colour: Colour::Srgb([0.86, 0.85, 0.79]),
        });
        let mating = pins
            .iter()
            .map(|p| {
                (
                    p.id.as_str(),
                    json!({"part":p.part,"point":p.point,"outward":p.outward,"pin":p.pin}),
                )
            })
            .collect::<BTreeMap<_, _>>();
        let mut record = json!({
            "kind": "JST-XH housing envelope",
            "housing": format!("XHP-{}", pins.len()),
            "dimensions_mm": [width, 5.7, 7.5],
            "source": "https://www.jst-mfg.com/product/pdf/eng/eXH.pdf",
            "status": "nominal envelope; latch detail and on-hand clone fit unqualified",
            "terminal_ids": pins.iter().map(|p| p.id.clone()).collect::<Vec<_>>(),
            "mating_terminals": mating,
        });
        if first.part == "pcba" {
            record["assembled_height_above_board_mm"] = json!(9.8);
        } else {
            record["assembled_depth_mm"] = json!(14.3);
        }
        records.insert(name, record);
    }
    for (label, lead) in &at.fuse_leads {
        let segments = model::rounded(&lead.points_mm, lead.bend_radius_mm, true, 0.44)?;
        let name = format!("terminal-fuse-{label}-lead");
        bodies.push(Body {
            name: name.clone(),
            shape: Shape::Sweep {
                connection_id: format!("fuse-{label}"),
                points_mm: lead.points_mm.clone(),
                segments: segments.clone(),
                diameter_mm: lead.lead_diameter_mm,
            },
            colour: Colour::Srgb([0.62, 0.63, 0.65]),
        });
        let mut record = serde_json::to_value(lead)?;
        record["kind"] = json!("Dressed thermal-fuse lead");
        record["segments"] = json!(segments);
        record["retained_lead_length_mm"] = json!(
            lead.native_straight_mm + segments.iter().map(Segment::length).sum::<f64>() - 1.5
        );
        record["reference_stub_overlap_mm"] = json!(1.5);
        record["terminal_ids"] = json!([format!("fuse.{label}")]);
        records.insert(name, record);
        let t = at.terminal(&format!("fuse.{label}"))?;
        let p = t.point;
        let axis = t.outward;
        let name = format!("terminal-fuse-{label}-splice");
        bodies.push(Body {
            name: name.clone(),
            shape: Shape::Sleeve {
                outer: cylinder(1.6, 6., p, axis),
                inner: cylinder(1.3, 6.02, sub(p, mul(axis, 0.01)), axis),
            },
            colour: Colour::Srgb([0.04, 0.04, 0.045]),
        });
        records.insert(name, json!({"kind":"Insulated fuse-splice envelope","outer_diameter_mm":3.2,"length_mm":6.,"status":"proposed joint and recovered sleeve profile","terminal_ids":[format!("fuse.{label}")]}));
    }
    Ok((bodies, records))
}
