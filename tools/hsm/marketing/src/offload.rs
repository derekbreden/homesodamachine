//! Offload Canon EOS R50 V media over CCAPI to iCloud Drive, evict local copies, and optionally free camera storage after verification.
use crate::Args;
use anyhow::{Context, Result, anyhow, bail};
use serde::{Deserialize, Serialize};
use serde_json::{Value, json};
use sha2::{Digest, Sha256};
use std::{
    collections::BTreeSet,
    env,
    fs::{self, File, OpenOptions},
    io::{Read, Seek, SeekFrom, Write},
    net::{Ipv4Addr, SocketAddr, SocketAddrV4, TcpStream},
    path::{Path, PathBuf},
    process::{Command, Stdio},
    sync::{Arc, Mutex},
    thread,
    time::{Duration, Instant, SystemTime, UNIX_EPOCH},
};

#[cfg(target_os = "macos")]
use std::os::macos::fs::MetadataExt as MacMetadataExt;
#[cfg(unix)]
use std::os::unix::fs::PermissionsExt;
#[cfg(target_os = "macos")]
use std::os::unix::fs::OpenOptionsExt;

const DEFAULT_PORT: u16 = 8080;
const DEFAULT_MIN_AGE_MINUTES: f64 = 2.0;
const DEFAULT_EVICT_TIMEOUT_SECS: u64 = 900;
const DEFAULT_API_TIMEOUT_SECS: u64 = 12;
const DEFAULT_STALL_TIMEOUT_SECS: u64 = 45;
const DEFAULT_STALL_MIN_BPS: u64 = 1024;
const EVICT_POLL_INTERVAL_SECS: u64 = 2;
const SUBNET_SCAN_TIMEOUT_MS: u64 = 350;
const SUBNET_SCAN_WORKERS: usize = 32;
const CHUNK_MIN_BYTES: u64 = 1024 * 1024;
const CHUNK_INITIAL_BYTES: u64 = 2 * 1024 * 1024;
const CHUNK_MAX_BYTES: u64 = 8 * 1024 * 1024;
const MAX_CONSECUTIVE_CHUNK_ERRORS: usize = 12;
const RETRY_BACKOFF_SECS: &[u64] = &[2, 4, 6, 10, 15, 20, 30];

#[cfg(target_os = "macos")]
const MAC_O_EVTONLY: i32 = 0x8000;
#[cfg(target_os = "macos")]
const MAC_O_DIRECTORY: i32 = 0x0010_0000;
#[cfg(target_os = "macos")]
const MAC_SF_DATALESS: u32 = 0x4000_0000;

#[derive(Clone, Debug, Deserialize, Serialize)]
pub struct CameraConfig {
    pub host: String,
    #[serde(default = "default_port")]
    pub port: u16,
    #[serde(default = "default_scheme")]
    pub scheme: String,
    #[serde(default)]
    pub mac: Option<String>,
    #[serde(default)]
    pub guid: Option<String>,
    #[serde(default)]
    pub username: Option<String>,
    #[serde(default)]
    pub password: Option<String>,
}

