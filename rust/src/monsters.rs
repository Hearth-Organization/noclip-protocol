//! Monsters that hunt the player through the levels: a port of Gem/Source/Monsters/HearthMonsterComponent (the same
//! senses, kinds and numbers). It hears footsteps within its hearing distance and gunshots at four times that, sees
//! the player within its sight distance and 60° of where it faces (walls block it), walks the shortest way through the
//! doorways (A* on the level's cells), wanders otherwise, moves like a person (easing, turning into the way it goes,
//! a sway with each stride, stopping now and then to look round), never enters the spawn room, strikes up close, can
//! be shot and dies. Each kind has its own behaviour (see `Brain::think`).
//!
//! The brain is plain data and maths (tested without a window); `system` runs every monster on the world and
//! `visual` shows them (their models and animations).

use std::collections::{BinaryHeap, HashMap, HashSet};

use glam::{Quat, Vec2, Vec3};

use crate::level0::{self, Box3, Settings};
use crate::random::Lcg;

/// What every monster knows about the level: which cell edges are walls, and the solid boxes to slide along.
#[derive(Clone, Debug, Default)]
pub struct Grid {
    pub settings: Settings,
    built: HashSet<(i32, i32)>,
    /// (vertical, line, cell): a wall on that cell edge.
    blocked: HashSet<(u8, i32, i32)>,
    solids: HashMap<(i32, i32), Vec<Box3>>,
}

impl Grid {
    pub fn new(settings: Settings) -> Grid {
        Grid { settings, ..Grid::default() }
    }

    fn cell_size(&self) -> f32 {
        self.settings.cell_size
    }

    pub fn cell(&self, at: Vec3) -> (i32, i32) {
        ((at.x / self.cell_size()).floor() as i32, (at.y / self.cell_size()).floor() as i32)
    }

    pub fn centre(&self, c: (i32, i32), z: f32) -> Vec3 {
        Vec3::new((c.0 as f32 + 0.5) * self.cell_size(), (c.1 as f32 + 0.5) * self.cell_size(), z)
    }

    fn chunk_of(&self, c: i32) -> i32 {
        let n = self.settings.chunk_cells;
        if c >= 0 { c / n } else { (c - n + 1) / n }
    }

    /// EnsureChunk: the chunk's walls as blocked edges, its holes walled off, its boxes kept for sliding.
    fn ensure(&mut self, cx: i32, cy: i32) {
        if !self.built.insert((cx, cy)) {
            return;
        }
        let layout = level0::generate_chunk(&self.settings, cx, cy, 0);
        let cell = self.cell_size();
        for w in &layout.walls {
            let horizontal = w.s[1] < w.s[0];
            let length = if horizontal { w.s[0] } else { w.s[1] } - self.settings.wall_thickness;
            let count = (length / cell).round() as i32;
            let line = ((if horizontal { w.c[1] } else { w.c[0] }) / cell).round() as i32;
            let first = (((if horizontal { w.c[0] } else { w.c[1] }) - length * 0.5) / cell).round() as i32;
            for i in 0..count {
                self.blocked.insert((if horizontal { 0 } else { 1 }, line, first + i));
            }
        }
        for exit in layout.exits.iter().filter(|e| e.kind != 0) {
            let c = self.cell(Vec3::new(exit.at[0], exit.at[1], 0.0));
            self.blocked.insert((0, c.1, c.0));
            self.blocked.insert((0, c.1 + 1, c.0));
            self.blocked.insert((1, c.0, c.1));
            self.blocked.insert((1, c.0 + 1, c.1));
        }
        let mut solids = layout.walls.clone();
        solids.extend(layout.pillars.iter().copied());
        self.solids.insert((cx, cy), solids);
    }

    /// Open: can it step from `from` one cell along (dx, dy)?
    pub fn open(&mut self, from: (i32, i32), dx: i32, dy: i32) -> bool {
        let (a, b) = (self.chunk_of(from.0), self.chunk_of(from.1));
        self.ensure(a, b);
        let (c, d) = (self.chunk_of(from.0 + dx), self.chunk_of(from.1 + dy));
        self.ensure(c, d);
        match (dx, dy) {
            (1, _) => !self.blocked.contains(&(1, from.0 + 1, from.1)),
            (-1, _) => !self.blocked.contains(&(1, from.0, from.1)),
            (_, 1) => !self.blocked.contains(&(0, from.1 + 1, from.0)),
            (_, -1) => !self.blocked.contains(&(0, from.1, from.0)),
            _ => true,
        }
    }

    /// LineOfSight: nothing but doorways between a and b (stepped every 20 cm across the cells).
    pub fn line_of_sight(&mut self, a: Vec3, b: Vec3) -> bool {
        let length = (b - a).length();
        let mut cell = self.cell(a);
        let steps = ((length / 0.2) as i32).max(1);
        for i in 1..=steps {
            let next = self.cell(a + (b - a) * (i as f32 / steps as f32));
            if next == cell {
                continue;
            }
            let (dx, dy) = (next.0 - cell.0, next.1 - cell.1);
            if dx.abs() + dy.abs() == 1 {
                if !self.open(cell, dx, dy) {
                    return false;
                }
            } else if !(self.open(cell, dx, 0) && self.open((cell.0 + dx, cell.1), 0, dy)) && !(self.open(cell, 0, dy) && self.open((cell.0, cell.1 + dy), dx, 0)) {
                return false;
            }
            cell = next;
        }
        true
    }

    /// The spawn room and one cell round it (the reality anchor's field).
    pub fn in_safe(&self, c: (i32, i32)) -> bool {
        let spawn = level0::spawn_point(&self.settings);
        let centre = self.cell(Vec3::new(spawn[0], spawn[1], 0.0));
        let half = if self.settings.spawn_room_radius > 0 && self.settings.style != 3 { self.settings.spawn_room_radius + 1 } else { -1 };
        (c.0 - centre.0).abs() <= half && (c.1 - centre.1).abs() <= half
    }

    /// FindPath: A* over the cells (at most 4,000 visited), never into the spawn room from outside it.
    pub fn find_path(&mut self, from: (i32, i32), to: (i32, i32)) -> Vec<(i32, i32)> {
        #[derive(PartialEq, Eq)]
        struct Node(i32, u64, (i32, i32));
        impl Ord for Node {
            fn cmp(&self, o: &Self) -> std::cmp::Ordering {
                o.0.cmp(&self.0).then_with(|| o.1.cmp(&self.1))
            }
        }
        impl PartialOrd for Node {
            fn partial_cmp(&self, o: &Self) -> Option<std::cmp::Ordering> {
                Some(self.cmp(o))
            }
        }
        let mut open = BinaryHeap::new();
        let mut came: HashMap<(i32, i32), (i32, i32)> = HashMap::new();
        let mut cost: HashMap<(i32, i32), i32> = HashMap::new();
        cost.insert(from, 0);
        let mut order = 0u64;
        open.push(Node(0, order, from));
        let mut visited = 0;
        while let Some(Node(_, _, current)) = open.pop() {
            visited += 1;
            if visited > 4000 {
                break;
            }
            if current == to {
                let mut path = Vec::new();
                let mut at = current;
                while at != from {
                    path.insert(0, at);
                    at = came[&at];
                }
                return path;
            }
            for (dx, dy) in [(1, 0), (-1, 0), (0, 1), (0, -1)] {
                if !self.open(current, dx, dy) {
                    continue;
                }
                let next = (current.0 + dx, current.1 + dy);
                if self.in_safe(next) && !self.in_safe(current) {
                    continue;
                }
                let new_cost = cost[&current] + 1;
                if cost.get(&next).is_none_or(|&c| new_cost < c) {
                    cost.insert(next, new_cost);
                    came.insert(next, current);
                    order += 1;
                    open.push(Node(new_cost + (to.0 - next.0).abs() + (to.1 - next.1).abs(), order, next));
                }
            }
        }
        Vec::new()
    }

