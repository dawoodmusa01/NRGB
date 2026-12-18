//! Standalone Rust renderer for the exact N/RGB logo:
//! - Dark navy-purple background + soft radial violet center glow
//! - Black Italic "N" (violet gradient) + "/" (slate-lavender) + "RGB" (crisp white)
//! - Tracked "UNIFIED LIGHTING CONTROL" tagline with fading left/right hairlines
//! Zero external dependencies (pure `std`).

#[derive(Debug, Clone, Copy)]
struct Vec2 {
    x: f32,
    y: f32,
}

impl Vec2 {
    const fn new(x: f32, y: f32) -> Self {
        Self { x, y }
    }
}

#[inline]
fn lerp(a: f32, b: f32, t: f32) -> f32 {
    a + (b - a) * t
}

#[inline]
fn smoothstep(e0: f32, e1: f32, x: f32) -> f32 {
    let t = ((x - e0) / (e1 - e0)).clamp(0.0, 1.0);
    t * t * (3.0 - 2.0 * t)
}

#[inline]
fn blend_over(dst: &mut [u8], sr: f32, sg: f32, sb: f32, sa: f32) {
    let sa = sa.clamp(0.0, 1.0);
    if sa <= 0.0 {
        return;
    }
    let inv = 1.0 - sa;
    dst[0] = (sr * sa + dst[0] as f32 * inv).round().clamp(0.0, 255.0) as u8;
    dst[1] = (sg * sa + dst[1] as f32 * inv).round().clamp(0.0, 255.0) as u8;
    dst[2] = (sb * sa + dst[2] as f32 * inv).round().clamp(0.0, 255.0) as u8;
    dst[3] = ((sa + (dst[3] as f32 / 255.0) * inv) * 255.0)
        .round()
        .clamp(0.0, 255.0) as u8;
}

/// Signed distance to an axis-aligned box centered at `(cx, cy)` with half-size `(hw, hh)`.
#[inline]
fn sd_box(px: f32, py: f32, cx: f32, cy: f32, hw: f32, hh: f32) -> f32 {
    let dx = (px - cx).abs() - hw;
    let dy = (py - cy).abs() - hh;
    let out = (dx.max(0.0) * dx.max(0.0) + dy.max(0.0) * dy.max(0.0)).sqrt();
    out + dx.max(dy).min(0.0)
}

/// Signed distance to a rounded box.
#[inline]
fn sd_rbox(px: f32, py: f32, x0: f32, y0: f32, x1: f32, y1: f32, r: f32) -> f32 {
    let cx = (x0 + x1) * 0.5;
    let cy = (y0 + y1) * 0.5;
    let hw = (x1 - x0) * 0.5 - r;
    let hh = (y1 - y0) * 0.5 - r;
    sd_box(px, py, cx, cy, hw.max(0.0), hh.max(0.0)) - r
}

/// Signed distance to a line segment AB with thickness `2 * r`.
#[inline]
fn sd_segment(p: Vec2, a: Vec2, b: Vec2, r: f32) -> f32 {
    let pax = p.x - a.x;
    let pay = p.y - a.y;
    let bax = b.x - a.x;
    let bay = b.y - a.y;
    let denom = (bax * bax + bay * bay).max(1e-6);
    let h = ((pax * bax + pay * bay) / denom).clamp(0.0, 1.0);
    let dx = pax - bax * h;
    let dy = pay - bay * h;
    (dx * dx + dy * dy).sqrt() - r
}

#[inline]
fn sd_sub(d1: f32, d2: f32) -> f32 {
    d1.max(-d2)
}

/// Evaluates normalized SDF for Black Italic 'N' in [0..1] x [0..1].
fn sd_glyph_n(x: f32, y: f32) -> f32 {
    let p = Vec2::new(x, y);
    let left = sd_rbox(x, y, 0.00, 0.00, 0.27, 1.00, 0.015);
    let right = sd_rbox(x, y, 0.67, 0.00, 0.94, 1.00, 0.015);
    let diag = sd_segment(p, Vec2::new(0.14, 0.08), Vec2::new(0.80, 0.92), 0.13);
    let box_clip = sd_rbox(x, y, 0.00, 0.00, 0.94, 1.00, 0.01);
    left.min(right).min(diag.max(box_clip))
}

/// Evaluates normalized SDF for '/' (slightly taller top & bottom).
fn sd_glyph_slash(x: f32, y: f32) -> f32 {
    let p = Vec2::new(x, y);
    let bar = sd_segment(p, Vec2::new(0.18, -0.06), Vec2::new(0.18, 1.13), 0.095);
    let clip = sd_rbox(x, y, -0.02, -0.06, 0.38, 1.13, 0.01);
    bar.max(clip)
}

