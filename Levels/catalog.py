#!/usr/bin/env python3
"""Noclip Protocol's levels: 0-99 are the Backrooms wiki's Levels 0-99, 100 and up are our own (184 in all) (the owner, Nov 27 2026: "Let's have 100 levels in total, pick some of the ones fans
would like to see and some unique ones"; monsters must not be too common; only one level is loaded at a time).

Each level is a row the game's endless-level generator reads (Levels/catalog.json, written by this script):
  number, name, kind ("fan": a level Backrooms fans know, "new": ours), layout (one of LAYOUTS), look (palette and
  materials, a short description for now), light (bright / normal / dim / dark / pitch), danger (1 calm .. 5 deadly),
  monsters (kinds from Gem/Source/Monsters, rare: never more than three about), and a note on what's special.

    python3 Levels/catalog.py            # writes Levels/catalog.json
"""
import json
import sys
import os

# The layout families the generator builds. Each is a set of settings for Level0Layout (cell size, wall height,
# how open, rooms, pillars) plus its own pieces.
LAYOUTS = {
    "rooms":     "Rooms and halls on a grid (Level 0's own: offices, lobbies, hotels, apartments)",
    "halls":     "Huge open bays with columns (warehouses, garages, pools, malls)",
    "corridors": "Narrow winding corridors (pipes, maintenance, bunkers)",
    "outdoor":   "Open ground under a sky or a ceiling too high to see (fields, streets, suburbs)",
    "caves":     "Rough organic tunnels and chambers (caves, mines, flesh)",
    "water":     "Flooded rooms and pools: wade, swim, never see the bottom",
    "stairs":    "Shafts, stairwells and drops: levels stacked on levels",
}

L = []


def add(number, name, kind, layout, look, light, danger, monsters, note=""):
    L.append(dict(number=number, name=name, kind=kind, layout=layout, look=look, light=light, danger=danger,
                  monsters=monsters, note=note))


# ---------------------------------------------------------------- the ones fans know (and already in the game)
add(0, "The Lobby", "fan", "rooms", "mono-yellow wallpaper, damp carpet, buzzing fluorescents", "normal", 2,
    ["Smiler", "Faceling", "Deathmoth", "Scp096", "Scp173"], "Where every expedition starts; the base is built here")
add(1, "Habitable Zone", "fan", "halls", "concrete warehouse, puddles, crates, strip lights", "normal", 2,
    ["Wretch", "Hound", "Skinstealer", "Clump", "Scp939", "Smiler"], "Supply crates turn up most often here")
add(2, "Pipe Dreams", "fan", "corridors", "hot concrete tunnels lined with pipes and valves, steam", "dim", 3,
    ["Wretch", "Deathmoth", "Scp106", "Smiler"], "Burning pipes hurt; valves can be shut")
add(3, "Electrical Station", "fan", "corridors", "narrow brick halls, humming transformers, sparking cables", "dim", 3,
    ["Hound", "Skinstealer", "Smiler"], "Live wires; the hum hides footsteps (monsters hear less, so do you)")
add(4, "Abandoned Office", "fan", "rooms", "empty office floors, cubicles, windows onto white nothing", "bright", 1,
    ["Faceling"], "Quiet: water coolers of Almond Water, good for a first outpost")
add(5, "Terror Hotel", "fan", "rooms", "1920s hotel halls, red carpet, boiler-room heat, numbered doors", "dim", 4,
    ["Skinstealer", "Wretch", "Smiler"], "Some room doors open onto other rooms of the same hotel")
add(6, "Lights Out", "fan", "rooms", "nothing to see: pitch black halls", "pitch", 5,
    ["Smiler", "Deathmoth"], "Flashlight only; Smilers everywhere you aren't looking")
add(7, "Thalassophobia", "fan", "water", "a small room, then an endless dark sea under a low ceiling", "dark", 4,
    ["Deathmoth"], "Swim through; something big moves below (never seen)")
add(8, "Cave System", "fan", "caves", "wet rock tunnels, stalactites, rope bridges", "dark", 4,
    ["Hound", "Scp939", "Clump"], "Echoes: shots carry twice as far")
add(9, "The Suburbs", "fan", "outdoor", "endless night-time suburbs, every house the same, streetlights", "dim", 4,
    ["Skinstealer", "Hound", "Faceling"], "Houses are rooms to search; never stay out after the streetlights die")
add(10, "Field of Wheat", "fan", "outdoor", "a wheat field to every horizon under an overcast sky, a few barns", "normal", 1,
    [], "Safe and calm; crops and water: farmland for the base")
add(11, "Endless City", "fan", "outdoor", "empty city blocks, skyscrapers, no people", "normal", 2,
    ["Wretch", "Faceling"], "Shops to loot; climbing a tower shows the city never ends")
add(12, "The Matrix", "fan", "outdoor", "a small bright white room, a table, a chair, a locked door; its nooks open onto an endless white abyss of lamps, chairs, tables and drawers, some sunk into the floor, and lone doors", "bright", 1,
    [], "Peaceful, no entities; photos come out blank white")
add(13, "Infinite Apartments", "fan", "rooms", "long dim beige plaster corridors lined with apartment doors; every flat nearly the same: kitchen and living room, bedroom, bathroom, boxes, a vintage couch, an old TV, closed curtains", "dim", 2,
    ["Faceling", "Skinstealer"], "Kitchens with food in the fridges")
add(37, "The Poolrooms", "fan", "water", "white tiles, warm shallow pools, bright sourceless light", "bright", 1,
    [], "Calm, almost no monsters, and still the most unsettling place you've been")

# ---------------------------------------------------------------- SCP places
add(14, "SCP-3008: Endless Store", "fan", "halls", "an endless flat-pack furniture store, showrooms and aisles", "bright", 3,
    ["Staff3008"], "Day: the staff ignore you. Night (lights go out): they hunt. Beds and food everywhere")
add(15, "Site-19 Ruins", "new", "corridors", "a Foundation site swallowed by the Backrooms: containment doors, red lights", "dim", 4,
    ["Scp173", "Scp106", "Scp939"], "Foundation lockers and dead MTF with gear; SCP items to recover")
add(16, "SCP-106's Pocket Dimension", "fan", "caves", "corroded black corridors that twist into each other", "dark", 5,
    ["Scp106"], "Where 106 drags you: one way out, 60 seconds")