    /// The level's solid boxes near a place.
    fn boxes_near(&mut self, at: Vec3) -> Vec<Box3> {
        let c = self.cell(at);
        let (cx, cy) = (self.chunk_of(c.0), self.chunk_of(c.1));
        let mut out = Vec::new();
        for x in cx - 1..=cx + 1 {
            for y in cy - 1..=cy + 1 {
                self.ensure(x, y);
                out.extend(self.solids.get(&(x, y)).into_iter().flatten().copied());
            }
        }
        out
    }

    /// Pushes a body of `radius` at `at` out of the level's boxes (EndlessLevelComponent::KeepOutOfSolids, flat).
    pub fn push_out(&mut self, at: Vec3, radius: f32) -> Vec3 {
        let boxes = self.boxes_near(at);
        let mut p = Vec2::new(at.x, at.y);
        for _ in 0..3 {
            for b in &boxes {
                let (lo, hi) = (Vec2::new(b.c[0] - b.s[0] * 0.5, b.c[1] - b.s[1] * 0.5), Vec2::new(b.c[0] + b.s[0] * 0.5, b.c[1] + b.s[1] * 0.5));
                let nearest = p.clamp(lo, hi);
                let d = p - nearest;
                let len = d.length();
                if len < radius {
                    if len > 1e-5 {
                        p += d / len * (radius - len);
                    } else {
                        // inside the box: out the nearest side
                        let outs = [(p.x - lo.x, Vec2::NEG_X), (hi.x - p.x, Vec2::X), (p.y - lo.y, Vec2::NEG_Y), (hi.y - p.y, Vec2::Y)];
                        let (depth, dir) = outs.iter().copied().fold((f32::MAX, Vec2::X), |a, b| if b.0 < a.0 { b } else { a });
                        p += dir * (depth + radius);
                    }
                }
            }
        }
        Vec3::new(p.x, p.y, at.z)
    }

    /// Collide: moves from `from` toward `to` in short steps, sliding along the level's boxes.
    pub fn collide(&mut self, from: Vec3, to: Vec3, radius: f32) -> Vec3 {
        let step = Vec3::new(to.x - from.x, to.y - from.y, 0.0);
        let parts = ((step.length() / (radius * 0.5)).ceil() as i32).max(1);
        let mut at = from;
        for _ in 0..parts {
            at = self.push_out(at + step / parts as f32, radius);
        }
        Vec3::new(at.x, at.y, to.z)
    }
}

/// A monster's sounds (MonsterSounds.h's events).
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
pub enum Cry {
    Idle,
    Alert,
    Attack,
    Hurt,
    Die,
}

impl Cry {
    pub fn name(self) -> &'static str {
        match self {
            Cry::Idle => "idle",
            Cry::Alert => "alert",
            Cry::Attack => "attack",
            Cry::Hurt => "hurt",
            Cry::Die => "die",
        }
    }
}

/// What a monster needs to know this step.
#[derive(Clone, Debug, PartialEq)]
pub struct Senses {
    pub dt: f32,
    pub player: Option<Vec3>,
    /// Where the player looks (flat, normalised).
    pub player_ahead: Vec3,
    pub flashlight: bool,
    pub flare: f32,
    /// Footsteps and gunshots so far (counters).
    pub steps: u64,
    pub shots: u64,
    /// The damage this monster took since the last step (bullets), and whether the player holds the shield.
    pub hit: f32,
    pub shielded: bool,
    pub enabled: bool,
    pub player_name: String,
}

impl Default for Senses {
    fn default() -> Senses {
        Senses { dt: 0.0, player: None, player_ahead: Vec3::Y, flashlight: false, flare: 0.0, steps: 0, shots: 0, hit: 0.0, shielded: false, enabled: true, player_name: "you".into() }
    }
}

/// What a monster did to the player this step.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Effects {
    pub damage: f32,
    pub sanity: f32,
    pub hit_by: Option<String>,
    /// SCP-106's grab: the player comes up here.
    pub teleport: Option<Vec3>,
    pub cries: Vec<Cry>,
    /// Its loop (SCP-173's scrape, SCP-096's crying) on or off.
    pub looping: Option<bool>,
    /// Footsteps it heard this step.
    pub heard: u64,
}

/// The kinds' speed, sight, hearing (metres) and health, and the turn its model is built with (degrees).
pub fn stats(kind: &str) -> (f32, f32, f32, f32, f32) {
    let mut health = match kind {
        "Faceling" => 90.0,
        "Scp096" | "Scp106" | "Scp173" => 1.0e9,
        "Hound" => 70.0,
        "Wretch" => 60.0,
        "Skinstealer" => 200.0,
        "Staff3008" => 120.0,
        "Scp939" => 300.0,
        "Clump" => 400.0,
        "Deathmoth" => 25.0,
        _ => 160.0,
    };
    let (mut speed, mut sight, mut hearing) = (2.5, 12.0, 7.0);
    const MORE: [(&str, f32, f32, f32, f32); 23] = [
        ("Partygoer", 3.8, 16.0, 10.0, 150.0),
        ("Dancer", 2.5, 12.0, 8.0, 140.0),
        ("Scp049", 2.0, 14.0, 10.0, 1.0e9),
        ("Scarecrow", 4.6, 8.0, 6.0, 180.0),
        ("Diver", 1.6, 10.0, 12.0, 260.0),
        ("Burnt", 3.0, 12.0, 9.0, 110.0),
        ("Patient", 3.6, 11.0, 12.0, 90.0),
        ("Nurse", 2.4, 12.0, 8.0, 120.0),
        ("Clown", 4.0, 15.0, 10.0, 160.0),
        ("Miner", 2.2, 9.0, 14.0, 170.0),
        ("Frostwraith", 3.2, 14.0, 8.0, 200.0),
        ("Farmthing", 3.5, 10.0, 12.0, 220.0),
        ("Crawler", 6.0, 12.0, 16.0, 130.0),
        ("Doll", 5.0, 30.0, 0.0, 1.0e9),
        ("Mannequin", 6.0, 30.0, 0.0, 1.0e9),
        ("Plush", 3.0, 30.0, 0.0, 1.0e9),
        ("Watcher", 0.0, 25.0, 0.0, 1.0e9),
        ("Duller", 3.4, 10.0, 14.0, 140.0),
        ("Growler", 2.6, 9.0, 10.0, 380.0),
        ("Nguithrxurh", 4.2, 8.0, 12.0, 110.0),
        ("Wrangler", 2.2, 12.0, 18.0, 700.0),
        ("Arms", 0.0, 4.0, 6.0, 60.0),
        ("", 0.0, 0.0, 0.0, 0.0),
    ];
    if let Some(m) = MORE.iter().find(|m| !m.0.is_empty() && m.0 == kind) {
        (speed, sight, hearing, health) = (m.1, m.2, m.3, m.4);
    }
    match kind {
        "Smiler" => (speed, sight, hearing) = (4.2, 14.0, 9.0),
        "Faceling" => (speed, sight, hearing) = (2.2, 9.0, 6.0),
        "Scp096" => (speed, sight, hearing) = (6.5, 20.0, 5.0),
        "Scp106" => (speed, sight, hearing) = (1.8, 12.0, 12.0),
        "Hound" => (speed, sight, hearing) = (5.5, 12.0, 16.0),
        "Wretch" => (speed, sight, hearing) = (1.8, 10.0, 10.0),
        "Skinstealer" => (speed, sight, hearing) = (6.0, 18.0, 8.0),
        "Staff3008" => (speed, sight, hearing) = (3.0, 10.0, 6.0),
        "Scp939" => (speed, sight, hearing) = (4.5, 0.0, 22.0),
        _ => {}
    }
    let turn = match kind {
        "Hound" => 90.0,
        "Deathmoth" | "Clump" | "Scp939" => 0.0,
        k if [
            "Smiler", "Faceling", "Scp096", "Scp173", "Wretch", "Skinstealer", "Scp106", "Staff3008", "Partygoer", "Dancer", "Scp049", "Scarecrow", "Diver", "Burnt", "Patient", "Nurse", "Clown", "Miner", "Frostwraith", "Doll", "Mannequin", "Plush", "Watcher", "Mtf", "Crawler", "Farmthing",
        ]
        .contains(&k) =>
        {
            -90.0
        }
        _ => 0.0,
    };
    (speed, sight, hearing, health, turn)
}

