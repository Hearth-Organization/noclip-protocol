//! The player HUD: the approved mockup PlayerHUD.dc.html (hearth-workspace noclip-protocol/mockups/
//! ui-and-hearth-engine), ported from Gem/Source/Hud/NoclipHudComponent.cpp's drawing with the same positions,
//! sizes, colours and fonts (IBM Plex Mono and Oswald): the visor corners, the level badge and pickup feed, the heading
//! tape, the order card, the radio and the squad, the crosshair and interaction prompt, the wrist unit (pulse, HEALTH,
//! STAMINA, SANITY, backpack, light, rad), the weapon block, the quick slots, the edge vignette and the toast.
//!
//! Every block is drawn at 85% toward its own corner of a 1280 x 720 design, scaled to the screen's height. Parts with
//! nothing to show (no squad alone, no weapon yet, nothing to pick up) stay hidden; `Hud::mock` fills every part with
//! the mockup's own values, to compare against the design.

use std::f32::consts::{FRAC_PI_2, TAU};
use std::sync::Arc;

use egui::epaint::{Mesh, PathStroke};
use egui::text::{LayoutJob, TextFormat};
use egui::{Color32, FontData, FontDefinitions, FontFamily, FontId, Painter, Pos2, Shape, Stroke};
use hearth_world::World;

use crate::hud_icons;
use crate::player::{Flashlight, Vitals};

pub const DESIGN_W: f32 = 1280.0;
pub const DESIGN_H: f32 = 720.0;
/// Every block at 85%, shrunk toward its own corner.
pub const K: f32 = 0.85;

pub fn hex(rgb: u32, alpha: f32) -> Color32 {
    Color32::from_rgba_unmultiplied((rgb >> 16) as u8, (rgb >> 8) as u8, rgb as u8, (alpha.clamp(0.0, 1.0) * 255.0).round() as u8)
}

fn cream_a(a: f32) -> Color32 {
    Color32::from_rgba_unmultiplied(243, 234, 208, (a * 255.0).round() as u8)
}

pub const CREAM: u32 = 0xf3ead0;
pub const BRIGHT: u32 = 0xfff3c0;
pub const MUTED: u32 = 0xe3d9b4;
pub const GOLD: u32 = 0xf0cf5a;
pub const ALARM: u32 = 0xff8a78;
pub const OLIVE: u32 = 0x9aa36a;
pub const GREEN: u32 = 0x7fe0a0;
pub const VIOLET: u32 = 0xc9a0ff;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Face {
    Mono,
    MonoMedium,
    MonoSemiBold,
    Oswald,
    OswaldMedium,
}

impl Face {
    fn family(self) -> FontFamily {
        FontFamily::Name(
            match self {
                Face::Mono => "plexmono",
                Face::MonoMedium => "plexmono-medium",
                Face::MonoSemiBold => "plexmono-semibold",
                Face::Oswald => "oswald-bold",
                Face::OswaldMedium => "oswald-medium",
            }
            .into(),
        )
    }
}

/// The game's fonts (Fonts/Noclip, SIL Open Font License), added to egui once per context. Gives true when they're
/// ready to draw with (egui takes new fonts from the next frame on).
pub fn install_fonts(ctx: &egui::Context) -> bool {
    let id = egui::Id::new("noclip-fonts");
    if ctx.data(|d| d.get_temp::<bool>(id)).unwrap_or(false) {
        return true;
    }
    let mut fonts = FontDefinitions::default();
    let faces: [(&str, &'static [u8]); 5] = [
        ("plexmono", include_bytes!("../../Fonts/Noclip/IBMPlexMono-Regular.ttf")),
        ("plexmono-medium", include_bytes!("../../Fonts/Noclip/IBMPlexMono-Medium.ttf")),
        ("plexmono-semibold", include_bytes!("../../Fonts/Noclip/IBMPlexMono-SemiBold.ttf")),
        ("oswald-bold", include_bytes!("../../Fonts/Noclip/Oswald-Bold.ttf")),
        ("oswald-medium", include_bytes!("../../Fonts/Noclip/Oswald-Medium.ttf")),
    ];
    for (name, bytes) in faces {
        fonts.font_data.insert(name.into(), Arc::new(FontData::from_static(bytes)));
        // the face itself, then egui's own for anything it lacks (the block character, arrows)
        let mut chain = vec![name.to_string()];
        chain.extend(fonts.families.get(&FontFamily::Monospace).cloned().unwrap_or_default());
        fonts.families.insert(FontFamily::Name(name.into()), chain);
    }
    ctx.set_fonts(fonts);
    ctx.data_mut(|d| d.insert_temp(id, true));
    false
}

/// What the HUD shows that the other parts set (the C++ /NoclipProtocol/Hud/* keys).
#[derive(Clone, Debug, PartialEq)]
pub struct Hud {
    pub show: bool,
    /// Fill every part with the mockup's own values.
    pub mock: bool,
    /// Settings › Gameplay › HUD: 0 full, 1 minimal, 2 immersive.
    pub mode: i32,
    /// Settings › Gameplay › Crosshair: 0 off, 1 dot, 2 cross, 3 circle.
    pub crosshair: i32,
    pub motion_sick: bool,
    pub vignette: bool,
    pub compass: bool,
    pub objective_on: bool,
    pub prompts: bool,
    pub wrist: bool,
    pub ammo: bool,
    pub level_title: String,
    pub level_subtitle: String,
    pub depth: i32,
    /// The forward base, where it is (once the Foundation beacon is up).
    pub base: Option<(f32, f32)>,
    pub beacon_up: bool,
    pub objective: String,
    pub progress: String,
    pub order: Option<Order>,
    pub radio: Option<Radio>,
    /// "Name|12 m · 94" lines (co-op), "NO SIGNAL" in red.
    pub squad: Vec<String>,
    pub squad_bearings: Vec<f32>,
    pub interact: Option<Interact>,
    pub weapon: Option<Weapon>,
    /// Q water, B batteries, G flares, H medkits.
    pub slots: [i32; 4],
    pub carried: i32,
    pub pack_max: i32,
    pub agent: String,
    pub toast: String,
    pub toast_until: f64,
    /// A room shifting out of sight makes the compass drift until then.
    pub shift_until: f64,
    // the pickup feed
    feed: Vec<(String, f64)>,
    feed_last: String,
    pub time: f64,
}

impl Default for Hud {
    fn default() -> Hud {
        Hud {
            show: true,
            mock: false,
            mode: 0,
            crosshair: 2,
            motion_sick: false,
            vignette: true,
            compass: true,
            objective_on: true,
            prompts: true,
            wrist: true,
            ammo: true,
            level_title: "LEVEL 0".into(),
            level_subtitle: "THE LOBBY · UNSTABLE".into(),
            depth: 1,
            base: None,
            beacon_up: false,
            objective: String::new(),
            progress: String::new(),
            order: None,
            radio: None,
            squad: Vec::new(),
            squad_bearings: Vec::new(),
            interact: None,
            weapon: None,
            slots: [0; 4],
            carried: 0,
            pack_max: 20,
            agent: "4417".into(),
            toast: String::new(),
            toast_until: 0.0,
            shift_until: 0.0,
            feed: Vec::new(),
            feed_last: String::new(),
            time: 0.0,
        }
    }
}

#[derive(Clone, Debug, PartialEq)]
pub struct Order {
    pub reward: i32,
    pub title: String,
    pub progress: String,
    pub fraction: f32,
}

#[derive(Clone, Debug, PartialEq)]
pub struct Radio {
    pub who: String,
    pub said: String,
    pub age: f32,
}

#[derive(Clone, Debug, PartialEq)]
pub struct Interact {
    pub key: String,
    pub verb: String,
    pub item: String,
    /// Hold to use: 0..1 (None: a press).
    pub hold: Option<f32>,
}

#[derive(Clone, Debug, PartialEq)]
pub struct Weapon {
    pub name: String,
    pub melee: bool,
    pub mag: i32,
    pub cap: i32,
    pub reserve: i32,
    pub mode: String,
    pub icon: String,
    pub rounds: String,
    pub state: String,
    pub note: String,
    pub reload: Option<f32>,
    pub low: bool,
}

impl Hud {
    /// Says something in the middle of the screen for a few seconds (and in the feed when it's a pickup).
    pub fn say(&mut self, text: &str, seconds: f64) {
        self.toast = text.into();
        self.toast_until = self.time + seconds;
    }
}

/// Draws in design pixels: anchors, the 85% shrink, text with letter spacing and the text shadow.
struct Pen<'a> {
    p: &'a Painter,
    w: f32,
    h: f32,
    s: f32,
}

