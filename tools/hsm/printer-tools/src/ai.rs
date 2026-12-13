//! Decode H2C AI monitoring flags from LAN MQTT telemetry and enforce full-throttle settings.
use crate::{config, home, mqtt::Connection, Args};
use anyhow::{bail, Context, Result};
use serde_json::{json, Map, Value};
use std::time::Duration;

#[derive(Clone, Copy)]
struct SensitivityDetector {
    field: &'static str,
    module: &'static str,
    fun_bit: usize,
    enable_bit: usize,
    sensitivity_bit: usize,
}

const SENSITIVITY_DETECTORS: [SensitivityDetector; 4] = [
    SensitivityDetector {
        field: "spaghetti_detection",
        module: "spaghetti_detector",
        fun_bit: 42,
        enable_bit: 7,
        sensitivity_bit: 8,
    },
    SensitivityDetector {
        field: "purge_chute_pileup",
        module: "pileup_detector",
        fun_bit: 43,
        enable_bit: 10,
        sensitivity_bit: 11,
    },
    SensitivityDetector {
        field: "nozzle_clumping",
        module: "clump_detector",
        fun_bit: 44,
        enable_bit: 13,
        sensitivity_bit: 14,
    },
    SensitivityDetector {
        field: "air_printing",
        module: "airprint_detector",
        fun_bit: 45,
        enable_bit: 16,
        sensitivity_bit: 17,
    },
];

#[derive(Clone, Copy)]
struct FlagDetector {
    field: &'static str,
    module: &'static str,
    fun2_bit: usize,
    cfg_bit: usize,
}

const FLAG_DETECTORS: [FlagDetector; 3] = [
    FlagDetector {
        field: "buildplate_alignment",
        module: "plate_offset_switch",
        fun2_bit: 2,
        cfg_bit: 20,
    },
    FlagDetector {
        field: "fod_check",
        module: "fod_check",
        fun2_bit: 13,
        cfg_bit: 21,
    },
    FlagDetector {
        field: "displacement",
        module: "model_movement_check",
        fun2_bit: 14,
        cfg_bit: 22,
    },
];

fn hex_bits(value: &Value, start: usize, count: usize) -> Option<u64> {
    let raw = value.as_str()?.trim();
    let hex = raw
        .strip_prefix("0x")
        .or_else(|| raw.strip_prefix("0X"))
        .unwrap_or(raw);
    if hex.is_empty() || count == 0 || count > 64 {
        return None;
    }
    let digits: Vec<u8> = hex
        .bytes()
        .map(|byte| match byte {
            b'0'..=b'9' => Some(byte - b'0'),
            b'a'..=b'f' => Some(byte - b'a' + 10),
            b'A'..=b'F' => Some(byte - b'A' + 10),
            _ => None,
        })
        .collect::<Option<Vec<_>>>()?;
    let mut out = 0u64;
    let total_bits = digits.len() * 4;
    for offset in 0..count {
        let bit_index = start + offset;
        if bit_index >= total_bits {
            continue;
        }
        let nibble = digits[digits.len() - 1 - (bit_index / 4)];
        if (nibble >> (bit_index % 4)) & 1 != 0 {
            out |= 1u64 << offset;
        }
    }
    Some(out)
}

fn u64_bits(value: u64, start: usize, count: usize) -> u64 {
    let mask = if count >= 64 {
        u64::MAX
    } else {
        (1u64 << count) - 1
    };
    (value >> start) & mask
}

fn xcam_sensitivity(code: u64) -> &'static str {
    match code {
        0 => "low",
        1 => "medium",
        2 => "high",
        _ => "unknown",
    }
}

fn legacy_sensitivity(code: u64) -> &'static str {
    match code {
        0 => "never_halt",
        1 => "low",
        2 => "medium",
        3 => "high",
        _ => "unknown",
    }
}

fn sensitivity_supported(status: &Value, detector: SensitivityDetector) -> bool {
    match hex_bits(&status["fun"], detector.fun_bit, 1) {
        Some(bit) => bit != 0,
        None => true,
    }
}

fn flag_supported(status: &Value, detector: FlagDetector) -> bool {
    hex_bits(&status["fun2"], detector.fun2_bit, 1) == Some(1)
}

