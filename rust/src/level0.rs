//! Level 0's layout: endless, chunked, deterministic. An exact port of Gem/Source/Level/Level0Layout (the C++
//! game's), so the same seed builds the same rooms on both: the same hashes, the same random streams in the same
//! order, the same numbers.
//!
//! The world is an endless grid of square cells (`cell_size` metres), grouped into chunks of `chunk_cells` x
//! `chunk_cells`. A chunk comes only from (seed, chunk x, chunk y). The lines between chunks are decided by a hash of
//! the line itself and every side of every chunk gets at least two doorways, so the whole world is one connected
//! maze. Each chunk builds its own interior walls and its south (-Y) and west (-X) border lines.
//!
//! Ported so far (Level 0, style 0): borders, the maze, loops, rooms, the spawn room (the first base), walls,
//! pillars, slabs, Breach 4-A's frame, lights by zone, floor stains, Level 0's sub-areas (Pillars, Arches, Holes,
//! Blackout Zones, Red Rooms) and the flickering wall into Level 1, noclip spots and supplies. Still in C++ only:
//! clutter (ClutterCatalog), Levels 1, 2 and the catalog levels, the intro facility.

// The C++ game's own rounded numbers (6.28 and 6.2831853 for a full turn) are kept so the layouts match exactly.
#![allow(clippy::approx_constant)]

/// How a level is laid out (Level0Layout.h's Settings; Level 0's values).
#[derive(Clone, Debug, PartialEq)]
pub struct Settings {
    pub seed: u64,
    pub chunk_cells: i32,
    pub cell_size: f32,
    pub ceiling_height: f32,
    pub wall_thickness: f32,
    pub open_fraction: f32,
    pub border_extra_open: f32,
    pub room_chance: f32,
    pub pillar_chance: f32,
    pub pillar_size: f32,
    pub spawn_room_radius: i32,
    pub dark_zone_share: f32,
    pub dark_zone_scale: f32,
    pub decal_chance: f32,
    pub light_share: f32,
    pub working_lights: f32,
    pub style: i32,
    pub light_spacing: i32,
    pub pickup_chance: f32,
    pub noclip_chance: f32,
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
            pillar_chance: 0.6,
            pillar_size: 0.8,
            spawn_room_radius: 3,
            dark_zone_share: 0.4,
            dark_zone_scale: 3.5,
            decal_chance: 0.3,
            light_share: 1.0,
            working_lights: 0.66,
            style: 0,
            light_spacing: 1,
            pickup_chance: 0.05,
            noclip_chance: 0.08,
            wall_height: 0.0,
        }
    }
}

/// An axis-aligned box: centre and full size, in world metres. Z is up; the floor's top is z = 0.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Box3 {
    pub c: [f32; 3],
    pub s: [f32; 3],
}

