//! The expedition and its forward base in Level 0's spawn room: a port of Gem/Source/Base/BaseBuilding.h (the same
//! stockpile, gear, power, light, comfort, research, the Foundation's requisitions and orders, deliveries through
//! Breach 4-A, and the save). The pieces themselves are in `base_catalog` (generated from the C++ catalog).
//!
//! The save is written atomically with a backup, and a save that can't be read is never written over with a fresh
//! start: it's kept beside as `.unreadable` and the player is told.

use std::path::PathBuf;

use serde::{Deserialize, Serialize};

use crate::base_catalog::{info, Kind, Unlock, ALL, KIND_COUNT};

/// Supplies found lying in the levels.
pub const SUPPLY_NAMES: [&str; 6] = ["Scrap", "Wire", "Fuel", "Almond Water", "Foundation document", "Odd sample"];

pub const SECTION_NAMES: [&str; 5] = ["Weapons", "Ammunition", "Equipment", "Supplies", "Medical"];
pub const SECTION_TITLES: [&str; 5] = ["WEAPONS", "AMMUNITION", "EQUIPMENT", "SUPPLIES", "MEDICAL"];

/// A Foundation requisition (FoundationOrders): section, name, cost in RP, the card's line, what opens it, and the
/// supplies or batteries it brings.
pub struct ReqItem {
    pub section: usize,
    pub name: &'static str,
    pub cost: i32,
    pub desc: &'static str,
    pub unlock: Unlock,
    pub scrap: i32,
    pub wire: i32,
    pub fuel: i32,
    pub water: i32,
    pub battery: i32,
}

const fn r(section: usize, name: &'static str, cost: i32, desc: &'static str, unlock: Unlock, sup: [i32; 5]) -> ReqItem {
    ReqItem { section, name, cost, desc, unlock, scrap: sup[0], wire: sup[1], fuel: sup[2], water: sup[3], battery: sup[4] }
}

const N: Unlock = Unlock::None;
const W: Unlock = Unlock::WeaponsI;
pub const REQS: [ReqItem; 26] = [
    r(0, "Service pistol", 40, "12 rounds · reliable", N, [0; 5]),
    r(0, "Pump shotgun", 90, "close range · loud", N, [0; 5]),
    r(0, "Carbine", 160, "needs Weapons I", W, [0; 5]),
    r(0, "Flare gun", 30, "lights a room · scares Smilers", N, [0; 5]),
    r(0, "Combat knife", 15, "quiet · always works", N, [0; 5]),
    r(0, "Riot shield", 70, "blocks a charge", N, [0; 5]),
    r(1, "Pistol rounds", 10, "a box of 24", N, [0; 5]),
    r(1, "Shotgun shells", 15, "a box of 12", N, [0; 5]),
    r(1, "Carbine magazines", 25, "needs Weapons I", W, [0; 5]),
    r(1, "Flares", 10, "six road flares", N, [0; 5]),
    r(1, "Flare gun cartridges", 15, "four cartridges", N, [0; 5]),
    r(1, "Ammunition crate", 45, "a bit of everything", N, [0; 5]),
    r(2, "Flashlight batteries", 10, "two fresh batteries", N, [0, 0, 0, 0, 2]),
    r(2, "Headlamp", 35, "light without your hands", N, [0; 5]),
    r(2, "Gas mask", 40, "for Level 2's air", N, [0; 5]),
    r(2, "Motion tracker", 80, "shows what moves nearby", N, [0; 5]),
    r(2, "Larger backpack", 60, "carry more per trip", N, [0; 5]),
    r(2, "Night vision", 140, "needs Weapons I", W, [0; 5]),
    r(3, "Scrap bundle", 20, "10 scrap", N, [10, 0, 0, 0, 0]),
    r(3, "Wire spool", 20, "6 wire", N, [0, 6, 0, 0, 0]),
    r(3, "Fuel cans", 25, "2 cans of fuel", N, [0, 0, 2, 0, 0]),
    r(3, "Almond Water case", 30, "3 bottles", N, [0, 0, 0, 3, 0]),
    r(4, "Bandages", 10, "stops bleeding", N, [0; 5]),
    r(4, "Medkit", 30, "patches you up", N, [0; 5]),
    r(4, "Sedative", 25, "steadies your sanity", N, [0; 5]),
    r(4, "Adrenaline", 45, "run when you have to", N, [0; 5]),
];

pub const DELIVERY_SECONDS: f32 = 120.0;

/// The Foundation's orders: title, the row's reward, RP, whether a supply drop comes too, whether it opens Weapons I.
pub const ORDERS: [(&str, &str, i32, bool, bool); 7] = [
    ("Get 10 kW of power running", "+40 RP", 40, false, false),
    ("Recover 3 Foundation documents", "+60 RP · supply drop", 60, true, false),
    ("Find the missing survey team in Level 1", "+120 RP · Weapons I", 120, false, true),
    ("Put up the Foundation beacon", "+30 RP", 30, false, false),
    ("Light every corner of the base", "+50 RP", 50, false, false),
    ("Store 100 supplies at the base", "+40 RP · supply drop", 40, true, false),
    ("Recover 2 odd samples", "+50 RP", 50, false, false),
];

pub const FOUNDATION_LINE: f32 = 4.0;
pub const PACK_MAX: i32 = 20;
pub const REACH: f32 = 9.0;

#[derive(Clone, Copy, Debug, PartialEq, Serialize, Deserialize)]
pub struct Placed {
    pub kind: usize,
    pub x: f32,
    pub y: f32,
    pub yaw: f32,
    #[serde(skip, default = "yes")]
    pub powered: bool,
}

fn yes() -> bool {
    true
}

