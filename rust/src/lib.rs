//! Noclip Protocol on the Rust Hearth Engine. The O3DE game (Gem/Source) moves over part by part, each part an exact
//! port so the same seed makes the same world as the C++ game:
//!
//! 1. `level0`: the endless, chunked, deterministic Level 0 layout (Gem/Source/Level/Level0Layout).
//! 2. `stream`: the chunks built into the world around the player and taken away behind them
//!    (Gem/Source/Level/EndlessLevelComponent).
//! 3. The player: walking, sprinting, jumping and the flashlight (Gem/Source/Player), on hearth-game's FirstPerson.

pub mod base;
pub mod base_catalog;
pub mod hud;
pub mod hud_icons;
pub mod level0;
pub mod monster_world;
pub mod monsters;
pub mod lights;
pub mod player;
pub mod random;
pub mod sounds;
pub mod stream;

use glam::Vec3;
use hearth_game::{FirstPerson, Game, View, Walker};
use hearth_physics::{Body, Shape, ShapeKind};
use hearth_world::{Entity, Transform};

/// The game, ready to play: Level 0 round the spawn room, the player standing in it facing the most open way. Gives
/// the game and the player.
pub fn new_game(settings: level0::Settings) -> (Game, Entity) {
    let mut game = Game::new("Noclip Protocol");
    if let Some(env) = game.world.resource_mut::<hearth_game::Environment>() {
        env.sky = None;
        // Level 0's yellow glow everywhere (the C++ game has Atom's bounced light; this stands in for it)
        env.ambient = [0.16, 0.13, 0.07];
        env.clear = [0.0, 0.0, 0.0, 1.0];
    }
    let spawn = level0::spawn_point(&settings);
    let yaw = level0::openest_yaw(&settings, spawn[0], spawn[1]).to_degrees();
    game.world.insert_resource(stream::Level0Stream::new(settings));
    game.update.add("level 0 streaming", stream::system);
    game.update.add("player", player::system);
    game.update.add("failing lights", lights::system);
    game.update.add("footsteps", sounds::system);
    game.update.add("monster spawner", monster_world::spawner_system);
    game.update.add("monsters", monster_world::system);
    game.update.add("monster looks", monster_world::looks_system);
    game.world.insert_resource(monster_world::CurrentLevel::default());
    game.world.insert_resource(hud::Hud::default());
    game.add_ui("hud", hud::draw);
    if let Some(input) = game.world.resource_mut::<hearth_game::Input>() {
        player::bind_controls(input);
    }

    let player = game.world.spawn_named("Player", Transform::at(Vec3::new(spawn[0], spawn[1], 1.0)));
    game.world.insert(player, Body::Moved);
    game.world.insert(player, Shape::new(ShapeKind::Capsule { half_height: 0.55, radius: 0.3 }));
    game.world.insert(player, Walker { jump_speed: 4.5, gravity: 15.0, ..Walker::default() });
    // The C++ FirstPersonController's numbers: walk 3.5 m/s, sprint 6, jump 4.5, gravity 15.
    game.world.insert(player, FirstPerson { yaw, speed: 3.5, sprint_speed: 6.0, ..FirstPerson::default() });
    let eyes = game.world.spawn_named("Eyes", Transform::at(Vec3::new(0.0, 0.0, 0.7)));
    game.world.insert(eyes, View { fov: 75.0, near: 0.05, far: 200.0 });
    let _ = game.world.set_parent(eyes, Some(player));
    player::add_beam(&mut game.world, eyes);
    for (i, sound) in sounds::ambience().into_iter().enumerate() {
        let e = game.world.spawn_named(if i == 0 { "Hum" } else { "Room tone" }, Transform::default());
        game.world.insert(e, sound);
        let _ = game.world.set_parent(e, Some(player));
    }
    // The first chunks before the first frame, so you never start in the void.
    for _ in 0..10 {
        stream::system(&mut game.world);
    }
    (game, player)
}
