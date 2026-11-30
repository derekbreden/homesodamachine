//! The request the routes program sweeps from, and the run records the plan's metadata carries:
//! the copper runs first, then every warm-side tube the equipment request routes.
use crate::{copper, design};
use crate::equipment::Equipment;
use crate::routes_program::{Bodies, Insulation, Pose, Request, SuctionInsulation, Sweep};
use anyhow::{Context, Result};
use hsm_layout_data::tube::{Segment, Tube, Unrouted};
use serde::Deserialize;
use serde_json::{Value, json};
use std::collections::BTreeMap;
use std::path::{Path, PathBuf};

/// The program's name for its request and the files it writes.
const NAME: &str = "machine-routes";

/// The body the soda inlet's tube bends through, which its foam sleeve is cut around.
const HOLDER: &str = "soda-bend-holder";

/// Closed-cell CARGEN 1/4" ID × 3/8" wall nitrile foam nominal diameters (mm), matching HSM-0109.
const CARGEN_FOAM_OD_MM: f64 = 25.4;
const CARGEN_FOAM_ID_MM: f64 = 6.35;

/// Placed bodies from the reference stage whose rigid surfaces bound the suction foam sleeve.
const SUCTION_PACK_NEIGHBORS: &[&str] = &["compressor/1", "cold-core/foam-shell"];

/// West-wall sensor-ribbon corridor (`wire-J11-*` flat ribbon at `X -98.2..-96.55`, `Y 113..126`)
/// and inner west-flank plane (`X = -98.50`) where the compliant suction sleeve flattens inside the bay.
const SUCTION_J11_KEEPOUT: [f64; 6] = [-110.0, -96.25, 100.0, 140.0, 15.0, 140.0];
const SUCTION_WEST_WALL_KEEPOUT: [f64; 6] = [-110.0, -98.50, 75.0, 190.0, 15.0, 140.0];

/// Reads a 3x4 affine transform row-major from a prepared instance record.
fn parse_transform(value: &Value) -> Result<Option<[[f64; 4]; 3]>> {
    let Some(rows) = value.as_array() else { return Ok(None) };
    if rows.len() < 3 {
        return Ok(None);
    }
    let mut m = [[0.; 4]; 3];
    for i in 0..3 {
        let row = rows[i].as_array().context("transform row")?;
        for j in 0..4 {
            m[i][j] = row[j].as_f64().context("transform entry")?;
        }
    }
    Ok(Some(m))
}

/// Finds a named placed body inside the references stage's `prepared` output.
fn prepared_body(prepared: &Value, name: &str) -> Result<Bodies> {
    let row = prepared["instances"]
        .as_array()
        .context("prepared instances")?
        .iter()
        .find(|row| row["name"].as_str() == Some(name))
        .with_context(|| format!("prepared pack holds no {name}"))?;
    let model = PathBuf::from(row["model"].as_str().context("prepared body model")?);
    let indices = row["indices"]
        .as_array()
        .context("prepared body indices")?
        .iter()
        .map(|i| Ok(i.as_u64().context("prepared body index")? as usize))
        .collect::<Result<Vec<_>>>()?;
    let transform = parse_transform(&row["transform"])?;
    Ok(Bodies { model, indices, transform })
}

/// What the routes program reads of the equipment request's soda insulation.
#[derive(Deserialize)]
struct Sleeve {
    plan: SleevePlan,
    neighbors: Vec<String>,
    valve_pose: Pose,
    color: Option<[f64; 3]>,
}

/// The foam and the tube it covers, as the soda inlet's plan gives them.
#[derive(Deserialize)]
struct SleevePlan {
    foam_segments: Vec<Segment>,
    nominal_foam_od_mm: f64,
    nominal_foam_id_mm: f64,
    tube_segments: Vec<Segment>,
    tube_od_mm: f64,
    tube_id_mm: f64,
}