# ---------------------------------------------------------------- the rest, ours (and lesser-known favourites)
more = [
    # number, name, kind, layout, look, light, danger, monsters, note
    (17, "The Parking Garage", "new", "halls", "multi-storey car park, dead cars, ramps that never reach the top", "dim", 3, ["Hound", "Wretch"], "Cars to search; a horn sounds somewhere and draws monsters"),
    (18, "Kindergarten", "new", "rooms", "bright childish murals, tiny chairs, a radio playing nursery songs", "bright", 3, ["Faceling"], "Toys move when you aren't looking"),
    (19, "Server Farm", "new", "halls", "rows of humming server racks, blue LEDs, cold air", "dim", 2, ["Deathmoth"], "Terminals that show the Foundation's lost camera feeds"),
    (20, "The Hospital Wing", "new", "rooms", "white hospital wards, curtains, gurneys, a nurses' station", "normal", 3, ["Faceling", "Skinstealer"], "Medkits are common here"),
    (21, "Flooded Basement", "new", "water", "knee-deep black water over a concrete basement", "dark", 3, ["Clump", "Wretch"], "Slow going; sounds of splashing behind you"),
    (22, "The Mall", "new", "halls", "a closed 90s shopping mall, fountain, escalators, shop fronts", "normal", 2, ["Wretch", "Faceling"], "Shops to loot; the music still plays"),
    (23, "Stairwell", "new", "stairs", "a concrete stairwell going down for ever, a door on every floor", "dim", 2, ["Wretch"], "Each door: a short room; the floor number counts on and on"),
    (24, "The Boiler Room", "new", "corridors", "furnaces, rusted boilers, catwalks over pits", "dim", 4, ["Clump", "Hound"], "Heat drains stamina"),
    (25, "Overgrown Office", "new", "rooms", "Level 4's offices taken over by vines and moss, birdsong from nowhere", "normal", 1, [], "Food can be grown here"),
    (26, "The Theatre", "new", "halls", "an old theatre, red seats, a stage, the curtain moves", "dim", 3, ["Faceling", "Smiler"], "Sitting in the front row starts the show"),
    (27, "Laundromat", "new", "rooms", "rows of washers spinning on their own, warm and humid", "normal", 1, [], "Clothes to swap; quiet place to rest"),
    (28, "Classroom Halls", "new", "rooms", "school corridors, lockers, classrooms, chalkboards", "normal", 2, ["Faceling", "Wretch"], "Chalkboards hold notes from earlier agents"),
    (29, "The Archive", "new", "halls", "endless shelves of Foundation files and boxes", "dim", 2, ["Deathmoth"], "Documents that unlock research"),
    (30, "Concrete Plains", "new", "outdoor", "flat grey concrete to the horizon, a hard white sky", "bright", 2, ["Hound"], "Nowhere to hide; you can see what's coming"),
    (31, "Motel", "new", "rooms", "a roadside motel at night, flickering neon VACANCY", "dim", 3, ["Skinstealer"], "Every room number is your own agent number"),
    (32, "The Bunker", "new", "corridors", "Cold War bunker, blast doors, bunk rooms, rations", "dim", 2, ["Wretch"], "Supplies; a working radio to call the Foundation"),
    (33, "Arcade", "new", "rooms", "dark arcade, cabinets glowing, carpets with neon patterns", "dim", 2, ["Smiler"], "Machines still work; one high score has your name"),
    (34, "Train Station", "new", "halls", "an underground station, a train that never leaves", "normal", 2, ["Wretch", "Faceling"], "Board the train: it goes to another level"),
    (35, "The Greenhouse", "new", "halls", "glass greenhouses, warm, plants that are not quite plants", "bright", 2, ["Clump"], "Herbs for medicine"),
    (36, "Attic", "new", "corridors", "low wooden attic beams, dust, old furniture under sheets", "dark", 3, ["Smiler", "Deathmoth"], "Crouch to move"),
    (38, "The Ballroom", "new", "halls", "a grand ballroom, chandeliers, a waltz playing, nobody dancing", "normal", 3, ["Faceling"], "Dancers appear if you stand still too long"),
    (39, "Snow Level", "new", "outdoor", "a frozen field under endless snowfall, buried lamp posts", "dim", 3, ["Hound"], "Cold drains health away from fire"),
    (40, "Red Rooms", "new", "rooms", "Level 0's rooms in deep red, a low hum", "dim", 4, ["Smiler", "Skinstealer"], "Sanity drains slowly here"),
    (41, "The Kitchen", "new", "rooms", "industrial kitchens, steel counters, hanging pans", "normal", 2, ["Wretch"], "Lots of food, but some of it moves"),
    (42, "Library of Babel", "new", "halls", "hexagonal library rooms, every book unreadable but one", "dim", 1, [], "Somewhere here is a book with the way out"),
    (43, "The Ship", "new", "corridors", "the corridors of a rusting cargo ship, the hull groans", "dim", 3, ["Clump", "Wretch"], "The floor tilts now and then"),
    (44, "Suburban Interior", "new", "rooms", "inside one house that goes on and on, family photos with no faces", "normal", 2, ["Faceling"], "The photos change"),
    (45, "Construction Site", "new", "outdoor", "half-built concrete floors, scaffolding, cranes in fog", "dim", 3, ["Hound", "Wretch"], "Falls hurt; building materials for the base"),
    (46, "The Gym", "new", "halls", "a school gym, bleachers, a basketball bouncing by itself", "normal", 2, ["Faceling"], ""),
    (47, "Subway Tunnels", "new", "corridors", "dark subway tunnels, live third rail, distant trains", "dark", 4, ["Hound", "Scp939"], "A train comes through every few minutes"),
    (48, "Pastel Rooms", "new", "rooms", "soft pastel rooms, too clean, a sweet smell", "bright", 2, [], "Peaceful until it isn't"),
    (49, "The Freezer", "new", "corridors", "walk-in freezers end to end, frost, hanging plastic", "dim", 3, ["Wretch"], "Cold; food that keeps"),
    (50, "Level Fun =)", "fan", "rooms", "a children's party that never ends, balloons, streamers", "bright", 5, ["Smiler", "Skinstealer"], "The Partygoers want you to stay. Don't."),
    (51, "Run For Your Life (Level !)", "fan", "corridors", "a red-lit corridor that only goes forward", "dim", 5, ["Hound", "Clump", "Smiler"], "Arrive running; stop and die"),
    (52, "The Hub", "fan", "corridors", "a hall of doors, each a way into a different level", "normal", 1, [], "A safe crossroads; outposts here link levels"),
    (53, "The Windows", "fan", "outdoor", "a courtyard of windows from every side, something watches back", "normal", 3, ["Faceling"], "Don't look through the windows for long"),
    (54, "Church", "new", "halls", "an empty church, pews, candles that relight themselves", "dim", 2, [], "Praying restores sanity a little"),
    (55, "Hall of Mirrors", "new", "rooms", "mirror-lined rooms, your reflection lags behind", "normal", 3, ["Skinstealer"], "One reflection is not yours"),
    (56, "Data Center Flooded", "new", "water", "server racks half under water, sparking", "dark", 4, ["Deathmoth"], "Water and power: careful"),
    (57, "Docks", "new", "outdoor", "night-time docks, containers, cranes, black water", "dim", 3, ["Hound", "Wretch"], "Containers to open: supplies or worse"),
    (58, "Factory Floor", "new", "halls", "assembly lines still running, making nothing", "normal", 3, ["Clump", "Wretch"], "Machines crush; scrap for the base"),
    (59, "The Maze", "new", "corridors", "tall hedges in a maze under a grey sky", "normal", 3, ["Hound"], "Walls of hedge you can't see over"),
    (60, "Prison Block", "new", "corridors", "cell blocks, open doors, an empty guard tower", "dim", 4, ["Skinstealer", "Wretch"], "Some cells lock behind you"),
    (61, "Observatory", "new", "halls", "a domed observatory, a telescope pointed at a sky with no stars", "dark", 1, [], "Looking through it shows the Foundation base"),
    (62, "Waterpark", "new", "water", "an abandoned indoor waterpark, slides into dark pools", "dim", 3, ["Clump"], "Slides are fast ways down"),
    (63, "Sewers", "new", "corridors", "brick sewer tunnels, slow brown water, rats", "dark", 3, ["Wretch", "Hound"], ""),
    (64, "The Void Bridge", "new", "outdoor", "a narrow bridge over a black void", "dark", 4, ["Deathmoth"], "Fall and you're in another level"),
    (65, "Doll Factory", "new", "halls", "shelves of dolls, a conveyor of doll heads", "dim", 4, ["Faceling", "Smiler"], "They turn their heads to follow you"),
    (66, "Radio Station", "new", "rooms", "a small radio station, on air, playing your own voice", "normal", 2, ["Scp939"], "939 learns voices here"),
    (67, "Sand Halls", "new", "halls", "Level 0's halls filled with drifting sand, hot and dry", "bright", 2, ["Hound"], "Water runs out fast"),
    (68, "Museum", "new", "halls", "a natural history museum, skeletons, dioramas, a giant whale", "dim", 2, ["Scp173"], "Statues everywhere: one of them is 173"),
    (69, "Butcher's", "new", "rooms", "cold-store rooms, hanging meat, tiled floors", "dim", 4, ["Clump", "Skinstealer"], ""),
    (70, "Forest", "new", "outdoor", "a dark pine forest, fog, the trees too evenly spaced", "dark", 3, ["Hound", "Skinstealer"], "Firewood and shelter"),
    (71, "Underground Lake", "new", "water", "a huge cave lake, a jetty, a rowing boat", "dark", 3, ["Clump"], "Row across to the far shore"),
    (72, "Clock Tower", "new", "stairs", "inside a clock tower, gears, a staircase around them", "dim", 2, [], "Time runs strange here: sanity holds still"),
    (73, "The Cinema", "new", "halls", "a multiplex, screens showing your expedition", "dark", 3, ["Smiler"], "The film shows where monsters are"),
    (74, "Bathroom Level", "new", "rooms", "endless public toilets and showers, dripping taps", "normal", 2, ["Wretch"], "Clean water"),
    (75, "Elevator Shaft", "new", "stairs", "a huge shaft of elevators going nowhere", "dark", 3, ["Deathmoth"], "Ride an elevator: another level"),
    (76, "The Farm", "new", "outdoor", "a farmhouse and barns at dusk, animals that aren't", "dim", 3, ["Skinstealer", "Hound"], "Livestock-like things to keep at the base?"),
    (77, "Bunker Command", "new", "rooms", "a Foundation command post, maps, a long-dead team", "dim", 2, ["Scp939"], "Orders and intel; an MTF radio"),
    (78, "The Carnival", "new", "outdoor", "an empty carnival at night, rides turning, music box tunes", "dim", 4, ["Smiler", "Faceling"], "Win a prize: a rare item"),
    (79, "Glass Halls", "new", "halls", "walls of glass, you can see far but not reach", "bright", 2, ["Hound"], ""),
    (80, "Asylum", "new", "corridors", "an old asylum, padded rooms, chalk on the walls", "dim", 5, ["Skinstealer", "Faceling", "Scp106"], "Sanity drains fast"),
    (81, "Hotel Pool", "new", "water", "a hotel's indoor pool, steam, deck chairs, a party long over", "normal", 2, [], "Rest here"),
    (82, "Toy Store", "new", "halls", "an enormous toy store, plush animals on every shelf", "bright", 3, ["Faceling"], ""),
    (83, "Mines", "new", "caves", "mine tunnels, rails, carts, lanterns, ore", "dark", 3, ["Clump", "Hound"], "Metal ore for the base"),
    (84, "The Meat Level", "new", "caves", "walls of flesh, warm and breathing", "dim", 5, ["Clump", "Wretch"], "Everything here is alive"),
    (85, "Airport Terminal", "new", "halls", "an empty airport, departure boards listing other levels", "bright", 1, [], "Boards show where each gate leads"),
    (86, "Rooftops", "new", "outdoor", "flat rooftops joined by planks, a city below in fog", "dim", 3, ["Deathmoth", "Hound"], "Don't fall"),
    (87, "Laboratory", "new", "rooms", "a Foundation lab, broken containment glass, notes", "normal", 3, ["Scp939", "Skinstealer"], "Research data; SCP-500 can turn up"),
    (88, "Cathedral of Pipes", "new", "halls", "an organ of pipes rising out of sight, playing", "dim", 3, ["Smiler"], "The music tells you where monsters are"),
    (89, "Swamp", "new", "outdoor", "a foggy swamp, dead trees, boardwalks", "dark", 4, ["Clump", "Hound"], ""),
    (90, "The White Room", "new", "rooms", "a perfectly white empty room that never ends", "bright", 2, [], "No sound, no shadow: sanity drains"),
    (91, "Graveyard", "new", "outdoor", "a graveyard at night, every stone an agent's name", "dark", 3, ["Wretch", "Scp106"], "One stone has your agent's name"),
    (92, "Space Station", "new", "corridors", "corridors of a station, stars outside the windows", "normal", 3, ["Deathmoth", "Skinstealer"], "Low gravity: jump far"),
    (93, "Beach", "new", "outdoor", "a grey beach under an endless overcast, the tide never comes in", "bright", 1, [], "Calm; driftwood and fish"),
    (94, "Motion (Level 94)", "fan", "outdoor", "a cartoon-like town where things move like animation", "bright", 3, ["Faceling"], "The world moves in frames"),
    (95, "Burnt Halls", "new", "rooms", "Level 0 after a fire: soot, ash, melted ceiling tiles", "dark", 3, ["Wretch", "Smiler"], ""),
    (96, "The Pit", "new", "stairs", "a ring of walkways around a bottomless pit", "dark", 4, ["Clump", "Deathmoth"], "Something climbs up the walls"),
    (97, "Childhood Home", "new", "rooms", "a house that looks like your agent's childhood home", "normal", 3, ["Skinstealer"], "Memories: sanity heals, then breaks"),
    (98, "The Static", "new", "rooms", "rooms flickering like a broken TV picture", "dim", 4, ["Smiler", "Faceling"], "Walls blink in and out"),
    (99, "The Exit?", "new", "rooms", "a plain office with a green EXIT sign over a door", "bright", 5, ["Scp096", "Scp173", "Scp106"], "The last level. Is it really the way out?"),
]
for row in more:
    add(*row)

