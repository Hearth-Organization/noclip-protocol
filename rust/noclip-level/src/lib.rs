//! The Backrooms' map generator (Gem/Source/Level/Level0Layout.cpp), line for line in Rust: the same hashes, the same
//! random streams in the same order, the same float maths, so a seed gives every machine the same chunks in both.
//! Names follow the C++ (m_walls is walls, GenerateChunk is generate_chunk).
// A faithful port: the C++'s own float literals (1.5707963f, 6.2831853f, 3.14159265f) and its index loops stay as they
// are, so both make bit-for-bit the same maps.
#![allow(clippy::approx_constant, clippy::excessive_precision, clippy::needless_range_loop, clippy::manual_range_contains,
    clippy::collapsible_else_if, clippy::nonminimal_bool, clippy::too_many_arguments)]

pub mod clutter {
    #[derive(Clone, Copy, Debug, PartialEq, Eq)]
    pub enum Place {
        Wall,
        Free,
        Big,
        Small,
    }
    #[derive(Clone, Copy, Debug)]
    pub struct Kind {
        pub name: &'static str,
        pub place: Place,
        pub width: f32,
        pub depth: f32,
        pub height: f32,
        pub weight: [i32; 3],
        pub blocks: bool,
    }
    #[derive(Clone, Copy, Debug)]
    pub struct ScenePiece {
        pub kind: i32,
        pub x: f32,
        pub y: f32,
        pub yaw_degrees: f32,
    }
    #[derive(Clone, Copy, Debug)]
    pub struct Scene {
        pub name: &'static str,
        pub weight: [i32; 3],
        pub pieces: &'static [ScenePiece],
    }
    include!(concat!(env!("OUT_DIR"), "/catalog.rs"));
}

use clutter::{Kind, Place, KINDS, SCENES};

#[derive(Clone, Debug)]
pub struct Settings {
    pub seed: u64,
    pub chunk_cells: i32,
    pub cell_size: f32,
    pub ceiling_height: f32,
    pub wall_thickness: f32,
    pub open_fraction: f32,
    pub border_extra_open: f32,
    pub room_chance: f32,
    pub light_fraction: f32,
    pub pillar_chance: f32,
    pub pillar_size: f32,
    pub spawn_room_radius: i32,
    pub dark_zone_share: f32,
    pub dark_zone_scale: f32,
    pub decal_chance: f32,
    pub working_lights: f32,
    pub style: i32,
    pub light_spacing: i32,
    pub prop_chance: f32,
    pub pickup_chance: f32,
    pub noclip_chance: f32,
    pub exit_chance: f32,
    pub clutter_chance: f32,
    pub scatter_chance: f32,
    pub catalog: i32,
    pub layout: i32,
    pub light: i32,
    pub wall_height: f32,
}

impl Default for Settings {
    fn default() -> Settings {
        Settings {
            seed: 1,
            chunk_cells: 6,
            cell_size: 4.0,
            ceiling_height: 3.0,
            wall_thickness: 0.2,
            open_fraction: 0.2,
            border_extra_open: 0.15,
            room_chance: 0.35,
            light_fraction: 0.35,
            pillar_chance: 0.6,
            pillar_size: 0.8,
            spawn_room_radius: 3,
            dark_zone_share: 0.4,
            dark_zone_scale: 3.5,
            decal_chance: 0.3,
            working_lights: 0.66,
            style: 0,
            light_spacing: 1,
            prop_chance: 0.0,
            pickup_chance: 0.05,
            noclip_chance: 0.08,
            exit_chance: 0.22,
            clutter_chance: 0.6,
            scatter_chance: 0.4,
            catalog: -1,
            layout: 0,
            light: 1,
            wall_height: 0.0,
        }
    }
}

#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Box3 {
    pub cx: f32,
    pub cy: f32,
    pub cz: f32,
    pub sx: f32,
    pub sy: f32,
    pub sz: f32,
}

fn bx(cx: f32, cy: f32, cz: f32, sx: f32, sy: f32, sz: f32) -> Box3 {
    Box3 { cx, cy, cz, sx, sy, sz }
}

#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Point {
    pub x: f32,
    pub y: f32,
    pub z: f32,
}

