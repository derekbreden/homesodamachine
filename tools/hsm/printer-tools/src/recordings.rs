//! Archive compact elapsed-time chamber footage without changing the printer's native recordings.
use crate::{
    config, digest,
    ftp::Ftp,
    gc::{self, Remote},
    icloud::{self, Evictor, LiveEvictor},
    mqtt, Args,
};
use anyhow::{bail, Context, Result};
use serde_json::{json, Value};
use std::{
    fs::{self, File},
    io::Write,
    path::{Path, PathBuf},
    process::Command,
    time::{Duration, SystemTime, UNIX_EPOCH},
};

const SAMPLE_FPS: u32 = 1;
const PLAYBACK_FPS: u32 = 30;
const MAX_WIDTH: u32 = 1280;
const MIN_AGE_SECONDS: i64 = 60;
const DEFAULT_EVICT_TIMEOUT_SECONDS: f64 = 30.0;

struct Scratch(PathBuf);
impl Drop for Scratch {
    fn drop(&mut self) {
        let _ = fs::remove_dir_all(&self.0);
    }
}

fn write_json(path: &Path, value: &Value) -> Result<()> {
    let temporary = path.with_extension("json.part");
    let mut file = File::create(&temporary)?;
    file.write_all(&serde_json::to_vec_pretty(value)?)?;
    file.write_all(b"\n")?;
    file.sync_all()?;
    fs::rename(temporary, path)?;
    gc::sync_directory(path.parent().context("Receipt has no parent")?)?;
    Ok(())
}

fn probe(path: &Path, count: bool) -> Result<Value> {
    let mut command = Command::new("ffprobe");
    command.args(["-v", "error", "-select_streams", "v:0"]);
    if count {
        command.arg("-count_frames");
    }
    let output = command
        .args([
            "-show_entries",
            "stream=width,height,r_frame_rate,avg_frame_rate,nb_read_frames:format=duration",
            "-of",
            "json",
        ])
        .arg(path)
        .output()
        .context("Start ffprobe")?;
    if !output.status.success() {
        bail!(
            "Cannot inspect recording {}: {}",
            path.display(),
            String::from_utf8_lossy(&output.stderr)
        )
    }
    Ok(serde_json::from_slice(&output.stdout)?)
}

fn duration(probe: &Value) -> Result<f64> {
    let seconds = probe["format"]["duration"]
        .as_str()
        .context("Recording has no duration")?
        .parse::<f64>()?;
    if !seconds.is_finite() || seconds <= 0. {
        bail!("Recording duration must be finite and positive")
    }
    Ok(seconds)
}

fn playback_name(clip: &gc::Clip) -> Result<String> {
    let stem = Path::new(&clip.name)
        .file_stem()
        .and_then(|s| s.to_str())
        .context("Recording has no filename")?;
    Ok(format!("{stem}-{}x.mp4", PLAYBACK_FPS / SAMPLE_FPS))
}

fn saved(clip: &gc::Clip, destination: &Path, receipt: &Path) -> Result<bool> {
    if !receipt.exists() || !icloud::resident_or_cloud_placeholder(destination) {
        return Ok(false);
    }
    let previous: Value = serde_json::from_slice(&fs::read(receipt)?)?;
    Ok(previous["source"]["bytes"] == clip.size
        && previous["source"]["modified_unix"].as_i64() == clip.mtime
        && previous["sample_fps"] == SAMPLE_FPS
        && previous["playback_fps"] == PLAYBACK_FPS)
}

/// Skip per-file FTPS HEAD requests when a single LIST entry already matches a saved local receipt's exact byte size.
fn saved_from_listing(clip: &gc::Clip, destination: &Path, receipt: &Path) -> Result<bool> {
    if clip.size == 0 || !receipt.exists() || !icloud::resident_or_cloud_placeholder(destination) {
        return Ok(false);
    }
    let previous: Value = serde_json::from_slice(&fs::read(receipt)?)?;
    let mtime_matches = clip
        .mtime
        .is_none_or(|mtime| previous["source"]["modified_unix"].as_i64() == Some(mtime));
    Ok(previous["source"]["bytes"] == clip.size
        && mtime_matches
        && previous["sample_fps"] == SAMPLE_FPS
        && previous["playback_fps"] == PLAYBACK_FPS)
}