# ---------------------------------------------------------------- wiki numbering (the owner, Nov 28)
# Levels 0-99 follow the Backrooms wiki: our level N is the wiki's Level N. Levels 0-13, 37 and 94 were already the
# wiki's; every other level of ours moves above 99 in the order it had (Level 14, SCP-3008, becomes 100, and so on).
KEEP = set(range(14)) | {37, 94}
MOVED = {}  # old number -> new number
for row in sorted(L, key=lambda r: r["number"]):
    if row["number"] not in KEEP:
        MOVED[row["number"]] = 100 + len(MOVED)
        row["number"] = MOVED[row["number"]]

# Wiki levels 14-99 (backrooms-wiki.wikidot.com, Nov 28 2026): number, wiki name, layout, look, light, danger, monsters, note
WIKI = [
 (14, "Paradise", "outdoor", "night forest, wet crimson grass, trees reaching up, waterfalls, pale bones, starry sky and moon", "dim", 2, ["Hound"], "Whispering trees; never day"),
 (15, "Futuristic Halls", "corridors", "pale grey concrete sci-fi corridors, white steel beams, heavy metal doors, big wall and floor lights", "normal", 3, ["Wretch", "Deathmoth"], "Cracked glass, old computers, makeshift weapons"),
 (16, "Altered Topography", "outdoor", "foggy rainforest at a fixed dawn that can turn to glowing arctic ice, low gravity, small glowing orbs", "dim", 2, [], "The land shifts while you're on it"),
 (17, "The Carrier", "corridors", "1940s warship passages split by heavy bulkhead doors, pipes overhead, maths scrawled in sludge, a blue glow far off", "dim", 3, ["Wretch", "Hound"], "Knocking in the hull, a high tone"),
 (18, "Memories", "rooms", "a childhood daycare: bright murals, tiny chairs, toys; sometimes a bedroom, classroom or playground", "bright", 2, ["Faceling"], "Whispers; it changes to places from your past"),
 (19, "Attic Floorboards", "rooms", "odd-shaped attics, wooden floorboards, pink insulation, warm orange light through gaps in the boards", "dim", 2, ["Deathmoth"], "Creaking floors; boxes and old sofas"),
 (20, "Boreas Structure", "rooms", "white concrete waiting halls, brown carpet, lockers and couches, windows onto a black starry sky", "normal", 3, ["Smiler", "Faceling"], "Deeper in: black neon halls dripping orange goo"),
 (21, "Numbered Doors", "corridors", "four long halls of numbered and sandstone doors meeting at a small square, a red neon EXIT sign", "normal", 2, ["Faceling"], "Doors lead to other levels"),
 (22, "Ruins Left Behind", "halls", "ruined multi-storey car park, holes in the floors, rubble, rebar, gutted 1950s cars, tents and shacks", "dim", 3, ["Hound", "Wretch"], "Fall through a hole and you're a floor down"),
 (23, "The Petrified Garden", "caves", "thick dark forest over damp glowing caverns, moss, fungus, glowworm lights, overgrown ruins with pottery", "dim", 3, ["Deathmoth", "Hound"], "Shrieks from the trees"),
 (24, "The Moon", "outdoor", "light grey painted lunar plain, mining shafts and gantries, a model solar system for a sky, toxic mist", "normal", 3, ["Wretch"], "Dust storms; a road to a gate"),
 (25, "The Quarter Hub", "halls", "a long-dead arcade, faded maroon mouldy walls, dusty floors, smashed and burnt 80s cabinets", "dim", 3, ["Smiler", "Faceling"], "Echoes and dripping pipes"),
 (26, "The SS Fun =)", "rooms", "a wrecked cruise ship on grass, endless party halls below decks, balloons, party hats, green fog", "normal", 4, ["Partygoer", "Smiler"], "The Partygoers want you at the party"),
 (27, "The Bunker Springs", "caves", "limestone cave round a warm spring pool and two little waterfalls, then a black stone plain under indigo sky", "dim", 1, [], "Safe water; rest here"),
 (28, "Final Virtue", "outdoor", "windswept grassland under overcast sky, mountains, a creeping black tar pool, a crumbling keep, a stone circle", "dim", 3, ["Wretch"], "Fixed size, about 13 km across; moving lightning"),
 (29, "Hyperian", "outdoor", "a big island: red trees with white leaves, wooden towns, farms, watchtowers, flowers, pale pink sky", "bright", 1, [], "A sun that never moves; friendly towns"),
 (30, "Shifted Beyond Reality", "outdoor", "flat grassy stone islands floating in open sky, tangled bridges, squid-like things drifting in the air", "bright", 2, ["Deathmoth"], "Fall and you're somewhere else"),
 (31, "The Roller Rink", "halls", "endless roller rink, smooth wooden floor, rough black carpet, blue walls, colourful fluorescents, a star light", "dim", 2, ["Faceling"], "Arcade, food court, small cinema; despair if you stay"),
 (32, "Forest of the Skeleton Queen", "outdoor", "an always-dark forest under a starless sky and crescent moon, pale skeletons hanging clattering in the trees", "dark", 5, ["Hound"], "The Belle lures you to the Queen"),
 (33, "The Infinite Mall", "halls", "endless shopping mall, clean tiled floors and storefronts that decay deeper in: mould, rust, water, ivy", "normal", 3, ["Hound", "Smiler", "Skinstealer", "Mannequin"], "Floods and hallucinations deeper in"),
 (34, "Sewer System", "corridors", "low brick and stone sewer tunnel over dark water, no light of its own", "pitch", 3, ["Smiler", "Hound"], "Death Rats in tight spaces; the water drops you a level"),
 (35, "An Empty Car Park", "halls", "a six-floor concrete car park, warm lights with dim green and blue ones, ambulances, hearses, school buses", "dim", 3, ["Smiler"], "Fixed size, walled by a dark abyss; never touch a hearse"),
 (36, "Timeless Airport", "halls", "endless airport, check-in desks, baggage belts, carpeted concourses, purple signs, flickering screens", "normal", 1, [], "Time runs slow; announcements, travelators"),
 (38, "Fold Point", "outdoor", "rooms and landscapes stitched from Levels 0 to 37, brick, stone, white tiles, flooded rooms, under a dome of moving cloud", "dim", 3, ["Faceling"], "The layout shifts; fall into other levels; mostly rooms, now and then outside"),
 (39, "Enchanted Forest", "outdoor", "a round oak forest at endless late dusk, dirt paths over leaves, moss and gravel, small ponds", "dim", 1, [], "Fixed size, about 300 km across; it lulls you to stay"),
 (40, "Roller Rockin' Pizza!", "halls", "an 80s pizza arcade, dark blue neon carpet, blue walls, planets and stars, cabinets, glowing green sauce", "dim", 2, ["Faceling", "Clown"], "Pop music; one game makes players vanish"),
 (41, "The Black Lake", "outdoor", "a round lake of hot black tar in grey fog, charcoal sand, telegraph poles, pylons, sunken rooftops, piers", "dim", 4, ["Diver"], "Boiling tar and fumes; something huge in the lake"),
 (42, "a place of interest", "outdoor", "dim violet light with no source: a black pier in fog, dry plains with floating grey pillars, a black ocean", "dark", 3, ["Watcher"], "Islands over an abyss"),
 (43, "Water World", "outdoor", "a sunny park, a dim aquarium, orange stone halls, then a flooded zone", "normal", 3, ["Hound", "Smiler", "Diver", "Wretch"], "Floods; fish things"),
 (44, "Corroding Retail Outlet", "halls", "a dead retail outlet eaten by acid, half-working buzzing lights, windows showing the Frontrooms", "dim", 4, ["Wretch"], "Corrosive black fluid; moans above the ceiling"),
 (45, "Abyss Inc.", "outdoor", "skyscraper interiors in an ink-black void, styrofoam furniture, fire escapes between towers, yellow glowing birds", "dark", 4, ["Deathmoth"], "Fall and you're gone; blackouts in the outer towers"),
 (46, "Arabian Desert", "outdoor", "a hot sand desert with ruins, sandstone doors and oases", "bright", 3, ["Hound"], "Scorching days, freezing nights, sandstorms"),
 (47, "The Adderwood", "outdoor", "old-growth forest, moss and lichen on everything, day fog, full moon and stars at night, a winding trail", "dim", 4, ["Hound", "Scarecrow"], "Wolves howl; never hurt a snake"),
 (48, "The Sunset Beach", "outdoor", "a sandy beach at endless sunset, a warm sea, luxury hotels on the shore, a tropical forest behind", "bright", 1, [], "Calm; strange bright animals"),
 (49, "The Unfilled River of Phlegethon", "outdoor", "endless war trenches: rotten wood, rusted iron, sandbags, barbed wire, mud, bunkers and gun emplacements", "dim", 4, ["Wretch", "Burnt"], "Artillery and snipers; rations and rifles to find"),
 (50, "The moribund Highway", "outdoor", "a straight endless highway through pale desert, stopped cars across the lanes, bright afternoon sun", "bright", 1, [], "Silence; cars to search"),
 (51, "The Forgotten City", "caves", "a ruined ancient city in a cavern, marble, gold zigzag floors, grapevines, candles, a temple with waterfalls", "dim", 3, ["Deathmoth", "Crawler"], "Technology fails; black ooze from holes in the roof"),
 (52, "DESTINATION REACHED", "caves", "a low limestone cavern, red-brown drawings and handprints, claw marks, an old campfire", "pitch", 3, ["Watcher"], "No way back the way you came"),
 (53, "Alone", "rooms", "one house in early-morning light, a red front door, a concrete basement, a TV that works", "bright", 1, ["Faceling"], "The windows show a street that loops back inside"),
 (54, "Stairwell Of Spirals", "stairs", "an endless spiral stairwell, peeling light-blue mouldy walls, rotten wooden steps on metal, blue ocean windows", "dim", 3, ["Smiler", "Hound", "Skinstealer", "Crawler"], "Rotten steps give way"),
 (55, "Pit Stop", "rooms", "endless rustic restaurant rooms, cracked brick, flaking wallpaper, creaking floorboards, golden sunlight", "bright", 1, [], "Silent and safe; the sunlight makes you sleepy"),
 (56, "Frostbite", "caves", "a round cave of smooth blue ice and wet rock glowing from inside the ice, frozen fossils, supply crates", "dim", 4, ["Deathmoth", "Frostwraith"], "Extreme cold, falling icicles"),
 (57, "Diurnal Art Gallery", "rooms", "an ever-changing art gallery, wood, canvas and paint, soft blue and white light, paintings, sculptures", "normal", 2, [], "Paintings can take you to other places"),
 (58, "Water Wonder", "water", "an endless indoor waterpark, dingy concrete halls, rusted metal, blue tiles, plastic toy trees", "dim", 3, ["Smiler", "Wretch"], "Weak beams and blackouts"),
 (59, "Drownsong", "water", "an open sea under a bright moon, silver light on the waves", "dark", 3, ["Diver"], "Nothing but water"),
 (60, "The Baywalk", "outdoor", "an endless concrete bay walk at night over black sand and sea, broken streetlights, staircases", "dark", 4, ["Smiler"], "Smiler swarms; the sea breeze lulls you"),
 (61, "The Backrooms Country Club", "outdoor", "a sunny golf course, lush grass, log cabins, a gold-trimmed club house, loud music kiosks, snowy foggy parts", "bright", 2, [], "Kiosks drop you through the floor"),
 (62, "Jungle Backyard", "outdoor", "an overgrown backyard of a run-down house in rising brick walls, a gap onto a vast jungle", "dim", 3, ["Hound", "Deathmoth"], "A well-kept dog house"),
 (63, "Tranquility", "outdoor", "oak bridges, platforms, ladders and monkey bars over a void, green vine walls, sun moving across the sky", "bright", 1, [], "Benches at quiet meditation points; falling just moves you"),
 (64, "The Lurking Darkness", "rooms", "an endless dusty, mouldy house of rooms and stairs where darkness swallows light, rooms full of clocks", "pitch", 5, ["Crawler"], "Lurkers can't hear but hate light; ticking"),
 (65, "Bloodstained Garden", "outdoor", "a foggy forest at twilight, blood-red leaves, flesh-lined pits, blood-apple trees, a black stump", "dim", 4, ["Crawler"], "Never eat the apples; screams in the wind"),
 (66, "Exhibit", "water", "an endless dark walk-through aquarium, rubber floors, fake rocks and plants, glowing empty tanks, glass tunnels", "dim", 2, ["Watcher"], "Salt smell; footsteps with no one there"),
 (67, "Desire Bakery", "rooms", "a 1980s bakery that takes on your favourite colour, a pastry counter, masks on the walls", "normal", 2, ["Faceling"], "Fixed size, one shop; mind the queue"),
 (68, "Theater The Eater", "halls", "a huge cinema of fungal, organic halls, red seats coated in slime", "dark", 4, ["Clump"], "Sit down and you're stuck; the films kill"),
 (69, "The Road Trip of Affliction", "outdoor", "an endless highway between weathered concrete walls in thick fog and pitch darkness, cars", "pitch", 4, ["Smiler", "Wretch"], "Stay with a car: it keeps the fog away"),
 (70, "Froidetown", "outdoor", "a snowbound North American city, everything white, heavy snow, -15 to -45 degrees", "dim", 4, ["Smiler", "Deathmoth", "Hound", "Skinstealer", "Frostwraith"], "Fixed size, a planetoid; living cars"),
 (71, "Void Basement", "rooms", "an endless dark cold basement", "pitch", 3, ["Watcher"], "You slowly stop feeling your limbs"),
 (72, "The Pit", "caves", "caves below a pitfall, rock and salty muddy water, neon mushrooms that fade, a dim bog", "dark", 4, ["Crawler", "Clump"], "Walls shift; falling rock; deep water"),
 (73, "The Redlands", "outdoor", "an island of crimson-stained black ground round a gothic stone castle under a full moon", "dark", 5, ["Smiler", "Deathmoth", "Clump", "Hound", "Skinstealer"], "Swarms hunt here; keep your light off"),
 (74, "Stage Fright", "halls", "a theatre stage and twenty rows of seats, eight doors to looping brick halls with tiled floors, trapdoors", "dim", 3, ["Dancer"], "Walls close in the longer you stay"),
 (75, "Liminality", "rooms", "rooms and halls with yellow sand on the floors, cracked blue, cream and red paint, beams of sunlight", "bright", 1, [], "Rain you can hear but never see; dry air"),
 (76, "Back from the Charwood Brink", "outdoor", "humid highland tea fields, green peaks, damp soil, grey clouds, wooden wagons, stone statues", "bright", 2, [], "The edges loop round"),
 (77, "Oh, Shenandoah", "outdoor", "rolling grassy hills in daylight, sheep, fences, an estate, a night-dark forest at the border", "bright", 3, ["Wretch"], "Fixed size, 25 square km; deadly near the border"),
 (78, "Space Station", "corridors", "a space station of metal halls with dead buttons and screens, Level 0 wallpaper, yellow padded pod bays", "dim", 3, ["Clump", "Wretch", "Deathmoth"], "Weightless; singing from the portholes"),
 (79, "Ghosts in the Machine", "rooms", "a small mid-century clinic, seven rooms off one corridor, X-ray and dialysis machines, black yellow and grey", "dim", 3, ["Patient", "Nurse"], "Fixed size; sobbing, knocking, tremors"),
 (80, "Sententia Oblita", "outdoor", "a murky swamp, mud, dead trees, half-sunken unfinished buildings, a huge wall round it", "dim", 3, ["Faceling"], "Sinking mud; an orchestra somewhere"),
 (81, "Afterhours Ending", "rooms", "soft sleepy rooms, carpets, blankets, framed paintings of willows and fields, dim lamps, rain on a window", "dim", 1, [], "Owls and a faint tune; rest here"),
 (82, "Self-Automated Trade", "halls", "an endless Victorian market hall, stalls on cold stone, cloudy glass roof, halogen lamps", "normal", 3, ["Smiler", "Hound", "Clump", "Wretch", "Faceling"], "Lamps go out at closing; never cheat a trader"),
 (83, "The Sunken Submarine", "corridors", "inside a sunken nuclear submarine 600 m down, metal, bunks, a canteen, murky water outside", "normal", 3, ["Diver"], "Something huge looks in the windows"),
 (84, "The Shifting Hedge Maze", "outdoor", "a hedge maze of tall dark green walls, light fog, safe parks with trees and concrete walks", "dim", 3, ["Smiler", "Hound", "Skinstealer"], "The walls move; raids at night"),
 (85, "Brilliant Evermore", "outdoor", "plastic-grass plains, rocky hills, roads, polluted water and beaches under brown smog and harsh sun", "bright", 3, [], "Heat, lightning, smog; robot pets"),
 (86, "Rivergate Tower", "rooms", "a 31-floor office tower, shiny lobby, cubicles, meeting rooms, maze corridors", "normal", 2, ["Faceling"], "Fixed size; floor 14 is hostile"),
 (87, "Hallways of Time", "corridors", "hallways for miles, locked doors, tables with keys", "normal", 3, [], "Time loops: your past self may attack"),
 (88, "Muted Lake", "outdoor", "a dense dark forest down to a still cold lake at night", "dark", 4, ["Diver"], "Lose your voice; something below the water"),
 (89, "Dreaded Park", "outdoor", "a park of narrow paths, metal fences, autumn trees dropping yellow leaves, street lights, dark nights", "dim", 3, ["Skinstealer"], "Something follows you; public toilets, tents"),
 (90, "Newly Renovated Home", "rooms", "a two-storey house with an attic, two bedrooms, two bathrooms, an oak tree out back", "normal", 2, [], "Fixed size, one house"),
 (91, "But a Memory", "outdoor", "a small quiet island, a hill to a cliff, a plain wooden cabin with a veranda, bright cool daylight", "bright", 1, [], "Waves and seabirds"),
 (92, "Fallout Shelter", "corridors", "a vast bunker of dark concrete and steel tunnels, pipes of murky water, old computers, radios, beds", "dim", 4, ["Clump", "Hound", "Smiler"], "Radiation; firearms and armour to find"),
 (93, "The Summit", "outdoor", "a snowy mountain with no bottom, ice, rock, red and yellow tents, frozen bodies", "bright", 4, ["Hound", "Wretch", "Frostwraith"], "Avalanches, blizzards, thin air"),
 (95, "Come, Sweet Agape", "corridors", "iron corridors of gears and oil all running to one centre, warm metal", "dim", 4, [], "The oil makes you part of the machine"),
 (96, "Solace", "rooms", "a dusty carpeted house, peeling doorways, etched windows onto mountains", "normal", 1, [], "Silence and stillness"),
 (97, "Lighthouse", "outdoor", "a small island at night, grass, mossy rocks, weathered gravestones, thick fog, a white lighthouse", "dark", 4, ["Wretch"], "Never let the beam touch you"),
 (98, "Downtown Diner", "outdoor", "a looping brick street at night with one diner under a yellow sign", "dim", 1, [], "Familiar faces that vanish as you come close"),
 (99, "Ghoul Town", "outdoor", "an orange-sky desert of rusted copper and iron sand, a small town, a door floating above the ground", "bright", 2, [], "Rusty air: bring oxygen"),
]
for number, name, layout, look, light, danger, monsters, note in WIKI:
    add(number, name, "fan", layout, look, light, danger, list(monsters), note)