impl Placed {
    pub fn kind(&self) -> Kind {
        ALL[self.kind.min(KIND_COUNT - 1)]
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Serialize, Deserialize)]
pub struct Delivery {
    pub item: i32,
    pub left: f32,
}

#[derive(Clone, Copy, Debug)]
pub struct Doorway {
    pub x: f32,
    pub y: f32,
    pub name: &'static str,
}

/// What's kept between runs (the C++ expedition.json, version 2).
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
#[serde(default, rename_all = "camelCase")]
pub struct Saved {
    pub version: i32,
    pub scrap: i32,
    pub wire: i32,
    pub fuel: i32,
    pub almond_water: i32,
    pub docs: i32,
    pub samples: i32,
    pub pack: [i32; 6],
    pub studied: [i32; 4],
    #[serde(rename = "weaponsI")]
    pub weapons_i: bool,
    pub docs_found: i32,
    pub samples_found: i32,
    pub battery: f32,
    pub can_minutes: f32,
    pub craft_queue: i32,
    pub craft_left: f32,
    pub batteries: i32,
    pub still_left: f32,
    pub rp: i32,
    pub orders_done: i32,
    pub deliveries: Vec<(i32, f32)>,
    pub waiting: Vec<i32>,
    pub gear: Vec<(String, i32)>,
    pub placed: Vec<Placed>,
}

impl Default for Saved {
    fn default() -> Saved {
        Saved { version: 2, scrap: 38, wire: 12, fuel: 3, almond_water: 5, docs: 0, samples: 0, pack: [0; 6], studied: [0; 4], weapons_i: false, docs_found: 0, samples_found: 0, battery: 0.0, can_minutes: 0.0, craft_queue: 0, craft_left: 0.0, batteries: 0, still_left: 480.0, rp: 120, orders_done: 0, deliveries: Vec::new(), waiting: Vec::new(), gear: Vec::new(), placed: Vec::new() }
    }
}

/// The expedition (a world resource): the save plus what's worked out from it each tick.
#[derive(Clone, Debug)]
pub struct Base {
    pub s: Saved,
    pub active: bool,
    pub min: [f32; 2],
    pub max: [f32; 2],
    pub cell: f32,
    pub breach: [f32; 2],
    pub doorways: [Doorway; 2],
    pub room_lights: Vec<(f32, f32)>,
    pub pillars: Vec<(f32, f32)>,
    pub capacity: f32,
    pub supply: f32,
    pub demand: f32,
    pub battery_max: f32,
    pub blackout: bool,
    pub off: i32,
    pub lit: f32,
    pub dark_corners: i32,
    pub covered: i32,
    pub comfort: i32,
    pub tier: i32,
    pub storage_max: i32,
    pub breach_open: f32,
    breach_timer: f32,
    pub rest_ready: f32,
    pub beacon_up: bool,
    pub toast: String,
    pub clock: f32,
    pub radio_who: String,
    pub radio_text: String,
    pub radio_at: f32,
    /// Where the save lives (None: never saved, for tests).
    pub save_path: Option<PathBuf>,
    /// A save that couldn't be read (kept beside as .unreadable): the player is told.
    pub load_problem: Option<String>,
}

impl Default for Base {
    fn default() -> Base {
        Base {
            s: Saved::default(),
            active: false,
            min: [0.0; 2],
            max: [0.0; 2],
            cell: 4.0,
            breach: [0.0; 2],
            doorways: [Doorway { x: -6.0, y: 16.0, name: "north-west doorway" }, Doorway { x: 10.0, y: 16.0, name: "north doorway" }],
            room_lights: Vec::new(),
            pillars: Vec::new(),
            capacity: 4.0,
            supply: 4.0,
            demand: 0.0,
            battery_max: 0.0,
            blackout: false,
            off: 0,
            lit: 1.0,
            dark_corners: 0,
            covered: 0,
            comfort: 0,
            tier: 1,
            storage_max: 60,
            breach_open: 0.0,
            breach_timer: 0.0,
            rest_ready: 0.0,
            beacon_up: false,
            toast: String::new(),
            clock: 0.0,
            radio_who: String::new(),
            radio_text: String::new(),
            radio_at: -1000.0,
            save_path: None,
            load_problem: None,
        }
    }
}

/// Where the expedition is saved: ~/.local/share/noclip-protocol/expedition.json.
pub fn default_save_path() -> Option<PathBuf> {
    let base = std::env::var_os("XDG_DATA_HOME").map(PathBuf::from).or_else(|| std::env::var_os("HOME").map(|h| PathBuf::from(h).join(".local/share")))?;
    Some(base.join("noclip-protocol/expedition.json"))
}

impl Base {
    /// Reads the save (none: the starting stockpile; unreadable: kept aside, a fresh start, and a note).
    pub fn load(path: Option<PathBuf>) -> Base {
        let mut b = Base { save_path: path.clone(), ..Base::default() };
        let Some(path) = path else { return b };
        match std::fs::read_to_string(&path) {
            Ok(text) => match serde_json::from_str::<Saved>(&text) {
                Ok(s) => {
                    b.s = s;
                    b.s.placed.retain(|p| p.kind < KIND_COUNT && !info(p.kind()).project);
                }
                Err(e) => {
                    let aside = path.with_extension("json.unreadable");
                    let _ = std::fs::rename(&path, &aside);
                    b.load_problem = Some(format!("The expedition save couldn't be read ({e}); it's kept as {} and a new expedition started.", aside.display()));
                }
            },
            Err(e) if e.kind() == std::io::ErrorKind::NotFound => {}
            Err(e) => {
                b.load_problem = Some(format!("The expedition save couldn't be opened ({e}); playing without saving."));
                b.save_path = None;
            }
        }
        b
    }

