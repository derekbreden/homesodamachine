//! Silkscreen inspection measures the installed Gerber font's ink against copper and other ink.
use crate::{
    circuit::{Circuit, Element, Point, SilkText},
    geometry::{self, Bounds, Segment, Shape},
};
use anyhow::{Context, Result, ensure};
use serde::Deserialize;
use std::{collections::BTreeMap, path::Path, process::Command};

#[derive(Deserialize)]
struct Line {
    x1: f64,
    y1: f64,
    x2: f64,
    y2: f64,
}
#[derive(Deserialize)]
#[serde(rename_all = "camelCase")]
struct Font {
    line_alphabet: BTreeMap<String, Vec<Line>>,
    glyph_advance_ratio: BTreeMap<String, f64>,
    glyph_width_ratio: f64,
    letter_spacing_ratio: f64,
    space_width_ratio: f64,
    stroke_width_ratio: f64,
}
/// The stroke alphabet the installed Gerber writer draws silk text with: `@tscircuit/alphabet`,
/// resolved from circuit-json-to-gerber's own package and read through its exports.
fn font(root: &Path) -> Result<Font> {
    const READ: &str = "const a = require('node:module').createRequire(require.resolve('circuit-json-to-gerber'))('@tscircuit/alphabet'); \
        process.stdout.write(JSON.stringify({ lineAlphabet: a.lineAlphabet, glyphAdvanceRatio: a.glyphAdvanceRatio, \
        glyphWidthRatio: a.glyphWidthRatio, letterSpacingRatio: a.letterSpacingRatio, spaceWidthRatio: a.spaceWidthRatio, \
        strokeWidthRatio: a.strokeWidthRatio }))";
    let out = Command::new("bun")
        .args(["-e", READ])
        .current_dir(root.join("hardware/pcb/pcba"))
        .output()
        .context("could not run bun to read the Gerber font")?;
    ensure!(
        out.status.success(),
        "could not read the Gerber font from circuit-json-to-gerber: {}",
        String::from_utf8_lossy(&out.stderr)
    );
    Ok(serde_json::from_slice(&out.stdout)?)
}
struct Ink<'a> {
    text: &'a SilkText,
    segments: Vec<Segment>,
    radius: f64,
    bounds: Bounds,
}
/// Lays out `text` as the writer's renderVectorText does: glyphs scaled by 0.7 of the size, each
/// advancing by its alphabet ratio of the full size, rotated about the text box's centre and then
/// mirrored for the bottom face.
fn strokes<'a>(text: &'a SilkText, font: &Font, mirror: Option<bool>) -> Result<Ink<'a>> {
    let size = text.font_size * 0.7;
    let spacing = text.font_size * font.letter_spacing_ratio;
    let advance = |c: char| {
        text.font_size
            * if c == ' ' {
                font.space_width_ratio
            } else {
                font.glyph_advance_ratio
                    .get(&c.to_string())
                    .copied()
                    .unwrap_or(font.glyph_width_ratio)
            }
    };
    let count = text.text.chars().count();
    let width = text.text.chars().map(advance).sum::<f64>()
        + count.saturating_sub(1) as f64 * spacing;
    let (mut x, mut y) = (text.anchor_position.x, text.anchor_position.y);
    match text.anchor_alignment.as_deref().unwrap_or("center") {
        "top_left" => {}
        "top_center" => x -= width / 2.0,
        "top_right" => x -= width,
        "center_right" => y -= size / 2.0,
        "center_left" => {
            x -= width;
            y -= size / 2.0;
        }
        "bottom_left" => y -= size,
        "bottom_center" => {
            x -= width / 2.0;
            y -= size;
        }
        "bottom_right" => {
            x -= width;
            y -= size;
        }
        _ => {
            x -= width / 2.0;
            y -= size / 2.0;
        }
    }
    let (cx, cy) = (x + width / 2.0, y + size / 2.0);
    let mirror = mirror.unwrap_or_else(|| {
        text.is_mirrored
            .unwrap_or(text.layer.as_deref() == Some("bottom"))
    });
    let rotation = text.ccw_rotation.unwrap_or(0.0) * if mirror { -1.0 } else { 1.0 };
    let (sin, cos) = rotation.to_radians().sin_cos();
    let transform = |px: f64, py: f64| {
        let (dx, dy) = (px - cx, py - cy);
        let rx = cx + dx * cos - dy * sin;
        Point {
            x: if mirror { 2.0 * cx - rx } else { rx },
            y: cy + dx * sin + dy * cos,
        }
    };
    let mut segments = vec![];
    for c in text.text.chars() {
        for line in font.line_alphabet.get(&c.to_string()).into_iter().flatten() {
            segments.push((
                transform(x + line.x1 * size, y + line.y1 * size),
                transform(x + line.x2 * size, y + line.y2 * size),
            ));
        }
        x += advance(c) + spacing;
    }
    let radius = text.font_size * font.stroke_width_ratio / 2.0;
    let bounds = geometry::bounds(&segments, radius, text.anchor_position);
    Ok(Ink {
        text,
        segments,
        radius,
        bounds,
    })
}
fn pin_names(circuit: &Circuit) -> BTreeMap<String, String> {
    let names = circuit
        .elements
        .iter()
        .filter_map(|e| {
            if let Element::SourceComponent(c) = e {
                Some((c.source_component_id.as_str(), c.name.as_str()))
            } else {
                None
            }
        })
        .collect::<BTreeMap<_, _>>();
    let ports = circuit
        .elements
        .iter()
        .filter_map(|e| {
            if let Element::SourcePort(p) = e {
                Some((p.source_port_id.as_str(), p))
            } else {
                None
            }
        })
        .collect::<BTreeMap<_, _>>();
    circuit
        .elements
        .iter()
        .filter_map(|e| {
            if let Element::Port(p) = e {
                let source = ports.get(p.source_port_id.as_str())?;
                Some((
                    p.pcb_port_id.clone(),
                    format!(
                        "{}.{}",
                        names
                            .get(source.source_component_id.as_str())
                            .copied()
                            .unwrap_or("?"),
                        source.name
                    ),
                ))
            } else {
                None
            }
        })
        .collect()
}
pub fn run(root: &Path, args: &[String]) -> Result<()> {
    ensure!(args.len() <= 1, "silk-audit [CIRCUIT.json]");
    let path = args
        .first()
        .map(std::path::PathBuf::from)
        .unwrap_or_else(|| root.join("hardware/pcb/pcba/out/pcba.circuit.json"));
    let circuit = Circuit::load(&path)?;
    let font = font(root)?;
    let names = pin_names(&circuit);
    let components = circuit.names();
    let mut top = vec![];
    let mut bottom = vec![];
    let mut front = vec![];
    let mut back = vec![];
    let mut paths = vec![];
    for e in &circuit.elements {
        match e {
            Element::SilkText(text) => {
                front.push(strokes(text, &font, None)?);
                back.push(strokes(text, &font, Some(true))?);
            }
            Element::SilkPath(path) => {
                let radius = path.stroke_width.unwrap_or(0.1) / 2.0;
                let segments = path
                    .route
                    .windows(2)
                    .map(|p| (p[0], p[1]))
                    .collect::<Vec<_>>();
                let bounds = geometry::bounds(&segments, radius, Point::default());
                let name = path
                    .pcb_component_id
                    .as_ref()
                    .map(|id| components.get(id).unwrap_or(id).clone())
                    .unwrap_or_default();
                paths.push((segments, radius, bounds, name));
            }
            Element::SmtPad(p) | Element::PlatedHole(p) | Element::Via(p) => {
                let via = matches!(e, Element::Via(_));
                let shape = if via {
                    Shape::Circle(p.point(), p.outer_diameter.unwrap_or(0.0) / 2.0)
                } else {
                    Shape::pad(p, matches!(e, Element::PlatedHole(_)))
                };
                let bounds = shape.bounds();
                let label = if via {
                    format!("via@({:.1},{:.1})", p.x, p.y)
                } else {
                    names
                        .get(&p.pcb_port_id)
                        .cloned()
                        .unwrap_or_else(|| "?".into())
                };
                let layers = if !p.layers.is_empty() {
                    p.layers.clone()
                } else if via {
                    vec!["top".into(), "bottom".into()]
                } else {
                    vec![p.layer.clone().unwrap_or_else(|| "top".into())]
                };
                if layers.iter().any(|v| v == "top") {
                    top.push((shape.clone(), bounds, label.clone()));
                }
                if layers.iter().any(|v| v == "bottom") {
                    bottom.push((shape, bounds, label));
                }
            }
            _ => {}
        }
    }
    let mut copper = BTreeMap::<(String, String), (&SilkText, BTreeMap<String, f64>)>::new();
    for (models, pads, side) in [(&front, &top, "top"), (&back, &bottom, "bottom")] {
        for model in models {
            for (shape, bounds, label) in pads {
                if geometry::far(model.bounds, *bounds, 0.05) {
                    continue;
                }
                let penetration = model
                    .segments
                    .iter()
                    .map(|(a, b)| shape.penetration(*a, *b, model.radius))
                    .fold(f64::NEG_INFINITY, f64::max);
                if penetration > 0.0 {
                    let hits = &mut copper
                        .entry((side.to_owned(), model.text.pcb_silkscreen_text_id.clone()))
                        .or_insert((model.text, BTreeMap::new()))
                        .1;
                    hits.entry(label.clone())
                        .and_modify(|v| *v = v.max(penetration))
                        .or_insert(penetration);
                }
            }
        }
    }
    let mut path_hits = BTreeMap::<String, (&SilkText, BTreeMap<String, f64>)>::new();
    for text in &front {
        for (segments, radius, bounds, owner) in &paths {
            if geometry::far(text.bounds, *bounds, 0.05) {
                continue;
            }
            let gap = text
                .segments
                .iter()
                .flat_map(|(a, b)| {
                    segments.iter().map(move |(c, d)| {
                        geometry::segment_distance(*a, *b, *c, *d).0 - text.radius - radius
                    })
                })
                .fold(f64::INFINITY, f64::min);
            if gap < 0.0 {
                let hits = &mut path_hits
                    .entry(text.text.pcb_silkscreen_text_id.clone())
                    .or_insert((text.text, BTreeMap::new()))
                    .1;
                hits.entry(owner.clone())
                    .and_modify(|v| *v = v.min(gap))
                    .or_insert(gap);
            }
        }
    }
    let mut text_hits = vec![];
    for (i, a) in front.iter().enumerate() {
        for b in &front[i + 1..] {
            if geometry::far(a.bounds, b.bounds, 0.05) {
                continue;
            }
            let gap = a
                .segments
                .iter()
                .flat_map(|(p, q)| {
                    b.segments.iter().map(move |(r, s)| {
                        geometry::segment_distance(*p, *q, *r, *s).0 - a.radius - b.radius
                    })
                })
                .fold(f64::INFINITY, f64::min);
            if gap < 0.0 {
                text_hits.push((a.text, b.text, gap));
            }
        }
    }
    let description = |t: &SilkText| {
        format!(
            "{:?} @({:.2},{:.2}) rot{}",
            t.text,
            t.anchor_position.x,
            t.anchor_position.y,
            t.ccw_rotation.unwrap_or(0.0)
        )
    };
    println!("SILK-ON-BARE-COPPER — {} labels", copper.len());
    for ((side, _), (text, hits)) in &copper {
        println!(
            "  [{side}] {} -> {}",
            description(text),
            hits.iter()
                .map(|(name, v)| format!("{name} (ink {v:.3}mm onto copper)"))
                .collect::<Vec<_>>()
                .join(", ")
        );
    }
    println!("\nSILK-ON-SILK-PATH — {} labels", path_hits.len());
    for (_, (text, hits)) in &path_hits {
        println!(
            "  {} -> {}",
            description(text),
            hits.iter()
                .map(|(name, v)| format!("{name} fence (ovl {:.3}mm)", -v))
                .collect::<Vec<_>>()
                .join(", ")
        );
    }
    println!("\nSILK-ON-SILK-TEXT — {} pairs", text_hits.len());
    for (a, b, gap) in text_hits {
        println!(
            "  {} <-> {} (ovl {:.3}mm)",
            description(a),
            description(b),
            -gap
        );
    }
    ensure!(
        copper.is_empty(),
        "{} labels print on bare copper",
        copper.len()
    );
    println!("\nOK: no silk on bare copper.");
    Ok(())
}