# ---------------------------------------------------------------- the 16 monsters made for these levels (Nov 27)
NEW_MONSTERS = {
    "Partygoer": [50], "Dancer": [38, 26], "Scp049": [15, 20, 87, 80], "Scarecrow": [76, 70],
    "Diver": [7, 21, 56, 71, 62], "Burnt": [95, 24], "Patient": [80, 60], "Nurse": [20, 80],
    "Clown": [78, 33], "Miner": [83, 8], "Frostwraith": [39, 49], "Farmthing": [76],
    "Crawler": [8, 36, 96, 84], "Doll": [65, 18, 97], "Mannequin": [22, 55, 82], "Watcher": [53, 98], "Plush": [82, 18],
}

L.sort(key=lambda r: r["number"])
assert len(L) == 184 and [r["number"] for r in L] == list(range(184)), (len(L), sorted(set(range(184)) - {r["number"] for r in L}))
NEW_MONSTERS = {kind: [MOVED.get(n, n) for n in numbers] for kind, numbers in NEW_MONSTERS.items()}
assert all(r["layout"] in LAYOUTS for r in L)


for kind, numbers in NEW_MONSTERS.items():
    for n in numbers:
        row = L[n]
        assert row["number"] == n
        if kind not in row["monsters"]:
            row["monsters"].append(kind)

