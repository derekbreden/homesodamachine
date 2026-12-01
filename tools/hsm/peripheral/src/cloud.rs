//! Factory/bench Ed25519 device-certificate provisioning for the faucet's cloud identity.
use crate::{option, serials, validate_args};
use anyhow::{Context, Result, ensure};
use serde_json::{Value, json};
use serialport::{ClearBuffer, SerialPort};
use std::{
    env,
    io::Write,
    path::{Path, PathBuf},
    process::{Command, Stdio},
    thread,
    time::{Duration, Instant},
};

// Matches firmware/lib/wifi_policy/cloud_auth_policy.h (kCloudProvisionPubKey)
// and web/lib/cloud-push.js (DEFAULT_PROVISION_PUBKEY_HEX).
const CLOUD_PROVISION_PUBKEY_HEX: &str =
    "8f25db9d44caca9ab7ce6a6c248e0b3bc22737d85a89e8135fd6eed96b1f2bb2";

fn default_key_path() -> Result<PathBuf> {
    if let Some(path) = env::var_os("HSM_CLOUD_PROVISION_KEY") {
        return Ok(path.into());
    }
    let home = PathBuf::from(env::var_os("HOME").context("HOME is not set")?);
    Ok(home.join(".config/homesodamachine/cloud-provision-key.pem"))
}

fn open_quiet_retrying(path: &str, timeout: Duration) -> Result<Box<dyn SerialPort>> {
    let started = Instant::now();
    loop {
        match serials::open_quiet(path, timeout) {
            Ok(port) => return Ok(port),
            Err(error) if serials::busy(&error) && started.elapsed() < Duration::from_secs(3) => {
                thread::sleep(Duration::from_millis(50));
            }
            Err(error) => return Err(error.into()),
        }
    }
}

#[derive(Debug, PartialEq, Eq)]
struct CloudIdLine {
    dev_pub: String,
    provisioned: bool,
}

fn parse_cloud_id_line(line: &str) -> Option<CloudIdLine> {
    let trimmed = line.trim();
    if !trimmed.starts_with("[cloud]") {
        return None;
    }
    let mut dev_pub = None;
    let mut provisioned = None;
    for token in trimmed.split_whitespace() {
        if let Some(hex) = token.strip_prefix("dev_pub=") {
            if hex.len() == 64 && hex.bytes().all(|b| matches!(b, b'0'..=b'9' | b'a'..=b'f')) {
                dev_pub = Some(hex.to_owned());
            }
        } else if let Some(val) = token.strip_prefix("provisioned=") {
            provisioned = match val {
                "yes" => Some(true),
                "no" => Some(false),
                _ => None,
            };
        }
    }
    Some(CloudIdLine {
        dev_pub: dev_pub?,
        provisioned: provisioned?,
    })
}

fn query_console_cloud_id(port: &mut dyn SerialPort, cmd: &str, wait: Duration) -> Result<CloudIdLine> {
    port.clear(ClearBuffer::Input)?;
    serials::send(port, format!("\n{cmd}\n").as_bytes())?;
    let deadline = Instant::now() + wait;
    let mut seen = Vec::new();
    while Instant::now() < deadline {
        seen.extend(serials::poll(port)?);
        let text = String::from_utf8_lossy(&seen);
        let whole = text.rsplit_once('\n').map_or("", |(whole, _)| whole);
        for line in whole.lines() {
            if let Some(parsed) = parse_cloud_id_line(line) {
                return Ok(parsed);
            }
            if line.contains("[cloud] id err") || line.contains("[cloud] cert err") {
                anyhow::bail!("board rejected command `{cmd}`: {}", line.trim());
            }
        }
    }
    let tail = String::from_utf8_lossy(&seen);
    anyhow::bail!(
        "timed out waiting for `[cloud] id` response to `{cmd}` (saw: {})",
        tail.trim()
    );
}

struct SignedCert {
    cert_hex: String,
    ca_key_id: String,
    ca_pub_hex: String,
}

