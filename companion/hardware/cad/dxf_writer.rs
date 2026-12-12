//! Minimal standard ASCII DXF writer (mm units, R12/R2000 ENTITIES) for SendCutSend laser profiles,
//! with automatic round-trip verification via `hsm_kernel::dxf::outline`.

use anyhow::{Context, Result};
use hsm_kernel::{Loop, Profile, Seg};
use std::f64::consts::PI;
use std::fmt::Write as _;
use std::path::Path;

/// Render a 2D `Profile` (outer loop + holes) to a clean ASCII DXF string (LINE, ARC, CIRCLE),
/// and verify round-trip parsing via `hsm_kernel::dxf::outline`.
pub fn profile_to_dxf(profile: &Profile) -> Result<String> {
    let mut s = String::with_capacity(16 * 1024);
    s.push_str("0\nSECTION\n2\nHEADER\n9\n$ACADVER\n1\nAC1015\n9\n$INSUNITS\n70\n4\n0\nENDSEC\n");
    s.push_str("0\nSECTION\n2\nENTITIES\n");

    let emit_loop = |s: &mut String, lp: &Loop, layer: &str| {
        for seg in &lp.segs {
            match *seg {
                Seg::Line { a, b } => {
                    let _ = write!(
                        s,
                        "0\nLINE\n8\n{layer}\n10\n{:.6}\n20\n{:.6}\n30\n0.0\n11\n{:.6}\n21\n{:.6}\n31\n0.0\n",
                        a.x, a.y, b.x, b.y
                    );
                }
                Seg::Circle { c, r } => {
                    let _ = write!(
                        s,
                        "0\nCIRCLE\n8\n{layer}\n10\n{:.6}\n20\n{:.6}\n30\n0.0\n40\n{:.6}\n",
                        c.x, c.y, r
                    );
                }
                Seg::Arc { a, b, c, ccw } => {
                    let r = (a - c).norm();
                    let (p0, p1) = if ccw { (a, b) } else { (b, a) };
                    let mut a0 = (p0.y - c.y).atan2(p0.x - c.x) * 180.0 / PI;
                    let mut a1 = (p1.y - c.y).atan2(p1.x - c.x) * 180.0 / PI;
                    if a0 < 0.0 {
                        a0 += 360.0;
                    }
                    if a1 < 0.0 {
                        a1 += 360.0;
                    }
                    let _ = write!(
                        s,
                        "0\nARC\n8\n{layer}\n10\n{:.6}\n20\n{:.6}\n30\n0.0\n40\n{:.6}\n50\n{:.6}\n51\n{:.6}\n",
                        c.x, c.y, r, a0, a1
                    );
                }
                _ => {
                    // Fallback linear chord for splines (not used on laser sheet parts)
                    let a = seg.start();
                    let b = seg.end();
                    let _ = write!(
                        s,
                        "0\nLINE\n8\n{layer}\n10\n{:.6}\n20\n{:.6}\n30\n0.0\n11\n{:.6}\n21\n{:.6}\n31\n0.0\n",
                        a.x, a.y, b.x, b.y
                    );
                }
            }
        }
    };

    emit_loop(&mut s, &profile.outer, "OUTER");
    for hole in &profile.holes {
        emit_loop(&mut s, hole, "CUTOUT");
    }

    s.push_str("0\nENDSEC\n0\nEOF\n");

    // Round-trip verify with hsm_kernel::dxf::outline (ensures 1e-6 mm closure!)
    let parsed = hsm_kernel::dxf::outline(&s).context("DXF round-trip verification failed")?;
    anyhow::ensure!(
        parsed.holes.len() == profile.holes.len(),
        "DXF round-trip hole count mismatch: got {}, expected {}",
        parsed.holes.len(),
        profile.holes.len()
    );
    Ok(s)
}

pub fn write_dxf(path: impl AsRef<Path>, profile: &Profile) -> Result<()> {
    let text = profile_to_dxf(profile)?;
    std::fs::write(path.as_ref(), text)
        .with_context(|| format!("writing {}", path.as_ref().display()))
}