# ---------------------------------------------------------------- the perfect pass (Nov 29): each level's own entities
# from its Wikidot page, made with Hearth Forge. Current level numbers.
WIKI_MONSTERS = {
    "Duller": [1], "Growler": [1], "Nguithrxurh": [1], "Wrangler": [1], "Arms": [1],
}
WIKI_EXTRA = {1: ["Crawler"]}  # kinds the game already had, now on a level whose page lists them
for kind, numbers in WIKI_MONSTERS.items():
    for n in numbers:
        if kind not in L[n]["monsters"]:
            L[n]["monsters"].append(kind)
for n, kinds in WIKI_EXTRA.items():
    for kind in kinds:
        if kind not in L[n]["monsters"]:
            L[n]["monsters"].append(kind)

# Every monster kind the game knows, in MonsterSpawnerComponent's order (bit i of a level's mask = kind i).
KINDS = ["Smiler", "Faceling", "Scp096", "Scp106", "Scp173", "Hound", "Wretch", "Skinstealer", "Staff3008", "Scp939",
         "Clump", "Deathmoth"] + list(NEW_MONSTERS) + list(WIKI_MONSTERS)
assert len(KINDS) <= 64
assert all(m in KINDS for r in L for m in r["monsters"]), sorted({m for r in L for m in r["monsters"]} - set(KINDS))

