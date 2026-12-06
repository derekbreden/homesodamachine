//! Dispatch native Blender scene descriptors to Modal cloud GPUs by default, with explicit local fallback.
use crate::{Args, root, run};
use anyhow::{Context, Result, bail};
use std::{
    path::{Path, PathBuf},
    process::Command,
};

pub const DEFAULT_LOCAL_BLENDER: &str = "/Applications/Blender.app/Contents/MacOS/Blender";

#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Backend {
    Modal { gpu: Option<String> },
    Local(String),
}

impl Backend {
    pub fn from_args(args: &mut Args) -> Result<Self> {
        let local_flag = args.flag("--local");
        let explicit_blender = args.take(&["--blender"]);
        let explicit_backend = args.take(&["--backend"]);
        let gpu = args.take(&["--gpu"]);
        let env_backend = std::env::var("HSM_BLENDER_BACKEND").ok();
        Self::resolve(
            local_flag,
            explicit_blender,
            explicit_backend,
            gpu,
            env_backend,
        )
    }

    fn resolve(
        local_flag: bool,
        explicit_blender: Option<String>,
        explicit_backend: Option<String>,
        gpu: Option<String>,
        env_backend: Option<String>,
    ) -> Result<Self> {
        if let Some(ref choice) = explicit_backend {
            match choice.as_str() {
                "modal" => return Ok(Self::Modal { gpu }),
                "local" => {
                    return Ok(Self::Local(
                        explicit_blender.unwrap_or_else(|| DEFAULT_LOCAL_BLENDER.into()),
                    ));
                }
                other => bail!("unknown --backend {other:?}; expected modal or local"),
            }
        }
        if local_flag || explicit_blender.is_some() {
            return Ok(Self::Local(
                explicit_blender.unwrap_or_else(|| DEFAULT_LOCAL_BLENDER.into()),
            ));
        }
        if matches!(env_backend.as_deref(), Some("local")) {
            return Ok(Self::Local(DEFAULT_LOCAL_BLENDER.into()));
        }
        Ok(Self::Modal { gpu })
    }

    pub fn is_modal(&self) -> bool {
        matches!(self, Self::Modal { .. })
    }
}

fn modal_python() -> Result<PathBuf> {
    if let Some(path) = std::env::var_os("HSM_MODAL_PYTHON") {
        return Ok(PathBuf::from(path));
    }
    if let Some(home) = std::env::var_os("HOME") {
        let home = PathBuf::from(home);
        for candidate in [
            home.join(".local/bin/modal-python"),
            home.join(".local/share/harness/modal-venv/bin/python"),
            home.join(".local/share/hsm/modal-venv/bin/python"),
        ] {
            if candidate.is_file() {
                return Ok(candidate);
            }
        }
    }
    Ok(PathBuf::from("python3"))
}

pub fn render_scenes(scenes: &[PathBuf], backend: &Backend) -> Result<()> {
    if scenes.is_empty() {
        return Ok(());
    }
    match backend {
        Backend::Modal { gpu } => {
            let python = modal_python()?;
            let script = root().join("tools/render/modal_blender.py");
            let mut command = Command::new(&python);
            command.arg(&script).arg("render");
            if let Some(gpu) = gpu {
                command.args(["--gpu", gpu]);
            }
            for scene in scenes {
                command.arg(scene);
            }
            run(&mut command).with_context(|| {
                format!(
                    "render {} scene(s) on Modal via {}",
                    scenes.len(),
                    script.display()
                )
            })
        }
        Backend::Local(executable) => {
            let adapter = root().join("tools/render/blender_adapter.py");
            for scene in scenes {
                render_local(executable, &adapter, scene)?;
            }
            Ok(())
        }
    }
}

fn render_local(executable: &str, adapter: &Path, scene: &Path) -> Result<()> {
    run(Command::new(executable)
        .args([
            "--background",
            "--factory-startup",
            "--python-exit-code",
            "1",
            "--python",
        ])
        .arg(adapter)
        .arg("--")
        .arg(scene))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn defaults_to_modal_and_honors_explicit_local_overrides() {
        assert_eq!(
            Backend::resolve(false, None, None, None, None).unwrap(),
            Backend::Modal { gpu: None }
        );
        assert_eq!(
            Backend::resolve(false, None, None, Some("L4".into()), None).unwrap(),
            Backend::Modal {
                gpu: Some("L4".into())
            }
        );
        assert_eq!(
            Backend::resolve(true, None, None, None, None).unwrap(),
            Backend::Local(DEFAULT_LOCAL_BLENDER.into())
        );
        assert_eq!(
            Backend::resolve(false, Some("/opt/blender".into()), None, None, None).unwrap(),
            Backend::Local("/opt/blender".into())
        );
        assert_eq!(
            Backend::resolve(false, None, None, None, Some("local".into())).unwrap(),
            Backend::Local(DEFAULT_LOCAL_BLENDER.into())
        );
        assert_eq!(
            Backend::resolve(false, None, Some("modal".into()), None, Some("local".into()))
                .unwrap(),
            Backend::Modal { gpu: None }
        );
        assert!(Backend::resolve(false, None, Some("bogus".into()), None, None).is_err());
    }
}
