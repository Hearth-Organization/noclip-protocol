//! Sounds: the game's own files (Assets/Sounds), the events that play them, and the footsteps (a port of
//! Gem/Source/Player/FootstepsComponent: a step every 1.6 m walking, 2.1 m sprinting, a thud on landing).

use std::path::{Path, PathBuf};

use glam::Vec3;
use hearth_audio::events::{play_later, SoundEvent};
use hearth_audio::{Audio, Emitter};
use kira::backend::Backend;
use hearth_game::FirstPerson;
use hearth_world::{Time, Transform, World};

/// Percent of full volume (MiniAudio's SetVolumePercentage) in decibels.
pub fn percent_db(p: f32) -> f32 {
    20.0 * (p.max(0.01) / 100.0).log10()
}

/// The game's sound files: `Assets/Sounds` beside the game, or found going up from where it runs.
pub fn sounds_folder() -> Option<PathBuf> {
    let mut starts: Vec<PathBuf> = Vec::new();
    if let Ok(exe) = std::env::current_exe() {
        starts.extend(exe.parent().map(Path::to_path_buf));
    }
    starts.extend(std::env::current_dir().ok());
    for start in starts {
        let mut at = Some(start.as_path());
        while let Some(dir) = at {
            let candidate = dir.join("Assets/Sounds");
            if candidate.is_dir() {
                return Some(candidate);
            }
            at = dir.parent();
        }
    }
    None
}

/// Every event the game plays: name, files (from the sounds folder), volume in decibels, range in metres.
pub fn events() -> Vec<SoundEvent> {
    let step = |name: &str, percent: f32| SoundEvent {
        name: name.into(),
        sounds: (1..=4).map(|i| format!("Level0/step_carpet_{i}.wav")).collect(),
        // a little volume variation: 0.85 to 1.15 of the step's own
        volume: [percent_db(percent * 0.85), percent_db(percent * 1.15)],
        pitch: [0.96, 1.04],
        range: 25.0,
        ..SoundEvent::default()
    };
    vec![
        step("step_walk", 55.0),
        step("step_sprint", 80.0),
        SoundEvent { name: "step_land".into(), sounds: vec!["Level0/step_carpet_land.wav".into()], volume: [percent_db(80.0); 2], range: 25.0, ..SoundEvent::default() },
        SoundEvent { name: "light_crackle".into(), sounds: vec!["Level0/level0_zap.wav".into()], volume: [-6.0, -2.0], pitch: [0.9, 1.1], range: 12.0, ..SoundEvent::default() },
    ]
}

/// Loads the files the events use and adds the events; gives what couldn't be found (the game still runs, quieter).
pub fn load<B: Backend>(audio: &mut Audio<B>) -> Vec<String> {
    let Some(folder) = sounds_folder() else {
        return vec!["Assets/Sounds wasn't found next to the game: playing without sound effects".into()];
    };
    let mut notes = Vec::new();
    let mut files: Vec<String> = events().iter().flat_map(|e| e.sounds.clone()).collect();
    files.push("Level0/level0_hum.wav".into());
    files.push("Level0/level0_roomtone.wav".into());
    files.sort();
    files.dedup();
    for f in files {
        if let Err(why) = audio.load(&f, &folder.join(&f)) {
            notes.push(format!("{f}: {why}"));
        }
    }
    for e in events() {
        audio.add_event(e);
    }
    // the monsters' cries
    for e in crate::monster_world::sound_events() {
        for f in &e.sounds {
            if !audio.has(f) {
                if let Err(why) = audio.load(f, &folder.join(f)) {
                    notes.push(format!("{f}: {why}"));
                }
            }
        }
        audio.add_event(e);
    }
    notes
}

/// Level 0's fluorescent hum and room tone, everywhere (looping sounds on the player).
pub fn ambience() -> [Emitter; 2] {
    [
        Emitter { sound: "Level0/level0_hum.wav".into(), volume: -14.0, looping: true, range: 10_000.0, bus: "ambience".into() },
        Emitter { sound: "Level0/level0_roomtone.wav".into(), volume: -16.0, looping: true, range: 10_000.0, bus: "ambience".into() },
    ]
}

/// The footsteps' state.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Footsteps {
    last: Option<Vec3>,
    distance: f32,
    fall_speed: f32,
    airborne: bool,
    speed_smooth: f32,
    still_time: f32,
    vertical_smooth: f32,
    pub steps: u32,
}