pub fn target_sensitivity(printer: Option<&str>, field: &str) -> &'static str {
    if printer.is_some_and(|name| name.eq_ignore_ascii_case("Mark2")) && field == "nozzle_clumping"
    {
        "low"
    } else {
        "high"
    }
}

#[cfg(test)]
pub fn decode(status: &Value) -> Option<Value> {
    decode_for(None, status)
}

pub fn decode_for(printer: Option<&str>, status: &Value) -> Option<Value> {
    let xcam = status.get("xcam");
    let has_xcam = xcam.is_some_and(Value::is_object);
    let has_cfg = status.get("cfg").is_some_and(Value::is_string);
    if !has_xcam && !has_cfg {
        return None;
    }

    let mut out = Map::new();
    let mut degraded = Vec::new();
    let xcam_cfg = xcam.and_then(|x| x.get("cfg")).and_then(Value::as_u64);

    if let Some(cfg) = xcam_cfg {
        for detector in SENSITIVITY_DETECTORS {
            if !sensitivity_supported(status, detector) {
                continue;
            }
            let enabled = u64_bits(cfg, detector.enable_bit, 1) != 0;
            let sensitivity = xcam_sensitivity(u64_bits(cfg, detector.sensitivity_bit, 2));
            let target = target_sensitivity(printer, detector.field);
            out.insert(
                detector.field.into(),
                json!({"enabled": enabled, "sensitivity": sensitivity}),
            );
            if !enabled {
                degraded.push(format!("{}: off", detector.field));
            } else if sensitivity != target {
                if target == "high" {
                    degraded.push(format!("{}: {sensitivity}", detector.field));
                } else {
                    degraded.push(format!("{}: {sensitivity} (want {target})", detector.field));
                }
            }
        }
        for detector in FLAG_DETECTORS {
            if !flag_supported(status, detector) {
                continue;
            }
            let enabled = u64_bits(cfg, detector.cfg_bit, 1) != 0;
            out.insert(detector.field.into(), json!(enabled));
            if !enabled {
                degraded.push(format!("{}: off", detector.field));
            }
        }
    } else {
        let enabled = hex_bits(&status["cfg"], 15, 1)
            .map(|bit| bit != 0)
            .or_else(|| {
                xcam.and_then(|x| x.get("printing_monitor"))
                    .and_then(Value::as_bool)
            })
            .or_else(|| {
                xcam.and_then(|x| x.get("spaghetti_detector"))
                    .and_then(Value::as_bool)
            });
        let sensitivity = hex_bits(&status["cfg"], 13, 2)
            .map(legacy_sensitivity)
            .or_else(|| {
                xcam.and_then(|x| x.get("halt_print_sensitivity"))
                    .and_then(Value::as_str)
            });
        if let Some(enabled) = enabled {
            let sens = sensitivity.unwrap_or("unknown");
            out.insert(
                "overall".into(),
                json!({"enabled": enabled, "sensitivity": sens}),
            );
            if !enabled {
                degraded.push("overall: off".into());
            } else if sens != "high" {
                degraded.push(format!("overall: {sens}"));
            }
        }
    }

    if let Some(first_layer) = hex_bits(&status["cfg"], 12, 1)
        .map(|bit| bit != 0)
        .or_else(|| {
            xcam.and_then(|x| x.get("first_layer_inspector"))
                .and_then(Value::as_bool)
        })
    {
        out.insert("first_layer_inspection".into(), json!(first_layer));
        if !first_layer {
            degraded.push("first_layer_inspection: off".into());
        }
    }

    if let Some(marker) = xcam
        .and_then(|x| x.get("buildplate_marker_detector"))
        .and_then(Value::as_bool)
    {
        out.insert("buildplate_marker".into(), json!(marker));
        if !marker {
            degraded.push("buildplate_marker: off".into());
        }
    }

    if let Some(halt) = xcam.and_then(|x| x.get("print_halt")).and_then(Value::as_bool) {
        out.insert("print_halt".into(), json!(halt));
        if !halt {
            degraded.push("print_halt: off".into());
        }
    }

    out.insert("full_throttle".into(), json!(degraded.is_empty()));
    out.insert("not_at_full_throttle".into(), json!(degraded));
    Some(Value::Object(out))
}

