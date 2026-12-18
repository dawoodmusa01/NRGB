use crate::effects::{hsv_to_rgb, RgbColor};

#[derive(Debug, Clone, PartialEq)]
pub struct DiffusedTubeStop {
    pub offset: f32,
    pub r: u8,
    pub g: u8,
    pub b: u8,
    pub a: u8,
}

#[derive(Debug, Clone, PartialEq)]
pub struct DiffusedTubeFrame {
    pub housing_fill_hex: &'static str,
    pub housing_border_hex: &'static str,
    pub core_highlight_alpha: f32,
    pub reflection_opacity: f32,
    pub shadow_blur_px: f32,
    pub tube_stops: Vec<DiffusedTubeStop>,
    pub floor_glow_stops: Vec<DiffusedTubeStop>,
}

pub fn hsl_to_rgb(h_deg: f32, s: f32, l: f32) -> RgbColor {
    let h = ((h_deg % 360.0) + 360.0) % 360.0;
    let s = s.clamp(0.0, 1.0);
    let l = l.clamp(0.0, 1.0);
    let c = (1.0 - (2.0 * l - 1.0).abs()) * s;
    let x = c * (1.0 - (((h / 60.0) % 2.0) - 1.0).abs());
    let m = l - c * 0.5;
    let (r1, g1, b1) = if h < 60.0 {
        (c, x, 0.0)
    } else if h < 120.0 {
        (x, c, 0.0)
    } else if h < 180.0 {
        (0.0, c, x)
    } else if h < 240.0 {
        (0.0, x, c)
    } else if h < 300.0 {
        (x, 0.0, c)
    } else {
        (c, 0.0, x)
    };
    RgbColor::new(
        ((r1 + m) * 255.0).round().clamp(0.0, 255.0) as u8,
        ((g1 + m) * 255.0).round().clamp(0.0, 255.0) as u8,
        ((b1 + m) * 255.0).round().clamp(0.0, 255.0) as u8,
    )
}

pub fn parse_hex_rgb(hex: &str) -> RgbColor {
    let h = hex.trim().trim_start_matches('#');
    if h.len() < 6 {
        return RgbColor::new(160, 32, 240);
    }
    let r = u8::from_str_radix(&h[0..2], 16).unwrap_or(160);
    let g = u8::from_str_radix(&h[2..4], 16).unwrap_or(32);
    let b = u8::from_str_radix(&h[4..6], 16).unwrap_or(240);
    RgbColor::new(r, g, b)
}

/// Evaluates the exact Diffused Neon Tube LED color at normalized position `t` in [0.0, 1.0].
pub fn sample_diffused_tube_color(
    effect_id: &str,
    primary: RgbColor,
    t: f32,
    phase: f32,
    time_secs: f32,
    brightness_pct: u8,
    power_on: bool,
) -> (RgbColor, u8) {
    if !power_on {
        return (RgbColor::new(28, 34, 64), 89);
    }
    let b = (brightness_pct.min(100) as f32) / 100.0;
    let phase = ((phase % 1.0) + 1.0) % 1.0;
    let (rgb, alpha_f) = match effect_id {
        "rainbow" | "rainbow-wave" => {
            (hsl_to_rgb(t * 360.0 - phase * 360.0, 0.95, 0.54), 1.0)
        }
        "spectrum-cycle" => (hsl_to_rgb(-phase * 360.0, 0.95, 0.54), 1.0),
        "comet" => {
            let dist = ((t - phase) % 1.0 + 1.0) % 1.0;
            let tail = (1.0 - dist * 2.4).max(0.0);
            let pulse = 0.14 + 0.86 * tail.powf(1.8);
            (hsl_to_rgb(275.0 + tail * 45.0, 0.95, 0.56), pulse)
        }
        "breathing" => {
            let pulse = 0.22 + 0.78 * (0.5 - 0.5 * (phase * std::f32::consts::TAU).cos());
            (primary, pulse)
        }
        "aurora" => {
            let wave = 0.5 + 0.5 * (t * 7.0 + time_secs * 2.2).sin();
            (hsl_to_rgb(155.0 + wave * 125.0, 0.90, 0.52), 1.0)
        }
        "fire" => {
            let flick =
                0.5 + 0.5 * (t * 14.0 - time_secs * 6.5).sin() * (t * 5.0 + time_secs * 3.1).cos();
            (hsl_to_rgb(8.0 + flick * 36.0, 1.0, 0.45 + flick * 0.14), 1.0)
        }
        "ocean" => {
            let wave = 0.5 + 0.5 * (t * 6.0 - time_secs * 1.8).sin();
            (hsv_to_rgb(190.0 + wave * 45.0, 0.85, 0.92), 1.0)
        }
        "plasma" => {
            let v = ((t * 10.0 + time_secs * 2.0).sin() + (t * 6.0 - time_secs * 1.5).cos()) * 0.5;
            (hsl_to_rgb(260.0 + v * 90.0, 0.92, 0.54), 1.0)
        }
        _ => (primary, 1.0),
    };

    let scaled = RgbColor::new(
        (rgb.r as f32 * b).round().clamp(0.0, 255.0) as u8,
        (rgb.g as f32 * b).round().clamp(0.0, 255.0) as u8,
        (rgb.b as f32 * b).round().clamp(0.0, 255.0) as u8,
    );
    let alpha = (alpha_f * 255.0).round().clamp(0.0, 255.0) as u8;
    (scaled, alpha)
}