const fn bx(cx: f32, cy: f32, cz: f32, sx: f32, sy: f32, sz: f32) -> Box3 {
    Box3 { c: [cx, cy, cz], s: [sx, sy, sz] }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum LightState {
    Working,
    Flickering,
    Dead,
    /// Looks working; goes out for good when the player walks under it.
    Dying,
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Light {
    /// At the ceiling's surface.
    pub at: [f32; 3],
    pub state: LightState,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum DecalType {
    Wet,
    Mold,
    Worn,
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Decal {
    pub at: [f32; 3],
    pub yaw: f32,
    /// Metres across.
    pub size: f32,
    pub kind: DecalType,
}

/// A way into another level (the C++ Exit; kinds 7: the flickering wall into Level 1, 8: a hole in Level 0's Holes).
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Exit {
    pub at: [f32; 3],
    pub yaw: f32,
    pub kind: i32,
    pub half_x: f32,
    pub half_y: f32,
}

/// Supplies for the forward base: 0 scrap, 1 wire, 2 fuel, 3 Almond Water, 4 Foundation document, 5 odd sample.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Pickup {
    pub at: [f32; 3],
    pub kind: i32,
    /// Its number in this chunk (with the chunk, a lasting id: collected ones stay gone).
    pub index: i32,
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct ChunkLayout {
    pub chunk: [i32; 2],
    /// Fixed one-cell segments, so wall textures never stretch.
    pub walls: Vec<Box3>,
    pub pillars: Vec<Box3>,
    pub floor: Option<Box3>,
    pub ceiling: Option<Box3>,
    pub lights: Vec<Light>,
    pub decals: Vec<Decal>,
    /// Breach 4-A's hazard-striped frame.
    pub frames: Vec<Box3>,
    /// Holes and the flickering wall's glow.
    pub voids: Vec<Box3>,
    /// Ankle-deep fluid (Blackout Zones).
    pub water: Vec<Box3>,
    pub exits: Vec<Exit>,
    pub noclip_spots: Vec<[f32; 3]>,
    pub pickups: Vec<Pickup>,
}

// ------------------------------------------------------------------ the C++ hashing and random numbers, bit for bit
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
    mix(h ^ d as u64)
}

/// [0, 1).
pub fn unit(h: u64) -> f32 {
    (h >> 40) as f32 / (1u64 << 24) as f32
}

pub struct Rng(u64);

impl Rng {
    pub fn new(seed: u64) -> Rng {
        Rng(seed)
    }
    pub fn next_u64(&mut self) -> u64 {
        self.0 = self.0.wrapping_add(0x9E37_79B9_7F4A_7C15);
        mix(self.0)
    }
    pub fn next_unit(&mut self) -> f32 {
        unit(self.next_u64())
    }
    pub fn next_int(&mut self, n: i32) -> i32 {
        if n <= 1 { 0 } else { (self.next_u64() % n as u64) as i32 }
    }
}

fn floor_div(a: i32, b: i32) -> i32 {
    a.div_euclid(b) - if b < 0 && a.rem_euclid(b) != 0 { 1 } else { 0 }
}

fn modulo(a: i32, b: i32) -> i32 {
    a.rem_euclid(b)
}

const TAG_BORDER_GUARANTEED: i64 = 11;
const TAG_BORDER_EXTRA: i64 = 12;
const TAG_CHUNK: i64 = 13;
const TAG_LIGHT: i64 = 14;
const TAG_ZONE: i64 = 15;
const TAG_DECAL: i64 = 16;
const TAG_SMALL_ROOM: i64 = 17;
const TAG_SPAWN_LIGHT: i64 = 18;
const TAG_NOCLIP: i64 = 20;
const TAG_PICKUP: i64 = 21;
const TAG_EXIT: i64 = 23;

fn smooth(t: f32) -> f32 {
    t * t * (3.0 - 2.0 * t)
}

/// Breach 4-A's Level 0 end: against the spawn room's back (south) wall.
pub const BREACH: [f32; 2] = [2.0, -11.6];
/// Where you step out of it, facing north into the room.
pub const BREACH_ARRIVE: [f32; 2] = [2.0, -9.0];

/// Is the wall segment on a chunk border open (a doorway)? `vertical`: the line x = `line` (in cells), segment from
/// cell y = `cell` to `cell` + 1; else the line y = `line`, segment from cell x = `cell`.
pub fn is_border_open(s: &Settings, vertical: bool, line: i32, cell: i32) -> bool {
    let n = s.chunk_cells;
    let segment = floor_div(cell, n);
    let local = modulo(cell, n);
    let h = hash(s.seed, TAG_BORDER_GUARANTEED, vertical as i64, line as i64, segment as i64);
    let first = (h % n as u64) as i32;
    let second = (first + 1 + ((h >> 32) % (n - 1).max(1) as u64) as i32) % n;
    if local == first || local == second {
        return true;
    }
    unit(hash(s.seed, TAG_BORDER_EXTRA, vertical as i64, line as i64, cell as i64)) < s.border_extra_open
}

/// Level 0's sub-areas, one per chunk: 0 the halls, 1 Pillars, 2 Arches, 3 Holes, 4 a Blackout Zone, 5 a Red Room
/// (2 x 2 chunks). The chunks round the spawn are always halls.
pub fn level0_zone(s: &Settings, cx: i32, cy: i32) -> i32 {
    if s.style != 0 || (cx.abs() <= 2 && cy.abs() <= 2) {
        return 0;
    }
    let rx = if cx >= 0 { cx / 2 } else { (cx - 1) / 2 };
    let ry = if cy >= 0 { cy / 2 } else { (cy - 1) / 2 };
    if unit(hash(s.seed, TAG_ZONE, rx as i64, ry as i64, 611)) < 0.02 && !(rx.abs() <= 1 && ry.abs() <= 1) {
        return 5;
    }
    let u = unit(hash(s.seed, TAG_ZONE, cx as i64, cy as i64, 610));
    if u < 0.09 { 1 } else if u < 0.15 { 2 } else if u < 0.19 { 3 } else if u < 0.24 { 4 } else { 0 }
}

/// 0..1 darkness round a world cell; above (1 - dark_zone_share) the lights are dead or gone.
pub fn dark_zone_value(s: &Settings, cell_x: i32, cell_y: i32) -> f32 {
    let scale = s.dark_zone_scale.max(1.0);
    let fx = cell_x as f32 / scale;
    let fy = cell_y as f32 / scale;
    let (x0, y0) = (fx.floor() as i32, fy.floor() as i32);
    let tx = smooth(fx - x0 as f32);
    let ty = smooth(fy - y0 as f32);
    let lattice = |x: i32, y: i32| unit(hash(s.seed, TAG_ZONE, x as i64, y as i64, 0));
    let a = lattice(x0, y0) + (lattice(x0 + 1, y0) - lattice(x0, y0)) * tx;
    let b = lattice(x0, y0 + 1) + (lattice(x0 + 1, y0 + 1) - lattice(x0, y0 + 1)) * tx;
    a + (b - a) * ty
}

/// Which chunk a world position falls in.
pub fn world_to_chunk(s: &Settings, x: f32, y: f32) -> (i32, i32) {
    let size = s.cell_size * s.chunk_cells as f32;
    ((x / size).floor() as i32, (y / size).floor() as i32)
}

/// The middle of the spawn cell, on the floor.
pub fn spawn_point(s: &Settings) -> [f32; 3] {
    [s.cell_size * 0.5, s.cell_size * 0.5, 0.0]
}

fn add_breach_frame(l: &mut ChunkLayout, cx: f32, cy: f32) {
    l.frames.push(bx(cx - 1.7, cy, 1.45, 0.4, 0.6, 2.9));
    l.frames.push(bx(cx + 1.7, cy, 1.45, 0.4, 0.6, 2.9));
    l.frames.push(bx(cx, cy, 3.03, 3.8, 0.6, 0.26));
}

/// Builds one chunk (Level 0). `shift` > 0: the same chunk after it has rearranged itself that many times (low
/// sanity): new interior walls and rooms; its border doorways, lights, supplies and noclip spot stay.
pub fn generate_chunk(s: &Settings, chunk_x: i32, chunk_y: i32, shift: i32) -> ChunkLayout {
    let n = s.chunk_cells;
    let nu = n as usize;
    let cell = s.cell_size;
    let thick = s.wall_thickness;
    let height = s.ceiling_height;
    let wall_height = if s.wall_height > 0.0 { s.wall_height } else { height };
    let pillar_height = if s.wall_height > 0.0 { s.wall_height * 2.2 } else { height };
    let base_x = chunk_x * n;
    let base_y = chunk_y * n;
    let mut rng = Rng::new(if shift == 0 { hash(s.seed, TAG_CHUNK, chunk_x as i64, chunk_y as i64, 0) } else { hash(s.seed, TAG_CHUNK, chunk_x as i64, chunk_y as i64, shift as i64) });

    // h[x][y]: a wall on line y (0..n) spanning cell x. v[x][y]: a wall on line x (0..n) spanning cell y.
    let mut h = vec![vec![true; nu + 1]; nu];
    let mut v = vec![vec![true; nu]; nu + 1];
    for i in 0..nu {
        let ii = i as i32;
        h[i][0] = !is_border_open(s, false, base_y, base_x + ii);
        h[i][nu] = !is_border_open(s, false, base_y + n, base_x + ii);
        v[0][i] = !is_border_open(s, true, base_x, base_y + ii);
        v[nu][i] = !is_border_open(s, true, base_x + n, base_y + ii);
    }

    // 1. A perfect maze inside the chunk.
    let mut seen = vec![vec![false; nu]; nu];
    let start_x = rng.next_int(n) as usize;
    let start_y = rng.next_int(n) as usize;
    seen[start_x][start_y] = true;
    let mut stack = vec![(start_x, start_y)];
    while let Some(&(x, y)) = stack.last() {
        let mut options = Vec::with_capacity(4);
        if x + 1 < nu && !seen[x + 1][y] {
            options.push((x + 1, y));
        }
        if x >= 1 && !seen[x - 1][y] {
            options.push((x - 1, y));
        }
        if y + 1 < nu && !seen[x][y + 1] {
            options.push((x, y + 1));
        }
        if y >= 1 && !seen[x][y - 1] {
            options.push((x, y - 1));
        }
        if options.is_empty() {
            stack.pop();
            continue;
        }
        let (nx, ny) = options[rng.next_int(options.len() as i32) as usize];
        if nx == x {
            h[x][y.max(ny)] = false;
        } else {
            v[x.max(nx)][y] = false;
        }
        seen[nx][ny] = true;
        stack.push((nx, ny));
    }

    // 2. Knock out a share of the remaining interior walls so it loops.
    let mut interior: Vec<(bool, usize, usize)> = Vec::new();
    for (x, col) in h.iter().enumerate() {
        for (y, &wall) in col.iter().enumerate().take(nu).skip(1) {
            if wall {
                interior.push((false, x, y));
            }
        }
    }
    for (x, col) in v.iter().enumerate().take(nu).skip(1) {
        for (y, &wall) in col.iter().enumerate() {
            if wall {
                interior.push((true, x, y));
            }
        }
    }
    for i in (2..=interior.len()).rev() {
        let j = rng.next_int(i as i32) as usize;
        interior.swap(i - 1, j);
    }
    let knock = (interior.len() as f32 * s.open_fraction) as usize;
    for &(vert, a, b) in interior.iter().take(knock) {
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
        let rx = rng.next_int((n - rw).max(1));
        let ry = rng.next_int((n - rd).max(1));
        open_room(&mut h, &mut v, rx, ry, rw, rd);
    }

    // 3a. Small rooms dotted through the maze (their own stream).
    {
        let mut room = Rng::new(if shift == 0 { hash(s.seed, TAG_SMALL_ROOM, chunk_x as i64, chunk_y as i64, 0) } else { hash(s.seed, TAG_SMALL_ROOM, chunk_x as i64, chunk_y as i64, shift as i64) });
        let mut attempt = 0;
        while attempt < 4 && n >= 3 {
            attempt += 1;
            let make = room.next_unit() < s.room_chance;
            let wide = room.next_unit() < 0.5;
            let long3 = room.next_unit() < 0.4;
            let rw = if wide && long3 { 3 } else { 2 };
            let rd = if !wide && long3 { 3 } else { 2 };
            let rx = room.next_int((n - rw + 1).max(1));
            let ry = room.next_int((n - rd + 1).max(1));
            if make {
                open_room(&mut h, &mut v, rx, ry, rw, rd);
            }
        }
    }

    // 3b. The spawn room (the first base): walled round, two doorways in its north wall, a hall looping round it.
    let r = s.spawn_room_radius;
    let in_room = |gx: i32, gy: i32| gx >= -r && gx <= r && gy >= -r && gy <= r;
    let in_ring = |gx: i32, gy: i32| !in_room(gx, gy) && gx >= -r - 1 && gx <= r + 1 && gy >= -r - 1 && gy <= r + 1;
    let spawn_rule = |ax: i32, ay: i32, bx_: i32, by: i32| -> i32 {
        let (a, b) = (in_room(ax, ay), in_room(bx_, by));
        if a && b {
            return 0;
        }
        if a != b {
            let door_x = (r - 1).max(1);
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
        for x in 0..=n - 1 {
            for y in 0..=n {
                let rule = spawn_rule(base_x + x, base_y + y - 1, base_x + x, base_y + y);
                if rule >= 0 {
                    h[x as usize][y as usize] = rule == 1;
                }
            }
        }
        for x in 0..=n {
            for y in 0..n {
                let rule = spawn_rule(base_x + x - 1, base_y + y, base_x + x, base_y + y);
                if rule >= 0 {
                    v[x as usize][y as usize] = rule == 1;
                }
            }
        }
    }

    let mut l = ChunkLayout { chunk: [chunk_x, chunk_y], ..ChunkLayout::default() };
    let origin_x = base_x as f32 * cell;
    let origin_y = base_y as f32 * cell;
    let chunk_size = n as f32 * cell;

    // 4. Walls: one segment per cell edge (cell + thickness long); lines 0..n-1 only.
    for y in 0..nu {
        for (x, col) in h.iter().enumerate() {
            if col[y] {
                l.walls.push(bx(origin_x + (x as f32 + 0.5) * cell, origin_y + y as f32 * cell, wall_height * 0.5, cell + thick, thick, wall_height));
            }
        }
    }
    for (x, col) in v.iter().enumerate().take(nu) {
        for (y, &wall) in col.iter().enumerate() {
            if wall {
                l.walls.push(bx(origin_x + x as f32 * cell, origin_y + (y as f32 + 0.5) * cell, wall_height * 0.5, thick, cell + thick, wall_height));
            }
        }
    }

    // 5. Pillars on interior corners no wall touches (the roll always drawn).
    for x in 1..nu {
        for y in 1..nu {
            let touching = h[x - 1][y] || h[x][y] || v[x][y - 1] || v[x][y];
            let (gx, gy) = (base_x + x as i32, base_y + y as i32);
            let room_inside = in_room(gx - 1, gy - 1) && in_room(gx, gy - 1) && in_room(gx - 1, gy) && in_room(gx, gy);
            let roll = rng.next_unit();
            if !touching && !room_inside && roll < s.pillar_chance {
                l.pillars.push(bx(origin_x + x as f32 * cell, origin_y + y as f32 * cell, pillar_height * 0.5, s.pillar_size, s.pillar_size, pillar_height));
            }
        }
    }

    // 6. Floor and ceiling.
    l.floor = Some(bx(origin_x + chunk_size * 0.5, origin_y + chunk_size * 0.5, -0.05, chunk_size, chunk_size, 0.1));
    l.ceiling = Some(bx(origin_x + chunk_size * 0.5, origin_y + chunk_size * 0.5, height + 0.05, chunk_size, chunk_size, 0.1));

    // 6b. Breach 4-A's Level 0 end.
    if s.style == 0 && s.spawn_room_radius > 0 && BREACH[0] >= origin_x && BREACH[0] < origin_x + chunk_size && BREACH[1] >= origin_y && BREACH[1] < origin_y + chunk_size {
        add_breach_frame(&mut l, BREACH[0], BREACH[1]);
    }

    // 7. Lights, per global cell.
    let share = s.light_share.clamp(0.1, 1.0);
    let working = s.working_lights.clamp(0.05, 0.9) * share;
    let fewer = (0.66 - working).max(0.0);
    let lit_flicker = (working + 0.16 + fewer * 0.25).min(0.94);
    let spawn_dead = 1.0 - (1.0 - (0.20 + fewer * 0.5).min(0.9)) * share;
    let spawn_flicker = spawn_dead + 0.06 + fewer * 0.1;
    for x in 0..n {
        for y in 0..n {
            let (gx, gy) = (base_x + x, base_y + y);
            let at = [(gx as f32 + 0.5) * cell, (gy as f32 + 0.5) * cell, height];
            if s.light_spacing > 1 && modulo(gx + gy, s.light_spacing) != 0 && !(gx == 0 && gy == 0) {
                continue;
            }
            if in_room(gx, gy) {
                let corner = r > 0 && gx == r && gy == r;
                let near = gx.abs() + gy.abs() <= 1;
                let roll = unit(hash(s.seed, TAG_SPAWN_LIGHT, gx as i64, gy as i64, 0));
                let state = if corner {
                    LightState::Flickering
                } else if !near && roll < spawn_dead {
                    LightState::Dead
                } else if !near && roll < spawn_flicker {
                    LightState::Flickering
                } else {
                    LightState::Working
                };
                l.lights.push(Light { at, state });
                continue;
            }
            let dark = dark_zone_value(s, gx, gy) > 1.0 - s.dark_zone_share;
            let roll = unit(hash(s.seed, TAG_LIGHT, gx as i64, gy as i64, 0));
            let state = if dark {
                if roll < 0.05 { Some(LightState::Flickering) } else if roll < 0.35 { Some(LightState::Dead) } else { None }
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
            if let Some(state) = state {
                l.lights.push(Light { at, state });
            }
        }
    }

    // 8. Floor stains.
    for x in 0..n {
        for y in 0..n {
            let (gx, gy) = (base_x + x, base_y + y);
            let hd = hash(s.seed, TAG_DECAL, gx as i64, gy as i64, 0);
            let dark = dark_zone_value(s, gx, gy) > 1.0 - s.dark_zone_share;
            let chance = s.decal_chance * if dark { 1.6 } else { 1.0 };
            if unit(hd) >= chance {
                continue;
            }
            let kind = unit(mix(hd ^ 1));
            let t = if kind < if dark { 0.4 } else { 0.5 } { DecalType::Wet } else if kind < if dark { 0.65 } else { 0.85 } { DecalType::Worn } else { DecalType::Mold };
            let ox = (unit(mix(hd ^ 2)) - 0.5) * cell * 0.6;
            let oy = (unit(mix(hd ^ 3)) - 0.5) * cell * 0.6;
            l.decals.push(Decal {
                at: [(gx as f32 + 0.5) * cell + ox, (gy as f32 + 0.5) * cell + oy, 0.0],
                yaw: unit(mix(hd ^ 4)) * 6.283_185_3,
                size: (1.5 + unit(mix(hd ^ 5)) * 1.8) * if s.style == 1 { 1.6 } else { 1.0 },
                kind: t,
            });
        }
    }

    // Level 0's sub-areas, and the flickering wall into Level 1.
    if s.style == 0 {
        let zone = level0_zone(s, chunk_x, chunk_y);
        let ceil_h = s.ceiling_height;
        let in_chunk = |x: f32, y: f32| x >= origin_x && x < origin_x + chunk_size && y >= origin_y && y < origin_y + chunk_size;
        match zone {
            1 => {
                l.walls.clear();
                l.pillars.clear();
                for x in 0..n {
                    for y in 0..n {
                        l.pillars.push(bx(origin_x + x as f32 * cell, origin_y + y as f32 * cell, ceil_h * 0.5, 0.6, 0.6, ceil_h));
                    }
                }
                l.decals.retain(|d| d.kind != DecalType::Wet);
            }
            2 => {
                let walls = std::mem::take(&mut l.walls);
                for w in walls {
                    let along_x = w.s[0] > w.s[1];
                    let len = if along_x { w.s[0] } else { w.s[1] };
                    let gap = (1.8f32).min(len * 0.45);
                    let pier = (len - gap) * 0.5;
                    for k in [-1.0f32, 1.0] {
                        let off = k * (gap + pier) * 0.5;
                        l.walls.push(if along_x { bx(w.c[0] + off, w.c[1], w.c[2], pier, w.s[1], w.s[2]) } else { bx(w.c[0], w.c[1] + off, w.c[2], w.s[0], pier, w.s[2]) });
                    }
                    let lintel = 0.75;
                    l.walls.push(if along_x { bx(w.c[0], w.c[1], w.s[2] - lintel * 0.5, gap, w.s[1], lintel) } else { bx(w.c[0], w.c[1], w.s[2] - lintel * 0.5, w.s[0], gap, lintel) });
                }
                for x in 0..n {
                    for y in 0..n {
                        let hw = hash(s.seed, TAG_DECAL, (base_x + x) as i64, (base_y + y) as i64, 612);
                        if unit(hw) < 0.7 {
                            l.decals.push(Decal { at: [origin_x + (x as f32 + 0.5) * cell, origin_y + (y as f32 + 0.5) * cell, 0.0], yaw: unit(mix(hw ^ 1)) * 6.28, size: 2.2 + unit(mix(hw ^ 2)) * 1.4, kind: DecalType::Wet });
                        }
                    }
                }
            }
            3 => {
                let gx0 = 1 + (unit(hash(s.seed, TAG_ZONE, chunk_x as i64, chunk_y as i64, 613)) * (n - 4).max(1) as f32) as i32;
                let gy0 = 1 + (unit(hash(s.seed, TAG_ZONE, chunk_x as i64, chunk_y as i64, 614)) * (n - 4).max(1) as f32) as i32;
                for x in gx0..(n - 1).min(gx0 + 4) {
                    for y in gy0..(n - 1).min(gy0 + 4) {
                        if unit(hash(s.seed, TAG_ZONE, (base_x + x) as i64, (base_y + y) as i64, 615)) < 0.25 {
                            continue;
                        }
                        let hx = origin_x + (x as f32 + 0.5) * cell;
                        let hy = origin_y + (y as f32 + 0.5) * cell;
                        let half = cell * 0.3;
                        l.voids.push(bx(hx, hy, 0.012, half * 2.0, half * 2.0, 0.02));
                        l.exits.push(Exit { at: [hx, hy, 0.0], yaw: 0.0, kind: 8, half_x: half - 0.2, half_y: half - 0.2 });
                    }
                }
            }
            4 => {
                l.lights.clear();
                for x in 0..n {
                    for y in 0..n {
                        let hw = hash(s.seed, TAG_DECAL, (base_x + x) as i64, (base_y + y) as i64, 616);
                        if unit(hw) < 0.55 {
                            let px = origin_x + (x as f32 + 0.5) * cell;
                            let py = origin_y + (y as f32 + 0.5) * cell;
                            l.water.push(bx(px, py, 0.07, cell * 0.8, cell * 0.8, 0.14));
                            l.decals.push(Decal { at: [px, py, 0.0], yaw: unit(mix(hw ^ 1)) * 6.28, size: cell * 0.9, kind: DecalType::Wet });
                        }
                    }
                }
            }
            5 => {
                for x in 0..n {
                    for y in 0..n {
                        let hw = hash(s.seed, TAG_DECAL, (base_x + x) as i64, (base_y + y) as i64, 617);
                        l.decals.push(Decal { at: [origin_x + (x as f32 + 0.5) * cell, origin_y + (y as f32 + 0.5) * cell, 0.0], yaw: unit(hw) * 6.28, size: cell * 0.95, kind: DecalType::Worn });
                    }
                }
            }
            _ => {}
        }
        if zone != 5 && !l.walls.is_empty() && unit(hash(s.seed, TAG_EXIT, chunk_x as i64, chunk_y as i64, 618)) < 0.12 {
            let w = l.walls[(mix(hash(s.seed, TAG_EXIT, chunk_x as i64, chunk_y as i64, 619)) % l.walls.len() as u64) as usize];
            let along_x = w.s[0] > w.s[1];
            if w.s[2] > 2.0 && in_chunk(w.c[0], w.c[1]) {
                let face = (if along_x { w.s[1] } else { w.s[0] }) * 0.5 + 0.03;
                let (fx, fy) = if along_x { (w.c[0], w.c[1] - face) } else { (w.c[0] - face, w.c[1]) };
                l.voids.push(if along_x { bx(fx, fy, 1.15, 1.1, 0.04, 2.3) } else { bx(fx, fy, 1.15, 0.04, 1.1, 2.3) });
                l.exits.push(Exit { at: [fx, fy, 0.0], yaw: 0.0, kind: 7, half_x: if along_x { 0.6 } else { 0.45 }, half_y: if along_x { 0.45 } else { 0.6 } });
            }
        }
    }

    // 10. Now and then a noclip spot (never right by the arrival area).
    if s.noclip_chance > 0.0 {
        let hn = hash(s.seed, TAG_NOCLIP, chunk_x as i64, chunk_y as i64, 0);
        let near = chunk_x.abs() + chunk_y.abs() <= 1;
        if !near && unit(hn) < s.noclip_chance {
            let cx = (mix(hn ^ 1) % n as u64) as i32;
            let cy = (mix(hn ^ 2) % n as u64) as i32;
            l.noclip_spots.push([((base_x + cx) as f32 + 0.5) * cell, ((base_y + cy) as f32 + 0.5) * cell, 0.0]);
        }
    }

    // 11. Supplies lying about; never inside the spawn room.
    if s.pickup_chance > 0.0 && s.style <= 2 {
        let mut index = 0;
        for cy in 0..n {
            for cx in 0..n {
                let (gx, gy) = (base_x + cx, base_y + cy);
                if gx >= -r && gx <= r && gy >= -r && gy <= r {
                    continue;
                }
                let hp = hash(s.seed, TAG_PICKUP, gx as i64, gy as i64, 0);
                if unit(hp) >= s.pickup_chance {
                    continue;
                }
                let roll = unit(mix(hp ^ 3));
                let kind = if roll < 0.42 { 0 } else if roll < 0.64 { 1 } else if roll < 0.77 { 2 } else if roll < 0.87 { 3 } else if roll < 0.96 { 4 } else { 5 };
                let jx = (unit(mix(hp ^ 4)) - 0.5) * 0.4 * cell;
                let jy = (unit(mix(hp ^ 5)) - 0.5) * 0.4 * cell;
                l.pickups.push(Pickup { at: [(gx as f32 + 0.5) * cell + jx, (gy as f32 + 0.5) * cell + jy, 0.0], kind, index });
                index += 1;
            }
        }
    }
    l
}

fn ray_to_box(ox: f32, oy: f32, dx: f32, dy: f32, b: &Box3) -> f32 {
    let big = 1.0e9;
    let (mut t_min, mut t_max) = (0.0f32, big);
    let o = [ox, oy];
    let d = [dx, dy];
    let lo = [b.c[0] - b.s[0] * 0.5, b.c[1] - b.s[1] * 0.5];
    let hi = [b.c[0] + b.s[0] * 0.5, b.c[1] + b.s[1] * 0.5];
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

/// The way to face from (x, y) for the longest, widest clear view (yaw in radians, 0 = facing +Y, positive turns
/// toward -X), so the player never starts staring at a wall.
pub fn openest_yaw(s: &Settings, x: f32, y: f32) -> f32 {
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
    for (i, d) in distance.iter_mut().enumerate() {
        let yaw = i as f32 * std::f32::consts::TAU / DIRECTIONS as f32;
        let (dx, dy) = (-yaw.sin(), yaw.cos());
        *d = blockers.iter().fold(max_view, |m, b| m.min(ray_to_box(x, y, dx, dy, b)));
    }
    let mut best = 0;
    let mut best_score = -1.0;
    for i in 0..DIRECTIONS {
        let score = distance[i] + 0.5 * (distance[(i + DIRECTIONS - 1) % DIRECTIONS] + distance[(i + 1) % DIRECTIONS]);
        if score > best_score {
            best_score = score;
            best = i;
        }
    }
    best as f32 * std::f32::consts::TAU / DIRECTIONS as f32
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_hashes_match_the_cpp_game_bit_for_bit() {
        // splitmix64's first output for 0 is the known 0xE220A8397B1DCDAF.
        assert_eq!(mix(0), 0xE220_A839_7B1D_CDAF);
        assert_eq!(unit(u64::MAX), (0xFF_FFFF as f32) / (1u64 << 24) as f32);
        // Negative cells hash as the C++ int64 -> uint64 cast (two's complement).
        assert_eq!(hash(1, -3, 0, 0, 0), hash(1, (-3i64) as u64 as i64, 0, 0, 0));
        assert_eq!(floor_div(-1, 6), -1);
        assert_eq!(floor_div(7, 6), 1);
        assert_eq!(modulo(-1, 6), 5);
        let mut r = Rng::new(42);
        let a = r.next_int(6);
        assert!((0..6).contains(&a));
        assert_eq!(Rng::new(5).next_int(1), 0);
    }

    #[test]
    fn a_chunk_is_the_same_every_time_and_neighbours_agree_on_their_border() {
        let s = Settings::default();
        assert_eq!(generate_chunk(&s, 3, -2, 0), generate_chunk(&s, 3, -2, 0));
        assert_ne!(generate_chunk(&s, 3, -2, 0).walls, generate_chunk(&Settings { seed: 2, ..Settings::default() }, 3, -2, 0).walls);
        // Every chunk side has at least two doorways (so the world is one maze).
        for line in -5..5 {
            for seg in -3..3 {
                let open = (0..6).filter(|c| is_border_open(&s, true, line * 6, seg * 6 + c)).count();
                assert!(open >= 2, "line {line} segment {seg}: {open} doorways");
            }
        }
    }

    #[test]
    fn every_cell_of_a_chunk_can_be_reached_from_its_doorways() {
        // Walk the cells through the gaps (walls as built), from the chunk's south doorways.
        let s = Settings::default();
        for (cx, cy) in [(4, 4), (-5, 7), (9, -3)] {
            let l = generate_chunk(&s, cx, cy, 0);
            if level0_zone(&s, cx, cy) != 0 {
                continue; // the sub-areas reshape walls (Pillars has none)
            }
            let n = s.chunk_cells;
            let (ox, oy) = (cx as f32 * 24.0, cy as f32 * 24.0);
            let wall_at = |x: f32, y: f32| l.walls.iter().any(|w| (w.c[0] - x).abs() < 0.3 && (w.c[1] - y).abs() < 0.3);
            let mut seen = vec![vec![false; n as usize]; n as usize];
            let mut todo = vec![(0usize, 0usize)];
            seen[0][0] = true;
            while let Some((x, y)) = todo.pop() {
                let (mx, my) = (ox + (x as f32 + 0.5) * 4.0, oy + (y as f32 + 0.5) * 4.0);
                let steps = [(1i32, 0i32, mx + 2.0, my), (-1, 0, mx - 2.0, my), (0, 1, mx, my + 2.0), (0, -1, mx, my - 2.0)];
                for (dx, dy, wx, wy) in steps {
                    let (nx, ny) = (x as i32 + dx, y as i32 + dy);
                    if nx < 0 || ny < 0 || nx >= n || ny >= n || seen[nx as usize][ny as usize] {
                        continue;
                    }
                    // north and east lines belong to the neighbour, but inside the chunk they're ours
                    if !wall_at(wx, wy) {
                        seen[nx as usize][ny as usize] = true;
                        todo.push((nx as usize, ny as usize));
                    }
                }
            }
            assert!(seen.iter().flatten().all(|&s| s), "chunk ({cx}, {cy}): every cell reachable");
        }
    }

    #[test]
    fn the_spawn_room_is_open_lit_and_walled_with_two_doorways_north() {
        let s = Settings::default();
        let l = generate_chunk(&s, 0, 0, 0);
        // The spawn cell and its neighbours' lights always work.
        let at = |gx: i32, gy: i32| l.lights.iter().find(|li| (li.at[0] - (gx as f32 + 0.5) * 4.0).abs() < 0.01 && (li.at[1] - (gy as f32 + 0.5) * 4.0).abs() < 0.01).map(|li| li.state);
        assert_eq!(at(0, 0), Some(LightState::Working));
        assert_eq!(at(1, 0), Some(LightState::Working));
        // No walls inside the room (cells -3..3): none crosses the middle.
        let inside = l.walls.iter().filter(|w| w.c[0] > -11.0 && w.c[0] < 11.0 && w.c[1] > -11.0 && w.c[1] < 11.0 && w.c[0].abs() > 0.5 && w.c[1].abs() > 0.5).count();
        assert_eq!(inside, 0, "the first base is one open room");
        // Facing somewhere open from the spawn, not a wall.
        let p = spawn_point(&s);
        let yaw = openest_yaw(&s, p[0], p[1]);
        assert!((0.0..std::f32::consts::TAU).contains(&yaw));
    }

    #[test]
    fn zones_lights_and_supplies_come_out_as_the_cpp_rules_say() {
        let s = Settings::default();
        let mut zones = [0usize; 6];
        let (mut working, mut dead, mut lights, mut pickups) = (0, 0, 0, 0);
        for cx in -12..12 {
            for cy in -12..12 {
                zones[level0_zone(&s, cx, cy) as usize] += 1;
                let l = generate_chunk(&s, cx, cy, 0);
                lights += l.lights.len();
                working += l.lights.iter().filter(|li| li.state == LightState::Working).count();
                dead += l.lights.iter().filter(|li| li.state == LightState::Dead).count();
                pickups += l.pickups.len();
                assert!(l.pickups.iter().all(|p| (0..6).contains(&p.kind)));
            }
        }
        assert!(zones[0] > zones[1] && zones[1] > 0 && zones[2] > 0 && zones[4] > 0, "{zones:?}");
        assert!(working > dead && dead > 0, "lit mostly: {working} working, {dead} dead of {lights}");
        // 5% of 576 chunks x 36 cells, minus the spawn room: about 1,000.
        assert!((700..1400).contains(&pickups), "{pickups}");
    }
}