/// One monster's mind and body.
#[derive(Clone, Debug)]
pub struct Brain {
    pub name: String,
    pub kind: String,
    pub at: Vec3,
    pub speed: f32,
    pub sight: f32,
    pub hearing: f32,
    pub health: f32,
    /// The model's own front (radians): its face is along +Y after this turn.
    pub turn: f32,
    pub yaw: f32,
    has_yaw: bool,
    pub sway: f32,
    pub radius: f32,
    /// The clip to show and how fast ("idle", "walk", "run", "slash").
    pub clip: &'static str,
    pub clip_speed: f32,
    pub state: String,
    pub since_death: f32,
    pub flinch: f32,
    pub scale: f32,
    /// Lying down after death: the tilt (radians) and which way (four-legged ones fall on their side).
    pub fallen: f32,
    death_at: Vec3,
    death_yaw: f32,
    attack: f32,
    struck: bool,
    attack_cooldown: f32,
    lit: f32,
    fleeing: f32,
    provoked: f32,
    mood: i32,
    mood_time: f32,
    lost_for: f32,
    slowed: f32,
    floor_z: f32,
    has_floor: bool,
    sink: f32,
    away_for: f32,
    rise: f32,
    path: Vec<(i32, i32)>,
    repath: f32,
    steps_seen: Option<u64>,
    shots_seen: Option<u64>,
    heard_at: Vec3,
    since_heard: f32,
    wander: Option<(i32, i32)>,
    stride: f32,
    cur_speed: f32,
    gait: f32,
    seed: f32,
    clock: f32,
    pause_in: f32,
    pausing: f32,
    glance: f32,
    sound_cooldown: f32,
    idle_sound_in: f32,
    alert_cooldown: f32,
    looping: bool,
    was_chasing: bool,
    last_at: Vec3,
    leave_for: f32,
    leave: (i32, i32),
    random: Lcg,
}

impl Brain {
    /// Setup and Activate: placed at `at` facing `yaw` (radians, 0 = +Y).
    pub fn new(name: &str, kind: &str, at: Vec3, yaw: f32, seed: u64) -> Brain {
        let (speed, sight, hearing, health, turn) = stats(kind);
        let mut random = Lcg::new(seed ^ 0xB0A7);
        let gait = 0.9 + random.float() * 0.2;
        let pause_in = 4.0 + random.float() * 9.0;
        let s = random.float() * 6.283;
        Brain {
            name: name.into(),
            kind: kind.into(),
            at,
            speed,
            sight,
            hearing,
            health,
            turn: turn.to_radians(),
            yaw,
            has_yaw: true,
            sway: 0.0,
            radius: 0.38,
            clip: "idle",
            clip_speed: 1.0,
            state: String::new(),
            since_death: 0.0,
            flinch: 0.0,
            scale: 1.0,
            fallen: 0.0,
            death_at: at,
            death_yaw: yaw,
            attack: -1.0,
            struck: false,
            attack_cooldown: 0.0,
            lit: 0.0,
            fleeing: 0.0,
            provoked: 0.0,
            mood: 0,
            mood_time: 0.0,
            lost_for: 0.0,
            slowed: 0.0,
            floor_z: at.z,
            has_floor: false,
            sink: -1.0,
            away_for: 0.0,
            rise: 0.0,
            path: Vec::new(),
            repath: 0.0,
            steps_seen: None,
            shots_seen: None,
            heard_at: Vec3::ZERO,
            since_heard: 100.0,
            wander: None,
            stride: 0.0,
            cur_speed: 0.0,
            gait,
            seed: s,
            clock: 0.0,
            pause_in,
            pausing: 0.0,
            glance: 0.0,
            sound_cooldown: 0.0,
            idle_sound_in: 6.0,
            alert_cooldown: 0.0,
            looping: false,
            was_chasing: false,
            last_at: at,
            leave_for: 0.0,
            leave: (0, 0),
            random,
        }
    }

    pub fn dead(&self) -> bool {
        self.health <= 0.0
    }

    /// Where its face points (flat).
    pub fn ahead(&self) -> Vec3 {
        Vec3::new(-self.yaw.sin(), self.yaw.cos(), 0.0)
    }

    /// The model's turn in the world: facing `yaw`, rocked back when hit, the model's own turn and its sway.
    pub fn rotation(&self) -> Quat {
        if self.dead() {
            let four = matches!(self.kind.as_str(), "Hound" | "Scp939" | "Crawler");
            let tilt = if four { Quat::from_rotation_y(self.fallen * 0.95) } else { Quat::from_rotation_x(self.fallen) };
            return Quat::from_rotation_z(self.death_yaw) * tilt * Quat::from_rotation_z(self.turn);
        }
        let lean = if self.flinch > 0.0 { -0.22 * (self.flinch / 0.28 * std::f32::consts::PI).sin() } else { 0.0 };
        Quat::from_rotation_z(self.yaw) * Quat::from_rotation_x(lean) * Quat::from_rotation_z(self.turn + self.sway)
    }

    fn rand_int(&mut self, n: u32) -> u32 {
        self.random.next_u32() % n.max(1)
    }

    fn cry(&mut self, out: &mut Effects, cry: Cry, force: bool) {
        if !force && self.sound_cooldown > 0.0 {
            return;
        }
        self.looping = false;
        out.cries.push(cry);
        self.sound_cooldown = if cry == Cry::Attack { 0.8 } else { 2.0 };
    }

    fn set_loop(&mut self, out: &mut Effects, on: bool) {
        if on == self.looping || (on && self.sound_cooldown > 0.0) {
            return;
        }
        self.looping = on;
        out.looping = Some(on);
    }

