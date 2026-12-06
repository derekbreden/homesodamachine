//! Optional narration recording calls Gemini and the installed alignment application on demand.
use super::{clock, explainer, sound};
use crate::{Args, json, output, root, run, write};
use anyhow::{Context, Result, ensure};
use serde_json::{Value, json};
use sha2::{Digest, Sha256};
use std::{env, fs, os::unix::fs::PermissionsExt, path::{Path, PathBuf}, process::Command};

fn base64(data: &str) -> Result<Vec<u8>> {
    let mut out = Vec::new();
    let mut accumulator = 0_u32;
    let mut bits = 0;
    for b in data.bytes().filter(|b| !b.is_ascii_whitespace()) {
        if b == b'=' {
            break;
        }
        let value = match b {
            b'A'..=b'Z' => b - b'A',
            b'a'..=b'z' => b - b'a' + 26,
            b'0'..=b'9' => b - b'0' + 52,
            b'+' => 62,
            b'/' => 63,
            _ => anyhow::bail!("invalid audio encoding"),
        };
        accumulator = (accumulator << 6) | value as u32;
        bits += 6;
        if bits >= 8 {
            bits -= 8;
            out.push((accumulator >> bits) as u8);
        }
    }
    Ok(out)
}
/// The harness `lockbox` keychain store supplies a key that neither the environment nor `--key-file` provides.
fn lockbox(name: &str) -> Result<String> {
    let home = env::var_os("HOME").context("user home")?;
    let found = output(
        Command::new(PathBuf::from(home).join(".local/bin/lockbox")).args(["get", name]),
    )?;
    Ok(String::from_utf8(found.stdout)?)
}
fn resolve_key(env_vars: &[&str], key_file: Option<PathBuf>, lockbox_name: &str) -> Result<String> {
    let mut key = env_vars
        .iter()
        .find_map(|name| env::var(name).ok())
        .map(Ok)
        .unwrap_or_else(|| match key_file {
            Some(file) => {
                fs::read_to_string(&file).with_context(|| format!("read {}", file.display()))
            }
            None => lockbox(lockbox_name),
        })?
        .trim()
        .to_owned();
    if key.starts_with("export ") || env_vars.iter().any(|v| key.starts_with(&format!("{v}="))) {
        key = key
            .split_once('=')
            .context("credential assignment")?
            .1
            .trim()
            .trim_matches(['\'', '"'])
            .into();
    }
    ensure!(!key.is_empty(), "configured local narration credential");
    Ok(key)
}
fn record_elevenlabs(config: &Value, key: &str, source: &Path, out: &Path, film: &str) -> Result<()> {
    let model = config["model"].as_str().unwrap_or("eleven_v4");
    let voice_id = config["voice_id"]
        .as_str()
        .unwrap_or("1L0ubPimgT4w6tFx3EmH");
    let voice_name = config["voice"]
        .as_str()
        .unwrap_or("Roger - Calm, Clear and Neutral");
    let output_format = config["output_format"]
        .as_str()
        .unwrap_or("mp3_44100_192");
    let segments: Vec<String> = if let Some(arr) = config["segments"].as_array() {
        arr.iter()
            .map(|v| Ok(v.as_str().context("narration segment string")?.to_owned()))
            .collect::<Result<Vec<_>>>()?
    } else {
        let spoken = config["directed_text"]
            .as_str()
            .or_else(|| config["text"].as_str())
            .context("narration script text")?;
        vec![spoken.to_owned()]
    };
    ensure!(!segments.is_empty(), "at least one narration segment");

    let scratch = crate::video::Scratch::new("film-narration-el", false)?;
    let header = scratch.0.join("headers");
    write(
        &header,
        format!("Content-Type: application/json\nAccept: audio/mpeg\nxi-api-key: {key}\n"),
    )?;
    fs::set_permissions(&header, fs::Permissions::from_mode(0o600))?;

    let url = format!(
        "https://api.elevenlabs.io/v1/text-to-speech/{voice_id}?output_format={output_format}"
    );
    let mut wav_parts: Vec<PathBuf> = Vec::new();
    for (idx, seg_text) in segments.iter().enumerate() {
        let mut body = json!({
            "text": seg_text,
            "model_id": model,
        });
        if let Some(vs) = config.get("voice_settings") {
            body["voice_settings"] = vs.clone();
        }
        let req_path = scratch.0.join(format!("req-{idx}.json"));
        let mp3_path = scratch.0.join(format!("seg-{idx}.mp3"));
        let wav_path = scratch.0.join(format!("seg-{idx}.wav"));
        write(&req_path, serde_json::to_vec(&body)?)?;
        let resp = output(
            Command::new("curl")
                .args([
                    "--silent",
                    "--show-error",
                    "--fail-with-body",
                    "--max-time",
                    "300",
                    "--header",
                ])
                .arg(format!("@{}", header.display()))
                .arg("--data-binary")
                .arg(format!("@{}", req_path.display()))
                .arg(&url),
        )?;
        ensure!(resp.stdout.len() > 1024, "ElevenLabs returned empty audio");
        write(&mp3_path, &resp.stdout)?;
        // Decode 192 kbps 44.1 kHz MP3 cleanly to 48 kHz mono 24-bit WAV (or 16-bit for studio).
        let codec = if film == "studio" { "pcm_s16le" } else { "pcm_s24le" };
        run(Command::new("ffmpeg")
            .args(["-v", "error", "-y", "-i"])
            .arg(&mp3_path)
            .args(["-ar", "48000", "-ac", "1", "-c:a", codec])
            .arg(&wav_path))?;
        wav_parts.push(wav_path);
    }

    if wav_parts.len() == 1 {
        fs::copy(&wav_parts[0], source)?;
    } else {
        // Concatenate segments with a clean 0.35s breath pause between acts.
        let mut combined: Vec<f64> = Vec::new();
        let pause_len = (0.35 * 48000_f64).round() as usize;
        for (idx, part) in wav_parts.iter().enumerate() {
            let mut seg = sound::read_mono(part, 48000)?;
            sound::taper(&mut seg, 0.004, 0.012, 48000);
            if idx > 0 {
                combined.resize(combined.len() + pause_len, 0.0);
            }
            combined.extend_from_slice(&seg);
        }
        sound::wav_mono(source, &combined, 48000)?;
    }

    let generated = output(Command::new("date").args(["-u", "+%Y-%m-%dT%H:%M:%SZ"]))?;
    write(
        out.join("provenance.json"),
        serde_json::to_vec_pretty(&json!({
            "service": "ElevenLabs",
            "model": model,
            "voice": voice_name,
            "voice_id": voice_id,
            "output_format": output_format,
            "segments": segments.len(),
            "generated_at": String::from_utf8(generated.stdout)?.trim(),
            "script_sha256": format!("{:x}", Sha256::digest(config["text"].as_str().unwrap())),
            "source_sha256": sound::hash(source)?,
        }))?,
    )?;
    if film != "studio" {
        run(Command::new("ffmpeg")
            .args(["-v", "error", "-y", "-i"])
            .arg(source)
            .args(["-ar", "48000", "-ac", "1", "-c:a", "pcm_s24le"])
            .arg(out.join("narration.wav")))?;
    }
    Ok(())
}
pub fn main(mut args: Args) -> Result<()> {
    let film = args.take(&["--film"]).unwrap_or_else(|| "explainer".into());
    let here = if film == "studio" {
        clock::here()
    } else {
        explainer::here()
    };
    let config_path = args
        .take(&["--config"])
        .map(PathBuf::from)
        .unwrap_or_else(|| here.join("narration.json"));
    let mut config = json(config_path)?;
    if let Some(voice) = args.take(&["--voice"]) {
        config["voice"] = json!(voice);
    }
    let output_dir = args.take(&["--output-dir"]);
    let default_output = output_dir.is_none();
    let out = output_dir
        .map(PathBuf::from)
        .unwrap_or_else(|| here.join("audio"));
    fs::create_dir_all(&out)?;
    let align_only = args.flag("--align-only");
    let no_align = args.flag("--no-align");
    let local_whisper = args.flag("--local")
        || env::var("HARNESS_WHISPER_BACKEND")
            .or_else(|_| env::var("HSM_WHISPER_BACKEND"))
            .is_ok_and(|v| v.eq_ignore_ascii_case("local"));
    let explicit_model = args.take(&["--whisper-model"]);
    let source = args
        .take(&["--output"])
        .map(PathBuf::from)
        .unwrap_or_else(|| {
            out.join(if film == "studio" {
                "narration.wav"
            } else {
                "narration-source.wav"
            })
        });
    if !align_only {
        let key_file = args.take(&["--key-file"]).map(PathBuf::from);
        let service = config["service"].as_str().unwrap_or("gemini");
        if service.eq_ignore_ascii_case("elevenlabs") {
            let key = resolve_key(&["ELEVENLABS_API_KEY"], key_file, "elevenlabs")?;
            record_elevenlabs(&config, &key, &source, &out, &film)?;
        } else {
            let key = resolve_key(&["GEMINI_API_KEY", "GOOGLE_API_KEY"], key_file, "gemini")?;
            let scratch = crate::video::Scratch::new("film-narration", false)?;
            let header = scratch.0.join("headers");
            write(
                &header,
                format!("Content-Type: application/json\nx-goog-api-key: {key}\n"),
            )?;
            fs::set_permissions(&header, fs::Permissions::from_mode(0o600))?;
            let request = scratch.0.join("request.json");
            write(
                &request,
                serde_json::to_vec(
                    &json!({"model":config["model"],"input":[{"type":"user_input","content":[{"type":"text","text":config["text"],"annotations":[{"type":"speech_metadata","style":config["style"]}]}]}],"response_format":{"type":"audio","mime_type":"audio/wav","sample_rate":24000},"generation_config":{"speech_config":[{"voice":config["voice"]}]}}),
                )?,
            )?;
            let response = output(
                Command::new("curl")
                    .args([
                        "--silent",
                        "--show-error",
                        "--fail-with-body",
                        "--max-time",
                        "600",
                        "--header",
                    ])
                    .arg(format!("@{}", header.display()))
                    .arg("--data-binary")
                    .arg(format!("@{}", request.display()))
                    .arg("https://generativelanguage.googleapis.com/v1beta/interactions"),
            )?;
            let result: Value = serde_json::from_slice(&response.stdout)?;
            let blocks: Vec<_> = result["steps"]
                .as_array()
                .context("narration response steps")?
                .iter()
                .filter(|s| s["type"] == "model_output")
                .flat_map(|s| s["content"].as_array().into_iter().flatten())
                .filter(|b| b["type"] == "audio")
                .collect();
            let block = blocks.last().context("service audio output")?;
            let recording = base64(block["data"].as_str().context("encoded service audio")?)?;
            ensure!(
                recording.starts_with(b"RIFF"),
                "service returns requested WAV audio"
            );
            write(&source, &recording)?;
            let generated = output(Command::new("date").args(["-u", "+%Y-%m-%dT%H:%M:%SZ"]))?;
            write(
                out.join("provenance.json"),
                serde_json::to_vec_pretty(
                    &json!({"service":"Google Gemini Interactions API","model":config["model"],"voice":config["voice"],"generated_at":String::from_utf8(generated.stdout)?.trim(),"script_sha256":format!("{:x}",Sha256::digest(config["text"].as_str().unwrap())),"source_sha256":sound::hash(&source)?}),
                )?,
            )?;
            if film != "studio" {
                run(Command::new("ffmpeg")
                    .args(["-v", "error", "-y", "-i"])
                    .arg(&source)
                    .args(["-ar", "48000", "-ac", "1", "-c:a", "pcm_s24le"])
                    .arg(out.join("narration.wav")))?;
            }
        }
    }
    if !no_align {
        let alignment_out = if film == "studio" && default_output {
            here.clone()
        } else {
            out.clone()
        };
        fs::create_dir_all(&alignment_out)?;
        let modal_whisper = (!local_whisper)
            .then(|| env::var_os("HOME").map(|h| PathBuf::from(h).join(".local/bin/modal-whisper")))
            .flatten()
            .filter(|p| p.is_file());
        let (whisper_bin, model) = if let Some(bin) = modal_whisper {
            (bin, explicit_model.unwrap_or_else(|| "turbo".into()))
        } else {
            let mlx_whisper = env::var_os("HOME")
                .map(PathBuf::from)
                .and_then(|home| {
                    [
                        home.join(".local/bin/mlx_whisper"),
                        home.join(".local/share/harness/video-venv/bin/mlx_whisper"),
                    ]
                    .into_iter()
                    .find(|p| p.is_file())
                })
                .or_else(|| {
                    let legacy = root().join("tools/video-venv/bin/mlx_whisper");
                    legacy.is_file().then_some(legacy)
                })
                .unwrap_or_else(|| PathBuf::from("mlx_whisper"));
            (
                mlx_whisper,
                explicit_model.unwrap_or_else(|| "mlx-community/whisper-base.en-mlx".into()),
            )
        };
        run(
            Command::new(&whisper_bin)
                .arg(&source)
                .args([
                    "--model",
                    &model,
                    "--language",
                    "en",
                    "--word-timestamps",
                    "True",
                    "--condition-on-previous-text",
                    "False",
                    "--verbose",
                    "False",
                    "--temperature",
                    "0",
                    "--output-format",
                    "json",
                    "--output-name",
                    "transcription",
                    "--output-dir",
                ])
                .arg(&alignment_out),
        )?;
        let transcription = json(alignment_out.join("transcription.json"))?;
        let words:Vec<Value>=transcription["segments"].as_array().context("aligned segments")?.iter().flat_map(|s|s["words"].as_array().into_iter().flatten()).filter(|w|w["word"].as_str().is_some_and(|w|!w.trim().is_empty())).map(|w|json!({"word":w["word"].as_str().unwrap().trim(),"start":w["start"],"end":w["end"],"probability":w["probability"]})).collect();
        write(
            alignment_out.join("narration-words.json"),
            serde_json::to_vec_pretty(&words)?,
        )?;
        if let Some(phrases) = config["caption_phrases"].as_array() {
            let aligned: Vec<sound::Aligned> = serde_json::from_value(json!(words))?;
            let expected: Vec<_> = config["text"]
                .as_str()
                .unwrap()
                .split_whitespace()
                .map(str::to_owned)
                .collect();
            let mapping = explainer::match_words(&expected, &aligned)?;
            let mut cursor = 0;
            let mut captions = Vec::new();
            for phrase in phrases {
                let text = phrase.as_str().context("caption phrase")?;
                let count = text.split_whitespace().count();
                let (first, _) = mapping[cursor];
                let (_, last) = mapping[cursor + count - 1];
                captions.push(sound::Caption {
                    start: aligned[first].start,
                    spoken_end: aligned[last].end,
                    end: aligned[last].end + 0.18,
                    text: text.into(),
                });
                cursor += count;
            }
            for i in 0..captions.len().saturating_sub(1) {
                captions[i].end = captions[i]
                    .spoken_end
                    .max(captions[i].end.min(captions[i + 1].start - 0.035));
            }
            write(
                alignment_out.join("captions.json"),
                serde_json::to_vec_pretty(&captions)?,
            )?;
            sound::captions(&alignment_out, &captions)?;
        }
    }
    println!("{}", source.display());
    Ok(())
}
