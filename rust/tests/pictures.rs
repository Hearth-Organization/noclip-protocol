//! Pictures of Level 0 on the Rust engine (target/renders/, uploaded by CI): the spawn room, and the halls after a
//! walk. Skipped without a graphics device unless HEARTH_NEED_GPU is set.

use hearth_render::Renderer;
use noclip_protocol::level0::Settings;

fn shot(name: &str, walk_seconds: u32, mock_hud: bool) {
    let (w, h) = (1280, 720);
    let mut r = match Renderer::headless(w, h) {
        Ok(r) => r,
        Err(e) => {
            assert!(std::env::var_os("HEARTH_NEED_GPU").is_none(), "{e}");
            return;
        }
    };
    let (mut g, player) = noclip_protocol::new_game(Settings::default());
    if let Some(h) = g.world.resource_mut::<noclip_protocol::hud::Hud>() {
        h.mock = mock_hud;
    }
    // Stand (fall onto the carpet), then walk forward if asked.
    for _ in 0..60 {
        g.tick(1.0 / 60.0);
    }
    if walk_seconds > 0 {
        g.input_mut().set(hearth_game::Control::Key(hearth_game::input::KeyCode::KeyW), true);
        for _ in 0..walk_seconds * 60 {
            g.tick(1.0 / 60.0);
        }
        g.input_mut().set(hearth_game::Control::Key(hearth_game::input::KeyCode::KeyW), false);
        for _ in 0..10 {
            g.tick(1.0 / 60.0);
        }
    }
    let at = g.world.get::<hearth_world::Transform>(player).unwrap().translation;
    assert!(at.z > 0.5 && at.z < 1.5, "{name}: standing on the carpet, not fallen through: {at:?}");
    hearth_game::resolve(&mut g.world, &mut r, std::path::Path::new("."));
    let img = hearth_game::ui::screenshot(&mut g, &mut r, 2).unwrap();
    let out = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join(format!("target/renders/{name}.png"));
    hearth_render::save_png(&out, &img, w, h).unwrap();
    let lit = img.chunks(4).filter(|p| p[0] as u32 + p[1] as u32 + p[2] as u32 > 60).count();
    println!("::notice::{name}: at {at:?}, {lit} lit pixels of {}", w * h);
    assert!(lit > (w * h / 20) as usize, "{name}: the lights light the room ({lit} lit pixels)");
}

#[test]
fn the_spawn_room() {
    shot("level0-spawn", 0, false);
}

#[test]
fn the_halls_after_a_walk() {
    shot("level0-walk", 4, false);
}

#[test]
fn the_hud_beside_its_mockup() {
    // Every part filled with the mockup's own values (PlayerHUD.dc.html), to compare against it.
    shot("hud-mock", 0, true);
}
