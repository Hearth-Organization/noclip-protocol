//! The player's vitals, flashlight and how lit they are: ports of Gem/Source/Player/PlayerVitalsComponent,
//! FlashlightComponent and EndlessLevelComponent's light measure, with the same numbers.
//!
//! The C++ game passes these through the settings registry (/NoclipProtocol/Player/...); here they're one world
//! resource, `Signals`, that every part reads and writes the same way.

use std::f32::consts::FRAC_PI_2;

use glam::{Quat, Vec3};
use hearth_game::{Control, FirstPerson, Input, Lamp, PadButton};
use hearth_world::{Entity, Time, Transform, World};

use crate::stream::Level0Stream;

/// What the parts tell each other (the C++ /NoclipProtocol/Player/* and /NoclipProtocol/Paused keys).
#[derive(Clone, Debug, PartialEq)]
pub struct Signals {
    pub paused: bool,
    pub sprinting: bool,
    pub exhausted: bool,
    pub flashlight_on: bool,
    /// How lit the player is, 0 (pitch dark) to 1.
    pub light: f32,
    /// A burning flare's light on the player.
    pub flare_light: f32,
    /// Health to take away (cleared when taken).
    pub damage: f32,
    /// Sanity to add (Almond Water; cleared when added).
    pub sanity_add: f32,
    /// A level's own starting sanity, once (-1: none).
    pub sanity_start: f32,
    pub respawn: bool,
    pub dead: bool,
    /// The Foundation beacon is up: light restores sanity past 80%.
    pub has_base: bool,
    pub flashlight_refill: bool,
    /// Testing and filming: hits land but health never drops below 15% (the C++ player_god).
    pub god: bool,
}

impl Default for Signals {
    fn default() -> Signals {
        Signals { paused: false, sprinting: false, exhausted: false, flashlight_on: false, light: 1.0, flare_light: 0.0, damage: 0.0, sanity_add: 0.0, sanity_start: -1.0, respawn: false, dead: false, has_base: false, flashlight_refill: false, god: false }
    }
}

/// Health, stamina and sanity (0..1), shown on the HUD.
#[derive(Clone, Debug, PartialEq)]
pub struct Vitals {
    pub health: f32,
    pub stamina: f32,
    pub sanity: f32,
    pub exhausted: bool,
    /// Film grain (follows sanity: none above 60%, up to 0.3 at none left).
    pub grain: f32,
    pub stamina_drain: f32,
    pub stamina_regen: f32,
    pub sanity_dark_drain: f32,
    pub sanity_light_regen: f32,
}

impl Default for Vitals {
    fn default() -> Vitals {
        Vitals { health: 1.0, stamina: 1.0, sanity: 1.0, exhausted: false, grain: 0.0, stamina_drain: 0.12, stamina_regen: 0.08, sanity_dark_drain: 0.006, sanity_light_regen: 0.004 }
    }
}

