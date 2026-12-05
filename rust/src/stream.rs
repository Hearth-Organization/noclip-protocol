//! Level 0 built into the world round the player, a chunk at a time, and taken away behind them (the C++ game's
//! EndlessLevelComponent). Each chunk's walls, pillars and slabs are solid boxes (a 1 m cube scaled, so physics and
//! the picture agree), its lights ceiling panels: working ones shine, flickering ones flicker, dead ones are dark.

use std::collections::HashMap;

use glam::Vec3;
use hearth_game::{BasicShape, FirstPerson, Lamp, Primitive};
use hearth_physics::{Body, Shape, ShapeKind};
use hearth_world::{Entity, Transform, World};

use crate::level0::{self, Box3, ChunkLayout, LightState, Settings};
use crate::lights::FailingLight;

/// A ceiling light's brightness.
pub const LAMP: f32 = 14.0;
/// A lit panel's glow.
pub const GLOW: [f32; 3] = [4.0, 3.8, 3.2];

/// Level 0's colours (linear): the yellow wallpaper, the damp carpet, the ceiling tiles.
pub const WALLPAPER: [f32; 4] = [0.62, 0.52, 0.22, 1.0];
pub const CARPET: [f32; 4] = [0.36, 0.29, 0.14, 1.0];
pub const CEILING: [f32; 4] = [0.70, 0.67, 0.52, 1.0];
pub const FRAME: [f32; 4] = [0.75, 0.55, 0.05, 1.0];

/// The streaming state (a world resource).
pub struct Level0Stream {
    pub settings: Settings,
    /// Chunks built this many chunks round the player's (2: a 5 x 5 square, 120 m across).
    pub keep: i32,
    /// Built chunks and what each added.
    pub chunks: HashMap<(i32, i32), Vec<Entity>>,
    /// Each built chunk's lights that are on: x, y and whether it flickers (the C++ m_litLights, z < 0 flickering).
    pub lit: HashMap<(i32, i32), Vec<(f32, f32, bool)>>,
}

impl Level0Stream {
    pub fn new(settings: Settings) -> Level0Stream {
        Level0Stream { settings, keep: 2, chunks: HashMap::new(), lit: HashMap::new() }
    }
}

fn solid(w: &mut World, name: &str, b: &Box3, color: [f32; 4], roughness: f32) -> Entity {
    let e = w.spawn_named(name, Transform { translation: Vec3::from(b.c), scale: Vec3::from(b.s), ..Transform::default() });
    w.insert(e, Primitive { color, roughness, ..Primitive::new(BasicShape::Cube) });
    w.insert(e, Body::Fixed);
    w.insert(e, Shape::new(ShapeKind::Box { half: Vec3::splat(0.5) }));
    e
}

/// Adds one chunk's things to the world; gives them.
pub fn build_chunk(w: &mut World, l: &ChunkLayout) -> Vec<Entity> {
    let mut out = Vec::new();
    for b in &l.walls {
        out.push(solid(w, "Wall", b, WALLPAPER, 0.85));
    }
    for b in &l.pillars {
        out.push(solid(w, "Pillar", b, WALLPAPER, 0.85));
    }
    if let Some(b) = &l.floor {
        out.push(solid(w, "Carpet", b, CARPET, 0.95));
    }
    if let Some(b) = &l.ceiling {
        out.push(solid(w, "Ceiling", b, CEILING, 0.9));
    }
    for b in &l.frames {
        out.push(solid(w, "Breach frame", b, FRAME, 0.5));
    }
    for (i, light) in l.lights.iter().enumerate() {
        // The panel (a thin glowing box) and its light on separate entities: a lamp mustn't be scaled.
        let lit = light.state != LightState::Dead;
        let glow = if lit { GLOW } else { [0.0; 3] };
        let panel = w.spawn_named("Ceiling panel", Transform { translation: Vec3::new(light.at[0], light.at[1], light.at[2] - 0.01), scale: Vec3::new(0.6, 0.6, 0.02), ..Transform::default() });
        w.insert(panel, Primitive { color: [0.9, 0.9, 0.85, 1.0], emissive: glow, ..Primitive::new(BasicShape::Cube) });
        out.push(panel);
        if lit {
            let e = w.spawn_named("Ceiling light", Transform::at(Vec3::new(light.at[0], light.at[1], light.at[2] - 0.05)));
            w.insert(e, Lamp { color: [1.0, 0.93, 0.75], intensity: LAMP, range: 9.0, cone: None, shadows: false, size: 0.6, length: 0.0, width: 0.0 });
            if matches!(light.state, LightState::Flickering | LightState::Dying) {
                let seed = level0::hash(0xF11C, l.chunk[0] as i64, l.chunk[1] as i64, i as i64, 0);
                w.insert(e, FailingLight::new(seed, light.state == LightState::Dying, LAMP, glow).with_panel(panel));
            }
            out.push(e);
        }
    }
    out
}