#[derive(Debug, Default, PartialEq, Eq)]
struct EvictionSweep {
    evicted: usize,
    pending: usize,
}

fn printer_label(printer: &config::Printer) -> &str {
    if printer.name == "H2C" {
        "Mark1"
    } else {
        &printer.name
    }
}

fn receipt_marked_evicted(receipt_path: &Path) -> bool {
    fs::read(receipt_path)
        .ok()
        .and_then(|bytes| serde_json::from_slice::<Value>(&bytes).ok())
        .and_then(|value| value["icloud_evicted"].as_bool())
        == Some(true)
}

fn mark_receipt_evicted(receipt_path: &Path) -> Result<()> {
    if !receipt_path.is_file() {
        return Ok(());
    }
    let mut receipt: Value = serde_json::from_slice(&fs::read(receipt_path)?)?;
    receipt["icloud_evicted"] = json!(true);
    receipt["evicted_at"] = json!(crate::now());
    write_json(receipt_path, &receipt)
}

/// Evict uploaded recordings in `output_dir` while leaving recently re-downloaded clips local for inspection.
fn sweep_evictions(
    output_dir: &Path,
    state_dir: &Path,
    evictor: &dyn Evictor,
    now: i64,
) -> Result<EvictionSweep> {
    let mut summary = EvictionSweep::default();
    if !output_dir.is_dir() {
        return Ok(summary);
    }
    for entry in fs::read_dir(output_dir)? {
        let entry = entry?;
        let path = entry.path();
        let Some(name) = path.file_name().and_then(|n| n.to_str()) else {
            continue;
        };
        if name.starts_with('.') {
            continue;
        }
        let Ok(meta) = fs::symlink_metadata(&path) else {
            continue;
        };
        if !meta.is_file() || icloud::is_dataless(&path) {
            continue;
        }
        if name.ends_with(".mp4") {
            let local_receipt = state_dir.join(format!("{name}.json"));
            if receipt_marked_evicted(&local_receipt)
                && icloud::timestamps(&path)
                    .is_some_and(|(_, ctime)| !icloud::past_re_evict_grace(ctime, now))
            {
                continue;
            }
            if evictor.try_evict_once(&path) {
                summary.evicted += 1;
                let cloud_receipt = output_dir.join(format!("{name}.json"));
                if cloud_receipt.is_file() {
                    evictor.try_evict_once(&cloud_receipt);
                }
                mark_receipt_evicted(&local_receipt)?;
            } else {
                summary.pending += 1;
            }
        } else if let Some(media_name) = name.strip_suffix(".json") {
            if media_name.ends_with(".mp4") && icloud::is_dataless(&output_dir.join(media_name)) {
                evictor.try_evict_once(&path);
            }
        }
    }
    Ok(summary)
}