    fn play(&mut self, clip: &'static str, speed: f32) {
        self.clip = clip;
        self.clip_speed = speed;
    }

    fn face_yaw(&mut self, target: f32, rate: f32, dt: f32) {
        let diff = remainder(target - self.yaw, std::f32::consts::TAU);
        let step = (diff * (dt * 7.0).min(1.0)).clamp(-rate * dt, rate * dt);
        self.yaw = remainder(self.yaw + step, std::f32::consts::TAU);
        self.flinch = (self.flinch - dt).max(0.0);
    }

    fn face(&mut self, d: Vec3, rate: f32, dt: f32) {
        if d.x * d.x + d.y * d.y > 1e-6 {
            self.face_yaw((-d.x).atan2(d.y), rate, dt);
        }
    }

    fn wander_goal(&mut self, grid: &Grid) -> (i32, i32) {
        let here = grid.cell(self.at);
        if self.wander.is_none_or(|w| w == here) {
            let (dx, dy) = (self.rand_int(9) as i32 - 4, self.rand_int(9) as i32 - 4);
            self.wander = Some((here.0 + dx, here.1 + dy));
        }
        self.wander.unwrap_or(here)
    }

    fn leave_goal(&mut self, grid: &Grid) -> (i32, i32) {
        let spawn = level0::spawn_point(&grid.settings);
        let centre = grid.centre(grid.cell(Vec3::new(spawn[0], spawn[1], 0.0)), self.at.z);
        let mut out = Vec3::new(self.at.x - centre.x, self.at.y - centre.y, 0.0);
        out = if out.length() > 0.1 { out.normalize() } else { Vec3::X };
        let side = (self.rand_int(1000) as f32 / 1000.0 - 0.5) * 1.4;
        let dir = Quat::from_rotation_z(side) * out;
        let half = grid.settings.spawn_room_radius + 1;
        let far = (half + 7 + self.rand_int(5) as i32) as f32 * grid.settings.cell_size;
        grid.cell(centre + dir * far)
    }

    /// Strike: winds up, steps into the blow, lands it 0.45 s in if the player's still in reach, done at 1.1 s.
    #[allow(clippy::too_many_arguments)]
    fn strike(&mut self, grid: &mut Grid, s: &Senses, distance: f32, flat: Vec3, damage: f32, sanity: f32, out: &mut Effects) {
        self.attack += s.dt;
        self.play("slash", 1.6);
        if self.attack > 0.12 && self.attack < 0.45 && distance > 1.05 {
            let here = grid.collide(self.at, self.at + flat / distance * (distance - 1.05).min(2.4 * s.dt), self.radius);
            if !grid.in_safe(grid.cell(here)) {
                self.at = here;
            }
        }
        if !self.struck && self.attack >= 0.45 {
            self.struck = true;
            if distance < 2.3 && !grid.in_safe(grid.cell(self.at + flat)) {
                out.damage += if s.shielded && damage < 0.5 { damage * 0.27 } else { damage };
                out.hit_by = Some(self.kind.clone());
                out.sanity += sanity;
            }
        }
        if distance > 0.01 {
            self.face(flat / distance, 12.0, s.dt);
        }
        if self.attack >= 1.1 {
            self.attack = -1.0;
            self.attack_cooldown = 1.2;
        }
        self.state = format!("Attacking {}", s.player_name);
    }

    /// Walk: toward a cell along the path (or straight at the target up close), like a person; gives where it is.
    #[allow(clippy::too_many_arguments)]
    fn walk(&mut self, grid: &mut Grid, wanted: (i32, i32), mut speed: f32, dt: f32, mut close_in: bool, target: Vec3, out: &mut Effects) {
        self.clock += dt;
        let mut goal = wanted;
        self.leave_for = (self.leave_for - dt).max(0.0);
        if grid.in_safe(goal) && self.leave_for <= 0.0 {
            self.leave_for = 25.0 + self.rand_int(1500) as f32 / 100.0;
            self.leave = self.leave_goal(grid);
            self.repath = 0.0;
        }
        if close_in && !self.was_chasing && self.alert_cooldown <= 0.0 && self.kind != "Scp096" {
            self.alert_cooldown = 12.0;
            self.cry(out, Cry::Alert, true);
        }
        self.was_chasing = close_in;
        if self.leave_for > 0.0 {
            goal = self.leave;
            close_in = false;
            speed = speed.min(self.speed * 0.5);
        }
        self.repath -= dt;
        if self.repath <= 0.0 {
            self.repath = 0.4;
            self.path = grid.find_path(grid.cell(self.at), goal);
        }
        let mut pace = speed * self.gait * (1.0 + 0.06 * (self.clock * 0.8 + self.seed).sin() + 0.03 * (self.clock * 2.3 + self.seed * 1.7).sin());
        let wandering = !close_in && speed <= self.speed * 0.55;
        if wandering {
            if self.pausing > 0.0 {
                self.pausing -= dt;
                pace = 0.0;
            } else {
                self.pause_in -= dt;
                if self.pause_in <= 0.0 {
                    self.pausing = 1.2 + self.rand_int(250) as f32 / 100.0;
                    self.pause_in = 7.0 + self.rand_int(900) as f32 / 100.0;
                    self.glance = if self.rand_int(2) == 1 { 1.0 } else { -1.0 } * (0.5 + self.rand_int(60) as f32 / 100.0);
                }
            }
        } else {
            self.pausing = 0.0;
        }
        let cell = grid.cell_size();
        let mut heading = Vec3::ZERO;
        while let Some(&first) = self.path.first() {
            let next = grid.centre(first, self.at.z);
            let to = next - self.at;
            let length = to.length();
            if length < 0.05 || (self.path.len() >= 2 && length < cell * 0.35) {
                self.path.remove(0);
                continue;
            }
            heading = to / length;
            break;
        }
        let flat = Vec3::new(target.x - self.at.x, target.y - self.at.y, 0.0);
        let distance = flat.length();
        let straight = close_in && self.path.is_empty() && distance > 1.0;
        if straight {
            heading = flat / distance;
        }
        if close_in && distance < 4.0 && distance > 0.01 && !self.path.is_empty() && self.path.len() <= 2 && grid.line_of_sight(self.at, target) {
            heading = flat / distance;
        }
        if self.flinch > 0.0 {
            pace = 0.0;
            self.cur_speed *= 0.5;
        }
        let mut turn_slow = 1.0;
        if heading != Vec3::ZERO {
            let want = (-heading.x).atan2(heading.y);
            let off = remainder(want - self.yaw, std::f32::consts::TAU).abs();
            turn_slow = if off > 1.2 { 0.05 } else { (off.cos() * 1.15 - 0.15).clamp(0.15, 1.0) };
        } else {
            pace = 0.0;
        }
        let statue = matches!(self.kind.as_str(), "Scp173" | "Doll" | "Mannequin" | "Plush" | "Watcher");
        if statue {
            self.pausing = 0.0;
            turn_slow = 1.0;
            if pace <= 0.0 {
                self.cur_speed = 0.0;
            }
        }
        let want = pace * turn_slow;
        let accel = if want > self.cur_speed { if close_in { 6.0 } else { 2.8 } } else { 5.0 };
        self.cur_speed += (want - self.cur_speed).clamp(-accel * dt, accel * dt);
        let start = self.at;
        let mut at = self.at;
        let mut left = self.cur_speed * dt;
        while left > 0.0 {
            let Some(&first) = self.path.first() else { break };
            let next = grid.centre(first, at.z);
            let to = next - at;
            let length = to.length();
            if length < 0.05 {
                self.path.remove(0);
                continue;
            }
            let m = left.min(length);
            at += to / length * m;
            left -= m;
        }
        if straight && left > 0.0 {
            at += heading * left.min(distance - 1.0);
        }
        at = grid.collide(start, at, self.radius);
        if self.cur_speed > 0.5 && (at - start).length() < self.cur_speed * dt * 0.25 {
            self.repath = 0.0;
        }
        if grid.in_safe(grid.cell(at)) && !grid.in_safe(grid.cell(start)) {
            at = start;
            self.cur_speed = 0.0;
        }
        self.at = at;
        let moved = if dt > 0.0 { (at - start).length() / dt } else { 0.0 };
        if moved < 0.15 {
            self.play("idle", 1.0);
        } else if moved < 2.6 {
            self.play("walk", (moved / 1.6).clamp(0.5, 1.6));
        } else {
            self.play("run", (moved / 4.5).clamp(0.7, 1.5));
        }
        self.stride += moved * dt / if moved < 2.6 { 0.75 } else { 1.2 };
        self.sway = if statue { 0.0 } else { 0.035 * (self.stride * std::f32::consts::PI).sin() * (moved / 1.2).min(1.0) };
        if self.pausing > 0.0 {
            let g = self.glance * (dt * 2.0).min(1.0);
            self.face_yaw(self.yaw + g, 1.6, dt);
            self.glance *= 1.0 - (dt * 2.0).min(1.0);
        } else if heading != Vec3::ZERO && !(statue && moved < 0.05) {
            self.face(heading, if statue { 30.0 } else if moved < 2.6 { 3.5 } else { 5.0 }, dt);
        } else {
            self.flinch = (self.flinch - dt).max(0.0);
        }
    }