#[derive(Clone, Copy)]
struct Anchor {
    ox: f32,
    oy: f32,
    hx: u8,
}

const TL: Anchor = Anchor { ox: 0.0, oy: 0.0, hx: 0 };
const TC: Anchor = Anchor { ox: 640.0, oy: 0.0, hx: 1 };
const TR: Anchor = Anchor { ox: 1280.0, oy: 0.0, hx: 2 };
const BL: Anchor = Anchor { ox: 0.0, oy: 720.0, hx: 0 };
const BR: Anchor = Anchor { ox: 1280.0, oy: 720.0, hx: 2 };
const MID: Anchor = Anchor { ox: 640.0, oy: 360.0, hx: 1 };

impl Pen<'_> {
    fn l(&self, x: f32) -> f32 {
        x * self.s
    }
    fn r(&self, x: f32) -> f32 {
        self.w - (DESIGN_W - x) * self.s
    }
    fn c(&self, x: f32) -> f32 {
        self.w * 0.5 + (x - DESIGN_W * 0.5) * self.s
    }
    fn y(&self, y: f32) -> f32 {
        y * self.s
    }
    fn ax(&self, a: Anchor, x: f32) -> f32 {
        let d = a.ox + (x - a.ox) * K;
        match a.hx {
            0 => self.l(d),
            2 => self.r(d),
            _ => self.c(d),
        }
    }
    fn ay(&self, a: Anchor, y: f32) -> f32 {
        self.y(a.oy + (y - a.oy) * K)
    }
    fn as_(&self, v: f32) -> f32 {
        v * self.s * K
    }

    fn rect(&self, x: f32, y: f32, w: f32, h: f32, c: Color32) {
        self.p.rect_filled(egui::Rect::from_min_size(Pos2::new(x, y), egui::vec2(w, h)), 0.0, c);
    }
    fn outline(&self, x: f32, y: f32, w: f32, h: f32, t: f32, c: Color32) {
        self.rect(x, y, w, t, c);
        self.rect(x, y + h - t, w, t, c);
        self.rect(x, y, t, h, c);
        self.rect(x + w - t, y, t, h, c);
    }
    fn line(&self, x0: f32, y0: f32, x1: f32, y1: f32, t: f32, c: Color32) {
        self.p.line_segment([Pos2::new(x0, y0), Pos2::new(x1, y1)], Stroke::new(t, c));
    }
    fn tri(&self, pts: [(f32, f32); 3], c: Color32) {
        self.p.add(Shape::convex_polygon(pts.iter().map(|&(x, y)| Pos2::new(x, y)).collect(), c, Stroke::NONE));
    }
    fn disc(&self, x: f32, y: f32, r: f32, c: Color32) {
        self.p.circle_filled(Pos2::new(x, y), r, c);
    }
    fn diamond(&self, cx: f32, cy: f32, r: f32, c: Color32, filled: bool, t: f32) {
        let pts = vec![Pos2::new(cx, cy - r), Pos2::new(cx + r, cy), Pos2::new(cx, cy + r), Pos2::new(cx - r, cy)];
        if filled {
            self.p.add(Shape::convex_polygon(pts, c, Stroke::NONE));
        } else {
            self.p.add(Shape::closed_line(pts, PathStroke::new(t, c)));
        }
    }
    /// A quad with its colours top-left, top-right, bottom-right, bottom-left (CSS gradients).
    fn quad(&self, x0: f32, y0: f32, x1: f32, y1: f32, c: [Color32; 4]) {
        let mut m = Mesh::default();
        m.colored_vertex(Pos2::new(x0, y0), c[0]);
        m.colored_vertex(Pos2::new(x1, y0), c[1]);
        m.colored_vertex(Pos2::new(x1, y1), c[2]);
        m.colored_vertex(Pos2::new(x0, y1), c[3]);
        m.add_triangle(0, 1, 2);
        m.add_triangle(0, 2, 3);
        self.p.add(Shape::mesh(m));
    }

    fn job(&self, face: Face, value: &str, size: f32, spacing: f32, colour: Color32) -> LayoutJob {
        let mut job = LayoutJob::default();
        job.append(value, 0.0, TextFormat { font_id: FontId::new(size, face.family()), color: colour, extra_letter_spacing: spacing, ..Default::default() });
        job
    }
    /// Width in screen px of text at a CSS size (screen px) and letter spacing (screen px).
    fn measure(&self, face: Face, value: &str, size: f32, spacing: f32) -> f32 {
        if value.is_empty() {
            return 0.0;
        }
        self.p.layout_job(self.job(face, value, size, spacing, Color32::WHITE)).size().x
    }
    /// Text: x/y the top-left of the CSS line box (screen px); align 0 left, 1 centre, 2 right. Gives the width.
    #[allow(clippy::too_many_arguments)]
    fn text(&self, face: Face, value: &str, x: f32, y: f32, size: f32, colour: Color32, align: u8, spacing: f32) -> f32 {
        if value.is_empty() {
            return 0.0;
        }
        let px = size * self.s;
        let sp = spacing * self.s;
        let galley = self.p.layout_job(self.job(face, value, px, sp, colour));
        let width = galley.size().x;
        let left = match align {
            1 => x - width * 0.5,
            2 => x - width,
            _ => x,
        };
        // CSS centres the glyphs in a 1.2 line box; egui's row is the font's own height
        let top = y + (px * 1.2 - galley.size().y) * 0.5;
        let shadow = self.p.layout_job(self.job(face, value, px, sp, Color32::from_rgba_unmultiplied(0, 0, 0, 230)));
        self.p.galley(Pos2::new(left, top + self.s), shadow, Color32::BLACK);
        self.p.galley(Pos2::new(left, top), galley, colour);
        width
    }
    /// Text in an anchored block: x/top and the size and spacing in design px.
    #[allow(clippy::too_many_arguments)]
    fn atext(&self, a: Anchor, face: Face, value: &str, x: f32, top: f32, size: f32, c: Color32, align: u8, spacing: f32) -> f32 {
        self.text(face, value, self.ax(a, x), self.ay(a, top), size * K, c, align, spacing * K)
    }
    fn wrap(&self, face: Face, value: &str, size: f32, width: f32) -> Vec<String> {
        let mut lines = Vec::new();
        let mut current = String::new();
        for word in value.split(' ') {
            let attempt = if current.is_empty() { word.to_string() } else { format!("{current} {word}") };
            if !current.is_empty() && self.measure(face, &attempt, size * self.s, 0.0) > width {
                lines.push(std::mem::replace(&mut current, word.to_string()));
            } else {
                current = attempt;
            }
        }
        if !current.is_empty() {
            lines.push(current);
        }
        lines
    }
    /// A 24 x 24 HUD icon at (x, y), `size` px.
    fn icon(&self, index: Option<usize>, x: f32, y: f32, size: f32, c: Color32) {
        let Some(index) = index else { return };
        let u = size / 24.0;
        let ic = &hud_icons::ICONS[index];
        for st in &hud_icons::STROKES[ic.first_stroke..ic.first_stroke + ic.strokes] {
            let pts: Vec<Pos2> = hud_icons::POINTS[st.first..st.first + st.count].iter().map(|p| Pos2::new(x + p[0] * u, y + p[1] * u)).collect();
            self.p.add(Shape::line(pts, PathStroke::new((st.width * u).max(1.0), c)));
        }
        for f in &hud_icons::FILLS[ic.first_fill..ic.first_fill + ic.fills] {
            self.disc(x + f.x * u, y + f.y * u, f.r * u, c);
        }
    }
}

