"""Level 9's houses (the wiki's Suburbs): full-size single-storey ranch houses you can walk into, built here from
measured parts, not scanned, so every wall is where the game's collision says it is.

Each house is an exterior of painted lap siding on a concrete foundation, white trim round every window and door, a
pitched asphalt-shingle roof with eaves, and an interior of drywall rooms: living room, kitchen, hall, two bedrooms,
a bathroom and a closet (and, in the garage versions, a garage through a side door). Floors are wood, carpet or tile
by room. The front door hangs open.

  python3 Tools/Levels/make_houses.py        (Blender as a module, bpy)

Writes, per house:
  Assets/Models/Suburb/<House>/<House>_<part>.fbx   one model per material (siding, drywall, floor ...)
  Gem/Source/Level/SuburbHouses.h                   the solid boxes (walls, counters) and furniture spots, for
                                                     Level0Layout and EndlessLevelComponent
Then Tools/Levels/make_house_prefabs.py ASSETDB writes Prefabs/Suburb/<House>.prefab once the PC has processed them.

The owner, Nov 28: "bigger suburban type houses all need to be able to be entered and they need to be realistic".
Local frame: x across the front, y towards the street (the front door is on +y), z up; metres.
"""
import math
import re
from pathlib import Path

import bpy

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "Assets" / "Models" / "Suburb"
HEADER = ROOT / "Gem" / "Source" / "Level" / "SuburbHouses.h"

H = 2.7            # wall height (ceiling)
EXT = 0.22         # exterior wall thickness
INT = 0.12         # interior wall thickness
FOUND = 0.35       # foundation showing below the siding
FLOOR = 0.02       # floor top
DOOR_H = 2.1
PITCH = math.radians(26.0)
EAVE = 0.45

# One texture repeat, metres, per material (the UVs are in these units).
TILE = {"siding": 2.0, "drywall": 2.0, "floor_wood": 2.0, "floor_carpet": 1.6, "floor_tile": 1.8, "roof": 2.5,
        "concrete": 2.5, "trim": 1.0, "glass": 1.0, "front_door": 1.0, "garage_door": 1.0}
# Which shared material each part wears (Assets/Materials/Suburb/house_<name>.material).
MATERIAL = {"drywall": "drywall", "floor_wood": "wood_floor", "floor_carpet": "carpet", "floor_tile": "tile",
            "roof": "roof", "concrete": "concrete", "trim": "trim", "glass": "glass", "front_door": "front_door",
            "garage_door": "garage_door"}


