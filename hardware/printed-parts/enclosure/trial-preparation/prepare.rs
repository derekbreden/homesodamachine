//! enclosure-print-prep — native Bambu Studio projects for the printed pieces `pieces.json`
//! declares, from the current meshes. Never contacts a printer.
//!
//!     enclosure-print-prep list
//!     enclosure-print-prep <piece> [--printer P] [--part STL[,quantity=N][,turns=x:90][,walls=N][,infill=N][,name=..]]
//!                          [--bed PLATE] [--slice] [--review] [--output DIR] [--border MM]
//!     enclosure-print-prep all --slice
//!
//! `pieces.json` declares every piece: its meshes, pose, printer, recipe changes with their
//! reasons, and the named features read from each mesh. Preparation writes the project, its
//! `preparation.json` record and the show faces; `--slice` slices it with the installed Bambu
//! Studio command line and runs the cooling stage; `--review` reads the emitted archive.

#[path = "../rear-equipment-caps/contact.rs"]
mod cap_contact;
#[path = "../enclosure/back-top/print_supports.rs"]
mod back_top_print_supports;
mod heavy_brim;

use anyhow::{bail, Context, Result};
use hsm_print_prep::derive::{self, Feature, Geometry};
use hsm_print_prep::faucet_contact::ContactBand;
use hsm_print_prep::mesh::{closed_check, Mesh as RawMesh};
use hsm_print_prep::profile::{self, first_text, relative};
use hsm_print_prep::project::{Paint, Plate, Range};
use hsm_print_prep::{faucet, npz, seam, sha256_hex, slice, stretch_cooling};
use serde_json::{json, Map, Value};
use std::collections::{BTreeMap, BTreeSet, HashMap};
use std::path::{Path, PathBuf};

const HERE: &str = "hardware/printed-parts/enclosure/trial-preparation";

fn read_json(path: &Path) -> Result<Value> {
    Ok(serde_json::from_slice(&std::fs::read(path).with_context(|| format!("reading {}", path.display()))?)?)
}

fn file_sha(path: &Path) -> Result<String> {
    Ok(sha256_hex(&std::fs::read(path).with_context(|| format!("reading {}", path.display()))?))
}

/// One STL, read once, posed into its print frame.
struct Mesh {
    sha256: String,
    step_sha256: Option<String>,
    vertices: Vec<[f64; 3]>,
    faces: Vec<[usize; 3]>,
    seam_record: Value,
    seam_paint: Vec<Option<Paint>>,
    closed: Value,
    center: [f64; 3],
    rotation: [[f64; 3]; 3],
    lift: f64,
    print_vertices: Vec<[f64; 3]>,
}

fn mat_vec(m: &[[f64; 3]; 3], v: [f64; 3]) -> [f64; 3] {
    [0, 1, 2].map(|i| m[i][0] * v[0] + m[i][1] * v[1] + m[i][2] * v[2])
}

fn mat_t_vec(m: &[[f64; 3]; 3], v: [f64; 3]) -> [f64; 3] {
    [0, 1, 2].map(|i| m[0][i] * v[0] + m[1][i] * v[1] + m[2][i] * v[2])
}

fn mat_mul(a: &[[f64; 3]; 3], b: &[[f64; 3]; 3]) -> [[f64; 3]; 3] {
    let mut out = [[0.0; 3]; 3];
    for i in 0..3 {
        for j in 0..3 {
            out[i][j] = (0..3).map(|k| a[i][k] * b[k][j]).sum();
        }
    }
    out
}

/// A rotation from a declared pose: a matrix, or ordered turns about x, y and z in degrees.
fn pose_rotation(spec: &Value) -> Result<[[f64; 3]; 3]> {
    let mut m = [[1.0, 0.0, 0.0], [0.0, 1.0, 0.0], [0.0, 0.0, 1.0]];
    if spec.is_null() {
        return Ok(m);
    }
    if let Some(rows) = spec.get("matrix").and_then(Value::as_array) {
        for i in 0..3 {
            for j in 0..3 {
                m[i][j] = rows[i][j].as_f64().context("pose matrix")?;
            }
        }
    } else {
        for turn in spec.get("turns").and_then(Value::as_array).into_iter().flatten() {
            let axis = turn[0].as_str().context("turn axis")?;
            let degrees = turn[1].as_f64().context("turn degrees")?;
            let (s, c) = degrees.to_radians().sin_cos();
            let t = match axis {
                "x" => [[1.0, 0.0, 0.0], [0.0, c, -s], [0.0, s, c]],
                "y" => [[c, 0.0, s], [0.0, 1.0, 0.0], [-s, 0.0, c]],
                _ => [[c, -s, 0.0], [s, c, 0.0], [0.0, 0.0, 1.0]],
            };
            m = mat_mul(&t, &m);
        }
    }
    for row in m.iter_mut() {
        for v in row.iter_mut() {
            if v.abs() < 1e-12 {
                *v = 0.0;
            }
        }
    }
    let mt = mat_mul(&m, &[[m[0][0], m[1][0], m[2][0]], [m[0][1], m[1][1], m[2][1]], [m[0][2], m[1][2], m[2][2]]]);
    let det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    let identity_error = (0..3).flat_map(|i| (0..3).map(move |j| (i, j))).map(|(i, j)| (mt[i][j] - if i == j { 1.0 } else { 0.0 }).abs()).fold(0.0, f64::max);
    if identity_error > 1e-9 || det < 0.0 {
        bail!("pose is not a proper rotation: {spec}");
    }
    Ok(m)
}

impl Mesh {
    fn new(root: &Path, path: &Path, pose: &Value, seam_spec: &Value) -> Result<Mesh> {
        let sha256 = file_sha(path)?;
        let step = path.with_extension("step");
        let step_sha256 = if step.is_file() { Some(file_sha(&step)?) } else { None };
        let raw = RawMesh::read_stl(path)?;
        let (mut vertices, mut faces) = (raw.vertices, raw.faces);
        let mut seam_record = Value::Null;
        let mut seam_paint = vec![None; faces.len()];
        if !seam_spec.is_null() {
            let (v, f, p, record) = seam::strip(&vertices, &faces, seam_spec)?;
            vertices = v;
            faces = f;
            seam_paint = p;
            seam_record = record;
        }
        let closed = closed_check(&faces);
        if closed["closed_oriented_single_body"] != json!(true) {
            bail!("{} is not one closed, oriented body: {closed}", relative(path, root));
        }
        let (low, high) = hsm_print_prep::mesh::bounds(&vertices);
        let center = [0, 1, 2].map(|k| (low[k] + high[k]) / 2.0);
        let rotation = pose_rotation(pose)?;
        let mut placed: Vec<[f64; 3]> = vertices.iter().map(|v| mat_vec(&rotation, [v[0] - center[0], v[1] - center[1], v[2] - center[2]])).collect();
        let lift = -placed.iter().map(|p| p[2]).fold(f64::INFINITY, f64::min);
        for p in placed.iter_mut() {
            p[2] += lift;
        }
        Ok(Mesh { sha256, step_sha256, vertices, faces, seam_record, seam_paint, closed, center, rotation, lift, print_vertices: placed })
    }

    fn geometry(&self) -> Geometry {
        Geometry::new(self.faces.iter().map(|f| f.map(|i| self.print_vertices[i])).collect(), self.faces.clone())
    }

    /// Print-frame points into the stored local frame (the source frame less its center).
    fn print_to_local(&self, p: [f64; 3]) -> [f64; 3] {
        mat_t_vec(&self.rotation, [p[0], p[1], p[2] - self.lift])
    }
}

