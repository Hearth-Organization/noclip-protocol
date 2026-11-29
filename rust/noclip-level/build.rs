//! The clutter catalog comes from the game's one copy (Gem/Source/Level/ClutterCatalog.h), read here at build time,
//! so adding a prop there adds it to the Rust levels too.

use std::fmt::Write;

fn main() {
    let header = concat!(env!("CARGO_MANIFEST_DIR"), "/../../Gem/Source/Level/ClutterCatalog.h");
    println!("cargo:rerun-if-changed={header}");
    let text = std::fs::read_to_string(header).expect("ClutterCatalog.h");
    let num = |s: &str| s.trim().trim_end_matches('f').to_string() + if s.contains('.') { "" } else { "" };
    let mut out = String::new();
    // Kinds: { "Name", Place::Wall, w, d, h, { a, b, c }, true },
    let kinds_at = text.find("Kinds[KindCount] = {").expect("Kinds");
    let scenes_at = text.find("Scenes[SceneCount] = {").expect("Scenes");
    let mut kinds = Vec::new();
    for line in text[kinds_at..scenes_at].lines() {
        let l = line.trim();
        if !l.starts_with("{ \"") {
            continue;
        }
        let name = l.split('"').nth(1).unwrap();
        let rest = l.split('"').nth(2).unwrap();
        let place = rest.split("Place::").nth(1).unwrap().split(',').next().unwrap();
        let after = rest.split_once(&format!("Place::{place},")).unwrap().1;
        let (dims, tail) = after.split_once('{').unwrap();
        let d: Vec<&str> = dims.split(',').map(str::trim).filter(|s| !s.is_empty()).collect();
        let (w, tail2) = tail.split_once('}').unwrap();
        let weights: Vec<String> = w.split(',').map(|s| s.trim().to_string()).collect();
        let blocks = tail2.contains("true");
        kinds.push(format!(
            "    Kind {{ name: {name:?}, place: Place::{place}, width: {}f32, depth: {}f32, height: {}f32, weight: [{}], blocks: {blocks} }},",
            num(d[0]), num(d[1]), num(d[2]), weights.join(", ")
        ));
    }
    let mut scenes = Vec::new();
    for line in text[scenes_at..].lines() {
        let l = line.trim();
        if !l.starts_with("{ \"") {
            continue;
        }
        let name = l.split('"').nth(1).unwrap();
        let rest = l.split('"').nth(2).unwrap();
        let (w, tail) = rest.split_once('{').unwrap().1.split_once('}').unwrap();
        let _ = w;
        let weights: Vec<String> = rest.split_once('{').unwrap().1.split_once('}').unwrap().0.split(',').map(|s| s.trim().to_string()).collect();
        let tail = tail.trim_start_matches(',').trim();
        let (count, pieces) = tail.split_once(',').unwrap();
        let mut ps = Vec::new();
        for p in pieces.split("{ ").skip(1) {
            let p = p.split('}').next().unwrap();
            let v: Vec<&str> = p.split(',').map(str::trim).filter(|s| !s.is_empty()).collect();
            if v.len() == 4 {
                ps.push(format!("ScenePiece {{ kind: {}, x: {}f32, y: {}f32, yaw_degrees: {}f32 }}", v[0], num(v[1]), num(v[2]), num(v[3])));
            }
        }
        assert_eq!(ps.len(), count.trim().parse::<usize>().unwrap(), "scene {name}");
        scenes.push(format!("    Scene {{ name: {name:?}, weight: [{}], pieces: &[{}] }},", weights.join(", "), ps.join(", ")));
    }
    let count: usize = text.split("KindCount = ").nth(1).unwrap().split(';').next().unwrap().trim().parse().unwrap();
    assert_eq!(kinds.len(), count, "every kind read");
    writeln!(out, "pub const KINDS: &[Kind] = &[\n{}\n];", kinds.join("\n")).unwrap();
    writeln!(out, "pub const SCENES: &[Scene] = &[\n{}\n];", scenes.join("\n")).unwrap();
    std::fs::write(std::path::Path::new(&std::env::var("OUT_DIR").unwrap()).join("catalog.rs"), out).unwrap();
}