impl Vitals {
    /// One step (PlayerVitalsComponent::OnTick).
    pub fn step(&mut self, s: &mut Signals, dt: f32) {
        if dt <= 0.0 {
            return;
        }
        if s.sanity_start >= 0.0 {
            self.sanity = s.sanity_start.clamp(0.0, 1.0);
            s.sanity_start = -1.0;
        }
        self.grain = 0.3 * ((0.6 - self.sanity) / 0.6).clamp(0.0, 1.0);
        if s.sanity_add != 0.0 {
            self.sanity = (self.sanity + s.sanity_add).clamp(0.0, 1.0);
            s.sanity_add = 0.0;
        }
        if s.paused {
            return;
        }
        if s.respawn {
            // The next agent: fresh, a little shaken.
            s.respawn = false;
            self.health = 1.0;
            self.stamina = 1.0;
            self.exhausted = false;
            self.sanity = 0.75;
            s.damage = 0.0;
        }
        if s.dead {
            s.damage = 0.0;
            self.health = 0.0;
            return;
        }
        if s.damage != 0.0 {
            self.health = (self.health - s.damage).clamp(0.0, 1.0);
            if s.god {
                self.health = self.health.max(0.15);
            }
            s.damage = 0.0;
        }
        if s.sprinting && !self.exhausted {
            self.stamina -= self.stamina_drain * dt;
            if self.stamina <= 0.0 {
                self.stamina = 0.0;
                self.exhausted = true;
            }
        } else {
            self.stamina = (self.stamina + self.stamina_regen * dt).min(1.0);
            if self.exhausted && self.stamina >= 0.25 {
                self.exhausted = false;
            }
        }
        s.exhausted = self.exhausted;
        // The dark eats at you; light (not the flashlight) slowly gives it back, to 80% without a base.
        let dark = 1.0 - s.light.clamp(0.0, 1.0);
        if dark > 0.6 && !s.flashlight_on {
            self.sanity -= self.sanity_dark_drain * (dark - 0.6) / 0.4 * dt;
        } else if dark < 0.3 {
            let cap = if s.has_base { 1.0 } else { 0.8 };
            if self.sanity < cap {
                self.sanity = (self.sanity + self.sanity_light_regen * dt).min(cap);
            }
        }
        self.sanity = self.sanity.clamp(0.0, 1.0);
    }
}

/// The hand-held flashlight: F (or the pad's Up) switches it; a battery that lasts 3 minutes; below 15% it flickers
/// more and more until it dies.
#[derive(Clone, Debug, PartialEq)]
pub struct Flashlight {
    pub capacity: f32,
    pub battery: f32,
    pub low: f32,
    pub switched_on: bool,
    /// The beam is lit this frame.
    pub visible: bool,
    flicker_timer: f32,
    /// The C++ shared SimpleLcgRandom(1337) (one per flashlight here; there's one flashlight).
    random: crate::random::Lcg,
}

impl Default for Flashlight {
    fn default() -> Flashlight {
        Flashlight { capacity: 180.0, battery: 180.0, low: 0.15, switched_on: false, visible: false, flicker_timer: 0.0, random: crate::random::Lcg::new(1337) }
    }
}

impl Flashlight {
    pub fn fraction(&self) -> f32 {
        if self.capacity > 0.0 { self.battery / self.capacity } else { 0.0 }
    }

    pub fn add_battery(&mut self, seconds: f32) {
        self.battery = (self.battery + seconds).min(self.capacity);
    }

    fn random_float(&mut self) -> f32 {
        self.random.float()
    }

    /// One step (FlashlightComponent::OnTick); `toggle`: F was pressed.
    pub fn step(&mut self, s: &mut Signals, toggle: bool, dt: f32) {
        if toggle {
            self.switched_on = !self.switched_on; // a dead flashlight just clicks
        }
        if s.flashlight_refill {
            s.flashlight_refill = false;
            self.battery = self.capacity;
        }
        s.flashlight_on = self.switched_on && self.battery > 0.0;
        if !self.switched_on || self.battery <= 0.0 {
            self.visible = false;
            return;
        }
        self.battery = (self.battery - dt).max(0.0);
        if self.fraction() >= self.low {
            self.visible = true;
            return;
        }
        self.flicker_timer -= dt;
        if self.flicker_timer <= 0.0 {
            let emptiness = 1.0 - self.fraction() / self.low.max(0.001);
            let on = self.random_float() > emptiness * 0.6;
            self.visible = on;
            self.flicker_timer = if on { 0.05 + self.random_float() * 0.6 } else { 0.03 + self.random_float() * 0.15 };
        }
    }
}

/// The flashlight's beam (a child of the eyes).
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Beam;

/// The beam's lamp (FlashlightComponent: intensity 450 lux-ish in Atom, reach 30 m, 13° and 30° shutters).
pub fn beam_lamp(on: bool) -> Lamp {
    Lamp { color: [1.0, 0.96, 0.88], intensity: if on { 40.0 } else { 0.0 }, range: 30.0, cone: Some([13.0, 30.0]), shadows: true, size: 0.05, length: 0.0, width: 0.0 }
}