fn derive_features(root: &Path, mesh: &Mesh, declared: &[Value]) -> Result<Vec<Feature>> {
    let mut geo = mesh.geometry();
    if declared.iter().any(|feature| feature["select"]["wall_x_mm"].is_number()) {
        let document = read_json(&root.join("hardware/manifold-layout/enclosure-box.json"))?;
        let b = hsm_enclosure_numbers::spec::Box::from_document(document)?;
        geo.wall_x = mesh.faces.iter().map(|f| {
            let x=f.iter().map(|&i| mesh.vertices[i][0]).sum::<f64>() / 3.0;
            (x-b.outer[0]).min(b.outer[1]-x)
        }).collect();
    }
    let mut found: Vec<Feature> = Vec::new();
    let mut foot: Option<f64> = None;
    for feature in declared {
        let kind = feature["kind"].as_str().unwrap_or("");
        if feature.get("enabled") == Some(&Value::Bool(false)) {
            let mut m = Map::new();
            m.insert("name".into(), feature["name"].clone());
            m.insert("kind".into(), json!(kind));
            m.insert("enabled".into(), json!(false));
            m.insert("reason".into(), feature["reason"].clone());
            found.push(Feature { record: m, paint_faces: vec![], paint_codes: Default::default(), boundary_points: vec![] });
            continue;
        }
        match kind {
            "fine_band" => found.push(derive::fine_band(&geo, feature)?),
            "transition_band" => {
                let f = derive::transition_band(&geo, feature)?;
                foot = f.record["foot_print_z_mm"].as_f64();
                found.push(f);
            }
            "ceiling_inset" => {
                let z = foot.with_context(|| format!("{}: declare its transition band first", feature["name"]))?;
                found.push(derive::ceiling_inset(&geo, feature, z)?);
            }
            "support_region" => {
                let (low, high) = pair(&feature["bounds_source_mm"])?;
                let selected: Vec<usize> = mesh.faces.iter().enumerate().filter_map(|(i, face)| {
                    let center = [0, 1, 2].map(|axis| face.iter().map(|&v| mesh.vertices[v][axis]).sum::<f64>() / 3.0);
                    (geo.n[i][2] < -0.05 && (0..3).all(|axis| center[axis] >= low[axis] && center[axis] <= high[axis])).then_some(i)
                }).collect();
                if selected.is_empty() {
                    bail!("{} contains no downward model faces", feature["name"]);
                }
                let mut record = feature.as_object().cloned().context("support region")?;
                record.insert("kind".into(), json!("support_required"));
                record.insert("blocker_source_mm".into(), json!([low, high]));
                record.insert("selected_downward_faces".into(), json!(selected.len()));
                record.insert("selected_downward_area_mm2".into(), json!(selected.iter().map(|&i| geo.a[i]).sum::<f64>()));
                found.push(Feature { record, paint_faces: vec![], paint_codes: Default::default(), boundary_points: vec![] });
            }
            "edge_fins" => {
                let ceiling = found.iter().find(|f| f.kind() == "ceiling_inset").with_context(|| format!("{}: declare its ceiling first", feature["name"]))?;
                let f = derive::edge_fins(&geo, feature, ceiling)?;
                found.push(f);
            }
            "native_support_free" => {
                let path = root.join(feature["record"].as_str().context("record path")?);
                let native = read_json(&path)?;
                if native["source_stl_sha256"].as_str() != Some(&mesh.sha256) {
                    bail!("{} describes a different STL; rebuild {}", relative(&path, root), native["producer"]);
                }
                let centres: Vec<[f64; 3]> = geo.c.iter().map(|c| {
                    let l = mesh.print_to_local(*c);
                    [l[0] + mesh.center[0], l[1] + mesh.center[1], l[2] + mesh.center[2]]
                }).collect();
                let overlap = native["boundary_overlap_mm"].as_f64().unwrap_or(0.0);
                let record_sha = file_sha(&path)?;
                let mut regions: Vec<(&str, &Value)> = Vec::new();
                for (k, key) in [("support_free", "support_free_regions"), ("bridge_direction", "bridge_regions"), ("support_required", "support_regions")] {
                    for r in native.get(key).and_then(Value::as_array).into_iter().flatten() {
                        regions.push((k, r));
                    }
                }
                for (region_kind, region) in regions {
                    if let Some(up) = region.get("support_print_up_source").and_then(Value::as_array) {
                        let print_up = mat_t_vec(&mesh.rotation, [0.0, 0.0, 1.0]);
                        let dot: f64 = (0..3).map(|k| print_up[k] * up[k].as_f64().unwrap_or(0.0)).sum();
                        if dot < region.get("support_direction_cosine_min").and_then(Value::as_f64).unwrap_or(0.99) {
                            continue;
                        }
                    }
                    let b = region.get("blocking_bounds_source_mm").unwrap_or(&region["bounds_source_mm"]);
                    let flat: Vec<f64> = b.as_array().context("region bounds")?.iter().flat_map(|v| v.as_array().map(|a| a.iter().filter_map(Value::as_f64).collect::<Vec<_>>()).unwrap_or_else(|| v.as_f64().into_iter().collect())).collect();
                    let low = [flat[0] - overlap, flat[2] - overlap, flat[4] - overlap];
                    let high = [flat[1] + overlap, flat[3] + overlap, flat[5] + overlap];
                    let faces: Vec<usize> = if region_kind == "support_free" {
                        (0..centres.len()).filter(|&i| {
                            let c = centres[i];
                            geo.n[i][2] < 0.0 && (0..3).all(|k| c[k] >= low[k] && c[k] <= high[k])
                        }).collect()
                    } else {
                        vec![]
                    };
                    let mut m = region.as_object().cloned().unwrap_or_default();
                    m.insert("kind".into(), json!(region_kind));
                    m.insert("record".into(), json!(relative(&path, root)));
                    m.insert("record_sha256".into(), json!(record_sha));
                    m.insert("painted_faces".into(), json!(faces.len()));
                    m.insert("blocker_source_mm".into(), json!([low, high]));
                    found.push(Feature { record: m, paint_faces: faces, paint_codes: Default::default(), boundary_points: vec![] });
                }
                for stock in native["removable_support_stock"].as_array().into_iter().flatten() {
                    let mut m = stock.as_object().cloned().context("removable support stock")?;
                    m.insert("kind".into(), json!("removable_support_stock"));
                    m.insert("record".into(), json!(relative(&path, root)));
                    m.insert("record_sha256".into(), json!(record_sha));
                    found.push(Feature { record: m, paint_faces: vec![], paint_codes: Default::default(), boundary_points: vec![] });
                }
            }
            "heavy_perimeter_brim" => {
                let mut m = feature.as_object().cloned().context("heavy perimeter brim")?;
                m.insert("kind".into(), json!("heavy_perimeter_brim"));
                found.push(Feature { record: m, paint_faces: vec![], paint_codes: Default::default(), boundary_points: vec![] });
            }
            "cooling_stretch" => {
                let mut m = feature.as_object().cloned().context("cooling stretch")?;
                m.insert("kind".into(), json!("cooling_stretch"));
                found.push(Feature { record: m, paint_faces: vec![], paint_codes: Default::default(), boundary_points: vec![] });
            }
            other => bail!("unknown feature kind {other}"),
        }
    }
    Ok(found)
}

/// Yaw and plate-centre XY for each footprint. Declared rows keep related trial parts together.
fn layout(footprints: &[[f64; 2]], low: [f64; 2], high: [f64; 2], spacing: f64, border: f64, yaw_choice: &Value, row_starts: &[usize]) -> Vec<(f64, f64, f64)> {
    let (width, depth) = (high[0] - low[0], high[1] - low[1]);
    let (cx, cy) = ((low[0] + high[0]) / 2.0, (low[1] + high[1]) / 2.0);
    if footprints.len() == 1 {
        let [dx, dy] = footprints[0];
        let options: Vec<f64> = match yaw_choice.as_str() {
            Some("auto") | None if yaw_choice.as_f64().is_none() => vec![0.0, 90.0],
            _ => vec![yaw_choice.as_f64().or_else(|| yaw_choice.as_str().and_then(|s| s.parse().ok())).unwrap_or(0.0).trunc()],
        };
        let margin = |yaw: f64| ((width - if yaw == 0.0 { dx } else { dy }).min(depth - if yaw == 0.0 { dy } else { dx })) / 2.0;
        let yaw = options.iter().cloned().max_by(|a, b| {
            let (ma, mb) = ((margin(*a) * 1e6).round(), (margin(*b) * 1e6).round());
            ma.partial_cmp(&mb).unwrap().then((-a).partial_cmp(&-b).unwrap())
        }).unwrap();
        return vec![(yaw, cx, cy)];
    }
    let mut order: Vec<usize> = (0..footprints.len()).collect();
    if row_starts.is_empty() {
        order.sort_by(|&a, &b| footprints[b][1].partial_cmp(&footprints[a][1]).unwrap());
    }
    let (mut rows, mut row, mut x): (Vec<Vec<(usize, f64, f64, f64)>>, Vec<(usize, f64, f64, f64)>, f64) = (vec![], vec![], 0.0);
    for i in order {
        let [dx, dy] = footprints[i];
        if !row.is_empty() && (row_starts.contains(&i) || x + dx > width - 2.0 * border) {
            rows.push(std::mem::take(&mut row));
            x = 0.0;
        }
        row.push((i, x, dx, dy));
        x += dx + spacing;
    }
    rows.push(row);
    let mut placed = vec![(0.0, 0.0); footprints.len()];
    let mut y = 0.0;
    for row in &rows {
        let row_depth = row.iter().map(|r| r.3).fold(f64::NEG_INFINITY, f64::max);
        let last = row.last().unwrap();
        let row_width = last.1 + last.2;
        for &(i, x0, dx, _) in row {
            placed[i] = (x0 + dx / 2.0 - row_width / 2.0, y + row_depth / 2.0);
        }
        y += row_depth + spacing;
    }
    let total = y - spacing;
    (0..footprints.len()).map(|i| (0.0, cx + placed[i].0, cy + placed[i].1 - total / 2.0)).collect()
}

fn yaw_matrix(degrees: f64) -> [[f64; 3]; 3] {
    pose_rotation(&json!({"turns": [["z", degrees]]})).unwrap()
}

fn box_mesh(low: [f64; 3], high: [f64; 3]) -> (Vec<[f64; 3]>, Vec<[usize; 3]>) {
    let ([x0, y0, z0], [x1, y1, z1]) = (low, high);
    (vec![[x0, y0, z0], [x1, y0, z0], [x1, y1, z0], [x0, y1, z0], [x0, y0, z1], [x1, y0, z1], [x1, y1, z1], [x0, y1, z1]],
     vec![[0, 2, 1], [0, 3, 2], [4, 5, 6], [4, 6, 7], [0, 1, 5], [0, 5, 4], [1, 2, 6], [1, 6, 5], [2, 3, 7], [2, 7, 6], [3, 0, 4], [3, 4, 7]])
}

fn corners(low: [f64; 3], high: [f64; 3]) -> Vec<[f64; 3]> {
    let mut out = Vec::new();
    for x in [low[0], high[0]] {
        for y in [low[1], high[1]] {
            for z in [low[2], high[2]] {
                out.push([x, y, z]);
            }
        }
    }
    out
}

fn bbox(points: &[[f64; 3]]) -> ([f64; 3], [f64; 3]) { hsm_print_prep::mesh::bounds(points) }

fn pair(v: &Value) -> Result<([f64; 3], [f64; 3])> {
    let a = |i: usize| -> Result<[f64; 3]> {
        let row = v[i].as_array().context("box corner")?;
        Ok([row[0].as_f64().unwrap_or(0.0), row[1].as_f64().unwrap_or(0.0), row[2].as_f64().unwrap_or(0.0)])
    };
    Ok((a(0)?, a(1)?))
}