fn encode(root: &Path, source: &Path, output: &Path) -> Result<(Value, u64)> {
    let source_probe = probe(source, false)?;
    let source_seconds = duration(&source_probe)?;
    let filter = format!(
        "fps={SAMPLE_FPS}:start_time=0:round=near:eof_action=pass,scale='min({MAX_WIDTH},iw)':-2,drawtext=fontfile=/System/Library/Fonts/Helvetica.ttc:text='Recording +%{{pts\\:hms}}':fontsize=22:fontcolor=white:box=1:boxcolor=black@0.6:boxborderw=6:x=12:y=h-th-12,settb=AVTB,setpts=N/({PLAYBACK_FPS}*TB)"
    );
    let result = Command::new(root.join("tools/run"))
        .args([
            "--",
            "ffmpeg",
            "-hide_banner",
            "-loglevel",
            "error",
            "-nostdin",
            "-n",
            "-threads",
            "2",
            "-i",
        ])
        .arg(source)
        .args([
            "-an",
            "-vf",
            &filter,
            "-c:v",
            "libx264",
            "-preset",
            "veryfast",
            "-crf",
            "23",
            "-threads",
            "2",
            "-pix_fmt",
            "yuv420p",
            "-r",
            &PLAYBACK_FPS.to_string(),
            "-fps_mode",
            "cfr",
            "-movflags",
            "+faststart",
        ])
        .arg(output)
        .output()
        .context("Start sampled camera playback encoder")?;
    if !result.status.success() {
        bail!(
            "Camera playback encoding failed: {}",
            String::from_utf8_lossy(&result.stderr)
        )
    }
    File::open(output)?.sync_all()?;
    let output_probe = probe(output, true)?;
    let frames = output_probe["streams"][0]["nb_read_frames"]
        .as_str()
        .context("Playback has no decoded frame count")?
        .parse::<u64>()?;
    if frames == 0
        || (frames as f64 - source_seconds * f64::from(SAMPLE_FPS)).abs() > 2.
        || (duration(&output_probe)? - frames as f64 / f64::from(PLAYBACK_FPS)).abs() > 0.05
    {
        bail!("Sampled playback does not cover the source recording")
    }
    Ok((
        json!({"duration_seconds":source_seconds,"video":source_probe["streams"][0]}),
        frames,
    ))
}