/// Adds the beam under the eyes: just ahead of them like a chest light, shining forward.
pub fn add_beam(w: &mut World, eyes: Entity) -> Entity {
    let t = Transform { translation: Vec3::new(0.16, 0.25, -0.10), rotation: Quat::from_rotation_x(FRAC_PI_2), ..Transform::default() };
    let e = w.spawn_named("Flashlight", t);
    w.insert(e, beam_lamp(false));
    w.insert(e, Beam);
    let _ = w.set_parent(e, Some(eyes));
    e
}

/// How lit a place is from the lights round it (EndlessLevelComponent: the nearest light that's on; a flickering one
/// counts half; reach a cell and a quarter plus a metre).
pub fn light_at(stream: &Level0Stream, x: f32, y: f32) -> f32 {
    let reach = stream.settings.cell_size * 1.25 + 1.0;
    let mut light = 0.0f32;
    for lamps in stream.lit.values() {
        for &(lx, ly, flickering) in lamps {
            let d = ((lx - x).powi(2) + (ly - y).powi(2)).sqrt();
            let mut lit = (1.0 - (d - 1.0) / reach).clamp(0.0, 1.0);
            if flickering {
                lit *= 0.5;
            }
            light = light.max(lit);
        }
    }
    light
}

/// Binds the flashlight (F, the pad's Up) on the game's input.
pub fn bind_controls(input: &mut Input) {
    input.bind("flashlight", Control::Key(hearth_game::input::KeyCode::KeyF));
    input.bind("flashlight", Control::Pad(PadButton::Up));
}

