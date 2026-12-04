//! Keep newly bridged external foundations cool while suppressing spurious part-cooling fan on
//! internal top-shell bridges over sparse infill, normalizing their extrusion to layer-height
//! infill flow, and retaining the native recipe on ordinary and external-bridge paths.
use anyhow::{Context, Result};
use serde_json::{json, Value};
use std::collections::{HashMap, HashSet, VecDeque};
use std::f64::consts::{PI, TAU};
use std::fs::File;
use std::io::{BufRead, BufReader, BufWriter, Read, Seek, SeekFrom, Write};

const MARKER: &str = "; HSM bridge-foundation cooling";
const RESULT: &str = "; HSM bridge-foundation result: ";
/// Maximum speed (mm/s) and volumetric cap (mm³/s) restored on internal bridges over sparse infill.
const INTERNAL_BRIDGE_SPEED_MM_S: f64 = 50.0;
const INTERNAL_BRIDGE_MAX_VOL_MM3_S: f64 = 12.0;
const FILAMENT_AREA_MM2: f64 = PI * 0.875 * 0.875;
/// Anchor inset (mm) excluded from each end of a bridge road when testing against the previous
/// layer's closed contour.
const BRIDGE_ANCHOR_MARGIN_MM: f64 = 0.45;
/// Tolerance (mm) when matching Bambu Studio's round internal-bridge `; LAYER_HEIGHT:` value.
const ROUND_HEIGHT_TOL_MM: f64 = 0.002;
type Key = (i64, i32, i32);
type Pending = (String, Option<f64>);

struct ContourIndex {
    buckets: HashMap<i32, Vec<[f64; 4]>>,
}

impl ContourIndex {
    /// Stitch outer/overhang wall segments from one layer into closed contours (bridging small
    /// seam-wipe gaps up to 2.5 mm) and index them by integer Y buckets for fast even-odd tests.
    fn build(segs: Vec<[f64; 4]>) -> Self {
        let mut chains: Vec<Vec<[f64; 4]>> = Vec::new();
        for s in segs {
            if let Some(last) = chains.last_mut() {
                let tail = *last.last().unwrap();
                if (tail[2] - s[0]).hypot(tail[3] - s[1]) < 0.05 {
                    last.push(s);
                    continue;
                }
            }
            chains.push(vec![s]);
        }
        // Greedily merge open chains split across Outer wall / Overhang wall blocks.
        let mut merged = true;
        while merged && chains.len() > 1 {
            merged = false;
            'outer: for i in 0..chains.len() {
                let tail = *chains[i].last().unwrap();
                let mut best = None;
                let mut best_d = 0.25;
                for j in 0..chains.len() {
                    if i == j {
                        continue;
                    }
                    let head = chains[j][0];
                    let d = (head[0] - tail[2]).hypot(head[1] - tail[3]);
                    if d < best_d {
                        best_d = d;
                        best = Some(j);
                    }
                }
                if let Some(j) = best {
                    let other = chains.remove(j);
                    let dst = if j < i { i - 1 } else { i };
                    chains[dst].extend(other);
                    merged = true;
                    break 'outer;
                }
            }
        }
        let mut buckets: HashMap<i32, Vec<[f64; 4]>> = HashMap::new();
        let mut insert_seg = |s: [f64; 4]| {
            let lo = s[1].min(s[3]).floor() as i32;
            let hi = s[1].max(s[3]).floor() as i32;
            for b in lo..=hi {
                buckets.entry(b).or_default().push(s);
            }
        };
        for ch in chains {
            let head = ch[0];
            let tail = *ch.last().unwrap();
            for s in ch {
                insert_seg(s);
            }
            let gap = (tail[2] - head[0]).hypot(tail[3] - head[1]);
            if gap > 1e-6 && gap <= 2.5 {
                insert_seg([tail[2], tail[3], head[0], head[1]]);
            }
        }
        Self { buckets }
    }

    fn contains(&self, p: [f64; 2]) -> bool {
        let yy = p[1] + 1.37e-5;
        let bin = yy.floor() as i32;
        let Some(segs) = self.buckets.get(&bin) else {
            return false;
        };
        let mut inside = false;
        for s in segs {
            if (s[1] > yy) != (s[3] > yy) {
                let x_int = s[0] + (yy - s[1]) * (s[2] - s[0]) / (s[3] - s[1]);
                if x_int > p[0] {
                    inside = !inside;
                }
            }
        }
        inside
    }
}

fn words(line: &str) -> HashMap<char, f64> {
    line.split_whitespace().skip(1).filter_map(|s| {
        let key = s.chars().next()?;
        let number = s[1..].trim_end_matches(|c: char| c.is_ascii_alphabetic()).parse().ok()?;
        Some((key, number))
    }).collect()
}