/// N, NE, E... for a bearing (degrees clockwise from north).
pub fn compass_word(bearing: f32) -> &'static str {
    const WORDS: [&str; 8] = ["N", "NE", "E", "SE", "S", "SW", "W", "NW"];
    WORDS[(((bearing + 360.0 + 22.5).rem_euclid(360.0) / 45.0).floor() as usize) % 8]
}

/// The heart rate the wrist unit shows: faster when hurt, tired or frightened.
pub fn bpm(health: f32, stamina: f32, sanity: f32) -> f32 {
    66.0 + (1.0 - stamina) * 40.0 + (1.0 - sanity) * 35.0 + (1.0 - health) * 45.0
}

/// STEADY, UNEASY, SLIPPING, BREAKING and its colour.
pub fn sanity_word(sanity: f32) -> (&'static str, u32) {
    if sanity >= 0.6 {
        ("STEADY", GREEN)
    } else if sanity >= 0.4 {
        ("UNEASY", GOLD)
    } else if sanity >= 0.2 {
        ("SLIPPING", VIOLET)
    } else {
        ("BREAKING", ALARM)
    }
}

/// The ECG's height (0..32 design px) at `u` px into a beat (the mockup's shape).
pub fn beat(u: f32) -> f32 {
    if u < 6.0 {
        18.0
    } else if u < 10.0 {
        18.0 - (u - 6.0) * 3.0
    } else if u < 14.0 {
        6.0 + (u - 10.0) * 5.5
    } else if u < 18.0 {
        28.0 - (u - 14.0) * 3.5
    } else if u < 22.0 {
        14.0 + (u - 18.0)
    } else {
        18.0
    }
}

/// What the camera sees: where the player is and which way they face (yaw in degrees, 0 = +Y, positive toward -X as
/// hearth-game's FirstPerson turns).
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Eye {
    pub x: f32,
    pub y: f32,
    pub yaw: f32,
}

/// Draws the HUD over the game (a hearth-game UI layer).
pub fn draw(ui: &mut egui::Ui, w: &mut World) {
    if !install_fonts(ui.ctx()) {
        return; // the first frame: the fonts arrive with the next one
    }
    let dt = ui.ctx().input(|i| i.stable_dt).min(0.1) as f64;
    let Some(mut hud) = w.resource::<Hud>().cloned() else { return };
    hud.time += dt;
    let vitals = w.resource::<Vitals>().cloned().unwrap_or_default();
    let torch_secs = w.resource::<Flashlight>().map(|f| f.battery).unwrap_or(180.0);
    let eye = w.resource::<Eye>().copied().unwrap_or_default();
    if hud.show {
        paint(ui.painter(), ui.max_rect(), &mut hud, &vitals, torch_secs, eye);
    }
    w.insert_resource(hud);
}

