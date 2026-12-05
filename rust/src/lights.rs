//! Level 0's failing fluorescent lights (Gem/Source/Level/FlickerLightComponent, same timings): a flickering one
//! stays steady for 1.5 to 9 seconds, stutters on and off, sometimes blacks out for a few seconds and struggles back
//! on; a dying one looks like a working light until the player comes within 2.2 m, then stutters slower and slower
//! and goes dark for good. The panel stays in the ceiling, just dark, while the light is off.

use glam::Vec3;
use hearth_game::{FirstPerson, Lamp, Primitive};
use hearth_world::{Entity, GlobalTransform, Time, Transform, World};

use crate::random::Lcg;

#[derive(Clone, Debug, PartialEq)]
pub struct FailingLight {
    pub min_steady: f32,
    pub max_steady: f32,
    pub blackout_chance: f32,
    pub crackle_chance: f32,
    pub dies_when_near: bool,
    pub trigger_radius: f32,
    /// The lamp's and the panel's brightness when lit.
    pub intensity: f32,
    pub glow: [f32; 3],
    timer: f32,
    burst: i32,
    pub lit: bool,
    dying: bool,
    pub dead: bool,
    random: Lcg,
    /// The glowing panel that goes dark with it.
    pub panel: Option<Entity>,
}

impl FailingLight {
    /// Activate: seeded from the light's own number (the C++ entity id ^ 0xC0FFEE).
    pub fn new(seed: u64, dies_when_near: bool, intensity: f32, glow: [f32; 3]) -> FailingLight {
        let mut random = Lcg::new(seed ^ 0xC0FFEE);
        let max_steady = 9.0;
        let timer = random.range(0.2, max_steady);
        FailingLight { min_steady: 1.5, max_steady, blackout_chance: 0.15, crackle_chance: 0.6, dies_when_near, trigger_radius: 2.2, intensity, glow, timer, burst: 0, lit: true, dying: false, dead: false, random, panel: None }
    }

    pub fn with_panel(mut self, panel: Entity) -> FailingLight {
        self.panel = Some(panel);
        self
    }

    /// One step; `near`: the player is within the trigger radius (asked a few times a second while waiting). Gives
    /// true when it crackles (sputters back on with a sound).
    pub fn step(&mut self, dt: f32, near: impl Fn() -> bool) -> bool {
        if self.dead {
            return false;
        }
        if self.dies_when_near {
            if !self.dying {
                self.timer -= dt;
                if self.timer > 0.0 {
                    return false;
                }
                self.timer = 0.15;
                if near() {
                    self.dying = true;
                    self.burst = 9 + (self.random.float() * 8.0) as i32;
                    self.timer = 0.0;
                }
                return false;
            }
            self.timer -= dt;
            return if self.timer <= 0.0 { self.tick_dying() } else { false };
        }
        self.timer -= dt;
        if self.timer <= 0.0 { self.tick_flicker() } else { false }
    }

    fn tick_dying(&mut self) -> bool {
        if self.burst > 0 {
            self.burst -= 1;
            self.lit = !self.lit;
            let slowing = 1.0 + 0.12 * (12 - self.burst.min(12)) as f32;
            self.timer = if self.lit { self.random.range(0.03, 0.12) } else { self.random.range(0.04, 0.16) } * slowing;
            return self.lit;
        }
        self.lit = false;
        self.dead = true;
        false
    }

    fn tick_flicker(&mut self) -> bool {
        let mut crackle = false;
        if self.burst > 0 {
            self.burst -= 1;
            self.lit = !self.lit;
            if self.lit && self.random.float() < self.crackle_chance {
                crackle = true;
            }
            if self.burst == 0 {
                if self.random.float() < self.blackout_chance {
                    self.lit = false;
                    self.timer = self.random.range(1.0, 4.5);
                } else {
                    self.lit = true;
                    self.timer = self.random.range(self.min_steady, self.max_steady);
                }
            } else {
                self.timer = if self.lit { self.random.range(0.03, 0.18) } else { self.random.range(0.02, 0.12) };
            }
            return crackle;
        }
        if !self.lit {
            self.lit = true;
            self.burst = 2 + (self.random.float() * 4.0) as i32;
            self.timer = self.random.range(0.05, 0.15);
            return true;
        }
        self.burst = 3 + (self.random.float() * 9.0) as i32;
        self.timer = 0.0;
        false
    }
}

