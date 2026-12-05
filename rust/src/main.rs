//! Noclip Protocol on the Rust Hearth Engine: walk Level 0. Starts in the spawn room (the first base), facing the
//! most open way, with Level 0 built round you as you go.
//!
//! `noclip-protocol [--seed N]`

use glam::Vec3;
use hearth_game::{FirstPerson, Game, View, Walker};
use hearth_physics::{Body, Shape, ShapeKind};
use hearth_world::Transform;
use noclip_protocol::level0::{self, Settings};
use noclip_protocol::stream::{self, Level0Stream};

fn main() {
    let mut settings = Settings::default();
    let args: Vec<String> = std::env::args().collect();
    if let Some(i) = args.iter().position(|a| a == "--seed") {
        settings.seed = args.get(i + 1).and_then(|s| s.parse().ok()).unwrap_or(1);
    }
    let mut game = Game::new("Noclip Protocol");
    {
        let env = game.world.resource_mut::<hearth_game::Environment>().expect("Game::new adds the environment");
        env.sky = None;
        env.ambient = [0.02, 0.018, 0.012];
        env.clear = [0.0, 0.0, 0.0, 1.0];
    }
    let spawn = level0::spawn_point(&settings);
    let yaw = level0::openest_yaw(&settings, spawn[0], spawn[1]).to_degrees();
    game.world.insert_resource(Level0Stream::new(settings));
    game.update.add("level 0 streaming", stream::system);

    let player = game.world.spawn_named("Player", Transform::at(Vec3::new(spawn[0], spawn[1], 1.0)));
    game.world.insert(player, Body::Moved);
    game.world.insert(player, Shape::new(ShapeKind::Capsule { half_height: 0.55, radius: 0.3 }));
    game.world.insert(player, Walker::default());
    game.world.insert(player, FirstPerson { yaw, ..FirstPerson::default() });
    let eyes = game.world.spawn_named("Eyes", Transform::at(Vec3::new(0.0, 0.0, 0.7)));
    game.world.insert(eyes, View { fov: 75.0, near: 0.05, far: 200.0 });
    let _ = game.world.set_parent(eyes, Some(player));
    // The first chunks before the first frame, so you never start in the void.
    for _ in 0..10 {
        stream::system(&mut game.world);
    }

    let window = hearth_game::window::Settings { capture_mouse: true, ..Default::default() };
    if let Err(why) = hearth_game::window::run(game, window, |_, _, _| {}) {
        eprintln!("Noclip Protocol couldn't start: {why}");
        std::process::exit(1);
    }
}
