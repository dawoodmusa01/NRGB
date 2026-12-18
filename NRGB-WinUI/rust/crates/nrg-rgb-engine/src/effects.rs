#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct RgbColor {
    pub r: u8,
    pub g: u8,
    pub b: u8,
}

impl RgbColor {
    pub const fn new(r: u8, g: u8, b: u8) -> Self {
        Self { r, g, b }
    }

    pub fn scale(self, brightness_pct: u8) -> Self {
        let b = brightness_pct.min(100) as u16;
        Self {
            r: ((self.r as u16 * b) / 100) as u8,
            g: ((self.g as u16 * b) / 100) as u8,
            b: ((self.b as u16 * b) / 100) as u8,
        }
    }

    pub fn lerp(a: Self, b: Self, t: f32) -> Self {
        let t = t.clamp(0.0, 1.0);
        Self {
            r: (a.r as f32 + (b.r as f32 - a.r as f32) * t).round() as u8,
            g: (a.g as f32 + (b.g as f32 - a.g as f32) * t).round() as u8,
            b: (a.b as f32 + (b.b as f32 - a.b as f32) * t).round() as u8,
        }
    }
}

pub fn hsv_to_rgb(h_deg: f32, s: f32, v: f32) -> RgbColor {
    let h = ((h_deg % 360.0) + 360.0) % 360.0;
    let s = s.clamp(0.0, 1.0);
    let v = v.clamp(0.0, 1.0);
    let c = v * s;
    let x = c * (1.0 - ((h / 60.0) % 2.0 - 1.0).abs());
    let m = v - c;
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
        ((r1 + m) * 255.0).round() as u8,
        ((g1 + m) * 255.0).round() as u8,
        ((b1 + m) * 255.0).round() as u8,
    )
}

#[repr(i32)]
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum EffectDirection {
    Forward = 0,
    Reverse = 1,
    CenterOut = 2,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct EffectDescriptor {
    pub id: &'static str,
    pub display_name: &'static str,
    pub is_extended: bool,
    pub uses_direction: bool,
}

/// Exact 9 core effects (EffectRegistry.cs) + 5 extended effects (LightingEngineV2.cs) = 14 total.
pub const ALL_EFFECTS: [EffectDescriptor; 14] = [
    // 9 Core Effects
    EffectDescriptor { id: "rainbow", display_name: "Rainbow Wave", is_extended: false, uses_direction: true },
    EffectDescriptor { id: "static", display_name: "Static", is_extended: false, uses_direction: false },
    EffectDescriptor { id: "breathing", display_name: "Breathing", is_extended: false, uses_direction: false },
    EffectDescriptor { id: "spectrum-cycle", display_name: "Spectrum Cycle", is_extended: false, uses_direction: false },
    EffectDescriptor { id: "comet", display_name: "Comet", is_extended: false, uses_direction: true },
    EffectDescriptor { id: "aurora", display_name: "Aurora", is_extended: false, uses_direction: true },
    EffectDescriptor { id: "plasma", display_name: "Plasma", is_extended: false, uses_direction: false },
    EffectDescriptor { id: "fire", display_name: "Fire", is_extended: false, uses_direction: false },
    EffectDescriptor { id: "ocean", display_name: "Ocean", is_extended: false, uses_direction: false },
    // 5 Extended Effects
    EffectDescriptor { id: "colour-wave", display_name: "Colour Wave", is_extended: true, uses_direction: true },
    EffectDescriptor { id: "colour-chase", display_name: "Colour Chase", is_extended: true, uses_direction: true },
    EffectDescriptor { id: "pulse", display_name: "Pulse", is_extended: true, uses_direction: false },
    EffectDescriptor { id: "strobe", display_name: "Strobe", is_extended: true, uses_direction: false },
    EffectDescriptor { id: "reactive", display_name: "Reactive", is_extended: true, uses_direction: false },
];

#[derive(Debug, Clone, PartialEq)]
pub struct EffectParams {
    pub effect_id: String,
    pub primary: RgbColor,
    pub secondary: RgbColor,
    pub brightness: u8,
    pub speed: u8,
    pub direction: EffectDirection,
    pub phase_ms: u64,
    pub led_count: usize,
}

impl Default for EffectParams {
    fn default() -> Self {
        Self {
            effect_id: "static".into(),
            primary: RgbColor::new(139, 92, 246),   // NRGB dark-purple accent
            secondary: RgbColor::new(56, 189, 248), // Cyan complement
            brightness: 80,
            speed: 50,
            direction: EffectDirection::Forward,
            phase_ms: 0,
            led_count: 16,
        }
    }
}

pub struct RgbEffectRegistry;

impl RgbEffectRegistry {
    pub fn find(effect_id: &str) -> Option<&'static EffectDescriptor> {
        let norm = effect_id.trim().to_ascii_lowercase();
        let canonical = match norm.as_str() {
            "wave" | "rainbow-wave" | "rainbowwave" => "rainbow",
            "solid" | "fixed" => "static",
            "spectrumcycle" => "spectrum-cycle",
            "colourwave" | "color-wave" => "colour-wave",
            "colourchase" | "color-chase" => "colour-chase",
            other => other,
        };
        ALL_EFFECTS.iter().find(|e| e.id == canonical)
    }
}