fn scalar(settings: &Value, key: &str, slot: usize, default: f64) -> f64 {
    let v = &settings[key];
    let v = v.as_array().and_then(|a| a.get(slot).or_else(|| a.first())).unwrap_or(v);
    v.as_f64().or_else(|| v.as_str().and_then(|s| s.parse().ok())).unwrap_or(default)
}

fn uniform_nozzle(settings: &Value) -> Option<f64> {
    let parse = |v: &Value| {
        v.as_f64()
            .or_else(|| v.as_str().and_then(|s| s.parse::<f64>().ok()))
            .filter(|n| n.is_finite() && *n > 0.0)
    };
    match &settings["nozzle_diameter"] {
        Value::Array(items) if !items.is_empty() => {
            let first = parse(&items[0])?;
            items
                .iter()
                .all(|v| parse(v).is_some_and(|n| (n - first).abs() <= 1e-6))
                .then_some(first)
        }
        other => parse(other),
    }
}

fn part_fan(command: &str, w: &HashMap<char, f64>) -> Option<f64> {
    ((command == "M106" || command == "M107") && w.get(&'P').copied().unwrap_or(1.) == 1.)
        .then(|| if command == "M107" { 0. } else { w.get(&'S').copied().unwrap_or(255.) })
}

fn model(feature: &str) -> bool {
    matches!(feature, "Outer wall" | "Inner wall" | "Overhang wall" | "Bottom surface" |
        "Top surface" | "Internal solid infill" | "Sparse infill" | "Bridge" | "Gap infill" |
        "Internal Bridge" | "Floating vertical shell")
}

fn samples(a: [f64; 2], b: [f64; 2], w: &HashMap<char, f64>, command: &str, step: f64)
    -> (Vec<[f64; 2]>, f64) {
    if matches!(command, "G2" | "G3") && (w.contains_key(&'I') || w.contains_key(&'J')) {
        let c = [a[0] + w.get(&'I').copied().unwrap_or(0.), a[1] + w.get(&'J').copied().unwrap_or(0.)];
        let radius = (a[0]-c[0]).hypot(a[1]-c[1]);
        let start = (a[1]-c[1]).atan2(a[0]-c[0]);
        let mut sweep = (b[1]-c[1]).atan2(b[0]-c[0]) - start;
        if command == "G2" { if sweep >= -1e-9 { sweep -= TAU; } }
        else if sweep <= 1e-9 { sweep += TAU; }
        let length = radius * sweep.abs();
        let n = (length / step).ceil().max(1.) as usize;
        let mut points: Vec<_> = (0..=n).map(|i| {
            let angle = start + sweep * i as f64 / n as f64;
            [c[0] + radius * angle.cos(), c[1] + radius * angle.sin()]
        }).collect();
        *points.last_mut().unwrap() = b;
        (points, length)
    } else {
        let length = (b[0]-a[0]).hypot(b[1]-a[1]);
        let n = (length / step).ceil().max(1.) as usize;
        ((0..=n).map(|i| {
            let t = i as f64 / n as f64;
            [a[0] + (b[0]-a[0])*t, a[1] + (b[1]-a[1])*t]
        }).collect(), length)
    }
}

fn rewrite_move(line: &str, feed: Option<f64>, extrude: Option<f64>) -> String {
    let (code, comment) = line.split_once(';').map(|(a,b)| (a,format!(";{b}")))
        .unwrap_or((line,String::new()));
    let mut feed_changed = false;
    let mut parts: Vec<String> = code.split_whitespace().map(|s| {
        if let Some(f) = feed {
            if s.starts_with('F') && s[1..].parse::<f64>().is_ok() {
                feed_changed = true;
                return format!("F{f:.5}");
            }
        }
        if let Some(ev) = extrude {
            if s.starts_with('E') && s[1..].parse::<f64>().is_ok() {
                return format!("E{ev:.5}");
            }
        }
        s.into()
    }).collect();
    if let Some(f) = feed {
        if !feed_changed {
            parts.push(format!("F{f:.5}"));
        }
    }
    format!("{}{}",parts.join(" "),if comment.is_empty() { comment } else { format!(" {comment}") })
}

fn feed_line(line: &str, feed: f64) -> String {
    rewrite_move(line, Some(feed), None)
}

fn flush_pending(out: &mut impl Write, pending: &mut Vec<Pending>, recovery: bool,
    fan: &mut f64, feed: &mut f64) -> Result<()> {
    for (line, native_feed) in pending.drain(..) {
        let code=line.split(';').next().unwrap_or("").trim();
        let command=code.split_whitespace().next().unwrap_or("");
        if let Some(value)=part_fan(command,&words(code)) {
            if recovery {continue;} *fan=value;
        }
        if let Some(value)=native_feed {
            if (*feed-value).abs()>1e-6 {
                writeln!(out,"{}",feed_line(&line,value))?;
            } else {writeln!(out,"{line}")?;}
            *feed=value;
        } else {writeln!(out,"{line}")?;}
    }
    Ok(())
}