    fn stand(&mut self, grid: &mut Grid, dt: f32, close_in: bool, target: Vec3, out: &mut Effects) {
        let here = grid.cell(self.at);
        self.walk(grid, here, 0.0, dt, close_in, target, out);
    }

    /// One step of the monster (HearthMonsterComponent::OnTick).
    pub fn think(&mut self, grid: &mut Grid, s: &Senses) -> Effects {
        let mut out = Effects::default();
        let dt = s.dt;
        // Shot: bullets hurt it (some kinds shrug them off), and it knows where they came from.
        if s.hit > 0.0 && self.health > 0.0 {
            let mut damage = s.hit;
            match self.kind.as_str() {
                "Scp096" => {
                    damage = 0.0;
                    self.slowed = 0.8;
                    if self.mood == 0 {
                        self.mood = 1;
                        self.mood_time = 6.0;
                    }
                }
                "Scp106" => {
                    damage = 0.0;
                    if self.sink < 0.0 && self.away_for <= 0.0 && self.rise <= 0.0 {
                        self.sink = 0.0;
                    }
                }
                "Scp173" => damage = 0.0,
                "Faceling" => self.provoked = 12.0,
                _ => {}
            }
            self.health -= damage;
            if self.health <= 0.0 {
                self.set_loop(&mut out, false);
                self.cry(&mut out, Cry::Die, true);
            } else if damage > 0.0 {
                self.cry(&mut out, Cry::Hurt, true);
                self.flinch = 0.28;
            }
            if let Some(p) = s.player {
                self.heard_at = p;
                self.since_heard = 0.0;
            }
            self.fleeing = (self.fleeing - 1.0).max(0.0);
        }
        let Some(player) = s.player.filter(|_| s.enabled) else {
            self.state = if s.enabled { "Waiting for the level".into() } else { "Off".into() };
            return out;
        };
        let name = s.player_name.clone();
        // Hearing: a new footstep within the hearing distance.
        self.since_heard += dt;
        let flat = Vec3::new(player.x - self.at.x, player.y - self.at.y, 0.0);
        let distance = flat.length();
        if let Some(seen) = self.steps_seen {
            if s.steps > seen && distance <= self.hearing {
                self.heard_at = player;
                self.since_heard = 0.0;
                out.heard = s.steps - seen;
            }
        }
        self.steps_seen = Some(s.steps);
        // Sounds now and then while near; the loops.
        self.sound_cooldown = (self.sound_cooldown - dt).max(0.0);
        self.alert_cooldown = (self.alert_cooldown - dt).max(0.0);
        let moved = if dt > 0.0 { (self.at - self.last_at).length() / dt } else { 0.0 };
        self.last_at = self.at;
        if self.kind == "Scp173" || self.kind == "Mannequin" {
            self.set_loop(&mut out, moved > 0.2 && moved < 30.0 && distance < 40.0);
        } else if self.kind == "Scp096" {
            let on = self.mood == 0 && distance < 40.0;
            self.set_loop(&mut out, on);
        } else {
            self.idle_sound_in -= dt;
            if self.idle_sound_in <= 0.0 {
                self.idle_sound_in = 6.0 + self.rand_int(900) as f32 / 100.0;
                if distance < 30.0 && self.health > 0.0 {
                    self.cry(&mut out, Cry::Idle, false);
                }
            }
        }
        // A gunshot carries out to four times the hearing distance.
        if let Some(seen) = self.shots_seen {
            if s.shots > seen && distance <= self.hearing * 4.0 {
                self.heard_at = player;
                self.since_heard = 0.0;
            }
        }
        self.shots_seen = Some(s.shots);
        let ahead = self.ahead();
        let sees = distance <= self.sight && distance > 0.01 && ahead.dot(flat / distance) >= 0.5 && grid.line_of_sight(self.at, player);

        if self.health <= 0.0 {
            self.die(grid, dt);
            return out;
        }

        let in_beam = s.flashlight && distance < 11.0 && distance > 0.01 && s.player_ahead.dot(-flat / distance) >= 0.9 && grid.line_of_sight(player, self.at);
        self.lit = if in_beam { self.lit + dt } else { (self.lit - dt * 0.5).max(0.0) };
        if self.kind == "Smiler" && (self.lit > 1.2 || (s.flare > 0.3 && distance < 9.0)) {
            self.fleeing = 4.0;
            self.lit = 0.0;
            self.attack = -1.0;
        }
        self.fleeing = (self.fleeing - dt).max(0.0);
        self.attack_cooldown = (self.attack_cooldown - dt).max(0.0);
        self.slowed = (self.slowed - dt).max(0.0);
        if !self.has_floor {
            self.floor_z = self.at.z;
            self.has_floor = true;
        }
        let looked_at = distance > 0.01 && s.player_ahead.dot(-flat / distance) >= 0.8 && grid.line_of_sight(player, self.at);
        let face_player = |b: &mut Brain| {
            if distance > 0.01 {
                b.face(flat / distance, 8.0, dt);
            }
        };

        match self.kind.as_str() {
            "Faceling" => {
                if self.provoked > 0.0 {
                    self.provoked -= dt;
                    if self.attack < 0.0 && distance < 1.7 && self.attack_cooldown <= 0.0 {
                        self.attack = 0.0;
                        self.cry(&mut out, Cry::Attack, true);
                        self.struck = false;
                    }
                    if self.attack >= 0.0 {
                        let had = self.struck;
                        self.strike(grid, s, distance, flat, 0.10, 0.03, &mut out);
                        if !had && self.struck {
                            self.provoked = 0.0;
                            self.fleeing = 8.0;
                        }
                        return out;
                    }
                    let c = grid.cell(player);
                    self.walk(grid, c, self.speed * 1.6, dt, true, player, &mut out);
                    self.state = format!("Charging {name}");
                    return out;
                }
                if self.fleeing > 0.0 {
                    let away = if distance > 0.01 { -flat / distance } else { Vec3::Y };
                    let c = grid.cell(self.at + away * 14.0);
                    self.walk(grid, c, self.speed * 1.4, dt, false, player, &mut out);
                    self.state = "Running off".into();
                    return out;
                }
                if sees || (self.since_heard < 6.0 && distance < self.sight) {
                    out.sanity += 0.006 * dt;
                    if looked_at || distance <= 5.0 {
                        self.stand(grid, dt, false, player, &mut out);
                        face_player(self);
                        self.state = if looked_at { "Frozen, staring".into() } else { format!("Staring at {name}") };
                        return out;
                    }
                    let c = grid.cell(player);
                    self.walk(grid, c, self.speed * 0.5, dt, false, player, &mut out);
                    self.state = format!("Following {name}");
                    return out;
                }
                let g = self.wander_goal(grid);
                self.walk(grid, g, self.speed * 0.4, dt, false, player, &mut out);
                self.state = "Drifting".into();
                out
            }
            "Scp096" => {
                let face_shown = distance > 0.01 && ahead.dot(flat / distance) > 0.2;
                let sees_you = distance < 40.0 && grid.line_of_sight(self.at, player);
                let rage = 6.5 * if self.slowed > 0.0 { 0.3 } else { 1.0 };
                match self.mood {
                    0 => {
                        self.stand(grid, dt, false, player, &mut out);
                        self.play("idle", 0.5);
                        if looked_at && face_shown && distance < 25.0 {
                            self.mood = 1;
                            self.mood_time = 6.0;
                            out.sanity += 0.10;
                        }
                        self.state = "Crying".into();
                    }
                    1 => {
                        self.mood_time -= dt;
                        face_player(self);
                        self.play("idle", 3.0);
                        out.sanity += 0.01 * dt;
                        if self.mood_time <= 0.0 {
                            self.mood = 2;
                            self.cry(&mut out, Cry::Alert, true);
                            self.lost_for = 0.0;
                            self.heard_at = player;
                        }
                        self.state = "Screaming".into();
                    }
                    2 => {
                        if sees_you {
                            self.heard_at = player;
                            self.lost_for = 0.0;
                        } else {
                            self.lost_for += dt;
                        }
                        if self.attack < 0.0 && sees_you && distance < 1.8 {
                            self.attack = 0.0;
                            self.cry(&mut out, Cry::Attack, true);
                            self.struck = false;
                        }
                        if self.attack >= 0.0 {
                            let had = self.struck;
                            self.strike(grid, s, distance, flat, 1.0, 0.2, &mut out);
                            if !had && self.struck {
                                self.mood = 3;
                                self.mood_time = 25.0;
                            }
                            return out;
                        }
                        let c = grid.cell(self.heard_at);
                        self.walk(grid, c, rage, dt, sees_you, player, &mut out);
                        if self.lost_for > 4.0 && (grid.cell(self.at) == grid.cell(self.heard_at) || self.lost_for > 12.0) {
                            self.mood = 3;
                            self.mood_time = 25.0;
                        }
                        self.state = if self.lost_for > 0.0 { "Raging, lost sight".into() } else { format!("Raging at {name}") };
                    }
                    _ => {
                        if sees_you && distance < self.sight && ahead.dot(flat / distance.max(0.01)) >= 0.5 {
                            self.mood = 2;
                            self.cry(&mut out, Cry::Alert, true);
                            self.lost_for = 0.0;
                            self.heard_at = player;
                            return out;
                        }
                        self.mood_time -= dt;
                        let g = self.wander_goal(grid);
                        self.walk(grid, g, 1.6, dt, false, player, &mut out);
                        if self.mood_time <= 0.0 {
                            self.mood = 0;
                        }
                        self.state = "Wandering, searching".into();
                    }
                }
                out
            }
            "Scp106" => {
                if self.away_for > 0.0 {
                    self.away_for -= dt;
                    self.at.z = self.floor_z - 4.0;
                    if self.away_for <= 0.0 {
                        let angle = self.rand_int(6283) as f32 / 1000.0;
                        let radius = 18.0 + self.rand_int(800) as f32 / 100.0;
                        let c = grid.cell(player + Vec3::new(angle.cos(), angle.sin(), 0.0) * radius);
                        if grid.in_safe(c) {
                            self.away_for = 8.0;
                            return out;
                        }
                        self.at = grid.centre(c, self.floor_z - 2.6);
                        self.rise = 2.0;
                        self.path.clear();
                    }
                    self.state = "Under the floor".into();
                    return out;
                }
                if self.sink >= 0.0 {
                    self.sink += dt;
                    self.at.z = self.floor_z - self.sink * 1.4;
                    self.play("idle", 0.5);
                    if self.sink >= 2.0 {
                        self.sink = -1.0;
                        self.away_for = 120.0 + self.rand_int(60) as f32;
                    }
                    self.state = "Sinking into the floor".into();
                    return out;
                }
                if self.rise > 0.0 {
                    self.rise = (self.rise - dt).max(0.0);
                    self.at.z = self.floor_z - self.rise * 1.3;
                    face_player(self);
                    self.play("idle", 0.7);
                    self.state = "Rising out of the floor".into();
                    return out;
                }
                if sees {
                    out.sanity += 0.008 * dt;
                }
                if sees && distance < 1.3 {
                    out.damage += 0.25;
                    out.hit_by = Some(self.kind.clone());
                    out.sanity += 0.35;
                    let angle = self.rand_int(6283) as f32 / 1000.0;
                    let radius = 40.0 + self.rand_int(2000) as f32 / 100.0;
                    let c = grid.cell(player + Vec3::new(angle.cos(), angle.sin(), 0.0) * radius);
                    out.teleport = Some(grid.centre(c, player.z));
                    self.sink = 0.0;
                    self.state = format!("Dragged {name} down");
                    return out;
                }
                let speed = self.speed * if s.flare > 0.3 && distance < 9.0 { 0.5 } else { 1.0 } * if self.slowed > 0.0 { 0.5 } else { 1.0 };
                let c = grid.cell(player);
                self.walk(grid, c, speed, dt, sees, player, &mut out);
                self.state = if sees { format!("Coming for {name}") } else { "Following your trail".into() };
                out
            }
            "Scp173" | "Doll" | "Mannequin" | "Plush" | "Watcher" => {
                let facing = if distance > 0.01 { s.player_ahead.dot(-flat / distance) } else { 1.0 };
                let watched = (facing >= 0.25 || (distance < 3.0 && facing > -0.1)) && grid.line_of_sight(player, self.at);
                if self.kind == "Watcher" {
                    self.stand(grid, dt, distance < 25.0, player, &mut out);
                    if watched && distance < 25.0 {
                        out.sanity += 0.03 * dt;
                    }
                    self.state = if watched { "Staring back".into() } else { "Watching".into() };
                    return out;
                }
                if watched {
                    self.stand(grid, dt, false, player, &mut out);
                    self.state = "Watched (still)".into();
                    return out;
                }
                if self.kind == "Scp173" {
                    if distance < 1.3 {
                        out.damage += 1.0;
                        out.hit_by = Some(self.kind.clone());
                        out.sanity += 0.3;
                        self.cry(&mut out, Cry::Attack, true);
                        self.state = format!("Reached {name}");
                        return out;
                    }
                    let c = grid.cell(player);
                    self.walk(grid, c, 1.9, dt, true, player, &mut out);
                } else {
                    if distance < 1.3 && self.attack_cooldown <= 0.0 {
                        out.damage += if self.kind == "Plush" { 0.15 } else { 0.25 };
                        out.hit_by = Some(self.kind.clone());
                        out.sanity += 0.12;
                        self.attack_cooldown = 2.0;
                        self.cry(&mut out, Cry::Attack, true);
                        self.state = format!("Reached {name}");
                        return out;
                    }
                    let c = grid.cell(player);
                    self.walk(grid, c, self.speed, dt, true, player, &mut out);
                }
                self.state = "Moving (unwatched)".into();
                out
            }
            "Scarecrow" if !sees && self.since_heard >= 6.0 => {
                self.stand(grid, dt, false, player, &mut out);
                self.state = "Standing in the field".into();
                out
            }
            "Deathmoth" => {
                let hover = self.floor_z + 2.1 + 0.25 * (self.mood_time * 3.7).sin();
                self.mood_time += dt;
                self.at.z = hover;
                let drawn = (s.flashlight && distance < 20.0) || (sees && distance < 6.0);
                if drawn && distance < 1.4 && self.attack_cooldown <= 0.0 {
                    out.damage += 0.04;
                    out.hit_by = Some(self.kind.clone());
                    out.sanity += 0.03;
                    self.attack_cooldown = 1.2;
                }
                let swirl = Vec3::new((self.mood_time * 2.3).cos() * 0.8, (self.mood_time * 1.9).sin() * 0.8, 0.0);
                let goal = if drawn { grid.cell(player) } else { self.wander_goal(grid) };
                self.walk(grid, goal, if drawn { 4.0 } else { 1.4 }, dt, drawn, player + swirl, &mut out);
                self.state = if drawn { "Drawn to your light".into() } else { "Fluttering".into() };
                out
            }
            "Clump" => {
                self.mood_time += dt;
                self.scale = 1.0 + 0.05 * (self.mood_time * 2.6).sin();
                if distance < 2.0 && self.attack_cooldown <= 0.0 {
                    out.damage += 0.3;
                    out.hit_by = Some(self.kind.clone());
                    out.sanity += 0.05;
                    self.attack_cooldown = 2.0;
                }
                if distance < 25.0 {
                    out.sanity += 0.004 * dt;
                    let c = grid.cell(player);
                    self.walk(grid, c, 1.0, dt, true, player, &mut out);
                    self.state = format!("Rolling after {name}");
                } else {
                    let g = self.wander_goal(grid);
                    self.walk(grid, g, 0.5, dt, false, player, &mut out);
                    self.state = "Rolling".into();
                }
                out
            }
            "Scp939" => {
                let touches = distance < 2.2;
                if self.attack < 0.0 && touches && self.attack_cooldown <= 0.0 {
                    self.attack = 0.0;
                    self.cry(&mut out, Cry::Attack, true);
                    self.struck = false;
                }
                if self.attack >= 0.0 {
                    self.strike(grid, s, distance, flat, 0.35, 0.05, &mut out);
                    return out;
                }
                if self.since_heard < 8.0 {
                    let c = grid.cell(self.heard_at);
                    self.walk(grid, c, 4.5, dt, touches, player, &mut out);
                    self.state = format!("Heard you · {} m", ((self.heard_at - self.at).length() + 0.5) as i32);
                } else {
                    let g = self.wander_goal(grid);
                    self.walk(grid, g, 1.2, dt, false, player, &mut out);
                    self.state = "Listening".into();
                }
                out
            }
            _ => {
                if sees && matches!(self.kind.as_str(), "Frostwraith" | "Partygoer" | "Clown" | "Dancer") {
                    out.sanity += 0.008 * dt;
                }
                self.hunt(grid, s, player, flat, distance, sees, out)
            }
        }
    }

