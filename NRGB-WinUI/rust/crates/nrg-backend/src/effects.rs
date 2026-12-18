//! Clean-room effect registry, calibrated swatches, and per-LED frame
//! generators matching Models/ColourEngine.cs and cpp/src/streaming.cpp.

use std::f64::consts::PI;

pub const TAU: f64 = PI * 2.0;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Rgb {
    pub r: u8,
    pub g: u8,
    pub b: u8,
}

pub const CALIBRATED_SWATCHES: &[(&str, &str, Rgb)] = &[
    ("Red", "#ff0000", Rgb { r: 255, g: 0, b: 0 }),
    ("Orange", "#ffa500", Rgb { r: 255, g: 165, b: 0 }),
    ("Yellow", "#ffea00", Rgb { r: 255, g: 234, b: 0 }),
    ("Green", "#00e65c", Rgb { r: 0, g: 230, b: 92 }),
    ("Cyan", "#00e5ff", Rgb { r: 0, g: 229, b: 255 }),
    ("Blue", "#0057ff", Rgb { r: 0, g: 87, b: 255 }),
    ("Purple", "#a020f0", Rgb { r: 160, g: 32, b: 240 }),
    ("Pink", "#ff4fa3", Rgb { r: 255, g: 79, b: 163 }),
];

pub const ALL_EFFECTS: &[&str] = &[
    "rainbow",
    "static",
    "breathing",
    "spectrum-cycle",
    "comet",
    "wave",
    "chase",
    "spectrum-breathing",
    "spectrum-chase",
    "aurora-drift",
    "meteor-rain",
    "ocean-pulse",
    "aurora",
    "plasma",
    "fire",
    "ocean",
    "nebula",
    "comet-tail",
    "ember-glow",
    "crystal-rain",
    "solar-flare",
    "forest-mist",
    "velvet-night",
];

pub fn is_known_effect(name: &str) -> bool {
    ALL_EFFECTS.contains(&name)
}

#[inline]
fn clamp01(v: f64) -> f64 {
    if !v.is_finite() { 0.0 } else { v.clamp(0.0, 1.0) }
}

#[inline]
fn wrap01(v: f64) -> f64 {
    if !v.is_finite() { return 0.0; }
    let r = v.rem_euclid(1.0);
    if r >= 1.0 { 0.0 } else { r }
}

#[inline]
fn smooth01(v: f64) -> f64 {
    let x = clamp01(v);
    x * x * (3.0 - 2.0 * x)
}

#[inline]
fn byte(v: f64) -> u8 {
    v.clamp(0.0, 255.0).round() as u8
}

fn scale(c: Rgb, factor: f64) -> Rgb {
    let f = clamp01(factor);
    Rgb {
        r: byte(c.r as f64 * f),
        g: byte(c.g as f64 * f),
        b: byte(c.b as f64 * f),
    }
}

fn palette_at(stops: &[(u8, u8, u8)], pos: f64) -> Rgb {
    let w = wrap01(pos) * stops.len() as f64;
    let idx = (w.floor() as usize) % stops.len();
    let nxt = (idx + 1) % stops.len();
    let f = smooth01(w - w.floor());
    let a = stops[idx];
    let b = stops[nxt];
    Rgb {
        r: byte(a.0 as f64 + (b.0 as f64 - a.0 as f64) * f),
        g: byte(a.1 as f64 + (b.1 as f64 - a.1 as f64) * f),
        b: byte(a.2 as f64 + (b.2 as f64 - a.2 as f64) * f),
    }
}

fn hsv_to_rgb(hue_deg: f64, s: f64, v: f64) -> Rgb {
    let h = hue_deg.rem_euclid(360.0) / 60.0;
    let c = v * s;
    let x = c * (1.0 - ((h % 2.0) - 1.0).abs());
    let m = v - c;
    let (r, g, b) = match h.floor() as i32 {
        0 => (c, x, 0.0),
        1 => (x, c, 0.0),
        2 => (0.0, c, x),
        3 => (0.0, x, c),
        4 => (x, 0.0, c),
        _ => (c, 0.0, x),
    };
    Rgb {
        r: byte((r + m) * 255.0),
        g: byte((g + m) * 255.0),
        b: byte((b + m) * 255.0),
    }
}

