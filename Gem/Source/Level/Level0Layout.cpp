#include "Level0Layout.h"
#include "ClutterCatalog.h"
#include "SuburbHouses.h"
#include "SuburbProps.h"
#include "LevelRecipes.h"
#include <cstring>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <initializer_list>
#include <utility>
#include <vector>

namespace NoclipProtocol::Level0
{
    namespace
    {
        // Small, fast, platform-independent hashing and RNG, so every machine gets identical maps.
        uint64_t Mix(uint64_t z)
        {
            z += 0x9E3779B97F4A7C15ull;
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
            return z ^ (z >> 31);
        }

        uint64_t Hash(uint64_t seed, int64_t a, int64_t b = 0, int64_t c = 0, int64_t d = 0)
        {
            uint64_t h = Mix(seed);
            h = Mix(h ^ static_cast<uint64_t>(a));
            h = Mix(h ^ static_cast<uint64_t>(b));
            h = Mix(h ^ static_cast<uint64_t>(c));
            h = Mix(h ^ static_cast<uint64_t>(d));
            return h;
        }

        float Unit(uint64_t h) // [0, 1)
        {
            return static_cast<float>(h >> 40) / static_cast<float>(1ull << 24);
        }

        class Rng
        {
        public:
            explicit Rng(uint64_t seed) : m_state(seed) {}
            uint64_t Next() { m_state += 0x9E3779B97F4A7C15ull; return Mix(m_state); }
            float NextUnit() { return Unit(Next()); }
            int NextInt(int n) { return n <= 1 ? 0 : static_cast<int>(Next() % static_cast<uint64_t>(n)); }

        private:
            uint64_t m_state;
        };

        int FloorDiv(int a, int b)
        {
            int q = a / b;
            if ((a % b != 0) && ((a < 0) != (b < 0)))
            {
                --q;
            }
            return q;
        }

        int Mod(int a, int b)
        {
            int m = a % b;
            return m < 0 ? m + b : m;
        }

        enum : int64_t
        {
            TagBorderGuaranteed = 11,
            TagBorderExtra = 12,
            TagChunk = 13,
            TagLight = 14,
            TagZone = 15,
            TagDecal = 16,
            TagSmallRoom = 17,
            TagSpawnLight = 18,
            TagProp = 19,
            TagNoclip = 20,
            TagPickup = 21,
            TagClutter = 22,
            TagExit = 23,
        };

        float Smooth(float t) { return t * t * (3.0f - 2.0f * t); }
    } // namespace

    bool IsBorderOpen(const Settings& settings, bool vertical, int lineIndex, int cell)
    {
        const int n = settings.m_chunkCells;
        const int segment = FloorDiv(cell, n); // which chunk-side this edge belongs to
        const int local = Mod(cell, n);

        // Two guaranteed doorways per chunk side, at hashed positions (always different).
        const uint64_t h = Hash(settings.m_seed, TagBorderGuaranteed, vertical ? 1 : 0, lineIndex, segment);
        const int first = static_cast<int>(h % static_cast<uint64_t>(n));
        const int second = (first + 1 + static_cast<int>((h >> 32) % static_cast<uint64_t>(std::max(1, n - 1)))) % n;
        if (local == first || local == second)
        {
            return true;
        }
        return Unit(Hash(settings.m_seed, TagBorderExtra, vertical ? 1 : 0, lineIndex, cell)) < settings.m_borderExtraOpen;
    }

    int Level0Zone(const Settings& settings, int chunkX, int chunkY)
    {
        if (settings.m_style != 0 || settings.m_catalog >= 0 || settings.m_scene != 0 || (std::abs(chunkX) <= 2 && std::abs(chunkY) <= 2))
        {
            return 0;
        }
        // a Red Room: 2 x 2 chunks, rare
        const int rx = chunkX >= 0 ? chunkX / 2 : (chunkX - 1) / 2, ry = chunkY >= 0 ? chunkY / 2 : (chunkY - 1) / 2;
        if (Unit(Hash(settings.m_seed, TagZone, rx, ry, 611)) < 0.02f && !(std::abs(rx) <= 1 && std::abs(ry) <= 1))
        {
            return 5;
        }
        const float u = Unit(Hash(settings.m_seed, TagZone, chunkX, chunkY, 610));
        return u < 0.09f ? 1 : u < 0.15f ? 2 : u < 0.19f ? 3 : u < 0.24f ? 4 : 0;
    }

    bool Level2Hot(const Settings& settings, int chunkX, int chunkY)
    {
        return settings.m_style == 2 && settings.m_catalog < 0 && settings.m_scene == 0 && !(std::abs(chunkX) <= 1 && std::abs(chunkY) <= 1)
            && Unit(Hash(settings.m_seed, TagZone, chunkX, chunkY, 622)) < 0.08f;
    }

    float DarkZoneValue(const Settings& settings, int cellX, int cellY)
    {
        // Smooth value noise over a coarse lattice, so dark zones are connected blobs, not random dark cells.
        const float scale = std::max(1.0f, settings.m_darkZoneScale);
        const float fx = static_cast<float>(cellX) / scale;
        const float fy = static_cast<float>(cellY) / scale;
        const int x0 = static_cast<int>(std::floor(fx));
        const int y0 = static_cast<int>(std::floor(fy));
        const float tx = Smooth(fx - static_cast<float>(x0));
        const float ty = Smooth(fy - static_cast<float>(y0));
        auto lattice = [&](int x, int y) { return Unit(Hash(settings.m_seed, TagZone, x, y)); };
        const float a = lattice(x0, y0) + (lattice(x0 + 1, y0) - lattice(x0, y0)) * tx;
        const float b = lattice(x0, y0 + 1) + (lattice(x0 + 1, y0 + 1) - lattice(x0, y0 + 1)) * tx;
        return a + (b - a) * ty;
    }

    void WorldToChunk(const Settings& settings, float x, float y, int& chunkX, int& chunkY)
    {
        const float chunkSize = settings.m_cellSize * static_cast<float>(settings.m_chunkCells);
        chunkX = static_cast<int>(std::floor(x / chunkSize));
        chunkY = static_cast<int>(std::floor(y / chunkSize));
    }

    void ApplyStyle(Settings& settings)
    {
        if (settings.m_style == 1)
        {
            // Level 1: a huge, damp concrete warehouse / parking garage. Big 8 m bays, a column on almost every
            // corner, few walls (concrete partitions), high ceiling, long strip lights, crates stacked about.
            settings.m_chunkCells = 6;
            settings.m_cellSize = 8.0f;
            settings.m_ceilingHeight = 5.0f;
            settings.m_wallThickness = 0.3f;
            settings.m_openFraction = 0.8f;
            settings.m_borderExtraOpen = 0.5f;
            settings.m_roomChance = 0.5f;
            settings.m_pillarChance = 0.9f;
            settings.m_pillarSize = 0.9f;
            settings.m_spawnRoomRadius = 1;
            settings.m_darkZoneScale = 3.0f;
            settings.m_decalChance = 0.45f;
            settings.m_lightSpacing = 1;
            settings.m_propChance = 0.2f;
            settings.m_clutterChance = 0.65f;
            settings.m_scatterChance = 0.3f;
        }
        else if (settings.m_style == 3)
        {
            // The intro facility: one chunk big enough to hold it, nothing generated.
            settings.m_chunkCells = 1;
            settings.m_cellSize = 64.0f;
            settings.m_ceilingHeight = 3.2f;
            settings.m_wallThickness = 0.3f;
            settings.m_spawnRoomRadius = 0;
            settings.m_noclipChance = 0.0f;
            settings.m_lightSpacing = 1;
            settings.m_propChance = 0.0f;
            settings.m_clutterChance = 0.0f;
            settings.m_scatterChance = 0.0f;
        }
        else if (settings.m_style == 2)
        {
            settings.m_pickupChance = 0.03f; // small cells: fewer per cell
            // Level 2: cramped maintenance tunnels. 3 m cells, almost no loops, low ceiling, pipes along the walls,
            // a caged bulb every other cell at most.
            settings.m_chunkCells = 8;
            settings.m_cellSize = 3.0f;
            settings.m_ceilingHeight = 2.6f;
            settings.m_wallThickness = 0.25f;
            settings.m_openFraction = 0.06f;
            settings.m_borderExtraOpen = 0.1f;
            settings.m_roomChance = 0.12f;
            settings.m_pillarChance = 0.0f;
            settings.m_spawnRoomRadius = 1;
            settings.m_darkZoneScale = 4.0f;
            settings.m_decalChance = 0.35f;
            settings.m_lightSpacing = 2;
            settings.m_propChance = 0.65f;
            settings.m_clutterChance = 0.5f;
            settings.m_scatterChance = 0.4f;
        }
    }

    void ApplyCatalog(Settings& settings, int number, int layout, int light)
    {
        static const int nearest[7] = { 0, 1, 2, 0, 1, 0, 2 };
        settings.m_catalog = number;
        settings.m_layout = layout < 0 || layout > 6 ? 0 : layout;
        settings.m_light = light < 0 || light > 4 ? 1 : light;
        settings.m_style = nearest[settings.m_layout];
        ApplyStyle(settings);
        settings.m_spawnRoomRadius = 1;
        settings.m_wallHeight = 0.0f;
        settings.m_propChance = 0.0f; // the hand-made levels' crates and pipes need their own pieces
        switch (settings.m_layout)
        {
        case 0: // rooms: Level 0's grid
            settings.m_chunkCells = 6; settings.m_cellSize = 4.0f; settings.m_ceilingHeight = 3.0f;
            break;
        case 1: // halls: Level 1's bays
            settings.m_chunkCells = 6; settings.m_cellSize = 8.0f; settings.m_ceilingHeight = 5.0f;
            break;
        case 2: // corridors: Level 2's tunnels
            settings.m_chunkCells = 8; settings.m_cellSize = 3.0f; settings.m_ceilingHeight = 2.6f;
            break;
        case 3: // outdoor: open ground, low fences and hedges, a few big blocks (sheds, trees, rocks), the sky far overhead
            settings.m_chunkCells = 6; settings.m_cellSize = 10.0f; settings.m_ceilingHeight = 8.0f; settings.m_wallHeight = 2.4f;
            settings.m_spawnRoomRadius = 0;
            settings.m_openFraction = 1.0f; settings.m_borderExtraOpen = 1.0f; settings.m_roomChance = 0.0f;
            settings.m_pillarChance = 0.3f; settings.m_pillarSize = 2.6f; settings.m_lightSpacing = 1;
            settings.m_decalChance = 0.0f; settings.m_clutterChance = 0.0f; settings.m_scatterChance = 0.0f; // no Backrooms junk outside
            break;
        case 4: // caves: wide winding tunnels, thick rock columns
            settings.m_chunkCells = 6; settings.m_cellSize = 5.0f; settings.m_ceilingHeight = 4.5f;
            settings.m_openFraction = 0.3f; settings.m_borderExtraOpen = 0.2f; settings.m_roomChance = 0.3f;
            settings.m_pillarChance = 0.85f; settings.m_pillarSize = 1.6f; settings.m_lightSpacing = 2;
            settings.m_clutterChance = 0.2f;
            break;
        case 5: // water: wide flooded rooms and pools
            settings.m_chunkCells = 6; settings.m_cellSize = 6.0f; settings.m_ceilingHeight = 3.5f;
            settings.m_openFraction = 0.6f; settings.m_borderExtraOpen = 0.4f; settings.m_roomChance = 0.6f;
            settings.m_pillarChance = 0.5f; settings.m_pillarSize = 0.7f; settings.m_decalChance = 0.0f;
            settings.m_clutterChance = 0.1f; settings.m_scatterChance = 0.05f;
            break;
        case 6: // stairs and shafts: narrow and very tall
            settings.m_chunkCells = 8; settings.m_cellSize = 3.0f; settings.m_ceilingHeight = 7.0f;
            settings.m_openFraction = 0.08f; settings.m_roomChance = 0.1f;
            break;
        }
        // Light: how much of the level sits in dead zones, and how many lights work where it doesn't.
        static const float dark[5] = { 0.05f, 0.3f, 0.5f, 0.7f, 1.0f };
        static const float working[5] = { 0.95f, 0.75f, 0.55f, 0.4f, 0.0f };
        settings.m_darkZoneShare = dark[settings.m_light];
        settings.m_workingLights = (settings.m_workingLights / 0.66f < 1.0f ? settings.m_workingLights / 0.66f : 1.0f) * working[settings.m_light];

        // The level's own recipe from its wiki page (Levels/catalog.py -> LevelRecipes.h): sizes, how open, how full,
        // and which clutter and scenes it has. Negative values keep the layout's.
        settings.m_kindWeight = nullptr;
        settings.m_sceneWeight = nullptr;
        if (number < 0 || number >= Catalog::RecipeCount)
        {
            return;
        }
        const Catalog::Recipe& r = Catalog::Recipes[number];
        if (r.m_ceiling > 0.0f) { settings.m_ceilingHeight = r.m_ceiling; }
        if (r.m_cell > 0.0f) { settings.m_cellSize = r.m_cell; }
        if (r.m_open >= 0.0f) { settings.m_openFraction = r.m_open; }
        if (r.m_rooms >= 0.0f) { settings.m_roomChance = r.m_rooms; }
        if (r.m_pillars >= 0.0f) { settings.m_pillarChance = r.m_pillars; }
        if (r.m_clutter >= 0.0f) { settings.m_clutterChance = r.m_clutter; }
        if (r.m_scatter >= 0.0f) { settings.m_scatterChance = r.m_scatter; }
        if (r.m_wall >= 0.0f) { settings.m_wallHeight = r.m_wall; }
        if (r.m_lightSpacing > 0) { settings.m_lightSpacing = r.m_lightSpacing; }
        static short kinds[Catalog::RecipeKindCount];
        static short scenes[Catalog::RecipeSceneCount];
        if (r.m_propCount > 0)
        {
            for (short& w : kinds) { w = 0; }
            for (short& w : scenes) { w = 0; }
            for (int i = r.m_propFirst; i < r.m_propFirst + r.m_propCount; ++i)
            {
                const Catalog::RecipeProp& prop = Catalog::RecipeProps[i];
                (prop.m_scene ? scenes : kinds)[prop.m_index] = prop.m_weight;
            }
            settings.m_kindWeight = kinds;
            settings.m_sceneWeight = scenes;
        }
    }

    int KindWeight(const Settings& settings, int kind, int level)
    {
        return settings.m_kindWeight ? settings.m_kindWeight[kind] : Clutter::Kinds[kind].m_weight[level];
    }

    int SceneWeight(const Settings& settings, int scene, int level)
    {
        return settings.m_sceneWeight ? settings.m_sceneWeight[scene] : Clutter::Scenes[scene].m_weight[level];
    }

    Point SpawnPoint(const Settings& settings)
    {
        if (settings.m_style == 3)
        {
            return Point{ Facility::StartX, Facility::StartY, 0.0f };
        }
        return Point{ settings.m_cellSize * 0.5f, settings.m_cellSize * 0.5f, 0.0f };
    }

    namespace
    {
        // Breach 4-A's frame: two hazard-striped columns and a lintel around a 3 m wide hole, facing along Y.
        void AddBreachFrame(ChunkLayout& layout, float cx, float cy)
        {
            layout.m_frames.push_back(Box{ cx - 1.7f, cy, 1.45f, 0.4f, 0.6f, 2.9f });
            layout.m_frames.push_back(Box{ cx + 1.7f, cy, 1.45f, 0.4f, 0.6f, 2.9f });
            layout.m_frames.push_back(Box{ cx, cy, 3.03f, 3.8f, 0.6f, 0.26f });
        }

        // Site-[REDACTED], Sublevel 4: a corridor from the lift, the briefing room with the terminal off its east side,
        // and the breach chamber at the far end where Breach 4-A hangs in its frame.
        ChunkLayout GenerateFacility(const Settings& settings, int chunkX, int chunkY)
        {
            ChunkLayout layout;
            layout.m_chunkX = chunkX;
            layout.m_chunkY = chunkY;
            if (chunkX != 0 || chunkY != 0)
            {
                layout.m_hasSlabs = false;
                return layout;
            }
            const float h = settings.m_ceilingHeight;
            const float t = settings.m_wallThickness;
            auto wall = [&](float x0, float y0, float x1, float y1)
            {
                const bool alongX = std::fabs(y1 - y0) < 0.01f;
                layout.m_walls.push_back(alongX
                    ? Box{ (x0 + x1) * 0.5f, y0, h * 0.5f, std::fabs(x1 - x0) + t, t, h }
                    : Box{ x0, (y0 + y1) * 0.5f, h * 0.5f, t, std::fabs(y1 - y0) + t, h });
            };
            // Corridor x 8..12, y 4..32 (door to the briefing room at y 15..17).
            wall(8, 4, 8, 32);
            wall(12, 4, 12, 15);
            wall(12, 17, 12, 32);
            wall(8, 4, 12, 4);
            // Briefing room x 12..20, y 12..20.
            wall(12, 12, 20, 12);
            wall(12, 20, 20, 20);
            wall(20, 12, 20, 20);
            // Breach chamber x 4..16, y 32..44, open to the corridor at x 8..12.
            wall(4, 32, 8, 32);
            wall(12, 32, 16, 32);
            wall(4, 32, 4, 44);
            wall(16, 32, 16, 44);
            wall(4, 44, 16, 44);
            // Columns at the chamber's corners (hazard bands, like the Foundation marks a containment area).
            for (float cx : { 4.6f, 15.4f })
            {
                for (float cy : { 32.6f, 43.4f })
                {
                    layout.m_pillars.push_back(Box{ cx, cy, h * 0.5f, 0.7f, 0.7f, h });
                }
            }
            // Strip lights: down the corridor, two in the briefing room, four in the chamber (one of them failing).
            for (float y = 6.0f; y <= 30.0f; y += 4.0f)
            {
                layout.m_lights.push_back(Light{ Point{ 10.0f, y, h }, LightState::Working });
            }
            layout.m_lights.push_back(Light{ Point{ 16.0f, 14.0f, h }, LightState::Working });
            layout.m_lights.push_back(Light{ Point{ 16.0f, 18.0f, h }, LightState::Working });
            layout.m_lights.push_back(Light{ Point{ 7.0f, 36.0f, h }, LightState::Working });
            layout.m_lights.push_back(Light{ Point{ 13.0f, 36.0f, h }, LightState::Working });
            layout.m_lights.push_back(Light{ Point{ 7.0f, 42.0f, h }, LightState::Working });
            layout.m_lights.push_back(Light{ Point{ 13.0f, 42.0f, h }, LightState::Flickering });
            // The terminal (a prop: a kiosk), and the breach (a noclip spot that stays sealed until the briefing is accepted).
            layout.m_props.push_back(Box{ Facility::TerminalX + 0.1f, Facility::TerminalY, 0.6f, 0.5f, 0.9f, 1.2f });
            layout.m_screens.push_back(Box{ Facility::TerminalX - 0.18f, Facility::TerminalY, 1.42f, 0.04f, 0.78f, 0.46f });
            layout.m_noclipSpots.push_back(Point{ Facility::BreachX, Facility::BreachY, 0.0f });
            AddBreachFrame(layout, Facility::BreachX, Facility::BreachY);
            // Slabs covering the whole facility.
            layout.m_floor = Box{ 12.0f, 24.0f, -0.05f, 24.0f, 48.0f, 0.1f };
            layout.m_ceiling = Box{ 12.0f, 24.0f, h + 0.05f, 24.0f, 48.0f, 0.1f };
            return layout;
        }
    } // namespace

    namespace
    {
        // Level 9, the wiki's "The Suburbs": midnight in an endless neighbourhood. A grid of streets (wet dark asphalt, no
        // lane paint, puddles), stone sidewalks along them, and between them blocks of four big lots, each with a full-size
        // ranch house you can walk into (SuburbHouses.h, Tools/Levels/make_houses.py): siding, a pitched roof, rooms with
        // furniture, some with a garage and a driveway. Lawns of real grass, dead trees, now and then an empty lot left to
        // grow long, and street lamps that are mostly dead. Streets run every sixth cell (10 m): a block is 50 x 50 m, four
        // 25 x 25 m lots, the two on each side facing their street. Endless, like every level: a block is built whole by
        // the chunk holding its first cell, from its own numbers alone.
        // The owner, Nov 28: "bigger suburban type houses all need to be able to be entered and they need to be realistic".
        constexpr int SuburbPeriod = 6;

        struct Rect
        {
            float m_x0, m_y0, m_x1, m_y1;
            bool Overlaps(const Rect& o, float by) const
            {
                return std::min(m_x1, o.m_x1) - std::max(m_x0, o.m_x0) > by && std::min(m_y1, o.m_y1) - std::max(m_y0, o.m_y0) > by;
            }
        };

        // A house's local point turned by a quarter turn (west lots +90 degrees, east lots -90) and moved to (cx, cy).
        Point HouseToWorld(float lx, float ly, float cx, float cy, bool west)
        {
            return west ? Point{ cx - ly, cy + lx, 0.0f } : Point{ cx + ly, cy - lx, 0.0f };
        }

        int ClutterKind(const char* name)
        {
            for (int k = 0; k < Clutter::KindCount; ++k)
            {
                if (std::strcmp(Clutter::Kinds[k].m_name, name) == 0)
                {
                    return k;
                }
            }
            return -1;
        }

        //! A prop on the street or in a yard, turned by a quarter turn q (0..3, counter-clockwise), its solid boxes with it.
        void AddProp(ChunkLayout& layout, int kind, float x, float y, int q, float z = 0.0f)
        {
            q &= 3;
            layout.m_suburbProps.push_back(ChunkLayout::PropPlaced{ Point{ x, y, z }, static_cast<float>(q) * 1.5707963f, kind,
                Point{ 1.0f, 1.0f, 1.0f } });
            const Suburb::PropInfo& info = Suburb::Props[kind];
            for (int i = 0; i < info.m_solidCount; ++i)
            {
                const Suburb::LocalBox& b = info.m_solids[i];
                float cx = b.m_cx, cy = b.m_cy, sx = b.m_sx, sy = b.m_sy;
                for (int t = 0; t < q; ++t)
                {
                    const float nx = -cy, ny = cx;
                    cx = nx; cy = ny;
                    std::swap(sx, sy);
                }
                layout.m_blockers.push_back(Box{ x + cx, y + cy, z + b.m_cz, sx, sy, b.m_sz });
            }
        }

        //! A run of fence or hedge (2.5 m pieces) from (x0, y0) to (x1, y1), along x or y; gap: which piece to leave out (-1 none).
        void AddRun(ChunkLayout& layout, int kind, float x0, float y0, float x1, float y1, int gap)
        {
            const bool alongX = std::fabs(x1 - x0) >= std::fabs(y1 - y0);
            const float length = alongX ? std::fabs(x1 - x0) : std::fabs(y1 - y0);
            const int pieces = static_cast<int>(length / 2.5f);
            for (int i = 0; i < pieces; ++i)
            {
                if (i == gap)
                {
                    continue;
                }
                const float t = (static_cast<float>(i) + 0.5f) * 2.5f / length;
                AddProp(layout, kind, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, alongX ? 0 : 1);
            }
        }

        void BuildBlock(const Settings& settings, ChunkLayout& layout, int bx, int by, float cell)
        {
            const float X0 = (static_cast<float>(bx * SuburbPeriod) + 1.0f) * cell;   // the block's inside, past its streets
            const float Y0 = (static_cast<float>(by * SuburbPeriod) + 1.0f) * cell;
            const float size = static_cast<float>(SuburbPeriod - 1) * cell;            // 50 m
            const float lot = size * 0.5f;
            const float setback = 6.0f;                                                 // the front yard
            for (int l = 0; l < 4; ++l)
            {
                const bool west = (l & 1) == 0;
                const float lx0 = X0 + (west ? 0.0f : lot), ly0 = Y0 + ((l & 2) ? lot : 0.0f);
                const Rect lotRect{ lx0, ly0, lx0 + lot, ly0 + lot };
                const uint64_t h = Hash(settings.m_seed, TagProp, bx * 4 + l, by, 909);
                std::vector<Rect> bare;   // no grass here: the house, its driveway and front walk
                const bool empty = Unit(Mix(h ^ 1)) < 0.08f;
                if (!empty)
                {
                    const int variant = static_cast<int>(Mix(h ^ 2) % static_cast<uint64_t>(Suburb::HouseCount));
                    const Suburb::House& house = Suburb::Houses[variant];
                    // The front (+y) faces the street: west lots face -x, east lots +x.
                    const float yaw = west ? 1.5707963f : -1.5707963f;
                    const float midX = (house.m_minX + house.m_maxX) * 0.5f;
                    const float cy = ly0 + lot * 0.5f + (west ? -midX : midX);
                    const float cx = west ? lx0 + setback + house.m_maxY : lx0 + lot - setback - house.m_maxY;
                    layout.m_houses.push_back(ChunkLayout::HousePlaced{ Point{ cx, cy, 0.0f }, yaw, variant });
                    for (int i = 0; i < house.m_solidCount; ++i)
                    {
                        const Suburb::LocalBox& b = house.m_solids[i];
                        const Point c = HouseToWorld(b.m_cx, b.m_cy, cx, cy, west);
                        layout.m_blockers.push_back(Box{ c.m_x, c.m_y, b.m_cz, b.m_sy, b.m_sx, b.m_sz });
                    }
                    for (int i = 0; i < house.m_walkableCount; ++i)
                    {
                        const Suburb::LocalBox& b = house.m_walkables[i];
                        const Point c = HouseToWorld(b.m_cx, b.m_cy, cx, cy, west);
                        layout.m_walkables.push_back(Box{ c.m_x, c.m_y, b.m_cz, b.m_sy, b.m_sx, b.m_sz });
                    }
                    // Most of its furniture is still there and some is gone; now and then the house is empty (the wiki:
                    // furnished and fairly new, but some are empty).
                    const bool emptied = Unit(Mix(h ^ 99)) < 0.15f;
                    for (int i = 0; i < house.m_furnitureCount && !emptied; ++i)
                    {
                        const Suburb::Furniture& f = house.m_furniture[i];
                        if (Unit(Mix(h ^ (100 + i))) < 0.2f)
                        {
                            continue;
                        }
                        const Point at = HouseToWorld(f.m_x, f.m_y, cx, cy, west);
                        layout.m_clutter.push_back(ChunkLayout::Clutter{ Point{ at.m_x, at.m_y, f.m_z }, f.m_yaw + yaw, f.m_kind });
                    }
                    const Point c0 = HouseToWorld(house.m_minX, house.m_minY, cx, cy, west);
                    const Point c1 = HouseToWorld(house.m_maxX, house.m_maxY, cx, cy, west);
                    bare.push_back(Rect{ std::min(c0.m_x, c1.m_x), std::min(c0.m_y, c1.m_y), std::max(c0.m_x, c1.m_x), std::max(c0.m_y, c1.m_y) });
                    // The front walk from the stoop to the street, and the driveway to the garage.
                    const float streetX = west ? lx0 : lx0 + lot, frontX = west ? cx - house.m_maxY : cx + house.m_maxY;
                    auto path = [&](float localX, float width)
                    {
                        const float y = HouseToWorld(localX, 0.0f, cx, cy, west).m_y;
                        const float a = std::min(streetX, frontX), b = std::max(streetX, frontX);
                        layout.m_sidewalks.push_back(Box{ (a + b) * 0.5f, y, 0.02f, b - a, width, 0.04f });
                        bare.push_back(Rect{ a, y - width * 0.5f, b, y + width * 0.5f });
                    };
                    path(house.m_doorX, 1.2f);
                    if (house.m_garage)
                    {
                        path(house.m_garageX, 3.4f);
                    }
                    // What makes it a street of homes: a mailbox at the end of the walk, bins by the drive, a hedge along
                    // the front, bushes at the corners, a fenced back yard, things left out in it, a car in the drive.
                    const int q = west ? 1 : 3;                   // props face the street, like the house
                    const float out = west ? -1.0f : 1.0f;        // towards the street, in x
                    const float backX = west ? cx + house.m_maxY : cx - house.m_maxY;  // the house's back wall
                    const float walkY = HouseToWorld(house.m_doorX, 0.0f, cx, cy, west).m_y;
                    const float driveY = house.m_garage ? HouseToWorld(house.m_garageX, 0.0f, cx, cy, west).m_y : 1e9f;
                    if (Unit(Mix(h ^ 40)) < 0.9f)
                    {
                        AddProp(layout, Suburb::PropMailbox, streetX - out * 0.6f, walkY + 1.0f, q);
                    }
                    if (Unit(Mix(h ^ 41)) < 0.65f)
                    {
                        const float by = house.m_garage ? driveY + 2.3f : walkY - 2.2f;
                        AddProp(layout, Unit(Mix(h ^ 42)) < 0.5f ? Suburb::PropBinGreen : Suburb::PropBinGrey, frontX + out * 0.7f, by, q);
                        if (Unit(Mix(h ^ 43)) < 0.5f)
                        {
                            AddProp(layout, Suburb::PropBinGrey, frontX + out * 0.7f, by + 0.7f, q);
                        }
                    }
                    const float hedgeRoll = Unit(Mix(h ^ 44));
                    if (hedgeRoll < 0.7f)
                    {
                        const int hedgeKind = hedgeRoll < 0.5f ? Suburb::PropHedge : Suburb::PropHedgeDry;
                        const float hx = frontX + out * 0.8f;
                        const float y0h = std::min(c0.m_y, c1.m_y) + 0.4f, y1h = std::max(c0.m_y, c1.m_y) - 0.4f;
                        for (float yy = y0h; yy + 2.5f <= y1h; yy += 2.5f)
                        {
                            const float mid = yy + 1.25f;
                            if (std::fabs(mid - walkY) < 2.0f || std::fabs(mid - driveY) < 3.2f)
                            {
                                continue;
                            }
                            AddProp(layout, hedgeKind, hx, mid, 1);
                        }
                    }
                    if (Unit(Mix(h ^ 45)) < 0.6f)
                    {
                        const int bushKind = Unit(Mix(h ^ 46)) < 0.7f ? Suburb::PropBush : Suburb::PropBushDry;
                        AddProp(layout, bushKind, frontX + out * 0.9f, std::min(c0.m_y, c1.m_y) - 0.8f, 0);
                        if (!house.m_garage)
                        {
                            AddProp(layout, bushKind, frontX + out * 0.9f, std::max(c0.m_y, c1.m_y) + 0.8f, 0);
                        }
                    }
                    // The back yard: fenced on three sides (a gap for a gate), half the time.
                    const float fenceRoll = Unit(Mix(h ^ 47));
                    if (fenceRoll < 0.55f)
                    {
                        const int fenceKind = fenceRoll < 0.3f ? Suburb::PropPicketFence : Suburb::PropChainFence;
                        const float farX = west ? lx0 + lot - 0.15f : lx0 + 0.15f;
                        const int gap = static_cast<int>(Mix(h ^ 48) % 10ull);
                        AddRun(layout, fenceKind, farX, ly0 + 0.15f, farX, ly0 + lot - 0.15f, gap);
                        const float fx0 = std::min(backX, farX), fx1 = std::max(backX, farX);
                        AddRun(layout, fenceKind, fx0, ly0 + 0.15f, fx1, ly0 + 0.15f, -1);
                        AddRun(layout, fenceKind, fx0, ly0 + lot - 0.15f, fx1, ly0 + lot - 0.15f, -1);
                    }
                    // Things left out in it (the wiki: some have fully furnished back yards).
                    const float yardX = (backX + (west ? lx0 + lot : lx0)) * 0.5f;
                    if (Unit(Mix(h ^ 49)) < 0.45f)
                    {
                        AddProp(layout, Suburb::PropPatioSet, yardX, walkY - 1.0f, 0);
                        AddProp(layout, Suburb::PropGrill, yardX - out * 1.6f, walkY + 1.6f, 0);
                    }
                    if (Unit(Mix(h ^ 50)) < 0.3f)
                    {
                        AddProp(layout, Suburb::PropSwingSet, yardX + out * 1.5f, ly0 + lot * 0.5f + (walkY > ly0 + lot * 0.5f ? -6.0f : 6.0f), 1);
                    }
                    else if (Unit(Mix(h ^ 51)) < 0.2f)
                    {
                        AddProp(layout, Suburb::PropPaddlingPool, yardX, ly0 + lot * 0.5f + (walkY > ly0 + lot * 0.5f ? -6.0f : 6.0f), 0);
                    }
                    // A car in the drive, nose to the garage.
                    if (house.m_garage && Unit(Mix(h ^ 52)) < 0.45f)
                    {
                        static const char* const cars[3] = { "CarGrey", "CarBlue", "CarRed" };
                        const int kind = ClutterKind(cars[Mix(h ^ 53) % 3ull]);
                        if (kind >= 0)
                        {
                            layout.m_clutter.push_back(ChunkLayout::Clutter{ Point{ (streetX + frontX) * 0.5f, driveY, 0.0f },
                                west ? 1.5707963f : -1.5707963f, kind });
                            layout.m_blockers.push_back(Box{ (streetX + frontX) * 0.5f, driveY, 0.7f, 4.4f, 1.9f, 1.4f });
                        }
                    }
                    // A dead tree in the front yard, often one out back.
                    const float side = Unit(Mix(h ^ 3)) < 0.5f ? -1.0f : 1.0f;
                    const float ty = ly0 + lot * 0.5f + side * lot * 0.33f;
                    if (Unit(Mix(h ^ 4)) < 0.7f)
                    {
                        const Point tree{ west ? lx0 + setback * 0.5f : lx0 + lot - setback * 0.5f, ty, 0.0f };
                        layout.m_placed.push_back({ tree, Unit(Mix(h ^ 5)) * 6.2831853f, 0 });
                        layout.m_blockers.push_back(Box{ tree.m_x, tree.m_y, 2.0f, 0.7f, 0.7f, 4.0f });
                    }
                    if (Unit(Mix(h ^ 6)) < 0.5f)
                    {
                        const Point tree{ west ? lx0 + lot - 3.0f : lx0 + 3.0f, ly0 + lot * 0.5f - side * lot * 0.25f, 0.0f };
                        layout.m_placed.push_back({ tree, Unit(Mix(h ^ 7)) * 6.2831853f, 0 });
                        layout.m_blockers.push_back(Box{ tree.m_x, tree.m_y, 2.0f, 0.7f, 0.7f, 4.0f });
                    }
                }
                if (empty && Unit(Mix(h ^ 60)) < 0.5f)
                {
                    // The wiki's playground: tube structures with glowing round windows, in the middle of an empty lot.
                    AddProp(layout, Suburb::PropPlayground, lx0 + lot * 0.5f, ly0 + lot * 0.5f, static_cast<int>(Mix(h ^ 61) & 1ull));
                }
                // Grass over the lot in 5 m patches (Assets/Models/Foliage): mown short, long at the edges, dry spots;
                // none under the house or on the paths. An empty lot is left to grow long.
                const float patch = 5.0f;
                const int count = static_cast<int>(lot / patch);
                for (int i = 0; i < count; ++i)
                {
                    for (int j = 0; j < count; ++j)
                    {
                        const float px = lx0 + (static_cast<float>(i) + 0.5f) * patch, py = ly0 + (static_cast<float>(j) + 0.5f) * patch;
                        const Rect here{ px - patch * 0.5f, py - patch * 0.5f, px + patch * 0.5f, py + patch * 0.5f };
                        bool clear = true;
                        for (const Rect& r : bare)
                        {
                            clear = clear && !here.Overlaps(r, 0.4f);
                        }
                        if (!clear)
                        {
                            continue;
                        }
                        const uint64_t g = Mix(h ^ (300 + i * count + j));
                        const float roll = Unit(g);
                        const bool edge = i == 0 || j == 0 || i == count - 1 || j == count - 1;
                        const int kind = empty ? (roll < 0.7f ? 6 : 7) : (roll < 0.08f ? 7 : (edge && roll < 0.3f ? 6 : 5));
                        // Quarter turns only: a patch is square, so neighbours still meet edge to edge.
                        layout.m_placed.push_back({ Point{ px, py, 0.0f }, static_cast<float>((g >> 20) & 3ull) * 1.5707963f, kind });
                    }
                }
                (void)lotRect;
            }
        }

        // Level 10, the wiki's "Bumper Crop": endless wheat and barley in 50 m plots split by rows of trees and shrubs,
        // a dirt road every third line, still lakes, empty barns and sheds. Kinds: 5-7 grass, 8 wheat, 9 barley,
        // 10 tree, 11 shrub, 12 barn, 13 shed (EndlessLevelComponent's landmarks). Every fifth cell (10 m) is a line.
        constexpr int FieldPeriod = 5;

        void BuildPlot(const Settings& settings, ChunkLayout& layout, int px, int py, float cell)
        {
            const float x0 = (static_cast<float>(px * FieldPeriod) + 1.0f) * cell;
            const float y0 = (static_cast<float>(py * FieldPeriod) + 1.0f) * cell;
            const float size = static_cast<float>(FieldPeriod - 1) * cell; // 40 m
            const uint64_t h = Hash(settings.m_seed, TagProp, px * 7919 + 13, py * 104729 + 7);
            const float roll = Unit(h);
            const int crop = roll < 0.52f ? 8 : (roll < 0.8f ? 9 : (roll < 0.87f ? 0 : (roll < 0.93f ? 1 : 2))); // 0 fallow, 1 lake, 2 farmyard
            struct Rect { float x0, y0, x1, y1; };
            std::vector<Rect> bare;
            if (crop == 1)
            {
                // A still lake: dark glassy water in the middle, a margin of long grass.
                const float lake = 28.0f;
                layout.m_pools.push_back(Box{ x0 + size * 0.5f, y0 + size * 0.5f, 0.03f, lake, lake, 0.02f });
                bare.push_back(Rect{ x0 + (size - lake) * 0.5f + 0.5f, y0 + (size - lake) * 0.5f + 0.5f, x0 + (size + lake) * 0.5f - 0.5f, y0 + (size + lake) * 0.5f - 0.5f });
            }
            if (crop == 2)
            {
                // A farmyard in one corner: bare earth, an empty barn with its doors open, a tool shed.
                const int corner = static_cast<int>(Mix(h ^ 3) % 4ull);
                const float yx = corner & 1 ? x0 + size - 22.0f : x0, yy = corner & 2 ? y0 + size - 22.0f : y0;
                layout.m_sidewalks.push_back(Box{ yx + 11.0f, yy + 11.0f, 0.015f, 22.0f, 22.0f, 0.01f });
                bare.push_back(Rect{ yx, yy, yx + 22.0f, yy + 22.0f });
                const int q = static_cast<int>(Mix(h ^ 4) % 2ull) * 2;           // barn doors face along Y, either way
                const float bx = yx + 8.0f, by = yy + 11.0f;
                layout.m_placed.push_back({ Point{ bx, by, 0.0f }, static_cast<float>(q) * 1.5707963f, 12 });
                // Its walls (10 x 14 m, 4.2 m high): the long sides whole, each gable end with a 3.6 m doorway.
                layout.m_blockers.push_back(Box{ bx - 4.91f, by, 2.1f, 0.18f, 14.0f, 4.2f });
                layout.m_blockers.push_back(Box{ bx + 4.91f, by, 2.1f, 0.18f, 14.0f, 4.2f });
                for (float end : { -6.91f, 6.91f })
                {
                    layout.m_blockers.push_back(Box{ bx - 3.4f, by + end, 2.1f, 3.2f, 0.18f, 4.2f });
                    layout.m_blockers.push_back(Box{ bx + 3.4f, by + end, 2.1f, 3.2f, 0.18f, 4.2f });
                }
                const float sx = yx + 18.5f, sy = yy + (corner & 2 ? 4.0f : 18.0f);
                layout.m_placed.push_back({ Point{ sx, sy, 0.0f }, static_cast<float>(Mix(h ^ 5) % 4ull) * 1.5707963f, 13 });
                layout.m_blockers.push_back(Box{ sx, sy, 1.2f, 3.4f, 3.4f, 2.4f });
            }
            // The crop (or grass) in 8 m patches, never on the yard or the water; quarter turns so patches meet.
            const float patch = 8.0f;
            const int count = static_cast<int>(size / patch);
            for (int i = 0; i < count; ++i)
            {
                for (int j = 0; j < count; ++j)
                {
                    const float cx = x0 + (static_cast<float>(i) + 0.5f) * patch, cy = y0 + (static_cast<float>(j) + 0.5f) * patch;
                    bool clear = true;
                    for (const Rect& r : bare)
                    {
                        clear = clear && !(cx + patch * 0.5f > r.x0 && cx - patch * 0.5f < r.x1 && cy + patch * 0.5f > r.y0 && cy - patch * 0.5f < r.y1);
                    }
                    const uint64_t g = Mix(h ^ (100 + i * count + j));
                    const float yaw = static_cast<float>((g >> 20) & 3ull) * 1.5707963f;
                    if (!clear)
                    {
                        if (crop == 1)
                        {
                            continue;
                        }
                        continue;
                    }
                    int kind = crop == 8 || crop == 9 ? crop : (Unit(g) < 0.6f ? 6 : 7);
                    if (crop == 1 || crop == 2)
                    {
                        kind = Unit(g) < 0.5f ? 8 : 6; // round a lake or a yard: some wheat, some grass
                    }
                    layout.m_placed.push_back({ Point{ cx, cy, 0.0f }, yaw, kind });
                }
            }
        }

        void BuildFields(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_decals.clear();
            layout.m_clutter.clear();
            auto line = [](int g) { return Mod(g, FieldPeriod) == 0; };
            auto roadLine = [](int g) { return Mod(FloorDiv(g, FieldPeriod), 3) == 0; };
            for (int x = 0; x < n; ++x)
            {
                for (int y = 0; y < n; ++y)
                {
                    const int gx = baseX + x, gy = baseY + y;
                    const float x0 = static_cast<float>(gx) * cell, y0 = static_cast<float>(gy) * cell;
                    const float cx = x0 + cell * 0.5f, cy = y0 + cell * 0.5f;
                    const bool lx = line(gx), ly = line(gy);
                    const uint64_t h = Hash(settings.m_seed, TagProp, gx, gy);
                    if (!lx && !ly)
                    {
                        if (Mod(gx, FieldPeriod) == 1 && Mod(gy, FieldPeriod) == 1)
                        {
                            BuildPlot(settings, layout, FloorDiv(gx, FieldPeriod), FloorDiv(gy, FieldPeriod), cell);
                        }
                        continue;
                    }
                    const bool roadX = lx && roadLine(gx), roadY = ly && roadLine(gy);
                    if (roadX || roadY)
                    {
                        // A dirt road 5 m wide down the middle of the line (a crossing is a square), short grass either side.
                        const float wx = roadX ? 5.0f : cell, wy = roadY ? 5.0f : cell;
                        layout.m_roads.push_back(Box{ cx, cy, 0.012f, roadX && roadY ? 5.0f : wx, roadX && roadY ? 5.0f : wy, 0.02f });
                        if (roadX && roadY)
                        {
                            layout.m_roads.push_back(Box{ cx, cy, 0.012f, cell, 5.0f, 0.02f });
                            layout.m_roads.push_back(Box{ cx, cy, 0.012f, 5.0f, cell, 0.02f });
                        }
                        continue;
                    }
                    // A row of trees and shrubs along the line, long grass at their feet.
                    const bool alongY = lx; // the line x = gx runs along Y
                    for (int k = 0; k < 2; ++k)
                    {
                        const float t = (static_cast<float>(k) + 0.5f) * cell * 0.5f;
                        const float px = alongY ? cx + (Unit(Mix(h ^ (10 + k))) - 0.5f) * 1.2f : x0 + t;
                        const float py = alongY ? y0 + t : cy + (Unit(Mix(h ^ (10 + k))) - 0.5f) * 1.2f;
                        const float pick = Unit(Mix(h ^ (20 + k)));
                        if (pick < 0.12f)
                        {
                            continue; // a gap in the row
                        }
                        const int kind = pick < 0.55f ? 10 : 11;
                        layout.m_placed.push_back({ Point{ px, py, 0.0f }, Unit(Mix(h ^ (30 + k))) * 6.2831853f, kind });
                        if (kind == 10)
                        {
                            layout.m_blockers.push_back(Box{ px, py, 2.4f, 0.7f, 0.7f, 4.8f });
                        }
                        layout.m_placed.push_back({ Point{ alongY ? cx : x0 + t, alongY ? y0 + t : cy, 0.0f },
                            static_cast<float>(Mix(h ^ (40 + k)) % 4ull) * 1.5707963f, Unit(Mix(h ^ (50 + k))) < 0.7f ? 6 : 7 });
                    }
                }
            }
        }

        // Level 11, the wiki's "The City That Never Sleeps": an empty city on a block grid. A street every seventh cell
        // (10 m) round 60 m blocks: glass towers on plazas, concrete offices, dark brick blocks, brick shop rows round a
        // car park, small parks; kerb cars, street lamps, hydrants, bins, billboards. Kinds: 14 glass tower, 15 office,
        // 16 brick block, 17 shop row, 18 billboard (EndlessLevelComponent's landmarks); 2 street lamp, 10 tree, 5 grass.
        constexpr int CityPeriod = 7;

        void CityBuilding(ChunkLayout& layout, int kind, float x, float y, int q, float w, float l, float h)
        {
            layout.m_placed.push_back({ Point{ x, y, 0.0f }, static_cast<float>(q & 3) * 1.5707963f, kind });
            const bool turned = (q & 1) != 0;
            layout.m_blockers.push_back(Box{ x, y, h * 0.5f, turned ? l : w, turned ? w : l, h });
        }

        void BuildCityBlock(const Settings& settings, ChunkLayout& layout, int bx, int by, float cell)
        {
            const float x0 = (static_cast<float>(bx * CityPeriod) + 1.0f) * cell, y0 = (static_cast<float>(by * CityPeriod) + 1.0f) * cell;
            const float size = static_cast<float>(CityPeriod - 1) * cell; // 60 m
            const float walk = 3.0f;
            const uint64_t h = Hash(settings.m_seed, TagProp, bx * 6151 + 3, by * 92821 + 11);
            // The pavement round the block, a kerb high, in 10 m slabs so it never stretches.
            for (int i = 0; i < CityPeriod - 1; ++i)
            {
                const float t = (static_cast<float>(i) + 0.5f) * cell;
                layout.m_sidewalks.push_back(Box{ x0 + t, y0 + walk * 0.5f, 0.07f, cell, walk, 0.14f });
                layout.m_sidewalks.push_back(Box{ x0 + t, y0 + size - walk * 0.5f, 0.07f, cell, walk, 0.14f });
                layout.m_sidewalks.push_back(Box{ x0 + walk * 0.5f, y0 + t, 0.07f, walk, cell, 0.14f });
                layout.m_sidewalks.push_back(Box{ x0 + size - walk * 0.5f, y0 + t, 0.07f, walk, cell, 0.14f });
                // Street lamps on every other slab, at the kerb; a hydrant or a bin now and then.
                if (i % 2 == 0)
                {
                    layout.m_placed.push_back({ Point{ x0 + t, y0 + 0.5f, 0.0f }, 0.0f, 2 });
                    layout.m_placed.push_back({ Point{ x0 + t, y0 + size - 0.5f, 0.0f }, 3.1415927f, 2 });
                }
                else
                {
                    const uint64_t g = Mix(h ^ (500 + i));
                    AddProp(layout, Unit(g) < 0.4f ? Suburb::PropHydrant : (Unit(g) < 0.7f ? Suburb::PropBinGrey : Suburb::PropBinGreen),
                        x0 + 0.6f, y0 + t, 1, 0.14f);
                    AddProp(layout, Unit(Mix(g ^ 1)) < 0.5f ? Suburb::PropBinGrey : Suburb::PropHydrant, x0 + size - 0.6f, y0 + t, 3, 0.14f);
                }
            }
            const float ix = x0 + walk, iy = y0 + walk, inner = size - 2.0f * walk; // 54 m inside the pavement
            const float roll = Unit(h);
            auto clutter = [&](const char* name, float x, float y, float yaw)
            {
                const int k = ClutterKind(name);
                if (k >= 0)
                {
                    layout.m_clutter.push_back(ChunkLayout::Clutter{ Point{ x, y, 0.0f }, yaw, k });
                }
            };
            if (roll < 0.22f)
            {
                // A glass tower on a paved plaza, benches round it.
                layout.m_sidewalks.push_back(Box{ ix + inner * 0.5f, iy + inner * 0.5f, 0.07f, inner, inner, 0.14f });
                CityBuilding(layout, 14, ix + inner * 0.5f, iy + inner * 0.5f, static_cast<int>(Mix(h ^ 1) % 4ull), 22.0f, 22.0f, 72.0f);
                for (int k = 0; k < 4; ++k)
                {
                    const float a = static_cast<float>(k) * 1.5707963f;
                    clutter("ParkBench", ix + inner * 0.5f + std::cos(a) * 19.0f, iy + inner * 0.5f + std::sin(a) * 19.0f, a + 1.5707963f);
                }
            }
            else if (roll < 0.47f)
            {
                // Two concrete office blocks with an alley between.
                const int q = Unit(Mix(h ^ 2)) < 0.5f ? 0 : 2;
                CityBuilding(layout, 15, ix + 12.0f, iy + inner * 0.5f, q, 20.0f, 26.0f, 34.0f);
                CityBuilding(layout, 15, ix + inner - 12.0f, iy + inner * 0.5f, q ^ 2, 20.0f, 26.0f, 34.0f);
                clutter("TrashBags", ix + inner * 0.5f, iy + inner * 0.5f, 0.0f);
            }
            else if (roll < 0.72f)
            {
                // Four dark brick blocks.
                for (int k = 0; k < 4; ++k)
                {
                    CityBuilding(layout, 16, ix + (k & 1 ? inner - 10.0f : 10.0f), iy + (k & 2 ? inner - 13.0f : 13.0f), k & 2 ? 2 : 0,
                        18.0f, 24.0f, 16.0f);
                }
            }
            else if (roll < 0.9f)
            {
                // Shop rows facing the streets east and west, a car park between with a billboard.
                CityBuilding(layout, 17, ix + 6.5f, iy + 14.0f, 1, 12.0f, 26.0f, 8.0f);
                CityBuilding(layout, 17, ix + 6.5f, iy + inner - 14.0f, 1, 12.0f, 26.0f, 8.0f);
                CityBuilding(layout, 17, ix + inner - 6.5f, iy + 14.0f, 3, 12.0f, 26.0f, 8.0f);
                CityBuilding(layout, 17, ix + inner - 6.5f, iy + inner - 14.0f, 3, 12.0f, 26.0f, 8.0f);
                layout.m_roads.push_back(Box{ ix + inner * 0.5f, iy + inner * 0.5f, 0.012f, inner - 28.0f, inner, 0.02f });
                static const char* const cars[5] = { "CarBlue", "CarRed", "CarGrey", "WhiteVan", "TaxiCab" };
                for (int k = 0; k < 6; ++k)
                {
                    const uint64_t g = Mix(h ^ (600 + k));
                    if (Unit(g) < 0.55f)
                    {
                        clutter(cars[g % 5ull], ix + inner * 0.5f + (k % 2 ? 4.0f : -4.0f), iy + 10.0f + static_cast<float>(k / 2) * 14.0f,
                            k % 2 ? 1.5707963f : -1.5707963f);
                    }
                }
                layout.m_placed.push_back({ Point{ ix + inner * 0.5f, iy + inner - 3.0f, 0.0f }, 0.0f, 18 });
                layout.m_blockers.push_back(Box{ ix + inner * 0.5f - 2.5f, iy + inner - 3.0f, 2.6f, 0.4f, 0.4f, 5.2f });
                layout.m_blockers.push_back(Box{ ix + inner * 0.5f + 2.5f, iy + inner - 3.0f, 2.6f, 0.4f, 0.4f, 5.2f });
            }
            else
            {
                // A little park: grass, a few trees, benches along the paths.
                for (int i = 0; i < 10; ++i)
                {
                    for (int j = 0; j < 10; ++j)
                    {
                        layout.m_placed.push_back({ Point{ ix + 2.5f + static_cast<float>(i) * 5.4f, iy + 2.5f + static_cast<float>(j) * 5.4f, 0.0f },
                            static_cast<float>((Mix(h ^ (700 + i * 10 + j)) >> 20) & 3ull) * 1.5707963f, 5 });
                    }
                }
                for (int k = 0; k < 7; ++k)
                {
                    const uint64_t g = Mix(h ^ (800 + k));
                    const float tx = ix + 6.0f + Unit(g) * (inner - 12.0f), ty = iy + 6.0f + Unit(Mix(g ^ 1)) * (inner - 12.0f);
                    layout.m_placed.push_back({ Point{ tx, ty, 0.0f }, Unit(Mix(g ^ 2)) * 6.2831853f, 10 });
                    layout.m_blockers.push_back(Box{ tx, ty, 2.4f, 0.7f, 0.7f, 4.8f });
                }
                clutter("ParkBench", ix + inner * 0.5f, iy + 4.0f, 0.0f);
                clutter("ParkBench", ix + inner * 0.5f, iy + inner - 4.0f, 3.1415927f);
            }
        }

        void BuildCity(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_decals.clear();
            layout.m_clutter.clear();
            auto street = [](int g) { return Mod(g, CityPeriod) == 0; };
            static const char* const cars[6] = { "CarBlue", "CarRed", "CarGrey", "WhiteVan", "TaxiCab", "PickupTruck" };
            for (int x = 0; x < n; ++x)
            {
                for (int y = 0; y < n; ++y)
                {
                    const int gx = baseX + x, gy = baseY + y;
                    const float cx = (static_cast<float>(gx) + 0.5f) * cell, cy = (static_cast<float>(gy) + 0.5f) * cell;
                    const bool sx = street(gx), sy = street(gy);
                    if (!sx && !sy)
                    {
                        if (Mod(gx, CityPeriod) == 1 && Mod(gy, CityPeriod) == 1)
                        {
                            BuildCityBlock(settings, layout, FloorDiv(gx, CityPeriod), FloorDiv(gy, CityPeriod), cell);
                        }
                        continue;
                    }
                    layout.m_roads.push_back(Box{ cx, cy, 0.01f, cell, cell, 0.02f });
                    if (sx && sy)
                    {
                        continue; // a crossing: kept clear
                    }
                    // A car parked at the kerb now and then, nose along the street.
                    const uint64_t g = Hash(settings.m_seed, TagProp, gx, gy);
                    if (Unit(g) < 0.28f)
                    {
                        const int k = ClutterKind(cars[Mix(g ^ 1) % 6ull]);
                        const float side = Unit(Mix(g ^ 2)) < 0.5f ? -1.0f : 1.0f;
                        if (k >= 0)
                        {
                            layout.m_clutter.push_back(ChunkLayout::Clutter{
                                Point{ sx ? cx + side * 3.4f : cx, sx ? cy : cy + side * 3.4f, 0.0f },
                                sx ? (side > 0 ? 0.0f : 3.1415927f) : (side > 0 ? -1.5707963f : 1.5707963f), k });
                        }
                    }
                }
            }
        }

        // Level 12, the wiki's "Matrix": a small, brightly lit white room with only a table, a chair and a locked door,
        // its nooks opening onto an endless white abyss. Out there furniture stands about (lamps, chairs, tables,
        // drawers), more of it and stranger the farther from the room, some sunk into the floor, and lone doors.
        void BuildVoid(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_decals.clear();
            layout.m_clutter.clear();
            layout.m_placed.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            static const char* const things[10] = { "RoundTable", "PlasticChair", "Armchair", "FloorLamp", "KitchenTable",
                "KitchenChair", "Dresser", "UpsideDownTable", "FloatingChair", "LoneDoor" };
            auto put = [&](const char* name, float x, float y, float z, float yaw)
            {
                const int k = ClutterKind(name);
                if (k >= 0)
                {
                    layout.m_clutter.push_back(ChunkLayout::Clutter{ Point{ x, y, z }, yaw, k });
                }
            };
            for (int x = 0; x < n; ++x)
            {
                for (int y = 0; y < n; ++y)
                {
                    const int gx = baseX + x, gy = baseY + y;
                    const float x0 = static_cast<float>(gx) * cell, y0 = static_cast<float>(gy) * cell;
                    if (gx == 0 && gy == 0)
                    {
                        // The room: white walls 3 m high round the cell, a nook (a gap) in three of them, the locked
                        // door in the fourth, the table and the chair in the middle.
                        const float t = 0.15f, hgt = 3.0f, s = cell, gap = 1.4f;
                        const float side = (s - gap) * 0.5f;
                        for (int w = 0; w < 4; ++w)
                        {
                            const bool alongX = w < 2;
                            const float fixed = (w % 2 == 0) ? 0.0f : s;
                            if (w == 1)
                            {
                                // the door's wall: whole
                                layout.m_walls.push_back(Box{ x0 + s * 0.5f, y0 + s, hgt * 0.5f, s, t, hgt });
                                continue;
                            }
                            for (int part = 0; part < 2; ++part)
                            {
                                const float a = part == 0 ? side * 0.5f : s - side * 0.5f;
                                layout.m_walls.push_back(alongX ? Box{ x0 + a, y0 + fixed, hgt * 0.5f, side, t, hgt }
                                                                : Box{ x0 + fixed, y0 + a, hgt * 0.5f, t, side, hgt });
                            }
                        }
                        put("DoorInWall", x0 + s * 0.72f, y0 + s - 0.15f, 0.0f, 3.1415927f);
                        put("KitchenTable", x0 + s * 0.5f, y0 + s * 0.5f, 0.0f, 0.0f);
                        put("KitchenChair", x0 + s * 0.5f, y0 + s * 0.5f - 0.75f, 0.0f, 0.0f);
                        continue;
                    }
                    const float d = std::hypot(x0 + cell * 0.5f, y0 + cell * 0.5f);
                    const uint64_t h = Hash(settings.m_seed, TagClutter, gx, gy);
                    // Sparse near the room, fuller (and odder) farther out.
                    const float chance = 0.05f + std::min(d / 400.0f, 0.30f);
                    for (int k = 0; k < 2; ++k)
                    {
                        const uint64_t g = Mix(h ^ (k * 7 + 1));
                        if (Unit(g) >= chance)
                        {
                            continue;
                        }
                        int pick = static_cast<int>(Mix(g ^ 3) % 10ull);
                        if (d < 30.0f && (pick == 7 || pick == 8))
                        {
                            pick = 1; // nothing upside down or floating until you're well out
                        }
                        const float px = x0 + 0.8f + Unit(Mix(g ^ 4)) * (cell - 1.6f);
                        const float py = y0 + 0.8f + Unit(Mix(g ^ 5)) * (cell - 1.6f);
                        const float sink = (d > 40.0f && pick != 9 && Unit(Mix(g ^ 6)) < 0.35f) ? -(0.15f + 0.45f * Unit(Mix(g ^ 7))) : 0.0f;
                        put(things[pick], px, py, sink, Unit(Mix(g ^ 8)) * 6.2831853f);
                    }
                }
            }
        }

        // Level 13, the wiki's "Infinite Apartments": long, dim corridors of dull beige plaster, apartment doors down both
        // sides, a cross corridor every six flats. Every flat nearly the same: a main room (kitchen and living room
        // together: fridge, stove, a table for two, a vintage couch, an old TV, boxes on the floor), then a bedroom (bed,
        // a cluttered bedside table, a dresser) and a bathroom. Sizes in meters, laid out in world space so chunks agree.
        constexpr float FlatW = 8.0f, FlatD = 10.5f, HallW = 3.0f;
        constexpr float AptPeriodX = HallW + 6.0f * FlatW; // 51: a cross corridor, then six flats
        constexpr float AptPeriodY = HallW + 2.0f * FlatD; // 24: a corridor, then two rows of flats back to back

        void BuildApartments(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_clutter.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            const float h = settings.m_ceilingHeight, t = 0.12f;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            // A wall from (xa, ya) to (xb, yb), axis-aligned, cut to this chunk and into pieces no longer than 2 m.
            auto wall = [&](float xa, float ya, float xb, float yb)
            {
                const bool alongX = std::fabs(yb - ya) < 1.0e-3f;
                float a = alongX ? std::min(xa, xb) : std::min(ya, yb), b = alongX ? std::max(xa, xb) : std::max(ya, yb);
                const float fixed = alongX ? ya : xa;
                const float lo = alongX ? cx0 : cy0, hi = alongX ? cx1 : cy1, flo = alongX ? cy0 : cx0, fhi = alongX ? cy1 : cx1;
                if (fixed < flo || fixed >= fhi)
                {
                    return;
                }
                a = std::max(a, lo);
                b = std::min(b, hi);
                const int pieces = static_cast<int>(std::ceil((b - a) / 2.0f - 1.0e-3f));
                for (int i = 0; i < pieces; ++i)
                {
                    const float p0 = a + (b - a) * static_cast<float>(i) / static_cast<float>(pieces);
                    const float p1 = a + (b - a) * static_cast<float>(i + 1) / static_cast<float>(pieces);
                    const float m = (p0 + p1) * 0.5f, len = p1 - p0;
                    layout.m_walls.push_back(alongX ? Box{ m, fixed, h * 0.5f, len, t, h } : Box{ fixed, m, h * 0.5f, t, len, h });
                }
            };
            auto light = [&](float x, float y, uint64_t g, float working)
            {
                if (!inChunk(x, y))
                {
                    return;
                }
                const float r = Unit(g);
                const LightState state = r < working ? LightState::Working : (r < working + 0.12f ? LightState::Flickering : LightState::Dead);
                layout.m_lights.push_back(Light{ Point{ x, y, h }, state });
            };
            auto put = [&](const char* name, float x, float y, float yaw)
            {
                const int k = ClutterKind(name);
                if (k >= 0 && inChunk(x, y))
                {
                    layout.m_clutter.push_back(ChunkLayout::Clutter{ Point{ x, y, 0.0f }, yaw, k });
                }
            };
            const int pxa = FloorDiv(static_cast<int>(std::floor(cx0)), static_cast<int>(AptPeriodX)) - 1;
            const int pxb = FloorDiv(static_cast<int>(std::floor(cx1)), static_cast<int>(AptPeriodX)) + 1;
            const int pya = FloorDiv(static_cast<int>(std::floor(cy0)), static_cast<int>(AptPeriodY)) - 1;
            const int pyb = FloorDiv(static_cast<int>(std::floor(cy1)), static_cast<int>(AptPeriodY)) + 1;
            for (int px = pxa; px <= pxb; ++px)
            {
                for (int py = pya; py <= pyb; ++py)
                {
                    const float X0 = static_cast<float>(px) * AptPeriodX, Y0 = static_cast<float>(py) * AptPeriodY;
                    // Corridor lights: sparse fluorescents down the middle, some dead.
                    for (float x = X0 + 1.5f; x < X0 + AptPeriodX; x += 6.0f)
                    {
                        light(x, Y0 + HallW * 0.5f, Hash(settings.m_seed, TagLight, px, py, static_cast<int64_t>(x * 4.0f)), 0.55f);
                    }
                    for (float y = Y0 + HallW + 3.0f; y < Y0 + AptPeriodY; y += 6.0f)
                    {
                        light(X0 + HallW * 0.5f, y, Hash(settings.m_seed, TagLight, px, py, 1000 + static_cast<int64_t>(y * 4.0f)), 0.55f);
                    }
                    for (int k = 0; k < 6; ++k)
                    {
                        for (int side = 0; side < 2; ++side)
                        {
                            // side 0: the door on the corridor at Y0 + 3, the flat going +Y; side 1: turned half round,
                            // its door on the next corridor (Y0 + 24), going -Y.
                            const uint64_t g = Hash(settings.m_seed, TagClutter, px * 13 + k, py * 2 + side);
                            const bool flip = Unit(Mix(g ^ 11)) < 0.5f; // mirrored left to right
                            const float ox = X0 + HallW + static_cast<float>(k) * FlatW;
                            const float oy = side == 0 ? Y0 + HallW : Y0 + AptPeriodY;
                            auto W = [&](float u, float v, float& x, float& y)
                            {
                                const float uu = flip ? FlatW - u : u;
                                x = side == 0 ? ox + uu : ox + FlatW - uu;
                                y = side == 0 ? oy + v : oy - v;
                            };
                            auto Yaw = [&](float yaw) { return (flip ? -yaw : yaw) + (side == 1 ? 3.1415927f : 0.0f); };
                            auto seg = [&](float u0, float v0, float u1, float v1)
                            {
                                float xa, ya, xb, yb;
                                W(u0, v0, xa, ya);
                                W(u1, v1, xb, yb);
                                wall(xa, ya, xb, yb);
                            };
                            auto item = [&](const char* name, float u, float v, float yaw, float chance = 1.0f, int salt = 0)
                            {
                                if (chance < 1.0f && Unit(Mix(g ^ (100 + salt))) >= chance)
                                {
                                    return;
                                }
                                float x, y;
                                W(u, v, x, y);
                                put(name, x, y, Yaw(yaw));
                            };
                            auto lamp = [&](float u, float v, int salt)
                            {
                                float x, y;
                                W(u, v, x, y);
                                light(x, y, Mix(g ^ (200 + salt)), 0.8f);
                            };
                            const float P = 1.5707963f, Pi = 3.1415927f;
                            // Walls: the door wall (front door at u 1-2), the side wall on the -X side (the next flat's is
                            // its own), the last flat's other side onto the cross corridor, the back wall once (side 0).
                            seg(0.0f, 0.0f, 1.0f, 0.0f);
                            seg(2.0f, 0.0f, FlatW, 0.0f);
                            const float far = side == 0 ? oy + FlatD : oy - FlatD;
                            wall(ox, oy, ox, far);
                            if (k == 5)
                            {
                                wall(ox + FlatW, oy, ox + FlatW, far);
                            }
                            if (side == 0)
                            {
                                seg(0.0f, FlatD, FlatW, FlatD);
                            }
                            // Inside: bedroom and bathroom behind a wall at v 6 (doors at u 1.5-2.5 and 6-7), split at u 5.
                            seg(0.0f, 6.0f, 1.5f, 6.0f);
                            seg(2.5f, 6.0f, 6.0f, 6.0f);
                            seg(7.0f, 6.0f, FlatW, 6.0f);
                            seg(5.0f, 6.0f, 5.0f, FlatD);
                            // Main room: the kitchen corner, a table for two, the couch facing an old TV, boxes.
                            item("Fridge", 0.45f, 5.1f, -P);
                            item("Stove", 0.40f, 4.1f, -P, 0.85f, 1);
                            item("KitchenTable", 2.4f, 3.6f, 0.0f, 0.9f, 2);
                            item("KitchenChair", 2.4f, 3.0f, 0.0f, 0.8f, 3);
                            item("KitchenChair", 2.4f, 4.2f, Pi, 0.7f, 4);
                            item("Couch", 4.0f, 5.45f, Pi);
                            item("CrtTv", 4.0f, 0.35f, 0.0f, 0.9f, 5);
                            item("CardboardBoxes", FlatW - 0.4f, 2.2f + Unit(Mix(g ^ 6)) * 1.5f, P, 0.75f, 6);
                            item("Recliner", 7.2f, 4.2f, P + 0.4f, 0.3f, 7);
                            item("TrashBags", 0.7f, 1.0f, 0.0f, 0.3f, 8);
                            // Bedroom: the bed's head on the back wall, the bedside table, a dresser, boxes.
                            item("SingleBed", 3.2f, FlatD - 1.07f, Pi);
                            item("Nightstand", 2.3f, FlatD - 0.3f, Pi, 0.9f, 9);
                            item("Dresser", 0.33f, 7.8f, -P, 0.8f, 10);
                            item("CardboardBoxes", 4.3f, 6.45f, Pi, 0.4f, 11);
                            // Bathroom.
                            item("Toilet", 6.2f, FlatD - 0.42f, Pi);
                            item("PedestalSink", FlatW - 0.27f, 8.0f, P);
                            lamp(4.5f, 3.0f, 0);
                            lamp(2.5f, 8.25f, 1);
                            lamp(6.5f, 8.25f, 2);
                        }
                    }
                }
            }
            // Nothing the plain level left lying about that now stands inside a wall.
            auto inWall = [&](float x, float y, float margin)
            {
                for (const Box& b : layout.m_walls)
                {
                    if (std::fabs(x - b.m_cx) < b.m_sx * 0.5f + margin && std::fabs(y - b.m_cy) < b.m_sy * 0.5f + margin)
                    {
                        return true;
                    }
                }
                return false;
            };
            layout.m_pickups.erase(std::remove_if(layout.m_pickups.begin(), layout.m_pickups.end(),
                [&](const ChunkLayout::Pickup& p) { return inWall(p.m_at.m_x, p.m_at.m_y, 0.4f); }), layout.m_pickups.end());
            layout.m_noclipSpots.erase(std::remove_if(layout.m_noclipSpots.begin(), layout.m_noclipSpots.end(),
                [&](const Point& p) { return inWall(p.m_x, p.m_y, 1.0f); }), layout.m_noclipSpots.end());
            layout.m_decals.erase(std::remove_if(layout.m_decals.begin(), layout.m_decals.end(),
                [&](const Decal& d) { return inWall(d.m_position.m_x, d.m_position.m_y, 0.2f); }), layout.m_decals.end());
        }

        // Level 14, the wiki's "Paradise": a forest oasis at night under stars and the moon. Crimson grass wet with dew
        // over dark soil, trees reaching up for the sky, now and then a cliff with a waterfall crashing into a pool,
        // and the "guests" lying in the soil, their bones glistening. Kinds (EndlessLevelComponent's landmarks):
        // 19 crimson grass (8 m patch), 20 reaching tree, 21 waterfall cliff, 22 bones. World-aligned 8 m patches.
        void BuildParadise(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_decals.clear();
            layout.m_clutter.clear();
            layout.m_placed.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            constexpr float Patch = 8.0f, Region = 96.0f;
            auto fall = [&](int rx, int ry, float& x, float& y, int& q)
            {
                const uint64_t g = Hash(settings.m_seed, TagZone, rx, ry, 14);
                x = static_cast<float>(rx) * Region + 24.0f + Unit(Mix(g ^ 1)) * 48.0f;
                y = static_cast<float>(ry) * Region + 24.0f + Unit(Mix(g ^ 2)) * 48.0f;
                q = static_cast<int>(Mix(g ^ 3) % 4ull);
                return Unit(g) < 0.7f; // most regions have one
            };
            for (int px = static_cast<int>(std::floor(cx0 / Patch)); static_cast<float>(px) * Patch < cx1; ++px)
            {
                for (int py = static_cast<int>(std::floor(cy0 / Patch)); static_cast<float>(py) * Patch < cy1; ++py)
                {
                    const float x = (static_cast<float>(px) + 0.5f) * Patch, y = (static_cast<float>(py) + 0.5f) * Patch;
                    if (x < cx0 || x >= cx1 || y < cy0 || y >= cy1)
                    {
                        continue;
                    }
                    const int rx = static_cast<int>(std::floor(x / Region)), ry = static_cast<int>(std::floor(y / Region));
                    float fx, fy;
                    int q;
                    if (fall(rx, ry, fx, fy, q) && std::fabs(x - fx) < 12.0f && std::fabs(y - fy) < 12.0f)
                    {
                        continue; // the cliff and its pool
                    }
                    const uint64_t h = Hash(settings.m_seed, TagProp, px, py, 14);
                    if (Unit(h) < 0.88f)
                    {
                        layout.m_placed.push_back({ Point{ x, y, 0.0f }, static_cast<float>(Mix(h ^ 1) % 4ull) * 1.5707963f, 19 });
                    }
                    for (int k = 0; k < 2; ++k)
                    {
                        const uint64_t g = Mix(h ^ (10 + k));
                        if (Unit(g) < 0.28f)
                        {
                            const float tx = x + (Unit(Mix(g ^ 1)) - 0.5f) * (Patch - 1.5f), ty = y + (Unit(Mix(g ^ 2)) - 0.5f) * (Patch - 1.5f);
                            layout.m_placed.push_back({ Point{ tx, ty, 0.0f }, Unit(Mix(g ^ 3)) * 6.2831853f, 20 });
                            layout.m_blockers.push_back(Box{ tx, ty, 3.0f, 0.8f, 0.8f, 6.0f });
                        }
                    }
                    if (Unit(Mix(h ^ 20)) < 0.06f)
                    {
                        layout.m_placed.push_back({ Point{ x + (Unit(Mix(h ^ 21)) - 0.5f) * 5.0f, y + (Unit(Mix(h ^ 22)) - 0.5f) * 5.0f, 0.0f },
                            Unit(Mix(h ^ 23)) * 6.2831853f, 22 });
                    }
                }
            }
            // The waterfalls whose cliffs stand in this chunk: the rock (solid), the pool at its foot.
            for (int rx = static_cast<int>(std::floor(cx0 / Region)); static_cast<float>(rx) * Region < cx1; ++rx)
            {
                for (int ry = static_cast<int>(std::floor(cy0 / Region)); static_cast<float>(ry) * Region < cy1; ++ry)
                {
                    float fx, fy;
                    int q;
                    if (!fall(rx, ry, fx, fy, q) || fx < cx0 || fx >= cx1 || fy < cy0 || fy >= cy1)
                    {
                        continue;
                    }
                    const float yaw = static_cast<float>(q) * 1.5707963f;
                    layout.m_placed.push_back({ Point{ fx, fy, 0.0f }, yaw, 21 });
                    const bool turned = (q & 1) != 0;
                    layout.m_blockers.push_back(Box{ fx, fy, 7.0f, turned ? 6.0f : 16.0f, turned ? 16.0f : 6.0f, 14.0f });
                    // The water's face looks toward +Y before turning (as placed; the import turns models half round);
                    // the pool lies 7 m out from the middle.
                    const float ox = -std::sin(yaw) * 7.0f, oy = std::cos(yaw) * 7.0f;
                    layout.m_pools.push_back(Box{ fx + ox, fy + oy, 0.02f, turned ? 8.0f : 12.0f, turned ? 12.0f : 8.0f, 0.04f });
                }
            }
        }

        // Level 15, the wiki's futuristic complex: halls and rooms of white and grey concrete with white steel beams down
        // the walls, big lights, some stretches pitch-black. Behind the doors: engine rooms full of machines (some
        // wrecked), laboratories, dormitories, kitchens, stores, empty rooms with signs of a fight; corpses in lab coats
        // and makeshift weapons about the halls. A 24 m grid in world space: 4 m halls round 20 m rooms.

        void BuildFacilityGrid(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell, int style = 15)
        {
            // style 15: the futuristic complex; 18: the wiki's "Memories" daycare (smaller rooms, no beams, bright).
            const bool daycare = style == 18;
            const bool halls = style == 20; // Level 20's waiting halls: furnished halls, lounges, game rooms
            const bool arcade = style == 25; // Level 25's dead arcade: big play rooms packed with cabinets
            const bool rink = style == 31;   // Level 31's roller rink: rinks, arcade, food court, a little cinema
            const bool mall = style == 33;   // Level 33's mall: shops off wide concourses, decaying deeper in
            const float FacPeriod = daycare ? 15.0f : (halls ? 20.0f : (arcade ? 28.0f : (rink ? 32.0f : (mall ? 26.0f : 24.0f))));
            const float FacHall = daycare ? 3.0f : (arcade ? 3.5f : (rink ? 4.0f : (mall ? 7.0f : 4.0f)));
            const bool plain = daycare || halls || arcade || rink || mall; // no beams, no corpses, own furnishing
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_clutter.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            const float h = settings.m_ceilingHeight, t = 0.25f;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            auto wall = [&](float xa, float ya, float xb, float yb)
            {
                const bool alongX = std::fabs(yb - ya) < 1.0e-3f;
                float a = alongX ? std::min(xa, xb) : std::min(ya, yb), b = alongX ? std::max(xa, xb) : std::max(ya, yb);
                const float fixed = alongX ? ya : xa;
                const float lo = alongX ? cx0 : cy0, hi = alongX ? cx1 : cy1, flo = alongX ? cy0 : cx0, fhi = alongX ? cy1 : cx1;
                if (fixed < flo || fixed >= fhi)
                {
                    return;
                }
                a = std::max(a, lo);
                b = std::min(b, hi);
                const int pieces = static_cast<int>(std::ceil((b - a) / 4.0f - 1.0e-3f));
                for (int i = 0; i < pieces; ++i)
                {
                    const float p0 = a + (b - a) * static_cast<float>(i) / static_cast<float>(pieces);
                    const float p1 = a + (b - a) * static_cast<float>(i + 1) / static_cast<float>(pieces);
                    layout.m_walls.push_back(alongX ? Box{ (p0 + p1) * 0.5f, fixed, h * 0.5f, p1 - p0, t, h }
                                                    : Box{ fixed, (p0 + p1) * 0.5f, h * 0.5f, t, p1 - p0, h });
                }
            };
            auto light = [&](float x, float y, uint64_t g, float working)
            {
                if (!inChunk(x, y))
                {
                    return;
                }
                const float r = Unit(g);
                const LightState state = r < working ? LightState::Working : (!mall && r < working + 0.1f ? LightState::Flickering : LightState::Dead);
                layout.m_lights.push_back(Light{ Point{ x, y, h }, state });
            };
            auto put = [&](const char* name, float x, float y, float yaw)
            {
                const int k = ClutterKind(name);
                if (k >= 0 && inChunk(x, y))
                {
                    layout.m_clutter.push_back(ChunkLayout::Clutter{ Point{ x, y, 0.0f }, yaw, k });
                }
            };
            auto beam = [&](float x, float y)
            {
                if (inChunk(x, y))
                {
                    layout.m_pillars.push_back(Box{ x, y, h * 0.5f, 0.45f, 0.45f, h });
                }
            };
            const float P = 1.5707963f, Pi = 3.1415927f;
            const int ga = static_cast<int>(std::floor(cx0 / FacPeriod)) - 1, gb = static_cast<int>(std::floor(cx1 / FacPeriod)) + 1;
            const int ha = static_cast<int>(std::floor(cy0 / FacPeriod)) - 1, hb = static_cast<int>(std::floor(cy1 / FacPeriod)) + 1;
            for (int gx = ga; gx <= gb; ++gx)
            {
                for (int gy = ha; gy <= hb; ++gy)
                {
                    const float X0 = static_cast<float>(gx) * FacPeriod, Y0 = static_cast<float>(gy) * FacPeriod;
                    const float rx0 = X0 + FacHall, ry0 = Y0 + FacHall, rx1 = X0 + FacPeriod, ry1 = Y0 + FacPeriod;
                    const uint64_t g = Hash(settings.m_seed, TagZone, gx, gy, 15);
                    // Pitch-black stretches: whole blocks of hall and room with every light dead.
                    const uint64_t dz = Hash(settings.m_seed, TagZone, FloorDiv(gx, 3), FloorDiv(gy, 3), 151);
                    const float decay = mall ? std::min(1.0f, std::hypot(X0, Y0) / 400.0f) : 0.0f; // the mall rots the farther in
                    const float working = daycare ? 0.95f : (halls ? 0.8f : (arcade ? 0.45f : (rink ? 0.85f : (mall ? 0.9f - 0.6f * decay :
                        (Unit(dz) < 0.22f ? 0.0f : 0.8f)))));
                    // The halls (south and west of the room): lights down the middle, beams at the walls every 4 m.
                    for (float a = 2.0f; a < FacPeriod; a += 6.0f)
                    {
                        light(X0 + a, Y0 + FacHall * 0.5f, Mix(g ^ static_cast<uint64_t>(a * 10.0f)), working);
                        light(X0 + FacHall * 0.5f, Y0 + a + 3.0f, Mix(g ^ static_cast<uint64_t>(500 + a * 10.0f)), working);
                    }
                    for (float a = FacHall; !plain && a <= FacPeriod; a += 4.0f)
                    {
                        beam(X0 + a, Y0 + FacHall - 0.35f);
                        beam(X0 + FacHall - 0.35f, Y0 + a);
                    }
                    // Corpses in lab coats, makeshift knives and spears, papers.
                    for (int k = 0; k < 3; ++k)
                    {
                        const uint64_t c = Mix(g ^ (40 + k));
                        if (!plain && Unit(c) < 0.18f)
                        {
                            const bool alongX = Unit(Mix(c ^ 1)) < 0.5f;
                            const float a = 1.0f + Unit(Mix(c ^ 2)) * (FacPeriod - 2.0f), b = 0.8f + Unit(Mix(c ^ 3)) * (FacHall - 1.6f);
                            static const char* const strewn[5] = { "BodyBag", "FallenSoldier", "Papers", "Wrenches", "RagPile" };
                            put(strewn[Mix(c ^ 4) % 5ull], alongX ? X0 + a : X0 + b, alongX ? Y0 + b : Y0 + a, Unit(Mix(c ^ 5)) * 6.28f);
                        }
                    }
                    if (mall)
                    {
                        // The concourses: benches, bins, kiosks and planters down the middle; deeper in, wet floor signs,
                        // trolleys left about, the planters run wild (ivy).
                        static const char* const concourse[6] = { "ParkBench", "PublicBin", "InfoKiosk", "OfficePlant", "Stanchions", "PottedFern" };
                        for (float a = FacHall + 3.0f; a < FacPeriod; a += 6.5f)
                        {
                            const uint64_t c = Mix(g ^ static_cast<uint64_t>(700 + a * 10.0f));
                            if (Unit(c) < 0.7f)
                            {
                                put(concourse[Mix(c ^ 1) % 6ull], X0 + a, Y0 + FacHall * 0.5f, 0.0f);
                            }
                            if (Unit(Mix(c ^ 2)) < 0.7f)
                            {
                                put(concourse[Mix(c ^ 3) % 6ull], X0 + FacHall * 0.5f, Y0 + a, 1.5707963f);
                            }
                            if (Unit(Mix(c ^ 4)) < decay * 0.6f)
                            {
                                static const char* const rot[4] = { "WetFloorSign", "ShoppingCart", "TrashBags", "FallenCeilingTiles" };
                                put(rot[Mix(c ^ 5) % 4ull], X0 + a + 1.5f, Y0 + 1.0f + Unit(Mix(c ^ 6)) * (FacHall - 2.0f), Unit(Mix(c ^ 7)) * 6.28f);
                            }
                        }
                    }
                    if (halls)
                    {
                        // The halls themselves are furnished, more so the farther from the way in: against the room
                        // walls, facing into the hall.
                        const float far = std::min(1.0f, std::hypot(X0, Y0) / 300.0f);
                        static const char* const hallThings[10] = { "Lockers", "PublicBin", "Couch", "WaitingChairs", "VendingMachine",
                            "WaterCooler", "ReceptionDesk", "KitchenTable", "PlasticChair", "WindowToNothing" };
                        for (float a = FacHall + 1.5f; a < FacPeriod - 1.0f; a += 2.2f)
                        {
                            const uint64_t c = Mix(g ^ static_cast<uint64_t>(700 + a * 10.0f));
                            if (Unit(c) < 0.25f + 0.5f * far)
                            {
                                put(hallThings[Mix(c ^ 1) % 10ull], X0 + a, Y0 + FacHall - 0.5f, 3.1415927f);
                            }
                            const uint64_t e = Mix(g ^ static_cast<uint64_t>(900 + a * 10.0f));
                            if (Unit(e) < 0.25f + 0.5f * far)
                            {
                                put(hallThings[Mix(e ^ 1) % 10ull], X0 + FacHall - 0.5f, Y0 + a, -1.5707963f);
                            }
                        }
                    }
                    // The room's walls: a door (2.4 m) in some sides, always one onto the south hall.
                    const float side_ = FacPeriod - FacHall;
                    const float d0 = side_ * 0.5f - 1.2f, d1 = side_ * 0.5f + 1.2f; // the door's span, mid-side
                    const bool door[4] = { true, Unit(Mix(g ^ 1)) < 0.5f, Unit(Mix(g ^ 2)) < 0.5f, Unit(Mix(g ^ 3)) < 0.35f };
                    auto side = [&](int s, float xa, float ya, float xb, float yb)
                    {
                        if (!door[s])
                        {
                            wall(xa, ya, xb, yb);
                            return;
                        }
                        const bool alongX = std::fabs(yb - ya) < 1.0e-3f;
                        if (alongX)
                        {
                            wall(xa, ya, xa + d0, ya);
                            wall(xa + d1, ya, xb, yb);
                        }
                        else
                        {
                            wall(xa, ya, xa, ya + d0);
                            wall(xa, ya + d1, xb, yb);
                        }
                    };
                    side(0, rx0, ry0, rx1, ry0);   // south
                    side(1, rx0, ry0, rx0, ry1);   // west
                    side(2, rx0, ry1, rx1, ry1);   // north (the next block's hall)
                    side(3, rx1, ry0, rx1, ry1);   // east
                    // What the room is.
                    const float r = Unit(Mix(g ^ 7));
                    const int type = r < 0.25f ? 0 : r < 0.4f ? 1 : r < 0.5f ? 2 : r < 0.57f ? 3 : r < 0.67f ? 4 : r < 0.97f ? 5 : 6;
                    const float mx = (rx0 + rx1) * 0.5f, my = (ry0 + ry1) * 0.5f;
                    for (int i = 0; i < (type == 0 || daycare ? 4 : 2); ++i)
                    {
                        light(mx + (i % 2 ? 1.0f : -1.0f) * side_ * 0.22f, my + (i < 2 ? -1.0f : 1.0f) * side_ * 0.22f, Mix(g ^ (60 + i)), working);
                    }
                    uint64_t q = Mix(g ^ 99);
                    auto roll = [&]() { q = Mix(q + 0x9E37ull); return Unit(q); };
                    // Things against the north and east walls (away from the south door), facing in.
                    auto along = [&](const char* const* names, int count, float spacing, float depth)
                    {
                        for (float a = rx0 + 1.2f; a < rx1 - 1.2f; a += spacing)
                        {
                            if (roll() < 0.6f)
                            {
                                put(names[static_cast<int>(roll() * count) % count], a, ry1 - depth, Pi);
                            }
                        }
                        for (float a = ry0 + 1.2f; a < ry1 - 1.8f; a += spacing)
                        {
                            if (roll() < 0.6f && (a < ry0 + d0 - 0.5f || a > ry0 + d1 + 0.5f || !door[3]))
                            {
                                put(names[static_cast<int>(roll() * count) % count], rx1 - depth, a, P);
                            }
                        }
                    };
                    auto grid = [&](const char* const* names, int count, float step, float yaw)
                    {
                        for (float a = rx0 + 3.0f; a < rx1 - 2.5f; a += step)
                        {
                            for (float b = ry0 + 3.5f; b < ry1 - 2.5f; b += step)
                            {
                                if (roll() < 0.4f)
                                {
                                    put(names[static_cast<int>(roll() * count) % count], a, b, yaw + (roll() < 0.15f ? roll() * 1.2f : 0.0f));
                                }
                            }
                        }
                    };
                    if (rink)
                    {
                        // Most blocks a rink: the open wooden floor with benches round its edge; the others the arcade,
                        // the food court, the little cinema, the skate counter.
                        const float k = Unit(Mix(g ^ 8));
                        if (k < 0.5f)
                        {
                            static const char* const edge[2] = { "ParkBench", "PublicBin" };
                            along(edge, 2, 3.0f, 0.4f);
                        }
                        else if (k < 0.65f)
                        {
                            static const char* const games[4] = { "ArcadeCabinet", "ClawMachine", "PinballMachine", "Jukebox" };
                            along(games, 4, 1.0f, 0.45f);
                            static const char* const floor[2] = { "ArcadeCabinet", "PinballMachine" };
                            grid(floor, 2, 2.6f, 0.0f);
                        }
                        else if (k < 0.82f)
                        {
                            static const char* const counter[3] = { "SnackShelf", "IceMachine", "VendingMachine" };
                            along(counter, 3, 1.4f, 0.4f);
                            static const char* const tables[2] = { "RoundTable", "PlasticChair" };
                            grid(tables, 2, 1.8f, 0.0f);
                        }
                        else if (k < 0.93f)
                        {
                            // The little cinema: rows of seats facing the screen on the north wall.
                            put("ProjectorScreen", mx, ry1 - 0.3f, Pi);
                            for (float b = ry0 + 3.0f; b < ry1 - 5.0f; b += 1.6f)
                            {
                                for (float a = rx0 + 4.0f; a < rx1 - 4.0f; a += 1.8f)
                                {
                                    put("WaitingChairs", a, b, 0.0f);
                                }
                            }
                        }
                        else
                        {
                            static const char* const desk[3] = { "CheckoutCounter", "StoreShelf", "PairOfShoes" };
                            along(desk, 3, 1.4f, 0.4f);
                            grid(desk + 2, 1, 1.5f, 0.0f);
                        }
                    }
                    else if (mall)
                    {
                        // A shop: racks and shelves, mannequins, a checkout by the door; deeper in, emptied and rotting.
                        const float k = Unit(Mix(g ^ 8));
                        static const char* const clothes[3] = { "ClothesRack", "Mannequin", "MannequinTorso" };
                        static const char* const shelves[3] = { "StoreShelf", "SnackShelf", "ShelvingRack" };
                        const bool stripped = roll() < decay * 0.7f;
                        if (k < 0.5f)
                        {
                            along(shelves, 3, 2.4f, 0.4f);
                            if (!stripped) { grid(clothes, 3, 3.4f, 0.0f); }
                        }
                        else if (k < 0.85f)
                        {
                            along(shelves, 3, 2.4f, 0.4f);
                            if (!stripped) { grid(shelves, 2, 3.6f, 0.0f); }
                        }
                        else
                        {
                            static const char* const food[3] = { "KitchenCounter", "IceMachine", "SnackShelf" };
                            along(food, 3, 2.2f, 0.4f);
                            static const char* const tables[2] = { "RoundTable", "PlasticChair" };
                            grid(tables, 2, 2.8f, 0.0f);
                        }
                        put("CheckoutCounter", rx0 + 2.5f, ry0 + 1.6f, 0.0f);
                        if (stripped || roll() < decay)
                        {
                            static const char* const rot[4] = { "TrashBags", "FallenCeilingTiles", "PottedFern", "ShoppingCart" };
                            for (int i = 0; i < 4; ++i)
                            {
                                put(rot[static_cast<int>(roll() * 4) % 4], rx0 + 2.0f + roll() * (rx1 - rx0 - 4.0f), ry0 + 2.0f + roll() * (ry1 - ry0 - 4.0f), roll() * 6.28f);
                            }
                        }
                    }
                    else if (arcade)
                    {
                        // Most rooms are play rooms packed with 80s cabinets in back-to-back rows, many smashed, burnt
                        // or knocked over; now and then a back room: boxes and an old cold boiler.
                        const bool back = Unit(Mix(g ^ 8)) < 0.2f;
                        if (back)
                        {
                            static const char* const backWall[3] = { "WaterHeater", "CardboardBoxes", "ShelvingRack" };
                            along(backWall, 3, 1.6f, 0.45f);
                        }
                        else
                        {
                            static const char* const cabinets[4] = { "ArcadeCabinet", "ArcadeCabinet", "PinballMachine", "ClawMachine" };
                            along(cabinets, 4, 0.9f, 0.45f);
                            for (float b = ry0 + 4.0f; b < ry1 - 3.0f; b += 4.2f)
                            {
                                for (float a = rx0 + 3.0f; a < rx1 - 2.5f; a += 1.0f)
                                {
                                    if (roll() < 0.25f)
                                    {
                                        continue; // a gap in the row
                                    }
                                    const bool wrecked = roll() < 0.12f;
                                    put(wrecked ? "FallenVendingMachine" : cabinets[static_cast<int>(roll() * 4) % 4], a, b,
                                        wrecked ? roll() * 6.28f : 0.0f);
                                    put("ArcadeCabinet", a, b + 0.85f, Pi);
                                }
                            }
                        }
                    }
                    else if (halls)
                    {
                        // Lounges of the waiting halls, and the game rooms behind their doors (the Electric's).
                        const int kind = static_cast<int>(Unit(Mix(g ^ 8)) * 4.0f);
                        if (kind == 0)
                        {
                            static const char* const wallLounge[5] = { "Couch", "WaitingChairs", "VendingMachine", "OfficePlant", "WindowToNothing" };
                            static const char* const lounge[4] = { "CoffeeTable", "Armchair", "RoundTable", "PlasticChair" };
                            along(wallLounge, 5, 2.0f, 0.45f);
                            grid(lounge, 4, 2.6f, 0.0f);
                            put("ReceptionDesk", mx, ry0 + 2.0f, 0.0f);
                        }
                        else if (kind == 1)
                        {
                            static const char* const games[5] = { "ArcadeCabinet", "PinballMachine", "ClawMachine", "PhotoBooth", "Jukebox" };
                            along(games, 5, 1.2f, 0.45f);
                            static const char* const floor[2] = { "PinballMachine", "ArcadeCabinet" };
                            grid(floor, 2, 2.4f, 0.0f);
                        }
                        else if (kind == 2)
                        {
                            static const char* const wallLockers[2] = { "Lockers", "PublicBin" };
                            along(wallLockers, 2, 1.3f, 0.35f);
                        }
                    }
                    else if (daycare)
                    {
                        // A preschool from early childhood: playrooms, a classroom, a nap room, a snack room, a toy store.
                        const int kind = static_cast<int>(Unit(Mix(g ^ 8)) * 5.0f);
                        if (kind == 0)
                        {
                            static const char* const wallToys[5] = { "ToyChest", "DollHouse", "LowBookcase", "Chalkboard", "Aquarium" };
                            static const char* const toys[9] = { "RockingHorse", "BeanBag", "ToyBlocks", "RedBall", "TeddyBear", "Tricycle", "Rug", "Stroller", "Balloons" };
                            along(wallToys, 5, 1.6f, 0.35f);
                            grid(toys, 9, 1.8f, 0.0f);
                        }
                        else if (kind == 1)
                        {
                            for (float a = rx0 + 3.0f; a < rx1 - 2.5f; a += 1.6f)
                            {
                                for (float b = ry0 + 3.0f; b < ry1 - 3.5f; b += 1.8f)
                                {
                                    put("SchoolDesk", a, b, 0.0f);
                                }
                            }
                            put("Chalkboard", mx, ry1 - 0.3f, Pi);
                            put("Globe", rx1 - 1.0f, ry1 - 1.0f, 0.0f);
                        }
                        else if (kind == 2)
                        {
                            static const char* const naps[2] = { "Crib", "Mattress" };
                            grid(naps, 2, 1.9f, 0.0f);
                            put("RockingChair", rx1 - 1.2f, ry0 + 1.5f, P);
                            put("TeddyBear", mx, my, roll() * 6.28f);
                        }
                        else if (kind == 3)
                        {
                            put("PartyTable", mx - 1.5f, my, 0.0f);
                            put("PartyTable", mx + 1.5f, my, 0.0f);
                            for (int k = 0; k < 6; ++k)
                            {
                                put("PlasticChair", mx + (k % 3 - 1) * 1.5f, my + (k < 3 ? -0.8f : 0.8f), k < 3 ? 0.0f : Pi);
                            }
                            put("Balloons", rx0 + 1.0f, ry1 - 1.0f, 0.0f);
                            put("GiftBoxes", mx, ry1 - 0.8f, 0.0f);
                        }
                        else
                        {
                            static const char* const wallToys[3] = { "ToyChest", "StoreShelf", "LowBookcase" };
                            static const char* const toys[5] = { "ToyBlocks", "RedBall", "TeddyBear", "Tricycle", "RockingHorse" };
                            along(wallToys, 3, 1.4f, 0.35f);
                            grid(toys, 5, 2.0f, 0.0f);
                        }
                    }
                    else if (type == 0)
                    {
                        static const char* const wallMachines[6] = { "ElectricalCabinet", "GaugePanel", "ValveManifold", "BreakerPanel", "PipeJunction", "ServerRack" };
                        static const char* const machines[6] = { "PumpUnit", "PortableGenerator", "IbcTank", "AirCompressor", "ChemicalDrums", "CableSpool" };
                        along(wallMachines, 6, 1.4f, 0.5f);
                        grid(machines, 6, 3.2f, 0.0f);
                    }
                    else if (type == 1)
                    {
                        static const char* const wallLab[5] = { "ServerRack", "MedicalCabinet", "HazmatSuit", "FilingCabinet", "Whiteboard" };
                        static const char* const lab[5] = { "OfficeDesk", "Gurney", "ConferenceTable", "IvStand", "OfficeChair" };
                        along(wallLab, 5, 1.6f, 0.45f);
                        grid(lab, 5, 3.0f, 0.0f);
                    }
                    else if (type == 2)
                    {
                        static const char* const wallDorm[2] = { "Lockers", "Wardrobe" };
                        static const char* const beds[2] = { "BunkBed", "ArmyCot" };
                        along(wallDorm, 2, 1.6f, 0.4f);
                        grid(beds, 2, 2.6f, P);
                    }
                    else if (type == 3)
                    {
                        static const char* const wallKitchen[5] = { "KitchenCounter", "Stove", "Fridge", "SinkCabinet", "Dishwasher" };
                        static const char* const tables[2] = { "KitchenTable", "KitchenChair" };
                        along(wallKitchen, 5, 1.3f, 0.45f);
                        grid(tables, 2, 2.4f, 0.0f);
                    }
                    else if (type == 4)
                    {
                        static const char* const wallStore[3] = { "ShelvingRack", "StoreShelf", "FileBoxes" };
                        static const char* const store[5] = { "WrappedCrates", "FoundationCrate", "PalletStack", "JerryCans", "CardboardBoxes" };
                        along(wallStore, 3, 2.6f, 0.55f);
                        grid(store, 5, 3.0f, 0.0f);
                    }
                    else if (type == 6)
                    {
                        // The cremation room: a burnt pit, bodies piled round it.
                        put("CampfireRing", mx, my, 0.0f);
                        for (int i = 0; i < 6; ++i)
                        {
                            const float a = static_cast<float>(i) * 1.047f;
                            put("BodyBag", mx + std::cos(a) * 2.2f, my + std::sin(a) * 2.2f, a + P);
                        }
                    }
                    // Most rooms empty or stripped, some with signs of a fight.
                    if (!plain && (type == 5 || roll() < 0.25f))
                    {
                        static const char* const fight[5] = { "TablePile", "BodyBag", "FallenSoldier", "Papers", "ChairTower" };
                        for (int i = 0; i < 3; ++i)
                        {
                            if (roll() < 0.5f)
                            {
                                put(fight[static_cast<int>(roll() * 5) % 5], rx0 + 3.0f + roll() * 14.0f, ry0 + 3.0f + roll() * 14.0f, roll() * 6.28f);
                            }
                        }
                    }
                }
            }
            auto inWall = [&](float x, float y, float margin)
            {
                for (const Box& b : layout.m_walls)
                {
                    if (std::fabs(x - b.m_cx) < b.m_sx * 0.5f + margin && std::fabs(y - b.m_cy) < b.m_sy * 0.5f + margin)
                    {
                        return true;
                    }
                }
                return false;
            };
            layout.m_pickups.erase(std::remove_if(layout.m_pickups.begin(), layout.m_pickups.end(),
                [&](const ChunkLayout::Pickup& p) { return inWall(p.m_at.m_x, p.m_at.m_y, 0.4f); }), layout.m_pickups.end());
            layout.m_noclipSpots.erase(std::remove_if(layout.m_noclipSpots.begin(), layout.m_noclipSpots.end(),
                [&](const Point& p) { return inWall(p.m_x, p.m_y, 1.0f); }), layout.m_noclipSpots.end());
            layout.m_decals.erase(std::remove_if(layout.m_decals.begin(), layout.m_decals.end(),
                [&](const Decal& d) { return inWall(d.m_position.m_x, d.m_position.m_y, 0.2f); }), layout.m_decals.end());
        }

        // Level 16, the wiki's "Altered Topography" (its rainforest phase): a heavy rainforest, dense plant life, a fixed
        // dawn in persistent fog, shade everywhere; somewhere a tree covered in sand. Kinds: 23 fern patch (8 m),
        // 24 rainforest tree, 25 understorey bush, 26 the sand-covered tree. World-aligned 8 m patches.
        void BuildJungle(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_decals.clear();
            layout.m_clutter.clear();
            layout.m_placed.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            constexpr float Patch = 8.0f;
            for (int px = static_cast<int>(std::floor(cx0 / Patch)); static_cast<float>(px) * Patch < cx1; ++px)
            {
                for (int py = static_cast<int>(std::floor(cy0 / Patch)); static_cast<float>(py) * Patch < cy1; ++py)
                {
                    const float x = (static_cast<float>(px) + 0.5f) * Patch, y = (static_cast<float>(py) + 0.5f) * Patch;
                    if (x < cx0 || x >= cx1 || y < cy0 || y >= cy1)
                    {
                        continue;
                    }
                    const uint64_t h = Hash(settings.m_seed, TagProp, px, py, 16);
                    if (Unit(h) < 0.8f)
                    {
                        layout.m_placed.push_back({ Point{ x, y, 0.0f }, static_cast<float>(Mix(h ^ 1) % 4ull) * 1.5707963f, 23 });
                    }
                    const bool sand = Unit(Mix(h ^ 50)) < 0.004f;
                    for (int k = 0; k < 2; ++k)
                    {
                        const uint64_t g = Mix(h ^ (10 + k));
                        if (Unit(g) < 0.3f || (sand && k == 0))
                        {
                            const float tx = x + (Unit(Mix(g ^ 1)) - 0.5f) * (Patch - 2.0f), ty = y + (Unit(Mix(g ^ 2)) - 0.5f) * (Patch - 2.0f);
                            layout.m_placed.push_back({ Point{ tx, ty, 0.0f }, Unit(Mix(g ^ 3)) * 6.2831853f, sand && k == 0 ? 26 : 24 });
                            layout.m_blockers.push_back(Box{ tx, ty, 4.0f, 1.3f, 1.3f, 8.0f });
                        }
                    }
                    for (int k = 0; k < 2; ++k)
                    {
                        const uint64_t g = Mix(h ^ (30 + k));
                        if (Unit(g) < 0.45f)
                        {
                            layout.m_placed.push_back({ Point{ x + (Unit(Mix(g ^ 1)) - 0.5f) * Patch, y + (Unit(Mix(g ^ 2)) - 0.5f) * Patch, 0.0f },
                                Unit(Mix(g ^ 3)) * 6.2831853f, 25 });
                        }
                    }
                }
            }
        }

        // Level 39, the wiki's "Enchanted Forest": twisting dirt paths, about 2 m wide, through an oak forest that
        // covers both sides; a constant late dusk with nothing in the sky; small ponds by the paths now and then; no
        // entities. The wiki's 300 km round forest is wider than anyone walks, so it goes on. World space: 48 m tiles;
        // each tile edge is crossed by a path at a point of its own (so neighbours always meet), and every crossing
        // curves in to the tile's own wandering middle; some tiles' paths curl round into a loop. Kinds: 62-64 the oaks,
        // 65 undergrowth, 66 a pond's bank and reeds, 67 its water, 68 3 m of path. (The wiki's hills wait for the
        // ground to have shape: the ground collider is one flat plane for now.)
        void BuildEnchantedForest(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_decals.clear();
            layout.m_clutter.clear();
            layout.m_placed.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            constexpr float Tile = 48.0f, Step = 2.4f;
            // Where the path crosses a tile's edge, if it does: west edge of tile (i, j) (vertical) or its south edge.
            auto crossing = [&](int i, int j, bool vertical, float& x, float& y) -> bool
            {
                const uint64_t h = Hash(settings.m_seed, TagZone, i, j, vertical ? 391 : 392);
                if (Unit(h) > 0.72f)
                {
                    return false;
                }
                const float along = Tile * (0.22f + 0.56f * Unit(Mix(h ^ 7)));
                x = vertical ? static_cast<float>(i) * Tile : static_cast<float>(i) * Tile + along;
                y = vertical ? static_cast<float>(j) * Tile + along : static_cast<float>(j) * Tile;
                return true;
            };
            struct Pt { float x, y; };
            std::vector<Pt> path;      // every sample of every path near this chunk (for keeping the trees off it)
            std::vector<Pt> ponds;     // the ponds' middles
            auto lay = [&](const Pt& a, const Pt& b)
            {
                path.push_back(a);
                const float dx = b.x - a.x, dy = b.y - a.y;
                const float mx = (a.x + b.x) * 0.5f, my = (a.y + b.y) * 0.5f;
                if (inChunk(mx, my) && dx * dx + dy * dy > 0.01f)
                {
                    const uint64_t g = Hash(settings.m_seed, TagProp, static_cast<int>(std::floor(mx * 4.0f)), static_cast<int>(std::floor(my * 4.0f)), 393);
                    layout.m_placed.push_back({ Point{ mx, my, 0.0f }, std::atan2(-dx, dy) + (Unit(g) - 0.5f) * 0.08f, 68 });
                }
            };
            const int ti0 = static_cast<int>(std::floor(cx0 / Tile)) - 1, ti1 = static_cast<int>(std::floor(cx1 / Tile)) + 1;
            const int tj0 = static_cast<int>(std::floor(cy0 / Tile)) - 1, tj1 = static_cast<int>(std::floor(cy1 / Tile)) + 1;
            for (int i = ti0; i <= ti1; ++i)
            {
                for (int j = tj0; j <= tj1; ++j)
                {
                    const uint64_t h = Hash(settings.m_seed, TagZone, i, j, 390);
                    const Pt centre{ (static_cast<float>(i) + 0.5f + (Unit(Mix(h ^ 1)) - 0.5f) * 0.4f) * Tile,
                                     (static_cast<float>(j) + 0.5f + (Unit(Mix(h ^ 2)) - 0.5f) * 0.4f) * Tile };
                    Pt ends[5];
                    Pt inward[5];
                    int count = 0;
                    float x = 0.0f, y = 0.0f;
                    if (crossing(i, j, true, x, y)) { ends[count] = { x, y }; inward[count++] = { 1.0f, 0.0f }; }
                    if (crossing(i + 1, j, true, x, y)) { ends[count] = { x, y }; inward[count++] = { -1.0f, 0.0f }; }
                    if (crossing(i, j, false, x, y)) { ends[count] = { x, y }; inward[count++] = { 0.0f, 1.0f }; }
                    if (crossing(i, j + 1, false, x, y)) { ends[count] = { x, y }; inward[count++] = { 0.0f, -1.0f }; }
                    const Point spawn = SpawnPoint(settings);
                    if (std::floor(spawn.m_x / Tile) == static_cast<float>(i) && std::floor(spawn.m_y / Tile) == static_cast<float>(j))
                    {
                        // You come to on a path (the wiki's wanderers always do): a spur from where you wake to the middle.
                        ends[count] = { spawn.m_x, spawn.m_y - 1.0f };
                        inward[count++] = { 0.0f, 1.0f };
                    }
                    for (int e = 0; e < count; ++e)
                    {
                        // A cubic curve: straight in from the edge, then swinging off sideways before it meets the middle.
                        const uint64_t g = Mix(h ^ (20 + e));
                        const float swing = (Unit(g) - 0.5f) * Tile * 0.9f;
                        const Pt p0 = ends[e];
                        const Pt p1{ p0.x + inward[e].x * Tile * 0.3f, p0.y + inward[e].y * Tile * 0.3f };
                        const Pt p2{ centre.x - inward[e].y * swing + inward[e].x * -Tile * 0.05f, centre.y + inward[e].x * swing + inward[e].y * -Tile * 0.05f };
                        const Pt p3 = centre;
                        float length = 0.0f;
                        Pt last = p0;
                        for (int k = 1; k <= 40; ++k)
                        {
                            const float t = static_cast<float>(k) / 40.0f, u = 1.0f - t;
                            const Pt q{ u * u * u * p0.x + 3 * u * u * t * p1.x + 3 * u * t * t * p2.x + t * t * t * p3.x,
                                        u * u * u * p0.y + 3 * u * u * t * p1.y + 3 * u * t * t * p2.y + t * t * t * p3.y };
                            length += std::hypot(q.x - last.x, q.y - last.y);
                            last = q;
                        }
                        const int pieces = std::max(1, static_cast<int>(std::ceil(length / Step)));
                        Pt prev = p0;
                        for (int k = 1; k <= pieces * 4; ++k) // fine steps, a piece laid at every arc length Step
                        {
                            const float t = static_cast<float>(k) / static_cast<float>(pieces * 4), u = 1.0f - t;
                            const Pt q{ u * u * u * p0.x + 3 * u * u * t * p1.x + 3 * u * t * t * p2.x + t * t * t * p3.x,
                                        u * u * u * p0.y + 3 * u * u * t * p1.y + 3 * u * t * t * p2.y + t * t * t * p3.y };
                            if (std::hypot(q.x - prev.x, q.y - prev.y) >= Step || k == pieces * 4)
                            {
                                lay(prev, q);
                                prev = q;
                            }
                        }
                    }
                    if (count == 0 || Unit(Mix(h ^ 40)) < 0.3f)
                    {
                        // The wiki's loops and curls: a ring of path round a stand of oaks, touching the middle.
                        const float r = 6.0f + 6.0f * Unit(Mix(h ^ 41)), a0 = Unit(Mix(h ^ 42)) * 6.2831853f;
                        const Pt o{ centre.x + std::cos(a0) * r, centre.y + std::sin(a0) * r };
                        const int pieces = static_cast<int>(std::ceil(6.2831853f * r / Step));
                        for (int k = 0; k < pieces; ++k)
                        {
                            const float a = a0 + 3.14159265f + 6.2831853f * static_cast<float>(k) / static_cast<float>(pieces);
                            const float b = a0 + 3.14159265f + 6.2831853f * static_cast<float>(k + 1) / static_cast<float>(pieces);
                            lay(Pt{ o.x + std::cos(a) * r, o.y + std::sin(a) * r }, Pt{ o.x + std::cos(b) * r, o.y + std::sin(b) * r });
                        }
                    }
                }
            }
            // Ponds: now and then, a few meters off a path (decided by the 24 m square the path sample falls in).
            {
                std::vector<int64_t> seen;
                for (size_t k = 0; k < path.size(); k += 5)
                {
                    const int sx = static_cast<int>(std::floor(path[k].x / 24.0f)), sy = static_cast<int>(std::floor(path[k].y / 24.0f));
                    const int64_t key = (static_cast<int64_t>(sx) << 32) ^ static_cast<int64_t>(static_cast<uint32_t>(sy));
                    if (std::find(seen.begin(), seen.end(), key) != seen.end())
                    {
                        continue;
                    }
                    seen.push_back(key);
                    const uint64_t g = Hash(settings.m_seed, TagProp, sx, sy, 394);
                    if (Unit(g) > 0.09f)
                    {
                        continue;
                    }
                    const size_t next = std::min(path.size() - 1, k + 1);
                    float dx = path[next].x - path[k].x, dy = path[next].y - path[k].y;
                    const float l = std::max(0.01f, std::hypot(dx, dy));
                    dx /= l;
                    dy /= l;
                    const float side = Unit(Mix(g ^ 1)) < 0.5f ? -1.0f : 1.0f;
                    const Pt c{ path[k].x - dy * side * 6.2f, path[k].y + dx * side * 6.2f };
                    bool clear = true;
                    for (const Pt& q : path)
                    {
                        if ((q.x - c.x) * (q.x - c.x) + (q.y - c.y) * (q.y - c.y) < 4.8f * 4.8f) { clear = false; break; }
                    }
                    if (!clear)
                    {
                        continue;
                    }
                    ponds.push_back(c);
                    if (inChunk(c.x, c.y))
                    {
                        const float yaw = Unit(Mix(g ^ 2)) * 6.2831853f;
                        layout.m_placed.push_back({ Point{ c.x, c.y, 0.0f }, yaw, 66 });
                        layout.m_placed.push_back({ Point{ c.x, c.y, 0.0f }, yaw, 67 });
                        layout.m_water.push_back(Box{ c.x, c.y, -0.14f, 5.2f, 5.2f, 0.6f }); // wading-deep, its top the surface (0.16)
                    }
                }
            }
            auto offPath = [&](float x, float y, float clearance)
            {
                for (const Pt& q : path)
                {
                    if ((q.x - x) * (q.x - x) + (q.y - y) * (q.y - y) < clearance * clearance) { return false; }
                }
                for (const Pt& c : ponds)
                {
                    if ((c.x - x) * (c.x - x) + (c.y - y) * (c.y - y) < (clearance + 3.8f) * (clearance + 3.8f)) { return false; }
                }
                return true;
            };
            // The oaks: a jittered 7 m grid, close enough that the forest walls the paths in, never on them.
            constexpr float Grove = 7.0f;
            for (int gx = static_cast<int>(std::floor(cx0 / Grove)); static_cast<float>(gx) * Grove < cx1; ++gx)
            {
                for (int gy = static_cast<int>(std::floor(cy0 / Grove)); static_cast<float>(gy) * Grove < cy1; ++gy)
                {
                    const uint64_t g = Hash(settings.m_seed, TagProp, gx, gy, 395);
                    const float x = (static_cast<float>(gx) + 0.2f + 0.6f * Unit(Mix(g ^ 1))) * Grove;
                    const float y = (static_cast<float>(gy) + 0.2f + 0.6f * Unit(Mix(g ^ 2))) * Grove;
                    if (!inChunk(x, y) || Unit(g) > 0.72f || !offPath(x, y, 3.2f))
                    {
                        continue;
                    }
                    layout.m_placed.push_back({ Point{ x, y, 0.0f }, Unit(Mix(g ^ 3)) * 6.2831853f, 62 + static_cast<int>(Mix(g ^ 4) % 3ull) });
                    layout.m_blockers.push_back(Box{ x, y, 4.0f, 1.3f, 1.3f, 8.0f }); // the wiki: they can't be moved or broken
                }
            }
            // Undergrowth in between, thinning toward the paths.
            constexpr float Brush = 5.0f;
            for (int gx = static_cast<int>(std::floor(cx0 / Brush)); static_cast<float>(gx) * Brush < cx1; ++gx)
            {
                for (int gy = static_cast<int>(std::floor(cy0 / Brush)); static_cast<float>(gy) * Brush < cy1; ++gy)
                {
                    const uint64_t g = Hash(settings.m_seed, TagProp, gx, gy, 396);
                    const float x = (static_cast<float>(gx) + Unit(Mix(g ^ 1))) * Brush;
                    const float y = (static_cast<float>(gy) + Unit(Mix(g ^ 2))) * Brush;
                    if (inChunk(x, y) && Unit(g) < 0.42f && offPath(x, y, 2.6f))
                    {
                        layout.m_placed.push_back({ Point{ x, y, 0.0f }, Unit(Mix(g ^ 3)) * 6.2831853f, 65 });
                    }
                }
            }
            // A noclip spot only on the path, where you'd look for one.
            layout.m_noclipSpots.erase(std::remove_if(layout.m_noclipSpots.begin(), layout.m_noclipSpots.end(),
                [&](const Point& p) { return offPath(p.m_x, p.m_y, 1.5f); }), layout.m_noclipSpots.end());
        }

        // Level 17, the wiki's "The Carrier": the passages of a 1940s warship, each the same naval design, lined with
        // compartments (barracks, galleys, radio rooms, engineering stations, stores, now and then an infirmary), pipes
        // and lights along the walls and deckhead, heavy bulkhead doors between the sections. World space: passages run
        // along Y every 12.4 m (5 m compartments either side of a 2.4 m passage), a bulkhead every 24 m, a cross
        // passage every 48 m.
        constexpr float ShipPeriodX = 12.4f, ShipRoom = 5.0f, ShipHall = 2.4f, ShipBay = 4.0f, ShipBulkhead = 24.0f, ShipCross = 48.0f;

        void BuildShip(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell, int style = 17)
        {
            // style 17: the warship; 26: the cruise liner's lower decks (the wiki's "SS Fun =)"): no pipes or
            // bulkheads, staterooms and party rooms off the passages, Partygoer litter everywhere.
            const bool cruise = style == 26;
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_clutter.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            const float h = settings.m_ceilingHeight, t = 0.15f;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            auto wall = [&](float xa, float ya, float xb, float yb)
            {
                const bool alongX = std::fabs(yb - ya) < 1.0e-3f;
                float a = alongX ? std::min(xa, xb) : std::min(ya, yb), b = alongX ? std::max(xa, xb) : std::max(ya, yb);
                const float fixed = alongX ? ya : xa;
                const float lo = alongX ? cx0 : cy0, hi = alongX ? cx1 : cy1, flo = alongX ? cy0 : cx0, fhi = alongX ? cy1 : cx1;
                if (fixed < flo || fixed >= fhi)
                {
                    return;
                }
                a = std::max(a, lo);
                b = std::min(b, hi);
                const int pieces = static_cast<int>(std::ceil((b - a) / 2.0f - 1.0e-3f));
                for (int i = 0; i < pieces; ++i)
                {
                    const float p0 = a + (b - a) * static_cast<float>(i) / static_cast<float>(pieces);
                    const float p1 = a + (b - a) * static_cast<float>(i + 1) / static_cast<float>(pieces);
                    layout.m_walls.push_back(alongX ? Box{ (p0 + p1) * 0.5f, fixed, h * 0.5f, p1 - p0, t, h }
                                                    : Box{ fixed, (p0 + p1) * 0.5f, h * 0.5f, t, p1 - p0, h });
                }
            };
            auto light = [&](float x, float y, uint64_t g, float working)
            {
                if (!inChunk(x, y))
                {
                    return;
                }
                const float r = Unit(g);
                const LightState state = r < working ? LightState::Working : (r < working + 0.15f ? LightState::Flickering : LightState::Dead);
                layout.m_lights.push_back(Light{ Point{ x, y, h }, state });
            };
            auto put = [&](const char* name, float x, float y, float yaw)
            {
                const int k = ClutterKind(name);
                if (k >= 0 && inChunk(x, y))
                {
                    layout.m_clutter.push_back(ChunkLayout::Clutter{ Point{ x, y, 0.0f }, yaw, k });
                }
            };
            // A pipe run: a long thin box, drawn with the pillar material, cut to the chunk.
            auto pipe = [&](float x, float ya, float yb, float z, float r)
            {
                if (x < cx0 || x >= cx1)
                {
                    return;
                }
                const float a = std::max(ya, cy0), b = std::min(yb, cy1);
                if (b - a > 0.1f)
                {
                    layout.m_pillars.push_back(Box{ x, (a + b) * 0.5f, z, r, b - a, r });
                }
            };
            const float P = 1.5707963f, Pi = 3.1415927f;
            const int ga = static_cast<int>(std::floor(cx0 / ShipPeriodX)) - 1, gb = static_cast<int>(std::floor(cx1 / ShipPeriodX)) + 1;
            const int ba = static_cast<int>(std::floor(cy0 / ShipBay)) - 1, bb = static_cast<int>(std::floor(cy1 / ShipBay)) + 1;
            for (int gx = ga; gx <= gb; ++gx)
            {
                const float X0 = static_cast<float>(gx) * ShipPeriodX;
                const float hx0 = X0 + ShipRoom, hx1 = hx0 + ShipHall;  // the passage
                // Pipes down both sides of the passage under the deckhead, and a fat one over the middle.
                if (!cruise)
                {
                    pipe(hx0 + 0.25f, cy0, cy1, h - 0.25f, 0.14f);
                    pipe(hx0 + 0.25f, cy0, cy1, h - 0.5f, 0.09f);
                    pipe(hx1 - 0.25f, cy0, cy1, h - 0.3f, 0.12f);
                    pipe(hx0 + ShipHall * 0.5f, cy0, cy1, h - 0.12f, 0.22f);
                }
                for (int by = ba; by <= bb; ++by)
                {
                    const float Y0 = static_cast<float>(by) * ShipBay;
                    const uint64_t g = Hash(settings.m_seed, TagZone, gx, by, 17);
                    const bool cross = std::fabs(std::fmod(std::fabs(Y0), ShipCross)) < 1.0e-3f; // a cross passage in this bay
                    const bool bulkhead = std::fabs(std::fmod(std::fabs(Y0), ShipBulkhead)) < 1.0e-3f;
                    const uint64_t dz = Hash(settings.m_seed, TagZone, gx, FloorDiv(by, 6), 171);
                    const float working = cruise ? 0.85f : (Unit(dz) < 0.2f ? 0.05f : 0.6f);
                    light(hx0 + ShipHall * 0.5f, Y0 + 2.0f, Mix(g ^ 1), working);
                    if (bulkhead && !cross && !cruise)
                    {
                        // The bulkhead across the passage: a narrow hatch (1 m) in the middle.
                        wall(hx0, Y0, hx0 + ShipHall * 0.5f - 0.5f, Y0);
                        wall(hx0 + ShipHall * 0.5f + 0.5f, Y0, hx1, Y0);
                        put("ValveWheel", hx0 + 0.4f, Y0 + 0.3f, 0.0f);
                    }
                    if (cross)
                    {
                        // This bay is a passage running athwart: no compartments, only its walls at the bay's ends.
                        wall(X0, Y0, hx0, Y0);
                        wall(hx1, Y0, X0 + ShipPeriodX, Y0);
                        wall(X0, Y0 + ShipBay, hx0, Y0 + ShipBay);
                        wall(hx1, Y0 + ShipBay, X0 + ShipPeriodX, Y0 + ShipBay);
                        light(X0 + 2.5f, Y0 + 2.0f, Mix(g ^ 2), working);
                        light(hx1 + 2.5f, Y0 + 2.0f, Mix(g ^ 3), working);
                        continue;
                    }
                    for (int side = 0; side < 2; ++side)
                    {
                        // A compartment: 5 m deep off the passage, 4 m along it, a door (0.9 m) onto the passage.
                        const float rx0 = side == 0 ? X0 : hx1, rx1 = side == 0 ? hx0 : X0 + ShipPeriodX;
                        const float doorX = side == 0 ? hx0 : hx1;
                        const float inward = side == 0 ? -1.0f : 1.0f; // from the door into the room along X
                        const uint64_t c = Mix(g ^ (10 + side));
                        const float dy = Y0 + 1.2f + Unit(Mix(c ^ 1)) * 1.6f;
                        wall(doorX, Y0, doorX, dy - 0.45f);
                        wall(doorX, dy + 0.45f, doorX, Y0 + ShipBay);
                        if (side == 0)
                        {
                            wall(rx0, Y0, rx0, Y0 + ShipBay); // the outer side (the next passage's compartments share it)
                        }
                        wall(rx0, Y0 + ShipBay, rx1, Y0 + ShipBay);
                        const float mx = (rx0 + rx1) * 0.5f, my = Y0 + ShipBay * 0.5f;
                        light(mx, my, Mix(c ^ 2), working);
                        const float r = Unit(Mix(c ^ 3));
                        uint64_t q = Mix(c ^ 99);
                        auto roll = [&]() { q = Mix(q + 0x9E37ull); return Unit(q); };
                        // The far wall (away from the door) and the two side walls.
                        const float farX = side == 0 ? rx0 + 0.45f : rx1 - 0.45f, farYaw = side == 0 ? -P : P;
                        auto row = [&](const char* const* names, int count, float depth)
                        {
                            for (float a = Y0 + 0.7f; a < Y0 + ShipBay - 0.5f; a += 1.3f)
                            {
                                if (roll() < 0.75f)
                                {
                                    put(names[static_cast<int>(roll() * count) % count], side == 0 ? rx0 + depth : rx1 - depth, a, farYaw);
                                }
                            }
                        };
                        if (cruise)
                        {
                            // A stateroom (made bed, nightstand) or a party room: balloons, tables of gifts, chairs,
                            // a jukebox; litter on every floor.
                            if (r < 0.4f)
                            {
                                put("SingleBed", mx, Y0 + ShipBay - 1.1f, Pi);
                                put("Nightstand", mx + 0.9f, Y0 + ShipBay - 0.3f, Pi);
                                put("LuggagePile", farX, Y0 + 1.0f, farYaw);
                            }
                            else
                            {
                                put("PartyTable", mx, my, P);
                                put("GiftBoxes", mx, my + 0.9f, 0.0f);
                                put("Balloons", farX, Y0 + 0.6f, 0.0f);
                                put("Balloons", farX, Y0 + ShipBay - 0.6f, 0.0f);
                                put("PlasticChair", mx + inward * 0.9f, my - 0.6f, roll() * 6.28f);
                                if (roll() < 0.4f) { put("Jukebox", farX, my, farYaw); }
                            }
                            if (roll() < 0.6f) { put(roll() < 0.5f ? "TrashBags" : "Papers", mx + (roll() - 0.5f) * 2.0f, Y0 + 1.0f, roll() * 6.28f); }
                        }
                        else if (r < 0.3f)
                        {
                            // Barracks: bunks along the room, lockers at the far end.
                            for (int k = 0; k < 2; ++k)
                            {
                                put("BunkBed", mx + inward * (k ? 0.6f : -1.1f), Y0 + ShipBay - 0.6f, Pi);
                            }
                            put("Lockers", farX, Y0 + 1.0f, farYaw);
                            if (roll() < 0.5f) { put("SleepingBag", mx, Y0 + 1.0f, roll() * 6.28f); }
                        }
                        else if (r < 0.45f)
                        {
                            static const char* const galley[4] = { "KitchenCounter", "Stove", "SinkCabinet", "Fridge" };
                            row(galley, 4, 0.4f);
                            put("KitchenTable", mx, my, P);
                            put("KitchenChair", mx, my - 0.7f, 0.0f);
                            if (roll() < 0.4f) { put("DirtyDishes", mx, my + 0.6f, 0.0f); }
                        }
                        else if (r < 0.6f)
                        {
                            static const char* const radio[4] = { "RadioTransmitter", "GaugePanel", "FilingCabinet", "ElectricalCabinet" };
                            row(radio, 4, 0.35f);
                            put("OfficeDesk", mx, Y0 + ShipBay - 0.5f, Pi);
                            put("FieldRadio", mx + 0.3f, Y0 + ShipBay - 1.2f, Pi);
                            put("OfficeChair", mx, Y0 + ShipBay - 1.3f, Pi);
                        }
                        else if (r < 0.8f)
                        {
                            static const char* const engine[5] = { "ValveManifold", "PipeJunction", "BreakerPanel", "JunctionBox", "WaterHeater" };
                            row(engine, 5, 0.3f);
                            put("PumpUnit", mx, my, roll() < 0.5f ? 0.0f : P);
                            if (roll() < 0.5f) { put("Toolbox", mx + 0.8f, my - 1.0f, roll() * 6.28f); }
                        }
                        else if (r < 0.95f)
                        {
                            static const char* const stores[4] = { "ShelvingRack", "WrappedCrates", "AmmoCrate", "CardboardBoxes" };
                            row(stores, 4, 0.5f);
                            put("FoundationCrate", mx, my, 0.0f);
                        }
                        else
                        {
                            // An infirmary: beds and the dead.
                            put("HospitalBed", mx, Y0 + ShipBay - 1.1f, Pi);
                            put("MedicalCabinet", farX, my, farYaw);
                            put("BodyBag", mx, Y0 + 1.0f, P);
                        }
                    }
                }
            }
            auto inWall = [&](float x, float y, float margin)
            {
                for (const Box& b : layout.m_walls)
                {
                    if (std::fabs(x - b.m_cx) < b.m_sx * 0.5f + margin && std::fabs(y - b.m_cy) < b.m_sy * 0.5f + margin)
                    {
                        return true;
                    }
                }
                return false;
            };
            layout.m_pickups.erase(std::remove_if(layout.m_pickups.begin(), layout.m_pickups.end(),
                [&](const ChunkLayout::Pickup& p) { return inWall(p.m_at.m_x, p.m_at.m_y, 0.4f); }), layout.m_pickups.end());
            layout.m_noclipSpots.erase(std::remove_if(layout.m_noclipSpots.begin(), layout.m_noclipSpots.end(),
                [&](const Point& p) { return inWall(p.m_x, p.m_y, 1.0f); }), layout.m_noclipSpots.end());
            layout.m_decals.erase(std::remove_if(layout.m_decals.begin(), layout.m_decals.end(),
                [&](const Decal& d) { return inWall(d.m_position.m_x, d.m_position.m_y, 0.2f); }), layout.m_decals.end());
        }

        // Level 19, the wiki's attic: odd-shaped attic spaces whose ceilings slope down to the floor (a run of sloping roof
        // against every wall), floorboards mixed with pink insulation, no natural light: an orange glow up through some
        // of the boards. Kinds: 27 roof slope (4 m), 28 insulation, 29 glowing boards. The plain level's rooms and walls.
        void BuildAttic(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_pillars.clear();
            layout.m_placed.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            const float P = 1.5707963f, Pi = 3.1415927f;
            for (const Box& w : layout.m_walls)
            {
                const bool alongX = w.m_sx >= w.m_sy;
                const float len = alongX ? w.m_sx : w.m_sy;
                if (len < 2.0f)
                {
                    continue;
                }
                const float half = (alongX ? w.m_sy : w.m_sx) * 0.5f;
                // Both faces; the model slopes toward -Y at yaw 0 (the import turns it half round).
                if (alongX)
                {
                    layout.m_placed.push_back({ Point{ w.m_cx, w.m_cy + half, 0.0f }, Pi, 27 });
                    layout.m_placed.push_back({ Point{ w.m_cx, w.m_cy - half, 0.0f }, 0.0f, 27 });
                }
                else
                {
                    layout.m_placed.push_back({ Point{ w.m_cx + half, w.m_cy, 0.0f }, P, 27 });
                    layout.m_placed.push_back({ Point{ w.m_cx - half, w.m_cy, 0.0f }, -P, 27 });
                }
            }
            for (int x = 0; x < n; ++x)
            {
                for (int y = 0; y < n; ++y)
                {
                    const int gx = baseX + x, gy = baseY + y;
                    const float cx = (static_cast<float>(gx) + 0.5f) * cell, cy = (static_cast<float>(gy) + 0.5f) * cell;
                    const uint64_t h = Hash(settings.m_seed, TagProp, gx, gy, 19);
                    const float yaw = static_cast<float>(Mix(h ^ 1) % 4ull) * P;
                    if (Unit(h) < 0.3f)
                    {
                        layout.m_placed.push_back({ Point{ cx + (Unit(Mix(h ^ 2)) - 0.5f) * 1.2f, cy + (Unit(Mix(h ^ 3)) - 0.5f) * 1.2f, 0.0f }, yaw, 28 });
                    }
                    else if (Unit(h) < 0.42f)
                    {
                        layout.m_placed.push_back({ Point{ cx, cy, 0.0f }, yaw, 29 });
                    }
                }
            }
        }

        // Level 21, the wiki's "Numbered Doors": four long hallways meeting at a small open square that holds chairs and a
        // desk. Doors line both sides of the halls at random intervals: numbered, sandstone, plain, some with a smiley
        // face. In the hall to the right of the desk, a door under a red neon EXIT sign. The square: 12 m, at the origin.
        void BuildDoorHalls(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_clutter.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            const float h = settings.m_ceilingHeight, t = 0.2f, Sq = 6.0f, Hw = 1.6f;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            auto wall = [&](float xa, float ya, float xb, float yb)
            {
                const bool alongX = std::fabs(yb - ya) < 1.0e-3f;
                float a = alongX ? std::min(xa, xb) : std::min(ya, yb), b = alongX ? std::max(xa, xb) : std::max(ya, yb);
                const float fixed = alongX ? ya : xa;
                const float lo = alongX ? cx0 : cy0, hi = alongX ? cx1 : cy1, flo = alongX ? cy0 : cx0, fhi = alongX ? cy1 : cx1;
                if (fixed < flo || fixed >= fhi)
                {
                    return;
                }
                a = std::max(a, lo);
                b = std::min(b, hi);
                const int pieces = static_cast<int>(std::ceil((b - a) / 3.0f - 1.0e-3f));
                for (int i = 0; i < pieces; ++i)
                {
                    const float p0 = a + (b - a) * static_cast<float>(i) / static_cast<float>(pieces);
                    const float p1 = a + (b - a) * static_cast<float>(i + 1) / static_cast<float>(pieces);
                    layout.m_walls.push_back(alongX ? Box{ (p0 + p1) * 0.5f, fixed, h * 0.5f, p1 - p0, t, h }
                                                    : Box{ fixed, (p0 + p1) * 0.5f, h * 0.5f, t, p1 - p0, h });
                }
            };
            auto put = [&](const char* name, float x, float y, float yaw)
            {
                const int k = ClutterKind(name);
                if (k >= 0 && inChunk(x, y))
                {
                    layout.m_clutter.push_back(ChunkLayout::Clutter{ Point{ x, y, 0.0f }, yaw, k });
                }
            };
            const float P = 1.5707963f, Pi = 3.1415927f;
            // The square's walls, open where the four halls leave it.
            for (int s = 0; s < 4; ++s)
            {
                const float sx = (s & 1) ? 1.0f : -1.0f;
                if (s < 2)
                {
                    wall(sx * Sq, -Sq, sx * Sq, -Hw);
                    wall(sx * Sq, Hw, sx * Sq, Sq);
                }
                else
                {
                    wall(-Sq, sx * Sq, -Hw, sx * Sq);
                    wall(Hw, sx * Sq, Sq, sx * Sq);
                }
            }
            put("OfficeDesk", 0.0f, 1.0f, 0.0f);
            put("OfficeChair", 0.0f, 0.2f, 0.0f);
            put("PlasticChair", -3.0f, -3.0f, 0.8f);
            put("PlasticChair", 3.2f, -2.6f, -0.6f);
            put("PlasticChair", -2.6f, 3.4f, 2.4f);
            if (inChunk(2.0f, 2.0f)) { layout.m_lights.push_back(Light{ Point{ 2.0f, 2.0f, h }, LightState::Working }); }
            if (inChunk(-2.0f, -2.0f)) { layout.m_lights.push_back(Light{ Point{ -2.0f, -2.0f, h }, LightState::Working }); }
            // The four halls: walls either side out to forever, doors in them, lights down the middle.
            static const char* const doors[3] = { "DoorInWall", "DoorInWall", "LoneDoor" };
            for (int dir = 0; dir < 4; ++dir)
            {
                const bool alongX = dir < 2;
                const float sign = (dir % 2 == 0) ? 1.0f : -1.0f;
                // The span of this hall inside the chunk, along its length.
                const float lo = alongX ? cx0 : cy0, hi = alongX ? cx1 : cy1;
                const float a0 = sign > 0 ? std::max(lo, Sq) : lo, a1 = sign > 0 ? hi : std::min(hi, -Sq);
                if (a1 <= a0)
                {
                    continue;
                }
                for (int side = -1; side <= 1; side += 2)
                {
                    if (alongX)
                    {
                        wall(a0, side * Hw, a1, side * Hw);
                    }
                    else
                    {
                        wall(side * Hw, a0, side * Hw, a1);
                    }
                }
                for (float a = std::ceil(a0 / 2.0f) * 2.0f; a < a1; a += 2.0f)
                {
                    const uint64_t g = Hash(settings.m_seed, TagExit, dir, static_cast<int64_t>(a), 21);
                    if (std::fmod(std::fabs(a), 8.0f) < 0.5f)
                    {
                        const float r = Unit(Mix(g ^ 5));
                        const LightState state = r < 0.75f ? LightState::Working : (r < 0.88f ? LightState::Flickering : LightState::Dead);
                        if (alongX ? inChunk(a, 0.0f) : inChunk(0.0f, a))
                        {
                            layout.m_lights.push_back(Light{ alongX ? Point{ a, 0.0f, h } : Point{ 0.0f, a, h }, state });
                        }
                    }
                    for (int side = -1; side <= 1; side += 2)
                    {
                        const uint64_t d = Mix(g ^ static_cast<uint64_t>(side + 2));
                        if (Unit(d) > 0.4f)
                        {
                            continue;
                        }
                        // On the wall's face, facing into the hall.
                        const float off = side * (Hw - 0.15f);
                        const float yaw = alongX ? (side > 0 ? Pi : 0.0f) : (side > 0 ? P : -P);
                        put(doors[Mix(d ^ 1) % 3ull], alongX ? a : off, alongX ? off : a, yaw);
                    }
                }
            }
            // The EXIT: in the hall to the right of the desk (+X), 10 m along, under its red neon sign.
            if (inChunk(10.0f, Hw))
            {
                layout.m_exits.push_back(ChunkLayout::Exit{ Point{ 10.0f, Hw - 0.1f, 0.0f }, 0.0f, 0, 0.0f, 0.0f });
            }
        }

        // Level 22, the wiki's ruined car park: an endless multi-storey car park gone to ruin. Concrete pillars and low
        // slabs, rows of parking bays full of rusted, gutted 1950s cars, shopping trolleys of supplies, rubble, girders
        // and rebar everywhere, and the camps of those who lived here: tents and shacks, sleeping bags, cookers.
        // World space: a 6 m driving lane every 16 m along Y, 5 m bays either side, pillars every 7.5 m on the bay lines.
        void BuildCarPark(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_clutter.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            const float h = settings.m_ceilingHeight;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            auto put = [&](const char* name, float x, float y, float yaw)
            {
                const int k = ClutterKind(name);
                if (k >= 0 && inChunk(x, y))
                {
                    layout.m_clutter.push_back(ChunkLayout::Clutter{ Point{ x, y, 0.0f }, yaw, k });
                }
            };
            const float P = 1.5707963f, Pi = 3.1415927f;
            constexpr float Row = 16.0f, Bay = 2.5f, Span = 7.5f;
            for (int ry = static_cast<int>(std::floor(cy0 / Row)) - 1; static_cast<float>(ry) * Row < cy1 + Row; ++ry)
            {
                const float Y0 = static_cast<float>(ry) * Row; // bays y 0..5, lane 5..11, bays 11..16
                for (int bx = static_cast<int>(std::floor(cx0 / Bay)); static_cast<float>(bx) * Bay < cx1; ++bx)
                {
                    const float x = (static_cast<float>(bx) + 0.5f) * Bay;
                    for (int side = 0; side < 2; ++side)
                    {
                        const float y = side == 0 ? Y0 + 2.6f : Y0 + 13.4f;
                        const uint64_t g = Hash(settings.m_seed, TagProp, bx, ry * 2 + side, 22);
                        const float r = Unit(g);
                        // Nose in toward the bay's back, facing the lane... or what is left of them.
                        const float yaw = (side == 0 ? 0.0f : Pi) + (Unit(Mix(g ^ 1)) - 0.5f) * 0.25f;
                        if (r < 0.42f)
                        {
                            put("WreckedCar", x, y, yaw);
                        }
                        else if (r < 0.5f)
                        {
                            put(Unit(Mix(g ^ 2)) < 0.5f ? "CarGrey" : "CarBlue", x, y, yaw);
                        }
                        else if (r < 0.58f)
                        {
                            put("ShoppingCart", x + (Unit(Mix(g ^ 3)) - 0.5f), y, Unit(Mix(g ^ 4)) * 6.28f);
                        }
                    }
                }
                // Pillars on the bay lines (back of the bays, both rows), every 7.5 m.
                for (int px = static_cast<int>(std::floor(cx0 / Span)); static_cast<float>(px) * Span < cx1; ++px)
                {
                    const float x = static_cast<float>(px) * Span;
                    for (float y : { Y0 + 0.3f, Y0 + 5.2f, Y0 + 10.8f })
                    {
                        if (inChunk(x, y))
                        {
                            const uint64_t g = Hash(settings.m_seed, TagProp, px, static_cast<int64_t>(y * 10.0f), 221);
                            if (Unit(g) < 0.08f)
                            {
                                // A pillar mined away to a stump, its rubble round it.
                                layout.m_pillars.push_back(Box{ x, y, 0.4f, 0.8f, 0.8f, 0.8f });
                                put("RebarBundle", x + 0.9f, y, Unit(Mix(g ^ 1)) * 6.28f);
                                put("CinderBlocks", x - 0.8f, y + 0.6f, 0.0f);
                                continue;
                            }
                            layout.m_pillars.push_back(Box{ x, y, h * 0.5f, 0.8f, 0.8f, h });
                        }
                    }
                    // Lights over the lane, most dead.
                    if (inChunk(x, Y0 + 8.0f))
                    {
                        const float r = Unit(Hash(settings.m_seed, TagLight, px, ry, 22));
                        layout.m_lights.push_back(Light{ Point{ x, Y0 + 8.0f, h }, r < 0.6f ? LightState::Working : (r < 0.75f ? LightState::Flickering : LightState::Dead) });
                    }
                    // Rubble, girders and junk in the lanes.
                    const uint64_t j = Hash(settings.m_seed, TagClutter, px, ry, 22);
                    if (Unit(j) < 0.3f)
                    {
                        static const char* const junk[6] = { "CinderBlocks", "RebarBundle", "CementBags", "TireStack", "OilBarrel", "TrashBags" };
                        put(junk[Mix(j ^ 1) % 6ull], x + Unit(Mix(j ^ 2)) * Span, Y0 + 6.0f + Unit(Mix(j ^ 3)) * 4.0f, Unit(Mix(j ^ 4)) * 6.28f);
                    }
                }
                // Camps: now and then a stretch of lane taken over by tents and shacks.
                for (int cxi = static_cast<int>(std::floor(cx0 / 30.0f)); static_cast<float>(cxi) * 30.0f < cx1; ++cxi)
                {
                    const uint64_t c = Hash(settings.m_seed, TagZone, cxi, ry, 22);
                    if (Unit(c) > 0.3f)
                    {
                        continue;
                    }
                    const float mx = static_cast<float>(cxi) * 30.0f + 8.0f + Unit(Mix(c ^ 1)) * 14.0f, my = Y0 + 8.0f;
                    static const char* const camp[7] = { "CampTent", "PalletPile", "SleepingBag", "CampfireRing", "Lantern", "CoolerBox", "Backpack" };
                    for (int k = 0; k < 7; ++k)
                    {
                        const float a = static_cast<float>(k) * 0.9f + Unit(Mix(c ^ (10 + k)));
                        put(camp[k], mx + std::cos(a) * (k == 3 ? 0.0f : 2.2f), my + std::sin(a) * (k == 3 ? 0.0f : 1.8f), a + P);
                    }
                }
            }
        }

        // Level 23, the wiki's "Petrified Garden": its glow rooms, big damp caverns like underground forests (the caves'
        // rock columns become trees), lit by glowing growths of many colours: fungi and bushes. Deep in, overgrown ruins
        // (broken columns) with pottery. Kinds: 30, 31 glowing fungi (blue, pink), 32 glowing bush, 33 ruined column,
        // 34 pottery. The plain cave layout under it.
        void BuildGlowCave(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_placed.clear();
            for (int x = 0; x < n; ++x)
            {
                for (int y = 0; y < n; ++y)
                {
                    const int gx = baseX + x, gy = baseY + y;
                    const float cx = (static_cast<float>(gx) + 0.5f) * cell, cy = (static_cast<float>(gy) + 0.5f) * cell;
                    const uint64_t h = Hash(settings.m_seed, TagProp, gx, gy, 23);
                    for (int k = 0; k < 3; ++k)
                    {
                        const uint64_t g = Mix(h ^ (k + 1));
                        const float r = Unit(g);
                        const float px = cx + (Unit(Mix(g ^ 1)) - 0.5f) * cell * 0.8f, py = cy + (Unit(Mix(g ^ 2)) - 0.5f) * cell * 0.8f;
                        const float yaw = Unit(Mix(g ^ 3)) * 6.2831853f;
                        if (r < 0.18f)
                        {
                            layout.m_placed.push_back({ Point{ px, py, 0.0f }, yaw, Unit(Mix(g ^ 4)) < 0.5f ? 30 : 31 });
                        }
                        else if (r < 0.28f)
                        {
                            layout.m_placed.push_back({ Point{ px, py, 0.0f }, yaw, 32 });
                        }
                    }
                    // Ruins: a whole patch of the cave now and then, a row of broken columns and pottery.
                    const uint64_t z = Hash(settings.m_seed, TagZone, FloorDiv(gx, 5), FloorDiv(gy, 5), 23);
                    if (Unit(z) < 0.18f && Mod(gy, 5) == 2 && Unit(Mix(h ^ 40)) < 0.7f)
                    {
                        layout.m_placed.push_back({ Point{ cx, cy, 0.0f }, static_cast<float>(Mix(h ^ 41) % 4ull) * 1.5707963f, 33 });
                        layout.m_blockers.push_back(Box{ cx, cy, 1.5f, 1.2f, 1.2f, 3.0f });
                        if (Unit(Mix(h ^ 42)) < 0.5f)
                        {
                            layout.m_placed.push_back({ Point{ cx + 1.6f, cy - 1.2f, 0.0f }, Unit(Mix(h ^ 43)) * 6.28f, 34 });
                        }
                    }
                }
            }
        }

        // Level 24, the wiki's "The Moon": the light grey painted plastic of a model Moon. Grey lumps lie about; every so
        // often a mining shaft (a headframe over its collar), rarely the PlasticWorks facility by the road that runs to
        // its gate. The sky (the model planets) follows the eye (EndlessLevelComponent). Kinds: 35 headframe, 36 shaft
        // collar, 37 PlasticWorks, 38 rocks.
        void BuildMoon(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_decals.clear();
            layout.m_placed.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            constexpr float Patch = 8.0f, Region = 128.0f, RoadEvery = 512.0f;
            auto nearRoad = [&](float y) { return std::fabs(y - std::round(y / RoadEvery) * RoadEvery) < 6.0f; };
            for (int px = static_cast<int>(std::floor(cx0 / Patch)); static_cast<float>(px) * Patch < cx1; ++px)
            {
                for (int py = static_cast<int>(std::floor(cy0 / Patch)); static_cast<float>(py) * Patch < cy1; ++py)
                {
                    const float x = (static_cast<float>(px) + 0.5f) * Patch, y = (static_cast<float>(py) + 0.5f) * Patch;
                    const uint64_t h = Hash(settings.m_seed, TagProp, px, py, 24);
                    if (inChunk(x, y) && Unit(h) < 0.12f && !nearRoad(y))
                    {
                        layout.m_placed.push_back({ Point{ x, y, 0.0f }, Unit(Mix(h ^ 1)) * 6.28f, 38 });
                    }
                }
            }
            // The road: a strip of darker paint along Y = 0 (every 512 m) out to the works' gates.
            for (int gx = baseX; gx < baseX + n; ++gx)
            {
                for (int gy = baseY; gy < baseY + n; ++gy)
                {
                    const float cy = (static_cast<float>(gy) + 0.5f) * cell;
                    if (std::fabs(cy - std::round(cy / RoadEvery) * RoadEvery) < cell * 0.5f)
                    {
                        layout.m_roads.push_back(Box{ (static_cast<float>(gx) + 0.5f) * cell, cy, 0.01f, cell, cell, 0.02f });
                    }
                }
            }
            for (int rx = static_cast<int>(std::floor(cx0 / Region)); static_cast<float>(rx) * Region < cx1; ++rx)
            {
                for (int ry = static_cast<int>(std::floor(cy0 / Region)); static_cast<float>(ry) * Region < cy1; ++ry)
                {
                    const uint64_t g = Hash(settings.m_seed, TagZone, rx, ry, 24);
                    const float r = Unit(g);
                    const float x = static_cast<float>(rx) * Region + 30.0f + Unit(Mix(g ^ 1)) * 68.0f;
                    float y = static_cast<float>(ry) * Region + 30.0f + Unit(Mix(g ^ 2)) * 68.0f;
                    if (Mod(ry, 4) == 0 && r < 0.25f)
                    {
                        // The PlasticWorks, its gate facing the road (the model's gate is on its -Y side; turned half
                        // round on import, so no turn here puts it toward +Y... the road lies at the region's foot).
                        y = static_cast<float>(ry) * Region + 24.0f;
                        if (inChunk(x, y))
                        {
                            layout.m_placed.push_back({ Point{ x, y, 0.0f }, 0.0f, 37 });
                            layout.m_blockers.push_back(Box{ x, y, 5.0f, 30.0f, 18.0f, 10.0f });
                            layout.m_blockers.push_back(Box{ x - 23.0f, y + 4.0f, 8.0f, 11.0f, 5.0f, 16.0f });
                        }
                        continue;
                    }
                    if (r < 0.6f && inChunk(x, y) && !nearRoad(y))
                    {
                        const float yaw = static_cast<float>(Mix(g ^ 3) % 4ull) * 1.5707963f;
                        layout.m_placed.push_back({ Point{ x, y, 0.0f }, yaw, 36 });
                        layout.m_placed.push_back({ Point{ x, y, 0.0f }, yaw, 35 });
                        for (int sx = -1; sx <= 1; sx += 2)
                        {
                            for (int sy = -1; sy <= 1; sy += 2)
                            {
                                layout.m_blockers.push_back(Box{ x + sx * 3.0f, y + sy * 3.0f, 3.0f, 0.5f, 0.5f, 6.0f });
                            }
                        }
                    }
                }
            }
        }

        // Level 27, the wiki's "Bunker Springs": not endless. A small enclosed limestone cave round a warm clear spring
        // pool fed by two little waterfalls from the walls, a pile of rocks rising from the water toward the way out;
        // a tunnel from it to a vast dark cavern. Kinds: 39 spring fall, 40 rock pile. All of it round the origin.
        void BuildSprings(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_decals.clear();
            layout.m_clutter.clear();
            layout.m_placed.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            layout.m_pickups.clear();
            layout.m_noclipSpots.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            const float h = settings.m_ceilingHeight, t = 0.6f;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            auto wall = [&](float xa, float ya, float xb, float yb)
            {
                const bool alongX = std::fabs(yb - ya) < 1.0e-3f;
                float a = alongX ? std::min(xa, xb) : std::min(ya, yb), b = alongX ? std::max(xa, xb) : std::max(ya, yb);
                const float fixed = alongX ? ya : xa;
                const float lo = alongX ? cx0 : cy0, hi = alongX ? cx1 : cy1, flo = alongX ? cy0 : cx0, fhi = alongX ? cy1 : cx1;
                if (fixed < flo || fixed >= fhi)
                {
                    return;
                }
                a = std::max(a, lo);
                b = std::min(b, hi);
                const int pieces = static_cast<int>(std::ceil((b - a) / 3.0f - 1.0e-3f));
                for (int i = 0; i < pieces; ++i)
                {
                    const float p0 = a + (b - a) * static_cast<float>(i) / static_cast<float>(pieces);
                    const float p1 = a + (b - a) * static_cast<float>(i + 1) / static_cast<float>(pieces);
                    layout.m_walls.push_back(alongX ? Box{ (p0 + p1) * 0.5f, fixed, h * 0.5f, p1 - p0, t, h }
                                                    : Box{ fixed, (p0 + p1) * 0.5f, h * 0.5f, t, p1 - p0, h });
                }
            };
            auto light = [&](float x, float y, LightState s)
            {
                if (inChunk(x, y))
                {
                    layout.m_lights.push_back(Light{ Point{ x, y, h }, s });
                }
            };
            auto place = [&](float x, float y, float yaw, int kind)
            {
                if (inChunk(x, y))
                {
                    layout.m_placed.push_back({ Point{ x, y, 0.0f }, yaw, kind });
                }
            };
            // The spring cave: 12 x 10 m, the way out to the north.
            wall(-6.0f, -5.0f, 6.0f, -5.0f);
            wall(-6.0f, -5.0f, -6.0f, 5.0f);
            wall(6.0f, -5.0f, 6.0f, 5.0f);
            wall(-6.0f, 5.0f, -1.3f, 5.0f);
            wall(1.3f, 5.0f, 6.0f, 5.0f);
            if (inChunk(0.0f, -0.5f))
            {
                layout.m_pools.push_back(Box{ 0.0f, -0.5f, 0.03f, 9.0f, 6.5f, 0.06f });
            }
            place(-2.5f, -4.7f, 0.0f, 39);          // a fall from the south wall
            place(-5.7f, 1.0f, -1.5707963f, 39);   // and one from the west
            place(0.0f, 3.2f, 0.0f, 40);           // the rocks up out of the water to the way out
            light(-2.0f, -1.0f, LightState::Working);
            light(3.0f, 2.0f, LightState::Flickering);
            // The tunnel north, 2.6 m wide, 30 m long.
            wall(-1.3f, 5.0f, -1.3f, 35.0f);
            wall(1.3f, 5.0f, 1.3f, 35.0f);
            for (float y = 11.0f; y < 35.0f; y += 8.0f)
            {
                light(0.0f, y, y > 25.0f ? LightState::Dead : LightState::Working);
            }
            // The vast cavern, its far walls lost in the dark.
            wall(-30.0f, 35.0f, -1.3f, 35.0f);
            wall(1.3f, 35.0f, 30.0f, 35.0f);
            wall(-30.0f, 35.0f, -30.0f, 95.0f);
            wall(30.0f, 35.0f, 30.0f, 95.0f);
            wall(-30.0f, 95.0f, 30.0f, 95.0f);
            for (int k = 0; k < 9; ++k)
            {
                const uint64_t g = Hash(settings.m_seed, TagProp, k, 27);
                const float x = -24.0f + Unit(g) * 48.0f, y = 42.0f + Unit(Mix(g ^ 1)) * 46.0f;
                if (inChunk(x, y))
                {
                    layout.m_pillars.push_back(Box{ x, y, h * 0.5f, 2.0f + Unit(Mix(g ^ 2)) * 2.0f, 2.0f + Unit(Mix(g ^ 3)) * 2.0f, h });
                }
            }
            light(0.0f, 64.0f, LightState::Working); // the one light: down through the opening in the roof
        }

        // Level 28, the wiki's "Final Virtue": not endless. Windswept grassland under a permanent overcast with a faint
        // blue glow; the safe zone about 13.5 km across, ringed by mountains, the black tar of the Living Abyss beyond
        // them; Stormstone Keep near the middle, the Stormstone Circle of six rune stones 1.6 km from it; now and then
        // a stand of trees. Kinds: 5-7 grass, 10 tree, 41 keep, 42 rune stone, 43 broken stone, 44 mountain.
        void BuildVirtue(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_decals.clear();
            layout.m_clutter.clear();
            layout.m_placed.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            constexpr float Safe = 6750.0f, Ring = 6850.0f, Patch = 8.0f;
            constexpr float KeepX = 0.0f, KeepY = 70.0f, CircleX = 1130.0f, CircleY = 1200.0f;
            // Beyond the mountains: the tar, a black glossy sheet over everything.
            for (int gx = baseX; gx < baseX + n; ++gx)
            {
                for (int gy = baseY; gy < baseY + n; ++gy)
                {
                    const float x = (static_cast<float>(gx) + 0.5f) * cell, y = (static_cast<float>(gy) + 0.5f) * cell;
                    if (std::hypot(x, y) > Ring + 120.0f)
                    {
                        layout.m_pools.push_back(Box{ x, y, 0.03f, cell, cell, 0.06f });
                    }
                }
            }
            // The grass, and here and there a stand of trees.
            for (int px = static_cast<int>(std::floor(cx0 / Patch)); static_cast<float>(px) * Patch < cx1; ++px)
            {
                for (int py = static_cast<int>(std::floor(cy0 / Patch)); static_cast<float>(py) * Patch < cy1; ++py)
                {
                    const float x = (static_cast<float>(px) + 0.5f) * Patch, y = (static_cast<float>(py) + 0.5f) * Patch;
                    if (!inChunk(x, y) || std::hypot(x, y) > Safe || (std::fabs(x - KeepX) < 30.0f && std::fabs(y - KeepY) < 30.0f))
                    {
                        continue;
                    }
                    const uint64_t h = Hash(settings.m_seed, TagProp, px, py, 28);
                    const float r = Unit(h);
                    if (r < 0.75f)
                    {
                        layout.m_placed.push_back({ Point{ x, y, 0.0f }, static_cast<float>(Mix(h ^ 1) % 4ull) * 1.5707963f, r < 0.25f ? 6 : (r < 0.6f ? 5 : 7) });
                    }
                    const uint64_t f = Hash(settings.m_seed, TagZone, FloorDiv(px, 12), FloorDiv(py, 12), 28);
                    if (Unit(f) < 0.08f && Unit(Mix(h ^ 2)) < 0.4f)
                    {
                        const float tx = x + (Unit(Mix(h ^ 3)) - 0.5f) * 5.0f, ty = y + (Unit(Mix(h ^ 4)) - 0.5f) * 5.0f;
                        layout.m_placed.push_back({ Point{ tx, ty, 0.0f }, Unit(Mix(h ^ 5)) * 6.28f, 10 });
                        layout.m_blockers.push_back(Box{ tx, ty, 2.4f, 0.7f, 0.7f, 4.8f });
                    }
                }
            }
            // Stormstone Keep.
            if (inChunk(KeepX, KeepY))
            {
                layout.m_placed.push_back({ Point{ KeepX, KeepY, 0.0f }, 0.0f, 41 });
            }
            // Its walls are solid (the gate on the south side, the breach in the east wall open).
            const Box keepWalls[6] = { { KeepX, KeepY + 21.0f, 5.0f, 44.0f, 2.0f, 10.0f }, { KeepX - 21.0f, KeepY, 5.0f, 2.0f, 44.0f, 10.0f },
                                       { KeepX - 12.5f, KeepY - 21.0f, 5.0f, 19.0f, 2.0f, 10.0f }, { KeepX + 12.5f, KeepY - 21.0f, 5.0f, 19.0f, 2.0f, 10.0f },
                                       { KeepX + 21.0f, KeepY - 10.0f, 5.0f, 2.0f, 24.0f, 10.0f }, { KeepX + 21.0f, KeepY + 15.0f, 5.0f, 2.0f, 14.0f, 10.0f } };
            for (const Box& b : keepWalls)
            {
                if (inChunk(b.m_cx, b.m_cy))
                {
                    layout.m_blockers.push_back(b);
                }
            }
            // The Stormstone Circle: six stones, two of them broken.
            for (int k = 0; k < 6; ++k)
            {
                const float a = static_cast<float>(k) * 1.0471976f + 0.3f;
                const float x = CircleX + std::cos(a) * 9.0f, y = CircleY + std::sin(a) * 9.0f;
                if (inChunk(x, y))
                {
                    layout.m_placed.push_back({ Point{ x, y, 0.0f }, a + 1.5707963f, (k == 2 || k == 5) ? 43 : 42 });
                    layout.m_blockers.push_back(Box{ x, y, 2.0f, 1.4f, 1.4f, 4.0f });
                }
            }
            // The mountains: a peak every 160 m round the ring, a little in and out; solid.
            const float r0 = std::hypot(std::max(std::fabs(cx0), std::fabs(cx1)), std::max(std::fabs(cy0), std::fabs(cy1)));
            const float r1 = std::hypot(std::min(std::fabs(cx0), std::fabs(cx1)) * (cx0 * cx1 > 0 ? 1.0f : 0.0f),
                                        std::min(std::fabs(cy0), std::fabs(cy1)) * (cy0 * cy1 > 0 ? 1.0f : 0.0f));
            if (r0 > Ring - 200.0f && r1 < Ring + 200.0f)
            {
                const int count = static_cast<int>(6.2831853f * Ring / 160.0f);
                for (int k = 0; k < count; ++k)
                {
                    const uint64_t g = Hash(settings.m_seed, TagZone, k, 2828);
                    const float a = 6.2831853f * static_cast<float>(k) / static_cast<float>(count);
                    const float rr = Ring + (Unit(g) - 0.5f) * 80.0f;
                    const float x = std::cos(a) * rr, y = std::sin(a) * rr;
                    if (inChunk(x, y))
                    {
                        layout.m_placed.push_back({ Point{ x, y, 0.0f }, Unit(Mix(g ^ 1)) * 6.28f, 44 });
                        layout.m_blockers.push_back(Box{ x, y, 60.0f, 170.0f, 170.0f, 120.0f });
                    }
                }
            }
        }

        // Level 29, the wiki's "Hyperian" island: plains, hills and forests vivid with flowers and tall red-trunked
        // white-leaved trees; small towns of wooden houses round a square, ringed by crop fields and scattered huts;
        // watchtowers on the high ground; a pale pink sky, the sun never moving. Kinds: 5-7 grass, 8 wheat, 9 barley,
        // 45 red tree, 46 flowers, 47 house, 48 hut, 49 watchtower. 160 m regions: a town in some, country in the rest.
        void BuildHyperia(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_decals.clear();
            layout.m_clutter.clear();
            layout.m_placed.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            constexpr float Patch = 8.0f, Region = 160.0f;
            const float P = 1.5707963f;
            auto isTown = [&](int rx, int ry) { return Unit(Hash(settings.m_seed, TagZone, rx, ry, 29)) < 0.3f; };
            for (int px = static_cast<int>(std::floor(cx0 / Patch)); static_cast<float>(px) * Patch < cx1; ++px)
            {
                for (int py = static_cast<int>(std::floor(cy0 / Patch)); static_cast<float>(py) * Patch < cy1; ++py)
                {
                    const float x = (static_cast<float>(px) + 0.5f) * Patch, y = (static_cast<float>(py) + 0.5f) * Patch;
                    if (!inChunk(x, y))
                    {
                        continue;
                    }
                    const int rx = static_cast<int>(std::floor(x / Region)), ry = static_cast<int>(std::floor(y / Region));
                    const float lx = x - static_cast<float>(rx) * Region, ly = y - static_cast<float>(ry) * Region; // 0..160
                    const uint64_t h = Hash(settings.m_seed, TagProp, px, py, 29);
                    const float yaw = static_cast<float>(Mix(h ^ 1) % 4ull) * P;
                    if (isTown(rx, ry))
                    {
                        const float dx = lx - 80.0f, dy = ly - 80.0f;
                        const float d = std::max(std::fabs(dx), std::fabs(dy));
                        if (d < 12.0f)
                        {
                            continue; // the square: bare ground
                        }
                        if (d < 44.0f)
                        {
                            // Houses in rings round the square, facing in, a lane between each ring.
                            const int ring = static_cast<int>((d - 12.0f) / 16.0f);
                            const float inRing = std::fmod(d - 12.0f, 16.0f);
                            if (inRing > 4.0f && inRing < 12.0f && Mod(std::fabs(dx) > std::fabs(dy) ? py : px, 2) == 0 && Unit(Mix(h ^ 2)) < 0.85f)
                            {
                                const float face = std::fabs(dx) > std::fabs(dy) ? (dx > 0 ? P : -P) : (dy > 0 ? 3.1415927f : 0.0f);
                                const bool hut = ring > 0 && Unit(Mix(h ^ 3)) < 0.3f;
                                layout.m_placed.push_back({ Point{ x, y, 0.0f }, face, hut ? 48 : 47 });
                                layout.m_blockers.push_back(Box{ x, y, 3.0f, hut ? 3.4f : 7.4f, hut ? 3.4f : 7.4f, 6.0f });
                            }
                            continue;
                        }
                        // The town's crop fields round it.
                        if (d < 76.0f)
                        {
                            layout.m_placed.push_back({ Point{ x, y, 0.0f }, 0.0f, Mod(FloorDiv(px, 4) + FloorDiv(py, 4), 2) == 0 ? 8 : 9 });
                            continue;
                        }
                    }
                    // The country: grass and flowers, groves of red trees, a scattered hut.
                    const float r = Unit(h);
                    if (r < 0.22f)
                    {
                        layout.m_placed.push_back({ Point{ x, y, 0.0f }, yaw, 46 });
                    }
                    else if (r < 0.85f)
                    {
                        layout.m_placed.push_back({ Point{ x, y, 0.0f }, yaw, r < 0.5f ? 5 : 6 });
                    }
                    const uint64_t grove = Hash(settings.m_seed, TagZone, FloorDiv(px, 8), FloorDiv(py, 8), 291);
                    if (Unit(grove) < 0.35f && Unit(Mix(h ^ 4)) < 0.35f)
                    {
                        const float tx = x + (Unit(Mix(h ^ 5)) - 0.5f) * 5.0f, ty = y + (Unit(Mix(h ^ 6)) - 0.5f) * 5.0f;
                        layout.m_placed.push_back({ Point{ tx, ty, 0.0f }, Unit(Mix(h ^ 7)) * 6.28f, 45 });
                        layout.m_blockers.push_back(Box{ tx, ty, 4.0f, 1.4f, 1.4f, 8.0f });
                    }
                    else if (Unit(Mix(h ^ 8)) < 0.004f)
                    {
                        layout.m_placed.push_back({ Point{ x, y, 0.0f }, yaw, 48 });
                        layout.m_blockers.push_back(Box{ x, y, 1.5f, 3.4f, 3.4f, 3.0f });
                    }
                }
            }
            // A watchtower at the corner of some regions.
            for (int rx = static_cast<int>(std::floor(cx0 / Region)); static_cast<float>(rx) * Region < cx1; ++rx)
            {
                for (int ry = static_cast<int>(std::floor(cy0 / Region)); static_cast<float>(ry) * Region < cy1; ++ry)
                {
                    const float x = static_cast<float>(rx) * Region + 12.0f, y = static_cast<float>(ry) * Region + 12.0f;
                    if (inChunk(x, y) && Unit(Hash(settings.m_seed, TagZone, rx, ry, 292)) < 0.4f)
                    {
                        layout.m_placed.push_back({ Point{ x, y, 0.0f }, 0.0f, 49 });
                        layout.m_blockers.push_back(Box{ x, y, 5.0f, 4.0f, 4.0f, 10.0f });
                    }
                }
            }
        }

        // Level 30, the wiki's "Shifted Beyond Reality": flat islands, a thin skin of grass over stone, hanging in an
        // endless daytime sky, bridges reaching between them; below, nothing (fall and you're somewhere else).
        // Islands on a 300 m grid, 50-110 m round; a 3 m bridge from each to its east and north neighbours.
        void BuildIslands(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_decals.clear();
            layout.m_clutter.clear();
            layout.m_placed.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            constexpr float Grid = 300.0f, Depth = 8.0f, BridgeHalf = 1.5f;
            auto island = [&](int ix, int iy, float& x, float& y, float& r)
            {
                const uint64_t g = Hash(settings.m_seed, TagZone, ix, iy, 30);
                x = static_cast<float>(ix) * Grid + (Unit(g) - 0.5f) * 80.0f;
                y = static_cast<float>(iy) * Grid + (Unit(Mix(g ^ 1)) - 0.5f) * 80.0f;
                r = 50.0f + Unit(Mix(g ^ 2)) * 60.0f;
                if (ix == 0 && iy == 0)
                {
                    x = 0.0f; y = 0.0f; r = 90.0f; // the one you arrive on
                }
            };
            auto onLand = [&](float px, float py)
            {
                const int ix = static_cast<int>(std::round(px / Grid)), iy = static_cast<int>(std::round(py / Grid));
                for (int ax = ix - 1; ax <= ix + 1; ++ax)
                {
                    for (int ay = iy - 1; ay <= iy + 1; ++ay)
                    {
                        float x, y, r;
                        island(ax, ay, x, y, r);
                        if (std::hypot(px - x, py - y) < r)
                        {
                            return 1;
                        }
                        // bridges east and north from (ax, ay)
                        for (int dir = 0; dir < 2; ++dir)
                        {
                            float x2, y2, r2;
                            island(ax + (dir == 0 ? 1 : 0), ay + (dir == 1 ? 1 : 0), x2, y2, r2);
                            const float vx = x2 - x, vy = y2 - y, len = std::hypot(vx, vy);
                            const float t = ((px - x) * vx + (py - y) * vy) / (len * len);
                            if (t > 0.0f && t < 1.0f)
                            {
                                const float qx = x + vx * t, qy = y + vy * t;
                                if (std::hypot(px - qx, py - qy) < BridgeHalf)
                                {
                                    return 2;
                                }
                            }
                        }
                    }
                }
                return 0;
            };
            // The ground where there is land or bridge, row by row (4 m rows, each run of land one box); nothing where
            // there is none.
            constexpr float Piece = 4.0f;
            bool any = false;
            for (float y = cy0; y < cy1; y += Piece)
            {
                int runKind = 0;
                float runStart = cx0;
                for (float x = cx0; x <= cx1; x += Piece)
                {
                    const int land = x < cx1 ? onLand(x + Piece * 0.5f, y + Piece * 0.5f) : 0;
                    if (land != runKind)
                    {
                        if (runKind)
                        {
                            const float deep = runKind == 1 ? Depth : 0.4f;
                            layout.m_floorParts.push_back(Box{ (runStart + x) * 0.5f, y + Piece * 0.5f, -deep * 0.5f, x - runStart, Piece, deep });
                            any = true;
                        }
                        runKind = land;
                        runStart = x;
                    }
                }
            }
            if (!any)
            {
                layout.m_floorParts.push_back(Box{ cx0, cy0, -900.0f, 0.01f, 0.01f, 0.01f }); // no floor at all here
            }
            // Fall off anywhere in this chunk and you land somewhere else.
            layout.m_exits.push_back(ChunkLayout::Exit{ Point{ (cx0 + cx1) * 0.5f, (cy0 + cy1) * 0.5f, 0.0f }, 0.0f, 3,
                (cx1 - cx0) * 0.5f, (cy1 - cy0) * 0.5f });
            // Grass on the islands.
            for (int px = static_cast<int>(std::floor(cx0 / 8.0f)); static_cast<float>(px) * 8.0f < cx1; ++px)
            {
                for (int py = static_cast<int>(std::floor(cy0 / 8.0f)); static_cast<float>(py) * 8.0f < cy1; ++py)
                {
                    const float x = (static_cast<float>(px) + 0.5f) * 8.0f, y = (static_cast<float>(py) + 0.5f) * 8.0f;
                    if (x < cx0 || x >= cx1 || y < cy0 || y >= cy1 || onLand(x, y) != 1)
                    {
                        continue;
                    }
                    const uint64_t h = Hash(settings.m_seed, TagProp, px, py, 30);
                    if (Unit(h) < 0.6f && onLand(x + 4.0f, y) == 1 && onLand(x - 4.0f, y) == 1 && onLand(x, y + 4.0f) == 1 && onLand(x, y - 4.0f) == 1)
                    {
                        layout.m_placed.push_back({ Point{ x, y, 0.0f }, static_cast<float>(Mix(h ^ 1) % 4ull) * 1.5707963f, 5 });
                    }
                }
            }
            layout.m_noclipSpots.clear();
            layout.m_pickups.erase(std::remove_if(layout.m_pickups.begin(), layout.m_pickups.end(),
                [&](const ChunkLayout::Pickup& p) { return onLand(p.m_at.m_x, p.m_at.m_y) == 0; }), layout.m_pickups.end());
        }

        // Level 32, the wiki's "Forest of the Skeleton Queen": an always-dark forest under a starless sky and a crescent
        // moon, pale skeletons hanging in the trees. Kinds: 10 field tree, 20 reaching tree, 5-7 grass, 50 skeleton.
        void BuildSkeletonForest(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_decals.clear();
            layout.m_clutter.clear();
            layout.m_placed.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            constexpr float Patch = 8.0f;
            for (int px = static_cast<int>(std::floor(cx0 / Patch)); static_cast<float>(px) * Patch < cx1; ++px)
            {
                for (int py = static_cast<int>(std::floor(cy0 / Patch)); static_cast<float>(py) * Patch < cy1; ++py)
                {
                    const float x = (static_cast<float>(px) + 0.5f) * Patch, y = (static_cast<float>(py) + 0.5f) * Patch;
                    if (x < cx0 || x >= cx1 || y < cy0 || y >= cy1)
                    {
                        continue;
                    }
                    const uint64_t h = Hash(settings.m_seed, TagProp, px, py, 32);
                    if (Unit(h) < 0.55f)
                    {
                        layout.m_placed.push_back({ Point{ x, y, 0.0f }, static_cast<float>(Mix(h ^ 1) % 4ull) * 1.5707963f, 7 });
                    }
                    for (int k = 0; k < 2; ++k)
                    {
                        const uint64_t g = Mix(h ^ (10 + k));
                        if (Unit(g) < 0.55f)
                        {
                            const float tx = x + (Unit(Mix(g ^ 1)) - 0.5f) * 6.0f, ty = y + (Unit(Mix(g ^ 2)) - 0.5f) * 6.0f;
                            const float yaw = Unit(Mix(g ^ 3)) * 6.2831853f;
                            layout.m_placed.push_back({ Point{ tx, ty, 0.0f }, yaw, Unit(Mix(g ^ 4)) < 0.5f ? 20 : 10 });
                            layout.m_blockers.push_back(Box{ tx, ty, 2.4f, 0.8f, 0.8f, 4.8f });
                            // A skeleton hanging from a bough, 2 m out from the trunk.
                            if (Unit(Mix(g ^ 5)) < 0.3f)
                            {
                                layout.m_placed.push_back({ Point{ tx + std::cos(yaw) * 2.0f, ty + std::sin(yaw) * 2.0f, 0.0f },
                                    Unit(Mix(g ^ 6)) * 6.28f, 50 });
                            }
                        }
                    }
                }
            }
        }

        // Level 34, the wiki's "Sewer System": low brick tunnels over dark water, no light of its own. A grid of
        // tunnels every 16 m both ways: a 1.6 m channel of water down the middle, a narrow ledge either side, pipes
        // along the walls; a little chamber where tunnels cross; now and then the water drops you a level.
        void BuildSewer(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_clutter.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            const float h = settings.m_ceilingHeight, t = 0.4f;
            constexpr float Grid = 16.0f, Half = 1.8f, Water = 0.8f;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            auto wall = [&](float xa, float ya, float xb, float yb)
            {
                const bool alongX = std::fabs(yb - ya) < 1.0e-3f;
                float a = alongX ? std::min(xa, xb) : std::min(ya, yb), b = alongX ? std::max(xa, xb) : std::max(ya, yb);
                const float fixed = alongX ? ya : xa;
                const float lo = alongX ? cx0 : cy0, hi = alongX ? cx1 : cy1, flo = alongX ? cy0 : cx0, fhi = alongX ? cy1 : cx1;
                if (fixed < flo || fixed >= fhi) { return; }
                a = std::max(a, lo);
                b = std::min(b, hi);
                const int pieces = static_cast<int>(std::ceil((b - a) / 2.0f - 1.0e-3f));
                for (int i = 0; i < pieces; ++i)
                {
                    const float p0 = a + (b - a) * static_cast<float>(i) / static_cast<float>(pieces);
                    const float p1 = a + (b - a) * static_cast<float>(i + 1) / static_cast<float>(pieces);
                    layout.m_walls.push_back(alongX ? Box{ (p0 + p1) * 0.5f, fixed, h * 0.5f, p1 - p0, t, h }
                                                    : Box{ fixed, (p0 + p1) * 0.5f, h * 0.5f, t, p1 - p0, h });
                }
            };
            auto put = [&](const char* name, float x, float y, float yaw)
            {
                const int k = ClutterKind(name);
                if (k >= 0 && inChunk(x, y)) { layout.m_clutter.push_back(ChunkLayout::Clutter{ Point{ x, y, 0.0f }, yaw, k }); }
            };
            for (int gx = static_cast<int>(std::floor(cx0 / Grid)) - 1; static_cast<float>(gx) * Grid < cx1 + Grid; ++gx)
            {
                for (int gy = static_cast<int>(std::floor(cy0 / Grid)) - 1; static_cast<float>(gy) * Grid < cy1 + Grid; ++gy)
                {
                    const float X = static_cast<float>(gx) * Grid, Y = static_cast<float>(gy) * Grid; // a crossing
                    const uint64_t g = Hash(settings.m_seed, TagZone, gx, gy, 34);
                    // Walls of the tunnel east (along X) and north (along Y) from this crossing, round the crossing's
                    // chamber (a little wider: 2.6 m half).
                    const float C = 2.6f;
                    wall(X + C, Y - Half, X + Grid - C, Y - Half);
                    wall(X + C, Y + Half, X + Grid - C, Y + Half);
                    wall(X - Half, Y + C, X - Half, Y + Grid - C);
                    wall(X + Half, Y + C, X + Half, Y + Grid - C);
                    // Now and then a tunnel is bricked up halfway along: dead ends, so it isn't one plain grid.
                    if (Unit(Mix(g ^ 5)) < 0.18f) { wall(X + Grid * 0.5f, Y - Half, X + Grid * 0.5f, Y + Half); }
                    if (Unit(Mix(g ^ 6)) < 0.18f) { wall(X - Half, Y + Grid * 0.5f, X + Half, Y + Grid * 0.5f); }
                    // the chamber's corners
                    for (int sx = -1; sx <= 1; sx += 2)
                    {
                        for (int sy = -1; sy <= 1; sy += 2)
                        {
                            wall(X + sx * Half, Y + sy * C, X + sx * C, Y + sy * C);
                            wall(X + sx * C, Y + sy * Half, X + sx * C, Y + sy * C);
                        }
                    }
                    // The water: a channel down each tunnel and a pool in the chamber.
                    if (inChunk(X + Grid * 0.5f, Y))
                    {
                        layout.m_pools.push_back(Box{ X + Grid * 0.5f, Y, -0.05f, Grid - 2.0f * C, Water * 2.0f, 0.1f });
                    }
                    if (inChunk(X, Y + Grid * 0.5f))
                    {
                        layout.m_pools.push_back(Box{ X, Y + Grid * 0.5f, -0.05f, Water * 2.0f, Grid - 2.0f * C, 0.1f });
                    }
                    if (inChunk(X, Y))
                    {
                        layout.m_pools.push_back(Box{ X, Y, -0.05f, 2.0f * C - 1.0f, 2.0f * C - 1.0f, 0.1f });
                        // Rarely a dim old lamp in a chamber; otherwise no light at all.
                        if (Unit(Mix(g ^ 1)) < 0.04f)
                        {
                            layout.m_lights.push_back(Light{ Point{ X + 1.5f, Y + 1.5f, h }, Unit(Mix(g ^ 2)) < 0.5f ? LightState::Flickering : LightState::Working });
                        }
                        // The water drops you a level, here and there.
                        if (Unit(Mix(g ^ 3)) < 0.06f)
                        {
                            layout.m_exits.push_back(ChunkLayout::Exit{ Point{ X, Y, 0.0f }, 0.0f, 2, 1.2f, 1.2f });
                        }
                    }
                    // Pipes along the tunnel walls, near the roof.
                    if (Y - Half + 0.3f >= cy0 && Y - Half + 0.3f < cy1)
                    {
                        const float a = std::max(X + C, cx0), b = std::min(X + Grid - C, cx1);
                        if (b - a > 0.2f) { layout.m_pillars.push_back(Box{ (a + b) * 0.5f, Y - Half + 0.3f, h - 0.35f, b - a, 0.2f, 0.2f }); }
                    }
                    if (X + Half - 0.3f >= cx0 && X + Half - 0.3f < cx1)
                    {
                        const float a = std::max(Y + C, cy0), b = std::min(Y + Grid - C, cy1);
                        if (b - a > 0.2f) { layout.m_pillars.push_back(Box{ X + Half - 0.3f, (a + b) * 0.5f, h - 0.4f, 0.16f, b - a, 0.16f }); }
                    }
                    // Junk on the ledges.
                    for (int k = 0; k < 2; ++k)
                    {
                        const uint64_t c = Mix(g ^ (20 + k));
                        if (Unit(c) < 0.35f)
                        {
                            static const char* const junk[4] = { "RagPile", "TinCans", "Bucket", "TrashBags" };
                            const float a = C + Unit(Mix(c ^ 1)) * (Grid - 2.0f * C);
                            const float side = Unit(Mix(c ^ 2)) < 0.5f ? -1.3f : 1.3f;
                            put(junk[Mix(c ^ 3) % 4ull], k ? X + side : X + a, k ? Y + a : Y + side, Unit(Mix(c ^ 4)) * 6.28f);
                        }
                    }
                }
            }
        }

        // Level 35, the wiki's "An Empty Car Park": not endless. A six-floor concrete car park 96 by 64 m round the
        // origin: floors 3 m apart, a ramp up from each floor to the next (alternate sides), columns, parking rows with
        // the odd ambulance, hearse and school bus among the cars, warm lights under each slab, low walls at the edges
        // and nothing beyond them but the dark. The way out is a door on the ground floor's south wall.
        void BuildEmptyCarPark(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_clutter.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            layout.m_placed.clear();
            layout.m_walkables.clear();
            layout.m_blockers.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            constexpr float HX = 48.0f, HY = 32.0f, S = 3.0f, Slab = 0.3f, Parapet = 1.1f;
            constexpr int Floors = 6;
            const float P = 1.5707963f, Pi = 3.1415927f;
            const float fx0 = std::max(cx0, -HX), fx1 = std::min(cx1, HX), fy0 = std::max(cy0, -HY), fy1 = std::min(cy1, HY);
            if (fx1 <= fx0 || fy1 <= fy0)
            {
                layout.m_hasSlabs = false; // the abyss
                layout.m_noclipSpots.clear();
                return;
            }
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            // A floor-like box clipped to this chunk (the parts of the car park in it).
            auto slab = [&](float x0, float y0, float x1, float y1, float zTop, float thick)
            {
                x0 = std::max(x0, fx0); x1 = std::min(x1, fx1); y0 = std::max(y0, fy0); y1 = std::min(y1, fy1);
                if (x1 - x0 > 0.01f && y1 - y0 > 0.01f)
                {
                    const Box b{ (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, zTop - thick * 0.5f, x1 - x0, y1 - y0, thick };
                    layout.m_floorParts.push_back(b);
                    if (zTop > 0.05f)
                    {
                        layout.m_walkables.push_back(b); // the drawn floor has no collider (the ground's is at 0): stand on it
                    }
                }
            };
            auto wall = [&](float xa, float ya, float xb, float yb, float z0, float z1)
            {
                const bool alongX = std::fabs(yb - ya) < 1.0e-3f;
                float a = alongX ? std::min(xa, xb) : std::min(ya, yb), b = alongX ? std::max(xa, xb) : std::max(ya, yb);
                const float fixed = alongX ? ya : xa;
                const float lo = alongX ? cx0 : cy0, hi = alongX ? cx1 : cy1, flo = alongX ? cy0 : cx0, fhi = alongX ? cy1 : cx1;
                if (fixed < flo || fixed >= fhi) { return; }
                a = std::max(a, lo);
                b = std::min(b, hi);
                const int pieces = static_cast<int>(std::ceil((b - a) / 2.0f - 1.0e-3f));
                for (int i = 0; i < pieces; ++i)
                {
                    const float p0 = a + (b - a) * static_cast<float>(i) / static_cast<float>(pieces);
                    const float p1 = a + (b - a) * static_cast<float>(i + 1) / static_cast<float>(pieces);
                    layout.m_walls.push_back(alongX ? Box{ (p0 + p1) * 0.5f, fixed, (z0 + z1) * 0.5f, p1 - p0, 0.3f, z1 - z0 }
                                                    : Box{ fixed, (p0 + p1) * 0.5f, (z0 + z1) * 0.5f, 0.3f, p1 - p0, z1 - z0 });
                }
            };
            auto put = [&](const char* name, float x, float y, float z, float yaw)
            {
                const int k = ClutterKind(name);
                if (k >= 0 && inChunk(x, y)) { layout.m_clutter.push_back(ChunkLayout::Clutter{ Point{ x, y, z }, yaw, k }); }
            };
            auto rampX = [](int k) { return (k % 2 == 0) ? 42.0f : -42.0f; }; // the ramp from floor k up to k + 1
            constexpr float RampHalfW = 2.0f, RampY0 = -12.0f, RampY1 = 12.0f;
            // The noclip spots stay on the ground floor, but not in the ramps' way, nor out over the edge.
            layout.m_noclipSpots.erase(std::remove_if(layout.m_noclipSpots.begin(), layout.m_noclipSpots.end(), [&](const Point& p)
            {
                return std::fabs(p.m_x) > 38.0f || std::fabs(p.m_y) > HY - 1.0f;
            }), layout.m_noclipSpots.end());
            // The roof over the top floor (the level's own ceiling slab, cut to the car park).
            layout.m_ceiling = Box{ (fx0 + fx1) * 0.5f, (fy0 + fy1) * 0.5f, Floors * S - Slab + 0.05f, fx1 - fx0, fy1 - fy0, 0.1f };
            for (int k = 0; k < Floors; ++k)
            {
                const float z = static_cast<float>(k) * S;
                // The floor: whole on the ground, with the hole over the ramp from below on the others.
                if (k == 0)
                {
                    slab(-HX, -HY, HX, HY, 0.0f, 0.1f);
                }
                else
                {
                    const float hx = rampX(k - 1);
                    const float h0 = hx - RampHalfW, h1 = hx + RampHalfW;
                    slab(-HX, -HY, h0, HY, z, Slab);
                    slab(h1, -HY, HX, HY, z, Slab);
                    slab(h0, -HY, h1, RampY0, z, Slab);
                    slab(h0, RampY1, h1, HY, z, Slab);
                    wall(h0, RampY0, h1, RampY0, z, z + Parapet); // the drop at the ramp's foot
                }
                // The ramp up: 24 steps of 1 m by 0.125 m, its side walls up to the next floor's parapet.
                if (k + 1 < Floors)
                {
                    const float rx = rampX(k);
                    for (int i = 0; i < 24; ++i)
                    {
                        const float y0 = RampY0 + static_cast<float>(i);
                        slab(rx - RampHalfW, y0, rx + RampHalfW, y0 + 1.0f, z + 0.125f * static_cast<float>(i + 1), 0.125f * static_cast<float>(i + 1));
                    }
                    if (inChunk(rx, 0.0f)) // one lamp over the ramp, under the slab above the next floor
                    {
                        layout.m_lights.push_back(Light{ Point{ rx, 0.0f, z + 2.0f * S - Slab }, LightState::Working });
                    }
                    wall(rx - RampHalfW, RampY0, rx - RampHalfW, RampY1, z, z + S + Parapet);
                    wall(rx + RampHalfW, RampY0, rx + RampHalfW, RampY1, z, z + S + Parapet);
                }
                // Low walls at the edges; on the ground floor a full wall round the way out.
                constexpr float E = 0.15f; // just inside the edge, so the east and north walls fall in the car park's chunks
                wall(-HX, -HY + E, HX, -HY + E, z, z + Parapet);
                wall(-HX, HY - E, HX, HY - E, z, z + Parapet);
                wall(-HX + E, -HY, -HX + E, HY, z, z + Parapet);
                wall(HX - E, -HY, HX - E, HY, z, z + Parapet);
                if (k == 0)
                {
                    wall(-3.0f, -HY + 0.15f, 3.0f, -HY + 0.15f, Parapet, S - Slab);
                    if (inChunk(0.0f, -HY + 0.2f))
                    {
                        layout.m_exits.push_back(ChunkLayout::Exit{ Point{ 0.0f, -HY + 0.15f, 0.0f }, 0.0f, 0, 0.0f, 0.0f });
                    }
                }
                // Columns: at the bay rows' edges, every three bays.
                for (float cyc : { -24.5f, -10.5f, 10.5f, 24.5f })
                {
                    for (int j = 0; j <= 30; j += 3)
                    {
                        const float x = -39.0f + 2.6f * static_cast<float>(j);
                        if (inChunk(x, cyc))
                        {
                            layout.m_pillars.push_back(Box{ x, cyc, z + (S - Slab) * 0.5f, 0.6f, 0.6f, S - Slab });
                        }
                    }
                }
                // Lights under the slab along the aisles: warm, some flickering, some dead.
                for (float ly : { -20.0f, 0.0f, 20.0f })
                {
                    for (float lx = -36.0f; lx <= 36.0f; lx += 8.0f)
                    {
                        if (!inChunk(lx, ly)) { continue; }
                        const float r = Unit(Hash(settings.m_seed, TagLight, static_cast<int>(lx), static_cast<int>(ly), 35 + k));
                        if (r < 0.2f) { continue; }
                        layout.m_lights.push_back(Light{ Point{ lx, ly, z + S - Slab }, r < 0.3f ? LightState::Flickering : LightState::Working });
                    }
                }
                // The parking rows: cars, and now and then an ambulance or a hearse.
                static const char* const cars[7] = { "CarGrey", "CarGrey", "CarBlue", "CarRed", "WhiteVan", "PickupTruck", "TaxiCab" };
                for (const auto& [ry, yaw] : { std::pair{ -27.0f, 0.0f }, std::pair{ -13.0f, Pi }, std::pair{ 13.0f, 0.0f }, std::pair{ 27.0f, Pi } })
                {
                    for (int j = 0; j < 30; ++j)
                    {
                        const float x = -39.0f + 2.6f * (static_cast<float>(j) + 0.5f);
                        if (!inChunk(x, ry)) { continue; }
                        const uint64_t h = Hash(settings.m_seed, TagProp, j, static_cast<int>(ry), 350 + k);
                        const float r = Unit(h);
                        if (r < 0.04f)
                        {
                            layout.m_placed.push_back({ Point{ x, ry, z }, yaw + Pi, 51 }); // ambulance
                        }
                        else if (r < 0.07f)
                        {
                            layout.m_placed.push_back({ Point{ x, ry, z }, yaw + Pi, 52 }); // hearse: never touch it
                        }
                        else if (r < 0.42f)
                        {
                            put(Unit(Mix(h ^ 4)) < 0.05f ? "WreckedCar" : cars[Mix(h ^ 5) % 7ull], x, ry, z, yaw + (Unit(Mix(h ^ 6)) - 0.5f) * 0.1f);
                        }
                        if (r >= 0.04f && r < 0.07f)
                        {
                            layout.m_blockers.push_back(Box{ x, ry, z + 0.8f, 2.0f, 5.8f, 1.6f });
                        }
                        else if (r < 0.04f)
                        {
                            layout.m_blockers.push_back(Box{ x, ry, z + 1.4f, 2.2f, 6.0f, 2.8f });
                        }
                    }
                }
                // School buses along the middle aisle, side on.
                for (float bx : { -24.0f, 0.0f, 24.0f })
                {
                    const float by = k % 2 ? 6.0f : -6.0f;
                    if (inChunk(bx, by) && Unit(Hash(settings.m_seed, TagProp, static_cast<int>(bx), 7, 360 + k)) < 0.35f)
                    {
                        layout.m_placed.push_back({ Point{ bx, by, z }, (k % 2 ? -P : P), 53 });
                        layout.m_blockers.push_back(Box{ bx, by, z + 1.5f, 11.0f, 2.5f, 3.0f });
                    }
                }
                // Cones, a meter or a ticket machine here and there.
                for (int i = 0; i < 6; ++i)
                {
                    const uint64_t c = Hash(settings.m_seed, TagZone, i, k, 351);
                    const float x = -40.0f + Unit(Mix(c ^ 1)) * 80.0f, y = (Unit(Mix(c ^ 2)) < 0.5f ? -20.0f : 20.0f) + (Unit(Mix(c ^ 3)) - 0.5f) * 6.0f;
                    put(i < 4 ? "TrafficCone" : (i == 4 ? "ParkingMeter" : "TicketMachine"), x, y, z, Unit(Mix(c ^ 4)) * 6.28f);
                }
            }
        }

        // Level 36, the wiki's "Timeless Airport": an endless, empty airport. Carpeted concourses 16 m wide run east-west
        // every 48 m with travelators down the middle; gate lounges open off both sides (rows of seats, a gate desk, a
        // purple sign hanging at the way in); every 96 m a check-in hall runs north to the next concourse, its desks
        // down both sides and baggage belts between, departure boards glowing at its ends.
        void BuildAirport(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_clutter.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            layout.m_placed.clear();
            layout.m_walkables.clear();
            layout.m_blockers.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            const float h = settings.m_ceilingHeight, P = 1.5707963f, Pi = 3.1415927f;
            constexpr float PX = 96.0f, PY = 48.0f, CH = 8.0f, LD = 12.0f, HH = 12.0f; // periods, concourse half, lounge depth, hall half
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            auto wall = [&](float xa, float ya, float xb, float yb)
            {
                const bool alongX = std::fabs(yb - ya) < 1.0e-3f;
                float a = alongX ? std::min(xa, xb) : std::min(ya, yb), b = alongX ? std::max(xa, xb) : std::max(ya, yb);
                const float fixed = alongX ? ya : xa;
                const float lo = alongX ? cx0 : cy0, hi = alongX ? cx1 : cy1, flo = alongX ? cy0 : cx0, fhi = alongX ? cy1 : cx1;
                if (fixed < flo || fixed >= fhi) { return; }
                a = std::max(a, lo);
                b = std::min(b, hi);
                const int pieces = static_cast<int>(std::ceil((b - a) / 2.0f - 1.0e-3f));
                for (int i = 0; i < pieces; ++i)
                {
                    const float p0 = a + (b - a) * static_cast<float>(i) / static_cast<float>(pieces);
                    const float p1 = a + (b - a) * static_cast<float>(i + 1) / static_cast<float>(pieces);
                    layout.m_walls.push_back(alongX ? Box{ (p0 + p1) * 0.5f, fixed, h * 0.5f, p1 - p0, 0.3f, h }
                                                    : Box{ fixed, (p0 + p1) * 0.5f, h * 0.5f, 0.3f, p1 - p0, h });
                }
            };
            auto put = [&](const char* name, float x, float y, float yaw)
            {
                const int k = ClutterKind(name);
                if (k >= 0 && inChunk(x, y)) { layout.m_clutter.push_back(ChunkLayout::Clutter{ Point{ x, y, 0.0f }, yaw, k }); }
            };
            auto place = [&](int kind, float x, float y, float yaw, const Box& solid)
            {
                if (!inChunk(x, y)) { return; }
                layout.m_placed.push_back({ Point{ x, y, 0.0f }, yaw, kind });
                if (solid.m_sx > 0.0f) { layout.m_blockers.push_back(solid); }
            };
            auto light = [&](float x, float y, uint64_t hsh)
            {
                if (!inChunk(x, y)) { return; }
                const float r = Unit(hsh);
                if (r < 0.06f) { return; }
                layout.m_lights.push_back(Light{ Point{ x, y, h }, r < 0.16f ? LightState::Flickering : LightState::Working });
            };
            enum { CheckIn = 54, Belt = 55, Sign = 56, Board = 57, Walkway = 58 };
            static const float lounges[3] = { 24.0f, 48.0f, 72.0f };
            for (int gx = static_cast<int>(std::floor(cx0 / PX)) - 1; static_cast<float>(gx) * PX < cx1 + PX; ++gx)
            {
                for (int gy = static_cast<int>(std::floor(cy0 / PY)) - 1; static_cast<float>(gy) * PY < cy1 + PY; ++gy)
                {
                    const float X0 = static_cast<float>(gx) * PX, Y0 = static_cast<float>(gy) * PY;
                    const uint64_t g = Hash(settings.m_seed, TagZone, gx, gy, 36);
                    // The concourse's walls, open into the lounges and the halls.
                    for (float side : { -1.0f, 1.0f })
                    {
                        const float wy = Y0 + side * CH;
                        wall(X0 + HH, wy, X0 + 18.0f, wy);
                        wall(X0 + 30.0f, wy, X0 + 42.0f, wy);
                        wall(X0 + 54.0f, wy, X0 + 66.0f, wy);
                        wall(X0 + 78.0f, wy, X0 + PX - HH, wy);
                        for (int l = 0; l < 3; ++l)
                        {
                            const float c = X0 + lounges[l], by = Y0 + side * (CH + LD);
                            const uint64_t lh = Mix(g ^ (100 + l * 2 + (side > 0 ? 1 : 0)));
                            wall(c - 8.0f, wy, c - 8.0f, by);
                            wall(c + 8.0f, wy, c + 8.0f, by);
                            wall(c - 8.0f, by, c + 8.0f, by);
                            // The lounge: rows of seats facing the concourse, the gate desk, the sign over the way in.
                            const float face = side > 0 ? Pi : 0.0f; // toward the concourse
                            for (int row = 0; row < 4; ++row)
                            {
                                const float sy = Y0 + side * (CH + 3.5f + 2.2f * static_cast<float>(row));
                                for (float sx : { -5.0f, -1.5f, 2.0f })
                                {
                                    if (Unit(Mix(lh ^ (row * 7 + static_cast<int>(sx + 9.0f)))) < 0.85f) { put("WaitingChairs", c + sx, sy, face); }
                                }
                            }
                            put("ReceptionDesk", c + 5.5f, Y0 + side * (CH + 2.0f), face);
                            put("FlatMonitor", c + 5.5f, Y0 + side * (CH + 2.6f), face);
                            if (Unit(Mix(lh ^ 3)) < 0.5f) { put(Unit(Mix(lh ^ 4)) < 0.5f ? "Suitcase" : "LuggagePile", c + (Unit(Mix(lh ^ 5)) - 0.5f) * 10.0f, Y0 + side * (CH + 10.5f), Unit(Mix(lh ^ 6)) * 6.28f); }
                            if (Unit(Mix(lh ^ 7)) < 0.6f) { put("PublicBin", c - 7.3f, Y0 + side * (CH + 1.0f), face); }
                            place(Sign, c, Y0 + side * (CH - 0.6f), side > 0 ? 0.0f : Pi, Box{});
                            light(c - 4.0f, Y0 + side * (CH + 4.0f), Mix(lh ^ 8));
                            light(c + 4.0f, Y0 + side * (CH + 8.0f), Mix(lh ^ 9));
                            // Now and then an EXIT door in the lounge's back wall.
                            if (Unit(Mix(lh ^ 10)) < 0.07f && inChunk(c, by - side * 0.15f))
                            {
                                layout.m_exits.push_back(ChunkLayout::Exit{ Point{ c, by - side * 0.15f, 0.0f }, side > 0 ? 0.0f : Pi, 0, 0.0f, 0.0f });
                            }
                        }
                    }
                    // The concourse: lights down both sides, travelators down the middle, bins, plants, kiosks.
                    for (float lx = X0 + 4.0f; lx < X0 + PX; lx += 8.0f)
                    {
                        light(lx, Y0 - 4.0f, Hash(settings.m_seed, TagLight, static_cast<int>(lx), gy * 2, 36));
                        light(lx, Y0 + 4.0f, Hash(settings.m_seed, TagLight, static_cast<int>(lx), gy * 2 + 1, 36));
                    }
                    for (float tx : { 30.0f, 66.0f })
                    {
                        const float cx = X0 + tx;
                        if (!inChunk(cx, Y0)) { continue; }
                        place(Walkway, cx, Y0, P, Box{ cx, Y0 + 0.86f, 0.5f, 20.0f, 0.14f, 1.0f });
                        layout.m_blockers.push_back(Box{ cx, Y0 - 0.86f, 0.5f, 20.0f, 0.14f, 1.0f });
                        layout.m_walkables.push_back(Box{ cx, Y0, 0.075f, 20.0f, 1.6f, 0.15f });
                    }
                    for (int k = 0; k < 6; ++k)
                    {
                        const uint64_t c = Mix(g ^ (200 + k));
                        if (Unit(c) > 0.55f) { continue; }
                        static const char* const things[6] = { "PublicBin", "PottedFern", "InfoKiosk", "WetFloorSign", "Suitcase", "OfficePlant" };
                        const float x = X0 + 14.0f + Unit(Mix(c ^ 1)) * 68.0f, y = Y0 + (Unit(Mix(c ^ 2)) < 0.5f ? -5.5f : 5.5f);
                        put(things[Mix(c ^ 3) % 6ull], x, y, Unit(Mix(c ^ 4)) * 6.28f);
                    }
                    // The check-in hall north to the next concourse.
                    const float H0 = Y0 + CH, H1 = Y0 + PY - CH;
                    wall(X0 - HH, H0, X0 - HH, H1);
                    wall(X0 + HH, H0, X0 + HH, H1);
                    for (float ry : { H0 + 6.0f, H0 + 16.0f, H0 + 26.0f })
                    {
                        place(CheckIn, X0 - 9.5f, ry, -P, Box{ X0 - 10.3f, ry, 0.6f, 2.4f, 7.0f, 1.2f });
                        place(CheckIn, X0 + 9.5f, ry, P, Box{ X0 + 10.3f, ry, 0.6f, 2.4f, 7.0f, 1.2f });
                        for (float s : { -1.0f, 1.0f })
                        {
                            put("Stanchions", X0 + s * 6.5f, ry - 2.0f, P);
                            put("Stanchions", X0 + s * 6.5f, ry + 2.0f, P);
                        }
                    }
                    for (float by : { H0 + 11.0f, H0 + 21.0f })
                    {
                        place(Belt, X0, by, 0.0f, Box{ X0, by, 0.4f, 10.0f, 4.0f, 0.8f });
                    }
                    place(Board, X0 - 3.0f, H0 + 2.0f, 0.0f, Box{ X0 - 3.0f, H0 + 2.0f, 1.5f, 3.2f, 0.4f, 3.0f });
                    place(Board, X0 + 3.0f, H1 - 2.0f, Pi, Box{ X0 + 3.0f, H1 - 2.0f, 1.5f, 3.2f, 0.4f, 3.0f });
                    for (float lx = X0 - 8.0f; lx <= X0 + 8.0f; lx += 8.0f)
                    {
                        for (float ly = H0 + 4.0f; ly < H1; ly += 8.0f)
                        {
                            light(lx, ly, Hash(settings.m_seed, TagLight, static_cast<int>(lx), static_cast<int>(ly), 37));
                        }
                    }
                    if (Unit(Mix(g ^ 300)) < 0.5f) { put("LuggagePile", X0 + (Unit(Mix(g ^ 301)) - 0.5f) * 8.0f, H0 + 16.0f, Unit(Mix(g ^ 302)) * 6.28f); }
                    if (Unit(Mix(g ^ 303)) < 0.6f) { put("ShoppingCart", X0 + (Unit(Mix(g ^ 304)) - 0.5f) * 8.0f, H0 + 26.0f, Unit(Mix(g ^ 305)) * 6.28f); }
                }
            }
        }

        // Level 48, the wiki's "The Sunset Beach": an endless beach (east-west) at a permanent sunset. To the south a
        // warm sea (wading-deep, then deep). On the sand luxury houses and hotels in a row, loungers and umbrellas,
        // palms. 200 m inland a dense tropical forest begins, dirt trenches running north through it, now and then a
        // farmhouse whose front door leads to Level 10. Kinds: 115 villa, 116 hotel, 117 farmhouse, 118 loungers;
        // 59 palm, 60 fallen palm, 61 sailboat, 24 jungle tree, 25 jungle bush, 23 ferns.
        void BuildSunsetBeach(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_decals.clear();
            layout.m_clutter.clear();
            layout.m_placed.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            layout.m_pools.clear();
            layout.m_water.clear();
            layout.m_walkables.clear();
            layout.m_roads.clear();
            layout.m_sidewalks.clear();
            layout.m_blockers.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            const float Pi = 3.1415927f;
            constexpr float Surface = -0.06f, Patch = 4.0f, Forest = 200.0f;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            auto clip = [&](float& x0, float& y0, float& x1, float& y1)
            {
                x0 = std::max(x0, cx0); x1 = std::min(x1, cx1); y0 = std::max(y0, cy0); y1 = std::min(y1, cy1);
                return x1 - x0 > 0.01f && y1 - y0 > 0.01f;
            };
            auto floorRect = [&](float x0, float y0, float x1, float y1, float zTop)
            {
                if (!clip(x0, y0, x1, y1)) { return; }
                const Box b{ (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, zTop - 0.15f, x1 - x0, y1 - y0, 0.3f };
                layout.m_floorParts.push_back(b);
                layout.m_walkables.push_back(b);
            };
            auto place = [&](int kind, float x, float y, float yaw) { if (inChunk(x, y)) { layout.m_placed.push_back({ Point{ x, y, 0.0f }, yaw, kind }); } };
            auto block = [&](float x, float y, float sx, float sy, float sz) { if (inChunk(x, y)) { layout.m_blockers.push_back(Box{ x, y, sz * 0.5f, sx, sy, sz }); } };
            auto shore = [](float x) { return -40.0f + 4.0f * std::sin(x / 37.0f) + 2.0f * std::sin(x / 11.0f); };
            // The sea and the sand, patch by patch (only where the sea is near).
            if (cy0 < 0.0f)
            {
                for (int px = static_cast<int>(std::floor(cx0 / Patch)); static_cast<float>(px) * Patch < cx1; ++px)
                {
                    for (int py = static_cast<int>(std::floor(cy0 / Patch)); static_cast<float>(py) * Patch < cy1; ++py)
                    {
                        const float x0 = static_cast<float>(px) * Patch, y0 = static_cast<float>(py) * Patch;
                        const float x = x0 + Patch * 0.5f, y = y0 + Patch * 0.5f, out = shore(x) - y; // > 0 in the sea
                        if (out <= 0.0f) { floorRect(x0, y0, x0 + Patch, y0 + Patch, 0.0f); continue; }
                        const float depth = out < 25.0f ? 0.25f + out * 0.04f : 8.0f;
                        floorRect(x0, y0, x0 + Patch, y0 + Patch, -depth);
                        float wx0 = x0, wy0 = y0, wx1 = x0 + Patch, wy1 = y0 + Patch;
                        if (clip(wx0, wy0, wx1, wy1))
                        {
                            const float mx = (wx0 + wx1) * 0.5f, my = (wy0 + wy1) * 0.5f, sx = wx1 - wx0, sy = wy1 - wy0;
                            layout.m_water.push_back(Box{ mx, my, (-depth + Surface) * 0.5f, sx, sy, Surface + depth });
                            layout.m_pools.push_back(Box{ mx, my, -0.05f, sx, sy, 0.01f });
                        }
                        if (out > 60.0f && Unit(Hash(settings.m_seed, TagProp, px, py, 480)) < 0.0012f) { place(61, x, y, Unit(Hash(settings.m_seed, TagProp, px, py, 481)) * 6.28f); }
                    }
                }
            }
            else
            {
                floorRect(cx0, cy0, cx1, cy1, 0.0f); // inland: one floor (the ground collider sits lower for the sea)
            }
            // The beachfront: a house every 30 m, a hotel now and then (it takes the slots either side).
            for (int k = static_cast<int>(std::floor(cx0 / 30.0f)) - 1; static_cast<float>(k) * 30.0f < cx1 + 30.0f; ++k)
            {
                const auto isHotel = [&](int i) { return Unit(Hash(settings.m_seed, TagZone, i, 0, 482)) < 0.16f; };
                const float x = static_cast<float>(k) * 30.0f + 15.0f;
                if (isHotel(k) && !isHotel(k - 1))
                {
                    place(116, x, 28.0f, 0.0f);
                    block(x, 28.0f, 44.0f, 16.0f, 30.0f);
                }
                else if (!(isHotel(k - 1) && !isHotel(k - 2)) && !(isHotel(k + 1) && !isHotel(k)) && Unit(Hash(settings.m_seed, TagZone, k, 1, 482)) < 0.8f)
                {
                    place(115, x, 18.0f, 0.0f);
                    block(x - 2.75f, 20.0f, 9.5f, 7.0f, 4.0f);
                    block(x + 1.25f, 21.0f, 10.5f, 6.0f, 7.0f);
                    if (inChunk(x, 18.0f)) { layout.m_walkables.push_back(Box{ x, 18.0f - 4.0f, 0.3f, 16.0f, 4.0f, 0.6f }); } // the deck
                }
                // loungers and umbrellas down on the sand
                for (int j = 0; j < 3; ++j)
                {
                    const uint64_t h = Hash(settings.m_seed, TagProp, k, j, 483);
                    if (Unit(h) < 0.55f) { place(118, x - 10.0f + 10.0f * static_cast<float>(j), -18.0f - 8.0f * Unit(Mix(h ^ 1)), 0.0f); }
                }
            }
            // Palms on the sand and inland; then the forest.
            constexpr float G = 8.0f;
            for (int gx = static_cast<int>(std::floor(cx0 / G)); static_cast<float>(gx) * G < cx1; ++gx)
            {
                for (int gy = static_cast<int>(std::floor(cy0 / G)); static_cast<float>(gy) * G < cy1; ++gy)
                {
                    const uint64_t g = Hash(settings.m_seed, TagProp, gx, gy, 484);
                    const float x = (static_cast<float>(gx) + 0.15f + 0.7f * Unit(Mix(g ^ 1))) * G, y = (static_cast<float>(gy) + 0.15f + 0.7f * Unit(Mix(g ^ 2))) * G;
                    if (!inChunk(x, y) || y < shore(x) + 3.0f) { continue; }
                    const bool trench = y > Forest - 10.0f && std::fabs(std::fmod(std::fabs(x) + 80.0f, 160.0f) - 80.0f) < 4.0f;
                    if (trench) { continue; }
                    const float roll = Unit(g), yaw = Unit(Mix(g ^ 3)) * 6.28f;
                    if (y < 8.0f || (y > 40.0f && y < Forest))
                    {
                        // the beach and the strip inland: palms, sparser toward the sea
                        const float odds = y < 8.0f ? 0.06f : 0.16f + 0.5f * (y - 40.0f) / (Forest - 40.0f);
                        if (roll < odds) { place(59, x, y, yaw); block(x, y, 0.5f, 0.5f, 4.0f); }
                        else if (roll < odds + 0.01f) { place(60, x, y, yaw); }
                        else if (y > 60.0f && roll < odds + 0.08f) { place(25, x, y, yaw); }
                    }
                    else if (y >= Forest)
                    {
                        // the tropical forest: tall trees, bushes, ferns, palms among them
                        if (roll < 0.42f) { place(24, x, y, yaw); block(x, y, 1.2f, 1.2f, 6.0f); }
                        else if (roll < 0.55f) { place(59, x, y, yaw); block(x, y, 0.5f, 0.5f, 4.0f); }
                        else if (roll < 0.75f) { place(25, x, y, yaw); }
                        else if (roll < 0.92f) { place(23, x, y, yaw); }
                    }
                }
            }
            // The dirt trenches, running north through the forest every 160 m.
            if (cy1 > Forest - 10.0f)
            {
                for (int k = static_cast<int>(std::floor(cx0 / 160.0f)) - 1; static_cast<float>(k) * 160.0f < cx1 + 160.0f; ++k)
                {
                    float x0 = static_cast<float>(k) * 160.0f + 80.0f - 1.8f, x1 = x0 + 3.6f, y0 = std::max(cy0, Forest - 10.0f), y1 = cy1;
                    if (clip(x0, y0, x1, y1)) { layout.m_roads.push_back(Box{ (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, 0.012f, x1 - x0, y1 - y0, 0.02f }); }
                }
            }
            // Farmhouses in the forest now and then, their front doors out to Level 10.
            for (int fx = static_cast<int>(std::floor(cx0 / 96.0f)); static_cast<float>(fx) * 96.0f < cx1; ++fx)
            {
                for (int fy = static_cast<int>(std::floor(cy0 / 96.0f)); static_cast<float>(fy) * 96.0f < cy1; ++fy)
                {
                    const uint64_t h = Hash(settings.m_seed, TagZone, fx, fy, 485);
                    const float x = (static_cast<float>(fx) + 0.3f + 0.4f * Unit(Mix(h ^ 1))) * 96.0f, y = (static_cast<float>(fy) + 0.3f + 0.4f * Unit(Mix(h ^ 2))) * 96.0f;
                    if (Unit(h) > 0.14f || y < Forest + 20.0f || !inChunk(x, y)) { continue; }
                    // clear the trees round it
                    layout.m_placed.erase(std::remove_if(layout.m_placed.begin(), layout.m_placed.end(), [&](const ChunkLayout::Placed& p)
                        { return std::fabs(p.m_at.m_x - x) < 10.0f && std::fabs(p.m_at.m_y - y) < 10.0f; }), layout.m_placed.end());
                    layout.m_blockers.erase(std::remove_if(layout.m_blockers.begin(), layout.m_blockers.end(), [&](const Box& b)
                        { return std::fabs(b.m_cx - x) < 10.0f && std::fabs(b.m_cy - y) < 10.0f; }), layout.m_blockers.end());
                    place(117, x, y, 0.0f);
                    layout.m_blockers.push_back(Box{ x, y, 2.0f, 10.0f, 8.0f, 4.0f });
                    layout.m_walkables.push_back(Box{ x, y - 5.2f, 0.2f, 10.0f, 2.4f, 0.4f });
                    layout.m_exits.push_back(ChunkLayout::Exit{ Point{ x, y - 4.15f, 0.4f }, 0.0f, 0, 0.0f, 0.0f });
                }
            }
            (void)Pi;
        }

        // Level 50, the wiki's "The moribund Highway": a perfectly straight highway with no end in either direction, through a
        // desert pale under the afternoon sun. Four lanes run north-south along x = 0 (black asphalt, faded paint, gravel
        // shoulders, guardrails); cars stand mid-movement, caught between the lanes, their insides full of the ordinary riches
        // of interrupted life (supplies to find). Now and then one "unlocks": a door beside it out to Level 51. Overhead
        // signs whose words have faded away, mile markers; scrub, rocks and dunes out in the sand.
        // Kinds: 124 lane marks, 125 guardrail, 126 overhead sign, 127 mile marker, 128 scrub; 78 dead bush, 40 rocks,
        // 103 dune, 51 ambulance, 52 hearse, 53 school bus.
        void BuildHighway(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_decals.clear();
            layout.m_clutter.clear();
            layout.m_placed.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            layout.m_pools.clear();
            layout.m_water.clear();
            layout.m_walkables.clear();
            layout.m_roads.clear();
            layout.m_sidewalks.clear();
            layout.m_blockers.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            const float Pi = 3.1415927f;
            constexpr float Edge = 7.4f, Shoulder = 10.0f;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            auto clip = [&](float& x0, float& y0, float& x1, float& y1)
            {
                x0 = std::max(x0, cx0); x1 = std::min(x1, cx1); y0 = std::max(y0, cy0); y1 = std::min(y1, cy1);
                return x1 - x0 > 0.01f && y1 - y0 > 0.01f;
            };
            auto place = [&](int kind, float x, float y, float yaw) { if (inChunk(x, y)) { layout.m_placed.push_back({ Point{ x, y, 0.0f }, yaw, kind }); } };
            auto block = [&](float x, float y, float sx, float sy, float sz) { if (inChunk(x, y)) { layout.m_blockers.push_back(Box{ x, y, sz * 0.5f, sx, sy, sz }); } };
            auto put = [&](const char* name, float x, float y, float yaw)
            {
                const int k = ClutterKind(name);
                if (k >= 0 && inChunk(x, y)) { layout.m_clutter.push_back(ChunkLayout::Clutter{ Point{ x, y, 0.0f }, yaw, k }); }
            };
            const bool road = cx0 < Shoulder + 2.0f && cx1 > -Shoulder - 2.0f;
            if (road)
            {
                // the asphalt and the gravel shoulders
                float x0 = -Edge, y0 = cy0, x1 = Edge, y1 = cy1;
                if (clip(x0, y0, x1, y1)) { layout.m_roads.push_back(Box{ (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, 0.012f, x1 - x0, y1 - y0, 0.02f }); }
                for (int s = -1; s <= 1; s += 2)
                {
                    float a = s < 0 ? -Shoulder : Edge, b = s < 0 ? -Edge : Shoulder, c = cy0, d = cy1;
                    if (clip(a, c, b, d)) { layout.m_sidewalks.push_back(Box{ (a + b) * 0.5f, (c + d) * 0.5f, 0.008f, b - a, d - c, 0.016f }); }
                }
                // the paint every 20 m, the guardrails every 8 m, a marker every 160 m, a gantry every 800 m
                for (int k = static_cast<int>(std::floor(cy0 / 20.0f)); static_cast<float>(k) * 20.0f < cy1; ++k) { place(124, 0.0f, static_cast<float>(k) * 20.0f, 0.0f); }
                for (int k = static_cast<int>(std::floor(cy0 / 8.0f)); static_cast<float>(k) * 8.0f < cy1; ++k)
                {
                    const float y = static_cast<float>(k) * 8.0f + 4.0f;
                    for (int s = -1; s <= 1; s += 2)
                    {
                        if (Unit(Hash(settings.m_seed, TagProp, k, s, 500)) < 0.04f) { continue; } // a gap where it's gone
                        place(125, static_cast<float>(s) * (Shoulder + 0.3f), y, Pi * 0.5f);
                        block(static_cast<float>(s) * (Shoulder + 0.3f), y, 0.3f, 8.0f, 0.8f);
                    }
                }
                for (int k = static_cast<int>(std::floor(cy0 / 160.0f)); static_cast<float>(k) * 160.0f < cy1; ++k) { place(127, Shoulder - 0.6f, static_cast<float>(k) * 160.0f + 80.0f, -Pi * 0.5f); }
                for (int k = static_cast<int>(std::floor(cy0 / 800.0f)); static_cast<float>(k) * 800.0f < cy1; ++k)
                {
                    const float y = static_cast<float>(k) * 800.0f + 400.0f;
                    place(126, 0.0f, y, 0.0f);
                    block(-11.0f, y, 0.5f, 0.5f, 7.4f);
                    block(11.0f, y, 0.5f, 0.5f, 7.4f);
                }
                // The stopped cars: for every 14 m of each lane, now and then one, caught between lanes.
                static const char* const cars[5] = { "CarGrey", "CarBlue", "CarRed", "PickupTruck", "CarGrey" };
                int loot = 1000;
                for (int k = static_cast<int>(std::floor(cy0 / 14.0f)); static_cast<float>(k) * 14.0f < cy1; ++k)
                {
                    for (int lane = 0; lane < 4; ++lane)
                    {
                        const uint64_t h = Hash(settings.m_seed, TagClutter, k, lane, 501);
                        auto roll = [&](int q) { return Unit(Mix(h ^ static_cast<uint64_t>(q))); };
                        if (roll(0) > 0.07f) { continue; } // a few, not a jam
                        const bool north = lane >= 2; // the east lanes go north
                        const float x = -5.4f + 3.6f * static_cast<float>(lane) + (roll(1) - 0.5f) * 3.0f;
                        const float y = static_cast<float>(k) * 14.0f + 3.0f + 8.0f * roll(2);
                        const float yaw = (north ? 0.0f : Pi) + (roll(3) - 0.5f) * 0.5f;
                        const float r = roll(4);
                        if (r < 0.015f) { place(53, x, y, yaw); block(x, y, 2.6f, 11.0f, 3.2f); }
                        else if (r < 0.03f) { place(roll(5) < 0.5f ? 51 : 52, x, y, yaw); block(x, y, 2.2f, 5.8f, 2.4f); }
                        else { put(r < 0.06f ? "WreckedCar" : cars[static_cast<int>(roll(5) * 4.99f)], x, y, yaw); }
                        if (inChunk(x, y) && roll(6) < 0.35f)
                        {
                            // what was left inside: on the seat by the door
                            const float q = roll(7);
                            const int kind = q < 0.35f ? 3 : (q < 0.6f ? 2 : (q < 0.85f ? 0 : (q < 0.95f ? 1 : 4)));
                            const float side = north ? -1.3f : 1.3f;
                            layout.m_pickups.push_back(ChunkLayout::Pickup{ Point{ x + side, y, 0.0f }, kind, loot++ });
                        }
                        if (inChunk(x, y) && roll(8) < 0.025f)
                        {
                            // this one unlocks: its door out to Level 51, standing open on the driver's side
                            const float side = north ? -1.6f : 1.6f;
                            layout.m_exits.push_back(ChunkLayout::Exit{ Point{ x + side, y + 0.6f, 0.0f }, north ? -Pi * 0.5f : Pi * 0.5f, 0, 0.0f, 0.0f });
                        }
                    }
                }
            }
            // The desert: scrub, dead bushes, rocks, and dunes far from the road.
            constexpr float G = 10.0f;
            for (int gx = static_cast<int>(std::floor(cx0 / G)); static_cast<float>(gx) * G < cx1; ++gx)
            {
                for (int gy = static_cast<int>(std::floor(cy0 / G)); static_cast<float>(gy) * G < cy1; ++gy)
                {
                    const uint64_t g = Hash(settings.m_seed, TagProp, gx, gy, 502);
                    const float x = (static_cast<float>(gx) + 0.1f + 0.8f * Unit(Mix(g ^ 1))) * G, y = (static_cast<float>(gy) + 0.1f + 0.8f * Unit(Mix(g ^ 2))) * G;
                    const float off = std::fabs(x);
                    if (!inChunk(x, y) || off < Shoulder + 3.0f) { continue; }
                    const float roll = Unit(g), yaw = Unit(Mix(g ^ 3)) * 6.28f;
                    if (off > 90.0f && roll < 0.035f) { place(103, x, y, yaw); }
                    else if (roll < 0.22f) { place(128, x, y, yaw); }
                    else if (roll < 0.26f) { place(78, x, y, yaw); }
                    else if (roll < 0.285f) { place(40, x, y, yaw); block(x, y, 2.0f, 2.0f, 1.2f); }
                }
            }
        }

        // Level 49, the wiki's "The Unfilled River of Phlegethon": an endless, abandoned trench system of a war like the
        // First World War. The trench floors are at 0, the ground above 2.2 m up. A 4 m grid: fire trenches run east-west
        // every 20 m, stepped round traverses (rows 0 and 1 of 5, crenellated); communication trenches run north every
        // 28 m. Plank-and-iron revetments line every trench wall, duckboards over the mud; dugouts cut into the earth off
        // the fire trenches (some with a door down to the Gutter Bunker: Level 14, 50 or 65); mortar pits; barbed wire,
        // dead bushes and telegraph poles up top in no man's land, where the snipers see you (EndlessLevelComponent).
        // Kinds: 119 revetment, 120 duckboards, 121 barbed wire, 122 mortar, 123 dugout; 74 pole, 78 dead bush, 22 bones.
        void BuildTrenches(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_decals.clear();
            layout.m_clutter.clear();
            layout.m_placed.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            layout.m_pools.clear();
            layout.m_water.clear();
            layout.m_walkables.clear();
            layout.m_roads.clear();
            layout.m_sidewalks.clear();
            layout.m_blockers.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            const float Pi = 3.1415927f;
            constexpr float G = 4.0f, Top = 2.2f;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            auto clip = [&](float& x0, float& y0, float& x1, float& y1)
            {
                x0 = std::max(x0, cx0); x1 = std::min(x1, cx1); y0 = std::max(y0, cy0); y1 = std::min(y1, cy1);
                return x1 - x0 > 0.01f && y1 - y0 > 0.01f;
            };
            auto floorRect = [&](float x0, float y0, float x1, float y1, float zTop)
            {
                if (!clip(x0, y0, x1, y1)) { return; }
                const Box b{ (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, zTop - 0.15f, x1 - x0, y1 - y0, 0.3f };
                layout.m_floorParts.push_back(b);
                layout.m_walkables.push_back(b);
            };
            auto solid = [&](float x0, float y0, float x1, float y1, float z0, float z1)
            {
                if (clip(x0, y0, x1, y1)) { layout.m_blockers.push_back(Box{ (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, (z0 + z1) * 0.5f, x1 - x0, y1 - y0, z1 - z0 }); }
            };
            auto place = [&](int kind, float x, float y, float z, float yaw) { if (inChunk(x, y)) { layout.m_placed.push_back({ Point{ x, y, z }, yaw, kind }); } };
            auto put = [&](const char* name, float x, float y, float z, float yaw)
            {
                const int k = ClutterKind(name);
                if (k >= 0 && inChunk(x, y)) { layout.m_clutter.push_back(ChunkLayout::Clutter{ Point{ x, y, z }, yaw, k }); }
            };
            auto mod = [](int a, int m) { return ((a % m) + m) % m; };
            auto trench = [&](int i, int j)
            {
                if (mod(i, 7) == 0) { return true; }                // a communication trench, north-south
                const int jm = mod(j, 5), b = mod(i, 4);
                return (jm == 0 && b != 2) || (jm == 1 && b != 0);   // a fire trench round its traverses
            };
            auto dugout = [&](int i, int j)
            {
                const int im = mod(i, 7);
                return mod(j, 5) == 2 && im >= 2 && im <= 5 && !trench(i, j) && trench(i, j - 1)
                    && Unit(Hash(settings.m_seed, TagZone, i, j, 490)) < 0.3f;
            };
            auto open = [&](int i, int j) { return trench(i, j) || dugout(i, j); };
            const int i0 = static_cast<int>(std::floor(cx0 / G)), i1 = static_cast<int>(std::ceil(cx1 / G));
            const int j0 = static_cast<int>(std::floor(cy0 / G)), j1 = static_cast<int>(std::ceil(cy1 / G));
            for (int i = i0; i < i1; ++i)
            {
                for (int j = j0; j < j1; ++j)
                {
                    const float x0 = static_cast<float>(i) * G, y0 = static_cast<float>(j) * G, x = x0 + G * 0.5f, y = y0 + G * 0.5f;
                    const uint64_t h = Hash(settings.m_seed, TagProp, i, j, 491);
                    auto roll = [&](int k) { return Unit(Mix(h ^ static_cast<uint64_t>(k))); };
                    if (dugout(i, j))
                    {
                        // a dugout: its door onto the trench to the south, a roof of earth you can walk on
                        const float dy = y0 + 2.5f;
                        floorRect(x0, y0, x0 + G, y0 + G, 0.0f);
                        place(123, x, dy, 0.0f, Pi);
                        if (inChunk(x, dy)) { layout.m_walkables.push_back(Box{ x, dy, Top + 0.1f, 5.0f, 5.0f, 0.2f }); }
                        solid(x - 2.6f, y0 - 0.1f, x - 0.6f, y0 + 0.1f, 0.0f, Top); // its front wall either side of the doorway
                        solid(x + 0.6f, y0 - 0.1f, x + 2.6f, y0 + 0.1f, 0.0f, Top);
                        const float r = roll(1);
                        if (r < 0.4f)
                        {
                            put("BunkBed", x - 1.8f, dy + 0.6f, 0.0f, Pi * 0.5f);
                            put("ArmyCot", x + 1.6f, dy + 0.8f, 0.0f, 0.0f);
                        }
                        else if (r < 0.7f)
                        {
                            put("FieldRadio", x - 1.7f, dy + 1.6f, 0.0f, Pi);
                            put("AmmoCrate", x + 1.7f, dy + 1.5f, 0.0f, 0.0f);
                            put("ArmyCot", x + 1.6f, dy - 0.6f, 0.0f, 0.0f);
                        }
                        else
                        {
                            put("ArmyCot", x - 1.6f, dy + 0.5f, 0.0f, 0.0f);
                            put("ArmyCot", x + 1.6f, dy + 0.5f, 0.0f, 0.0f);
                            put("FirstAidBox", x, dy + 2.3f, 0.0f, Pi);
                        }
                        put("Lantern", x + 0.4f, dy + 0.2f, 0.0f, 0.0f);
                        if (roll(2) < 0.6f) { put("TinCans", x - 0.5f, dy - 0.4f, 0.0f, roll(3) * 6.28f); }
                        if (roll(4) < 0.3f && inChunk(x, dy))
                        {
                            // the way down to the Gutter Bunker, in the back wall
                            layout.m_exits.push_back(ChunkLayout::Exit{ Point{ x, dy + 2.4f, 0.0f }, 0.0f, 0, 0.0f, 0.0f });
                        }
                        continue;
                    }
                    if (!trench(i, j))
                    {
                        // the earth between the trenches, its top no man's land
                        {
                            // the earth whole, down to the trench floor (so no gap at a corner shows through it)
                            float ex0 = x0, ey0 = y0, ex1 = x0 + G, ey1 = y0 + G;
                            if (clip(ex0, ey0, ex1, ey1))
                            {
                                const Box b{ (ex0 + ex1) * 0.5f, (ey0 + ey1) * 0.5f, Top * 0.5f, ex1 - ex0, ey1 - ey0, Top };
                                layout.m_floorParts.push_back(b);
                                layout.m_walkables.push_back(b);
                            }
                        }
                        solid(x0, y0, x0 + G, y0 + G, 0.0f, Top - 0.3f);
                        const float r = roll(1), yaw = roll(2) * 6.28f;
                        if (mod(j, 5) == 3 && mod(i, 7) != 0 && r < 0.6f)
                        {
                            place(121, x, y, Top, (roll(3) - 0.5f) * 0.3f);
                            solid(x - 3.0f, y - 0.5f, x + 3.0f, y + 0.5f, Top, Top + 1.2f);
                        }
                        else if (r < 0.05f) { place(78, x, y, Top, yaw); }
                        else if (r < 0.065f) { place(74, x, y, Top, yaw); solid(x - 0.2f, y - 0.2f, x + 0.2f, y + 0.2f, Top, Top + 6.0f); }
                        else if (r < 0.075f) { place(22, x, y, Top, yaw); }
                        continue;
                    }
                    // a trench cell: the mud floor, its walls where the earth is
                    floorRect(x0, y0, x0 + G, y0 + G, 0.0f);
                    {
                        float rx0 = x0, ry0 = y0, rx1 = x0 + G, ry1 = y0 + G;
                        if (clip(rx0, ry0, rx1, ry1)) { layout.m_roads.push_back(Box{ (rx0 + rx1) * 0.5f, (ry0 + ry1) * 0.5f, 0.012f, rx1 - rx0, ry1 - ry0, 0.02f }); }
                    }
                    if (!open(i, j + 1)) { place(119, x, y0 + G, 0.0f, Pi); }
                    if (!open(i, j - 1)) { place(119, x, y0, 0.0f, 0.0f); }
                    if (!open(i + 1, j)) { place(119, x0 + G, y, 0.0f, Pi * 0.5f); }
                    if (!open(i - 1, j)) { place(119, x0, y, 0.0f, -Pi * 0.5f); }
                    const bool alongY = mod(i, 7) == 0;
                    if (roll(5) < 0.85f)
                    {
                        if (alongY) { place(120, x, y0, 0.0f, 0.0f); }
                        else { place(120, x0 + G, y, 0.0f, Pi * 0.5f); }
                    }
                    // what was left behind
                    const float r = roll(6);
                    if (!alongY && mod(j, 5) == 0 && r < 0.05f)
                    {
                        // a mortar pit
                        place(122, x, y, 0.0f, roll(7) * 6.28f);
                        solid(x - 0.6f, y - 0.6f, x + 0.6f, y + 0.6f, 0.0f, 1.4f);
                        put("Sandbags", x, y0 + 0.4f, 0.0f, 0.0f);
                        put("Sandbags", x, y0 + G - 0.4f, 0.0f, Pi);
                        put("AmmoCrate", x + 1.4f, y + 0.8f, 0.0f, roll(8) * 6.28f);
                    }
                    else if (r < 0.2f)
                    {
                        static const char* const junk[6] = { "AmmoCrate", "JerryCans", "TinCans", "Sandbags", "Lantern", "AmmoCrate" };
                        const float sx = alongY ? (roll(9) < 0.5f ? -1.4f : 1.4f) : (roll(9) - 0.5f) * 2.4f;
                        const float sy = alongY ? (roll(10) - 0.5f) * 2.4f : (roll(10) < 0.5f ? -1.4f : 1.4f);
                        put(junk[static_cast<int>(roll(11) * 5.99f)], x + sx, y + sy, 0.0f, roll(12) * 6.28f);
                    }
                    else if (r < 0.26f && inChunk(x, y))
                    {
                        // standing water in a sump
                        layout.m_pools.push_back(Box{ x + (roll(13) - 0.5f), y + (roll(14) - 0.5f), 0.03f, 1.6f, 1.2f, 0.01f });
                    }
                }
            }
        }

        // Level 47, the wiki's "The Adderwood": an old-growth forest, oaks and conifers over 30 m tall, moss and lichen on
        // everything, a damp fog. A single winding trail runs through it (north-south, forever); every 600 m along it a
        // glade with the Order's ring of standing stones. Streams cross it now and then (wading-deep). Fallen mossy
        // logs, mushrooms, undergrowth; now and then a dead tree whose hollow no-clips you somewhere else (exit kind 6).
        // Kinds: 109 pine, 110 oak, 111 hollow tree, 112 mushrooms, 113 standing stones, 114 mossy log; 68 path, 65 undergrowth.
        void BuildAdderwood(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_decals.clear();
            layout.m_clutter.clear();
            layout.m_placed.clear();
            layout.m_exits.clear();
            layout.m_water.clear();
            layout.m_pools.clear();
            layout.m_walkables.clear();
            layout.m_blockers.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            auto place = [&](int kind, float x, float y, float yaw) { if (inChunk(x, y)) { layout.m_placed.push_back({ Point{ x, y, 0.0f }, yaw, kind }); } };
            // The trail: x as it winds with y.
            auto trailX = [](float y) { return 4.0f + 18.0f * std::sin(y / 40.0f) + 9.0f * std::sin(y / 17.0f + 1.3f) - 9.0f * std::sin(1.3f); };
            auto offTrail = [&](float x, float y, float clear) { return std::fabs(x - trailX(y)) > clear; };
            constexpr float Glade = 600.0f, GladeR = 24.0f;
            auto gladeY = [&](float y) { return std::round((y - 300.0f) / Glade) * Glade + 300.0f; };
            auto inGlade = [&](float x, float y, float pad) { const float gy = gladeY(y); return std::hypot(x - trailX(gy) - 14.0f, y - gy) < GladeR + pad; };
            // The trail itself, 2.4 m pieces along its curve.
            for (float y = std::floor(cy0 / 2.4f) * 2.4f; y < cy1; y += 2.4f)
            {
                const float x0 = trailX(y), x1 = trailX(y + 2.4f);
                const float mx = (x0 + x1) * 0.5f, my = y + 1.2f;
                if (inChunk(mx, my)) { layout.m_placed.push_back({ Point{ mx, my, 0.0f }, std::atan2(-(x1 - x0), 2.4f), 68 }); }
            }
            // The glade: its ring of standing stones by the trail.
            {
                const float gy = gladeY((cy0 + cy1) * 0.5f), gx = trailX(gy) + 14.0f;
                if (inChunk(gx, gy))
                {
                    place(113, gx, gy, Unit(Hash(settings.m_seed, TagZone, 0, static_cast<int>(gy), 470)) * 6.28f);
                    for (int k = 0; k < 11; ++k)
                    {
                        const float a = 6.2831853f * static_cast<float>(k) / 11.0f;
                        layout.m_blockers.push_back(Box{ gx + 8.0f * std::cos(a), gy + 8.0f * std::sin(a), 2.0f, 1.6f, 1.6f, 4.0f });
                    }
                }
            }
            // Streams crossing the forest east-west, every 200 m or so.
            for (int k = static_cast<int>(std::floor(cy0 / 200.0f)) - 1; static_cast<float>(k) * 200.0f < cy1 + 200.0f; ++k)
            {
                const uint64_t h = Hash(settings.m_seed, TagZone, k, 0, 471);
                const float sy = static_cast<float>(k) * 200.0f + 90.0f + 60.0f * Unit(h);
                for (float x = std::floor(cx0 / 4.0f) * 4.0f; x < cx1; x += 4.0f)
                {
                    const float y = sy + 6.0f * std::sin(x / 23.0f + Unit(Mix(h ^ 1)) * 6.0f);
                    if (!inChunk(x + 2.0f, y)) { continue; }
                    layout.m_water.push_back(Box{ x + 2.0f, y, -0.05f, 4.2f, 3.0f, 0.5f });
                    layout.m_pools.push_back(Box{ x + 2.0f, y, 0.19f, 4.2f, 3.0f, 0.01f });
                }
            }
            auto onStream = [&](float x, float y)
            {
                for (int k = static_cast<int>(std::floor(y / 200.0f)) - 1; k <= static_cast<int>(std::floor(y / 200.0f)) + 1; ++k)
                {
                    const uint64_t h = Hash(settings.m_seed, TagZone, k, 0, 471);
                    const float sy = static_cast<float>(k) * 200.0f + 90.0f + 60.0f * Unit(h) + 6.0f * std::sin(x / 23.0f + Unit(Mix(h ^ 1)) * 6.0f);
                    if (std::fabs(y - sy) < 3.5f) { return true; }
                }
                return false;
            };
            // The trees: a jittered 9 m grid, off the trail, out of the glade and the streams.
            constexpr float G = 9.0f;
            for (int gx = static_cast<int>(std::floor(cx0 / G)); static_cast<float>(gx) * G < cx1; ++gx)
            {
                for (int gy = static_cast<int>(std::floor(cy0 / G)); static_cast<float>(gy) * G < cy1; ++gy)
                {
                    const uint64_t g = Hash(settings.m_seed, TagProp, gx, gy, 472);
                    const float x = (static_cast<float>(gx) + 0.15f + 0.7f * Unit(Mix(g ^ 1))) * G, y = (static_cast<float>(gy) + 0.15f + 0.7f * Unit(Mix(g ^ 2))) * G;
                    if (!inChunk(x, y) || !offTrail(x, y, 5.0f) || inGlade(x, y, 4.0f) || onStream(x, y)) { continue; }
                    const float roll = Unit(g), yaw = Unit(Mix(g ^ 3)) * 6.28f;
                    if (roll < 0.40f) { place(109, x, y, yaw); layout.m_blockers.push_back(Box{ x, y, 4.0f, 2.2f, 2.2f, 8.0f }); }
                    else if (roll < 0.72f) { place(110, x, y, yaw); layout.m_blockers.push_back(Box{ x, y, 4.0f, 3.2f, 3.2f, 8.0f }); }
                    else if (roll < 0.735f)
                    {
                        // A dead tree with a hollow: step into it and you're no-clipped away.
                        place(111, x, y, 0.0f);
                        layout.m_blockers.push_back(Box{ x, y + 1.0f, 3.0f, 2.8f, 0.8f, 6.0f });
                        layout.m_blockers.push_back(Box{ x - 1.15f, y - 0.3f, 3.0f, 0.5f, 2.0f, 6.0f });
                        layout.m_blockers.push_back(Box{ x + 1.15f, y - 0.3f, 3.0f, 0.5f, 2.0f, 6.0f });
                        layout.m_exits.push_back(ChunkLayout::Exit{ Point{ x, y, 0.0f }, 0.0f, 6, 0.6f, 0.6f });
                    }
                    else if (roll < 0.79f) { place(114, x, y, yaw); }
                    else if (roll < 0.88f) { place(112, x, y, yaw); }
                    else { place(65, x, y, yaw); }
                }
            }
        }

        // Level 46, the wiki's "Arabian Desert": open sand to the horizon, long dunes, sandstone ruins scattered about
        // (the only shelter: broken walls, a lone arch, now and then the big temple whose back doorway holds an office
        // door, out to Level 4), and rarely an oasis: a pool with reeds and palms. 64 m cells. A dune's surface is
        // walkable in 2 m steps that follow its shape (the steep lee side is too steep to climb).
        // Kinds: 103 dune, 104 ruin walls, 105 arch, 106 temple, 107 oasis bank, 108 oasis water; 59 palm, 40 rocks.
        void BuildDesert(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_decals.clear();
            layout.m_clutter.clear();
            layout.m_placed.clear();
            layout.m_exits.clear();
            layout.m_water.clear();
            layout.m_walkables.clear();
            layout.m_blockers.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            const float P = 1.5707963f;
            constexpr float C = 64.0f;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            auto place = [&](int kind, float x, float y, float yaw) { if (inChunk(x, y)) { layout.m_placed.push_back({ Point{ x, y, 0.0f }, yaw, kind }); } };
            auto block = [&](float x, float y, float sx, float sy, float sz) { if (inChunk(x, y)) { layout.m_blockers.push_back(Box{ x, y, sz * 0.5f, sx, sy, sz }); } };
            // The dune's height (its own frame: x along it, -30..30; y across it, -13..13, the crest toward +y).
            auto duneZ = [](float lx, float ly)
            {
                if (std::fabs(lx) > 30.0f || std::fabs(ly) > 13.0f) { return 0.0f; }
                const float t = (ly + 13.0f) / 26.0f, crest = 0.62f, along = std::pow(std::cos(3.1415927f * lx / 60.0f), 1.4f);
                const float z = t < crest ? 9.0f * along * std::pow(t / crest, 1.3f) : 9.0f * along * std::pow(1.0f - (t - crest) / (1.0f - crest), 0.7f);
                return std::max(0.0f, z - 0.05f);
            };
            for (int gx = static_cast<int>(std::floor(cx0 / C)) - 1; static_cast<float>(gx) * C < cx1 + C; ++gx)
            {
                for (int gy = static_cast<int>(std::floor(cy0 / C)) - 1; static_cast<float>(gy) * C < cy1 + C; ++gy)
                {
                    const uint64_t g = Hash(settings.m_seed, TagZone, gx, gy, 460);
                    const float X = static_cast<float>(gx) * C, Y = static_cast<float>(gy) * C;
                    const bool home = std::hypot(X + C * 0.5f, Y + C * 0.5f) < 50.0f;
                    // Dunes: one or two per cell, lying east-west or north-south.
                    for (int k = 0; k < 2; ++k)
                    {
                        const uint64_t d = Mix(g ^ (10 + k));
                        if (Unit(d) > (k == 0 ? 0.7f : 0.35f) || home) { continue; }
                        const float dx = X + 16.0f + 32.0f * Unit(Mix(d ^ 1)), dy = Y + 16.0f + 32.0f * Unit(Mix(d ^ 2));
                        const bool turned = Unit(Mix(d ^ 3)) < 0.5f, flipped = Unit(Mix(d ^ 4)) < 0.5f;
                        const float yaw = (turned ? P : 0.0f) + (flipped ? 3.1415927f : 0.0f);
                        place(103, dx, dy, yaw);
                        // its walkable surface, 2 m steps, only the part inside this chunk
                        for (float lx = -29.0f; lx < 30.0f; lx += 2.0f)
                        {
                            for (float ly = -12.0f; ly < 13.0f; ly += 2.0f)
                            {
                                const float z = duneZ(lx, ly);
                                if (z < 0.15f) { continue; }
                                // world position of this step (the dune turned by yaw)
                                const float c = std::cos(yaw), sn = std::sin(yaw);
                                const float wx = dx + lx * c - ly * sn, wy = dy + lx * sn + ly * c;
                                if (inChunk(wx, wy)) { layout.m_walkables.push_back(Box{ wx, wy, z * 0.5f, 2.0f, 2.0f, z }); }
                            }
                        }
                    }
                    // Ruins, an arch, the temple, an oasis.
                    const float roll = Unit(Mix(g ^ 20));
                    const float rx = X + 8.0f + 48.0f * Unit(Mix(g ^ 21)), ry = Y + 8.0f + 48.0f * Unit(Mix(g ^ 22));
                    const float ryaw = std::floor(Unit(Mix(g ^ 23)) * 4.0f) * P;
                    if (home && roll > 0.4f) { continue; }
                    if (roll < 0.2f)
                    {
                        place(104, rx, ry, ryaw);
                        // its walls: solid (the doorway left open)
                        const float c = std::cos(ryaw), sn = std::sin(ryaw);
                        auto local = [&](float lx, float ly, float sx, float sy)
                        {
                            const float wx = rx + lx * c - ly * sn, wy = ry + lx * sn + ly * c;
                            const bool swap = std::fabs(sn) > 0.5f;
                            block(wx, wy, swap ? sy : sx, swap ? sx : sy, 2.5f);
                        };
                        local(-3.0f, -4.75f, 4.0f, 0.5f);
                        local(3.0f, -4.75f, 4.0f, 0.5f);
                        local(0.0f, 4.75f, 10.0f, 0.5f);
                        local(-4.75f, 0.0f, 0.5f, 10.0f);
                        local(4.75f, 0.0f, 0.5f, 10.0f);
                    }
                    else if (roll < 0.3f)
                    {
                        place(105, rx, ry, ryaw);
                        const float c = std::cos(ryaw), sn = std::sin(ryaw);
                        block(rx + 2.0f * c, ry + 2.0f * sn, 1.2f, 1.2f, 5.0f);
                        block(rx - 2.0f * c, ry - 2.0f * sn, 1.2f, 1.2f, 5.0f);
                    }
                    else if (roll < 0.33f)
                    {
                        // The temple: a stepped platform (walkable), its colonnade, the doorway with the office door.
                        place(106, rx, ry, 0.0f);
                        if (inChunk(rx, ry))
                        {
                            layout.m_walkables.push_back(Box{ rx, ry, 0.3f, 28.0f, 28.0f, 0.6f });
                            layout.m_walkables.push_back(Box{ rx, ry, 0.9f, 25.0f, 25.0f, 0.6f });
                            layout.m_walkables.push_back(Box{ rx, ry, 1.5f, 22.0f, 22.0f, 0.6f });
                            layout.m_blockers.push_back(Box{ rx - 3.6f, ry + 6.5f, 4.65f, 4.8f, 1.0f, 5.7f });
                            layout.m_blockers.push_back(Box{ rx + 3.6f, ry + 6.5f, 4.65f, 4.8f, 1.0f, 5.7f });
                            layout.m_exits.push_back(ChunkLayout::Exit{ Point{ rx, ry + 6.0f, 1.8f }, 0.0f, 0, 0.0f, 0.0f });
                        }
                    }
                    else if (roll < 0.36f)
                    {
                        // An oasis: the pool (wading deep), reeds, rocks, palms round it.
                        place(107, rx, ry, 0.0f);
                        place(108, rx, ry, 0.0f);
                        if (inChunk(rx, ry)) { layout.m_water.push_back(Box{ rx, ry, -0.14f, 6.4f, 6.4f, 0.6f }); }
                        for (int k = 0; k < 5; ++k)
                        {
                            const float a = static_cast<float>(k) * 1.2566f + Unit(Mix(g ^ (30 + k)));
                            const float px = rx + std::cos(a) * 7.5f, py = ry + std::sin(a) * 7.5f;
                            place(59, px, py, Unit(Mix(g ^ (40 + k))) * 6.28f);
                            block(px, py, 0.5f, 0.5f, 4.0f);
                        }
                    }
                    else if (roll < 0.5f)
                    {
                        place(40, rx, ry, ryaw);
                    }
                }
            }
        }

        // Level 45, the wiki's "Abyss Inc.": skyscrapers floating in an ink-black void, 33 round a central one in rings;
        // you walk one storey of each (offices, everything in them a useless foam sculpture), and the fire escapes are the
        // only way from one to the next. Step off and you fall into the abyss (and are somewhere else). The towers near
        // the middle have power; the outer ones black out. Birds drift in the void, dotted with yellow light like stars.
        // The central tower's lift lobby has the door out. Kinds: 99 tower, 100 central tower, 101 fire escape, 102 bird.
        namespace Abyss
        {
            struct Tower { float x, y, hw; int ring; };
            struct Escape { float x0, y0, x1, y1; };
            inline const std::vector<Tower>& Towers()
            {
                static const std::vector<Tower> towers = []
                {
                    std::vector<Tower> t{ { 0.0f, 0.0f, 30.0f, 0 } };
                    const int counts[3] = { 8, 12, 13 };
                    const float radii[3] = { 120.0f, 230.0f, 340.0f }, offsets[3] = { 0.39f, 0.13f, 0.27f };
                    for (int r = 0; r < 3; ++r)
                    {
                        for (int k = 0; k < counts[r]; ++k)
                        {
                            const float a = offsets[r] + 6.2831853f * static_cast<float>(k) / static_cast<float>(counts[r]);
                            t.push_back({ std::cos(a) * radii[r], std::sin(a) * radii[r], 20.0f, r + 1 });
                        }
                    }
                    return t;
                }();
                return towers;
            }
            // Where a tower's fire-escape door toward a point is: the middle of the side that faces it.
            inline void Door(const Tower& t, float tx, float ty, float& x, float& y)
            {
                const float dx = tx - t.x, dy = ty - t.y;
                if (std::fabs(dx) > std::fabs(dy)) { x = t.x + (dx > 0.0f ? t.hw : -t.hw); y = t.y; }
                else { x = t.x; y = t.y + (dy > 0.0f ? t.hw : -t.hw); }
            }
            inline const std::vector<Escape>& Escapes()
            {
                static const std::vector<Escape> escapes = []
                {
                    const std::vector<Tower>& t = Towers();
                    std::vector<std::pair<int, int>> pairs;
                    for (int i = 1; i < static_cast<int>(t.size()); ++i)
                    {
                        // to the next tower round its ring (the towers are listed ring by ring), and inward to the
                        // nearest tower of the ring inside it
                        int first = i, last = i;
                        while (first > 1 && t[first - 1].ring == t[i].ring) { --first; }
                        while (last + 1 < static_cast<int>(t.size()) && t[last + 1].ring == t[i].ring) { ++last; }
                        pairs.push_back({ i, i == last ? first : i + 1 });
                        int in = -1;
                        float bestIn = 1.0e9f;
                        for (int j = 0; j < static_cast<int>(t.size()); ++j)
                        {
                            const float d = std::hypot(t[j].x - t[i].x, t[j].y - t[i].y);
                            if (t[j].ring == t[i].ring - 1 && d < bestIn) { bestIn = d; in = j; }
                        }
                        if (in >= 0) { pairs.push_back({ i, in }); }
                    }
                    std::vector<Escape> e;
                    for (const auto& [i, j] : pairs)
                    {
                        float ax, ay, bx, by;
                        Door(t[i], t[j].x, t[j].y, ax, ay);
                        Door(t[j], t[i].x, t[i].y, bx, by);
                        e.push_back({ ax, ay, bx, by });
                    }
                    return e;
                }();
                return escapes;
            }
        }

        void BuildAbyssInc(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_decals.clear();
            layout.m_clutter.clear();
            layout.m_placed.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            layout.m_pools.clear();
            layout.m_water.clear();
            layout.m_walkables.clear();
            layout.m_sidewalks.clear();
            layout.m_blockers.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            const float Pi = 3.1415927f, P = 1.5707963f;
            constexpr float Storey = 3.8f, Patch = 4.0f;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            auto clip = [&](float& x0, float& y0, float& x1, float& y1)
            {
                x0 = std::max(x0, cx0); x1 = std::min(x1, cx1); y0 = std::max(y0, cy0); y1 = std::min(y1, cy1);
                return x1 - x0 > 0.01f && y1 - y0 > 0.01f;
            };
            auto put = [&](const char* name, float x, float y, float yaw)
            {
                const int k = ClutterKind(name);
                if (k >= 0 && inChunk(x, y)) { layout.m_clutter.push_back(ChunkLayout::Clutter{ Point{ x, y, 0.0f }, yaw, k }); }
            };
            auto solid = [&](float x0, float y0, float x1, float y1)
            {
                if (clip(x0, y0, x1, y1)) { layout.m_blockers.push_back(Box{ (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, Storey * 0.5f, x1 - x0, y1 - y0, Storey }); }
            };
            layout.m_floorParts.push_back(Box{ (cx0 + cx1) * 0.5f, (cy0 + cy1) * 0.5f, -400.0f, 0.1f, 0.1f, 0.05f }); // a chunk of nothing but void
            const std::vector<Abyss::Tower>& towers = Abyss::Towers();
            for (size_t ti = 0; ti < towers.size(); ++ti)
            {
                const Abyss::Tower& t = towers[ti];
                if (t.x + t.hw < cx0 || t.x - t.hw > cx1 || t.y + t.hw < cy0 || t.y - t.hw > cy1) { continue; }
                const uint64_t g = Hash(settings.m_seed, TagZone, static_cast<int>(ti), t.ring, 450);
                if (inChunk(t.x, t.y)) { layout.m_placed.push_back({ Point{ t.x, t.y, 0.0f }, 0.0f, ti == 0 ? 100 : 99 }); }
                // Its floor, and its glass walls (open at each side's middle, where the fire escapes come in).
                float fx0 = t.x - t.hw, fy0 = t.y - t.hw, fx1 = t.x + t.hw, fy1 = t.y + t.hw;
                if (clip(fx0, fy0, fx1, fy1))
                {
                    const Box b{ (fx0 + fx1) * 0.5f, (fy0 + fy1) * 0.5f, -0.15f, fx1 - fx0, fy1 - fy0, 0.3f };
                    layout.m_floorParts.push_back(b);
                    layout.m_walkables.push_back(b);
                }
                const float door = ti == 0 ? 1.5f : 1.2f;
                for (float s : { -1.0f, 1.0f })
                {
                    solid(t.x - t.hw, t.y + s * t.hw - 0.12f, t.x - door, t.y + s * t.hw + 0.12f);
                    solid(t.x + door, t.y + s * t.hw - 0.12f, t.x + t.hw, t.y + s * t.hw + 0.12f);
                    solid(t.x + s * t.hw - 0.12f, t.y - t.hw, t.x + s * t.hw + 0.12f, t.y - door);
                    solid(t.x + s * t.hw - 0.12f, t.y + door, t.x + s * t.hw + 0.12f, t.y + t.hw);
                }
                // The offices: desks in rows, cubicle walls, plants, water coolers (all foam); the cross through the
                // middle kept clear from door to door.
                for (float ox = -t.hw + 4.0f; ox < t.hw - 3.0f; ox += 6.0f)
                {
                    for (float oy = -t.hw + 4.0f; oy < t.hw - 3.0f; oy += 6.0f)
                    {
                        if (std::fabs(ox) < 3.5f || std::fabs(oy) < 3.5f) { continue; }
                        if (ti == 0 && std::fabs(ox) < 7.0f && oy < -5.0f && oy > -19.0f) { continue; } // the lift lobby
                        const uint64_t c = Mix(g ^ static_cast<uint64_t>((ox + 100.0f) * 31.0f + (oy + 100.0f) * 7.0f));
                        const float x = t.x + ox, y = t.y + oy, roll = Unit(c);
                        if (roll < 0.55f)
                        {
                            put("OfficeDesk", x, y, 0.0f);
                            put("OfficeChair", x, y - 0.9f, 0.0f);
                            put("FlatMonitor", x, y, Pi);
                            if (Unit(Mix(c ^ 1)) < 0.5f) { put("CubicleWall", x, y + 1.2f, 0.0f); }
                        }
                        else if (roll < 0.65f) { put("WaterCooler", x, y, 0.0f); }
                        else if (roll < 0.78f) { put("OfficePlant", x, y, 0.0f); }
                        else if (roll < 0.86f) { put("Photocopier", x, y, 0.0f); }
                        else if (roll < 0.93f) { put("FilingCabinet", x, y, 0.0f); }
                    }
                }
                // Power: steady near the middle; out in the outer rings, blackouts.
                const float dark = t.ring <= 1 ? 0.0f : t.ring == 2 ? 0.3f : 0.6f;
                for (float lx = -t.hw + 4.0f; lx < t.hw; lx += 8.0f)
                {
                    for (float ly = -t.hw + 4.0f; ly < t.hw; ly += 8.0f)
                    {
                        const float x = t.x + lx, y = t.y + ly;
                        if (!inChunk(x, y)) { continue; }
                        const float r = Unit(Hash(settings.m_seed, TagLight, static_cast<int>(x), static_cast<int>(y), 451));
                        if (r < dark) { continue; }
                        layout.m_lights.push_back(Light{ Point{ x, y, Storey }, r < dark + 0.2f + 0.2f * static_cast<float>(t.ring >= 2) ? LightState::Flickering : LightState::Working });
                        layout.m_lit = true;
                    }
                }
                if (ti == 0)
                {
                    // The central tower's lift lobby, and its door out.
                    solid(-4.0f, -16.0f, 4.0f, -8.0f);
                    put("ElevatorDoors", -2.0f, -16.15f, Pi);
                    put("ElevatorDoors", 2.0f, -16.15f, Pi);
                    put("ReceptionDesk", 0.0f, -22.0f, 0.0f);
                    if (inChunk(0.0f, -7.85f)) { layout.m_exits.push_back(ChunkLayout::Exit{ Point{ 0.0f, -7.85f, 0.0f }, Pi, 0, 0.0f, 0.0f }); }
                }
            }
            // The fire escapes: walkways from door to door, across the void.
            const std::vector<Abyss::Escape>& escapes = Abyss::Escapes();
            for (const Abyss::Escape& e : escapes)
            {
                const float dx = e.x1 - e.x0, dy = e.y1 - e.y0, len = std::hypot(dx, dy);
                if (len < 0.5f) { continue; }
                const float ux = dx / len, uy = dy / len, yaw = std::atan2(-dx, dy);
                for (float d = 0.0f; d < len; d += 4.0f)
                {
                    const float x = e.x0 + ux * d, y = e.y0 + uy * d;
                    if (inChunk(x, y)) { layout.m_placed.push_back({ Point{ x, y, 0.0f }, yaw, 101 }); }
                }
                for (float d = 0.0f; d <= len; d += 0.8f)
                {
                    const float x = e.x0 + ux * d, y = e.y0 + uy * d;
                    float b0 = x - 1.05f, b1 = y - 1.05f, b2 = x + 1.05f, b3 = y + 1.05f;
                    if (inChunk(x, y) && clip(b0, b1, b2, b3)) { layout.m_walkables.push_back(Box{ (b0 + b2) * 0.5f, (b1 + b3) * 0.5f, -0.05f, b2 - b0, b3 - b1, 0.1f }); }
                }
            }
            // The void: wherever there is no tower and no fire escape, fall 12 m and you are somewhere else.
            auto nearEscape = [&](float x, float y)
            {
                for (const Abyss::Escape& e : escapes)
                {
                    const float dx = e.x1 - e.x0, dy = e.y1 - e.y0, l2 = dx * dx + dy * dy;
                    const float t = l2 > 0.0f ? std::clamp(((x - e.x0) * dx + (y - e.y0) * dy) / l2, 0.0f, 1.0f) : 0.0f;
                    if (std::hypot(x - (e.x0 + dx * t), y - (e.y0 + dy * t)) < 3.2f) { return true; }
                }
                return false;
            };
            for (int px = static_cast<int>(std::floor(cx0 / Patch)); static_cast<float>(px) * Patch < cx1; ++px)
            {
                for (int py = static_cast<int>(std::floor(cy0 / Patch)); static_cast<float>(py) * Patch < cy1; ++py)
                {
                    const float x = (static_cast<float>(px) + 0.5f) * Patch, y = (static_cast<float>(py) + 0.5f) * Patch;
                    bool inTower = false;
                    for (const Abyss::Tower& t : towers) { if (std::fabs(x - t.x) < t.hw + 2.0f && std::fabs(y - t.y) < t.hw + 2.0f) { inTower = true; break; } }
                    if (inTower || !inChunk(x, y) || nearEscape(x, y)) { continue; }
                    layout.m_exits.push_back(ChunkLayout::Exit{ Point{ x, y, 0.0f }, 0.0f, 3, Patch * 0.5f, Patch * 0.5f });
                }
            }
            // Birds drifting in the void, glowing like stars.
            for (int k = 0; k < 3; ++k)
            {
                const uint64_t b = Hash(settings.m_seed, TagProp, baseX, baseY, 452 + k);
                const float x = cx0 + (cx1 - cx0) * Unit(Mix(b ^ 1)), y = cy0 + (cy1 - cy0) * Unit(Mix(b ^ 2));
                bool inTower = false;
                for (const Abyss::Tower& t : towers) { if (std::fabs(x - t.x) < t.hw + 3.0f && std::fabs(y - t.y) < t.hw + 3.0f) { inTower = true; } }
                if (!inTower) { layout.m_placed.push_back({ Point{ x, y, -40.0f + 110.0f * Unit(Mix(b ^ 3)) }, Unit(Mix(b ^ 4)) * 6.28f, 102 }); }
            }
            (void)P;
        }

        // Level 44, the wiki's "Corroding Retail Outlet": an empty outlet of many rooms, harder to find your way in the
        // farther you go from where you started. World space: 32 m blocks, a 6 m concourse along each block's west and
        // south sides, four shops in the rest (13 m square, their fronts on the concourses: glass, a doorway, an empty
        // sign band). A black, coal-like acid lies about in puddles, eating the place (it burns you to stand in) and
        // giving off black steam; it has eaten holes through some shop walls. Some lights still buzz; some shops are
        // dark. Some windows show the Frontrooms. Now and then a metal door: out to Level 9 or Level 11.
        // Kinds: 95 storefront, 96 acid puddle, 97 black steam, 98 Frontrooms window.
        void BuildRetailOutlet(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_clutter.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            layout.m_placed.clear();
            layout.m_walkables.clear();
            layout.m_blockers.clear();
            layout.m_water.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            const float h = settings.m_ceilingHeight, Pi = 3.1415927f, P = 1.5707963f;
            constexpr float B = 32.0f, Con = 6.0f, Shop = 13.0f;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            auto put = [&](const char* name, float x, float y, float yaw)
            {
                const int k = ClutterKind(name);
                if (k >= 0 && inChunk(x, y)) { layout.m_clutter.push_back(ChunkLayout::Clutter{ Point{ x, y, 0.0f }, yaw, k }); }
            };
            auto place = [&](int kind, float x, float y, float yaw) { if (inChunk(x, y)) { layout.m_placed.push_back({ Point{ x, y, 0.0f }, yaw, kind }); } };
            auto box = [&](float x0, float y0, float x1, float y1, float z0, float z1)
            {
                const float x = (x0 + x1) * 0.5f, y = (y0 + y1) * 0.5f;
                if (inChunk(x, y) && x1 - x0 > 0.02f && y1 - y0 > 0.02f) { layout.m_walls.push_back(Box{ x, y, (z0 + z1) * 0.5f, x1 - x0, y1 - y0, z1 - z0 }); }
            };
            // A wall line in 1 m pieces (so each piece sits in one chunk), with gaps.
            auto wall = [&](float xa, float ya, float xb, float yb, std::initializer_list<std::pair<float, float>> gaps)
            {
                const bool alongX = std::fabs(yb - ya) < 1.0e-3f;
                const float a = alongX ? std::min(xa, xb) : std::min(ya, yb), b = alongX ? std::max(xa, xb) : std::max(ya, yb);
                for (float t = a; t < b - 1.0e-3f; t += 1.0f)
                {
                    const float t1 = std::min(b, t + 1.0f), m = (t + t1) * 0.5f;
                    bool open = false;
                    for (const auto& g : gaps) { if (std::fabs(m - g.first) < g.second * 0.5f) { open = true; } }
                    if (open) { continue; }
                    if (alongX) { box(t, ya - 0.15f, t1, ya + 0.15f, 0.0f, h); }
                    else { box(xa - 0.15f, t, xa + 0.15f, t1, 0.0f, h); }
                }
            };
            auto light = [&](float x, float y, float dark, uint64_t hsh)
            {
                if (!inChunk(x, y)) { return; }
                const float r = Unit(hsh);
                if (r < dark) { return; }
                layout.m_lights.push_back(Light{ Point{ x, y, h }, r < dark + 0.3f ? LightState::Flickering : LightState::Working });
            };
            for (int bx = static_cast<int>(std::floor(cx0 / B)); static_cast<float>(bx) * B < cx1; ++bx)
            {
                for (int by = static_cast<int>(std::floor(cy0 / B)); static_cast<float>(by) * B < cy1; ++by)
                {
                    const float X0 = static_cast<float>(bx) * B, Y0 = static_cast<float>(by) * B;
                    const uint64_t g = Hash(settings.m_seed, TagZone, bx, by, 440);
                    const float far = std::min(1.0f, std::hypot(X0 + 16.0f, Y0 + 16.0f) / 500.0f); // the farther, the stranger
                    // The concourses: lit (mostly); farther out, now and then walled off into a dead end.
                    for (float t = 4.0f; t < B; t += 8.0f)
                    {
                        light(X0 + 3.0f, Y0 + t, 0.15f + 0.3f * far, Hash(settings.m_seed, TagLight, bx, by, static_cast<int>(t)));
                        light(X0 + t, Y0 + 3.0f, 0.15f + 0.3f * far, Hash(settings.m_seed, TagLight, bx, by, 100 + static_cast<int>(t)));
                    }
                    if (bx != 0 || by != 0)
                    {
                        if (Unit(Mix(g ^ 1)) < 0.35f * far) { wall(X0, Y0 + Con * 0.5f - 3.0f, X0, Y0 + Con * 0.5f + 3.0f, {}); }
                        if (Unit(Mix(g ^ 2)) < 0.35f * far) { wall(X0 + Con * 0.5f - 3.0f, Y0, X0 + Con * 0.5f + 3.0f, Y0, {}); }
                    }
                    // A metal door out, in a concourse's wall (the shops' side walls on the concourse).
                    if (Unit(Mix(g ^ 3)) < 0.04f && inChunk(X0 + Con, Y0 + Con + 3.0f))
                    {
                        layout.m_exits.push_back(ChunkLayout::Exit{ Point{ X0 + Con + 0.15f, Y0 + Con + 3.0f, 0.0f }, P, 0, 0.0f, 0.0f });
                    }
                    // The four shops.
                    for (int sx = 0; sx < 2; ++sx)
                    {
                        for (int sy = 0; sy < 2; ++sy)
                        {
                            const float x0 = X0 + Con + static_cast<float>(sx) * Shop, y0 = Y0 + Con + static_cast<float>(sy) * Shop;
                            const float x1 = x0 + Shop, y1 = y0 + Shop, mx = (x0 + x1) * 0.5f, my = (y0 + y1) * 0.5f;
                            const uint64_t s = Mix(g ^ (10 + sx * 2 + sy));
                            const bool south = sy == 0; // its front on this block's south concourse, or the next block's
                            const float fy = south ? y0 : y1;
                            // The front: the storefront model, solid either side of its doorway, wall above the band.
                            place(95, mx, fy, south ? Pi : 0.0f);
                            if (inChunk(mx, fy))
                            {
                                layout.m_blockers.push_back(Box{ mx - 3.6f, fy, 1.5f, 4.8f, 0.3f, 3.0f });
                                layout.m_blockers.push_back(Box{ mx + 3.6f, fy, 1.5f, 4.8f, 0.3f, 3.0f });
                            }
                            box(x0, fy - 0.15f, mx - 6.0f, fy + 0.15f, 0.0f, h);
                            box(mx + 6.0f, fy - 0.15f, x1, fy + 0.15f, 0.0f, h);
                            if (h > 3.0f) { box(mx - 6.0f, fy - 0.15f, mx + 6.0f, fy + 0.15f, 3.0f, h); }
                            // Its other walls; the acid has eaten through some of them.
                            const float hole = Unit(Mix(s ^ 1)) < 0.25f ? 2.0f + 2.0f * Unit(Mix(s ^ 2)) : 0.0f;
                            if (sx == 0) { wall(x0, y0, x0, y1, {}); }
                            wall(x1, y0, x1, y1, { { my + (Unit(Mix(s ^ 3)) - 0.5f) * 6.0f, hole } });
                            if (sy == 0) { wall(x0, y1, x1, y1, { { mx + (Unit(Mix(s ^ 4)) - 0.5f) * 6.0f, hole * 0.8f } }); }
                            // What it sold, left behind.
                            const float kind = Unit(Mix(s ^ 5));
                            const float facing = south ? 0.0f : Pi;
                            if (kind < 0.25f)
                            {
                                for (float rx = x0 + 2.5f; rx < x1 - 1.5f; rx += 2.5f)
                                {
                                    for (float ry = y0 + 3.0f; ry < y1 - 2.5f; ry += 3.0f) { if (Unit(Mix(s ^ static_cast<uint64_t>(rx * 9.0f + ry))) < 0.7f) { put("ClothesRack", rx, ry, 0.0f); } }
                                }
                                put("Mannequin", mx - 4.0f, south ? y0 + 1.5f : y1 - 1.5f, facing);
                                put("MannequinTorso", mx + 4.0f, south ? y0 + 1.5f : y1 - 1.5f, facing);
                            }
                            else if (kind < 0.5f)
                            {
                                for (float rx = x0 + 2.0f; rx < x1 - 1.0f; rx += 3.0f)
                                {
                                    for (float ry = y0 + 2.5f; ry < y1 - 2.0f; ry += 1.2f) { put(Unit(Mix(s ^ static_cast<uint64_t>(rx * 3.0f + ry * 5.0f))) < 0.5f ? "StoreShelf" : "SnackShelf", rx, ry, P); }
                                }
                                put("ShoppingCart", mx, south ? y0 + 1.2f : y1 - 1.2f, 0.7f);
                                put("CheckoutCounter", x1 - 2.0f, south ? y0 + 1.5f : y1 - 1.5f, facing);
                            }
                            else if (kind < 0.65f)
                            {
                                put("TvStack", x0 + 0.6f, my, -P);
                                put("FlatTvStand", x1 - 0.6f, my, P);
                                put("CrtMonitorPile", mx, south ? y1 - 0.6f : y0 + 0.6f, south ? Pi : 0.0f);
                                put("CheckoutCounter", mx, my, facing);
                            }
                            else
                            {
                                put("CardboardBoxes", x0 + 1.0f, south ? y1 - 1.0f : y0 + 1.0f, 0.0f);
                                put("FallenCeilingTiles", mx, my, Unit(Mix(s ^ 6)) * 6.28f);
                                put("ShelvingRack", x1 - 0.6f, my, P);
                            }
                            // Light (unless this one is dark), the acid, the steam, a window to the Frontrooms.
                            if (Unit(Mix(s ^ 7)) > 0.25f + 0.25f * far) { light(mx, my, 0.0f, Mix(s ^ 8)); }
                            if (Unit(Mix(s ^ 9)) < 0.5f)
                            {
                                const float ax = x0 + 2.5f + 8.0f * Unit(Mix(s ^ 10)), ay = y0 + 2.5f + 8.0f * Unit(Mix(s ^ 11));
                                place(96, ax, ay, Unit(Mix(s ^ 12)) * 6.28f);
                                if (inChunk(ax, ay)) { layout.m_water.push_back(Box{ ax, ay, 0.0f, 3.0f, 3.0f, 0.2f }); } // it burns to stand in
                                if (Unit(Mix(s ^ 13)) < 0.6f) { place(97, ax, ay, Unit(Mix(s ^ 14)) * 6.28f); }
                            }
                            if (Unit(Mix(s ^ 15)) < 0.22f)
                            {
                                const float wy = south ? y1 - 0.15f : y0 + 0.15f; // on the back wall, looking out
                                place(98, mx + (Unit(Mix(s ^ 16)) - 0.5f) * 6.0f, wy, south ? Pi : 0.0f);
                            }
                        }
                    }
                }
            }
        }

        // Level 43, the wiki's "Water World": an endless aquarium theme park, its zones one after another going north.
        // The park (y < 240): bright day, quiet, sidewalks on a 24 m grid that loop round, benches, lamp posts, bins,
        // food stands, restrooms, signposts pointing every way, swings and slides, now and then a broken Ferris wheel.
        // At y 240 the front of the domed main building, its way in every 96 m (at x 0 the ticket booth and the
        // revolving doors). The main building (240-480): dark aquarium rooms (tanks along the walls, Facelings' benches),
        // food courts, flickering lights, dripping water, litter; its far wall has a "Staff Only" door every 48 m. The
        // staff halls (480-720): narrow corridors of exposed pipes, mops and buckets, offices of broken computers. Then
        // Water World (y > 720): the building again, but every room flooded to the ceiling (you swim; you can breathe).
        // Kinds: 87 dome front, 88 ticket booth, 89 food stand, 90 restroom, 91 signpost, 92 Ferris wheel, 93 tank,
        // 94 pipe run; 71 revolving door; 0 tree.
        void BuildWaterWorld(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_decals.clear();
            layout.m_clutter.clear();
            layout.m_placed.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            layout.m_pools.clear();
            layout.m_water.clear();
            layout.m_walkables.clear();
            layout.m_roads.clear();
            layout.m_sidewalks.clear();
            layout.m_blockers.clear();
            layout.m_drips.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            const float h = settings.m_ceilingHeight, Pi = 3.1415927f, P = 1.5707963f;
            constexpr float Front = 240.0f, Staff = 480.0f, Flood = 720.0f;
            const float midY = (cy0 + cy1) * 0.5f;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            auto put = [&](const char* name, float x, float y, float yaw)
            {
                const int k = ClutterKind(name);
                if (k >= 0 && inChunk(x, y)) { layout.m_clutter.push_back(ChunkLayout::Clutter{ Point{ x, y, 0.0f }, yaw, k }); }
            };
            auto place = [&](int kind, float x, float y, float yaw)
            {
                if (inChunk(x, y)) { layout.m_placed.push_back({ Point{ x, y, 0.0f }, yaw, kind }); }
            };
            auto block = [&](float x, float y, float sx, float sy, float sz)
            {
                if (inChunk(x, y)) { layout.m_blockers.push_back(Box{ x, y, sz * 0.5f, sx, sy, sz }); }
            };
            // A straight wall with doorway gaps (centre, width), clipped to the chunk.
            auto wall = [&](float xa, float ya, float xb, float yb, std::initializer_list<std::pair<float, float>> gaps)
            {
                const bool alongX = std::fabs(yb - ya) < 1.0e-3f;
                const float fixed = alongX ? ya : xa;
                const float flo = alongX ? cy0 : cx0, fhi = alongX ? cy1 : cx1, lo = alongX ? cx0 : cy0, hi = alongX ? cx1 : cy1;
                if (fixed < flo || fixed >= fhi) { return; }
                std::vector<std::pair<float, float>> spans{ { alongX ? std::min(xa, xb) : std::min(ya, yb), alongX ? std::max(xa, xb) : std::max(ya, yb) } };
                for (const auto& g : gaps)
                {
                    std::vector<std::pair<float, float>> next;
                    for (const auto& sp : spans)
                    {
                        const float g0 = g.first - g.second * 0.5f, g1 = g.first + g.second * 0.5f;
                        if (g1 <= sp.first || g0 >= sp.second) { next.push_back(sp); continue; }
                        if (g0 > sp.first) { next.push_back({ sp.first, g0 }); }
                        if (g1 < sp.second) { next.push_back({ g1, sp.second }); }
                    }
                    spans.swap(next);
                }
                for (const auto& sp : spans)
                {
                    const float a = std::max(sp.first, lo), b = std::min(sp.second, hi);
                    if (b - a < 0.05f) { continue; }
                    const int pieces = static_cast<int>(std::ceil((b - a) / 2.0f - 1.0e-3f));
                    for (int i = 0; i < pieces; ++i)
                    {
                        const float p0 = a + (b - a) * static_cast<float>(i) / static_cast<float>(pieces);
                        const float p1 = a + (b - a) * static_cast<float>(i + 1) / static_cast<float>(pieces);
                        layout.m_walls.push_back(alongX ? Box{ (p0 + p1) * 0.5f, fixed, h * 0.5f, p1 - p0, 0.3f, h }
                                                        : Box{ fixed, (p0 + p1) * 0.5f, h * 0.5f, 0.3f, p1 - p0, h });
                    }
                }
            };
            auto lights = [&](float spacing, float dark, float flicker, int salt)
            {
                for (float x = std::floor(cx0 / spacing) * spacing + spacing * 0.5f; x < cx1; x += spacing)
                {
                    for (float y = std::floor(cy0 / spacing) * spacing + spacing * 0.5f; y < cy1; y += spacing)
                    {
                        if (!inChunk(x, y)) { continue; }
                        const float r = Unit(Hash(settings.m_seed, TagLight, static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), salt));
                        if (r < dark) { continue; }
                        layout.m_lights.push_back(Light{ Point{ x, y, h }, r < dark + flicker ? LightState::Flickering : LightState::Working });
                    }
                }
            };
            if (midY < Front)
            {
                // ---- The park: sidewalks 3 m wide on a 24 m grid; now and then a stretch is missing, so they loop.
                constexpr float G = 24.0f, Walk = 3.0f;
                for (int gx = static_cast<int>(std::floor(cx0 / G)); static_cast<float>(gx) * G < cx1; ++gx)
                {
                    for (int gy = static_cast<int>(std::floor(cy0 / G)); static_cast<float>(gy) * G < cy1; ++gy)
                    {
                        const float X = static_cast<float>(gx) * G, Y = static_cast<float>(gy) * G;
                        const uint64_t g = Hash(settings.m_seed, TagZone, gx, gy, 430);
                        const bool eastWalk = Unit(Mix(g ^ 1)) > 0.18f, northWalk = Unit(Mix(g ^ 2)) > 0.18f;
                        auto strip = [&](float x0, float y0, float x1, float y1)
                        {
                            x0 = std::max(x0, cx0); x1 = std::min(x1, cx1); y0 = std::max(y0, cy0); y1 = std::min(y1, std::min(cy1, Front - 1.0f));
                            if (x1 - x0 > 0.05f && y1 - y0 > 0.05f) { layout.m_sidewalks.push_back(Box{ (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, 0.012f, x1 - x0, y1 - y0, 0.02f }); }
                        };
                        strip(X - Walk * 0.5f, Y - Walk * 0.5f, X + Walk * 0.5f, Y + Walk * 0.5f); // the crossing
                        if (eastWalk) { strip(X + Walk * 0.5f, Y - Walk * 0.5f, X + G - Walk * 0.5f, Y + Walk * 0.5f); }
                        if (northWalk) { strip(X - Walk * 0.5f, Y + Walk * 0.5f, X + Walk * 0.5f, Y + G - Walk * 0.5f); }
                        if (Y + G > Front - 1.0f) { continue; }
                        // At the crossing: a signpost pointing every way, or a lamp.
                        if (Unit(Mix(g ^ 3)) < 0.35f) { place(91, X + 2.2f, Y + 2.2f, Unit(Mix(g ^ 4)) * 6.28f); block(X + 2.2f, Y + 2.2f, 0.3f, 0.3f, 3.0f); }
                        else { put("StreetLamp", X + 2.0f, Y + 2.0f, 0.0f); }
                        // Along the walks: benches and bins.
                        if (eastWalk && Unit(Mix(g ^ 5)) < 0.6f) { put("ParkBench", X + G * 0.5f, Y + Walk * 0.5f + 0.6f, Pi); put("PublicBin", X + G * 0.5f + 1.6f, Y + Walk * 0.5f + 0.5f, 0.0f); }
                        if (northWalk && Unit(Mix(g ^ 6)) < 0.5f) { put("ParkBench", X + Walk * 0.5f + 0.6f, Y + G * 0.5f, -P); }
                        if (eastWalk && Unit(Mix(g ^ 15)) < 0.3f) { put("StreetLamp", X + G * 0.5f + 4.0f, Y - Walk * 0.5f - 0.5f, 0.0f); }
                        // In the lawn between the walks: one thing, or a couple of trees.
                        const float lx = X + G * 0.5f, ly = Y + G * 0.5f;
                        const float roll = Unit(Mix(g ^ 7));
                        const float yaw = std::floor(Unit(Mix(g ^ 8)) * 4.0f) * P;
                        if (roll < 0.12f) { place(89, lx, ly, yaw); block(lx, ly, 4.0f, 4.0f, 2.5f); put("PlasticChair", lx + 2.5f, ly - 2.0f, 0.0f); }
                        else if (roll < 0.20f) { place(90, lx, ly, yaw); block(lx, ly, 6.2f, 6.2f, 3.0f); }
                        else if (roll < 0.30f) { put("SwingSet", lx, ly, yaw); put("PlaygroundSlide", lx + 5.0f, ly + 3.0f, yaw); }
                        else if (roll < 0.34f) { place(92, lx, ly, yaw); block(lx - 5.0f, ly, 1.0f, 3.0f, 6.0f); block(lx + 5.0f, ly, 1.0f, 3.0f, 6.0f); }
                        else if (roll < 0.40f) { put("InfoKiosk", lx, ly, yaw); }
                        else if (roll < 0.75f)
                        {
                            for (int k = 0; k < 2; ++k)
                            {
                                const float tx = lx + (Unit(Mix(g ^ (20 + k))) - 0.5f) * 14.0f, ty = ly + (Unit(Mix(g ^ (30 + k))) - 0.5f) * 14.0f;
                                place(10, tx, ty, Unit(Mix(g ^ (40 + k))) * 6.28f); // living park trees
                                block(tx, ty, 0.6f, 0.6f, 4.0f);
                            }
                        }
                    }
                }
                // The building's front: a dome front every 96 m, its way in at the middle.
                if (cy1 >= Front - 30.0f)
                {
                    for (int k = static_cast<int>(std::floor((cx0 - 48.0f) / 96.0f)); static_cast<float>(k) * 96.0f - 48.0f < cx1; ++k)
                    {
                        const float fx = static_cast<float>(k) * 96.0f;
                        place(87, fx, Front - 0.5f, 0.0f); // its front (and its sign) toward the park, the dome over the building
                        for (float seg = -48.0f; seg < 48.0f; seg += 4.0f)
                        {
                            if (seg + 4.0f > -2.2f && seg < 2.2f) { continue; }
                            const float bx = fx + seg + 2.0f;
                            if (inChunk(bx, Front - 0.5f)) { layout.m_blockers.push_back(Box{ bx, Front - 0.5f, 4.5f, 4.0f, 1.0f, 9.0f }); }
                        }
                        if (k == 0)
                        {
                            place(88, -5.5f, Front - 4.0f, 0.0f);
                            block(-5.5f, Front - 4.0f, 2.4f, 2.0f, 2.2f);
                            put("Turnstile", 0.0f, Front - 3.0f, 0.0f);
                        }
                        place(71, fx, Front - 0.5f, 0.0f); // the spinning doors in the way in
                    }
                }
                return;
            }
            // ---- Indoors from here on: under a roof, on tile.
            layout.m_roofed = true;
            layout.m_roads.push_back(Box{ (cx0 + cx1) * 0.5f, (cy0 + cy1) * 0.5f, 0.012f, cx1 - cx0, cy1 - cy0, 0.02f });
            const bool flooded = midY > Flood;
            if (midY < Staff || flooded)
            {
                // ---- The main building (and, flooded, Water World): rooms on a 24 m grid, doorways between.
                constexpr float R = 24.0f;
                for (int rx = static_cast<int>(std::floor(cx0 / R)); static_cast<float>(rx) * R < cx1; ++rx)
                {
                    for (int ry = static_cast<int>(std::floor(cy0 / R)); static_cast<float>(ry) * R < cy1; ++ry)
                    {
                        const float X = static_cast<float>(rx) * R, Y = static_cast<float>(ry) * R;
                        const uint64_t g = Hash(settings.m_seed, TagZone, rx, ry, flooded ? 432 : 431);
                        const float dw = 4.0f + 6.0f * Unit(Mix(g ^ 1)), ds = 4.0f + 6.0f * Unit(Mix(g ^ 2));
                        wall(X, Y, X, Y + R, { { Y + R * 0.5f, dw } });
                        if (Y > Front + 1.0f) { wall(X, Y, X + R, Y, { { X + R * 0.5f, ds } }); }
                        const bool aquarium = Unit(g) < 0.62f;
                        if (aquarium)
                        {
                            // Tanks along the walls (the glass facing in), benches in the middle to sit and watch.
                            for (int side = 0; side < 4; ++side)
                            {
                                for (int k = 0; k < 2; ++k)
                                {
                                    const float t = (k == 0 ? 6.0f : 18.0f);
                                    if (Unit(Mix(g ^ (10 + side * 2 + k))) < 0.2f) { continue; }
                                    const float yaw = side == 0 ? -P : side == 1 ? P : side == 2 ? Pi : 0.0f;
                                    const float tx = side == 0 ? X + 0.3f : side == 1 ? X + R - 0.3f : X + t;
                                    const float ty = side == 0 || side == 1 ? Y + t : (side == 2 ? Y + 0.3f : Y + R - 0.3f);
                                    if (side == 2 && Y <= Front + 1.0f) { continue; }
                                    place(93, tx, ty, yaw);
                                    const bool alongX = side >= 2;
                                    const float bx = side == 0 ? tx + 0.8f : side == 1 ? tx - 0.8f : tx;
                                    const float by = side == 2 ? ty + 0.8f : side == 3 ? ty - 0.8f : ty;
                                    block(bx, by, alongX ? 8.4f : 1.7f, alongX ? 1.7f : 8.4f, 3.8f);
                                }
                            }
                            put("ParkBench", X + R * 0.5f - 2.0f, Y + R * 0.5f, 0.0f);
                            put("ParkBench", X + R * 0.5f + 2.0f, Y + R * 0.5f, Pi);
                            if (Unit(Mix(g ^ 30)) < 0.5f) { put("Aquarium", X + R * 0.5f, Y + R * 0.5f + 4.0f, 0.0f); }
                        }
                        else
                        {
                            // A food court: tables and chairs, counters along one wall, vending machines.
                            for (float tx = X + 5.0f; tx < X + R - 3.0f; tx += 4.5f)
                            {
                                for (float ty = Y + 5.0f; ty < Y + R - 6.0f; ty += 4.5f)
                                {
                                    const uint64_t c = Mix(g ^ static_cast<uint64_t>(tx * 7.0f + ty * 13.0f));
                                    put("RoundTable", tx, ty, 0.0f);
                                    if (Unit(c) < 0.8f) { put("PlasticChair", tx - 0.8f, ty, -P); }
                                    if (Unit(Mix(c ^ 1)) < 0.8f) { put("PlasticChair", tx + 0.8f, ty, P); }
                                    if (Unit(Mix(c ^ 2)) < 0.15f) { put("TrashBags", tx, ty + 1.4f, 0.0f); }
                                }
                            }
                            for (float cx = X + 4.0f; cx < X + R - 4.0f; cx += 1.2f) { put("KitchenCounter", cx, Y + R - 0.6f, Pi); }
                            put("VendingMachine", X + 0.6f, Y + 4.0f, -P);
                            put("VendingMachine", X + 0.6f, Y + 6.0f, -P);
                            if (Unit(Mix(g ^ 31)) < 0.4f) { put("ArcadeCabinet", X + 0.6f, Y + 9.0f, -P); }
                        }
                        // Litter, a wet-floor sign, water dripping from the ceiling.
                        if (Unit(Mix(g ^ 40)) < 0.5f) { put("Papers", X + 3.0f + 18.0f * Unit(Mix(g ^ 41)), Y + 3.0f + 18.0f * Unit(Mix(g ^ 42)), 0.0f); }
                        if (Unit(Mix(g ^ 43)) < 0.3f) { put("WetFloorSign", X + 3.0f + 18.0f * Unit(Mix(g ^ 44)), Y + 3.0f + 18.0f * Unit(Mix(g ^ 45)), 0.0f); }
                        if (!flooded)
                        {
                            for (int k = 0; k < 3; ++k)
                            {
                                const float dx = X + 3.0f + 18.0f * Unit(Mix(g ^ (50 + k))), dy = Y + 3.0f + 18.0f * Unit(Mix(g ^ (60 + k)));
                                if (inChunk(dx, dy)) { layout.m_drips.push_back(ChunkLayout::Drip{ dx, dy, h - 0.02f, 0.0f, 1.5f + 2.5f * Unit(Mix(g ^ (70 + k))), Unit(Mix(g ^ (80 + k))) * 3.0f }); }
                            }
                        }
                    }
                }
                lights(6.0f, flooded ? 0.35f : 0.45f, 0.25f, flooded ? 433 : 434); // most of the power is off
                // The main building's far wall: a "Staff Only" door every 48 m.
                if (!flooded) { wall(cx0, Staff, cx1, Staff, { { std::floor(cx0 / 48.0f) * 48.0f + 24.0f, 1.2f }, { std::floor(cx0 / 48.0f) * 48.0f + 72.0f, 1.2f } }); }
                if (flooded)
                {
                    // Water World: every room flooded to the ceiling.
                    layout.m_water.push_back(Box{ (cx0 + cx1) * 0.5f, (cy0 + cy1) * 0.5f, (h - 1.0f) * 0.5f - 0.05f, cx1 - cx0, cy1 - cy0, h - 1.1f }); // to a hand's breadth of air under the ceiling, so a swimmer's head stays inside
                }
                return;
            }
            // ---- The staff halls: 3 m corridors on an 8 m grid, rooms between (now and then an office).
            constexpr float S = 8.0f, C = 3.0f;
            for (int sx = static_cast<int>(std::floor(cx0 / S)); static_cast<float>(sx) * S < cx1; ++sx)
            {
                for (int sy = static_cast<int>(std::floor(cy0 / S)); static_cast<float>(sy) * S < cy1; ++sy)
                {
                    const float X = static_cast<float>(sx) * S, Y = static_cast<float>(sy) * S;
                    const uint64_t g = Hash(settings.m_seed, TagZone, sx, sy, 435);
                    const bool office = Unit(g) < 0.22f;
                    // The block between the corridors: solid, or an office with a doorway onto the corridor.
                    const float bx0 = X + C, by0 = Y + C, bx1 = X + S, by1 = Y + S;
                    if (!office)
                    {
                        if (inChunk((bx0 + bx1) * 0.5f, (by0 + by1) * 0.5f)) { layout.m_walls.push_back(Box{ (bx0 + bx1) * 0.5f, (by0 + by1) * 0.5f, h * 0.5f, bx1 - bx0, by1 - by0, h }); }
                        // pipes along the corridor sides of it
                        place(94, (bx0 + bx1) * 0.5f, by0 - 0.02f, Pi);
                        if (Unit(Mix(g ^ 1)) < 0.5f) { place(94, bx0 - 0.02f, (by0 + by1) * 0.5f, P); }
                    }
                    else
                    {
                        wall(bx0, by0, bx1, by0, { { bx0 + 2.5f, 1.1f } });
                        wall(bx0, by1, bx1, by1, {});
                        wall(bx0, by0, bx0, by1, {});
                        wall(bx1, by0, bx1, by1, {});
                        put("OfficeDesk", bx0 + 2.5f, by1 - 0.6f, Pi);
                        put(Unit(Mix(g ^ 2)) < 0.6f ? "CrtMonitorPile" : "FilingCabinet", bx1 - 0.6f, by0 + 2.5f, P);
                        put("OfficeChair", bx0 + 2.5f, by1 - 1.5f, 0.0f);
                        put("FlatMonitor", bx0 + 2.5f, by1 - 0.6f, Pi);
                    }
                    const uint64_t c = Mix(g ^ 3);
                    if (Unit(c) < 0.18f) { put("MopBucket", X + 1.5f, Y + 1.0f, 0.0f); }
                    if (Unit(Mix(c ^ 1)) < 0.12f) { put("WetFloorSign", X + 1.0f, Y + 1.8f, 0.0f); }
                    if (Unit(Mix(c ^ 2)) < 0.1f) { put("ValveManifold", X + C - 0.3f, Y + 1.5f, P); }
                }
            }
            lights(8.0f, 0.2f, 0.3f, 436);
        }

        // Level 42, the wiki's "a place of interest" (a page left unfinished): a dull violet tint over everything with
        // no source, a huge mass low in the sky (EndlessLevelComponent). In the middle, plains of dried grass with big
        // grey pillars hanging tilted in the air out of reach, and irregular buildings grown into each other like
        // branches; round them an abyss with no floor, islands standing on basalt spires over it (fall and you're
        // somewhere else); a foggy black pier running out across it; then a black, oily ocean whose whirlpools never
        // stop; far out, the crater's rim of mountains. Kinds: 80-82 hanging pillars, 83 spire island, 84 stacked
        // buildings, 85 black pier, 86 whirlpool; 7 dry grass, 44 mountain.
        void BuildPlaceOfInterest(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_decals.clear();
            layout.m_clutter.clear();
            layout.m_placed.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            layout.m_pools.clear();
            layout.m_water.clear();
            layout.m_walkables.clear();
            layout.m_roads.clear();
            layout.m_sidewalks.clear();
            layout.m_caustics.clear();
            layout.m_blockers.clear();
            layout.m_drips.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            constexpr float Patch = 4.0f, Surface = -0.06f, Plains = 150.0f, Sea = 380.0f, Rim = 760.0f, PierHalf = 1.5f;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            auto clip = [&](float& x0, float& y0, float& x1, float& y1)
            {
                x0 = std::max(x0, cx0); x1 = std::min(x1, cx1); y0 = std::max(y0, cy0); y1 = std::min(y1, cy1);
                return x1 - x0 > 0.01f && y1 - y0 > 0.01f;
            };
            auto floorRect = [&](float x0, float y0, float x1, float y1, float zTop, float thick)
            {
                if (!clip(x0, y0, x1, y1)) { return; }
                const Box b{ (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, zTop - thick * 0.5f, x1 - x0, y1 - y0, thick };
                layout.m_floorParts.push_back(b);
                layout.m_walkables.push_back(b);
            };
            auto place = [&](int kind, float x, float y, float z, float yaw)
            {
                if (inChunk(x, y)) { layout.m_placed.push_back({ Point{ x, y, z }, yaw, kind }); }
            };
            auto ragged = [&](float x, float y, float r) { const float a = std::atan2(y, x); return r + 0.06f * r * std::sin(3.0f * a + 0.8f) + 0.03f * r * std::sin(7.0f * a + 2.0f); };
            auto onPier = [&](float x, float y) { return std::fabs(x) < PierHalf + 0.5f && y > Plains - 20.0f && y < Sea + 8.0f; };
            // Something to stand for the floor in a chunk that is all abyss (so the level's own floor isn't drawn).
            layout.m_floorParts.push_back(Box{ (cx0 + cx1) * 0.5f, (cy0 + cy1) * 0.5f, -400.0f, 0.1f, 0.1f, 0.05f });
            // The islands' spires: a jittered 12 m grid over the abyss.
            struct Isle { float x, y; };
            std::vector<Isle> isles;
            for (int gx = static_cast<int>(std::floor(cx0 / 12.0f)) - 1; static_cast<float>(gx) * 12.0f < cx1 + 12.0f; ++gx)
            {
                for (int gy = static_cast<int>(std::floor(cy0 / 12.0f)) - 1; static_cast<float>(gy) * 12.0f < cy1 + 12.0f; ++gy)
                {
                    const uint64_t h = Hash(settings.m_seed, TagZone, gx, gy, 420);
                    const float x = (static_cast<float>(gx) + 0.3f + 0.4f * Unit(Mix(h ^ 1))) * 12.0f;
                    const float y = (static_cast<float>(gy) + 0.3f + 0.4f * Unit(Mix(h ^ 2))) * 12.0f;
                    const float r = std::hypot(x, y);
                    if (Unit(h) < 0.5f && r > ragged(x, y, Plains) + 10.0f && r < ragged(x, y, Sea) - 10.0f && !onPier(x, y))
                    {
                        isles.push_back({ x, y });
                        if (inChunk(x, y))
                        {
                            place(83, x, y, 0.0f, Unit(Mix(h ^ 3)) * 6.28f);
                            layout.m_walkables.push_back(Box{ x, y, -0.15f, 9.0f, 9.0f, 0.3f });
                            if (Unit(Mix(h ^ 4)) < 0.12f) { place(84, x, y, 0.0f, Unit(Mix(h ^ 5)) * 6.28f); layout.m_blockers.push_back(Box{ x, y, 4.0f, 5.0f, 5.0f, 8.0f }); }
                            else if (Unit(Mix(h ^ 6)) < 0.5f) { place(7, x + 1.5f, y - 1.0f, 0.0f, Unit(Mix(h ^ 7)) * 6.28f); }
                        }
                    }
                }
            }
            auto onIsle = [&](float x, float y)
            {
                for (const Isle& i : isles) { if (std::fabs(i.x - x) < 6.5f && std::fabs(i.y - y) < 6.5f) { return true; } }
                return false;
            };
            // The ground, patch by patch: plains, abyss, ocean, the rim.
            for (int px = static_cast<int>(std::floor(cx0 / Patch)); static_cast<float>(px) * Patch < cx1; ++px)
            {
                for (int py = static_cast<int>(std::floor(cy0 / Patch)); static_cast<float>(py) * Patch < cy1; ++py)
                {
                    const float x0 = static_cast<float>(px) * Patch, y0 = static_cast<float>(py) * Patch;
                    const float x = x0 + Patch * 0.5f, y = y0 + Patch * 0.5f;
                    const float r = std::hypot(x, y);
                    const uint64_t h = Hash(settings.m_seed, TagProp, px, py, 421);
                    if (r < ragged(x, y, Plains) || r > ragged(x, y, Rim))
                    {
                        floorRect(x0, y0, x0 + Patch, y0 + Patch, 0.0f, 0.3f);
                        if (r < Plains && Unit(h) < 0.05f) { place(7, x, y, 0.0f, Unit(Mix(h ^ 1)) * 6.28f); }
                        continue;
                    }
                    if (r < ragged(x, y, Sea))
                    {
                        // The abyss: no floor. Fall in, and past 12 m down you're somewhere else.
                        if (!onIsle(x, y) && !onPier(x, y) && inChunk(x, y))
                        {
                            layout.m_exits.push_back(ChunkLayout::Exit{ Point{ x, y, 0.0f }, 0.0f, 3, Patch * 0.5f, Patch * 0.5f });
                        }
                        continue;
                    }
                    // The ocean: thick, black, iridescent, 12 m deep; its whirlpools turn and turn.
                    floorRect(x0, y0, x0 + Patch, y0 + Patch, -12.0f, 0.3f);
                    float wx0 = x0, wy0 = y0, wx1 = x0 + Patch, wy1 = y0 + Patch;
                    if (clip(wx0, wy0, wx1, wy1))
                    {
                        const float mx = (wx0 + wx1) * 0.5f, my = (wy0 + wy1) * 0.5f, sx = wx1 - wx0, sy = wy1 - wy0;
                        layout.m_water.push_back(Box{ mx, my, (-12.0f + Surface) * 0.5f, sx, sy, Surface + 12.0f });
                        layout.m_pools.push_back(Box{ mx, my, -0.05f, sx, sy, 0.01f });
                        layout.m_sidewalks.push_back(Box{ mx, my, -1.6f, sx, sy, 0.01f });
                    }
                    if (r > Sea + 30.0f && Unit(Mix(h ^ 9)) < 0.0035f) { place(86, x, y, -0.04f, Unit(Mix(h ^ 10)) * 6.28f); }
                }
            }
            // The hanging pillars over the plains, out of reach (40 m squares).
            for (int gx = static_cast<int>(std::floor(cx0 / 40.0f)); static_cast<float>(gx) * 40.0f < cx1; ++gx)
            {
                for (int gy = static_cast<int>(std::floor(cy0 / 40.0f)); static_cast<float>(gy) * 40.0f < cy1; ++gy)
                {
                    const uint64_t h = Hash(settings.m_seed, TagZone, gx, gy, 422);
                    const float x = (static_cast<float>(gx) + Unit(Mix(h ^ 1))) * 40.0f, y = (static_cast<float>(gy) + Unit(Mix(h ^ 2))) * 40.0f;
                    if (Unit(h) < 0.55f && std::hypot(x, y) < Plains + 60.0f)
                    {
                        place(80 + static_cast<int>(Mix(h ^ 3) % 3ull), x, y, 26.0f + 30.0f * Unit(Mix(h ^ 4)), Unit(Mix(h ^ 5)) * 6.28f); // their low ends still well out of reach
                    }
                    if (Unit(Mix(h ^ 6)) < 0.25f && std::hypot(x, y) < Plains - 15.0f && std::hypot(x, y) > 14.0f)
                    {
                        const float bx = (static_cast<float>(gx) + 0.5f) * 40.0f, by = (static_cast<float>(gy) + 0.5f) * 40.0f;
                        if (inChunk(bx, by) && std::fabs(bx) > 4.0f)
                        {
                            place(84, bx, by, 0.0f, Unit(Mix(h ^ 7)) * 6.28f);
                            layout.m_blockers.push_back(Box{ bx, by, 4.0f, 6.0f, 6.0f, 8.0f });
                        }
                    }
                }
            }
            // The black pier: north from the plains, across the abyss, to the ocean.
            for (float py = Plains - 20.0f; py < Sea + 8.0f; py += 24.0f)
            {
                place(85, 0.0f, py, 0.0f, 0.0f);
                float d0 = -PierHalf, d1 = py, d2 = PierHalf, d3 = py + 24.0f;
                if (clip(d0, d1, d2, d3)) { layout.m_walkables.push_back(Box{ 0.0f, (d1 + d3) * 0.5f, -0.06f, d2 - d0, d3 - d1, 0.12f }); }
            }
            // The crater's rim: a ring of mountains.
            for (int k = 0; k < 90; ++k)
            {
                const float a = static_cast<float>(k) / 90.0f * 6.2831853f;
                const uint64_t h = Hash(settings.m_seed, TagZone, k, 1, 423);
                if (Unit(h) < 0.12f) { continue; } // a valley-like gap
                const float r = Rim + 60.0f + 50.0f * Unit(Mix(h ^ 1));
                place(44, std::cos(a) * r, std::sin(a) * r, 0.0f, Unit(Mix(h ^ 2)) * 6.28f);
            }
        }

        // Level 41, the wiki's "The Black Lake": a bubbling, oozing, burning pit of asphalt tar, round, in a desert of
        // charcoal-black sand under a grey fog that hides most of it. The sand has nothing on it but animal bones and
        // dead bushes now and then; you come in on a dead-end pier that runs straight out over the tar. Telegraph poles
        // and a line of power pylons stride on across the lake and the desert; drowned houses' roofs poke up out of the
        // tar; patches of it burn. The tar: wading-deep for 14 m off the shore, then 12 m down; it burns you while you're
        // in it (EndlessLevelComponent). Kinds: 74 telegraph pole, 75 pylon, 76 sunken roof, 77 pier, 78 dead bush,
        // 79 burning tar; 22 bones, 40 rocks.
        void BuildBlackLake(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_decals.clear();
            layout.m_clutter.clear();
            layout.m_placed.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            layout.m_pools.clear();
            layout.m_water.clear();
            layout.m_walkables.clear();
            layout.m_roads.clear();
            layout.m_sidewalks.clear();
            layout.m_caustics.clear();
            layout.m_blockers.clear();
            layout.m_drips.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            constexpr float Patch = 4.0f, Surface = -0.06f, LakeY = 330.0f;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            auto clip = [&](float& x0, float& y0, float& x1, float& y1)
            {
                x0 = std::max(x0, cx0); x1 = std::min(x1, cx1); y0 = std::max(y0, cy0); y1 = std::min(y1, cy1);
                return x1 - x0 > 0.01f && y1 - y0 > 0.01f;
            };
            auto floorRect = [&](float x0, float y0, float x1, float y1, float zTop, float thick)
            {
                if (!clip(x0, y0, x1, y1)) { return; }
                const Box b{ (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, zTop - thick * 0.5f, x1 - x0, y1 - y0, thick };
                layout.m_floorParts.push_back(b);
                layout.m_walkables.push_back(b);
            };
            auto place = [&](int kind, float x, float y, float z, float yaw)
            {
                if (inChunk(x, y)) { layout.m_placed.push_back({ Point{ x, y, z }, yaw, kind }); }
            };
            // How far inside the lake a point is (< 0 on the sand): a round lake, 300 m across the middle, ragged.
            auto inside = [&](float x, float y)
            {
                const float dx = x, dy = y - LakeY;
                const float a = std::atan2(dy, dx);
                const float r = 300.0f + 14.0f * std::sin(3.0f * a + 1.1f) + 7.0f * std::sin(8.0f * a + 0.4f);
                return r - std::hypot(dx, dy);
            };
            // The ground and the tar, patch by patch.
            for (int px = static_cast<int>(std::floor(cx0 / Patch)); static_cast<float>(px) * Patch < cx1; ++px)
            {
                for (int py = static_cast<int>(std::floor(cy0 / Patch)); static_cast<float>(py) * Patch < cy1; ++py)
                {
                    const float x0 = static_cast<float>(px) * Patch, y0 = static_cast<float>(py) * Patch;
                    const float x = x0 + Patch * 0.5f, y = y0 + Patch * 0.5f;
                    const float in = inside(x, y);
                    const uint64_t h = Hash(settings.m_seed, TagProp, px, py, 410);
                    auto jitter = [&](uint64_t salt) { return (Unit(Mix(h ^ salt)) - 0.5f) * Patch * 0.8f; };
                    if (in < 0.0f)
                    {
                        floorRect(x0, y0, x0 + Patch, y0 + Patch, 0.0f, 0.3f);
                        // The charcoal desert: bones, dead bushes, a rock now and then; nothing else.
                        if (Unit(Mix(h ^ 1)) < 0.025f) { place(78, x + jitter(2), y + jitter(3), 0.0f, Unit(Mix(h ^ 4)) * 6.28f); }
                        if (Unit(Mix(h ^ 5)) < 0.006f) { place(22, x + jitter(6), y + jitter(7), 0.0f, Unit(Mix(h ^ 8)) * 6.28f); }
                        if (Unit(Mix(h ^ 9)) < 0.004f) { place(40, x + jitter(10), y + jitter(11), 0.0f, Unit(Mix(h ^ 12)) * 6.28f); }
                        continue;
                    }
                    // The tar: wading-deep off the shore, then the bottom drops away.
                    const float depth = in < 14.0f ? 0.7f : 12.0f;
                    floorRect(x0, y0, x0 + Patch, y0 + Patch, -depth, 0.3f);
                    float wx0 = x0, wy0 = y0, wx1 = x0 + Patch, wy1 = y0 + Patch;
                    if (clip(wx0, wy0, wx1, wy1))
                    {
                        const float mx = (wx0 + wx1) * 0.5f, my = (wy0 + wy1) * 0.5f, sx = wx1 - wx0, sy = wy1 - wy0;
                        layout.m_water.push_back(Box{ mx, my, (-depth + Surface) * 0.5f, sx, sy, Surface + depth });
                        layout.m_pools.push_back(Box{ mx, my, -0.05f, sx, sy, 0.01f });
                        layout.m_sidewalks.push_back(Box{ mx, my, -std::min(depth, 1.6f) + 0.02f, sx, sy, 0.01f }); // black below
                    }
                    // Patches of it burning.
                    if (in > 6.0f && Unit(Mix(h ^ 20)) < 0.009f) { place(79, x + jitter(21), y + jitter(22), -0.05f, Unit(Mix(h ^ 23)) * 6.28f); }
                }
            }
            // Sunken houses, a roof every so often out in the deep tar (32 m squares), solid to swim round.
            for (int bx = static_cast<int>(std::floor(cx0 / 32.0f)); static_cast<float>(bx) * 32.0f < cx1; ++bx)
            {
                for (int by = static_cast<int>(std::floor(cy0 / 32.0f)); static_cast<float>(by) * 32.0f < cy1; ++by)
                {
                    const uint64_t h = Hash(settings.m_seed, TagZone, bx, by, 411);
                    const float x = (static_cast<float>(bx) + 0.2f + 0.6f * Unit(Mix(h ^ 1))) * 32.0f;
                    const float y = (static_cast<float>(by) + 0.2f + 0.6f * Unit(Mix(h ^ 2))) * 32.0f;
                    if (Unit(h) < 0.16f && inside(x, y) > 25.0f && inChunk(x, y))
                    {
                        const bool turned = Unit(Mix(h ^ 3)) < 0.5f;
                        place(76, x, y, Unit(Mix(h ^ 4)) * 0.4f - 0.3f, turned ? 1.5707963f : 0.0f);
                        layout.m_blockers.push_back(turned ? Box{ x, y, 0.5f, 10.4f, 9.2f, 4.0f } : Box{ x, y, 0.5f, 9.2f, 10.4f, 4.0f });
                    }
                }
            }
            // Telegraph poles: lines running north-south every 110 m, a pole every 32 m, over sand and tar alike.
            for (int lx = static_cast<int>(std::floor(cx0 / 110.0f)) - 1; static_cast<float>(lx) * 110.0f < cx1 + 110.0f; ++lx)
            {
                const float x = static_cast<float>(lx) * 110.0f + 37.0f;
                for (int k = static_cast<int>(std::floor(cy0 / 32.0f)); static_cast<float>(k) * 32.0f < cy1; ++k)
                {
                    const uint64_t h = Hash(settings.m_seed, TagProp, lx, k, 412);
                    const float px = x + (Unit(h) - 0.5f) * 3.0f, py = static_cast<float>(k) * 32.0f + 8.0f;
                    if (Unit(Mix(h ^ 1)) < 0.08f || !inChunk(px, py)) { continue; } // one fallen, gone
                    place(74, px, py, 0.0f, (Unit(Mix(h ^ 2)) - 0.5f) * 0.2f);
                    layout.m_blockers.push_back(Box{ px, py, 4.0f, 0.4f, 0.4f, 8.0f });
                }
            }
            // The power line: pylons 90 m apart on an east-west line straight across the lake's middle.
            for (int k = static_cast<int>(std::floor(cx0 / 90.0f)); static_cast<float>(k) * 90.0f < cx1; ++k)
            {
                const float px = static_cast<float>(k) * 90.0f + 20.0f, py = LakeY - 40.0f;
                if (!inChunk(px, py)) { continue; }
                place(75, px, py, 0.0f, 0.0f);
                for (float sx : { -3.4f, 3.4f })
                {
                    for (float sy : { -3.4f, 3.4f }) { layout.m_blockers.push_back(Box{ px + sx, py + sy, 2.0f, 0.5f, 0.5f, 4.0f }); }
                }
            }
            // Piers: the dead-end one you come in on, running north out over the tar; others round the shore.
            auto pier = [&](float x, float y, int dir)
            {
                // dir 0: runs north (+Y), 1 east, 2 south, 3 west; its deck is 2.4 m wide, 20 m long, at 0.2 m
                static const float yaw[4] = { 0.0f, -1.5707963f, 3.1415927f, 1.5707963f };
                const float ex = dir == 1 ? 1.0f : dir == 3 ? -1.0f : 0.0f, ey = dir == 0 ? 1.0f : dir == 2 ? -1.0f : 0.0f;
                place(77, x, y, -0.7f, yaw[dir]);
                const float mx = x + ex * 10.0f, my = y + ey * 10.0f;
                Box deck = ex != 0.0f ? Box{ mx, my, 0.175f, 20.0f, 2.4f, 0.05f } : Box{ mx, my, 0.175f, 2.4f, 20.0f, 0.05f };
                float d0 = deck.m_cx - deck.m_sx * 0.5f, d1 = deck.m_cy - deck.m_sy * 0.5f, d2 = deck.m_cx + deck.m_sx * 0.5f, d3 = deck.m_cy + deck.m_sy * 0.5f;
                if (clip(d0, d1, d2, d3)) { layout.m_walkables.push_back(Box{ (d0 + d2) * 0.5f, (d1 + d3) * 0.5f, 0.175f, d2 - d0, d3 - d1, 0.05f }); }
            };
            {
                const Point spawn = SpawnPoint(settings); // the lake's south shore is about 17 m north of it
                pier(spawn.m_x, spawn.m_y + 14.0f, 0);
            }
            for (int k = 0; k < 24; ++k)
            {
                const uint64_t h = Hash(settings.m_seed, TagZone, k, 0, 413);
                const float a = static_cast<float>(k) / 24.0f * 6.2831853f + (Unit(h) - 0.5f) * 0.2f;
                if (std::fabs(a - 4.712389f) < 0.3f) { continue; } // not by the one you come in on
                const float r = 300.0f + 14.0f * std::sin(3.0f * a + 1.1f) + 7.0f * std::sin(8.0f * a + 0.4f) + 10.0f;
                const float x = std::cos(a) * r, y = LakeY + std::sin(a) * r;
                // pointing at the lake, the nearest of the four ways
                const float tx = -std::cos(a), ty = -std::sin(a);
                const int dir = std::fabs(tx) > std::fabs(ty) ? (tx > 0.0f ? 1 : 3) : (ty > 0.0f ? 0 : 2);
                pier(x, y, dir);
            }
        }

        // Level 40, the wiki's "Roller Rockin' Pizza!": a seemingly endless 1980s arcade. Dark blue neon carpet, concrete
        // walls painted with planets, stars and rockets (the catalog's surfaces). World space: 48 m blocks, each edge
        // with an 8 m opening of its own (so the blocks always join up). Most blocks are arcade halls: banks of cabinets
        // back to back, pinball tables down the middle, claw machines, jukeboxes and vending machines round the walls,
        // neon signs. Now and then a party room (the pizza counter with its glowing green sauce, party tables, balloons),
        // a bowling alley (16 lanes), the back of house (the reception desk, an office hallway with the restrooms and the
        // "Employees Only" door to the break room, the stockroom and the pantry: a dead end; the break room's EXIT door
        // goes to Level 0), and rarely the exit hall, its revolving door out to Level 9, 10 or 11. Kinds: 69 bowling
        // lane, 70 ball return, 71 revolving door, 72 pizza counter, 73 neon planet sign.
        void BuildPizzaArcade(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_clutter.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            layout.m_placed.clear();
            layout.m_walkables.clear();
            layout.m_blockers.clear();
            layout.m_decals.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            const float h = settings.m_ceilingHeight, Pi = 3.1415927f, P = 1.5707963f;
            constexpr float B = 48.0f, Gap = 8.0f;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            // A straight wall (along X or Y) with optional doorway gaps (centre, width) in it.
            auto wall = [&](float xa, float ya, float xb, float yb, std::initializer_list<std::pair<float, float>> gaps)
            {
                const bool alongX = std::fabs(yb - ya) < 1.0e-3f;
                const float fixed = alongX ? ya : xa;
                const float flo = alongX ? cy0 : cx0, fhi = alongX ? cy1 : cx1, lo = alongX ? cx0 : cy0, hi = alongX ? cx1 : cy1;
                if (fixed < flo || fixed >= fhi) { return; }
                std::vector<std::pair<float, float>> spans{ { alongX ? std::min(xa, xb) : std::min(ya, yb), alongX ? std::max(xa, xb) : std::max(ya, yb) } };
                for (const auto& g : gaps)
                {
                    std::vector<std::pair<float, float>> next;
                    for (const auto& sp : spans)
                    {
                        const float g0 = g.first - g.second * 0.5f, g1 = g.first + g.second * 0.5f;
                        if (g1 <= sp.first || g0 >= sp.second) { next.push_back(sp); continue; }
                        if (g0 > sp.first) { next.push_back({ sp.first, g0 }); }
                        if (g1 < sp.second) { next.push_back({ g1, sp.second }); }
                    }
                    spans.swap(next);
                }
                for (const auto& sp : spans)
                {
                    const float a = std::max(sp.first, lo), b = std::min(sp.second, hi);
                    if (b - a < 0.05f) { continue; }
                    const int pieces = static_cast<int>(std::ceil((b - a) / 2.0f - 1.0e-3f));
                    for (int i = 0; i < pieces; ++i)
                    {
                        const float p0 = a + (b - a) * static_cast<float>(i) / static_cast<float>(pieces);
                        const float p1 = a + (b - a) * static_cast<float>(i + 1) / static_cast<float>(pieces);
                        layout.m_walls.push_back(alongX ? Box{ (p0 + p1) * 0.5f, fixed, h * 0.5f, p1 - p0, 0.3f, h }
                                                        : Box{ fixed, (p0 + p1) * 0.5f, h * 0.5f, 0.3f, p1 - p0, h });
                    }
                }
            };
            auto put = [&](const char* name, float x, float y, float yaw)
            {
                const int k = ClutterKind(name);
                if (k >= 0 && inChunk(x, y)) { layout.m_clutter.push_back(ChunkLayout::Clutter{ Point{ x, y, 0.0f }, yaw, k }); }
            };
            auto place = [&](int kind, float x, float y, float yaw, const Box& solid)
            {
                if (!inChunk(x, y)) { return; }
                layout.m_placed.push_back({ Point{ x, y, 0.0f }, yaw, kind });
                if (solid.m_sx > 0.0f) { layout.m_blockers.push_back(solid); }
            };
            auto light = [&](float x, float y, uint64_t hsh)
            {
                if (!inChunk(x, y)) { return; }
                const float r = Unit(hsh);
                if (r < 0.05f) { return; }
                layout.m_lights.push_back(Light{ Point{ x, y, h }, r < 0.15f ? LightState::Flickering : LightState::Working });
            };
            // Where a block edge's opening is: the west edge of block (i, j) (vertical) or its south edge.
            auto opening = [&](int i, int j, bool vertical) { return 12.0f + 24.0f * Unit(Hash(settings.m_seed, TagZone, i, j, vertical ? 401 : 402)); };
            enum { Lane = 69, Return = 70, Revolving = 71, Counter = 72, Neon = 73 };
            enum { Arcade = 0, Party, Bowling, Back, ExitHall };
            for (int bx = static_cast<int>(std::floor(cx0 / B)); static_cast<float>(bx) * B < cx1; ++bx)
            {
                for (int by = static_cast<int>(std::floor(cy0 / B)); static_cast<float>(by) * B < cy1; ++by)
                {
                    const float X0 = static_cast<float>(bx) * B, Y0 = static_cast<float>(by) * B;
                    const uint64_t g = Hash(settings.m_seed, TagZone, bx, by, 400);
                    const float roll = Unit(g);
                    const bool home = bx == 0 && by == 0; // where you come in: an arcade hall
                    const int type = home ? Arcade : roll < 0.62f ? Arcade : roll < 0.76f ? Party : roll < 0.88f ? Bowling : roll < 0.97f ? Back : ExitHall;
                    // This block's own two edges, west and south, each with its opening.
                    const float ow = opening(bx, by, true), os = opening(bx, by, false);
                    const float oe = opening(bx + 1, by, true), on = opening(bx, by + 1, false);
                    wall(X0, Y0, X0, Y0 + B, { { Y0 + ow, Gap } });
                    wall(X0, Y0, X0 + B, Y0, { { X0 + os, Gap } });
                    // Is a spot along a wall clear of the openings (local coordinates)?
                    auto clearOf = [&](float lx, float ly)
                    {
                        if (lx < 2.0f && std::fabs(ly - ow) < Gap * 0.5f + 1.5f) { return false; }
                        if (lx > B - 2.0f && std::fabs(ly - oe) < Gap * 0.5f + 1.5f) { return false; }
                        if (ly < 2.0f && std::fabs(lx - os) < Gap * 0.5f + 1.5f) { return false; }
                        if (ly > B - 2.0f && std::fabs(lx - on) < Gap * 0.5f + 1.5f) { return false; }
                        return true;
                    };
                    auto L = [&](float lx, float ly) { return std::make_pair(X0 + lx, Y0 + ly); };
                    // Lights over the whole block, sparse (an arcade is kept dark so the screens and the neon glow), 12 m apart.
                    for (float lx = 6.0f; lx < B; lx += 12.0f)
                    {
                        for (float ly = 6.0f; ly < B; ly += 12.0f)
                        {
                            light(X0 + lx, Y0 + ly, Hash(settings.m_seed, TagLight, static_cast<int>(X0 + lx), static_cast<int>(Y0 + ly), 40));
                        }
                    }
                    // Neon signs on the south and north walls (away from the openings).
                    for (int k = 0; k < 2; ++k)
                    {
                        const float lx = 8.0f + 32.0f * Unit(Mix(g ^ (60 + k)));
                        const bool north = k == 1;
                        if (type == Bowling && north) { continue; }
                        if (!clearOf(lx, north ? B - 1.0f : 1.0f)) { continue; }
                        const auto [x, y] = L(lx, north ? B - 0.16f : 0.16f);
                        place(Neon, x, y, north ? 0.0f : Pi, Box{});
                    }
                    // A row of arcade cabinets back to back, in two banks either side of an aisle.
                    auto cabinets = [&](float ly, float from, float to, uint64_t salt)
                    {
                        int k = 0;
                        for (float lx = from; lx <= to; lx += 0.82f, ++k)
                        {
                            if (std::fabs(lx - 24.0f) < 2.6f) { continue; }
                            const uint64_t c = Mix(g ^ (salt + static_cast<uint64_t>(k) * 31ull));
                            const auto [x, y] = L(lx, ly);
                            if (Unit(c) > 0.06f) { put("ArcadeCabinet", x, y - 0.42f, Pi); }
                            if (Unit(Mix(c ^ 1)) > 0.06f) { put("ArcadeCabinet", x, y + 0.42f, 0.0f); }
                        }
                    };
                    // Things along the walls, kept clear of the openings.
                    auto alongWalls = [&](std::initializer_list<const char*> things, uint64_t salt, float step)
                    {
                        const std::vector<const char*> list(things);
                        int k = 0;
                        for (float t = 3.0f; t < B - 3.0f; t += step, ++k)
                        {
                            for (int side = 0; side < 4; ++side)
                            {
                                const uint64_t c = Mix(g ^ (salt + static_cast<uint64_t>(k * 4 + side)));
                                if (Unit(c) > 0.45f) { continue; }
                                const float lx = side == 0 ? 0.6f : side == 1 ? B - 0.6f : t;
                                const float ly = side < 2 ? t : (side == 2 ? 0.6f : B - 0.6f);
                                if (!clearOf(lx, ly)) { continue; }
                                const float yaw = side == 0 ? -P : side == 1 ? P : side == 2 ? 0.0f : Pi; // facing into the room
                                const auto [x, y] = L(lx, ly);
                                put(list[Mix(c ^ 2) % list.size()], x, y, yaw);
                            }
                        }
                    };
                    if (type == Arcade)
                    {
                        for (float ly : { 9.0f, 17.0f, 33.0f, 41.0f })
                        {
                            cabinets(ly, 5.5f, 42.5f, static_cast<uint64_t>(ly * 100.0f));
                        }
                        // Pinball tables down the middle, two rows facing each other's backs.
                        for (float lx = 7.0f; lx < 42.0f; lx += 1.05f)
                        {
                            if (std::fabs(lx - 24.0f) < 2.6f) { continue; }
                            const auto [x, y] = L(lx, 25.0f);
                            put("PinballMachine", x, y - 0.75f, Pi);
                            put("PinballMachine", x, y + 0.75f, 0.0f);
                        }
                        alongWalls({ "ClawMachine", "ClawMachine", "VendingMachine", "Jukebox", "PhotoBooth", "GumballMachine", "WallTv" }, 500, 2.4f);
                        if (Unit(Mix(g ^ 70)) < 0.35f)
                        {
                            // The prize counter: shelves of plush behind a counter.
                            const auto [x, y] = L(40.0f, 21.0f);
                            put("CheckoutCounter", x, y, Pi);
                            put("TeddyBear", x - 0.6f, y - 0.1f, Pi);
                            put("GiftBoxes", x + 0.6f, y - 0.1f, Pi);
                        }
                    }
                    else if (type == Party)
                    {
                        const auto [kx, ky] = L(24.0f, B - 0.6f);
                        place(Counter, kx, ky, 0.0f, Box{ kx, ky, 0.5f, 4.2f, 0.95f, 1.0f });
                        for (float lx = 8.0f; lx <= 40.0f; lx += 6.4f)
                        {
                            for (float ly = 8.0f; ly <= 38.0f; ly += 6.0f)
                            {
                                const uint64_t c = Hash(settings.m_seed, TagProp, static_cast<int>(X0 + lx), static_cast<int>(Y0 + ly), 41);
                                const auto [x, y] = L(lx, ly);
                                put("PartyTable", x, y, 0.0f);
                                for (int k = 0; k < 4; ++k)
                                {
                                    if (Unit(Mix(c ^ k)) < 0.82f)
                                    {
                                        const float ox = (k % 2 ? 1.0f : -1.0f) * 0.75f, oy = (k < 2 ? -1.0f : 1.0f) * 0.9f;
                                        put("PlasticChair", x + ox, y + oy, oy < 0.0f ? 0.0f : Pi);
                                    }
                                }
                                if (Unit(Mix(c ^ 9)) < 0.3f) { put("Balloons", x + 0.4f, y, 0.0f); }
                                if (Unit(Mix(c ^ 10)) < 0.25f) { put("GiftBoxes", x - 0.3f, y + 0.2f, Unit(Mix(c ^ 11)) * 6.28f); }
                            }
                        }
                        alongWalls({ "ArcadeCabinet", "ArcadeCabinet", "WallTv", "Jukebox", "VendingMachine", "PublicBin" }, 520, 2.0f);
                    }
                    else if (type == Bowling)
                    {
                        for (int i = 0; i < 16; ++i)
                        {
                            const auto [x, y] = L(8.75f + 1.9f * static_cast<float>(i), 14.0f);
                            place(Lane, x, y, 0.0f, Box{});
                            if (i % 2 == 0)
                            {
                                const auto [rx, ry] = L(8.75f + 1.9f * static_cast<float>(i) + 0.95f, 11.4f);
                                place(Return, rx, ry, 0.0f, Box{ rx, ry, 0.4f, 0.7f, 1.3f, 0.8f });
                                put("WaitingChairs", rx, ry - 3.2f, 0.0f);
                            }
                        }
                        // The pinsetters and the masking wall behind them (solid), and the lanes' far end.
                        const auto [mx, my] = L(23.0f, 33.15f);
                        if (inChunk(mx, my)) { layout.m_blockers.push_back(Box{ mx, my, 1.3f, 30.6f, 2.1f, 2.6f }); }
                        for (int i = 0; i < 8; ++i)
                        {
                            const auto [x, y] = L(9.0f + 4.0f * static_cast<float>(i), 5.0f);
                            if (Unit(Mix(g ^ (80 + i))) < 0.4f) { put("RoundTable", x, y, 0.0f); }
                        }
                        alongWalls({ "VendingMachine", "ArcadeCabinet", "ShelvingRack" }, 540, 3.0f);
                    }
                    else if (type == Back)
                    {
                        // The lobby, the reception desk (where the wiki's Pat works), the hallway, the rooms behind.
                        constexpr float H0 = 22.5f, H1 = 25.5f;
                        wall(X0, Y0 + H0, X0 + B, Y0 + H0, { { X0 + 10.0f, 3.0f }, { X0 + 38.0f, 3.0f } });
                        wall(X0, Y0 + H1, X0 + B, Y0 + H1, { { X0 + 4.0f, 1.3f }, { X0 + 12.0f, 1.3f }, { X0 + 20.0f, 1.3f } });
                        for (float rx : { 8.0f, 16.0f })
                        {
                            wall(X0 + rx, Y0 + H1, X0 + rx, Y0 + B, {});
                        }
                        wall(X0 + 30.0f, Y0 + H1, X0 + 30.0f, Y0 + B, { { Y0 + 30.0f, 1.3f } });
                        wall(X0 + 40.0f, Y0 + H1, X0 + 40.0f, Y0 + B, { { Y0 + 30.0f, 1.3f } });
                        {
                            const auto [x, y] = L(24.0f, 19.5f);
                            put("ReceptionDesk", x, y, Pi);
                            put("CrtTv", x + 1.6f, y + 0.2f, Pi);
                            put("OfficeChair", x, y + 1.0f, Pi);
                            for (float ox : { -6.0f, -4.0f, 4.0f, 6.0f }) { put("WaitingChairs", x + ox, y - 6.0f, 0.0f); }
                            put("OfficePlant", x - 3.0f, y + 1.0f, Pi);
                        }
                        cabinets(8.0f, 5.5f, 42.5f, 560);
                        for (float sx : { 2.0f, 10.0f })  // the restrooms: two stalls and two sinks each
                        {
                            for (int k = 0; k < 2; ++k)
                            {
                                const auto [x, y] = L(sx + 1.5f + 3.0f * static_cast<float>(k), B - 0.6f);
                                put("Toilet", x, y, Pi);
                                const auto [wx, wy] = L(sx + (k ? 5.5f : 0.6f), H1 + 4.0f);
                                put("PedestalSink", wx, wy, k ? P : -P);
                            }
                        }
                        {   // the break room: the wiki's sticky black carpet is the one thing it has that we don't
                            const auto [x, y] = L(23.0f, 36.0f);
                            put("KitchenTable", x, y, 0.0f);
                            for (int k = 0; k < 4; ++k) { put("KitchenChair", x + (k % 2 ? 0.8f : -0.8f), y + (k < 2 ? -0.8f : 0.8f), k < 2 ? 0.0f : Pi); }
                            const auto [fx, fy] = L(17.0f, 44.0f);
                            put("Fridge", fx, fy, -P);
                            put("MicrowaveCart", fx, fy - 2.0f, -P);
                            const auto [lx, ly] = L(29.2f, 40.0f);
                            put("Lockers", lx, ly, P);
                            put("Couch", lx, ly - 7.0f, P);
                            put("VendingMachine", fx, fy - 6.0f, -P);
                            const auto [ex, ey] = L(23.0f, B - 0.15f);
                            if (inChunk(ex, ey)) { layout.m_exits.push_back(ChunkLayout::Exit{ Point{ ex, ey, 0.0f }, 0.0f, 0, 0.0f, 0.0f }); }
                        }
                        for (float ly = 28.0f; ly < B - 1.0f; ly += 3.0f)  // the stockroom's shelving
                        {
                            const auto [x, y] = L(35.0f, ly);
                            put("ShelvingRack", x, y, 0.0f);
                            if (Unit(Mix(g ^ static_cast<uint64_t>(ly * 10.0f))) < 0.5f) { put("CardboardBoxes", x + 3.0f, y, 0.0f); }
                        }
                        {
                            const auto [x, y] = L(31.0f, 27.0f);
                            put("MopBucket", x, y, 0.0f);
                            put("StorageBins", x + 1.0f, y, 0.0f);
                        }
                        for (float ly = 28.0f; ly < B - 1.0f; ly += 2.5f)  // the pantry: a dead end of shelves
                        {
                            const auto [x, y] = L(47.4f, ly);
                            put(Unit(Mix(g ^ static_cast<uint64_t>(ly * 7.0f))) < 0.5f ? "SnackShelf" : "StoreShelf", x, y, P);
                        }
                        {
                            const auto [x, y] = L(42.0f, 46.5f);
                            put("TrashBags", x, y, 0.0f);
                            put("CardboardBoxes", x + 1.5f, y, 0.0f);
                        }
                    }
                    else // ExitHall
                    {
                        constexpr float H0 = 18.0f, H1 = 30.0f;
                        wall(X0, Y0 + H0, X0 + 46.0f, Y0 + H0, { { X0 + 6.0f, 4.0f } });
                        wall(X0, Y0 + H1, X0 + 46.0f, Y0 + H1, { { X0 + 6.0f, 4.0f } });
                        wall(X0 + 46.0f, Y0 + H0, X0 + 46.0f, Y0 + H1, {});
                        const auto [dx, dy] = L(44.4f, 24.0f);
                        place(Revolving, dx, dy, 0.0f, Box{ dx, dy + 1.3f, 1.25f, 2.6f, 0.3f, 2.5f });
                        if (inChunk(dx, dy))
                        {
                            layout.m_blockers.push_back(Box{ dx, dy - 1.3f, 1.25f, 2.6f, 0.3f, 2.5f });
                            layout.m_exits.push_back(ChunkLayout::Exit{ Point{ dx, dy, 0.0f }, P, 5, 0.7f, 0.7f });
                        }
                        for (float lx = 10.0f; lx < 42.0f; lx += 8.0f)
                        {
                            const auto [x, y] = L(lx, H0 + 0.16f);
                            if (Unit(Mix(g ^ static_cast<uint64_t>(lx))) < 0.5f) { place(Neon, x, y, Pi, Box{}); }
                            const auto [px, py] = L(lx + 4.0f, H1 - 0.6f);
                            put(Unit(Mix(g ^ static_cast<uint64_t>(lx + 1.0f))) < 0.5f ? "PottedFern" : "PublicBin", px, py, Pi);
                        }
                        cabinets(9.0f, 5.5f, 42.5f, 580);
                        cabinets(39.0f, 5.5f, 42.5f, 590);
                    }
                }
            }
            // Noclip spots: only where nothing stands.
            layout.m_noclipSpots.erase(std::remove_if(layout.m_noclipSpots.begin(), layout.m_noclipSpots.end(), [&](const Point& p)
            {
                for (const ChunkLayout::Clutter& c : layout.m_clutter)
                {
                    if (std::fabs(c.m_at.m_x - p.m_x) < 1.5f && std::fabs(c.m_at.m_y - p.m_y) < 1.5f) { return true; }
                }
                return false;
            }), layout.m_noclipSpots.end());
        }

        // Level 37, the wiki's "The Poolrooms": "an expansive complex of interconnected rooms and corridors submerged in
        // lukewarm water". White tile everywhere, the only other colour the blue-green of the water. A grid of 12 m
        // rooms; each wall between two is solid, has a low doorway under a lintel, or is not there at all. Nearly every
        // room is flooded: knee-deep water over the whole floor, and in many a deep pool or pit (6 to 30 ft) with steps
        // going down into it, or the whole room deep with pillars standing up out of the water, or a deep channel. Now
        // and then a room is dry, raised out of the water a step at a time, its floor wet with puddles; the one you come
        // into is one of those. Water drips from the ceiling. Some rooms are left completely dark. The water is still
        // until something disturbs it (EndlessLevelComponent: ripples, drops, swimming, wading). The ground's own
        // collider is moved out of the way for this level, so every floor here is a walkable. A drain at the bottom of
        // some deep pools lets you through to somewhere else.
        void BuildPoolrooms(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_clutter.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            layout.m_pools.clear();
            layout.m_water.clear();
            layout.m_walkables.clear();
            layout.m_decals.clear();
            layout.m_drips.clear();
            layout.m_roads.clear();
            layout.m_sidewalks.clear();
            layout.m_caustics.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            const float h = settings.m_ceilingHeight, t = 0.35f;
            constexpr float R = 12.0f, Door = 2.4f, DoorTop = 2.6f, Shallow = 0.45f, Surface = -0.06f, Deepest = 9.5f;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            auto wall = [&](float xa, float ya, float xb, float yb, float z0, float z1)
            {
                const bool alongX = std::fabs(yb - ya) < 1.0e-3f;
                float a = alongX ? std::min(xa, xb) : std::min(ya, yb), b = alongX ? std::max(xa, xb) : std::max(ya, yb);
                const float fixed = alongX ? ya : xa;
                const float lo = alongX ? cx0 : cy0, hi = alongX ? cx1 : cy1, flo = alongX ? cy0 : cx0, fhi = alongX ? cy1 : cx1;
                if (fixed < flo || fixed >= fhi) { return; }
                a = std::max(a, lo);
                b = std::min(b, hi);
                const int pieces = static_cast<int>(std::ceil((b - a) / 2.0f - 1.0e-3f));
                for (int i = 0; i < pieces; ++i)
                {
                    const float p0 = a + (b - a) * static_cast<float>(i) / static_cast<float>(pieces);
                    const float p1 = a + (b - a) * static_cast<float>(i + 1) / static_cast<float>(pieces);
                    layout.m_walls.push_back(alongX ? Box{ (p0 + p1) * 0.5f, fixed, (z0 + z1) * 0.5f, p1 - p0, t, z1 - z0 }
                                                    : Box{ fixed, (p0 + p1) * 0.5f, (z0 + z1) * 0.5f, t, p1 - p0, z1 - z0 });
                }
            };
            auto clip = [&](float& x0, float& y0, float& x1, float& y1)
            {
                x0 = std::max(x0, cx0); x1 = std::min(x1, cx1); y0 = std::max(y0, cy0); y1 = std::min(y1, cy1);
                return x1 - x0 > 0.01f && y1 - y0 > 0.01f;
            };
            // A floor (drawn and stood on) over a rectangle, its top at zTop.
            auto floorRect = [&](float x0, float y0, float x1, float y1, float zTop, float thick)
            {
                if (thick < 0.03f || !clip(x0, y0, x1, y1)) { return; } // (a zero-height box is no body at all)
                const Box b{ (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, zTop - thick * 0.5f, x1 - x0, y1 - y0, thick };
                layout.m_floorParts.push_back(b);
                layout.m_walkables.push_back(b);
            };
            // Water over a rectangle from `bottom` up to the surface: what you wade or swim in, and the light on the bottom.
            auto water = [&](float x0, float y0, float x1, float y1, float bottom)
            {
                if (!clip(x0, y0, x1, y1)) { return; }
                const float mx = (x0 + x1) * 0.5f, my = (y0 + y1) * 0.5f, sx = x1 - x0, sy = y1 - y0;
                layout.m_water.push_back(Box{ mx, my, (bottom + Surface) * 0.5f, sx, sy, Surface - bottom });
                if (bottom < -0.1f) // the light the moving water throws on the bottom (the shallows too)
                {
                    layout.m_caustics.push_back(Box{ mx, my, bottom + 0.015f, sx, sy, 0.01f });
                }
                // sheets of blue-green down a deep pool, so deep water reads deeper (water swallows the red first)
                for (int k = 1; k <= 5 && 1.5f * static_cast<float>(k) < -bottom - 0.3f; ++k)
                {
                    layout.m_sidewalks.push_back(Box{ mx, my, -1.5f * static_cast<float>(k), sx, sy, 0.01f });
                }
            };
            // The still surface over a rectangle (one piece per room).
            auto surface = [&](float x0, float y0, float x1, float y1)
            {
                if (!clip(x0, y0, x1, y1)) { return; }
                layout.m_pools.push_back(Box{ (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, -0.05f, x1 - x0, y1 - y0, 0.01f });
            };
            // A deep pool sunk into a flooded floor: tiled sides from its bottom up to the shallow floor, its bottom, the
            // water, and steps going down into it from one side (to 1.8 m; past that you swim).
            auto deepPool = [&](float x0, float y0, float x1, float y1, float depth, uint64_t ph, bool steps)
            {
                wall(x0, y0, x1, y0, -depth, -Shallow);
                wall(x0, y1, x1, y1, -depth, -Shallow);
                wall(x0, y0, x0, y1, -depth, -Shallow);
                wall(x1, y0, x1, y1, -depth, -Shallow);
                floorRect(x0, y0, x1, y1, -depth, 0.3f);
                water(x0, y0, x1, y1, -depth);
                // and on its tiled sides, under the water (thin upright sheets just off the wall: 1.2 cm, not thinner)
                const float in = t * 0.5f + 0.012f, zc = (-depth - Shallow) * 0.5f, zs = depth - Shallow - 0.05f;
                auto side = [&](float bx, float by, float sx, float sy)
                {
                    float ax0 = bx - sx * 0.5f, ay0 = by - sy * 0.5f, ax1 = bx + sx * 0.5f, ay1 = by + sy * 0.5f;
                    if (zs > 0.2f && clip(ax0, ay0, ax1, ay1))
                    {
                        layout.m_caustics.push_back(Box{ (ax0 + ax1) * 0.5f, (ay0 + ay1) * 0.5f, zc, ax1 - ax0, ay1 - ay0, zs });
                    }
                };
                side((x0 + x1) * 0.5f, y0 + in, x1 - x0 - 2.0f * in, 0.012f);
                side((x0 + x1) * 0.5f, y1 - in, x1 - x0 - 2.0f * in, 0.012f);
                side(x0 + in, (y0 + y1) * 0.5f, 0.012f, y1 - y0 - 2.0f * in);
                side(x1 - in, (y0 + y1) * 0.5f, 0.012f, y1 - y0 - 2.0f * in);
                if (steps)
                {
                    const bool south = Unit(Mix(ph ^ 11)) < 0.5f;
                    const float sx = std::clamp(x0 + 1.0f + Unit(Mix(ph ^ 12)) * (x1 - x0 - 3.2f), x0 + 0.2f, x1 - 1.4f);
                    for (int i = 0; i < 7; ++i)
                    {
                        const float top = -Shallow - 0.2f * static_cast<float>(i + 1);
                        if (top < -depth + 0.2f) { break; } // the steps stop above the bottom
                        const float ya = south ? y0 + 0.4f * static_cast<float>(i) : y1 - 0.4f * static_cast<float>(i + 1);
                        floorRect(sx, ya, sx + 1.2f, ya + 0.4f, top, depth + top);
                    }
                }
            };
            auto depthOf = [](uint64_t ph)
            {
                const float feet = 6.0f + std::floor(Unit(ph) * 25.0f); // 6 to 30 ft, in whole feet
                return feet * 0.3048f;
            };
            // One wall of a room (from a to b along it): solid, a doorway, or open. Walls go right down, under the water.
            auto roomWall = [&](bool alongX, float fixed, float a, float b, uint64_t w)
            {
                const float r = Unit(w);
                auto seg = [&](float p0, float p1, float z0, float z1)
                {
                    if (alongX) { wall(p0, fixed, p1, fixed, z0, z1); } else { wall(fixed, p0, fixed, p1, z0, z1); }
                };
                if (r < 0.22f) { return; } // open: the rooms run together
                if (r < 0.32f) { seg(a, b, -Deepest, h); return; } // solid
                const int doors = Unit(Mix(w ^ 1)) < 0.35f ? 2 : 1;
                float at = a;
                for (int d = 0; d < doors; ++d)
                {
                    const float span = (b - a) / static_cast<float>(doors);
                    const float c = a + span * (static_cast<float>(d) + 0.5f) + (Unit(Mix(w ^ (2 + d))) - 0.5f) * (span - Door - 1.0f);
                    seg(at, c - Door * 0.5f, -Deepest, h);
                    seg(c - Door * 0.5f, c + Door * 0.5f, DoorTop, h); // the lintel
                    at = c + Door * 0.5f;
                }
                seg(at, b, -Deepest, h);
            };
            for (int gx = static_cast<int>(std::floor(cx0 / R)) - 1; static_cast<float>(gx) * R < cx1 + R; ++gx)
            {
                for (int gy = static_cast<int>(std::floor(cy0 / R)) - 1; static_cast<float>(gy) * R < cy1 + R; ++gy)
                {
                    const float X = static_cast<float>(gx) * R, Y = static_cast<float>(gy) * R; // the room's south-west corner
                    const uint64_t g = Hash(settings.m_seed, TagZone, gx, gy, 37);
                    roomWall(true, Y, X, X + R, Hash(settings.m_seed, TagZone, gx, gy, 370));  // south
                    roomWall(false, X, Y, Y + R, Hash(settings.m_seed, TagZone, gx, gy, 371)); // west
                    const bool origin = gx == 0 && gy == 0; // where you come in: dry
                    const bool dark = !origin && Unit(Mix(g ^ 30)) < 0.12f; // the wiki: some places completely dark
                    for (float lx = 3.0f; lx < R && !dark; lx += 6.0f)
                    {
                        for (float ly = 3.0f; ly < R; ly += 6.0f)
                        {
                            if (inChunk(X + lx, Y + ly)) { layout.m_lights.push_back(Light{ Point{ X + lx, Y + ly, h }, LightState::Working }); }
                        }
                    }
                    const float kind = origin ? -1.0f : Unit(g);
                    const float depth = depthOf(Mix(g ^ 20));
                    bool dry = kind < 0.0f || kind < 0.1f;
                    float px0 = 0.0f, py0 = 0.0f, px1 = 0.0f, py1 = 0.0f; // the deep part, if any
                    bool steps = true, hall = false;
                    if (dry)
                    {
                        // Raised out of the water: the floor at 0, a step down round its edge to the water outside.
                        floorRect(X + 0.7f, Y + 0.7f, X + R - 0.7f, Y + R - 0.7f, 0.0f, 0.3f);
                        floorRect(X, Y, X + R, Y + 0.7f, -0.22f, 0.3f);
                        floorRect(X, Y + R - 0.7f, X + R, Y + R, -0.22f, 0.3f);
                        floorRect(X, Y + 0.7f, X + 0.7f, Y + R - 0.7f, -0.22f, 0.3f);
                        floorRect(X + R - 0.7f, Y + 0.7f, X + R, Y + R - 0.7f, -0.22f, 0.3f);
                        // its floor wet: puddles of standing water (drawn glossy)
                        for (int k = 0; k < 6; ++k)
                        {
                            const uint64_t c = Mix(g ^ (420 + k));
                            const float size = 0.8f + Unit(Mix(c ^ 2)) * 2.2f;
                            const float x = X + 1.0f + size * 0.5f + Unit(c) * (R - 2.0f - size);
                            const float y = Y + 1.0f + size * 0.5f + Unit(Mix(c ^ 1)) * (R - 2.0f - size);
                            if (inChunk(x, y))
                            {
                                const float ratio = 0.6f + Unit(Mix(c ^ 3)) * 0.8f;
                                layout.m_roads.push_back(Box{ x, y, 0.006f, size * ratio, size / ratio, 0.01f }); // (thinner than 1 cm crashed the ray tracing)
                            }
                        }
                    }
                    else
                    {
                        surface(X, Y, X + R, Y + R);
                        if (kind < 0.45f)
                        {
                            // knee-deep all over; in some, a tiled platform up out of the water, a step up onto it
                            if (Unit(Mix(g ^ 8)) < 0.45f)
                            {
                                const float w = 3.0f + Unit(Mix(g ^ 9)) * 3.0f, d = 2.5f + Unit(Mix(g ^ 10)) * 3.0f;
                                const float ix = X + 1.5f + Unit(Mix(g ^ 11)) * (R - 3.0f - w), iy = Y + 1.5f + Unit(Mix(g ^ 12)) * (R - 3.0f - d);
                                floorRect(ix, iy, ix + w, iy + d, 0.0f, Shallow);
                                floorRect(ix, iy - 0.5f, ix + w, iy, -0.22f, Shallow - 0.22f);
                                for (int k = 0; k < 2; ++k)
                                {
                                    const uint64_t c = Mix(g ^ (440 + k));
                                    const float size = 0.6f + Unit(c) * 1.2f;
                                    const float x = ix + size * 0.5f + Unit(Mix(c ^ 1)) * std::max(0.0f, w - size);
                                    const float y = iy + size * 0.5f + Unit(Mix(c ^ 2)) * std::max(0.0f, d - size);
                                    if (inChunk(x, y)) { layout.m_roads.push_back(Box{ x, y, 0.006f, size, size * 0.8f, 0.01f }); }
                                }
                            }
                        }
                        else if (kind < 0.72f)
                        {
                            const float w = 5.0f + Unit(Mix(g ^ 1)) * 4.0f, d = 4.0f + Unit(Mix(g ^ 2)) * 4.0f;
                            px0 = X + 1.4f + Unit(Mix(g ^ 3)) * (R - 2.8f - w); py0 = Y + 1.4f + Unit(Mix(g ^ 4)) * (R - 2.8f - d);
                            px1 = px0 + w; py1 = py0 + d; // a deep pool in the flooded floor
                        }
                        else if (kind < 0.9f)
                        {
                            px0 = X; py0 = Y; px1 = X + R; py1 = Y + R; // a pool hall: all deep, pillars standing in it
                            steps = false;
                            hall = true;
                        }
                        else if (Unit(Mix(g ^ 5)) < 0.5f)
                        {
                            px0 = X; py0 = Y + 4.0f; px1 = X + R; py1 = Y + 8.0f; // a deep channel east-west
                            steps = false;
                        }
                        else
                        {
                            px0 = X + 4.0f; py0 = Y; px1 = X + 8.0f; py1 = Y + R; // a deep channel north-south
                            steps = false;
                        }
                        if (px1 > px0)
                        {
                            deepPool(px0, py0, px1, py1, depth, Mix(g ^ 21), steps);
                            floorRect(X, Y, px0, Y + R, -Shallow, 0.3f);
                            floorRect(px1, Y, X + R, Y + R, -Shallow, 0.3f);
                            floorRect(px0, Y, px1, py0, -Shallow, 0.3f);
                            floorRect(px0, py1, px1, Y + R, -Shallow, 0.3f);
                            water(X, Y, px0, Y + R, -Shallow);
                            water(px1, Y, X + R, Y + R, -Shallow);
                            water(px0, Y, px1, py0, -Shallow);
                            water(px0, py1, px1, Y + R, -Shallow);
                            const float mx = (px0 + px1) * 0.5f, my = (py0 + py1) * 0.5f;
                            if (depth > 3.0f && Unit(Mix(g ^ 6)) < 0.08f && inChunk(mx, my))
                            {
                                layout.m_exits.push_back(ChunkLayout::Exit{ Point{ mx, my, -depth }, 0.0f, 4, 0.8f, 0.8f });
                            }
                        }
                        else
                        {
                            floorRect(X, Y, X + R, Y + R, -Shallow, 0.3f);
                            water(X, Y, X + R, Y + R, -Shallow);
                        }
                        // Pillars standing up out of the water ("in numbers too large to be practical").
                        if (hall || Unit(Mix(g ^ 7)) < 0.3f)
                        {
                            const float base = hall ? depth : Shallow;
                            for (float qx : { 4.0f, 8.0f })
                            {
                                for (float qy : { 4.0f, 8.0f })
                                {
                                    const float x = X + qx, y = Y + qy;
                                    const bool inDeep = px1 > px0 && x > px0 && x < px1 && y > py0 && y < py1;
                                    if (inChunk(x, y) && (hall || !inDeep))
                                    {
                                        layout.m_pillars.push_back(Box{ x, y, (h - base) * 0.5f, 0.7f, 0.7f, h + base });
                                        // light off the water playing up the pillar's foot, a little above the surface
                                        const float zc = (-base + 0.9f) * 0.5f, zs = 0.9f + base;
                                        for (int f = 0; f < 4; ++f)
                                        {
                                            const float ox = f == 0 ? 0.362f : (f == 1 ? -0.362f : 0.0f);
                                            const float oy = f == 2 ? 0.362f : (f == 3 ? -0.362f : 0.0f);
                                            layout.m_caustics.push_back(Box{ x + ox, y + oy, zc, f < 2 ? 0.012f : 0.7f, f < 2 ? 0.7f : 0.012f, zs });
                                        }
                                    }
                                }
                            }
                        }
                    }
                    // Water dripping from the ceiling, into the water or onto the wet floor.
                    for (int k = 0; k < 5; ++k)
                    {
                        const uint64_t c = Mix(g ^ (400 + k));
                        const float x = X + 0.6f + Unit(c) * (R - 1.2f), y = Y + 0.6f + Unit(Mix(c ^ 1)) * (R - 1.2f);
                        if (inChunk(x, y))
                        {
                            const bool wet = !dry || x < X + 0.7f || x > X + R - 0.7f || y < Y + 0.7f || y > Y + R - 0.7f;
                            layout.m_drips.push_back(ChunkLayout::Drip{ x, y, h - 0.02f, wet ? Surface : 0.0f,
                                1.2f + Unit(Mix(c ^ 4)) * 3.5f, Unit(Mix(c ^ 5)) * 5.0f });
                        }
                    }
                    if (dry) // the step round a dry room is in the water
                    {
                        water(X, Y, X + R, Y + 0.7f, -0.22f);
                        water(X, Y + R - 0.7f, X + R, Y + R, -0.22f);
                        water(X, Y + 0.7f, X + 0.7f, Y + R - 0.7f, -0.22f);
                        water(X + R - 0.7f, Y + 0.7f, X + R, Y + R - 0.7f, -0.22f);
                        surface(X, Y, X + R, Y + 0.7f);
                        surface(X, Y + R - 0.7f, X + R, Y + R);
                        surface(X, Y + 0.7f, X + 0.7f, Y + R - 0.7f);
                        surface(X + R - 0.7f, Y + 0.7f, X + R, Y + R - 0.7f);
                    }
                }
            }
        }

        // Level 38, the wiki's "The Polluted Orange": a finite town locked in by an ocean that seems to go on forever,
        // under a haze so thick there's no day or night, everything orange in it. White blocky houses, a little gold
        // and silver on them, brick walkways, open plazas, rock gardens and palms (most blown over by the wind). Inside,
        // the houses are cramped and cluttered under bare flickering bulbs. Round the town a jagged rock beach littered
        // with plastic, then the sea: shallow at first, then the bottom drops away. The sea is real water (swim in it);
        // as in Level 37 the ground's collider moves down out of its way, so every floor here is a walkable.
        void BuildOrangeTown(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_decals.clear();
            layout.m_clutter.clear();
            layout.m_placed.clear();
            layout.m_exits.clear();
            layout.m_floorParts.clear();
            layout.m_pools.clear();
            layout.m_water.clear();
            layout.m_walkables.clear();
            layout.m_roads.clear();
            layout.m_sidewalks.clear();
            layout.m_caustics.clear();
            layout.m_blockers.clear();
            layout.m_drips.clear();
            layout.m_houses.clear();
            layout.m_suburbProps.clear();
            layout.m_frames.clear();
            layout.m_voids.clear();
            layout.m_screens.clear();
            const float cx0 = static_cast<float>(baseX) * cell, cx1 = static_cast<float>(baseX + n) * cell;
            const float cy0 = static_cast<float>(baseY) * cell, cy1 = static_cast<float>(baseY + n) * cell;
            const float P = 1.5707963f;
            constexpr float Patch = 8.0f, Block = 32.0f, Walk = 4.0f, Storey = 3.4f, Surface = -0.06f;
            auto inChunk = [&](float x, float y) { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; };
            auto clip = [&](float& x0, float& y0, float& x1, float& y1)
            {
                x0 = std::max(x0, cx0); x1 = std::min(x1, cx1); y0 = std::max(y0, cy0); y1 = std::min(y1, cy1);
                return x1 - x0 > 0.01f && y1 - y0 > 0.01f;
            };
            auto floorRect = [&](float x0, float y0, float x1, float y1, float zTop, float thick)
            {
                if (thick < 0.03f || !clip(x0, y0, x1, y1)) { return; }
                const Box b{ (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, zTop - thick * 0.5f, x1 - x0, y1 - y0, thick };
                layout.m_floorParts.push_back(b);
                layout.m_walkables.push_back(b);
            };
            // A solid box (a wall, a roof, a floor upstairs): drawn in the wall's white plaster, clipped to the chunk.
            auto solid = [&](float x0, float y0, float x1, float y1, float z0, float z1)
            {
                if (z1 - z0 < 0.03f || !clip(x0, y0, x1, y1)) { return; }
                layout.m_walls.push_back(Box{ (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, (z0 + z1) * 0.5f, x1 - x0, y1 - y0, z1 - z0 });
            };
            auto put = [&](const char* name, float x, float y, float z, float yaw)
            {
                const int k = ClutterKind(name);
                if (k >= 0 && inChunk(x, y)) { layout.m_clutter.push_back(ChunkLayout::Clutter{ Point{ x, y, z }, yaw, k }); }
            };
            // Where the land ends: about 235 m out, a ragged coast.
            auto coastAt = [&](float x, float y)
            {
                const float a = std::atan2(y, x);
                return 235.0f + 18.0f * std::sin(3.0f * a + 0.7f) + 9.0f * std::sin(7.0f * a + 2.1f);
            };
            // The ground, patch by patch: town, beach, or sea.
            for (int px = static_cast<int>(std::floor(cx0 / Patch)); static_cast<float>(px) * Patch < cx1; ++px)
            {
                for (int py = static_cast<int>(std::floor(cy0 / Patch)); static_cast<float>(py) * Patch < cy1; ++py)
                {
                    const float x0 = static_cast<float>(px) * Patch, y0 = static_cast<float>(py) * Patch;
                    const float x = x0 + Patch * 0.5f, y = y0 + Patch * 0.5f;
                    const float out = std::hypot(x, y) - coastAt(x, y); // < 0 on land
                    const uint64_t h = Hash(settings.m_seed, TagProp, px, py, 38);
                    if (out < 0.0f)
                    {
                        floorRect(x0, y0, x0 + Patch, y0 + Patch, 0.0f, 0.3f);
                        if (out > -18.0f)
                        {
                            // the beach: jagged rocks, plastic and leaking metal washed up
                            if (Unit(Mix(h ^ 1)) < 0.35f)
                            {
                                layout.m_placed.push_back({ Point{ x + (Unit(Mix(h ^ 2)) - 0.5f) * 5.0f, y + (Unit(Mix(h ^ 3)) - 0.5f) * 5.0f, 0.0f }, Unit(Mix(h ^ 4)) * 6.28f, 40 });
                            }
                            // now and then a rusting sailboat, no paddles, hauled up on the rocks
                            if (Unit(Mix(h ^ 12)) < 0.04f && inChunk(x, y))
                            {
                                layout.m_placed.push_back({ Point{ x, y, 0.0f }, Unit(Mix(h ^ 13)) * 6.28f, 61 });
                                layout.m_blockers.push_back(Box{ x, y, 0.5f, 3.0f, 3.0f, 1.0f });
                            }
                            static const char* const junk[4] = { "TrashBags", "TinCans", "RustyBarrel", "Bucket" };
                            if (Unit(Mix(h ^ 5)) < 0.45f) { put(junk[Mix(h ^ 6) % 4ull], x + (Unit(Mix(h ^ 7)) - 0.5f) * 6.0f, y + (Unit(Mix(h ^ 8)) - 0.5f) * 6.0f, 0.0f, Unit(Mix(h ^ 9)) * 6.28f); }
                        }
                        continue;
                    }
                    // The sea: shallow for 30 m off the beach, then the bottom drops away.
                    const float depth = out < 30.0f ? 0.8f + out * 0.04f : 9.0f;
                    floorRect(x0, y0, x0 + Patch, y0 + Patch, -depth, 0.3f);
                    float wx0 = x0, wy0 = y0, wx1 = x0 + Patch, wy1 = y0 + Patch;
                    if (clip(wx0, wy0, wx1, wy1))
                    {
                        const float mx = (wx0 + wx1) * 0.5f, my = (wy0 + wy1) * 0.5f, sx = wx1 - wx0, sy = wy1 - wy0;
                        layout.m_water.push_back(Box{ mx, my, (-depth + Surface) * 0.5f, sx, sy, Surface + depth });
                        layout.m_pools.push_back(Box{ mx, my, -0.05f, sx, sy, 0.01f });
                        if (depth > 2.0f) { layout.m_sidewalks.push_back(Box{ mx, my, -1.6f, sx, sy, 0.01f }); }
                        // far out, now and then the bottom lets you through: somewhere else
                        if (out > 300.0f && Unit(Mix(h ^ 30)) < 0.01f && inChunk(x, y))
                        {
                            layout.m_exits.push_back(ChunkLayout::Exit{ Point{ x, y, -depth }, 0.0f, 4, 2.0f, 2.0f });
                        }
                    }
                }
            }
            // The town, block by block (32 m): brick walkways round each block; in it a plaza, or a house.
            const float townR = 205.0f;
            for (int bx = static_cast<int>(std::floor(cx0 / Block)) - 1; static_cast<float>(bx) * Block < cx1 + Block; ++bx)
            {
                for (int by = static_cast<int>(std::floor(cy0 / Block)) - 1; static_cast<float>(by) * Block < cy1 + Block; ++by)
                {
                    const float X = static_cast<float>(bx) * Block, Y = static_cast<float>(by) * Block;
                    const float mx = X + Block * 0.5f, my = Y + Block * 0.5f;
                    if (std::hypot(mx, my) > townR) { continue; }
                    const uint64_t g = Hash(settings.m_seed, TagZone, bx, by, 38);
                    // the walkways along the block's south and west edges (the next blocks lay the others)
                    float ax0 = X, ay0 = Y, ax1 = X + Block, ay1 = Y + Walk;
                    if (clip(ax0, ay0, ax1, ay1)) { layout.m_roads.push_back(Box{ (ax0 + ax1) * 0.5f, (ay0 + ay1) * 0.5f, 0.01f, ax1 - ax0, ay1 - ay0, 0.02f }); }
                    ax0 = X; ay0 = Y + Walk; ax1 = X + Walk; ay1 = Y + Block;
                    if (clip(ax0, ay0, ax1, ay1)) { layout.m_roads.push_back(Box{ (ax0 + ax1) * 0.5f, (ay0 + ay1) * 0.5f, 0.01f, ax1 - ax0, ay1 - ay0, 0.02f }); }
                    // palms along the walkway, most of them down
                    for (int k = 0; k < 2; ++k)
                    {
                        const uint64_t c = Mix(g ^ (10 + k));
                        if (Unit(c) < 0.5f)
                        {
                            const float along = Walk + Unit(Mix(c ^ 1)) * (Block - Walk);
                            const float tx = k ? X + Walk + 0.8f : X + along, ty = k ? Y + along : Y + Walk + 0.8f;
                            if (inChunk(tx, ty))
                            {
                                // the wiki: most are uprooted by the wind
                                layout.m_placed.push_back({ Point{ tx, ty, 0.0f }, Unit(Mix(c ^ 3)) * 6.28f, Unit(Mix(c ^ 2)) < 0.35f ? 59 : 60 });
                            }
                        }
                    }
                    const float ix0 = X + Walk, iy0 = Y + Walk, ix1 = X + Block, iy1 = Y + Block; // the block inside the walkways
                    if (Unit(g) < 0.16f || (bx == 0 && by == 0) || (bx == -1 && by == -1))
                    {
                        // A plaza: paved all over, a rock garden in the middle, palms round it.
                        float qx0 = ix0, qy0 = iy0, qx1 = ix1, qy1 = iy1;
                        if (clip(qx0, qy0, qx1, qy1)) { layout.m_roads.push_back(Box{ (qx0 + qx1) * 0.5f, (qy0 + qy1) * 0.5f, 0.01f, qx1 - qx0, qy1 - qy0, 0.02f }); }
                        const float cxp = (ix0 + ix1) * 0.5f, cyp = (iy0 + iy1) * 0.5f;
                        if (inChunk(cxp, cyp)) { layout.m_placed.push_back({ Point{ cxp, cyp, 0.0f }, Unit(Mix(g ^ 20)) * 6.28f, 40 }); }
                        for (int k = 0; k < 4; ++k)
                        {
                            const float a = static_cast<float>(k) * P + 0.6f;
                            const float tx = cxp + std::cos(a) * 8.0f, ty = cyp + std::sin(a) * 8.0f;
                            if (inChunk(tx, ty) && Unit(Mix(g ^ (30 + k))) < 0.6f) { layout.m_placed.push_back({ Point{ tx, ty, 0.0f }, a, Unit(Mix(g ^ (40 + k))) < 0.5f ? 59 : 60 }); }
                        }
                        continue;
                    }
                    // A house: white, blocky, one to three storeys, a flat roof with a silver rail; the door toward a walkway.
                    const float w = 11.0f + Unit(Mix(g ^ 1)) * 8.0f, d = 10.0f + Unit(Mix(g ^ 2)) * 8.0f;
                    const float hx0 = ix0 + 1.5f + Unit(Mix(g ^ 3)) * (ix1 - ix0 - 3.0f - w), hy0 = iy0 + 1.5f + Unit(Mix(g ^ 4)) * (iy1 - iy0 - 3.0f - d);
                    const float hx1 = hx0 + w, hy1 = hy0 + d;
                    const int storeys = 1 + static_cast<int>(Mix(g ^ 5) % 3ull);
                    const float top = Storey * static_cast<float>(storeys);
                    constexpr float T = 0.4f, DoorW = 1.4f, DoorH = 2.3f;
                    const float doorX = (hx0 + hx1) * 0.5f + (Unit(Mix(g ^ 6)) - 0.5f) * (w - 3.0f);
                    // south wall with the door (it faces the walkway below), then the other three
                    solid(hx0, hy0, doorX - DoorW * 0.5f, hy0 + T, 0.0f, top);
                    solid(doorX + DoorW * 0.5f, hy0, hx1, hy0 + T, 0.0f, top);
                    solid(doorX - DoorW * 0.5f, hy0, doorX + DoorW * 0.5f, hy0 + T, DoorH, top);
                    solid(hx0, hy1 - T, hx1, hy1, 0.0f, top);
                    solid(hx0, hy0 + T, hx0 + T, hy1 - T, 0.0f, top);
                    solid(hx1 - T, hy0 + T, hx1, hy1 - T, 0.0f, top);
                    // floors upstairs (a hole for the stairs), the roof, and the rail round it (silver: the pillars' metal)
                    for (int s = 1; s <= storeys; ++s)
                    {
                        const float z = Storey * static_cast<float>(s);
                        if (s < storeys)
                        {
                            solid(hx0 + T, hy0 + T, hx1 - T - 2.6f, hy1 - T, z - 0.25f, z);
                            solid(hx1 - T - 2.6f, hy0 + T + 4.0f, hx1 - T, hy1 - T, z - 0.25f, z);
                        }
                        else
                        {
                            solid(hx0, hy0, hx1, hy1, z - 0.25f, z);
                        }
                    }
                    for (int e = 0; e < 4; ++e)
                    {
                        float ex0 = e == 1 ? hx1 - 0.15f : hx0, ex1 = e == 0 ? hx0 + 0.15f : hx1;
                        float ey0 = e == 3 ? hy1 - 0.15f : hy0, ey1 = e == 2 ? hy0 + 0.15f : hy1;
                        if (clip(ex0, ey0, ex1, ey1)) { layout.m_pillars.push_back(Box{ (ex0 + ex1) * 0.5f, (ey0 + ey1) * 0.5f, top + 0.35f, ex1 - ex0, ey1 - ey0, 0.7f }); }
                    }
                    // stairs up, in the back corner (steps you climb: walkables, drawn as floor pieces)
                    for (int s = 0; s + 1 < storeys; ++s)
                    {
                        for (int i = 0; i < 17; ++i)
                        {
                            const float z = Storey * static_cast<float>(s) + 0.2f * static_cast<float>(i + 1);
                            const float sy = hy0 + T + 0.25f * static_cast<float>(i);
                            floorRect(hx1 - T - 1.2f, sy, hx1 - T, sy + 0.25f, z, 0.2f);
                        }
                    }
                    // inside: cramped, cluttered, furniture set down any old way; bare bulbs flickering
                    static const char* const stuff[10] = { "Couch", "Armchair", "Bookshelf", "FloorLamp", "CardboardBoxes",
                        "KitchenChair", "Dresser", "CrtTv", "SingleBed", "Radio" };
                    for (int s = 0; s < storeys; ++s)
                    {
                        const float z = Storey * static_cast<float>(s);
                        for (int k = 0; k < 7; ++k)
                        {
                            const uint64_t c = Mix(g ^ (100 + s * 16 + k));
                            put(stuff[Mix(c ^ 1) % 10ull], hx0 + T + 0.8f + Unit(c) * (w - 2.0f * T - 4.2f), hy0 + T + 0.8f + Unit(Mix(c ^ 2)) * (d - 2.0f * T - 1.6f), z, Unit(Mix(c ^ 3)) * 6.28f);
                        }
                        const float lx = (hx0 + hx1) * 0.5f - 1.0f, ly = (hy0 + hy1) * 0.5f;
                        if (inChunk(lx, ly)) { layout.m_lights.push_back(Light{ Point{ lx, ly, z + Storey - 0.3f }, Unit(Mix(g ^ (200 + s))) < 0.6f ? LightState::Flickering : LightState::Working }); }
                    }
                }
            }
        }

        void BuildSuburb(const Settings& settings, ChunkLayout& layout, int baseX, int baseY, int n, float cell)
        {
            layout.m_walls.clear();
            layout.m_pillars.clear();
            layout.m_lights.clear();
            layout.m_props.clear();
            layout.m_decals.clear();
            layout.m_clutter.clear();
            auto road = [](int g) { return Mod(g, SuburbPeriod) == 0; };
            const float walk = 1.7f, kerb = 0.14f;
            for (int x = 0; x < n; ++x)
            {
                for (int y = 0; y < n; ++y)
                {
                    const int gx = baseX + x, gy = baseY + y;
                    const float x0 = static_cast<float>(gx) * cell, y0 = static_cast<float>(gy) * cell;
                    const float cx = x0 + cell * 0.5f, cy = y0 + cell * 0.5f;
                    const bool rx = road(gx), ry = road(gy);
                    const uint64_t h = Hash(settings.m_seed, TagProp, gx, gy);
                    if (!rx && !ry)
                    {
                        // Inside a block: the chunk holding the block's first cell builds the whole block.
                        if (Mod(gx, SuburbPeriod) == 1 && Mod(gy, SuburbPeriod) == 1)
                        {
                            const int bx = (gx - 1) >= 0 ? (gx - 1) / SuburbPeriod : -((-(gx - 1) + SuburbPeriod - 1) / SuburbPeriod);
                            const int by = (gy - 1) >= 0 ? (gy - 1) / SuburbPeriod : -((-(gy - 1) + SuburbPeriod - 1) / SuburbPeriod);
                            BuildBlock(settings, layout, bx, by, cell);
                        }
                        continue;
                    }
                    layout.m_roads.push_back(Box{ cx, cy, 0.01f, cell, cell, 0.02f });
                    // A sidewalk wherever the street meets a block; at a crossing only the four corners.
                    const bool lotW = !road(gx - 1) && !ry, lotE = !road(gx + 1) && !ry;
                    const bool lotS = !road(gy - 1) && !rx, lotN = !road(gy + 1) && !rx;
                    // As square slabs, 1.7 m each, so the paving never stretches.
                    auto slabs = [&](float sx, float sy, bool alongX)
                    {
                        const int count = std::max(1, static_cast<int>(std::lround(cell / walk)));
                        const float step = cell / static_cast<float>(count);
                        for (int k = 0; k < count; ++k)
                        {
                            const float t = (static_cast<float>(k) + 0.5f) * step - cell * 0.5f;
                            layout.m_sidewalks.push_back(alongX ? Box{ sx + t, sy, kerb * 0.5f, step, walk, kerb }
                                                                : Box{ sx, sy + t, kerb * 0.5f, walk, step, kerb });
                        }
                    };
                    if (rx && !ry)
                    {
                        if (lotW) slabs(x0 + walk * 0.5f, cy, false);
                        if (lotE) slabs(x0 + cell - walk * 0.5f, cy, false);
                    }
                    else if (ry && !rx)
                    {
                        if (lotS) slabs(cx, y0 + walk * 0.5f, true);
                        if (lotN) slabs(cx, y0 + cell - walk * 0.5f, true);
                    }
                    else
                    {
                        for (int corner = 0; corner < 4; ++corner)
                        {
                            const int sx = corner & 1 ? 1 : -1, sy = corner & 2 ? 1 : -1;
                            layout.m_sidewalks.push_back(Box{ cx + sx * (cell - walk) * 0.5f, cy + sy * (cell - walk) * 0.5f,
                                kerb * 0.5f, walk, walk, kerb });
                        }
                    }
                    // A street lamp on one side of every other stretch of street; most are dead.
                    if (rx != ry && Mod(rx ? gy : gx, 2) == 0)
                    {
                        const float side = Unit(Mix(h ^ 7)) < 0.5f ? -1.0f : 1.0f;
                        const float off = (cell - walk) * 0.5f + 0.35f;
                        const Point at = rx ? Point{ cx + side * off, cy, 0.0f } : Point{ cx, cy + side * off, 0.0f };
                        const float yaw = rx ? (side > 0.0f ? 1.5708f : -1.5708f) : (side > 0.0f ? 3.1416f : 0.0f);
                        const float roll = Unit(Mix(h ^ 8)) / std::max(0.2f, settings.m_lightShare);
                        const int kind = roll < 0.10f ? 3 : (roll < 0.30f ? 4 : 2);
                        layout.m_placed.push_back({ at, yaw, kind });
                        layout.m_blockers.push_back(Box{ at.m_x, at.m_y, 2.5f, 0.35f, 0.35f, 5.0f });
                    }
                    // Power poles down one side of every street, a pole every 30 m, three lines from each to the next (the wiki:
                    // electric powerlines to follow). Arrow signs to Level 11 and stop signs at the crossings, hydrants,
                    // cars left at the kerb, wet leaves on the road.
                    if (rx != ry)
                    {
                        const int along = rx ? gy : gx;
                        if (Mod(along, 3) == 1)
                        {
                            const float px = rx ? x0 + cell - 0.3f : cx - cell * 0.5f + 0.0f;
                            const Point pole = rx ? Point{ x0 + cell - 0.3f, cy + 3.0f, 0.0f } : Point{ cx + 3.0f, y0 + cell - 0.3f, 0.0f }; // clear of the lamps
                            (void)px;
                            AddProp(layout, Unit(Mix(h ^ 20)) < 0.2f ? Suburb::PropPowerPoleTransformer : Suburb::PropPowerPole,
                                pole.m_x, pole.m_y, rx ? 0 : 1);
                            for (int w = -1; w <= 1; ++w)
                            {
                                const float off = static_cast<float>(w) * 1.05f;
                                ChunkLayout::PropPlaced wire{ rx ? Point{ pole.m_x + off, pole.m_y + cell * 1.5f, 9.42f }
                                                                 : Point{ pole.m_x + cell * 1.5f, pole.m_y + off, 9.42f },
                                    rx ? 0.0f : -1.5707963f, Suburb::PropPowerWire, Point{ 1.0f, cell * 3.0f, 1.0f } };
                                layout.m_suburbProps.push_back(wire);
                            }
                        }
                        if (Mod(along, SuburbPeriod) == 3 && Unit(Mix(h ^ 21)) < 0.5f)
                        {
                            AddProp(layout, Suburb::PropHydrant, rx ? x0 + 1.45f : cx + 2.0f, rx ? cy + 2.0f : y0 + 1.45f, 0);
                        }
                        if (Unit(Mix(h ^ 22)) < 0.12f)
                        {
                            static const char* const cars[3] = { "CarGrey", "CarBlue", "CarRed" };
                            const int kind = ClutterKind(cars[Mix(h ^ 23) % 3ull]);
                            const float lane = (Unit(Mix(h ^ 24)) < 0.5f ? -1.0f : 1.0f) * (cell * 0.5f - walk - 1.1f);
                            if (kind >= 0)
                            {
                                const Point at = rx ? Point{ cx + lane, cy, 0.0f } : Point{ cx, cy + lane, 0.0f };
                                layout.m_clutter.push_back(ChunkLayout::Clutter{ at, rx ? (lane < 0.0f ? 0.0f : 3.1415927f)
                                                                                      : (lane < 0.0f ? -1.5707963f : 1.5707963f), kind });
                                layout.m_blockers.push_back(rx ? Box{ at.m_x, at.m_y, 0.7f, 1.9f, 4.4f, 1.4f } : Box{ at.m_x, at.m_y, 0.7f, 4.4f, 1.9f, 1.4f });
                            }
                        }
                    }
                    else
                    {
                        // A crossing: stop signs on two corners; now and then an arrow sign pointing on to Level 11.
                        const float c = (cell - walk) * 0.5f + 0.4f;
                        AddProp(layout, Suburb::PropStopSign, cx - c, cy - c, 2);
                        AddProp(layout, Suburb::PropStopSign, cx + c, cy + c, 0);
                        if (Unit(Mix(h ^ 25)) < 0.35f)
                        {
                            AddProp(layout, Suburb::PropArrowSign, cx + c, cy - c, static_cast<int>(Mix(h ^ 26) & 3ull));
                        }
                    }
                    for (int l = 0; l < 2; ++l)
                    {
                        if (Unit(Mix(h ^ (27 + l))) < 0.55f)
                        {
                            const Point at{ cx + (Unit(Mix(h ^ (30 + l))) - 0.5f) * cell * 0.8f, cy + (Unit(Mix(h ^ (32 + l))) - 0.5f) * cell * 0.8f, 0.0f };
                            layout.m_suburbProps.push_back(ChunkLayout::PropPlaced{ at, Unit(Mix(h ^ (34 + l))) * 6.2831853f,
                                l ? Suburb::PropLeafLitterB : Suburb::PropLeafLitter, Point{ 1.0f, 1.0f, 1.0f } });
                        }
                    }
                    // Leaves and puddles lie about on the asphalt (recent rain).
                    if (Unit(Mix(h ^ 9)) < 0.45f)
                    {
                        layout.m_decals.push_back(Decal{ Point{ cx + (Unit(Mix(h ^ 10)) - 0.5f) * cell * 0.5f,
                            cy + (Unit(Mix(h ^ 11)) - 0.5f) * cell * 0.5f, 0.0f }, Unit(Mix(h ^ 12)) * 6.2831853f,
                            1.2f + Unit(Mix(h ^ 13)) * 2.2f, DecalType::Wet });
                    }
                }
            }
        }
    }

    ChunkLayout GenerateChunk(const Settings& settings, int chunkX, int chunkY, int shift)
    {
        if (settings.m_scene == 31)
        {
            // Level 38, the wiki's "Fold Point": Levels 0 to 37 folded into one another. Every 2 x 2 chunks is a piece
            // of another level: mostly rooms (under a roof, lit by their own lights), now and then outside under the
            // sky: wheat fields, houses, trees hung with skeletons, a jungle. Where the pieces meet they don't agree.
            struct Piece { int scene; float ceiling; bool indoor; };
            static const Piece pieces[] = {
                { 0, 3.0f, true }, { 0, 3.0f, true }, { 0, 3.0f, true },  // Level 0's rooms, the most of it
                { 5, 3.0f, true }, { 7, 3.2f, true }, { 9, 2.6f, true }, { 10, 3.0f, true }, { 11, 3.0f, true },
                { 12, 3.6f, true }, { 13, 3.0f, true }, { 14, 3.0f, true }, { 15, 6.0f, true }, { 17, 3.6f, true },
                { 23, 4.5f, true }, { 25, 5.0f, true }, { 26, 2.3f, true }, { 28, 6.0f, true },
                { 2, 3.0f, false }, { 24, 3.0f, false }, { 21, 3.0f, false }, { 8, 3.0f, false } };
            constexpr int count = static_cast<int>(sizeof(pieces) / sizeof(pieces[0]));
            const int rx = chunkX >= 0 ? chunkX / 2 : (chunkX - 1) / 2, ry = chunkY >= 0 ? chunkY / 2 : (chunkY - 1) / 2;
            const Piece& p = (rx == 0 && ry == 0) ? pieces[0] : pieces[Mix(Hash(settings.m_seed, TagZone, rx, ry, 38)) % static_cast<uint64_t>(count)];
            Settings s = settings;
            s.m_scene = p.scene;
            s.m_ceilingHeight = p.ceiling;
            if (p.indoor)
            {
                s.m_wallHeight = 0.0f; // full walls, not the fields' fences
            }
            ChunkLayout layout = GenerateChunk(s, chunkX, chunkY, shift);
            layout.m_roofed = p.indoor;
            if (!p.indoor) // outside: earth over the floor (the scene's second material)
            {
                const float cell = settings.m_cellSize, size = static_cast<float>(settings.m_chunkCells) * cell;
                const float x0 = static_cast<float>(chunkX) * size, y0 = static_cast<float>(chunkY) * size;
                layout.m_sidewalks.push_back(Box{ x0 + size * 0.5f, y0 + size * 0.5f, 0.012f, size, size, 0.02f });
            }
            return layout;
        }
        if (settings.m_style == 3)
        {
            return GenerateFacility(settings, chunkX, chunkY);
        }
        const int n = settings.m_chunkCells;
        const float cell = settings.m_cellSize;
        const float thick = settings.m_wallThickness;
        const float height = settings.m_ceilingHeight;
        // Outdoors the walls are fences and hedges and the pillars are sheds and trees, under a far-off sky.
        const float wallHeight = settings.m_wallHeight > 0.0f ? settings.m_wallHeight : height;
        const float pillarHeight = settings.m_wallHeight > 0.0f ? settings.m_wallHeight * 2.2f : height;
        const int baseX = chunkX * n; // global cell index of this chunk's first column
        const int baseY = chunkY * n;

        // A shifted chunk draws its interior from a new stream; shift 0 keeps the original layout exactly.
        Rng rng(shift == 0 ? Hash(settings.m_seed, TagChunk, chunkX, chunkY) : Hash(settings.m_seed, TagChunk, chunkX, chunkY, shift));

        // Local wall grids. h[x][y]: wall on line y (0..n) spanning cell x. v[x][y]: wall on line x (0..n) spanning cell y.
        std::vector<std::vector<bool>> h(n, std::vector<bool>(n + 1, true));
        std::vector<std::vector<bool>> v(n + 1, std::vector<bool>(n, true));

        // Borders come from the shared hash, so neighbors agree.
        for (int i = 0; i < n; ++i)
        {
            h[i][0] = !IsBorderOpen(settings, false, baseY, baseX + i);
            h[i][n] = !IsBorderOpen(settings, false, baseY + n, baseX + i);
            v[0][i] = !IsBorderOpen(settings, true, baseX, baseY + i);
            v[n][i] = !IsBorderOpen(settings, true, baseX + n, baseY + i);
        }

        // 1. Perfect maze inside the chunk (every cell reachable from every other).
        std::vector<std::vector<bool>> seen(n, std::vector<bool>(n, false));
        std::vector<std::pair<int, int>> stack;
        const int startX = rng.NextInt(n);
        const int startY = rng.NextInt(n);
        seen[startX][startY] = true;
        stack.emplace_back(startX, startY);
        while (!stack.empty())
        {
            const auto [x, y] = stack.back();
            std::pair<int, int> options[4];
            int count = 0;
            if (x + 1 < n && !seen[x + 1][y]) { options[count++] = { x + 1, y }; }
            if (x - 1 >= 0 && !seen[x - 1][y]) { options[count++] = { x - 1, y }; }
            if (y + 1 < n && !seen[x][y + 1]) { options[count++] = { x, y + 1 }; }
            if (y - 1 >= 0 && !seen[x][y - 1]) { options[count++] = { x, y - 1 }; }
            if (count == 0)
            {
                stack.pop_back();
                continue;
            }
            const auto [nx, ny] = options[rng.NextInt(count)];
            if (nx == x)
            {
                h[x][std::max(y, ny)] = false;
            }
            else
            {
                v[std::max(x, nx)][y] = false;
            }
            seen[nx][ny] = true;
            stack.emplace_back(nx, ny);
        }

        // 2. Knock out a share of the remaining interior walls so it loops.
        std::vector<std::pair<bool, std::pair<int, int>>> interior;
        for (int x = 0; x < n; ++x)
        {
            for (int y = 1; y < n; ++y)
            {
                if (h[x][y]) { interior.push_back({ false, { x, y } }); }
            }
        }
        for (int x = 1; x < n; ++x)
        {
            for (int y = 0; y < n; ++y)
            {
                if (v[x][y]) { interior.push_back({ true, { x, y } }); }
            }
        }
        for (size_t i = interior.size(); i > 1; --i) // Fisher-Yates with our RNG
        {
            std::swap(interior[i - 1], interior[static_cast<size_t>(rng.NextInt(static_cast<int>(i)))]);
        }
        const size_t knockCount = static_cast<size_t>(static_cast<float>(interior.size()) * settings.m_openFraction);
        for (size_t i = 0; i < knockCount; ++i)
        {
            const auto& [isVertical, key] = interior[i];
            (isVertical ? v[key.first][key.second] : h[key.first][key.second]) = false;
        }

        // 3. Sometimes one big open room.
        if (rng.NextUnit() < settings.m_roomChance && n >= 3)
        {
            const int rw = 2 + rng.NextInt(2);
            const int rd = 2 + rng.NextInt(2);
            const int rx = rng.NextInt(std::max(1, n - rw));
            const int ry = rng.NextInt(std::max(1, n - rd));
            for (int x = rx; x < std::min(n, rx + rw); ++x)
            {
                for (int y = ry + 1; y < std::min(n, ry + rd); ++y) { h[x][y] = false; }
            }
            for (int x = rx + 1; x < std::min(n, rx + rw); ++x)
            {
                for (int y = ry; y < std::min(n, ry + rd); ++y) { v[x][y] = false; }
            }
        }

        // 3a. Small rooms dotted through the maze: up to four tries per chunk, each one coming true with the
        //     open room chance (0.35 gives about 1.4 small rooms per chunk). 2 x 2 or 2 x 3 cells (8 x 8 m or 8 x 12 m),
        //     clear inside but still walled round by the maze, so they feel like rooms you find, not holes.
        //     Their own random stream, so the rest of the chunk doesn't change when this does.
        {
            Rng roomRng(shift == 0 ? Hash(settings.m_seed, TagSmallRoom, chunkX, chunkY) : Hash(settings.m_seed, TagSmallRoom, chunkX, chunkY, shift));
            for (int attempt = 0; attempt < 4 && n >= 3; ++attempt)
            {
                const bool make = roomRng.NextUnit() < settings.m_roomChance;
                const bool wide = roomRng.NextUnit() < 0.5f;
                const bool long3 = roomRng.NextUnit() < 0.4f;
                const int rw = wide && long3 ? 3 : 2;
                const int rd = !wide && long3 ? 3 : 2;
                const int rx = roomRng.NextInt(std::max(1, n - rw + 1));
                const int ry = roomRng.NextInt(std::max(1, n - rd + 1));
                if (!make)
                {
                    continue;
                }
                for (int x = rx; x < std::min(n, rx + rw); ++x)
                {
                    for (int y = ry + 1; y < std::min(n, ry + rd); ++y) { h[x][y] = false; }
                }
                for (int x = rx + 1; x < std::min(n, rx + rw); ++x)
                {
                    for (int y = ry; y < std::min(n, ry + rd); ++y) { v[x][y] = false; }
                }
            }
        }

        // 3b. The spawn room (the players' first base): a big open room centered on the spawn cell, spanning the
        //     four chunks around the origin. Walled all round, with two doorways side by side in the north
        //     wall, so the back of the room is the safe end to build in. A hallway loops around the outside of it, so every part of the
        //     maze that used to connect through the room still connects. Both chunks sharing a border apply
        //     the same rule, so they agree.
        const int r = settings.m_spawnRoomRadius;
        auto inRoom = [r](int gx, int gy) { return gx >= -r && gx <= r && gy >= -r && gy <= r; };
        auto inRing = [r, &inRoom](int gx, int gy)
        { return !inRoom(gx, gy) && gx >= -r - 1 && gx <= r + 1 && gy >= -r - 1 && gy <= r + 1; };
        // The edge between two side-by-side cells: true = wall, false = open, -1 = leave as the maze made it.
        auto spawnRule = [&](int ax, int ay, int bx, int by) -> int
        {
            const bool a = inRoom(ax, ay);
            const bool b = inRoom(bx, by);
            if (a && b)
            {
                return 0;
            }
            if (a != b)
            {
                // Both doorways in the north wall, one cell in from each side (solid wall between them).
                const int doorX = std::max(1, r - 1);
                const bool northEdge = (ay == r && by == r + 1) || (ay == r + 1 && by == r);
                const bool door = ax == bx && (ax == doorX || ax == -doorX) && northEdge;
                return door ? 0 : 1;
            }
            if (inRing(ax, ay) && inRing(bx, by))
            {
                return 0;
            }
            return -1;
        };
        if (r > 0)
        {
            for (int x = 0; x < n; ++x)
            {
                for (int y = 0; y <= n; ++y)
                {
                    // h[x][y] separates cells (x, y - 1) and (x, y)
                    const int rule = spawnRule(baseX + x, baseY + y - 1, baseX + x, baseY + y);
                    if (rule >= 0) { h[x][y] = rule == 1; }
                }
            }
            for (int x = 0; x <= n; ++x)
            {
                for (int y = 0; y < n; ++y)
                {
                    // v[x][y] separates cells (x - 1, y) and (x, y)
                    const int rule = spawnRule(baseX + x - 1, baseY + y, baseX + x, baseY + y);
                    if (rule >= 0) { v[x][y] = rule == 1; }
                }
            }
        }

        ChunkLayout layout;
        layout.m_chunkX = chunkX;
        layout.m_chunkY = chunkY;
        const float originX = static_cast<float>(baseX) * cell;
        const float originY = static_cast<float>(baseY) * cell;
        const float chunkSize = static_cast<float>(n) * cell;

        // 4. Walls: one fixed-size segment per cell edge (cell + thickness long), so the wallpaper texture maps 1:1.
        //    Lines y = 0..n-1 and x = 0..n-1 only (the north/east lines are the neighbors').
        for (int y = 0; y < n; ++y)
        {
            for (int x = 0; x < n; ++x)
            {
                if (h[x][y])
                {
                    layout.m_walls.push_back(Box{ originX + (static_cast<float>(x) + 0.5f) * cell, originY + static_cast<float>(y) * cell,
                                                  wallHeight * 0.5f, cell + thick, thick, wallHeight });
                }
            }
        }
        for (int x = 0; x < n; ++x)
        {
            for (int y = 0; y < n; ++y)
            {
                if (v[x][y])
                {
                    layout.m_walls.push_back(Box{ originX + static_cast<float>(x) * cell, originY + (static_cast<float>(y) + 0.5f) * cell,
                                                  wallHeight * 0.5f, thick, cell + thick, wallHeight });
                }
            }
        }

        // 5. Pillars on interior corners that no wall touches.
        for (int x = 1; x < n; ++x)
        {
            for (int y = 1; y < n; ++y)
            {
                const bool touching = h[x - 1][y] || h[x][y] || v[x][y - 1] || v[x][y];
                const int gx = baseX + x;
                const int gy = baseY + y;
                const bool roomInside = inRoom(gx - 1, gy - 1) && inRoom(gx, gy - 1) && inRoom(gx - 1, gy) && inRoom(gx, gy);
                const float pillarRoll = rng.NextUnit(); // always drawn, so the rest of the chunk stays the same
                if (!touching && !roomInside && pillarRoll < settings.m_pillarChance)
                {
                    layout.m_pillars.push_back(Box{ originX + static_cast<float>(x) * cell, originY + static_cast<float>(y) * cell, pillarHeight * 0.5f,
                                                    settings.m_pillarSize, settings.m_pillarSize, pillarHeight });
                }
            }
        }

        // 6. Floor and ceiling slabs.
        layout.m_floor = Box{ originX + chunkSize * 0.5f, originY + chunkSize * 0.5f, -0.05f, chunkSize, chunkSize, 0.1f };
        layout.m_ceiling = Box{ originX + chunkSize * 0.5f, originY + chunkSize * 0.5f, height + 0.05f, chunkSize, chunkSize, 0.1f };

        // 6b. Level 0's end of Breach 4-A: the hole the Foundation punched through the spawn room's south wall.
        if (settings.m_style == 0 && settings.m_catalog < 0 && settings.m_spawnRoomRadius > 0 && Level0Breach::X >= originX && Level0Breach::X < originX + chunkSize &&
            Level0Breach::Y >= originY && Level0Breach::Y < originY + chunkSize)
        {
            AddBreachFrame(layout, Level0Breach::X, Level0Breach::Y);
            // Sealed: the generator draws its glowing seam (it opens a crack for a Foundation delivery).
        }

        // 7. Lights, decided per global cell (independent of chunk generation order).
        //    Lit areas: mostly working, some flickering, a few dead. Dark zones: mostly missing, some dead, rare flicker.
        //    The spawn room is mostly lit: the cells around spawn always work, elsewhere some lights are out.
        //    Working lights: 0.66 is the original balance. Fewer working lights (ray tracing) turns the difference
        //    mostly into dead fixtures and a bit more flicker; the spawn room loses some too. Dark zones don't change.
        const float share = std::clamp(settings.m_lightShare, 0.1f, 1.0f);
        const float working = std::clamp(settings.m_workingLights, 0.05f, 0.9f) * share;
        const float fewer = std::max(0.0f, 0.66f - working);
        const float litFlicker = std::min(0.94f, working + 0.16f + fewer * 0.25f);
        const float spawnDead = 1.0f - (1.0f - std::min(0.9f, 0.20f + fewer * 0.5f)) * share;
        const float spawnFlicker = spawnDead + 0.06f + fewer * 0.1f;
        for (int x = 0; x < n; ++x)
        {
            for (int y = 0; y < n; ++y)
            {
                const int gx = baseX + x;
                const int gy = baseY + y;
                const Point at{ (static_cast<float>(gx) + 0.5f) * cell, (static_cast<float>(gy) + 0.5f) * cell, height };
                if (settings.m_lightSpacing > 1 && Mod(gx + gy, settings.m_lightSpacing) != 0 && !(gx == 0 && gy == 0))
                {
                    continue; // no fixture in this cell (Level 2's bulbs are spread out)
                }
                if (inRoom(gx, gy))
                {
                    // Mostly lit, but it has been here a while: about one light in five is dead and a few flicker.
                    // The spawn cell and the cells next to it always work, so you never start in the dark.
                    const bool corner = r > 0 && gx == r && gy == r;
                    const bool nearSpawn = std::abs(gx) + std::abs(gy) <= 1;
                    const float spawnRoll = Unit(Hash(settings.m_seed, TagSpawnLight, gx, gy));
                    LightState state = LightState::Working;
                    if (corner) { state = LightState::Flickering; }
                    else if (!nearSpawn && spawnRoll < spawnDead) { state = LightState::Dead; }
                    else if (!nearSpawn && spawnRoll < spawnFlicker) { state = LightState::Flickering; }
                    layout.m_lights.push_back(Light{ at, state });
                    continue;
                }
                const bool dark = DarkZoneValue(settings, gx, gy) > 1.0f - settings.m_darkZoneShare;
                const float roll = Unit(Hash(settings.m_seed, TagLight, gx, gy));
                if (dark)
                {
                    if (roll < 0.05f) { layout.m_lights.push_back(Light{ at, LightState::Flickering }); }
                    else if (roll < 0.35f) { layout.m_lights.push_back(Light{ at, LightState::Dead }); }
                    // otherwise missing: pitch black
                }
                else
                {
                    if (roll < working) { layout.m_lights.push_back(Light{ at, LightState::Working }); }
                    else if (roll < working + 0.04f) { layout.m_lights.push_back(Light{ at, LightState::Dying }); }
                    else if (roll < litFlicker) { layout.m_lights.push_back(Light{ at, LightState::Flickering }); }
                    else if (roll < 0.94f) { layout.m_lights.push_back(Light{ at, LightState::Dead }); }
                }
            }
        }

        // 8. Floor stains: wet spots, worn patches, mold (more damp and mold in the dark).
        for (int x = 0; x < n; ++x)
        {
            for (int y = 0; y < n; ++y)
            {
                const int gx = baseX + x;
                const int gy = baseY + y;
                const uint64_t hd = Hash(settings.m_seed, TagDecal, gx, gy);
                const bool dark = DarkZoneValue(settings, gx, gy) > 1.0f - settings.m_darkZoneShare;
                const float chance = settings.m_decalChance * (dark ? 1.6f : 1.0f);
                if (Unit(hd) >= chance)
                {
                    continue;
                }
                const float kind = Unit(Mix(hd ^ 1));
                const DecalType type = kind < (dark ? 0.4f : 0.5f) ? DecalType::Wet
                                     : (kind < (dark ? 0.65f : 0.85f) ? DecalType::Worn : DecalType::Mold);
                const float ox = (Unit(Mix(hd ^ 2)) - 0.5f) * cell * 0.6f;
                const float oy = (Unit(Mix(hd ^ 3)) - 0.5f) * cell * 0.6f;
                layout.m_decals.push_back(Decal{
                    Point{ (static_cast<float>(gx) + 0.5f) * cell + ox, (static_cast<float>(gy) + 0.5f) * cell + oy, 0.0f },
                    Unit(Mix(hd ^ 4)) * 6.2831853f,
                    (1.5f + Unit(Mix(hd ^ 5)) * 1.8f) * (settings.m_style == 1 ? 1.6f : 1.0f), // Level 1: big puddles
                    type });
            }
        }

        // 9. Props. Their own random stream per cell or wall, so they never shift the rest of the layout.
        if (settings.m_style == 1 && settings.m_propChance > 0.0f)
        {
            // Crates and pallets of crates standing about the bays, off the middle so the strip lights stay clear.
            for (int x = 0; x < n; ++x)
            {
                for (int y = 0; y < n; ++y)
                {
                    const int gx = baseX + x;
                    const int gy = baseY + y;
                    if (inRoom(gx, gy))
                    {
                        continue; // the arrival area stays clear
                    }
                    const uint64_t hp = Hash(settings.m_seed, TagProp, gx, gy);
                    if (Unit(hp) >= settings.m_propChance)
                    {
                        continue;
                    }
                    const int count = 1 + static_cast<int>(Unit(Mix(hp ^ 1)) * 3.0f); // 1-3 crates in a cluster
                    const float cx = (static_cast<float>(gx) + 0.5f) * cell + (Unit(Mix(hp ^ 2)) - 0.5f) * cell * 0.45f;
                    const float cy = (static_cast<float>(gy) + 0.5f) * cell + (Unit(Mix(hp ^ 3)) - 0.5f) * cell * 0.45f;
                    for (int i = 0; i < count; ++i)
                    {
                        const float size = 1.0f + Unit(Mix(hp ^ (10 + i))) * 0.5f;
                        const bool stacked = Unit(Mix(hp ^ (20 + i))) < 0.35f;
                        const float px = cx + static_cast<float>(i % 2) * 1.6f;
                        const float py = cy + static_cast<float>(i / 2) * 1.6f;
                        layout.m_props.push_back(Box{ px, py, size * 0.5f, size, size, size });
                        if (stacked)
                        {
                            const float top = size * 0.8f;
                            layout.m_props.push_back(Box{ px, py, size + top * 0.5f, top, top, top });
                        }
                    }
                }
            }
        }
        else if (settings.m_style == 2 && settings.m_propChance > 0.0f)
        {
            // Pipes along the tunnel walls: a run near the ceiling on most walls, sometimes a second one low down.
            const size_t wallCount = layout.m_walls.size();
            for (size_t i = 0; i < wallCount; ++i)
            {
                const Box wall = layout.m_walls[i];
                const uint64_t hp = Hash(settings.m_seed, TagProp,
                    static_cast<int64_t>(std::floor(wall.m_cx * 2.0f)), static_cast<int64_t>(std::floor(wall.m_cy * 2.0f)));
                if (Unit(hp) >= settings.m_propChance)
                {
                    continue;
                }
                const bool alongX = wall.m_sx > wall.m_sy;
                const float side = Unit(Mix(hp ^ 1)) < 0.5f ? -1.0f : 1.0f;
                const int runs = Unit(Mix(hp ^ 2)) < 0.3f ? 2 : 1;
                for (int r2 = 0; r2 < runs; ++r2)
                {
                    const float pipe = r2 == 0 ? 0.22f : 0.14f;
                    const float z = r2 == 0 ? height - 0.3f : 0.45f;
                    const float offset = thick * 0.5f + pipe * 0.5f + 0.04f;
                    layout.m_props.push_back(alongX
                        ? Box{ wall.m_cx, wall.m_cy + side * offset, z, wall.m_sx, pipe, pipe }
                        : Box{ wall.m_cx + side * offset, wall.m_cy, z, pipe, wall.m_sy, pipe });
                }
            }
        }

        // Level 0, the wiki's "Threshold", in full: its sub-areas, one per chunk (Level0Zone), and its way out.
        //   Pillars: the walls gone, an enormous grid of columns, the carpet shallower (drier).
        //   Arches: every wall an archway, the carpet deep and wet.
        //   Holes: pitch-black pits in grid clusters; step in and you fall, to nobody knows where (exit kind 8).
        //   Blackout Zones: no light at all, ankle-deep fluid pooled on the floor.
        //   Red Rooms: a red shift in the light (EndlessLevelComponent), sticky carpet; once well inside, the way out
        //   closes on itself.
        //   The way out (any sub-area): now and then a flickering wall; throw yourself through it into Level 1 (kind 7).
        if (settings.m_style == 0 && settings.m_catalog < 0 && settings.m_scene == 0)
        {
            const int zone = Level0Zone(settings, chunkX, chunkY);
            const float ceilH = settings.m_ceilingHeight;
            const float t = settings.m_wallThickness;
            auto inChunkXY = [&](float x, float y) { return x >= originX && x < originX + chunkSize && y >= originY && y < originY + chunkSize; };
            if (zone == 1)
            {
                layout.m_walls.clear();
                layout.m_pillars.clear();
                for (int x = 0; x < n; ++x)
                {
                    for (int y = 0; y < n; ++y)
                    {
                        layout.m_pillars.push_back(Box{ originX + static_cast<float>(x) * cell, originY + static_cast<float>(y) * cell, ceilH * 0.5f, 0.6f, 0.6f, ceilH });
                    }
                }
                layout.m_decals.erase(std::remove_if(layout.m_decals.begin(), layout.m_decals.end(), [](const Decal& d) { return d.m_type == DecalType::Wet; }), layout.m_decals.end());
            }
            else if (zone == 2)
            {
                // each wall segment becomes an archway: two piers and the arch over the gap
                std::vector<Box> walls;
                walls.swap(layout.m_walls);
                for (const Box& w : walls)
                {
                    const bool alongX = w.m_sx > w.m_sy;
                    const float len = alongX ? w.m_sx : w.m_sy, gap = std::min(1.8f, len * 0.45f), pier = (len - gap) * 0.5f;
                    for (int k = -1; k <= 1; k += 2)
                    {
                        const float off = static_cast<float>(k) * (gap + pier) * 0.5f;
                        layout.m_walls.push_back(alongX ? Box{ w.m_cx + off, w.m_cy, w.m_cz, pier, w.m_sy, w.m_sz } : Box{ w.m_cx, w.m_cy + off, w.m_cz, w.m_sx, pier, w.m_sz });
                    }
                    const float lintel = 0.75f;
                    layout.m_walls.push_back(alongX ? Box{ w.m_cx, w.m_cy, w.m_sz - lintel * 0.5f, gap, w.m_sy, lintel } : Box{ w.m_cx, w.m_cy, w.m_sz - lintel * 0.5f, w.m_sx, gap, lintel });
                }
                for (int x = 0; x < n; ++x)
                {
                    for (int y = 0; y < n; ++y)
                    {
                        const uint64_t hw = Hash(settings.m_seed, TagDecal, baseX + x, baseY + y, 612);
                        if (Unit(hw) < 0.7f)
                        {
                            layout.m_decals.push_back(Decal{ Point{ originX + (static_cast<float>(x) + 0.5f) * cell, originY + (static_cast<float>(y) + 0.5f) * cell, 0.0f },
                                                             Unit(Mix(hw ^ 1)) * 6.28f, 2.2f + Unit(Mix(hw ^ 2)) * 1.4f, DecalType::Wet });
                        }
                    }
                }
            }
            else if (zone == 3)
            {
                // a grid cluster of pits, a cell apart
                const int gx0 = 1 + static_cast<int>(Unit(Hash(settings.m_seed, TagZone, chunkX, chunkY, 613)) * static_cast<float>(std::max(1, n - 4)));
                const int gy0 = 1 + static_cast<int>(Unit(Hash(settings.m_seed, TagZone, chunkX, chunkY, 614)) * static_cast<float>(std::max(1, n - 4)));
                for (int x = gx0; x < std::min(n - 1, gx0 + 4); ++x)
                {
                    for (int y = gy0; y < std::min(n - 1, gy0 + 4); ++y)
                    {
                        if (Unit(Hash(settings.m_seed, TagZone, baseX + x, baseY + y, 615)) < 0.25f) { continue; }
                        const float hx = originX + (static_cast<float>(x) + 0.5f) * cell, hy = originY + (static_cast<float>(y) + 0.5f) * cell;
                        const float half = cell * 0.3f;
                        layout.m_voids.push_back(Box{ hx, hy, 0.012f, half * 2.0f, half * 2.0f, 0.02f });
                        layout.m_exits.push_back(ChunkLayout::Exit{ Point{ hx, hy, 0.0f }, 0.0f, 8, half - 0.2f, half - 0.2f });
                    }
                }
            }
            else if (zone == 4)
            {
                layout.m_lights.clear();
                for (int x = 0; x < n; ++x)
                {
                    for (int y = 0; y < n; ++y)
                    {
                        const uint64_t hw = Hash(settings.m_seed, TagDecal, baseX + x, baseY + y, 616);
                        if (Unit(hw) < 0.55f)
                        {
                            const float px = originX + (static_cast<float>(x) + 0.5f) * cell, py = originY + (static_cast<float>(y) + 0.5f) * cell;
                            layout.m_water.push_back(Box{ px, py, 0.07f, cell * 0.8f, cell * 0.8f, 0.14f }); // ankle-deep
                            layout.m_decals.push_back(Decal{ Point{ px, py, 0.0f }, Unit(Mix(hw ^ 1)) * 6.28f, cell * 0.9f, DecalType::Wet });
                        }
                    }
                }
            }
            else if (zone == 5)
            {
                for (int x = 0; x < n; ++x)
                {
                    for (int y = 0; y < n; ++y)
                    {
                        const uint64_t hw = Hash(settings.m_seed, TagDecal, baseX + x, baseY + y, 617);
                        layout.m_decals.push_back(Decal{ Point{ originX + (static_cast<float>(x) + 0.5f) * cell, originY + (static_cast<float>(y) + 0.5f) * cell, 0.0f },
                                                         Unit(hw) * 6.28f, cell * 0.95f, DecalType::Worn }); // the thick, sticky carpet
                    }
                }
            }
            // The flickering wall: on a wall segment now and then (not in the Red Rooms), a way through into Level 1.
            if (zone != 5 && !layout.m_walls.empty() && Unit(Hash(settings.m_seed, TagExit, chunkX, chunkY, 618)) < 0.12f)
            {
                const Box& w = layout.m_walls[static_cast<size_t>(Mix(Hash(settings.m_seed, TagExit, chunkX, chunkY, 619)) % layout.m_walls.size())];
                const bool alongX = w.m_sx > w.m_sy;
                if (w.m_sz > 2.0f && inChunkXY(w.m_cx, w.m_cy))
                {
                    const float face = (alongX ? w.m_sy : w.m_sx) * 0.5f + 0.03f;
                    const float fx = alongX ? w.m_cx : w.m_cx - face, fy = alongX ? w.m_cy - face : w.m_cy;
                    layout.m_voids.push_back(alongX ? Box{ fx, fy, 1.15f, 1.1f, 0.04f, 2.3f } : Box{ fx, fy, 1.15f, 0.04f, 1.1f, 2.3f });
                    layout.m_exits.push_back(ChunkLayout::Exit{ Point{ fx, fy, 0.0f }, 0.0f, 7, alongX ? 0.6f : 0.45f, alongX ? 0.45f : 0.6f });
                }
            }
            (void)t;
        }

        // Level 2, the wiki's "Abandoned Utility Halls", in full: the machinery and what was left in the tunnels (tool boxes,
        // step ladders, trolleys, oil drums, dismantled machine parts, generators, papers, folding chairs), the drums now and
        // then with Almond Water beside them, the pipes leaking (drips and puddles), and now and then an unreasonably hot
        // stretch (Level2Hot: it hurts to stay; EndlessLevelComponent). Its lights (sparse, white or orange, violet emergency
        // ones here and there) are coloured by EndlessLevelComponent.
        if (settings.m_style == 2 && settings.m_catalog < 0 && settings.m_scene == 0)
        {
            static const char* const along[14] = { "Toolbox", "StepLadder", "OilBarrel", "ChemicalDrums", "DrumCluster", "MaintenanceCart",
                                                    "RollingToolChest", "EngineBlock", "PortableGenerator", "PaperStack", "ValveManifold",
                                                    "GaugePanel", "PlasticChair", "OilBarrel" };
            int index = 3000;
            const size_t wallCount = layout.m_walls.size();
            for (size_t i = 0; i < wallCount; ++i)
            {
                const Box w = layout.m_walls[i];
                const uint64_t hc = Hash(settings.m_seed, TagClutter, static_cast<int64_t>(std::floor(w.m_cx * 2.0f)), static_cast<int64_t>(std::floor(w.m_cy * 2.0f)), 620);
                const bool alongX = w.m_sx > w.m_sy;
                const float side = Unit(Mix(hc ^ 1)) < 0.5f ? -1.0f : 1.0f;
                const float off = settings.m_wallThickness * 0.5f + 0.45f;
                const float x = alongX ? w.m_cx + (Unit(Mix(hc ^ 2)) - 0.5f) * w.m_sx * 0.6f : w.m_cx + side * off;
                const float y = alongX ? w.m_cy + side * off : w.m_cy + (Unit(Mix(hc ^ 2)) - 0.5f) * w.m_sy * 0.6f;
                if (x < originX || x >= originX + chunkSize || y < originY || y >= originY + chunkSize)
                {
                    continue;
                }
                const float yaw = alongX ? (side < 0.0f ? 0.0f : 3.1415927f) : (side < 0.0f ? -1.5708f : 1.5708f);
                if (Unit(hc) < 0.22f)
                {
                    const char* name = along[static_cast<int>(Unit(Mix(hc ^ 3)) * 13.99f)];
                    const int k = ClutterKind(name);
                    if (k >= 0)
                    {
                        layout.m_clutter.push_back(ChunkLayout::Clutter{ Point{ x, y, 0.0f }, yaw, k });
                        const bool drum = std::strcmp(name, "OilBarrel") == 0 || std::strcmp(name, "DrumCluster") == 0 || std::strcmp(name, "ChemicalDrums") == 0;
                        if (drum && Unit(Mix(hc ^ 4)) < 0.35f)
                        {
                            // what the drum held: Almond Water, ladled into a bottle and left by it
                            layout.m_pickups.push_back(ChunkLayout::Pickup{ Point{ x + (alongX ? 0.6f : 0.0f), y + (alongX ? 0.0f : 0.6f), 0.0f }, 3, index++ });
                        }
                    }
                }
                else if (Unit(hc) < 0.3f)
                {
                    // a leaking pipe overhead: dripping into a puddle
                    layout.m_drips.push_back(ChunkLayout::Drip{ x, y, settings.m_ceilingHeight - 0.35f, 0.0f, 1.0f + 2.0f * Unit(Mix(hc ^ 5)), Unit(Mix(hc ^ 6)) * 3.0f });
                    layout.m_decals.push_back(Decal{ Point{ x, y, 0.0f }, Unit(Mix(hc ^ 7)) * 6.28f, 0.9f + Unit(Mix(hc ^ 8)) * 0.8f, DecalType::Wet });
                }
            }
            // debris across the floor: paper, broken bulb glass
            for (int x = 0; x < n; ++x)
            {
                for (int y = 0; y < n; ++y)
                {
                    const uint64_t hd = Hash(settings.m_seed, TagDecal, baseX + x, baseY + y, 621);
                    if (Unit(hd) < 0.12f)
                    {
                        const int k = ClutterKind("Papers");
                        if (k >= 0)
                        {
                            layout.m_clutter.push_back(ChunkLayout::Clutter{ Point{ originX + (static_cast<float>(x) + 0.5f) * cell, originY + (static_cast<float>(y) + 0.5f) * cell, 0.0f },
                                                                             Unit(Mix(hd ^ 1)) * 6.28f, k });
                        }
                    }
                }
            }
        }

        // Level 1, the wiki's "Habitable Zone", in full: its two zones and what's in them. The halls are the warehouse
        // bays above; here the corridors (whole chunks of tight, dim concrete passages, one hanging bulb to a room, no
        // strip lights), the Aquila sector's leaking ceiling pipes (water dripping into puddles), the crates as real
        // crates (now and then one marked RATIONS), the groups' landmark cloths with Almond Water left under them,
        // mattresses. Walking far enough (900 m on) the pipes take over, until Level 2 (EndlessLevelComponent).
        // Kinds: 129 crate, 130 rations crate, 131 hanging bulb, 132 ceiling pipes, 133 mattress, 134 landmark cloth.
        if (settings.m_style == 1 && settings.m_scene == 0 && settings.m_catalog < 0)
        {
            const float ceil = settings.m_ceilingHeight;
            const float far = std::sqrt(originX * originX + originY * originY);
            const bool spawn = chunkX == 0 && chunkY == 0;
            const bool corridors = !spawn && Unit(Hash(settings.m_seed, TagZone, chunkX >> 1, chunkY >> 1, 600)) < 0.3f;
            auto inChunkXY = [&](float x, float y) { return x >= originX && x < originX + chunkSize && y >= originY && y < originY + chunkSize; };
            auto place = [&](int kind, float x, float y, float z, float yaw) { if (inChunkXY(x, y)) { layout.m_placed.push_back({ Point{ x, y, z }, yaw, kind }); } };
            // The crates: the stand-in boxes become the real thing, once their Hearth Forge models are in (they wait on
            // Forge's texture painting; until then the boxes stay).
            constexpr bool ForgeCrates = false;
            if (ForgeCrates)
            {
                std::vector<Box> crates;
                crates.swap(layout.m_props);
                for (const Box& b : crates)
                {
                    const uint64_t hc = Hash(settings.m_seed, TagProp, static_cast<int>(std::floor(b.m_cx * 4.0f)), static_cast<int>(std::floor(b.m_cy * 4.0f)), 601);
                    const bool upper = b.m_cz > b.m_sz; // a stacked one
                    place(Unit(hc) < 0.08f ? 130 : 129, b.m_cx, b.m_cy, upper ? b.m_cz - b.m_sz * 0.5f : 0.0f, (Unit(Mix(hc ^ 1)) - 0.5f) * 0.6f);
                    layout.m_blockers.push_back(Box{ b.m_cx, b.m_cy, (upper ? b.m_cz : 0.6f), 1.2f, 1.2f, upper ? b.m_sz : 1.2f });
                }
            }
            if (corridors)
            {
                // Each bay split down its middle by a concrete wall with a doorway in it: 4 m passages that run on and on.
                for (int x = 0; x < n; ++x)
                {
                    for (int y = 0; y < n; ++y)
                    {
                        const int gx = baseX + x, gy = baseY + y;
                        if (inRoom(gx, gy)) { continue; }
                        const uint64_t hw = Hash(settings.m_seed, TagZone, gx, gy, 602);
                        const float x0 = originX + static_cast<float>(x) * cell, y0 = originY + static_cast<float>(y) * cell;
                        const bool alongX = Unit(hw) < 0.5f;
                        const float gap = 1.6f, at = 1.2f + Unit(Mix(hw ^ 1)) * (cell - 2.4f - gap);
                        const float t = settings.m_wallThickness;
                        const float a0 = 0.0f, a1 = at, b0 = at + gap, b1 = cell;
                        for (int k = 0; k < 2; ++k)
                        {
                            const float p0 = k ? b0 : a0, p1 = k ? b1 : a1;
                            if (p1 - p0 < 0.2f) { continue; }
                            layout.m_walls.push_back(alongX ? Box{ x0 + (p0 + p1) * 0.5f, y0 + cell * 0.5f, ceil * 0.5f, p1 - p0, t, ceil }
                                                            : Box{ x0 + cell * 0.5f, y0 + (p0 + p1) * 0.5f, ceil * 0.5f, t, p1 - p0, ceil });
                        }
                        // one bulb hanging in each passage, now and then out
                        for (int s = 0; s < 2; ++s)
                        {
                            if (Unit(Mix(hw ^ (5 + s))) < 0.25f) { continue; }
                            const float bx = alongX ? x0 + cell * 0.5f : x0 + cell * (s ? 0.75f : 0.25f);
                            const float by = alongX ? y0 + cell * (s ? 0.75f : 0.25f) : y0 + cell * 0.5f;
                            place(131, bx, by, ceil - 1.1f, 0.0f);
                        }
                        if (Unit(Mix(hw ^ 9)) < 0.06f) { place(133, x0 + cell * 0.25f, y0 + cell * 0.25f, 0.0f, Unit(Mix(hw ^ 10)) * 6.28f); }
                    }
                }
                // Dim in the corridors: most of the strip lights gone, the bulbs hanging where the light still falls.
                layout.m_lights.erase(std::remove_if(layout.m_lights.begin(), layout.m_lights.end(), [&](const Light& l)
                    { return Unit(Hash(settings.m_seed, TagLight, static_cast<int>(std::floor(l.m_position.m_x)), static_cast<int>(std::floor(l.m_position.m_y)), 605)) < 0.6f; }),
                    layout.m_lights.end());
            }
            // The Aquila sector's ceiling pipes: runs along the bays, leaking. Past 900 m from the start they crowd in.
            const float pipeOdds = far > 900.0f ? AZStd::min(0.9f, 0.3f + (far - 900.0f) / 400.0f) : 0.22f;
            for (int x = 0; x < n; ++x)
            {
                for (int y = 0; y < n; ++y)
                {
                    const int gx = baseX + x, gy = baseY + y;
                    const uint64_t hp = Hash(settings.m_seed, TagProp, gx, gy, 603);
                    if (Unit(hp) >= pipeOdds) { continue; }
                    const float x0 = originX + static_cast<float>(x) * cell, y0 = originY + static_cast<float>(y) * cell;
                    const float py = y0 + 0.9f + Unit(Mix(hp ^ 1)) * (cell - 1.8f);
                    place(132, x0 + cell * 0.25f, py, ceil - 0.55f, 0.0f);
                    place(132, x0 + cell * 0.75f, py, ceil - 0.55f, 0.0f);
                    for (int k = 0; k < 2; ++k)
                    {
                        if (Unit(Mix(hp ^ (2 + k))) < 0.6f)
                        {
                            const float dx = x0 + 0.8f + Unit(Mix(hp ^ (4 + k))) * (cell - 1.6f);
                            layout.m_drips.push_back(ChunkLayout::Drip{ dx, py, ceil - 0.7f, 0.0f, 1.2f + 2.0f * Unit(Mix(hp ^ (6 + k))), Unit(Mix(hp ^ (8 + k))) * 3.0f });
                            layout.m_decals.push_back(Decal{ Point{ dx, py, 0.0f }, Unit(Mix(hp ^ (10 + k))) * 6.28f, 1.4f + Unit(Mix(hp ^ (12 + k))), DecalType::Wet });
                        }
                    }
                }
            }
            // The groups' landmark cloths on the columns, Almond Water (and a note) left on the floor under them.
            int index = 2000;
            for (const Box& p : layout.m_pillars)
            {
                const uint64_t hl = Hash(settings.m_seed, TagProp, static_cast<int>(std::floor(p.m_cx)), static_cast<int>(std::floor(p.m_cy)), 604);
                if (Unit(hl) > 0.05f || !inChunkXY(p.m_cx, p.m_cy)) { continue; }
                const float fy = p.m_cy - p.m_sy * 0.5f - 0.04f;
                place(134, p.m_cx, fy, 0.0f, 3.1415927f);
                layout.m_pickups.push_back(ChunkLayout::Pickup{ Point{ p.m_cx, fy - 0.5f, 0.0f }, 3, index++ });
                if (Unit(Mix(hl ^ 1)) < 0.4f) { layout.m_pickups.push_back(ChunkLayout::Pickup{ Point{ p.m_cx + 0.5f, fy - 0.6f, 0.0f }, 4, index++ }); }
            }
        }

        // 10. Now and then a noclip spot: a tear in the level that drops you into the next one.
        if (settings.m_noclipChance > 0.0f)
        {
            const uint64_t hn = Hash(settings.m_seed, TagNoclip, chunkX, chunkY);
            const bool nearOrigin = std::abs(chunkX) + std::abs(chunkY) <= 1; // never right by the arrival area
            if (!nearOrigin && Unit(hn) < settings.m_noclipChance)
            {
                const int cx = static_cast<int>(Mix(hn ^ 1) % static_cast<uint64_t>(n));
                const int cy = static_cast<int>(Mix(hn ^ 2) % static_cast<uint64_t>(n));
                layout.m_noclipSpots.push_back(Point{ (static_cast<float>(baseX + cx) + 0.5f) * cell, (static_cast<float>(baseY + cy) + 0.5f) * cell, 0.0f });
            }
        }

        // 11. Supplies lying about: scrap, wire, fuel, Almond Water, Foundation documents, odd samples; never inside the spawn room.
        if (settings.m_pickupChance > 0.0f && settings.m_style <= 2)
        {
            const int r = settings.m_spawnRoomRadius;
            int index = 0;
            for (int cy = 0; cy < n; ++cy)
            {
                for (int cx = 0; cx < n; ++cx)
                {
                    const int gx = baseX + cx;
                    const int gy = baseY + cy;
                    if (gx >= -r && gx <= r && gy >= -r && gy <= r)
                    {
                        continue;
                    }
                    const uint64_t hp = Hash(settings.m_seed, TagPickup, gx, gy);
                    if (Unit(hp) >= settings.m_pickupChance)
                    {
                        continue;
                    }
                    const float roll = Unit(Mix(hp ^ 3));
                    // Scrap (most), wire, fuel, Almond Water, a Foundation document, an odd sample (rarest).
                    const int kind = roll < 0.42f ? 0 : (roll < 0.64f ? 1 : (roll < 0.77f ? 2 : (roll < 0.87f ? 3 : (roll < 0.96f ? 4 : 5))));
                    const float jx = (Unit(Mix(hp ^ 4)) - 0.5f) * 0.4f * cell;
                    const float jy = (Unit(Mix(hp ^ 5)) - 0.5f) * 0.4f * cell;
                    layout.m_pickups.push_back(ChunkLayout::Pickup{
                        Point{ (static_cast<float>(gx) + 0.5f) * cell + jx, (static_cast<float>(gy) + 0.5f) * cell + jy, 0.0f }, kind, index++ });
                }
            }
        }

        // 12. Clutter: anything can end up in the Backrooms. Per cell, one of: props against its walls, one thing
        //     standing in the open, a big thing or a little scene in an open cell; plus small things lying about.
        //     Room is kept so every doorway and walkway stays passable: wall props keep out of the corners and
        //     within a band along the wall, free props keep to the middle, and the spawn room stays clear to build in.
        if (settings.m_clutterChance > 0.0f && settings.m_style <= 2)
        {
            using namespace Clutter;
            const int level = settings.m_style;
            const float inner = cell * 0.5f - thick * 0.5f;               // cell middle to a wall's face
            const float band = std::min(0.95f, cell * 0.25f);              // how deep wall props may be
            const float span = inner - band - 0.05f;                        // half the usable length of a wall
            const float middle = inner - band - 0.05f;                      // free props keep within this of the middle
            const float open = cell * 0.5f - 0.25f;                         // open cells: half-size for big things and scenes

            auto pick = [&](Place place, uint64_t h, auto&& fits) -> int
            {
                int total = 0;
                for (int k = 0; k < KindCount; ++k)
                {
                    if (Kinds[k].m_place == place && KindWeight(settings, k, level) > 0 && fits(Kinds[k])) { total += KindWeight(settings, k, level); }
                }
                if (total == 0) { return -1; }
                int roll = static_cast<int>(Mix(h) % static_cast<uint64_t>(total));
                for (int k = 0; k < KindCount; ++k)
                {
                    if (Kinds[k].m_place == place && KindWeight(settings, k, level) > 0 && fits(Kinds[k]))
                    {
                        roll -= KindWeight(settings, k, level);
                        if (roll < 0) { return k; }
                    }
                }
                return -1;
            };
            auto radius = [](const Kind& k) { return 0.5f * std::sqrt(k.m_width * k.m_width + k.m_depth * k.m_depth); };
            auto lowPipe = [&](float wx, float wy, float sideSign) // Level 2: a low pipe run on this side of this wall
            {
                if (settings.m_style != 2) { return false; }
                const uint64_t hp = Hash(settings.m_seed, TagProp, static_cast<int64_t>(std::floor(wx * 2.0f)), static_cast<int64_t>(std::floor(wy * 2.0f)));
                if (Unit(hp) >= settings.m_propChance) { return false; }
                const float side = Unit(Mix(hp ^ 1)) < 0.5f ? -1.0f : 1.0f;
                return Unit(Mix(hp ^ 2)) < 0.3f && side == sideSign;
            };

            for (int x = 0; x < n; ++x)
            {
                for (int y = 0; y < n; ++y)
                {
                    const int gx = baseX + x;
                    const int gy = baseY + y;
                    if (inRoom(gx, gy))
                    {
                        continue; // the forward base stays clear
                    }
                    if (settings.m_style == 1 && Unit(Hash(settings.m_seed, TagProp, gx, gy)) < settings.m_propChance)
                    {
                        continue; // Level 1: crates already stand here
                    }
                    const float mx = originX + (static_cast<float>(x) + 0.5f) * cell;
                    const float my = originY + (static_cast<float>(y) + 0.5f) * cell;
                    bool busy = settings.m_pickupChance > 0.0f && Unit(Hash(settings.m_seed, TagPickup, gx, gy)) < settings.m_pickupChance;
                    for (const Point& spot : layout.m_noclipSpots)
                    {
                        busy = busy || (std::fabs(spot.m_x - mx) < 0.1f && std::fabs(spot.m_y - my) < 0.1f);
                    }
                    // This cell's walls: south, north, west, east (outward direction, and the wall's center).
                    struct Side { bool m_wall; float m_nx, m_ny; };
                    const Side sides[4] = {
                        { h[x][y], 0.0f, -1.0f }, { h[x][y + 1], 0.0f, 1.0f }, { v[x][y], -1.0f, 0.0f }, { v[x + 1][y], 1.0f, 0.0f } };
                    int walls = 0;
                    for (const Side& s : sides) { walls += s.m_wall ? 1 : 0; }

                    const uint64_t hc = Hash(settings.m_seed, TagClutter, gx, gy, shift);
                    bool middleUsed = busy;
                    if (Unit(hc) < settings.m_clutterChance)
                    {
                        const float mode = Unit(Mix(hc ^ 1));
                        if (walls == 0 && !busy && mode < 0.45f)
                        {
                            // An open cell: a little scene, or one big thing (a car, a bed, a bathtub).
                            const float turn = static_cast<float>(Mix(hc ^ 2) % 4) * 1.5707963f;
                            const float c = std::cos(turn);
                            const float s = std::sin(turn);
                            bool placed = false;
                            if (Unit(Mix(hc ^ 3)) < 0.55f)
                            {
                                int total = 0;
                                for (const Scene& scene : Scenes) { total += SceneWeight(settings, static_cast<int>(&scene - Scenes), level); }
                                if (total > 0)
                                {
                                    int roll = static_cast<int>(Mix(hc ^ 4) % static_cast<uint64_t>(total));
                                    const Scene* chosen = nullptr;
                                    for (const Scene& scene : Scenes)
                                    {
                                        roll -= SceneWeight(settings, static_cast<int>(&scene - Scenes), level);
                                        if (roll < 0) { chosen = &scene; break; }
                                    }
                                    // Does it fit in this cell? Each piece's turned footprint must stay inside.
                                    bool fits = chosen != nullptr;
                                    for (int i = 0; fits && i < chosen->m_count; ++i)
                                    {
                                        const ScenePiece& piece = chosen->m_pieces[i];
                                        const Kind& kind = Kinds[piece.m_kind];
                                        const float px = piece.m_x * c - piece.m_y * s;
                                        const float py = piece.m_x * s + piece.m_y * c;
                                        fits = std::fabs(px) + radius(kind) * 0.85f <= open && std::fabs(py) + radius(kind) * 0.85f <= open;
                                    }
                                    if (fits)
                                    {
                                        for (int i = 0; i < chosen->m_count; ++i)
                                        {
                                            const ScenePiece& piece = chosen->m_pieces[i];
                                            layout.m_clutter.push_back(ChunkLayout::Clutter{
                                                Point{ mx + piece.m_x * c - piece.m_y * s, my + piece.m_x * s + piece.m_y * c, 0.0f },
                                                turn + piece.m_yawDegrees * 0.01745329f, piece.m_kind });
                                        }
                                        placed = true;
                                    }
                                }
                            }
                            if (!placed)
                            {
                                const int k = pick(Place::Big, hc ^ 5, [&](const Kind& kind) { return radius(kind) <= open; });
                                if (k >= 0)
                                {
                                    // Parked straight (give or take), like someone left it there.
                                    const float yaw = turn + (Unit(Mix(hc ^ 6)) - 0.5f) * 0.25f;
                                    const float room = open - radius(Kinds[k]);
                                    layout.m_clutter.push_back(ChunkLayout::Clutter{
                                        Point{ mx + (Unit(Mix(hc ^ 7)) - 0.5f) * room, my + (Unit(Mix(hc ^ 8)) - 0.5f) * room, 0.0f }, yaw, k });
                                    placed = true;
                                }
                            }
                            middleUsed = middleUsed || placed;
                        }
                        else if (walls > 0 && mode < 0.75f)
                        {
                            // Against the walls: one, sometimes two (on different walls).
                            const int want = Unit(Mix(hc ^ 9)) < 0.3f ? 2 : 1;
                            int done = 0;
                            int used = 0; // sides already taken (bits)
                            for (int tries = 0; tries < 6 && done < want; ++tries)
                            {
                                const int sideIndex = static_cast<int>(Mix(hc ^ (10 + tries)) % 4);
                                const Side& side = sides[sideIndex];
                                if ((used & (1 << sideIndex)) != 0)
                                {
                                    continue;
                                }
                                used |= 1 << sideIndex;
                                if (!side.m_wall || lowPipe(mx + side.m_nx * cell * 0.5f, my + side.m_ny * cell * 0.5f, side.m_nx + side.m_ny < 0.0f ? 1.0f : -1.0f))
                                {
                                    continue;
                                }
                                const int k = pick(Place::Wall, hc ^ (20 + tries), [&](const Kind& kind)
                                    { return kind.m_depth <= band && kind.m_width * 0.5f <= span; });
                                if (k < 0) { break; }
                                const Kind& kind = Kinds[k];
                                const float along = (Unit(Mix(hc ^ (30 + tries))) - 0.5f) * 2.0f * (span - kind.m_width * 0.5f);
                                const float out = inner - kind.m_depth * 0.5f - 0.03f;
                                // Front faces into the cell: yaw turns +Y to (-sin, cos).
                                const float yaw = std::atan2(side.m_nx, -side.m_ny);
                                layout.m_clutter.push_back(ChunkLayout::Clutter{
                                    Point{ mx + side.m_nx * out - side.m_ny * along, my + side.m_ny * out + side.m_nx * along, 0.0f }, yaw, k });
                                ++done;
                            }
                        }
                        else if (!busy)
                        {
                            // One thing standing in the open, turned any which way.
                            const float limit = walls == 0 ? open - 0.6f : middle;
                            const int k = pick(Place::Free, hc ^ 40, [&](const Kind& kind) { return radius(kind) <= limit; });
                            if (k >= 0)
                            {
                                const float room = limit - radius(Kinds[k]);
                                layout.m_clutter.push_back(ChunkLayout::Clutter{
                                    Point{ mx + (Unit(Mix(hc ^ 41)) - 0.5f) * 2.0f * room, my + (Unit(Mix(hc ^ 42)) - 0.5f) * 2.0f * room, 0.0f },
                                    Unit(Mix(hc ^ 43)) * 6.2831853f, k });
                                middleUsed = true;
                            }
                        }
                    }
                    // Small things lying about (no colliders), in the middle of the cell when nothing else is there.
                    if (!middleUsed && Unit(Mix(hc ^ 50)) < settings.m_scatterChance)
                    {
                        const int count = 1 + (Unit(Mix(hc ^ 51)) < 0.35f ? 1 : 0);
                        for (int i = 0; i < count; ++i)
                        {
                            const int k = pick(Place::Small, hc ^ (52 + i), [&](const Kind& kind) { return radius(kind) <= middle + 0.3f; });
                            if (k < 0) { break; }
                            const float room = std::max(0.0f, middle + 0.3f - radius(Kinds[k]));
                            layout.m_clutter.push_back(ChunkLayout::Clutter{
                                Point{ mx + (Unit(Mix(hc ^ (60 + i))) - 0.5f) * 2.0f * room, my + (Unit(Mix(hc ^ (70 + i))) - 0.5f) * 2.0f * room, 0.0f },
                                Unit(Mix(hc ^ (80 + i))) * 6.2831853f, k });
                        }
                    }
                }
            }
        }

        // 12. Now and then a way on that isn't a tear (owner, Nov 27): an EXIT door in a wall, stairs going down
        //     through the floor, or a drop through the floor into water. Never by the arrival area or the spawn room.
        if (settings.m_exitChance > 0.0f && layout.m_hasSlabs && settings.m_style != 3)
        {
            const uint64_t he = Hash(settings.m_seed, TagExit, chunkX, chunkY);
            const bool nearOrigin = std::abs(chunkX) + std::abs(chunkY) <= 1;
            const bool outdoors = settings.m_layout == 3;
            if (!nearOrigin && Unit(he) < settings.m_exitChance)
            {
                const float roll = Unit(Mix(he ^ 3));
                int kind = roll < 0.45f ? 0 : (roll < 0.75f ? 1 : 2);
                if (outdoors || (kind == 1 && cell < 3.8f) || (kind == 2 && cell < 2.8f))
                {
                    kind = 0; // no holes outdoors or in small cells: a door instead
                }
                if (kind == 0)
                {
                    // An EXIT door on one face of one of the chunk's wall segments.
                    std::vector<const Box*> walls;
                    for (const Box& w : layout.m_walls)
                    {
                        if (std::max(w.m_sx, w.m_sy) >= cell * 0.9f)
                        {
                            walls.push_back(&w);
                        }
                    }
                    if (!walls.empty())
                    {
                        const Box& w = *walls[static_cast<size_t>(Mix(he ^ 4) % walls.size())];
                        const bool alongX = w.m_sx > w.m_sy;
                        const float side = (Mix(he ^ 5) & 1u) ? 1.0f : -1.0f;
                        const float half = (alongX ? w.m_sy : w.m_sx) * 0.5f;
                        ChunkLayout::Exit door{};
                        door.m_kind = 0;
                        door.m_at = alongX ? Point{ w.m_cx, w.m_cy + side * half, 0.0f } : Point{ w.m_cx + side * half, w.m_cy, 0.0f };
                        // Front (+Y of the door) toward the room it opens into.
                        door.m_yaw = alongX ? (side > 0.0f ? 0.0f : 3.14159265f) : (side > 0.0f ? -1.5707963f : 1.5707963f);
                        layout.m_exits.push_back(door);
                    }
                }
                else
                {
                    const int cx = static_cast<int>(Mix(he ^ 6) % static_cast<uint64_t>(n));
                    const int cy = static_cast<int>(Mix(he ^ 7) % static_cast<uint64_t>(n));
                    ChunkLayout::Exit hole{};
                    hole.m_kind = kind;
                    hole.m_at = Point{ (static_cast<float>(baseX + cx) + 0.5f) * cell, (static_cast<float>(baseY + cy) + 0.5f) * cell, 0.0f };
                    const bool turned = (Mix(he ^ 8) & 1u) != 0;
                    hole.m_yaw = turned ? 1.5707963f : 0.0f;
                    const float hx = kind == 1 ? 0.85f : 1.1f, hy = kind == 1 ? 1.65f : 1.1f;
                    hole.m_halfX = turned ? hy : hx;
                    hole.m_halfY = turned ? hx : hy;
                    layout.m_exits.push_back(hole);
                    // The floor in four pieces round the hole.
                    const Box& f = layout.m_floor;
                    const float x0 = f.m_cx - f.m_sx * 0.5f, x1 = f.m_cx + f.m_sx * 0.5f, y0 = f.m_cy - f.m_sy * 0.5f, y1 = f.m_cy + f.m_sy * 0.5f;
                    const float a0 = hole.m_at.m_x - hole.m_halfX, a1 = hole.m_at.m_x + hole.m_halfX;
                    const float b0 = hole.m_at.m_y - hole.m_halfY, b1 = hole.m_at.m_y + hole.m_halfY;
                    auto part = [&](float px0, float px1, float py0, float py1)
                    {
                        if (px1 - px0 > 0.01f && py1 - py0 > 0.01f)
                        {
                            layout.m_floorParts.push_back(Box{ (px0 + px1) * 0.5f, (py0 + py1) * 0.5f, f.m_cz, px1 - px0, py1 - py0, f.m_sz });
                        }
                    };
                    part(x0, x1, y0, b0);
                    part(x0, x1, b1, y1);
                    part(x0, a0, b0, b1);
                    part(a1, x1, b0, b1);
                    // Nothing left standing in it.
                    auto inside = [&](float x, float y, float margin)
                    {
                        return x > a0 - margin && x < a1 + margin && y > b0 - margin && y < b1 + margin;
                    };
                    layout.m_clutter.erase(std::remove_if(layout.m_clutter.begin(), layout.m_clutter.end(),
                        [&](const ChunkLayout::Clutter& c) { return inside(c.m_at.m_x, c.m_at.m_y, 0.8f); }), layout.m_clutter.end());
                    layout.m_pickups.erase(std::remove_if(layout.m_pickups.begin(), layout.m_pickups.end(),
                        [&](const ChunkLayout::Pickup& p) { return inside(p.m_at.m_x, p.m_at.m_y, 0.4f); }), layout.m_pickups.end());
                    layout.m_noclipSpots.erase(std::remove_if(layout.m_noclipSpots.begin(), layout.m_noclipSpots.end(),
                        [&](const Point& p) { return inside(p.m_x, p.m_y, 1.0f); }), layout.m_noclipSpots.end());
                    layout.m_decals.erase(std::remove_if(layout.m_decals.begin(), layout.m_decals.end(),
                        [&](const Decal& d) { return inside(d.m_position.m_x, d.m_position.m_y, d.m_size * 0.5f); }), layout.m_decals.end());
                    layout.m_props.erase(std::remove_if(layout.m_props.begin(), layout.m_props.end(),
                        [&](const Box& b) { return b.m_cz < 1.5f && inside(b.m_cx, b.m_cy, std::max(b.m_sx, b.m_sy) * 0.5f); }), layout.m_props.end());
                }
            }
        }
        // A door's doorway is kept clear too.
        for (const ChunkLayout::Exit& e : layout.m_exits)
        {
            if (e.m_kind == 0)
            {
                const float fx = -std::sin(e.m_yaw), fy = std::cos(e.m_yaw);
                const float mx = e.m_at.m_x + fx * 1.0f, my = e.m_at.m_y + fy * 1.0f;
                layout.m_clutter.erase(std::remove_if(layout.m_clutter.begin(), layout.m_clutter.end(),
                    [&](const ChunkLayout::Clutter& c) { return std::hypot(c.m_at.m_x - mx, c.m_at.m_y - my) < 1.4f; }), layout.m_clutter.end());
            }
        }

        if (settings.m_scene == 1)
        {
            BuildSuburb(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 2)
        {
            BuildFields(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 3)
        {
            BuildCity(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 4)
        {
            BuildVoid(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 5)
        {
            BuildApartments(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 6)
        {
            BuildParadise(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 7)
        {
            BuildFacilityGrid(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 11)
        {
            BuildAttic(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 10)
        {
            BuildFacilityGrid(settings, layout, baseX, baseY, n, cell, 18);
        }
        else if (settings.m_scene == 16)
        {
            BuildMoon(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 15)
        {
            BuildGlowCave(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 14)
        {
            BuildCarPark(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 13)
        {
            BuildDoorHalls(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 12)
        {
            BuildFacilityGrid(settings, layout, baseX, baseY, n, cell, 20);
        }
        else if (settings.m_scene == 43)
        {
            BuildHighway(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 42)
        {
            BuildTrenches(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 41)
        {
            BuildSunsetBeach(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 40)
        {
            BuildAdderwood(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 39)
        {
            BuildDesert(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 38)
        {
            BuildAbyssInc(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 37)
        {
            BuildRetailOutlet(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 36)
        {
            BuildWaterWorld(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 35)
        {
            BuildPlaceOfInterest(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 34)
        {
            BuildBlackLake(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 33)
        {
            BuildPizzaArcade(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 32)
        {
            BuildEnchantedForest(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 30)
        {
            BuildOrangeTown(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 29)
        {
            BuildPoolrooms(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 28)
        {
            BuildAirport(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 27)
        {
            BuildEmptyCarPark(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 26)
        {
            BuildSewer(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 24)
        {
            BuildSkeletonForest(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 22)
        {
            BuildIslands(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 21)
        {
            BuildHyperia(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 20)
        {
            BuildVirtue(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 19)
        {
            BuildSprings(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 18)
        {
            BuildShip(settings, layout, baseX, baseY, n, cell, 26);
        }
        else if (settings.m_scene == 17)
        {
            BuildFacilityGrid(settings, layout, baseX, baseY, n, cell, 25);
        }
        else if (settings.m_scene == 23)
        {
            BuildFacilityGrid(settings, layout, baseX, baseY, n, cell, 31);
        }
        else if (settings.m_scene == 25)
        {
            BuildFacilityGrid(settings, layout, baseX, baseY, n, cell, 33);
        }
        else if (settings.m_scene == 8)
        {
            BuildJungle(settings, layout, baseX, baseY, n, cell);
        }
        else if (settings.m_scene == 9)
        {
            BuildShip(settings, layout, baseX, baseY, n, cell);
        }
        return layout;
    }

    namespace
    {
        // Distance along (dx, dy) from (ox, oy) to a 2D box, or a large number if the ray misses.
        float RayToBox(float ox, float oy, float dx, float dy, const Box& box)
        {
            const float big = 1.0e9f;
            float tMin = 0.0f;
            float tMax = big;
            const float o[2] = { ox, oy };
            const float d[2] = { dx, dy };
            const float lo[2] = { box.m_cx - box.m_sx * 0.5f, box.m_cy - box.m_sy * 0.5f };
            const float hi[2] = { box.m_cx + box.m_sx * 0.5f, box.m_cy + box.m_sy * 0.5f };
            for (int axis = 0; axis < 2; ++axis)
            {
                if (std::fabs(d[axis]) < 1.0e-6f)
                {
                    if (o[axis] < lo[axis] || o[axis] > hi[axis])
                    {
                        return big;
                    }
                    continue;
                }
                float t1 = (lo[axis] - o[axis]) / d[axis];
                float t2 = (hi[axis] - o[axis]) / d[axis];
                if (t1 > t2)
                {
                    std::swap(t1, t2);
                }
                tMin = std::max(tMin, t1);
                tMax = std::min(tMax, t2);
                if (tMin > tMax)
                {
                    return big;
                }
            }
            return tMin;
        }
    } // namespace

    float OpenestYaw(const Settings& settings, float x, float y)
    {
        if (settings.m_style == 3)
        {
            return 0.0f; // the intro starts looking down the corridor
        }
        int cx = 0;
        int cy = 0;
        WorldToChunk(settings, x, y, cx, cy);
        std::vector<Box> blockers;
        for (int ix = cx - 1; ix <= cx + 1; ++ix)
        {
            for (int iy = cy - 1; iy <= cy + 1; ++iy)
            {
                const ChunkLayout layout = GenerateChunk(settings, ix, iy);
                blockers.insert(blockers.end(), layout.m_walls.begin(), layout.m_walls.end());
                blockers.insert(blockers.end(), layout.m_pillars.begin(), layout.m_pillars.end());
            }
        }

        constexpr int directions = 16;
        const float maxView = settings.m_cellSize * static_cast<float>(settings.m_chunkCells); // what is loaded around us
        float distance[directions];
        for (int i = 0; i < directions; ++i)
        {
            const float yaw = static_cast<float>(i) * 6.28318530718f / static_cast<float>(directions);
            const float dx = -std::sin(yaw);
            const float dy = std::cos(yaw);
            float nearest = maxView;
            for (const Box& box : blockers)
            {
                nearest = std::min(nearest, RayToBox(x, y, dx, dy, box));
            }
            distance[i] = nearest;
        }

        // Prefer a direction that is open and has open space either side of it (a room, not a slit).
        int best = 0;
        float bestScore = -1.0f;
        for (int i = 0; i < directions; ++i)
        {
            const float score = distance[i] + 0.5f * (distance[(i + directions - 1) % directions] + distance[(i + 1) % directions]);
            if (score > bestScore)
            {
                bestScore = score;
                best = i;
            }
        }
        return static_cast<float>(best) * 6.28318530718f / static_cast<float>(directions);
    }
} // namespace NoclipProtocol::Level0
