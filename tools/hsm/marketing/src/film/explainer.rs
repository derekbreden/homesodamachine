//! The explainer's native sound edit preserves recorded words and follows the saved picture clock.
use super::{
    sound,
    sound::{Aligned, Caption},
};
use crate::{Args, json, root, run, write};
use anyhow::{Context, Result, ensure};
use serde_json::json;
use std::{fs, path::PathBuf, process::Command};

pub fn here() -> PathBuf {
    root().join("marketing/video/how-carbonation-works")
}
fn normalize(text: &str) -> String {
    text.to_lowercase()
        .replace('₂', "2")
        .chars()
        .filter(char::is_ascii_alphanumeric)
        .collect()
}
pub fn match_words(expected: &[String], heard: &[Aligned]) -> Result<Vec<(usize, usize)>> {
    let a: Vec<_> = expected.iter().map(|w| normalize(w)).collect();
    let b: Vec<_> = heard.iter().map(|w| normalize(&w.word)).collect();
    let width = b.len() + 1;
    let mut table = vec![0_u32; (a.len() + 1) * width];
    for i in (0..a.len()).rev() {
        for j in (0..b.len()).rev() {
            table[i * width + j] = if a[i] == b[j] {
                1 + table[(i + 1) * width + j + 1]
            } else {
                table[(i + 1) * width + j].max(table[i * width + j + 1])
            };
        }
    }
    let mut result = vec![None; a.len()];
    let (mut i, mut j) = (0, 0);
    while i < a.len() && j < b.len() {
        if a[i] == b[j] {
            result[i] = Some((j, j));
            i += 1;
            j += 1;
        } else if table[(i + 1) * width + j] >= table[i * width + j + 1] {
            i += 1;
        } else {
            j += 1;
        }
    }
    let mut start = 0;
    while start < result.len() {
        if result[start].is_some() {
            start += 1;
            continue;
        }
        let mut end = start + 1;
        while end < result.len() && result[end].is_none() {
            end += 1;
        }
        let lo = if start == 0 {
            0
        } else {
            result[start - 1].unwrap().1 + 1
        };
        let hi = if end == result.len() {
            heard.len()
        } else {
            result[end].unwrap().0
        };
        ensure!(
            hi > lo,
            "script word has no recognition match: {}",
            expected[start..end].join(" ")
        );
        for k in start..end {
            let a = lo + (k - start) * (hi - lo) / (end - start);
            let b = lo + (((k - start + 1) * (hi - lo) / (end - start)).max(1)) - 1;
            result[k] = Some((a, b.min(hi - 1)));
        }
        start = end;
    }
    result
        .into_iter()
        .map(|p| p.context("script alignment"))
        .collect()
}
fn round(v: f64, places: i32) -> f64 {
    let scale = 10_f64.powi(places);
    (v * scale).round() / scale
}
fn caption_lines(text: &str) -> String {
    let custom = [
        (
            "At its center is a stainless steel carbonator:",
            "At its center is a\nstainless steel carbonator:",
        ),
        (
            "Carbon dioxide enters through a port at the bottom.",
            "Carbon dioxide enters\nthrough a port at the bottom.",
        ),
        (
            "As the pressures balance, gas admission stops.",
            "As the pressures balance,\ngas admission stops.",
        ),
        (
            "As the level rises, a magnetic float follows it.",
            "As the level rises,\na magnetic float follows it.",
        ),
        (
            "At the high-level signal, the refill pump stops.",
            "At the high-level signal,\nthe refill pump stops.",
        ),
        (
            "through the coil and the stainless steel wall.",
            "through the coil\nand the stainless steel wall.",
        ),
        (
            "The refrigeration loop carries that heat away.",
            "The refrigeration loop\ncarries that heat away.",
        ),
        (
            "Cold water can hold more dissolved carbon dioxide.",
            "Cold water can hold\nmore dissolved carbon dioxide.",
        ),
        (
            "ready for a separate stream of flavor at the faucet.",
            "ready for a separate stream\nof flavor at the faucet.",
        ),
    ];
    if let Some((_, lines)) = custom.iter().find(|(source, _)| *source == text) {
        return (*lines).into();
    }
    if text.len() <= 42 {
        return text.into();
    }
    let words: Vec<_> = text.split_whitespace().collect();
    let choice = (2..words.len().saturating_sub(1))
        .filter_map(|i| {
            let a = words[..i].join(" ");
            let b = words[i..].join(" ");
            (a.len().max(b.len()) <= 44).then_some((a.len().abs_diff(b.len()), a, b))
        })
        .min_by_key(|c| c.0);
    choice.map_or_else(|| text.into(), |(_, a, b)| format!("{a}\n{b}"))
}
pub fn edit(mut args: Args) -> Result<()> {
    let out = args
        .take(&["--out"])
        .map(PathBuf::from)
        .unwrap_or_else(|| here().join("audio"));
    fs::create_dir_all(&out)?;
    let audio = here().join("audio");
    let raw_captions = json(audio.join("captions.json"))?;
    let captions = raw_captions.as_array().context("source captions")?;
    let words: Vec<Aligned> = serde_json::from_value(json(audio.join("narration-words.json"))?)?;
    let config = json(here().join("narration.json"))?;
    let story = json(here().join("story.json"))?;
    let source = audio.join("narration-source.wav");
    let rate = sound::sample_rate(&source)?;
    let samples = sound::read_mono(&source, rate)?;
    let fps = story["format"]["fps"].as_f64().unwrap();
    let target_dur = story["target_duration_seconds"]
        .as_f64()
        .unwrap_or(102.033333);
    let total_frames = (target_dur * fps).round() as usize;
    let duration = total_frames as f64 / fps;
    let total_samples = (duration * rate as f64).round() as usize;

    // Resolve each scene's caption range & target window from story.json.
    let story_scenes = story["scenes"].as_array().context("story scenes")?;
    let mut scene_defs: Vec<(String, usize, usize, f64, f64)> = Vec::new();
    for scene in story_scenes {
        let id = scene["id"].as_str().context("scene id")?.to_owned();
        let first = captions
            .iter()
            .position(|c| c["text"].as_str() == scene["narration_start"].as_str())
            .with_context(|| format!("scene {id} opening caption"))?;
        let last = captions
            .iter()
            .position(|c| c["text"].as_str() == scene["narration_end"].as_str())
            .with_context(|| format!("scene {id} closing caption"))?;
        let t0 = scene["target_start"].as_f64().context("target_start")?;
        let t1 = scene["target_end"].as_f64().context("target_end")?;
        scene_defs.push((id, first, last, t0, t1));
    }

    // Find safe RMS-silence cut points between scenes (never clipping a trailing syllable).
    let find_cut = |end_s: f64, next_s: f64| -> usize {
        let win = ((rate as f64 * 0.012).round() as usize).max(1);
        let step = ((rate as f64 * 0.003).round() as usize).max(1);
        let loc_lo = ((end_s - 0.15).max(0.) * rate as f64).round() as usize;
        let loc_hi = (((next_s + 0.05) * rate as f64).round() as usize).min(samples.len());
        let loc_peak = samples[loc_lo.min(samples.len())..loc_hi]
            .iter()
            .fold(1e-9_f64, |acc, &v| acc.max(v.abs()));
        let quiet_thresh = loc_peak * 10_f64.powf(-34. / 20.);
        let mut p = (end_s * rate as f64).round().max(0.) as usize;
        let lim = (((next_s - 0.025) * rate as f64).round().max(0.) as usize)
            .min(samples.len().saturating_sub(win));
        while p < lim {
            let rms = (samples[p..p + win].iter().map(|v| v * v).sum::<f64>() / win as f64).sqrt();
            if rms < quiet_thresh {
                break;
            }
            p += step;
        }
        let search_lo = p.min(lim);
        let search_hi = lim;
        if search_lo + win >= search_hi {
            return search_lo.min(samples.len());
        }
        (search_lo..search_hi)
            .step_by(step)
            .min_by(|&a, &b| {
                let e = |x: usize| {
                    samples[x..(x + win).min(samples.len())]
                        .iter()
                        .map(|v| v * v)
                        .sum::<f64>()
                };
                e(a).total_cmp(&e(b))
            })
            .unwrap_or(search_lo)
            + win / 2
    };

    let mut cut_bounds: Vec<usize> = Vec::with_capacity(scene_defs.len() + 1);
    let first_start = captions[scene_defs[0].1]["start"].as_f64().unwrap();
    cut_bounds.push(((first_start - 0.22).max(0.) * rate as f64).round() as usize);
    for i in 0..scene_defs.len() - 1 {
        let end_s = captions[scene_defs[i].2]["spoken_end"].as_f64().unwrap();
        let next_s = captions[scene_defs[i + 1].1]["start"].as_f64().unwrap();
        cut_bounds.push(find_cut(end_s, next_s));
    }
    let last_end = captions[scene_defs.last().unwrap().2]["spoken_end"].as_f64().unwrap();
    cut_bounds.push((((last_end + 0.55) * rate as f64).round() as usize).min(samples.len()));

    // Place every scene's untouched natural audio strictly inside its story.json [target_start, target_end].
    let mut edited = vec![0_f64; total_samples];
    let mut scene_shifts: Vec<(usize, usize, f64)> = Vec::new(); // (first_cap, last_cap, offset_sec)
    let mut inserts: Vec<serde_json::Value> = Vec::new();
    let mut scenes = Vec::new();
    let mut prev_end_sec = 0_f64;

    for (idx, (id, first_c, last_c, t0, t1)) in scene_defs.iter().enumerate() {
        let c0 = cut_bounds[idx];
        let c1 = cut_bounds[idx + 1].max(c0);
        let mut seg = samples[c0..c1].to_vec();
        // Trim only silent padding below -52 dB at edges, preserving 45ms lead-in and 120ms tail!
        let peak = seg.iter().fold(1e-9_f64, |acc, &v| acc.max(v.abs()));
        let th_s = peak * 10_f64.powf(-50. / 20.);
        let th_e = peak * 10_f64.powf(-56. / 20.);
        let first_nz = seg.iter().position(|v| v.abs() > th_s).unwrap_or(0);
        let last_nz = seg
            .iter()
            .rposition(|v| v.abs() > th_e)
            .unwrap_or(seg.len().saturating_sub(1));
        let trim_s = first_nz.saturating_sub((0.045 * rate as f64).round() as usize);
        let trim_e = (last_nz + (0.120 * rate as f64).round() as usize).min(seg.len());
        let src_start = (c0 + trim_s) as f64 / rate as f64;
        seg = seg[trim_s..trim_e].to_vec();
        sound::taper(&mut seg, 0.012, 0.028, rate);

        let seg_dur = seg.len() as f64 / rate as f64;
        let first_word_src = captions[*first_c]["start"].as_f64().unwrap();
        let word_offset = (first_word_src - src_start).max(0.);
        let win_dur = *t1 - *t0;
        // Center naturally inside the scene window (around +1.05s from scene start, matching scene.js cadence).
        let ideal_word_start = (*t0 + ((win_dur - seg_dur).max(0.5) * 0.48).clamp(0.45, 1.35))
            .min(*t1 - 0.35 - (seg_dur - word_offset).max(0.1));
        let mut clip_start = (ideal_word_start - word_offset).max(*t0 + 0.18);
        if clip_start + seg_dur > *t1 - 0.12 {
            clip_start = (*t1 - 0.12 - seg_dur).max(*t0 + 0.10);
        }
        if idx > 0 && clip_start < prev_end_sec + 0.08 {
            clip_start = prev_end_sec + 0.08;
        }
        let dst_idx = (clip_start * rate as f64).round() as usize;
        let copy_len = seg.len().min(edited.len().saturating_sub(dst_idx));
        for k in 0..copy_len {
            edited[dst_idx + k] += seg[k];
        }
        let shift_sec = clip_start - src_start;
        scene_shifts.push((*first_c, *last_c, shift_sec));
        let placed_end = (dst_idx + copy_len) as f64 / rate as f64;
        prev_end_sec = placed_end;
        let voice_start = round(first_word_src + shift_sec, 3);
        let voice_end = round(captions[*last_c]["spoken_end"].as_f64().unwrap() + shift_sec, 3);
        inserts.push(json!({
            "scene": id,
            "source_start": round(src_start, 4),
            "source_end": round(src_start + seg_dur, 4),
            "edited_start": round(clip_start, 4),
            "edited_end": round(placed_end, 4),
            "purpose": "scene-locked natural placement"
        }));
        scenes.push(json!({
            "id": id,
            "caption_range": [first_c, last_c],
            "voice_start": voice_start,
            "voice_end": voice_end,
            "start": *t0,
            "end": if idx + 1 == scene_defs.len() { duration } else { *t1 }
        }));
    }

    let mut edited_captions = Vec::new();
    let mut caps = Vec::new();
    for (ci, c) in captions.iter().enumerate() {
        let (_, _, shift_sec) = scene_shifts
            .iter()
            .find(|(a, b, _)| ci >= *a && ci <= *b)
            .copied()
            .unwrap_or((0, 0, 0.));
        let start = round(c["start"].as_f64().unwrap() + shift_sec, 3);
        let end = round(c["spoken_end"].as_f64().unwrap() + shift_sec, 3);
        caps.push(Caption {
            start,
            spoken_end: end,
            end: round((end + 0.45).max(start + 1.8), 3),
            text: c["text"].as_str().unwrap().into(),
        });
    }
    for i in 0..caps.len() - 1 {
        caps[i].end = caps[i].end.min(round(caps[i + 1].start - 0.04, 3));
    }
    for cap in &caps {
        edited_captions.push(json!({"text":cap.text,"start":cap.start,"spoken_end":cap.spoken_end,"end":cap.end,"lines":caption_lines(&cap.text).lines().collect::<Vec<_>>()}));
    }
    let expected: Vec<_> = config["text"]
        .as_str()
        .context("script")?
        .split_whitespace()
        .map(str::to_owned)
        .collect();
    let mapping = match_words(&expected, &words)?;
    // Map each word using the shift of the caption covering it.
    let word_shift = |t: f64| -> f64 {
        for (ci, c) in captions.iter().enumerate() {
            if t <= c["spoken_end"].as_f64().unwrap() + 0.12 {
                if let Some((_, _, sh)) = scene_shifts.iter().find(|(a, b, _)| ci >= *a && ci <= *b)
                {
                    return *sh;
                }
            }
        }
        scene_shifts.last().map_or(0., |x| x.2)
    };
    let canonical: Vec<_> = expected
        .iter()
        .zip(mapping)
        .map(|(word, (lo, hi))| {
            let sh = word_shift(words[lo].start);
            json!({"word":word,"start":round(words[lo].start + sh, 3),"end":round(words[hi].end + sh, 3)})
        })
        .collect();
    let added = round(duration - (samples.len() as f64 / rate as f64), 3);
    let raw = out.join("voice-edit-source.wav");
    sound::wav_mono(&raw, &edited, rate)?;
    let final_path = out.join("voice-master.wav");
    run(Command::new("ffmpeg")
        .args(["-v", "error", "-y", "-i"])
        .arg(&raw)
        .args([
            "-af",
            "highpass=f=68:poles=2,equalizer=f=165:t=q:w=0.9:g=1.0,equalizer=f=340:t=q:w=1.4:g=-1.2,equalizer=f=5200:t=q:w=1.0:g=0.9,equalizer=f=7300:t=q:w=2.4:g=-1.5,loudnorm=I=-17:TP=-2:LRA=8",
            "-ar",
            "48000",
            "-ac",
            "1",
            "-c:a",
            "pcm_s24le",
        ])
        .arg(&final_path))?;
    let _ = fs::remove_file(raw);
    write(
        out.join("edit-plan.json"),
        serde_json::to_vec_pretty(
            &json!({"source":"narration-source.wav","master":"voice-master.wav","source_sha256":sound::hash(&source)?,"master_sha256":sound::hash(&final_path)?,"source_duration":samples.len() as f64/rate as f64,"duration":duration,"added_seconds":added,"speed_change":false,"insertions":inserts}),
        )?,
    )?;
    for (name, value) in [
        ("captions-edited.json", json!(edited_captions)),
        ("narration-edited-words.json", json!(canonical)),
        (
            "timing.json",
            json!({"duration":duration,"fps":fps,"frames":(duration*fps).round(),"scenes":scenes}),
        ),
    ] {
        write(out.join(name), serde_json::to_vec_pretty(&value)?)?;
    }
    sound::captions(&out, &caps)?;
    println!("{}", final_path.display());
    Ok(())
}
