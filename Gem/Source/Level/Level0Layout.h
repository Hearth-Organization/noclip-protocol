#pragma once

// Level 0 layout: endless, chunked, deterministic.
//
// The world is an infinite grid of square cells (CellSize meters). Cells are grouped into chunks of
// ChunkCells x ChunkCells. Every chunk is generated only from (seed, chunk x, chunk y), so any player,
// at any time, gets the same rooms for the same seed.
//
// Chunks connect: the walls on the lines between chunks are decided by a hash of the line itself, and each
// side of every chunk always gets at least two doorways, so the whole world is one connected maze.
// Each chunk builds its own interior walls plus its south (-Y) and west (-X) border lines; the north and
// east lines belong to the neighbors, so no wall is ever built twice.
//
// This file has no engine dependencies so it can be unit-tested on its own.

#include <cstdint>
#include <vector>

namespace NoclipProtocol::Level0
{
    struct Settings
    {
        uint64_t m_seed = 1;
        int m_chunkCells = 6;          // cells per chunk side
        float m_cellSize = 4.0f;       // meters
        float m_ceilingHeight = 3.0f;  // meters
        float m_wallThickness = 0.2f;  // meters
        float m_openFraction = 0.2f;   // share of leftover interior maze walls knocked out
        float m_borderExtraOpen = 0.15f; // chance of extra doorways on chunk borders (beyond the guaranteed two)
        float m_roomChance = 0.35f;    // chance a chunk gets one big open room
        float m_lightFraction = 0.35f; // kept for compatibility; lighting now comes from zones (below)
        float m_pillarChance = 0.6f;   // chance of a pillar on an open interior corner
        float m_pillarSize = 0.8f;     // chunky square pillars, meters
        int m_spawnRoomRadius = 3;      // cells each way from the spawn cell: the big, lit first-base room (7 x 7 cells, 28 m)
        float m_darkZoneShare = 0.4f;  // share of the world inside dark zones (dead / missing lights)
        float m_darkZoneScale = 3.5f;  // dark zones are about this many cells across
        float m_decalChance = 0.3f;    // chance a cell gets a floor stain
        int m_scene = 0;               // a hand-built outdoor scene instead of the open ground: 1 = Level 9's suburb, 2 = Level 10's fields (the wiki's)
        float m_lightShare = 1.0f;     // share of the lights that would work which really do, every level (owner, Nov 28: "turn off some lights on every level ... so it's not all blown out")
        float m_workingLights = 0.66f; // share of lights in lit areas that work; lower = more dead and flickering (ray tracing uses 0.33)

        // Which level this is: 0 = Level 0 (yellow rooms), 1 = Level 1 (concrete warehouse / garage),
        // 2 = Level 2 (pipe tunnels), 3 = the intro: Site-[REDACTED] Sublevel 4 (one fixed facility, not endless).
        // ApplyStyle sets the rest of the settings to match.
        int m_style = 0;
        int m_lightSpacing = 1;        // a light every N cells (in a checker pattern when 2)
        float m_propChance = 0.0f;     // Level 1: crates per cell; Level 2: pipes per wall segment
        float m_pickupChance = 0.05f; // per cell: scrap, wire, fuel or Almond Water lying about (ApplyStyle: fewer in Level 2)
        float m_noclipChance = 0.08f;  // chance a chunk has a noclip spot (a tear you walk through into the next level)
        float m_exitChance = 0.22f;    // chance a chunk has a way on: an EXIT door, stairs down or a drop into water
        float m_clutterChance = 0.6f;  // per cell: something that ended up here (ApplyStyle sets it per level; 0 = none)
        float m_scatterChance = 0.4f;  // per cell: small things lying about (cans, papers, a backpack)

        // Catalog levels (Levels/catalog.json, LevelCatalog.h): the level's number (-1: one of the hand-made levels),
        // its layout (0 rooms, 1 halls, 2 corridors, 3 outdoor, 4 caves, 5 water, 6 stairs) and light (0 bright .. 4 pitch).
        // m_style then holds the nearest hand-made level (0, 1 or 2), for its clutter, supplies and props.
        int m_catalog = -1;
        int m_layout = 0;
        int m_light = 1;
        float m_wallHeight = 0.0f;     // walls and pillars this tall (0: up to the ceiling); outdoor levels' fences
        // A catalog level's own clutter (Levels/catalog.py "props" and "scenes"): weight per Clutter kind and per scene,
        // or null to use the nearest hand-made level's (Kinds[k].m_weight[m_style]).
        const short* m_kindWeight = nullptr;
        const short* m_sceneWeight = nullptr;
    };