pub const WALK_STRIDE: f32 = 1.6;
pub const SPRINT_STRIDE: f32 = 2.1;
pub const SPRINT_SPEED: f32 = 4.8;
pub const LAND_SPEED: f32 = 4.0;

impl Footsteps {
    /// One frame (FootstepsComponent::OnTick): gives the event to play, if any.
    pub fn step(&mut self, position: Vec3, dt: f32) -> Option<&'static str> {
        if dt <= 0.0 {
            return None;
        }
        let Some(last) = self.last.replace(position) else { return None };
        let moved = position - last;
        if moved.length_squared() > 4.0 {
            self.distance = 0.0; // teleports aren't steps
            return None;
        }
        let vertical = moved.z / dt;
        self.vertical_smooth += (vertical - self.vertical_smooth) * (dt * 8.0).min(1.0);
        if self.vertical_smooth.abs() > 1.5 {
            self.fall_speed = self.fall_speed.max(-vertical);
            self.airborne = true;
            return None;
        }
        let mut play = None;
        if self.airborne {
            self.airborne = false;
            if self.fall_speed >= LAND_SPEED {
                play = Some("step_land");
                self.distance = 0.0;
            }
            self.fall_speed = 0.0;
        }
        let step = moved.truncate().length();
        self.speed_smooth += (step / dt - self.speed_smooth) * (dt * 10.0).min(1.0);
        if step < 0.0005 {
            self.still_time += dt;
        } else {
            self.still_time = 0.0;
        }
        if self.still_time > 0.2 || (step < 0.0005 && self.speed_smooth < 0.3) {
            self.distance = self.distance.min(WALK_STRIDE * 0.5);
            return play;
        }
        let sprinting = self.speed_smooth > SPRINT_SPEED;
        let stride = if sprinting { SPRINT_STRIDE } else { WALK_STRIDE };
        self.distance += step;
        if self.distance >= stride {
            self.distance -= stride;
            self.steps += 1;
            play = Some(if sprinting { "step_sprint" } else { "step_walk" });
        }
        play
    }
}

/// The `footsteps` system (and the lights' crackles).
pub fn system(w: &mut World) {
    let dt = w.resource::<Time>().map(|t| t.delta).unwrap_or(0.0);
    let Some(at) = w.query::<FirstPerson>().map(|(e, _)| e).next().and_then(|e| w.get::<Transform>(e)).map(|t| t.translation) else { return };
    if w.resource::<Footsteps>().is_none() {
        w.insert_resource(Footsteps::default());
    }
    let play = w.resource_mut::<Footsteps>().and_then(|f| f.step(at, dt));
    if let Some(event) = play {
        play_later(w, event, at);
    }
    let crackles = w.resource::<crate::lights::Crackles>().map(|c| c.0.clone()).unwrap_or_default();
    for c in crackles {
        play_later(w, "light_crackle", c);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_step_every_stride_walking_longer_strides_sprinting_and_a_thud_on_landing() {
        let mut f = Footsteps::default();
        let dt = 1.0 / 60.0;
        let mut p = Vec3::new(0.0, 0.0, 0.9);
        let mut walk = 0;
        f.step(p, dt);
        for _ in 0..(10 * 60) {
            p.y += 3.5 * dt;
            if f.step(p, dt) == Some("step_walk") {
                walk += 1;
            }
        }
        // 35 m at 1.6 m a stride, the first after half a stride.
        assert!((21..=23).contains(&walk), "{walk}");
        let mut sprint = 0;
        for _ in 0..(10 * 60) {
            p.y += 6.0 * dt;
            if f.step(p, dt) == Some("step_sprint") {
                sprint += 1;
            }
        }
        assert!((26..=30).contains(&sprint), "60 m at 2.1 m: {sprint}");
        // A fall at over 4 m/s, then landing.
        let mut v = 0.0;
        let mut landed = false;
        for _ in 0..60 {
            v += 15.0 * dt;
            p.z -= v * dt;
            f.step(p, dt);
        }
        // the smoothed fall settles over a few frames, as in the C++ game
        for _ in 0..40 {
            landed |= f.step(p, dt) == Some("step_land");
        }
        assert!(landed);
        // A teleport isn't a step.
        assert_eq!(f.step(p + Vec3::new(100.0, 0.0, 0.0), dt), None);
        assert!((percent_db(100.0)).abs() < 1e-5 && (percent_db(50.0) + 6.02).abs() < 0.01);
    }
}