    /// The Smiler and every other kind: strikes up close, backs off from light, hunts what it sees, follows what it
    /// hears, wanders otherwise.
    #[allow(clippy::too_many_arguments)]
    fn hunt(&mut self, grid: &mut Grid, s: &Senses, player: Vec3, flat: Vec3, distance: f32, sees: bool, mut out: Effects) -> Effects {
        let dt = s.dt;
        let name = &s.player_name;
        if sees && self.kind == "Smiler" {
            out.sanity += 0.012 * dt;
        }
        let squared = self.ahead().dot(flat / distance.max(0.01)) >= 0.9;
        if self.attack < 0.0 && self.fleeing <= 0.0 && sees && distance < 1.7 && self.attack_cooldown <= 0.0 && !squared {
            self.face(flat, 9.0, dt);
            self.play("idle", 1.0);
            self.state = format!("Squaring up to {name}");
            return out;
        }
        if self.attack < 0.0 && self.fleeing <= 0.0 && sees && distance < 1.7 && self.attack_cooldown <= 0.0 {
            self.attack = 0.0;
            self.struck = false;
            self.cry(&mut out, Cry::Attack, true);
        }
        if self.attack >= 0.0 {
            let damage = match self.kind.as_str() {
                "Skinstealer" => 0.25,
                "Hound" => 0.12,
                "Wretch" => 0.10,
                "Scp049" => 0.5,
                "Diver" | "Nurse" => 0.25,
                "Crawler" | "Patient" => 0.12,
                "Miner" | "Farmthing" | "Scarecrow" => 0.2,
                _ => 0.15,
            };
            self.strike(grid, s, distance, flat, damage, 0.03, &mut out);
            return out;
        }
        let (state, goal, speed) = if self.fleeing > 0.0 {
            let away = if distance > 0.01 { -flat / distance } else { Vec3::Y };
            ("Backing away from the light".to_string(), grid.cell(self.at + away * 12.0), self.speed * 1.3)
        } else if sees {
            if self.kind == "Skinstealer" && distance > 6.0 {
                (format!("Walking up to {name}"), grid.cell(player), 1.2)
            } else {
                (format!("Hunting {name}"), grid.cell(player), self.speed)
            }
        } else if self.since_heard < 6.0 {
            (format!("Hears footsteps · {} m", ((self.heard_at - self.at).length() + 0.5) as i32), grid.cell(self.heard_at), self.speed)
        } else {
            let g = self.wander_goal(grid);
            ("Wandering".to_string(), g, self.speed * 0.4)
        };
        let close = sees && self.fleeing <= 0.0;
        self.walk(grid, goal, speed, dt, close, player, &mut out);
        self.state = state;
        out
    }