fn default_port() -> u16 {
    DEFAULT_PORT
}
fn default_scheme() -> String {
    "http".into()
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct RemoteItem {
    pub path: String,
    pub folder: String,
    pub filename: String,
    pub filesize: u64,
    pub last_modified: String,
    pub playtime: Option<u64>,
    pub protect: String,
    pub archive_flag: Option<String>,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct DeviceInfo {
    pub product_name: String,
    pub serial_number: String,
    pub guid: String,
    pub mac_address: String,
    pub firmware_version: String,
}

#[derive(Clone, Debug, Deserialize, Serialize)]
struct Receipt {
    purpose: String,
    camera: String,
    archived_at: String,
    source_path: String,
    folder: String,
    filename: String,
    date_folder: String,
    filesize: u64,
    last_modified: String,
    playtime: Option<u64>,
    sha256: String,
    #[serde(default)]
    media: Option<Value>,
    #[serde(default)]
    icloud_evicted: bool,
    #[serde(default)]
    evicted_at: Option<String>,
    #[serde(default)]
    deleted_from_camera: bool,
    #[serde(default)]
    deleted_at: Option<String>,
}

#[derive(Clone, Debug, Default)]
struct DownloadStats {
    resumed_from_bytes: u64,
    bytes_transferred: u64,
    elapsed_secs: f64,
    retries: usize,
}

#[derive(Clone, Debug, Deserialize, Serialize)]
struct PartMeta {
    source_path: String,
    filesize: u64,
    last_modified: String,
}

trait CameraApi {
    fn device_info(&self) -> Result<DeviceInfo>;
    fn camera_clock(&self) -> Result<Option<i64>>;
    fn list_items(&self) -> Result<Vec<RemoteItem>>;
    fn item_info(&self, path: &str) -> Result<RemoteItem>;
    fn download(&self, item: &RemoteItem, dest: &Path, resume_from: u64) -> Result<DownloadStats>;
    fn delete(&self, path: &str) -> Result<()>;
}

struct CcapiClient {
    base_url: String,
    username: Option<String>,
    password: Option<String>,
    api_timeout: u64,
}

impl CcapiClient {
    fn new(config: &CameraConfig, api_timeout: u64) -> Self {
        Self {
            base_url: format!("{}://{}:{}", config.scheme, config.host, config.port),
            username: config.username.clone(),
            password: config.password.clone(),
            api_timeout,
        }
    }

    fn auth_config(&self) -> Option<String> {
        let user = self.username.as_deref()?;
        let pass = self.password.as_deref().unwrap_or("");
        let esc = |s: &str| s.replace('\\', "\\\\").replace('"', "\\\"");
        Some(format!("user = \"{}:{}\"\n", esc(user), esc(pass)))
    }

    fn curl_json(&self, method: &str, path: &str) -> Result<Value> {
        let url = format!("{}{}", self.base_url, path);
        let mut cmd = Command::new("curl");
        cmd.args([
            "-sS",
            "--fail-with-body",
            "--connect-timeout",
            "4",
            "--max-time",
            &self.api_timeout.to_string(),
            "-X",
            method,
        ]);
        let auth = self.auth_config();
        if auth.is_some() {
            cmd.args(["--anyauth", "-K", "-"]);
            cmd.stdin(Stdio::piped());
        } else {
            cmd.stdin(Stdio::null());
        }
        cmd.arg(&url).stdout(Stdio::piped()).stderr(Stdio::piped());
        let mut child = cmd.spawn().context("start curl for CCAPI")?;
        if let Some(cfg) = auth {
            if let Some(mut stdin) = child.stdin.take() {
                stdin.write_all(cfg.as_bytes())?;
            }
        }
        let out = child.wait_with_output().context("wait for curl CCAPI")?;
        if !out.status.success() {
            let body = String::from_utf8_lossy(&out.stdout);
            let err = String::from_utf8_lossy(&out.stderr);
            bail!(
                "CCAPI {method} {path} failed: {} {}",
                err.trim(),
                body.trim()
            );
        }
        if out.stdout.is_empty() {
            return Ok(json!({}));
        }
        serde_json::from_slice(&out.stdout)
            .with_context(|| format!("parse CCAPI JSON from {path}"))
    }

    fn parse_item(path: &str, info: &Value) -> Result<RemoteItem> {
        let (folder, filename) = split_ccapi_path(path)?;
        let filesize = info["filesize"]
            .as_u64()
            .with_context(|| format!("missing filesize for {path}"))?;
        let last_modified = info["lastmodifieddate"]
            .as_str()
            .unwrap_or("")
            .to_owned();
        let playtime = info["playtime"].as_u64();
        let protect = info["protect"].as_str().unwrap_or("disable").to_owned();
        let archive_flag = info["archive"].as_str().map(str::to_owned);
        Ok(RemoteItem {
            path: path.to_owned(),
            folder,
            filename,
            filesize,
            last_modified,
            playtime,
            protect,
            archive_flag,
        })
    }

    /// Fetch one byte range `[start, end]` into `chunk_path`, returning `(http_code, bytes_written, stderr)`.
    fn fetch_range_chunk(
        &self,
        path: &str,
        start: u64,
        end: u64,
        chunk_path: &Path,
        header_path: &Path,
    ) -> Result<(u16, u64, String)> {
        let url = format!("{}{}", self.base_url, path);
        let range = format!("{start}-{end}");
        let mut cmd = Command::new("curl");
        cmd.args([
            "-sS",
            "--http1.1",
            "--tcp-nodelay",
            "--connect-timeout",
            "8",
            "--speed-time",
            &DEFAULT_STALL_TIMEOUT_SECS.to_string(),
            "--speed-limit",
            &DEFAULT_STALL_MIN_BPS.to_string(),
            "-r",
            &range,
            "-D",
        ]);
        cmd.arg(header_path);
        cmd.arg("-o").arg(chunk_path);
        let auth = self.auth_config();
        if auth.is_some() {
            cmd.args(["--anyauth", "-K", "-"]);
            cmd.stdin(Stdio::piped());
        } else {
            cmd.stdin(Stdio::null());
        }
        cmd.arg(&url).stdout(Stdio::null()).stderr(Stdio::piped());
        let mut child = cmd.spawn().context("start curl range download")?;
        if let Some(cfg) = auth {
            if let Some(mut stdin) = child.stdin.take() {
                stdin.write_all(cfg.as_bytes())?;
            }
        }
        let out = child.wait_with_output().context("wait for curl range download")?;
        let stderr = String::from_utf8_lossy(&out.stderr).trim().to_owned();
        let headers = fs::read_to_string(header_path).unwrap_or_default();
        let http_code = parse_last_http_status(&headers).unwrap_or(0);
        let got = fs::metadata(chunk_path).map(|m| m.len()).unwrap_or(0);
        Ok((http_code, got, stderr))
    }
}

impl CameraApi for CcapiClient {
    fn device_info(&self) -> Result<DeviceInfo> {
        let v = self.curl_json("GET", "/ccapi/ver100/deviceinformation")?;
        Ok(DeviceInfo {
            product_name: v["productname"].as_str().unwrap_or("Canon").to_owned(),
            serial_number: v["serialnumber"].as_str().unwrap_or("").to_owned(),
            guid: v["guid"].as_str().unwrap_or("").to_owned(),
            mac_address: v["macaddress"].as_str().unwrap_or("").to_owned(),
            firmware_version: v["firmwareversion"].as_str().unwrap_or("").to_owned(),
        })
    }

    fn camera_clock(&self) -> Result<Option<i64>> {
        let Ok(v) = self.curl_json("GET", "/ccapi/ver100/functions/datetime") else {
            return Ok(None);
        };
        Ok(v["datetime"].as_str().and_then(parse_rfc2822_local_seconds))
    }

    fn list_items(&self) -> Result<Vec<RemoteItem>> {
        let storage = self.curl_json("GET", "/ccapi/ver110/devicestatus/storage")?;
        let storage_paths: Vec<String> = storage["storagelist"]
            .as_array()
            .context("storage response missing storagelist")?
            .iter()
            .filter_map(|s| s["path"].as_str().map(str::to_owned))
            .collect();
        let mut items = Vec::new();
        for storage_path in storage_paths {
            let dirs = self.curl_json("GET", &storage_path)?;
            let dir_paths: Vec<String> = dirs["path"]
                .as_array()
                .map(|arr| {
                    arr.iter()
                        .filter_map(|p| p.as_str().map(str::to_owned))
                        .collect()
                })
                .unwrap_or_default();
            for dir_path in dir_paths {
                let pages = self
                    .curl_json("GET", &format!("{dir_path}?kind=number"))
                    .ok()
                    .and_then(|v| v["pagenumber"].as_u64())
                    .unwrap_or(1)
                    .max(1);
                let mut seen = BTreeSet::new();
                for page in 1..=pages {
                    let query = if pages == 1 {
                        dir_path.clone()
                    } else {
                        format!("{dir_path}?page={page}")
                    };
                    let listing = self.curl_json("GET", &query)?;
                    let Some(paths) = listing["path"].as_array() else {
                        continue;
                    };
                    for entry in paths.iter().filter_map(Value::as_str) {
                        if !seen.insert(entry.to_owned()) {
                            continue;
                        }
                        items.push(self.item_info(entry)?);
                    }
                }
            }
        }
        items.sort_by(|a, b| {
            let ta = parse_rfc2822_local_seconds(&a.last_modified).unwrap_or(0);
            let tb = parse_rfc2822_local_seconds(&b.last_modified).unwrap_or(0);
            ta.cmp(&tb).then_with(|| a.filename.cmp(&b.filename))
        });
        Ok(items)
    }

    fn item_info(&self, path: &str) -> Result<RemoteItem> {
        let info = self.curl_json("GET", &format!("{path}?kind=info"))?;
        Self::parse_item(path, &info)
    }

    fn download(&self, item: &RemoteItem, dest: &Path, resume_from: u64) -> Result<DownloadStats> {
        let total = item.filesize;
        let mut offset = resume_from.min(total);
        let mut chunk_size = CHUNK_INITIAL_BYTES;
        let mut consecutive_errors = 0usize;
        let mut retries = 0usize;
        let mut transferred = 0u64;
        let started = Instant::now();

        let parent = dest.parent().context("part file has no parent")?;
        let chunk_tmp = PartFile(parent.join(format!(".chunk.{}.tmp", std::process::id())));
        let header_tmp = PartFile(parent.join(format!(".hdr.{}.tmp", std::process::id())));

        let mut out_file = OpenOptions::new()
            .create(true)
            .write(true)
            .open(dest)
            .with_context(|| format!("open staging part {}", dest.display()))?;
        out_file.set_len(offset)?;
        out_file.seek(SeekFrom::End(0))?;

        if offset > 0 {
            eprintln!(
                "[offload] resuming {} from {} / {} ({:.1}%)",
                item.filename,
                human_bytes(offset),
                human_bytes(total),
                100.0 * offset as f64 / total.max(1) as f64
            );
        }

        while offset < total {
            let want = chunk_size.min(total - offset);
            let end = offset + want - 1;
            let _ = fs::remove_file(&chunk_tmp.0);
            let _ = fs::remove_file(&header_tmp.0);
            let chunk_start = Instant::now();
            let (http_code, got, stderr) =
                self.fetch_range_chunk(&item.path, offset, end, &chunk_tmp.0, &header_tmp.0)?;
            let dt = chunk_start.elapsed().as_secs_f64().max(0.001);

            if http_code == 206 && got > 0 && got <= want {
                let mut cf = File::open(&chunk_tmp.0)?;
                let copied = std::io::copy(&mut cf, &mut out_file)?;
                out_file.sync_data()?;
                offset += copied;
                transferred += copied;

                let bps = copied as f64 / dt;
                if copied == want {
                    consecutive_errors = 0;
                    if bps >= 500_000.0 {
                        chunk_size = CHUNK_MAX_BYTES;
                    } else if bps < 150_000.0 {
                        chunk_size = CHUNK_MIN_BYTES;
                    } else {
                        chunk_size = CHUNK_INITIAL_BYTES;
                    }
                    let overall_bps = transferred as f64 / started.elapsed().as_secs_f64().max(0.001);
                    eprintln!(
                        "[offload] {} {}/{} ({:.1}%) @ {}/s (avg {}/s)",
                        item.filename,
                        human_bytes(offset),
                        human_bytes(total),
                        100.0 * offset as f64 / total.max(1) as f64,
                        human_bytes(bps.round() as u64),
                        human_bytes(overall_bps.round() as u64),
                    );
                    continue;
                }
                // Partial 206 chunk salvaged cleanly before mid-stream drop; treat as retryable hiccup.
                retries += 1;
                consecutive_errors += 1;
                if consecutive_errors > MAX_CONSECUTIVE_CHUNK_ERRORS {
                    bail!(
                        "CCAPI download {} stalled at {}/{} after {} retries ({})",
                        item.path,
                        offset,
                        total,
                        retries,
                        stderr
                    );
                }
                let wait = RETRY_BACKOFF_SECS[(consecutive_errors - 1).min(RETRY_BACKOFF_SECS.len() - 1)];
                eprintln!(
                    "[offload] {} partial chunk salvaged (+{}, now {}/{}), retrying in {}s ({})",
                    item.filename,
                    human_bytes(copied),
                    human_bytes(offset),
                    human_bytes(total),
                    wait,
                    stderr
                );
                thread::sleep(Duration::from_secs(wait));
                continue;
            }

            if http_code == 200 && offset == 0 && got == total {
                // Server ignored Range and returned the complete file cleanly.
                let mut cf = File::open(&chunk_tmp.0)?;
                let copied = std::io::copy(&mut cf, &mut out_file)?;
                out_file.sync_data()?;
                transferred += copied;
                break;
            }

            retries += 1;
            consecutive_errors += 1;
            if consecutive_errors > MAX_CONSECUTIVE_CHUNK_ERRORS {
                bail!(
                    "CCAPI download {} failed at offset {}/{} after {} retries (HTTP {} {})",
                    item.path,
                    offset,
                    total,
                    retries,
                    http_code,
                    stderr
                );
            }
            let wait = RETRY_BACKOFF_SECS[(consecutive_errors - 1).min(RETRY_BACKOFF_SECS.len() - 1)];
            eprintln!(
                "[offload] {} HTTP {} at {}/{} (retry {}/{} in {}s): {}",
                item.filename,
                http_code,
                human_bytes(offset),
                human_bytes(total),
                consecutive_errors,
                MAX_CONSECUTIVE_CHUNK_ERRORS,
                wait,
                stderr
            );
            thread::sleep(Duration::from_secs(wait));
        }

        out_file.sync_all()?;
        Ok(DownloadStats {
            resumed_from_bytes: resume_from.min(total),
            bytes_transferred: transferred,
            elapsed_secs: started.elapsed().as_secs_f64(),
            retries,
        })
    }

    fn delete(&self, path: &str) -> Result<()> {
        let _ = self.curl_json("DELETE", path)?;
        Ok(())
    }
}

/// Exclusive process lock preventing overlapping CCAPI offload runs.
struct OffloadLock {
    _file: File,
}

impl OffloadLock {
    fn open(state_dir: &Path) -> Result<Self> {
        fs::create_dir_all(state_dir)?;
        let mut options = OpenOptions::new();
        options.write(true).create(true).truncate(false);
        #[cfg(target_os = "macos")]
        options.custom_flags(MAC_O_EVTONLY);
        let file = options.open(state_dir.join(".offload.lock"))?;
        file.try_lock()
            .map_err(|_| anyhow!("another canon offload is already running"))?;
        Ok(Self { _file: file })
    }
}

struct PartFile(PathBuf);
impl Drop for PartFile {
    fn drop(&mut self) {
        let _ = fs::remove_file(&self.0);
    }
}

/// Flush directory metadata without asking iCloud to materialize offloaded siblings.
fn sync_directory(directory: &Path) -> Result<()> {
    let mut options = OpenOptions::new();
    options.read(true);
    #[cfg(target_os = "macos")]
    options.custom_flags(MAC_O_EVTONLY | MAC_O_DIRECTORY);
    options.open(directory)?.sync_all()?;
    Ok(())
}

fn split_ccapi_path(path: &str) -> Result<(String, String)> {
    let parts: Vec<&str> = path.split('/').filter(|s| !s.is_empty()).collect();
    if parts.len() < 2 {
        bail!("unexpected CCAPI content path: {path}");
    }
    let filename = parts[parts.len() - 1];
    let folder = parts[parts.len() - 2];
    if filename.is_empty() || matches!(filename, "." | "..") || filename.contains('/') {
        bail!("unsafe filename in CCAPI path: {path}");
    }
    Ok((folder.to_owned(), filename.to_owned()))
}

fn month_number(name: &str) -> Option<u32> {
    match name {
        "Jan" => Some(1),
        "Feb" => Some(2),
        "Mar" => Some(3),
        "Apr" => Some(4),
        "May" => Some(5),
        "Jun" => Some(6),
        "Jul" => Some(7),
        "Aug" => Some(8),
        "Sep" => Some(9),
        "Oct" => Some(10),
        "Nov" => Some(11),
        "Dec" => Some(12),
        _ => None,
    }
}

fn days_from_civil(year: i64, month: u32, day: u32) -> i64 {
    let y = year - i64::from(month <= 2);
    let era = if y >= 0 { y } else { y - 399 } / 400;
    let yoe = (y - era * 400) as u64;
    let m = u64::from(month);
    let d = u64::from(day);
    let doy = (153 * (if m > 2 { m - 3 } else { m + 9 }) + 2) / 5 + d - 1;
    let doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    era * 146_097 + doe as i64 - 719_468
}

fn civil_from_days(days: i64) -> (i64, u32, u32) {
    let z = days + 719_468;
    let era = if z >= 0 { z } else { z - 146_096 } / 146_097;
    let doe = (z - era * 146_097) as u64;
    let yoe = (doe - doe / 1460 + doe / 36524 - doe / 146_096) / 365;
    let y = yoe as i64 + era * 400;
    let doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    let mp = (5 * doy + 2) / 153;
    let d = (doy - (153 * mp + 2) / 5 + 1) as u32;
    let m = (if mp < 10 { mp + 3 } else { mp - 9 }) as u32;
    (y + i64::from(m <= 2), m, d)
}

fn utc_now_iso() -> String {
    let secs = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .unwrap_or_default()
        .as_secs() as i64;
    let days = secs.div_euclid(86_400);
    let rem = secs.rem_euclid(86_400);
    let (y, m, d) = civil_from_days(days);
    format!(
        "{y:04}-{m:02}-{d:02}T{:02}:{:02}:{:02}+00:00",
        rem / 3600,
        (rem % 3600) / 60,
        rem % 60
    )
}

/// Parse CCAPI RFC-2822 timestamps (e.g. `Wed, 25 Nov 2026 21:12:32` or with `-0600`) in camera-local seconds.
fn parse_rfc2822_local_seconds(raw: &str) -> Option<i64> {
    let rest = raw.split_once(',').map_or(raw, |(_, tail)| tail).trim();
    let mut parts = rest.split_whitespace();
    let day: u32 = parts.next()?.parse().ok()?;
    let month = month_number(parts.next()?)?;
    let year: i64 = parts.next()?.parse().ok()?;
    let hms = parts.next()?;
    let mut t = hms.split(':');
    let hour: i64 = t.next()?.parse().ok()?;
    let min: i64 = t.next()?.parse().ok()?;
    let sec: i64 = t.next()?.parse().ok()?;
    if !(1..=31).contains(&day) || !(0..24).contains(&hour) || !(0..60).contains(&min) || !(0..=60).contains(&sec) {
        return None;
    }
    Some(days_from_civil(year, month, day) * 86_400 + hour * 3600 + min * 60 + sec)
}

fn date_folder_for(last_modified: &str) -> String {
    let Some(secs) = parse_rfc2822_local_seconds(last_modified) else {
        return "undated".into();
    };
    let (y, m, d) = civil_from_days(secs.div_euclid(86_400));
    format!("{y:04}-{m:02}-{d:02}")
}

fn normalize_mac(raw: &str) -> Option<String> {
    let parts: Vec<&str> = raw.trim().split(':').collect();
    if parts.len() != 6 {
        return None;
    }
    let mut out = Vec::with_capacity(6);
    for p in parts {
        let byte = u8::from_str_radix(p, 16).ok()?;
        out.push(format!("{byte:02x}"));
    }
    Some(out.join(":"))
}

fn find_ip_in_arp(arp_output: &str, target_mac: &str) -> Option<String> {
    let needle = normalize_mac(target_mac)?;
    for line in arp_output.lines() {
        let Some(open) = line.find('(') else { continue };
        let Some(close) = line[open + 1..].find(')') else { continue };
        let ip = &line[open + 1..open + 1 + close];
        let after = &line[open + 1 + close..];
        let Some(at) = after.find(" at ") else { continue };
        let mac_token = after[at + 4..].split_whitespace().next().unwrap_or("");
        if normalize_mac(mac_token).as_deref() == Some(needle.as_str()) {
            return Some(ip.to_owned());
        }
    }
    None
}

fn lookup_arp_ip(mac: &str) -> Option<String> {
    let out = Command::new("arp").arg("-a").output().ok()?;
    if !out.status.success() {
        return None;
    }
    find_ip_in_arp(&String::from_utf8_lossy(&out.stdout), mac)
}

fn parse_last_http_status(headers: &str) -> Option<u16> {
    headers
        .lines()
        .filter_map(|line| {
            let trimmed = line.trim();
            if trimmed.starts_with("HTTP/") {
                trimmed.split_whitespace().nth(1)?.parse::<u16>().ok()
            } else {
                None
            }
        })
        .last()
}

fn parse_sha256_sidecar(text: &str) -> Option<String> {
    let digest = text.split_whitespace().next()?;
    if digest.len() == 64 && digest.bytes().all(|b| b.is_ascii_hexdigit()) {
        Some(digest.to_ascii_lowercase())
    } else {
        None
    }
}

fn ipv4_slash24_prefix(ip: &str) -> Option<[u8; 3]> {
    let addr: Ipv4Addr = ip.trim().parse().ok()?;
    let [a, b, c, _] = addr.octets();
    Some([a, b, c])
}

/// Probe every host in `prefix.1..=254` on `port` in parallel and return IPs accepting TCP.
fn scan_subnet_port(prefix: [u8; 3], port: u16, skip_ip: Option<&str>) -> Vec<String> {
    let skip = skip_ip.and_then(|s| s.parse::<Ipv4Addr>().ok());
    let queue: Arc<Mutex<Vec<Ipv4Addr>>> = Arc::new(Mutex::new(
        (1u8..=254)
            .map(|d| Ipv4Addr::new(prefix[0], prefix[1], prefix[2], d))
            .filter(|ip| Some(*ip) != skip)
            .collect(),
    ));
    let hits: Arc<Mutex<Vec<String>>> = Arc::new(Mutex::new(Vec::new()));
    let timeout = Duration::from_millis(SUBNET_SCAN_TIMEOUT_MS);
    let mut handles = Vec::with_capacity(SUBNET_SCAN_WORKERS);
    for _ in 0..SUBNET_SCAN_WORKERS {
        let q = Arc::clone(&queue);
        let h = Arc::clone(&hits);
        handles.push(thread::spawn(move || loop {
            let next = { q.lock().unwrap().pop() };
            let Some(ip) = next else { break };
            let addr = SocketAddr::V4(SocketAddrV4::new(ip, port));
            if TcpStream::connect_timeout(&addr, timeout).is_ok() {
                h.lock().unwrap().push(ip.to_string());
            }
        }));
    }
    for handle in handles {
        let _ = handle.join();
    }
    let mut found = hits.lock().unwrap().clone();
    found.sort();
    found
}

fn ping_host(host: &str, packet_size: usize, count: usize) -> Value {
    let out = Command::new("ping")
        .args([
            "-c",
            &count.to_string(),
            "-i",
            "0.15",
            "-s",
            &packet_size.to_string(),
            host,
        ])
        .output();
    let Ok(out) = out else {
        return json!({ "error": "failed to launch ping" });
    };
    let text = String::from_utf8_lossy(&out.stdout);
    let mut loss_pct: Option<f64> = None;
    let mut rtt_min_ms: Option<f64> = None;
    let mut rtt_avg_ms: Option<f64> = None;
    let mut rtt_max_ms: Option<f64> = None;
    for line in text.lines() {
        if let Some(idx) = line.find("% packet loss") {
            let prefix = &line[..idx];
            if let Some(tok) = prefix.split_whitespace().last() {
                loss_pct = tok.parse::<f64>().ok();
            }
        }
        if let Some((_, stats)) = line.split_once(" = ") {
            let nums: Vec<f64> = stats
                .split_whitespace()
                .next()
                .unwrap_or("")
                .split('/')
                .filter_map(|n| n.parse::<f64>().ok())
                .collect();
            if nums.len() >= 3 {
                rtt_min_ms = Some(nums[0]);
                rtt_avg_ms = Some(nums[1]);
                rtt_max_ms = Some(nums[2]);
            }
        }
    }
    json!({
        "packet_bytes": packet_size,
        "count": count,
        "packet_loss_pct": loss_pct,
        "rtt_min_ms": rtt_min_ms,
        "rtt_avg_ms": rtt_avg_ms,
        "rtt_max_ms": rtt_max_ms,
    })
}

fn diagnose_camera(client: &CcapiClient, cfg: &CameraConfig, device: &DeviceInfo) -> Result<Value> {
    let ping_small = ping_host(&cfg.host, 56, 10);
    let ping_mtu = ping_host(&cfg.host, 1400, 15);
    let battery = client.curl_json("GET", "/ccapi/ver100/devicestatus/battery").ok();
    let autopoweroff = client.curl_json("GET", "/ccapi/ver100/functions/autopoweroff").ok();
    let displayoff = client.curl_json("GET", "/ccapi/ver100/functions/displayoff").ok();
    let items = client.list_items()?;
    let total_bytes: u64 = items.iter().map(|i| i.filesize).sum();

    let mut sample_speed_kbps: Option<f64> = None;
    let mut sample_bytes: Option<u64> = None;
    if let Some(newest) = items.last() {
        let len = newest.filesize.min(CHUNK_MIN_BYTES);
        if len > 0 {
            let tmp_dir = env::temp_dir();
            let chunk = PartFile(tmp_dir.join(format!("canon-diag-{}.bin", std::process::id())));
            let hdr = PartFile(tmp_dir.join(format!("canon-diag-{}.hdr", std::process::id())));
            let t0 = Instant::now();
            if let Ok((code, got, _)) =
                client.fetch_range_chunk(&newest.path, 0, len - 1, &chunk.0, &hdr.0)
            {
                if (code == 206 || code == 200) && got > 0 {
                    let dt = t0.elapsed().as_secs_f64().max(0.001);
                    sample_bytes = Some(got);
                    sample_speed_kbps = Some((got as f64 / 1024.0 / dt * 10.0).round() / 10.0);
                }
            }
        }
    }

    let loss_mtu = ping_mtu["packet_loss_pct"].as_f64().unwrap_or(0.0);
    let avg_mtu = ping_mtu["rtt_avg_ms"].as_f64().unwrap_or(0.0);
    let degraded = loss_mtu > 1.0
        || avg_mtu > 30.0
        || sample_speed_kbps.is_some_and(|kbps| kbps < 500.0);
    let guidance = if degraded {
        "High Wi-Fi RTT/loss or sub-500 KB/s throughput detected. Pin the camera's MAC in your router/mesh app to the nearest 5 GHz node (disable mesh roaming for this client) and assign a static DHCP reservation."
    } else {
        "Wi-Fi link looks healthy."
    };

    Ok(json!({
        "status": "ok",
        "link_health": if degraded { "degraded" } else { "healthy" },
        "camera": device.product_name,
        "firmware": device.firmware_version,
        "host": cfg.host,
        "port": cfg.port,
        "mac": device.mac_address,
        "battery": battery,
        "autopoweroff": autopoweroff.and_then(|v| v["value"].as_str().map(str::to_owned)),
        "displayoff": displayoff.and_then(|v| v["value"].as_str().map(str::to_owned)),
        "sd_card_files": items.len(),
        "sd_card_total_bytes": total_bytes,
        "ping_56b": ping_small,
        "ping_1400b": ping_mtu,
        "sample_download_bytes": sample_bytes,
        "sample_download_kbps": sample_speed_kbps,
        "guidance": guidance,
    }))
}

fn sha256_file(path: &Path) -> Result<String> {
    let mut file = File::open(path)?;
    let mut hash = Sha256::new();
    let mut buf = vec![0u8; 1024 * 1024];
    loop {
        let n = file.read(&mut buf)?;
        if n == 0 {
            break;
        }
        hash.update(&buf[..n]);
    }
    Ok(format!("{:x}", hash.finalize()))
}

fn stage_into(staged: &Path, dest: &Path) -> Result<()> {
    let parent = dest.parent().context("destination has no parent")?;
    fs::create_dir_all(parent)?;
    match fs::rename(staged, dest) {
        Ok(()) => {}
        Err(err) if err.raw_os_error() == Some(18) => {
            let name = dest
                .file_name()
                .and_then(|n| n.to_str())
                .context("destination has no filename")?;
            let tmp = PartFile(parent.join(format!("tmp-{}-{name}", std::process::id())));
            fs::copy(staged, &tmp.0)?;
            File::open(&tmp.0)?.sync_all()?;
            fs::rename(&tmp.0, dest)?;
            let _ = fs::remove_file(staged);
        }
        Err(err) => return Err(err.into()),
    }
    sync_directory(parent)?;
    Ok(())
}

fn write_staged_bytes(staging_dir: &Path, dest: &Path, bytes: &[u8]) -> Result<()> {
    fs::create_dir_all(staging_dir)?;
    let name = dest
        .file_name()
        .and_then(|n| n.to_str())
        .context("destination has no filename")?;
    let part = PartFile(staging_dir.join(format!("{name}.{}.part", std::process::id())));
    {
        let mut f = File::create(&part.0)?;
        f.write_all(bytes)?;
        f.sync_all()?;
    }
    stage_into(&part.0, dest)
}

fn write_atomic_bytes(path: &Path, bytes: &[u8]) -> Result<()> {
    let parent = path.parent().context("path has no parent")?;
    fs::create_dir_all(parent)?;
    let name = path
        .file_name()
        .and_then(|n| n.to_str())
        .context("path has no filename")?;
    let part = PartFile(parent.join(format!(".{name}.{}.part", std::process::id())));
    {
        let mut f = File::create(&part.0)?;
        f.write_all(bytes)?;
        f.sync_all()?;
    }
    fs::rename(&part.0, path)?;
    sync_directory(parent)?;
    Ok(())
}

fn write_json(path: &Path, value: &impl Serialize) -> Result<()> {
    let mut bytes = serde_json::to_vec_pretty(value)?;
    bytes.push(b'\n');
    write_atomic_bytes(path, &bytes)
}

fn is_video_filename(filename: &str) -> bool {
    let lower = filename.to_ascii_lowercase();
    lower.ends_with(".mp4") || lower.ends_with(".mov") || lower.ends_with(".crm")
}

fn verify_media_container(path: &Path) -> Result<Option<Value>> {
    let name = path.file_name().and_then(|n| n.to_str()).unwrap_or("");
    if !is_video_filename(name) {
        return Ok(None);
    }
    let out = Command::new("ffprobe")
        .args([
            "-v",
            "error",
            "-show_entries",
            "format=duration,size:stream=codec_type,codec_name,width,height,r_frame_rate",
            "-of",
            "json",
        ])
        .arg(path)
        .output()
        .context("start ffprobe to verify downloaded video")?;
    if !out.status.success() {
        bail!(
            "ffprobe failed on {}: {}",
            path.display(),
            String::from_utf8_lossy(&out.stderr).trim()
        );
    }
    let probe: Value = serde_json::from_slice(&out.stdout).context("parse ffprobe JSON")?;
    let has_video = probe["streams"]
        .as_array()
        .is_some_and(|s| s.iter().any(|st| st["codec_type"].as_str() == Some("video")));
    let duration = probe["format"]["duration"]
        .as_str()
        .and_then(|s| s.parse::<f64>().ok())
        .unwrap_or(0.0);
    if !has_video || !duration.is_finite() || duration <= 0.0 {
        bail!("downloaded video failed container check: {}", path.display());
    }
    Ok(Some(probe))
}

fn resident_or_cloud_placeholder(path: &Path) -> bool {
    if fs::symlink_metadata(path).is_ok() {
        return true;
    }
    path.file_name().is_some_and(|name| {
        fs::symlink_metadata(path.with_file_name(format!(".{}.icloud", name.to_string_lossy())))
            .is_ok()
    })
}

fn is_dataless(path: &Path) -> bool {
    #[cfg(target_os = "macos")]
    {
        if let Ok(meta) = fs::symlink_metadata(path) {
            if (meta.st_flags() & MAC_SF_DATALESS) != 0 && meta.st_blocks() == 0 {
                return true;
            }
        }
        if let Some(name) = path.file_name() {
            let placeholder = path.with_file_name(format!(".{}.icloud", name.to_string_lossy()));
            if fs::symlink_metadata(placeholder).is_ok() && fs::symlink_metadata(path).is_err() {
                return true;
            }
        }
        false
    }
    #[cfg(not(target_os = "macos"))]
    {
        let _ = path;
        false
    }
}

fn is_in_icloud_drive(path: &Path) -> bool {
    let Some(home) = env::var_os("HOME").map(PathBuf::from) else {
        return false;
    };
    let cloud = home.join("Library/Mobile Documents/com~apple~CloudDocs");
    let Ok(cloud_real) = cloud.canonicalize() else {
        return false;
    };
    let resolved = path.canonicalize().unwrap_or_else(|_| path.to_path_buf());
    resolved.starts_with(&cloud_real)
}

/// Wait until iCloud finishes uploading `path` and `brctl evict` turns it dataless (0 local blocks).
fn wait_and_evict(path: &Path, timeout_secs: u64) -> Result<bool> {
    if is_dataless(path) {
        return Ok(true);
    }
    let deadline = Instant::now() + Duration::from_secs(timeout_secs);
    loop {
        let status = Command::new("brctl")
            .arg("evict")
            .arg(path)
            .stdout(Stdio::null())
            .stderr(Stdio::null())
            .status()
            .context("start brctl evict")?;
        if status.success() && is_dataless(path) {
            return Ok(true);
        }
        if Instant::now() >= deadline {
            return Ok(false);
        }
        thread::sleep(Duration::from_secs(EVICT_POLL_INTERVAL_SECS));
    }
}

fn try_evict_once(path: &Path) {
    if is_dataless(path) {
        return;
    }
    let _ = Command::new("brctl")
        .arg("evict")
        .arg(path)
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .status();
}

fn home_dir() -> Result<PathBuf> {
    Ok(PathBuf::from(env::var_os("HOME").context("HOME is unset")?))
}

fn expand_tilde(raw: &str) -> Result<PathBuf> {
    if raw == "~" {
        return home_dir();
    }
    if let Some(tail) = raw.strip_prefix("~/") {
        return Ok(home_dir()?.join(tail));
    }
    Ok(PathBuf::from(raw))
}

fn human_bytes(bytes: u64) -> String {
    let mut v = bytes as f64;
    for unit in ["B", "KB", "MB", "GB", "TB"] {
        if v < 1000.0 || unit == "TB" {
            return format!("{v:.1} {unit}");
        }
        v /= 1000.0;
    }
    unreachable!()
}

fn receipt_path(state_dir: &Path, item: &RemoteItem) -> PathBuf {
    let folder_slug: String = item
        .folder
        .chars()
        .map(|c| if c.is_ascii_alphanumeric() || c == '_' || c == '-' { c } else { '_' })
        .collect();
    state_dir
        .join("receipts")
        .join(format!("{folder_slug}__{}.json", item.filename))
}

fn is_too_recent(item: &RemoteItem, camera_clock: Option<i64>, min_age_secs: i64) -> bool {
    if min_age_secs <= 0 {
        return false;
    }
    let Some(now) = camera_clock else {
        return false;
    };
    let Some(mtime) = parse_rfc2822_local_seconds(&item.last_modified) else {
        return true;
    };
    now - mtime < min_age_secs
}

fn staging_part_paths(staging_dir: &Path, item: &RemoteItem) -> (PathBuf, PathBuf) {
    let folder_slug: String = item
        .folder
        .chars()
        .map(|c| if c.is_ascii_alphanumeric() || c == '_' || c == '-' { c } else { '_' })
        .collect();
    let part = staging_dir.join(format!("{folder_slug}__{}.part", item.filename));
    let meta = staging_dir.join(format!("{folder_slug}__{}.part.json", item.filename));
    (part, meta)
}

/// Remove legacy per-PID partial files (`<filename>.<digits>.part`) left by older runs.
fn cleanup_legacy_pid_parts(staging_dir: &Path) {
    let Ok(entries) = fs::read_dir(staging_dir) else {
        return;
    };
    for entry in entries.flatten() {
        let path = entry.path();
        let Some(name) = path.file_name().and_then(|n| n.to_str()) else {
            continue;
        };
        let Some(stem) = name.strip_suffix(".part") else {
            continue;
        };
        if let Some((_, pid_str)) = stem.rsplit_once('.') {
            if !pid_str.is_empty() && pid_str.bytes().all(|b| b.is_ascii_digit()) {
                let _ = fs::remove_file(&path);
            }
        }
    }
}

/// If `dest` already exists locally without a receipt and carries a matching `.sha256` sidecar,
/// verify size, digest, and container integrity so manually archived files adopt cleanly instead
/// of halting automated offload.
fn try_adopt_existing(
    evictor: &dyn Evictor,
    device: &DeviceInfo,
    item: &RemoteItem,
    date_folder: &str,
    dest: &Path,
    sidecar: &Path,
) -> Result<Option<Receipt>> {
    if is_dataless(dest) || !dest.is_file() || !sidecar.is_file() {
        return Ok(None);
    }
    if dest.metadata()?.len() != item.filesize {
        return Ok(None);
    }
    let Some(expected_sha) = parse_sha256_sidecar(&fs::read_to_string(sidecar)?) else {
        return Ok(None);
    };
    let actual_sha = sha256_file(dest)?;
    if !actual_sha.eq_ignore_ascii_case(&expected_sha) {
        return Ok(None);
    }
    let media = evictor.verify_media(dest)?;
    Ok(Some(Receipt {
        purpose: "Verified Canon EOS R50 V archive receipt for idempotent offload.".into(),
        camera: device.product_name.clone(),
        archived_at: utc_now_iso(),
        source_path: item.path.clone(),
        folder: item.folder.clone(),
        filename: item.filename.clone(),
        date_folder: date_folder.to_owned(),
        filesize: item.filesize,
        last_modified: item.last_modified.clone(),
        playtime: item.playtime,
        sha256: actual_sha,
        media,
        icloud_evicted: false,
        evicted_at: None,
        deleted_from_camera: false,
        deleted_at: None,
    }))
}

struct SyncOptions {
    archive_dir: PathBuf,
    state_dir: PathBuf,
    in_icloud: bool,
    limit: usize,
    min_age_secs: i64,
    evict_timeout: u64,
    no_evict: bool,
    delete: bool,
    allow_local_delete: bool,
    include_protected: bool,
    newest_first: bool,
    file_filter: Option<String>,
}

trait Evictor {
    fn evict(&self, path: &Path, timeout_secs: u64) -> Result<bool>;
    fn evict_sidecar(&self, path: &Path);
    fn verify_media(&self, path: &Path) -> Result<Option<Value>>;
}

struct LiveEvictor;
impl Evictor for LiveEvictor {
    fn evict(&self, path: &Path, timeout_secs: u64) -> Result<bool> {
        wait_and_evict(path, timeout_secs)
    }
    fn evict_sidecar(&self, path: &Path) {
        try_evict_once(path);
    }
    fn verify_media(&self, path: &Path) -> Result<Option<Value>> {
        verify_media_container(path)
    }
}

fn sync_camera(
    api: &dyn CameraApi,
    evictor: &dyn Evictor,
    device: &DeviceInfo,
    opts: &SyncOptions,
) -> Result<Value> {
    fs::create_dir_all(&opts.archive_dir)?;
    fs::create_dir_all(opts.state_dir.join("receipts"))?;
    let staging_dir = opts.state_dir.join("staging");
    fs::create_dir_all(&staging_dir)?;
    cleanup_legacy_pid_parts(&staging_dir);

    let camera_clock = api.camera_clock()?;
    let mut items = api.list_items()?;
    if opts.newest_first {
        items.reverse();
    }
    if let Some(pattern) = opts.file_filter.as_deref() {
        let needle = pattern.to_ascii_lowercase();
        items.retain(|i| i.filename.to_ascii_lowercase().contains(&needle));
    }
    let mut archived = Vec::new();
    let mut adopted = Vec::new();
    let mut deleted = Vec::new();
    let mut already_archived = 0usize;
    let mut protected_or_recent = 0usize;
    let mut pending_eviction = 0usize;
    let mut processed = 0usize;

    for item in items {
        if item.filesize == 0 || is_too_recent(&item, camera_clock, opts.min_age_secs) {
            protected_or_recent += 1;
            continue;
        }
        let date_folder = date_folder_for(&item.last_modified);
        let dest_dir = opts.archive_dir.join(&date_folder);
        let dest = dest_dir.join(&item.filename);
        let sidecar = dest_dir.join(format!("{}.sha256", item.filename));
        let rpath = receipt_path(&opts.state_dir, &item);

        let existing_receipt: Option<Receipt> = if rpath.is_file() {
            serde_json::from_slice(&fs::read(&rpath)?).ok()
        } else {
            None
        };

        let mut receipt = if let Some(mut rec) = existing_receipt.filter(|r| {
            r.filesize == item.filesize
                && r.last_modified == item.last_modified
                && resident_or_cloud_placeholder(&dest)
        }) {
            already_archived += 1;
            if opts.in_icloud && !opts.no_evict && !rec.icloud_evicted {
                if evictor.evict(&dest, opts.evict_timeout)? {
                    evictor.evict_sidecar(&sidecar);
                    rec.icloud_evicted = true;
                    rec.evicted_at = Some(utc_now_iso());
                    write_json(&rpath, &rec)?;
                } else {
                    pending_eviction += 1;
                }
            }
            rec
        } else if let Some(mut rec) =
            try_adopt_existing(evictor, device, &item, &date_folder, &dest, &sidecar)?
        {
            write_json(&rpath, &rec)?;
            if opts.in_icloud && !opts.no_evict {
                if evictor.evict(&dest, opts.evict_timeout)? {
                    evictor.evict_sidecar(&sidecar);
                    rec.icloud_evicted = true;
                    rec.evicted_at = Some(utc_now_iso());
                    write_json(&rpath, &rec)?;
                } else {
                    pending_eviction += 1;
                }
            }
            adopted.push(json!({
                "filename": item.filename,
                "date_folder": date_folder,
                "path": dest,
                "bytes": item.filesize,
                "sha256": rec.sha256,
                "icloud_evicted": rec.icloud_evicted,
            }));
            rec
        } else {
            if opts.limit > 0 && processed >= opts.limit {
                break;
            }
            if resident_or_cloud_placeholder(&dest) {
                bail!(
                    "destination already exists without matching receipt: {}",
                    dest.display()
                );
            }
            let before = api.item_info(&item.path)?;
            if before.filesize != item.filesize || before.last_modified != item.last_modified {
                protected_or_recent += 1;
                continue;
            }
            let (part_path, meta_path) = staging_part_paths(&staging_dir, &item);
            let existing_meta: Option<PartMeta> = if meta_path.is_file() {
                serde_json::from_slice(&fs::read(&meta_path)?).ok()
            } else {
                None
            };
            let resume_from = if part_path.is_file()
                && existing_meta.as_ref().is_some_and(|m| {
                    m.source_path == item.path
                        && m.filesize == item.filesize
                        && m.last_modified == item.last_modified
                }) {
                let len = part_path.metadata()?.len();
                if len <= item.filesize { len } else { 0 }
            } else {
                0
            };
            if resume_from == 0 {
                let _ = fs::remove_file(&part_path);
                write_json(
                    &meta_path,
                    &PartMeta {
                        source_path: item.path.clone(),
                        filesize: item.filesize,
                        last_modified: item.last_modified.clone(),
                    },
                )?;
            }
            let dl_stats = api.download(&item, &part_path, resume_from)?;
            let downloaded_bytes = part_path.metadata()?.len();
            if downloaded_bytes != item.filesize {
                bail!(
                    "incomplete download for {}: got {} bytes, expected {}",
                    item.filename,
                    downloaded_bytes,
                    item.filesize
                );
            }
            File::open(&part_path)?.sync_all()?;
            let media = evictor.verify_media(&part_path)?;
            let sha = sha256_file(&part_path)?;
            let after = api.item_info(&item.path)?;
            if after.filesize != item.filesize || after.last_modified != item.last_modified {
                let _ = fs::remove_file(&part_path);
                let _ = fs::remove_file(&meta_path);
                bail!("camera item changed during download: {}", item.filename);
            }
            write_staged_bytes(
                &staging_dir,
                &sidecar,
                format!("{sha}  {}\n", item.filename).as_bytes(),
            )?;
            stage_into(&part_path, &dest)?;
            let _ = fs::remove_file(&meta_path);

            let mut rec = Receipt {
                purpose: "Verified Canon EOS R50 V archive receipt for idempotent offload.".into(),
                camera: device.product_name.clone(),
                archived_at: utc_now_iso(),
                source_path: item.path.clone(),
                folder: item.folder.clone(),
                filename: item.filename.clone(),
                date_folder: date_folder.clone(),
                filesize: item.filesize,
                last_modified: item.last_modified.clone(),
                playtime: item.playtime,
                sha256: sha.clone(),
                media,
                icloud_evicted: false,
                evicted_at: None,
                deleted_from_camera: false,
                deleted_at: None,
            };
            write_json(&rpath, &rec)?;

            if opts.in_icloud && !opts.no_evict {
                if evictor.evict(&dest, opts.evict_timeout)? {
                    evictor.evict_sidecar(&sidecar);
                    rec.icloud_evicted = true;
                    rec.evicted_at = Some(utc_now_iso());
                    write_json(&rpath, &rec)?;
                } else {
                    pending_eviction += 1;
                }
            }
            processed += 1;
            let avg_kbps = if dl_stats.elapsed_secs > 0.0 && dl_stats.bytes_transferred > 0 {
                Some(((dl_stats.bytes_transferred as f64 / 1024.0 / dl_stats.elapsed_secs) * 10.0).round() / 10.0)
            } else {
                None
            };
            archived.push(json!({
                "filename": item.filename,
                "date_folder": date_folder,
                "path": dest,
                "bytes": item.filesize,
                "resumed_from_bytes": dl_stats.resumed_from_bytes,
                "avg_kbps": avg_kbps,
                "retries": dl_stats.retries,
                "sha256": sha,
                "icloud_evicted": rec.icloud_evicted,
            }));
            rec
        };

        if opts.delete && !receipt.deleted_from_camera {
            if item.protect == "enable" && !opts.include_protected {
                protected_or_recent += 1;
                continue;
            }
            let cloud_confirmed = if opts.in_icloud {
                receipt.icloud_evicted
            } else {
                opts.allow_local_delete
            };
            if !cloud_confirmed {
                continue;
            }
            let latest = api.item_info(&item.path)?;
            if latest.filesize != item.filesize || latest.last_modified != item.last_modified {
                bail!("camera item changed before delete: {}", item.filename);
            }
            api.delete(&item.path)?;
            receipt.deleted_from_camera = true;
            receipt.deleted_at = Some(utc_now_iso());
            write_json(&rpath, &receipt)?;
            deleted.push(json!({
                "filename": item.filename,
                "bytes": item.filesize,
            }));
        }
    }

    Ok(json!({
        "status": "ok",
        "camera": device.product_name,
        "firmware": device.firmware_version,
        "archive_dir": opts.archive_dir,
        "in_icloud": opts.in_icloud,
        "archived": archived,
        "adopted": adopted,
        "deleted_from_camera": deleted,
        "already_archived": already_archived,
        "protected_or_recent": protected_or_recent,
        "pending_eviction": pending_eviction,
    }))
}

fn load_or_build_config(
    config_path: &Path,
    host_override: Option<String>,
    port_override: Option<u16>,
) -> Result<(CameraConfig, bool)> {
    if config_path.is_file() {
        let mut cfg: CameraConfig = serde_json::from_slice(
            &fs::read(config_path)
                .with_context(|| format!("read camera config {}", config_path.display()))?,
        )
        .with_context(|| format!("parse camera config {}", config_path.display()))?;
        if let Some(h) = host_override {
            cfg.host = h;
        }
        if let Some(p) = port_override {
            cfg.port = p;
        }
        return Ok((cfg, true));
    }
    let Some(host) = host_override else {
        bail!(
            "missing camera config {}; pass --host IP or create config.json",
            config_path.display()
        );
    };
    Ok((
        CameraConfig {
            host,
            port: port_override.unwrap_or(DEFAULT_PORT),
            scheme: default_scheme(),
            mac: None,
            guid: None,
            username: None,
            password: None,
        },
        false,
    ))
}

fn persist_config(config_path: &Path, cfg: &CameraConfig) {
    if write_json(config_path, cfg).is_ok() {
        #[cfg(unix)]
        let _ = fs::set_permissions(config_path, fs::Permissions::from_mode(0o600));
    }
}

fn try_candidate_host(
    cfg: &CameraConfig,
    candidate_ip: &str,
    api_timeout: u64,
) -> Option<(CcapiClient, DeviceInfo)> {
    let mut retry_cfg = cfg.clone();
    retry_cfg.host = candidate_ip.to_owned();
    let retry_client = CcapiClient::new(&retry_cfg, api_timeout);
    let info = retry_client.device_info().ok()?;
    if verify_guid(&retry_cfg, &info).is_err() {
        return None;
    }
    if let Some(expected_mac) = cfg.mac.as_deref().and_then(normalize_mac) {
        if let Some(actual_mac) = normalize_mac(&info.mac_address) {
            if actual_mac != expected_mac {
                return None;
            }
        }
    }
    Some((retry_client, info))
}

fn connect_camera(
    cfg: &mut CameraConfig,
    config_path: &Path,
    has_config_file: bool,
    api_timeout: u64,
) -> Result<(CcapiClient, DeviceInfo)> {
    let client = CcapiClient::new(cfg, api_timeout);
    if let Ok(info) = client.device_info() {
        verify_guid(cfg, &info)?;
        return Ok((client, info));
    }
    if let Some(mac) = cfg.mac.clone() {
        if let Some(found_ip) = lookup_arp_ip(&mac) {
            if found_ip != cfg.host {
                if let Some((retry_client, info)) = try_candidate_host(cfg, &found_ip, api_timeout) {
                    cfg.host = found_ip;
                    if has_config_file {
                        persist_config(config_path, cfg);
                    }
                    return Ok((retry_client, info));
                }
            }
        }
    }
    // Active /24 subnet scan when DHCP moved the camera to an IP absent from the ARP cache.
    if cfg.guid.as_deref().is_some_and(|g| !g.is_empty())
        || cfg.mac.as_deref().is_some_and(|m| !m.is_empty())
    {
        if let Some(prefix) = ipv4_slash24_prefix(&cfg.host) {
            for candidate_ip in scan_subnet_port(prefix, cfg.port, Some(&cfg.host)) {
                if let Some((retry_client, info)) =
                    try_candidate_host(cfg, &candidate_ip, api_timeout)
                {
                    eprintln!(
                        "[offload] discovered {} at {} (moved from {})",
                        info.product_name, candidate_ip, cfg.host
                    );
                    cfg.host = candidate_ip;
                    if has_config_file {
                        persist_config(config_path, cfg);
                    }
                    return Ok((retry_client, info));
                }
            }
        }
    }
    bail!(
        "camera unreachable at {}://{}:{}",
        cfg.scheme,
        cfg.host,
        cfg.port
    )
}

fn verify_guid(cfg: &CameraConfig, info: &DeviceInfo) -> Result<()> {
    if let Some(expected) = cfg.guid.as_deref() {
        if !expected.is_empty() && !info.guid.eq_ignore_ascii_case(expected) {
            bail!(
                "device at {} has GUID {}, expected {}",
                cfg.host,
                info.guid,
                expected
            );
        }
    }
    Ok(())
}

pub fn run(mut args: Args) -> Result<()> {
    let home = home_dir()?;
    let state_dir = match args.take(&["--state-dir"]) {
        Some(p) => expand_tilde(&p)?,
        None => home.join(".config/canon-offload"),
    };
    let config_path = match args.take(&["--config"]) {
        Some(p) => expand_tilde(&p)?,
        None => state_dir.join("config.json"),
    };
    let host_override = args.take(&["--host"]);
    let port_override = args
        .take(&["--port"])
        .map(|s| s.parse::<u16>().context("--port: a port number"))
        .transpose()?;
    let archive_dir = match args.take(&["--archive-dir"]) {
        Some(p) => expand_tilde(&p)?,
        None => {
            let cloud = home.join("Library/Mobile Documents/com~apple~CloudDocs");
            if !cloud.is_dir() {
                bail!("iCloud Drive is unavailable; pass --archive-dir");
            }
            cloud.join("Canon-R50V")
        }
    };
    let list_only = args.flag("--list");
    let diagnose = args.flag("--diagnose");
    let newest_first = args.flag("--newest-first");
    let file_filter = args.take(&["--file"]);
    let limit = args.number(&["--limit"], 0.0)? as usize;
    let min_age_minutes = args.number(&["--min-age-minutes"], DEFAULT_MIN_AGE_MINUTES)?;
    let evict_timeout = args.number(&["--evict-timeout"], DEFAULT_EVICT_TIMEOUT_SECS as f64)? as u64;
    let api_timeout = args.number(&["--timeout"], DEFAULT_API_TIMEOUT_SECS as f64)? as u64;
    let no_evict = args.flag("--no-evict");
    let delete = args.flag("--delete");
    let allow_local_delete = args.flag("--allow-local-delete");
    let include_protected = args.flag("--include-protected");
    let ignore_offline = args.flag("--ignore-offline");
    if !args.0.is_empty() {
        bail!("unknown offload arguments: {}", args.0.join(" "));
    }
    if !min_age_minutes.is_finite() || min_age_minutes < 0.0 {
        bail!("--min-age-minutes must be nonnegative");
    }

    let (mut cfg, has_config_file) =
        load_or_build_config(&config_path, host_override, port_override)?;

    let _lock = if list_only {
        None
    } else {
        Some(OffloadLock::open(&state_dir)?)
    };

    let (client, device) = match connect_camera(&mut cfg, &config_path, has_config_file, api_timeout)
    {
        Ok(pair) => pair,
        Err(err) if ignore_offline => {
            println!(
                "{}",
                serde_json::to_string_pretty(&json!({
                    "status": "offline",
                    "host": cfg.host,
                    "port": cfg.port,
                    "detail": err.to_string(),
                }))?
            );
            return Ok(());
        }
        Err(err) => return Err(err),
    };

    if diagnose {
        let report = diagnose_camera(&client, &cfg, &device)?;
        println!("{}", serde_json::to_string_pretty(&report)?);
        return Ok(());
    }

    if list_only {
        let mut items = client.list_items()?;
        if newest_first {
            items.reverse();
        }
        if let Some(pattern) = file_filter.as_deref() {
            let needle = pattern.to_ascii_lowercase();
            items.retain(|i| i.filename.to_ascii_lowercase().contains(&needle));
        }
        let total: u64 = items.iter().map(|i| i.filesize).sum();
        println!(
            "{} ({} fw {}) at {}:{}: {} file(s), {} total",
            device.product_name,
            device.serial_number,
            device.firmware_version,
            cfg.host,
            cfg.port,
            items.len(),
            human_bytes(total)
        );
        for item in items {
            let dur = item
                .playtime
                .map(|s| format!("{s:>4}s"))
                .unwrap_or_else(|| "    -".into());
            let prot = if item.protect == "enable" { " [PROTECTED]" } else { "" };
            println!(
                "  {}  {:>9}  {}  {}/{}{}",
                date_folder_for(&item.last_modified),
                human_bytes(item.filesize),
                dur,
                item.folder,
                item.filename,
                prot
            );
        }
        return Ok(());
    }

    fs::create_dir_all(&archive_dir)?;
    let in_icloud = is_in_icloud_drive(&archive_dir);
    if delete && !in_icloud && !allow_local_delete {
        bail!(
            "--delete on a non-iCloud --archive-dir requires --allow-local-delete (default safety requires confirmed iCloud upload)"
        );
    }

    let report = sync_camera(
        &client,
        &LiveEvictor,
        &device,
        &SyncOptions {
            archive_dir,
            state_dir,
            in_icloud,
            limit,
            min_age_secs: (min_age_minutes * 60.0).round() as i64,
            evict_timeout,
            no_evict,
            delete,
            allow_local_delete,
            include_protected,
            newest_first,
            file_filter,
        },
    )?;
    println!("{}", serde_json::to_string_pretty(&report)?);
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::cell::RefCell;

    struct MockCamera {
        items: RefCell<Vec<(RemoteItem, Vec<u8>)>>,
        clock: Option<i64>,
        truncate_download: bool,
        partial_once: RefCell<bool>,
        mutate_after_download: bool,
        resumed_offsets: RefCell<Vec<u64>>,
        deleted: RefCell<Vec<String>>,
    }

    impl MockCamera {
        fn new(items: Vec<(RemoteItem, Vec<u8>)>, clock: Option<i64>) -> Self {
            Self {
                items: RefCell::new(items),
                clock,
                truncate_download: false,
                partial_once: RefCell::new(false),
                mutate_after_download: false,
                resumed_offsets: RefCell::new(Vec::new()),
                deleted: RefCell::new(Vec::new()),
            }
        }
    }

    impl CameraApi for MockCamera {
        fn device_info(&self) -> Result<DeviceInfo> {
            Ok(DeviceInfo {
                product_name: "Canon EOS R50 V".into(),
                serial_number: "TEST".into(),
                guid: "test-guid".into(),
                mac_address: "78:f5:05:55:54:16".into(),
                firmware_version: "1.0.0".into(),
            })
        }
        fn camera_clock(&self) -> Result<Option<i64>> {
            Ok(self.clock)
        }
        fn list_items(&self) -> Result<Vec<RemoteItem>> {
            Ok(self.items.borrow().iter().map(|(i, _)| i.clone()).collect())
        }
        fn item_info(&self, path: &str) -> Result<RemoteItem> {
            self.items
                .borrow()
                .iter()
                .find(|(i, _)| i.path == path)
                .map(|(i, _)| i.clone())
                .context("missing mock item")
        }
        fn download(&self, item: &RemoteItem, dest: &Path, resume_from: u64) -> Result<DownloadStats> {
            self.resumed_offsets.borrow_mut().push(resume_from);
            let data = {
                let items = self.items.borrow();
                let (_, bytes) = items
                    .iter()
                    .find(|(i, _)| i.path == item.path)
                    .context("missing")?;
                bytes.clone()
            };
            if *self.partial_once.borrow() {
                *self.partial_once.borrow_mut() = false;
                let cut = (data.len() / 2).max(1);
                fs::write(dest, &data[..cut])?;
                bail!("simulated mid-stream drop");
            }
            let len = data.len().saturating_sub(usize::from(self.truncate_download));
            let start = (resume_from as usize).min(len);
            let mut f = OpenOptions::new().create(true).write(true).open(dest)?;
            f.set_len(start as u64)?;
            f.seek(SeekFrom::End(0))?;
            f.write_all(&data[start..len])?;
            if self.mutate_after_download {
                let mut items = self.items.borrow_mut();
                if let Some((it, _)) = items.iter_mut().find(|(i, _)| i.path == item.path) {
                    it.last_modified = "Wed, 25 Nov 2026 21:19:59".into();
                }
            }
            Ok(DownloadStats {
                resumed_from_bytes: resume_from,
                bytes_transferred: (len - start) as u64,
                elapsed_secs: 0.01,
                retries: 0,
            })
        }
        fn delete(&self, path: &str) -> Result<()> {
            self.deleted.borrow_mut().push(path.to_owned());
            self.items.borrow_mut().retain(|(i, _)| i.path != path);
            Ok(())
        }
    }

    struct MockEvictor {
        succeed: bool,
    }

    impl Evictor for MockEvictor {
        fn evict(&self, _path: &Path, _timeout_secs: u64) -> Result<bool> {
            Ok(self.succeed)
        }
        fn evict_sidecar(&self, _path: &Path) {}
        fn verify_media(&self, _path: &Path) -> Result<Option<Value>> {
            Ok(Some(json!({"verified": true})))
        }
    }

    fn temp_root(tag: &str) -> PathBuf {
        let dir = env::temp_dir().join(format!(
            "hsm-canon-offload-{tag}-{}-{}",
            std::process::id(),
            SystemTime::now()
                .duration_since(UNIX_EPOCH)
                .unwrap()
                .as_nanos()
        ));
        fs::create_dir_all(&dir).unwrap();
        dir
    }

    fn sample_item(name: &str, date: &str, bytes: &[u8], protect: &str) -> (RemoteItem, Vec<u8>) {
        (
            RemoteItem {
                path: format!("/ccapi/ver140/contents/card1/XFVC/REEL_0001/{name}"),
                folder: "REEL_0001".into(),
                filename: name.into(),
                filesize: bytes.len() as u64,
                last_modified: date.into(),
                playtime: Some(5),
                protect: protect.into(),
                archive_flag: Some("enable".into()),
            },
            bytes.to_vec(),
        )
    }

    #[test]
    fn parses_ccapi_dates_and_normalizes_arp_macs() {
        assert_eq!(date_folder_for("Wed, 25 Nov 2026 21:12:32"), "2026-11-25");
        assert_eq!(
            date_folder_for("Sat, 28 Nov 2026 18:56:55 -0600"),
            "2026-11-28"
        );
        assert_eq!(date_folder_for("bogus"), "undated");
        let t1 = parse_rfc2822_local_seconds("Wed, 25 Nov 2026 21:12:32").unwrap();
        let t2 = parse_rfc2822_local_seconds("Wed, 25 Nov 2026 21:14:32 -0600").unwrap();
        assert_eq!(t2 - t1, 120);

        let arp = "? (192.168.0.1) at e0:d3:62:24:20:8c on en0 ifscope [ethernet]\n\
                   ? (192.168.0.195) at 78:f5:5:55:54:16 on en0 ifscope [ethernet]\n";
        assert_eq!(
            find_ip_in_arp(arp, "78:f5:05:55:54:16").as_deref(),
            Some("192.168.0.195")
        );
        assert_eq!(find_ip_in_arp(arp, "00:11:22:33:44:55"), None);
        assert_eq!(ipv4_slash24_prefix("192.168.0.199"), Some([192, 168, 0]));
        assert_eq!(ipv4_slash24_prefix("not-an-ip"), None);
        assert_eq!(
            parse_last_http_status("HTTP/1.1 401 Unauthorized\r\n\r\nHTTP/1.1 206 Partial Content\r\n"),
            Some(206)
        );
        let hex = "a".repeat(64);
        assert_eq!(parse_sha256_sidecar(&format!("{hex}  CLIP.MP4\n")), Some(hex));
        assert_eq!(parse_sha256_sidecar("short  CLIP.MP4"), None);
    }

    #[test]
    fn archives_idempotently_and_only_deletes_after_confirmed_eviction() {
        let root = temp_root("evict-and-delete");
        let archive_dir = root.join("archive");
        let state_dir = root.join("state");
        let clock = parse_rfc2822_local_seconds("Sat, 28 Nov 2026 18:00:00").unwrap();
        let cam = MockCamera::new(
            vec![
                sample_item("CLIP_OK.MP4", "Wed, 25 Nov 2026 21:12:32", b"video-bytes-1", "disable"),
                sample_item("CLIP_PROT.MP4", "Wed, 25 Nov 2026 21:13:00", b"video-bytes-2", "enable"),
                sample_item("CLIP_FRESH.MP4", "Sat, 28 Nov 2026 17:59:30", b"video-bytes-3", "disable"),
            ],
            Some(clock),
        );
        let device = cam.device_info().unwrap();

        // Eviction fails -> archived locally, MUST NOT delete from camera.
        let r1 = sync_camera(
            &cam,
            &MockEvictor { succeed: false },
            &device,
            &SyncOptions {
                archive_dir: archive_dir.clone(),
                state_dir: state_dir.clone(),
                in_icloud: true,
                limit: 0,
                min_age_secs: 120,
                evict_timeout: 1,
                no_evict: false,
                delete: true,
                allow_local_delete: false,
                include_protected: false,
                newest_first: false,
                file_filter: None,
            },
        )
        .unwrap();
        assert_eq!(r1["archived"].as_array().unwrap().len(), 2);
        assert_eq!(r1["deleted_from_camera"].as_array().unwrap().len(), 0);
        assert_eq!(r1["pending_eviction"].as_u64().unwrap(), 2);
        assert!(cam.deleted.borrow().is_empty());
        assert!(archive_dir.join("2026-11-25/CLIP_OK.MP4").is_file());
        assert!(archive_dir.join("2026-11-25/CLIP_OK.MP4.sha256").is_file());

        // Second run with eviction succeeding -> no re-download, deletes only unprotected CLIP_OK.
        let r2 = sync_camera(
            &cam,
            &MockEvictor { succeed: true },
            &device,
            &SyncOptions {
                archive_dir: archive_dir.clone(),
                state_dir: state_dir.clone(),
                in_icloud: true,
                limit: 0,
                min_age_secs: 120,
                evict_timeout: 1,
                no_evict: false,
                delete: true,
                allow_local_delete: false,
                include_protected: false,
                newest_first: false,
                file_filter: None,
            },
        )
        .unwrap();
        assert_eq!(r2["archived"].as_array().unwrap().len(), 0);
        assert_eq!(r2["already_archived"].as_u64().unwrap(), 2);
        assert_eq!(r2["deleted_from_camera"].as_array().unwrap().len(), 1);
        assert_eq!(
            cam.deleted.borrow().as_slice(),
            ["/ccapi/ver140/contents/card1/XFVC/REEL_0001/CLIP_OK.MP4"]
        );

        let _ = fs::remove_dir_all(&root);
    }

    #[test]
    fn resumes_partial_download_and_adopts_verified_sidecar() {
        let root = temp_root("resume-and-adopt");
        let archive_dir = root.join("archive");
        let state_dir = root.join("state");
        let clock = parse_rfc2822_local_seconds("Sat, 28 Nov 2026 18:00:00").unwrap();
        let evictor = MockEvictor { succeed: true };

        // Pre-populate an already-archived file with matching .sha256 sidecar but no receipt.
        let pre_dir = archive_dir.join("2026-11-25");
        fs::create_dir_all(&pre_dir).unwrap();
        let pre_bytes = b"already-archived-video-bytes";
        fs::write(pre_dir.join("C040.MP4"), pre_bytes).unwrap();
        let pre_sha = sha256_file(&pre_dir.join("C040.MP4")).unwrap();
        fs::write(pre_dir.join("C040.MP4.sha256"), format!("{pre_sha}  C040.MP4\n")).unwrap();

        let cam = MockCamera::new(
            vec![
                sample_item("C040.MP4", "Wed, 25 Nov 2026 21:12:32", pre_bytes, "disable"),
                sample_item("C043.MP4", "Wed, 25 Nov 2026 21:15:00", b"0123456789abcdef", "disable"),
            ],
            Some(clock),
        );
        *cam.partial_once.borrow_mut() = true;
        let device = cam.device_info().unwrap();

        let opts = || SyncOptions {
            archive_dir: archive_dir.clone(),
            state_dir: state_dir.clone(),
            in_icloud: true,
            limit: 0,
            min_age_secs: 120,
            evict_timeout: 1,
            no_evict: false,
            delete: true,
            allow_local_delete: false,
            include_protected: false,
            newest_first: true,
            file_filter: None,
        };

        // First run tries newest (C043) first, drops mid-stream, and leaves persistent .part on disk.
        let err = sync_camera(&cam, &evictor, &device, &opts());
        assert!(err.is_err());
        assert!(state_dir.join("staging/REEL_0001__C043.MP4.part").is_file());

        // Second run resumes C043 from byte 8, adopts C040 without re-downloading, and deletes both.
        let r2 = sync_camera(&cam, &evictor, &device, &opts()).unwrap();
        assert_eq!(cam.resumed_offsets.borrow().as_slice(), &[0, 8]);
        assert_eq!(r2["archived"].as_array().unwrap().len(), 1);
        assert_eq!(r2["archived"][0]["filename"], "C043.MP4");
        assert_eq!(r2["archived"][0]["resumed_from_bytes"], 8);
        assert_eq!(r2["adopted"].as_array().unwrap().len(), 1);
        assert_eq!(r2["adopted"][0]["filename"], "C040.MP4");
        assert_eq!(r2["deleted_from_camera"].as_array().unwrap().len(), 2);
        assert_eq!(fs::read(pre_dir.join("C043.MP4")).unwrap(), b"0123456789abcdef");

        let _ = fs::remove_dir_all(&root);
    }

    #[test]
    fn refuses_truncated_or_mutated_download_and_filename_collision() {
        let root = temp_root("guards");
        let clock = parse_rfc2822_local_seconds("Sat, 28 Nov 2026 18:00:00").unwrap();
        let evictor = MockEvictor { succeed: true };

        let mut cam_trunc = MockCamera::new(
            vec![sample_item(
                "A.MP4",
                "Wed, 25 Nov 2026 21:12:32",
                b"123456",
                "disable",
            )],
            Some(clock),
        );
        cam_trunc.truncate_download = true;
        let err = sync_camera(
            &cam_trunc,
            &evictor,
            &cam_trunc.device_info().unwrap(),
            &SyncOptions {
                archive_dir: root.join("trunc"),
                state_dir: root.join("trunc-state"),
                in_icloud: true,
                limit: 0,
                min_age_secs: 120,
                evict_timeout: 1,
                no_evict: false,
                delete: true,
                allow_local_delete: false,
                include_protected: false,
                newest_first: false,
                file_filter: None,
            },
        );
        assert!(err.is_err());
        assert!(cam_trunc.deleted.borrow().is_empty());

        let mut cam_mut = MockCamera::new(
            vec![sample_item(
                "B.MP4",
                "Wed, 25 Nov 2026 21:12:32",
                b"123456",
                "disable",
            )],
            Some(clock),
        );
        cam_mut.mutate_after_download = true;
        let err = sync_camera(
            &cam_mut,
            &evictor,
            &cam_mut.device_info().unwrap(),
            &SyncOptions {
                archive_dir: root.join("mut"),
                state_dir: root.join("mut-state"),
                in_icloud: true,
                limit: 0,
                min_age_secs: 120,
                evict_timeout: 1,
                no_evict: false,
                delete: true,
                allow_local_delete: false,
                include_protected: false,
                newest_first: false,
                file_filter: None,
            },
        );
        assert!(err.is_err());
        assert!(cam_mut.deleted.borrow().is_empty());

        let col_dir = root.join("col/2026-11-25");
        fs::create_dir_all(&col_dir).unwrap();
        fs::write(col_dir.join("C.MP4"), b"existing").unwrap();
        let cam_col = MockCamera::new(
            vec![sample_item(
                "C.MP4",
                "Wed, 25 Nov 2026 21:12:32",
                b"different",
                "disable",
            )],
            Some(clock),
        );
        let err = sync_camera(
            &cam_col,
            &evictor,
            &cam_col.device_info().unwrap(),
            &SyncOptions {
                archive_dir: root.join("col"),
                state_dir: root.join("col-state"),
                in_icloud: true,
                limit: 0,
                min_age_secs: 120,
                evict_timeout: 1,
                no_evict: false,
                delete: true,
                allow_local_delete: false,
                include_protected: false,
                newest_first: false,
                file_filter: None,
            },
        );
        assert!(err.is_err());
        assert_eq!(fs::read(col_dir.join("C.MP4")).unwrap(), b"existing");
        assert!(cam_col.deleted.borrow().is_empty());

        let _ = fs::remove_dir_all(&root);
    }
}
