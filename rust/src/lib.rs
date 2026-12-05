//! Noclip Protocol on the Rust Hearth Engine. The O3DE game (Gem/Source) moves over part by part, each part an exact
//! port so the same seed makes the same world as the C++ game:
//!
//! 1. `level0`: the endless, chunked, deterministic Level 0 layout (Gem/Source/Level/Level0Layout).
//! 2. `stream`: the chunks built into the world around the player and taken away behind them
//!    (Gem/Source/Level/EndlessLevelComponent).
//! 3. The player: walking, sprinting, jumping and the flashlight (Gem/Source/Player), on hearth-game's FirstPerson.

pub mod level0;
pub mod stream;
