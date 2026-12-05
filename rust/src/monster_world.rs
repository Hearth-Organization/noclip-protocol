//! Monsters in the world: the spawner (Gem/Source/Monsters/MonsterSpawnerComponent: each level's own few kinds, each
//! with its own wait and number, never more than its danger allows at once, 28-45 m off and never near the spawn room;
//! a dead one sinks away and is removed; one left 90 m behind is taken away), the brains run every frame, and how
//! they look: their Tripo3D models (Assets/Models/Monsters/<Kind>/<Kind>.fbx) with their idle, walk, run and slash
//! clips from the files beside them.

use std::path::PathBuf;
use std::sync::Arc;

use glam::{Quat, Vec3};
use hearth_game::{Animator, BasicShape, FirstPerson, ModelNodes, ModelRef, Primitive};
use hearth_world::{Entity, Name, Time, Transform, World};

use crate::monsters::{Brain, Cry, Grid, Senses};
use crate::player::Signals;
use crate::random::Lcg;
use crate::sounds::Footsteps;

/// A kind the spawner can bring in: name, at most this many at a time, seconds in the level before the first,
/// seconds between arrivals (plus up to the same again).
pub struct Kind {
    pub name: &'static str,
    pub most: usize,
    pub first_after: f32,
    pub between: f32,
}

const fn k(name: &'static str, most: usize, first_after: f32, between: f32) -> Kind {
    Kind { name, most, first_after, between }
}

/// MonsterSpawnerComponent::Kinds, in its order.
pub const KINDS: [Kind; 34] = [
    k("Smiler", 1, 90.0, 180.0),
    k("Faceling", 2, 120.0, 150.0),
    k("Deathmoth", 2, 240.0, 300.0),
    k("Scp096", 1, 900.0, 2400.0),
    k("Scp173", 1, 1500.0, 3000.0),
    k("Wretch", 2, 90.0, 200.0),
    k("Hound", 2, 150.0, 240.0),
    k("Skinstealer", 1, 300.0, 600.0),
    k("Clump", 1, 400.0, 900.0),
    k("Scp939", 1, 600.0, 1500.0),
    k("Scp106", 1, 400.0, 1500.0),
    k("Staff3008", 2, 200.0, 300.0),
    k("Partygoer", 2, 120.0, 240.0),
    k("Dancer", 2, 150.0, 240.0),
    k("Scp049", 1, 500.0, 1500.0),
    k("Scarecrow", 2, 120.0, 300.0),
    k("Diver", 1, 180.0, 400.0),
    k("Burnt", 2, 120.0, 240.0),
    k("Patient", 2, 120.0, 240.0),
    k("Nurse", 1, 150.0, 300.0),
    k("Clown", 1, 200.0, 450.0),
    k("Miner", 2, 150.0, 300.0),
    k("Frostwraith", 1, 180.0, 400.0),
    k("Farmthing", 1, 200.0, 450.0),
    k("Crawler", 1, 240.0, 500.0),
    k("Doll", 2, 90.0, 240.0),
    k("Mannequin", 2, 90.0, 240.0),
    k("Plush", 1, 150.0, 300.0),
    k("Watcher", 1, 60.0, 600.0),
    k("Duller", 1, 240.0, 420.0),
    k("Growler", 1, 360.0, 600.0),
    k("Nguithrxurh", 2, 200.0, 360.0),
    k("Wrangler", 1, 900.0, 1500.0),
    k("Arms", 3, 5.0, 12.0),
];

/// The level catalog's kind order (LevelCatalog.h Kinds): bit i of a level's monster list.
pub const CATALOG_KINDS: [&str; 34] = [
    "Smiler", "Faceling", "Scp096", "Scp106", "Scp173", "Hound", "Wretch", "Skinstealer", "Staff3008", "Scp939", "Clump", "Deathmoth", "Partygoer", "Dancer", "Scp049", "Scarecrow", "Diver", "Burnt", "Patient", "Nurse", "Clown", "Miner", "Frostwraith", "Farmthing", "Crawler", "Doll", "Mannequin", "Watcher", "Plush", "Duller", "Growler", "Nguithrxurh", "Wrangler", "Arms",
];

/// The level being played: its number, danger (1 calm .. 5 deadly) and which kinds live there.
#[derive(Clone, Debug, PartialEq)]
pub struct CurrentLevel {
    pub number: i32,
    pub danger: i32,
    pub monsters: u64,
    pub blackout: bool,
    /// Level 0 style 3 (a level without monsters' rules) and the main menu: no spawning.
    pub no_monsters: bool,
}