/// The routes program's request: the copper runs, the equipment request's tubes, and the soda foam.
///
/// A tube the equipment request routes under a copper run's name takes that run's place. The
/// foam is cut around bodies of the model the equipment stage wrote (`equipment_model`), found
/// by the `groups` it placed them in.
pub fn routes_request(
    root: &Path,
    prepared: &Value,
    equipment_request: &Equipment,
    equipment_model: &Path,
    groups: &BTreeMap<String, Vec<usize>>,
    copper: &[copper::Run],
) -> Result<Request> {
    let mut tubes = vec![];
    for run in copper {
        tubes.push(run.sweep()?);
    }
    for key in &equipment_request.route_order {
        let route = equipment_request.routes.get(key).with_context(|| format!("no route {key}"))?;
        let tube = Sweep {
            name: key.to_owned(),
            segments: route.segments.clone(),
            od_mm: route.od_mm,
            id_mm: route.id_mm,
            color: route.color,
        };
        match tubes.iter_mut().find(|held| &held.name == key) {
            Some(held) => *held = tube,
            None => tubes.push(tube),
        }
    }
    let mut insulation = None;
    let mut components = BTreeMap::new();
    if !equipment_request.insulation.is_null() {
        let sleeve = Sleeve::deserialize(&equipment_request.insulation).context("the soda insulation")?;
        for name in std::iter::once(HOLDER).chain(sleeve.neighbors.iter().map(String::as_str)) {
            let indices = groups.get(name).with_context(|| format!("the equipment model holds no {name}"))?;
            components.insert(
                name.to_owned(),
                Bodies { model: equipment_model.to_owned(), indices: indices.clone(), transform: None },
            );
        }
        insulation = Some(Insulation {
            foam_segments: sleeve.plan.foam_segments,
            foam_od_mm: sleeve.plan.nominal_foam_od_mm,
            foam_id_mm: sleeve.plan.nominal_foam_id_mm,
            tube_segments: sleeve.plan.tube_segments,
            tube_od_mm: sleeve.plan.tube_od_mm,
            tube_id_mm: sleeve.plan.tube_id_mm,
            valve_pose: sleeve.valve_pose,
            neighbors: sleeve.neighbors,
            color: sleeve.color,
        });
    }
    let mut suction_insulation = None;
    if let Some(suction) = copper.iter().find(|run| run.id == "refrig-3") {
        let mut neighbors = Vec::new();
        for &name in SUCTION_PACK_NEIGHBORS {
            components.insert(name.to_owned(), prepared_body(prepared, name)?);
            neighbors.push(name.to_owned());
        }
        let front_bottom = root.join("hardware/printed-parts/enclosure/enclosure/enclosure-front-bottom.step.npz");
        components.insert(
            "enclosure-front-bottom".to_owned(),
            Bodies { model: front_bottom, indices: vec![0], transform: None },
        );
        neighbors.push("enclosure-front-bottom".to_owned());
        suction_insulation = Some(SuctionInsulation {
            segments: suction.segments(),
            foam_od_mm: CARGEN_FOAM_OD_MM,
            foam_id_mm: CARGEN_FOAM_ID_MM,
            tube_od_mm: suction.bore,
            neighbors,
            keepouts: vec![SUCTION_J11_KEEPOUT, SUCTION_WEST_WALL_KEEPOUT],
            color: Some(design::material("M_NITRILE_BLACK")?),
        });
    }
    Ok(Request { name: NAME.to_owned(), tubes, insulation, suction_insulation, components })
}

/// The two ends a tube's record names: its ports where it states them, else the bodies it joins.
fn ends(route: &Tube) -> (String, String) {
    let owner = |end: Option<&String>| end.cloned().unwrap_or_default();
    let owners = route.owners.as_deref().unwrap_or(&[]);
    let from = route.frm.clone().or_else(|| route.from.clone()).unwrap_or_else(|| owner(owners.first()));
    (from, route.to.clone().unwrap_or_else(|| owner(owners.last())))
}

/// Takes the tubes the routes stage did not sweep out of the equipment request's routes and
/// out of the copper runs, and lists them with the tubes that are not laid out. A copper
/// run that is not solved is listed too, unless a tube of its name stands for it.
pub fn leave_out(
    equipment_request: &mut Equipment,
    copper: &mut Vec<copper::Run>,
    unsolved: Vec<Unrouted>,
    routes: &crate::routes_program::Routed,
) {
    for run in unsolved {
        if !equipment_request.routes.contains_key(&run.name) {
            equipment_request.unrouted.push(run);
        }
    }
    for tube in &routes.unrouted {
        let mut left = tube.clone();
        if let Some(run) = copper.iter().find(|run| run.id == tube.name) {
            (left.from, left.to) = (run.from.to_owned(), run.to.to_owned());
        }
        if let Some(route) = equipment_request.routes.remove(&tube.name) {
            (left.from, left.to) = ends(&route);
        }
        equipment_request.route_order.retain(|name| name != &tube.name);
        copper.retain(|run| run.id != tube.name);
        equipment_request.unrouted.push(left);
    }
}

/// Writes each tube's length, as the routing measured it, into the equipment request's routes.
pub fn write_route_lengths(equipment_request: &mut Equipment, routes: &crate::routes_program::Routed) {
    for (name, length) in &routes.lengths {
        if let Some(route) = equipment_request.routes.get_mut(name) {
            route.length_mm = Some(*length);
        }
    }
}

/// The swept bodies as the placement plan lists a placed body.
pub fn placed(routes: &crate::routes_program::Routed) -> Result<Vec<Value>> {
    routes.instances.iter().map(|instance| Ok(serde_json::to_value(instance)?)).collect()
}

/// The length of a centreline drawn through `points`.
fn polyline_length(points: &[[f64; 3]]) -> f64 {
    let mut total = 0.;
    for pair in points.windows(2) {
        let mut square = 0.;
        for axis in 0..3 {
            let delta = pair[1][axis] - pair[0][axis];
            square += delta * delta;
        }
        total += square.sqrt();
    }
    total
}

/// One authored tube as the plan's metadata records it.
fn route_record(name: &str, route: &Tube) -> Option<Value> {
    let points = route.points_mm.as_ref().or(route.centerline_mm.as_ref())?;
    let (from, to) = ends(route);
    let bend = route.minimum_radius_mm.flatten().unwrap_or(0.);
    let note = route.basis.clone().unwrap_or_default();
    Some(json!({"id": name, "kind": "fluid", "frm": from, "to": to, "pts": points, "diam": route.od_mm,
        "bend": bend, "note": note, "min_bend": null, "bends": [], "radii": {}, "caps": {},
        "length": polyline_length(points)}))
}

/// The run records the plan's metadata carries: the copper runs, then the equipment request's tubes.
pub fn run_records(copper: &[copper::Run], equipment_request: &Equipment) -> Result<Vec<Value>> {
    let mut records: Vec<Value> = copper.iter().map(copper::Run::record).collect();
    for name in &equipment_request.route_order {
        let route = equipment_request.routes.get(name).with_context(|| format!("no route {name}"))?;
        records.extend(route_record(name, route));
    }
    Ok(records)
}
