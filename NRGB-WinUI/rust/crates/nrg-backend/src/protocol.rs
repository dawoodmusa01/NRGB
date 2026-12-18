//! Line-delimited JSON protocol handler (parity staged build).
//! ONLY valid single-line JSON is ever returned for stdout.
//! All diagnostics go to stderr.

use crate::effects::{is_known_effect, ALL_EFFECTS};
use crate::safety::{is_channel_allowed, VERIFIED_MB_ID};
use std::collections::HashMap;

#[derive(Default)]
pub struct EngineState {
    pub power_on: bool,
    pub last_effect: String,
    pub last_color: String,
    pub last_brightness: i32,
    pub last_speed: i32,
    pub profiles: HashMap<String, String>,
}

fn json_escape(s: &str) -> String {
    let mut out = String::with_capacity(s.len() + 2);
    out.push('"');
    for ch in s.chars() {
        match ch {
            '"' => out.push_str("\""),
            '\' => out.push_str("\\"),
            '
' => out.push_str("\n"),
            '' => out.push_str("\r"),
            '	' => out.push_str("\t"),
            c if (c as u32) < 0x20 => out.push_str(&format!("\u{:04x}", c as u32)),
            c => out.push(c),
        }
    }
    out.push('"');
    out
}

fn extract_str(line: &str, key: &str) -> Option<String> {
    let needle = format!(""{}"", key);
    let idx = line.find(&needle)?;
    let rest = line[idx + needle.len()..].trim_start().strip_prefix(':')?.trim_start();
    let rest = rest.strip_prefix('"')?;
    let end = rest.find('"')?;
    Some(rest[..end].to_string())
}

pub fn handle_line(state: &mut EngineState, line: &str) -> String {
    let cmd = match extract_str(line, "cmd") {
        Some(c) => c,
        None => return r#"{"ok":false,"error":"Missing cmd field."}"#.to_string(),
    };
    match cmd.as_str() {
        "detect" => {
            let effects_json = ALL_EFFECTS
                .iter()
                .map(|e| json_escape(e))
                .collect::<Vec<_>>()
                .join(",");
            format!(
                r#"{{"ok":true,"engine":"nrg-rust-staged","hardwareWriteActive":false,"motherboardId":{},"effects":[{}],"controllableChannels":["motherboard","argb1","argb2","argb3"],"blockedCategories":["ram","gpu"],"pendingCapture":["bloody-ms68","glorious-model-o"]}}"#,
                json_escape(VERIFIED_MB_ID),
                effects_json
            )
        }
        "apply" => {
            let effect = extract_str(line, "effect").unwrap_or_default();
            if !is_known_effect(&effect) {
                return format!(
                    r#"{{"ok":false,"error":"Unknown effect {}."}}"#,
                    json_escape(&effect)
                );
            }
            if let Some(ch) = extract_str(line, "channel") {
                if !is_channel_allowed(&ch) {
                    return format!(
                        r#"{{"ok":false,"error":"Channel {} is blocked or pending capture."}}"#,
                        json_escape(&ch)
                    );
                }
            }
            state.power_on = true;
            state.last_effect = effect.clone();
            if let Some(c) = extract_str(line, "color") {
                state.last_color = c;
            }
            format!(
                r#"{{"ok":true,"staged":true,"effect":{},"note":"Rust parity stage: C++ remains the active hardware writer."}}"#,
                json_escape(&effect)
            )
        }
        "power" => {
            let on = !line.contains(""enabled":false");
            state.power_on = on;
            format!(r#"{{"ok":true,"enabled":{}}}"#, on)
        }
        "profile-list" => {
            let names = state.profiles.keys().map(|k| json_escape(k)).collect::<Vec<_>>().join(",");
            format!(r#"{{"ok":true,"profiles":[{}]}}"#, names)
        }
        "profile-save" => {
            let name = match extract_str(line, "name") {
                Some(n) if !n.trim().is_empty() => n.trim().to_string(),
                _ => return r#"{"ok":false,"error":"Profile name is required."}"#.to_string(),
            };
            state.profiles.insert(name.clone(), line.to_string());
            format!(r#"{{"ok":true,"name":{}}}"#, json_escape(&name))
        }
        "profile-load" => {
            let name = extract_str(line, "name").unwrap_or_default();
            match state.profiles.get(&name) {
                Some(saved) => format!(r#"{{"ok":true,"name":{},"raw":{}}}"#, json_escape(&name), json_escape(saved)),
                None => format!(r#"{{"ok":false,"error":"Profile not found."}}"#),
            }
        }
        "getStatus" | "getCapabilities" | "getConflicts" | "releaseOwnership" => {
            format!(
                r#"{{"ok":true,"cmd":{},"engine":"nrg-rust-staged","powerOn":{},"hardwareWriteActive":false}}"#,
                json_escape(&cmd),
                state.power_on
            )
        }
        _ => format!(r#"{{"ok":false,"error":"Unsupported command {}."}}"#, json_escape(&cmd)),
    }
}