/// The declared hotend against the one the recipe slices for and the side its filament maps to.
fn check_nozzle(name: &str, piece: &Value, settings: &Value, profile_path: &str) -> Result<Value> {
    let nozzle = &piece["nozzle"];
    let side = match nozzle["side"].as_str() { Some("right") => 1, _ => 0 };
    let diameter: f64 = settings["nozzle_diameter"][side].as_str().context("nozzle diameter")?.parse()?;
    if (diameter - nozzle["diameter_mm"].as_f64().unwrap_or(0.0)).abs() > 1e-6 {
        bail!("{name} declares a {} mm {} nozzle; {profile_path} slices {diameter} mm there", nozzle["diameter_mm"], nozzle["side"]);
    }
    let volume: Vec<String> = settings["nozzle_volume_type"].as_array().into_iter().flatten().filter_map(Value::as_str).map(String::from).collect();
    if let Some(flow) = nozzle.get("flow").and_then(Value::as_str) {
        if volume.len() > side && volume[side] != flow {
            bail!("{name} declares a {flow} {} nozzle; {profile_path} slices {}", nozzle["side"], volume[side]);
        }
    }
    let mapped: BTreeSet<i64> = match settings.get("filament_map") {
        Some(m) => m.as_array().into_iter().flatten()
            .filter_map(|v| match v { Value::String(s) => s.parse().ok(), Value::Number(n) => n.as_f64().map(|n| n as i64), _ => None }).collect(),
        None => [1].into(),
    };
    if mapped != [side as i64 + 1].into() {
        bail!("{name} prints on the {} nozzle; the recipe maps its filament to {:?}", nozzle["side"], mapped);
    }
    let mut out = nozzle.as_object().cloned().unwrap_or_default();
    out.insert("sliced_diameter_mm".into(), json!(diameter));
    out.insert("sliced_volume_type".into(), volume.get(side).map(|s| json!(s)).unwrap_or(Value::Null));
    Ok(Value::Object(out))
}

/// A part declared on the command line, and the order of its object settings.
fn parse_part(text: &str) -> Result<(Value, Vec<String>)> {
    let mut items = text.split(',');
    let path = items.next().context("part path")?;
    let mut part = json!({"stl": path, "quantity": 1});
    let mut order: Vec<String> = Vec::new();
    let declare = |order: &mut Vec<String>, key: &str| if !order.iter().any(|k| k == key) { order.push(key.to_string()) };
    for option in items {
        let (key, value) = option.split_once('=').context("part option without '='")?;
        match key {
            "quantity" => part["quantity"] = json!(value.parse::<i64>()?),
            "turns" => {
                let turns: Vec<Value> = value.split('+').map(|t| {
                    let (axis, deg) = t.split_once(':').unwrap_or((t, "0"));
                    json!([axis, deg.parse::<f64>().unwrap_or(0.0)])
                }).collect();
                part["pose"] = json!({"turns": turns});
            }
            "walls" => {
                part["object_settings"]["wall_loops"] = json!({"value": value, "reason": "Command-line part declaration."});
                declare(&mut order, "wall_loops");
            }
            "infill" => {
                part["object_settings"]["sparse_infill_density"] = json!({"value": format!("{value}%"), "reason": "Command-line part declaration."});
                part["object_settings"]["sparse_infill_pattern"] = json!({"value": "zig-zag", "reason": "Command-line part declaration."});
                declare(&mut order, "sparse_infill_density");
                declare(&mut order, "sparse_infill_pattern");
            }
            "name" => part["name"] = json!(value),
            _ => bail!("unknown part option {key}"),
        }
    }
    Ok((part, order))
}

/// The keys of the object at `path` in `spec`.
fn keys_at(spec: &Value, path: &[&str]) -> Vec<String> {
    path.iter().fold(spec, |at, key| &at[*key]).as_object().map_or_else(Vec::new, |object| object.keys().cloned().collect())
}

#[derive(Clone)]
enum Cell {
    None,
    Code(String),
    Attrs(Vec<(String, String)>),
}

/// Select the lower PET-GF trim when every part on the textured plate qualifies.
fn textured_pei_trim<'a>(root: &Path, spec: &'a Value, piece: &Value, bed: &str, parts: &[(Value, Vec<String>)]) -> Option<&'a Value> {
    if bed != profile::TEXTURED_PEI
        || piece["nozzle"]["diameter_mm"].as_f64() != Some(0.4)
        || !piece["material"].as_str().is_some_and(|material| material.contains("PET-GF"))
        || parts.is_empty()
    {
        return None;
    }
    let rule = spec.get("textured_pei_z_trim")?;
    let eligible: BTreeSet<_> = rule["pieces"].as_array()?.iter().filter_map(Value::as_str)
        .flat_map(|name| spec["pieces"][name]["parts"].as_array().into_iter().flatten())
        .filter_map(|part| part["stl"].as_str())
        .collect();
    parts.iter().all(|(part, _)| part["stl"].as_str().is_some_and(|stl| {
        eligible.contains(relative(&root.join(stl), root).as_str())
    })).then_some(rule)
}

