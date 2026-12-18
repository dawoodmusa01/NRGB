use nrg_backend::protocol::{handle_line, EngineState};
use std::io::{self, BufRead, Write};

fn main() {
    let stdin = io::stdin();
    let stdout = io::stdout();
    let mut out = stdout.lock();
    let mut state = EngineState::default();

    for line in stdin.lock().lines() {
        match line {
            Ok(text) => {
                if text.trim().is_empty() {
                    continue;
                }
                let reply = handle_line(&mut state, &text);
                if writeln!(out, "{}", reply).is_err() || out.flush().is_err() {
                    break;
                }
            }
            Err(err) => {
                eprintln!("[nrg-backend] stdin error: {}", err);
                break;
            }
        }
    }
}