# ---------------------------------------------------------------- what each level is made of
# Surfaces (textures made by Tools/Levels/make_catalog_levels.py). Each level gets a wall, floor, ceiling and pillar
# surface picked from its look by keyword (first match wins), then its layout's default.
SURFACE_WORDS = [
    # (words in the look or name, wall, floor, ceiling)
    (("flesh", "meat"), "flesh", "flesh", "flesh"),
    (("snow", "frozen", "freezer", "frost", "ice"), "plaster", "snow", "plaster"),
    (("sand",), "wallpaper", "sand", "ceilingtile"),
    (("beach",), "rock", "sand", "sky"),
    (("wheat", "field", "farm", "grass"), "wood", "grass", "sky"),
    (("forest", "swamp", "graveyard", "hedge", "maze", "overgrown", "vine"), "hedge", "dirt", "sky"),
    (("pool", "tile", "bathroom", "shower", "hospital", "laundromat", "kitchen", "white room", "lab"), "tile", "tile", "plaster"),
    (("brick", "electrical", "sewer", "subway", "transformer"), "brick", "concrete", "concrete"),
    (("rock", "cave", "mine", "lake", "pit"), "rock", "rock", "rock"),
    (("wood", "attic", "barn", "church", "library", "theatre", "ballroom", "hotel", "cinema", "museum", "clock", "motel"),
     "wood", "wood", "plaster"),
    (("metal", "ship", "server", "space", "pipe", "boiler", "factory", "bunker", "elevator", "prison", "train", "docks",
      "data center", "radio", "foundation"), "metal", "metal", "metal"),
    (("carpet", "office", "apartment", "arcade", "classroom", "school", "house", "kindergarten", "toy", "home", "mall"),
     "wallpaper", "carpet", "ceilingtile"),
    (("concrete", "garage", "parking", "construction", "stair", "rooftop", "city", "plains", "suburb"),
     "concrete", "concrete", "concrete"),
    (("glass", "mirror", "greenhouse", "observatory", "airport"), "glass", "tile", "plaster"),
]
LAYOUT_SURFACES = {
    "rooms": ("wallpaper", "carpet", "ceilingtile"), "halls": ("concrete", "concrete", "concrete"),
    "corridors": ("metal", "concrete", "metal"), "outdoor": ("concrete", "dirt", "sky"),
    "caves": ("rock", "rock", "rock"), "water": ("tile", "water", "plaster"), "stairs": ("concrete", "concrete", "concrete"),
}
# Tints (multiplied over the surface's own colour) and light colours, by keyword.
TINT_WORDS = [
    (("red",), (1.0, 0.45, 0.42)), (("yellow", "mono-yellow"), (1.0, 0.95, 0.7)), (("pastel",), (1.0, 0.85, 0.95)),
    (("blue",), (0.7, 0.8, 1.0)), (("green", "exit"), (0.8, 1.0, 0.8)), (("soot", "burnt", "black", "ash", "charred"), (0.35, 0.33, 0.32)),
    (("white", "too clean"), (1.0, 1.0, 1.0)), (("rust",), (0.85, 0.6, 0.45)), (("grey", "gray", "overcast"), (0.8, 0.8, 0.82)),
    (("neon",), (0.9, 0.7, 1.0)),
]
LIGHT_WORDS = [
    (("red",), (1.0, 0.25, 0.2)), (("blue", "led", "server", "space", "night"), (0.55, 0.7, 1.0)),
    (("green", "exit"), (0.6, 1.0, 0.6)), (("neon", "arcade", "static"), (0.85, 0.55, 1.0)),
    (("candle", "fire", "furnace", "boiler", "lantern", "hotel", "theatre", "ballroom", "church", "dusk"), (1.0, 0.7, 0.4)),
    (("fluorescent", "hospital", "lab", "office", "white", "freezer", "snow"), (0.92, 0.97, 1.0)),
]


def pick(text, table, default):
    import re
    for words, *value in table:
        if any(re.search(r"\b" + re.escape(w), text) for w in words):  # whole words ("ice" is not in "office")
            return value if len(value) > 1 else value[0]
    return default


for row in L:
    text = (row["name"] + " " + row["look"]).lower()
    wall, floor, ceiling = pick(text, SURFACE_WORDS, list(LAYOUT_SURFACES[row["layout"]]))
    if row["layout"] == "water":
        floor = "water"
    if row["layout"] == "outdoor":
        ceiling = "sky"
    row["surfaces"] = dict(wall=wall, floor=floor, ceiling=ceiling, pillar=wall)
    row["tint"] = list(pick(text, TINT_WORDS, (1.0, 1.0, 1.0)))
    row["light_color"] = list(pick(text, LIGHT_WORDS, (1.0, 0.93, 0.8)))