/// Evaluates normalized SDF for Black Italic 'R'.
fn sd_glyph_r(x: f32, y: f32) -> f32 {
    let p = Vec2::new(x, y);
    let stem = sd_rbox(x, y, 0.00, 0.00, 0.28, 1.00, 0.015);
    let bowl_outer = sd_rbox(x, y, 0.00, 0.00, 0.88, 0.58, 0.25);
    let bowl_inner = sd_rbox(x, y, 0.28, 0.20, 0.59, 0.39, 0.08);
    let bowl = sd_sub(bowl_outer, bowl_inner);
    let leg = sd_segment(p, Vec2::new(0.47, 0.49), Vec2::new(0.78, 0.93), 0.145);
    let clip = sd_rbox(x, y, 0.00, 0.00, 0.93, 1.00, 0.01);
    stem.min(bowl).min(leg.max(clip))
}

/// Evaluates normalized SDF for Black Italic 'G'.
fn sd_glyph_g(x: f32, y: f32) -> f32 {
    let outer = sd_rbox(x, y, 0.00, 0.00, 0.92, 1.00, 0.36);
    let inner = sd_rbox(x, y, 0.26, 0.21, 0.67, 0.79, 0.15);
    let ring = sd_sub(outer, inner);
    // Cut open the upper-right gap
    let cut = sd_rbox(x, y, 0.54, 0.24, 0.98, 0.46, 0.0);
    let c_shape = sd_sub(ring, cut);
    let crossbar = sd_rbox(x, y, 0.47, 0.46, 0.92, 0.66, 0.015);
    let right_leg = sd_rbox(x, y, 0.67, 0.46, 0.92, 1.00, 0.02);
    c_shape.min(crossbar).min(right_leg)
}

/// Evaluates normalized SDF for Black Italic 'B'.
fn sd_glyph_b(x: f32, y: f32) -> f32 {
    let stem = sd_rbox(x, y, 0.00, 0.00, 0.28, 1.00, 0.015);
    let top_out = sd_rbox(x, y, 0.00, 0.00, 0.84, 0.53, 0.23);
    let top_in = sd_rbox(x, y, 0.28, 0.18, 0.57, 0.37, 0.07);
    let bot_out = sd_rbox(x, y, 0.00, 0.44, 0.90, 1.00, 0.25);
    let bot_in = sd_rbox(x, y, 0.28, 0.61, 0.61, 0.82, 0.08);
    stem.min(sd_sub(top_out, top_in)).min(sd_sub(bot_out, bot_in))
}

fn tagline_glyph_5x7(ch: char) -> [u8; 7] {
    match ch {
        'U' => [0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b01110],
        'N' => [0b10001, 0b11001, 0b10101, 0b10011, 0b10001, 0b10001, 0b10001],
        'I' => [0b01110, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b01110],
        'F' => [0b11111, 0b10000, 0b10000, 0b11110, 0b10000, 0b10000, 0b10000],
        'E' => [0b11111, 0b10000, 0b10000, 0b11110, 0b10000, 0b10000, 0b11111],
        'D' => [0b11110, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b11110],
        'L' => [0b10000, 0b10000, 0b10000, 0b10000, 0b10000, 0b10000, 0b11111],
        'G' => [0b01110, 0b10001, 0b10000, 0b10111, 0b10001, 0b10001, 0b01110],
        'H' => [0b10001, 0b10001, 0b10001, 0b11111, 0b10001, 0b10001, 0b10001],
        'T' => [0b11111, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100],
        'C' => [0b01110, 0b10001, 0b10000, 0b10000, 0b10000, 0b10001, 0b01110],
        'O' => [0b01110, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b01110],
        'R' => [0b11110, 0b10001, 0b10001, 0b11110, 0b10100, 0b10010, 0b10001],
        _ => [0; 7],
    }
}

fn draw_tracked_tagline(
    buf: &mut [u8],
    w: usize,
    h: usize,
    cx: f32,
    y0: i32,
    scale: i32,
    tracking: i32,
    text: &str,
) {
    let char_w = 5 * scale + tracking;
    let total_w = (text.chars().count() as i32) * char_w - tracking;
    let start_x = (cx - total_w as f32 * 0.5).round() as i32;

    for (idx, ch) in text.chars().enumerate() {
        let gx = start_x + (idx as i32) * char_w;
        let rows = tagline_glyph_5x7(ch);
        for (ry, &bits) in rows.iter().enumerate() {
            for rx in 0..5 {
                if (bits >> (4 - rx)) & 1 == 1 {
                    for sy in 0..scale {
                        for sx in 0..scale {
                            let px = gx + (rx as i32) * scale + sx;
                            let py = y0 + (ry as i32) * scale + sy;
                            if px >= 0 && py >= 0 && (px as usize) < w && (py as usize) < h {
                                let p_idx = (py as usize * w + px as usize) * 4;
                                blend_over(&mut buf[p_idx..p_idx + 4], 144.0, 150.0, 186.0, 0.90);
                            }
                        }
                    }
                }
            }
        }
    }

    // Left and right fading violet hairlines
    let line_y = y0 + (7 * scale) / 2;
    let line_len = (total_w as f32 * 0.16).max(20.0) as i32;
    let gap = (total_w as f32 * 0.05).max(10.0) as i32;
    if line_y >= 0 && (line_y as usize) < h {
        for i in 0..line_len {
            let t = i as f32 / line_len as f32;
            let a = t * 0.55;
            let lx = start_x - gap - line_len + i;
            let rx = start_x + total_w + gap + line_len - 1 - i;
            for x in [lx, rx] {
                if x >= 0 && (x as usize) < w {
                    let p_idx = (line_y as usize * w + x as usize) * 4;
                    blend_over(&mut buf[p_idx..p_idx + 4], 139.0, 92.0, 246.0, a);
                }
            }
        }
    }
}