    /// Dead: it falls back hard, lies there a moment, then sinks into the dark.
    fn die(&mut self, grid: &mut Grid, dt: f32) {
        if self.since_death == 0.0 {
            self.death_yaw = self.yaw;
            let four = matches!(self.kind.as_str(), "Hound" | "Scp939" | "Crawler");
            let r = Quat::from_rotation_z(self.death_yaw);
            let back = r * if four { Vec3::X } else { Vec3::NEG_Y };
            let reach = 1.9 * self.scale.max(0.5);
            // lands short of a wall behind it, and where its body lies is clear of the walls
            let mut at = self.at;
            for _ in 0..14 {
                let mut clear = true;
                let mut along = 0.4;
                while along <= reach && clear {
                    let lying = at + back * along;
                    clear = (grid.push_out(lying, 0.22) - lying).length() < 0.001;
                    along += 0.3;
                }
                if clear {
                    break;
                }
                at = grid.collide(at, at - back * 0.15, self.radius);
            }
            self.death_at = grid.push_out(at, self.radius);
            self.clip_speed = 0.0; // the pose it died in, frozen
        }
        self.since_death += dt;
        let fall = (self.since_death / 0.55).min(1.0);
        let eased = fall * fall;
        let bounce = if fall >= 1.0 { (-9.0 * (self.since_death - 0.55)).exp() * ((self.since_death - 0.55) * 30.0).sin() * 0.06 } else { 0.0 };
        self.fallen = 84f32.to_radians() * eased - bounce;
        self.at = self.death_at;
        self.at.z = self.death_at.z - 0.12 * eased - if self.since_death > 2.2 { (self.since_death - 2.2) * 0.9 } else { 0.0 };
        self.state = "Dead".into();
    }
}