fn prepare(root: &Path, name: &str, printer: Option<&str>, bed_override: Option<&str>, parts: Option<Vec<(Value, Vec<String>)>>, output: Option<&Path>, border: Option<f64>) -> Result<PathBuf> {
    let production_layout = parts.is_none();
    let here = root.join(HERE);
    let spec_path = here.join("pieces.json");
    let spec = read_json(&spec_path)?;
    let piece = spec["pieces"].get(name).with_context(|| format!("no piece {name}"))?;
    if piece.get("external").is_some() {
        bail!("{name} is prepared by {}", piece["external"]["command"]);
    }
    let printer = printer.map(String::from).unwrap_or_else(|| piece["printer"].as_str().unwrap_or("").to_string());
    let machine = &spec["printers"][&printer];
    let profile_rel = piece.get("profile").or(spec.get("profile")).and_then(Value::as_str).context("no profile")?;
    let profile_path = root.join(profile_rel);
    let filament_from = piece.get("filament_from").and_then(Value::as_str).filter(|s| !s.is_empty()).map(|s| root.join(s));
    let declared_parts: Vec<(Value, Vec<String>)> = parts.unwrap_or_else(|| {
        piece["parts"].as_array().into_iter().flatten()
            .map(|part| (part.clone(), keys_at(part, &["object_settings"])))
            .collect()
    });
    let (z_trim, trim_change) = match piece["z_trim_mm"]["value"].as_f64() {
        Some(z) => (z, Some(json!({"from": machine["z_trim_mm"], "to": z, "reason": piece["z_trim_mm"]["reason"]}))),
        None => {
            let bed = match bed_override.or_else(|| piece["settings"]["curr_bed_type"]["value"].as_str()) {
                Some(bed) => bed.to_string(),
                None => first_text(&profile::load(&profile_path, None, filament_from.as_deref(), root)?.settings, "curr_bed_type")
                    .context("the profile names no plate")?.to_string(),
            };
            let default = profile::petgf_bed_z_trim(root, &printer, &bed)?;
            if let Some(rule) = textured_pei_trim(root, &spec, piece, &bed, &declared_parts) {
                let z = rule["value"].as_f64().context("textured_pei_z_trim.value")?;
                (z, Some(json!({"from": default, "to": z, "reason": rule["reason"]})))
            } else {
                (default, None)
            }
        }
    };
    let profile = profile::load(&profile_path, Some(z_trim), filament_from.as_deref(), root)?;
    let title = format!("{name}; {printer}");
    let mut plate = Plate::new(&title, &profile, "homesodamachine/enclosure-trial/");
    let mut changes = Map::new();
    let put = |plate: &mut Plate, changes: &mut Map<String, Value>, key: &str, value: &Value, reason: &Value| {
        changes.insert(key.into(), json!({"from": profile.settings[key], "to": value, "reason": reason}));
        plate.settings[key] = value.clone();
    };
    let default_mapping = json!({"value": spec["filament_mapping"], "reason": "Single external black PET-GF spool on the fixed left nozzle for model, support and interface."});
    let (mapping, mapping_keys) = match piece.get("filament_mapping") {
        Some(m) => (m, keys_at(&spec, &["pieces", name, "filament_mapping", "value"])),
        None => (&default_mapping, keys_at(&spec, &["filament_mapping"])),
    };
    for key in &mapping_keys {
        put(&mut plate, &mut changes, key, &mapping["value"][key], &mapping["reason"]);
    }
    let default_colour = json!({"value": machine["filament_colour"], "reason": format!("{printer}'s loaded black PET-GF colour reading.")});
    let colour = piece.get("filament_colour").unwrap_or(&default_colour);
    put(&mut plate, &mut changes, "filament_colour", &json!([colour["value"]]), &colour["reason"]);
    if let Some(change) = trim_change {
        changes.insert("requested_z_trim_mm".into(), change);
    }
    for key in keys_at(&spec, &["pieces", name, "settings"]) {
        let declared = &piece["settings"][&key];
        put(&mut plate, &mut changes, &key, &declared["value"], &declared["reason"]);
    }
    if let Some(bed) = bed_override {
        put(&mut plate, &mut changes, "curr_bed_type", &json!(bed), &json!("Plate selected on the command line."));
    }
    if piece.get("cap_finish_lifts").and_then(|c| c.get("value")).and_then(Value::as_bool) == Some(true) {
        let height: f64 = first_text(&plate.settings, "printable_height").context("printable height")?.parse()?;
        let limit = height - z_trim.max(0.0);
        let end = plate.settings["machine_end_gcode"].as_str().unwrap_or("").to_string();
        let mut out = String::new();
        let mut rest = end.as_str();
        // The end routine's two clearance lifts over the last layer stop under the printer's ceiling.
        while let Some(at) = rest.find("{max_layer_z") {
            out.push_str(&rest[..at]);
            let tail = &rest[at..];
            let close = tail.find('}').unwrap_or(tail.len() - 1);
            let inner = &tail[1..close];
            let addend = inner.trim_start_matches("max_layer_z").trim().trim_start_matches('+').trim();
            if (addend == "0.4" || addend == "10") && inner.contains('+') {
                out.push_str(&format!("{{min(max_layer_z + {addend}, {limit:.3})}}"));
            } else {
                out.push_str(&tail[..=close]);
            }
            rest = &tail[close + 1..];
        }
        out.push_str(rest);
        put(&mut plate, &mut changes, "machine_end_gcode", &json!(out), &piece["cap_finish_lifts"]["reason"]);
    }
    let nozzle = check_nozzle(name, piece, &plate.settings, &relative(&profile_path, root))?;

    let mut meshes: HashMap<String, std::rc::Rc<Mesh>> = HashMap::new();
    let mut derived: HashMap<String, std::rc::Rc<Vec<Feature>>> = HashMap::new();
    struct Instance { part: Value, settings_order: Vec<String>, mesh: std::rc::Rc<Mesh>, features: std::rc::Rc<Vec<Feature>>, regions: Option<Value>, name: String }
    let mut instances: Vec<Instance> = Vec::new();
    for (part, settings_order) in &declared_parts {
        let stl = part["stl"].as_str().context("part stl")?;
        let path = root.join(stl);
        if !path.is_file() {
            bail!("{stl} is not exported");
        }
        let key = format!("{stl}|{}|{}", part.get("pose").unwrap_or(&Value::Null), part.get("seam_enforcer").unwrap_or(&Value::Null));
        if !meshes.contains_key(&key) {
            meshes.insert(key.clone(), std::rc::Rc::new(Mesh::new(root, &path, part.get("pose").unwrap_or(&Value::Null), part.get("seam_enforcer").unwrap_or(&Value::Null))?));
        }
        let mesh = meshes[&key].clone();
        let declared = part.get("features").and_then(Value::as_array).cloned().unwrap_or_default();
        let dkey = format!("{key}|{}", serde_json::to_string(&declared)?);
        if !derived.contains_key(&dkey) {
            derived.insert(dkey.clone(), std::rc::Rc::new(derive_features(root, &mesh, &declared)?));
        }
        let features = derived[&dkey].clone();
        let regions = match part.get("regions").and_then(Value::as_str) {
            Some(key) => {
                let file = part.get("regions_file").and_then(Value::as_str).or(spec["regions"].as_str()).context("regions file")?;
                let path = root.join(file);
                let record = read_json(&path)?;
                let bound = record["native_artifact_sha256"].get(key).with_context(|| format!("{} has no regions for {key}", relative(&path, root)))?;
                if bound[".stl"].as_str() != Some(&mesh.sha256) || (mesh.step_sha256.is_some() && bound[".step"].as_str() != mesh.step_sha256.as_deref()) {
                    bail!("{} binds {key} to other exports; regenerate it with {} from the current geometry", relative(&path, root),
                          record.get("producer").and_then(Value::as_str).unwrap_or("enclosure-print-regions"));
                }
                Some(json!({"record": relative(&path, root), "record_sha256": file_sha(&path)?, "rows": record["pieces"][key],
                            "part_process_overrides": record.get("part_process_overrides").and_then(|o| o.get(key)).cloned().unwrap_or(Value::Null)}))
            }
            None => None,
        };
        let quantity = part.get("quantity").and_then(Value::as_i64).unwrap_or(1);
        let stem = Path::new(stl).file_stem().unwrap().to_string_lossy().to_string();
        let base = part.get("name").and_then(Value::as_str).map(String::from).unwrap_or(stem);
        for copy in 0..quantity {
            let name = if quantity > 1 { format!("{base}-{}", copy + 1) } else { base.clone() };
            instances.push(Instance { part: part.clone(), settings_order: settings_order.clone(), mesh: mesh.clone(), features: features.clone(), regions: regions.clone(), name });
        }
    }
    let (usable_low, usable_high) = (profile.usable_low, profile.usable_high);
    let mut prebuilt_brims: Vec<Vec<(String, Value, heavy_brim::BuiltBrim)>> = Vec::with_capacity(instances.len());
    for inst in &instances {
        let mut list = Vec::new();
        for f in inst.features.iter().filter(|f| f.kind() == "heavy_perimeter_brim" && f.enabled()) {
            let name = f.record["name"].as_str().unwrap_or("Heavy snap-off perimeter brim").to_string();
            let built = heavy_brim::build(&inst.mesh.print_vertices, &inst.mesh.faces, &json!(f.record))?;
            list.push((name, f.record["reason"].clone(), built));
        }
        prebuilt_brims.push(list);
    }
    let footprints: Vec<[f64; 2]> = instances.iter().zip(&prebuilt_brims).map(|(inst, brims)| {
        let (mut lo, mut hi) = bbox(&inst.mesh.print_vertices);
        for (_, _, built) in brims {
            let bb = built.solid.bounds();
            let (blo, bhi) = (bb.min.to_array(), bb.max.to_array());
            for k in 0..2 {
                lo[k] = lo[k].min(blo[k]);
                hi[k] = hi[k].max(bhi[k]);
            }
        }
        [hi[0] - lo[0], hi[1] - lo[1]]
    }).collect();
    let spacing = piece.get("spacing_mm").and_then(Value::as_f64).unwrap_or(12.0);
    let yaw_choice = piece.get("yaw_degrees").cloned().unwrap_or(json!("auto"));
    let offset = piece.get("plate_offset_mm").and_then(|o| o.get("value")).and_then(Value::as_array)
        .map(|a| [a[0].as_f64().unwrap_or(0.0), a[1].as_f64().unwrap_or(0.0)]).unwrap_or([0.0, 0.0]);
    let border = border.unwrap_or_else(|| piece.get("plate_border_mm").and_then(Value::as_f64).unwrap_or(20.0));
    let row_starts: Vec<_> = instances.iter().enumerate()
        .filter(|(_, inst)| inst.part["start_plate_row"].as_bool() == Some(true))
        .map(|(i, _)| i).collect();
    let placements: Vec<(f64, f64, f64)> = layout(&footprints, usable_low, usable_high, spacing, border, &yaw_choice, &row_starts)
        .into_iter().map(|(y, cx, cy)| (y, cx + offset[0], cy + offset[1])).collect();
    let brim_type = first_text(&plate.settings, "brim_type").unwrap_or("").to_string();
    let brim = if brim_type == "outer_only" || brim_type == "outer_and_inner" {
        first_text(&plate.settings, "brim_width").and_then(|s| s.parse::<f64>().ok()).unwrap_or(5.0) + 0.5
    } else { 0.0 };

    let mut records: Vec<Value> = Vec::new();
    let mut separate_brims: Vec<(String, Vec<[f64; 3]>, Vec<[usize; 3]>, [f64; 3], [[f64; 3]; 3], [f64; 3], Vec<(String, String)>)> = Vec::new();
    for ((inst, &(yaw, cx, cy)), inst_brims) in instances.iter().zip(&placements).zip(prebuilt_brims) {
        let mesh = &inst.mesh;
        let part = &inst.part;
        let r_yaw = yaw_matrix(yaw);
        let p: Vec<[f64; 3]> = mesh.print_vertices.iter().map(|v| mat_vec(&r_yaw, *v)).collect();
        let (plo, phi) = bbox(&p);
        let (mut comb_lo, mut comb_hi) = (plo, phi);
        for (_, _, built) in &inst_brims {
            let bb = built.solid.bounds();
            let rot_corners: Vec<[f64; 3]> = corners(bb.min.to_array(), bb.max.to_array()).into_iter().map(|v| mat_vec(&r_yaw, v)).collect();
            let (blo, bhi) = bbox(&rot_corners);
            for k in 0..2 {
                comb_lo[k] = comb_lo[k].min(blo[k]);
                comb_hi[k] = comb_hi[k].max(bhi[k]);
            }
        }
        let mid = [(comb_lo[0] + comb_hi[0]) / 2.0, (comb_lo[1] + comb_hi[1]) / 2.0];
        let translation = [cx - mid[0], cy - mid[1], mesh.lift];
        let (low, high) = ([plo[0] + translation[0], plo[1] + translation[1], plo[2]], [phi[0] + translation[0], phi[1] + translation[1], phi[2]]);
        let margin = (low[0] - usable_low[0]).min(low[1] - usable_low[1]).min(usable_high[0] - high[0]).min(usable_high[1] - high[1]);
        if margin - brim < border {
            bail!("{}: the model footprint leaves {margin:.2} mm to the usable plate; with {brim} mm of brim that is inside the {border} mm bed border", inst.name);
        }
        let build_rotation = mat_mul(&r_yaw, &mesh.rotation);
        let to_plate = |q: [f64; 3]| { let r = mat_vec(&r_yaw, q); [r[0] + translation[0], r[1] + translation[1], r[2]] };
        let source_to_plate = |q: [f64; 3]| {
            let r = mat_vec(&build_rotation, [q[0] - mesh.center[0], q[1] - mesh.center[1], q[2] - mesh.center[2]]);
            [r[0] + translation[0], r[1] + translation[1], r[2] + translation[2]]
        };
        let mut paint: Vec<Cell> = mesh.seam_paint.iter().map(|p| match p { Some(a) => Cell::Attrs(a.clone()), None => Cell::None }).collect();
        fn paint_support(cell: &mut Cell, code: &str) {
            match cell {
                Cell::Attrs(a) => {
                    if let Some(slot) = a.iter_mut().find(|(k, _)| k == "paint_supports") { slot.1 = code.into(); } else { a.push(("paint_supports".into(), code.into())); }
                }
                other => *other = Cell::Code(code.into()),
            }
        }
        for f in inst.features.iter() {
            for &i in &f.paint_faces {
                paint_support(&mut paint[i], "8");
            }
            for (&i, code) in &f.paint_codes {
                if matches!(paint[i], Cell::None | Cell::Attrs(_)) {
                    paint_support(&mut paint[i], code);
                }
            }
        }
        let cells: Vec<Paint> = paint.iter().map(|c| match c {
            Cell::None => vec![],
            Cell::Code(code) => vec![("paint_supports".to_string(), code.clone())],
            Cell::Attrs(a) => a.clone(),
        }).collect();
        let object_settings: Vec<(String, String)> = inst.settings_order.iter()
            .map(|k| (k.clone(), faucet::text(&part["object_settings"][k]["value"]))).collect();
        let local: Vec<[f64; 3]> = mesh.vertices.iter().map(|v| [v[0] - mesh.center[0], v[1] - mesh.center[1], v[2] - mesh.center[2]]).collect();
        let index = plate.add_object(&inst.name, local, mesh.faces.clone(), &Path::new(part["stl"].as_str().unwrap()).file_name().unwrap().to_string_lossy(),
                                     mesh.center, build_rotation, translation, Some(cells), object_settings);
        let (object_id, identify_id) = (plate.objects[index].object_id, plate.objects[index].identify_id);
        let mut record = json!({"name": inst.name, "identify_id": identify_id, "object_id": object_id,
            "stl": part["stl"], "stl_sha256": mesh.sha256, "step_sha256": mesh.step_sha256,
            "facets": mesh.faces.len(), "closed": mesh.closed, "pose": part.get("pose").cloned().unwrap_or(Value::Null),
            "pose_rotation": mesh.rotation, "yaw_degrees": yaw, "source_center_mm": mesh.center,
            "build_rotation": build_rotation, "translation_mm": translation,
            "plate_bounds_mm": [low, high], "model_bed_margin_mm": margin, "seam_enforcer": mesh.seam_record,
            "object_settings": part.get("object_settings").cloned().unwrap_or(json!({})), "features": [], "ranges": [],
            "verify_spans": [], "ribbons": [], "modifiers": [], "fins": [], "support_free_regions": []});
        for f in inst.features.iter() {
            let mut entry = f.record.clone();
            for k in ["ribbons", "fins"] {
                entry.remove(k);
            }
            record["features"].as_array_mut().unwrap().push(Value::Object(entry.clone()));
            if !f.enabled() {
                continue;
            }
            match f.kind() {
                "fine_band" => record["verify_spans"].as_array_mut().unwrap().push(json!({"name": f.record["name"],
                    "print_z_mm": f.record["span_print_z_mm"], "layer_height_mm": f.record["layer_height_mm"]})),
                "support_free" => {
                    let (lo, hi) = pair(&f.record["blocker_source_mm"])?;
                    let (v, fc) = box_mesh(sub3(lo, mesh.center), sub3(hi, mesh.center));
                    plate.add_part(index, &format!("{} support exclusion", f.record["name"].as_str().unwrap_or("")), v, fc, "support_blocker", vec![], None);
                    if f.record.get("review_interior") != Some(&Value::Bool(false)) {
                        let placed: Vec<[f64; 3]> = corners(lo, hi).into_iter().map(source_to_plate).collect();
                        let (a, b) = bbox(&placed);
                        let mut row = json!({"name": f.record["name"], "box_plate_mm": [a, b], "bounds_source_mm": f.record["bounds_source_mm"]});
                        if let Some(v) = f.record.get("void_source") { row["void_source"] = v.clone(); }
                        row["reason"] = f.record["reason"].clone();
                        record["support_free_regions"].as_array_mut().unwrap().push(row);
                    }
                }
                "support_required" => {
                    let (lo, hi) = pair(&f.record["blocker_source_mm"])?;
                    let (v, fc) = box_mesh(sub3(lo, mesh.center), sub3(hi, mesh.center));
                    plate.add_part(index, &format!("{} support target", f.record["name"].as_str().unwrap_or("")), v, fc, "support_enforcer", vec![], None);
                    record.as_object_mut().unwrap().entry("support_targets").or_insert(json!([])).as_array_mut().unwrap().push(Value::Object(entry.clone()));
                }
                "edge_fins" => {
                    for fin in f.record["fins"].as_array().into_iter().flatten() {
                        let mut boxes = vec![("normal_part", "box_print_mm"), ("support_blocker", "blocker_print_mm")];
                        if fin.get("foot_print_mm").is_some() {
                            boxes.push(("normal_part", "foot_print_mm"));
                        }
                        for (kind, key) in boxes {
                            let (lo, hi) = pair(&fin[key])?;
                            let local: Vec<[f64; 3]> = corners(lo, hi).iter().map(|c| mesh.print_to_local(*c)).collect();
                            let (llo, lhi) = bbox(&local);
                            let (v, fc) = box_mesh(llo, lhi);
                            let normal = kind == "normal_part";
                            plate.add_part(index, if normal { "Removable edge fin" } else { "Edge fin contact strip" }, v, fc, kind,
                                           if normal { vec![("wall_loops".into(), "2".into()), ("sparse_infill_density".into(), "0%".into())] } else { vec![] },
                                           if normal { Some("8") } else { None });
                        }
                        let (lo, hi) = pair(&fin["box_print_mm"])?;
                        let placed = [to_plate(lo), to_plate(hi)];
                        let (a, b) = bbox(&placed);
                        let mut row = fin.clone();
                        row["box_plate_mm"] = json!([a, b]);
                        record["fins"].as_array_mut().unwrap().push(row);
                    }
                }
                _ => {}
            }
        }
        if part.get("pause").is_some() {
            bail!("{}: pieces.json declares a pause, and preparation does not pause a print", inst.name);
        }
        if let Some(regions) = &inst.regions {
            let mut kept = regions.as_object().cloned().unwrap_or_default();
            kept.remove("rows");
            if !regions["part_process_overrides"].is_null() {
                kept.insert("whole_part_settings_apply".into(), json!(true));
            } else {
                let (slo, shi) = bbox(&mesh.vertices);
                for row in regions["rows"].as_array().into_iter().flatten() {
                    let b = row.get("applied_source_bounds_mm").unwrap_or(&row["machine_bounds_mm"]);
                    let flat: Vec<f64> = b.as_array().context("region bounds")?.iter().flat_map(|v| v.as_array().map(|a| a.iter().filter_map(Value::as_f64).collect::<Vec<_>>()).unwrap_or_else(|| v.as_f64().into_iter().collect())).collect();
                    let lo = [flat[0].max(slo[0] + 0.001), flat[2].max(slo[1] + 0.001), flat[4].max(slo[2] + 0.001)];
                    let hi = [flat[1].min(shi[0] - 0.001), flat[3].min(shi[1] - 0.001), flat[5].min(shi[2] - 0.001)];
                    if (0..3).any(|k| hi[k] <= lo[k]) {
                        bail!("{}: region {} lies outside the mesh", inst.name, row["name"]);
                    }
                    if (0..3).all(|k| hi[k] - lo[k] > 1e-6) {
                        let (v, fc) = box_mesh(sub3(lo, mesh.center), sub3(hi, mesh.center));
                        let density = row.get("sparse_infill_density").and_then(Value::as_str).unwrap_or("100%").to_string();
                        let pattern = row.get("sparse_infill_pattern").and_then(Value::as_str).unwrap_or("zig-zag").to_string();
                        plate.add_part(index, row["name"].as_str().unwrap_or(""), v, fc, "modifier_part",
                                       vec![("sparse_infill_density".into(), density.clone()), ("sparse_infill_pattern".into(), pattern)], None);
                        let placed: Vec<[f64; 3]> = corners(lo, hi).into_iter().map(source_to_plate).collect();
                        let (a, b) = bbox(&placed);
                        record["modifiers"].as_array_mut().unwrap().push(json!({"name": row["name"], "source_bounds_mm": [lo, hi],
                            "plate_bounds_mm": [a, b], "sparse_infill_density": density}));
                    }
                }
            }
            record["regions"] = Value::Object(kept);
        }
        for f in inst.features.iter() {
            let Some(axis) = f.record.get("bridge_print_axis_source").and_then(Value::as_array) else { continue };
            let axis = mat_vec(&build_rotation, [axis[0].as_f64().unwrap_or(0.0), axis[1].as_f64().unwrap_or(0.0), axis[2].as_f64().unwrap_or(0.0)]);
            let mut angle = axis[1].atan2(axis[0]).to_degrees().rem_euclid(180.0);
            if angle == 0.0 { angle = 180.0; }
            let (mut lo, mut hi) = pair(&f.record["blocker_source_mm"])?;
            let (slo, shi) = bbox(&mesh.vertices);
            for k in 0..3 {
                lo[k] = lo[k].max(slo[k] + 0.001);
                hi[k] = hi[k].min(shi[k] - 0.001);
            }
            let (v, fc) = box_mesh(sub3(lo, mesh.center), sub3(hi, mesh.center));
            let name = format!("{} transverse bridge", f.record["name"].as_str().unwrap_or(""));
            plate.add_part(index, &name, v, fc, "modifier_part", vec![("bridge_angle".into(), angle.to_string()),
                ("sparse_infill_density".into(), "100%".into()), ("sparse_infill_pattern".into(), "zig-zag".into())], None);
            let placed: Vec<[f64; 3]> = corners(lo, hi).into_iter().map(source_to_plate).collect();
            let (a, b) = bbox(&placed);
            record["modifiers"].as_array_mut().unwrap().push(json!({"name": name, "source_bounds_mm": [lo, hi],
                "plate_bounds_mm": [a, b], "sparse_infill_density": "100%", "bridge_angle_deg": angle}));
        }
        for f in inst.features.iter().filter(|f| f.kind() == "removable_support_stock") {
            let name = f.record["name"].as_str().context("removable support name")?;
            let gap: f64 = first_text(&plate.settings, "support_top_z_distance").context("support contact gap")?.parse()?;
            let (solid, settings) = back_top_print_supports::removable_stock(&json!(f.record), gap)?;
            let vertices = solid.verts().iter().map(|v| sub3(v.to_array(), mesh.center)).collect();
            let faces = solid.tris().iter().map(|p| p.map(|i| i as usize)).collect();
            let bounds = solid.bounds();
            let source = [bounds.min.to_array(), bounds.max.to_array()];
            let placed: Vec<_> = corners(source[0], source[1]).into_iter().map(source_to_plate).collect();
            let (a, b) = bbox(&placed);
            plate.add_part(index, name, vertices, faces, "normal_part", settings, Some("8"));
            let mut stock_record = json!({
                "name": name, "bounds_source_mm": source, "plate_bounds_mm": [a, b],
                "source": f.record["record"], "source_sha256": f.record["record_sha256"], "contact_gap_mm": gap,
                "reason": f.record["reason"],
            });
            if f.record["shape"] == "pocket_floor_tree" {
                stock_record["shape"] = f.record["shape"].clone();
                stock_record["interface_top_depth_mm"] = json!(back_top_print_supports::POCKET_INTERFACE_THICKNESS);
                stock_record["contact_gap_mm"] = json!(back_top_print_supports::POCKET_RELEASE_GAP);
                stock_record["floor_gap_mm"] = json!(back_top_print_supports::POCKET_RELEASE_GAP);
            } else if f.record["shape"] == "rail_strips" {
                stock_record["shape"] = f.record["shape"].clone();
                stock_record["interface_top_depth_mm"] = json!(back_top_print_supports::RAIL_INTERFACE_THICKNESS);
                stock_record["floor_gap_mm"] = json!(back_top_print_supports::RAIL_FLOOR_GAP);
            }
            record.as_object_mut().unwrap().entry("removable_support_stock").or_insert(json!([])).as_array_mut().unwrap().push(stock_record);
        }
        for (name, reason, built) in inst_brims {
            let vertices: Vec<[f64; 3]> = built.solid.verts().iter()
                .map(|v| mesh.print_to_local(v.to_array()))
                .collect();
            let faces: Vec<[usize; 3]> = built.solid.tris().iter().map(|p| p.map(|i| i as usize)).collect();
            let bounds = built.solid.bounds();
            let placed: Vec<_> = corners(bounds.min.to_array(), bounds.max.to_array()).into_iter().map(to_plate).collect();
            let (a, b) = bbox(&placed);
            let b_margin = (a[0] - usable_low[0]).min(a[1] - usable_low[1]).min(usable_high[0] - b[0]).min(usable_high[1] - b[1]);
            if b_margin < border {
                bail!("{}: heavy perimeter brim leaves {b_margin:.2} mm to the usable plate (inside {border} mm bed border)", inst.name);
            }
            if built.separate_object {
                let brim_name = format!("{} — {name}", inst.name);
                separate_brims.push((brim_name, vertices, faces, mesh.center, build_rotation, translation, built.settings));
            } else {
                plate.add_part(index, &name, vertices, faces, "normal_part", built.settings, Some("8"));
            }
            let mut brim_record = built.summary;
            brim_record["name"] = json!(name);
            brim_record["plate_bounds_mm"] = json!([a, b]);
            brim_record["brim_bed_margin_mm"] = json!(b_margin);
            brim_record["reason"] = reason;
            record["heavy_perimeter_brim"] = brim_record;
        }
        let mut stretches = Vec::new();
        for f in inst.features.iter().filter(|f| f.kind() == "cooling_stretch" && f.enabled()) {
            let origin_src: [f64; 3] = serde_json::from_value(f.record.get("origin_source_mm").cloned().context("cooling_stretch.origin_source_mm")?)?;
            let axis_src: [f64; 3] = serde_json::from_value(f.record.get("axis_source").cloned().context("cooling_stretch.axis_source")?)?;
            let span: [f64; 2] = serde_json::from_value(f.record.get("span_mm").cloned().context("cooling_stretch.span_mm")?)?;
            let fan_percent = f.record.get("fan_percent").and_then(Value::as_f64).context("cooling_stretch.fan_percent")?;
            let origin_plate = source_to_plate(origin_src);
            let axis_raw = mat_vec(&build_rotation, axis_src);
            let norm = (axis_raw[0].powi(2) + axis_raw[1].powi(2) + axis_raw[2].powi(2)).sqrt();
            if norm < 1e-9 { bail!("{}: cooling_stretch axis_source is zero", inst.name); }
            let axis_plate = [axis_raw[0] / norm, axis_raw[1] / norm, axis_raw[2] / norm];
            stretches.push(json!({
                "name": f.record.get("name").and_then(Value::as_str).unwrap_or("cooling-stretch"),
                "identify_id": identify_id,
                "origin_plate_mm": origin_plate,
                "axis_plate": axis_plate,
                "span_mm": span,
                "fan_percent": fan_percent,
                "reason": f.record.get("reason").cloned().unwrap_or(Value::Null),
            }));
        }
        if !stretches.is_empty() {
            record["cooling_stretches"] = json!(stretches);
        }
        let ranges = derive::layer_ranges(&inst.features);
        plate.objects[index].ranges = ranges.iter().map(|r| Range {
            min_z: r["min_z"].as_f64().unwrap(), max_z: r["max_z"].as_f64().unwrap(),
            options: r["options"].as_object().unwrap().iter().map(|(k, v)| (k.clone(), v.as_str().unwrap_or("").to_string())).collect(),
        }).collect();
        record["ranges"] = json!(ranges);
        records.push(record);
    }
    for (brim_name, vertices, faces, center, build_rotation, translation, settings) in separate_brims {
        let paint = vec![vec![("paint_supports".to_string(), "8".to_string())]; faces.len()];
        plate.add_object(&brim_name, vertices, faces, "heavy-perimeter-brim.stl", center, build_rotation, translation, Some(paint), settings);
    }
    let sources: BTreeSet<String> = records.iter().filter_map(|r| r["stl_sha256"].as_str().map(String::from)).collect();
    let stamp = String::from_utf8(std::process::Command::new("date").arg("+%Y-%m-%d").output()?.stdout)?.trim().to_string();
    let bed_suffix = match bed_override {
        Some(profile::TEXTURED_PEI) => "-textured-pei",
        Some(profile::ENGINEERING_PLATE) => "-engineering",
        _ => "",
    };
    let stem = format!("{stamp}-{name}-{}-{}{bed_suffix}", printer.to_lowercase(), &sha256_hex(sources.into_iter().collect::<String>().as_bytes())[..8]);
    let base = output.map(Path::to_path_buf).unwrap_or_else(|| root.join(".cache/prints/trial"));
    std::fs::create_dir_all(&base)?;
    let directory = base.canonicalize()?.join(&stem);
    if directory.exists() {
        bail!("{} exists; a preparation directory is written once", relative(&directory, root));
    }
    std::fs::create_dir_all(&directory)?;
    let project = directory.join(format!("{stem}.3mf"));
    plate.write(&project)?;
    let contact = if production_layout { prepare_contact(root, &directory, piece, &mut plate)? } else { None };
    let mut painted = Vec::new();
    for (inst, record) in instances.iter().zip(&records) {
        let index: BTreeSet<usize> = inst.features.iter().flat_map(|f| f.paint_faces.iter().cloned()).collect();
        let r: Vec<Vec<f64>> = serde_json::from_value(record["build_rotation"].clone())?;
        let rot = [[r[0][0], r[0][1], r[0][2]], [r[1][0], r[1][1], r[1][2]], [r[2][0], r[2][1], r[2][2]]];
        let t: Vec<f64> = serde_json::from_value(record["translation_mm"].clone())?;
        let mesh = &inst.mesh;
        let triangles: Vec<[[f64; 3]; 3]> = index.iter().map(|&f| mesh.faces[f].map(|i| {
            let v = mat_vec(&rot, sub3(mesh.vertices[i], mesh.center));
            [v[0] + t[0], v[1] + t[1], v[2] + t[2]]
        })).collect();
        painted.push((record["identify_id"].to_string(), triangles));
    }
    npz::write_triangles(&directory.join("show-faces.npz"), &painted)?;
    let bed = first_text(&plate.settings, "curr_bed_type").unwrap_or("").to_string();
    let settings_text = profile::settings_bytes(&plate.settings)?;
    let mut tools = Map::new();
    let shared_sources = std::fs::read_dir(root.join("tools/hsm/print-prep/src"))?
        .filter_map(|entry| entry.ok().map(|entry| entry.path()))
        .filter(|path| path.is_file());
    for path in [root.join(HERE).join("prepare.rs")].into_iter().chain(shared_sources) {
        tools.insert(relative(&path, root), json!(file_sha(&path)?));
    }
    if records.iter().any(|record| record.get("removable_support_stock").is_some()) {
        let path = root.join(HERE).join("../enclosure/back-top/print_supports.rs").canonicalize()?;
        tools.insert(relative(&path, root), json!(file_sha(&path)?));
    }
    if records.iter().any(|record| record.get("heavy_perimeter_brim").is_some()) {
        let path = root.join(HERE).join("heavy_brim.rs").canonicalize()?;
        tools.insert(relative(&path, root), json!(file_sha(&path)?));
    }
    let mut preparation = json!({
        "piece": name, "printer": printer, "connection_key": machine.get("connection_key").cloned().unwrap_or(json!(printer)),
        "nozzle": nozzle, "material": piece["material"], "bed_type": bed, "requested_z_trim_mm": z_trim,
        // Bambu's Textured PEI compensation emits less than the request, by the amount here;
        // other plates emit the request.
        "emitted_textured_trim_mm": ((z_trim - if bed == profile::TEXTURED_PEI { 0.02 } else { 0.0 }) * 1000.0).round() / 1000.0,
        "project": relative(&project, root), "project_sha256": file_sha(&project)?,
        "profile": relative(&profile_path, root), "profile_sha256": file_sha(&profile_path)?,
        "settings_sha256": sha256_hex(&settings_text), "settings_changes": changes, "profile_changes": profile.changes,
        "usable_plate_mm": [usable_low, usable_high], "plate_border_mm": border, "brim_allowance_mm": brim,
        "plate_offset_mm": piece.get("plate_offset_mm").cloned().unwrap_or(Value::Null), "objects": records, "pause": Value::Null,
        "show_faces": relative(&directory.join("show-faces.npz"), root),
        "spec": relative(&spec_path, root), "spec_sha256": file_sha(&spec_path)?, "tool_sha256": tools,
        "prepared_utc": String::from_utf8(std::process::Command::new("date").args(["-u", "+%Y-%m-%dT%H:%M:%S+00:00"]).output()?.stdout)?.trim(),
        "sliced": false, "submitted": false,
    });
    if let Some(contact) = contact {
        preparation["nonplanar_contact"] = contact;
    }
    std::fs::write(directory.join("preparation.json"), serde_json::to_string_pretty(&preparation)? + "\n")?;
    println!("{}", relative(&project, root));
    for record in &records {
        println!("  {}: yaw {}, model margin {:.1} mm, ranges {}, modifiers {}", record["name"].as_str().unwrap_or(""),
                 record["yaw_degrees"], record["model_bed_margin_mm"].as_f64().unwrap_or(0.0), record["ranges"].as_array().map_or(0, Vec::len),
                 record["modifiers"].as_array().map_or(0, Vec::len));
    }
    Ok(directory)
}