    //! Level 1 and 2 presets: sizes, openness, pillars, rooms, lights and props for that level's look.
    //! Leaves the seed, dark zone share and working lights as they are. Level 0 (style 0) is unchanged.
    void ApplyStyle(Settings& settings);

    //! A catalog level: the nearest hand-made level's style for its layout (rooms/outdoor/water 0, halls/caves 1,
    //! corridors/stairs 2), that style's settings, then the layout's own sizes and the light's dark share.
    //! Keeps the seed. Sizes must match Tools/Levels/make_catalog_levels.py's LAYOUT.
    void ApplyCatalog(Settings& settings, int number, int layout, int light);

    //! How common a clutter kind / scene is on this level (its own recipe, or the nearest hand-made level's).
    int KindWeight(const Settings& settings, int kind, int level);
    int SceneWeight(const Settings& settings, int scene, int level);

    //! An axis-aligned box: center and full size, in world meters. Z is up; floor top is z = 0.
    struct Box
    {
        float m_cx, m_cy, m_cz;
        float m_sx, m_sy, m_sz;
    };

    struct Point
    {
        float m_x, m_y, m_z;
    };

    enum class LightState : int
    {
        Working = 0,
        Flickering,
        Dead,
        Dying, // looks working; goes out for good when the player walks under it
    };

    struct Light
    {
        Point m_position; // at the ceiling surface
        LightState m_state;
    };

    enum class DecalType : int
    {
        Wet = 0,
        Mold,
        Worn,
    };

    struct Decal
    {
        Point m_position; // on the floor
        float m_yawRadians;
        float m_size;      // meters across
        DecalType m_type;
    };

    struct ChunkLayout
    {
        int m_chunkX = 0;
        int m_chunkY = 0;
        std::vector<Box> m_walls;   // fixed one-cell segments, so wall textures never stretch
        std::vector<Box> m_pillars;
        Box m_floor{};
        Box m_ceiling{};
        std::vector<Light> m_lights; // cells with no light at all are simply absent
        std::vector<Decal> m_decals;
        std::vector<Box> m_props;    // Level 1 crates, Level 2 pipes (one stretched box each)
        // Outdoor scenes (m_scene): road surface, raised sidewalks, and the things standing on them.
        std::vector<Box> m_roads;
        std::vector<Box> m_sidewalks;
        std::vector<Box> m_caustics;  // light rippling on a pool's bottom (Level 37), drawn with the scene's fourth material
        std::vector<Box> m_pools;     // still water surfaces (Level 10's lakes), drawn with the scene's third material
        struct Placed
        {
            Point m_at;
            float m_yaw;
            int m_kind;   // 0 tree, 1 house (landmark), 2 street lamp (dead), 3 street lamp (lit), 4 street lamp (flickering), 5-7 grass patch (short, long, dry)
        };
        std::vector<Placed> m_placed;
        //! Level 9's houses (SuburbHouses.h): which one, where its middle stands, turned by m_yaw (a quarter turn).
        struct HousePlaced
        {
            Point m_at;
            float m_yaw;
            int m_variant;
        };
        std::vector<HousePlaced> m_houses;
        //! Level 9's street and yard props (SuburbProps.h): poles, wires (stretched by m_size), signs, fences, hedges...
        struct PropPlaced
        {
            Point m_at;
            float m_yaw;
            int m_kind;
            Point m_size; // the stretch (wires); 1, 1, 1 for the rest
        };
        std::vector<PropPlaced> m_suburbProps;
        std::vector<Box> m_blockers;  // solid but drawn by their models (houses, trunks, lamp posts)
        std::vector<Box> m_walkables; // physics floors only (stair steps): stood on, never pushed out of like a wall
        std::vector<Box> m_water;     // real water you swim in (Level 37's deep pools): its top is the surface
        //! Water dripping from the ceiling (Level 37): a drop forms, falls from m_top to m_bottom, splashes; every m_period s.
        struct Drip
        {
            float m_x, m_y, m_top, m_bottom, m_period, m_phase;
        };
        std::vector<Drip> m_drips;
        std::vector<Point> m_noclipSpots; // on the floor, in the middle of a cell
        //! Ways into other levels besides the tears (owner, Nov 27: "doorways or stairs or a drop off into water").
        struct Exit
        {
            Point m_at;      // door: on the wall's face, at the floor; stairs and water: the middle of the hole
            float m_yaw;     // radians: the way the door faces / the way the stairs go down (0 = toward -Y)
            int m_kind;      // 0 EXIT door, 1 stairs down, 2 drop into water, 3 a fall into the void (no model),
                             // 4 a drain at a deep pool's bottom (no model; m_at.m_z is the bottom),
                             // 5 Level 40's revolving door (its model is a landmark; walked into, to Level 9, 10 or 11),
                             // 6 a hollow that no-clips you (Level 47's dead trees; walked into, to a level chosen by the place)
            float m_halfX;   // the hole's half size (stairs, water), turned with m_yaw
            float m_halfY;
        };
        std::vector<Exit> m_exits;
        std::vector<Box> m_floorParts;    // the floor in pieces round a hole (stairs, water); empty: m_floor whole
        bool m_hasSlabs = true;           // false: no floor or ceiling (the empty chunks around the intro facility)
        bool m_roofed = false;        // an indoor part of an outdoor level (Level 38's folded rooms): ceiling and lights after all
        bool m_lit = false;           // outdoors, but its lights drawn (no ceiling): Level 45's towers, whose ceilings are their models
        std::vector<Box> m_frames;        // Breach 4-A's hazard-striped frame (columns and lintel)
        std::vector<Box> m_voids;         // the breach itself where it is not a way out (Level 0's end of Breach 4-A)
        std::vector<Box> m_screens;       // glowing terminal screens
        struct Pickup
        {
            Point m_at;  // on the floor
            int m_kind;  // 0 scrap, 1 wire, 2 fuel, 3 Almond Water, 4 Foundation document, 5 odd sample
            int m_index; // its number in this chunk (with the chunk, a lasting id: collected ones stay gone)
        };
        std::vector<Pickup> m_pickups;    // supplies to gather for the forward base
        struct Clutter
        {
            Point m_at;     // on the floor: the prop's origin
            float m_yaw;    // radians, 0 = front facing +Y
            int m_kind;     // index into Clutter::Kinds (ClutterCatalog.h)
        };
        std::vector<Clutter> m_clutter;   // everything that has ended up in here: furniture, junk, lost belongings
    };