pub fn process(r: &Value) -> Result<Value> {
    let input = r["input"].as_str().context("cooling input path")?;
    let output = r["output"].as_str().context("cooling output path")?;
    let settings = &r["settings"];
    let policy = &r["policy"];
    let depth = policy["height_mm"].as_f64().context("foundation height")?;
    let grid = policy["grid_mm"].as_f64().context("foundation footprint resolution")?;
    let names = settings["filament_settings_id"].as_array().cloned().unwrap_or_default();
    let selected: HashSet<usize> = names.iter().enumerate().filter_map(|(i,n)| {
        let s=n.as_str().unwrap_or("").to_lowercase();
        (s.contains("pet-gf") || s.contains("petgf")).then_some(i)
    }).collect();
    let mut source = BufReader::new(File::open(input)?);
    let mut first = String::new(); source.read_line(&mut first)?;
    if first.trim_end() == MARKER {
        let length=source.get_ref().metadata()?.len();
        source.seek(SeekFrom::Start(length.saturating_sub(65536)))?;
        let mut bytes=Vec::new();source.read_to_end(&mut bytes)?;
        let tail=String::from_utf8_lossy(&bytes);
        let report=tail.lines().rev().find_map(|line| line.strip_prefix(RESULT))
            .context("processed cooling report")?;
        let mut report:Value=serde_json::from_str(report)?;
        report["changed"]=json!(false);report["already_processed"]=json!(true);
        return Ok(report);
    }
    if selected.is_empty() {return Ok(json!({"changed":false,"petgf_slots":[]}));}
    let mut out = BufWriter::new(File::create(output)?);
    writeln!(out,"{MARKER}")?;
    let mut source = std::iter::once(Ok(first)).chain(source.lines());
    let mut pos=[0.;2]; let mut e=0.; let mut emitted_e=0.; let mut absolute=true; let mut relative=true;
    let mut z=f64::NEG_INFINITY; let mut feature=String::new(); let mut object=-1i64;
    let mut filament=0; let mut native_fan=0.; let mut emitted_fan=0.;
    let mut native_feed=0.; let mut emitted_feed=0.; let mut width=0.42;
    let mut move_lh: Option<f64> = None;
    let nozzle = uniform_nozzle(settings);
    let mut pending: Vec<Pending>=Vec::new();
    let mut active:HashMap<Key,f64>=HashMap::new();
    let mut expiry:VecDeque<(f64,Key)>=VecDeque::new();
    let mut seeds:HashSet<Key>=HashSet::new();
    let mut cur_contours:HashMap<i64,Vec<[f64;4]>>=HashMap::new();
    let mut cur_model_objs:HashSet<i64>=HashSet::new();
    let mut prev_contours:HashMap<i64,ContourIndex>=HashMap::new();
    let mut layer_wall_lh:HashMap<i64,f64>=HashMap::new();
    let mut last_wall_lh:HashMap<i64,f64>=HashMap::new();
    let mut counts:HashMap<String,[f64;3]>=HashMap::new();
    let mut changed_moves=0u64; let mut limited_moves=0u64; let mut added_seconds=0.;
    let mut seed_moves=0u64; let mut ordinary_moves=0u64;
    let mut internal_bridge_moves=0u64; let mut internal_bridge_length=0.; let mut internal_bridge_saved_seconds=0.;
    let mut internal_bridge_e_moves=0u64; let mut internal_bridge_saved_e_mm=0.;
    while let Some(line)=source.next() {
        let line=line?; let line=line.trim_end_matches(['\r','\n']);
        if let Some(comment)=line.strip_prefix(';').map(str::trim) {
            if let Some(value)=comment.strip_prefix("Z_HEIGHT:") {
                let next:f64=value.trim().parse()?;
                if next<z-1e-6 {
                    active.clear();expiry.clear();seeds.clear();
                    cur_contours.clear();cur_model_objs.clear();prev_contours.clear();
                    layer_wall_lh.clear();last_wall_lh.clear();
                } else if next>z+1e-6 {
                    // Only advance contours for objects that emitted model paths on the finished Z;
                    // independent support Z-steps and other objects' finer layers leave them intact.
                    for obj in cur_model_objs.drain() {
                        if let Some(segs) = cur_contours.remove(&obj) {
                            prev_contours.insert(obj, ContourIndex::build(segs));
                        } else {
                            prev_contours.remove(&obj);
                        }
                    }
                    cur_contours.clear();
                    layer_wall_lh.clear();
                }
                for key in seeds.drain() { active.insert(key,z+depth);expiry.push_back((z+depth,key)); }
                z=next;
                while expiry.front().is_some_and(|(end,_)| *end<z-1e-6) {
                    let (end,key)=expiry.pop_front().unwrap();
                    if active.get(&key).is_some_and(|v| *v<=end) {active.remove(&key);}
                }
            } else if let Some(value)=comment.strip_prefix("FEATURE:") {feature=value.trim().into();}
            else if let Some(value)=comment.strip_prefix("LINE_WIDTH:") {width=value.trim().parse()?;}
            else if let Some(value)=comment.strip_prefix("LAYER_HEIGHT:") {
                if let Ok(h) = value.trim().parse::<f64>() {
                    if h.is_finite() && h > 0.0 { move_lh = Some(h); }
                }
            }
            else if let Some(value)=comment.strip_prefix("OBJECT_ID:") {object=value.trim().parse()?;}
            else if let Some(value)=comment.strip_prefix("start printing object, unique label id:") {object=value.trim().parse()?;}
            else if comment.starts_with("stop printing object") {object=-1;}
            pending.push((line.into(),None));continue;
        }
        let code=line.split(';').next().unwrap_or("").trim();
        let command=code.split_whitespace().next().unwrap_or(""); let w=words(code);
        if let Some(fan)=part_fan(command,&w) {native_fan=fan;}
        if command=="M620" { if let Some(f)=w.get(&'S') {filament=*f as usize;} }
        if matches!(command,"G90"|"G91") {absolute=command=="G90";}
        if matches!(command,"M82"|"M83") {relative=command=="M83";}
        if command=="G92" {
            pos=[w.get(&'X').copied().unwrap_or(pos[0]),w.get(&'Y').copied().unwrap_or(pos[1])];
            if let Some(ev) = w.get(&'E') { e=*ev; emitted_e=*ev; }
        }
        if !matches!(command,"G0"|"G1"|"G2"|"G3") {pending.push((line.into(),None));continue;}
        if let Some(f)=w.get(&'F') {native_feed=*f;}
        let next=[if absolute {w.get(&'X').copied().unwrap_or(pos[0])} else {pos[0]+w.get(&'X').copied().unwrap_or(0.)},
                  if absolute {w.get(&'Y').copied().unwrap_or(pos[1])} else {pos[1]+w.get(&'Y').copied().unwrap_or(0.)}];
        let has_e = w.contains_key(&'E');
        let de=if relative {w.get(&'E').copied().unwrap_or(0.)} else {w.get(&'E').copied().unwrap_or(e)-e};
        if let Some(v)=w.get(&'E') {if relative {e+=v;} else {e=*v;}}
        let moving=(next[0]-pos[0]).hypot(next[1]-pos[1])>1e-9 || matches!(command,"G2"|"G3");
        if de<=0. || !moving {
            let out_line = if has_e {
                emitted_e += de;
                if !relative && (emitted_e - e).abs() > 1e-6 {
                    rewrite_move(line, None, Some(emitted_e))
                } else {
                    line.into()
                }
            } else {
                line.into()
            };
            pos=next;pending.push((out_line,Some(native_feed)));continue;
        }
        if object>=0 && model(&feature) {
            cur_model_objs.insert(object);
            if matches!(feature.as_str(),"Outer wall"|"Inner wall"|"Overhang wall") {
                if let Some(h) = move_lh {
                    layer_wall_lh.insert(object, h);
                    last_wall_lh.insert(object, h);
                }
            }
        }
        // Record this layer's outer/overhang wall boundary so the next layer can distinguish
        // internal top-shell bridges over sparse infill from external bridges over air or support.
        if object>=0 && matches!(feature.as_str(),"Outer wall"|"Overhang wall") {
            let entry = cur_contours.entry(object).or_default();
            if matches!(command,"G2"|"G3") && (w.contains_key(&'I') || w.contains_key(&'J')) {
                let (pts, _) = samples(pos, next, &w, command, 0.5);
                for win in pts.windows(2) {
                    entry.push([win[0][0], win[0][1], win[1][0], win[1][1]]);
                }
            } else {
                entry.push([pos[0], pos[1], next[0], next[1]]);
            }
        }
        let wanted=object>=0 && model(&feature) && selected.contains(&filament);
        let cooling = scalar(settings,"overhang_fan_speed",filament,70.) * 255. / 100.;
        let speed = scalar(settings,"filament_bridge_speed",filament,
            scalar(settings,"bridge_speed",filament,25.));
        let is_bridge = matches!(feature.as_str(),"Bridge"|"Internal Bridge");
        let (points,length)=if wanted && (native_fan>0. || !active.is_empty() || is_bridge) {
            samples(pos,next,&w,command,grid/2.)
        } else {(Vec::new(),(next[0]-pos[0]).hypot(next[1]-pos[1]))};
        let bridge_flow = scalar(settings,"bridge_flow",filament,1.0);
        let bridge_flow = if bridge_flow > 0.0 { bridge_flow } else { 1.0 };
        let flow_ratio = scalar(settings,"filament_flow_ratio",filament,1.0);
        let flow_ratio = if flow_ratio > 0.0 { flow_ratio } else { 1.0 };
        let wall_h = layer_wall_lh.get(&object)
            .or_else(|| last_wall_lh.get(&object))
            .copied()
            .unwrap_or_else(|| {
                let cfg_lh = scalar(settings,"layer_height",filament,0.24);
                if cfg_lh > 0.0 { cfg_lh } else { 0.24 }
            });
        // With thick_bridges=0, Bambu Studio emits external thin bridges at wall_h * bridge_flow
        // (e.g. 0.30 mm) and internal top-shell bridges over sparse infill at round_h =
        // nozzle * sqrt(bridge_flow) (e.g. 0.447214 mm). Fall back to contour containment when
        // thick_bridges != 0 or height metadata is absent/ambiguous.
        let thick_bridges = scalar(settings,"thick_bridges",filament,-1.0);
        let round_bridge_h = if thick_bridges == 0.0 {
            nozzle.and_then(|d| {
                let rh = d * bridge_flow.sqrt();
                let thin_h = wall_h * bridge_flow.max(1.0);
                (rh - thin_h > 0.01).then_some(rh)
            })
        } else {
            None
        };
        let internal_bridge = wanted && is_bridge && if feature == "Internal Bridge" {
            true
        } else if let (Some(rh), Some(lh)) = (round_bridge_h, move_lh) {
            (lh - rh).abs() <= ROUND_HEIGHT_TOL_MM
        } else {
            prev_contours.get(&object).is_some_and(|idx| {
                if length <= 2. * BRIDGE_ANCHOR_MARGIN_MM || points.len() < 2 {
                    idx.contains([(pos[0] + next[0]) * 0.5, (pos[1] + next[1]) * 0.5])
                } else {
                    let step_len = length / (points.len() - 1) as f64;
                    let mut checked = 0usize;
                    for (i, p) in points.iter().enumerate() {
                        let d = i as f64 * step_len;
                        if d >= BRIDGE_ANCHOR_MARGIN_MM && d <= length - BRIDGE_ANCHOR_MARGIN_MM {
                            checked += 1;
                            if !idx.contains(*p) {
                                return false;
                            }
                        }
                    }
                    if checked == 0 {
                        idx.contains([(pos[0] + next[0]) * 0.5, (pos[1] + next[1]) * 0.5])
                    } else {
                        true
                    }
                }
            })
        };
        let recovery=wanted && !points.is_empty() && points.iter().all(|p| {
            active.get(&(object,(p[0]/grid).floor() as i32,(p[1]/grid).floor() as i32))
                .is_some_and(|end| *end>=z-1e-6)
        });
        let suppress_internal = internal_bridge && !recovery;
        // Internal top-shell bridges over sparse infill should extrude at layer-height infill flow
        // rather than inheriting external bridge_flow / round-bridge over-extrusion.
        let mut actual_de = de;
        if internal_bridge && length > 1e-6 && de > 0.0 {
            let native_area = de * FILAMENT_AREA_MM2 / length;
            let infill_area = width * wall_h * flow_ratio;
            let unboosted_area = native_area / bridge_flow.max(1.0);
            let target_area = infill_area.min(unboosted_area).min(native_area);
            if target_area > 0.0 && target_area < native_area - 1e-6 {
                actual_de = de * (target_area / native_area);
                internal_bridge_e_moves += 1;
                internal_bridge_saved_e_mm += de - actual_de;
            }
        }
        emitted_e += actual_de;
        if recovery || suppress_internal {
            let target_fan = if recovery { native_fan.max(cooling) } else { 0.0 };
            if (emitted_fan-target_fan).abs()>1e-6 {writeln!(out,"M106 P1 S{target_fan:.3}")?;emitted_fan=target_fan;}
            flush_pending(&mut out,&mut pending,true,&mut emitted_fan,&mut emitted_feed)?;
        } else {
            flush_pending(&mut out,&mut pending,false,&mut emitted_fan,&mut emitted_feed)?;
            if (emitted_fan-native_fan).abs()>1e-6 {writeln!(out,"M106 P1 S{native_fan:.3}")?;emitted_fan=native_fan;}
        }
        let target_feed=if recovery {
            native_feed.min(speed*60.)
        } else if suppress_internal {
            let cross_section = if length > 1e-6 { actual_de * FILAMENT_AREA_MM2 / length } else { 0.25 };
            let vol_cap = if cross_section > 1e-6 { INTERNAL_BRIDGE_MAX_VOL_MM3_S / cross_section } else { INTERNAL_BRIDGE_SPEED_MM_S };
            let ib_feed = INTERNAL_BRIDGE_SPEED_MM_S.min(vol_cap) * 60.0;
            native_feed.max(ib_feed)
        } else {
            native_feed
        };
        if recovery {
            changed_moves+=1;
            let row=counts.entry(feature.clone()).or_insert([0.;3]);row[0]+=1.;row[1]+=length;
            if native_feed>target_feed+1e-6 {
                limited_moves+=1;let seconds=length*60.*(1./target_feed-1./native_feed);
                added_seconds+=seconds;row[2]+=seconds;
            }
        } else if suppress_internal {
            internal_bridge_moves+=1;
            internal_bridge_length+=length;
            if target_feed>native_feed+1e-6 && native_feed>1e-6 {
                internal_bridge_saved_seconds+=length*60.*(1./native_feed-1./target_feed);
            }
        } else if wanted {ordinary_moves+=1;}
        let need_feed = (target_feed-emitted_feed).abs()>1e-6 || w.get(&'F').is_some_and(|f| (*f-target_feed).abs()>1e-6);
        let target_e = if relative {
            ((actual_de - de).abs() > 1e-9).then_some(actual_de)
        } else {
            ((emitted_e - e).abs() > 1e-6 || (actual_de - de).abs() > 1e-9).then_some(emitted_e)
        };
        let rewritten = if need_feed || target_e.is_some() {
            rewrite_move(line, need_feed.then_some(target_feed), target_e)
        } else {
            line.into()
        };
        writeln!(out,"{rewritten}")?;emitted_feed=target_feed;
        if wanted && native_fan>0. && !internal_bridge {
            seed_moves+=1;
            let reach=(width/2.+grid*2f64.sqrt()/2.)/grid;let cells=reach.ceil() as i32;
            for p in &points {
                let x=(p[0]/grid).floor() as i32;let y=(p[1]/grid).floor() as i32;
                for dx in -cells..=cells {for dy in -cells..=cells {
                    let cx=(x+dx) as f64*grid+grid/2.;let cy=(y+dy) as f64*grid+grid/2.;
                    if (cx-p[0]).hypot(cy-p[1])<=reach*grid {seeds.insert((object,x+dx,y+dy));}
                }}
            }
        }
        pos=next;
    }
    flush_pending(&mut out,&mut pending,false,&mut emitted_fan,&mut emitted_feed)?;
    if (emitted_fan-native_fan).abs()>1e-6 {writeln!(out,"M106 P1 S{native_fan:.3}")?;}
    let mut slots:Vec<_>=selected.into_iter().collect();slots.sort_unstable();
    let report=json!({"changed":changed_moves>0 || internal_bridge_moves>0 || internal_bridge_e_moves>0,"policy":policy,"petgf_slots":slots,
        "native_cooled_seed_moves":seed_moves,"recovery_moves":changed_moves,"speed_limited_moves":limited_moves,
        "ordinary_model_moves":ordinary_moves,"recovery_fan_percent":settings["overhang_fan_speed"],
        "recovery_speed_limit_mm_s":settings["filament_bridge_speed"],"added_commanded_motion_seconds":added_seconds,
        "internal_bridges_suppressed":[internal_bridge_moves,internal_bridge_length,internal_bridge_saved_seconds],
        "internal_bridge_extrusion_normalized":[internal_bridge_e_moves,internal_bridge_saved_e_mm],
        "recovery_by_feature":counts,"scope":"The complete centerline lies in a recent native-cooled external bridge or overhang footprint; internal bridges over sparse infill keep part cooling off, restore internal-bridge feed rates, and normalize extrusion to layer-height infill flow instead of applying external bridge_flow. External bridges retain native extrusion; motion coordinates are retained."});
    writeln!(out,"{RESULT}{report}")?;out.flush()?;
    Ok(report)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn run_case(gcode: &str, settings: Value) -> (String, Value) {
        let dir = std::env::temp_dir().join(format!(
            "hsm-cooling-test-{}-{}",
            std::process::id(),
            std::time::SystemTime::now()
                .duration_since(std::time::UNIX_EPOCH)
                .unwrap()
                .as_nanos()
        ));
        std::fs::create_dir_all(&dir).unwrap();
        let inp = dir.join("in.gcode");
        let out = dir.join("out.gcode");
        std::fs::write(&inp, gcode).unwrap();
        let report = process(&json!({
            "input": inp.display().to_string(),
            "output": out.display().to_string(),
            "settings": settings,
            "policy": {"height_mm": 0.8, "grid_mm": 0.2},
        }))
        .unwrap();
        let text = if out.exists() {
            std::fs::read_to_string(&out).unwrap()
        } else {
            String::new()
        };
        let _ = std::fs::remove_dir_all(&dir);
        (text, report)
    }

    fn base_settings() -> Value {
        json!({
            "filament_settings_id": ["Fiberon PET-GF15 @BBL H2C"],
            "overhang_fan_speed": ["70"],
            "filament_bridge_speed": ["15"],
            "bridge_speed": ["15"],
            "bridge_flow": "1.25",
            "filament_flow_ratio": ["0.9555"],
            "layer_height": "0.24",
            "nozzle_diameter": ["0.4", "0.4"],
            "thick_bridges": "0"
        })
    }

    fn extract_e(output: &str, x_token: &str) -> f64 {
        let line = output
            .lines()
            .find(|l| l.contains(x_token) && l.contains(" E"))
            .unwrap_or_else(|| panic!("missing line with {x_token}:\n{output}"));
        *words(line).get(&'E').unwrap()
    }

    #[test]
    fn normalizes_internal_bridge_flow_and_preserves_external_bridge_and_turnaround() {
        // Layer 1: outer wall square [0..20] x [0..20]
        // Layer 2: internal round bridge (0.447214) over sparse infill + external thin bridge (0.30)
        //          with a short wall-anchor turnaround inside the outer contour.
        let gcode = "\
M83
; Z_HEIGHT: 0.20
; LAYER_HEIGHT: 0.20
; OBJECT_ID: 1
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 X0 Y0 F3000
G1 X20 Y0 E0.5
G1 X20 Y20 E0.5
G1 X0 Y20 E0.5
G1 X0 Y0 E0.5
; Z_HEIGHT: 0.44
; LAYER_HEIGHT: 0.24
; OBJECT_ID: 1
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 X0 Y0 F3000
G1 X20 Y0 E0.6
G1 X20 Y20 E0.6
G1 X0 Y20 E0.6
G1 X0 Y0 E0.6
; FEATURE: Bridge
; LINE_WIDTH: 0.452
; LAYER_HEIGHT: 0.447214
M106 P1 S178.5
G1 X2 Y5 F6000
G1 X12 Y5 E0.63751 F900
; FEATURE: Bridge
; LINE_WIDTH: 0.435
; LAYER_HEIGHT: 0.3
M106 P1 S178.5
G1 X22 Y5 F6000
G1 X28 Y5 E0.26500 F900
G1 X28 Y5.37 E0.01639 F900
";
        let (out, report) = run_case(gcode, base_settings());
        // Internal bridge (10 mm @ w=0.452, h=0.24, flow=0.9555):
        // target_area = 0.452 * 0.24 * 0.9555 = 0.10365264 mm^2 -> E = 10 * target_area / FILAMENT_AREA_MM2 = 0.43094
        let internal_e = extract_e(&out, "X12 Y5");
        let expected_e = 10.0 * (0.452 * 0.24 * 0.9555) / FILAMENT_AREA_MM2;
        assert!(
            (internal_e - expected_e).abs() < 1e-4,
            "internal E {internal_e} != expected {expected_e}"
        );
        // Internal bridge gets fan off and speed restored (50 mm/s = F3000)
        let internal_line = out.lines().find(|l| l.contains("X12 Y5")).unwrap();
        assert!(internal_line.contains("F3000.00000"), "{internal_line}");
        // External thin bridge AND its short turnaround keep native E, native F900, and fan ON
        let ext_e = extract_e(&out, "X28 Y5 E");
        assert!((ext_e - 0.26500).abs() < 1e-5, "external E changed: {ext_e}");
        let turn_e = extract_e(&out, "X28 Y5.37");
        assert!((turn_e - 0.01639).abs() < 1e-5, "turnaround E changed: {turn_e}");
        let turn_line = out.lines().find(|l| l.contains("X28 Y5.37")).unwrap();
        assert!(!turn_line.contains("F3000"), "turnaround falsely sped up: {turn_line}");
        assert_eq!(report["internal_bridge_extrusion_normalized"][0], json!(1));
        assert!(report["internal_bridge_extrusion_normalized"][1].as_f64().unwrap() > 0.20);
        // External bridge + turnaround still seed recovery cooling (2 moves)
        assert_eq!(report["native_cooled_seed_moves"], json!(2));
    }

    #[test]
    fn support_only_z_step_preserves_prev_contours_and_fine_layer_scales_flow() {
        // thick_bridges = 1 forces geometric prev_contours fallback; intermediate Support-only Z
        // must not erase object 1's contour from the previous model layer, and wall_h=0.12 scales E.
        let mut settings = base_settings();
        settings["thick_bridges"] = json!("1");
        let gcode = "\
M83
; Z_HEIGHT: 1.00
; LAYER_HEIGHT: 0.12
; OBJECT_ID: 1
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 X0 Y0 F3000
G1 X20 Y0 E0.3
G1 X20 Y20 E0.3
G1 X0 Y20 E0.3
G1 X0 Y0 E0.3
; Z_HEIGHT: 1.04
; LAYER_HEIGHT: 0.04
; OBJECT_ID: 1
; FEATURE: Support
; LINE_WIDTH: 0.62
G1 X30 Y0 F3000
G1 X40 Y0 E0.3
; Z_HEIGHT: 1.12
; LAYER_HEIGHT: 0.08
; OBJECT_ID: 1
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
; LAYER_HEIGHT: 0.12
G1 X0 Y0 F3000
G1 X20 Y0 E0.3
G1 X20 Y20 E0.3
G1 X0 Y20 E0.3
G1 X0 Y0 E0.3
; FEATURE: Bridge
; LINE_WIDTH: 0.452
; LAYER_HEIGHT: 0.447214
M106 P1 S178.5
G1 X2 Y5 F6000
G1 X12 Y5 E0.63751 F900
";
        let (out, report) = run_case(gcode, settings);
        let internal_e = extract_e(&out, "X12 Y5");
        let expected_e = 10.0 * (0.452 * 0.12 * 0.9555) / FILAMENT_AREA_MM2;
        assert!(
            (internal_e - expected_e).abs() < 1e-4,
            "fine-layer internal E {internal_e} != expected {expected_e}"
        );
        assert_eq!(report["internal_bridges_suppressed"][0], json!(1));
        assert_eq!(report["native_cooled_seed_moves"], json!(0));
    }

    #[test]
    fn normalizes_layer_two_internal_bridge_even_when_native_fan_is_off() {
        let gcode = "\
M83
; Z_HEIGHT: 0.20
; LAYER_HEIGHT: 0.20
; OBJECT_ID: 1
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 X0 Y0 F3000
G1 X20 Y0 E0.5
G1 X20 Y20 E0.5
G1 X0 Y20 E0.5
G1 X0 Y0 E0.5
; Z_HEIGHT: 0.44
; LAYER_HEIGHT: 0.24
; OBJECT_ID: 1
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 X0 Y0 F3000
G1 X20 Y0 E0.6
G1 X20 Y20 E0.6
G1 X0 Y20 E0.6
G1 X0 Y0 E0.6
; FEATURE: Bridge
; LINE_WIDTH: 0.452
; LAYER_HEIGHT: 0.447214
G1 X2 Y5 F6000
G1 X12 Y5 E0.63751 F900
";
        let (out, report) = run_case(gcode, base_settings());
        let internal_e = extract_e(&out, "X12 Y5");
        let expected_e = 10.0 * (0.452 * 0.24 * 0.9555) / FILAMENT_AREA_MM2;
        assert!((internal_e - expected_e).abs() < 1e-4);
        assert_eq!(report["changed"], json!(true));
        assert_eq!(report["internal_bridge_extrusion_normalized"][0], json!(1));
    }

    #[test]
    fn keeps_absolute_extrusion_m82_consistent_after_normalization() {
        let gcode = "\
M82
G92 E0
; Z_HEIGHT: 0.44
; LAYER_HEIGHT: 0.24
; OBJECT_ID: 1
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 X0 Y0 F3000
G1 X10 Y0 E1.00000
; FEATURE: Bridge
; LINE_WIDTH: 0.452
; LAYER_HEIGHT: 0.447214
G1 X2 Y5 F6000
G1 X12 Y5 E1.63751 F900
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
; LAYER_HEIGHT: 0.24
G1 X12 Y15 E2.03751 F3000
";
        let (out, _) = run_case(gcode, base_settings());
        let expected_de = 10.0 * (0.452 * 0.24 * 0.9555) / FILAMENT_AREA_MM2;
        let e_bridge = extract_e(&out, "X12 Y5");
        let e_next = extract_e(&out, "X12 Y15");
        assert!((e_bridge - (1.0 + expected_de)).abs() < 1e-4, "e_bridge={e_bridge}");
        assert!(
            ((e_next - e_bridge) - 0.4).abs() < 1e-4,
            "next M82 move dumped saved filament: delta={}",
            e_next - e_bridge
        );
    }
}