fn sub3(a: [f64; 3], b: [f64; 3]) -> [f64; 3] { [a[0] - b[0], a[1] - b[1], a[2] - b[2]] }

fn apply_cooling_stretches(archive: &Path, work_dir: &Path, preparation: &Value) -> Result<Vec<Value>> {
    let mut specs = Vec::new();
    for obj in preparation["objects"].as_array().into_iter().flatten() {
        for s in obj["cooling_stretches"].as_array().into_iter().flatten() {
            specs.push(s.clone());
        }
    }
    if specs.is_empty() {
        return Ok(vec![]);
    }
    let mut gcode_bytes = Vec::new();
    {
        let mut zip = zip::ZipArchive::new(std::fs::File::open(archive)?)?;
        std::io::Read::read_to_end(&mut zip.by_name("Metadata/plate_1.gcode")?, &mut gcode_bytes)?;
    }
    let mut reports = Vec::new();
    for (idx, spec) in specs.iter().enumerate() {
        let src = work_dir.join(format!("stretch-{idx}-in.gcode"));
        let dst = work_dir.join(format!("stretch-{idx}-out.gcode"));
        std::fs::write(&src, &gcode_bytes)?;
        let stretch = stretch_cooling::Stretch {
            object: spec["identify_id"].as_i64().context("cooling_stretch.identify_id")?,
            origin: serde_json::from_value(spec["origin_plate_mm"].clone())?,
            axis: serde_json::from_value(spec["axis_plate"].clone())?,
            span: serde_json::from_value(spec["span_mm"].clone())?,
            fan_percent: spec["fan_percent"].as_f64().context("cooling_stretch.fan_percent")?,
        };
        let reading = stretch_cooling::apply(&src, &dst, &stretch)?;
        if reading.cooled_moves == 0 {
            bail!("cooling_stretch {} matched zero model moves", spec["name"]);
        }
        let input_sha = sha256_hex(&gcode_bytes);
        gcode_bytes = std::fs::read(&dst)?;
        reports.push(json!({
            "name": spec["name"],
            "identify_id": stretch.object,
            "origin_plate_mm": stretch.origin,
            "axis_plate": stretch.axis,
            "span_mm": stretch.span,
            "fan_percent": stretch.fan_percent,
            "gcode_input_sha256": input_sha,
            "gcode_sha256": sha256_hex(&gcode_bytes),
            "cooled_moves": reading.cooled_moves,
            "cooled_path_mm": reading.cooled_mm,
            "cooled_commanded_motion_seconds": reading.cooled_seconds,
            "already_cooled_commanded_motion_seconds": reading.already_cooled_seconds,
            "other_model_commanded_motion_seconds": reading.other_seconds,
            "fan_commands_added": reading.fan_commands,
            "cooled_z_mm": reading.z_mm,
        }));
    }
    let md5_bytes = hsm_print_prep::ids::md5_hex(&gcode_bytes).into_bytes();
    let replaced: BTreeMap<String, Vec<u8>> = BTreeMap::from([
        ("Metadata/plate_1.gcode".into(), gcode_bytes),
        ("Metadata/plate_1.gcode.md5".into(), md5_bytes),
    ]);
    let tmp = work_dir.join("stretched.gcode.3mf");
    {
        let mut src_zip = zip::ZipArchive::new(std::fs::File::open(archive)?)?;
        let mut dst_zip = zip::ZipWriter::new(std::fs::File::create(&tmp)?);
        let opts = zip::write::SimpleFileOptions::default().compression_method(zip::CompressionMethod::Deflated);
        let mut written = BTreeSet::new();
        for i in 0..src_zip.len() {
            let mut entry = src_zip.by_index(i)?;
            let name = entry.name()?.to_string();
            dst_zip.start_file(&name, opts)?;
            if let Some(bytes) = replaced.get(&name) {
                std::io::Write::write_all(&mut dst_zip, bytes)?;
            } else {
                std::io::copy(&mut entry, &mut dst_zip)?;
            }
            written.insert(name);
        }
        for (name, bytes) in &replaced {
            if !written.contains(name) {
                dst_zip.start_file(name, opts)?;
                std::io::Write::write_all(&mut dst_zip, bytes)?;
            }
        }
        dst_zip.finish()?;
    }
    std::fs::rename(&tmp, archive)?;
    Ok(reports)
}