    /// Writes the save: to a new file first, the old one kept as .bak, then put in place.
    pub fn save(&self) {
        let Some(path) = &self.save_path else { return };
        let Ok(text) = serde_json::to_string_pretty(&self.s) else { return };
        if let Some(dir) = path.parent() {
            let _ = std::fs::create_dir_all(dir);
        }
        let tmp = path.with_extension("json.new");
        if std::fs::write(&tmp, text).is_err() {
            return;
        }
        if path.exists() {
            let _ = std::fs::copy(path, path.with_extension("json.bak"));
        }
        let _ = std::fs::rename(&tmp, path);
    }

    /// NEW EXPEDITION: back to the starting stockpile, no base, and the save gone (kept as .bak).
    pub fn new_expedition(&mut self) {
        let path = self.save_path.clone();
        *self = Base { save_path: path.clone(), ..Base::default() };
        if let Some(p) = path {
            if p.exists() {
                let _ = std::fs::rename(&p, p.with_extension("json.bak"));
            }
        }
    }

    pub fn radio(&mut self, who: &str, text: &str) {
        self.radio_who = who.into();
        self.radio_text = text.into();
        self.radio_at = self.clock;
    }

    pub fn unlocked(&self, unlock: Unlock) -> bool {
        match unlock {
            Unlock::None => true,
            Unlock::PowerII => self.research_done(0),
            Unlock::StorageII => self.research_done(1),
            Unlock::WeaponsI => self.s.weapons_i,
            _ => false,
        }
    }
    pub fn locked(&self, kind: Kind) -> bool {
        !self.unlocked(info(kind).unlock)
    }
    pub fn research_done(&self, project: usize) -> bool {
        let i = info(if project == 0 { Kind::StudyPowerII } else { Kind::StudyStorageII });
        self.s.studied[project * 2] >= i.docs && self.s.studied[project * 2 + 1] >= i.samples
    }
    pub fn count(&self, kind: Kind, powered_only: bool) -> usize {
        self.s.placed.iter().filter(|p| p.kind() == kind && (!powered_only || p.powered)).count()
    }
    pub fn stored(&self) -> i32 {
        self.s.scrap + self.s.wire + self.s.fuel + self.s.docs + self.s.samples
    }
    pub fn carried(&self) -> i32 {
        let p = &self.s.pack;
        p[0] + p[1] + p[2] + p[4] + p[5]
    }
    pub fn gear(&self, name: &str) -> i32 {
        self.s.gear.iter().find(|g| g.0 == name).map(|g| g.1).unwrap_or(0)
    }
    pub fn add_gear(&mut self, name: &str, n: i32) {
        match self.s.gear.iter_mut().find(|g| g.0 == name) {
            Some(g) => g.1 += n,
            None => self.s.gear.push((name.into(), n)),
        }
    }

    /// A crate's contents into the gear: boxes become rounds, a weapon comes loaded (the first of its kind).
    pub fn unpack(&mut self, name: &str) {
        const BOXES: [(&str, &str, i32); 5] = [("Pistol rounds", "ammo.pistol", 24), ("Shotgun shells", "ammo.shells", 12), ("Carbine magazines", "ammo.carbine", 30), ("Flare gun cartridges", "ammo.flare", 4), ("Flares", "Flares", 6)];
        if let Some(b) = BOXES.iter().find(|b| b.0 == name) {
            self.add_gear(b.1, b.2);
            return;
        }
        if name == "Ammunition crate" {
            self.add_gear("ammo.pistol", 24);
            self.add_gear("ammo.shells", 12);
            self.add_gear("ammo.flare", 2);
            if self.s.weapons_i {
                self.add_gear("ammo.carbine", 30);
            }
            return;
        }
        const GUNS: [(&str, i32); 4] = [("Service pistol", 12), ("Pump shotgun", 6), ("Carbine", 30), ("Flare gun", 1)];
        if let Some(g) = GUNS.iter().find(|g| g.0 == name) {
            if self.gear(g.0) == 0 {
                self.add_gear(&format!("mag:{}", g.0), g.1);
            }
        }
        self.add_gear(name, 1);
    }

    // ------------------------------------------------------------ power
    pub fn power_max(&self) -> f32 {
        FOUNDATION_LINE + self.s.placed.iter().map(|p| info(p.kind()).supply).sum::<f32>()
    }
    pub fn power_wanted(&self) -> f32 {
        self.s.placed.iter().map(|p| info(p.kind()).power).sum()
    }
    /// The breach (the Foundation line) and every piece that carries power (a cable at both ends).
    pub fn near_power(&self, x: f32, y: f32) -> bool {
        let near = |px: f32, py: f32| (px - x).powi(2) + (py - y).powi(2) <= REACH * REACH;
        if near(self.breach[0], self.breach[1]) {
            return true;
        }
        self.s.placed.iter().any(|p| {
            if !info(p.kind()).node {
                return false;
            }
            if near(p.x, p.y) {
                return true;
            }
            if p.kind() == Kind::CableRun {
                let (dx, dy) = (p.yaw.cos() * 2.0, p.yaw.sin() * 2.0);
                return near(p.x + dx, p.y + dy) || near(p.x - dx, p.y - dy);
            }
            false
        })
    }

