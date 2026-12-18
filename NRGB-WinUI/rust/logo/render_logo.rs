mod logo { include!("nrgb_logo_lib.rs"); }
fn main(){ let rgba=logo::render_nrgb_logo_rgba(1440,630); std::fs::write("nrgb-logo.rgba",&rgba).unwrap(); println!(r#"wrote {}"#,rgba.len()); }