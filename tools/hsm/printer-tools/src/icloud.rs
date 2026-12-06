//! Detect iCloud Drive archive destinations and evict uploaded local copies without recalling cloud-only siblings.
use anyhow::{Context, Result};
use std::{
    fs,
    path::{Path, PathBuf},
    process::{Command, Stdio},
    thread,
    time::{Duration, Instant},
};

#[cfg(target_os = "macos")]
use std::os::macos::fs::MetadataExt as MacMetadataExt;
#[cfg(unix)]
use std::os::unix::fs::MetadataExt as UnixMetadataExt;

#[cfg(target_os = "macos")]
const MAC_SF_DATALESS: u32 = 0x4000_0000;

const EVICT_POLL_INTERVAL: Duration = Duration::from_secs(2);
pub const RE_EVICT_GRACE_SECONDS: i64 = 24 * 3600;
pub const REHYDRATION_CTIME_SKEW_SECONDS: i64 = 60;

/// Resolve `path` through symlinks even when its trailing component does not exist yet.
fn canonicalize_prefix(path: &Path) -> PathBuf {
    if let Ok(real) = path.canonicalize() {
        return real;
    }
    let mut suffix = Vec::new();
    let mut cursor = path;
    while let Some(name) = cursor.file_name() {
        suffix.push(name.to_os_string());
        let Some(parent) = cursor.parent() else {
            break;
        };
        if parent.as_os_str().is_empty() {
            break;
        }
        if let Ok(mut real) = parent.canonicalize() {
            for part in suffix.into_iter().rev() {
                real.push(part);
            }
            return real;
        }
        cursor = parent;
    }
    path.to_path_buf()
}

pub fn is_in_icloud_drive(path: &Path) -> bool {
    let Ok(home) = crate::home() else {
        return false;
    };
    is_in_icloud_drive_with_root(path, &home.join("Library/Mobile Documents/com~apple~CloudDocs"))
}

fn is_in_icloud_drive_with_root(path: &Path, cloud_root: &Path) -> bool {
    let Ok(cloud_real) = cloud_root.canonicalize() else {
        return false;
    };
    canonicalize_prefix(path).starts_with(&cloud_real)
}

pub fn placeholder_path(path: &Path) -> Option<PathBuf> {
    path.file_name()
        .map(|name| path.with_file_name(format!(".{}.icloud", name.to_string_lossy())))
}

/// Check whether an archived file is present locally or as an iCloud placeholder without opening it.
pub fn resident_or_cloud_placeholder(path: &Path) -> bool {
    fs::symlink_metadata(path).is_ok()
        || placeholder_path(path).is_some_and(|p| fs::symlink_metadata(p).is_ok())
}

/// Report whether `path` is already offloaded to iCloud (zero local data blocks) without hydrating it.
pub fn is_dataless(path: &Path) -> bool {
    #[cfg(target_os = "macos")]
    {
        if let Ok(meta) = fs::symlink_metadata(path) {
            if (meta.st_flags() & MAC_SF_DATALESS) != 0 {
                return true;
            }
        }
    }
    placeholder_path(path).is_some_and(|placeholder| {
        fs::symlink_metadata(placeholder).is_ok() && fs::symlink_metadata(path).is_err()
    })
}

/// Return `(mtime, ctime)` in Unix seconds from metadata only.
pub fn timestamps(path: &Path) -> Option<(i64, i64)> {
    #[cfg(unix)]
    {
        let meta = fs::symlink_metadata(path).ok()?;
        Some((meta.mtime(), meta.ctime()))
    }
    #[cfg(not(unix))]
    {
        let _ = path;
        None
    }
}

/// Decide whether a previously evicted file that was later materialized locally has sat idle past the grace period.
pub fn past_re_evict_grace(ctime: i64, now: i64) -> bool {
    now.saturating_sub(ctime) >= RE_EVICT_GRACE_SECONDS
}

/// Distinguish a freshly archived file awaiting initial upload (`ctime ~= mtime`) from an older clip re-downloaded for local viewing.
pub fn looks_manually_rehydrated(mtime: i64, ctime: i64) -> bool {
    ctime.saturating_sub(mtime) > REHYDRATION_CTIME_SKEW_SECONDS
}