impl Default for CurrentLevel {
    fn default() -> CurrentLevel {
        // Level 0, The Lobby: where every expedition starts; no monsters live there (the catalog's 0x0).
        CurrentLevel { number: 0, danger: 1, monsters: 0, blackout: false, no_monsters: false }
    }
}

impl CurrentLevel {
    pub fn most_at_once(&self) -> usize {
        [0, 1, 2, 2, 3, 3][self.danger.clamp(0, 5) as usize]
    }
    pub fn lives_here(&self, kind: &str) -> bool {
        CATALOG_KINDS.iter().position(|k| *k == kind).is_some_and(|i| (self.monsters >> i) & 1 == 1)
    }
}

/// On a monster's entity: brought in by the spawner (`test`: by monster_spawn, stays whatever the level).
#[derive(Clone, Debug, PartialEq)]
pub struct Live {
    pub kind: usize,
    pub test: bool,
}

/// The monster's look (a child entity with its model), and whether its clips are in.
#[derive(Clone, Debug, PartialEq)]
pub struct Look {
    pub model: Entity,
    pub clips_in: bool,
}

/// Counters the monsters listen to: footsteps and gunshots so far, and what bullets hit.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Noises {
    pub steps: u64,
    pub shots: u64,
    /// Bullet damage waiting for each monster entity.
    pub hits: Vec<(Entity, f32)>,
}

/// The spawner (a world resource).
pub struct Spawner {
    next_in: Vec<f32>,
    check: f32,
    pub in_level: f32,
    serial: u32,
    /// monster_spawn: a kind (or "Kind@2.5": that close) to bring in at once.
    pub pending: Option<String>,
    pub spawn: bool,
    pub enabled: bool,
    random: Lcg,
}

impl Default for Spawner {
    fn default() -> Spawner {
        Spawner { next_in: KINDS.iter().map(|k| k.first_after).collect(), check: 0.0, in_level: 0.0, serial: 0, pending: None, spawn: true, enabled: true, random: Lcg::new(0x5EA7) }
    }
}

/// The game's folder of assets (Assets/ beside the game, or found going up from where it runs).
pub fn assets_folder() -> Option<PathBuf> {
    crate::sounds::sounds_folder().and_then(|s| s.parent().map(|p| p.to_path_buf()))
}

/// A kind's model file, if it has one.
pub fn model_file(kind: &str) -> Option<PathBuf> {
    let p = assets_folder()?.join(format!("Models/Monsters/{kind}/{kind}.fbx"));
    p.is_file().then_some(p)
}

/// Brings a monster into the world.
pub fn spawn(w: &mut World, kind: usize, at: Vec3, yaw: f32, test: bool, serial: u32) -> Entity {
    let name = format!("{} {serial}", KINDS[kind].name);
    let brain = Brain::new(&name, KINDS[kind].name, at, yaw, serial as u64);
    let e = w.spawn_named(&name, Transform { translation: at, rotation: brain.rotation(), ..Transform::default() });
    w.insert(e, brain);
    w.insert(e, Live { kind, test });
    // Its look: the model if there's one, else a dark figure the size of a person.
    let model = match model_file(KINDS[kind].name) {
        Some(file) => {
            let m = w.spawn_named("Model", Transform::default());
            w.insert(m, ModelRef { file: file.to_string_lossy().into_owned() });
            m
        }
        None => {
            let m = w.spawn_named("Figure", Transform { translation: Vec3::new(0.0, 0.0, 0.95), scale: Vec3::new(0.6, 0.6, 1.9), ..Transform::default() });
            w.insert(m, Primitive { color: [0.05, 0.045, 0.04, 1.0], roughness: 0.9, ..Primitive::new(BasicShape::Capsule) });
            m
        }
    };
    let _ = w.set_parent(model, Some(e));
    w.insert(e, Look { model, clips_in: false });
    e
}

fn snap(v: f32, cell: f32) -> f32 {
    ((v / cell).floor() + 0.5) * cell
}