    // ------------------------------------------------------------ light
    pub fn light_radius(kind: Kind) -> f32 {
        match kind {
            Kind::Floodlight => 7.0,
            Kind::CeilingPanel => 4.5,
            Kind::FlareStand => 3.5,
            Kind::Beacon => 4.0,
            Kind::UvLamp => 3.0,
            Kind::LightTower => 10.0,
            Kind::UvTrap => 3.0,
            Kind::LightCage => 3.0,
            _ => 0.0,
        }
    }
    pub fn lit_at(&self, x: f32, y: f32) -> bool {
        self.room_lights.iter().any(|l| (l.0 - x).powi(2) + (l.1 - y).powi(2) <= 3.2 * 3.2)
            || self.s.placed.iter().any(|p| {
                let r = if p.powered || info(p.kind()).power <= 0.0 { Base::light_radius(p.kind()) } else { 0.0 };
                r > 0.0 && (p.x - x).powi(2) + (p.y - y).powi(2) <= r * r
            })
    }
    pub fn covered_door(&self, d: &Doorway) -> bool {
        self.s.placed.iter().any(|p| info(p.kind()).cover && (p.x - d.x).abs() < 2.0 && (p.y - d.y).abs() < 1.6)
    }
    pub fn doorway_near(&self, x: f32, y: f32) -> Option<Doorway> {
        self.doorways.iter().copied().find(|d| (x - d.x).abs() < 2.0 && (y - d.y).abs() < 1.6)
    }

    // ------------------------------------------------------------ placing
    pub fn affordable(&self, kind: Kind) -> bool {
        let i = info(kind);
        !self.locked(kind) && !i.project && self.s.scrap >= i.scrap && self.s.wire >= i.wire && self.s.fuel >= i.fuel && self.power_wanted() + i.power <= self.power_max() + i.supply + 0.001
    }

    fn half(kind: Kind, yaw: f32) -> (f32, f32) {
        let i = info(kind);
        let turned = yaw.sin().abs() > 0.5;
        (0.5 * if turned { i.size[1] } else { i.size[0] }, 0.5 * if turned { i.size[0] } else { i.size[1] })
    }