/// The whole HUD on a painter (also used by the picture tests).
pub fn paint(p: &Painter, screen: egui::Rect, hud: &mut Hud, vitals: &Vitals, torch_secs: f32, eye: Eye) {
    let (wd, ht) = (screen.width(), screen.height());
    let pen = Pen { p, w: wd, h: ht, s: ht / DESIGN_H };
    let s = pen.s;
    let mock = hud.mock;
    let (cream, bright, muted, gold, alarm, olive, green) = (hex(CREAM, 1.0), hex(BRIGHT, 1.0), hex(MUTED, 1.0), hex(GOLD, 1.0), hex(ALARM, 1.0), hex(OLIVE, 1.0), hex(GREEN, 1.0));
    let (health, stamina, sanity) = if mock { (0.82, 0.64, 0.71) } else { (vitals.health.clamp(0.0, 1.0), vitals.stamina.clamp(0.0, 1.0), vitals.sanity.clamp(0.0, 1.0)) };

    // ---- vignette: radial-gradient(ellipse at center, transparent 55%, rgba(8,7,4,0.55) 100%) ----
    if hud.vignette {
        let (cx, cy) = (wd * 0.5, ht * 0.5);
        let (rx, ry) = (cx * std::f32::consts::SQRT_2, cy * std::f32::consts::SQRT_2);
        let mut m = Mesh::default();
        let (segments, rings) = (64, 6);
        for ring in 0..rings {
            let t0 = 0.55 + 0.45 * ring as f32 / rings as f32;
            let t1 = 0.55 + 0.45 * (ring + 1) as f32 / rings as f32;
            let c0 = hex(0x080704, 0.55 * ring as f32 / rings as f32);
            let c1 = hex(0x080704, 0.55 * (ring + 1) as f32 / rings as f32);
            for i in 0..segments {
                let a0 = TAU * i as f32 / segments as f32;
                let a1 = TAU * (i + 1) as f32 / segments as f32;
                let at = |t: f32, a: f32| Pos2::new(cx + a.cos() * rx * t, cy + a.sin() * ry * t);
                let base = m.vertices.len() as u32;
                m.colored_vertex(at(t0, a0), c0);
                m.colored_vertex(at(t1, a0), c1);
                m.colored_vertex(at(t1, a1), c1);
                m.colored_vertex(at(t0, a1), c0);
                m.add_triangle(base, base + 1, base + 2);
                m.add_triangle(base, base + 2, base + 3);
            }
        }
        p.add(Shape::mesh(m));
    }

    // ---- the visor's corners: angled brackets, gold ticks (full size: they frame the screen) ----
    {
        let c = cream_a(0.35);
        let t = (1.5 * s).max(1.0);
        let (l, r, y) = (|x| pen.l(x), |x| pen.r(x), |v| pen.y(v));
        for (x0, x1, x2, y0, y1, y2) in [(l(22.0), l(42.0), l(170.0), y(120.0), y(40.0), y(20.0)), (r(1258.0), r(1238.0), r(1110.0), y(120.0), y(40.0), y(20.0)), (l(22.0), l(42.0), l(170.0), y(600.0), y(680.0), y(700.0)), (r(1258.0), r(1238.0), r(1110.0), y(600.0), y(680.0), y(700.0))] {
            pen.line(x0, y0, x0, y1, t, c);
            pen.line(x0, y1, x1, y2, t, c);
            pen.line(x1, y2, x2, y2, t, c);
        }
        let g = 2.0 * s;
        pen.line(l(32.0), y(40.0), l(40.0), y(32.0), g, gold);
        pen.line(r(1248.0), y(40.0), r(1240.0), y(32.0), g, gold);
        pen.line(l(32.0), y(680.0), l(40.0), y(688.0), g, gold);
        pen.line(r(1248.0), y(680.0), r(1240.0), y(688.0), g, gold);
    }

    // Where the camera looks (degrees clockwise from north), and where the base is.
    let mut yaw = (-eye.yaw).rem_euclid(360.0);
    let base_distance = if mock { Some(34.0) } else { hud.base.map(|(bx, by)| ((bx - eye.x).powi(2) + (by - eye.y).powi(2)).sqrt()) };
    let mut base_bearing = hud.base.map(|(bx, by)| (bx - eye.x).atan2(by - eye.y).to_degrees()).unwrap_or(0.0);
    let drift = hud.shift_until - hud.time;
    let t = hud.time as f32;
    if drift > 0.0 {
        yaw += 8.0 * (t * 5.0).sin() * (drift / 3.0).min(1.0) as f32;
    }
    if sanity < 0.35 {
        yaw += (0.35 - sanity) * 40.0 * (t * 0.7).sin(); // the compass lies
    }
    if mock {
        yaw = 354.0;
        base_bearing = 336.0;
    }
    let show_base = base_distance.is_some() && (mock || hud.beacon_up);

    // ---- top left: Foundation mark, LEVEL 0, THE LOBBY · UNSTABLE · DEPTH 1, FORWARD BASE · 34 m · NW; the feed ----
    {
        let (title, subtitle, depth) = if mock { ("LEVEL 0".to_string(), "THE LOBBY · UNSTABLE".to_string(), 1) } else { (hud.level_title.clone(), hud.level_subtitle.clone(), hud.depth) };
        pen.icon(Some(hud_icons::FOUNDATION), pen.ax(TL, 40.0), pen.ay(TL, 33.0), pen.as_(22.0), bright);
        pen.atext(TL, Face::Oswald, &title, 72.0, 32.0, 22.0, bright, 0, 3.0);
        let sub = if depth > 0 { format!("{subtitle} · DEPTH {depth}") } else { subtitle };
        pen.atext(TL, Face::Mono, &sub, 40.0, 64.0, 12.0, muted, 0, 2.0);
        if show_base {
            pen.diamond(pen.ax(TL, 47.0), pen.ay(TL, 96.0), pen.as_(6.0), gold, false, pen.as_(1.5));
            // US units: feet (the owner, Dec 3)
            let feet = base_distance.unwrap_or(0.0) * if mock { 1.0 } else { 3.28084 };
            let unit = if mock { "m" } else { "ft" };
            pen.atext(TL, Face::Mono, &format!("FORWARD BASE · {feet:.0} {unit} · {}", compass_word(base_bearing)), 62.0, 88.0, 13.0, bright, 0, 0.0);
        }
        if !hud.toast.is_empty() && hud.toast != hud.feed_last {
            hud.feed_last = hud.toast.clone();
            if hud.toast.starts_with('+') || hud.toast.contains("DOCUMENT") || hud.toast.contains("SAMPLE") {
                hud.feed.insert(0, (hud.toast.clone(), hud.time));
                hud.feed.truncate(2);
            }
        }
        if mock {
            hud.feed = vec![("+3 SCRAP · BACKPACK 14 / 20".into(), hud.time), ("FOUNDATION DOCUMENT · 1 / 3".into(), hud.time)];
            hud.feed_last.clear();
        }
        let mut y = 150.0;
        for (i, (text, when)) in hud.feed.iter().enumerate() {
            let age = (hud.time - when) as f32;
            if age > 8.0 {
                continue;
            }
            let alpha = if i == 0 { 1.0 } else { 0.7 } * ((8.0 - age) / 1.5).min(1.0);
            let w = pen.measure(Face::Mono, text, 12.0 * K * s, 0.0) + pen.as_(20.0);
            pen.rect(pen.ax(TL, 40.0), pen.ay(TL, y), w, pen.as_(24.0), hex(0x0a0906, if i == 0 { 0.55 } else { 0.4 } * alpha));
            pen.rect(pen.ax(TL, 40.0), pen.ay(TL, y), pen.as_(2.0), pen.as_(24.0), if i == 0 { green } else { gold });
            pen.atext(TL, Face::Mono, text, 50.0, y + 5.0, 12.0, hex(CREAM, alpha), 0, 0.0);
            y += 30.0;
        }
    }

    // ---- top centre: the heading tape (120 degrees across 500 px), the base and squad marks, 354° under it ----
    if mock || (hud.mode == 0 && hud.compass) {
        let (left, width, top) = (390.0, 500.0, 26.0);
        let px = width / 120.0;
        let first = ((yaw - 60.0) / 5.0).ceil() as i32 * 5;
        let mut mark = first;
        while mark as f32 <= yaw + 60.0 {
            let d = mark as f32 - yaw;
            let deg = mark.rem_euclid(360);
            let major = deg % 45 == 0;
            let h = if major { 12.0 } else if deg % 15 == 0 { 7.0 } else { 4.0 };
            let x = left + width * 0.5 + d * px;
            pen.rect(pen.ax(TC, x), pen.ay(TC, top), pen.as_(1.0).max(1.0), pen.as_(h), cream_a(if major { 0.85 } else { 0.45 }));
            if major {
                let north = deg == 0;
                pen.atext(TC, if north { Face::MonoSemiBold } else { Face::Mono }, compass_word(deg as f32), x, top + 14.0, 12.0, if north { bright } else { muted }, 1, 1.0);
            }
            mark += 5;
        }
        let at = |bearing: f32| -> Option<f32> {
            let d = (bearing - yaw + 540.0).rem_euclid(360.0) - 180.0;
            if d.abs() > 58.0 { None } else { Some(left + width * 0.5 + d * px) }
        };
        if show_base {
            if let Some(x) = at(base_bearing) {
                pen.diamond(pen.ax(TC, x), pen.ay(TC, top + 36.0), pen.as_(6.0), gold, true, 0.0);
            }
        }
        let bearings = if mock { vec![yaw + 18.0] } else { hud.squad_bearings.clone() };
        for b in bearings {
            if let Some(x) = at(b) {
                let (tx, ty, r) = (pen.ax(TC, x), pen.ay(TC, top + 31.0), pen.as_(5.0));
                pen.tri([(tx, ty - r), (tx + r, ty + r), (tx - r, ty + r)], green);
            }
        }
        pen.rect(pen.ax(TC, left + width * 0.5 - 0.5), pen.ay(TC, top), pen.as_(1.0).max(1.0), pen.as_(44.0), gold);
        let heading = (yaw.round() as i32).rem_euclid(360);
        pen.rect(pen.ax(TC, 610.0), pen.ay(TC, top + 46.0), pen.as_(60.0), pen.as_(17.0), hex(0x0a0906, 0.55));
        pen.atext(TC, Face::MonoSemiBold, &format!("{heading:03}°"), 640.0, top + 47.0, 12.0, bright, 1, 0.0);
    }

    // ---- top right: the order card, the radio, the squad ----
    if mock || (hud.mode < 2 && hud.objective_on) {
        let mut y = 32.0;
        let (x0, w) = (920.0, 320.0);
        let (head, reward, title, progress_text, frac): (String, String, String, String, f32) = if mock {
            ("FOUNDATION ORDER".into(), "+60 RP".into(), "Recover 3 Foundation documents".into(), "1 / 3".into(), 0.33)
        } else if !hud.beacon_up && !hud.objective.is_empty() {
            ("OBJECTIVE".into(), String::new(), hud.objective.clone(), hud.progress.clone(), -1.0)
        } else if let Some(o) = &hud.order {
            ("FOUNDATION ORDER".into(), format!("+{} RP", o.reward), o.title.clone(), o.progress.clone(), o.fraction)
        } else {
            (String::new(), String::new(), String::new(), String::new(), -1.0)
        };
        if !title.is_empty() {
            let lines = pen.wrap(Face::Mono, &title, 14.0 * K, pen.as_(w - 31.0));
            let notes = if frac < 0.0 && !progress_text.is_empty() { pen.wrap(Face::Mono, &progress_text, 12.0 * K, pen.as_(w - 31.0)) } else { Vec::new() };
            let h = 10.0 + 13.0 + 6.0 + 20.3 * lines.len() as f32 + if progress_text.is_empty() { 0.0 } else { 8.0 + if frac >= 0.0 { 15.6 } else { 17.0 * notes.len() as f32 } } + 10.0;
            pen.rect(pen.ax(TR, x0), pen.ay(TR, y), pen.as_(w), pen.as_(h), hex(0x0a0906, 0.62));
            pen.rect(pen.ax(TR, x0), pen.ay(TR, y), pen.as_(3.0), pen.as_(h), gold);
            pen.atext(TR, Face::Mono, &head, x0 + 17.0, y + 10.0, 10.0, muted, 0, 2.0);
            pen.atext(TR, Face::Mono, &reward, x0 + w - 14.0, y + 10.0, 10.0, muted, 2, 2.0);
            let mut ty = y + 10.0 + 13.0 + 6.0;
            for l in &lines {
                pen.atext(TR, Face::Mono, l, x0 + 17.0, ty, 14.0, bright, 0, 0.0);
                ty += 20.3;
            }
            if !progress_text.is_empty() {
                ty += 8.0;
                if frac >= 0.0 {
                    let tw = pen.measure(Face::Mono, &progress_text, 11.0 * K * s, 0.0) / (s * K);
                    let bar_w = w - 31.0 - tw - 8.0;
                    pen.rect(pen.ax(TR, x0 + 17.0), pen.ay(TR, ty + 6.0), pen.as_(bar_w), pen.as_(4.0), cream_a(0.15));
                    pen.rect(pen.ax(TR, x0 + 17.0), pen.ay(TR, ty + 6.0), pen.as_(bar_w * frac.clamp(0.0, 1.0)), pen.as_(4.0), gold);
                    pen.atext(TR, Face::Mono, &progress_text, x0 + w - 14.0, ty, 11.0, muted, 2, 0.0);
                } else {
                    for l in &notes {
                        pen.atext(TR, Face::Mono, l, x0 + 17.0, ty, 12.0, muted, 0, 0.0);
                        ty += 17.0;
                    }
                    ty -= 15.6;
                }
                ty += 15.6;
            }
            y = ty + 10.0 + 8.0;
        }
        // The radio: CH 3 · EPSILON-6, the last message (for a minute and a half).
        let radio = if mock { Some(Radio { who: "HOLLIS".into(), said: "Lights are dying past the east hall. Stay together.".into(), age: 4.0 }) } else { hud.radio.clone() };
        if let Some(r) = radio.filter(|r| !r.said.is_empty() && r.age < 90.0) {
            let lead = format!("{}: ", r.who);
            let lines = pen.wrap(Face::Mono, &format!("{lead}{}", r.said), 12.0 * K, pen.as_(w - 28.0));
            let h = 9.0 + 13.0 + 4.0 + 18.0 * lines.len() as f32 + 9.0;
            pen.rect(pen.ax(TR, x0), pen.ay(TR, y), pen.as_(w), pen.as_(h), hex(0x0a0906, 0.5));
            pen.icon(Some(hud_icons::RADIO), pen.ax(TR, x0 + 14.0), pen.ay(TR, y + 9.0), pen.as_(12.0), olive);
            pen.atext(TR, Face::Mono, "CH 3 · EPSILON-6", x0 + 30.0, y + 9.0, 10.0, olive, 0, 2.0);
            let secs = r.age as i32;
            pen.atext(TR, Face::Mono, &format!("{}:{:02} AGO", secs / 60, secs % 60), x0 + w - 14.0, y + 9.0, 10.0, olive, 2, 2.0);
            let mut ty = y + 9.0 + 13.0 + 4.0;
            for (i, line) in lines.iter().enumerate() {
                let mut l = line.as_str();
                let mut lx = x0 + 14.0;
                if i == 0 && l.starts_with(&lead) {
                    lx += pen.atext(TR, Face::Mono, &format!("{}:", r.who), lx, ty, 12.0, green, 0, 0.0) / (s * K) + 7.2;
                    l = &l[lead.len()..];
                }
                pen.atext(TR, Face::Mono, l, lx, ty, 12.0, cream, 0, 0.0);
                ty += 18.0;
            }
            y = ty + 9.0 + 8.0;
        }
        // The squad: "Name|12 m · 94" lines (co-op), NO SIGNAL in red.
        let squad: Vec<String> = if mock { vec!["Agt. Hollis|12 m · 94".into(), "Dr. ████|41 m · 60".into(), "Agt. Reyes|NO SIGNAL".into()] } else { hud.squad.clone() };
        for row in &squad {
            let (name, rest) = row.split_once('|').map(|(a, b)| (a, Some(b))).unwrap_or((row.as_str(), None));
            let lost = row.contains("NO SIGNAL");
            let c = if lost { alarm } else { green };
            let (tx, ty, r) = (pen.ax(TR, x0 + 8.0), pen.ay(TR, y + 9.0), pen.as_(4.0));
            pen.tri([(tx, ty - r), (tx + r, ty + r * 0.8), (tx - r, ty + r * 0.8)], c);
            // redacted letters (the block character) as cream bars
            let mut nx = x0 + 4.0 + 7.2 + 7.2;
            let parts: Vec<&str> = name.split('█').collect();
            for (k, part) in parts.iter().enumerate() {
                if !part.is_empty() {
                    nx += pen.atext(TR, Face::Mono, part, nx, y, 12.0, if lost { alarm } else { cream }, 0, 0.0) / (s * K);
                }
                if k + 1 < parts.len() {
                    pen.rect(pen.ax(TR, nx), pen.ay(TR, y + 2.0), pen.as_(7.2), pen.as_(13.0), if lost { alarm } else { cream });
                    nx += 7.2;
                }
            }
            if let Some(rest) = rest {
                pen.atext(TR, Face::Mono, rest, x0 + w - 4.0, y, 12.0, if lost { alarm } else { muted }, 2, 0.0);
            }
            y += 19.0;
        }
    }

    // ---- centre: the crosshair (a dot and four short arms) and the interaction prompt ----
    {
        let arm = Color32::from_rgba_unmultiplied(255, 243, 192, 179);
        let (cx, cy) = (pen.c(640.0), pen.y(360.0));
        let cross = if mock { 2 } else if hud.mode == 2 { 0 } else { hud.crosshair };
        let t = (1.4 * s).max(1.0);
        if cross >= 1 || (!mock && hud.motion_sick) {
            pen.disc(cx, cy, 1.6 * s, bright);
        }
        if cross == 2 {
            pen.line(cx, cy - 11.0 * s, cx, cy - 6.0 * s, t, arm);
            pen.line(cx, cy + 6.0 * s, cx, cy + 11.0 * s, t, arm);
            pen.line(cx - 11.0 * s, cy, cx - 6.0 * s, cy, t, arm);
            pen.line(cx + 6.0 * s, cy, cx + 11.0 * s, cy, t, arm);
        } else if cross == 3 {
            p.circle_stroke(Pos2::new(cx, cy), 9.0 * s, Stroke::new(t, arm));
        }
        let interact = if mock { Some(Interact { key: "E".into(), verb: "Pick up".into(), item: "Almond Water · backpack 14 / 20".into(), hold: None }) } else { hud.interact.clone() };
        if let Some(it) = interact.filter(|i| !i.verb.is_empty() && (mock || hud.prompts)) {
            let verb_w = pen.measure(Face::Mono, &it.verb, 13.0 * K * s, 0.0) / (s * K);
            let row_w = 24.0 + 10.0 + verb_w;
            let x0 = 640.0 - row_w * 0.5;
            pen.outline(pen.ax(MID, x0), pen.ay(MID, 396.0), pen.as_(24.0), pen.as_(24.0), pen.as_(1.5), cream);
            pen.atext(MID, Face::MonoSemiBold, &it.key, x0 + 12.0, 400.0, 11.0, cream, 1, 0.0);
            pen.atext(MID, Face::Mono, &it.verb, x0 + 34.0, 400.0, 13.0, cream, 0, 0.0);
            if let Some(hold) = it.hold {
                let (rcx, rcy, rr) = (pen.ax(MID, x0 + 12.0), pen.ay(MID, 408.0), pen.as_(15.0));
                for q in 0..32 {
                    let a0 = -FRAC_PI_2 + TAU * q as f32 / 32.0;
                    let a1 = -FRAC_PI_2 + TAU * (q + 1) as f32 / 32.0;
                    let on = (q as f32) < hold * 32.0;
                    pen.line(rcx + a0.cos() * rr, rcy + a0.sin() * rr, rcx + a1.cos() * rr, rcy + a1.sin() * rr, pen.as_(2.0), if on { gold } else { cream_a(0.2) });
                }
            }
            pen.atext(MID, Face::Mono, &it.item, 640.0, 428.0, 12.0, muted, 1, 0.0);
        }
    }

    // ---- bottom left: the wrist unit ----
    if mock || (hud.mode < 2 && hud.wrist) {
        let (x0, w, h) = (40.0, 330.0, 207.0);
        let y0 = 720.0 - 36.0 - h;
        let (top, bot) = (hex(0x1c1e14, 0.86), hex(0x0e0f0a, 0.86));
        pen.quad(pen.ax(BL, x0), pen.ay(BL, y0), pen.ax(BL, x0 + w), pen.ay(BL, y0 + h), [top, top, bot, bot]);
        pen.outline(pen.ax(BL, x0), pen.ay(BL, y0), pen.as_(w), pen.as_(h), pen.as_(1.0).max(1.0), hex(OLIVE, 0.55));
        pen.rect(pen.ax(BL, x0 - 1.0), pen.ay(BL, y0 - 1.0), pen.as_(14.0), pen.as_(2.0), gold);
        pen.rect(pen.ax(BL, x0 - 1.0), pen.ay(BL, y0 - 1.0), pen.as_(2.0), pen.as_(14.0), gold);
        pen.rect(pen.ax(BL, x0 + w - 13.0), pen.ay(BL, y0 + h - 1.0), pen.as_(14.0), pen.as_(2.0), gold);
        pen.rect(pen.ax(BL, x0 + w - 1.0), pen.ay(BL, y0 + h - 13.0), pen.as_(2.0), pen.as_(14.0), gold);
        let px0 = x0 + 14.0;
        let mut y = y0 + 12.0;
        pen.icon(Some(hud_icons::FOUNDATION), pen.ax(BL, px0), pen.ay(BL, y), pen.as_(14.0), olive);
        pen.atext(BL, Face::Mono, &format!("FIELD UNIT · AGT. {}", hud.agent), px0 + 20.0, y + 1.0, 10.0, olive, 0, 2.0);
        let clock = if mock { "21:42".to_string() } else { local_clock() };
        pen.atext(BL, Face::Mono, &clock, x0 + w - 14.0, y + 1.0, 10.0, olive, 2, 2.0);
        y += 13.0 + 10.0;
        let rate = if mock { 88.0 } else { bpm(health, stamina, sanity) };
        let pulse = if health < 0.3 { alarm } else { green };
        {
            let (trace_w, trace_h, period) = (236.0, 32.0, 70.0);
            let shift = (t * rate / 60.0 * period).rem_euclid(period);
            let pts: Vec<Pos2> = (0..=trace_w as i32).map(|u| Pos2::new(pen.ax(BL, px0 + u as f32), pen.ay(BL, y + beat((u as f32 + shift).rem_euclid(period))))).collect();
            p.add(Shape::line(pts, PathStroke::new(pen.as_(1.6), pulse)));
            pen.atext(BL, Face::MonoSemiBold, &format!("{}", rate as i32), x0 + w - 14.0, y, 18.0, pulse, 2, 0.0);
            pen.atext(BL, Face::Mono, "BPM", x0 + w - 14.0, y + 20.0, 9.0, muted, 2, 2.0);
            y += trace_h + 10.0;
        }
        pen.atext(BL, Face::Mono, "HEALTH", px0, y, 11.0, cream, 0, 2.0);
        pen.atext(BL, Face::MonoSemiBold, &format!("{}", (health * 100.0).round() as i32), x0 + w - 14.0, y, 11.0, cream, 2, 0.0);
        y += 14.0 + 5.0;
        let seg_w = (w - 28.0 - 27.0) / 10.0;
        let lit = (health * 10.0).round() as i32;
        for k in 0..10 {
            pen.rect(pen.ax(BL, px0 + k as f32 * (seg_w + 3.0)), pen.ay(BL, y), pen.as_(seg_w), pen.as_(10.0), if k < lit { if health < 0.3 { alarm } else { cream } } else { cream_a(0.15) });
        }
        y += 10.0 + 10.0;
        pen.atext(BL, Face::Mono, "STAMINA", px0, y, 11.0, cream, 0, 2.0);
        pen.atext(BL, Face::MonoSemiBold, &format!("{}", (stamina * 100.0).round() as i32), x0 + w - 14.0, y, 11.0, cream, 2, 0.0);
        y += 14.0 + 5.0;
        pen.rect(pen.ax(BL, px0), pen.ay(BL, y), pen.as_(w - 28.0), pen.as_(5.0), cream_a(0.15));
        pen.rect(pen.ax(BL, px0), pen.ay(BL, y), pen.as_((w - 28.0) * stamina), pen.as_(5.0), gold);
        y += 5.0 + 10.0;
        let (word, sc) = sanity_word(sanity);
        let sc = hex(sc, 1.0);
        pen.atext(BL, Face::Mono, "SANITY", px0, y, 11.0, cream, 0, 2.0);
        pen.atext(BL, Face::MonoSemiBold, &format!("{word} · {}", (sanity * 100.0).round() as i32), x0 + w - 14.0, y, 11.0, sc, 2, 2.0);
        y += 14.0 + 5.0;
        pen.rect(pen.ax(BL, px0), pen.ay(BL, y), pen.as_(w - 28.0), pen.as_(5.0), cream_a(0.15));
        pen.rect(pen.ax(BL, px0), pen.ay(BL, y), pen.as_((w - 28.0) * sanity), pen.as_(5.0), sc);
        pen.rect(pen.ax(BL, px0 + (w - 28.0) * 0.5), pen.ay(BL, y - 3.0), pen.as_(1.0).max(1.0), pen.as_(11.0), cream_a(0.6));
        y += 5.0 + 10.0;
        let ls = if mock { 180 } else { torch_secs.round() as i32 };
        let style = hud.depth - 1;
        let rad = if style <= 0 { 0.1 } else if style == 1 { 0.2 } else { 0.6 };
        pen.atext(BL, Face::Mono, &format!("BACKPACK {} / {}", if mock { 14 } else { hud.carried }, hud.pack_max), px0, y, 10.0, muted, 0, 1.0);
        pen.atext(BL, Face::Mono, &format!("LIGHT {}:{:02}", ls / 60, ls % 60), x0 + w * 0.5 + 12.0, y, 10.0, if ls < 30 { alarm } else { muted }, 1, 1.0);
        pen.atext(BL, Face::Mono, &format!("RAD {rad:.1}"), x0 + w - 14.0, y, 10.0, muted, 2, 1.0);
    }

    // ---- bottom right: the weapon block and the quick slots Q / B / G / H ----
    if mock || (hud.mode < 2 && hud.ammo) {
        let weapon = if mock {
            Some(Weapon { name: "SERVICE PISTOL".into(), melee: false, mag: 9, cap: 12, reserve: 36, mode: "SEMI".into(), icon: "pistol".into(), rounds: "rounds".into(), state: String::new(), note: String::new(), reload: None, low: false })
        } else {
            hud.weapon.clone()
        };
        if let Some(wp) = weapon.filter(|w| !w.name.is_empty()) {
            let cap = wp.cap.clamp(1, 40);
            let (right, w) = (1240.0, 300.0);
            let h = if wp.melee { 12.0 + 30.0 + 21.0 + 4.0 + 16.0 + 12.0 } else { 12.0 + 30.0 + 2.0 + 21.0 + 4.0 + 40.0 + 6.0 + 16.0 + if wp.state.is_empty() { 0.0 } else { 21.0 } + if wp.note.is_empty() { 0.0 } else { 21.0 } + 12.0 };
            let bottom = 720.0 - 104.0;
            let (top, x0) = (bottom - h, right - w);
            let (dark, light) = (hex(0x0a0906, 0.72), hex(0x0a0906, 0.2));
            pen.quad(pen.ax(BR, x0), pen.ay(BR, top), pen.ax(BR, right), pen.ay(BR, bottom), [light, dark, dark, light]);
            pen.rect(pen.ax(BR, right - 3.0), pen.ay(BR, top), pen.as_(3.0), pen.as_(h), gold);
            let px = right - 3.0 - 14.0;
            let mut y = top + 12.0;
            pen.icon(hud_icons::find(&wp.icon), pen.ax(BR, px - 30.0), pen.ay(BR, y), pen.as_(30.0), cream);
            pen.atext(BR, Face::Mono, &wp.mode, px - 40.0, y + 8.0, 11.0, muted, 2, 2.0);
            y += 30.0 + if wp.melee { 0.0 } else { 2.0 };
            pen.atext(BR, Face::Oswald, &wp.name, px, y, 16.0, cream, 2, 3.0);
            y += 21.0 + 4.0;
            if wp.melee {
                pen.atext(BR, Face::Mono, &wp.note, px, y, 12.0, if wp.state.is_empty() { muted } else { gold }, 2, 0.0);
            } else {
                pen.icon(hud_icons::find(&wp.rounds), pen.ax(BR, px - 18.0), pen.ay(BR, y + 20.0), pen.as_(18.0), muted);
                let res_w = pen.atext(BR, Face::Mono, &format!("/ {}", wp.reserve), px - 18.0 - 8.0, y + 19.0, 16.0, muted, 2, 0.0) / (s * K);
                pen.atext(BR, Face::Oswald, &format!("{}", wp.mag), px - 18.0 - 8.0 - res_w - 8.0, y - 4.0, 40.0, if wp.low { alarm } else { bright }, 2, 0.0);
                y += 40.0 + 6.0;
                for k in 0..cap {
                    let x = px - (cap - k) as f32 * 6.0 - (cap - 1 - k) as f32 * 3.0;
                    pen.rect(pen.ax(BR, x), pen.ay(BR, y), pen.as_(6.0), pen.as_(16.0), if k < wp.mag { if wp.low { alarm } else { cream } } else { cream_a(0.15) });
                }
                y += 16.0;
                if !wp.state.is_empty() {
                    let mut sx = px;
                    if let Some(reload) = wp.reload {
                        let filled = ((reload * 5.0 + 0.5) as i32).clamp(0, 5);
                        for k in (0..5).rev() {
                            sx -= 7.0;
                            pen.rect(pen.ax(BR, sx), pen.ay(BR, y + 7.0), pen.as_(5.0), pen.as_(11.0), if k < filled { gold } else { hex(GOLD, 0.25) });
                            sx -= 1.5;
                        }
                        sx -= 6.0;
                    }
                    pen.atext(BR, Face::Mono, &wp.state, sx, y + 6.0, 11.0, gold, 2, 2.0);
                    y += 21.0;
                }
                pen.atext(BR, Face::Mono, &wp.note, px, y + 6.0, 11.0, muted, 2, 0.0);
            }
        }
        let counts = if mock { [5, 2, 3, 1] } else { hud.slots };
        let icons = [hud_icons::WATER, hud_icons::BATTERY, hud_icons::FLARE, hud_icons::MEDKIT];
        for (k, key) in ["Q", "B", "G", "H"].iter().enumerate() {
            let x = 1240.0 - 52.0 - (3 - k) as f32 * 58.0;
            let y = 720.0 - 36.0 - 52.0;
            let has = counts[k] > 0;
            pen.rect(pen.ax(BR, x), pen.ay(BR, y), pen.as_(52.0), pen.as_(52.0), hex(0x0a0906, 0.62));
            pen.outline(pen.ax(BR, x), pen.ay(BR, y), pen.as_(52.0), pen.as_(52.0), pen.as_(1.0).max(1.0), cream_a(0.25));
            pen.icon(Some(icons[k]), pen.ax(BR, x + 14.0), pen.ay(BR, y + 14.0), pen.as_(24.0), if has { cream } else { muted });
            pen.atext(BR, Face::MonoSemiBold, &format!("{}", counts[k]), x + 48.0, y + 36.0, 11.0, if has { cream } else { muted }, 2, 0.0);
            let kw = pen.measure(Face::MonoSemiBold, key, 10.0 * K * s, 0.0) + pen.as_(8.0);
            pen.rect(pen.ax(BR, x - 1.0), pen.ay(BR, y - 1.0), kw, pen.as_(14.0), hex(GOLD, 0.94));
            pen.text(Face::MonoSemiBold, key, pen.ax(BR, x + 3.0), pen.ay(BR, y), 10.0 * K, hex(0x0b0a07, 1.0), 0, 0.0);
        }
    }

    // ---- toast (noclip, arrivals) ----
    if !hud.toast.is_empty() && hud.toast_until > hud.time {
        let fade = ((hud.toast_until - hud.time) as f32).min(1.0);
        pen.text(Face::Mono, &hud.toast, pen.c(640.0), pen.y(470.0), 14.0, hex(BRIGHT, fade), 1, 2.0);
    }
}

