//! The Rust side of the parity test: prints the same lines as tests/cpp/dump.cpp for tests/cases.txt.
use noclip_level::*;
use std::fmt::Write;

fn b(o: &mut String, t: &str, x: &Box3) {
    let _ = writeln!(o, "{t} {:.4} {:.4} {:.4} {:.4} {:.4} {:.4}", x.cx, x.cy, x.cz, x.sx, x.sy, x.sz);
}

fn main() {
    let path = std::env::args().nth(1).unwrap_or_else(|| "tests/cases.txt".into());
    let text = std::fs::read_to_string(&path).expect("cases");
    let mut o = String::new();
    for line in text.lines() {
        if line.is_empty() || line.starts_with('#') {
            continue;
        }
        let f: Vec<&str> = line.split_whitespace().collect();
        let seed: u64 = f[0].parse().unwrap();
        let n = |i: usize| -> i32 { f[i].parse().unwrap() };
        let (style, catalog, layout_kind, light) = (n(1), n(2), n(3), n(4));
        let mut s = Settings { seed, ..Default::default() };
        if catalog >= 0 {
            apply_catalog(&mut s, catalog, layout_kind, light);
        } else {
            s.style = style;
            apply_style(&mut s);
        }
        let _ = writeln!(o, "case {seed} {style} {catalog} {layout_kind} {light}");
        let p = spawn_point(&s);
        let _ = writeln!(o, "spawn {:.4} {:.4} {:.4}", p.x, p.y, p.z);
        for i in -3..=3 {
            let _ = writeln!(o, "dark {:.4}", dark_zone_value(&s, i * 5, -i * 3 + 1));
        }
        for (x, y) in [(2.0f32, 2.0f32), (-7.5, 13.0), (31.0, -18.0), (10.0, 6.0)] {
            let _ = writeln!(o, "yaw {:.4}", openest_yaw(&s, x, y));
        }
        for shift in [0, 3] {
            for cx in -2..=2 {
                for cy in -2..=2 {
                    let l = generate_chunk(&s, cx, cy, shift);
                    let _ = writeln!(o, "chunk {cx} {cy} {shift} slabs {}", l.has_slabs as i32);
                    b(&mut o, "floor", &l.floor);
                    b(&mut o, "ceiling", &l.ceiling);
                    for (t, v) in [("wall", &l.walls), ("pillar", &l.pillars), ("prop", &l.props), ("floorpart", &l.floor_parts), ("frame", &l.frames), ("void", &l.voids), ("screen", &l.screens)] {
                        for x in v.iter() {
                            b(&mut o, t, x);
                        }
                    }
                    for x in &l.lights {
                        let _ = writeln!(o, "light {:.4} {:.4} {:.4} {}", x.position.x, x.position.y, x.position.z, x.state as i32);
                    }
                    for d in &l.decals {
                        let _ = writeln!(o, "decal {:.4} {:.4} {:.4} {:.4} {}", d.position.x, d.position.y, d.yaw_radians, d.size, d.kind as i32);
                    }
                    for p in &l.noclip_spots {
                        let _ = writeln!(o, "noclip {:.4} {:.4} {:.4}", p.x, p.y, p.z);
                    }
                    for e in &l.exits {
                        let _ = writeln!(o, "exit {:.4} {:.4} {:.4} {} {:.4} {:.4}", e.at.x, e.at.y, e.yaw, e.kind, e.half_x, e.half_y);
                    }
                    for p in &l.pickups {
                        let _ = writeln!(o, "pickup {:.4} {:.4} {} {}", p.at.x, p.at.y, p.kind, p.index);
                    }
                    for c in &l.clutter {
                        let _ = writeln!(o, "clutter {:.4} {:.4} {:.4} {}", c.at.x, c.at.y, c.yaw, c.kind);
                    }
                }
            }
        }
    }
    print!("{o}");
}