/// Where lights crackled this frame (for the crackle sound).
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Crackles(pub Vec<Vec3>);

/// Every light on (testing; the C++ /NoclipProtocol/Debug/AllLightsOn).
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct AllLightsOn(pub bool);

/// The `failing lights` system.
pub fn system(w: &mut World) {
    let dt = w.resource::<Time>().map(|t| t.delta).unwrap_or(0.0);
    let all_on = w.resource::<AllLightsOn>().map(|a| a.0).unwrap_or(false);
    let player = w.query::<FirstPerson>().map(|(e, _)| e).next().and_then(|e| w.get::<Transform>(e)).map(|t| t.translation).unwrap_or(Vec3::splat(1.0e9));
    let lights: Vec<Entity> = w.query::<FailingLight>().map(|(e, _)| e).collect();
    let mut crackles = Vec::new();
    for e in lights {
        let here = w.get::<GlobalTransform>(e).map(|g| g.0.w_axis.truncate()).or_else(|| w.get::<Transform>(e).map(|t| t.translation)).unwrap_or(Vec3::ZERO);
        let Some(l) = w.get_mut::<FailingLight>(e) else { continue };
        let before = l.lit;
        let crackled = if all_on {
            l.lit = true;
            false
        } else {
            let r = l.trigger_radius;
            l.step(dt, || (player.truncate() - here.truncate()).length_squared() < r * r)
        };
        let (lit, intensity, glow, panel) = (l.lit, l.intensity, l.glow, l.panel);
        if crackled {
            crackles.push(here);
        }
        if lit != before || all_on {
            if let Some(lamp) = w.get_mut::<Lamp>(e) {
                lamp.intensity = if lit { intensity } else { 0.0 };
            }
            if let Some(p) = w.get_mut::<Primitive>(panel.unwrap_or(e)) {
                p.emissive = if lit { glow } else { [0.0; 3] };
            }
        }
    }
    w.insert_resource(Crackles(crackles));
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_flickering_light_stutters_blacks_out_now_and_then_and_comes_back() {
        let mut l = FailingLight::new(7, false, 6.0, [1.0; 3]);
        let (mut toggles, mut longest_off, mut off, mut lit_time) = (0, 0.0f32, 0.0f32, 0.0f32);
        let mut was = l.lit;
        for _ in 0..(600 * 60) {
            l.step(1.0 / 60.0, || false);
            if l.lit != was {
                toggles += 1;
                was = l.lit;
            }
            if l.lit {
                lit_time += 1.0 / 60.0;
                off = 0.0;
            } else {
                off += 1.0 / 60.0;
                longest_off = longest_off.max(off);
            }
        }
        assert!(toggles > 200, "stutters: {toggles} toggles in 10 minutes");
        assert!(longest_off > 1.0 && longest_off < 4.6, "blackouts of a few seconds: {longest_off}");
        assert!(lit_time > 400.0, "mostly on: {lit_time}");
        assert!(!l.dead, "never dies for good");
    }

    #[test]
    fn a_dying_light_waits_for_the_player_then_stutters_out_for_good() {
        let mut l = FailingLight::new(3, true, 6.0, [1.0; 3]);
        for _ in 0..600 {
            l.step(1.0 / 60.0, || false);
        }
        assert!(l.lit && !l.dead, "looks like a working light until you come near");
        let mut t = 0.0;
        while !l.dead {
            l.step(1.0 / 60.0, || true);
            t += 1.0 / 60.0;
            assert!(t < 10.0);
        }
        assert!(!l.lit && t > 0.5, "stuttered for {t} s, then dark for good");
        l.step(1.0, || true);
        assert!(!l.lit);
    }
}