fn pt(x: f32, y: f32, z: f32) -> Point {
    Point { x, y, z }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum LightState {
    Working = 0,
    Flickering,
    Dead,
    Dying,
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Light {
    pub position: Point,
    pub state: LightState,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum DecalType {
    Wet = 0,
    Mold,
    Worn,
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Decal {
    pub position: Point,
    pub yaw_radians: f32,
    pub size: f32,
    pub kind: DecalType,
}

#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Exit {
    pub at: Point,
    pub yaw: f32,
    pub kind: i32,
    pub half_x: f32,
    pub half_y: f32,
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Pickup {
    pub at: Point,
    pub kind: i32,
    pub index: i32,
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Clutter {
    pub at: Point,
    pub yaw: f32,
    pub kind: i32,
}

#[derive(Clone, Debug, PartialEq)]
pub struct ChunkLayout {
    pub chunk_x: i32,
    pub chunk_y: i32,
    pub walls: Vec<Box3>,
    pub pillars: Vec<Box3>,
    pub floor: Box3,
    pub ceiling: Box3,
    pub lights: Vec<Light>,
    pub decals: Vec<Decal>,
    pub props: Vec<Box3>,
    pub noclip_spots: Vec<Point>,
    pub exits: Vec<Exit>,
    pub floor_parts: Vec<Box3>,
    pub has_slabs: bool,
    pub frames: Vec<Box3>,
    pub voids: Vec<Box3>,
    pub screens: Vec<Box3>,
    pub pickups: Vec<Pickup>,
    pub clutter: Vec<Clutter>,
}

impl Default for ChunkLayout {
    fn default() -> ChunkLayout {
        ChunkLayout {
            chunk_x: 0,
            chunk_y: 0,
            walls: vec![],
            pillars: vec![],
            floor: Box3::default(),
            ceiling: Box3::default(),
            lights: vec![],
            decals: vec![],
            props: vec![],
            noclip_spots: vec![],
            exits: vec![],
            floor_parts: vec![],
            has_slabs: true,
            frames: vec![],
            voids: vec![],
            screens: vec![],
            pickups: vec![],
            clutter: vec![],
        }
    }
}

/// The intro facility (style 3): where the player starts, the terminal, and Breach 4-A.
pub mod facility {
    pub const START_X: f32 = 10.0;
    pub const START_Y: f32 = 6.0;
    pub const TERMINAL_X: f32 = 19.4;
    pub const TERMINAL_Y: f32 = 16.0;
    pub const BREACH_X: f32 = 10.0;
    pub const BREACH_Y: f32 = 40.0;
}

/// Breach 4-A's Level 0 end, against the spawn room's south wall.
pub mod level0_breach {
    pub const X: f32 = 2.0;
    pub const Y: f32 = -11.6;
    pub const ARRIVE_X: f32 = 2.0;
    pub const ARRIVE_Y: f32 = -9.0;
}

// ---------------------------------------------------------------- hashing (platform-independent)

pub fn mix(mut z: u64) -> u64 {
    z = z.wrapping_add(0x9E37_79B9_7F4A_7C15);
    z = (z ^ (z >> 30)).wrapping_mul(0xBF58_476D_1CE4_E5B9);
    z = (z ^ (z >> 27)).wrapping_mul(0x94D0_49BB_1331_11EB);
    z ^ (z >> 31)
}

pub fn hash(seed: u64, a: i64, b: i64, c: i64, d: i64) -> u64 {
    let mut h = mix(seed);
    h = mix(h ^ a as u64);
    h = mix(h ^ b as u64);
    h = mix(h ^ c as u64);
    h = mix(h ^ d as u64);
    h
}

fn h3(seed: u64, a: i64, b: i64, c: i64) -> u64 {
    hash(seed, a, b, c, 0)
}

/// [0, 1)
pub fn unit(h: u64) -> f32 {
    (h >> 40) as f32 / (1u64 << 24) as f32
}

struct Rng {
    state: u64,
}

impl Rng {
    fn new(seed: u64) -> Rng {
        Rng { state: seed }
    }
    fn next(&mut self) -> u64 {
        self.state = self.state.wrapping_add(0x9E37_79B9_7F4A_7C15);
        mix(self.state)
    }
    fn next_unit(&mut self) -> f32 {
        unit(self.next())
    }
    fn next_int(&mut self, n: i32) -> i32 {
        if n <= 1 {
            0
        } else {
            (self.next() % n as u64) as i32
        }
    }
}

fn floor_div(a: i32, b: i32) -> i32 {
    let mut q = a / b;
    if a % b != 0 && ((a < 0) != (b < 0)) {
        q -= 1;
    }
    q
}

fn modp(a: i32, b: i32) -> i32 {
    let m = a % b;
    if m < 0 {
        m + b
    } else {
        m
    }
}

const TAG_BORDER_GUARANTEED: i64 = 11;
const TAG_BORDER_EXTRA: i64 = 12;
const TAG_CHUNK: i64 = 13;
const TAG_LIGHT: i64 = 14;
const TAG_ZONE: i64 = 15;
const TAG_DECAL: i64 = 16;
const TAG_SMALL_ROOM: i64 = 17;
const TAG_SPAWN_LIGHT: i64 = 18;
const TAG_PROP: i64 = 19;
const TAG_NOCLIP: i64 = 20;
const TAG_PICKUP: i64 = 21;
const TAG_CLUTTER: i64 = 22;
const TAG_EXIT: i64 = 23;

fn smooth(t: f32) -> f32 {
    t * t * (3.0 - 2.0 * t)
}

pub fn is_border_open(s: &Settings, vertical: bool, line_index: i32, cell: i32) -> bool {
    let n = s.chunk_cells;
    let segment = floor_div(cell, n);
    let local = modp(cell, n);
    let h = hash(s.seed, TAG_BORDER_GUARANTEED, vertical as i64, line_index as i64, segment as i64);
    let first = (h % n as u64) as i32;
    let second = (first + 1 + ((h >> 32) % (1i32.max(n - 1)) as u64) as i32) % n;
    if local == first || local == second {
        return true;
    }
    unit(hash(s.seed, TAG_BORDER_EXTRA, vertical as i64, line_index as i64, cell as i64)) < s.border_extra_open
}

pub fn dark_zone_value(s: &Settings, cell_x: i32, cell_y: i32) -> f32 {
    let scale = 1.0f32.max(s.dark_zone_scale);
    let fx = cell_x as f32 / scale;
    let fy = cell_y as f32 / scale;
    let x0 = fx.floor() as i32;
    let y0 = fy.floor() as i32;
    let tx = smooth(fx - x0 as f32);
    let ty = smooth(fy - y0 as f32);
    let lattice = |x: i32, y: i32| unit(h3(s.seed, TAG_ZONE, x as i64, y as i64));
    let a = lattice(x0, y0) + (lattice(x0 + 1, y0) - lattice(x0, y0)) * tx;
    let b = lattice(x0, y0 + 1) + (lattice(x0 + 1, y0 + 1) - lattice(x0, y0 + 1)) * tx;
    a + (b - a) * ty
}

pub fn world_to_chunk(s: &Settings, x: f32, y: f32) -> (i32, i32) {
    let chunk = s.cell_size * s.chunk_cells as f32;
    ((x / chunk).floor() as i32, (y / chunk).floor() as i32)
}

pub fn apply_style(s: &mut Settings) {
    match s.style {
        1 => {
            s.chunk_cells = 6;
            s.cell_size = 8.0;
            s.ceiling_height = 5.0;
            s.wall_thickness = 0.3;
            s.open_fraction = 0.8;
            s.border_extra_open = 0.5;
            s.room_chance = 0.5;
            s.pillar_chance = 0.9;
            s.pillar_size = 0.9;
            s.spawn_room_radius = 1;
            s.dark_zone_scale = 3.0;
            s.decal_chance = 0.45;
            s.light_spacing = 1;
            s.prop_chance = 0.2;
            s.clutter_chance = 0.65;
            s.scatter_chance = 0.3;
        }
        3 => {
            s.chunk_cells = 1;
            s.cell_size = 64.0;
            s.ceiling_height = 3.2;
            s.wall_thickness = 0.3;
            s.spawn_room_radius = 0;
            s.noclip_chance = 0.0;
            s.light_spacing = 1;
            s.prop_chance = 0.0;
            s.clutter_chance = 0.0;
            s.scatter_chance = 0.0;
        }
        2 => {
            s.pickup_chance = 0.03;
            s.chunk_cells = 8;
            s.cell_size = 3.0;
            s.ceiling_height = 2.6;
            s.wall_thickness = 0.25;
            s.open_fraction = 0.06;
            s.border_extra_open = 0.1;
            s.room_chance = 0.12;
            s.pillar_chance = 0.0;
            s.spawn_room_radius = 1;
            s.dark_zone_scale = 4.0;
            s.decal_chance = 0.35;
            s.light_spacing = 2;
            s.prop_chance = 0.65;
            s.clutter_chance = 0.5;
            s.scatter_chance = 0.4;
        }
        _ => {}
    }
}

pub fn apply_catalog(s: &mut Settings, number: i32, layout: i32, light: i32) {
    const NEAREST: [i32; 7] = [0, 1, 2, 0, 1, 0, 2];
    s.catalog = number;
    s.layout = if !(0..=6).contains(&layout) { 0 } else { layout };
    s.light = if !(0..=4).contains(&light) { 1 } else { light };
    s.style = NEAREST[s.layout as usize];
    apply_style(s);
    s.spawn_room_radius = 1;
    s.wall_height = 0.0;
    s.prop_chance = 0.0;
    match s.layout {
        0 => {
            s.chunk_cells = 6;
            s.cell_size = 4.0;
            s.ceiling_height = 3.0;
        }
        1 => {
            s.chunk_cells = 6;
            s.cell_size = 8.0;
            s.ceiling_height = 5.0;
        }
        2 => {
            s.chunk_cells = 8;
            s.cell_size = 3.0;
            s.ceiling_height = 2.6;
        }
        3 => {
            s.chunk_cells = 6;
            s.cell_size = 10.0;
            s.ceiling_height = 8.0;
            s.wall_height = 2.4;
            s.spawn_room_radius = 0;
            s.open_fraction = 1.0;
            s.border_extra_open = 1.0;
            s.room_chance = 0.0;
            s.pillar_chance = 0.3;
            s.pillar_size = 2.6;
            s.light_spacing = 1;
            s.decal_chance = 0.0;
            s.clutter_chance = 0.0;
            s.scatter_chance = 0.0;
        }
        4 => {
            s.chunk_cells = 6;
            s.cell_size = 5.0;
            s.ceiling_height = 4.5;
            s.open_fraction = 0.3;
            s.border_extra_open = 0.2;
            s.room_chance = 0.3;
            s.pillar_chance = 0.85;
            s.pillar_size = 1.6;
            s.light_spacing = 2;
            s.clutter_chance = 0.2;
        }
        5 => {
            s.chunk_cells = 6;
            s.cell_size = 6.0;
            s.ceiling_height = 3.5;
            s.open_fraction = 0.6;
            s.border_extra_open = 0.4;
            s.room_chance = 0.6;
            s.pillar_chance = 0.5;
            s.pillar_size = 0.7;
            s.decal_chance = 0.0;
            s.clutter_chance = 0.1;
            s.scatter_chance = 0.05;
        }
        6 => {
            s.chunk_cells = 8;
            s.cell_size = 3.0;
            s.ceiling_height = 7.0;
            s.open_fraction = 0.08;
            s.room_chance = 0.1;
        }
        _ => {}
    }
    const DARK: [f32; 5] = [0.05, 0.3, 0.5, 0.7, 1.0];
    const WORKING: [f32; 5] = [0.95, 0.75, 0.55, 0.4, 0.0];
    s.dark_zone_share = DARK[s.light as usize];
    let w = s.working_lights / 0.66;
    s.working_lights = (if w < 1.0 { w } else { 1.0 }) * WORKING[s.light as usize];
}

pub fn spawn_point(s: &Settings) -> Point {
    if s.style == 3 {
        return pt(facility::START_X, facility::START_Y, 0.0);
    }
    pt(s.cell_size * 0.5, s.cell_size * 0.5, 0.0)
}

fn add_breach_frame(layout: &mut ChunkLayout, cx: f32, cy: f32) {
    layout.frames.push(bx(cx - 1.7, cy, 1.45, 0.4, 0.6, 2.9));
    layout.frames.push(bx(cx + 1.7, cy, 1.45, 0.4, 0.6, 2.9));
    layout.frames.push(bx(cx, cy, 3.03, 3.8, 0.6, 0.26));
}

fn generate_facility(s: &Settings, chunk_x: i32, chunk_y: i32) -> ChunkLayout {
    let mut layout = ChunkLayout { chunk_x, chunk_y, ..Default::default() };
    if chunk_x != 0 || chunk_y != 0 {
        layout.has_slabs = false;
        return layout;
    }
    let h = s.ceiling_height;
    let t = s.wall_thickness;
    let wall = |l: &mut ChunkLayout, x0: f32, y0: f32, x1: f32, y1: f32| {
        let along_x = (y1 - y0).abs() < 0.01;
        l.walls.push(if along_x {
            bx((x0 + x1) * 0.5, y0, h * 0.5, (x1 - x0).abs() + t, t, h)
        } else {
            bx(x0, (y0 + y1) * 0.5, h * 0.5, t, (y1 - y0).abs() + t, h)
        });
    };
    for (a, b, c, d) in [(8., 4., 8., 32.), (12., 4., 12., 15.), (12., 17., 12., 32.), (8., 4., 12., 4.), (12., 12., 20., 12.), (12., 20., 20., 20.), (20., 12., 20., 20.), (4., 32., 8., 32.), (12., 32., 16., 32.), (4., 32., 4., 44.), (16., 32., 16., 44.), (4., 44., 16., 44.)] {
        wall(&mut layout, a, b, c, d);
    }
    for cx in [4.6f32, 15.4] {
        for cy in [32.6f32, 43.4] {
            layout.pillars.push(bx(cx, cy, h * 0.5, 0.7, 0.7, h));
        }
    }
    let mut y = 6.0f32;
    while y <= 30.0 {
        layout.lights.push(Light { position: pt(10.0, y, h), state: LightState::Working });
        y += 4.0;
    }
    for (x, yy, st) in [(16.0, 14.0, LightState::Working), (16.0, 18.0, LightState::Working), (7.0, 36.0, LightState::Working), (13.0, 36.0, LightState::Working), (7.0, 42.0, LightState::Working), (13.0, 42.0, LightState::Flickering)] {
        layout.lights.push(Light { position: pt(x, yy, h), state: st });
    }
    layout.props.push(bx(facility::TERMINAL_X + 0.1, facility::TERMINAL_Y, 0.6, 0.5, 0.9, 1.2));
    layout.screens.push(bx(facility::TERMINAL_X - 0.18, facility::TERMINAL_Y, 1.42, 0.04, 0.78, 0.46));
    layout.noclip_spots.push(pt(facility::BREACH_X, facility::BREACH_Y, 0.0));
    add_breach_frame(&mut layout, facility::BREACH_X, facility::BREACH_Y);
    layout.floor = bx(12.0, 24.0, -0.05, 24.0, 48.0, 0.1);
    layout.ceiling = bx(12.0, 24.0, h + 0.05, 24.0, 48.0, 0.1);
    layout
}

fn radius(k: &Kind) -> f32 {
    0.5 * (k.width * k.width + k.depth * k.depth).sqrt()
}

pub fn generate_chunk(s: &Settings, chunk_x: i32, chunk_y: i32, shift: i32) -> ChunkLayout {
    if s.style == 3 {
        return generate_facility(s, chunk_x, chunk_y);
    }
    let n = s.chunk_cells;
    let nu = n as usize;
    let cell = s.cell_size;
    let thick = s.wall_thickness;
    let height = s.ceiling_height;
    let wall_height = if s.wall_height > 0.0 { s.wall_height } else { height };
    let pillar_height = if s.wall_height > 0.0 { s.wall_height * 2.2 } else { height };
    let base_x = chunk_x * n;
    let base_y = chunk_y * n;
    let (cx64, cy64) = (chunk_x as i64, chunk_y as i64);
    let mut rng = Rng::new(if shift == 0 { h3(s.seed, TAG_CHUNK, cx64, cy64) } else { hash(s.seed, TAG_CHUNK, cx64, cy64, shift as i64) });

    // h[x][y]: wall on line y (0..n) spanning cell x. v[x][y]: wall on line x (0..n) spanning cell y.
    let mut h = vec![vec![true; nu + 1]; nu];
    let mut v = vec![vec![true; nu]; nu + 1];
    for i in 0..nu {
        let ii = i as i32;
        h[i][0] = !is_border_open(s, false, base_y, base_x + ii);
        h[i][nu] = !is_border_open(s, false, base_y + n, base_x + ii);
        v[0][i] = !is_border_open(s, true, base_x, base_y + ii);
        v[nu][i] = !is_border_open(s, true, base_x + n, base_y + ii);
    }

    // 1. Perfect maze.
    let mut seen = vec![vec![false; nu]; nu];
    let mut stack: Vec<(i32, i32)> = Vec::new();
    let start_x = rng.next_int(n);
    let start_y = rng.next_int(n);
    seen[start_x as usize][start_y as usize] = true;
    stack.push((start_x, start_y));
    while let Some(&(x, y)) = stack.last() {
        let mut options = [(0i32, 0i32); 4];
        let mut count = 0usize;
        if x + 1 < n && !seen[(x + 1) as usize][y as usize] {
            options[count] = (x + 1, y);
            count += 1;
        }
        if x - 1 >= 0 && !seen[(x - 1) as usize][y as usize] {
            options[count] = (x - 1, y);
            count += 1;
        }
        if y + 1 < n && !seen[x as usize][(y + 1) as usize] {
            options[count] = (x, y + 1);
            count += 1;
        }
        if y - 1 >= 0 && !seen[x as usize][(y - 1) as usize] {
            options[count] = (x, y - 1);
            count += 1;
        }
        if count == 0 {
            stack.pop();
            continue;
        }
        let (nx, ny) = options[rng.next_int(count as i32) as usize];
        if nx == x {
            h[x as usize][y.max(ny) as usize] = false;
        } else {
            v[x.max(nx) as usize][y as usize] = false;
        }
        seen[nx as usize][ny as usize] = true;
        stack.push((nx, ny));
    }

    // 2. Knock out a share of the remaining interior walls.
    let mut interior: Vec<(bool, (usize, usize))> = Vec::new();
    for x in 0..nu {
        for y in 1..nu {
            if h[x][y] {
                interior.push((false, (x, y)));
            }
        }
    }
    for x in 1..nu {
        for y in 0..nu {
            if v[x][y] {
                interior.push((true, (x, y)));
            }
        }
    }
    let mut i = interior.len();
    while i > 1 {
        let j = rng.next_int(i as i32) as usize;
        interior.swap(i - 1, j);
        i -= 1;
    }
    let knock = (interior.len() as f32 * s.open_fraction) as usize;
    for &(vert, (a, b)) in interior.iter().take(knock) {
        if vert {
            v[a][b] = false;
        } else {
            h[a][b] = false;
        }
    }

    // 3. Sometimes one big open room.
    let open_room = |h: &mut Vec<Vec<bool>>, v: &mut Vec<Vec<bool>>, rx: i32, ry: i32, rw: i32, rd: i32| {
        for x in rx..n.min(rx + rw) {
            for y in (ry + 1)..n.min(ry + rd) {
                h[x as usize][y as usize] = false;
            }
        }
        for x in (rx + 1)..n.min(rx + rw) {
            for y in ry..n.min(ry + rd) {
                v[x as usize][y as usize] = false;
            }
        }
    };
    if rng.next_unit() < s.room_chance && n >= 3 {
        let rw = 2 + rng.next_int(2);
        let rd = 2 + rng.next_int(2);
        let rx = rng.next_int(1i32.max(n - rw));
        let ry = rng.next_int(1i32.max(n - rd));
        open_room(&mut h, &mut v, rx, ry, rw, rd);
    }

    // 3a. Small rooms, their own stream.
    {
        let mut room_rng = Rng::new(if shift == 0 { h3(s.seed, TAG_SMALL_ROOM, cx64, cy64) } else { hash(s.seed, TAG_SMALL_ROOM, cx64, cy64, shift as i64) });
        let mut attempt = 0;
        while attempt < 4 && n >= 3 {
            attempt += 1;
            let make = room_rng.next_unit() < s.room_chance;
            let wide = room_rng.next_unit() < 0.5;
            let long3 = room_rng.next_unit() < 0.4;
            let rw = if wide && long3 { 3 } else { 2 };
            let rd = if !wide && long3 { 3 } else { 2 };
            let rx = room_rng.next_int(1i32.max(n - rw + 1));
            let ry = room_rng.next_int(1i32.max(n - rd + 1));
            if !make {
                continue;
            }
            open_room(&mut h, &mut v, rx, ry, rw, rd);
        }
    }

    // 3b. The spawn room.
    let r = s.spawn_room_radius;
    let in_room = |gx: i32, gy: i32| gx >= -r && gx <= r && gy >= -r && gy <= r;
    let in_ring = |gx: i32, gy: i32| !in_room(gx, gy) && gx >= -r - 1 && gx <= r + 1 && gy >= -r - 1 && gy <= r + 1;
    let spawn_rule = |ax: i32, ay: i32, bx_: i32, by: i32| -> i32 {
        let a = in_room(ax, ay);
        let b = in_room(bx_, by);
        if a && b {
            return 0;
        }
        if a != b {
            let door_x = 1i32.max(r - 1);
            let north = (ay == r && by == r + 1) || (ay == r + 1 && by == r);
            let door = ax == bx_ && (ax == door_x || ax == -door_x) && north;
            return if door { 0 } else { 1 };
        }
        if in_ring(ax, ay) && in_ring(bx_, by) {
            return 0;
        }
        -1
    };
    if r > 0 {
        for x in 0..nu {
            for y in 0..=nu {
                let (xi, yi) = (x as i32, y as i32);
                let rule = spawn_rule(base_x + xi, base_y + yi - 1, base_x + xi, base_y + yi);
                if rule >= 0 {
                    h[x][y] = rule == 1;
                }
            }
        }
        for x in 0..=nu {
            for y in 0..nu {
                let (xi, yi) = (x as i32, y as i32);
                let rule = spawn_rule(base_x + xi - 1, base_y + yi, base_x + xi, base_y + yi);
                if rule >= 0 {
                    v[x][y] = rule == 1;
                }
            }
        }
    }

    let mut layout = ChunkLayout { chunk_x, chunk_y, ..Default::default() };
    let origin_x = base_x as f32 * cell;
    let origin_y = base_y as f32 * cell;
    let chunk_size = n as f32 * cell;

    // 4. Walls: one segment per cell edge.
    for y in 0..nu {
        for x in 0..nu {
            if h[x][y] {
                layout.walls.push(bx(origin_x + (x as f32 + 0.5) * cell, origin_y + y as f32 * cell, wall_height * 0.5, cell + thick, thick, wall_height));
            }
        }
    }
    for x in 0..nu {
        for y in 0..nu {
            if v[x][y] {
                layout.walls.push(bx(origin_x + x as f32 * cell, origin_y + (y as f32 + 0.5) * cell, wall_height * 0.5, thick, cell + thick, wall_height));
            }
        }
    }

    // 5. Pillars.
    for x in 1..nu {
        for y in 1..nu {
            let touching = h[x - 1][y] || h[x][y] || v[x][y - 1] || v[x][y];
            let gx = base_x + x as i32;
            let gy = base_y + y as i32;
            let room_inside = in_room(gx - 1, gy - 1) && in_room(gx, gy - 1) && in_room(gx - 1, gy) && in_room(gx, gy);
            let roll = rng.next_unit();
            if !touching && !room_inside && roll < s.pillar_chance {
                layout.pillars.push(bx(origin_x + x as f32 * cell, origin_y + y as f32 * cell, pillar_height * 0.5, s.pillar_size, s.pillar_size, pillar_height));
            }
        }
    }

    // 6. Slabs.
    layout.floor = bx(origin_x + chunk_size * 0.5, origin_y + chunk_size * 0.5, -0.05, chunk_size, chunk_size, 0.1);
    layout.ceiling = bx(origin_x + chunk_size * 0.5, origin_y + chunk_size * 0.5, height + 0.05, chunk_size, chunk_size, 0.1);

    // 6b. Breach 4-A's Level 0 end.
    let (bx0, by0) = (level0_breach::X, level0_breach::Y);
    if s.style == 0 && s.catalog < 0 && s.spawn_room_radius > 0 && bx0 >= origin_x && bx0 < origin_x + chunk_size && by0 >= origin_y && by0 < origin_y + chunk_size {
        add_breach_frame(&mut layout, bx0, by0);
    }

    // 7. Lights.
    let working = s.working_lights.clamp(0.05, 0.9);
    let fewer = 0.0f32.max(0.66 - working);
    let lit_flicker = 0.94f32.min(working + 0.16 + fewer * 0.25);
    let spawn_dead = 0.20 + fewer * 0.5;
    let spawn_flicker = spawn_dead + 0.06 + fewer * 0.1;
    let dark_at = |gx: i32, gy: i32| dark_zone_value(s, gx, gy) > 1.0 - s.dark_zone_share;
    for x in 0..n {
        for y in 0..n {
            let gx = base_x + x;
            let gy = base_y + y;
            let at = pt((gx as f32 + 0.5) * cell, (gy as f32 + 0.5) * cell, height);
            if s.light_spacing > 1 && modp(gx + gy, s.light_spacing) != 0 && !(gx == 0 && gy == 0) {
                continue;
            }
            if in_room(gx, gy) {
                let corner = r > 0 && gx == r && gy == r;
                let near_spawn = gx.abs() + gy.abs() <= 1;
                let roll = unit(h3(s.seed, TAG_SPAWN_LIGHT, gx as i64, gy as i64));
                let mut state = LightState::Working;
                if corner {
                    state = LightState::Flickering;
                } else if !near_spawn && roll < spawn_dead {
                    state = LightState::Dead;
                } else if !near_spawn && roll < spawn_flicker {
                    state = LightState::Flickering;
                }
                layout.lights.push(Light { position: at, state });
                continue;
            }
            let dark = dark_at(gx, gy);
            let roll = unit(h3(s.seed, TAG_LIGHT, gx as i64, gy as i64));
            let st = if dark {
                if roll < 0.05 {
                    Some(LightState::Flickering)
                } else if roll < 0.35 {
                    Some(LightState::Dead)
                } else {
                    None
                }
            } else if roll < working {
                Some(LightState::Working)
            } else if roll < working + 0.04 {
                Some(LightState::Dying)
            } else if roll < lit_flicker {
                Some(LightState::Flickering)
            } else if roll < 0.94 {
                Some(LightState::Dead)
            } else {
                None
            };
            if let Some(state) = st {
                layout.lights.push(Light { position: at, state });
            }
        }
    }

    // 8. Floor stains.
    for x in 0..n {
        for y in 0..n {
            let gx = base_x + x;
            let gy = base_y + y;
            let hd = h3(s.seed, TAG_DECAL, gx as i64, gy as i64);
            let dark = dark_at(gx, gy);
            let chance = s.decal_chance * if dark { 1.6 } else { 1.0 };
            if unit(hd) >= chance {
                continue;
            }
            let kind = unit(mix(hd ^ 1));
            let ty = if kind < if dark { 0.4 } else { 0.5 } {
                DecalType::Wet
            } else if kind < if dark { 0.65 } else { 0.85 } {
                DecalType::Worn
            } else {
                DecalType::Mold
            };
            let ox = (unit(mix(hd ^ 2)) - 0.5) * cell * 0.6;
            let oy = (unit(mix(hd ^ 3)) - 0.5) * cell * 0.6;
            layout.decals.push(Decal {
                position: pt((gx as f32 + 0.5) * cell + ox, (gy as f32 + 0.5) * cell + oy, 0.0),
                yaw_radians: unit(mix(hd ^ 4)) * 6.283_185_3,
                size: (1.5 + unit(mix(hd ^ 5)) * 1.8) * if s.style == 1 { 1.6 } else { 1.0 },
                kind: ty,
            });
        }
    }

    // 9. Props.
    if s.style == 1 && s.prop_chance > 0.0 {
        for x in 0..n {
            for y in 0..n {
                let gx = base_x + x;
                let gy = base_y + y;
                if in_room(gx, gy) {
                    continue;
                }
                let hp = h3(s.seed, TAG_PROP, gx as i64, gy as i64);
                if unit(hp) >= s.prop_chance {
                    continue;
                }
                let count = 1 + (unit(mix(hp ^ 1)) * 3.0) as i32;
                let cx = (gx as f32 + 0.5) * cell + (unit(mix(hp ^ 2)) - 0.5) * cell * 0.45;
                let cy = (gy as f32 + 0.5) * cell + (unit(mix(hp ^ 3)) - 0.5) * cell * 0.45;
                for i in 0..count {
                    let size = 1.0 + unit(mix(hp ^ (10 + i) as u64)) * 0.5;
                    let stacked = unit(mix(hp ^ (20 + i) as u64)) < 0.35;
                    let px = cx + (i % 2) as f32 * 1.6;
                    let py = cy + (i / 2) as f32 * 1.6;
                    layout.props.push(bx(px, py, size * 0.5, size, size, size));
                    if stacked {
                        let top = size * 0.8;
                        layout.props.push(bx(px, py, size + top * 0.5, top, top, top));
                    }
                }
            }
        }
    } else if s.style == 2 && s.prop_chance > 0.0 {
        let walls = layout.walls.clone();
        for wall in walls {
            let hp = h3(s.seed, TAG_PROP, (wall.cx * 2.0).floor() as i64, (wall.cy * 2.0).floor() as i64);
            if unit(hp) >= s.prop_chance {
                continue;
            }
            let along_x = wall.sx > wall.sy;
            let side = if unit(mix(hp ^ 1)) < 0.5 { -1.0 } else { 1.0 };
            let runs = if unit(mix(hp ^ 2)) < 0.3 { 2 } else { 1 };
            for r2 in 0..runs {
                let pipe = if r2 == 0 { 0.22 } else { 0.14 };
                let z = if r2 == 0 { height - 0.3 } else { 0.45 };
                let offset = thick * 0.5 + pipe * 0.5 + 0.04;
                layout.props.push(if along_x {
                    bx(wall.cx, wall.cy + side * offset, z, wall.sx, pipe, pipe)
                } else {
                    bx(wall.cx + side * offset, wall.cy, z, pipe, wall.sy, pipe)
                });
            }
        }
    }

    // 10. A noclip spot now and then.
    if s.noclip_chance > 0.0 {
        let hn = h3(s.seed, TAG_NOCLIP, cx64, cy64);
        let near_origin = chunk_x.abs() + chunk_y.abs() <= 1;
        if !near_origin && unit(hn) < s.noclip_chance {
            let cx = (mix(hn ^ 1) % n as u64) as i32;
            let cy = (mix(hn ^ 2) % n as u64) as i32;
            layout.noclip_spots.push(pt(((base_x + cx) as f32 + 0.5) * cell, ((base_y + cy) as f32 + 0.5) * cell, 0.0));
        }
    }

    // 11. Supplies.
    if s.pickup_chance > 0.0 && s.style <= 2 {
        let r = s.spawn_room_radius;
        let mut index = 0;
        for cy in 0..n {
            for cx in 0..n {
                let gx = base_x + cx;
                let gy = base_y + cy;
                if gx >= -r && gx <= r && gy >= -r && gy <= r {
                    continue;
                }
                let hp = h3(s.seed, TAG_PICKUP, gx as i64, gy as i64);
                if unit(hp) >= s.pickup_chance {
                    continue;
                }
                let roll = unit(mix(hp ^ 3));
                let kind = if roll < 0.42 {
                    0
                } else if roll < 0.64 {
                    1
                } else if roll < 0.77 {
                    2
                } else if roll < 0.87 {
                    3
                } else if roll < 0.96 {
                    4
                } else {
                    5
                };
                let jx = (unit(mix(hp ^ 4)) - 0.5) * 0.4 * cell;
                let jy = (unit(mix(hp ^ 5)) - 0.5) * 0.4 * cell;
                layout.pickups.push(Pickup { at: pt((gx as f32 + 0.5) * cell + jx, (gy as f32 + 0.5) * cell + jy, 0.0), kind, index });
                index += 1;
            }
        }
    }

    // 12. Clutter.
    if s.clutter_chance > 0.0 && s.style <= 2 {
        let level = s.style as usize;
        let inner = cell * 0.5 - thick * 0.5;
        let band = 0.95f32.min(cell * 0.25);
        let span = inner - band - 0.05;
        let middle = inner - band - 0.05;
        let open = cell * 0.5 - 0.25;
        let pick = |place: Place, hh: u64, fits: &dyn Fn(&Kind) -> bool| -> i32 {
            let mut total = 0;
            for k in KINDS {
                if k.place == place && k.weight[level] > 0 && fits(k) {
                    total += k.weight[level];
                }
            }
            if total == 0 {
                return -1;
            }
            let mut roll = (mix(hh) % total as u64) as i32;
            for (i, k) in KINDS.iter().enumerate() {
                if k.place == place && k.weight[level] > 0 && fits(k) {
                    roll -= k.weight[level];
                    if roll < 0 {
                        return i as i32;
                    }
                }
            }
            -1
        };
        let low_pipe = |wx: f32, wy: f32, side_sign: f32| -> bool {
            if s.style != 2 {
                return false;
            }
            let hp = h3(s.seed, TAG_PROP, (wx * 2.0).floor() as i64, (wy * 2.0).floor() as i64);
            if unit(hp) >= s.prop_chance {
                return false;
            }
            let side = if unit(mix(hp ^ 1)) < 0.5 { -1.0 } else { 1.0 };
            unit(mix(hp ^ 2)) < 0.3 && side == side_sign
        };
        for x in 0..nu {
            for y in 0..nu {
                let gx = base_x + x as i32;
                let gy = base_y + y as i32;
                if in_room(gx, gy) {
                    continue;
                }
                if s.style == 1 && unit(h3(s.seed, TAG_PROP, gx as i64, gy as i64)) < s.prop_chance {
                    continue;
                }
                let mx = origin_x + (x as f32 + 0.5) * cell;
                let my = origin_y + (y as f32 + 0.5) * cell;
                let mut busy = s.pickup_chance > 0.0 && unit(h3(s.seed, TAG_PICKUP, gx as i64, gy as i64)) < s.pickup_chance;
                for spot in &layout.noclip_spots {
                    busy = busy || ((spot.x - mx).abs() < 0.1 && (spot.y - my).abs() < 0.1);
                }
                let sides: [(bool, f32, f32); 4] = [(h[x][y], 0.0, -1.0), (h[x][y + 1], 0.0, 1.0), (v[x][y], -1.0, 0.0), (v[x + 1][y], 1.0, 0.0)];
                let walls = sides.iter().filter(|s| s.0).count();
                let hc = hash(s.seed, TAG_CLUTTER, gx as i64, gy as i64, shift as i64);
                let mut middle_used = busy;
                if unit(hc) < s.clutter_chance {
                    let mode = unit(mix(hc ^ 1));
                    if walls == 0 && !busy && mode < 0.45 {
                        let turn = (mix(hc ^ 2) % 4) as f32 * 1.570_796_3;
                        let c = turn.cos();
                        let sn = turn.sin();
                        let mut placed = false;
                        if unit(mix(hc ^ 3)) < 0.55 {
                            let total: i32 = SCENES.iter().map(|sc| sc.weight[level]).sum();
                            if total > 0 {
                                let mut roll = (mix(hc ^ 4) % total as u64) as i32;
                                let mut chosen = None;
                                for sc in SCENES {
                                    roll -= sc.weight[level];
                                    if roll < 0 {
                                        chosen = Some(sc);
                                        break;
                                    }
                                }
                                let mut fits = chosen.is_some();
                                if let Some(sc) = chosen {
                                    for piece in sc.pieces {
                                        if !fits {
                                            break;
                                        }
                                        let kind = &KINDS[piece.kind as usize];
                                        let px = piece.x * c - piece.y * sn;
                                        let py = piece.x * sn + piece.y * c;
                                        fits = px.abs() + radius(kind) * 0.85 <= open && py.abs() + radius(kind) * 0.85 <= open;
                                    }
                                    if fits {
                                        for piece in sc.pieces {
                                            layout.clutter.push(Clutter {
                                                at: pt(mx + piece.x * c - piece.y * sn, my + piece.x * sn + piece.y * c, 0.0),
                                                yaw: turn + piece.yaw_degrees * 0.017_453_29,
                                                kind: piece.kind,
                                            });
                                        }
                                        placed = true;
                                    }
                                }
                            }
                        }
                        if !placed {
                            let k = pick(Place::Big, hc ^ 5, &|kind: &Kind| radius(kind) <= open);
                            if k >= 0 {
                                let yaw = turn + (unit(mix(hc ^ 6)) - 0.5) * 0.25;
                                let room = open - radius(&KINDS[k as usize]);
                                layout.clutter.push(Clutter { at: pt(mx + (unit(mix(hc ^ 7)) - 0.5) * room, my + (unit(mix(hc ^ 8)) - 0.5) * room, 0.0), yaw, kind: k });
                                placed = true;
                            }
                        }
                        middle_used = middle_used || placed;
                    } else if walls > 0 && mode < 0.75 {
                        let want = if unit(mix(hc ^ 9)) < 0.3 { 2 } else { 1 };
                        let mut done = 0;
                        let mut used = 0u32;
                        let mut tries = 0u64;
                        while tries < 6 && done < want {
                            let t = tries;
                            tries += 1;
                            let side_index = (mix(hc ^ (10 + t)) % 4) as usize;
                            let side = sides[side_index];
                            if used & (1 << side_index) != 0 {
                                continue;
                            }
                            used |= 1 << side_index;
                            if !side.0 || low_pipe(mx + side.1 * cell * 0.5, my + side.2 * cell * 0.5, if side.1 + side.2 < 0.0 { 1.0 } else { -1.0 }) {
                                continue;
                            }
                            let k = pick(Place::Wall, hc ^ (20 + t), &|kind: &Kind| kind.depth <= band && kind.width * 0.5 <= span);
                            if k < 0 {
                                break;
                            }
                            let kind = &KINDS[k as usize];
                            let along = (unit(mix(hc ^ (30 + t))) - 0.5) * 2.0 * (span - kind.width * 0.5);
                            let out = inner - kind.depth * 0.5 - 0.03;
                            let yaw = side.1.atan2(-side.2);
                            layout.clutter.push(Clutter { at: pt(mx + side.1 * out - side.2 * along, my + side.2 * out + side.1 * along, 0.0), yaw, kind: k });
                            done += 1;
                        }
                    } else if !busy {
                        let limit = if walls == 0 { open - 0.6 } else { middle };
                        let k = pick(Place::Free, hc ^ 40, &|kind: &Kind| radius(kind) <= limit);
                        if k >= 0 {
                            let room = limit - radius(&KINDS[k as usize]);
                            layout.clutter.push(Clutter {
                                at: pt(mx + (unit(mix(hc ^ 41)) - 0.5) * 2.0 * room, my + (unit(mix(hc ^ 42)) - 0.5) * 2.0 * room, 0.0),
                                yaw: unit(mix(hc ^ 43)) * 6.283_185_3,
                                kind: k,
                            });
                            middle_used = true;
                        }
                    }
                }
                if !middle_used && unit(mix(hc ^ 50)) < s.scatter_chance {
                    let count = 1 + if unit(mix(hc ^ 51)) < 0.35 { 1 } else { 0 };
                    for i in 0..count as u64 {
                        let k = pick(Place::Small, hc ^ (52 + i), &|kind: &Kind| radius(kind) <= middle + 0.3);
                        if k < 0 {
                            break;
                        }
                        let room = 0.0f32.max(middle + 0.3 - radius(&KINDS[k as usize]));
                        layout.clutter.push(Clutter {
                            at: pt(mx + (unit(mix(hc ^ (60 + i))) - 0.5) * 2.0 * room, my + (unit(mix(hc ^ (70 + i))) - 0.5) * 2.0 * room, 0.0),
                            yaw: unit(mix(hc ^ (80 + i))) * 6.283_185_3,
                            kind: k,
                        });
                    }
                }
            }
        }
    }

    // 12. Ways on that aren't tears: an EXIT door, stairs down, a drop into water.
    if s.exit_chance > 0.0 && layout.has_slabs && s.style != 3 {
        let he = h3(s.seed, TAG_EXIT, cx64, cy64);
        let near_origin = chunk_x.abs() + chunk_y.abs() <= 1;
        let outdoors = s.layout == 3;
        if !near_origin && unit(he) < s.exit_chance {
            let roll = unit(mix(he ^ 3));
            let mut kind = if roll < 0.45 {
                0
            } else if roll < 0.75 {
                1
            } else {
                2
            };
            if outdoors || (kind == 1 && cell < 3.8) || (kind == 2 && cell < 2.8) {
                kind = 0;
            }
            if kind == 0 {
                let walls: Vec<Box3> = layout.walls.iter().filter(|w| w.sx.max(w.sy) >= cell * 0.9).copied().collect();
                if !walls.is_empty() {
                    let w = walls[(mix(he ^ 4) % walls.len() as u64) as usize];
                    let along_x = w.sx > w.sy;
                    let side = if mix(he ^ 5) & 1 != 0 { 1.0 } else { -1.0 };
                    let half = if along_x { w.sy } else { w.sx } * 0.5;
                    let at = if along_x { pt(w.cx, w.cy + side * half, 0.0) } else { pt(w.cx + side * half, w.cy, 0.0) };
                    let yaw = if along_x {
                        if side > 0.0 { 0.0 } else { 3.141_592_65 }
                    } else if side > 0.0 {
                        -1.570_796_3
                    } else {
                        1.570_796_3
                    };
                    layout.exits.push(Exit { at, yaw, kind: 0, half_x: 0.0, half_y: 0.0 });
                }
            } else {
                let cx = (mix(he ^ 6) % n as u64) as i32;
                let cy = (mix(he ^ 7) % n as u64) as i32;
                let turned = mix(he ^ 8) & 1 != 0;
                let (hx, hy) = if kind == 1 { (0.85, 1.65) } else { (1.1, 1.1) };
                let hole = Exit {
                    at: pt(((base_x + cx) as f32 + 0.5) * cell, ((base_y + cy) as f32 + 0.5) * cell, 0.0),
                    yaw: if turned { 1.570_796_3 } else { 0.0 },
                    kind,
                    half_x: if turned { hy } else { hx },
                    half_y: if turned { hx } else { hy },
                };
                layout.exits.push(hole);
                let f = layout.floor;
                let (x0, x1, y0, y1) = (f.cx - f.sx * 0.5, f.cx + f.sx * 0.5, f.cy - f.sy * 0.5, f.cy + f.sy * 0.5);
                let (a0, a1) = (hole.at.x - hole.half_x, hole.at.x + hole.half_x);
                let (b0, b1) = (hole.at.y - hole.half_y, hole.at.y + hole.half_y);
                for (px0, px1, py0, py1) in [(x0, x1, y0, b0), (x0, x1, b1, y1), (x0, a0, b0, b1), (a1, x1, b0, b1)] {
                    if px1 - px0 > 0.01 && py1 - py0 > 0.01 {
                        layout.floor_parts.push(bx((px0 + px1) * 0.5, (py0 + py1) * 0.5, f.cz, px1 - px0, py1 - py0, f.sz));
                    }
                }
                let inside = |x: f32, y: f32, m: f32| x > a0 - m && x < a1 + m && y > b0 - m && y < b1 + m;
                layout.clutter.retain(|c| !inside(c.at.x, c.at.y, 0.8));
                layout.pickups.retain(|p| !inside(p.at.x, p.at.y, 0.4));
                layout.noclip_spots.retain(|p| !inside(p.x, p.y, 1.0));
                layout.decals.retain(|d| !inside(d.position.x, d.position.y, d.size * 0.5));
                layout.props.retain(|b| !(b.cz < 1.5 && inside(b.cx, b.cy, b.sx.max(b.sy) * 0.5)));
            }
        }
    }
    // A door's doorway is kept clear too.
    let exits = layout.exits.clone();
    for e in exits {
        if e.kind == 0 {
            let (fx, fy) = (-e.yaw.sin(), e.yaw.cos());
            let (mx, my) = (e.at.x + fx * 1.0, e.at.y + fy * 1.0);
            layout.clutter.retain(|c| (c.at.x - mx).hypot(c.at.y - my) >= 1.4);
        }
    }
    layout
}

fn ray_to_box(ox: f32, oy: f32, dx: f32, dy: f32, b: &Box3) -> f32 {
    let big = 1.0e9f32;
    let mut t_min = 0.0f32;
    let mut t_max = big;
    let o = [ox, oy];
    let d = [dx, dy];
    let lo = [b.cx - b.sx * 0.5, b.cy - b.sy * 0.5];
    let hi = [b.cx + b.sx * 0.5, b.cy + b.sy * 0.5];
    for axis in 0..2 {
        if d[axis].abs() < 1.0e-6 {
            if o[axis] < lo[axis] || o[axis] > hi[axis] {
                return big;
            }
            continue;
        }
        let mut t1 = (lo[axis] - o[axis]) / d[axis];
        let mut t2 = (hi[axis] - o[axis]) / d[axis];
        if t1 > t2 {
            std::mem::swap(&mut t1, &mut t2);
        }
        t_min = t_min.max(t1);
        t_max = t_max.min(t2);
        if t_min > t_max {
            return big;
        }
    }
    t_min
}

/// The way to face from (x, y) for the longest, widest clear view (0 = facing +Y, positive turns toward -X).
pub fn openest_yaw(s: &Settings, x: f32, y: f32) -> f32 {
    if s.style == 3 {
        return 0.0;
    }
    let (cx, cy) = world_to_chunk(s, x, y);
    let mut blockers = Vec::new();
    for ix in cx - 1..=cx + 1 {
        for iy in cy - 1..=cy + 1 {
            let l = generate_chunk(s, ix, iy, 0);
            blockers.extend(l.walls);
            blockers.extend(l.pillars);
        }
    }
    const DIRECTIONS: usize = 16;
    let max_view = s.cell_size * s.chunk_cells as f32;
    let mut distance = [0.0f32; DIRECTIONS];
    for (i, dist) in distance.iter_mut().enumerate() {
        let yaw = i as f32 * 6.283_185_307_18 / DIRECTIONS as f32;
        let (dx, dy) = (-yaw.sin(), yaw.cos());
        let mut nearest = max_view;
        for b in &blockers {
            nearest = nearest.min(ray_to_box(x, y, dx, dy, b));
        }
        *dist = nearest;
    }
    let mut best = 0;
    let mut best_score = -1.0f32;
    for i in 0..DIRECTIONS {
        let score = distance[i] + 0.5 * (distance[(i + DIRECTIONS - 1) % DIRECTIONS] + distance[(i + 1) % DIRECTIONS]);
        if score > best_score {
            best_score = score;
            best = i;
        }
    }
    best as f32 * 6.283_185_307_18 / DIRECTIONS as f32
}