fn sign_device_cert(
    key_path: &Path,
    expected_pubkey: Option<&str>,
    dev_pub_hex: &str,
) -> Result<SignedCert> {
    ensure!(
        key_path.is_file(),
        "cloud provisioning CA key not found at {}; set HSM_CLOUD_PROVISION_KEY or pass --key",
        key_path.display()
    );
    ensure!(
        dev_pub_hex.len() == 64
            && dev_pub_hex
                .bytes()
                .all(|b| matches!(b, b'0'..=b'9' | b'a'..=b'f')),
        "invalid 64-hex dev_pub: {dev_pub_hex:?}"
    );
    const SCRIPT: &str = r#"
const fs = require("fs");
const crypto = require("crypto");
const keyPath = process.argv[1];
const req = JSON.parse(fs.readFileSync(0, "utf8"));
const priv = crypto.createPrivateKey(fs.readFileSync(keyPath, "utf8"));
if (priv.asymmetricKeyType !== "ed25519") {
  throw new Error("expected ed25519 private key, got " + priv.asymmetricKeyType);
}
const pub = crypto.createPublicKey(priv);
const spki = pub.export({ type: "spki", format: "der" });
const rawPub = spki.subarray(spki.length - 32);
const caPubHex = rawPub.toString("hex");
const caKeyId = crypto.createHash("sha256").update(rawPub).digest("hex").slice(0, 16);
const msg = Buffer.from("hsm-device-v1:" + req.devPub, "utf8");
const sig = crypto.sign(null, msg, priv);
if (sig.length !== 64 || !crypto.verify(null, msg, pub, sig)) {
  throw new Error("self-verify failed");
}
process.stdout.write(JSON.stringify({
  certHex: sig.toString("hex"),
  caKeyId,
  caPubHex,
}));
"#;
    let mut child = Command::new("node")
        .args(["-e", SCRIPT, "--"])
        .arg(key_path)
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped())
        .spawn()
        .context("start node for Ed25519 device-cert signing")?;
    {
        let stdin = child.stdin.as_mut().context("node stdin")?;
        stdin.write_all(&serde_json::to_vec(&json!({ "devPub": dev_pub_hex }))?)?;
    }
    let output = child.wait_with_output().context("wait for device-cert signing")?;
    ensure!(
        output.status.success(),
        "Ed25519 device-cert signing failed: {}",
        String::from_utf8_lossy(&output.stderr).trim()
    );
    let parsed: Value =
        serde_json::from_slice(&output.stdout).context("parse device-cert signing output")?;
    let ca_pub_hex = parsed["caPubHex"]
        .as_str()
        .context("caPubHex")?
        .to_owned();
    if let Some(expected) = expected_pubkey {
        ensure!(
            ca_pub_hex.eq_ignore_ascii_case(expected),
            "provisioning CA key mismatch: {} has {ca_pub_hex}, firmware/server expect {expected}",
            key_path.display()
        );
    }
    Ok(SignedCert {
        cert_hex: parsed["certHex"].as_str().context("certHex")?.to_owned(),
        ca_key_id: parsed["caKeyId"].as_str().context("caKeyId")?.to_owned(),
        ca_pub_hex,
    })
}

/// `cloud-provision`: read the faucet's Ed25519 public key over the main board's console,
/// sign its `hsm-device-v1:<devPub>` factory certificate with the offline CA key, and write it
/// back over J3 into the faucet's factory-reset-safe `cloud_id` NVS namespace.
pub fn provision(args: &[String]) -> Result<()> {
    const USAGE: &str = "cloud-provision [--port PORT] [--key PATH]";
    ensure!(
        validate_args(args, &[], &["--port", "--key"])?.is_empty(),
        "{USAGE}"
    );
    let port_path = option(args, "--port")?.map_or_else(serials::main_board_port, Ok)?;
    let key_path = match option(args, "--key")? {
        Some(p) => PathBuf::from(p),
        None => default_key_path()?,
    };
    let expected = env::var("HSM_CLOUD_PROVISION_PUBKEY")
        .unwrap_or_else(|_| CLOUD_PROVISION_PUBKEY_HEX.into());

    let mut port = open_quiet_retrying(&port_path, Duration::from_millis(40))?;
    let before = query_console_cloud_id(&mut *port, "cloud id", Duration::from_secs(3))?;
    let signed = sign_device_cert(&key_path, Some(&expected), &before.dev_pub)?;
    let after = query_console_cloud_id(
        &mut *port,
        &format!("cloud cert {}", signed.cert_hex),
        Duration::from_secs(3),
    )?;
    ensure!(
        after.provisioned && after.dev_pub == before.dev_pub,
        "faucet did not confirm provisioned certificate (got {:?})",
        after
    );
    println!(
        "provisioned {port_path}  dev_pub={}  ca_key={}  ca_pub={}..  was_provisioned={}",
        after.dev_pub,
        signed.ca_key_id,
        &signed.ca_pub_hex[..12],
        if before.provisioned { "yes" } else { "no" }
    );
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::Temporary;

    #[test]
    fn parses_cloud_id_lines_and_signs_verifiable_device_cert() -> Result<()> {
        let parsed = parse_cloud_id_line(
            "[cloud] id dev_pub=0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef provisioned=no",
        );
        assert_eq!(
            parsed,
            Some(CloudIdLine {
                dev_pub: "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef".into(),
                provisioned: false,
            })
        );
        assert!(parse_cloud_id_line("[cloud] id err timeout").is_none());

        let tmp = Temporary::new("cloud-provision-test")?;
        let key_path = tmp.0.join("ca.pem");
        let generated = Command::new("node")
            .args([
                "-e",
                r#"
const fs = require("fs");
const crypto = require("crypto");
const { privateKey, publicKey } = crypto.generateKeyPairSync("ed25519");
fs.writeFileSync(process.argv[1], privateKey.export({ type: "pkcs8", format: "pem" }), { mode: 0o600 });
const spki = publicKey.export({ type: "spki", format: "der" });
process.stdout.write(spki.subarray(spki.length - 32).toString("hex"));
"#,
                "--",
            ])
            .arg(&key_path)
            .output()?;
        ensure!(generated.status.success(), "generate test CA key");
        let ca_pub = String::from_utf8(generated.stdout)?;

        let dev_pub = "abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789";
        let signed = sign_device_cert(&key_path, Some(&ca_pub), dev_pub)?;
        assert_eq!(signed.cert_hex.len(), 128);
        assert_eq!(signed.ca_key_id.len(), 16);
        assert_eq!(signed.ca_pub_hex, ca_pub);
        assert!(sign_device_cert(&key_path, Some(&"00".repeat(32)), dev_pub).is_err());
        Ok(())
    }
}