# Where the keywords pick wrong, by hand (wall, floor, ceiling).
SURFACE_FIXES = {
    6: ("wallpaper", "carpet", "ceilingtile"), 9: ("concrete", "grass", "sky"), 18: ("wallpaper", "carpet", "ceilingtile"),
    19: ("metal", "metal", "metal"), 24: ("metal", "concrete", "metal"), 25: ("wallpaper", "grass", "ceilingtile"),
    46: ("wood", "wood", "plaster"), 53: ("glass", "concrete", "sky"), 80: ("tile", "tile", "plaster"),
    90: ("plaster", "plaster", "plaster"), 95: ("wallpaper", "carpet", "ceilingtile"), 99: ("plaster", "carpet", "ceilingtile"),
}
SURFACE_FIXES = {MOVED.get(n, n): v for n, v in SURFACE_FIXES.items()}  # written with the old numbers
L[24]["look"] = "the light grey lead-painted plastic Moon of a 1:1 model solar system; mining shafts with headframes, the PlasticWorks facility, a road to its gate; plastic planets and a lamp-lit Sun for a sky"
L[33]["light"] = "dim"  # white tile under bright lights blew out
L[48]["light_color"] = [1.0, 0.62, 0.4]  # the wiki: a permanent sunset, a red-yellow sun
L[42]["light_color"] = [0.72, 0.58, 1.0]  # the wiki: a dull violet tint over everything, from nowhere
L[35]["light_color"] = [1.0, 0.78, 0.52]  # the wiki: warm lights (it came out cold blue)
L[31]["light_color"] = [0.8, 0.85, 1.0]  # colourful fluorescents over blue walls
L[29]["light_color"] = [1.0, 0.94, 0.9]  # an ordinary bright sun; the pink is in the sky
L[26]["light_color"] = [0.9, 1.0, 0.82]  # a little of the green fog in the light, not all of it
L[22]["light"] = "normal"  # the ruin's old lamps, many dead (BuildCarPark)
L[23]["light_color"] = [0.45, 0.9, 0.85]  # the glow rooms' bioluminescence
L[23]["light"] = "dark"
L[21]["light_color"] = [1.0, 0.92, 0.8]  # the halls' own light; only the EXIT sign is red
SURFACE_FIXES[20] = ("concrete", "carpet", "ceilingtile")  # Level 20: white concrete, brown carpet, grey tiles
L[20]["tint"] = [0.95, 0.9, 0.84]
SURFACE_FIXES[19] = ("wood", "wood", "wood")  # Level 19: dusty boards (BuildAttic)
L[19]["tint"] = [0.7, 0.62, 0.55]
L[19]["light_color"] = [1.0, 0.55, 0.25]  # no daylight: the orange glow
SURFACE_FIXES[18] = ("plaster", "carpet", "ceilingtile")  # Level 18: a bright preschool (BuildFacilityGrid style 18)
L[18]["tint"] = [1.0, 0.9, 0.72]
L[18]["light"] = "normal"  # bright washed the pale rooms out
SURFACE_FIXES[17] = ("metal", "metal", "metal")  # Level 17: a warship's painted steel (BuildShip)
L[17]["tint"] = [0.62, 0.68, 0.62]
L[17]["light_color"] = [1.0, 0.88, 0.68]  # old caged bulbs; the blue glow is Sector 217's machine
SURFACE_FIXES[15] = ("concrete", "concrete", "concrete")  # Level 15: white and grey concrete (BuildFacilityGrid)
L[15]["tint"] = [0.93, 0.93, 0.95]
SURFACE_FIXES[13] = ("plaster", "wood", "plaster")  # Level 13: plaster walls, laminate floors (BuildApartments)
L[13]["tint"] = [0.95, 0.9, 0.78]
SURFACE_FIXES[12] = ("plaster", "plaster", "sky")  # Level 12: white paint everywhere (BuildVoid)
L[12]["tint"] = [1.0, 1.0, 1.0]
SURFACE_FIXES[10] = ("wood", "dirt", "sky")  # Level 10: earth between the crops (BuildFields lays the rest)
L[10]["tint"] = [0.62, 0.5, 0.36]  # dark ploughed earth, so the pale dirt roads stand out
# The wiki levels' own surfaces and tints, by hand from their pages (wall, floor, ceiling, tint or None to keep).
WIKI_SURFACES = {
    14: ("wood", "dirt", "sky", (0.32, 0.22, 0.2)), 16: ("wood", "grass", "sky", (0.45, 0.42, 0.3)), 20: ("concrete", "carpet", "ceilingtile", (0.95, 0.9, 0.84)),
    21: ("plaster", "carpet", "ceilingtile", (1.0, 0.95, 0.85)), 23: ("rock", "dirt", "rock", (0.45, 0.55, 0.5)),
    24: ("rock", "concrete", "sky", (0.78, 0.78, 0.78)), 25: ("wallpaper", "concrete", "ceilingtile", (0.75, 0.4, 0.4)),
    26: ("wallpaper", "carpet", "ceilingtile", (1.0, 0.9, 0.8)), 27: ("rock", "rock", "rock", (1.0, 0.97, 0.9)),
    28: ("rock", "grass", "sky", (0.62, 0.7, 0.62)), 29: ("wood", "grass", "sky", (1.0, 0.92, 0.92)),
    31: ("plaster", "wood", "ceilingtile", (0.7, 0.8, 1.0)), 33: ("tile", "tile", "ceilingtile", None),
    34: ("brick", "rock", "brick", (0.62, 0.6, 0.46)),
    37: ("tile", "tile", "tile", (0.96, 1.0, 1.0)),
    38: ("wallpaper", "carpet", "ceilingtile", None),  # Level 0's rooms the most of it; outside, earth over the carpet
    39: ("wood", "dirt", "sky", (0.78, 0.64, 0.5)),  # the forest floor: dark earth under leaf litter (BuildEnchantedForest lays the paths)
    35: ("concrete", "concrete", "concrete", None), 36: ("plaster", "carpet", "ceilingtile", (0.9, 0.85, 1.0)),
    40: ("spacemural", "neoncarpet", "blackceiling", (1.0, 1.0, 1.0)), 41: ("rock", "sand", "sky", (0.075, 0.072, 0.075)),  # charcoal-black sand; the tar is BuildBlackLake's own
    42: ("rock", "grass", "sky", (0.78, 0.66, 0.42)), 43: ("tile", "grass", "ceilingtile", None), 47: ("wood", "grass", "sky", (0.5, 0.62, 0.36)), 44: ("tile", "tile", "ceilingtile", (0.8, 0.75, 0.6)),
    45: ("glass", "carpet", "ceilingtile", (0.9, 0.9, 0.8)), 46: ("rock", "sand", "sky", (0.8, 0.62, 0.4)),
    48: ("wood", "sand", "sky", None), 49: ("wood", "dirt", "sky", (0.75, 0.65, 0.5)), 50: ("concrete", "sand", "sky", (0.86, 0.78, 0.64)),
    51: ("rock", "tile", "rock", (1.0, 0.95, 0.8)), 53: ("wallpaper", "wood", "plaster", None),
    54: ("plaster", "wood", "plaster", (0.75, 0.85, 1.0)), 55: ("brick", "wood", "plaster", (1.0, 0.9, 0.75)),
    56: ("snow", "snow", "snow", (0.75, 0.88, 1.0)), 57: ("plaster", "wood", "plaster", (0.9, 0.95, 1.0)),
    58: ("tile", "water", "concrete", (0.75, 0.85, 1.0)), 59: ("rock", "water", "sky", (0.7, 0.8, 1.0)),
    60: ("concrete", "sand", "sky", (0.4, 0.4, 0.42)), 61: ("wood", "grass", "sky", None), 62: ("brick", "grass", "sky", None),
    63: ("wood", "wood", "sky", None), 64: ("wallpaper", "wood", "plaster", (0.5, 0.45, 0.4)), 65: ("hedge", "dirt", "sky", (1.0, 0.45, 0.42)),
    66: ("glass", "rock", "rock", (0.6, 0.8, 1.0)), 67: ("wallpaper", "tile", "plaster", (1.0, 0.9, 0.85)),
    68: ("flesh", "carpet", "flesh", (1.0, 0.6, 0.55)), 69: ("concrete", "concrete", "sky", (0.6, 0.6, 0.62)),
    71: ("concrete", "concrete", "concrete", (0.6, 0.6, 0.62)), 73: ("rock", "dirt", "sky", (1.0, 0.5, 0.45)),
    74: ("brick", "tile", "plaster", (0.9, 0.6, 0.55)), 75: ("plaster", "sand", "plaster", (1.0, 0.92, 0.8)),
    76: ("wood", "grass", "sky", (0.85, 1.0, 0.85)), 79: ("tile", "tile", "plaster", (0.95, 0.92, 0.75)),
    80: ("concrete", "dirt", "sky", (0.7, 0.72, 0.65)), 81: ("wallpaper", "carpet", "plaster", (1.0, 0.93, 0.85)),
    82: ("brick", "rock", "glass", None), 84: ("hedge", "grass", "sky", None), 85: ("rock", "grass", "sky", (0.95, 0.9, 0.75)),
    86: ("plaster", "carpet", "ceilingtile", None), 87: ("wallpaper", "carpet", "ceilingtile", None),
    88: ("hedge", "dirt", "sky", None), 89: ("hedge", "grass", "sky", (1.0, 0.92, 0.7)), 90: ("wallpaper", "wood", "plaster", None),
    91: ("rock", "grass", "sky", None), 93: ("rock", "snow", "sky", (1.0, 1.0, 1.0)), 96: ("wallpaper", "carpet", "plaster", (0.9, 0.85, 0.8)),
    97: ("rock", "grass", "sky", (0.8, 0.82, 0.85)), 98: ("brick", "concrete", "sky", None), 99: ("metal", "sand", "sky", (1.0, 0.6, 0.4)),
}
for number, (wall, floor, ceiling, tint) in WIKI_SURFACES.items():
    SURFACE_FIXES[number] = (wall, floor, ceiling)
    if tint:
        L[number]["tint"] = list(tint)
for number, (wall, floor, ceiling) in SURFACE_FIXES.items():
    L[number]["surfaces"] = dict(wall=wall, floor=floor, ceiling=ceiling, pillar=wall)
L[34]["surfaces"]["pillar"] = "metal"  # the sewer's pipes
SURFACES = sorted({v for r in L for v in r["surfaces"].values()})