    //! The intro facility (style 3): where the player starts, the terminal, and Breach 4-A.
    struct Facility
    {
        static constexpr float StartX = 10.0f, StartY = 6.0f;      // corridor start, facing north (+Y)
        static constexpr float TerminalX = 19.4f, TerminalY = 16.0f; // kiosk in the briefing room, screen facing west
        static constexpr float BreachX = 10.0f, BreachY = 40.0f;    // Breach 4-A in the middle of the breach chamber
    };
    //! Breach 4-A's Level 0 end: against the spawn room's back (south) wall, where the Foundation punched through.
    struct Level0Breach
    {
        static constexpr float X = 2.0f, Y = -11.6f;     // the breach (the spawn room's south wall face is at y -11.9)
        static constexpr float ArriveX = 2.0f, ArriveY = -9.0f; // where you step out, facing north into the room
    };

    //! Builds the layout of one chunk. shift > 0: the same chunk after it has rearranged itself that many times
    //! (low sanity): new interior walls, rooms and clutter; its border doorways, lights, supplies and noclip spot
    //! stay, and its maze still reaches every cell, so the way back to the base and to the tears always stays open.
    ChunkLayout GenerateChunk(const Settings& settings, int chunkX, int chunkY, int shift = 0);

    //! Which chunk a world position falls in.
    void WorldToChunk(const Settings& settings, float x, float y, int& chunkX, int& chunkY);

    //! Center of the spawn cell (cell 0,0 of chunk 0,0), on the floor.
    Point SpawnPoint(const Settings& settings);

    //! Is the wall segment on a chunk border open (a doorway)?
    //! vertical == true: the line x = lineIndex (in cells), segment from cell y = cell to cell + 1.
    //! vertical == false: the line y = lineIndex, segment from cell x = cell to cell + 1.
    bool IsBorderOpen(const Settings& settings, bool vertical, int lineIndex, int cell);

    //! The way to face from (x, y) for the longest, widest clear view (yaw in radians, 0 = facing +Y,
    //! positive turns toward -X), so the player never spawns staring at a wall.
    float OpenestYaw(const Settings& settings, float x, float y);

    //! 0..1 "darkness" of the area around a world cell; above (1 - darkZoneShare) the lights are dead or gone.
    float DarkZoneValue(const Settings& settings, int cellX, int cellY);

    //! Level 0's sub-areas (the wiki's "Threshold"), one per chunk: 0 the halls, 1 Pillars, 2 Arches, 3 Holes,
    //! 4 a Blackout Zone, 5 a Red Room (2 x 2 chunks, closed on itself). The chunks round the spawn are always halls.
    int Level0Zone(const Settings& settings, int chunkX, int chunkY);

    //! Level 2's unreasonably hot stretches (the wiki), one chunk each: it hurts to stay in one.
    bool Level2Hot(const Settings& settings, int chunkX, int chunkY);
} // namespace NoclipProtocol::Level0