pub fn phase_cycles(time_seconds: f64, speed: i32) -> f64 {
    let t = if time_seconds.is_finite() { time_seconds } else { 0.0 };
    let s = (speed.clamp(0, 100) as f64) / 100.0;
    t * (0.02 + s.powf(1.5) * 0.48)
}

pub fn render_frame(effect: &str, leds: usize, phase_in: f64, brightness: i32, base: Rgb) -> Vec<Rgb> {
    if leds == 0 {
        return Vec::new();
    }
    let phase = wrap01(phase_in);
    let bright = (brightness.clamp(0, 100) as f64) / 100.0;
    let mut out = Vec::with_capacity(leds);

    for i in 0..leds {
        let x = if leds > 1 { i as f64 / (leds - 1) as f64 } else { 0.0 };
        let (c, env) = match effect {
            "static" => (base, 1.0),
            "breathing" => (base, 0.5 - 0.5 * (TAU * phase).cos()),
            "rainbow" => {
                let tile = leds.min(12) as f64;
                (hsv_to_rgb(phase * 360.0 + 360.0 * (i % leds.min(12)) as f64 / tile, 1.0, 1.0), 1.0)
            }
            "spectrum-cycle" => (hsv_to_rgb(phase * 360.0, 1.0, 1.0), 1.0),
            "spectrum-breathing" => {
                let e = 0.15 + 0.85 * (0.5 - 0.5 * (TAU * phase).cos());
                (hsv_to_rgb(phase * 360.0, 1.0, 1.0), e)
            }
            "wave" => {
                let pos = x * 0.5;
                let e = 0.35 + 0.65 * (0.5 + 0.5 * (TAU * (pos - phase)).sin());
                (hsv_to_rgb((phase + pos) * 360.0, 1.0, 1.0), e)
            }
            "comet" => {
                let head = phase * leds as f64;
                let tail = (leds as f64 * 0.75).max(4.0);
                let behind = (head - i as f64).rem_euclid(leds as f64);
                let e = if behind <= tail { (-behind / (tail / 3.0)).exp() } else { 0.0 };
                (base, e)
            }
            "chase" | "spectrum-chase" => {
                let behind = wrap01(phase - x);
                let e = if behind <= 0.45 { (1.0 - behind / 0.45).powf(2.0) } else { 0.0 };
                let col = if effect == "spectrum-chase" { hsv_to_rgb(phase * 360.0, 1.0, 1.0) } else { base };
                (col, e)
            }
            "aurora-drift" => {
                const P: &[(u8, u8, u8)] = &[
                    (0, 212, 126), (0, 184, 169), (31, 122, 224),
                    (108, 76, 230), (138, 79, 255), (24, 201, 176),
                ];
                let da = 0.5 + 0.5 * (TAU * (1.25 * x - 0.35 * phase)).sin();
                let db = 0.5 + 0.5 * (TAU * (2.1 * x + 0.22 * phase) + 1.4).sin();
                let sw = 0.62 + 0.38 * (0.5 + 0.5 * (TAU * (0.9 * x + 0.28 * phase)).sin());
                (palette_at(P, 0.65 * da + 0.35 * db), sw)
            }
            "meteor-rain" => {
                let behind = wrap01(phase * 1.15 - x);
                let wave = if behind <= 0.58 { (1.0 - behind / 0.58).powf(2.4) } else { 0.0 };
                let crest = if behind <= 0.09 { smooth01(1.0 - behind / 0.09) } else { 0.0 };
                let c = Rgb {
                    r: byte(6.0 + 52.0 * wave + 174.0 * crest * 0.85),
                    g: byte(13.0 + 187.0 * wave + 49.0 * crest * 0.85),
                    b: byte(36.0 + 219.0 * wave),
                };
                (c, 1.0)
            }
            "ocean-pulse" => {
                const P: &[(u8, u8, u8)] = &[(4, 74, 156), (8, 126, 196), (13, 184, 201), (42, 214, 192)];
                let br = 0.5 - 0.5 * (TAU * phase * 0.65).cos();
                let pos = clamp01(0.5 + 0.42 * (br - 0.5) * 2.0 + 0.08 * (TAU * (x - 0.25 * phase)).sin());
                (palette_at(P, pos), 0.28 + 0.72 * br)
            }
            "aurora" => {
                const P: &[(u8, u8, u8)] = &[
                    (6, 59, 63), (10, 122, 92), (25, 214, 143),
                    (18, 181, 201), (91, 79, 214), (138, 63, 252),
                ];
                let p = phase * 0.7;
                let bend = 0.22 * (TAU * (x + 0.35 * p)).sin();
                let curtain = 0.5 + 0.5 * (TAU * (2.0 * x - p + bend)).sin();
                let shimmer = 0.5 + 0.5 * (TAU * (5.0 * x + 1.6 * p) + 1.1).sin();
                (palette_at(P, 0.12 + 0.76 * curtain), 0.3 + 0.7 * curtain.powf(1.5) * (0.8 + 0.2 * shimmer))
            }
            "plasma" => {
                const P: &[(u8, u8, u8)] = &[
                    (43, 10, 74), (106, 31, 208), (31, 111, 224),
                    (18, 200, 216), (255, 79, 163), (255, 138, 61),
                ];
                let p = phase * 0.28;
                let s = ((TAU * (3.0 * x + p)).sin()
                    + (TAU * (2.0 * x - 1.7 * p) + 1.3).sin()
                    + (TAU * (5.0 * x + 0.6 * p) + 4.1).sin()) / 3.0;
                let pos = 0.5 + 0.5 * s;
                (palette_at(P, pos), 0.55 + 0.45 * pos)
            }
            "fire" => {
                const P: &[(u8, u8, u8)] = &[
                    (13, 2, 0), (77, 10, 0), (168, 30, 0),
                    (232, 93, 4), (250, 163, 7), (255, 232, 163),
                ];
                let p = phase * 0.16;
                let heat = clamp01(0.5 + 0.5 * (
                    0.55 * (TAU * (2.0 * x - 1.5 * p)).sin()
                    + 0.3 * (TAU * (5.0 * x - 2.6 * p) + 1.7).sin()
                    + 0.15 * (TAU * (9.0 * x - 4.2 * p) + 4.0).sin()
                ));
                (palette_at(P, heat.powf(1.4)), 1.0)
            }
            "ocean" => {
                const P: &[(u8, u8, u8)] = &[
                    (2, 26, 58), (4, 58, 122), (7, 104, 159),
                    (10, 166, 194), (63, 217, 192), (184, 241, 228),
                ];
                let p = phase * 0.5;
                let swell = 0.5 + 0.5 * (TAU * (1.5 * x - 0.8 * p)).sin();
                let chop = 0.5 + 0.5 * (TAU * (4.0 * x + 1.3 * p) + 2.2).sin();
                (palette_at(P, clamp01(0.08 + 0.62 * swell + 0.3 * swell * chop)), 0.45 + 0.55 * swell)
            }
            "nebula" => {
                const P: &[(u8, u8, u8)] = &[
                    (42, 16, 82), (109, 40, 217), (168, 85, 247),
                    (236, 72, 153), (244, 114, 182), (91, 33, 182),
                ];
                let da = 0.5 + 0.5 * (TAU * (1.1 * x - 0.28 * phase)).sin();
                let db = 0.5 + 0.5 * (TAU * (1.9 * x + 0.2 * phase) + 2.1).sin();
                let cl = 0.48 + 0.52 * (0.5 + 0.5 * (TAU * (0.85 * x + 0.22 * phase) + 0.7).sin());
                (palette_at(P, 0.6 * da + 0.4 * db), cl)
            }
            "comet-tail" => {
                let behind = wrap01(phase * 1.05 - x);
                let wave = if behind <= 0.62 { (1.0 - behind / 0.62).powf(2.2) } else { 0.0 };
                let crest = if behind <= 0.10 { smooth01(1.0 - behind / 0.10) } else { 0.0 };
                let c = Rgb {
                    r: byte(8.0 + 116.0 * wave + 116.0 * crest * 0.9),
                    g: byte(10.0 + 48.0 * wave + 191.0 * crest * 0.9),
                    b: byte(24.0 + 213.0 * wave + 18.0 * crest * 0.9),
                };
                (c, 1.0)
            }
            "ember-glow" => {
                const P: &[(u8, u8, u8)] = &[
                    (26, 4, 0), (92, 16, 0), (166, 36, 0),
                    (224, 72, 0), (255, 122, 26), (255, 179, 71),
                ];
                let p = phase * 0.45;
                let pulse = 0.45 + 0.55 * (0.5 - 0.5 * (TAU * p).cos());
                let glow = 0.5 + 0.5 * (TAU * (0.8 * x - 0.6 * p)).sin();
                (palette_at(P, clamp01(0.25 + 0.55 * glow + 0.2 * pulse)), 0.42 + 0.58 * pulse)
            }
            "crystal-rain" => {
                let b1 = wrap01(phase * 1.1 - x);
                let b2 = wrap01(phase * 1.1 - x + 0.5);
                let d1 = if b1 <= 0.36 { (1.0 - b1 / 0.36).powf(2.6) } else { 0.0 };
                let d2 = if b2 <= 0.36 { (1.0 - b2 / 0.36).powf(2.6) } else { 0.0 };
                let drop = d1.max(d2 * 0.82);
                let i1 = if b1 <= 0.08 { smooth01(1.0 - b1 / 0.08) } else { 0.0 };
                let i2 = if b2 <= 0.08 { smooth01(1.0 - b2 / 0.08) * 0.75 } else { 0.0 };
                let ice = i1.max(i2);
                let c = Rgb {
                    r: byte(6.0 + 119.0 * drop + 99.0 * ice * 0.85),
                    g: byte(17.0 + 194.0 * drop + 36.0 * ice * 0.85),
                    b: byte(38.0 + 214.0 * drop + 3.0 * ice * 0.85),
                };
                (c, 1.0)
            }
            "solar-flare" => {
                const P: &[(u8, u8, u8)] = &[
                    (46, 10, 0), (143, 37, 0), (230, 81, 0),
                    (255, 145, 0), (255, 214, 0), (255, 245, 157),
                ];
                let ridge = (0.5 + 0.5 * (TAU * (1.2 * x - 0.75 * phase)).sin()).powf(1.35);
                (palette_at(P, clamp01(0.1 + 0.9 * ridge)), 0.45 + 0.55 * ridge)
            }
            "forest-mist" => {
                const P: &[(u8, u8, u8)] = &[
                    (6, 31, 20), (13, 74, 46), (26, 127, 76),
                    (61, 184, 118), (122, 224, 160), (37, 111, 73),
                ];
                let p = phase * 0.35;
                let m1 = 0.5 + 0.5 * (TAU * (1.15 * x - 0.5 * p)).sin();
                let m2 = 0.5 + 0.5 * (TAU * (2.3 * x + 0.3 * p) + 1.8).sin();
                (palette_at(P, 0.65 * m1 + 0.35 * m2), 0.4 + 0.6 * (0.55 + 0.45 * m1))
            }
            "velvet-night" => {
                const P: &[(u8, u8, u8)] = &[
                    (7, 6, 26), (20, 16, 66), (42, 29, 110),
                    (69, 44, 158), (30, 58, 138), (49, 46, 129),
                ];
                let p = phase * 0.25;
                let drift = 0.5 + 0.5 * (TAU * (0.9 * x + 0.4 * p)).sin();
                let shimmer = 0.5 + 0.5 * (TAU * (1.7 * x - 0.3 * p) + 1.2).cos();
                (palette_at(P, 0.7 * drift + 0.3 * shimmer), 0.38 + 0.42 * drift)
            }
            _ => (Rgb { r: 0, g: 0, b: 0 }, 0.0),
        };
        out.push(scale(c, env * bright));
    }
    out
}