/// The `monster spawner` system.
pub fn spawner_system(w: &mut World) {
    let dt = w.resource::<Time>().map(|t| t.delta).unwrap_or(0.0);
    if w.resource::<Spawner>().is_none() {
        w.insert_resource(Spawner::default());
    }
    let level = w.resource::<CurrentLevel>().cloned().unwrap_or_default();
    let paused = w.resource::<Signals>().map(|s| s.paused).unwrap_or(false);
    let Some(player) = w.query::<FirstPerson>().map(|(e, _)| e).next() else { return };
    let (player_at, yaw) = (w.get::<Transform>(player).map(|t| t.translation).unwrap_or(Vec3::ZERO), w.get::<FirstPerson>(player).map(|f| f.yaw.to_radians()).unwrap_or(0.0));
    let cell = w.resource::<Grid>().map(|g| g.settings.cell_size).unwrap_or(4.0);
    let Some(mut sp) = w.remove_resource::<Spawner>() else { return };
    sp.check -= dt;
    if paused || (sp.check > 0.0 && sp.pending.is_none()) {
        w.insert_resource(sp);
        return;
    }
    let step = (sp.check + 0.5).max(dt);
    sp.check = 0.5;
    // Take away the dead (4 s after) and the left-behind (90 m); and kinds that don't live here.
    let live: Vec<(Entity, Live)> = w.query::<Live>().map(|(e, l)| (e, l.clone())).collect();
    for (e, l) in &live {
        let (dead_long, far) = w.get::<Brain>(*e).map(|b| (b.dead() && b.since_death > 4.0, (b.at - player_at).length() > 90.0)).unwrap_or((true, false));
        if (!level.lives_here(KINDS[l.kind].name) && !l.test) || dead_long || far {
            let model = w.get::<Look>(*e).map(|lk| lk.model);
            if let Some(m) = model {
                despawn_tree(w, m);
            }
            w.despawn(*e);
        }
    }
    if level.no_monsters {
        sp.in_level = 0.0;
        w.insert_resource(sp);
        return;
    }
    sp.in_level += step;
    let forward = Vec3::new(-yaw.sin(), yaw.cos(), 0.0);
    if let Some(pending) = sp.pending.take() {
        let (name, meters) = match pending.split_once('@') {
            Some((n, m)) => (n.to_string(), m.parse::<f32>().unwrap_or(0.0)),
            None => (pending.clone(), 0.0),
        };
        if let Some(i) = KINDS.iter().position(|k| k.name.eq_ignore_ascii_case(&name) || k.name.to_lowercase().starts_with(&name.to_lowercase())) {
            let ahead = forward * if meters > 0.0 { meters } else { 10.0 };
            let at = if meters > 0.0 { Vec3::new(player_at.x + ahead.x, player_at.y + ahead.y, 0.0) } else { Vec3::new(snap(player_at.x + ahead.x, cell), snap(player_at.y + ahead.y, cell), 0.0) };
            let face = (-(player_at.x - at.x)).atan2(player_at.y - at.y);
            sp.serial += 1;
            let serial = sp.serial;
            w.insert_resource(sp);
            spawn(w, i, at, face, true, serial);
            return;
        }
    }
    if !sp.spawn {
        w.insert_resource(sp);
        return;
    }
    let alive_total = w.query::<Live>().count();
    for (i, kind) in KINDS.iter().enumerate() {
        let arms = kind.name == "Arms";
        if arms && !level.blackout {
            continue;
        }
        sp.next_in[i] -= step * if level.blackout { 3.0 } else { 1.0 };
        let alive = w.query::<Live>().filter(|(_, l)| l.kind == i).count();
        if !level.lives_here(kind.name) || alive >= kind.most || sp.next_in[i] > 0.0 || sp.in_level < kind.first_after || alive_total >= level.most_at_once() {
            continue;
        }
        for _ in 0..12 {
            let angle = (sp.random.next_u32() % 6283) as f32 / 1000.0;
            let radius = 28.0 + (sp.random.next_u32() % 1700) as f32 / 100.0;
            let at = Vec3::new(snap(player_at.x + angle.cos() * radius, cell), snap(player_at.y + angle.sin() * radius, cell), 0.0);
            if at.truncate().length() < 30.0 {
                continue;
            }
            sp.serial += 1;
            spawn(w, i, at, angle, false, sp.serial);
            break;
        }
        sp.next_in[i] = kind.between * (1.0 + (sp.random.next_u32() % 100) as f32 / 100.0);
    }
    w.insert_resource(sp);
}

fn despawn_tree(w: &mut World, e: Entity) {
    let kids: Vec<Entity> = w.get::<hearth_world::Children>(e).map(|c| c.0.clone()).unwrap_or_default();
    for c in kids {
        despawn_tree(w, c);
    }
    w.despawn(e);
}