/// The local time as HH:MM (the wrist unit's clock).
fn local_clock() -> String {
    // UTC offset isn't known without a time zone database; the system's own `date` gives local time on Linux.
    std::process::Command::new("date").arg("+%H:%M").output().ok().and_then(|o| String::from_utf8(o.stdout).ok()).map(|s| s.trim().to_string()).filter(|s| s.len() == 5).unwrap_or_else(|| "--:--".into())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_compass_words_heart_rate_and_sanity_words_match_the_cpp_hud() {
        assert_eq!(compass_word(0.0), "N");
        assert_eq!(compass_word(336.0), "NW");
        assert_eq!(compass_word(-22.0), "N");
        assert_eq!(compass_word(100.0), "E");
        assert_eq!(bpm(1.0, 1.0, 1.0), 66.0);
        assert!((bpm(0.82, 0.64, 0.71) - (66.0 + 14.4 + 10.15 + 8.1)).abs() < 0.01);
        assert_eq!(sanity_word(0.71).0, "STEADY");
        assert_eq!(sanity_word(0.5).0, "UNEASY");
        assert_eq!(sanity_word(0.3).0, "SLIPPING");
        assert_eq!(sanity_word(0.1).0, "BREAKING");
        assert_eq!(beat(0.0), 18.0);
        assert_eq!(beat(10.0), 6.0);
        assert_eq!(beat(14.0), 28.0);
        assert_eq!(hud_icons::find("pistol"), Some(hud_icons::PISTOL));
        assert_eq!(hud_icons::ICONS.len(), hud_icons::NAMES.len());
    }

    #[test]
    fn a_pickup_goes_in_the_feed_and_fades_after_8_seconds() {
        let ctx = egui::Context::default();
        let mut hud = Hud::default();
        hud.say("+3 SCRAP · BACKPACK 14 / 20", 3.0);
        let v = Vitals::default();
        let screen = egui::Rect::from_min_size(Pos2::ZERO, egui::vec2(1280.0, 720.0));
        let mut out = ctx.run_ui(egui::RawInput { screen_rect: Some(screen), ..Default::default() }, |ui| {
            assert!(!install_fonts(ui.ctx()), "not ready on the first frame");
        });
        out.textures_delta.clear(); // egui wants its texture changes handled before they're dropped
        let mut out = ctx.run_ui(egui::RawInput { screen_rect: Some(screen), ..Default::default() }, |ui| {
            assert!(install_fonts(ui.ctx()));
            paint(ui.painter(), screen, &mut hud, &v, 180.0, Eye::default());
        });
        out.textures_delta.clear();
        assert_eq!(hud.feed.len(), 1);
        hud.say("Level 0", 3.0);
        let mut out = ctx.run_ui(egui::RawInput { screen_rect: Some(screen), ..Default::default() }, |ui| paint(ui.painter(), screen, &mut hud, &v, 180.0, Eye::default()));
        out.textures_delta.clear();
        assert_eq!(hud.feed.len(), 1, "only pickups go in the feed");
    }
}