/// The `player` system: light measure, vitals, sprint held back when exhausted, the flashlight and its beam.
pub fn system(w: &mut World) {
    let dt = w.resource::<Time>().map(|t| t.delta).unwrap_or(0.0);
    let Some(player) = w.query::<FirstPerson>().map(|(e, _)| e).next() else { return };
    let at = w.get::<Transform>(player).map(|t| t.translation).unwrap_or(Vec3::ZERO);
    let (sprint, toggle) = w.resource::<Input>().map(|i| (i.held("sprint"), i.pressed("flashlight"))).unwrap_or((false, false));
    let moving = w.get::<hearth_game::Walker>(player).map(|wk| wk.wish.length() > 0.1).unwrap_or(false);
    let light = w.resource::<Level0Stream>().map(|s| light_at(s, at.x, at.y)).unwrap_or(1.0);
    if w.resource::<Signals>().is_none() {
        w.insert_resource(Signals::default());
    }
    if w.resource::<Vitals>().is_none() {
        w.insert_resource(Vitals::default());
    }
    if w.resource::<Flashlight>().is_none() {
        w.insert_resource(Flashlight::default());
    }
    let mut s = w.resource::<Signals>().cloned().unwrap_or_default();
    s.light = light.max(s.flare_light);
    s.sprinting = sprint && moving && !s.exhausted;
    let mut vitals = w.resource::<Vitals>().cloned().unwrap_or_default();
    vitals.step(&mut s, dt);
    let mut torch = w.resource::<Flashlight>().cloned().unwrap_or_default();
    if !s.paused {
        torch.step(&mut s, toggle, dt);
    }
    // Exhausted: no sprinting until stamina is back to a quarter (FirstPersonController reads Exhausted).
    if let Some(fp) = w.get_mut::<FirstPerson>(player) {
        fp.sprint_speed = if s.exhausted { fp.speed } else { 6.0 };
    }
    let beams: Vec<Entity> = w.query::<Beam>().map(|(e, _)| e).collect();
    for b in beams {
        if let Some(l) = w.get_mut::<Lamp>(b) {
            *l = beam_lamp(torch.visible);
        }
    }
    let yaw = w.get::<FirstPerson>(player).map(|fp| fp.yaw).unwrap_or(0.0);
    w.insert_resource(crate::hud::Eye { x: at.x, y: at.y, yaw });
    w.insert_resource(s);
    w.insert_resource(vitals);
    w.insert_resource(torch);
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn stamina_runs_out_after_about_8_seconds_of_sprinting_and_comes_back_to_a_quarter_before_you_can_again() {
        let (mut v, mut s) = (Vitals::default(), Signals::default());
        s.sprinting = true;
        let mut t = 0.0;
        while !v.exhausted {
            v.step(&mut s, 0.1);
            t += 0.1;
        }
        assert!((8.0..8.6).contains(&t), "{t}");
        s.sprinting = false;
        let mut back = 0.0;
        while v.exhausted {
            v.step(&mut s, 0.1);
            back += 0.1;
        }
        assert!((3.0..3.3).contains(&back), "a quarter at 0.08/s: {back}");
    }

    #[test]
    fn the_dark_eats_sanity_the_flashlight_holds_it_light_brings_it_back_to_80_percent() {
        let (mut v, mut s) = (Vitals::default(), Signals { light: 0.0, ..Signals::default() });
        for _ in 0..600 {
            v.step(&mut s, 0.1);
        }
        assert!((v.sanity - (1.0 - 0.006 * 60.0)).abs() < 0.01, "a minute of pitch dark: {}", v.sanity);
        let held = v.sanity;
        s.flashlight_on = true;
        v.step(&mut s, 10.0);
        assert_eq!(v.sanity, held, "the flashlight holds it off");
        s.flashlight_on = false;
        s.light = 1.0;
        for _ in 0..2000 {
            v.step(&mut s, 0.1);
        }
        assert!((v.sanity - 0.8).abs() < 1e-5, "only to 80% without a base: {}", v.sanity);
        s.has_base = true;
        v.step(&mut s, 100.0);
        assert!(v.sanity > 0.8);
        // Damage, god mode, respawn.
        s.god = true;
        s.damage = 2.0;
        v.step(&mut s, 0.1);
        assert_eq!(v.health, 0.15);
        s.respawn = true;
        v.step(&mut s, 0.1);
        assert_eq!(v.health, 1.0);
        assert!((v.sanity - 0.75).abs() < 0.001, "a little shaken: {}", v.sanity);
        assert!(v.grain == 0.0);
        v.sanity = 0.0;
        v.step(&mut s, 0.01);
        assert!((v.grain - 0.3).abs() < 1e-5);
    }

    #[test]
    fn the_flashlight_lasts_3_minutes_and_flickers_when_low() {
        let (mut f, mut s) = (Flashlight::default(), Signals::default());
        f.step(&mut s, true, 0.0);
        assert!(s.flashlight_on && f.visible);
        let mut off_frames = 0;
        for i in 0..(185 * 60) {
            f.step(&mut s, false, 1.0 / 60.0);
            if i > 160 * 60 && !f.visible {
                off_frames += 1;
            }
            if i < 150 * 60 {
                assert!(f.visible, "steady above 15% ({i})");
            }
        }
        assert!(off_frames > 60, "flickers when low: {off_frames}");
        assert!(!s.flashlight_on && f.battery == 0.0, "dead after 3 minutes");
        s.flashlight_refill = true;
        f.step(&mut s, false, 0.1);
        assert!(f.fraction() > 0.99 && f.visible);
        let r = Flashlight::default().random_float();
        assert!((0.0..1.0).contains(&r));
    }

    #[test]
    fn standing_under_a_working_light_is_lit_and_far_from_any_is_dark() {
        let mut st = Level0Stream::new(crate::level0::Settings::default());
        st.lit.insert((0, 0), vec![(2.0, 2.0, false), (40.0, 2.0, true)]);
        assert_eq!(light_at(&st, 2.0, 2.0), 1.0);
        assert_eq!(light_at(&st, 40.0, 2.0), 0.5, "a flickering one counts half");
        assert_eq!(light_at(&st, 20.0, 20.0), 0.0);
    }
}