pub trait Evictor {
    fn evict(&self, path: &Path, timeout: Duration) -> Result<bool>;
    fn try_evict_once(&self, path: &Path) -> bool;
}

pub struct LiveEvictor;

impl LiveEvictor {
    fn invoke_brctl(path: &Path) -> Result<bool> {
        let status = Command::new("brctl")
            .arg("evict")
            .arg(path)
            .stdout(Stdio::null())
            .stderr(Stdio::null())
            .status()
            .context("Start brctl evict")?;
        Ok(status.success() && is_dataless(path))
    }
}

impl Evictor for LiveEvictor {
    fn evict(&self, path: &Path, timeout: Duration) -> Result<bool> {
        if is_dataless(path) {
            return Ok(true);
        }
        let deadline = Instant::now() + timeout;
        loop {
            if Self::invoke_brctl(path)? {
                return Ok(true);
            }
            let now = Instant::now();
            if now >= deadline {
                return Ok(false);
            }
            thread::sleep(EVICT_POLL_INTERVAL.min(deadline - now));
        }
    }

    fn try_evict_once(&self, path: &Path) -> bool {
        if is_dataless(path) {
            return true;
        }
        Self::invoke_brctl(path).unwrap_or(false)
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::time::{SystemTime, UNIX_EPOCH};

    fn temp_root(label: &str) -> PathBuf {
        let root = std::env::temp_dir().join(format!(
            "hsm-printer-icloud-{label}-{}-{}",
            std::process::id(),
            SystemTime::now()
                .duration_since(UNIX_EPOCH)
                .unwrap()
                .as_nanos()
        ));
        fs::create_dir_all(&root).unwrap();
        root
    }

    #[test]
    fn resolves_direct_symlinked_and_uncreated_paths_inside_icloud_root() {
        let root = temp_root("root");
        let cloud = root.join("CloudDocs");
        let cloud_timelapses = cloud.join("Bambu-timelapses");
        fs::create_dir_all(&cloud_timelapses).unwrap();
        let outside = root.join("LocalOnly");
        fs::create_dir_all(&outside).unwrap();
        let link = root.join("Bambu-timelapses");
        #[cfg(unix)]
        std::os::unix::fs::symlink(&cloud_timelapses, &link).unwrap();

        assert!(is_in_icloud_drive_with_root(&cloud_timelapses, &cloud));
        assert!(is_in_icloud_drive_with_root(&cloud.join("Bambu-recordings/Mark1"), &cloud));
        #[cfg(unix)]
        {
            assert!(is_in_icloud_drive_with_root(&link, &cloud));
            assert!(is_in_icloud_drive_with_root(&link.join("Mark2"), &cloud));
        }
        assert!(!is_in_icloud_drive_with_root(&outside, &cloud));
        assert!(!is_in_icloud_drive_with_root(&outside.join("Mark1"), &cloud));
        fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn placeholder_and_rehydration_checks_match_expected_states() {
        let root = temp_root("placeholder");
        let clip = root.join("clip.mp4");
        assert!(!resident_or_cloud_placeholder(&clip));
        assert!(!is_dataless(&clip));

        fs::write(&clip, b"local").unwrap();
        assert!(resident_or_cloud_placeholder(&clip));
        assert!(!is_dataless(&clip));

        fs::remove_file(&clip).unwrap();
        fs::write(placeholder_path(&clip).unwrap(), b"icloud").unwrap();
        assert!(resident_or_cloud_placeholder(&clip));
        assert!(is_dataless(&clip));

        assert!(!looks_manually_rehydrated(1_000, 1_005));
        assert!(looks_manually_rehydrated(1_000, 10_000));
        assert!(!past_re_evict_grace(10_000, 10_000 + RE_EVICT_GRACE_SECONDS - 1));
        assert!(past_re_evict_grace(10_000, 10_000 + RE_EVICT_GRACE_SECONDS));
        fs::remove_dir_all(root).unwrap();
    }
}