/// C's remainder(): x - n * round(x / n), so the result is within ±n/2.
fn remainder(x: f32, n: f32) -> f32 {
    x - n * (x / n).round()
}

#[cfg(test)]
mod tests {
    use super::*;

    fn senses(player: Vec3, dt: f32) -> Senses {
        Senses { dt, player: Some(player), player_ahead: Vec3::Y, ..Senses::default() }
    }

    #[test]
    fn the_grid_knows_the_walls_and_finds_a_way_through_the_doorways() {
        let mut g = Grid::new(Settings::default());
        // Every cell of a chunk away from the spawn (an ordinary hall chunk) is reachable from its corner.
        let (cx, cy) = (3..20).map(|i| (i, 4)).find(|&(x, y)| level0::level0_zone(&g.settings, x, y) == 0).unwrap();
        let from = (cx * 6, cy * 6);
        let mut reached = 0;
        for x in from.0..from.0 + 6 {
            for y in from.1..from.1 + 6 {
                if (x, y) == from {
                    continue;
                }
                let p = g.find_path(from, (x, y));
                if !p.is_empty() {
                    reached += 1;
                    // each step through an open edge
                    let mut c = from;
                    for &n in &p {
                        assert!(g.open(c, n.0 - c.0, n.1 - c.1), "{c:?} -> {n:?}");
                        c = n;
                    }
                }
            }
        }
        assert_eq!(reached, 35);
        // Never into the spawn room from outside.
        assert!(g.find_path((10, 10), (0, 0)).is_empty());
        assert!(g.in_safe((4, 4)) && !g.in_safe((5, 0)));
        // A wall blocks sight; the open room doesn't.
        assert!(g.line_of_sight(Vec3::new(2.0, 2.0, 1.0), Vec3::new(10.0, 10.0, 1.0)), "across the open spawn room");
    }

    #[test]
    fn the_kinds_have_the_cpp_games_numbers() {
        assert_eq!(stats("Smiler"), (4.2, 14.0, 9.0, 160.0, -90.0));
        assert_eq!(stats("Scp939").1, 0.0, "blind");
        assert_eq!(stats("Hound").4, 90.0);
        assert_eq!(stats("Wrangler").3, 700.0);
        assert_eq!(stats("Deathmoth").3, 25.0);
        assert!((remainder(4.0, std::f32::consts::TAU) - (4.0 - std::f32::consts::TAU)).abs() < 1e-5);
    }

    #[test]
    fn a_smiler_hears_hunts_strikes_and_backs_off_from_the_flashlight() {
        let mut g = Grid::new(Settings::default());
        // Out in the halls, east of the spawn room, the player a few cells away in the open.
        let start = g.centre((14, 2), 0.0);
        let mut m = Brain::new("Smiler 1", "Smiler", start, 0.0, 1);
        let mut player = g.centre((14, 2), 0.9) + Vec3::new(0.0, 3.0, 0.0);
        // facing it: it sees and runs at you
        m.yaw = 0.0;
        let mut hurt = 0.0;
        let mut struck = false;
        for _ in 0..(6 * 60) {
            let e = m.think(&mut g, &senses(player, 1.0 / 60.0));
            hurt += e.damage;
            struck |= e.damage > 0.0;
        }
        assert!(struck && (hurt - 0.15 * (hurt / 0.15).round()).abs() < 1e-4, "struck for 0.15 a blow: {hurt}");
        assert!((m.at - player).truncate().length() < 2.5, "closed in: {:?}", m.at);
        // The flashlight on it for over 1.2 s: it backs off.
        let mut s = senses(player, 1.0 / 60.0);
        s.flashlight = true;
        s.player_ahead = (m.at - player).truncate().normalize().extend(0.0);
        for _ in 0..90 {
            m.think(&mut g, &s);
        }
        assert_eq!(m.state, "Backing away from the light");
        // Shot to death: it falls and lies down.
        player += Vec3::ZERO;
        let mut s = senses(player, 1.0 / 60.0);
        s.hit = 200.0;
        let e = m.think(&mut g, &s);
        assert!(e.cries.contains(&Cry::Die) && m.dead());
        s.hit = 0.0;
        for _ in 0..60 {
            m.think(&mut g, &s);
        }
        assert!(m.fallen > 1.3 && m.state == "Dead");
    }

    #[test]
    fn scp173_only_moves_while_nobody_looks_and_monsters_stay_out_of_the_spawn_room() {
        let mut g = Grid::new(Settings::default());
        let start = g.centre((14, 2), 0.0);
        let mut m = Brain::new("173", "Scp173", start, 0.0, 2);
        let player = start + Vec3::new(0.0, 3.0, 0.9);
        let mut s = senses(player, 1.0 / 60.0);
        s.player_ahead = (start - player).truncate().normalize().extend(0.0);
        for _ in 0..120 {
            m.think(&mut g, &s);
        }
        assert_eq!(m.at, start, "watched: still");
        s.player_ahead = -s.player_ahead;
        for _ in 0..120 {
            m.think(&mut g, &s);
        }
        assert!(m.at != start, "unwatched: it moves");
        // A hunter after a player in the spawn room never goes in.
        let mut h = Brain::new("Hound 1", "Hound", g.centre((7, 0), 0.0), 0.0, 3);
        let inside = Vec3::new(2.0, 2.0, 0.9);
        for _ in 0..(20 * 60) {
            h.think(&mut g, &senses(inside, 1.0 / 60.0));
            assert!(!g.in_safe(g.cell(h.at)) || g.in_safe(g.cell(Vec3::new(28.0, 0.0, 0.0))), "never inside: {:?}", h.at);
        }
    }
}