    /// Why a piece can't go at (x, y), or None when it can.
    pub fn blocked(&self, kind: Kind, x: f32, y: f32, yaw: f32) -> Option<&'static str> {
        let i = info(kind);
        if self.locked(kind) {
            return Some("locked");
        }
        if i.project {
            return Some("study it at the research desk");
        }
        let (hx, hy) = Base::half(kind, yaw);
        let clear = 0.5 * i.clear;
        let (ex, ey) = (hx.max(clear), hy.max(clear));
        let doorway = i.cover && self.doorway_near(x, y).is_some();
        let inset = 0.15;
        if x - hx < self.min[0] + inset || x + hx > self.max[0] - inset || y - hy < self.min[1] + inset || (y + hy > self.max[1] - inset && !(doorway && y < self.max[1] + 0.3)) {
            return Some("outside the forward base");
        }
        if (x - self.breach[0]).abs() < 2.0 + hx && (y - self.breach[1]).abs() < 1.6 + hy {
            return Some("keep the breach clear");
        }
        if self.pillars.iter().any(|p| (x - p.0).abs() < 0.45 + hx && (y - p.1).abs() < 0.45 + hy) {
            return Some("too close to a pillar");
        }
        for p in &self.s.placed {
            let o = info(p.kind());
            let (ohx, ohy) = Base::half(p.kind(), p.yaw);
            let ocl = 0.5 * o.clear;
            let ceiling = kind == Kind::CeilingPanel || p.kind() == Kind::CeilingPanel;
            if !ceiling && (p.x - x).abs() < ohx.max(ocl) + ex - 0.02 && (p.y - y).abs() < ohy.max(ocl) + ey - 0.02 {
                return Some(if p.kind() == Kind::ArmyCot || kind == Kind::ArmyCot { "too close to the cot" } else { "too close to another piece" });
            }
            if ceiling && kind == p.kind() && (p.x - x).powi(2) + (p.y - y).powi(2) < 1.0 {
                return Some("too close to another piece");
            }
        }
        if matches!(kind, Kind::ContainmentCell | Kind::LightCage | Kind::Pen999) && self.s.placed.iter().any(|p| p.kind() == Kind::ArmyCot && (p.x - x).powi(2) + (p.y - y).powi(2) < 16.0) {
            return Some("too close to the cot");
        }
        if self.s.scrap < i.scrap {
            return Some("not enough scrap");
        }
        if self.s.wire < i.wire {
            return Some("not enough wire");
        }
        if self.s.fuel < i.fuel {
            return Some("not enough fuel");
        }
        if i.power > 0.0 {
            if self.power_wanted() + i.power > self.power_max() + 0.001 {
                return Some("not enough power");
            }
            if !self.near_power(x, y) {
                return Some("no power here · run a cable");
            }
        }
        None
    }

    /// What the placement label says when it fits.
    pub fn place_note(&self, kind: Kind, x: f32, y: f32, yaw: f32) -> String {
        let i = info(kind);
        if i.cover {
            return match self.doorway_near(x, y) {
                Some(d) => format!("{}{}", d.name, if self.covered_door(&d) { " · already covered" } else { " · covers it" }),
                None => "not in a doorway · [R] rotate".into(),
            };
        }
        if matches!(kind, Kind::SupplyCrate | Kind::StorageRack | Kind::GearLocker | Kind::Workbench) {
            let (hx, hy) = Base::half(kind, yaw);
            if x - hx < self.min[0] + 0.6 || x + hx > self.max[0] - 0.6 || y - hy < self.min[1] + 0.6 || y + hy > self.max[1] - 0.6 {
                return "against the wall".into();
            }
        }
        if kind == Kind::ResearchDesk {
            return if self.lit_at(x, y) { "lit · good to read by".into() } else { i.note.unwrap_or("").into() };
        }
        i.note.unwrap_or("").into()
    }

    /// Puts a piece up (paying for it); gives why not.
    pub fn place(&mut self, kind: Kind, x: f32, y: f32, yaw: f32) -> Result<(), &'static str> {
        if let Some(why) = self.blocked(kind, x, y, yaw) {
            return Err(why);
        }
        let i = info(kind);
        self.s.scrap -= i.scrap;
        self.s.wire -= i.wire;
        self.s.fuel -= i.fuel;
        self.s.placed.push(Placed { kind: kind as usize, x, y, yaw, powered: true });
        if kind == Kind::Beacon {
            self.beacon_up = true;
        }
        self.save();
        Ok(())
    }

    /// Takes down the piece nearest (x, y) within 1.5 m, giving back half its cost.
    pub fn demolish(&mut self, x: f32, y: f32) -> Option<Kind> {
        let (idx, _) = self.s.placed.iter().enumerate().map(|(k, p)| (k, (p.x - x).powi(2) + (p.y - y).powi(2))).filter(|(_, d)| *d < 2.25).min_by(|a, b| a.1.total_cmp(&b.1))?;
        let p = self.s.placed.remove(idx);
        let i = info(p.kind());
        self.s.scrap += i.scrap / 2;
        self.s.wire += i.wire / 2;
        self.save();
        Some(p.kind())
    }

    // ------------------------------------------------------------ research
    pub fn study(&mut self, project: usize) -> String {
        let i = info(if project == 0 { Kind::StudyPowerII } else { Kind::StudyStorageII });
        if self.research_done(project) {
            return format!("{} IS DONE", i.upper);
        }
        if project == 1 && !self.research_done(0) {
            return "FINISH POWER II FIRST".into();
        }
        let Some(desk) = self.s.placed.iter().rev().find(|p| p.kind() == Kind::ResearchDesk).copied() else { return "BUILD A RESEARCH DESK FIRST".into() };
        if !self.lit_at(desk.x, desk.y) {
            return "TOO DARK TO READ · LIGHT THE RESEARCH DESK".into();
        }
        let (docs, samples) = (self.s.studied[project * 2], self.s.studied[project * 2 + 1]);
        let add_docs = self.s.docs.min(i.docs - docs);
        let scanner = self.count(Kind::SampleScanner, true) > 0;
        let add_samples = if i.samples > samples && self.s.samples > 0 && scanner { self.s.samples.min(i.samples - samples) } else { 0 };
        if add_docs <= 0 && add_samples <= 0 {
            if i.samples > samples && self.s.samples > 0 && !scanner {
                return "SAMPLES NEED A POWERED SAMPLE SCANNER".into();
            }
            return "NO DOCUMENTS OR SAMPLES TO STUDY".into();
        }
        self.s.studied[project * 2] += add_docs;
        self.s.studied[project * 2 + 1] += add_samples;
        self.s.docs -= add_docs;
        self.s.samples -= add_samples;
        self.save();
        if self.research_done(project) {
            return if project == 0 { "RESEARCH DONE · POWER II · HEAVY GENERATOR AND LIGHT TOWER UNLOCKED".into() } else { "RESEARCH DONE · STORAGE II · STORAGE RACK UNLOCKED".into() };
        }
        format!("STUDIED · {} {} / {}", i.upper, self.s.studied[project * 2], i.docs)
    }

    // ------------------------------------------------------------ orders
    pub fn order_progress(&self, order: usize) -> f32 {
        match order {
            0 => (self.supply / 10.0).min(1.0),
            1 => (self.s.docs_found as f32 / 3.0).min(1.0),
            2 => 0.0,
            3 => if self.beacon_up { 1.0 } else { 0.0 },
            4 => if self.dark_corners == 0 && self.lit >= 0.95 { 1.0 } else { self.lit.min(0.99) },
            5 => (self.stored() as f32 / 100.0).min(1.0),
            6 => (self.s.samples_found as f32 / 2.0).min(1.0),
            _ => 0.0,
        }
    }
    pub fn order_progress_text(&self, order: usize) -> String {
        match order {
            0 => format!("{} / 10 kW", trim_g(self.supply.min(10.0))),
            1 => format!("{} / 3", self.s.docs_found.min(3)),
            2 => "not started".into(),
            3 => if self.beacon_up { "1 / 1".into() } else { "0 / 1".into() },
            4 => format!("{} dark corner{}", self.dark_corners, if self.dark_corners == 1 { "" } else { "s" }),
            5 => format!("{} / 100", self.stored().min(100)),
            6 => format!("{} / 2", self.s.samples_found.min(2)),
            _ => String::new(),
        }
    }
    /// The open orders shown (the first three not done).
    pub fn open_orders(&self) -> Vec<usize> {
        (0..ORDERS.len()).filter(|i| self.s.orders_done & (1 << i) == 0).take(3).collect()
    }
    pub fn orders_done(&self) -> u32 {
        (self.s.orders_done as u32).count_ones()
    }

    /// The terminal's [E] request.
    pub fn requisition(&mut self, item: usize) -> String {
        let req = &REQS[item.min(REQS.len() - 1)];
        if !self.unlocked(req.unlock) {
            return "NEEDS WEAPONS I".into();
        }
        if self.s.rp < req.cost {
            return format!("NOT ENOUGH REQUISITION · {} RP", req.cost);
        }
        self.s.rp -= req.cost;
        let after = self.s.deliveries.last().map(|d| d.1).unwrap_or(0.0);
        self.s.deliveries.push((item as i32, after + DELIVERY_SECONDS));
        self.save();
        let t = (after + DELIVERY_SECONDS) as i32;
        format!("REQUESTED · {} · ARRIVES IN {}:{:02}", req.name, t / 60, t % 60)
    }

    /// [E] at a delivered crate.
    pub fn open_crate(&mut self) -> String {
        if self.s.waiting.is_empty() {
            return String::new();
        }
        let item = self.s.waiting.remove(0);
        let text = if item < 0 {
            self.s.scrap += 15;
            self.s.wire += 8;
            self.s.fuel += 2;
            self.s.almond_water += 2;
            "SUPPLY DROP · +15 SCRAP · +8 WIRE · +2 FUEL · +2 ALMOND WATER".to_string()
        } else {
            let req = &REQS[(item as usize).min(REQS.len() - 1)];
            if req.section == 3 {
                self.s.scrap += req.scrap;
                self.s.wire += req.wire;
                self.s.fuel += req.fuel;
                self.s.almond_water += req.water;
            } else if req.battery > 0 {
                self.s.batteries += req.battery;
            } else {
                self.unpack(req.name);
            }
            format!("FOUNDATION CRATE · {}", req.name).to_uppercase()
        };
        self.save();
        text
    }

    /// A supply picked up (into the backpack; Almond Water straight into the gear). Gives the feed's line.
    pub fn pick_up(&mut self, kind: usize) -> Result<String, String> {
        if kind == 3 {
            self.s.almond_water += 1;
            self.save();
            return Ok("+1 ALMOND WATER".into());
        }
        if self.carried() >= PACK_MAX {
            return Err(format!("BACKPACK FULL · {PACK_MAX} / {PACK_MAX}"));
        }
        self.s.pack[kind.min(5)] += 1;
        match kind {
            4 => self.s.docs_found += 1,
            5 => self.s.samples_found += 1,
            _ => {}
        }
        self.save();
        Ok(match kind {
            4 => format!("FOUNDATION DOCUMENT · {} / 3", self.s.docs_found.min(3)),
            5 => format!("ODD SAMPLE · {} / 2", self.s.samples_found.min(2)),
            _ => format!("+1 {} · BACKPACK {} / {PACK_MAX}", SUPPLY_NAMES[kind].to_uppercase(), self.carried()),
        })
    }

    /// Runs the base for dt seconds: power, fuel, battery, storage, the still, the workbench, deliveries, the room,
    /// orders. `in_base`: the player is in the forward base (the backpack empties into storage).
    pub fn simulate(&mut self, dt: f32, in_base: bool) {
        self.clock += dt;
        self.capacity = self.power_max();
        self.battery_max = 0.0;
        let (mut fuel_minutes, mut generators) = (0.0f32, 0.0f32);
        for p in &self.s.placed {
            let i = info(p.kind());
            self.battery_max += i.battery;
            if i.fuel_minutes > 0.0 {
                generators += i.supply;
                fuel_minutes = if fuel_minutes <= 0.0 { i.fuel_minutes } else { fuel_minutes.min(i.fuel_minutes) };
            }
        }
        let fuelled = generators > 0.0 && (self.s.fuel > 0 || self.s.can_minutes > 0.0);
        self.supply = self.capacity - if fuelled { 0.0 } else { generators };
        self.demand = self.power_wanted();
        if generators > 0.0 && fuelled {
            if self.s.can_minutes <= 0.0 && self.s.fuel > 0 {
                self.s.fuel -= 1;
                self.s.can_minutes = fuel_minutes;
            }
            self.s.can_minutes -= dt / 60.0;
            if self.s.can_minutes <= 0.0 {
                self.s.can_minutes = 0.0;
                if self.s.fuel <= 0 {
                    self.toast = "GENERATOR OUT OF FUEL".into();
                }
            }
        }
        let mut shortfall = self.demand - self.supply;
        if shortfall <= 0.0 {
            self.s.battery = self.battery_max.min(self.s.battery + -shortfall * dt / 60.0);
        } else if self.s.battery > 0.0 {
            self.s.battery = (self.s.battery - shortfall * dt / 60.0).max(0.0);
            if self.s.battery > 0.0 {
                shortfall = 0.0;
            }
        }
        self.s.battery = self.s.battery.min(self.battery_max);
        let (was_blackout, was_off) = (self.blackout, self.off);
        self.off = 0;
        self.blackout = false;
        let breaker = self.count(Kind::Breaker, false) > 0;
        let mut budget = if shortfall > 0.0 { self.supply } else { 1.0e9 };
        if shortfall > 0.0 && !breaker {
            self.blackout = true;
        }
        let near: Vec<bool> = self.s.placed.iter().map(|p| self.near_power(p.x, p.y)).collect();
        let blackout = self.blackout;
        let mut off = 0;
        for (p, near) in self.s.placed.iter_mut().zip(near) {
            let i = info(p.kind());
            if i.power <= 0.0 {
                p.powered = true;
                continue;
            }
            let mut on = !blackout && near;
            if on && i.power > budget + 0.001 {
                on = false;
            }
            if on {
                budget -= i.power;
            }
            p.powered = on;
            off += if on { 0 } else { 1 };
        }
        self.off = off;
        if self.blackout && !was_blackout {
            self.toast = "POWER OUT · THE BASE IS DARK · BUILD A BREAKER BOX".into();
            self.radio("COMMAND", "Your base just went dark. Get the power back before you lose the cells.");
        } else if !self.blackout && self.off > was_off && breaker {
            self.toast = format!("BREAKER TRIPPED · {} PIECE{} OFF", self.off, if self.off == 1 { "" } else { "S" });
        }
        self.storage_max = 60 + self.s.placed.iter().map(|p| info(p.kind()).holds).sum::<i32>();
        if in_base && self.carried() > 0 {
            let mut room = (self.storage_max - self.stored()).max(0);
            let mut stored = 0;
            for i in [4usize, 5, 2, 1, 0] {
                let n = room.min(self.s.pack[i]);
                match i {
                    0 => self.s.scrap += n,
                    1 => self.s.wire += n,
                    2 => self.s.fuel += n,
                    4 => self.s.docs += n,
                    _ => self.s.samples += n,
                }
                self.s.pack[i] -= n;
                room -= n;
                stored += n;
            }
            if stored > 0 {
                self.toast = if self.carried() > 0 { format!("STORED {stored} · BASE STORAGE FULL · BUILD A SUPPLY CRATE") } else { format!("STORED {stored} SUPPLIES") };
                self.save();
            }
        }
        let stills = self.count(Kind::Still, true);
        if stills > 0 {
            self.s.still_left -= dt * stills as f32;
            if self.s.still_left <= 0.0 {
                self.s.still_left += 480.0;
                self.s.almond_water += 1;
                self.toast = "THE STILL MADE AN ALMOND WATER".into();
                self.save();
            }
        }
        if self.s.craft_queue > 0 && self.count(Kind::Workbench, false) > 0 {
            self.s.craft_left -= dt;
            if self.s.craft_left <= 0.0 {
                self.s.craft_queue -= 1;
                self.s.batteries += 1;
                self.s.craft_left = if self.s.craft_queue > 0 { 45.0 } else { 0.0 };
                self.toast = "WORKBENCH · FLASHLIGHT BATTERY READY · [B] SWAP".into();
                self.save();
            }
        }
        self.rest_ready = (self.rest_ready - dt).max(0.0);
        for d in &mut self.s.deliveries {
            d.1 -= dt;
        }
        if self.s.deliveries.first().is_some_and(|d| d.1 <= 0.0) {
            let d = self.s.deliveries.remove(0);
            self.s.waiting.push(d.0);
            self.breach_timer = 5.0;
            self.toast = "BREACH 4-A OPENING · A FOUNDATION CRATE CAME THROUGH".into();
            self.radio("COMMAND", "Crate is through Breach 4-A. Collect it before something else finds it.");
            self.save();
        }
        self.breach_timer = (self.breach_timer - dt).max(0.0);
        let target = if self.breach_timer > 0.6 { 1.0 } else { 0.0 };
        self.breach_open += (target - self.breach_open).clamp(-dt * 1.5, dt * 1.5);
        if self.max[0] > self.min[0] {
            let (mut lit, mut all) = (0, 0);
            let mut x = self.min[0] + 1.0;
            while x < self.max[0] {
                let mut y = self.min[1] + 1.0;
                while y < self.max[1] {
                    all += 1;
                    lit += self.lit_at(x, y) as i32;
                    y += 2.0;
                }
                x += 2.0;
            }
            self.lit = if all > 0 { lit as f32 / all as f32 } else { 1.0 };
            let corners = [[self.min[0] + 1.5, self.min[1] + 1.5], [self.max[0] - 1.5, self.min[1] + 1.5], [self.min[0] + 1.5, self.max[1] - 1.5], [self.max[0] - 1.5, self.max[1] - 1.5]];
            self.dark_corners = corners.iter().filter(|c| !self.lit_at(c[0], c[1])).count() as i32;
        }
        self.covered = self.doorways.iter().filter(|d| self.covered_door(d)).count() as i32;
        let mut comfort = 0;
        let mut any_light = false;
        let mut counted = [false; KIND_COUNT];
        for p in &self.s.placed {
            let i = info(p.kind());
            any_light |= Base::light_radius(p.kind()) > 0.0 && p.powered;
            if !counted[p.kind] && i.comfort > 0 && (i.power <= 0.0 || p.powered) {
                counted[p.kind] = true;
                comfort += i.comfort;
            }
        }
        comfort += any_light as i32 + (self.lit >= 0.8) as i32 + (self.dark_corners == 0) as i32;
        comfort -= if self.blackout { 3 } else { 0 };
        self.comfort = comfort.clamp(0, 10);
        self.tier = 1 + self.research_done(0) as i32 + self.research_done(1) as i32;
        self.beacon_up = self.count(Kind::Beacon, false) > 0;
        for i in 0..ORDERS.len() {
            if self.s.orders_done & (1 << i) == 0 && self.order_progress(i) >= 1.0 {
                self.s.orders_done |= 1 << i;
                let (title, reward, rp, drop, weapons) = ORDERS[i];
                self.s.rp += rp;
                if drop {
                    let after = self.s.deliveries.last().map(|d| d.1).unwrap_or(0.0);
                    self.s.deliveries.push((-1, after + 30.0));
                }
                self.s.weapons_i |= weapons;
                self.toast = format!("FOUNDATION ORDER DONE · {reward}");
                self.radio("COMMAND", &format!("Order complete: {title}. Requisition credited."));
                self.save();
            }
        }
    }
}