fn prepare_contact(root: &Path, directory: &Path, piece: &Value, plate: &mut Plate) -> Result<Option<Value>> {
    let Some(recipe_name) = piece["nonplanar_contacts"].as_str() else { return Ok(None) };
    let recipe_path = root.join(recipe_name);
    let recipe = read_json(&recipe_path)?;
    let name = recipe["object"].as_str().context("contact object")?;
    let object = plate.objects.iter_mut().find(|object| object.name == name).context("contact object on plate")?;
    let band = cap_contact::specification(object, &recipe["roof"], &recipe["parameters"])?;
    let meshes = ContactBand::new(&band)?.warp_object(object)?;
    let spec = directory.join("contact-band.json");
    std::fs::write(&spec, serde_json::to_vec(&band)?)?;
    let slicing_project = directory.join("contact-band.3mf");
    plate.write(&slicing_project)?;
    let tool = root.join(HERE).join("../rear-equipment-caps/contact.rs");
    Ok(Some(json!({"object": name, "recipe": recipe_name, "recipe_sha256": file_sha(&recipe_path)?,
        "tool_sha256": file_sha(&tool)?, "band": relative(&spec, root), "band_sha256": file_sha(&spec)?,
        "slicing_project": relative(&slicing_project, root), "slicing_project_sha256": file_sha(&slicing_project)?,
        "meshes": meshes})))
}