# Outdoor levels (owner, Nov 27: they must look and feel like you're really outside, not in the Backrooms): a sky, a
# sun or a moon, and fog. Mood: 0 day, 1 dusk, 2 night (from the light, or the look's words). Fog: colour and how far
# you see (meters).
OUTDOOR_FOG = {  # by keyword in the name or look: (colour, distance)
    "orange haze": ((0.78, 0.45, 0.18), 110.0), "grey fog": ((0.42, 0.42, 0.43), 90.0), "violet light": ((0.33, 0.27, 0.45), 650.0), "ink-black void": ((0.0, 0.0, 0.008), 700.0), "endless sunset": ((0.86, 0.56, 0.42), 520.0), "late dusk": ((0.34, 0.26, 0.32), 150.0),
    "white abyss": ((0.96, 0.96, 0.96), 140.0), "pale pink sky": ((0.95, 0.78, 0.82), 700.0), "windswept": ((0.42, 0.48, 0.6), 1600.0), "solar system": ((0.04, 0.04, 0.06), 1500.0), "rainforest": ((0.3, 0.34, 0.27), 70.0),
    "swamp": ((0.30, 0.34, 0.28), 45.0), "snow": ((0.85, 0.88, 0.92), 55.0), "beach": ((0.70, 0.72, 0.75), 320.0),
    "overcast": ((0.66, 0.68, 0.72), 300.0), "fog": ((0.55, 0.57, 0.60), 60.0), "void": ((0.0, 0.0, 0.0), 70.0),
    "wheat": ((0.78, 0.76, 0.66), 400.0), "cartoon": ((0.75, 0.85, 1.0), 450.0),
}
for row in L:
    if row["layout"] != "outdoor":
        row["outdoor"] = None
        continue
    text = (row["name"] + " " + row["look"]).lower()
    import re
    night = re.search(r"\b(night|dark|graveyard|void)\b", text) or row["light"] in ("dark", "pitch")
    dusk = re.search(r"\b(dusk|evening|sunset)\b", text) or row["light"] == "dim"
    mood = 2 if night else (1 if dusk else 0)
    colour, distance = {0: ((0.62, 0.68, 0.76), 400.0), 1: ((0.42, 0.30, 0.24), 180.0), 2: ((0.02, 0.025, 0.045), 55.0)}[mood]
    for word, (c, d) in OUTDOOR_FOG.items():
        if re.search(r"\b" + word, text):
            colour, distance = c, d
            if mood == 2:
                colour = tuple(round(v * 0.08, 3) for v in colour)
            break
    row["outdoor"] = dict(mood=mood, fog_color=list(colour), fog_distance=distance)

LAYOUT_IDS = {name: i for i, name in enumerate(LAYOUTS)}
LIGHT_IDS = {"bright": 0, "normal": 1, "dim": 2, "dark": 3, "pitch": 4}


def write_header(path):
    """Gem/Source/Level/LevelCatalog.h: the same table for the game (generated: don't edit by hand)."""
    def c(text):
        return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'
    lines = ["// Generated by Levels/catalog.py from the 100-level catalog. Don't edit: change catalog.py and rerun it.",
             "#pragma once", "", "#include <cstdint>", "", "namespace NoclipProtocol::Catalog", "{",
             "    // Layouts: " + ", ".join(f"{i} {n}" for n, i in LAYOUT_IDS.items()),
             "    // Light: 0 bright, 1 normal, 2 dim, 3 dark, 4 pitch black",
             "    inline constexpr int LevelCount = %d;" % len(L),
             "    inline constexpr int KindCount = %d;" % len(KINDS),
             "    inline constexpr const char* Kinds[KindCount] = { " + ", ".join(c(k) for k in KINDS) + " };",
             "    struct Level",
             "    {",
             "        int m_number;",
             "        const char* m_name;",
             "        bool m_fan;",
             "        int m_layout;",
             "        int m_light;",
             "        int m_danger;        // 1 calm .. 5 deadly",
             "        uint64_t m_monsters; // bit i = Kinds[i] lives here",
             "        float m_lightColor[3];",
             "        const char* m_note;",
             "        int m_outdoorMood;     // outdoor levels: 0 day, 1 dusk, 2 night (-1: not outdoors)",
             "        float m_fogColor[3];   // outdoor levels' fog",
             "        float m_fogDistance;   // meters you see outdoors",
             "    };",
             "    inline constexpr Level Levels[LevelCount] = {"]
    for r in L:
        mask = sum(1 << KINDS.index(m) for m in r["monsters"])
        col = ", ".join(f"{v:.2f}f" for v in r["light_color"])
        lines.append(f"        {{ {r['number']}, {c(r['name'])}, {'true' if r['kind'] == 'fan' else 'false'}, "
                     f"{LAYOUT_IDS[r['layout']]}, {LIGHT_IDS[r['light']]}, {r['danger']}, 0x{mask:x}ull, {{ {col} }}, {c(r['note'])}, "
                     + (f"{o['mood']}, {{ {', '.join(f'{v:.3f}f' for v in o['fog_color'])} }}, {o['fog_distance']:.1f}f" if (o := r["outdoor"]) else "-1, { 0.0f, 0.0f, 0.0f }, 0.0f")
                     + " },")
    lines += ["    };", "} // namespace NoclipProtocol::Catalog", ""]
    with open(path, "w") as f:
        f.write("\n".join(lines))


def write_recipes(path):
    """Gem/Source/Level/LevelRecipes.h: each level's recipe (Levels/recipes.py), for Level0::ApplyCatalog."""
    import re
    import recipes
    here = os.path.dirname(os.path.abspath(__file__))
    clutter = open(os.path.join(here, "..", "Gem", "Source", "Level", "ClutterCatalog.h")).read()
    kind_block = clutter.split("constexpr Kind Kinds[KindCount]")[1].split("};")[0]
    kinds = re.findall(r'\{ "([A-Za-z0-9]+)", Place::', kind_block)
    scene_block = clutter.split("constexpr Scene Scenes[SceneCount]")[1]
    scenes = re.findall(r'\{ "([A-Za-z0-9]+)", \{ \d+, \d+, \d+ \}', scene_block)
    props, rows = [], []
    for row in L:
        rec = recipes.R.get(row["number"], {})
        first = len(props)
        for field, names, is_scene in (("props", kinds, 1), ("scenes", scenes, 0)):
            for word in rec.get(field, "").split():
                name, _, weight = word.partition(":")
                weight = int(weight or 1)
                assert name in names, f"Level {row['number']}: no clutter {'scene' if field == 'scenes' else 'kind'} called {name}"
                if weight > 0:
                    props.append((names.index(name), weight, 1 - is_scene))
        get = lambda k, d=-1.0: float(rec.get(k, d))
        rows.append("        { %.2ff, %.2ff, %.2ff, %.2ff, %.2ff, %.2ff, %.2ff, %.2ff, %d, %d, %d, %d, %d },  // Level %d" % (
            get("ceiling", 0), get("cell", 0), get("open"), get("rooms"), get("pillars"), get("clutter"), get("scatter"),
            get("wall"), int(rec.get("spacing", 0)), int(rec.get("trees", -1)), int(rec.get("houses", -1)),
            first, len(props) - first, row["number"]))
    lines = ["// Generated by Levels/catalog.py from Levels/recipes.py. Don't edit: change recipes.py and rerun catalog.py.",
             "#pragma once", "", "namespace NoclipProtocol::Catalog", "{",
             "    struct RecipeProp { short m_index; short m_weight; bool m_scene; };",
             "    struct Recipe",
             "    {",
             "        float m_ceiling, m_cell;           // meters (0: the layout's)",
             "        float m_open, m_rooms, m_pillars;  // -1: the layout's",
             "        float m_clutter, m_scatter, m_wall;",
             "        int m_lightSpacing;                // 0: the layout's",
             "        int m_trees, m_houses;             // outdoors: of every 100 landmarks (-1: by the level's name)",
             "        int m_propFirst, m_propCount;      // its clutter and scenes in RecipeProps (none: the nearest hand-made level's)",
             "    };",
             f"    inline constexpr int RecipeKindCount = {len(kinds)};",
             f"    inline constexpr int RecipeSceneCount = {len(scenes)};",
             f"    inline constexpr int RecipeCount = {len(L)};",
             f"    inline constexpr RecipeProp RecipeProps[{max(1, len(props))}] = {{"]
    lines += ["        { %d, %d, %s }," % (i, w, "true" if sc else "false") for i, w, sc in props] or ["        { 0, 0, false },"]
    lines += ["    };", "    inline constexpr Recipe Recipes[RecipeCount] = {"] + rows + ["    };", "} // namespace NoclipProtocol::Catalog", ""]
    with open(path, "w") as f:
        f.write("\n".join(lines))


if __name__ == "__main__":
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "catalog.json")
    with open(out, "w") as f:
        json.dump({"layouts": LAYOUTS, "kinds": KINDS, "surfaces": SURFACES, "levels": L}, f, indent=2)
        f.write("\n")
    write_header(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Gem", "Source", "Level", "LevelCatalog.h"))
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    write_recipes(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Gem", "Source", "Level", "LevelRecipes.h"))
    fans = sum(r["kind"] == "fan" for r in L)
    print(f"wrote {len(L)} levels ({fans} fan favourites, {len(L) - fans} new) to Levels/catalog.json")