/// C's %g for the small numbers the orders show (10, 6.5).
fn trim_g(v: f32) -> String {
    let s = format!("{v:.4}");
    s.trim_end_matches('0').trim_end_matches('.').to_string()
}

/// Sets the forward base up from Level 0's spawn room (its inside, pillars, working lights and the breach).
pub fn setup_room(b: &mut Base, settings: &crate::level0::Settings) {
    let r = settings.spawn_room_radius as f32;
    let c = settings.cell_size;
    b.active = settings.spawn_room_radius > 0 && settings.style == 0;
    b.cell = c;
    b.min = [-r * c, -r * c];
    b.max = [(r + 1.0) * c, (r + 1.0) * c];
    b.breach = crate::level0::BREACH;
    // Doorways: in the north wall, one cell in from each side (Level0Layout: x = ±max(1, r-1)).
    let door = (settings.spawn_room_radius - 1).max(1) as f32;
    b.doorways = [Doorway { x: (-door + 0.5) * c, y: (r + 1.0) * c, name: "north-west doorway" }, Doorway { x: (door + 0.5) * c, y: (r + 1.0) * c, name: "north doorway" }];
    let layout = crate::level0::generate_chunk(settings, 0, 0, 0);
    b.room_lights = layout.lights.iter().filter(|l| l.state == crate::level0::LightState::Working).filter(|l| l.at[0] > b.min[0] && l.at[0] < b.max[0] && l.at[1] > b.min[1] && l.at[1] < b.max[1]).map(|l| (l.at[0], l.at[1])).collect();
    b.pillars = layout.pillars.iter().filter(|p| p.c[0] > b.min[0] && p.c[0] < b.max[0] && p.c[1] > b.min[1] && p.c[1] < b.max[1]).map(|p| (p.c[0], p.c[1])).collect();
}