fn restore_contact(root: &Path, contact: &Value, physical: &Path, native: &Path, archive: &Path) -> Result<Value> {
    let spec = root.join(contact["band"].as_str().context("contact band path")?);
    if Some(file_sha(&spec)?.as_str()) != contact["band_sha256"].as_str() {
        bail!("the contact band changed after preparation");
    }
    ContactBand::new(&read_json(&spec)?)?.restore_archive(physical, native, archive)
}

/// Slice a preparation with the installed Bambu Studio command line, then run the cooling stage.
fn slice_project(root: &Path, directory: &Path, slicer: &Path) -> Result<PathBuf> {
    let path = directory.join("preparation.json");
    let mut preparation = read_json(&path)?;
    let project = root.join(preparation["project"].as_str().context("project")?);
    if Some(file_sha(&project)?.as_str()) != preparation["project_sha256"].as_str() {
        bail!("the project changed after preparation");
    }
    let contact = &preparation["nonplanar_contact"];
    let slicing_project = if let Some(path) = contact["slicing_project"].as_str() {
        let path = root.join(path);
        if Some(file_sha(&path)?.as_str()) != contact["slicing_project_sha256"].as_str() {
            bail!("the contact slicing project changed after preparation");
        }
        path
    } else {
        project.clone()
    };
    let archive_name = project.file_name().unwrap().to_string_lossy().replace(".3mf", ".gcode.3mf");
    let native = directory.join("native");
    std::fs::create_dir(&native)?;
    let cli = slice::cli_project(&slicing_project, &native)?;
    let command = vec![slicer.display().to_string(), "--slice".into(), "0".into(), "--arrange".into(), "0".into(), "--orient".into(), "0".into(),
                       "--outputdir".into(), native.display().to_string(), "--export-3mf".into(), archive_name.clone(), cli.display().to_string()];
    let log = std::fs::File::create(native.join("slice.log"))?;
    let status = std::process::Command::new(&command[0]).args(&command[1..]).current_dir(&native)
        .env("OMP_NUM_THREADS", "1").env("OPENBLAS_NUM_THREADS", "1")
        .stdout(log.try_clone()?).stderr(log).status()?;
    if !status.success() {
        bail!("Bambu Studio exited {}; see {}", status.code().unwrap_or(-1), relative(&native.join("slice.log"), root));
    }
    let sliced = read_json(&native.join("result.json"))?;
    if sliced["return_code"].as_i64() != Some(0) {
        bail!("Bambu Studio reported {}", sliced["error_string"]);
    }
    slice::apply_directory(&native, &slicing_project)?;
    let sliced = read_json(&native.join("result.json"))?;
    std::fs::write(directory.join("slice-command.json"), serde_json::to_string_pretty(&command)? + "\n")?;
    let archive = directory.join(&archive_name);
    let native_archive = native.join(&archive_name);
    let mut added_motion = 0.;
    if contact.is_null() {
        std::fs::copy(&native_archive, &archive)?;
    } else {
        let restoration = restore_contact(root, contact, &project, &native_archive, &archive)?;
        added_motion = restoration["added_commanded_motion_seconds"].as_f64().unwrap_or(0.);
        let object = contact["object"].as_str().context("contact object")?;
        preparation["nonplanar_contact"]["restoration"] = json!({object: restoration});
    }
    let stretch_reports = apply_cooling_stretches(&archive, &native, &preparation)?;
    if !stretch_reports.is_empty() {
        preparation["stretch_cooling"] = json!(stretch_reports);
    }
    let mut zip = zip::ZipArchive::new(std::fs::File::open(&archive)?)?;
    let mut gcode = Vec::new();
    std::io::Read::read_to_end(&mut zip.by_name("Metadata/plate_1.gcode")?, &mut gcode)?;
    let mut md5 = String::new();
    std::io::Read::read_to_string(&mut zip.by_name("Metadata/plate_1.gcode.md5")?, &mut md5)?;
    if hsm_print_prep::ids::md5_hex(&gcode) != md5.trim().to_lowercase() {
        bail!("the embedded G-code does not match its MD5");
    }
    std::fs::write(directory.join("slice-result.json"), serde_json::to_string_pretty(&sliced)? + "\n")?;
    let cooling = native.join(Path::new(&archive_name).with_extension("cooling.json"));
    if cooling.is_file() {
        preparation["cooling_recovery"] = read_json(&cooling)?;
    }
    let plates = sliced["sliced_plates"].as_array().cloned().unwrap_or_default();
    preparation["sliced"] = json!(true);
    preparation["archive"] = json!(relative(&archive, root));
    preparation["archive_sha256"] = json!(file_sha(&archive)?);
    preparation["gcode_sha256"] = json!(sha256_hex(&gcode));
    preparation["estimated_seconds"] = json!(plates.iter().map(|p| p["total_predication"].as_f64().unwrap_or(0.0)).sum::<f64>() + added_motion);
    preparation["slicer_warnings"] = json!(plates.iter().filter_map(|p| p["warning_message"].as_str()).filter(|s| !s.is_empty()).collect::<Vec<_>>());
    std::fs::write(&path, serde_json::to_string_pretty(&preparation)? + "\n")?;
    println!("{}", relative(&archive, root));
    Ok(archive)
}