fn archive_printer(
    root: &Path,
    printer: &config::Printer,
    directory: &Path,
    state_dir: &Path,
    limit: usize,
    evict_local: bool,
    evict_timeout: Duration,
    evictor: &dyn Evictor,
    prior_sweep: EvictionSweep,
) -> Result<Value> {
    let label = printer_label(printer);
    let output_dir = directory.join(label);
    let state_dir = state_dir.join(label);
    fs::create_dir_all(&output_dir)?;
    fs::create_dir_all(&state_dir)?;
    let status = mqtt::Connection::open(printer, Duration::from_secs(12))?.status()?;
    let printing = matches!(
        status["gcode_state"].as_str(),
        Some("RUNNING" | "PREPARE" | "PAUSE")
    );
    let mut remote = Ftp::new(
        printer.host.clone(),
        990,
        "bblp".into(),
        printer.access_code.clone(),
        Duration::from_secs(30),
    )?;
    let listed = remote.list_fast("ipcam", "*.mp4")?;
    let now = SystemTime::now().duration_since(UNIX_EPOCH)?.as_secs() as i64;
    let mut archived = Vec::new();
    let mut unchanged = 0;
    let mut protected = 0;
    let mut evicted = prior_sweep.evicted;
    let mut pending_eviction = prior_sweep.pending;
    let mut clips = Vec::new();
    for mut clip in listed {
        if clip.name.to_ascii_lowercase().starts_with("temp") {
            protected += 1;
            continue;
        }
        let name = playback_name(&clip)?;
        let output = output_dir.join(&name);
        let local_receipt = state_dir.join(format!("{name}.json"));
        if saved_from_listing(&clip, &output, &local_receipt)? {
            unchanged += 1;
            continue;
        }
        if clip.mtime.is_none() {
            if let Ok((size, mtime)) = remote.metadata(&clip.path) {
                clip.size = size;
                clip.mtime = Some(mtime);
            } else {
                clip.mtime = Some(now);
            }
        }
        clips.push(clip);
    }
    clips.sort_by_key(|clip| clip.mtime);
    let active = printing
        .then(|| clips.last().map(|clip| clip.name.clone()))
        .flatten();
    for clip in clips {
        if clip.size == 0
            || clip.name.to_ascii_lowercase().starts_with("temp")
            || clip.mtime.is_none_or(|time| now - time < MIN_AGE_SECONDS)
            || active.as_ref() == Some(&clip.name)
        {
            protected += 1;
            continue;
        }
        let name = playback_name(&clip)?;
        let output = output_dir.join(&name);
        let receipt_name = format!("{name}.json");
        let local_receipt = state_dir.join(&receipt_name);
        if saved(&clip, &output, &local_receipt)? {
            unchanged += 1;
            continue;
        }
        if archived.len() >= limit {
            break;
        }
        let cloud_receipt = output_dir.join(&receipt_name);
        if saved(&clip, &output, &cloud_receipt)? {
            let mut adopted: Value = serde_json::from_slice(&fs::read(&cloud_receipt)?)?;
            if evict_local {
                let evicted_now = evictor.try_evict_once(&output);
                if evicted_now {
                    evictor.try_evict_once(&cloud_receipt);
                    adopted["icloud_evicted"] = json!(true);
                    adopted["evicted_at"] = json!(crate::now());
                    evicted += 1;
                } else {
                    adopted["icloud_evicted"] = json!(false);
                    pending_eviction += 1;
                }
            }
            write_json(&local_receipt, &adopted)?;
            unchanged += 1;
            continue;
        }
        if icloud::resident_or_cloud_placeholder(&output) {
            bail!(
                "Playback already exists without a matching receipt: {}",
                output.display()
            )
        }
        let run_id = SystemTime::now().duration_since(UNIX_EPOCH)?.as_nanos();
        let scratch = Scratch(
            root.join(".cache/runs")
                .join(format!("camera-archive-{label}-{run_id}")),
        );
        fs::create_dir_all(&scratch.0)?;
        let (raw, source_sha) = gc::archive(&mut remote, &clip, &scratch.0)?;
        let temporary = scratch.0.join("playback.mp4");
        let (source_info, frames) = encode(root, &raw, &temporary)?;
        let sha = digest(&temporary)?;
        let bytes = temporary.metadata()?.len();
        let receipt = json!({
            "purpose":"This receipt identifies the native camera segment and its sampled playback.",
            "printer":label,"archived_at":crate::now(),
            "source":{"filename":clip.name,"bytes":clip.size,"modified_unix":clip.mtime,"sha256":source_sha,"media":source_info},
            "sample_fps":SAMPLE_FPS,"playback_fps":PLAYBACK_FPS,"frames":frames,
            "playback":{"filename":name,"bytes":bytes,"sha256":sha},
            "printer_at_archive":{"state":status["gcode_state"],"job":status["subtask_name"],"layer":status["layer_num"]}
        });
        let incoming = output_dir.join(format!(".{name}.part"));
        fs::copy(&temporary, &incoming)?;
        File::open(&incoming)?.sync_all()?;
        if digest(&incoming)? != sha {
            bail!("Playback archive checksum mismatch")
        }
        write_json(&cloud_receipt, &receipt)?;
        fs::rename(incoming, &output)?;
        gc::sync_directory(&output_dir)?;
        let mut local_value = receipt;
        let evicted_now = if evict_local {
            local_value["icloud_evicted"] = json!(false);
            write_json(&local_receipt, &local_value)?;
            let ok = evictor.evict(&output, evict_timeout)?;
            if ok {
                evictor.try_evict_once(&cloud_receipt);
                local_value["icloud_evicted"] = json!(true);
                local_value["evicted_at"] = json!(crate::now());
                write_json(&local_receipt, &local_value)?;
                evicted += 1;
            } else {
                pending_eviction += 1;
            }
            ok
        } else {
            write_json(&local_receipt, &local_value)?;
            false
        };
        archived.push(json!({"path":output,"frames":frames,"bytes":bytes,"source_seconds":source_info["duration_seconds"],"icloud_evicted":evicted_now}));
    }
    Ok(
        json!({"printer":label,"archived":archived,"already_archived":unchanged,"active_or_recent":protected,"evicted":evicted,"pending_eviction":pending_eviction}),
    )
}