#[cfg(test)]
mod tests {
    use super::*;

    fn base() -> Base {
        let mut b = Base::default();
        setup_room(&mut b, &crate::level0::Settings::default());
        b
    }

    #[test]
    fn the_expedition_starts_with_the_cpp_stockpile_and_the_doorways_match_the_room() {
        let b = base();
        assert_eq!((b.s.scrap, b.s.wire, b.s.fuel, b.s.almond_water, b.s.rp), (38, 12, 3, 5, 120));
        assert!(b.active);
        assert_eq!(b.doorways[0].x, -6.0, "the C++ defaults");
        assert_eq!(b.doorways[1].x, 10.0);
        assert_eq!(b.doorways[0].y, 16.0);
    }

    #[test]
    fn pieces_are_placed_with_their_rules_and_power_runs_from_the_breach() {
        let mut b = base();
        // A floodlight near the breach (power within 9 m): fits.
        assert_eq!(b.blocked(Kind::Floodlight, 2.0, -6.0, 0.0), None);
        assert!(b.place(Kind::Floodlight, 2.0, -6.0, 0.0).is_ok());
        assert_eq!(b.s.scrap, 38 - 4);
        // Far from any power point: no.
        assert_eq!(b.blocked(Kind::Floodlight, 12.0, 14.0, 0.0), Some("no power here · run a cable"));
        // On top of the first: no. Outside the room: no. In the breach's way: no.
        assert_eq!(b.blocked(Kind::Floodlight, 2.2, -6.0, 0.0), Some("too close to another piece"));
        assert_eq!(b.blocked(Kind::Barricade, 40.0, 0.0, 0.0), Some("outside the forward base"));
        assert_eq!(b.blocked(Kind::FlareStand, 2.0, -11.0, 0.0), Some("keep the breach clear"));
        // A barricade in the north doorway covers it.
        assert!(b.place_note(Kind::Barricade, 10.0, 15.6, 0.0).contains("covers it"));
        b.simulate(1.0, true);
        assert!(b.supply >= 4.0 && b.demand > 0.0 && !b.blackout);
        assert!(b.s.placed[0].powered);
    }