pub struct RgbEffectExecutor;

impl RgbEffectExecutor {
    /// Deterministic preview/frame calculation for all 14 effects.
    /// Calculating colors never performs a hardware write.
    pub fn compute_frame(params: &EffectParams) -> Result<Vec<RgbColor>, &'static str> {
        let desc = RgbEffectRegistry::find(&params.effect_id)
            .ok_or("Unknown RGB effect ID.")?;
        if params.led_count == 0 || params.led_count > 1024 {
            return Err("LED count must be between 1 and 1024.");
        }
        let speed_factor = (params.speed.clamp(1, 100) as f32) / 50.0;
        let t = (params.phase_ms as f32 / 1000.0) * speed_factor;
        let n = params.led_count;
        let mut out = Vec::with_capacity(n);

        for i in 0..n {
            let pos = match params.direction {
                EffectDirection::Forward => i as f32 / n.max(1) as f32,
                EffectDirection::Reverse => (n - 1 - i) as f32 / n.max(1) as f32,
                EffectDirection::CenterOut => {
                    let mid = (n as f32 - 1.0) / 2.0;
                    ((i as f32 - mid).abs() / mid.max(1.0)).clamp(0.0, 1.0)
                }
            };

            let raw = match desc.id {
                "static" => params.primary,
                "breathing" => {
                    let wave = 0.5 - 0.5 * (t * std::f32::consts::TAU).cos();
                    RgbColor::lerp(RgbColor::new(0, 0, 0), params.primary, wave)
                }
                "spectrum-cycle" => hsv_to_rgb((t * 60.0) % 360.0, 1.0, 1.0),
                "rainbow" => hsv_to_rgb((pos * 360.0 + t * 90.0) % 360.0, 1.0, 1.0),
                "comet" => {
                    let head = (t * 0.8) % 1.0;
                    let dist = (head - pos).rem_euclid(1.0);
                    let tail = (1.0 - dist * 3.0).clamp(0.0, 1.0);
                    RgbColor::lerp(RgbColor::new(0, 0, 0), params.primary, tail)
                }
                "colour-wave" => {
                    let phase = (pos + t * 0.4).rem_euclid(1.0);
                    let blend = 0.5 - 0.5 * (phase * std::f32::consts::TAU).cos();
                    RgbColor::lerp(params.primary, params.secondary, blend)
                }
                "aurora" => {
                    let s = 0.5 + 0.5 * ((pos * 4.0 + t).sin());
                    RgbColor::lerp(RgbColor::new(16, 185, 129), RgbColor::new(139, 92, 246), s)
                }
                "plasma" => {
                    let s = 0.5 + 0.5 * ((pos * 6.0 + t * 1.5).sin() * (t + pos).cos());
                    RgbColor::lerp(params.primary, params.secondary, s)
                }
                "fire" => {
                    let flicker = 0.6 + 0.4 * ((pos * 8.0 + t * 5.0).sin().abs());
                    RgbColor::lerp(RgbColor::new(180, 30, 0), RgbColor::new(255, 165, 20), flicker)
                }
                "ocean" => {
                    let wave = 0.5 + 0.5 * ((pos * 3.0 + t).sin());
                    RgbColor::lerp(RgbColor::new(14, 116, 144), RgbColor::new(56, 189, 248), wave)
                }
                "colour-chase" => {
                    let active = ((t * n as f32) as usize) % n;
                    if i == active { params.primary } else { params.secondary.scale(20) }
                }
                "pulse" => {
                    let p = (1.0 - (t % 1.0)).powi(2);
                    RgbColor::lerp(RgbColor::new(0, 0, 0), params.primary, p)
                }
                "strobe" => {
                    if ((t * 6.0) as u64) % 2 == 0 { params.primary } else { RgbColor::new(0, 0, 0) }
                }
                "reactive" => {
                    let decay = (1.0 - (t % 1.0)).clamp(0.0, 1.0);
                    RgbColor::lerp(RgbColor::new(0, 0, 0), params.primary, decay)
                }
                _ => params.primary,
            };
            out.push(raw.scale(params.brightness));
        }
        Ok(out)
    }
}
