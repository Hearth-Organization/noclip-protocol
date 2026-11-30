#pragma once
#include <AzFramework/Physics/Common/PhysicsTypes.h>

#include <AzCore/std/containers/unordered_set.h>

#include "Level0Layout.h"
#include "../Base/BaseCatalog.h"

#include <AzCore/Asset/AssetCommon.h>
#include <AzCore/Component/Component.h>
#include <AzCore/Component/EntityId.h>
#include <AzCore/Component/TickBus.h>
#include <AzCore/Math/Color.h>
#include <AzCore/Math/Vector3.h>
#include <AzCore/std/containers/unordered_map.h>
#include <AzCore/std/containers/vector.h>
#include <AzCore/std/string/string.h>
#include <AzFramework/Spawnable/Spawnable.h>
#include <AzFramework/Spawnable/SpawnableEntitiesInterface.h>

namespace NoclipProtocol
{
    //! Endless Level 0: generates chunks of rooms around the followed entity (the player) while you play,
    //! and unloads chunks that fall far behind. Same seed = same world for every player.
    //!
    //! Each chunk is built from four tile prefabs (wall box, floor slab, ceiling slab, ceiling light).
    //! Box pieces are stretched to size with their Non-uniform Scale component when they spawn.
    class EndlessLevelComponent
        : public AZ::Component
        , public AZ::TickBus::Handler
    {
    public:
        AZ_COMPONENT(EndlessLevelComponent, "{6C2D7E0B-41F3-4A4E-9C6B-2E7D1B9F5A31}");

        static void Reflect(AZ::ReflectContext* context);
        static void GetProvidedServices(AZ::ComponentDescriptor::DependencyArrayType& provided);

        //! The seed actually in use (useful for co-op later and for bug reports).
        AZ::u64 GetSeed() const { return m_settings.m_seed; }
        //! The layout settings in use (seed included), for monsters finding their way.
        const Level0::Settings& GetSettings() const { return m_settings; }
        //! 0 = Level 0, 1 = Level 1, 2 = Level 2, 3 = the intro facility, 4 = a catalog level (see GetLevelNumber).
        int GetStyle() const { return m_styleField; }
        //! The level's number in the catalog (0-99; the intro is -1).
        int GetLevelNumber() const { return m_settings.m_catalog >= 0 ? m_settings.m_catalog : (m_styleField <= 2 ? m_styleField : -1); }

        //! Walls are solid, whatever their physics colliders do (the owner, Nov 28: "make all walls solid so you can't
        //! walk thru them"). Moves a body (feet position, half-width radius, height) from `from` towards `to` in small
        //! steps, keeping it out of every wall, pillar, prop and frame of the loaded chunks, exactly as the layout built
        //! them; returns where it ends up. Used by the player and by every monster.
        static AZ::Vector3 MoveThroughSolids(const AZ::Vector3& from, const AZ::Vector3& to, float radius, float height);
        //! The same for a body standing still: pushed out of anything it's inside.
        static AZ::Vector3 KeepOutOfSolids(const AZ::Vector3& at, float radius, float height);
        //! Whether `at` is in real water (a deep pool); `surface` gets the water's top. Used by the player to swim.
        static bool WaterAt(const AZ::Vector3& at, float& surface);
        //! How far a flat ray at `from`'s height runs before it meets one of those boxes (`distance` if nothing).
        //! wall_check: rays at every loaded wall's faces; logs the walls whose physics collider doesn't answer.
        static void WallCheck();
        static float RaySolids(const AZ::Vector3& from, const AZ::Vector3& direction, float distance);

    protected:
        void Activate() override;
        void Deactivate() override;

        // AZ::TickBus
        void OnTick(float deltaTime, AZ::ScriptTimePoint time) override;


    private:
        enum Piece : int
        {
            PieceWall = 0,
            PiecePillar,
            PieceFloor,
            PieceCeiling,
            PieceLight,
            PieceLightFlicker,
            PieceLightDead,
            PieceDecalWet,
            PieceDecalMold,
            PieceDecalWorn,
            PieceLightDying,
            PieceProp,
            PieceNoclip,
            PieceFrame,   // Breach 4-A's hazard-striped frame
            PieceScreen,  // glowing terminal screen
            PieceCount
        };

        struct Chunk
        {
            int m_x = 0;
            int m_y = 0;
            AZStd::vector<AzFramework::EntitySpawnTicket> m_tickets;
            int m_pieces = 0; // walls, pillars, lights, stains... spawned for this chunk
            AZStd::vector<Level0::Box> m_solids; // what a body can't pass: walls, pillars, props, the breach frame
            AZStd::vector<Level0::Box> m_walkables; // physics floors only (stair steps): no wall push-out
            AZStd::vector<Level0::Box> m_water;     // real water to swim in (Level 37's deep pools)
            AZStd::vector<Level0::ChunkLayout::Drip> m_drips; // water dripping from the ceiling
            AZStd::vector<AzPhysics::SimulatedBodyHandle> m_solidBodies; // their real-size physics boxes
            AZStd::vector<AZ::Vector3> m_noclipSpots;
            AZStd::vector<Level0::ChunkLayout::Exit> m_exits;              // doors, stairs, drops into water
            AZStd::vector<AzFramework::EntitySpawnTicket> m_exitTickets;
            AZStd::vector<AZ::Vector3> m_litLights; // working and dying lights (what lights the player up)
            struct LivePickup
            {
                AZ::Vector3 m_at;
                int m_kind;
                int m_index;
                AzFramework::EntitySpawnTicket m_ticket;
            };
            AZStd::vector<LivePickup> m_pickups; // supplies still lying here
            AZStd::vector<AzFramework::EntitySpawnTicket> m_clutter; // one per clutter kind in use (empty = none here)
            int m_shift = 0;                     // how many times this chunk has rearranged itself (low sanity)
        };

        static AZ::u64 Key(int x, int y);
        //! Physics boxes the size of the chunk's solids (the prefabs' own colliders stay unit size: the engine bakes a
        //! stretched box's collider when the prefab is built, so the stretch at spawn never reaches it).
        void AddSolidBodies(Chunk& chunk);
        void RemoveSolidBodies(Chunk& chunk);
        bool LoadPieceAssets();
        bool PieceAssetsReady() const;
        void SpawnChunk(int chunkX, int chunkY);
        void DespawnChunk(Chunk& chunk);
        void SpawnBox(AzFramework::EntitySpawnTicket& ticket, const Level0::Box& box, bool stretch, float yawRadians = 0.0f,
            bool hum = false, int dress = -1);

        // Catalog levels (style 4): one O3DE level plays any of Levels 3-99. The level's own materials go on the tile
        // pieces as they spawn (dress 0 wall and pillar, 1 floor, 2 ceiling) and its colour and brightness on the lights (3).
        AZ::Data::AssetId m_dressMaterials[3];
        AZ::Color m_lightTint = AZ::Color::CreateOne();
        float m_lightIntensityScale = 1.0f;
        float m_lightRadiusScale = 1.0f;
        void SetUpCatalogLevel();
        bool IsOutdoors() const { return m_settings.m_catalog >= 0 && m_settings.m_layout == 3; }
        void DressEntity(AZ::EntityId id, int dress);
        void UpdateHums(float deltaTime);
        bool HabitableZone() const;                 // Level 1 itself (not a catalog level built like it)
        void UpdateHabitableZone(float deltaTime);  // its Flickering blackouts and the walk on into Level 2
        void UpdateThreshold(float deltaTime);      // Level 0: the hum's spikes, the Red Rooms closing on themselves
        void UpdateDarkFigure(float deltaTime, const AZ::Vector3& me); // Level 0's dark figure that stalks you
        void UpdateUtilityHalls(float deltaTime);   // Level 2's hot stretches
        float m_heatTime = 0.0f;

        // Base building (Base::State): the placed pieces' own spawns, so each can be removed again, and their lights
        // (switched off in a blackout).
        enum BuildPiece : int { BuildPole = 0, BuildFloodlight, BuildFlare, BuildBeacon, BuildBeaconLight, BuildUvLamp, BuildPieceCount };
        AZ::Data::Asset<AzFramework::Spawnable> m_buildAssets[BuildPieceCount];
        AZ::Data::Asset<AzFramework::Spawnable> m_kindAssets[Base::KindCount]; // the pieces with their own prefab (BaseCatalog.h)
        struct BuiltPiece
        {
            AZStd::vector<AzFramework::EntitySpawnTicket> m_body;
            AZStd::vector<AzFramework::EntitySpawnTicket> m_light;
            bool m_lightOn = false;
        };
        AZStd::vector<BuiltPiece> m_built; // one per Base::State::m_placed entry
        bool m_buildEnabled = false;
        void StartBuilding();
        void DoBuildRequests();
        void SpawnPieceLight(int index); // the piece's light (again, when the power comes back)
        void UpdateBase(float deltaTime, const AZ::Vector3& at); // the base ticking over, the breach seam, delivered crates
        // Breach 4-A sealed: a glowing seam that opens a crack for a delivery.
        AZ::Data::Asset<AzFramework::Spawnable> m_seamAsset;
        // The spawn room's reality anchor: the reason monsters stay out of the base (HearthMonsterComponent::InSafe).
        AZ::Data::Asset<AzFramework::Spawnable> m_anchorAsset;
        AZ::Data::Asset<AzFramework::Spawnable> m_exitAssets[3]; // EXIT door, stairs down, drop into water
        void CheckExits();
        bool m_exiting = false;
        AZ::Data::Asset<AzFramework::Spawnable> m_anchorLightAsset;
        AzFramework::EntitySpawnTicket m_anchorTicket;
        AzFramework::EntitySpawnTicket m_anchorLightTicket;
        AzFramework::EntitySpawnTicket m_seamTicket;
        AZStd::vector<AZ::EntityId> m_seamEntities;
        float m_seamShown = -1.0f;
        AzFramework::EntitySpawnTicket m_crateTicket; // a delivered Foundation crate waiting in front of the breach
        bool m_crateUp = false;
        int m_useTarget = -1;                         // what [E] is at: a placed piece, -2 the crate, -1 nothing

        // Supplies to gather (scrap, wire, fuel, Almond Water, documents, samples): [E] picks one up.
        AZ::Data::Asset<AzFramework::Spawnable> m_pickupAssets[6]; // + Foundation documents, odd samples
        // Clutter (ClutterCatalog.h): everything that has ended up in the Backrooms.
        AZStd::vector<AZ::Data::Asset<AzFramework::Spawnable>> m_clutterAssets;
        void LoadClutterAssets();
        AZStd::unordered_set<AZ::u64> m_collected; // chunk key ^ index: picked up this run, so they don't come back
        AZ::u64 m_promptPickup = 0;                 // which pickup the "[E] Pick up" prompt is for (0: none)
        bool m_pickupPrompt = false;
        void UpdatePickups(const AZ::Vector3& at);

        // Settings (editable in the Editor)
        AZ::EntityId m_followEntity;
        AZ::u64 m_seed = 1;
        bool m_randomSeedEachRun = true;
        int m_loadRadius = 1;   // chunks around the player that must exist (1 = 3x3)
        int m_unloadRadius = 2; // chunks farther than this get removed
        int m_chunksPerFrame = 1;
        AZStd::string m_wallPrefab = "prefabs/level0/l0_wall.spawnable";
        AZStd::string m_pillarPrefab = "prefabs/level0/l0_pillar.spawnable";
        AZStd::string m_floorPrefab = "prefabs/level0/l0_floor.spawnable";
        AZStd::string m_ceilingPrefab = "prefabs/level0/l0_ceiling.spawnable";
        AZStd::string m_lightPrefab = "prefabs/level0/l0_light.spawnable";
        AZStd::string m_lightFlickerPrefab = "prefabs/level0/l0_lightflicker.spawnable";
        AZStd::string m_lightDeadPrefab = "prefabs/level0/l0_lightdead.spawnable";
        AZStd::string m_decalWetPrefab = "prefabs/level0/l0_decalwet.spawnable";
        AZStd::string m_decalMoldPrefab = "prefabs/level0/l0_decalmold.spawnable";
        AZStd::string m_decalWornPrefab = "prefabs/level0/l0_decalworn.spawnable";
        AZStd::string m_lightDyingPrefab = "prefabs/level0/l0_lightdying.spawnable";
        AZStd::string m_propPrefab;       // Level 1 crate / Level 2 pipe (empty = no props)
        int m_styleField = 0;             // 0 = Level 0, 1 = Level 1, 2 = Level 2, 3 = the intro facility
        AZStd::string m_noclipPrefab = "prefabs/levels/noclipspot.spawnable";
        bool m_mainMenu = false;          // this level is the main menu's backdrop (the player stays put, the HUD shows the menu)
        bool m_outdoorLevel = false;      // this is the Outdoors level: a sun, a sky and fog (catalog levels laid out outdoors)
        bool m_outdoorSet = false;        // its sun, sky and fog have been set for this level
        AZ::EntityId m_groundCollider;    // the level's ground collider (20 km at z 0)
        bool m_groundLowered = false;
        AZStd::vector<AZStd::pair<AZ::EntityId, float>> m_hallLights; // Level 1's lights and their own intensity
        bool m_blackout = false;      // Level 1's Flickering: every hall light out
        float m_blackoutNext = 0.0f, m_blackoutWarn = 0.0f, m_blackoutLeft = 0.0f;
        bool m_leavingZone = false;   // on the way into Level 2
        float m_hallPrune = 0.0f;
        AZStd::vector<AZ::EntityId> m_humEntities; // Level 0's humming bulbs (its spikes)
        float m_spikeNext = 0.0f, m_spikeLeft = 0.0f, m_humDb = 0.0f, m_redTime = 0.0f;
        AZ::Data::Asset<AzFramework::Spawnable> m_figureAsset;
        AzFramework::EntitySpawnTicket m_figureTicket;
        bool m_figureUp = false;
        float m_figureNext = 0.0f, m_figureTime = 0.0f, m_figureStare = 0.0f;
        AZ::Vector3 m_figureAt = AZ::Vector3::CreateZero();
        AZ::Vector3 m_blackoutFog = AZ::Vector3(0.5f, 0.45f, 0.35f); // Level 1's own fog, put back after a blackout     // moved down out of the way for a level with deep water (Level 37)
        bool m_underwaterFog = false;     // the fog is the underwater one (the player's eyes are under water)
        AZ::Vector3 m_dryFogColor = AZ::Vector3(0.3f, 0.34f, 0.34f); // the level's own fog, put back on coming up
        float m_dryFogStart = 18.0f;
        float m_dryFogEnd = 60.0f;
        float m_outdoorTries = 0.0f;
        void SetUpOutdoors(float deltaTime);
        void UpdateDeepWater(float deltaTime); // Level 37: the ground collider out of the deep pools' way, the underwater fog
        AZ::Data::Asset<AzFramework::Spawnable> m_houseAssets[6]; // Level 9's houses (SuburbHouses.h: HouseCount)
        AZStd::vector<AZ::Data::Asset<AzFramework::Spawnable>> m_suburbPropAssets; // and its street and yard props (SuburbProps.h)
        static constexpr int LandmarkCount = 135;
        AZ::Data::Asset<AzFramework::Spawnable> m_landmarkAssets[LandmarkCount]; // tree, house, street lamp; lit and flickering street lamps; grass (short, long, dry); Level 10: wheat, barley, field tree, shrub, barn, shed; Level 11: glass tower, office, brick block, shop row, billboard; Level 14: crimson grass, reaching tree, waterfall, bones; Level 16: ferns, rainforest tree, bush, sand tree; Level 19: roof slope, insulation, glowing boards; Level 23: glowing fungi (blue, pink), glowing bush, ruined column, pottery; Level 24: headframe, shaft collar, PlasticWorks, rocks; Level 27: spring fall, rock pile; Level 28: keep, rune stone, broken stone, mountain; Level 29: red tree, flowers, house, hut, watchtower; Level 32: hanging skeleton; Level 35: ambulance, hearse, school bus; Level 36: check-in row, baggage belt, gate sign, departure board, travelator; Level 38: palm, fallen palm, sailboat; Level 39: oaks (3), undergrowth, pond bank, pond water, path piece; Level 40: bowling lane, ball return, revolving door, pizza counter, neon planet; Level 41: telegraph pole, pylon, sunken roof, pier, dead bush, burning tar; Level 42: hanging pillars (3), spire island, stacked buildings, black pier, whirlpool; Level 43: dome front, ticket booth, food stand, restroom, signpost, Ferris wheel, tank, pipe run; Level 44: storefront, acid puddle, black steam, Frontrooms window; Level 45: tower, central tower, fire escape, void bird; Level 46: dune, ruin walls, arch, temple, oasis bank, oasis water; Level 47: giant pine, giant oak, hollow tree, mushrooms, standing stones, mossy log; Level 48: beach villa, hotel, farmhouse, loungers; Level 49: revetment, duckboards, barbed wire, mortar, dugout; Level 50: lane marks, guardrail, overhead sign, mile marker, scrub; Level 1 (Forge): crate, rations crate, hanging bulb, ceiling pipes, mattress, landmark cloth
        AZ::Data::AssetId m_sceneMaterials[4]; // dress 4-7 (7: Level 37's pool bottoms)
        // The sun or moon you can see (the owner, Nov 28: "make the moon and sun visible"): a glowing disc far off,
        // opposite the way the sunlight falls, kept round the player like the sky.
        AZ::Entity* m_skyDisc = nullptr;
        struct SkyPlanet { AZ::Entity* m_entity; AZ::Vector3 m_offset; float m_diameter; };
        AZStd::vector<SkyPlanet> m_skyPlanets; // Level 24's plastic planets, kept round the eye
        AZ::Vector3 m_skyDiscDirection = AZ::Vector3::CreateAxisZ();
        void MakeSkyDisc(AZ::EntityId sun, bool moon);
        void UpdateSkyDisc();
        // Level 37's water: still until something disturbs it. A ripple spreads where a drip lands or the player goes
        // in, swims or treads water; drops form on the ceiling and fall. Pools of mesh entities, made on entering the level.
        struct Ripple { AZ::Entity* m_entity = nullptr; float m_age = -1.0f; float m_life = 1.0f; float m_size = 1.0f; int m_stage = -1; };
        AZStd::vector<Ripple> m_ripples;
        AZStd::vector<AZ::Entity*> m_drops;
        AZ::Data::AssetId m_rippleMaterials[4];
        // The water's own slow movement (the wiki: "undulating", a constant small rippling).
        AZ::Entity* m_flowSheets[2] = { nullptr, nullptr }; // two sheets of ripples drifting over the water near the player
        float m_waterClock = 0.0f;
        float m_swimRippleWait = 0.0f;
        bool m_wasSwimming = false;
        AZ::Vector3 m_lastSwimAt = AZ::Vector3::CreateZero();
        void MakeWaterFx();
        void RemoveWaterFx();
        void SpreadRipple(float x, float y, float z, float size, float life);
        void UpdateWaterFx(float deltaTime);
        void RemoveSkyDisc();                        // outdoor scenes: road, sidewalk, lawn (dress 4, 5, 6)
        int m_landmarkShare[2] = { 70, 20 };                           // % trees, % houses (the rest street lamps)
        AZStd::string m_framePrefab;      // breach frame (empty = none)
        AZStd::string m_screenPrefab;     // terminal screen (empty = none)
        bool m_terminalPrompt = false;    // the intro's "Access terminal" prompt is showing
        bool m_accepted = false;          // the intro's deployment has been accepted (Breach 4-A unsealed)
        float m_sealedToastAt = -100.0f;  // when the "sealed" message was last shown
        AZStd::string m_noclipTarget;     // level a noclip spot drops you into (empty = the next one: 0 -> 1 -> 2 -> 0)
        bool m_noclipping = false;
        void CheckNoclipSpots();
        void PublishPlayerState(); // light level, base distance and bearing, level name: for the HUD and sanity
        // Feature switches (for finding problems and for performance)
        bool m_enablePillars = true;
        bool m_enableLightBulbs = true;     // real point lights (off = glowing panels only)
        bool m_enableFlicker = true;        // off = flickering lights become working lights
        bool m_enableDeadLights = true;     // off = dead lights become missing
        bool m_enableStains = true;
        bool m_facedPlayer = false;
        bool m_enableDyingLights = true;   // off = dying lights become working lights
        float m_darkZoneShareField = 0.4f;
        float m_decalChanceField = 0.3f;
        float m_workingLightsField = 0.66f;           // share of lit-area lights that work
        float m_workingLightsRayTracedField = 0.17f;  // same, when ray-traced bounce light is on (the owner dialed it back, Nov 26: 0.33 -> 0.22 -> 0.17)
        int m_chunkCellsField = 6;
        float m_lightFractionField = 0.35f;
        float m_openFractionField = 0.2f;
        float m_roomChanceField = 0.35f;     // chance a chunk gets one big open room
        float m_pillarChanceField = 0.6f;    // chance of a pillar on an open corner
        int m_spawnRoomRadiusField = 3;      // forward base (spawn room): cells each way, 3 = 7 x 7 cells = 28 m
        float m_darkZoneScaleField = 3.5f;   // dark zones are about this many cells across
        bool m_enableRoomShifting = false;   // coming soon: rooms that rearrange when nobody is looking
        Level0::Settings m_settings;

        // Runtime state
        AZ::Data::Asset<AzFramework::Spawnable> m_pieceAssets[PieceCount];
        AZStd::unordered_map<AZ::u64, Chunk> m_chunks;

        // Shifting rooms: at low sanity, chunks the player can't see rearrange themselves (Level0Layout's shift).
        AZStd::unordered_map<AZ::u64, int> m_chunkShifts; // chunk key -> times it has shifted this run (kept when unloaded)
        float m_shiftClock = 0.0f;
        int m_shiftsDone = 0;
        bool m_clutterOff = false;      // noclip_clutter 0 (testing)
        bool ChunkInView(int chunkX, int chunkY, const AZ::Vector3& eye, const AZ::Vector3& forward) const;
        void UpdateShifting(float deltaTime, const AZ::Vector3& eye, int playerX, int playerY);

        // Light hum: only some lights hum, each starting at its own moment so the loops don't line up into one drone.
        struct PendingHum
        {
            AZ::EntityId m_entity;
            float m_delay = 0.0f;
            int m_tries = 0;
        };
        AZStd::vector<PendingHum> m_pendingHums;
        float m_humShareField = 0.5f; // share of working and dying lights that hum
        bool m_assetsMissing = false;
        bool m_announced = false;
        AZ::s64 m_shiftsSeen = 0;      // /NoclipProtocol/Level0/Shifts (Hearth Blocks "Shift the rooms")
        int m_spawnedPieces = 0;      // counts SpawnBox calls, for the editor's "9 chunks · 412 pieces"
        AZStd::string m_statsShown;   // what was last written to /Hearth/Viewport/Stats
        void PublishStats();
        void DrawChunkBorders() const;
    };
} // namespace NoclipProtocol
