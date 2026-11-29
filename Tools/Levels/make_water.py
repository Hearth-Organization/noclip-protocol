"""The textures of Level 37's real water (Assets/Textures/Water): tileable, made from waves that wrap.

  pool_water_normal.png   ripples on the surface (a normal map; two surface layers scroll it two ways)
  pool_caustics.png       the light the ripples throw on the pool's bottom (white on black, its own opacity)
  ripple_normal.png       one ring of ripples spreading out (a normal map), and ripple_opacity.png where it shows
  puddle_opacity.png      one puddle: an uneven blob of standing water with a thin wet sheen round it

and the models Assets/Models/Water/RipplePatch (a flat 1 x 1 m square) the ripples are drawn on, and WaterSheet (the
same, its texture repeated 30 times) for the two sheets of moving ripples that drift over all the water near the player. The water is still
until something disturbs it: EndlessLevelComponent spreads a ripple where a drip lands or the player goes in or swims.

usage: python3 Tools/Levels/make_water.py      (numpy and Pillow)
"""
from pathlib import Path

import numpy as np
from PIL import Image

OUT = Path(__file__).resolve().parents[2] / "Assets" / "Textures" / "Water"
N = 1024


def waves(seed, count, kmin, kmax):
    """A height field of `count` wrapping waves (whole wave numbers, so it tiles)."""
    rng = np.random.default_rng(seed)
    y, x = np.mgrid[0:N, 0:N] / N * 2 * np.pi
    h = np.zeros((N, N))
    for _ in range(count):
        kx, ky = rng.integers(-kmax, kmax + 1, 2)
        k = np.hypot(kx, ky)
        if k < kmin:
            continue
        h += np.sin(kx * x + ky * y + rng.uniform(0, 2 * np.pi)) / (k ** 1.2)
    return h / np.abs(h).max()


def normal_map(h, strength):
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * strength
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * strength
    n = np.dstack((-dx, -dy, np.ones_like(h)))
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    return Image.fromarray(((n * 0.5 + 0.5) * 255).astype(np.uint8))


def caustics(seed):
    """Bright crossing filaments: where two wave fields' ridges meet, the light gathers."""
    a, b = waves(seed, 60, 3, 9), waves(seed + 1, 60, 3, 9)
    c = (1 - np.abs(a)) ** 6 + (1 - np.abs(b)) ** 6
    c = np.clip(c / c.max() * 1.4, 0, 1) ** 1.5
    return Image.fromarray((c * 255).astype(np.uint8))


def ripple():
    """Rings that are highest a little in from the edge and die away inward, gone at the rim (the patch's edge)."""
    y, x = (np.mgrid[0:N, 0:N] + 0.5) / N * 2 - 1
    r = np.hypot(x, y)
    env = np.clip((r - 0.35) / 0.5, 0, 1) * np.clip((1.0 - r) / 0.12, 0, 1)
    h = np.sin(r * 2 * np.pi * 5.0) * env
    return normal_map(h, 10.0), Image.fromarray((np.clip(env * 1.4, 0, 1) * 255).astype(np.uint8))


def puddles(seed):
    """One puddle: a round-ish blob with a wavy edge (low places hold the water), a thin sheen round it."""
    y, x = (np.mgrid[0:N, 0:N] + 0.5) / N * 2 - 1
    h = 1.0 - np.hypot(x, y) * 1.25 + waves(seed, 90, 1, 6) * 0.3
    water = np.clip((h - 0.25) / 0.06, 0, 1)
    sheen = np.clip((h - 0.1) / 0.15, 0, 1) * 0.35
    return Image.fromarray((np.maximum(water, sheen) * 255).astype(np.uint8))


def patch():
    import make_fields as F
    F.OUT = OUT.parents[1] / "Models" / "Water"
    F.OUT.mkdir(parents=True, exist_ok=True)
    v, f, u = [], [], []
    F.quad([(-0.5, -0.5, 0.0), (0.5, -0.5, 0.0), (0.5, 0.5, 0.0), (-0.5, 0.5, 0.0)], v, f, u, [(0, 0), (1, 0), (1, 1), (0, 1)])
    F.export("RipplePatch", v, f, u)
    # the moving sheet: 1 x 1 m, its texture repeated 30 times across (scaled to 60 m, a 2 m tile)
    v, f, u = [], [], []
    F.quad([(-0.5, -0.5, 0.0), (0.5, -0.5, 0.0), (0.5, 0.5, 0.0), (-0.5, 0.5, 0.0)], v, f, u, [(0, 0), (30, 0), (30, 30), (0, 30)])
    F.export("WaterSheet", v, f, u)


if __name__ == "__main__":
    import sys
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    OUT.mkdir(parents=True, exist_ok=True)
    n, o = ripple()
    n.save(OUT / "ripple_normal.png")
    o.save(OUT / "ripple_opacity.png")
    puddles(41).save(OUT / "puddle_opacity.png")
    patch()
    normal_map(waves(37, 120, 2, 24) * 0.6 + waves(38, 80, 12, 40) * 0.4, 12.0).save(OUT / "pool_water_normal.png")
    caustics(39).save(OUT / "pool_caustics.png")
    print("wrote", OUT)