    #[test]
    fn requisitions_arrive_through_the_breach_and_crates_unpack_into_the_gear() {
        let mut b = base();
        assert!(b.requisition(0).starts_with("REQUESTED · Service pistol · ARRIVES IN 2:00"));
        assert_eq!(b.s.rp, 80);
        b.simulate(119.0, false);
        assert!(b.s.waiting.is_empty());
        b.simulate(1.5, false);
        assert_eq!(b.s.waiting, vec![0]);
        assert_eq!(b.open_crate(), "FOUNDATION CRATE · SERVICE PISTOL");
        assert_eq!((b.gear("Service pistol"), b.gear("mag:Service pistol")), (1, 12), "comes loaded");
        assert_eq!(b.requisition(2), "NEEDS WEAPONS I");
    }

    #[test]
    fn documents_count_toward_the_order_and_the_backpack_empties_at_the_base() {
        let mut b = base();
        for _ in 0..3 {
            assert!(b.pick_up(4).is_ok());
        }
        assert_eq!(b.carried(), 3);
        b.simulate(0.1, false);
        assert!(b.s.orders_done & 2 != 0, "Recover 3 Foundation documents: done");
        assert!(b.s.rp >= 180, "+60 RP: {}", b.s.rp);
        assert_eq!(b.s.deliveries.last().map(|d| d.0), Some(-1), "and a supply drop is on its way");
        b.simulate(0.1, true);
        assert_eq!((b.carried(), b.s.docs), (0, 3), "stored");
        for _ in 0..20 {
            let _ = b.pick_up(0);
        }
        assert_eq!(b.pick_up(0), Err("BACKPACK FULL · 20 / 20".into()));
        assert_eq!(b.order_progress_text(0), "4 / 10 kW");
    }

    #[test]
    fn the_save_is_atomic_with_a_backup_and_an_unreadable_one_is_kept_aside() {
        let dir = std::env::temp_dir().join(format!("noclip-save-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let path = dir.join("expedition.json");
        let mut b = Base::load(Some(path.clone()));
        b.s.scrap = 77;
        b.save();
        b.s.scrap = 78;
        b.save();
        assert!(path.with_extension("json.bak").exists());
        assert_eq!(Base::load(Some(path.clone())).s.scrap, 78);
        std::fs::write(&path, "{ not json").unwrap();
        let c = Base::load(Some(path.clone()));
        assert!(c.load_problem.is_some() && c.s.scrap == 38);
        assert!(path.with_extension("json.unreadable").exists(), "the broken save is kept, never written over");
        let _ = std::fs::remove_dir_all(&dir);
    }
}