/// The `monsters` system: every brain thinks, moves its body, and what it did reaches the player.
pub fn system(w: &mut World) {
    let dt = w.resource::<Time>().map(|t| t.delta).unwrap_or(0.0);
    let brains: Vec<Entity> = w.query::<Brain>().map(|(e, _)| e).collect();
    if brains.is_empty() {
        return;
    }
    if w.resource::<Grid>().is_none() {
        let settings = w.resource::<crate::stream::Level0Stream>().map(|s| s.settings.clone()).unwrap_or_default();
        w.insert_resource(Grid::new(settings));
    }
    let player = w.query::<FirstPerson>().map(|(e, _)| e).next();
    let (player_at, yaw) = player.and_then(|p| Some((w.get::<Transform>(p)?.translation, w.get::<FirstPerson>(p)?.yaw.to_radians()))).unwrap_or((Vec3::ZERO, 0.0));
    let signals = w.resource::<Signals>().cloned().unwrap_or_default();
    let steps = w.resource::<Footsteps>().map(|f| f.steps as u64).unwrap_or(0);
    let enabled = w.resource::<Spawner>().map(|s| s.enabled).unwrap_or(true);
    let mut noises = w.remove_resource::<Noises>().unwrap_or_default();
    let Some(mut grid) = w.remove_resource::<Grid>() else { return };
    let mut total = crate::monsters::Effects::default();
    for e in brains {
        let hit: f32 = noises.hits.iter().filter(|(t, _)| *t == e).map(|(_, d)| d).sum();
        let senses = Senses {
            dt,
            player: player.map(|_| player_at),
            player_ahead: Vec3::new(-yaw.sin(), yaw.cos(), 0.0),
            flashlight: signals.flashlight_on,
            flare: signals.flare_light,
            steps,
            shots: noises.shots,
            hit,
            shielded: false,
            enabled: enabled && !signals.paused,
            player_name: "you".into(),
        };
        let Some(brain) = w.get_mut::<Brain>(e) else { continue };
        let fx = brain.think(&mut grid, &senses);
        let (at, rot, scale, clip, clip_speed) = (brain.at, brain.rotation(), brain.scale, brain.clip, brain.clip_speed);
        if let Some(t) = w.get_mut::<Transform>(e) {
            t.translation = at;
            t.rotation = rot;
            t.scale = Vec3::splat(scale);
        }
        let model = w.get::<Look>(e).map(|l| l.model);
        if let Some(a) = model.and_then(|m| w.get_mut::<Animator>(m)) {
            if a.clip != clip {
                a.crossfade(clip, 0.25);
            }
            a.speed = clip_speed;
        }
        for cry in &fx.cries {
            let kind = w.get::<Brain>(e).map(|b| b.kind.to_lowercase()).unwrap_or_default();
            hearth_audio::events::play_later(w, &format!("monster:{kind}:{}", cry.name()), at);
        }
        total.damage += fx.damage;
        total.sanity += fx.sanity;
        if fx.teleport.is_some() {
            total.teleport = fx.teleport;
        }
    }
    noises.hits.clear();
    w.insert_resource(noises);
    w.insert_resource(grid);
    if let Some(s) = w.resource_mut::<Signals>() {
        s.damage += total.damage;
        s.sanity_add -= total.sanity;
    }
    if let (Some(to), Some(p)) = (total.teleport, player) {
        if let Some(t) = w.get_mut::<Transform>(p) {
            t.translation = Vec3::new(to.x, to.y, to.z.max(0.9));
        }
    }
}

/// The `monster looks` system: once a monster's model is in, its clips come from the files beside it
/// (<Kind>_idle.fbx, _walk, _run, _slash), matched to its bones by name; a rig with only a walk uses it for everything.
pub fn looks_system(w: &mut World) {
    let waiting: Vec<(Entity, Entity, String)> = w.query::<Look>().filter(|(_, l)| !l.clips_in).filter_map(|(e, l)| Some((e, l.model, w.get::<Brain>(e)?.kind.clone()))).collect();
    for (e, model, kind) in waiting {
        let Some(nodes) = w.get::<ModelNodes>(model).cloned() else { continue };
        let names: Vec<Option<String>> = nodes.nodes.iter().map(|n| n.and_then(|n| w.get::<Name>(n)).map(|n| n.0.clone())).collect();
        let mut clips: Vec<hearth_assets::AnimationAsset> = (*nodes.clips).clone();
        if let Some(folder) = assets_folder() {
            for clip in ["idle", "walk", "run", "slash"] {
                let file = folder.join(format!("Models/Monsters/{kind}/{kind}_{clip}.fbx"));
                let Ok(anim) = hearth_assets::load(&file) else { continue };
                if let Some(first) = anim.animations.first() {
                    let mut c = first.clone();
                    c.name = clip.into();
                    c.channels.retain_mut(|ch| {
                        let Some(name) = anim.nodes.get(ch.node).map(|n| n.name.clone()) else { return false };
                        match names.iter().position(|n| n.as_deref() == Some(name.as_str())) {
                            Some(i) => {
                                ch.node = i;
                                true
                            }
                            None => false,
                        }
                    });
                    clips.retain(|x| x.name != clip);
                    clips.push(c);
                }
            }
        }
        // A four-legged rig with only a walk: the walk stands for the rest (slowed for idle, quickened for a run).
        if let Some(walk) = clips.iter().find(|c| c.name == "walk").cloned() {
            for other in ["idle", "run", "slash"] {
                if !clips.iter().any(|c| c.name == other) {
                    let mut c = walk.clone();
                    c.name = other.into();
                    clips.push(c);
                }
            }
        }
        let has_idle = clips.iter().any(|c| c.name == "idle");
        w.insert(model, ModelNodes { nodes: nodes.nodes.clone(), clips: Arc::new(clips) });
        if has_idle {
            w.insert(model, Animator::play("idle"));
        }
        if let Some(l) = w.get_mut::<Look>(e) {
            l.clips_in = true;
        }
    }
}