#[cfg(test)]
pub fn not_at_full_throttle(status: &Value) -> Vec<String> {
    not_at_full_throttle_for(None, status)
}

pub fn not_at_full_throttle_for(printer: Option<&str>, status: &Value) -> Vec<String> {
    decode_for(printer, status)
        .and_then(|value| {
            value["not_at_full_throttle"].as_array().map(|items| {
                items
                    .iter()
                    .filter_map(|item| item.as_str().map(str::to_owned))
                    .collect()
            })
        })
        .unwrap_or_default()
}

pub fn set_full_throttle(connection: &mut Connection) -> Result<Value> {
    let printer = connection.printer_name().to_owned();
    let status = connection.status()?;
    let has_xcam_cfg = status["xcam"].get("cfg").and_then(Value::as_u64).is_some();
    if has_xcam_cfg {
        for detector in SENSITIVITY_DETECTORS {
            if sensitivity_supported(&status, detector) {
                let target = target_sensitivity(Some(&printer), detector.field);
                connection.xcam_control(detector.module, true, Some(target))?;
            }
        }
        for detector in FLAG_DETECTORS {
            if flag_supported(&status, detector) {
                connection.xcam_control(detector.module, true, None)?;
            }
        }
    } else {
        connection.xcam_control("printing_monitor", true, Some("high"))?;
    }
    if status["xcam"].get("first_layer_inspector").is_some()
        || hex_bits(&status["cfg"], 12, 1).is_some()
    {
        connection.xcam_control("first_layer_inspector", true, None)?;
    }
    if status["xcam"].get("buildplate_marker_detector").is_some() {
        connection.xcam_control("buildplate_marker_detector", true, None)?;
    }

    let fresh = connection.verify_full_throttle()?;
    decode_for(Some(&printer), &fresh).context("Printer status has no AI monitoring telemetry")
}