/// Renders the exact N/RGB logo into an RGBA8 buffer (`width * height * 4`).
/// Recommended size: `480 x 210`.
pub fn render_nrgb_logo_rgba(width: u32, height: u32) -> Vec<u8> {
    let w = width as usize;
    let h = height as usize;
    let mut buf = vec![0u8; w * h * 4];

    let cx = width as f32 * 0.5;
    let logo_cy = height as f32 * 0.43;
    let glyph_h = height as f32 * 0.36;
    let italic_shear = 0.25; // Black Italic forward slant

    // Horizontal layout centered on cx: [N] [gap] [/] [gap] [R] [G] [B]
    let n_x = cx - glyph_h * 2.15;
    let slash_x = cx - glyph_h * 1.18;
    let r_x = cx - glyph_h * 0.62;
    let g_x = cx + glyph_h * 0.34;
    let b_x = cx + glyph_h * 1.32;
    let top_y = logo_cy - glyph_h * 0.5;

    let aa = 1.15 / glyph_h;

    for y in 0..h {
        let py = y as f32 + 0.5;
        let ny = (py - top_y) / glyph_h;

        for x in 0..w {
            let px = x as f32 + 0.5;
            let idx = (y * w + x) * 4;
            let px_out = &mut buf[idx..idx + 4];

            // 1. Deep dark navy-purple background + soft radial violet glow behind logo
            let rx = (px - cx) / (width as f32 * 0.46);
            let ry = (py - logo_cy) / (height as f32 * 0.52);
            let rad = (1.0 - (rx * rx + ry * ry)).clamp(0.0, 1.0).powf(1.5);
            px_out[0] = lerp(13.0, 38.0, rad).round() as u8;
            px_out[1] = lerp(15.0, 27.0, rad).round() as u8;
            px_out[2] = lerp(36.0, 88.0, rad).round() as u8;
            px_out[3] = 255;

            // Italic un-sheared local coordinates (top leans right)
            let shear_offset = (1.0 - ny) * italic_shear;

            // 'N' (Purple gradient #A78BFA -> #7C3AED)
            let dn = sd_glyph_n((px - n_x) / glyph_h - shear_offset, ny);
            if dn < aa {
                let cov = smoothstep(aa, -aa, dn);
                let g_t = ((px - n_x) / glyph_h * 0.5 + ny * 0.5).clamp(0.0, 1.0);
                let r = lerp(167.0, 124.0, g_t);
                let g = lerp(139.0, 58.0, g_t);
                let b = lerp(250.0, 237.0, g_t);
                blend_over(px_out, r, g, b, cov);
            }

            // '/' (Slate-lavender #75799E)
            let ds = sd_glyph_slash((px - slash_x) / glyph_h - shear_offset, ny);
            if ds < aa {
                let cov = smoothstep(aa, -aa, ds);
                blend_over(px_out, 117.0, 121.0, 158.0, cov);
            }

            // 'R', 'G', 'B' (Crisp near-white #F4F6FC)
            let dr = sd_glyph_r((px - r_x) / glyph_h - shear_offset, ny);
            let dg = sd_glyph_g((px - g_x) / glyph_h - shear_offset, ny);
            let db = sd_glyph_b((px - b_x) / glyph_h - shear_offset, ny);
            let d_rgb = dr.min(dg).min(db);
            if d_rgb < aa {
                let cov = smoothstep(aa, -aa, d_rgb);
                blend_over(px_out, 244.0, 246.0, 252.0, cov);
            }
        }
    }

    // 2. "UNIFIED LIGHTING CONTROL" + fading side hairlines
    let scale = ((height as f32 / 190.0).round() as i32).max(1);
    let tracking = (3 * scale).max(2);
    let tag_y = (logo_cy + glyph_h * 0.80).round() as i32;
    draw_tracked_tagline(
        &mut buf,
        w,
        h,
        cx,
        tag_y,
        scale,
        tracking,
        "UNIFIED LIGHTING CONTROL",
    );

    buf
}

fn main() {
    let w = 480;
    let h = 210;
    let rgba = render_nrgb_logo_rgba(w, h);
    assert_eq!(rgba.len(), (w * h * 4) as usize);
    println!("Rendered {}x{} ({} bytes RGBA8) N/RGB logo.", w, h, rgba.len());
}
