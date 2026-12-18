pub mod effects;
pub mod protocol;
pub mod safety;

#[cfg(test)]
mod tests {
    use super::effects::{render_frame, ALL_EFFECTS, CALIBRATED_SWATCHES, Rgb};
    use super::protocol::{handle_line, EngineState};
    use super::safety::{check_channel_write, WriteDecision};

    #[test]
    fn exact_orange_and_yellow_swatches() {
        let orange = CALIBRATED_SWATCHES.iter().find(|s| s.0 == "Orange").unwrap();
        assert_eq!(orange.1, "#ffa500");
        assert_eq!(orange.2, Rgb { r: 255, g: 165, b: 0 });
        let yellow = CALIBRATED_SWATCHES.iter().find(|s| s.0 == "Yellow").unwrap();
        assert_eq!(yellow.1, "#ffea00");
        assert_eq!(yellow.2, Rgb { r: 255, g: 234, b: 0 });
    }

    #[test]
    fn safety_blocks_ram_gpu_and_pending_peripherals() {
        assert_eq!(check_channel_write("ram-slot-1"), WriteDecision::BlockedRam);
        assert_eq!(check_channel_write("gpu-0"), WriteDecision::BlockedGpu);
        assert_eq!(check_channel_write("bloody-ms68"), WriteDecision::PendingCapturePeripheral);
        assert_eq!(check_channel_write("glorious-model-o"), WriteDecision::PendingCapturePeripheral);
        assert_eq!(check_channel_write("argb1"), WriteDecision::Allowed);
    }

    #[test]
    fn all_effects_render_non_empty_and_respect_brightness_zero() {
        let base = Rgb { r: 255, g: 165, b: 0 };
        for &effect in ALL_EFFECTS {
            let off = render_frame(effect, 12, 0.25, 0, base);
            assert_eq!(off.len(), 12);
            assert!(off.iter().all(|c| c.r == 0 && c.g == 0 && c.b == 0), "brightness 0 failed for {}", effect);
            let on = render_frame(effect, 12, 0.25, 100, base);
            assert_eq!(on.len(), 12);
        }
    }

    #[test]
    fn detect_advertises_all_effects() {
        let mut st = EngineState::default();
        let reply = handle_line(&mut st, r#"{"cmd":"detect"}"#);
        assert!(reply.contains(r#""ok":true"#));
        for &e in ALL_EFFECTS {
            assert!(reply.contains(&format!(""{}"", e)), "missing effect {} in detect", e);
        }
    }
}
