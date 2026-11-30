//! Monolithic 100%-solid Bambu TPU 90A drop-in floor basin liner for the enclosure front bay
//! (`HSM-0590`): flat underside at `Z = -4.20` (seats on `enclosure-front-bottom`'s flat recessed
//! pocket floor), compound-slope watertight watershed top surface draining to the central-aisle
//! sump (`Z = -3.18`, `1.02 mm` / 5 solid TPU layers), four raised post-sealing collars around
//! the Ø12 mm compressor posts, and integral support-free C-rails capturing the leak-stick PCBA.
//!
//!     enclosure-floor-liner [--box <declared Box>] [<output directory>]
use anyhow::{Context, Result, bail};
use hsm_enclosure_numbers::spec::Box;
use hsm_enclosure_quadrants::liner;
use hsm_enclosure_solid::plan::Graph;
use hsm_kernel::part::write_part;
use hsm_kernel::Body;
use std::path::PathBuf;

const NAME: &str = "enclosure-floor-liner";
const BOX_PATH: &str = "hardware/manifold-layout/enclosure-box.json";
const DEFAULT_OUT: &str = "hardware/printed-parts/enclosure/floor-liner";

/// Black Bambu TPU 90A catalog color (matching `display-gasket`).
const TPU_BLACK: [f64; 3] = [0.01960664801299572, 0.01960664801299572, 0.01960664801299572];

fn main() -> Result<()> {
    let usage = "usage: enclosure-floor-liner [--box <declared Box>] [<output directory>]";
    let (mut box_path, mut out) = (PathBuf::from(BOX_PATH), None);
    let mut args = std::env::args_os().skip(1);
    while let Some(arg) = args.next() {
        match arg.to_str() {
            Some("--box") => box_path = args.next().context(usage)?.into(),
            _ if out.is_none() => out = Some(PathBuf::from(arg)),
            _ => bail!("{usage}"),
        }
    }
    let out = out.unwrap_or_else(|| PathBuf::from(DEFAULT_OUT));
    std::fs::create_dir_all(&out)?;
    hsm_kernel::reads::begin();
    let bytes = std::fs::read(&box_path).with_context(|| format!("reading {}", box_path.display()))?;
    hsm_kernel::reads::read(&box_path, &bytes);
    let b = Box::from_document(serde_json::from_slice(&bytes)?)
        .with_context(|| box_path.display().to_string())?;

    let mut g = Graph::new();
    let shape = liner::floor_liner(&mut g, &b);
    let [solid] = hsm_enclosure_solid::pieces::solids(&g, [shape], None)?;
    println!(
        "{}",
        write_part(&out, NAME, &[Body { name: NAME, color: Some(TPU_BLACK), solid: &solid }])?
    );
    Ok(())
}
