//! Noclip Protocol on the Rust Hearth Engine: walk Level 0. Starts in the spawn room (the first base), facing the
//! most open way, with Level 0 built round you as you go.
//!
//! `noclip-protocol [--seed N]`

use noclip_protocol::level0::Settings;

fn main() {
    let mut settings = Settings::default();
    let args: Vec<String> = std::env::args().collect();
    if let Some(i) = args.iter().position(|a| a == "--seed") {
        settings.seed = args.get(i + 1).and_then(|s| s.parse().ok()).unwrap_or(1);
    }
    let (game, _player) = noclip_protocol::new_game(settings);

    let window = hearth_game::Settings { capture_mouse: true, ..Default::default() };
    if let Err(why) = hearth_game::run(game, window, |g, _, audio| {
        if let Some(audio) = audio {
            for note in noclip_protocol::sounds::load(audio) {
                eprintln!("{note}");
                g.notes.push(note);
            }
        }
    }) {
        eprintln!("Noclip Protocol couldn't start: {why}");
        std::process::exit(1);
    }
}