fn listing(root: &Path) -> Result<()> {
    let spec_path = root.join(HERE).join("pieces.json");
    let spec = read_json(&spec_path)?;
    let mut region_files: HashMap<String, Value> = HashMap::new();
    for name in keys_at(&spec, &["pieces"]) {
        let piece = &spec["pieces"][&name];
        let nozzle = &piece["nozzle"];
        let head = format!("{name:22} {:6} {:5} {} mm {}, {}", piece["printer"].as_str().unwrap_or(""), nozzle["side"].as_str().unwrap_or("-"),
                           nozzle["diameter_mm"].as_f64().unwrap_or(0.0), nozzle["flow"].as_str().unwrap_or(""), piece["material"].as_str().unwrap_or("-"));
        if let Some(external) = piece.get("external") {
            println!("{head}\n    external: {}", external["command"].as_array().map(|c| c.iter().filter_map(Value::as_str).collect::<Vec<_>>().join(" ")).unwrap_or_default());
            continue;
        }
        if let Some(archive) = piece.get("archive") {
            let (source, state) = check_archive(root, archive)?;
            println!("{head}\n    archive: {source}  {state}");
            continue;
        }
        println!("{head}");
        for part in piece["parts"].as_array().into_iter().flatten() {
            let stl = part["stl"].as_str().unwrap_or("");
            let path = root.join(stl);
            let state = if path.is_file() { file_sha(&path)?[..12].to_string() } else { "missing".into() };
            let mut binding = String::new();
            if let (Some(key), true) = (part.get("regions").and_then(Value::as_str), path.is_file()) {
                let file = part.get("regions_file").and_then(Value::as_str).or(spec["regions"].as_str()).unwrap_or("").to_string();
                if !region_files.contains_key(&file) {
                    region_files.insert(file.clone(), read_json(&root.join(&file))?["native_artifact_sha256"].clone());
                }
                let bound = region_files[&file].get(key).and_then(|b| b.get(".stl")).and_then(Value::as_str);
                binding = if bound == Some(file_sha(&path)?.as_str()) { "regions bound".into() } else { "regions stale".into() };
            }
            println!("    {} x {stl}  {state}  {binding}", part.get("quantity").and_then(Value::as_i64).unwrap_or(1));
        }
    }
    Ok(())
}

fn check_archive(root: &Path, archive: &Value) -> Result<(String, &'static str)> {
    let name = archive["path"].as_str().context("archive path")?;
    let expected = archive["sha256"].as_str().context("archive digest")?;
    let (source, digest) = if let Some(commit) = archive["source_commit"].as_str() {
        let object = format!("{commit}:{name}");
        let result = std::process::Command::new("git")
            .args(["cat-file", "blob", &object])
            .current_dir(root)
            .output()
            .context("reading archived print from Git")?;
        (object, result.status.success().then(|| sha256_hex(&result.stdout)))
    } else {
        let path = root.join(name);
        let digest = path.is_file().then(|| file_sha(&path)).transpose()?;
        (name.to_owned(), digest)
    };
    let state = match digest.as_deref() {
        Some(actual) if actual == expected => "bound",
        Some(_) => "CHANGED",
        None => "missing",
    };
    Ok((source, state))
}

/// A piece prepared by its own program, named by its path in the checkout.
fn run_external(root: &Path, piece: &Value) -> Result<()> {
    let mut command: Vec<String> =
        piece["external"]["command"].as_array().into_iter().flatten().filter_map(Value::as_str).map(str::to_string).collect();
    if command.is_empty() {
        bail!("the external command is empty");
    }
    command[0] = root.join(&command[0]).display().to_string();
    println!("{}", command.join(" "));
    let status = std::process::Command::new(&command[0]).args(&command[1..]).current_dir(root).status()?;
    if !status.success() {
        bail!("{} exited {}", command.first().cloned().unwrap_or_default(), status.code().unwrap_or(-1));
    }
    Ok(())
}

fn main() -> Result<()> {
    let root = hsm_print_prep::root();
    let mut args = std::env::args().skip(1);
    let target = args.next().context("usage: enclosure-print-prep list|machine|all|<piece> [options]")?;
    let mut bed = None;
    let (mut printer, mut parts, mut do_slice, mut review, mut output, mut border) = (None, Vec::new(), false, false, None, None);
    while let Some(arg) = args.next() {
        let mut value = || args.next().with_context(|| format!("{arg} needs a value"));
        match arg.as_str() {
            "--printer" => printer = Some(value()?),
            "--bed" => {
                let plate = value()?;
                if !matches!(plate.as_str(), profile::TEXTURED_PEI | profile::ENGINEERING_PLATE) {
                    bail!("--bed selects '{}' or '{}'", profile::TEXTURED_PEI, profile::ENGINEERING_PLATE);
                }
                bed = Some(plate);
            }
            "--part" => parts.push(parse_part(&value()?)?),
            "--slice" => do_slice = true,
            "--review" => review = true,
            "--output" => output = Some(PathBuf::from(value()?)),
            "--border" => border = Some(value()?.parse::<f64>()?),
            _ => bail!("unknown argument {arg}"),
        }
    }
    if bed.is_some() && matches!(target.as_str(), "machine" | "all" | "list") {
        bail!("--bed selects the plate for one named piece");
    }
    if target == "list" {
        return listing(&root);
    }
    // Preparing reads large meshes and slicing runs Bambu Studio: one of the Mac's heavy runs.
    hsm_run_slots::process_enter(&hsm_run_slots::native_key())?;
    let spec_path = root.join(HERE).join("pieces.json");
    let spec = read_json(&spec_path)?;
    let names: Vec<String> = match target.as_str() {
        "all" => keys_at(&spec, &["pieces"]),
        "machine" => serde_json::from_value(spec["machine"].clone()).context("the machine plate list")?,
        _ => vec![target.clone()],
    };
    if !parts.is_empty() && names.len() > 1 {
        bail!("--part names one plate's parts");
    }
    let mut failed = Vec::new();
    for name in &names {
        let piece = &spec["pieces"][name];
        let result: Result<()> = (|| {
            if bed.is_some() && (piece.get("archive").is_some() || piece.get("external").is_some()) {
                bail!("{name} uses its own print preparation");
            }
            if let Some(archive) = piece.get("archive") {
                let (source, state) = check_archive(&root, archive)?;
                println!("{name}: prints from {source} ({state}); nothing to prepare");
                if state != "bound" { bail!("the archive is {state}"); }
                return Ok(());
            }
            if piece.get("external").is_some() {
                if do_slice || target == *name { run_external(&root, piece)?; }
                else { println!("{name}: prepared and sliced by its own command (--slice runs it)"); }
                return Ok(());
            }
            let directory = prepare(&root, name, printer.as_deref(), bed.as_deref(), (!parts.is_empty()).then(|| parts.clone()), output.as_deref(), border)?;
            if do_slice {
                slice_project(&root, &directory, Path::new(slice::SLICER))?;
            }
            if review {
                if do_slice {
                    hsm_print_prep::review::review(&root, &directory, true, false)?;
                } else {
                    let result = hsm_print_prep::review::check_project(&root, &directory)?;
                    println!("  project read back: {}", if result["pass"] == json!(true) { "pass".to_string() } else { result["problems"].to_string() });
                }
            }
            Ok(())
        })();
        if let Err(error) = result {
            if names.len() == 1 { return Err(error); }
            println!("{name}: {error}");
            failed.push(name.clone());
        }
    }
    if !failed.is_empty() {
        bail!("{} piece(s) not prepared: {}", failed.len(), failed.join(", "));
    }
    Ok(())
}