/// Where the player is (the first FirstPerson), if there's one.
fn player_at(w: &World) -> Option<Vec3> {
    let e = w.query::<FirstPerson>().map(|(e, _)| e).next()?;
    w.get::<Transform>(e).map(|t| t.translation)
}

/// The `level 0 streaming` system: builds the chunks round the player, nearest first (at most a few a frame, so
/// walking never stutters), and takes away the ones left behind.
pub fn system(w: &mut World) {
    let Some(p) = player_at(w) else { return };
    let Some(stream) = w.resource::<Level0Stream>() else { return };
    let s = stream.settings.clone();
    let keep = stream.keep;
    let (cx, cy) = level0::world_to_chunk(&s, p.x, p.y);
    let mut wanted: Vec<(i32, i32)> = Vec::new();
    for x in cx - keep..=cx + keep {
        for y in cy - keep..=cy + keep {
            if !stream.chunks.contains_key(&(x, y)) {
                wanted.push((x, y));
            }
        }
    }
    wanted.sort_by_key(|&(x, y)| (x - cx).abs().max((y - cy).abs()));
    // One ring further than built before taking away, so walking along an edge doesn't build and take away each step.
    let gone: Vec<(i32, i32)> = stream.chunks.keys().copied().filter(|&(x, y)| (x - cx).abs() > keep + 1 || (y - cy).abs() > keep + 1).collect();
    for key in gone {
        let things = w.resource_mut::<Level0Stream>().and_then(|st| {
            st.lit.remove(&key);
            st.chunks.remove(&key)
        }).unwrap_or_default();
        for e in things {
            w.despawn(e);
        }
    }
    for key in wanted.into_iter().take(3) {
        let layout = level0::generate_chunk(&s, key.0, key.1, 0);
        let things = build_chunk(w, &layout);
        let lit = layout.lights.iter().filter(|l| l.state != LightState::Dead).map(|l| (l.at[0], l.at[1], l.state == LightState::Flickering)).collect();
        if let Some(st) = w.resource_mut::<Level0Stream>() {
            st.chunks.insert(key, things);
            st.lit.insert(key, lit);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn chunks_are_built_round_the_player_and_taken_away_behind() {
        let mut w = World::new();
        w.insert_resource(Level0Stream::new(Settings::default()));
        let player = w.spawn_named("Player", Transform::at(Vec3::new(2.0, 2.0, 0.9)));
        w.insert(player, FirstPerson::default());
        for _ in 0..20 {
            system(&mut w);
        }
        let built = |w: &World| w.resource::<Level0Stream>().unwrap().chunks.len();
        assert_eq!(built(&w), 25, "a 5 x 5 square round the spawn");
        let walls = w.query::<Body>().count();
        assert!(walls > 25 * 10, "solid walls, pillars and slabs: {walls}");
        // Walk 10 chunks east: the old ones go, new ones come.
        w.get_mut::<Transform>(player).unwrap().translation.x += 240.0;
        for _ in 0..20 {
            system(&mut w);
        }
        assert_eq!(built(&w), 25);
        assert!(w.resource::<Level0Stream>().unwrap().chunks.keys().all(|&(x, _)| x >= 8), "only chunks round the player");
        assert!(w.query::<Body>().count() < walls * 2, "taken away behind");
        // The same chunk built again is the same.
        let a = level0::generate_chunk(&Settings::default(), 10, 0, 0);
        let mut w2 = World::new();
        assert_eq!(build_chunk(&mut w2, &a).len(), build_chunk(&mut World::new(), &a).len());
    }
}