/// Renders the complete 17-stop Diffused Neon Tube + Floor Glow frame.
pub fn render_diffused_tube_frame(
    effect_id: &str,
    primary_hex: &str,
    phase: f32,
    time_secs: f32,
    brightness_pct: u8,
    power_on: bool,
) -> DiffusedTubeFrame {
    let primary = parse_hex_rgb(primary_hex);
    let stop_count = 17usize;
    let mut tube_stops = Vec::with_capacity(stop_count);
    let mut floor_glow_stops = Vec::with_capacity(stop_count);

    for i in 0..stop_count {
        let offset = (i as f32) / ((stop_count - 1) as f32);
        let (c, a) = sample_diffused_tube_color(
            effect_id,
            primary,
            offset,
            phase,
            time_secs,
            brightness_pct,
            power_on,
        );
        tube_stops.push(DiffusedTubeStop {
            offset,
            r: c.r,
            g: c.g,
            b: c.b,
            a,
        });
        let glow_a = ((a as f32) * 0.28).round().clamp(0.0, 255.0) as u8;
        floor_glow_stops.push(DiffusedTubeStop {
            offset,
            r: c.r,
            g: c.g,
            b: c.b,
            a: glow_a,
        });
    }

    DiffusedTubeFrame {
        housing_fill_hex: "#121833",
        housing_border_hex: "#2E3666",
        core_highlight_alpha: if power_on { 0.28 } else { 0.05 },
        reflection_opacity: if power_on { 0.26 } else { 0.12 },
        shadow_blur_px: if power_on { 22.0 } else { 0.0 },
        tube_stops,
        floor_glow_stops,
    }
}

pub fn diffused_tube_frame_to_json(frame: &DiffusedTubeFrame) -> String {
    let mut out = String::with_capacity(2048);
    out.push_str("{\"housingFill\":\"");
    out.push_str(frame.housing_fill_hex);
    out.push_str("\",\"housingBorder\":\"");
    out.push_str(frame.housing_border_hex);
    out.push_str(&format!(
        "\",\"coreHighlightAlpha\":{:.3},\"reflectionOpacity\":{:.3},\"shadowBlurPx\":{:.1},\"tubeStops\":[",
        frame.core_highlight_alpha, frame.reflection_opacity, frame.shadow_blur_px
    ));
    for (idx, s) in frame.tube_stops.iter().enumerate() {
        if idx > 0 {
            out.push(',');
        }
        out.push_str(&format!(
            "{{\"offset\":{:.4},\"r\":{},\"g\":{},\"b\":{},\"a\":{}}}",
            s.offset, s.r, s.g, s.b, s.a
        ));
    }
    out.push_str("],\"floorGlowStops\":[");
    for (idx, s) in frame.floor_glow_stops.iter().enumerate() {
        if idx > 0 {
            out.push(',');
        }
        out.push_str(&format!(
            "{{\"offset\":{:.4},\"r\":{},\"g\":{},\"b\":{},\"a\":{}}}",
            s.offset, s.r, s.g, s.b, s.a
        ));
    }
    out.push_str("]}");
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn diffused_tube_renders_17_stops_and_exact_tokens() {
        let frame = render_diffused_tube_frame("rainbow", "#A020F0", 0.25, 1.0, 100, true);
        assert_eq!(frame.tube_stops.len(), 17);
        assert_eq!(frame.floor_glow_stops.len(), 17);
        assert_eq!(frame.housing_fill_hex, "#121833");
        assert_eq!(frame.housing_border_hex, "#2E3666");
        assert!((frame.core_highlight_alpha - 0.28).abs() < 0.001);
        assert!((frame.reflection_opacity - 0.26).abs() < 0.001);
        assert!((frame.shadow_blur_px - 22.0).abs() < 0.1);
        let json = diffused_tube_frame_to_json(&frame);
        assert!(json.contains("\"tubeStops\":["));
        assert!(json.contains("\"floorGlowStops\":["));
    }

    #[test]
    fn diffused_tube_dims_cleanly_when_off() {
        let frame = render_diffused_tube_frame("rainbow", "#A020F0", 0.0, 0.0, 100, false);
        assert!((frame.core_highlight_alpha - 0.05).abs() < 0.001);
        assert!((frame.shadow_blur_px - 0.0).abs() < 0.001);
        assert_eq!(frame.tube_stops[0].r, 28);
        assert_eq!(frame.tube_stops[0].g, 34);
        assert_eq!(frame.tube_stops[0].b, 64);
    }
}