pub fn run(root: &Path, args: &mut Args) -> Result<()> {
    let directory = args
        .option("--archive-dir")
        .map(|path| crate::expand(&path));
    let limit = args.number("--limit", 8_usize)?;
    let evict_timeout_secs = args.number("--evict-timeout", DEFAULT_EVICT_TIMEOUT_SECONDS)?;
    let no_evict = args.flag("--no-evict");
    let name = if args.values.is_empty() {
        "all".to_owned()
    } else {
        args.positional("printer")?
    };
    args.finish()?;
    if !evict_timeout_secs.is_finite() || evict_timeout_secs < 0. {
        bail!("--evict-timeout must be nonnegative")
    }
    let evict_timeout = Duration::from_secs_f64(evict_timeout_secs);
    let home = crate::home()?;
    let directory = if let Some(directory) = directory {
        directory
    } else {
        let cloud = home.join("Library/Mobile Documents/com~apple~CloudDocs");
        if !cloud.is_dir() {
            bail!("iCloud Drive is unavailable; pass --archive-dir")
        }
        cloud.join("Bambu-recordings")
    };
    let evict_local = !no_evict && icloud::is_in_icloud_drive(&directory);
    let state_dir = home.join(".config/h2c-recordings");
    let _lock = gc::ArchiveLock::open(&state_dir)?;
    let printers = config::configured(&home)?;
    let selected: Vec<_> = if name == "all" {
        printers.values().collect()
    } else {
        vec![printers.get(&name).context("Unknown configured printer")?]
    };
    let evictor = LiveEvictor;
    let now = SystemTime::now().duration_since(UNIX_EPOCH)?.as_secs() as i64;
    let mut failed = false;
    for printer in selected {
        let label = printer_label(printer);
        let sweep = if evict_local {
            sweep_evictions(&directory.join(label), &state_dir.join(label), &evictor, now)?
        } else {
            EvictionSweep::default()
        };
        match archive_printer(
            root,
            printer,
            &directory,
            &state_dir,
            limit,
            evict_local,
            evict_timeout,
            &evictor,
            sweep,
        ) {
            Ok(result) => println!("{}", serde_json::to_string_pretty(&result)?),
            Err(error) => {
                eprintln!("{}: {error:#}", printer.name);
                failed = true;
            }
        }
    }
    if failed {
        bail!("Some camera recordings could not be archived; native files remain on the printers")
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn archived_cloud_placeholders_do_not_need_video_downloads() {
        let root = std::env::temp_dir().join(format!("hsm-camera-receipt-{}", std::process::id()));
        fs::create_dir_all(&root).unwrap();
        let clip = gc::Clip {
            name: "record.mp4".into(),
            path: "/ipcam/record.mp4".into(),
            size: 120,
            mtime: Some(60),
        };
        let output = root.join(playback_name(&clip).unwrap());
        let receipt = root.join("receipt.json");
        write_json(&receipt, &json!({"source":{"bytes":120,"modified_unix":60},"sample_fps":SAMPLE_FPS,"playback_fps":PLAYBACK_FPS})).unwrap();
        assert!(!saved(&clip, &output, &receipt).unwrap());
        fs::write(
            root.join(format!(
                ".{}.icloud",
                output.file_name().unwrap().to_string_lossy()
            )),
            b"placeholder",
        )
        .unwrap();
        assert!(saved(&clip, &output, &receipt).unwrap());
        let mut changed = clip.clone();
        changed.size += 1;
        assert!(!saved(&changed, &output, &receipt).unwrap());
        let list_clip = gc::Clip {
            mtime: None,
            ..clip.clone()
        };
        assert!(saved_from_listing(&list_clip, &output, &receipt).unwrap());
        let zero_size = gc::Clip {
            size: 0,
            mtime: None,
            ..clip.clone()
        };
        assert!(!saved_from_listing(&zero_size, &output, &receipt).unwrap());
        let wrong_size = gc::Clip {
            size: 121,
            mtime: None,
            ..clip
        };
        assert!(!saved_from_listing(&wrong_size, &output, &receipt).unwrap());
        fs::remove_dir_all(root).unwrap();
    }

    struct FakeEvictor {
        deny: std::collections::BTreeSet<String>,
    }

    impl Evictor for FakeEvictor {
        fn evict(&self, path: &Path, _timeout: Duration) -> Result<bool> {
            Ok(self.try_evict_once(path))
        }

        fn try_evict_once(&self, path: &Path) -> bool {
            if icloud::is_dataless(path) {
                return true;
            }
            let Some(name) = path.file_name().and_then(|n| n.to_str()) else {
                return false;
            };
            if self.deny.contains(name) {
                return false;
            }
            let placeholder = icloud::placeholder_path(path).unwrap();
            fs::rename(path, placeholder).is_ok()
        }
    }

    #[test]
    fn sweep_evicts_pending_recordings_updates_receipts_and_respects_rehydration_grace() {
        let root = std::env::temp_dir().join(format!(
            "hsm-camera-sweep-{}-{}",
            std::process::id(),
            SystemTime::now()
                .duration_since(UNIX_EPOCH)
                .unwrap()
                .as_nanos()
        ));
        let output_dir = root.join("cloud/Mark1");
        let state_dir = root.join("state/Mark1");
        fs::create_dir_all(&output_dir).unwrap();
        fs::create_dir_all(&state_dir).unwrap();

        // 1. Legacy/pending recording (no icloud_evicted yet): evicts immediately + updates receipt + evicts sidecar
        let pending_mp4 = output_dir.join("seg1-30x.mp4");
        let pending_cloud = output_dir.join("seg1-30x.mp4.json");
        let pending_local = state_dir.join("seg1-30x.mp4.json");
        fs::write(&pending_mp4, b"mp4").unwrap();
        fs::write(&pending_cloud, b"{}").unwrap();
        write_json(&pending_local, &json!({"printer": "Mark1"})).unwrap();

        // 2. Uploading recording (evictor denies): counts as pending and stays resident
        let uploading_mp4 = output_dir.join("seg2-30x.mp4");
        let uploading_local = state_dir.join("seg2-30x.mp4.json");
        fs::write(&uploading_mp4, b"mp4").unwrap();
        write_json(&uploading_local, &json!({"icloud_evicted": false})).unwrap();

        // 3. Previously evicted recording re-downloaded just now: stays local within 24h grace
        let rehydrated_mp4 = output_dir.join("seg3-30x.mp4");
        let rehydrated_local = state_dir.join("seg3-30x.mp4.json");
        fs::write(&rehydrated_mp4, b"mp4").unwrap();
        write_json(&rehydrated_local, &json!({"icloud_evicted": true})).unwrap();

        // 4. Orphan resident .mp4.json whose .mp4 is already offloaded: evicts sidecar
        let orphan_mp4 = output_dir.join("seg4-30x.mp4");
        let orphan_cloud = output_dir.join("seg4-30x.mp4.json");
        fs::write(icloud::placeholder_path(&orphan_mp4).unwrap(), b"ph").unwrap();
        fs::write(&orphan_cloud, b"{}").unwrap();

        // 5. Hidden temp file ignored
        let hidden = output_dir.join(".seg5-30x.mp4.part");
        fs::write(&hidden, b"part").unwrap();

        let evictor = FakeEvictor {
            deny: ["seg2-30x.mp4".to_owned()].into_iter().collect(),
        };
        let now = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .unwrap()
            .as_secs() as i64;
        let summary = sweep_evictions(&output_dir, &state_dir, &evictor, now).unwrap();
        assert_eq!(
            summary,
            EvictionSweep {
                evicted: 1,
                pending: 1
            }
        );
        assert!(icloud::is_dataless(&pending_mp4));
        assert!(icloud::is_dataless(&pending_cloud));
        assert!(receipt_marked_evicted(&pending_local));
        assert!(!icloud::is_dataless(&uploading_mp4));
        assert!(!receipt_marked_evicted(&uploading_local));
        assert!(!icloud::is_dataless(&rehydrated_mp4));
        assert!(icloud::is_dataless(&orphan_cloud));
        assert!(hidden.exists());

        // Past the 24h grace window, the re-downloaded recording re-evicts cleanly
        let future = now + icloud::RE_EVICT_GRACE_SECONDS + 10;
        let summary2 = sweep_evictions(&output_dir, &state_dir, &evictor, future).unwrap();
        assert_eq!(
            summary2,
            EvictionSweep {
                evicted: 1,
                pending: 1
            }
        );
        assert!(icloud::is_dataless(&rehydrated_mp4));

        fs::remove_dir_all(root).unwrap();
    }
}