class House:
    def __init__(self):
        self.parts = {}      # part -> list of (verts, faces, uvs)
        self.solids = []     # (cx, cy, cz, sx, sy, sz)
        self.walkables = []  # stair steps: physics floors only, never walls to the game's own wall check
        self.furniture = []  # (kind name, x, y, yaw[, z])

    # --- geometry -------------------------------------------------------------------------------------------
    def box(self, part, x0, y0, z0, x1, y1, z1, solid=False, fit=False):
        """An axis-aligned box. UVs: metres / TILE, projected per face (fit: 0..1 across each face, for doors)."""
        if x1 - x0 < 1e-4 or y1 - y0 < 1e-4 or z1 - z0 < 1e-4:
            return
        t = TILE.get(part, 1.0)
        v = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
        faces = [((0, 3, 2, 1), "z"), ((4, 5, 6, 7), "z"), ((0, 1, 5, 4), "y"), ((2, 3, 7, 6), "y"),
                 ((1, 2, 6, 5), "x"), ((3, 0, 4, 7), "x")]
        lo, hi = (x0, y0, z0), (x1, y1, z1)
        out = []
        for idx, axis in faces:
            uv = []
            for i in idx:
                p = v[i]
                a, b = {"z": (0, 1), "y": (0, 2), "x": (1, 2)}[axis]
                if fit:
                    uv.append(((p[a] - lo[a]) / (hi[a] - lo[a]), (p[b] - lo[b]) / (hi[b] - lo[b])))
                else:
                    uv.append((p[a] / t, p[b] / t))
            out.append((idx, uv))
        self.parts.setdefault(part, []).append((v, out))
        if solid == "walk":
            self.walkables.append(((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2, x1 - x0, y1 - y0, z1 - z0))
        elif solid:
            self.solids.append(((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2, x1 - x0, y1 - y0, z1 - z0))

    def poly(self, part, pts, uv_axes):
        """A flat polygon (roof planes, gables), UVs from two of its axes in metres."""
        t = TILE.get(part, 1.0)
        a, b = uv_axes
        uv = [(p[a] / t, p[b] / t) for p in pts]
        self.parts.setdefault(part, []).append((pts, [(tuple(range(len(pts))), uv)]))

    # --- walls ----------------------------------------------------------------------------------------------
    def wall(self, axis, at, lo, hi, openings, kind, outside=0, z0=0.0, height=H):
        """A wall along x (axis 'x', at = its y) or y (axis 'y', at = its x), from lo to hi.
        openings: (centre, width, sill, head, what) with what 'door', 'window', 'arch' or 'garage'.
        kind: 'ext' (siding outside, drywall inside; outside = +1/-1, the side the siding faces) or 'int'.
        Each piece between openings is one solid box the full thickness."""
        th = EXT if kind == "ext" else INT
        ops = sorted(openings)

        base = z0

        def piece(a0, a1, z0, z1, solid=True):
            z0, z1 = z0 + base, z1 + base
            if a1 - a0 < 1e-3 or z1 - z0 < 1e-3:
                return
            if kind == "int":
                self._slab("drywall", axis, at - th / 2, at + th / 2, a0, a1, z0, z1, solid)
                return
            # Exterior: the outer half siding (concrete below FOUND), the inner half drywall; one solid box.
            outer = (at, at + outside * th / 2) if outside > 0 else (at + outside * th / 2, at)
            inner = (at - outside * th / 2, at) if outside > 0 else (at, at - outside * th / 2)
            o0, o1 = sorted(outer)
            i0, i1 = sorted(inner)
            if z0 < FOUND:
                self._slab("concrete", axis, o0, o1, a0, a1, z0, min(z1, FOUND), False)
            if z1 > FOUND:
                self._slab("siding", axis, o0, o1, a0, a1, max(z0, FOUND), z1, False)
            self._slab("drywall", axis, i0, i1, a0, a1, z0, z1, False)
            if solid:
                self._solid(axis, at - th / 2, at + th / 2, a0, a1, z0, z1)

        cur = lo
        for (c, w, sill, head, what) in ops:
            a0, a1 = c - w / 2, c + w / 2
            piece(cur, a0, 0.0, height)
            piece(a0, a1, head, height)      # over it
            if sill > 0:
                piece(a0, a1, 0.0, sill)     # under a window
            self._casing(axis, at, th, a0, a1, sill + base, head + base, what, base)
            cur = a1
        piece(cur, hi, 0.0, height)

    def _slab(self, part, axis, t0, t1, a0, a1, z0, z1, solid):
        if axis == "x":
            self.box(part, a0, t0, z0, a1, t1, z1, solid)
        else:
            self.box(part, t0, a0, z0, t1, a1, z1, solid)

    def _solid(self, axis, t0, t1, a0, a1, z0, z1):
        if axis == "x":
            self.solids.append(((a0 + a1) / 2, (t0 + t1) / 2, (z0 + z1) / 2, a1 - a0, t1 - t0, z1 - z0))
        else:
            self.solids.append(((t0 + t1) / 2, (a0 + a1) / 2, (z0 + z1) / 2, t1 - t0, a1 - a0, z1 - z0))

    def _casing(self, axis, at, th, a0, a1, sill, head, what, base=0.0):
        """White trim round the opening, both faces; glass in a window."""
        if what == "garage":
            return
        tw, td = 0.08, 0.025   # trim width, how far it stands out
        low = sill > base + 1e-3   # a window (a sill to trim), not a door down to the floor
        for side in (-1, 1):
            f0 = at + side * th / 2
            f1 = f0 + side * td
            t0, t1 = sorted((f0, f1))
            bottom = sill - tw if low else sill
            self._slab("trim", axis, t0, t1, a0 - tw, a0, bottom, head + tw, False)
            self._slab("trim", axis, t0, t1, a1, a1 + tw, bottom, head + tw, False)
            self._slab("trim", axis, t0, t1, a0 - tw, a1 + tw, head, head + tw, False)
            if low:
                self._slab("trim", axis, t0, t1, a0 - tw, a1 + tw, sill - tw, sill, False)
        if what == "window":
            # Sash: a glass pane in the middle of the wall and a muntin bar across.
            self._slab("glass", axis, at - 0.006, at + 0.006, a0, a1, sill, head, False)
            mid = (sill + head) / 2
            self._slab("trim", axis, at - 0.02, at + 0.02, a0, a1, mid - 0.025, mid + 0.025, False)
            # Windows are solid (glass): you can't walk out through them.
            self._solid(axis, at - th / 2, at + th / 2, a0, a1, sill, head)

    # --- roof -----------------------------------------------------------------------------------------------
    def roof(self, x0, x1, y0, y1, plate=H):
        """A gable roof, ridge along x, eaves past the walls; gable ends in siding; soffits and fascia in trim.
        plate: the top of the walls it sits on."""
        top = plate + 0.08
        half = (y1 - y0) / 2 + EAVE
        rise = half * math.tan(PITCH)
        yc = (y0 + y1) / 2
        ridge = top + rise
        ex0, ex1 = x0 - EAVE, x1 + EAVE
        drop = EAVE * math.tan(PITCH)
        e = top + (EAVE - EAVE) - 0.0
        low = top - drop * 0 + 0.0
        # Eave line height (at the outer edge of the overhang): the slope carried past the wall.
        eave_z = top - drop
        th = 0.12
        for s in (-1, 1):
            edge = yc + s * half
            # Upper surface (shingles) and underside (soffit, trim): two planes of the slab.
            self.poly("roof", [(ex0, edge, eave_z + th), (ex1, edge, eave_z + th), (ex1, yc, ridge + th), (ex0, yc, ridge + th)][::(-s)],
                      (0, 1))
            self.poly("trim", [(ex0, edge, eave_z), (ex0, yc, ridge), (ex1, yc, ridge), (ex1, edge, eave_z)][::(-s)], (0, 1))
            # Fascia board along the eave.
            self.poly("trim", [(ex0, edge, eave_z), (ex1, edge, eave_z), (ex1, edge, eave_z + th), (ex0, edge, eave_z + th)][::s],
                      (0, 2))
        for x, s in ((x0, -1), (x1, 1)):
            # Gable: the triangle of wall over each end, siding outside.
            wy0, wy1 = y0, y1
            zr = top + ((y1 - y0) / 2) * math.tan(PITCH)
            pts = [(x, wy0, top), (x, wy1, top), (x, yc, zr)]
            self.poly("siding", pts if s > 0 else pts[::-1], (1, 2))
            # Rake trim at the roof's end (both sides of the slab edge).
            for side in (-1, 1):
                edge = yc + side * half
                pts = [(x + s * EAVE, edge, eave_z), (x + s * EAVE, yc, ridge), (x + s * EAVE, yc, ridge + th), (x + s * EAVE, edge, eave_z + th)]
                self.poly("trim", pts if (s * side) > 0 else pts[::-1], (1, 2))
        # The attic floor seen from below: the ceiling (drywall) over the whole house, just under the plates.
        self.box("drywall", x0 + EXT, y0 + EXT, plate - 0.04, x1 - EXT, y1 - EXT, plate, False)

    # --- export ---------------------------------------------------------------------------------------------
    def mirrored(self):
        m = House()
        for part, items in self.parts.items():
            for verts, faces in items:
                nv = [(-p[0], p[1], p[2]) for p in verts]
                nf = [(idx[::-1], uv[::-1]) for idx, uv in faces]
                m.parts.setdefault(part, []).append((nv, nf))
        m.solids = [(-cx, cy, cz, sx, sy, sz) for (cx, cy, cz, sx, sy, sz) in self.solids]
        m.walkables = [(-cx, cy, cz, sx, sy, sz) for (cx, cy, cz, sx, sy, sz) in self.walkables]
        m.furniture = [(f[0], -f[1], f[2], -f[3]) + tuple(f[4:]) for f in self.furniture]
        return m


def ranch(garage):
    """The ranch house: 13 x 9 m, living room and kitchen on one side, hall, two bedrooms, bath and closet on the
    other; with garage, a 6 m garage on the living-room end through a door off the kitchen."""
    h = House()
    W, D = 13.0, 9.0
    x0, x1, y0, y1 = -W / 2, W / 2, -D / 2, D / 2
    X0 = x0 - 6.0 if garage else x0
    # Outside walls (their outer faces on the footprint; the siding faces out).
    h.wall("x", y1 - EXT / 2, x0, x1, [(-2.4, 0.95, 0, DOOR_H, "door"), (-4.8, 1.6, 0.9, DOOR_H, "window"),
                                      (3.6, 1.3, 0.9, DOOR_H, "window")], "ext", +1)
    h.wall("x", y0 + EXT / 2, x0, x1, [(-4.6, 1.2, 1.2, DOOR_H, "window"), (-2.0, 0.9, 0, DOOR_H, "door"),
                                      (3.6, 1.3, 0.9, DOOR_H, "window")], "ext", -1)
    if garage:
        # The old end wall is now inside: drywall both sides, a door through to the garage.
        h.wall("y", x0 + EXT / 2, y0 + EXT, y1 - EXT, [(-2.4, 0.9, 0, DOOR_H, "door")], "int")
    else:
        h.wall("y", x0 + EXT / 2, y0 + EXT, y1 - EXT, [(2.2, 1.3, 0.9, DOOR_H, "window"), (-1.2, 1.0, 1.1, DOOR_H, "window")],
               "ext", -1)
    h.wall("y", x1 - EXT / 2, y0 + EXT, y1 - EXT, [(2.7, 1.2, 0.9, DOOR_H, "window"), (-3.0, 1.2, 0.9, DOOR_H, "window")],
           "ext", +1)
    # Inside walls.
    yi0, yi1 = y0 + EXT, y1 - EXT
    h.wall("y", -0.5, yi0, yi1, [(1.8, 1.0, 0, DOOR_H, "arch"), (-1.4, 0.9, 0, DOOR_H, "arch")], "int")
    h.wall("y", 0.7, yi0, yi1, [(2.4, 0.85, 0, DOOR_H, "door"), (-0.2, 0.75, 0, DOOR_H, "door"), (-3.0, 0.85, 0, DOOR_H, "door")],
           "int")
    h.wall("x", 1.0, 0.7 + INT / 2, x1 - EXT, [(5.6, 0.8, 0, DOOR_H, "door")], "int")
    h.wall("x", -1.5, 0.7 + INT / 2, x1 - EXT, [], "int")
    h.wall("y", 3.5, -1.5 + INT / 2, 1.0 - INT / 2, [], "int")
    h.wall("x", 0.0, x0 + EXT, -3.8, [], "int")   # the half wall between living room and kitchen
    # Floors by room.
    h.box("floor_wood", x0 + EXT, 0.0, 0.0, -0.5, yi1, FLOOR)           # living room
    h.box("floor_tile", x0 + EXT, yi0, 0.0, -0.5, 0.0, FLOOR)           # kitchen
    h.box("floor_wood", -0.5, yi0, 0.0, 0.7, yi1, FLOOR)                # hall
    h.box("floor_carpet", 0.7, 1.0, 0.0, x1 - EXT, yi1, FLOOR)          # front bedroom
    h.box("floor_carpet", 0.7, yi0, 0.0, x1 - EXT, -1.5, FLOOR)         # back bedroom
    h.box("floor_tile", 0.7, -1.5, 0.0, 3.5, 1.0, FLOOR)                # bathroom
    h.box("floor_carpet", 3.5, -1.5, 0.0, x1 - EXT, 1.0, FLOOR)         # closet
    # Steps at the doors: a concrete stoop at the front, a step at the back.
    h.box("concrete", -3.3, y1, 0.0, -1.5, y1 + 1.2, 0.15)
    h.box("concrete", -2.6, y0 - 0.9, 0.0, -1.4, y0, 0.12)
    # The front door, hung open into the living room.
    hinge_x, hinge_y = -2.4 + 0.475, y1 - EXT
    leaf = House()
    leaf.box("front_door", -0.9, -0.045, 0.0, 0.0, 0.0, 2.05, fit=True)
    ang = math.radians(-100.0)
    for verts, faces in leaf.parts["front_door"]:
        nv = [(hinge_x + p[0] * math.cos(ang) - p[1] * math.sin(ang), hinge_y + p[0] * math.sin(ang) + p[1] * math.cos(ang), p[2] + FLOOR)
              for p in verts]
        h.parts.setdefault("front_door", []).append((nv, faces))
    # Furniture (ClutterCatalog kinds), front facing +y at yaw 0, placed where it would really stand.
    q = math.pi / 2
    h.furniture += [
        ("Couch", x0 + EXT + 0.45, 2.1, -q), ("CoffeeTable", -4.4, 2.1, q), ("Rug", -4.4, 2.1, q),
        ("Armchair", -3.0, 3.6, math.pi), ("CrtTv", -0.5 - INT / 2 - 0.27, 3.3, q), ("FloorLamp", -6.0, 3.9, 0.0),
        ("Stove", -5.6, yi0 + 0.34, 0.0), ("KitchenCounter", -4.4, yi0 + 0.34, 0.0), ("SinkCabinet", -3.4, yi0 + 0.30, 0.0),
        ("Fridge", -6.0 if not garage else -5.9, -2.9 if not garage else -3.6, -q),
        ("KitchenTable", -3.2, -1.6, 0.0), ("KitchenChair", -3.2, -0.95, math.pi), ("KitchenChair", -3.2, -2.25, 0.0),
        ("SingleBed", x1 - EXT - 1.0, 2.9, q), ("Nightstand", x1 - EXT - 0.23, 1.6, q), ("Dresser", 0.7 + INT / 2 + 0.28, 3.6, -q),
        ("SingleBed", x1 - EXT - 1.0, -3.0, q), ("Wardrobe", 2.6, -1.5 - INT / 2 - 0.32, math.pi),
        ("ToyChest", 2.0, yi0 + 0.28, 0.0), ("TeddyBear", 4.0, -2.4, 0.6),
        ("Bathtub", 1.75, 1.0 - INT / 2 - 0.41, q), ("Toilet", 3.5 - INT / 2 - 0.35, -0.45, q),
        ("PedestalSink", 2.2, -1.5 + INT / 2 + 0.21, 0.0),
    ]
    if garage:
        gx0, gx1 = X0, x0
        h.wall("x", y1 - EXT / 2, gx0, gx1, [(gx0 + 3.0, 5.0, 0, 2.3, "garage")], "ext", +1)
        h.wall("x", y0 + EXT / 2, gx0, gx1, [(gx0 + 3.0, 1.0, 1.1, DOOR_H, "window")], "ext", -1)
        h.wall("y", gx0 + EXT / 2, y0 + EXT, y1 - EXT, [(0.0, 1.0, 1.1, DOOR_H, "window")], "ext", -1)
        h.box("concrete", gx0 + EXT, y0 + EXT, 0.0, gx1, y1 - EXT, FLOOR)
        # The garage door, rolled up under the ceiling.
        h.box("garage_door", gx0 + 0.5, y1 - 2.6, 2.32, gx0 + 5.5, y1 - 0.3, 2.37, fit=True)
        h.furniture += [("RollingToolChest", gx0 + EXT + 0.25, -2.5, -q), ("CardboardBoxes", gx0 + 3.0, yi0 + 0.31, 0.0),
                        ("TireStack", gx1 - 0.6, yi0 + 0.5, 0.0), ("Ladder", gx0 + EXT + 0.38, 1.5, -q)]
    h.roof(X0, x1, y0, y1)
    return h, (X0, x1, y0, y1)


def colonial():
    """The two-storey colonial: 11 x 8.5 m. Downstairs a hall with the stairs, living and dining rooms on one side,
    a den and the kitchen on the other; upstairs three bedrooms and a bathroom off the landing."""
    h = House()
    W, D = 11.0, 8.5
    x0, x1, y0, y1 = -W / 2, W / 2, -D / 2, D / 2
    slab0, slab1 = H, H + 0.25           # the floor between storeys
    up = slab1                           # upstairs floor level (structure)
    upf = up + FLOOR                     # upstairs floor top
    tall = slab1                         # ground-floor outside walls run up to the slab's top, so the facade is whole
    yi0, yi1 = y0 + EXT, y1 - EXT
    # Ground floor, outside.
    h.wall("x", y1 - EXT / 2, x0, x1, [(0.0, 0.95, 0, DOOR_H, "door"), (-3.6, 1.3, 0.9, DOOR_H, "window"),
                                      (3.4, 1.3, 0.9, DOOR_H, "window")], "ext", +1, height=tall)
    h.wall("x", y0 + EXT / 2, x0, x1, [(-3.6, 1.3, 0.9, DOOR_H, "window"), (2.4, 1.1, 1.2, DOOR_H, "window"),
                                      (4.2, 0.9, 0, DOOR_H, "door")], "ext", -1, height=tall)
    h.wall("y", x0 + EXT / 2, yi0, yi1, [(2.2, 1.2, 0.9, DOOR_H, "window"), (-2.2, 1.2, 0.9, DOOR_H, "window")], "ext", -1, height=tall)
    h.wall("y", x1 - EXT / 2, yi0, yi1, [(2.6, 1.2, 0.9, DOOR_H, "window"), (-2.0, 1.0, 1.2, DOOR_H, "window")], "ext", +1, height=tall)
    # Ground floor, inside.
    h.wall("y", -1.1, yi0, yi1, [(2.2, 1.2, 0, DOOR_H, "arch"), (-2.2, 1.2, 0, DOOR_H, "arch")], "int")
    h.wall("y", 1.1, yi0, yi1, [(2.9, 0.85, 0, DOOR_H, "door"), (-3.4, 0.85, 0, DOOR_H, "door")], "int")
    h.wall("x", 0.5, 1.1 + INT / 2, x1 - EXT, [], "int")
    h.wall("x", 0.0, x0 + EXT, -3.5, [], "int")
    h.box("floor_wood", x0 + EXT, yi0, 0.0, -1.1, yi1, FLOOR)       # living and dining
    h.box("floor_wood", -1.1, yi0, 0.0, 1.1, yi1, FLOOR)            # hall
    h.box("floor_carpet", 1.1, 0.5, 0.0, x1 - EXT, yi1, FLOOR)      # den
    h.box("floor_tile", 1.1, yi0, 0.0, x1 - EXT, 0.5, FLOOR)        # kitchen
    # The stairs: 16 steps of 18.4 cm, 26 cm deep, from the front of the hall up towards the back; each one solid.
    sx0, sx1, top_y = 0.0, 1.04, 1.6
    steps, rise, run = 16, slab1 / 16, 0.26
    for i in range(steps):
        ya, yb = top_y - (i + 1) * run, top_y - i * run
        h.box("floor_wood", sx0, ya, 0.0, sx1, yb, (i + 1) * rise, solid="walk")
    hole_y0, hole_y1 = top_y - steps * run, top_y
    # A handrail up the open side.
    for i in range(steps):
        ya = top_y - (i + 0.5) * run
        h.box("trim", sx0 - 0.03, ya - 0.02, (i + 1) * rise, sx0 + 0.0, ya + 0.02, (i + 1) * rise + 0.9)
    h.box("trim", sx0 - 0.04, hole_y0, slab1 + 0.9, sx0 + 0.01, hole_y1, slab1 + 0.95)
    # The floor between: solid all over but the stairwell, drywall seen from below.
    for (ax0, ay0, ax1, ay1) in ((x0 + EXT, yi0, sx0, yi1), (sx1, yi0, x1 - EXT, yi1), (sx0, yi0, sx1, hole_y0), (sx0, hole_y1, sx1, yi1)):
        h.box("drywall", ax0, ay0, slab0, ax1, ay1, slab1, solid=True)
    # Upstairs, outside.
    h.wall("x", y1 - EXT / 2, x0, x1, [(-3.6, 1.2, 0.9, DOOR_H, "window"), (0.0, 0.9, 0.9, DOOR_H, "window"),
                                      (3.4, 0.7, 1.4, DOOR_H, "window")], "ext", +1, z0=up)
    h.wall("x", y0 + EXT / 2, x0, x1, [(-3.6, 1.2, 0.9, DOOR_H, "window"), (3.4, 1.2, 0.9, DOOR_H, "window")], "ext", -1, z0=up)
    h.wall("y", x0 + EXT / 2, yi0, yi1, [(2.2, 1.0, 0.9, DOOR_H, "window"), (-2.2, 1.0, 0.9, DOOR_H, "window")], "ext", -1, z0=up)
    h.wall("y", x1 - EXT / 2, yi0, yi1, [(2.6, 0.6, 1.4, DOOR_H, "window"), (-2.0, 1.0, 0.9, DOOR_H, "window")], "ext", +1, z0=up)
    # Upstairs, inside: the landing between x -1.1 and 1.1, its rail round the stairwell.
    h.wall("y", -1.1, yi0, yi1, [(1.8, 0.85, 0, DOOR_H, "door"), (-1.6, 0.85, 0, DOOR_H, "door")], "int", z0=up)
    h.wall("x", 0.5, x0 + EXT, -1.1 - INT / 2, [], "int", z0=up)
    h.wall("y", 1.1, yi0, yi1, [(2.6, 0.75, 0, DOOR_H, "door"), (-3.4, 0.85, 0, DOOR_H, "door")], "int", z0=up)
    h.wall("x", 0.8, 1.1 + INT / 2, x1 - EXT, [], "int", z0=up)
    h.box("trim", sx0 - 0.03, hole_y0 + 0.3, up, sx0 + 0.03, hole_y1, up + 0.95, solid=True)     # rail along the open side
    h.box("trim", sx0, hole_y1 - 0.06, up, sx1, hole_y1, up + 0.95, solid=True)                 # and across its end
    h.box("floor_carpet", x0 + EXT, 0.5, up, -1.1, yi1, upf)        # front bedroom
    h.box("floor_carpet", x0 + EXT, yi0, up, -1.1, 0.5, upf)        # back bedroom
    h.box("floor_wood", -1.1, yi0, up, sx0, yi1, upf)               # landing
    h.box("floor_wood", sx0, yi0, up, 1.1, hole_y0, upf)
    h.box("floor_wood", sx0, hole_y1, up, 1.1, yi1, upf)
    h.box("floor_tile", 1.1, 0.8, up, x1 - EXT, yi1, upf)           # bathroom
    h.box("floor_carpet", 1.1, yi0, up, x1 - EXT, 0.8, upf)         # third bedroom
    # Steps at the doors, and the front door hung open.
    h.box("concrete", -0.9, y1, 0.0, 0.9, y1 + 1.2, 0.15)
    h.box("concrete", 3.6, y0 - 0.9, 0.0, 4.8, y0, 0.12)
    hinge_x, hinge_y = 0.475, y1 - EXT
    leaf = House()
    leaf.box("front_door", -0.9, -0.045, 0.0, 0.0, 0.0, 2.05, fit=True)
    ang = math.radians(-100.0)
    for verts, faces in leaf.parts["front_door"]:
        nv = [(hinge_x + p[0] * math.cos(ang) - p[1] * math.sin(ang), hinge_y + p[0] * math.sin(ang) + p[1] * math.cos(ang), p[2] + FLOOR)
              for p in verts]
        h.parts.setdefault("front_door", []).append((nv, faces))
    q = math.pi / 2
    h.furniture += [
        ("Couch", x0 + EXT + 0.45, 2.2, -q), ("CoffeeTable", -3.6, 2.2, q), ("CrtTv", -1.1 - INT / 2 - 0.27, 3.4, q),
        ("FloorLamp", -5.0, 3.8, 0.0), ("KitchenTable", -3.3, -2.2, 0.0), ("KitchenChair", -3.3, -1.55, math.pi),
        ("KitchenChair", -3.3, -2.85, 0.0), ("Bookshelf", x1 - EXT - 0.16, 2.0, q), ("Armchair", 3.0, 2.4, 0.4),
        ("Stove", 2.2, yi0 + 0.34, 0.0), ("KitchenCounter", 3.2, yi0 + 0.34, 0.0), ("Fridge", x1 - EXT - 0.39, -0.4, q),
        ("SinkCabinet", x1 - EXT - 0.3, -2.0 + 1.1, q),
        ("SingleBed", x0 + EXT + 1.0, 2.6, -q, upf), ("Nightstand", x0 + EXT + 0.23, 3.9, -q, upf),
        ("Dresser", -1.1 - INT / 2 - 0.28, 3.4, q, upf), ("BunkBed", x0 + EXT + 1.0, -2.0, -q, upf),
        ("ToyChest", -3.0, yi0 + 0.28, 0.0, upf), ("TeddyBear", -3.4, -0.6, 2.0, upf),
        ("Crib", 4.6, -3.2, 0.0, upf), ("Wardrobe", 3.0, 0.8 - INT / 2 - 0.32, math.pi, upf), ("RockingChair", 2.2, -2.6, 0.5, upf),
        ("Bathtub", 3.6, yi1 - 0.41, q, upf), ("Toilet", x1 - EXT - 0.35, 1.5, q, upf), ("PedestalSink", 1.1 + INT / 2 + 0.21, 1.6, -q, upf),
    ]
    h.roof(x0, x1, y0, y1, plate=up + H)
    return h, (x0, x1, y0, y1)


def write_part(name, part, items):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    verts, polys, uvs = [], [], []
    for vs, faces in items:
        base = len(verts)
        verts.extend(vs)
        for idx, uv in faces:
            polys.append([base + i for i in idx])
            uvs.append(uv)
    mesh = bpy.data.meshes.new(f"{name}_{part}")
    mesh.from_pydata(verts, [], polys)
    mesh.update()
    layer = mesh.uv_layers.new(name="UVMap")
    for poly, uv in zip(mesh.polygons, uvs):
        for li, (u, v) in zip(poly.loop_indices, uv):
            layer.data[li].uv = (u, v)
    obj = bpy.data.objects.new(f"{name}_{part}", mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.data.materials.append(bpy.data.materials.new(f"{name}_{part}"))
    # O3DE's FBX import turns models half way round (Blender's -Y comes in as the game's +Y): build it turned.
    obj.rotation_euler = (0.0, 0.0, math.pi)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=False)
    folder = OUT / name
    folder.mkdir(parents=True, exist_ok=True)
    bpy.ops.export_scene.fbx(filepath=str(folder / f"{name}_{part}.fbx"), use_selection=True, object_types={"MESH"},
                             path_mode="STRIP", embed_textures=False)


def clutter_index():
    text = (ROOT / "Gem" / "Source" / "Level" / "ClutterCatalog.h").read_text()
    names = re.findall(r'\{ "([A-Za-z0-9]+)", Place::', text)
    return {n: i for i, n in enumerate(names)}


SIDING = {"HouseRanchA": "white", "HouseRanchB": "cream", "HouseGarageA": "blue", "HouseGarageB": "sage",
          "HouseColonialA": "sage", "HouseColonialB": "white"}


def main():
    index = clutter_index()
    a, ext_a = ranch(False)
    g, ext_g = ranch(True)
    c, ext_c = colonial()
    houses = {"HouseRanchA": (a, ext_a), "HouseRanchB": (a.mirrored(), (-ext_a[1], -ext_a[0], ext_a[2], ext_a[3])),
              "HouseGarageA": (g, ext_g), "HouseGarageB": (g.mirrored(), (-ext_g[1], -ext_g[0], ext_g[2], ext_g[3])),
              "HouseColonialA": (c, ext_c), "HouseColonialB": (c.mirrored(), (-ext_c[1], -ext_c[0], ext_c[2], ext_c[3]))}
    lines = []
    for name, (house, (hx0, hx1, hy0, hy1)) in houses.items():
        for part, items in house.parts.items():
            write_part(name, part, items)
        garage = "Garage" in name
        gx = (hx0 + 3.0) if (garage and name.endswith("A")) else ((hx1 - 3.0) if garage else 0.0)
        solids = ",\n        ".join(f"{{ {cx:.3f}f, {cy:.3f}f, {cz:.3f}f, {sx:.3f}f, {sy:.3f}f, {sz:.3f}f }}"
                                    for (cx, cy, cz, sx, sy, sz) in house.solids)
        furn = ",\n        ".join(f"{{ {index[f[0]]}, {f[1]:.3f}f, {f[2]:.3f}f, {f[3]:.4f}f, {(f[4] if len(f) > 4 else FLOOR):.3f}f }} /* {f[0]} */"
                                  for f in house.furniture)
        door = 0.0 if "Colonial" in name else (-2.4 if name.endswith("A") else 2.4)
        walks = ", ".join(f"{{ {cx:.3f}f, {cy:.3f}f, {cz:.3f}f, {sx:.3f}f, {sy:.3f}f, {sz:.3f}f }}" for (cx, cy, cz, sx, sy, sz) in house.walkables)
        lines.append((name, hx0, hx1, hy0, hy1, garage, gx, solids, furn, len(house.solids), len(house.furniture), door, walks, len(house.walkables)))
        print(name, {p: len(i) for p, i in house.parts.items()}, len(house.solids), "solids")
    with open(HEADER, "w") as f:
        f.write("#pragma once\n\n// Generated by Tools/Levels/make_houses.py: Level 9's houses, their solid boxes and furniture spots.\n")
        f.write("// Local frame: x across the front, y towards the street (front door on +y), z up; metres.\n\n")
        f.write("namespace NoclipProtocol::Suburb\n{\n")
        f.write("    struct LocalBox { float m_cx, m_cy, m_cz, m_sx, m_sy, m_sz; };\n")
        f.write("    struct Furniture { int m_kind; float m_x, m_y, m_yaw, m_z; }; // ClutterCatalog kind; front +y at yaw 0; z: its floor\n\n")
        for (name, hx0, hx1, hy0, hy1, garage, gx, solids, furn, ns, nf, door, walks, nw) in lines:
            f.write(f"    constexpr LocalBox {name}Solids[{ns}] = {{\n        {solids}\n    }};\n")
            f.write(f"    constexpr Furniture {name}Furniture[{nf}] = {{\n        {furn}\n    }};\n")
            if nw:
                f.write(f"    constexpr LocalBox {name}Walkables[{nw}] = {{ {walks} }};\n")
        f.write("\n    struct House\n    {\n        const char* m_prefab;\n        float m_minX, m_maxX, m_minY, m_maxY; // the walls' footprint\n")
        f.write("        bool m_garage;\n        float m_garageX;  // the garage door's middle (the driveway), when it has one\n")
        f.write("        float m_doorX;    // the front door's middle (the front walk)\n")
        f.write("        const LocalBox* m_solids;\n        int m_solidCount;\n        const Furniture* m_furniture;\n        int m_furnitureCount;\n")
        f.write("        const LocalBox* m_walkables; // stair steps: floors to stand on, not walls\n        int m_walkableCount;\n    };\n\n")
        f.write(f"    constexpr int HouseCount = {len(lines)};\n    constexpr House Houses[HouseCount] = {{\n")
        for (name, hx0, hx1, hy0, hy1, garage, gx, solids, furn, ns, nf, door, walks, nw) in lines:
            f.write(f'        {{ "prefabs/suburb/{name.lower()}.spawnable", {hx0:.2f}f, {hx1:.2f}f, {hy0:.2f}f, {hy1:.2f}f, '
                    f'{"true" if garage else "false"}, {gx:.2f}f, {door:.2f}f, {name}Solids, {ns}, {name}Furniture, {nf}, {(name + "Walkables") if nw else "nullptr"}, {nw} }},\n')
        f.write("    };\n} // namespace NoclipProtocol::Suburb\n")
    print("wrote", HEADER.relative_to(ROOT))


if __name__ == "__main__":
    main()