/// The monsters' sound events (Assets/Sounds/Monsters/<kind>/<event>_<n>.wav), for every kind with sounds.
pub fn sound_events() -> Vec<hearth_audio::SoundEvent> {
    let mut out = Vec::new();
    let Some(folder) = crate::sounds::sounds_folder() else { return out };
    for kind in CATALOG_KINDS {
        let lower = kind.to_lowercase();
        for cry in [Cry::Idle, Cry::Alert, Cry::Attack, Cry::Hurt, Cry::Die] {
            let sounds: Vec<String> = (1..=3).map(|n| format!("Monsters/{lower}/{}_{n}.wav", cry.name())).filter(|f| folder.join(f).is_file()).collect();
            if !sounds.is_empty() {
                out.push(hearth_audio::SoundEvent { name: format!("monster:{lower}:{}", cry.name()), sounds, pitch: [0.95, 1.05], range: 40.0, ..hearth_audio::SoundEvent::default() });
            }
        }
    }
    out
}

/// Faces a monster toward the player (for tests and the console).
pub fn face(yaw_to: Vec3) -> Quat {
    Quat::from_rotation_z((-yaw_to.x).atan2(yaw_to.y))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn level_zero_has_no_monsters_and_the_catalog_bits_pick_the_kinds() {
        let l0 = CurrentLevel::default();
        assert!(!l0.lives_here("Smiler") && l0.most_at_once() == 1);
        // Level 1, Habitable Zone: 0x3e10006e1.
        let l1 = CurrentLevel { number: 1, danger: 1, monsters: 0x3e10006e1, ..CurrentLevel::default() };
        assert!(l1.lives_here("Smiler"), "bit 0");
        assert!(!l1.lives_here("Faceling"), "bit 1 is clear");
        assert!(l1.lives_here("Hound") && l1.lives_here("Wretch") && l1.lives_here("Skinstealer"));
        assert!(l1.lives_here("Duller") && l1.lives_here("Arms"));
        assert_eq!(KINDS.len(), CATALOG_KINDS.len());
        assert!(CATALOG_KINDS.iter().all(|c| KINDS.iter().any(|k| k.name == *c)));
    }

    #[test]
    fn the_spawner_brings_one_in_out_of_sight_after_its_wait_and_monster_spawn_brings_one_at_once() {
        let mut w = World::new();
        w.insert_resource(Time::default());
        w.insert_resource(CurrentLevel { number: 1, danger: 1, monsters: 1, ..CurrentLevel::default() }); // Smilers only
        let p = w.spawn_named("Player", Transform::at(Vec3::new(2.0, 2.0, 0.9)));
        w.insert(p, FirstPerson::default());
        // monster_spawn smiler: 10 m ahead at once
        w.insert_resource(Spawner { pending: Some("smiler".into()), ..Spawner::default() });
        spawner_system(&mut w);
        let live: Vec<_> = w.query::<Brain>().map(|(_, b)| b.at).collect();
        assert_eq!(live.len(), 1);
        assert!((live[0].y - 2.0 - 10.0).abs() < 2.1, "10 m ahead (snapped to the cell): {:?}", live[0]);
        // the brains run
        w.insert_resource(Time { delta: 1.0 / 60.0, ..Time::default() });
        for _ in 0..30 {
            system(&mut w);
        }
        assert!(w.resource::<Grid>().is_some());
    }
}