pub fn run(args: &mut Args) -> Result<()> {
    let timeout = args.number("--timeout", 12_f64)?;
    if !timeout.is_finite() || timeout <= 0. {
        bail!("--timeout must be positive")
    }
    let name = if args.values.is_empty() {
        "all".to_owned()
    } else {
        args.positional("printer")?
    };
    let mode = if args.values.is_empty() {
        None
    } else {
        Some(args.positional("mode")?)
    };
    args.finish()?;
    if mode.as_deref().is_some_and(|m| m != "high") {
        bail!("AI monitoring mode must be high (or omitted to read)")
    }
    let printers = config::configured(&home()?)?;
    let selected: Vec<_> = if name == "all" {
        printers.values().collect()
    } else {
        vec![printers.get(&name).context("Unknown configured printer")?]
    };
    let mut results = Vec::new();
    for printer in selected {
        let mut connection = Connection::open(printer, Duration::from_secs_f64(timeout))?;
        let ai_monitoring = if mode.as_deref() == Some("high") {
            set_full_throttle(&mut connection)?
        } else {
            let status = connection.status()?;
            decode_for(Some(&printer.name), &status)
                .context("Printer status has no AI monitoring telemetry")?
        };
        results.push(json!({
            "printer": printer.name,
            "ai_monitoring": ai_monitoring,
            "observed_at": crate::now()
        }));
    }
    println!("{}", serde_json::to_string_pretty(&results)?);
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn decodes_h2c_xcam_bitmasks_and_reports_degraded_detectors() {
        let mark1 = json!({
            "cfg": "801C57DA99",
            "fun": "14027FF1AFFF9CB3",
            "fun2": "10002013FF",
            "xcam": {
                "buildplate_marker_detector": true,
                "cfg": 1772695,
                "first_layer_inspector": true,
                "halt_print_sensitivity": "medium",
                "print_halt": true,
                "printing_monitor": true,
                "spaghetti_detector": true
            }
        });
        let decoded = decode(&mark1).unwrap();
        assert_eq!(decoded["full_throttle"], false);
        assert_eq!(decoded["spaghetti_detection"], json!({"enabled": true, "sensitivity": "low"}));
        assert_eq!(decoded["purge_chute_pileup"], json!({"enabled": true, "sensitivity": "medium"}));
        assert_eq!(decoded["nozzle_clumping"], json!({"enabled": false, "sensitivity": "low"}));
        assert_eq!(decoded["air_printing"], json!({"enabled": true, "sensitivity": "medium"}));
        assert_eq!(decoded["buildplate_alignment"], true);
        assert_eq!(decoded["first_layer_inspection"], true);
        assert_eq!(decoded["buildplate_marker"], true);
        assert_eq!(
            not_at_full_throttle(&mark1),
            vec![
                "spaghetti_detection: low",
                "purge_chute_pileup: medium",
                "nozzle_clumping: off",
                "air_printing: medium"
            ]
        );
    }

    #[test]
    fn reports_full_throttle_when_all_supported_h2c_detectors_are_on_and_high() {
        let full_cfg = (1u64 << 7)
            | (2u64 << 8)
            | (1u64 << 10)
            | (2u64 << 11)
            | (1u64 << 13)
            | (2u64 << 14)
            | (1u64 << 16)
            | (2u64 << 17)
            | (1u64 << 20);
        let status = json!({
            "cfg": "801857DAB9",
            "fun": "10027FF1AFFF9CB3",
            "fun2": "10000013FF",
            "xcam": {
                "buildplate_marker_detector": true,
                "cfg": full_cfg,
                "first_layer_inspector": true,
                "halt_print_sensitivity": "medium",
                "print_halt": true,
                "printing_monitor": true,
                "spaghetti_detector": true
            }
        });
        let decoded = decode(&status).unwrap();
        assert_eq!(decoded["full_throttle"], true);
        assert!(not_at_full_throttle(&status).is_empty());
    }

    #[test]
    fn decodes_legacy_ai_monitoring_without_xcam_cfg() {
        let legacy = json!({
            "cfg": "000000C000",
            "xcam": {
                "buildplate_marker_detector": true,
                "first_layer_inspector": false,
                "halt_print_sensitivity": "medium",
                "print_halt": true,
                "printing_monitor": true
            }
        });
        let decoded = decode(&legacy).unwrap();
        assert_eq!(decoded["overall"], json!({"enabled": true, "sensitivity": "medium"}));
        assert_eq!(decoded["first_layer_inspection"], false);
        assert_eq!(
            not_at_full_throttle(&legacy),
            vec!["overall: medium", "first_layer_inspection: off"]
        );
    }

    #[test]
    fn mark2_keeps_nozzle_clumping_at_low_as_standing_target() {
        let mark2_target_cfg = (1u64 << 7)
            | (2u64 << 8)
            | (1u64 << 10)
            | (2u64 << 11)
            | (1u64 << 13)
            | (0u64 << 14) // low nozzle_clumping
            | (1u64 << 16)
            | (2u64 << 17)
            | (1u64 << 20);
        let status = json!({
            "cfg": "801857DAB9",
            "fun": "10027FF1AFFF9CB3",
            "fun2": "10000013FF",
            "xcam": {
                "buildplate_marker_detector": true,
                "cfg": mark2_target_cfg,
                "first_layer_inspector": true,
                "halt_print_sensitivity": "medium",
                "print_halt": true,
                "printing_monitor": true,
                "spaghetti_detector": true
            }
        });
        let mark2_decoded = decode_for(Some("Mark2"), &status).unwrap();
        assert_eq!(mark2_decoded["full_throttle"], true);
        assert!(not_at_full_throttle_for(Some("Mark2"), &status).is_empty());
        assert_eq!(
            not_at_full_throttle_for(Some("H2C"), &status),
            vec!["nozzle_clumping: low"]
        );

        let mut medium_status = status.clone();
        medium_status["xcam"]["cfg"] = json!(mark2_target_cfg | (1u64 << 14));
        assert_eq!(
            not_at_full_throttle_for(Some("Mark2"), &medium_status),
            vec!["nozzle_clumping: medium (want low)"]
        );

        let mut high_status = status.clone();
        high_status["xcam"]["cfg"] = json!(mark2_target_cfg | (2u64 << 14));
        assert_eq!(
            not_at_full_throttle_for(Some("Mark2"), &high_status),
            vec!["nozzle_clumping: high (want low)"]
        );
    }
}
